/*
 * Copyright (c) 2024 Qualcomm Innovation Center, Inc. All rights reserved.
 * SPDX-License-Identifier: BSD-3-Clause-Clear
 */

#ifndef HOSTAPD_RPC_CLIENT_H
#define HOSTAPD_RPC_CLIENT_H

#include <someip_client.h>
#include <thread>

#include "hostapd_rpc.h"

namespace qti {
namespace hal {
namespace rpc {

using aidl::android::hardware::wifi::hostapd::HostapdRpc;

typedef std::function<void(uint8_t*, size_t)> EventDataHandler;

class HostapdRpcClient
{
public:
	static HostapdRpcClient* getRpcClient();
	static void destroyRpcClient();

	bool init();
	void deinit();

	bool start();
	void stop();

	bool sendRequest(uint16_t method_id, const std::vector<uint8_t>& data);
	std::shared_ptr<SomeipMessage> waitForResponse();

	void registerEventHandler(uint16_t id, EventDataHandler handler);

	bool registerAidlService();
	std::shared_ptr<HostapdRpc> getAidlService();

private:
	HostapdRpcClient();
	~HostapdRpcClient() = default;

	void remoteServiceAailabilityHandler(bool available);
	void recvMessage(std::shared_ptr<SomeipMessage> message);
	void processEvent(std::shared_ptr<SomeipMessage> event);
	void processResponse(std::shared_ptr<SomeipMessage> response);

	// Singleton instance of this class.
	static HostapdRpcClient* rpc_client_;

	enum class RpcState {STOPPED, STARTED, AVAILABLE};
	RpcState state_;

	std::shared_ptr<std::thread> thread_;
	std::shared_ptr<SomeipClient> client_;

	std::mutex mutex_;
	std::condition_variable condition_;
	std::shared_ptr<SomeipMessage> response_;

	std::vector<uint16_t> events_;
	std::map<uint16_t, EventDataHandler> event_handler_map_;

	std::shared_ptr<HostapdRpc> aidl_service_;
};

}  // namespace rpc
}  // namespace hal
}  // namespace qti

#endif /* HOSTAPD_RPC_CLIENT_H */
