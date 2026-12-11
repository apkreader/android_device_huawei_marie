// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <climits>
#include <sstream>
#include <vector>

static V1_6::RadioResponseInfo modern(const V1_0::RadioResponseInfo& info) {
    return {info.type, info.serial, static_cast<V1_6::RadioError>(info.error)};
}

static V1_5::CardStatus modern(const V1_0::CardStatus& card, unsigned slot) {
    V1_5::CardStatus out{};
    out.base.base.base = card;
    out.base.base.physicalSlotId = slot;
    out.applications.resize(card.applications.size());
    for (size_t i = 0; i < card.applications.size(); ++i) {
        out.applications[i].base = card.applications[i];
        out.applications[i].persoSubstate =
            static_cast<V1_5::PersoSubstate>(card.applications[i].persoSubstate);
    }
    return out;
}

static V1_6::LteSignalStrength modern(const V1_0::LteSignalStrength& in) {
    V1_6::LteSignalStrength out{};
    out.base = in;
    // Balong can put signed dBm/dB in these unsigned HIDL magnitude fields.
    const auto rsrp = static_cast<int32_t>(in.rsrp);
    const auto rsrq = static_cast<int32_t>(in.rsrq);
    if (rsrp >= -140 && rsrp <= -44) out.base.rsrp = -rsrp;
    if (rsrq >= -20 && rsrq <= -3) out.base.rsrq = -rsrq;
    out.cqiTableIndex = INT_MAX;
    return out;
}

static V1_6::SignalStrength modern(const V1_0::SignalStrength& in) {
    V1_6::SignalStrength out{};
    out.gsm = in.gw;
    out.cdma = in.cdma;
    out.evdo = in.evdo;
    out.lte = modern(in.lte);
    out.tdscdma = {99, 99, static_cast<uint32_t>(in.tdScdma.rscp)};
    out.wcdma = {{99, 99}, 255, 255};
    out.nr.base = {INT_MAX, INT_MAX, INT_MAX, INT_MAX, INT_MAX, INT_MAX};
    out.nr.csiCqiTableIndex = INT_MAX;
    return out;
}

static V1_5::CellIdentity modern(const V1_0::CellIdentity& old, hidl_string& plmn) {
    V1_5::CellIdentity id{};
    auto setPlmn = [&](const auto& cell) {
        if (cell.mcc.size() == 3 && (cell.mnc.size() == 2 || cell.mnc.size() == 3))
            plmn = std::string(cell.mcc) + std::string(cell.mnc);
    };
    switch (old.cellInfoType) {
        case V1_0::CellInfoType::GSM:
            if (old.cellIdentityGsm.size() == 1) {
                V1_5::CellIdentityGsm cell{};
                cell.base.base = old.cellIdentityGsm[0];
                setPlmn(cell.base.base);
                id.gsm(cell);
            }
            break;
        case V1_0::CellInfoType::WCDMA:
            if (old.cellIdentityWcdma.size() == 1) {
                V1_5::CellIdentityWcdma cell{};
                cell.base.base = old.cellIdentityWcdma[0];
                setPlmn(cell.base.base);
                id.wcdma(cell);
            }
            break;
        case V1_0::CellInfoType::TD_SCDMA:
            if (old.cellIdentityTdscdma.size() == 1) {
                V1_5::CellIdentityTdscdma cell{};
                cell.base.base = old.cellIdentityTdscdma[0];
                cell.base.uarfcn = INT_MAX;
                setPlmn(cell.base.base);
                id.tdscdma(cell);
            }
            break;
        case V1_0::CellInfoType::LTE:
            if (old.cellIdentityLte.size() == 1) {
                V1_5::CellIdentityLte cell{};
                cell.base.base = old.cellIdentityLte[0];
                cell.base.bandwidth = INT_MAX;
                setPlmn(cell.base.base);
                id.lte(cell);
            }
            break;
        case V1_0::CellInfoType::CDMA:
            if (old.cellIdentityCdma.size() == 1) {
                V1_2::CellIdentityCdma cell{};
                cell.base = old.cellIdentityCdma[0];
                id.cdma(cell);
            }
            break;
        default:
            break;
    }
    return id;
}

template <class Result, class Legacy>
static Result registration(const Legacy& old, int32_t reason) {
    Result out{};
    out.regState = old.regState;
    out.rat = static_cast<decltype(out.rat)>(old.rat);
    out.reasonForDenial = static_cast<V1_5::RegistrationFailCause>(reason);
    out.cellIdentity = modern(old.cellIdentity, out.registeredPlmn);
    return out;
}

template <class T, class U, class Convert>
static hidl_vec<T> convertList(const hidl_vec<U>& in, Convert convert) {
    hidl_vec<T> out;
    out.resize(in.size());
    for (size_t i = 0; i < in.size(); ++i) out[i] = convert(in[i]);
    return out;
}

static hidl_vec<hidl_string> split(const hidl_string& in) {
    std::istringstream input{std::string(in)};
    std::vector<hidl_string> words;
    for (std::string word; input >> word;) words.emplace_back(word);
    return words;
}

static V1_6::SetupDataCallResult modern(const V1_0::SetupDataCallResult& in) {
    V1_6::SetupDataCallResult out{};
    out.cause = static_cast<V1_6::DataCallFailCause>(in.status);
    out.suggestedRetryTime = in.suggestedRetryTime;
    out.cid = in.cid;
    out.active = static_cast<V1_4::DataConnActiveStatus>(in.active);
    out.type = V1_4::PdpProtocolType::UNKNOWN;
    for (auto protocol : android::hardware::hidl_enum_range<V1_4::PdpProtocolType>{})
        if (V1_4::toString(protocol) == std::string(in.type)) out.type = protocol;
    out.ifname = in.ifname;
    out.addresses = convertList<V1_5::LinkAddress>(split(in.addresses), [](const auto& text) {
        V1_5::LinkAddress address{};
        address.address = text;
        address.deprecationTime = UINT64_MAX;
        address.expirationTime = UINT64_MAX;
        return address;
    });
    out.dnses = split(in.dnses);
    out.gateways = split(in.gateways);
    out.pcscf = split(in.pcscf);
    out.mtuV4 = out.mtuV6 = in.mtu;
    return out;
}

static int32_t profileMtu(const V1_4::DataProfileInfo& p) { return p.mtu; }
static int32_t profileMtu(const V1_5::DataProfileInfo& p) {
    if (!p.mtuV4 || !p.mtuV6) return std::max(p.mtuV4, p.mtuV6);
    return std::min(p.mtuV4, p.mtuV6);
}
template <class Profile>
static V1_0::DataProfileInfo legacyProfile(const Profile& in) {
    V1_0::DataProfileInfo out{};
    out.profileId = in.profileId;
    out.apn = in.apn;
    out.protocol = V1_4::toString(in.protocol);
    out.roamingProtocol = V1_4::toString(in.roamingProtocol);
    out.authType = in.authType;
    out.user = in.user;
    out.password = in.password;
    out.type = in.type;
    out.maxConnsTime = in.maxConnsTime;
    out.maxConns = in.maxConns;
    out.waitTime = in.waitTime;
    out.enabled = in.enabled;
    out.supportedApnTypesBitmap = in.supportedApnTypesBitmap;
    out.bearerBitmap = in.bearerBitmap;
    out.mtu = profileMtu(in);
    return out;
}

static V1_0::RadioTechnology radioTechnology(int32_t access) {
    using Tech = V1_0::RadioTechnology;
    switch (static_cast<V1_2::AccessNetwork>(access)) {
        case V1_2::AccessNetwork::GERAN:
            return Tech::GSM;
        case V1_2::AccessNetwork::UTRAN:
            return Tech::UMTS;
        case V1_2::AccessNetwork::EUTRAN:
            return Tech::LTE;
        case V1_2::AccessNetwork::CDMA2000:
            return Tech::ONE_X_RTT;
        case V1_2::AccessNetwork::IWLAN:
            return Tech::IWLAN;
        default:
            return Tech::UNKNOWN;
    }
}

static hidl_vec<V1_6::CellInfo> modernCells(const hidl_vec<V1_0::CellInfo>& records) {
    std::vector<V1_6::CellInfo> cells;
    for (const auto& in : records) {
        V1_6::CellInfo cell{};
        cell.registered = in.registered;
        cell.connectionStatus = in.registered ? V1_2::CellConnectionStatus::PRIMARY_SERVING
                                              : V1_2::CellConnectionStatus::NONE;
        switch (in.cellInfoType) {
            case V1_0::CellInfoType::GSM: {
                if (in.gsm.size() != 1) continue;
                const auto& src = in.gsm[0];
                V1_5::CellInfoGsm dst{};
                dst.cellIdentityGsm.base.base = src.cellIdentityGsm;
                dst.signalStrengthGsm = src.signalStrengthGsm;
                cell.ratSpecificInfo.gsm(dst);
                break;
            }
            case V1_0::CellInfoType::LTE: {
                if (in.lte.size() != 1) continue;
                const auto& src = in.lte[0];
                V1_6::CellInfoLte dst{};
                dst.cellIdentityLte.base.base = src.cellIdentityLte;
                dst.cellIdentityLte.base.bandwidth = INT_MAX;
                dst.signalStrengthLte = modern(src.signalStrengthLte);
                cell.ratSpecificInfo.lte(dst);
                break;
            }
            case V1_0::CellInfoType::WCDMA: {
                if (in.wcdma.size() != 1) continue;
                const auto& src = in.wcdma[0];
                V1_5::CellInfoWcdma dst{};
                dst.cellIdentityWcdma.base.base = src.cellIdentityWcdma;
                dst.signalStrengthWcdma = {src.signalStrengthWcdma, 255, 255};
                cell.ratSpecificInfo.wcdma(dst);
                break;
            }
            case V1_0::CellInfoType::TD_SCDMA: {
                if (in.tdscdma.size() != 1) continue;
                const auto& src = in.tdscdma[0];
                V1_5::CellInfoTdscdma dst{};
                dst.cellIdentityTdscdma.base.base = src.cellIdentityTdscdma;
                dst.cellIdentityTdscdma.base.uarfcn = INT_MAX;
                dst.signalStrengthTdscdma = {99, 99,
                                             static_cast<uint32_t>(src.signalStrengthTdscdma.rscp)};
                cell.ratSpecificInfo.tdscdma(dst);
                break;
            }
            case V1_0::CellInfoType::CDMA: {
                if (in.cdma.size() != 1) continue;
                const auto& src = in.cdma[0];
                V1_2::CellInfoCdma dst{};
                dst.cellIdentityCdma.base = src.cellIdentityCdma;
                dst.signalStrengthCdma = src.signalStrengthCdma;
                dst.signalStrengthEvdo = src.signalStrengthEvdo;
                cell.ratSpecificInfo.cdma(dst);
                break;
            }
            default:
                continue;
        }
        cells.push_back(cell);
    }
    return cells;
}
