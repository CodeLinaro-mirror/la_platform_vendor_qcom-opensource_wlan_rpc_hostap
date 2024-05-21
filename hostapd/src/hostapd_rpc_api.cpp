/*
 * Copyright (c) 2024 Qualcomm Innovation Center, Inc. All rights reserved.
 * SPDX-License-Identifier: BSD-3-Clause-Clear
 */

#include <utils/Log.h>

#include "hostapd_rpc_api.h"
#include "hostapd_rpc_client.h"

using qti::hal::rpc::HostapdRpcClient;

bool HostapdRpcStartClient()
{
	ALOGI("Hostapd rpc client starting");
	HostapdRpcClient* rpc_client = HostapdRpcClient::getRpcClient();
	if (!rpc_client) {
		ALOGE("Hostapd rpc client instance create fail");
		return false;
	}

	if (!rpc_client->init()) {
		ALOGE("Hostapd rpc client init fail.");
		return false;
	}

	if (!rpc_client->start()) {
		ALOGE("Hostapd rpc client start fail.");
		rpc_client->deinit();
		return false;
	}

	ALOGI("Hostapd rpc client started");
	return true;
}

void HostapdRpcStopClient()
{
	ALOGI("Hostapd rpc client stopping");
	HostapdRpcClient* rpc_client = HostapdRpcClient::getRpcClient();
	if (rpc_client)
		rpc_client->destroyRpcClient();

	ALOGI("Hostapd rpc client stopped");
}
