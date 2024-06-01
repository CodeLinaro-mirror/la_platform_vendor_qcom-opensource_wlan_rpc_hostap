/*
 * Copyright (c) 2024 Qualcomm Innovation Center, Inc. All rights reserved.
 * SPDX-License-Identifier: BSD-3-Clause-Clear
 */

#include <android-base/logging.h>
#include <someip_common_def.h>
#include <supplicant_msg_common.h>
#include <utils/Log.h>

#include "aidl_rpc_manager.h"
#include "supplicant_rpc_certificate.h"
#include "supplicant_rpc_client.h"
#include "supplicant_rpc_event.h"

using aidl::android::hardware::wifi::supplicant::AidlRpcManager;
using aidl::android::hardware::wifi::supplicant::SupplicantRpcInitCertificateRequests;
using aidl::android::hardware::wifi::supplicant::SupplicantRpcInitEvents;
using qti::hal::rpc::SomeipCallback;
using qti::hal::rpc::SomeipClient;
using qti::hal::rpc::SomeipContext;
using qti::hal::rpc::SomeipMessage;

static uint16_t SUPPLICANT_INSTANCE_ID = 0x3330;
static uint16_t SUPPLICANT_EVNTGROUP_ID = 0xCCC0;
static const std::string SUPPLICANT_SOMEIP_CLIENT_NAME =
	"supplicant_someip_client";

static std::shared_ptr<SomeipClient> client;
static std::vector<uint16_t> events;
static std::map<uint16_t, EventDataHandler> event_handler_map;
static std::map<uint16_t, RequestDataHandler> request_handler_map;

static bool SupplicantRpcInitEventHandler()
{
	if (!SupplicantRpcInitEvents()) {
		ALOGE("Supplicant rpc init events fail");
		return false;
	}
	return true;
}

static bool SupplicantRpcInitRequestHandler()
{
	if (!SupplicantRpcInitCertificateRequests()) {
		ALOGE("Supplicant rpc init request handler fail");
		return false;
	}
	return true;
}

static void SupplicantRpcEventHandler(std::shared_ptr<SomeipMessage> event)
{
	EventDataHandler handler = nullptr;
	uint16_t methodId = event->getMethodId();
	auto item = event_handler_map.find(methodId);
	if (item != event_handler_map.end())
		handler = item->second;
	if (!handler) {
		ALOGE("Received unsupported event 0x%x", methodId);
		return;
	}

	ALOGD("Received rpc event 0x%x", methodId);

	handler(event->getData(), event->getLength());
}

static void SupplicantRpcRequestHandler(std::shared_ptr<SomeipMessage> request)
{
	RequestDataHandler handler = nullptr;
	uint16_t methodId = request->getMethodId();
	auto item = request_handler_map.find(methodId);
	if (item != request_handler_map.end())
		handler = item->second;
	if (!handler) {
		ALOGE("Received unsupported request 0x%x", methodId);
		return;
	}

	ALOGD("Received rpc request 0x%x", methodId);

	std::vector<uint8_t> data;
	handler(request->getData(), request->getLength(), data);

	std::shared_ptr<SomeipMessage> response =
		std::make_shared<SomeipMessage>(request->createResponse(data));
	client->sendMessage(response);
}

static void SupplicantRpcMessageHandler(std::shared_ptr<SomeipMessage> message)
{
	if (!message)
		return;

	if (message->isEvent())
		SupplicantRpcEventHandler(message);
	else if (message->isRequest())
		SupplicantRpcRequestHandler(message);
}

static void SupplicantRpcAvailabilityHandler(bool available)
{
	if (available) {
		ALOGI("RPC client connection available.");
		AidlRpcManager* manager = AidlRpcManager::getInstance();
		if (manager)
			manager->rpcServiceReady();
	} else {
		ALOGI("RPC client connection unavailable.");
		LOG(FATAL) << "wpa_supplicant rpc connection lost.";
	}
}

bool SupplicantSomeipClientInit()
{
	SupplicantRpcInitEventHandler();
	SupplicantRpcInitRequestHandler();

	SomeipCallback callback(&SupplicantRpcAvailabilityHandler,
		nullptr, &SupplicantRpcMessageHandler);
	SomeipContext context(WIFI_SUPPLICANT_SERVICE_ID,
		SUPPLICANT_INSTANCE_ID, SUPPLICANT_EVNTGROUP_ID, events);
	context.registerCallback(callback);

	client = std::make_shared<SomeipClient>(
		SUPPLICANT_SOMEIP_CLIENT_NAME, context);
	if (!client)
		return false;

	return client->init();
}

void SupplicantSomeipClientDeinit()
{
	if (client) {
		client->deinit();
		client.reset();
	}

	events.clear();
	event_handler_map.clear();
	request_handler_map.clear();
}

bool SupplicantSomeipClientStart()
{
	if (!client)
		return false;

	return client->start(true);
}

void SupplicantSomeipClientStop()
{
	if (client)
		client->stop();
}

void SupplicantRegisterEventHandler(uint16_t id, EventDataHandler handler)
{
	events.push_back(id);
	event_handler_map[id] = handler;
}

void SupplicantRegisterRequestHandler(uint16_t id, RequestDataHandler handler)
{
	request_handler_map[id] = handler;
}

std::shared_ptr<SomeipMessage> SupplicantSendRequestAndRecvReply(
	uint16_t method_id, const std::vector<uint8_t>& payload)
{
	if (!client)
		return nullptr;

	return client->sendRequestAndWaitForReply(method_id, payload);
}

ndk::ScopedAStatus SupplicantSendMessageAndRecvReplyStatus(uint16_t method_id,
	const std::vector<uint8_t>& payload)
{
	auto response = SupplicantSendRequestAndRecvReply(method_id, payload);
	if (!response) {
		ALOGE("No response message received for 0x%x", method_id);
		return SupplicantCreateStatus(
			SupplicantStatusCode::FAILURE_NETWORK_INVALID);
	}

	HalStatusParam param;
	if (!SupplicantParseHalStatus(response->getData(),
		response->getLength(), param)) {
		ALOGE("Received invalid response status.");
		return SupplicantCreateStatus(
			SupplicantStatusCode::FAILURE_ARGS_INVALID);
	}

	return SupplicantCreateStatus(param.status, param.info.c_str());
}
