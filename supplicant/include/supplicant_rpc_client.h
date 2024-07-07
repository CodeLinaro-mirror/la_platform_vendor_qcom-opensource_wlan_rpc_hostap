/*
 * Copyright (c) 2024 Qualcomm Innovation Center, Inc. All rights reserved.
 * SPDX-License-Identifier: BSD-3-Clause-Clear
 */

#ifndef SUPPLICANT_RPC_CLIENT_H
#define SUPPLICANT_RPC_CLIENT_H

#include <someip_client.h>

#include "supplicant_rpc_common.h"

typedef std::function<void(uint8_t*, size_t)> EventDataHandler;
typedef std::function<void(uint8_t*, size_t, std::vector<uint8_t>&)>
	RequestDataHandler;

bool SupplicantSomeipClientInit();
void SupplicantSomeipClientDeinit();

bool SupplicantSomeipClientStart();
void SupplicantSomeipClientStop();

void SupplicantRegisterEventHandler(uint16_t id, EventDataHandler handler);
void SupplicantRegisterRequestHandler(uint16_t id, RequestDataHandler handler);

std::shared_ptr<qti::hal::rpc::SomeipMessage>
	SupplicantSendRequestAndRecvReply(uint16_t method_id,
		const std::vector<uint8_t>& payload);

ndk::ScopedAStatus SupplicantSendMessageAndRecvReplyStatus(uint16_t method_id,
	const std::vector<uint8_t>& payload);

template <typename ParamType>
ndk::ScopedAStatus SupplicantSendMessageAndRecvReplyResult(uint16_t method_id,
	const std::vector<uint8_t>& payload, ParamType& param,
	bool (*Parser)(const uint8_t*, size_t, ParamType&))
{
	auto resp = SupplicantSendRequestAndRecvReply(method_id, payload);
	if (!resp)
		return SupplicantCreateStatus(
			SupplicantStatusCode::FAILURE_UNSUPPORTED);

	if (!Parser || !Parser(resp->getData(), resp->getLength(), param))
		return SupplicantCreateStatus(
			SupplicantStatusCode::FAILURE_UNSUPPORTED);

	return SupplicantCreateStatus(
		param.status.status, param.status.info.c_str());
}

#endif /* SUPPLICANT_RPC_CLIENT_H */
