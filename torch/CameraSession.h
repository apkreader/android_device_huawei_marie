// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "HispCamera.h"
#include <aidl/android/hardware/camera/device/ICameraDeviceCallback.h>
#include <aidl/android/hardware/camera/device/ICameraDeviceSession.h>

namespace marie {
namespace device = aidl::android::hardware::camera::device;
bool supportsStreams(const device::StreamConfiguration& config, Sensor sensor);
ndk::ScopedAStatus defaultSettings(Sensor sensor, device::RequestTemplate type, device::CameraMetadata* out);
ndk::ScopedAStatus openSession(Sensor sensor, const std::shared_ptr<device::ICameraDeviceCallback>& callback,
                               std::shared_ptr<device::ICameraDeviceSession>* session);
}
