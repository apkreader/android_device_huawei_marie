// SPDX-License-Identifier: Apache-2.0
#include "CameraOutput.h"
#include <aidl/android/hardware/camera/device/CameraBlob.h>
#include <aidlcommonsupport/NativeHandle.h>
#include <hardware/gralloc.h>
#include <android/hardware/graphics/mapper/utils/IMapperMetadataTypes.h>
#include <aidl/android/hardware/graphics/common/PlaneLayoutComponentType.h>
#include <dlfcn.h>
#include <sync/sync.h>
#include <libyuv/convert_argb.h>
#include <cstring>
#include <unistd.h>

namespace marie {
using namespace aidl::android::hardware::camera::device;
using android::hardware::graphics::mapper::StandardMetadata;
using aidl::android::hardware::graphics::common::StandardMetadataType;
using aidl::android::hardware::graphics::common::PlaneLayoutComponentType;
using aidl::android::hardware::graphics::common::PixelFormat;

static AIMapper* cameraMapper() {
    static AIMapper* mapper = []() -> AIMapper* {
        void* lib = dlopen("/vendor/lib64/hw/mapper.minigbm.so", RTLD_LOCAL | RTLD_NOW);
        if (!lib) return nullptr;
        auto load = reinterpret_cast<decltype(&AIMapper_loadIMapper)>(dlsym(lib, "AIMapper_loadIMapper"));
        AIMapper* result = nullptr;
        if (load && !load(&result) && result && result->version >= AIMAPPER_VERSION_5) return result;
        dlclose(lib);
        return nullptr;
    }();
    return mapper;
}

template<StandardMetadataType T>
static auto metadata(AIMapper* mapper, buffer_handle_t handle) {
    using Codec = typename StandardMetadata<T>::value;
    using Value = typename StandardMetadata<T>::value_type;
    auto query = mapper->v5.getStandardMetadata;
    auto type = static_cast<int64_t>(T);
    int32_t n = query(handle, type, nullptr, 0);
    if (n <= 0 || n > 65536) return std::optional<Value>{};
    std::vector<uint8_t> bytes(n);
    if (query(handle, type, bytes.data(), bytes.size()) != n) return std::optional<Value>{};
    return Codec::decode(bytes.data(), bytes.size());
}

static bool copyYuv(AIMapper* mapper, buffer_handle_t handle, uint8_t* dst, uint64_t capacity,
                    const std::vector<uint8_t>& src) {
    auto planes = metadata<StandardMetadataType::PLANE_LAYOUTS>(mapper, handle);
    if (!planes || src.size() != 640*480*3/2) return false;
    unsigned copied = 0;
    for (const auto& p : *planes) {
        if (p.offsetInBytes < 0 || p.strideInBytes <= 0 || p.sampleIncrementInBits <= 0 ||
            p.sampleIncrementInBits % 8) return false;
        for (const auto& component : p.components) {
            auto type = static_cast<PlaneLayoutComponentType>(component.type.value);
            bool y = type == PlaneLayoutComponentType::Y;
            bool cb = type == PlaneLayoutComponentType::CB;
            if (!y && !cb && type != PlaneLayoutComponentType::CR) continue;
            if (component.sizeInBits != 8 || component.offsetInBits < 0 || component.offsetInBits % 8)
                return false;
            size_t w = y ? 640 : 320, h = y ? 480 : 240;
            size_t step = p.sampleIncrementInBits/8, stride = p.strideInBytes;
            size_t offset = p.offsetInBytes;
            size_t within = component.offsetInBits/8;
            if (within >= step || offset >= capacity || step > 4 || stride > capacity ||
                stride < (w-1)*step+within+1 ||
                (h-1)*stride+(w-1)*step+within >= capacity-offset) return false;
            for (size_t row=0; row<h; ++row) {
                uint8_t* line = dst+offset+within+row*stride;
                const uint8_t* in = src.data()+(y ? 0 : 640*480+(cb ? 0 : 1))+640*row;
                if (y && step == 1) memcpy(line, in, w);
                else for (size_t x=0; x<w; ++x) line[x*step] = in[x*(y ? 1 : 2)];
            }
            copied |= y ? 1 : cb ? 2 : 4;
        }
    }
    return copied == 7;
}

static bool copyPreview(AIMapper* mapper, buffer_handle_t handle, uint8_t* dst,
                        uint64_t capacity, const std::vector<uint8_t>& nv12, int width, int height) {
    auto planes = metadata<StandardMetadataType::PLANE_LAYOUTS>(mapper, handle);
    if (!planes || planes->size() != 1 || nv12.size() != size_t(width) * height * 3 / 2) return false;
    const auto& plane = planes->front();
    if (plane.sampleIncrementInBits != 32 || plane.strideInBytes < width * 4 ||
        plane.offsetInBytes < 0 || uint64_t(plane.offsetInBytes) > capacity) return false;
    uint64_t available = capacity - plane.offsetInBytes;
    if (available < size_t(width) * 4 || uint64_t(plane.strideInBytes) > (available - width * 4) / (height - 1))
        return false;
    return libyuv::NV12ToABGR(nv12.data(), width, nv12.data() + width * height, width,
                              dst + plane.offsetInBytes, plane.strideInBytes, width, height) == 0;
}

CameraOutput::~CameraOutput() { clear(); }

void CameraOutput::clear() {
    for (const auto& entry : buffers_) mapper_->v5.freeBuffer(entry.second);
    buffers_.clear();
}

void CameraOutput::remove(int stream, int64_t buffer) {
    auto it = buffers_.find({stream, buffer});
    if (it != buffers_.end()) {
        mapper_->v5.freeBuffer(it->second);
        buffers_.erase(it);
    }
}

bool CameraOutput::fill(const StreamBuffer& request, PixelFormat format, int width, int height, size_t blobCapacity,
                        const std::vector<uint8_t>& bytes, StreamBuffer& result) {
    result.streamId = request.streamId;
    result.bufferId = request.bufferId;
    result.status = BufferStatus::ERROR;
    const bool jpeg = format == PixelFormat::BLOB;
    mapper_ = cameraMapper();
    if (!mapper_) return false;
    auto key = std::make_pair(request.streamId, request.bufferId);
    auto it = buffers_.find(key);
    if (it == buffers_.end()) {
        if (request.buffer.fds.empty()) return false;
        native_handle_t* raw = android::makeFromAidl(request.buffer);
        if (!raw) return false;
        buffer_handle_t imported = nullptr;
        bool ok = mapper_->v5.importBuffer(raw, &imported) == 0;
        native_handle_delete(raw); // makeFromAidl borrows the parcel's descriptors.
        if (!ok || !imported) return false;
        it = buffers_.emplace(key, imported).first;
    }
    if (request.acquireFence.fds.size() > 1 || !request.acquireFence.ints.empty()) return false;
    if (!request.acquireFence.fds.empty()) {
        int fence = request.acquireFence.fds.front().get();
        if (sync_wait(fence, 3000) != 0) {
            int copy = dup(fence);
            if (copy >= 0) result.releaseFence.fds.emplace_back(copy);
            return false;
        }
    }
    auto capacity = metadata<StandardMetadataType::ALLOCATION_SIZE>(mapper_, it->second);
    if (!capacity || *capacity > INT32_MAX) return false;
    if (!blobCapacity) blobCapacity = *capacity;
    if (jpeg && (bytes.empty() || blobCapacity > *capacity || blobCapacity < sizeof(CameraBlob) ||
                 bytes.size() > blobCapacity-sizeof(CameraBlob))) return false;
    ARect rect{0,0,jpeg ? static_cast<int>(blobCapacity) : width,jpeg ? 1 : height};
    void* memory = nullptr;
    if (mapper_->v5.lock(it->second, GRALLOC_USAGE_SW_WRITE_OFTEN, rect, -1, &memory) || !memory)
        return false;
    auto* dst = static_cast<uint8_t*>(memory);
    bool ok = true;
    if (jpeg) {
        memcpy(dst, bytes.data(), bytes.size());
        CameraBlob footer{CameraBlobId::JPEG, static_cast<int32_t>(bytes.size())};
        memcpy(dst + blobCapacity - sizeof(footer), &footer, sizeof(footer));
    } else if (format == PixelFormat::IMPLEMENTATION_DEFINED) {
        ok = copyPreview(mapper_, it->second, dst, *capacity, bytes, width, height);
    } else {
        ok = copyYuv(mapper_, it->second, dst, *capacity, bytes);
    }
    int fence = -1;
    if (mapper_->v5.unlock(it->second, &fence)) ok = false;
    if (fence >= 0) result.releaseFence.fds.emplace_back(fence);
    if (ok) result.status = BufferStatus::OK;
    return ok;
}
}
