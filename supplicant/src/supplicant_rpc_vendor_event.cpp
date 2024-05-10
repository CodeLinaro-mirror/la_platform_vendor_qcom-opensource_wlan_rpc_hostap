/*
 * Copyright (c) 2024 Qualcomm Innovation Center, Inc. All rights reserved.
 * SPDX-License-Identifier: BSD-3-Clause-Clear
 */

#include <common_util.h>
#include <supplicant_vendor_message_def.h>
#include <supplicant_vendor_sta_iface_msg.h>
#include <utils/Log.h>

#include "aidl_rpc_manager.h"
#include "supplicant_rpc_client.h"
#include "supplicant_rpc_vendor_event.h"

namespace {

using aidl::android::hardware::wifi::supplicant::AidlRpcManager;

template <typename ParamType>
static bool SupplicantVendorStaIfaceParseEvent(uint8_t *data, size_t length,
	int32_t& sta_iface_id, ParamType& param,
	bool (*ParseIndFunc)(const uint8_t*, size_t, ParamType&))
{
	if (!data || length < 4) {
		ALOGE("Event parse: invalid data length %d", length);
		return false;
	}

	sta_iface_id = CONVERT_INT32_FROM_VECTOR(data, length - 4);

	if (!ParseIndFunc)
		return false;

	return ParseIndFunc(data, length - 4, param);
}

template <typename CallbackFuncT, typename... Args>
static void SupplicantRpcCallVendorStaIfaceCallback(int32_t sta_iface_id,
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
			std::shared_ptr<ISupplicantVendorStaIfaceCallback>)
		> func = std::bind(cb_func, std::placeholders::_1,
			std::forward<Args>(args)...);

	manager->callWithEachVendorStaIfaceCallback(ifname, func);
}

static void SupplicantRpcVendorStaIfaceCtrlEvent(uint8_t *data, size_t length)
{
	int32_t sta_iface_id;
	OnCtrlEventIndParam param;
	if (!SupplicantVendorStaIfaceParseEvent(data, length, sta_iface_id,
		param, &SupplicantVendorStaIfaceParseOnCtrlEventInd))
		return;

	SupplicantRpcCallVendorStaIfaceCallback(sta_iface_id,
		&ISupplicantVendorStaIfaceCallback::onCtrlEvent,
		param.ifaceName, param.eventStr);
}

} // root namespace

namespace aidl {
namespace vendor {
namespace qti {
namespace hardware {
namespace wifi {
namespace supplicant {

bool SupplicantRpcInitVendorEvents()
{
	SupplicantRegisterEventHandler(
		SUPPLICANT_VENDOR_STA_IFACE_ON_CTRL_EVENT_IND,
		&SupplicantRpcVendorStaIfaceCtrlEvent);

	return true;
}

}  // namespace supplicant
}  // namespace wifi
}  // namespace hardware
}  // namespace qti
}  // namespace vendor
}  // namespace aidl
