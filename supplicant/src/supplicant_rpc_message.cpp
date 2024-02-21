/*
 * Copyright (c) 2024 Qualcomm Innovation Center, Inc. All rights reserved.
 * SPDX-License-Identifier: BSD-3-Clause-Clear
 */

#include <chrono>
#include <map>
#include <mutex>

#include <aidl/android/hardware/wifi/supplicant/ISupplicantCallback.h>
#ifdef CONFIG_RPC_P2P
#include <aidl/android/hardware/wifi/supplicant/ISupplicantP2pIfaceCallback.h>
#endif
#include <aidl/android/hardware/wifi/supplicant/ISupplicantStaIfaceCallback.h>
#include <aidl/android/hardware/wifi/supplicant/ISupplicantStaNetworkCallback.h>

#include <common_util.h>
#include <someip_api.h>
#include <supplicant_someip_def.h>
#include <supplicant_sta_iface_msg.h>
#include <supplicant_sta_network_msg.h>
#include <utils/Log.h>

#include "aidl_rpc_manager.h"
#include "supplicant_rpc_message.h"

#define MAX_SOMEIP_START_TIMEOUT_IN_SEC     60

#define WAIT_REPLY_TIMEOUT_MICROSECOND      500

typedef std::function<void(uint8_t*, size_t)> event_handler;

static std::mutex mutex;
static std::condition_variable condition;
static uint16_t current_request_id;
static vector<uint8_t> reply_message;

enum SupplicantMessageType {
	SUPPLICANT_MSG_TYPE_INVALID,
	SUPPLICANT_MSG_TYPE_EVENT,
	SUPPLICANT_MSG_TYPE_RESPONSE,
	SUPPLICANT_MSG_TYPE_NON_STANDARD_REQUEST
};

static bool SupplicantStaIfaceParseInstanceId(uint8_t *data,
	size_t length, int32_t& sta_iface_id)
{
	if (!data || length < 4) {
		ALOGE("Event parse: invalid data length %d", length);
		return false;
	}

	sta_iface_id = CONVERT_INT32_FROM_VECTOR(data, length - 4);

	return true;
}

static bool SupplicantStaNetworkParseInstanceId(uint8_t *data,
	size_t length, int32_t& sta_iface_id, int32_t& network_id)
{
	if (!data || length < 8) {
		ALOGE("Event parse: invalid data length %d", length);
		return false;
	}

	sta_iface_id = CONVERT_INT32_FROM_VECTOR(data, length - 8);
	network_id = CONVERT_INT32_FROM_VECTOR(data, length - 4);

	return true;
}

template <typename ParamType>
static bool SupplicantStaIfaceParseEvent(uint8_t *data, size_t length,
	int32_t& sta_iface_id, ParamType& param,
	bool (*ParseIndFunc)(uint8_t*, size_t, ParamType&))
{
	if (!SupplicantStaIfaceParseInstanceId(data, length, sta_iface_id))
		return false;

	if (ParseIndFunc) {
		return ParseIndFunc(data, length - 4, param);
	} else {
		ALOGE("Event parse: invalid indicate parser func");
		return false;
	}
}

template <typename ParamType>
static bool SupplicantStaNetworkParseEvent(uint8_t *data, size_t length,
	int32_t& sta_iface_id, int32_t& network_id, ParamType& param,
	bool (*ParseIndFunc)(uint8_t*, size_t, ParamType&))
{
	if (!SupplicantStaNetworkParseInstanceId(
		data, length, sta_iface_id, network_id))
		return false;

	if (ParseIndFunc) {
		return ParseIndFunc(data, length - 8, param);
	} else {
		ALOGE("Event parse: invalid indicate parser func");
		return false;
	}
}

template <typename CallbackFuncT, typename... Args>
static void SupplicantRpcCallStaIfaceCallback(int32_t sta_iface_id,
	CallbackFuncT&& cb_func, Args&&... args)
{
	AidlRpcManager *manager = AidlRpcManager::getInstance();
	if (!manager)
		return;

	const std::string ifname =
		manager->getStaIfaceNameByInstanceId(sta_iface_id);
	ALOGD("Supplicant StaIface name: %s instanceId: %d",
		ifname.c_str(), sta_iface_id);

	const std::function<
		ndk::ScopedAStatus(
			std::shared_ptr<ISupplicantStaIfaceCallback>)> func = 
		std::bind(cb_func, std::placeholders::_1,
			std::forward<Args>(args)...);
	manager->callWithEachStaIfaceCallback(ifname, func);
}

template <typename CallbackFuncT, typename... Args>
static void SupplicantRpcCallStaNetworkCallback(int32_t sta_iface_id,
	int32_t network_id, CallbackFuncT&& cb_func, Args&&... args)
{
	AidlRpcManager *manager = AidlRpcManager::getInstance();
	if (!manager)
		return;

	const std::string name =
		manager->getStaNetworkNameByInstanceId(sta_iface_id, network_id);
	ALOGD("Supplicant StaNetwork name: %s instanceId: %d",
	      name.c_str(), network_id);

        const std::function<
		ndk::ScopedAStatus(
			std::shared_ptr<ISupplicantStaNetworkCallback>)> func =
		std::bind(cb_func, std::placeholders::_1,
			std::forward<Args>(args)...);
        manager->callWithEachStaNetworkCallback(name, func);
}

/* Event Handler Functions */
static void SupplicantRpcStaIfaceEventAnqpQueryDone(uint8_t *data, size_t length)
{
	int32_t sta_iface_id;
	OnAnqpQueryDoneIndStaIfaceParam param;
	if (!SupplicantStaIfaceParseEvent(data, length, sta_iface_id, param,
		&SupplicantStaIfaceParseOnAnqpQueryDoneInd))
		return;

	SupplicantRpcCallStaIfaceCallback(sta_iface_id,
		&ISupplicantStaIfaceCallback::onAnqpQueryDone,
		param.bssid, param.data, param.hs20Data);
}

static void SupplicantRpcStaIfaceEventAssociationRejected(uint8_t *data,
	size_t length)
{
	int32_t sta_iface_id;
	AssociationRejectionData param;
	if (!SupplicantStaIfaceParseEvent(data, length, sta_iface_id, param,
		&SupplicantStaIfaceParseOnAssociationRejectedInd))
		return;

	SupplicantRpcCallStaIfaceCallback(sta_iface_id,
		&ISupplicantStaIfaceCallback::onAssociationRejected, param);
}

static void SupplicantRpcStaIfaceEventAuthenticationTimeout(uint8_t *data,
	size_t length)
{
	int32_t sta_iface_id;
	std::vector<uint8_t> param;
	if (!SupplicantStaIfaceParseEvent(data, length, sta_iface_id, param,
		&SupplicantStaIfaceParseOnAuthenticationTimeoutInd))
		return;

	SupplicantRpcCallStaIfaceCallback(sta_iface_id,
		&ISupplicantStaIfaceCallback::onAuthenticationTimeout, param);
}

static void SupplicantRpcStaIfaceEventAuxiliarySupplicantEvent(uint8_t *data,
	size_t length)
{
	int32_t sta_iface_id;
	OnAuxiliarySupplicantEventIndStaIfaceParam param;
	if (!SupplicantStaIfaceParseEvent(data, length, sta_iface_id, param,
		&SupplicantStaIfaceParseOnAuxiliarySupplicantEventInd))
		return;

	SupplicantRpcCallStaIfaceCallback(sta_iface_id,
		&ISupplicantStaIfaceCallback::onAuxiliarySupplicantEvent,
		param.eventCode, param.bssid, param.reasonString);
}

static void SupplicantRpcStaIfaceEventBssTmHandlingDone(uint8_t *data,
	size_t length)
{
	int32_t sta_iface_id;
	BssTmData param;
	if (!SupplicantStaIfaceParseEvent(data, length, sta_iface_id, param,
		&SupplicantStaIfaceParseOnBssTmHandlingDoneInd))
		return;

	SupplicantRpcCallStaIfaceCallback(sta_iface_id,
		&ISupplicantStaIfaceCallback::onBssTmHandlingDone, param);
}

static void SupplicantRpcStaIfaceEventBssidChanged(uint8_t *data,
	size_t length)
{
	int32_t sta_iface_id;
	OnBssidChangedIndStaIfaceParam param;
	if (!SupplicantStaIfaceParseEvent(data, length, sta_iface_id, param,
		&SupplicantStaIfaceParseOnBssidChangedInd))
		return;

	SupplicantRpcCallStaIfaceCallback(sta_iface_id,
		&ISupplicantStaIfaceCallback::onBssidChanged,
		param.reason, param.bssid);
}

static void SupplicantRpcStaIfaceEventDisconnected(uint8_t *data,
	size_t length)
{
	int32_t sta_iface_id;
	OnDisconnectedIndStaIfaceParam param;
	if (!SupplicantStaIfaceParseEvent(data, length, sta_iface_id, param,
		&SupplicantStaIfaceParseOnDisconnectedInd))
		return;

	SupplicantRpcCallStaIfaceCallback(sta_iface_id,
		&ISupplicantStaIfaceCallback::onDisconnected,
		param.bssid, param.locallyGenerated, param.reasonCode);
}

static void SupplicantRpcStaIfaceEventDppFailure(uint8_t *data,
	size_t length)
{
	int32_t sta_iface_id;
	OnDppFailureIndStaIfaceParam param;
	if (!SupplicantStaIfaceParseEvent(data, length, sta_iface_id, param,
		&SupplicantStaIfaceParseOnDppFailureInd))
		return;

	std::vector<char16_t> band_list_vec;
	for (auto item : param.bandList)
		band_list_vec.push_back((char16_t)item);

	SupplicantRpcCallStaIfaceCallback(sta_iface_id,
		&ISupplicantStaIfaceCallback::onDppFailure,
		param.code, param.ssid, param.channelList, band_list_vec);
}

static void SupplicantRpcStaIfaceEventDppProgress(uint8_t *data,
	size_t length)
{
	int32_t sta_iface_id;
	DppProgressCode param;
	if (!SupplicantStaIfaceParseEvent(data, length, sta_iface_id, param,
		&SupplicantStaIfaceParseOnDppProgressInd))
		return;

	SupplicantRpcCallStaIfaceCallback(sta_iface_id,
		&ISupplicantStaIfaceCallback::onDppProgress, param);
}

static void SupplicantRpcStaIfaceEventDppSuccess(uint8_t *data,
	size_t length)
{
	int32_t sta_iface_id;
	DppEventType param;
	if (!SupplicantStaIfaceParseEvent(data, length, sta_iface_id, param,
		&SupplicantStaIfaceParseOnDppSuccessInd))
		return;

	SupplicantRpcCallStaIfaceCallback(sta_iface_id,
		&ISupplicantStaIfaceCallback::onDppSuccess, param);
}

#if 0
static void SupplicantRpcStaIfaceEventDppSuccessConfigReceived(uint8_t *data,
	size_t length)
{
	int32_t sta_iface_id;
	OnDppSuccessConfigReceivedIndStaParam param;
	if (!SupplicantStaIfaceParseEvent(data, length, sta_iface_id, param,
		&SupplicantStaIfaceParseOnDppSuccessConfigReceivedInd))
		return;

	SupplicantRpcCallStaIfaceCallback(sta_iface_id,
		&ISupplicantStaIfaceCallback::onDppSuccessConfigReceived,
		param.ssid, param.password, param.psk, param.securityAkm,
		param.dppConnectionKeys);
}
#endif

static void SupplicantRpcStaIfaceEventDppConfigReceived(uint8_t *data,
	size_t length)
{
	int32_t sta_iface_id;
	DppConfigurationData param;
	if (!SupplicantStaIfaceParseEvent(data, length, sta_iface_id, param,
		&SupplicantStaIfaceParseOnDppConfigReceivedInd))
		return;

	SupplicantRpcCallStaIfaceCallback(sta_iface_id,
		&ISupplicantStaIfaceCallback::onDppConfigReceived, param);
}

static void SupplicantRpcStaIfaceEventDppConnectionStatusResultSent(
	uint8_t *data, size_t length)
{
	int32_t sta_iface_id;
	DppStatusErrorCode param;
	if (!SupplicantStaIfaceParseEvent(data, length, sta_iface_id, param,
		&SupplicantStaIfaceParseOnDppConnectionStatusResultSentInd))
		return;

	SupplicantRpcCallStaIfaceCallback(sta_iface_id,
		&ISupplicantStaIfaceCallback::onDppConnectionStatusResultSent,
		param);
}

static void SupplicantRpcStaIfaceEventDppSuccessConfigSent(uint8_t *data,
	size_t length)
{
	int32_t sta_iface_id;
	if (!SupplicantStaIfaceParseInstanceId(data, length, sta_iface_id))
		return;

	SupplicantRpcCallStaIfaceCallback(sta_iface_id,
		&ISupplicantStaIfaceCallback::onDppSuccessConfigSent);
}

static void SupplicantRpcStaIfaceEventEapFailure(uint8_t *data, size_t length)
{
	int32_t sta_iface_id;
	OnEapFailureIndStaIfaceParam param;
	if (!SupplicantStaIfaceParseEvent(data, length, sta_iface_id, param,
		&SupplicantStaIfaceParseOnEapFailureInd))
		return;

	SupplicantRpcCallStaIfaceCallback(sta_iface_id,
		&ISupplicantStaIfaceCallback::onEapFailure,
		param.bssid, param.errorCode);
}

static void SupplicantRpcStaIfaceEventExtRadioWorkStart(uint8_t *data,
	size_t length)
{
	int32_t sta_iface_id, param;
	if (!SupplicantStaIfaceParseEvent(data, length, sta_iface_id, param,
		&SupplicantStaIfaceParseOnExtRadioWorkStartInd))
		return;

	SupplicantRpcCallStaIfaceCallback(sta_iface_id,
		&ISupplicantStaIfaceCallback::onExtRadioWorkStart, param);
}

static void SupplicantRpcStaIfaceEventExtRadioWorkTimeout(uint8_t *data,
	size_t length)
{
	int32_t sta_iface_id, param;
	if (!SupplicantStaIfaceParseEvent(data, length, sta_iface_id, param,
		&SupplicantStaIfaceParseOnExtRadioWorkTimeoutInd))
		return;

	SupplicantRpcCallStaIfaceCallback(sta_iface_id,
		&ISupplicantStaIfaceCallback::onExtRadioWorkTimeout, param);
}

static void SupplicantRpcStaIfaceEventHs20DeauthImminentNotice(uint8_t *data,
	size_t length)
{
	int32_t sta_iface_id;
	OnHs20DeauthImminentNoticeIndStaIfaceParam param;
	if (!SupplicantStaIfaceParseEvent(data, length, sta_iface_id, param,
		&SupplicantStaIfaceParseOnHs20DeauthImminentNoticeInd))
		return;

	SupplicantRpcCallStaIfaceCallback(sta_iface_id,
		&ISupplicantStaIfaceCallback::onHs20DeauthImminentNotice,
		param.bssid, param.reasonCode, param.reAuthDelayInSec,
		param.url);
}

static void SupplicantRpcStaIfaceEventHs20IconQueryDone(uint8_t *data,
	size_t length)
{
	int32_t sta_iface_id;
	OnHs20IconQueryDoneIndStaIfaceParam param;
	if (!SupplicantStaIfaceParseEvent(data, length, sta_iface_id, param,
		&SupplicantStaIfaceParseOnHs20IconQueryDoneInd))
		return;

	SupplicantRpcCallStaIfaceCallback(sta_iface_id,
		&ISupplicantStaIfaceCallback::onHs20IconQueryDone,
		param.bssid, param.fileName, param.data);
}

static void SupplicantRpcStaIfaceEventHs20SubscriptionRemediation(uint8_t *data,
	size_t length)
{
	int32_t sta_iface_id;
	OnHs20SubscriptionRemediationIndStaIfaceParam param;
	if (!SupplicantStaIfaceParseEvent(data, length, sta_iface_id, param,
		&SupplicantStaIfaceParseOnHs20SubscriptionRemediationInd))
		return;

	SupplicantRpcCallStaIfaceCallback(sta_iface_id,
		&ISupplicantStaIfaceCallback::onHs20SubscriptionRemediation,
		param.bssid, param.osuMethod, param.url);
}

static void SupplicantRpcStaIfaceEventHs20TermsAndConditionsAcceptanceRequestedNotification(
	uint8_t *data, size_t length)
{
	int32_t sta_iface_id;
	OnHs20TermsAndConditionsAcceptanceRequestedNotificationIndStaIfaceParam param;
	if (!SupplicantStaIfaceParseEvent(data, length, sta_iface_id, param,
		&SupplicantStaIfaceParseOnHs20TermsAndConditionsAcceptanceRequestedNotificationInd))
		return;

	SupplicantRpcCallStaIfaceCallback(sta_iface_id,
		&ISupplicantStaIfaceCallback::onHs20TermsAndConditionsAcceptanceRequestedNotification,
		param.bssid, param.url);
}

static void SupplicantRpcStaIfaceEventNetworkNotFound(uint8_t *data,
	size_t length)
{
	int32_t sta_iface_id;
	std::vector<uint8_t> param;
	if (!SupplicantStaIfaceParseEvent(data, length, sta_iface_id, param,
		&SupplicantStaIfaceParseOnNetworkNotFoundInd))
		return;

	SupplicantRpcCallStaIfaceCallback(sta_iface_id,
		&ISupplicantStaIfaceCallback::onNetworkNotFound, param);
}

static void SupplicantRpcStaIfaceEventWpsFail(uint8_t *data, size_t length)
{
	int32_t sta_iface_id;
	OnWpsEventFailIndStaIfaceParam param;
	if (!SupplicantStaIfaceParseEvent(data, length, sta_iface_id, param,
		&SupplicantStaIfaceParseOnWpsEventFailInd))
		return;

	SupplicantRpcCallStaIfaceCallback(sta_iface_id,
		&ISupplicantStaIfaceCallback::onWpsEventFail,
		param.bssid, param.configError, param.errorInd);
}

static void SupplicantRpcStaIfaceEventWpsPbcOverlap(uint8_t *data,
	size_t length)
{
	int32_t sta_iface_id;
	if (!SupplicantStaIfaceParseInstanceId(data, length, sta_iface_id))
		return;

	SupplicantRpcCallStaIfaceCallback(sta_iface_id,
		&ISupplicantStaIfaceCallback::onWpsEventPbcOverlap);
}

static void SupplicantRpcStaIfaceEventWpsSuccess(uint8_t *data, size_t length)
{
	int32_t sta_iface_id;
	if (!SupplicantStaIfaceParseInstanceId(data, length, sta_iface_id))
		return;

	SupplicantRpcCallStaIfaceCallback(sta_iface_id,
		&ISupplicantStaIfaceCallback::onWpsEventSuccess);
}

static void SupplicantRpcStaIfaceEventQosPolicyReset(uint8_t *data,
	size_t length)
{
	int32_t sta_iface_id;
	if (!SupplicantStaIfaceParseInstanceId(data, length, sta_iface_id))
		return;

	SupplicantRpcCallStaIfaceCallback(sta_iface_id,
		&ISupplicantStaIfaceCallback::onQosPolicyReset);
}

static void SupplicantRpcStaIfaceEventQosPolicyRequest(uint8_t *data,
	size_t length)
{
	int32_t sta_iface_id;
	OnQosPolicyRequestIndStaIfaceParam param;
	if (!SupplicantStaIfaceParseEvent(data, length, sta_iface_id, param,
		&SupplicantStaIfaceParseOnQosPolicyRequestInd))
		return;

	SupplicantRpcCallStaIfaceCallback(sta_iface_id,
		&ISupplicantStaIfaceCallback::onQosPolicyRequest,
		param.qosPolicyRequestId, param.qosPolicyData);
}

static void SupplicantRpcStaIfaceEventMloLinksInfoChanged(uint8_t *data,
	size_t length)
{
	int32_t sta_iface_id;
	ISupplicantStaIfaceCallback::MloLinkInfoChangeReason param;
	if (!SupplicantStaIfaceParseEvent(data, length, sta_iface_id, param,
		&SupplicantStaIfaceParseOnMloLinksInfoChangedInd))
		return;

	SupplicantRpcCallStaIfaceCallback(sta_iface_id,
		&ISupplicantStaIfaceCallback::onMloLinksInfoChanged, param);
}

static void SupplicantRpcStaIfaceEventBssFrequencyChanged(uint8_t *data,
	size_t length)
{
	int32_t sta_iface_id, param;
	if (!SupplicantStaIfaceParseEvent(data, length, sta_iface_id, param,
		&SupplicantStaIfaceParseOnBssFrequencyChangedInd))
		return;

	SupplicantRpcCallStaIfaceCallback(sta_iface_id,
		&ISupplicantStaIfaceCallback::onBssFrequencyChanged, param);
}

static void SupplicantRpcStaIfaceEventSupplicantStateChanged(uint8_t *data,
	size_t length)
{
	int32_t sta_iface_id;
	SupplicantStateChangeData param;
	if (!SupplicantStaIfaceParseEvent(data, length, sta_iface_id, param,
		&SupplicantStaIfaceParseOnSupplicantStateChangedInd))
		return;

	SupplicantRpcCallStaIfaceCallback(sta_iface_id,
		&ISupplicantStaIfaceCallback::onSupplicantStateChanged, param);
}

static void SupplicantRpcStaIfaceEventQosPolicyResponseForScs(uint8_t *data,
	size_t length)
{
	int32_t sta_iface_id;
	std::vector<QosPolicyScsResponseStatus> param;
	if (!SupplicantStaIfaceParseEvent(data, length, sta_iface_id, param,
		&SupplicantStaIfaceParseOnQosPolicyResponseForScsInd))
		return;

	SupplicantRpcCallStaIfaceCallback(sta_iface_id,
		&ISupplicantStaIfaceCallback::onQosPolicyResponseForScs, param);
}

static void SupplicantRpcStaIfaceEventPmkSaCacheAdded(uint8_t *data,
	size_t length)
{
	int32_t sta_iface_id;
	PmkSaCacheData param;
	if (!SupplicantStaIfaceParseEvent(data, length, sta_iface_id, param,
		&SupplicantStaIfaceParseOnPmkSaCacheAddedInd))
		return;

	SupplicantRpcCallStaIfaceCallback(sta_iface_id,
		&ISupplicantStaIfaceCallback::onPmkSaCacheAdded, param);
}

/* Supplicant Sta Network Callback events handlers */
static void SupplicantRpcStaNetworkEventEapIdentityRequest(uint8_t *data,
	size_t length)
{
	int32_t sta_iface_id, network_id;
	if (!SupplicantStaNetworkParseInstanceId(data, length, sta_iface_id,
		network_id))
		return;

	SupplicantRpcCallStaNetworkCallback(sta_iface_id, network_id,
		&ISupplicantStaNetworkCallback::onNetworkEapIdentityRequest);
}

static void SupplicantRpcStaNetworkEventEapSimGsmAuthRequest(uint8_t *data,
	size_t length)
{
	int32_t sta_iface_id, network_id;
	NetworkRequestEapSimGsmAuthParams param;
	if (!SupplicantStaNetworkParseEvent(data, length,
		sta_iface_id, network_id, param,
		&SupplicantStaNetworkParseOnNetworkEapSimGsmAuthRequestInd))
		return;

	SupplicantRpcCallStaNetworkCallback(sta_iface_id, network_id,
		&ISupplicantStaNetworkCallback::onNetworkEapSimGsmAuthRequest,
		param);
}

static void SupplicantRpcStaNetworkEventEapSimUmtsAuthRequest(uint8_t *data,
	size_t length)
{
	int32_t sta_iface_id, network_id;
	NetworkRequestEapSimUmtsAuthParams param;
	if (!SupplicantStaNetworkParseEvent(data, length,
		sta_iface_id, network_id, param,
		&SupplicantStaNetworkParseOnNetworkEapSimUmtsAuthRequestInd))
		return;

	SupplicantRpcCallStaNetworkCallback(sta_iface_id, network_id,
		&ISupplicantStaNetworkCallback::onNetworkEapSimUmtsAuthRequest,
		param);
}

static void SupplicantRpcStaNetworkEventTransitionDisable(uint8_t *data,
	size_t length)
{
	int32_t sta_iface_id, network_id;
	TransitionDisableIndication param;
	if (!SupplicantStaNetworkParseEvent(data, length,
		sta_iface_id, network_id, param,
		&SupplicantStaNetworkParseOnTransitionDisableInd))
		return;

	SupplicantRpcCallStaNetworkCallback(sta_iface_id, network_id,
		&ISupplicantStaNetworkCallback::onTransitionDisable, param);
}

static void SupplicantRpcStaNetworkEventServerCertificateAvailable(
	uint8_t *data, size_t length)
{
	int32_t sta_iface_id, network_id;
	OnServerCertificateAvailableIndStaNetworkParam param;
	if (!SupplicantStaNetworkParseEvent(data, length,
		sta_iface_id, network_id, param,
		&SupplicantStaNetworkParseOnServerCertificateAvailableInd))
		return;

	SupplicantRpcCallStaNetworkCallback(sta_iface_id, network_id,
		&ISupplicantStaNetworkCallback::onServerCertificateAvailable,
		param.depth, param.subject, param.certHash, param.certBlob);
}

static void SupplicantRpcStaNetworkEventPermanentIdReqDenied(uint8_t *data,
	size_t length)
{
	int32_t sta_iface_id, network_id;
	if (!SupplicantStaNetworkParseInstanceId(data, length,
		sta_iface_id, network_id))
		return;

	SupplicantRpcCallStaNetworkCallback(sta_iface_id, network_id,
		&ISupplicantStaNetworkCallback::onPermanentIdReqDenied);
}

static std::map<uint16_t, event_handler> event_handler_map = {
	/* Supplicant Sta Iface Events */
	{SUPPLICANT_STA_IFACE_ON_ANQP_QUERY_DONE_IND, &SupplicantRpcStaIfaceEventAnqpQueryDone},
	{SUPPLICANT_STA_IFACE_ON_ASSOCIATION_REJECTED_IND, &SupplicantRpcStaIfaceEventAssociationRejected},
	{SUPPLICANT_STA_IFACE_ON_AUTHENTICATION_TIMEOUT_IND, &SupplicantRpcStaIfaceEventAuthenticationTimeout},
	{SUPPLICANT_STA_IFACE_ON_AUXILIARY_SUPPLICANT_EVENT_IND, &SupplicantRpcStaIfaceEventAuxiliarySupplicantEvent},
	{SUPPLICANT_STA_IFACE_ON_BSS_TM_HANDLING_DONE_IND, &SupplicantRpcStaIfaceEventBssTmHandlingDone},
	{SUPPLICANT_STA_IFACE_ON_BSSID_CHANGED_IND, &SupplicantRpcStaIfaceEventBssidChanged},
	{SUPPLICANT_STA_IFACE_ON_DISCONNECTED_IND, &SupplicantRpcStaIfaceEventDisconnected},
	{SUPPLICANT_STA_IFACE_ON_DPP_FAILURE_IND, &SupplicantRpcStaIfaceEventDppFailure},
	{SUPPLICANT_STA_IFACE_ON_DPP_PROGRESS_IND, &SupplicantRpcStaIfaceEventDppProgress},
	{SUPPLICANT_STA_IFACE_ON_DPP_SUCCESS_IND, &SupplicantRpcStaIfaceEventDppSuccess},
	/* {SUPPLICANT_STA_IFACE_ON_DPP_SUCCESS_CONFIG_RECEIVED_IND, &SupplicantRpcStaIfaceEventDppSuccessConfigReceived}, */
	{SUPPLICANT_STA_IFACE_ON_DPP_SUCCESS_CONFIG_SENT_IND, &SupplicantRpcStaIfaceEventDppSuccessConfigSent},
	{SUPPLICANT_STA_IFACE_ON_EAP_FAILURE_IND, &SupplicantRpcStaIfaceEventEapFailure},
	{SUPPLICANT_STA_IFACE_ON_EXT_RADIO_WORK_START_IND, &SupplicantRpcStaIfaceEventExtRadioWorkStart},
	{SUPPLICANT_STA_IFACE_ON_EXT_RADIO_WORK_TIMEOUT_IND, &SupplicantRpcStaIfaceEventExtRadioWorkTimeout},
	{SUPPLICANT_STA_IFACE_ON_HS20_DEAUTH_IMMINENT_NOTICE_IND, &SupplicantRpcStaIfaceEventHs20DeauthImminentNotice},
	{SUPPLICANT_STA_IFACE_ON_HS20_ICON_QUERY_DONE_IND, &SupplicantRpcStaIfaceEventHs20IconQueryDone},
	{SUPPLICANT_STA_IFACE_ON_HS20_SUBSCRIPTION_REMEDIATION_IND, &SupplicantRpcStaIfaceEventHs20SubscriptionRemediation},
	{SUPPLICANT_STA_IFACE_ON_HS20_TERMS_AND_CONDITIONS_ACCEPTANCE_REQUESTED_NOTIFICATION_IND, &SupplicantRpcStaIfaceEventHs20TermsAndConditionsAcceptanceRequestedNotification},
	/* {SUPPLICANT_STA_IFACE_ON_NETWORK_ADDED_IND,}, */
	{SUPPLICANT_STA_IFACE_ON_NETWORK_NOT_FOUND_IND, &SupplicantRpcStaIfaceEventNetworkNotFound},
	/* {SUPPLICANT_STA_IFACE_ON_NETWORK_REMOVED_IND,}, */
	/* {SUPPLICANT_STA_IFACE_ON_PMK_CACHE_ADDED_IND,}, */
	/* {SUPPLICANT_STA_IFACE_ON_STATE_CHANGED_IND,}, */
	{SUPPLICANT_STA_IFACE_ON_WPS_EVENT_FAIL_IND, &SupplicantRpcStaIfaceEventWpsFail},
	{SUPPLICANT_STA_IFACE_ON_WPS_EVENT_PBC_OVERLAP_IND, &SupplicantRpcStaIfaceEventWpsPbcOverlap},
	{SUPPLICANT_STA_IFACE_ON_WPS_EVENT_SUCCESS_IND, &SupplicantRpcStaIfaceEventWpsSuccess},
	{SUPPLICANT_STA_IFACE_ON_QOS_POLICY_RESET_IND, &SupplicantRpcStaIfaceEventQosPolicyReset},
	{SUPPLICANT_STA_IFACE_ON_QOS_POLICY_REQUEST_IND, &SupplicantRpcStaIfaceEventQosPolicyRequest},
	{SUPPLICANT_STA_IFACE_ON_MLO_LINKS_INFO_CHANGED_IND, &SupplicantRpcStaIfaceEventMloLinksInfoChanged},
	{SUPPLICANT_STA_IFACE_ON_DPP_CONFIG_RECEIVED_IND, &SupplicantRpcStaIfaceEventDppConfigReceived},
	{SUPPLICANT_STA_IFACE_ON_DPP_CONNECTION_STATUS_RESULT_SENT_IND, &SupplicantRpcStaIfaceEventDppConnectionStatusResultSent},
	{SUPPLICANT_STA_IFACE_ON_BSS_FREQUENCY_CHANGED_IND, &SupplicantRpcStaIfaceEventBssFrequencyChanged},
	{SUPPLICANT_STA_IFACE_ON_SUPPLICANT_STATE_CHANGED_IND, &SupplicantRpcStaIfaceEventSupplicantStateChanged},
	{SUPPLICANT_STA_IFACE_ON_QOS_POLICY_RESPONSE_FOR_SCS_IND, &SupplicantRpcStaIfaceEventQosPolicyResponseForScs},
	{SUPPLICANT_STA_IFACE_ON_PMK_SA_CACHE_ADDED_IND, &SupplicantRpcStaIfaceEventPmkSaCacheAdded},

	/* Supplicant Sta Network Events */
	{SUPPLICANT_STA_NETWORK_ON_NETWORK_EAP_IDENTITY_REQUEST_IND, &SupplicantRpcStaNetworkEventEapIdentityRequest},
	{SUPPLICANT_STA_NETWORK_ON_NETWORK_EAP_SIM_GSM_AUTH_REQUEST_IND, &SupplicantRpcStaNetworkEventEapSimGsmAuthRequest},
	{SUPPLICANT_STA_NETWORK_ON_NETWORK_EAP_SIM_UMTS_AUTH_REQUEST_IND, &SupplicantRpcStaNetworkEventEapSimUmtsAuthRequest},
	{SUPPLICANT_STA_NETWORK_ON_TRANSITION_DISABLE_IND, &SupplicantRpcStaNetworkEventTransitionDisable},
	{SUPPLICANT_STA_NETWORK_ON_SERVER_CERTIFICATE_AVAILABLE_IND, &SupplicantRpcStaNetworkEventServerCertificateAvailable},
	{SUPPLICANT_STA_NETWORK_ON_PERMANENT_ID_REQ_DENIED_IND, &SupplicantRpcStaNetworkEventPermanentIdReqDenied}
};

static enum SupplicantMessageType SupplicantRecvMsgType(uint16_t method_id)
{
	if (method_id & 0x8000)
		return SUPPLICANT_MSG_TYPE_EVENT;

	if (method_id == current_request_id)
		return SUPPLICANT_MSG_TYPE_RESPONSE;

	if (method_id == NON_STANDARD_CERT_GET_BLOB_REQ ||
		method_id == NON_STANDARD_CERT_LIST_ALIASES_REQ)
		return SUPPLICANT_MSG_TYPE_NON_STANDARD_REQUEST;

	return SUPPLICANT_MSG_TYPE_INVALID;
}

static void SupplicantRecvResp(uint16_t method_id, uint8_t* data, size_t length)
{
	current_request_id = 0;
	reply_message.assign(data, data + length);
	condition.notify_one();
}

static void SupplicantRecvEvent(uint16_t event_id, uint8_t* data, size_t length)
{
	auto iter = event_handler_map.find(event_id);
	if (iter != event_handler_map.end())
		iter->second(data, length);
	else
		ALOGE("%s: Received unsupported event id 0x%x",
			__func__, event_id);
}

static void SupplicantRecvNonStandardRequest(uint16_t method_id, uint8_t* data,
	size_t length)
{
	/* TODO Implement message handler for cert request */
}

uint16_t* SupplicantCreateEventArray()
{
	uint16_t *event_array = NULL;
	size_t count = event_handler_map.size();
	if (count)
		event_array = new uint16_t[count];

	if (event_array) {
		int idx = 0;
		for (const auto& iterator : event_handler_map)
			event_array[idx++] = iterator.first;
	}

	return event_array;
}

void SupplicantFreeEventArray(uint16_t* event_array)
{
	if (event_array)
		delete []event_array;
}

uint32_t SupplicantGetEventCount()
{
	return event_handler_map.size();
}

bool SupplicantSendMessageAndWaitReply(uint16_t method_id,
	const std::vector<uint8_t>& payload, std::vector<uint8_t>& response)
{
	if (!someip_send_request(method_id, payload.data(), payload.size())) {
		ALOGE("Faile to send SomeIP message 0x%x", method_id);
		return false;
	}

	current_request_id = method_id;

	//set the time to wait for reply from service side
	std::chrono::steady_clock::time_point elapsed(
		std::chrono::steady_clock::now() +
		std::chrono::milliseconds(WAIT_REPLY_TIMEOUT_MICROSECOND));

	std::unique_lock<std::mutex> lock(mutex);
	if (condition.wait_until(lock, elapsed) == std::cv_status::timeout) {
		ALOGE("Timeout while waiting for SomeIP response message 0x%x",
		      method_id);
		return false;
	}

	response = std::move(reply_message);
	return true;
}

void SupplicantRecvMessageHandler(uint16_t method_id, uint8_t* data, size_t length)
{
	switch (SupplicantRecvMsgType(method_id)) {
	case SUPPLICANT_MSG_TYPE_RESPONSE:
		SupplicantRecvResp(method_id, data, length);
		break;
	case SUPPLICANT_MSG_TYPE_EVENT:
		SupplicantRecvEvent(method_id, data, length);
		break;
	case SUPPLICANT_MSG_TYPE_NON_STANDARD_REQUEST:
		SupplicantRecvNonStandardRequest(method_id, data, length);
		break;
	default:
		ALOGE("%s: Received unsupported message id 0x%x", method_id);
	}
}
