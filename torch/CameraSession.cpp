// SPDX-License-Identifier: Apache-2.0
#include "CameraSession.h"
#include "CameraOutput.h"
#include "HispJpeg.h"
#include <aidl/android/hardware/camera/common/Status.h>
#include <aidl/android/hardware/camera/device/BnCameraDeviceSession.h>
#include <system/camera_metadata.h>
#include <hardware/gralloc.h>
#include <ctime>
#include <algorithm>
#include <libyuv/scale.h>
#include <mutex>
#include <set>

namespace marie {
using namespace device;
using Status = aidl::android::hardware::camera::common::Status;
using namespace aidl::android::hardware::graphics::common;
using namespace aidl::android::hardware::common::fmq;
using Queue = MQDescriptor<int8_t, SynchronizedReadWrite>;
using ndk::ScopedAStatus;
static ScopedAStatus error(Status s) {
    return ScopedAStatus::fromServiceSpecificError(static_cast<int32_t>(s));
}

bool supportsStreams(const StreamConfiguration& config, Sensor sensor) {
    if (config.streams.empty() || static_cast<int>(config.operationMode) != 0) return false;
    std::set<int> ids;
    unsigned blobs = 0, processed = 0;
    for (const auto& stream : config.streams) {
        const bool large = supportsLargeStill(sensor) && stream.format == PixelFormat::BLOB &&
                           stream.width == StillWidth && stream.height == StillHeight;
        const bool highPreview = supportsLargeStill(sensor) && stream.format == PixelFormat::IMPLEMENTATION_DEFINED &&
                                 stream.width == PreviewWidth && stream.height == PreviewHeight;
        if (stream.streamType != StreamType::OUTPUT || (!large && !highPreview && (stream.width != 640 || stream.height != 480)) ||
            static_cast<int>(stream.rotation) || !stream.physicalCameraId.empty() ||
            !ids.insert(stream.id).second) return false;
        if (stream.format == PixelFormat::BLOB) ++blobs;
        else if (stream.format == PixelFormat::IMPLEMENTATION_DEFINED ||
                 stream.format == PixelFormat::YCBCR_420_888) ++processed;
        else return false;
    }
    return blobs <= 1 && processed <= 2;
}

static void pack(camera_metadata_t* raw, CameraMetadata* out) {
    sort_camera_metadata(raw);
    auto* start = reinterpret_cast<const uint8_t*>(raw);
    out->metadata.assign(start, start + get_camera_metadata_size(raw));
    free_camera_metadata(raw);
}

ScopedAStatus defaultSettings(Sensor sensor, RequestTemplate type, CameraMetadata* out) {
    if (!out || type == RequestTemplate::MANUAL || type == RequestTemplate::ZERO_SHUTTER_LAG)
        return error(Status::ILLEGAL_ARGUMENT);
    auto* raw = allocate_camera_metadata(16, 128);
    if (!raw) return error(Status::INTERNAL_ERROR);
    uint8_t intent = static_cast<uint8_t>(type), on = 1, off = 0, quality = 90;
    int32_t orientation = 0;
    add_camera_metadata_entry(raw, ANDROID_CONTROL_CAPTURE_INTENT, &intent, 1);
    add_camera_metadata_entry(raw, ANDROID_CONTROL_MODE, &on, 1);
    add_camera_metadata_entry(raw, ANDROID_CONTROL_AE_MODE, &on, 1);
    add_camera_metadata_entry(raw, ANDROID_CONTROL_AWB_MODE, &on, 1);
    uint8_t af = sensor == Sensor::Main ? ANDROID_CONTROL_AF_MODE_CONTINUOUS_PICTURE : ANDROID_CONTROL_AF_MODE_OFF;
    add_camera_metadata_entry(raw, ANDROID_CONTROL_AF_MODE, &af, 1);
    add_camera_metadata_entry(raw, ANDROID_CONTROL_AF_TRIGGER, &off, 1);
    add_camera_metadata_entry(raw, ANDROID_FLASH_MODE, &off, 1);
    add_camera_metadata_entry(raw, ANDROID_JPEG_QUALITY, &quality, 1);
    add_camera_metadata_entry(raw, ANDROID_JPEG_ORIENTATION, &orientation, 1);
    pack(raw, out);
    return ScopedAStatus::ok();
}

class Session final : public BnCameraDeviceSession {
  public:
    explicit Session(std::shared_ptr<ICameraDeviceCallback> cb) : callback_(std::move(cb)) {}
    bool start(Sensor s) { return camera_.start(s); }
    ScopedAStatus close() override {
        std::lock_guard guard(lock_);
        closed_ = true;
        outputs_.clear();
        streams_.clear();
        camera_.stop();
        return ScopedAStatus::ok();
    }
    ScopedAStatus configureStreams(const StreamConfiguration& config, std::vector<HalStream>* out) override {
        std::lock_guard guard(lock_);
        if (closed_ || !supportsStreams(config, camera_.sensor())) return error(Status::ILLEGAL_ARGUMENT);
        const bool high = std::any_of(config.streams.begin(), config.streams.end(),
                [](const Stream& s) { return s.width == PreviewWidth; });
        if (!camera_.configurePreview(high)) return error(Status::INTERNAL_ERROR);
        outputs_.clear();
        streams_.clear();
        out->clear();
        for (const auto& s : config.streams) {
            streams_.emplace(s.id, s);
            HalStream h{};
            h.id = s.id;
            h.overrideFormat = s.format == PixelFormat::IMPLEMENTATION_DEFINED ?
                               PixelFormat::RGBA_8888 : s.format;
            h.producerUsage = static_cast<BufferUsage>(GRALLOC_USAGE_SW_WRITE_OFTEN);
            h.overrideDataSpace = s.dataSpace;
            h.maxBuffers = 3;
            out->push_back(std::move(h));
        }
        return ScopedAStatus::ok();
    }
    ScopedAStatus configureStreamsV2(const StreamConfiguration& c, ConfigureStreamsRet* out) override {
        return configureStreams(c, &out->halStreams);
    }
    ScopedAStatus constructDefaultRequestSettings(RequestTemplate t, CameraMetadata* out) override {
        return defaultSettings(camera_.sensor(), t, out);
    }
    ScopedAStatus getCaptureRequestMetadataQueue(Queue*) override { return ScopedAStatus::ok(); }
    ScopedAStatus getCaptureResultMetadataQueue(Queue*) override { return ScopedAStatus::ok(); }
    ScopedAStatus flush() override { std::lock_guard guard(lock_); return ScopedAStatus::ok(); }
    ScopedAStatus signalStreamFlush(const std::vector<int32_t>&, int32_t) override { return flush(); }
    ScopedAStatus repeatingRequestEnd(int32_t, const std::vector<int32_t>&) override {
        return ScopedAStatus::ok();
    }
    ScopedAStatus switchToOffline(const std::vector<int32_t>&, CameraOfflineSessionInfo*,
                                  std::shared_ptr<ICameraOfflineSession>*) override {
        return error(Status::OPERATION_NOT_SUPPORTED);
    }
    ScopedAStatus isReconfigurationRequired(const CameraMetadata& a, const CameraMetadata& b,
                                             bool* out) override {
        *out = a.metadata != b.metadata;
        return ScopedAStatus::ok();
    }
    ScopedAStatus processCaptureRequest(const std::vector<CaptureRequest>& requests,
            const std::vector<BufferCache>& removed, int32_t* count) override {
        std::lock_guard guard(lock_);
        *count = 0;
        if (closed_ || streams_.empty()) return error(Status::ILLEGAL_ARGUMENT);
        for (const auto& b : removed) outputs_.remove(b.streamId, b.bufferId);
        for (const auto& r : requests) {
            if (r.outputBuffers.empty() || r.fmqSettingsSize || r.inputBuffer.streamId != -1)
                return error(Status::ILLEGAL_ARGUMENT);
            for (const auto& b : r.outputBuffers)
                if (!streams_.count(b.streamId)) return error(Status::ILLEGAL_ARGUMENT);
            uint8_t trigger = ANDROID_CONTROL_AF_TRIGGER_IDLE;
            uint8_t aeTrigger = ANDROID_CONTROL_AE_PRECAPTURE_TRIGGER_IDLE;
            if (!r.settings.metadata.empty()) {
                auto* raw = reinterpret_cast<const camera_metadata_t*>(r.settings.metadata.data());
                size_t size = r.settings.metadata.size();
                if (validate_camera_metadata_structure(raw, &size) != 0)
                    return error(Status::ILLEGAL_ARGUMENT);
                camera_metadata_ro_entry_t ent{};
                if (!find_camera_metadata_ro_entry(raw, ANDROID_CONTROL_AE_PRECAPTURE_TRIGGER, &ent) && ent.count == 1)
                    aeTrigger = ent.data.u8[0];
                if (!find_camera_metadata_ro_entry(raw, ANDROID_CONTROL_AF_MODE, &ent) && ent.count == 1)
                    afMode_ = ent.data.u8[0];
                if (!find_camera_metadata_ro_entry(raw, ANDROID_CONTROL_AF_REGIONS, &ent) && ent.count == 5)
                    std::copy_n(ent.data.i32, 5, region_.begin());
                if (!find_camera_metadata_ro_entry(raw, ANDROID_CONTROL_AF_TRIGGER, &ent) && ent.count == 1)
                    trigger = ent.data.u8[0];
                if (!find_camera_metadata_ro_entry(raw, ANDROID_JPEG_ORIENTATION, &ent) && ent.count)
                    orientation_ = ent.data.i32[0];
                if (!find_camera_metadata_ro_entry(raw, ANDROID_JPEG_QUALITY, &ent) && ent.count)
                    quality_ = ent.data.u8[0];
            }
            if (aeTrigger && !camera_.triggerExposure(aeTrigger)) return error(Status::INTERNAL_ERROR);
            if (!camera_.setFocus(afMode_, region_, trigger) || !capture(r)) return error(Status::INTERNAL_ERROR);
            ++*count;
        }
        return ScopedAStatus::ok();
    }
  private:
    bool capture(const CaptureRequest& request) {
        std::vector<uint8_t> frame, jpeg;
        std::vector<uint8_t> still;
        bool needStill = false, needPreview = false;
        for (const auto& b : request.outputBuffers) {
            const auto& s = streams_.at(b.streamId);
            if (s.width == StillWidth) needStill = true;
            else needPreview = true;
        }
        if (!camera_.capture(needPreview ? &frame : nullptr, needStill ? &still : nullptr)) return false;
        timespec now{};
        clock_gettime(CLOCK_BOOTTIME, &now);
        int64_t timestamp = now.tv_sec * 1000000000LL + now.tv_nsec;
        ShutterMsg shutter{};
        shutter.frameNumber = request.frameNumber;
        shutter.timestamp = shutter.readoutTimestamp = timestamp;
        std::vector<NotifyMsg> messages;
        messages.push_back(NotifyMsg::make<NotifyMsg::shutter>(std::move(shutter)));
        if (!callback_->notify(messages).isOk()) return false;
        messages.clear();
        CaptureResult result{};
        result.frameNumber = request.frameNumber;
        result.partialResult = 1;
        result.inputBuffer.streamId = -1;
        auto* raw = allocate_camera_metadata(12, 96);
        if (!raw) return false;
        add_camera_metadata_entry(raw, ANDROID_SENSOR_TIMESTAMP, &timestamp, 1);
        uint8_t afState = camera_.focusState();
        uint8_t aeState = camera_.exposureStable() ? ANDROID_CONTROL_AE_STATE_CONVERGED : ANDROID_CONTROL_AE_STATE_SEARCHING;
        const uint8_t aeMode = ANDROID_CONTROL_AE_MODE_ON;
        const uint8_t awbMode = ANDROID_CONTROL_AWB_MODE_AUTO;
        const uint8_t controlMode = ANDROID_CONTROL_MODE_AUTO;
        add_camera_metadata_entry(raw, ANDROID_CONTROL_MODE, &controlMode, 1);
        add_camera_metadata_entry(raw, ANDROID_CONTROL_AE_MODE, &aeMode, 1);
        add_camera_metadata_entry(raw, ANDROID_CONTROL_AWB_MODE, &awbMode, 1);
        add_camera_metadata_entry(raw, ANDROID_CONTROL_AE_STATE, &aeState, 1);
        add_camera_metadata_entry(raw, ANDROID_CONTROL_AF_MODE, &afMode_, 1);
        add_camera_metadata_entry(raw, ANDROID_CONTROL_AF_STATE, &afState, 1);
        if (camera_.sensor() == Sensor::Main)
            add_camera_metadata_entry(raw, ANDROID_CONTROL_AF_REGIONS, region_.data(), region_.size());
        add_camera_metadata_entry(raw, ANDROID_JPEG_ORIENTATION, &orientation_, 1);
        add_camera_metadata_entry(raw, ANDROID_JPEG_QUALITY, &quality_, 1);
        pack(raw, &result.result);
        std::vector<uint8_t> vga;
        for (const auto& b : request.outputBuffers) {
            const auto& s = streams_.at(b.streamId);
            bool blob = s.format == PixelFormat::BLOB;
            const auto* pixels = s.width == StillWidth ? &still : &frame;
            if (s.width == 640 && camera_.previewWidth() == PreviewWidth) {
                if (vga.empty()) {
                    vga.resize(640 * 480 * 3 / 2);
                    if (libyuv::NV12Scale(frame.data(), PreviewWidth, frame.data() + PreviewWidth * PreviewHeight,
                                          PreviewWidth, PreviewWidth, PreviewHeight, vga.data(), 640,
                                          vga.data() + 640 * 480, 640, 640, 480, libyuv::kFilterBox)) return false;
                }
                pixels = &vga;
            }
            if (blob) encodeJpeg(*pixels, s.width, s.height, quality_, orientation_, jpeg);
            auto& out = result.outputBuffers.emplace_back();
            if (!outputs_.fill(b, s.format, s.width, s.height, s.bufferSize, blob ? jpeg : *pixels, out)) {
                ErrorMsg e{};
                e.frameNumber = request.frameNumber;
                e.errorStreamId = b.streamId;
                e.errorCode = ErrorCode::ERROR_BUFFER;
                messages.push_back(NotifyMsg::make<NotifyMsg::error>(std::move(e)));
            }
        }
        if (!messages.empty() && !callback_->notify(messages).isOk()) return false;
        std::vector<CaptureResult> results;
        results.push_back(std::move(result));
        return callback_->processCaptureResult(results).isOk();
    }
    std::mutex lock_;
    bool closed_ = false;
    HispCamera camera_;
    CameraOutput outputs_;
    std::map<int, Stream> streams_;
    std::shared_ptr<ICameraDeviceCallback> callback_;
    int32_t orientation_ = 0;
    uint8_t quality_ = 90;
    uint8_t afMode_ = ANDROID_CONTROL_AF_MODE_OFF;
    HispCamera::FocusRegion region_{};
};

ScopedAStatus openSession(Sensor sensor, const std::shared_ptr<ICameraDeviceCallback>& callback,
                          std::shared_ptr<ICameraDeviceSession>* out) {
    if (!out || !callback) return error(Status::ILLEGAL_ARGUMENT);
    auto session = ndk::SharedRefBase::make<Session>(callback);
    if (!session->start(sensor)) return error(Status::CAMERA_IN_USE);
    *out = session;
    return ScopedAStatus::ok();
}
}
