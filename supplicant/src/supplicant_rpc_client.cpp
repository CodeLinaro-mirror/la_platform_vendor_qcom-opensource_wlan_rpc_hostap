/*
 * Copyright (c) 2024 Qualcomm Innovation Center, Inc. All rights reserved.
 * SPDX-License-Identifier: BSD-3-Clause-Clear
 */

#include <thread>

#include <someip_api.h>
#include <someip_common_def.h>
#include <utils/Log.h>

#include "aidl_rpc_manager.h"
#include "supplicant_rpc_client.h"
#include "supplicant_rpc_message.h"

using aidl::android::hardware::wifi::supplicant::AidlRpcManager;

#define MAX_SOMEIP_START_TIMEOUT_IN_SEC		60
#define WAIT_REPLY_TIMEOUT_MICROSECOND		500

#define SUPPLICANT_INSTANCE_ID			((uint16_t)0x2220)
#define SUPPLICANT_EVNTGROUP_ID			((uint16_t)0xAAA0)

#define SUPPLICANT_SOMEIP_CLINET_NAME		"supplicant_someip_client"

static SomeipRegisterInfo client_info;
static std::shared_ptr<std::thread> supplicant_rpc_client_thread_t;

static void SupplicantRpcConnectionHandler(bool available)
{
	AidlRpcManager *manager = AidlRpcManager::getInstance();
	if (manager)
		manager->rpcConnectionHandler(available);
}

static bool SupplicantInitRpcClient()
{
	client_info.context.app_name = SUPPLICANT_SOMEIP_CLINET_NAME;
	client_info.context.service_id = WIFI_SUPPLICANT_SERVICE_ID;
	client_info.context.service_instance_id = SUPPLICANT_INSTANCE_ID;

	client_info.context.eventgroup_id = SUPPLICANT_EVNTGROUP_ID;
	client_info.context.event_id = SupplicantCreateEventArray();
	client_info.context.event_id_number = SupplicantGetEventCount();

	client_info.dataCallback = &SupplicantRecvMessageHandler;
	client_info.availableCallback = &SupplicantRpcConnectionHandler;

	return someip_init(&client_info);
}

static void SupplicantDeinitRpcClient()
{
	SupplicantFreeEventArray(client_info.context.event_id);
}

static void SupplicantRpcClientThreadHandler()
{
	uint32_t timeout_in_sec = 1;
	uint32_t total_timeout = 0;

	while (true) {
		if (someip_open())
			break;

		ALOGE("Failed to start SomeIP Client.");
		/* Start someip every 1 second, until timeout occurs */
		if (total_timeout < MAX_SOMEIP_START_TIMEOUT_IN_SEC) {
			sleep(timeout_in_sec);
			total_timeout += timeout_in_sec;
		} else {
			ALOGE("fail to start someip in %d sec", total_timeout);
			break;
		}
	}
}

int SupplicantStartRpcClient()
{
	if (!SupplicantInitRpcClient()) {
		ALOGE("Can't initialize application %s",
		      SUPPLICANT_SOMEIP_CLINET_NAME);
		return -1;
	}

	supplicant_rpc_client_thread_t =
		std::make_shared<std::thread>(&SupplicantRpcClientThreadHandler);

	return 0;
}
void SupplicantStopRpcClient()
{
	someip_close();

	if (supplicant_rpc_client_thread_t)
		if (supplicant_rpc_client_thread_t->joinable())
			supplicant_rpc_client_thread_t->join();

	someip_deinit();

	SupplicantDeinitRpcClient();
}
