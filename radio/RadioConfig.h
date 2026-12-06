// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <android/hardware/radio/config/1.3/IRadioConfig.h>
#include <android/hardware/radio/config/1.3/IRadioConfigResponse.h>
#include <array>
#include <functional>
#include <optional>

namespace cfg = android::hardware::radio::config;

class MarieRadioConfig final : public cfg::V1_3::IRadioConfig {
    using Error = V1_0::RadioError;
    using Slot = cfg::V1_0::SimSlotStatus;
    using Completion = std::function<void(Error)>;
    std::mutex mutex;
    sp<cfg::V1_0::IRadioConfigResponse> response;
    sp<cfg::V1_1::IRadioConfigResponse> response11;
    sp<cfg::V1_3::IRadioConfigResponse> response13;
    sp<cfg::V1_0::IRadioConfigIndication> indication;
    std::array<sp<V1_1::IRadio>, 2> radios;
    std::array<bool, 2> callbacksReady{};
    std::array<std::optional<Slot>, 2> slots;
    std::optional<unsigned> preferred;
    bool switching = false;
    // RILRequest uses nonnegative serials. Only one config switch runs at a time.
    static constexpr int32_t dataSerial = INT32_MIN;
    unsigned pendingSlot = 0;
    Completion pending;

    static V1_0::RadioResponseInfo info(int32_t serial, Error error = Error::NONE) {
        return {V1_0::RadioResponseType::SOLICITED, serial, error};
    }

    template <class T> sp<T> snapshot(const sp<T>& cb) {
        std::lock_guard lock(mutex);
        return cb;
    }

    void allow(unsigned slot, bool enabled, Completion done) {
        {
            std::unique_lock lock(mutex);
            if (!callbacksReady[slot]) {
                lock.unlock();
                return done(Error::RADIO_NOT_AVAILABLE);
            }
            pendingSlot = slot;
            pending = std::move(done);
        }
        auto sent = radios[slot]->setDataAllowed(dataSerial, enabled);
        if (!sent.isOk()) dataResponse(slot, info(dataSerial, Error::RADIO_NOT_AVAILABLE));
    }

  public:
    static sp<MarieRadioConfig> instance() {
        static const auto config = sp<MarieRadioConfig>::make();
        return config;
    }
    void bind(unsigned slot, const sp<V1_1::IRadio>& backend) { radios[slot] = backend; }
    void setRadioReady(unsigned slot, bool ready) {
        std::lock_guard lock(mutex);
        callbacksReady[slot] = ready;
    }

    void cardChanged(unsigned slot, const V1_5::CardStatus& card) {
        Slot value{};
        value.logicalSlotId = slot;
        value.slotState = cfg::V1_0::SlotState::ACTIVE;
        value.cardState = card.base.base.base.cardState;
        value.atr = card.base.base.atr;
        value.iccid = card.base.base.iccid;
        sp<cfg::V1_0::IRadioConfigIndication> cb;
        hidl_vec<Slot> all;
        {
            std::lock_guard lock(mutex);
            if (slots[slot] && *slots[slot] == value) return;
            slots[slot] = value;
            if (!slots[0] || !slots[1] || !indication) return;
            all = {*slots[0], *slots[1]};
            cb = indication;
        }
        (void)cb->simSlotsStatusChanged(V1_0::RadioIndicationType::UNSOLICITED, all).isOk();
    }

    Return<void> setResponseFunctions(const sp<cfg::V1_0::IRadioConfigResponse>& r,
                                      const sp<cfg::V1_0::IRadioConfigIndication>& i) override {
        auto r11 = cfg::V1_1::IRadioConfigResponse::castFrom(r);
        auto r13 = cfg::V1_3::IRadioConfigResponse::castFrom(r);
        if (!r11.isOk() || !r13.isOk())
            return android::hardware::Status::fromStatusT(android::DEAD_OBJECT);
        std::lock_guard lock(mutex);
        response = r;
        response11 = r11;
        response13 = r13;
        indication = i;
        return Void();
    }
    Return<void> getSimSlotsStatus(int32_t serial) override {
        sp<cfg::V1_0::IRadioConfigResponse> cb;
        hidl_vec<Slot> all;
        {
            std::lock_guard lock(mutex);
            cb = response;
            if (slots[0] && slots[1]) all = {*slots[0], *slots[1]};
        }
        if (!cb) return Void();
        return cb->getSimSlotsStatusResponse(
            info(serial, all.size() ? Error::NONE : Error::RADIO_NOT_AVAILABLE), all);
    }
    Return<void> setSimSlotsMapping(int32_t serial, const hidl_vec<uint32_t>& mapping) override {
        auto cb = snapshot(response);
        if (!cb) return Void();
        Error error = Error::INVALID_ARGUMENTS;
        if (mapping.size() == 2 && mapping[0] != mapping[1] && mapping[0] < 2 && mapping[1] < 2)
            error = mapping[0] == 0 ? Error::NONE : Error::REQUEST_NOT_SUPPORTED;
        return cb->setSimSlotsMappingResponse(info(serial, error));
    }
    Return<void> getPhoneCapability(int32_t serial) override {
        auto cb = snapshot(response11);
        if (!cb) return Void();
        cfg::V1_1::PhoneCapability caps{};
        caps.maxActiveData = 1;
        caps.maxActiveInternetData = 1;
        caps.logicalModemList = {{0}, {1}};
        return cb->getPhoneCapabilityResponse(info(serial), caps);
    }
    Return<void> getModemsConfig(int32_t serial) override {
        auto cb = snapshot(response11);
        if (!cb) return Void();
        return cb->getModemsConfigResponse(info(serial), {2});
    }
    Return<void> setModemsConfig(int32_t serial, const cfg::V1_1::ModemsConfig& config) override {
        auto cb = snapshot(response11);
        if (!cb) return Void();
        return cb->setModemsConfigResponse(info(serial, config.numOfLiveModems == 2
                                                            ? Error::NONE : Error::REQUEST_NOT_SUPPORTED));
    }
    Return<void> getHalDeviceCapabilities(int32_t serial) override {
        auto cb = snapshot(response13);
        if (!cb) return Void();
        // Balong is LTE-only and does not implement the optional 1.6 NR features.
        return cb->getHalDeviceCapabilitiesResponse(modern(info(serial)), true);
    }
    Return<void> setPreferredDataModem(int32_t serial, uint8_t modem) override {
        auto cb = snapshot(response11);
        if (!cb) return Void();
        if (modem >= radios.size())
            return cb->setPreferredDataModemResponse(info(serial, Error::INVALID_ARGUMENTS));
        std::optional<unsigned> previous;
        {
            std::unique_lock lock(mutex);
            if (switching) {
                lock.unlock();
                return cb->setPreferredDataModemResponse(info(serial, Error::INVALID_STATE));
            }
            switching = true;
            previous = preferred;
        }
        auto finish = [this, modem, serial, cb](Error error) {
            {
                std::lock_guard lock(mutex);
                if (error == Error::NONE) preferred = modem;
                switching = false;
            }
            (void)cb->setPreferredDataModemResponse(info(serial, error)).isOk();
        };
        if (!previous || *previous == modem) {
            allow(modem, true, finish);
        } else {
            allow(*previous, false, [this, previous, modem, finish](Error error) {
                if (error != Error::NONE) return finish(error);
                allow(modem, true, [this, previous, finish](Error attach) {
                    if (attach == Error::NONE) return finish(attach);
                    allow(*previous, true, [this, finish, attach](Error restore) {
                        if (restore != Error::NONE) {
                            std::lock_guard lock(mutex);
                            preferred.reset();
                        }
                        finish(attach);
                    });
                });
            });
        }
        return Void();
    }
    bool ownsAck(unsigned slot, int32_t serial) {
        std::lock_guard lock(mutex);
        return serial == dataSerial && slot == pendingSlot && pending;
    }
    bool dataResponse(unsigned slot, const V1_0::RadioResponseInfo& result) {
        Completion done;
        {
            std::lock_guard lock(mutex);
            if (result.serial != dataSerial || slot != pendingSlot || !pending) return false;
            if (result.type == V1_0::RadioResponseType::SOLICITED_ACK) return true;
            done = std::move(pending);
            pending = {};
        }
        if (result.type == V1_0::RadioResponseType::SOLICITED_ACK_EXP)
            (void)radios[slot]->responseAcknowledgement().isOk();
        done(result.error);
        return true;
    }
};
