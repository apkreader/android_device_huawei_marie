// SPDX-License-Identifier: Apache-2.0
#include <dlfcn.h>
#include <cerrno>
#include <cstdint>
#include <string>

// EMUI's rild registers multiple private Huawei HALs from the same process.
// Redirect only its standard IRadio 1.1 instances so the 1.6 service can own slot1/slot2.
// Use the platform library's registration implementation in the original VNDK 28 namespace.
#define REGISTER_RADIO                                                                        \
    "_ZN7android8hardware5radio4V1_16IRadio17registerAsServiceERKNSt3__112basic_stringIcNS4_" \
    "11char_traitsIcEENS4_9allocatorIcEEEE"

extern "C" __attribute__((visibility("default"))) int32_t
registerRadio(void* radio, const std::string& name) asm(REGISTER_RADIO);

extern "C" int32_t registerRadio(void* radio, const std::string& name) {
    using Register = int32_t (*)(void*, const std::string&);
    static const auto platform = dlopen("android.hardware.radio@1.1.so", RTLD_NOW | RTLD_NOLOAD);
    static const auto original =
        platform ? reinterpret_cast<Register>(dlsym(platform, REGISTER_RADIO)) : nullptr;
    if (!original) return -ENOENT;
    if (name == "slot1") return original(radio, "balong1");
    if (name == "slot2") return original(radio, "balong2");
    return original(radio, name);
}
