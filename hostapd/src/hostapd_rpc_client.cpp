/*
 * Copyright (c) 2024 Qualcomm Innovation Center, Inc. All rights reserved.
 * SPDX-License-Identifier: BSD-3-Clause-Clear
 */

#include <android-base/logging.h>
#include <android/binder_process.h>
#include <android/binder_manager.h>
#include <chrono>
#include <someip_common_def.h>
#include <utils/Log.h>

#include "hostapd_rpc_client.h"
#include "hostapd_rpc_event.h"
#include "hostapd_rpc_message.h"

namespace {
#define WAIT_REPLY_TIMEOUT_MICROSECOND  500
static uint16_t HOSTAPD_INSTANCE_ID = 0x4440;
static uint16_t HOSTAPD_EVNTGROUP_ID = 0xDDD0;
static const std::string HOSTAPD_SOMEIP_CLIENT_NAME =
	"hostapd_someip_client";
}

namespace qti {
namespace hal {
namespace rpc {

using aidl::android::hardware::wifi::hostapd::HostapdRpcInitEvents;

HostapdRpcClient *HostapdRpcClient::rpc_client_ = NULL;

HostapdRpcClient::HostapdRpcClient()
	: state_(RpcState::STOPPED)
{
}

HostapdRpcClient* HostapdRpcClient::getRpcClient()
{
	if (!rpc_client_)
		rpc_client_ = new HostapdRpcClient();
	return rpc_client_;
}

void HostapdRpcClient::destroyRpcClient()
{
	if (!rpc_client_)
		return;

	rpc_client_->stop();
	rpc_client_->deinit();
	delete rpc_client_;
	rpc_client_ = NULL;
}

bool HostapdRpcClient::init()
{
	HostapdRpcInitEvents();

	SomeipContext context(WIFI_HOSTAPD_SERVICE_ID,
		HOSTAPD_INSTANCE_ID, HOSTAPD_EVNTGROUP_ID, events_);
	context.callback.availability_handler =
		std::bind(&HostapdRpcClient::remoteServiceAailabilityHandler,
			this, std::placeholders::_1);
	context.callback.message_handler =
		std::bind(&HostapdRpcClient::recvMessage, this,
			std::placeholders::_1);
	client_ = std::make_shared<SomeipClient>(
		HOSTAPD_SOMEIP_CLIENT_NAME, context);
	return client_ && client_->init();
}

void HostapdRpcClient::deinit()
{
	if (client_) {
		client_->deinit();
		client_.reset();
	}

	events_.clear();
	event_handler_map_.clear();
}

bool HostapdRpcClient::start()
{
	if (!client_)
		return false;

	thread_ = std::make_shared<std::thread>([this]() {client_->start();});
	if (!thread_->joinable())
		return false;

	state_ = RpcState::STARTED;

	return true;
}

void HostapdRpcClient::stop()
{
	if (!client_ || !thread_)
		return;

	if (state_ == RpcState::STOPPED)
		return; // Already stopped.

	client_->stop();
	thread_->join();
	thread_.reset();
	state_ = RpcState::STOPPED;
}

bool HostapdRpcClient::sendRequest(uint16_t method_id,
	const std::vector<uint8_t>& data)
{
	if (!client_)
		return false;

	ALOGD("RPC: send someip request with id 0x%x", method_id);
	return client_->sendRequest(method_id, data);
}

std::shared_ptr<SomeipMessage> HostapdRpcClient::waitForResponse()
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

void HostapdRpcClient::registerEventHandler(uint16_t id,
	EventDataHandler handler)
{
	events_.push_back(id);
	event_handler_map_[id] = handler;
}

bool HostapdRpcClient::registerAidlService()
{
	aidl_service_ = ndk::SharedRefBase::make<HostapdRpc>();
	if (!aidl_service_)
		return false;

	ALOGD("Add service");
	std::string instance = std::string() +
		HostapdRpc::descriptor + "/default";
	if (AServiceManager_addService(aidl_service_->asBinder().get(),
		instance.c_str()) != STATUS_OK) {
		aidl_service_.reset();
		return false;
	}

	return true;
}

std::shared_ptr<HostapdRpc> HostapdRpcClient::getAidlService()
{
	return aidl_service_;
}

void HostapdRpcClient::remoteServiceAailabilityHandler(bool available)
{
	if (available) {
		ALOGI("RPC client connection available.");
		if (state_ == RpcState::STARTED) {
			state_ = RpcState::AVAILABLE;

			registerAidlService();
		}
	} else {
		ALOGI("RPC client connection unavailable.");
		if (state_ == RpcState::AVAILABLE) {
			state_ = RpcState::STOPPED;
			LOG(FATAL) << "hostapd rpc connection lost.";
		}
	}
}

void HostapdRpcClient::recvMessage(std::shared_ptr<SomeipMessage> message)
{
	if (!message)
		return;

	if (message->isResponse())
		processResponse(message);
	else if (message->isEvent())
		processEvent(message);
}

void HostapdRpcClient::processEvent(std::shared_ptr<SomeipMessage> event)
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

void HostapdRpcClient::processResponse(std::shared_ptr<SomeipMessage> response)
{
	response_ = response;
	condition_.notify_one();

	ALOGD("Received rpc response 0x%x", response->getMethodId());
}

}  // namespace rpc
}  // namespace hal
}  // namespace qti
