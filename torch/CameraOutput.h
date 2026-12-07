// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <android/hardware/graphics/mapper/IMapper.h>
#include <aidl/android/hardware/camera/device/StreamBuffer.h>
#include <aidl/android/hardware/graphics/common/PixelFormat.h>
#include <map>
#include <vector>

namespace marie {
class CameraOutput {
  public:
    ~CameraOutput();
    void clear();
    void remove(int stream, int64_t buffer);
    bool fill(const aidl::android::hardware::camera::device::StreamBuffer& request,
              aidl::android::hardware::graphics::common::PixelFormat format,
              int width, int height, size_t blobCapacity, const std::vector<uint8_t>& bytes,
              aidl::android::hardware::camera::device::StreamBuffer& result);
  private:
    AIMapper* mapper_ = nullptr;
    std::map<std::pair<int, int64_t>, buffer_handle_t> buffers_;
};
}
