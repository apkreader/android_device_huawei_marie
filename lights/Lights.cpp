// Copyright (C) 2026 apkreader
// SPDX-License-Identifier: Apache-2.0

#define LOG_TAG "lights.marie"

#include <aidl/android/hardware/light/BnLights.h>
#include <android/binder_manager.h>
#include <android/binder_process.h>
#include <log/log.h>

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <mutex>
#include <string>
#include <unistd.h>

using aidl::android::hardware::light::BnLights;
using aidl::android::hardware::light::HwLight;
using aidl::android::hardware::light::HwLightState;
using aidl::android::hardware::light::LightType;

namespace {

constexpr char kBacklight[] = "/sys/class/leds/lcd_backlight0/brightness";
constexpr char kMaxBacklight[] = "/sys/class/leds/lcd_backlight0/max_brightness";

bool WriteStringToPath(const std::string& content, const char* path) {
    const int fd = open(path, O_WRONLY | O_CLOEXEC);
    if (fd < 0) {
        return false;
    }
    const ssize_t written = TEMP_FAILURE_RETRY(write(fd, content.data(), content.size()));
    const int saved_errno = errno;
    close(fd);
    errno = saved_errno;
    return written == static_cast<ssize_t>(content.size());
}

bool ReadMaxBrightness(const char* path, int* out) {
    FILE* fp = fopen(path, "re");
    if (!fp) {
        return false;
    }
    int value = 0;
    const int scanned = fscanf(fp, "%d", &value);
    fclose(fp);
    if (scanned != 1 || value < 1 || value > 65535) {
        return false;
    }
    *out = value;
    return true;
}

class Lights final : public BnLights {
public:
    explicit Lights(int maximum) : mMaximum(maximum) {}

    ndk::ScopedAStatus getLights(std::vector<HwLight>* lights) override {
        HwLight backlight;
        backlight.id = 0;
        backlight.ordinal = 0;
        backlight.type = LightType::BACKLIGHT;
        *lights = {backlight};
        return ndk::ScopedAStatus::ok();
    }

    ndk::ScopedAStatus setLightState(int32_t id, const HwLightState& state) override {
        if (id != 0) {
            return ndk::ScopedAStatus::fromExceptionCode(EX_UNSUPPORTED_OPERATION);
        }

        const uint32_t color = static_cast<uint32_t>(state.color);
        const uint32_t red = (color >> 16) & 0xff;
        const uint32_t green = (color >> 8) & 0xff;
        const uint32_t blue = color & 0xff;
        const uint32_t brightness = (77 * red + 150 * green + 29 * blue) >> 8;
        const uint32_t level = brightness * static_cast<uint32_t>(mMaximum) / 255;

        std::lock_guard lock(mMutex);
        if (!WriteStringToPath(std::to_string(level) + "\n", kBacklight)) {
            const int error = errno;
            ALOGE("Failed to set backlight: %s", strerror(error));
            return ndk::ScopedAStatus::fromServiceSpecificError(error);
        }
        return ndk::ScopedAStatus::ok();
    }

private:
    const int mMaximum;
    std::mutex mMutex;
};

}  // namespace

int main() {
    int maximum = 0;
    if (!ReadMaxBrightness(kMaxBacklight, &maximum)) {
        ALOGE("Failed to read the backlight range");
        return EXIT_FAILURE;
    }

    ABinderProcess_setThreadPoolMaxThreadCount(0);
    auto lights = ndk::SharedRefBase::make<Lights>(maximum);
    const std::string instance = std::string(Lights::descriptor) + "/default";
    const binder_status_t status = AServiceManager_addService(lights->asBinder().get(), instance.c_str());
    if (status != STATUS_OK) {
        ALOGE("Failed to register %s: %d", instance.c_str(), status);
        return EXIT_FAILURE;
    }
    ABinderProcess_joinThreadPool();
    return EXIT_FAILURE;
}
