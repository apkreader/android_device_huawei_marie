// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <map>

enum class Request {
    Legacy,
    setRadioPower_1_5,
    setRadioPower_1_6,
    getCurrentCalls_1_6,
    getVoiceRegistrationState_1_5,
    getVoiceRegistrationState_1_6,
    getDataRegistrationState_1_5,
    getDataRegistrationState_1_6,
    getSignalStrength_1_6,
    sendSms_1_6,
    sendSmsExpectMore_1_6,
    sendCdmaSms_1_6,
    setSimCardPower_1_6,
    getDataCallList_1_6,
    setIndicationFilter_1_2,
    setIndicationFilter_1_5,
    deactivateDataCall_1_2,
    setNetworkSelectionModeManual_1_5,
    setupDataCall_1_6,
    setupDataCall_1_2,
    setInitialAttachApn_1_4,
    setInitialAttachApn_1_5,
    setDataProfile_1_4,
    setDataProfile_1_5,
    getPreferredNetworkTypeBitmap,
    getAllowedNetworkTypesBitmap,
    setPreferredNetworkTypeBitmap,
    setAllowedNetworkTypesBitmap,
    getCellInfoList_1_6,
};

class Response final : public V1_1::IRadioResponse {
   public:
    Response(const sp<V1_6::IRadioResponse>& client, unsigned slot, const sp<V1_1::IRadio>& radio)
        : client(client), slot(slot), radio(radio) {}
    const sp<V1_6::IRadioResponse> client;
    [[maybe_unused]] const unsigned slot;
    std::atomic<bool> roaming{false};
    std::mutex mutex;
    android::wp<V1_1::IRadio> radio;
    std::map<int32_t, V1_5::CardStatus> pendingIccid;
    std::map<int32_t, Request> requests;
    void remember(int32_t serial, Request request) {
        std::lock_guard lock(mutex);
        requests[serial] = request;
    }
    Request take(int32_t serial) {
        std::lock_guard lock(mutex);
        auto it = requests.find(serial);
        if (it == requests.end()) return Request::Legacy;
        auto request = it->second;
        requests.erase(it);
        return request;
    }
    Return<void> getIccCardStatusResponse(const V1_0::RadioResponseInfo& info,
                                          const V1_0::CardStatus& cardStatus) override {
        auto card = modern(cardStatus, slot);
        auto backend = radio.promote();
        if (!backend || info.error != V1_0::RadioError::NONE ||
            cardStatus.cardState != V1_0::CardState::PRESENT ||
            info.type == V1_0::RadioResponseType::SOLICITED_ACK) {
            if (info.error == V1_0::RadioError::NONE &&
                info.type != V1_0::RadioResponseType::SOLICITED_ACK)
                MarieRadioConfig::instance()->cardChanged(slot, card);
            return client->getIccCardStatusResponse_1_5(info, card);
        }

        // HIDL 1.1 omits the ICCID. Read EF_ICCID from the master file before
        // publishing the card, including while its application is PIN-locked.
        V1_0::IccIo io{};
        io.command = 0xb0;  // READ BINARY
        io.fileId = 0x2fe2;
        io.path = "3F00";
        io.p3 = 10;
        {
            std::lock_guard lock(mutex);
            pendingIccid[info.serial] = card;
        }
        auto dispatched = backend->iccIOForApp(info.serial, io);
        if (dispatched.isOk()) {
            if (info.type == V1_0::RadioResponseType::SOLICITED_ACK_EXP)
                return backend->responseAcknowledgement();
            return Void();
        }
        {
            std::lock_guard lock(mutex);
            pendingIccid.erase(info.serial);
        }
        return client->getIccCardStatusResponse_1_5(info, card);
    }

    Return<void> supplyIccPinForAppResponse(const V1_0::RadioResponseInfo& info,
                                            int32_t remainingRetries) override {
        return client->supplyIccPinForAppResponse(info, remainingRetries);
    }

    Return<void> supplyIccPukForAppResponse(const V1_0::RadioResponseInfo& info,
                                            int32_t remainingRetries) override {
        return client->supplyIccPukForAppResponse(info, remainingRetries);
    }

    Return<void> supplyIccPin2ForAppResponse(const V1_0::RadioResponseInfo& info,
                                             int32_t remainingRetries) override {
        return client->supplyIccPin2ForAppResponse(info, remainingRetries);
    }

    Return<void> supplyIccPuk2ForAppResponse(const V1_0::RadioResponseInfo& info,
                                             int32_t remainingRetries) override {
        return client->supplyIccPuk2ForAppResponse(info, remainingRetries);
    }

    Return<void> changeIccPinForAppResponse(const V1_0::RadioResponseInfo& info,
                                            int32_t remainingRetries) override {
        return client->changeIccPinForAppResponse(info, remainingRetries);
    }

    Return<void> changeIccPin2ForAppResponse(const V1_0::RadioResponseInfo& info,
                                             int32_t remainingRetries) override {
        return client->changeIccPin2ForAppResponse(info, remainingRetries);
    }

    Return<void> supplyNetworkDepersonalizationResponse(const V1_0::RadioResponseInfo& info,
                                                        int32_t remainingRetries) override {
        return client->supplyNetworkDepersonalizationResponse(info, remainingRetries);
    }

    Return<void> getCurrentCallsResponse(const V1_0::RadioResponseInfo& info,
                                         const hidl_vec<V1_0::Call>& calls) override {
        switch (take(info.serial)) {
            case Request::getCurrentCalls_1_6:
                return client->getCurrentCallsResponse_1_6(
                    modern(info), convertList<V1_6::Call>(calls, [](const auto& c) {
                        V1_6::Call out{};
                        out.base.base = c;
                        return out;
                    }));
            default:
                break;
        }
        return client->getCurrentCallsResponse(info, calls);
    }

    Return<void> dialResponse(const V1_0::RadioResponseInfo& info) override {
        return client->dialResponse(info);
    }

    Return<void> getIMSIForAppResponse(const V1_0::RadioResponseInfo& info,
                                       const hidl_string& imsi) override {
        return client->getIMSIForAppResponse(info, imsi);
    }

    Return<void> hangupConnectionResponse(const V1_0::RadioResponseInfo& info) override {
        return client->hangupConnectionResponse(info);
    }

    Return<void> hangupWaitingOrBackgroundResponse(const V1_0::RadioResponseInfo& info) override {
        return client->hangupWaitingOrBackgroundResponse(info);
    }

    Return<void> hangupForegroundResumeBackgroundResponse(
        const V1_0::RadioResponseInfo& info) override {
        return client->hangupForegroundResumeBackgroundResponse(info);
    }

    Return<void> switchWaitingOrHoldingAndActiveResponse(
        const V1_0::RadioResponseInfo& info) override {
        return client->switchWaitingOrHoldingAndActiveResponse(info);
    }

    Return<void> conferenceResponse(const V1_0::RadioResponseInfo& info) override {
        return client->conferenceResponse(info);
    }

    Return<void> rejectCallResponse(const V1_0::RadioResponseInfo& info) override {
        return client->rejectCallResponse(info);
    }

    Return<void> getLastCallFailCauseResponse(
        const V1_0::RadioResponseInfo& info,
        const V1_0::LastCallFailCauseInfo& failCauseinfo) override {
        return client->getLastCallFailCauseResponse(info, failCauseinfo);
    }

    Return<void> getSignalStrengthResponse(const V1_0::RadioResponseInfo& info,
                                           const V1_0::SignalStrength& sigStrength) override {
        switch (take(info.serial)) {
            case Request::getSignalStrength_1_6:
                return client->getSignalStrengthResponse_1_6(modern(info), modern(sigStrength));
            default:
                break;
        }
        return client->getSignalStrengthResponse(info, sigStrength);
    }

    Return<void> getVoiceRegistrationStateResponse(
        const V1_0::RadioResponseInfo& info,
        const V1_0::VoiceRegStateResult& voiceRegResponse) override {
        switch (take(info.serial)) {
            case Request::getVoiceRegistrationState_1_5:
                return client->getVoiceRegistrationStateResponse_1_5(
                    info, registration<V1_5::RegStateResult>(voiceRegResponse,
                                                             voiceRegResponse.reasonForDenial));
            case Request::getVoiceRegistrationState_1_6:
                return client->getVoiceRegistrationStateResponse_1_6(
                    modern(info), registration<V1_6::RegStateResult>(
                                      voiceRegResponse, voiceRegResponse.reasonForDenial));
            default:
                break;
        }
        return client->getVoiceRegistrationStateResponse(info, voiceRegResponse);
    }

    Return<void> getDataRegistrationStateResponse(
        const V1_0::RadioResponseInfo& info,
        const V1_0::DataRegStateResult& dataRegResponse) override {
        if (info.error == V1_0::RadioError::NONE)
            roaming = dataRegResponse.regState == V1_0::RegState::REG_ROAMING;
        switch (take(info.serial)) {
            case Request::getDataRegistrationState_1_5:
                return client->getDataRegistrationStateResponse_1_5(
                    info, registration<V1_5::RegStateResult>(dataRegResponse,
                                                             dataRegResponse.reasonDataDenied));
            case Request::getDataRegistrationState_1_6:
                return client->getDataRegistrationStateResponse_1_6(
                    modern(info), registration<V1_6::RegStateResult>(
                                      dataRegResponse, dataRegResponse.reasonDataDenied));
            default:
                break;
        }
        return client->getDataRegistrationStateResponse(info, dataRegResponse);
    }

    Return<void> getOperatorResponse(const V1_0::RadioResponseInfo& info,
                                     const hidl_string& longName, const hidl_string& shortName,
                                     const hidl_string& numeric) override {
        return client->getOperatorResponse(info, longName, shortName, numeric);
    }

    Return<void> setRadioPowerResponse(const V1_0::RadioResponseInfo& info) override {
        switch (take(info.serial)) {
            case Request::setRadioPower_1_5:
                return client->setRadioPowerResponse_1_5(info);
            case Request::setRadioPower_1_6:
                return client->setRadioPowerResponse_1_6(modern(info));
            default:
                break;
        }
        return client->setRadioPowerResponse(info);
    }

    Return<void> sendDtmfResponse(const V1_0::RadioResponseInfo& info) override {
        return client->sendDtmfResponse(info);
    }

    Return<void> sendSmsResponse(const V1_0::RadioResponseInfo& info,
                                 const V1_0::SendSmsResult& sms) override {
        switch (take(info.serial)) {
            case Request::sendSms_1_6:
                return client->sendSmsResponse_1_6(modern(info), sms);
            default:
                break;
        }
        return client->sendSmsResponse(info, sms);
    }

    Return<void> sendSMSExpectMoreResponse(const V1_0::RadioResponseInfo& info,
                                           const V1_0::SendSmsResult& sms) override {
        switch (take(info.serial)) {
            case Request::sendSmsExpectMore_1_6:
                return client->sendSmsExpectMoreResponse_1_6(modern(info), sms);
            default:
                break;
        }
        return client->sendSMSExpectMoreResponse(info, sms);
    }

    Return<void> setupDataCallResponse(const V1_0::RadioResponseInfo& info,
                                       const V1_0::SetupDataCallResult& dcResponse) override {
        switch (take(info.serial)) {
            case Request::setupDataCall_1_6:
                return client->setupDataCallResponse_1_6(modern(info), modern(dcResponse));
            case Request::setupDataCall_1_2:
                return client->setupDataCallResponse(info, dcResponse);
            default:
                break;
        }
        return client->setupDataCallResponse(info, dcResponse);
    }

    Return<void> iccIOForAppResponse(const V1_0::RadioResponseInfo& info,
                                     const V1_0::IccIoResult& iccIo) override {
        V1_5::CardStatus card;
        {
            std::unique_lock lock(mutex);
            auto it = pendingIccid.find(info.serial);
            if (it == pendingIccid.end()) {
                lock.unlock();
                return client->iccIOForAppResponse(info, iccIo);
            }
            if (info.type == V1_0::RadioResponseType::SOLICITED_ACK) return Void();
            card = std::move(it->second);
            pendingIccid.erase(it);
        }
        if (info.error == V1_0::RadioError::NONE &&
            (iccIo.sw1 == 0x90 || iccIo.sw1 == 0x91) && iccIo.simResponse.size() == 20) {
            std::string digits(iccIo.simResponse.c_str(), 20);
            for (size_t i = 0; i < digits.size(); i += 2) std::swap(digits[i], digits[i+1]);
            if (digits.back() == 'F' || digits.back() == 'f') digits.pop_back();
            if (digits.find_first_not_of("0123456789") == std::string::npos)
                card.base.base.iccid = digits;
        }
        auto status = info;
        status.error = V1_0::RadioError::NONE;  // The original card-status query succeeded.
        MarieRadioConfig::instance()->cardChanged(slot, card);
        return client->getIccCardStatusResponse_1_5(status, card);
    }

    Return<void> sendUssdResponse(const V1_0::RadioResponseInfo& info) override {
        return client->sendUssdResponse(info);
    }

    Return<void> cancelPendingUssdResponse(const V1_0::RadioResponseInfo& info) override {
        return client->cancelPendingUssdResponse(info);
    }

    Return<void> getClirResponse(const V1_0::RadioResponseInfo& info, int32_t n,
                                 int32_t m) override {
        return client->getClirResponse(info, n, m);
    }

    Return<void> setClirResponse(const V1_0::RadioResponseInfo& info) override {
        return client->setClirResponse(info);
    }

    Return<void> getCallForwardStatusResponse(
        const V1_0::RadioResponseInfo& info,
        const hidl_vec<V1_0::CallForwardInfo>& callForwardInfos) override {
        return client->getCallForwardStatusResponse(info, callForwardInfos);
    }

    Return<void> setCallForwardResponse(const V1_0::RadioResponseInfo& info) override {
        return client->setCallForwardResponse(info);
    }

    Return<void> getCallWaitingResponse(const V1_0::RadioResponseInfo& info, bool enable,
                                        int32_t serviceClass) override {
        return client->getCallWaitingResponse(info, enable, serviceClass);
    }

    Return<void> setCallWaitingResponse(const V1_0::RadioResponseInfo& info) override {
        return client->setCallWaitingResponse(info);
    }

    Return<void> acknowledgeLastIncomingGsmSmsResponse(
        const V1_0::RadioResponseInfo& info) override {
        return client->acknowledgeLastIncomingGsmSmsResponse(info);
    }

    Return<void> acceptCallResponse(const V1_0::RadioResponseInfo& info) override {
        return client->acceptCallResponse(info);
    }

    Return<void> deactivateDataCallResponse(const V1_0::RadioResponseInfo& info) override {
        switch (take(info.serial)) {
            case Request::deactivateDataCall_1_2:
                return client->deactivateDataCallResponse(info);
            default:
                break;
        }
        return client->deactivateDataCallResponse(info);
    }

    Return<void> getFacilityLockForAppResponse(const V1_0::RadioResponseInfo& info,
                                               int32_t response) override {
        return client->getFacilityLockForAppResponse(info, response);
    }

    Return<void> setFacilityLockForAppResponse(const V1_0::RadioResponseInfo& info,
                                               int32_t retry) override {
        return client->setFacilityLockForAppResponse(info, retry);
    }

    Return<void> setBarringPasswordResponse(const V1_0::RadioResponseInfo& info) override {
        return client->setBarringPasswordResponse(info);
    }

    Return<void> getNetworkSelectionModeResponse(const V1_0::RadioResponseInfo& info,
                                                 bool manual) override {
        return client->getNetworkSelectionModeResponse(info, manual);
    }

    Return<void> setNetworkSelectionModeAutomaticResponse(
        const V1_0::RadioResponseInfo& info) override {
        return client->setNetworkSelectionModeAutomaticResponse(info);
    }

    Return<void> setNetworkSelectionModeManualResponse(
        const V1_0::RadioResponseInfo& info) override {
        switch (take(info.serial)) {
            case Request::setNetworkSelectionModeManual_1_5:
                return client->setNetworkSelectionModeManualResponse_1_5(info);
            default:
                break;
        }
        return client->setNetworkSelectionModeManualResponse(info);
    }

    Return<void> getAvailableNetworksResponse(
        const V1_0::RadioResponseInfo& info,
        const hidl_vec<V1_0::OperatorInfo>& networkInfos) override {
        auto networks = networkInfos;
        for (auto& network : networks) {
            // Balong reports PLMN,AcT from +COPS. The legacy Android scan
            // consumer accepts PLMN+RIL_RADIO_TECHNOLOGY or a bare PLMN.
            const std::string numeric = network.operatorNumeric.c_str();
            const auto comma = numeric.find(',');
            if ((comma != 5 && comma != 6) ||
                numeric.find_first_not_of("0123456789") != comma) continue;
            const auto act = numeric.substr(comma + 1);
            std::string plmn = numeric.substr(0, comma);
            if (act == "0" || act == "1") plmn += "+16"; // GSM
            else if (act == "2") plmn += "+3";  // UMTS
            else if (act == "3") plmn += "+2";  // EDGE
            else if (act == "4") plmn += "+9";  // HSDPA
            else if (act == "5") plmn += "+10"; // HSUPA
            else if (act == "6") plmn += "+11"; // HSPA
            else if (act == "7") plmn += "+14"; // LTE
            network.operatorNumeric = plmn;
        }
        return client->getAvailableNetworksResponse(info, networks);
    }

    Return<void> startDtmfResponse(const V1_0::RadioResponseInfo& info) override {
        return client->startDtmfResponse(info);
    }

    Return<void> stopDtmfResponse(const V1_0::RadioResponseInfo& info) override {
        return client->stopDtmfResponse(info);
    }

    Return<void> getBasebandVersionResponse(const V1_0::RadioResponseInfo& info,
                                            const hidl_string& version) override {
        return client->getBasebandVersionResponse(info, version);
    }

    Return<void> separateConnectionResponse(const V1_0::RadioResponseInfo& info) override {
        return client->separateConnectionResponse(info);
    }

    Return<void> setMuteResponse(const V1_0::RadioResponseInfo& info) override {
        return client->setMuteResponse(info);
    }

    Return<void> getMuteResponse(const V1_0::RadioResponseInfo& info, bool enable) override {
        return client->getMuteResponse(info, enable);
    }

    Return<void> getClipResponse(const V1_0::RadioResponseInfo& info,
                                 V1_0::ClipStatus status) override {
        return client->getClipResponse(info, status);
    }

    Return<void> getDataCallListResponse(
        const V1_0::RadioResponseInfo& info,
        const hidl_vec<V1_0::SetupDataCallResult>& dcResponse) override {
        switch (take(info.serial)) {
            case Request::getDataCallList_1_6:
                return client->getDataCallListResponse_1_6(
                    modern(info), convertList<V1_6::SetupDataCallResult>(
                                      dcResponse, [](const auto& c) { return modern(c); }));
            default:
                break;
        }
        return client->getDataCallListResponse(info, dcResponse);
    }

    Return<void> setSuppServiceNotificationsResponse(const V1_0::RadioResponseInfo& info) override {
        return client->setSuppServiceNotificationsResponse(info);
    }

    Return<void> writeSmsToSimResponse(const V1_0::RadioResponseInfo& info,
                                       int32_t index) override {
        return client->writeSmsToSimResponse(info, index);
    }

    Return<void> deleteSmsOnSimResponse(const V1_0::RadioResponseInfo& info) override {
        return client->deleteSmsOnSimResponse(info);
    }

    Return<void> setBandModeResponse(const V1_0::RadioResponseInfo& info) override {
        return client->setBandModeResponse(info);
    }

    Return<void> getAvailableBandModesResponse(
        const V1_0::RadioResponseInfo& info,
        const hidl_vec<V1_0::RadioBandMode>& bandModes) override {
        return client->getAvailableBandModesResponse(info, bandModes);
    }

    Return<void> sendEnvelopeResponse(const V1_0::RadioResponseInfo& info,
                                      const hidl_string& commandResponse) override {
        return client->sendEnvelopeResponse(info, commandResponse);
    }

    Return<void> sendTerminalResponseToSimResponse(const V1_0::RadioResponseInfo& info) override {
        return client->sendTerminalResponseToSimResponse(info);
    }

    Return<void> handleStkCallSetupRequestFromSimResponse(
        const V1_0::RadioResponseInfo& info) override {
        return client->handleStkCallSetupRequestFromSimResponse(info);
    }

    Return<void> explicitCallTransferResponse(const V1_0::RadioResponseInfo& info) override {
        return client->explicitCallTransferResponse(info);
    }

    Return<void> setPreferredNetworkTypeResponse(const V1_0::RadioResponseInfo& info) override {
        switch (take(info.serial)) {
            case Request::setPreferredNetworkTypeBitmap:
                return client->setPreferredNetworkTypeBitmapResponse(info);
            case Request::setAllowedNetworkTypesBitmap:
                return client->setAllowedNetworkTypesBitmapResponse(modern(info));
            default:
                break;
        }
        return client->setPreferredNetworkTypeResponse(info);
    }

    Return<void> getPreferredNetworkTypeResponse(const V1_0::RadioResponseInfo& info,
                                                 V1_0::PreferredNetworkType nwType) override {
        switch (take(info.serial)) {
            case Request::getPreferredNetworkTypeBitmap:
                return client->getPreferredNetworkTypeBitmapResponse(
                    info, compat::getRafFromNetworkType(nwType));
            case Request::getAllowedNetworkTypesBitmap:
                return client->getAllowedNetworkTypesBitmapResponse(
                    modern(info), compat::getRafFromNetworkType(nwType));
            default:
                break;
        }
        return client->getPreferredNetworkTypeResponse(info, nwType);
    }

    Return<void> getNeighboringCidsResponse(const V1_0::RadioResponseInfo& info,
                                            const hidl_vec<V1_0::NeighboringCell>& cells) override {
        return client->getNeighboringCidsResponse(info, cells);
    }

    Return<void> setLocationUpdatesResponse(const V1_0::RadioResponseInfo& info) override {
        return client->setLocationUpdatesResponse(info);
    }

    Return<void> setCdmaSubscriptionSourceResponse(const V1_0::RadioResponseInfo& info) override {
        return client->setCdmaSubscriptionSourceResponse(info);
    }

    Return<void> setCdmaRoamingPreferenceResponse(const V1_0::RadioResponseInfo& info) override {
        return client->setCdmaRoamingPreferenceResponse(info);
    }

    Return<void> getCdmaRoamingPreferenceResponse(const V1_0::RadioResponseInfo& info,
                                                  V1_0::CdmaRoamingType type) override {
        return client->getCdmaRoamingPreferenceResponse(info, type);
    }

    Return<void> setTTYModeResponse(const V1_0::RadioResponseInfo& info) override {
        return client->setTTYModeResponse(info);
    }

    Return<void> getTTYModeResponse(const V1_0::RadioResponseInfo& info,
                                    V1_0::TtyMode mode) override {
        return client->getTTYModeResponse(info, mode);
    }

    Return<void> setPreferredVoicePrivacyResponse(const V1_0::RadioResponseInfo& info) override {
        return client->setPreferredVoicePrivacyResponse(info);
    }

    Return<void> getPreferredVoicePrivacyResponse(const V1_0::RadioResponseInfo& info,
                                                  bool enable) override {
        return client->getPreferredVoicePrivacyResponse(info, enable);
    }

    Return<void> sendCDMAFeatureCodeResponse(const V1_0::RadioResponseInfo& info) override {
        return client->sendCDMAFeatureCodeResponse(info);
    }

    Return<void> sendBurstDtmfResponse(const V1_0::RadioResponseInfo& info) override {
        return client->sendBurstDtmfResponse(info);
    }

    Return<void> sendCdmaSmsResponse(const V1_0::RadioResponseInfo& info,
                                     const V1_0::SendSmsResult& sms) override {
        switch (take(info.serial)) {
            case Request::sendCdmaSms_1_6:
                return client->sendCdmaSmsResponse_1_6(modern(info), sms);
            default:
                break;
        }
        return client->sendCdmaSmsResponse(info, sms);
    }

    Return<void> acknowledgeLastIncomingCdmaSmsResponse(
        const V1_0::RadioResponseInfo& info) override {
        return client->acknowledgeLastIncomingCdmaSmsResponse(info);
    }

    Return<void> getGsmBroadcastConfigResponse(
        const V1_0::RadioResponseInfo& info,
        const hidl_vec<V1_0::GsmBroadcastSmsConfigInfo>& configs) override {
        return client->getGsmBroadcastConfigResponse(info, configs);
    }

    Return<void> setGsmBroadcastConfigResponse(const V1_0::RadioResponseInfo& info) override {
        return client->setGsmBroadcastConfigResponse(info);
    }

    Return<void> setGsmBroadcastActivationResponse(const V1_0::RadioResponseInfo& info) override {
        return client->setGsmBroadcastActivationResponse(info);
    }

    Return<void> getCdmaBroadcastConfigResponse(
        const V1_0::RadioResponseInfo& info,
        const hidl_vec<V1_0::CdmaBroadcastSmsConfigInfo>& configs) override {
        return client->getCdmaBroadcastConfigResponse(info, configs);
    }

    Return<void> setCdmaBroadcastConfigResponse(const V1_0::RadioResponseInfo& info) override {
        return client->setCdmaBroadcastConfigResponse(info);
    }

    Return<void> setCdmaBroadcastActivationResponse(const V1_0::RadioResponseInfo& info) override {
        return client->setCdmaBroadcastActivationResponse(info);
    }

    Return<void> getCDMASubscriptionResponse(const V1_0::RadioResponseInfo& info,
                                             const hidl_string& mdn, const hidl_string& hSid,
                                             const hidl_string& hNid, const hidl_string& min,
                                             const hidl_string& prl) override {
        return client->getCDMASubscriptionResponse(info, mdn, hSid, hNid, min, prl);
    }

    Return<void> writeSmsToRuimResponse(const V1_0::RadioResponseInfo& info,
                                        uint32_t index) override {
        return client->writeSmsToRuimResponse(info, index);
    }

    Return<void> deleteSmsOnRuimResponse(const V1_0::RadioResponseInfo& info) override {
        return client->deleteSmsOnRuimResponse(info);
    }

    Return<void> getDeviceIdentityResponse(const V1_0::RadioResponseInfo& info,
                                           const hidl_string& imei, const hidl_string& imeisv,
                                           const hidl_string& esn,
                                           const hidl_string& meid) override {
        return client->getDeviceIdentityResponse(info, imei, imeisv, esn, meid);
    }

    Return<void> exitEmergencyCallbackModeResponse(const V1_0::RadioResponseInfo& info) override {
        return client->exitEmergencyCallbackModeResponse(info);
    }

    Return<void> getSmscAddressResponse(const V1_0::RadioResponseInfo& info,
                                        const hidl_string& smsc) override {
        return client->getSmscAddressResponse(info, smsc);
    }

    Return<void> setSmscAddressResponse(const V1_0::RadioResponseInfo& info) override {
        return client->setSmscAddressResponse(info);
    }

    Return<void> reportSmsMemoryStatusResponse(const V1_0::RadioResponseInfo& info) override {
        return client->reportSmsMemoryStatusResponse(info);
    }

    Return<void> reportStkServiceIsRunningResponse(const V1_0::RadioResponseInfo& info) override {
        return client->reportStkServiceIsRunningResponse(info);
    }

    Return<void> getCdmaSubscriptionSourceResponse(const V1_0::RadioResponseInfo& info,
                                                   V1_0::CdmaSubscriptionSource source) override {
        return client->getCdmaSubscriptionSourceResponse(info, source);
    }

    Return<void> requestIsimAuthenticationResponse(const V1_0::RadioResponseInfo& info,
                                                   const hidl_string& response) override {
        return client->requestIsimAuthenticationResponse(info, response);
    }

    Return<void> acknowledgeIncomingGsmSmsWithPduResponse(
        const V1_0::RadioResponseInfo& info) override {
        return client->acknowledgeIncomingGsmSmsWithPduResponse(info);
    }

    Return<void> sendEnvelopeWithStatusResponse(const V1_0::RadioResponseInfo& info,
                                                const V1_0::IccIoResult& iccIo) override {
        return client->sendEnvelopeWithStatusResponse(info, iccIo);
    }

    Return<void> getVoiceRadioTechnologyResponse(const V1_0::RadioResponseInfo& info,
                                                 V1_0::RadioTechnology rat) override {
        return client->getVoiceRadioTechnologyResponse(info, rat);
    }

    Return<void> getCellInfoListResponse(const V1_0::RadioResponseInfo& info,
                                         const hidl_vec<V1_0::CellInfo>& cellInfo) override {
        switch (take(info.serial)) {
            case Request::getCellInfoList_1_6:
                return client->getCellInfoListResponse_1_6(modern(info), modernCells(cellInfo));
            default:
                break;
        }
        return client->getCellInfoListResponse(info, cellInfo);
    }

    Return<void> setCellInfoListRateResponse(const V1_0::RadioResponseInfo& info) override {
        return client->setCellInfoListRateResponse(info);
    }

    Return<void> setInitialAttachApnResponse(const V1_0::RadioResponseInfo& info) override {
        switch (take(info.serial)) {
            case Request::setInitialAttachApn_1_4:
                return client->setInitialAttachApnResponse(info);
            case Request::setInitialAttachApn_1_5:
                return client->setInitialAttachApnResponse_1_5(info);
            default:
                break;
        }
        return client->setInitialAttachApnResponse(info);
    }

    Return<void> getImsRegistrationStateResponse(const V1_0::RadioResponseInfo& info,
                                                 bool isRegistered,
                                                 V1_0::RadioTechnologyFamily ratFamily) override {
        return client->getImsRegistrationStateResponse(info, isRegistered, ratFamily);
    }

    Return<void> sendImsSmsResponse(const V1_0::RadioResponseInfo& info,
                                    const V1_0::SendSmsResult& sms) override {
        return client->sendImsSmsResponse(info, sms);
    }

    Return<void> iccTransmitApduBasicChannelResponse(const V1_0::RadioResponseInfo& info,
                                                     const V1_0::IccIoResult& result) override {
        return client->iccTransmitApduBasicChannelResponse(info, result);
    }

    Return<void> iccOpenLogicalChannelResponse(const V1_0::RadioResponseInfo& info,
                                               int32_t channelId,
                                               const hidl_vec<int8_t>& selectResponse) override {
        return client->iccOpenLogicalChannelResponse(info, channelId, selectResponse);
    }

    Return<void> iccCloseLogicalChannelResponse(const V1_0::RadioResponseInfo& info) override {
        return client->iccCloseLogicalChannelResponse(info);
    }

    Return<void> iccTransmitApduLogicalChannelResponse(const V1_0::RadioResponseInfo& info,
                                                       const V1_0::IccIoResult& result) override {
        return client->iccTransmitApduLogicalChannelResponse(info, result);
    }

    Return<void> nvReadItemResponse(const V1_0::RadioResponseInfo& info,
                                    const hidl_string& result) override {
        return client->nvReadItemResponse(info, result);
    }

    Return<void> nvWriteItemResponse(const V1_0::RadioResponseInfo& info) override {
        return client->nvWriteItemResponse(info);
    }

    Return<void> nvWriteCdmaPrlResponse(const V1_0::RadioResponseInfo& info) override {
        return client->nvWriteCdmaPrlResponse(info);
    }

    Return<void> nvResetConfigResponse(const V1_0::RadioResponseInfo& info) override {
        return client->nvResetConfigResponse(info);
    }

    Return<void> setUiccSubscriptionResponse(const V1_0::RadioResponseInfo& info) override {
        return client->setUiccSubscriptionResponse(info);
    }

    Return<void> setDataAllowedResponse(const V1_0::RadioResponseInfo& info) override {
        if (MarieRadioConfig::instance()->dataResponse(slot, info)) return Void();
        return client->setDataAllowedResponse(info);
    }

    Return<void> getHardwareConfigResponse(const V1_0::RadioResponseInfo& info,
                                           const hidl_vec<V1_0::HardwareConfig>& config) override {
        return client->getHardwareConfigResponse(info, config);
    }

    Return<void> requestIccSimAuthenticationResponse(const V1_0::RadioResponseInfo& info,
                                                     const V1_0::IccIoResult& result) override {
        return client->requestIccSimAuthenticationResponse(info, result);
    }

    Return<void> setDataProfileResponse(const V1_0::RadioResponseInfo& info) override {
        switch (take(info.serial)) {
            case Request::setDataProfile_1_4:
                return client->setDataProfileResponse(info);
            case Request::setDataProfile_1_5:
                return client->setDataProfileResponse_1_5(info);
            default:
                break;
        }
        return client->setDataProfileResponse(info);
    }

    Return<void> requestShutdownResponse(const V1_0::RadioResponseInfo& info) override {
        return client->requestShutdownResponse(info);
    }

    Return<void> getRadioCapabilityResponse(const V1_0::RadioResponseInfo& info,
                                            const V1_0::RadioCapability& rc) override {
        return client->getRadioCapabilityResponse(info, rc);
    }

    Return<void> setRadioCapabilityResponse(const V1_0::RadioResponseInfo& info,
                                            const V1_0::RadioCapability& rc) override {
        return client->setRadioCapabilityResponse(info, rc);
    }

    Return<void> startLceServiceResponse(const V1_0::RadioResponseInfo& info,
                                         const V1_0::LceStatusInfo& statusInfo) override {
        return client->startLceServiceResponse(info, statusInfo);
    }

    Return<void> stopLceServiceResponse(const V1_0::RadioResponseInfo& info,
                                        const V1_0::LceStatusInfo& statusInfo) override {
        return client->stopLceServiceResponse(info, statusInfo);
    }

    Return<void> pullLceDataResponse(const V1_0::RadioResponseInfo& info,
                                     const V1_0::LceDataInfo& lceInfo) override {
        return client->pullLceDataResponse(info, lceInfo);
    }

    Return<void> getModemActivityInfoResponse(
        const V1_0::RadioResponseInfo& info, const V1_0::ActivityStatsInfo& activityInfo) override {
        return client->getModemActivityInfoResponse(info, activityInfo);
    }

    Return<void> setAllowedCarriersResponse(const V1_0::RadioResponseInfo& info,
                                            int32_t numAllowed) override {
        return client->setAllowedCarriersResponse(info, numAllowed);
    }

    Return<void> getAllowedCarriersResponse(const V1_0::RadioResponseInfo& info, bool allAllowed,
                                            const V1_0::CarrierRestrictions& carriers) override {
        return client->getAllowedCarriersResponse(info, allAllowed, carriers);
    }

    Return<void> sendDeviceStateResponse(const V1_0::RadioResponseInfo& info) override {
        return client->sendDeviceStateResponse(info);
    }

    Return<void> setIndicationFilterResponse(const V1_0::RadioResponseInfo& info) override {
        switch (take(info.serial)) {
            case Request::setIndicationFilter_1_2:
                return client->setIndicationFilterResponse(info);
            case Request::setIndicationFilter_1_5:
                return client->setIndicationFilterResponse_1_5(info);
            default:
                break;
        }
        return client->setIndicationFilterResponse(info);
    }

    Return<void> setSimCardPowerResponse(const V1_0::RadioResponseInfo& info) override {
        return client->setSimCardPowerResponse(info);
    }

    Return<void> acknowledgeRequest(int32_t serial) override {
        if (MarieRadioConfig::instance()->ownsAck(slot, serial)) return Void();
        return client->acknowledgeRequest(serial);
    }

    Return<void> setCarrierInfoForImsiEncryptionResponse(
        const V1_0::RadioResponseInfo& info) override {
        return client->setCarrierInfoForImsiEncryptionResponse(info);
    }

    Return<void> setSimCardPowerResponse_1_1(const V1_0::RadioResponseInfo& info) override {
        switch (take(info.serial)) {
            case Request::setSimCardPower_1_6:
                return client->setSimCardPowerResponse_1_6(modern(info));
            default:
                break;
        }
        return client->setSimCardPowerResponse_1_1(info);
    }

    Return<void> startNetworkScanResponse(const V1_0::RadioResponseInfo& info) override {
        return client->startNetworkScanResponse(info);
    }

    Return<void> stopNetworkScanResponse(const V1_0::RadioResponseInfo& info) override {
        return client->stopNetworkScanResponse(info);
    }

    Return<void> startKeepaliveResponse(const V1_0::RadioResponseInfo& info,
                                        const V1_1::KeepaliveStatus& status) override {
        return client->startKeepaliveResponse(info, status);
    }

    Return<void> stopKeepaliveResponse(const V1_0::RadioResponseInfo& info) override {
        return client->stopKeepaliveResponse(info);
    }
};

class Indication final : public V1_1::IRadioIndication {
   public:
    Indication(const sp<V1_6::IRadioIndication>& client, unsigned slot)
        : client(client), slot(slot) {}
    const sp<V1_6::IRadioIndication> client;
    [[maybe_unused]] const unsigned slot;
    Return<void> radioStateChanged(V1_0::RadioIndicationType type,
                                   V1_0::RadioState radioState) override {
        return client->radioStateChanged(type, radioState);
    }

    Return<void> callStateChanged(V1_0::RadioIndicationType type) override {
        return client->callStateChanged(type);
    }

    Return<void> networkStateChanged(V1_0::RadioIndicationType type) override {
        return client->networkStateChanged(type);
    }

    Return<void> newSms(V1_0::RadioIndicationType type, const hidl_vec<uint8_t>& pdu) override {
        return client->newSms(type, pdu);
    }

    Return<void> newSmsStatusReport(V1_0::RadioIndicationType type,
                                    const hidl_vec<uint8_t>& pdu) override {
        return client->newSmsStatusReport(type, pdu);
    }

    Return<void> newSmsOnSim(V1_0::RadioIndicationType type, int32_t recordNumber) override {
        return client->newSmsOnSim(type, recordNumber);
    }

    Return<void> onUssd(V1_0::RadioIndicationType type, V1_0::UssdModeType modeType,
                        const hidl_string& msg) override {
        return client->onUssd(type, modeType, msg);
    }

    Return<void> nitzTimeReceived(V1_0::RadioIndicationType type, const hidl_string& nitzTime,
                                  uint64_t receivedTime) override {
        return client->nitzTimeReceived(type, nitzTime, receivedTime);
    }

    Return<void> currentSignalStrength(V1_0::RadioIndicationType type,
                                       const V1_0::SignalStrength& signalStrength) override {
        return client->currentSignalStrength_1_6(type, modern(signalStrength));
    }

    Return<void> dataCallListChanged(V1_0::RadioIndicationType type,
                                     const hidl_vec<V1_0::SetupDataCallResult>& dcList) override {
        return client->dataCallListChanged_1_6(
            type, convertList<V1_6::SetupDataCallResult>(dcList,
                                                         [](const auto& c) { return modern(c); }));
    }

    Return<void> suppSvcNotify(V1_0::RadioIndicationType type,
                               const V1_0::SuppSvcNotification& suppSvc) override {
        return client->suppSvcNotify(type, suppSvc);
    }

    Return<void> stkSessionEnd(V1_0::RadioIndicationType type) override {
        return client->stkSessionEnd(type);
    }

    Return<void> stkProactiveCommand(V1_0::RadioIndicationType type,
                                     const hidl_string& cmd) override {
        return client->stkProactiveCommand(type, cmd);
    }

    Return<void> stkEventNotify(V1_0::RadioIndicationType type, const hidl_string& cmd) override {
        return client->stkEventNotify(type, cmd);
    }

    Return<void> stkCallSetup(V1_0::RadioIndicationType type, int64_t timeout) override {
        return client->stkCallSetup(type, timeout);
    }

    Return<void> simSmsStorageFull(V1_0::RadioIndicationType type) override {
        return client->simSmsStorageFull(type);
    }

    Return<void> simRefresh(V1_0::RadioIndicationType type,
                            const V1_0::SimRefreshResult& refreshResult) override {
        return client->simRefresh(type, refreshResult);
    }

    Return<void> callRing(V1_0::RadioIndicationType type, bool isGsm,
                          const V1_0::CdmaSignalInfoRecord& record) override {
        return client->callRing(type, isGsm, record);
    }

    Return<void> simStatusChanged(V1_0::RadioIndicationType type) override {
        return client->simStatusChanged(type);
    }

    Return<void> cdmaNewSms(V1_0::RadioIndicationType type,
                            const V1_0::CdmaSmsMessage& msg) override {
        return client->cdmaNewSms(type, msg);
    }

    Return<void> newBroadcastSms(V1_0::RadioIndicationType type,
                                 const hidl_vec<uint8_t>& data) override {
        return client->newBroadcastSms(type, data);
    }

    Return<void> cdmaRuimSmsStorageFull(V1_0::RadioIndicationType type) override {
        return client->cdmaRuimSmsStorageFull(type);
    }

    Return<void> restrictedStateChanged(V1_0::RadioIndicationType type,
                                        V1_0::PhoneRestrictedState state) override {
        return client->restrictedStateChanged(type, state);
    }

    Return<void> enterEmergencyCallbackMode(V1_0::RadioIndicationType type) override {
        return client->enterEmergencyCallbackMode(type);
    }

    Return<void> cdmaCallWaiting(V1_0::RadioIndicationType type,
                                 const V1_0::CdmaCallWaiting& callWaitingRecord) override {
        return client->cdmaCallWaiting(type, callWaitingRecord);
    }

    Return<void> cdmaOtaProvisionStatus(V1_0::RadioIndicationType type,
                                        V1_0::CdmaOtaProvisionStatus status) override {
        return client->cdmaOtaProvisionStatus(type, status);
    }

    Return<void> cdmaInfoRec(V1_0::RadioIndicationType type,
                             const V1_0::CdmaInformationRecords& records) override {
        return client->cdmaInfoRec(type, records);
    }

    Return<void> indicateRingbackTone(V1_0::RadioIndicationType type, bool start) override {
        return client->indicateRingbackTone(type, start);
    }

    Return<void> resendIncallMute(V1_0::RadioIndicationType type) override {
        return client->resendIncallMute(type);
    }

    Return<void> cdmaSubscriptionSourceChanged(V1_0::RadioIndicationType type,
                                               V1_0::CdmaSubscriptionSource cdmaSource) override {
        return client->cdmaSubscriptionSourceChanged(type, cdmaSource);
    }

    Return<void> cdmaPrlChanged(V1_0::RadioIndicationType type, int32_t version) override {
        return client->cdmaPrlChanged(type, version);
    }

    Return<void> exitEmergencyCallbackMode(V1_0::RadioIndicationType type) override {
        return client->exitEmergencyCallbackMode(type);
    }

    Return<void> rilConnected(V1_0::RadioIndicationType type) override {
        return client->rilConnected(type);
    }

    Return<void> voiceRadioTechChanged(V1_0::RadioIndicationType type,
                                       V1_0::RadioTechnology rat) override {
        return client->voiceRadioTechChanged(type, rat);
    }

    Return<void> cellInfoList(V1_0::RadioIndicationType type,
                              const hidl_vec<V1_0::CellInfo>& records) override {
        return client->cellInfoList_1_6(type, modernCells(records));
    }

    Return<void> imsNetworkStateChanged(V1_0::RadioIndicationType type) override {
        return client->imsNetworkStateChanged(type);
    }

    Return<void> subscriptionStatusChanged(V1_0::RadioIndicationType type, bool activate) override {
        return client->subscriptionStatusChanged(type, activate);
    }

    Return<void> srvccStateNotify(V1_0::RadioIndicationType type, V1_0::SrvccState state) override {
        return client->srvccStateNotify(type, state);
    }

    Return<void> hardwareConfigChanged(V1_0::RadioIndicationType type,
                                       const hidl_vec<V1_0::HardwareConfig>& configs) override {
        return client->hardwareConfigChanged(type, configs);
    }

    Return<void> radioCapabilityIndication(V1_0::RadioIndicationType type,
                                           const V1_0::RadioCapability& rc) override {
        return client->radioCapabilityIndication(type, rc);
    }

    Return<void> onSupplementaryServiceIndication(V1_0::RadioIndicationType type,
                                                  const V1_0::StkCcUnsolSsResult& ss) override {
        return client->onSupplementaryServiceIndication(type, ss);
    }

    Return<void> stkCallControlAlphaNotify(V1_0::RadioIndicationType type,
                                           const hidl_string& alpha) override {
        return client->stkCallControlAlphaNotify(type, alpha);
    }

    Return<void> lceData(V1_0::RadioIndicationType type, const V1_0::LceDataInfo& lce) override {
        // Legacy LCE supplies only downlink capacity. The framework uses -1 for unknown.
        return client->currentLinkCapacityEstimate(type, {lce.lastHopCapacityKbps, UINT32_MAX});
    }

    Return<void> pcoData(V1_0::RadioIndicationType type, const V1_0::PcoDataInfo& pco) override {
        return client->pcoData(type, pco);
    }

    Return<void> modemReset(V1_0::RadioIndicationType type, const hidl_string& reason) override {
        return client->modemReset(type, reason);
    }

    Return<void> carrierInfoForImsiEncryption(V1_0::RadioIndicationType info) override {
        return client->carrierInfoForImsiEncryption(info);
    }

    Return<void> networkScanResult(V1_0::RadioIndicationType type,
                                   const V1_1::NetworkScanResult& result) override {
        V1_6::NetworkScanResult scan{};
        scan.status = result.status;
        scan.error = static_cast<decltype(scan.error)>(result.error);
        scan.networkInfos = modernCells(result.networkInfos);
        return client->networkScanResult_1_6(type, scan);
    }

    Return<void> keepaliveStatus(V1_0::RadioIndicationType type,
                                 const V1_1::KeepaliveStatus& status) override {
        return client->keepaliveStatus(type, status);
    }
};

// The stock daemon monitors the adapter's callbacks. If telephony dies, make
// the adapter die too so both slots discard callback objects from that client.
class ClientDeath final : public android::hardware::hidl_death_recipient {
   public:
    std::atomic<bool> active{true};
    void serviceDied(uint64_t, const android::wp<android::hidl::base::V1_0::IBase>&) override {
        if (active.load()) _exit(1);
    }
};

class MarieRadio final : public V1_6::IRadio {
    const sp<V1_1::IRadio> backend;
    const unsigned slot;
    std::mutex mutex;
    sp<Response> response;
    sp<ClientDeath> clientDeath;
    sp<Response> current() {
        std::lock_guard lock(mutex);
        return response;
    }

   public:
    MarieRadio(const sp<V1_1::IRadio>& backend, unsigned slot) : backend(backend), slot(slot) {}
    Return<void> setResponseFunctions(const sp<V1_0::IRadioResponse>& radioResponse,
                                      const sp<V1_0::IRadioIndication>& radioIndication) override {
        auto r = V1_6::IRadioResponse::castFrom(radioResponse);
        auto i = V1_6::IRadioIndication::castFrom(radioIndication);
        if (!r.isOk() || !i.isOk())
            return android::hardware::Status::fromStatusT(android::DEAD_OBJECT);
        sp<V1_6::IRadioResponse> modernResponse = r;
        sp<V1_6::IRadioIndication> modernIndication = i;
        sp<Response> next;
        sp<V1_0::IRadioResponse> outResponse = radioResponse;
        sp<V1_0::IRadioIndication> outIndication = radioIndication;
        if (modernResponse && modernIndication) {
            next = sp<Response>::make(modernResponse, slot, backend);
            outResponse = next;
            outIndication = sp<Indication>::make(modernIndication, slot);
        }
        std::lock_guard lock(mutex);
        sp<ClientDeath> nextDeath;
        if (next && modernResponse->isRemote()) {
            nextDeath = sp<ClientDeath>::make();
            auto linked = modernResponse->linkToDeath(nextDeath, slot);
            if (!linked.isOk() || !linked)
                return android::hardware::Status::fromStatusT(android::DEAD_OBJECT);
        }
        auto status = backend->setResponseFunctions(outResponse, outIndication);
        if (status.isOk()) {
            if (clientDeath) {
                clientDeath->active = false;
                (void)response->client->unlinkToDeath(clientDeath).isOk();
            }
            response = next;
            clientDeath = nextDeath;
            MarieRadioConfig::instance()->setRadioReady(slot, next != nullptr);
        } else if (nextDeath) {
            nextDeath->active = false;
            (void)modernResponse->unlinkToDeath(nextDeath).isOk();
        }
        return status;
    }

    Return<void> getIccCardStatus(int32_t serial) override {
        return backend->getIccCardStatus(serial);
    }

    Return<void> supplyIccPinForApp(int32_t serial, const hidl_string& pin,
                                    const hidl_string& aid) override {
        return backend->supplyIccPinForApp(serial, pin, aid);
    }

    Return<void> supplyIccPukForApp(int32_t serial, const hidl_string& puk, const hidl_string& pin,
                                    const hidl_string& aid) override {
        return backend->supplyIccPukForApp(serial, puk, pin, aid);
    }

    Return<void> supplyIccPin2ForApp(int32_t serial, const hidl_string& pin2,
                                     const hidl_string& aid) override {
        return backend->supplyIccPin2ForApp(serial, pin2, aid);
    }

    Return<void> supplyIccPuk2ForApp(int32_t serial, const hidl_string& puk2,
                                     const hidl_string& pin2, const hidl_string& aid) override {
        return backend->supplyIccPuk2ForApp(serial, puk2, pin2, aid);
    }

    Return<void> changeIccPinForApp(int32_t serial, const hidl_string& oldPin,
                                    const hidl_string& newPin, const hidl_string& aid) override {
        return backend->changeIccPinForApp(serial, oldPin, newPin, aid);
    }

    Return<void> changeIccPin2ForApp(int32_t serial, const hidl_string& oldPin2,
                                     const hidl_string& newPin2, const hidl_string& aid) override {
        return backend->changeIccPin2ForApp(serial, oldPin2, newPin2, aid);
    }

    Return<void> supplyNetworkDepersonalization(int32_t serial,
                                                const hidl_string& netPin) override {
        return backend->supplyNetworkDepersonalization(serial, netPin);
    }

    Return<void> getCurrentCalls(int32_t serial) override {
        return backend->getCurrentCalls(serial);
    }

    Return<void> dial(int32_t serial, const V1_0::Dial& dialInfo) override {
        return backend->dial(serial, dialInfo);
    }

    Return<void> getImsiForApp(int32_t serial, const hidl_string& aid) override {
        return backend->getImsiForApp(serial, aid);
    }

    Return<void> hangup(int32_t serial, int32_t gsmIndex) override {
        return backend->hangup(serial, gsmIndex);
    }

    Return<void> hangupWaitingOrBackground(int32_t serial) override {
        return backend->hangupWaitingOrBackground(serial);
    }

    Return<void> hangupForegroundResumeBackground(int32_t serial) override {
        return backend->hangupForegroundResumeBackground(serial);
    }

    Return<void> switchWaitingOrHoldingAndActive(int32_t serial) override {
        return backend->switchWaitingOrHoldingAndActive(serial);
    }

    Return<void> conference(int32_t serial) override { return backend->conference(serial); }

    Return<void> rejectCall(int32_t serial) override { return backend->rejectCall(serial); }

    Return<void> getLastCallFailCause(int32_t serial) override {
        return backend->getLastCallFailCause(serial);
    }

    Return<void> getSignalStrength(int32_t serial) override {
        return backend->getSignalStrength(serial);
    }

    Return<void> getVoiceRegistrationState(int32_t serial) override {
        return backend->getVoiceRegistrationState(serial);
    }

    Return<void> getDataRegistrationState(int32_t serial) override {
        return backend->getDataRegistrationState(serial);
    }

    Return<void> getOperator(int32_t serial) override { return backend->getOperator(serial); }

    Return<void> setRadioPower(int32_t serial, bool on) override {
        return backend->setRadioPower(serial, on);
    }

    Return<void> sendDtmf(int32_t serial, const hidl_string& s) override {
        return backend->sendDtmf(serial, s);
    }

    Return<void> sendSms(int32_t serial, const V1_0::GsmSmsMessage& message) override {
        return backend->sendSms(serial, message);
    }

    Return<void> sendSMSExpectMore(int32_t serial, const V1_0::GsmSmsMessage& message) override {
        return backend->sendSMSExpectMore(serial, message);
    }

    Return<void> setupDataCall(int32_t serial, V1_0::RadioTechnology radioTechnology,
                               const V1_0::DataProfileInfo& dataProfileInfo, bool modemCognitive,
                               bool roamingAllowed, bool isRoaming) override {
        return backend->setupDataCall(serial, radioTechnology, dataProfileInfo, modemCognitive,
                                      roamingAllowed, isRoaming);
    }

    Return<void> iccIOForApp(int32_t serial, const V1_0::IccIo& iccIo) override {
        return backend->iccIOForApp(serial, iccIo);
    }

    Return<void> sendUssd(int32_t serial, const hidl_string& ussd) override {
        return backend->sendUssd(serial, ussd);
    }

    Return<void> cancelPendingUssd(int32_t serial) override {
        return backend->cancelPendingUssd(serial);
    }

    Return<void> getClir(int32_t serial) override { return backend->getClir(serial); }

    Return<void> setClir(int32_t serial, int32_t status) override {
        return backend->setClir(serial, status);
    }

    Return<void> getCallForwardStatus(int32_t serial,
                                      const V1_0::CallForwardInfo& callInfo) override {
        return backend->getCallForwardStatus(serial, callInfo);
    }

    Return<void> setCallForward(int32_t serial, const V1_0::CallForwardInfo& callInfo) override {
        return backend->setCallForward(serial, callInfo);
    }

    Return<void> getCallWaiting(int32_t serial, int32_t serviceClass) override {
        return backend->getCallWaiting(serial, serviceClass);
    }

    Return<void> setCallWaiting(int32_t serial, bool enable, int32_t serviceClass) override {
        return backend->setCallWaiting(serial, enable, serviceClass);
    }

    Return<void> acknowledgeLastIncomingGsmSms(int32_t serial, bool success,
                                               V1_0::SmsAcknowledgeFailCause cause) override {
        return backend->acknowledgeLastIncomingGsmSms(serial, success, cause);
    }

    Return<void> acceptCall(int32_t serial) override { return backend->acceptCall(serial); }

    Return<void> deactivateDataCall(int32_t serial, int32_t cid,
                                    bool reasonRadioShutDown) override {
        return backend->deactivateDataCall(serial, cid, reasonRadioShutDown);
    }

    Return<void> getFacilityLockForApp(int32_t serial, const hidl_string& facility,
                                       const hidl_string& password, int32_t serviceClass,
                                       const hidl_string& appId) override {
        return backend->getFacilityLockForApp(serial, facility, password, serviceClass, appId);
    }

    Return<void> setFacilityLockForApp(int32_t serial, const hidl_string& facility, bool lockState,
                                       const hidl_string& password, int32_t serviceClass,
                                       const hidl_string& appId) override {
        return backend->setFacilityLockForApp(serial, facility, lockState, password, serviceClass,
                                              appId);
    }

    Return<void> setBarringPassword(int32_t serial, const hidl_string& facility,
                                    const hidl_string& oldPassword,
                                    const hidl_string& newPassword) override {
        return backend->setBarringPassword(serial, facility, oldPassword, newPassword);
    }

    Return<void> getNetworkSelectionMode(int32_t serial) override {
        return backend->getNetworkSelectionMode(serial);
    }

    Return<void> setNetworkSelectionModeAutomatic(int32_t serial) override {
        return backend->setNetworkSelectionModeAutomatic(serial);
    }

    Return<void> setNetworkSelectionModeManual(int32_t serial,
                                               const hidl_string& operatorNumeric) override {
        return backend->setNetworkSelectionModeManual(serial, operatorNumeric);
    }

    Return<void> getAvailableNetworks(int32_t serial) override {
        return backend->getAvailableNetworks(serial);
    }

    Return<void> startDtmf(int32_t serial, const hidl_string& s) override {
        return backend->startDtmf(serial, s);
    }

    Return<void> stopDtmf(int32_t serial) override { return backend->stopDtmf(serial); }

    Return<void> getBasebandVersion(int32_t serial) override {
        return backend->getBasebandVersion(serial);
    }

    Return<void> separateConnection(int32_t serial, int32_t gsmIndex) override {
        return backend->separateConnection(serial, gsmIndex);
    }

    Return<void> setMute(int32_t serial, bool enable) override {
        return backend->setMute(serial, enable);
    }

    Return<void> getMute(int32_t serial) override { return backend->getMute(serial); }

    Return<void> getClip(int32_t serial) override { return backend->getClip(serial); }

    Return<void> getDataCallList(int32_t serial) override {
        return backend->getDataCallList(serial);
    }

    Return<void> setSuppServiceNotifications(int32_t serial, bool enable) override {
        return backend->setSuppServiceNotifications(serial, enable);
    }

    Return<void> writeSmsToSim(int32_t serial, const V1_0::SmsWriteArgs& smsWriteArgs) override {
        return backend->writeSmsToSim(serial, smsWriteArgs);
    }

    Return<void> deleteSmsOnSim(int32_t serial, int32_t index) override {
        return backend->deleteSmsOnSim(serial, index);
    }

    Return<void> setBandMode(int32_t serial, V1_0::RadioBandMode mode) override {
        return backend->setBandMode(serial, mode);
    }

    Return<void> getAvailableBandModes(int32_t serial) override {
        return backend->getAvailableBandModes(serial);
    }

    Return<void> sendEnvelope(int32_t serial, const hidl_string& command) override {
        return backend->sendEnvelope(serial, command);
    }

    Return<void> sendTerminalResponseToSim(int32_t serial,
                                           const hidl_string& commandResponse) override {
        return backend->sendTerminalResponseToSim(serial, commandResponse);
    }

    Return<void> handleStkCallSetupRequestFromSim(int32_t serial, bool accept) override {
        return backend->handleStkCallSetupRequestFromSim(serial, accept);
    }

    Return<void> explicitCallTransfer(int32_t serial) override {
        return backend->explicitCallTransfer(serial);
    }

    Return<void> setPreferredNetworkType(int32_t serial,
                                         V1_0::PreferredNetworkType nwType) override {
        return backend->setPreferredNetworkType(serial, nwType);
    }

    Return<void> getPreferredNetworkType(int32_t serial) override {
        return backend->getPreferredNetworkType(serial);
    }

    Return<void> getNeighboringCids(int32_t serial) override {
        return backend->getNeighboringCids(serial);
    }

    Return<void> setLocationUpdates(int32_t serial, bool enable) override {
        return backend->setLocationUpdates(serial, enable);
    }

    Return<void> setCdmaSubscriptionSource(int32_t serial,
                                           V1_0::CdmaSubscriptionSource cdmaSub) override {
        return backend->setCdmaSubscriptionSource(serial, cdmaSub);
    }

    Return<void> setCdmaRoamingPreference(int32_t serial, V1_0::CdmaRoamingType type) override {
        return backend->setCdmaRoamingPreference(serial, type);
    }

    Return<void> getCdmaRoamingPreference(int32_t serial) override {
        return backend->getCdmaRoamingPreference(serial);
    }

    Return<void> setTTYMode(int32_t serial, V1_0::TtyMode mode) override {
        return backend->setTTYMode(serial, mode);
    }

    Return<void> getTTYMode(int32_t serial) override { return backend->getTTYMode(serial); }

    Return<void> setPreferredVoicePrivacy(int32_t serial, bool enable) override {
        return backend->setPreferredVoicePrivacy(serial, enable);
    }

    Return<void> getPreferredVoicePrivacy(int32_t serial) override {
        return backend->getPreferredVoicePrivacy(serial);
    }

    Return<void> sendCDMAFeatureCode(int32_t serial, const hidl_string& featureCode) override {
        return backend->sendCDMAFeatureCode(serial, featureCode);
    }

    Return<void> sendBurstDtmf(int32_t serial, const hidl_string& dtmf, int32_t on,
                               int32_t off) override {
        return backend->sendBurstDtmf(serial, dtmf, on, off);
    }

    Return<void> sendCdmaSms(int32_t serial, const V1_0::CdmaSmsMessage& sms) override {
        return backend->sendCdmaSms(serial, sms);
    }

    Return<void> acknowledgeLastIncomingCdmaSms(int32_t serial,
                                                const V1_0::CdmaSmsAck& smsAck) override {
        return backend->acknowledgeLastIncomingCdmaSms(serial, smsAck);
    }

    Return<void> getGsmBroadcastConfig(int32_t serial) override {
        return backend->getGsmBroadcastConfig(serial);
    }

    Return<void> setGsmBroadcastConfig(
        int32_t serial, const hidl_vec<V1_0::GsmBroadcastSmsConfigInfo>& configInfo) override {
        return backend->setGsmBroadcastConfig(serial, configInfo);
    }

    Return<void> setGsmBroadcastActivation(int32_t serial, bool activate) override {
        return backend->setGsmBroadcastActivation(serial, activate);
    }

    Return<void> getCdmaBroadcastConfig(int32_t serial) override {
        return backend->getCdmaBroadcastConfig(serial);
    }

    Return<void> setCdmaBroadcastConfig(
        int32_t serial, const hidl_vec<V1_0::CdmaBroadcastSmsConfigInfo>& configInfo) override {
        return backend->setCdmaBroadcastConfig(serial, configInfo);
    }

    Return<void> setCdmaBroadcastActivation(int32_t serial, bool activate) override {
        return backend->setCdmaBroadcastActivation(serial, activate);
    }

    Return<void> getCDMASubscription(int32_t serial) override {
        return backend->getCDMASubscription(serial);
    }

    Return<void> writeSmsToRuim(int32_t serial, const V1_0::CdmaSmsWriteArgs& cdmaSms) override {
        return backend->writeSmsToRuim(serial, cdmaSms);
    }

    Return<void> deleteSmsOnRuim(int32_t serial, int32_t index) override {
        return backend->deleteSmsOnRuim(serial, index);
    }

    Return<void> getDeviceIdentity(int32_t serial) override {
        return backend->getDeviceIdentity(serial);
    }

    Return<void> exitEmergencyCallbackMode(int32_t serial) override {
        return backend->exitEmergencyCallbackMode(serial);
    }

    Return<void> getSmscAddress(int32_t serial) override { return backend->getSmscAddress(serial); }

    Return<void> setSmscAddress(int32_t serial, const hidl_string& smsc) override {
        return backend->setSmscAddress(serial, smsc);
    }

    Return<void> reportSmsMemoryStatus(int32_t serial, bool available) override {
        return backend->reportSmsMemoryStatus(serial, available);
    }

    Return<void> reportStkServiceIsRunning(int32_t serial) override {
        return backend->reportStkServiceIsRunning(serial);
    }

    Return<void> getCdmaSubscriptionSource(int32_t serial) override {
        return backend->getCdmaSubscriptionSource(serial);
    }

    Return<void> requestIsimAuthentication(int32_t serial, const hidl_string& challenge) override {
        return backend->requestIsimAuthentication(serial, challenge);
    }

    Return<void> acknowledgeIncomingGsmSmsWithPdu(int32_t serial, bool success,
                                                  const hidl_string& ackPdu) override {
        return backend->acknowledgeIncomingGsmSmsWithPdu(serial, success, ackPdu);
    }

    Return<void> sendEnvelopeWithStatus(int32_t serial, const hidl_string& contents) override {
        return backend->sendEnvelopeWithStatus(serial, contents);
    }

    Return<void> getVoiceRadioTechnology(int32_t serial) override {
        return backend->getVoiceRadioTechnology(serial);
    }

    Return<void> getCellInfoList(int32_t serial) override {
        return backend->getCellInfoList(serial);
    }

    Return<void> setCellInfoListRate(int32_t serial, int32_t rate) override {
        return backend->setCellInfoListRate(serial, rate);
    }

    Return<void> setInitialAttachApn(int32_t serial, const V1_0::DataProfileInfo& dataProfileInfo,
                                     bool modemCognitive, bool isRoaming) override {
        return backend->setInitialAttachApn(serial, dataProfileInfo, modemCognitive, isRoaming);
    }

    Return<void> getImsRegistrationState(int32_t serial) override {
        return backend->getImsRegistrationState(serial);
    }

    Return<void> sendImsSms(int32_t serial, const V1_0::ImsSmsMessage& message) override {
        return backend->sendImsSms(serial, message);
    }

    Return<void> iccTransmitApduBasicChannel(int32_t serial,
                                             const V1_0::SimApdu& message) override {
        return backend->iccTransmitApduBasicChannel(serial, message);
    }

    Return<void> iccOpenLogicalChannel(int32_t serial, const hidl_string& aid,
                                       int32_t p2) override {
        return backend->iccOpenLogicalChannel(serial, aid, p2);
    }

    Return<void> iccCloseLogicalChannel(int32_t serial, int32_t channelId) override {
        return backend->iccCloseLogicalChannel(serial, channelId);
    }

    Return<void> iccTransmitApduLogicalChannel(int32_t serial,
                                               const V1_0::SimApdu& message) override {
        return backend->iccTransmitApduLogicalChannel(serial, message);
    }

    Return<void> nvReadItem(int32_t serial, V1_0::NvItem itemId) override {
        return backend->nvReadItem(serial, itemId);
    }

    Return<void> nvWriteItem(int32_t serial, const V1_0::NvWriteItem& item) override {
        return backend->nvWriteItem(serial, item);
    }

    Return<void> nvWriteCdmaPrl(int32_t serial, const hidl_vec<uint8_t>& prl) override {
        return backend->nvWriteCdmaPrl(serial, prl);
    }

    Return<void> nvResetConfig(int32_t serial, V1_0::ResetNvType resetType) override {
        return backend->nvResetConfig(serial, resetType);
    }

    Return<void> setUiccSubscription(int32_t serial, const V1_0::SelectUiccSub& uiccSub) override {
        return backend->setUiccSubscription(serial, uiccSub);
    }

    Return<void> setDataAllowed(int32_t serial, bool allow) override {
        return backend->setDataAllowed(serial, allow);
    }

    Return<void> getHardwareConfig(int32_t serial) override {
        return backend->getHardwareConfig(serial);
    }

    Return<void> requestIccSimAuthentication(int32_t serial, int32_t authContext,
                                             const hidl_string& authData,
                                             const hidl_string& aid) override {
        return backend->requestIccSimAuthentication(serial, authContext, authData, aid);
    }

    Return<void> setDataProfile(int32_t serial, const hidl_vec<V1_0::DataProfileInfo>& profiles,
                                bool isRoaming) override {
        return backend->setDataProfile(serial, profiles, isRoaming);
    }

    Return<void> requestShutdown(int32_t serial) override {
        return backend->requestShutdown(serial);
    }

    Return<void> getRadioCapability(int32_t serial) override {
        return backend->getRadioCapability(serial);
    }

    Return<void> setRadioCapability(int32_t serial, const V1_0::RadioCapability& rc) override {
        return backend->setRadioCapability(serial, rc);
    }

    Return<void> startLceService(int32_t serial, int32_t reportInterval, bool pullMode) override {
        return backend->startLceService(serial, reportInterval, pullMode);
    }

    Return<void> stopLceService(int32_t serial) override { return backend->stopLceService(serial); }

    Return<void> pullLceData(int32_t serial) override { return backend->pullLceData(serial); }

    Return<void> getModemActivityInfo(int32_t serial) override {
        return backend->getModemActivityInfo(serial);
    }

    Return<void> setAllowedCarriers(int32_t serial, bool allAllowed,
                                    const V1_0::CarrierRestrictions& carriers) override {
        return backend->setAllowedCarriers(serial, allAllowed, carriers);
    }

    Return<void> getAllowedCarriers(int32_t serial) override {
        return backend->getAllowedCarriers(serial);
    }

    Return<void> sendDeviceState(int32_t serial, V1_0::DeviceStateType deviceStateType,
                                 bool state) override {
        return backend->sendDeviceState(serial, deviceStateType, state);
    }

    Return<void> setIndicationFilter(
        int32_t serial, hidl_bitfield<V1_0::IndicationFilter> indicationFilter) override {
        return backend->setIndicationFilter(serial, indicationFilter);
    }

    Return<void> setSimCardPower(int32_t serial, bool powerUp) override {
        return backend->setSimCardPower(serial, powerUp);
    }

    Return<void> responseAcknowledgement() override { return backend->responseAcknowledgement(); }

    Return<void> setCarrierInfoForImsiEncryption(
        int32_t serial, const V1_1::ImsiEncryptionInfo& imsiEncryptionInfo) override {
        return backend->setCarrierInfoForImsiEncryption(serial, imsiEncryptionInfo);
    }

    Return<void> setSimCardPower_1_1(int32_t serial, V1_1::CardPowerState powerUp) override {
        return backend->setSimCardPower_1_1(serial, powerUp);
    }

    Return<void> startNetworkScan(int32_t serial,
                                  const V1_1::NetworkScanRequest& request) override {
        return backend->startNetworkScan(serial, request);
    }

    Return<void> stopNetworkScan(int32_t serial) override {
        return backend->stopNetworkScan(serial);
    }

    Return<void> startKeepalive(int32_t serial, const V1_1::KeepaliveRequest& keepalive) override {
        return backend->startKeepalive(serial, keepalive);
    }

    Return<void> stopKeepalive(int32_t serial, int32_t sessionHandle) override {
        return backend->stopKeepalive(serial, sessionHandle);
    }

    Return<void> startNetworkScan_1_2(int32_t serial,
                                      const V1_2::NetworkScanRequest& /* request */) override {
        auto cb = current();
        if (!cb) return android::hardware::Status::fromStatusT(android::NO_INIT);
        V1_0::RadioResponseInfo info{V1_0::RadioResponseType::SOLICITED,
                                     static_cast<int32_t>(serial),
                                     V1_0::RadioError::REQUEST_NOT_SUPPORTED};
        return cb->client->startNetworkScanResponse(info);
    }

    Return<void> setIndicationFilter_1_2(
        int32_t serial, hidl_bitfield<V1_2::IndicationFilter> indicationFilter) override {
        auto cb = current();
        if (!cb) return android::hardware::Status::fromStatusT(android::NO_INIT);
        cb->remember(serial, Request::setIndicationFilter_1_2);
        auto result = backend->setIndicationFilter(serial, indicationFilter & 7u);
        if (!result.isOk()) cb->take(serial);
        return result;
    }

    Return<void> setSignalStrengthReportingCriteria(
        int32_t serial, int32_t /* hysteresisMs */, int32_t /* hysteresisDb */,
        const hidl_vec<int32_t>& /* thresholdsDbm */,
        V1_2::AccessNetwork /* accessNetwork */) override {
        auto cb = current();
        if (!cb) return android::hardware::Status::fromStatusT(android::NO_INIT);
        V1_0::RadioResponseInfo info{V1_0::RadioResponseType::SOLICITED,
                                     static_cast<int32_t>(serial),
                                     V1_0::RadioError::REQUEST_NOT_SUPPORTED};
        return cb->client->setSignalStrengthReportingCriteriaResponse(info);
    }

    Return<void> setLinkCapacityReportingCriteria(
        int32_t serial, int32_t /* hysteresisMs */, int32_t /* hysteresisDlKbps */,
        int32_t /* hysteresisUlKbps */, const hidl_vec<int32_t>& /* thresholdsDownlinkKbps */,
        const hidl_vec<int32_t>& /* thresholdsUplinkKbps */,
        V1_2::AccessNetwork /* accessNetwork */) override {
        auto cb = current();
        if (!cb) return android::hardware::Status::fromStatusT(android::NO_INIT);
        V1_0::RadioResponseInfo info{V1_0::RadioResponseType::SOLICITED,
                                     static_cast<int32_t>(serial),
                                     V1_0::RadioError::REQUEST_NOT_SUPPORTED};
        return cb->client->setLinkCapacityReportingCriteriaResponse(info);
    }

    Return<void> setupDataCall_1_2(int32_t serial, V1_2::AccessNetwork accessNetwork,
                                   const V1_0::DataProfileInfo& dataProfileInfo,
                                   bool modemCognitive, bool roamingAllowed, bool isRoaming,
                                   V1_2::DataRequestReason reason,
                                   const hidl_vec<hidl_string>& /* addresses */,
                                   const hidl_vec<hidl_string>& /* dnses */) override {
        auto cb = current();
        if (!cb) return android::hardware::Status::fromStatusT(android::NO_INIT);
        if (reason != V1_2::DataRequestReason::NORMAL) {
            return cb->client->setupDataCallResponse({V1_0::RadioResponseType::SOLICITED, serial,
                                                      V1_0::RadioError::REQUEST_NOT_SUPPORTED},
                                                     {});
        }
        cb->remember(serial, Request::setupDataCall_1_2);
        auto result =
            backend->setupDataCall(serial, radioTechnology(static_cast<int32_t>(accessNetwork)),
                                   dataProfileInfo, modemCognitive, roamingAllowed, isRoaming);
        if (!result.isOk()) cb->take(serial);
        return result;
    }

    Return<void> deactivateDataCall_1_2(int32_t serial, int32_t cid,
                                        V1_2::DataRequestReason reason) override {
        auto cb = current();
        if (!cb) return android::hardware::Status::fromStatusT(android::NO_INIT);
        cb->remember(serial, Request::deactivateDataCall_1_2);
        auto result =
            backend->deactivateDataCall(serial, cid, reason == V1_2::DataRequestReason::SHUTDOWN);
        if (!result.isOk()) cb->take(serial);
        return result;
    }

    Return<void> setSystemSelectionChannels(
        int32_t serial, bool /* specifyChannels */,
        const hidl_vec<V1_1::RadioAccessSpecifier>& /* specifiers */) override {
        auto cb = current();
        if (!cb) return android::hardware::Status::fromStatusT(android::NO_INIT);
        V1_0::RadioResponseInfo info{V1_0::RadioResponseType::SOLICITED,
                                     static_cast<int32_t>(serial),
                                     V1_0::RadioError::REQUEST_NOT_SUPPORTED};
        return cb->client->setSystemSelectionChannelsResponse(info);
    }

    Return<void> enableModem(int32_t serial, bool /* on */) override {
        auto cb = current();
        if (!cb) return android::hardware::Status::fromStatusT(android::NO_INIT);
        V1_0::RadioResponseInfo info{V1_0::RadioResponseType::SOLICITED,
                                     static_cast<int32_t>(serial),
                                     V1_0::RadioError::REQUEST_NOT_SUPPORTED};
        return cb->client->enableModemResponse(info);
    }

    Return<void> getModemStackStatus(int32_t serial) override {
        auto cb = current();
        if (!cb) return android::hardware::Status::fromStatusT(android::NO_INIT);
        V1_0::RadioResponseInfo info{V1_0::RadioResponseType::SOLICITED,
                                     static_cast<int32_t>(serial),
                                     V1_0::RadioError::REQUEST_NOT_SUPPORTED};
        return cb->client->getModemStackStatusResponse(info, {});
    }

    Return<void> setupDataCall_1_4(int32_t serial, V1_4::AccessNetwork /* accessNetwork */,
                                   const V1_4::DataProfileInfo& /* dataProfileInfo */,
                                   bool /* roamingAllowed */, V1_2::DataRequestReason /* reason */,
                                   const hidl_vec<hidl_string>& /* addresses */,
                                   const hidl_vec<hidl_string>& /* dnses */) override {
        auto cb = current();
        if (!cb) return android::hardware::Status::fromStatusT(android::NO_INIT);
        V1_0::RadioResponseInfo info{V1_0::RadioResponseType::SOLICITED,
                                     static_cast<int32_t>(serial),
                                     V1_0::RadioError::REQUEST_NOT_SUPPORTED};
        return cb->client->setupDataCallResponse_1_4(info, {});
    }

    Return<void> setInitialAttachApn_1_4(int32_t serial,
                                         const V1_4::DataProfileInfo& dataProfileInfo) override {
        auto cb = current();
        if (!cb) return android::hardware::Status::fromStatusT(android::NO_INIT);
        cb->remember(serial, Request::setInitialAttachApn_1_4);
        auto result = backend->setInitialAttachApn(serial, legacyProfile(dataProfileInfo),
                                                   dataProfileInfo.persistent, cb->roaming.load());
        if (!result.isOk()) cb->take(serial);
        return result;
    }

    template <class Profile>
    Return<void> setPersistentDataProfiles(int32_t serial, const hidl_vec<Profile>& profiles,
                                           Request request) {
        auto cb = current();
        if (!cb) return android::hardware::Status::fromStatusT(android::NO_INIT);
        cb->remember(serial, request);

        // Radio 1.0 programs persistent modem profiles only. Transient profiles
        // travel with the individual setupDataCall request.
        std::vector<V1_0::DataProfileInfo> persistent;
        for (const auto& profile : profiles) {
            if (!profile.persistent) continue;
            if (profile.profileId == V1_0::DataProfileId::INVALID) {
                return cb->setDataProfileResponse({V1_0::RadioResponseType::SOLICITED, serial,
                                                   V1_0::RadioError::INVALID_ARGUMENTS});
            }
            persistent.push_back(legacyProfile(profile));
        }
        if (persistent.empty()) {
            return cb->setDataProfileResponse({V1_0::RadioResponseType::SOLICITED, serial,
                                               V1_0::RadioError::NONE});
        }
        auto result = backend->setDataProfile(serial, persistent, cb->roaming.load());
        if (!result.isOk()) cb->take(serial);
        return result;
    }

    Return<void> setDataProfile_1_4(int32_t serial,
                                    const hidl_vec<V1_4::DataProfileInfo>& profiles) override {
        return setPersistentDataProfiles(serial, profiles, Request::setDataProfile_1_4);
    }

    Return<void> emergencyDial(int32_t serial, const V1_0::Dial& /* dialInfo */,
                               hidl_bitfield<V1_4::EmergencyServiceCategory> /* categories */,
                               const hidl_vec<hidl_string>& /* urns */,
                               V1_4::EmergencyCallRouting /* routing */,
                               bool /* hasKnownUserIntentEmergency */,
                               bool /* isTesting */) override {
        auto cb = current();
        if (!cb) return android::hardware::Status::fromStatusT(android::NO_INIT);
        V1_0::RadioResponseInfo info{V1_0::RadioResponseType::SOLICITED,
                                     static_cast<int32_t>(serial),
                                     V1_0::RadioError::REQUEST_NOT_SUPPORTED};
        return cb->client->emergencyDialResponse(info);
    }

    Return<void> startNetworkScan_1_4(int32_t serial,
                                      const V1_2::NetworkScanRequest& /* request */) override {
        auto cb = current();
        if (!cb) return android::hardware::Status::fromStatusT(android::NO_INIT);
        V1_0::RadioResponseInfo info{V1_0::RadioResponseType::SOLICITED,
                                     static_cast<int32_t>(serial),
                                     V1_0::RadioError::REQUEST_NOT_SUPPORTED};
        return cb->client->startNetworkScanResponse_1_4(info);
    }

    Return<void> getPreferredNetworkTypeBitmap(int32_t serial) override {
        auto cb = current();
        if (!cb) return android::hardware::Status::fromStatusT(android::NO_INIT);
        cb->remember(serial, Request::getPreferredNetworkTypeBitmap);
        auto result = backend->getPreferredNetworkType(serial);
        if (!result.isOk()) cb->take(serial);
        return result;
    }

    Return<void> setPreferredNetworkTypeBitmap(
        int32_t serial, hidl_bitfield<V1_4::RadioAccessFamily> networkTypeBitmap) override {
        auto cb = current();
        if (!cb) return android::hardware::Status::fromStatusT(android::NO_INIT);
        if (!compat::representable(networkTypeBitmap))
            return cb->client->setPreferredNetworkTypeBitmapResponse(
                {V1_0::RadioResponseType::SOLICITED, static_cast<int32_t>(serial),
                 V1_0::RadioError::MODE_NOT_SUPPORTED});
        cb->remember(serial, Request::setPreferredNetworkTypeBitmap);
        auto result = backend->setPreferredNetworkType(
            serial, compat::getNetworkTypeFromRaf(networkTypeBitmap));
        if (!result.isOk()) cb->take(serial);
        return result;
    }

    Return<void> setAllowedCarriers_1_4(int32_t serial,
                                        const V1_4::CarrierRestrictionsWithPriority& /* carriers */,
                                        V1_4::SimLockMultiSimPolicy /* multiSimPolicy */) override {
        auto cb = current();
        if (!cb) return android::hardware::Status::fromStatusT(android::NO_INIT);
        V1_0::RadioResponseInfo info{V1_0::RadioResponseType::SOLICITED,
                                     static_cast<int32_t>(serial),
                                     V1_0::RadioError::REQUEST_NOT_SUPPORTED};
        return cb->client->setAllowedCarriersResponse_1_4(info);
    }

    Return<void> getAllowedCarriers_1_4(int32_t serial) override {
        auto cb = current();
        if (!cb) return android::hardware::Status::fromStatusT(android::NO_INIT);
        V1_0::RadioResponseInfo info{V1_0::RadioResponseType::SOLICITED,
                                     static_cast<int32_t>(serial),
                                     V1_0::RadioError::REQUEST_NOT_SUPPORTED};
        return cb->client->getAllowedCarriersResponse_1_4(info, {}, {});
    }

    Return<void> getSignalStrength_1_4(int32_t serial) override {
        auto cb = current();
        if (!cb) return android::hardware::Status::fromStatusT(android::NO_INIT);
        V1_0::RadioResponseInfo info{V1_0::RadioResponseType::SOLICITED,
                                     static_cast<int32_t>(serial),
                                     V1_0::RadioError::REQUEST_NOT_SUPPORTED};
        return cb->client->getSignalStrengthResponse_1_4(info, {});
    }

    Return<void> setSignalStrengthReportingCriteria_1_5(
        int32_t serial, const V1_5::SignalThresholdInfo& /* signalThresholdInfo */,
        V1_5::AccessNetwork /* accessNetwork */) override {
        auto cb = current();
        if (!cb) return android::hardware::Status::fromStatusT(android::NO_INIT);
        V1_0::RadioResponseInfo info{V1_0::RadioResponseType::SOLICITED,
                                     static_cast<int32_t>(serial),
                                     V1_0::RadioError::REQUEST_NOT_SUPPORTED};
        return cb->client->setSignalStrengthReportingCriteriaResponse_1_5(info);
    }

    Return<void> setLinkCapacityReportingCriteria_1_5(
        int32_t serial, int32_t /* hysteresisMs */, int32_t /* hysteresisDlKbps */,
        int32_t /* hysteresisUlKbps */, const hidl_vec<int32_t>& /* thresholdsDownlinkKbps */,
        const hidl_vec<int32_t>& /* thresholdsUplinkKbps */,
        V1_5::AccessNetwork /* accessNetwork */) override {
        auto cb = current();
        if (!cb) return android::hardware::Status::fromStatusT(android::NO_INIT);
        V1_0::RadioResponseInfo info{V1_0::RadioResponseType::SOLICITED,
                                     static_cast<int32_t>(serial),
                                     V1_0::RadioError::REQUEST_NOT_SUPPORTED};
        return cb->client->setLinkCapacityReportingCriteriaResponse_1_5(info);
    }

    Return<void> enableUiccApplications(int32_t serial, bool /* enable */) override {
        auto cb = current();
        if (!cb) return android::hardware::Status::fromStatusT(android::NO_INIT);
        V1_0::RadioResponseInfo info{V1_0::RadioResponseType::SOLICITED,
                                     static_cast<int32_t>(serial),
                                     V1_0::RadioError::REQUEST_NOT_SUPPORTED};
        return cb->client->enableUiccApplicationsResponse(info);
    }

    Return<void> areUiccApplicationsEnabled(int32_t serial) override {
        auto cb = current();
        if (!cb) return android::hardware::Status::fromStatusT(android::NO_INIT);
        V1_0::RadioResponseInfo info{V1_0::RadioResponseType::SOLICITED,
                                     static_cast<int32_t>(serial),
                                     V1_0::RadioError::REQUEST_NOT_SUPPORTED};
        return cb->client->areUiccApplicationsEnabledResponse(info, {});
    }

    Return<void> setSystemSelectionChannels_1_5(
        int32_t serial, bool /* specifyChannels */,
        const hidl_vec<V1_5::RadioAccessSpecifier>& /* specifiers */) override {
        auto cb = current();
        if (!cb) return android::hardware::Status::fromStatusT(android::NO_INIT);
        V1_0::RadioResponseInfo info{V1_0::RadioResponseType::SOLICITED,
                                     static_cast<int32_t>(serial),
                                     V1_0::RadioError::REQUEST_NOT_SUPPORTED};
        return cb->client->setSystemSelectionChannelsResponse_1_5(info);
    }

    Return<void> startNetworkScan_1_5(int32_t serial,
                                      const V1_5::NetworkScanRequest& /* request */) override {
        auto cb = current();
        if (!cb) return android::hardware::Status::fromStatusT(android::NO_INIT);
        V1_0::RadioResponseInfo info{V1_0::RadioResponseType::SOLICITED,
                                     static_cast<int32_t>(serial),
                                     V1_0::RadioError::REQUEST_NOT_SUPPORTED};
        return cb->client->startNetworkScanResponse_1_5(info);
    }

    Return<void> setupDataCall_1_5(int32_t serial, V1_5::AccessNetwork /* accessNetwork */,
                                   const V1_5::DataProfileInfo& /* dataProfileInfo */,
                                   bool /* roamingAllowed */, V1_2::DataRequestReason /* reason */,
                                   const hidl_vec<V1_5::LinkAddress>& /* addresses */,
                                   const hidl_vec<hidl_string>& /* dnses */) override {
        auto cb = current();
        if (!cb) return android::hardware::Status::fromStatusT(android::NO_INIT);
        V1_0::RadioResponseInfo info{V1_0::RadioResponseType::SOLICITED,
                                     static_cast<int32_t>(serial),
                                     V1_0::RadioError::REQUEST_NOT_SUPPORTED};
        return cb->client->setupDataCallResponse_1_5(info, {});
    }

    Return<void> setInitialAttachApn_1_5(int32_t serial,
                                         const V1_5::DataProfileInfo& dataProfileInfo) override {
        auto cb = current();
        if (!cb) return android::hardware::Status::fromStatusT(android::NO_INIT);
        cb->remember(serial, Request::setInitialAttachApn_1_5);
        auto result = backend->setInitialAttachApn(serial, legacyProfile(dataProfileInfo),
                                                   dataProfileInfo.persistent, cb->roaming.load());
        if (!result.isOk()) cb->take(serial);
        return result;
    }

    Return<void> setDataProfile_1_5(int32_t serial,
                                    const hidl_vec<V1_5::DataProfileInfo>& profiles) override {
        return setPersistentDataProfiles(serial, profiles, Request::setDataProfile_1_5);
    }

    Return<void> setRadioPower_1_5(int32_t serial, bool powerOn, bool /* forEmergencyCall */,
                                   bool /* preferredForEmergencyCall */) override {
        auto cb = current();
        if (!cb) return android::hardware::Status::fromStatusT(android::NO_INIT);
        cb->remember(serial, Request::setRadioPower_1_5);
        auto result = backend->setRadioPower(serial, powerOn);
        if (!result.isOk()) cb->take(serial);
        return result;
    }

    Return<void> setIndicationFilter_1_5(
        int32_t serial, hidl_bitfield<V1_5::IndicationFilter> indicationFilter) override {
        auto cb = current();
        if (!cb) return android::hardware::Status::fromStatusT(android::NO_INIT);
        cb->remember(serial, Request::setIndicationFilter_1_5);
        auto result = backend->setIndicationFilter(serial, indicationFilter & 7u);
        if (!result.isOk()) cb->take(serial);
        return result;
    }

    Return<void> getBarringInfo(int32_t serial) override {
        auto cb = current();
        if (!cb) return android::hardware::Status::fromStatusT(android::NO_INIT);
        V1_0::RadioResponseInfo info{V1_0::RadioResponseType::SOLICITED,
                                     static_cast<int32_t>(serial),
                                     V1_0::RadioError::REQUEST_NOT_SUPPORTED};
        return cb->client->getBarringInfoResponse(info, {}, {});
    }

    Return<void> getVoiceRegistrationState_1_5(int32_t serial) override {
        auto cb = current();
        if (!cb) return android::hardware::Status::fromStatusT(android::NO_INIT);
        cb->remember(serial, Request::getVoiceRegistrationState_1_5);
        auto result = backend->getVoiceRegistrationState(serial);
        if (!result.isOk()) cb->take(serial);
        return result;
    }

    Return<void> getDataRegistrationState_1_5(int32_t serial) override {
        auto cb = current();
        if (!cb) return android::hardware::Status::fromStatusT(android::NO_INIT);
        cb->remember(serial, Request::getDataRegistrationState_1_5);
        auto result = backend->getDataRegistrationState(serial);
        if (!result.isOk()) cb->take(serial);
        return result;
    }

    Return<void> setNetworkSelectionModeManual_1_5(int32_t serial,
                                                   const hidl_string& operatorNumeric,
                                                   V1_5::RadioAccessNetworks ran) override {
        auto cb = current();
        if (!cb) return android::hardware::Status::fromStatusT(android::NO_INIT);
        cb->remember(serial, Request::setNetworkSelectionModeManual_1_5);
        // Balong's legacy manual selection accepts PLMN[,AcT].
        std::string selection = operatorNumeric.c_str();
        switch (ran) {
            case V1_5::RadioAccessNetworks::GERAN: selection += ",0"; break;
            case V1_5::RadioAccessNetworks::UTRAN: selection += ",2"; break;
            case V1_5::RadioAccessNetworks::EUTRAN: selection += ",7"; break;
            default: break;
        }
        auto result = backend->setNetworkSelectionModeManual(serial, selection);
        if (!result.isOk()) cb->take(serial);
        return result;
    }

    Return<void> sendCdmaSmsExpectMore(int32_t serial,
                                       const V1_0::CdmaSmsMessage& /* sms */) override {
        auto cb = current();
        if (!cb) return android::hardware::Status::fromStatusT(android::NO_INIT);
        V1_0::RadioResponseInfo info{V1_0::RadioResponseType::SOLICITED,
                                     static_cast<int32_t>(serial),
                                     V1_0::RadioError::REQUEST_NOT_SUPPORTED};
        return cb->client->sendCdmaSmsExpectMoreResponse(info, {});
    }

    Return<void> supplySimDepersonalization(int32_t serial, V1_5::PersoSubstate /* persoType */,
                                            const hidl_string& /* controlKey */) override {
        auto cb = current();
        if (!cb) return android::hardware::Status::fromStatusT(android::NO_INIT);
        V1_0::RadioResponseInfo info{V1_0::RadioResponseType::SOLICITED,
                                     static_cast<int32_t>(serial),
                                     V1_0::RadioError::REQUEST_NOT_SUPPORTED};
        return cb->client->supplySimDepersonalizationResponse(info, {}, {});
    }

    Return<void> setRadioPower_1_6(int32_t serial, bool powerOn, bool /* forEmergencyCall */,
                                   bool /* preferredForEmergencyCall */) override {
        auto cb = current();
        if (!cb) return android::hardware::Status::fromStatusT(android::NO_INIT);
        cb->remember(serial, Request::setRadioPower_1_6);
        auto result = backend->setRadioPower(serial, powerOn);
        if (!result.isOk()) cb->take(serial);
        return result;
    }

    Return<void> getDataCallList_1_6(int32_t serial) override {
        auto cb = current();
        if (!cb) return android::hardware::Status::fromStatusT(android::NO_INIT);
        cb->remember(serial, Request::getDataCallList_1_6);
        auto result = backend->getDataCallList(serial);
        if (!result.isOk()) cb->take(serial);
        return result;
    }

    Return<void> setupDataCall_1_6(int32_t serial, V1_5::AccessNetwork accessNetwork,
                                   const V1_5::DataProfileInfo& dataProfileInfo,
                                   bool roamingAllowed, V1_2::DataRequestReason reason,
                                   const hidl_vec<V1_5::LinkAddress>& /* addresses */,
                                   const hidl_vec<hidl_string>& /* dnses */, int32_t pduSessionId,
                                   const V1_6::OptionalSliceInfo& sliceInfo,
                                   const V1_6::OptionalTrafficDescriptor& trafficDescriptor,
                                   bool /* matchAllRuleAllowed */) override {
        auto cb = current();
        if (!cb) return android::hardware::Status::fromStatusT(android::NO_INIT);
        if (reason != V1_2::DataRequestReason::NORMAL ||
            sliceInfo.getDiscriminator() != V1_6::OptionalSliceInfo::hidl_discriminator::noinit ||
            pduSessionId > 0 ||
            (trafficDescriptor.getDiscriminator() ==
                 V1_6::OptionalTrafficDescriptor::hidl_discriminator::value &&
             (trafficDescriptor.value().osAppId.getDiscriminator() !=
                  V1_6::OptionalOsAppId::hidl_discriminator::noinit ||
              (trafficDescriptor.value().dnn.getDiscriminator() ==
                   V1_6::OptionalDnn::hidl_discriminator::value &&
               trafficDescriptor.value().dnn.value() != dataProfileInfo.apn)))) {
            return cb->client->setupDataCallResponse_1_6(
                {V1_0::RadioResponseType::SOLICITED, serial,
                 V1_6::RadioError::REQUEST_NOT_SUPPORTED},
                {});
        }
        cb->remember(serial, Request::setupDataCall_1_6);
        auto result =
            backend->setupDataCall(serial, radioTechnology(static_cast<int32_t>(accessNetwork)),
                                   legacyProfile(dataProfileInfo), dataProfileInfo.persistent,
                                   roamingAllowed, cb->roaming.load());
        if (!result.isOk()) cb->take(serial);
        return result;
    }

    Return<void> sendSms_1_6(int32_t serial, const V1_0::GsmSmsMessage& message) override {
        auto cb = current();
        if (!cb) return android::hardware::Status::fromStatusT(android::NO_INIT);
        cb->remember(serial, Request::sendSms_1_6);
        auto result = backend->sendSms(serial, message);
        if (!result.isOk()) cb->take(serial);
        return result;
    }

    Return<void> sendSmsExpectMore_1_6(int32_t serial,
                                       const V1_0::GsmSmsMessage& message) override {
        auto cb = current();
        if (!cb) return android::hardware::Status::fromStatusT(android::NO_INIT);
        cb->remember(serial, Request::sendSmsExpectMore_1_6);
        auto result = backend->sendSMSExpectMore(serial, message);
        if (!result.isOk()) cb->take(serial);
        return result;
    }

    Return<void> sendCdmaSms_1_6(int32_t serial, const V1_0::CdmaSmsMessage& sms) override {
        auto cb = current();
        if (!cb) return android::hardware::Status::fromStatusT(android::NO_INIT);
        cb->remember(serial, Request::sendCdmaSms_1_6);
        auto result = backend->sendCdmaSms(serial, sms);
        if (!result.isOk()) cb->take(serial);
        return result;
    }

    Return<void> sendCdmaSmsExpectMore_1_6(int32_t serial,
                                           const V1_0::CdmaSmsMessage& /* sms */) override {
        auto cb = current();
        if (!cb) return android::hardware::Status::fromStatusT(android::NO_INIT);
        V1_6::RadioResponseInfo info{V1_0::RadioResponseType::SOLICITED,
                                     static_cast<int32_t>(serial),
                                     V1_6::RadioError::REQUEST_NOT_SUPPORTED};
        return cb->client->sendCdmaSmsExpectMoreResponse_1_6(info, {});
    }

    Return<void> setSimCardPower_1_6(int32_t serial, V1_1::CardPowerState powerUp) override {
        auto cb = current();
        if (!cb) return android::hardware::Status::fromStatusT(android::NO_INIT);
        cb->remember(serial, Request::setSimCardPower_1_6);
        auto result = backend->setSimCardPower_1_1(serial, powerUp);
        if (!result.isOk()) cb->take(serial);
        return result;
    }

    Return<void> setNrDualConnectivityState(
        int32_t serial, V1_6::NrDualConnectivityState /* nrDualConnectivityState */) override {
        auto cb = current();
        if (!cb) return android::hardware::Status::fromStatusT(android::NO_INIT);
        V1_6::RadioResponseInfo info{V1_0::RadioResponseType::SOLICITED,
                                     static_cast<int32_t>(serial),
                                     V1_6::RadioError::REQUEST_NOT_SUPPORTED};
        return cb->client->setNrDualConnectivityStateResponse(info);
    }

    Return<void> isNrDualConnectivityEnabled(int32_t serial) override {
        auto cb = current();
        if (!cb) return android::hardware::Status::fromStatusT(android::NO_INIT);
        V1_6::RadioResponseInfo info{V1_0::RadioResponseType::SOLICITED,
                                     static_cast<int32_t>(serial),
                                     V1_6::RadioError::REQUEST_NOT_SUPPORTED};
        return cb->client->isNrDualConnectivityEnabledResponse(info, {});
    }

    Return<void> allocatePduSessionId(int32_t serial) override {
        auto cb = current();
        if (!cb) return android::hardware::Status::fromStatusT(android::NO_INIT);
        V1_6::RadioResponseInfo info{V1_0::RadioResponseType::SOLICITED,
                                     static_cast<int32_t>(serial),
                                     V1_6::RadioError::REQUEST_NOT_SUPPORTED};
        return cb->client->allocatePduSessionIdResponse(info, {});
    }

    Return<void> releasePduSessionId(int32_t serial, int32_t /* id */) override {
        auto cb = current();
        if (!cb) return android::hardware::Status::fromStatusT(android::NO_INIT);
        V1_6::RadioResponseInfo info{V1_0::RadioResponseType::SOLICITED,
                                     static_cast<int32_t>(serial),
                                     V1_6::RadioError::REQUEST_NOT_SUPPORTED};
        return cb->client->releasePduSessionIdResponse(info);
    }

    Return<void> startHandover(int32_t serial, int32_t /* callId */) override {
        auto cb = current();
        if (!cb) return android::hardware::Status::fromStatusT(android::NO_INIT);
        V1_6::RadioResponseInfo info{V1_0::RadioResponseType::SOLICITED,
                                     static_cast<int32_t>(serial),
                                     V1_6::RadioError::REQUEST_NOT_SUPPORTED};
        return cb->client->startHandoverResponse(info);
    }

    Return<void> cancelHandover(int32_t serial, int32_t /* callId */) override {
        auto cb = current();
        if (!cb) return android::hardware::Status::fromStatusT(android::NO_INIT);
        V1_6::RadioResponseInfo info{V1_0::RadioResponseType::SOLICITED,
                                     static_cast<int32_t>(serial),
                                     V1_6::RadioError::REQUEST_NOT_SUPPORTED};
        return cb->client->cancelHandoverResponse(info);
    }

    Return<void> setAllowedNetworkTypesBitmap(
        uint32_t serial, hidl_bitfield<V1_4::RadioAccessFamily> networkTypeBitmap) override {
        auto cb = current();
        if (!cb) return android::hardware::Status::fromStatusT(android::NO_INIT);
        if (!compat::representable(networkTypeBitmap))
            return cb->client->setAllowedNetworkTypesBitmapResponse(
                {V1_0::RadioResponseType::SOLICITED, static_cast<int32_t>(serial),
                 V1_6::RadioError::MODE_NOT_SUPPORTED});
        cb->remember(serial, Request::setAllowedNetworkTypesBitmap);
        auto result = backend->setPreferredNetworkType(
            serial, compat::getNetworkTypeFromRaf(networkTypeBitmap));
        if (!result.isOk()) cb->take(serial);
        return result;
    }

    Return<void> getAllowedNetworkTypesBitmap(int32_t serial) override {
        auto cb = current();
        if (!cb) return android::hardware::Status::fromStatusT(android::NO_INIT);
        cb->remember(serial, Request::getAllowedNetworkTypesBitmap);
        auto result = backend->getPreferredNetworkType(serial);
        if (!result.isOk()) cb->take(serial);
        return result;
    }

    Return<void> setDataThrottling(int32_t serial,
                                   V1_6::DataThrottlingAction /* dataThrottlingAction */,
                                   int64_t /* completionDurationMillis */) override {
        auto cb = current();
        if (!cb) return android::hardware::Status::fromStatusT(android::NO_INIT);
        V1_6::RadioResponseInfo info{V1_0::RadioResponseType::SOLICITED,
                                     static_cast<int32_t>(serial),
                                     V1_6::RadioError::REQUEST_NOT_SUPPORTED};
        return cb->client->setDataThrottlingResponse(info);
    }

    Return<void> emergencyDial_1_6(int32_t serial, const V1_0::Dial& /* dialInfo */,
                                   hidl_bitfield<V1_4::EmergencyServiceCategory> /* categories */,
                                   const hidl_vec<hidl_string>& /* urns */,
                                   V1_4::EmergencyCallRouting /* routing */,
                                   bool /* hasKnownUserIntentEmergency */,
                                   bool /* isTesting */) override {
        auto cb = current();
        if (!cb) return android::hardware::Status::fromStatusT(android::NO_INIT);
        V1_0::RadioResponseInfo info{V1_0::RadioResponseType::SOLICITED,
                                     static_cast<int32_t>(serial),
                                     V1_0::RadioError::REQUEST_NOT_SUPPORTED};
        return cb->client->emergencyDialResponse(info);
    }

    Return<void> getSystemSelectionChannels(int32_t serial) override {
        auto cb = current();
        if (!cb) return android::hardware::Status::fromStatusT(android::NO_INIT);
        V1_6::RadioResponseInfo info{V1_0::RadioResponseType::SOLICITED,
                                     static_cast<int32_t>(serial),
                                     V1_6::RadioError::REQUEST_NOT_SUPPORTED};
        return cb->client->getSystemSelectionChannelsResponse(info, {});
    }

    Return<void> getCellInfoList_1_6(int32_t serial) override {
        auto cb = current();
        if (!cb) return android::hardware::Status::fromStatusT(android::NO_INIT);
        cb->remember(serial, Request::getCellInfoList_1_6);
        auto result = backend->getCellInfoList(serial);
        if (!result.isOk()) cb->take(serial);
        return result;
    }

    Return<void> getVoiceRegistrationState_1_6(int32_t serial) override {
        auto cb = current();
        if (!cb) return android::hardware::Status::fromStatusT(android::NO_INIT);
        cb->remember(serial, Request::getVoiceRegistrationState_1_6);
        auto result = backend->getVoiceRegistrationState(serial);
        if (!result.isOk()) cb->take(serial);
        return result;
    }

    Return<void> getSignalStrength_1_6(int32_t serial) override {
        auto cb = current();
        if (!cb) return android::hardware::Status::fromStatusT(android::NO_INIT);
        cb->remember(serial, Request::getSignalStrength_1_6);
        auto result = backend->getSignalStrength(serial);
        if (!result.isOk()) cb->take(serial);
        return result;
    }

    Return<void> getDataRegistrationState_1_6(int32_t serial) override {
        auto cb = current();
        if (!cb) return android::hardware::Status::fromStatusT(android::NO_INIT);
        cb->remember(serial, Request::getDataRegistrationState_1_6);
        auto result = backend->getDataRegistrationState(serial);
        if (!result.isOk()) cb->take(serial);
        return result;
    }

    Return<void> getCurrentCalls_1_6(int32_t serial) override {
        auto cb = current();
        if (!cb) return android::hardware::Status::fromStatusT(android::NO_INIT);
        cb->remember(serial, Request::getCurrentCalls_1_6);
        auto result = backend->getCurrentCalls(serial);
        if (!result.isOk()) cb->take(serial);
        return result;
    }

    Return<void> getSlicingConfig(int32_t serial) override {
        auto cb = current();
        if (!cb) return android::hardware::Status::fromStatusT(android::NO_INIT);
        V1_6::RadioResponseInfo info{V1_0::RadioResponseType::SOLICITED,
                                     static_cast<int32_t>(serial),
                                     V1_6::RadioError::REQUEST_NOT_SUPPORTED};
        return cb->client->getSlicingConfigResponse(info, {});
    }

    Return<void> setCarrierInfoForImsiEncryption_1_6(
        int32_t serial, const V1_6::ImsiEncryptionInfo& /* imsiEncryptionInfo */) override {
        auto cb = current();
        if (!cb) return android::hardware::Status::fromStatusT(android::NO_INIT);
        V1_0::RadioResponseInfo info{V1_0::RadioResponseType::SOLICITED,
                                     static_cast<int32_t>(serial),
                                     V1_0::RadioError::REQUEST_NOT_SUPPORTED};
        return cb->client->setCarrierInfoForImsiEncryptionResponse(info);
    }

    Return<void> getSimPhonebookRecords(int32_t serial) override {
        auto cb = current();
        if (!cb) return android::hardware::Status::fromStatusT(android::NO_INIT);
        V1_6::RadioResponseInfo info{V1_0::RadioResponseType::SOLICITED,
                                     static_cast<int32_t>(serial),
                                     V1_6::RadioError::REQUEST_NOT_SUPPORTED};
        return cb->client->getSimPhonebookRecordsResponse(info);
    }

    Return<void> getSimPhonebookCapacity(int32_t serial) override {
        auto cb = current();
        if (!cb) return android::hardware::Status::fromStatusT(android::NO_INIT);
        V1_6::RadioResponseInfo info{V1_0::RadioResponseType::SOLICITED,
                                     static_cast<int32_t>(serial),
                                     V1_6::RadioError::REQUEST_NOT_SUPPORTED};
        return cb->client->getSimPhonebookCapacityResponse(info, {});
    }

    Return<void> updateSimPhonebookRecords(
        int32_t serial, const V1_6::PhonebookRecordInfo& /* recordInfo */) override {
        auto cb = current();
        if (!cb) return android::hardware::Status::fromStatusT(android::NO_INIT);
        V1_6::RadioResponseInfo info{V1_0::RadioResponseType::SOLICITED,
                                     static_cast<int32_t>(serial),
                                     V1_6::RadioError::REQUEST_NOT_SUPPORTED};
        return cb->client->updateSimPhonebookRecordsResponse(info, {});
    }
};
