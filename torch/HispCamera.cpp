// SPDX-License-Identifier: Apache-2.0
#include "HispCamera.h"

#include <linux/kirin710-isp.h>
#include <libyuv/scale.h>
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <dlfcn.h>
#include <fcntl.h>
#include <poll.h>
#include <string>
#include <sys/file.h>
#include <sys/ioctl.h>
#include <unistd.h>

namespace marie {
namespace {
constexpr uint32_t MiB = 1U << 20;
struct Module {
    uint32_t id, bus;
    const char *model, *tuning;
};
constexpr Module modules[] = {
    {0, 0, "IMX582MAR", "imx582mar"},
    {1, 1, "IMX616MAR", "imx616mar"},
    {5, 2, "HI846MAR", "hi846mar"},
    {3, 1, "GC2375MAR", "gc2375mar"},
};
struct Packet {
    uint32_t size, api, id, hash;
    std::array<uint32_t, 118> data;
};
static_assert(sizeof(Packet) == 488);

int openNamed(const char* type, const char* prefix, const char* name) {
    for (int i = 0; i < 64; ++i) {
        std::string node = prefix + std::to_string(i);
        std::string path = std::string("/sys/class/") + type + "/" + node + "/name";
        FILE* file = fopen(path.c_str(), "re");
        if (!file) continue;
        char value[64] = {};
        bool match = fgets(value, sizeof(value), file) && std::string(value) == std::string(name) + "\n";
        fclose(file);
        if (match) {
            std::string device = "/dev/" + node;
            // ueventd creates the character node after the sysfs device appears.
            for (int attempt = 0; attempt < 50; ++attempt) {
                int fd = open(device.c_str(), O_RDWR | O_CLOEXEC);
                if (fd >= 0 || errno != ENOENT) return fd;
                usleep(10000);
            }
            return -1;
        }
    }
    return -1;
}

bool loadProfile(const Module& mod, std::string maker, std::vector<uint8_t>& bytes) {
    for (char& ch : maker) {
        if (ch < 'A' || ch > 'Z') return false;
        ch += 'a' - 'A';
    }
    const std::string path = std::string("/odm/lib64/hwcam/pq.kirin710.mar.") + mod.tuning + ".so";
    void* lib = dlopen(path.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (!lib) return false;
    auto size = reinterpret_cast<int (*)()>(dlsym(lib, "getPqSettingSize"));
    auto get = reinterpret_cast<void (*)(const char*, char*, const char*, void*, int)>(
            dlsym(lib, "getPqSetting"));
    int n = size ? size() : 0;
    char scene[256] = {};
    if (get && n > 0 && n <= int(2 * MiB)) {
        bytes.resize(n);
        get("pq_preview", scene, maker.c_str(), bytes.data(), n);
    }
    dlclose(lib);
    return !bytes.empty() && strncmp(scene, "pq_preview", sizeof(scene)) == 0;
}
} // namespace

HispCamera::~HispCamera() { stop(); }

bool HispCamera::request(uint32_t api, const Payload& data, Payload& result) {
    Packet tx{sizeof(Packet), api, ++id_, 0, data};
    if (TEMP_FAILURE_RETRY(write(endpoint_, &tx, sizeof(tx))) != sizeof(tx)) return false;
    using namespace std::chrono;
    auto deadline = steady_clock::now() + seconds(4);
    for (;;) {
        auto ms = duration_cast<milliseconds>(deadline - steady_clock::now()).count();
        if (ms <= 0) return false;
        pollfd fd{endpoint_, POLLIN, 0};
        if (poll(&fd, 1, ms) < 0 && errno == EINTR) continue;
        if (!(fd.revents & POLLIN)) return false;
        Packet rx{};
        if (TEMP_FAILURE_RETRY(read(endpoint_, &rx, sizeof(rx))) != 464) return false;
        if (rx.api == 0x3000) continue; // Asynchronous ISP event.
        if (rx.id != tx.id || rx.api != api + 0x1000) return false;
        result = rx.data;
        return true;
    }
}

bool HispCamera::start(Sensor sensor) {
    if (isp_ >= 0 || static_cast<unsigned>(sensor) >= std::size(modules)) return false;
    sensor_ = sensor;
    isp_ = openNamed("video4linux", "v4l-subdev", "hisp120");
    if (isp_ < 0) return false;
    if (!flock(isp_, LOCK_EX | LOCK_NB)) {
        const auto& mod = modules[static_cast<unsigned>(sensor)];
        kirin710_isp_sensor selected{};
        snprintf(selected.model, sizeof(selected.model), "%s", mod.model);
        for (int attempt = 0; attempt < 50; ++attempt) {
            endpoint_ = open("/dev/rpmsg-hisi0", O_RDWR | O_CLOEXEC);
            if (endpoint_ >= 0 || errno != ENOENT) break;
            usleep(10000);
        }
        if (endpoint_ >= 0 && !ioctl(isp_, KIRIN710_ISP_SELECT_SENSOR, &selected) && configure())
            return true;
    }
    stop();
    return false;
}

bool HispCamera::configure() {
    const auto& m = modules[static_cast<unsigned>(sensor_)];
    Payload tx{m.id, m.bus, m.bus}, rx{};
    strcpy(reinterpret_cast<char*>(&tx[3]), "MAR");
    strcpy(reinterpret_cast<char*>(&tx[11]), m.model);
    if (!request(0x1000, tx, rx) || rx[18]) return false;
    const char* matched = reinterpret_cast<const char*>(&rx[9]);
    std::string name(matched, strnlen(matched, 32));
    std::string prefix = std::string(m.model) + "_";
    if (name.size() >= 32 || name.compare(0, prefix.size(), prefix)) return false;
    std::vector<uint8_t> bytes;
    if (!loadProfile(m, name.substr(prefix.size()), bytes)) return false;
    kirin710_isp_calibration p{};
    p.data = reinterpret_cast<uintptr_t>(bytes.data());
    p.length = bytes.size();
    if (ioctl(isp_, KIRIN710_ISP_SET_CALIBRATION, &p)) return false;
    pool_ = p.pool_addr;
    poolSize_ = p.pool_size;
    profile_ = p.isp_addr;
    profileSize_ = p.length;
    if (poolSize_ < 128 * MiB) return false;
    tx = {pool_, poolSize_, 7};
    if (!request(0x101f, tx, rx) || rx[0]) return false;
    pooled_ = true;
    tx = {m.id, 3};
    constexpr uint32_t offsets[] = {0, 16, 48}, sizes[] = {16, 32, 64};
    for (unsigned i = 0; i < 3; ++i) {
        auto* region = &tx[2 + 4*i];
        region[0] = region[1] = pool_ + offsets[i] * MiB;
        region[2] = sizes[i] * MiB;
        region[3] = i;
    }
    if (!request(0x1007, tx, rx) || rx[1]) return false;
    mapped_ = true;
    const uint32_t otp = pool_ + KIRIN710_ISP_OUTPUT_OFFSET;
    tx = {m.id, m.bus, m.bus};
    strcpy(reinterpret_cast<char*>(&tx[3]), name.c_str());
    tx[11] = otp;
    tx[12] = 65536;
    if (!request(0x1004, tx, rx) || rx[9] != otp || !rx[10] || rx[10] > tx[12] || rx[11]) return false;
    tx[11] = tx[12] = 0;
    strcpy(reinterpret_cast<char*>(&tx[11]), "MAR");
    tx[19] = otp;
    tx[20] = profile_;
    tx[21] = profileSize_;
    if (!request(0x1001, tx, rx) || rx[0] != m.id ||
        strncmp(reinterpret_cast<char*>(&rx[1]), name.c_str(), 32)) return false;
    acquired_ = true;
    tx = {m.id};
    strcpy(reinterpret_cast<char*>(&tx[2]), "pq_preview");
    tx[66] = profile_;
    tx[67] = profileSize_;
    if (!request(0x1027, tx, rx) || rx[4]) return false;
    tx = {m.id, 100, 0, m.id, 0, 0, 0, m.id}; // Single-camera use-case initialization.
    if (!request(0x1010, tx, rx) || rx[2]) return false;
    return true;
}

bool HispCamera::configurePreview(bool highResolution) {
    if (!acquired_ || (highResolution && !supportsLargeStill(sensor_))) return false;
    if (streaming_ && highPreview_ == highResolution) return true;
    const auto& m = modules[static_cast<unsigned>(sensor_)];
    Payload tx{}, rx{};
    if (streaming_) {
        if (!request(0x101c, {m.id}, rx) || rx[1]) return false;
        streaming_ = false;
    }
    const bool largeStill = supportsLargeStill(sensor_);
    tx = {m.id, 0, largeStill ? 2U : 1U};
    auto* preview = &tx[15]; // BO_YUV_PRE, stream slot 2.
    preview[0] = 1;
    preview[1] = preview[3] = highResolution ? PreviewWidth : 640;
    preview[2] = highResolution ? PreviewHeight : 480;
    preview[4] = 5; // NV12
    if (largeStill) {
        auto* still = preview + 6;
        still[0] = 1;
        still[1] = still[3] = StillWidth;
        still[2] = StillHeight;
        still[4] = 5;
    }
    if (!request(0x1003, tx, rx) || rx[1] || !rx[2] || !rx[3]) return false;
    if (!request(0x101b, {m.id}, rx) || rx[1]) return false;
    highPreview_ = highResolution;
    streaming_ = true;
    return true;
}

bool HispCamera::setFocus(uint8_t mode, const FocusRegion& region, uint8_t trigger) {
    if (sensor_ != Sensor::Main) return mode == 0;
    const uint32_t id = modules[static_cast<unsigned>(sensor_)].id;
    auto apply = [&](const Payload& cmd) {
        Payload ack{};
        return request(0x1010, cmd, ack) && ack[0] == id && ack[1] == cmd[1] && !ack[2];
    };
    if (mode != focusMode_) {
        if (!apply({id, 16, mode})) return false;
        focusMode_ = mode;
    }
    if (region != focusRegion_) {
        Payload cmd{id, 17};
        std::copy(region.begin(), region.end(), cmd.begin() + 2);
        if (!apply(cmd)) return false;
        focusRegion_ = region;
    }
    return !trigger || apply({id, 18, trigger, ++focusTriggerId_});
}

bool HispCamera::triggerExposure(uint8_t trigger) {
    Payload ack{};
    const uint32_t id = modules[static_cast<unsigned>(sensor_)].id;
    return request(0x1010, {id, 15, trigger}, ack) && ack[0] == id && ack[1] == 15 && !ack[2];
}

bool HispCamera::capture(std::vector<uint8_t>* preview, std::vector<uint8_t>* still) {
    if ((!preview && !still) || (still && !supportsLargeStill(sensor_))) return false;
    if (!streaming_ && !configurePreview(false)) return false;
    const auto& m = modules[static_cast<unsigned>(sensor_)];
    const uint32_t number = ++frame_;
    // Each synchronous request completes before its output storage is reused.
    uint32_t base = pool_ + KIRIN710_ISP_OUTPUT_OFFSET;
    const unsigned previewBytes = previewWidth() * previewHeight() * 3 / 2;
    constexpr unsigned stillBytes = StillWidth * StillHeight * 3 / 2;
    constexpr unsigned previewOffset = MiB, stillOffset = MiB;
    static_assert(previewOffset + PreviewWidth * PreviewHeight * 3 / 2 <= 13 * MiB);
    static_assert(stillOffset + stillBytes <= 13 * MiB);
    // The MAR firmware stalls on a combined preview + still target mask.
    // Derive both outputs from the still frame when Camera2 requests both.
    const unsigned mask = still ? 8U : 4U;
    Payload tx{m.id, 1, mask, number}, rx{};
    if (still) tx[7] = base + stillOffset;
    else tx[6] = base + previewOffset;
    tx[15] = base + 13 * MiB;
    if (!request(0x1005, tx, rx) || rx[0] != m.id || rx[2] != mask || rx[3] != number) return false;
    auto readOutput = [&](std::vector<uint8_t>& data, unsigned offset, unsigned size) {
        data.resize(size);
        kirin710_isp_output out{reinterpret_cast<uintptr_t>(data.data()), offset, size};
        return ioctl(isp_, KIRIN710_ISP_READ_OUTPUT, &out) == 0;
    };
    // HISP120 frame metadata: ae_md_t starts at 0x40 with the AEC stable flag.
    // At 0x1c8 af_md_t starts with the update flag, Android AF state and AF mode.
    uint8_t meta[0x1cb]{};
    kirin710_isp_output info{reinterpret_cast<uintptr_t>(meta), 13 * MiB, sizeof(meta)};
    if (ioctl(isp_, KIRIN710_ISP_READ_OUTPUT, &info)) return false;
    exposureStable_ = meta[0x40] == 1;
    if (sensor_ == Sensor::Main && meta[0x1c9] <= 6) focusState_ = meta[0x1c9];
    if (!still) return readOutput(*preview, previewOffset, previewBytes);
    if (!readOutput(*still, stillOffset, stillBytes)) return false;
    if (!preview) return true;
    preview->resize(previewBytes);
    return libyuv::NV12Scale(still->data(), StillWidth, still->data() + StillWidth * StillHeight,
                             StillWidth, StillWidth, StillHeight, preview->data(), previewWidth(),
                             preview->data() + previewWidth() * previewHeight(), previewWidth(),
                             previewWidth(), previewHeight(), libyuv::kFilterBox) == 0;
}

void HispCamera::stop() {
    const auto id = modules[static_cast<unsigned>(sensor_)].id;
    Payload rx{};
    if (streaming_) request(0x101c, {id}, rx);
    if (acquired_) request(0x1002, {id}, rx);
    if (mapped_) request(0x1008, {id, pool_}, rx);
    if (pooled_) request(0x1020, {pool_, poolSize_, 7}, rx);
    if (endpoint_ >= 0) {
        // Ask the HISP120 firmware to enter idle before the kernel gates its power.
        request(0x1021, {}, rx);
        close(endpoint_);
    }
    if (isp_ >= 0) close(isp_);
    isp_ = endpoint_ = -1;
    streaming_ = acquired_ = mapped_ = pooled_ = false;
    frame_ = id_ = 0;
    focusMode_ = -1;
    focusState_ = focusTriggerId_ = 0;
    focusRegion_ = {};
}
} // namespace marie
