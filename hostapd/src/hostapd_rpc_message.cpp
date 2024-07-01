/*
 * Copyright (c) 2024 Qualcomm Innovation Center, Inc. All rights reserved.
 * SPDX-License-Identifier: BSD-3-Clause-Clear
 */

#include <hostapd_msg.h>
#include <hostapd_message_def.h>
#include <utils/Log.h>

#include "hostapd_rpc.h"
#include "hostapd_rpc_client.h"
#include "hostapd_rpc_message.h"

using qti::hal::rpc::HostapdRpcClient;
using qti::hal::rpc::SomeipMessage;

std::pair<ndk::ScopedAStatus, std::shared_ptr<SomeipMessage>>
	HostapdSendMessageAndWaitForReply(uint16_t method_id,
		const std::vector<uint8_t>& payload)
{
	std::shared_ptr<SomeipMessage> response;
	auto client = HostapdRpcClient::getRpcClient();
	if (!client)
		goto out;

	if (!client->sendRequest(method_id, payload)) {
		ALOGE("rpc send request 0x%x fail", method_id);
		goto out;
	}

	response = client->waitForResponse();
	if (!response || response->getMethodId() != method_id) {
		ALOGE("No response message received for 0x%x", method_id);
		goto out;
	}

	return {ndk::ScopedAStatus::ok(), response};

out:
	return {HostapdCreateStatus(HostapdStatusCode::FAILURE_UNKNOWN),
		nullptr};
}

ndk::ScopedAStatus HostapdSendMessageAndRecvReplyStatus(uint16_t method_id,
	const std::vector<uint8_t>& payload)
{
	auto result = HostapdSendMessageAndWaitForReply(method_id, payload);
	if (!result.first.isOk())
		return std::forward<ndk::ScopedAStatus>(result.first);

	HalStatusParam param;
	if (!HostapdParseHalStatus(result.second->getData(),
		result.second->getLength(), param)) {
		ALOGE("Received invalid response status.");
		return HostapdCreateStatus(
			HostapdStatusCode::FAILURE_ARGS_INVALID);
	}

	return HostapdCreateStatus(param.status, param.info.c_str());
}
