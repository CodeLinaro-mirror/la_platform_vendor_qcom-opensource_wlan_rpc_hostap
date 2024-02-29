/*
 * Copyright (c) 2024 Qualcomm Innovation Center, Inc. All rights reserved.
 * SPDX-License-Identifier: BSD-3-Clause-Clear
 */

#ifndef SUPPLICANT_RPC_MESSAGE_H
#define SUPPLICANT_RPC_MESSAGE_H

#include "supplicant_rpc_common.h"

#define SUPPLICANT_EVENT_COUNTS 10
extern uint16_t supplicant_event_array[SUPPLICANT_EVENT_COUNTS];

bool SupplicantSendMessageAndWaitReply(uint16_t method_id,
	const std::vector<uint8_t>& payload, std::vector<uint8_t>& response);

void SupplicantRecvMessageHandler(uint16_t method_id,
	uint8_t* data, size_t length);

template <typename param_type>
ndk::ScopedAStatus SupplicantSendMessageAndRecvReplyStatus(
	uint16_t method_id, const std::vector<uint8_t>& payload,
	bool (*reply_status_handler)(uint8_t*, size_t, param_type&))
{
	std::vector<uint8_t> resp;
	if (!SupplicantSendMessageAndWaitReply(method_id, payload, resp))
		return SupplicantCreateStatus(
			SupplicantStatusCode::FAILURE_NETWORK_INVALID);

	param_type param;
	if (!reply_status_handler ||
		!reply_status_handler(resp.data(), resp.size(), param))
		return SupplicantCreateStatus(
			SupplicantStatusCode::FAILURE_UNSUPPORTED);

	return SupplicantCreateStatus(param.status, param.info.c_str());
}

template <typename param_type>
ndk::ScopedAStatus SupplicantSendMessageAndRecvReplyResult(
	uint16_t method_id, const std::vector<uint8_t>& payload,
	param_type& param,
	bool (*reply_result_handler)(uint8_t*, size_t, param_type&))
{
	std::vector<uint8_t> resp;
	if (!SupplicantSendMessageAndWaitReply(method_id, payload, resp))
		return SupplicantCreateStatus(
			SupplicantStatusCode::FAILURE_NETWORK_INVALID);

	if (!reply_result_handler ||
		!reply_result_handler(resp.data(), resp.size(), param))
		return SupplicantCreateStatus(
			SupplicantStatusCode::FAILURE_UNSUPPORTED);

	return SupplicantCreateStatus(
		param.status.status, param.status.info.c_str());
}

#endif /* SUPPLICANT_RPC_MESSAGE_H */
