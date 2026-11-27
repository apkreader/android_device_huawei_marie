// Copyright (C) 2026 apkreader
// SPDX-License-Identifier: Apache-2.0

#define LOG_TAG "marie-audio-hal"

#include <dlfcn.h>
#include <signal.h>

#include <android/binder_process.h>
#include <hidl/HidlTransportSupport.h>
#include <hidl/LegacySupport.h>
#include <utils/Log.h>

using android::OK;
using android::hardware::configureRpcThreadpool;
using android::hardware::joinRpcThreadpool;
using android::hardware::registerPassthroughServiceImplementation;

static void registerBluetoothAudioAidl() {
    dlerror();
    void* handle = dlopen("android.hardware.bluetooth.audio-impl.so", RTLD_LAZY);
    if (!handle) {
        ALOGE("Failed to dlopen android.hardware.bluetooth.audio-impl.so: %s",
              dlerror() ?: "unknown error");
        return;
    }
    using FactoryFn = binder_status_t (*)();
    auto fn = reinterpret_cast<FactoryFn>(
            dlsym(handle, "createIBluetoothAudioProviderFactory"));
    if (!fn) {
        ALOGE("Failed to find createIBluetoothAudioProviderFactory: %s",
              dlerror() ?: "unknown error");
        return;
    }
    binder_status_t st = fn();
    if (st == STATUS_OK) {
        ALOGI("Registered AIDL IBluetoothAudioProviderFactory/default");
    } else {
        ALOGE("createIBluetoothAudioProviderFactory failed: %d", st);
    }
}

int main() {
    signal(SIGPIPE, SIG_IGN);

    ABinderProcess_setThreadPoolMaxThreadCount(4);
    ABinderProcess_startThreadPool();

    configureRpcThreadpool(16, true /* callerWillJoin */);

    if (registerPassthroughServiceImplementation(
                "android.hardware.audio@7.1::IDevicesFactory") != OK) {
        ALOGE("Failed to register android.hardware.audio@7.1::IDevicesFactory");
    }
    if (registerPassthroughServiceImplementation(
                "android.hardware.audio.effect@7.0::IEffectsFactory") != OK) {
        ALOGE("Failed to register android.hardware.audio.effect@7.0::IEffectsFactory");
    }

    registerBluetoothAudioAidl();

    joinRpcThreadpool();
    return 0;
}
