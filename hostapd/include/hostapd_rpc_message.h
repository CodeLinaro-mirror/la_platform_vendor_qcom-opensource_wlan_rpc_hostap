/*
 * Copyright (c) 2024 Qualcomm Innovation Center, Inc. All rights reserved.
 * SPDX-License-Identifier: BSD-3-Clause-Clear
 */

#ifndef HOSTAPD_RPC_MESSAGE_H
#define HOSTAPD_RPC_MESSAGE_H

#include "hostapd_rpc_common.h"

/* APIs to send someip message */
std::pair<ndk::ScopedAStatus, std::shared_ptr<qti::hal::rpc::SomeipMessage>>
	HostapdSendMessageAndWaitForReply(uint16_t method_id,
	const std::vector<uint8_t>& payload);

ndk::ScopedAStatus HostapdSendMessageAndRecvReplyStatus(uint16_t method_id,
	const std::vector<uint8_t>& payload);

template <typename ParamType>
ndk::ScopedAStatus HostapdSendMessageAndRecvReplyResult(uint16_t method_id,
	const std::vector<uint8_t>& payload, ParamType& param,
	bool (*ResultHandler)(const uint8_t*, size_t, ParamType&))
{
	auto result = HostapdSendMessageAndWaitForReply(method_id, payload);
	if (!result.first.isOk())
		return std::forward<::ndk::ScopedAStatus>(result.first);

	if (!ResultHandler || !ResultHandler(result.second->getData(),
		result.second->getLength(), param))
		return HostapdCreateStatus(
			HostapdStatusCode::FAILURE_ARGS_INVALID);

	return HostapdCreateStatus(
		param.status.status, param.status.info.c_str());
}

#endif
