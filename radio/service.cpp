// SPDX-License-Identifier: Apache-2.0
#include <android/hardware/radio/1.6/IRadio.h>
#include <android/hardware/radio/1.6/IRadioResponse.h>
#include <android/hardware/radio/1.6/IRadioIndication.h>
#include <hidl/HidlTransportSupport.h>
#include <log/log.h>
#include <cstdio>
#include <atomic>
#include <unistd.h>
#include "utils.h"
#include <mutex>
#include <string>

using namespace android::hardware::radio;
using android::sp;
using android::hardware::hidl_array;
using android::hardware::hidl_bitfield;
using android::hardware::hidl_string;
using android::hardware::hidl_vec;
using android::hardware::Return;
using android::hardware::Void;

#include "Conversions.h"
#include "RadioConfig.h"
#include "Radio.h"

class BackendDeath final : public android::hardware::hidl_death_recipient {
    void serviceDied(uint64_t, const android::wp<android::hidl::base::V1_0::IBase>&) override {
        // init restarts the pair together, dropping any callbacks owned by the dead backend.
        _exit(1);
    }
};

int main(int argc, char** argv) {
    const bool probe = argc == 2 && std::string(argv[1]) == "--probe";
    if (argc != 1 && !probe) return 2;
    android::hardware::configureRpcThreadpool(4, true);
    sp<BackendDeath> death = sp<BackendDeath>::make();
    for (unsigned slot = 1; slot <= 2; ++slot) {
        const auto publicName = "slot" + std::to_string(slot);
        const auto backendName = probe ? publicName : "balong" + std::to_string(slot);
        auto backend = V1_1::IRadio::getService(backendName);
        if (!backend) return 1;
        MarieRadioConfig::instance()->bind(slot - 1, backend);
        sp<MarieRadio> radio = sp<MarieRadio>::make(backend, slot - 1);
        if (probe) {
            if (!radio->ping().isOk() || !backend->ping().isOk()) return 1;
            std::printf("%s: %s -> %s\n", publicName.c_str(), V1_6::IRadio::descriptor,
                        V1_1::IRadio::descriptor);
            continue;
        }
        auto linked = backend->linkToDeath(death, slot);
        if (!linked.isOk() || !linked || radio->registerAsService(publicName) != android::OK)
            return 1;
    }
    if (!probe) {
        if (MarieRadioConfig::instance()->registerAsService("default") != android::OK) return 1;
        android::hardware::joinRpcThreadpool();
    }
    return 0;
}
