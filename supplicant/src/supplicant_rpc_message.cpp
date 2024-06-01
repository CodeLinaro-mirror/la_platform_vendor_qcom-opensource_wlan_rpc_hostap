/*
 * Copyright (c) 2024 Qualcomm Innovation Center, Inc. All rights reserved.
 * SPDX-License-Identifier: BSD-3-Clause-Clear
 */

#include <chrono>
#include <common_util.h>
#include <supplicant_message_def.h>
#include <supplicant_sta_iface_msg.h>
#include <supplicant_sta_network_msg.h>
#include <utils/Log.h>

#include "supplicant_rpc_certificate.h"
#include "supplicant_rpc_client.h"
#include "supplicant_rpc_event.h"

using qti::hal::rpc::SomeipMessage;
using qti::hal::rpc::SupplicantSomeipClient;
using qti::hal::rpc::SupplicantRpcMessageHandle;

/* APIs for sending someip message and waiting for response */
std::pair<ndk::ScopedAStatus, std::shared_ptr<SomeipMessage>>
	SupplicantSendMessageAndWaitForReply(uint16_t method_id,
	const std::vector<uint8_t>& payload)
{
	ndk::ScopedAStatus status;
	std::shared_ptr<SupplicantRpcMessageHandle> messageHandle = nullptr;
	std::shared_ptr<SomeipMessage> response = nullptr;

	auto client = SupplicantSomeipClient::getRpcClient();
	if (client)
		messageHandle = client->getMessageHandle();
	if (!messageHandle) {
		status = SupplicantCreateStatus(
			SupplicantStatusCode::FAILURE_UNSUPPORTED);
		goto out;
	}

	if (!messageHandle->sendRequest(method_id, payload)) {
		ALOGE("rpc send request 0x%x fail", method_id);
		status = SupplicantCreateStatus(
			SupplicantStatusCode::FAILURE_NETWORK_INVALID);
		goto out;
	}

	response = messageHandle->waitForResponse();
	if (!response) {
		ALOGE("No response message received for 0x%x", method_id);
		status = SupplicantCreateStatus(
			SupplicantStatusCode::FAILURE_NETWORK_INVALID);
		goto out;
	} else if (response->getMethodId() != method_id) {
		ALOGE("Received response 0x%x not match request id 0x%x",
			response->getMethodId(), method_id);
		status = SupplicantCreateStatus(
			SupplicantStatusCode::FAILURE_UNKNOWN);
		goto out;
	}

	return {ndk::ScopedAStatus::ok(), response};

out:
	return {std::move(status), nullptr};
}

ndk::ScopedAStatus SupplicantSendMessageAndRecvReplyStatus(uint16_t method_id,
	const std::vector<uint8_t>& payload)
{
	auto [status, response] =
		SupplicantSendMessageAndWaitForReply(method_id, payload);
	if (!status.isOk())
		return std::move(status);

	HalStatusParam param;
	if (!SupplicantParseHalStatus(response->getData(),
		response->getLength(), param)) {
		ALOGE("Received invalid response status.");
		return SupplicantCreateStatus(
			SupplicantStatusCode::FAILURE_ARGS_INVALID);
	}

	return SupplicantCreateStatus(param.status, param.info.c_str());
}

namespace qti {
namespace hal {
namespace rpc {

#define WAIT_REPLY_TIMEOUT_MICROSECOND  500

SupplicantRpcMessageHandle::SupplicantRpcMessageHandle()
{
}

SupplicantRpcMessageHandle::SupplicantRpcMessageHandle(
	std::shared_ptr<SomeipClient> client) : client_(client)
{
}

SupplicantRpcMessageHandle::~SupplicantRpcMessageHandle()
{
	client_.reset();
	response_.reset();
}

bool SupplicantRpcMessageHandle::init()
{
	initEventsHandlers();
	initRequestsHandlers();

	return true;
}

void SupplicantRpcMessageHandle::deinit()
{
	client_.reset();
	response_.reset();

	events.clear();
	event_handler_map_.clear();
	request_handler_map_.clear();
}

void SupplicantRpcMessageHandle::recvMessage(
	std::shared_ptr<SomeipMessage> message)
{
	if (!message)
		return;

	if (message->isResponse())
		processResponse(message);
	else if (message->isEvent())
		processEvent(message);
	else if (message->isRequest())
		processRequest(message);
}

bool SupplicantRpcMessageHandle::sendRequest(uint16_t method_id,
	const std::vector<uint8_t>& data)
{
	if (!client_)
		return false;

	ALOGD("RPC: send someip request with id 0x%x", method_id);
	return client_->sendRequest(method_id, data);
}

std::shared_ptr<SomeipMessage> SupplicantRpcMessageHandle::waitForResponse()
{
	std::chrono::steady_clock::time_point elapsed(
		std::chrono::steady_clock::now() +
		std::chrono::milliseconds(WAIT_REPLY_TIMEOUT_MICROSECOND));

	std::unique_lock<std::mutex> lock(mutex_);
	if (condition_.wait_until(lock, elapsed) == std::cv_status::timeout) {
		ALOGE("Timeout waiting for rpc response");
		return nullptr;
	}

	return std::move(response_);
}

bool SupplicantRpcMessageHandle::sendResponse(uint16_t method_id,
	const std::vector<uint8_t>& data)
{
	if (!client_)
		return false;

	ALOGD("RPC: send someip response with id 0x%x", method_id);
	return client_->sendResponse(method_id, data);
}

bool SupplicantRpcMessageHandle::sendResponse(
	std::shared_ptr<SomeipMessage> request,
	const std::vector<uint8_t>& data)
{
	if (!client_)
		return false;

	ALOGD("RPC: send someip response with id 0x%x", request->getMethodId());
	std::shared_ptr<SomeipMessage> response =
		std::make_shared<SomeipMessage>(request->createResponse(data));
	return client_->sendMessage(response);
}

void SupplicantRpcMessageHandle::registerEventHandler(uint16_t id,
	EventDataHandler handler)
{
	events.push_back(id);
	event_handler_map_[id] = handler;
}

void SupplicantRpcMessageHandle::registerRequestHandler(uint16_t id,
	RequestDataHandler handler)
{
	request_handler_map_[id] = handler;
}

void SupplicantRpcMessageHandle::initEventsHandlers()
{
	events.clear();
	event_handler_map_.clear();

	if (!SupplicantRpcInitEvents(shared_from_this()))
		ALOGE("Supplicant rpc init events fail");
}

void SupplicantRpcMessageHandle::initRequestsHandlers()
{
	request_handler_map_.clear();

	if (!SupplicantRpcInitCertificateRequests(shared_from_this()))
		ALOGE("Supplicant rpc init request handler fail");
}

void SupplicantRpcMessageHandle::processEvent(
	std::shared_ptr<SomeipMessage> event)
{
	EventDataHandler handler = nullptr;
	uint16_t methodId = event->getMethodId();
	auto item = event_handler_map_.find(methodId);
	if (item != event_handler_map_.end())
		handler = item->second;
	if (!handler) {
		ALOGE("Received unsupported event 0x%x", methodId);
		return;
	}

	ALOGD("Received rpc event 0x%x", methodId);

	handler(event->getData(), event->getLength());
}

void SupplicantRpcMessageHandle::processRequest(
	std::shared_ptr<SomeipMessage> request)
{
	RequestDataHandler handler = nullptr;
	uint16_t methodId = request->getMethodId();
	auto item = request_handler_map_.find(methodId);
	if (item != request_handler_map_.end())
		handler = item->second;
	if (!handler) {
		ALOGE("Received unsupported request 0x%x", methodId);
		return;
	}

	ALOGD("Received rpc request 0x%x", methodId);

        std::vector<uint8_t> data;
        handler(request->getData(), request->getLength(), data);
	sendResponse(request, data);
}

void SupplicantRpcMessageHandle::processResponse(
	std::shared_ptr<SomeipMessage> response)
{
	response_ = response;
	condition_.notify_one();

	ALOGD("Received rpc response 0x%x", response->getMethodId());
}

} // rpc
} // hal
} // qti
