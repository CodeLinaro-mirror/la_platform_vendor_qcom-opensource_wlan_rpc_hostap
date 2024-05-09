/*
 * Copyright (c) 2024 Qualcomm Innovation Center, Inc. All rights reserved.
 * SPDX-License-Identifier: BSD-3-Clause-Clear
 */

#ifndef SUPPLICANT_RPC_MESSAGE_H
#define SUPPLICANT_RPC_MESSAGE_H

#include <map>
#include <memory>
#include <mutex>
#include <someip_client.h>

#include "supplicant_rpc_common.h"

namespace qti {
namespace hal {
namespace rpc {

typedef std::function<void(uint8_t*, size_t)> EventDataHandler;
typedef std::function<void(uint8_t*, size_t, std::vector<uint8_t>&)>
	RequestDataHandler;

class SupplicantRpcMessageHandle :
	public std::enable_shared_from_this<SupplicantRpcMessageHandle>
{
public:
	SupplicantRpcMessageHandle();
	SupplicantRpcMessageHandle(std::shared_ptr<SomeipClient> client);
	~SupplicantRpcMessageHandle();

	bool init();
	void deinit();

	void recvMessage(std::shared_ptr<SomeipMessage> message);

	bool sendRequest(uint16_t method_id, const std::vector<uint8_t>& data);
	std::shared_ptr<SomeipMessage> waitForResponse();

	bool sendResponse(uint16_t method_id, const std::vector<uint8_t>& data);
	bool sendResponse(std::shared_ptr<SomeipMessage> request,
		const std::vector<uint8_t>& data);

	void registerEventHandler(uint16_t id, EventDataHandler handler);
	void registerRequestHandler(uint16_t id, RequestDataHandler handler);

public:
	std::vector<uint16_t> events;

private:
	void initEventsHandlers();
	void initRequestsHandlers();

	void processEvent(std::shared_ptr<SomeipMessage> event);
	void processRequest(std::shared_ptr<SomeipMessage> request);
	void processResponse(std::shared_ptr<SomeipMessage> response);

	std::map<uint16_t, EventDataHandler> event_handler_map_;
	std::map<uint16_t, RequestDataHandler> request_handler_map_;

	std::mutex mutex_;
	std::condition_variable condition_;
	std::shared_ptr<SomeipMessage> response_;

	std::shared_ptr<SomeipClient> client_;
};

} // rpc
} // hal
} // qti

/* APIs for sending someip message and waiting for response */
std::pair<ndk::ScopedAStatus, std::shared_ptr<qti::hal::rpc::SomeipMessage>>
	SupplicantSendMessageAndWaitForReply(uint16_t method_id,
	const std::vector<uint8_t>& payload);

ndk::ScopedAStatus SupplicantSendMessageAndRecvReplyStatus(uint16_t method_id,
	const std::vector<uint8_t>& payload);

template <typename ParamType>
ndk::ScopedAStatus SupplicantSendMessageAndRecvReplyResult(uint16_t method_id,
	const std::vector<uint8_t>& payload, ParamType& param,
	bool (*ResultHandler)(const uint8_t*, size_t, ParamType&))
{
	auto [status, response] =
		SupplicantSendMessageAndWaitForReply(method_id, payload);
	if (!status.isOk())
		return std::move(status);

	if (!ResultHandler || !ResultHandler(response->getData(),
		response->getLength(), param))
		return SupplicantCreateStatus(
			SupplicantStatusCode::FAILURE_UNSUPPORTED);

	return SupplicantCreateStatus(
		param.status.status, param.status.info.c_str());
}

#endif /* SUPPLICANT_RPC_MESSAGE_H */
