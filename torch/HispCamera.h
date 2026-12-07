// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <array>
#include <cstdint>
#include <vector>

namespace marie {

enum class Sensor { Main, Front, Wide, Depth };

inline constexpr int StillWidth = 3264, StillHeight = 2448;
inline constexpr int PreviewWidth = 1280, PreviewHeight = 960;
constexpr bool supportsLargeStill(Sensor sensor) { return sensor != Sensor::Depth; }

// Each instance owns one ISP session.
class HispCamera {
  public:
    HispCamera() = default;
    ~HispCamera();
    HispCamera(const HispCamera&) = delete;
    HispCamera& operator=(const HispCamera&) = delete;
    bool start(Sensor sensor);
    bool configurePreview(bool highResolution);
    int previewWidth() const { return highPreview_ ? PreviewWidth : 640; }
    int previewHeight() const { return highPreview_ ? PreviewHeight : 480; }
    bool capture(std::vector<uint8_t>* preview, std::vector<uint8_t>* still);
    Sensor sensor() const { return sensor_; }
    using FocusRegion = std::array<int32_t, 5>;
    bool setFocus(uint8_t mode, const FocusRegion& region, uint8_t trigger);
    uint8_t focusState() const { return focusState_; }
    bool triggerExposure(uint8_t trigger);
    bool exposureStable() const { return exposureStable_; }
    void stop();

  private:
    using Payload = std::array<uint32_t, 118>;
    bool request(uint32_t api, const Payload& data, Payload& result);
    bool configure();
    int isp_ = -1;
    int endpoint_ = -1;
    Sensor sensor_ = Sensor::Main;
    uint32_t pool_ = 0, poolSize_ = 0, profile_ = 0, profileSize_ = 0;
    uint32_t id_ = 0, frame_ = 0;
    uint32_t focusTriggerId_ = 0;
    int focusMode_ = -1;
    FocusRegion focusRegion_{};
    uint8_t focusState_ = 0;
    bool exposureStable_ = false;
    bool highPreview_ = false;
    bool pooled_ = false, mapped_ = false, acquired_ = false, streaming_ = false;
};

} // namespace marie
