/*
 * Copyright (c) 2024 Qualcomm Innovation Center, Inc. All rights reserved.
 * SPDX-License-Identifier: BSD-3-Clause-Clear
 */

#include <common_util.h>
#include <supplicant_message_def.h>
#include <supplicant_sta_iface_msg.h>
#include <supplicant_sta_network_msg.h>
#include <utils/Log.h>

#include "aidl_rpc_manager.h"
#include "supplicant_rpc_event.h"

namespace {

using aidl::android::hardware::wifi::supplicant::AidlRpcManager;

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
	bool (*ParseIndFunc)(const uint8_t*, size_t, ParamType&))
{
	if (!SupplicantStaIfaceParseInstanceId(data, length, sta_iface_id))
		return false;

	if (!ParseIndFunc)
		return false;

	return ParseIndFunc(data, length - 4, param);
}

template <typename ParamType>
static bool SupplicantStaNetworkParseEvent(uint8_t *data, size_t length,
	int32_t& sta_iface_id, int32_t& network_id, ParamType& param,
	bool (*ParseIndFunc)(const uint8_t*, size_t, ParamType&))
{
	if (!SupplicantStaNetworkParseInstanceId(
		data, length, sta_iface_id, network_id))
		return false;

	if (!ParseIndFunc)
		return false;

	return ParseIndFunc(data, length - 8, param);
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

} // root namespace

namespace aidl {
namespace android {
namespace hardware {
namespace wifi {
namespace supplicant {

bool SupplicantRpcInitEvents(
	std::shared_ptr<SupplicantRpcMessageHandle> messageHandle)
{
	if (!messageHandle)
		return false;

	messageHandle->registerEventHandler(
		SUPPLICANT_STA_IFACE_ON_ASSOCIATION_REJECTED_IND,
		&SupplicantRpcStaIfaceEventAssociationRejected);
	messageHandle->registerEventHandler(
		SUPPLICANT_STA_IFACE_ON_AUTHENTICATION_TIMEOUT_IND,
		&SupplicantRpcStaIfaceEventAuthenticationTimeout);
	messageHandle->registerEventHandler(
		SUPPLICANT_STA_IFACE_ON_DISCONNECTED_IND,
		&SupplicantRpcStaIfaceEventDisconnected);
	messageHandle->registerEventHandler(
		SUPPLICANT_STA_IFACE_ON_HS20_TERMS_AND_CONDITIONS_ACCEPTANCE_REQUESTED_NOTIFICATION_IND,
		&SupplicantRpcStaIfaceEventHs20TermsAndConditionsAcceptanceRequestedNotification);
	messageHandle->registerEventHandler(
		SUPPLICANT_STA_IFACE_ON_NETWORK_NOT_FOUND_IND,
		&SupplicantRpcStaIfaceEventNetworkNotFound);
	messageHandle->registerEventHandler(
		SUPPLICANT_STA_IFACE_ON_MLO_LINKS_INFO_CHANGED_IND,
		&SupplicantRpcStaIfaceEventMloLinksInfoChanged);
	messageHandle->registerEventHandler(
		SUPPLICANT_STA_IFACE_ON_SUPPLICANT_STATE_CHANGED_IND,
		&SupplicantRpcStaIfaceEventSupplicantStateChanged);
        messageHandle->registerEventHandler(
		SUPPLICANT_STA_IFACE_ON_PMK_SA_CACHE_ADDED_IND,
                &SupplicantRpcStaIfaceEventPmkSaCacheAdded);
        messageHandle->registerEventHandler(
		SUPPLICANT_STA_NETWORK_ON_TRANSITION_DISABLE_IND,
                &SupplicantRpcStaNetworkEventTransitionDisable);

	return true;
}

}  // namespace supplicant
}  // namespace wifi
}  // namespace hardware
}  // namespace android
}  // namespace aidl
