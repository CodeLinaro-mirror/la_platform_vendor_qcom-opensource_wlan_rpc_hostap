/*
 * Copyright (c) 2024 Qualcomm Innovation Center, Inc. All rights reserved.
 * SPDX-License-Identifier: BSD-3-Clause-Clear
 */

#include <android-base/logging.h>
#include <someip_common_def.h>
#include <utils/Log.h>

#include "supplicant_rpc_client.h"
#include "supplicant_rpc_message.h"

namespace {
static uint16_t SUPPLICANT_INSTANCE_ID = 0x3330;
static uint16_t SUPPLICANT_EVNTGROUP_ID = 0xCCC0;
static const std::string SUPPLICANT_SOMEIP_CLIENT_NAME =
	"supplicant_someip_client";
}

namespace qti {
namespace hal {
namespace rpc {

SupplicantSomeipClient* SupplicantSomeipClient::rpc_client_ = NULL;

SupplicantSomeipClient::SupplicantSomeipClient()
	: state_(RpcState::STOPPED), available_callback_(nullptr)
{
}

SupplicantSomeipClient* SupplicantSomeipClient::getRpcClient()
{
	if (!rpc_client_)
		rpc_client_ = new SupplicantSomeipClient();
	return rpc_client_;
}

void SupplicantSomeipClient::destroyRpcClient()
{
	if (!rpc_client_)
		return;

	rpc_client_->stop();
	rpc_client_->deinit();
	delete rpc_client_;
	rpc_client_ = NULL;
}

std::shared_ptr<SupplicantRpcMessageHandle>
	SupplicantSomeipClient::getMessageHandle()
{
	return message_handle_;
}

void SupplicantSomeipClient::registerAvailabilityHandler(
	SomeipAvailabilityHandler handler)
{
	available_callback_ = handler;
}

bool SupplicantSomeipClient::init()
{
	client_ = std::make_shared<SomeipClient>(
		SUPPLICANT_SOMEIP_CLIENT_NAME);
	if (!client_)
		return false;

	message_handle_ = std::make_shared<SupplicantRpcMessageHandle>(client_);
	if (!message_handle_ || !message_handle_->init()) {
		ALOGE("Supplicant RPC message handle init fail");
		return false;
	}

	SomeipContext context(WIFI_SUPPLICANT_SERVICE_ID,
		SUPPLICANT_INSTANCE_ID, SUPPLICANT_EVNTGROUP_ID,
		message_handle_->events);
	context.callback.availability_handler =
		std::bind(&SupplicantSomeipClient::rpcServiceAailabilityHandler,
			this, std::placeholders::_1);
	context.callback.message_handler =
		std::bind(&SupplicantRpcMessageHandle::recvMessage,
			this->message_handle_, std::placeholders::_1);
	client_->addService(context);

	return client_->init();
}

void SupplicantSomeipClient::deinit()
{
	if (message_handle_) {
		message_handle_->deinit();
		message_handle_.reset();
	}

	if (client_) {
		client_->deinit();
		client_.reset();
	}
}

bool SupplicantSomeipClient::start()
{
	if (!client_)
		return false;

	thread_ = std::make_shared<std::thread>([this]() {client_->start();});
	if (!thread_->joinable())
		return false;

	state_ = RpcState::STARTED;

	return true;
}

void SupplicantSomeipClient::stop()
{
	if (!client_ || !thread_)
		return;

	if (state_ == RpcState::STOPPED)
		return; /*Alreay stopped */

	client_->stop();
	thread_->join();
	thread_.reset();
	state_ = RpcState::STOPPED;
}

void SupplicantSomeipClient::rpcServiceAailabilityHandler(bool available)
{
	if (available) {
		ALOGI("RPC client connection available.");
		if (state_ == RpcState::STARTED) {
			state_ = RpcState::AVAILABLE;
			if (available_callback_)
				available_callback_(true);
		}
	} else {
		ALOGI("RPC client connection unavailable.");
		if (state_ == RpcState::AVAILABLE) {
			state_ = RpcState::STOPPED;
			LOG(FATAL) << "wpa_supplicant rpc connection lost.";
		}
	}
}

} // rpc
} // hal
} // qti
