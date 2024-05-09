/*
 * Copyright (c) 2024 Qualcomm Innovation Center, Inc. All rights reserved.
 * SPDX-License-Identifier: BSD-3-Clause-Clear
 */

#ifndef SUPPLICANT_RPC_CLIENT_H
#define SUPPLICANT_RPC_CLIENT_H

#include <someip_client.h>
#include <thread>

#include "supplicant_rpc_message.h"

namespace qti {
namespace hal {
namespace rpc {

class SupplicantSomeipClient
{
public:
	static SupplicantSomeipClient* getRpcClient();
	static void destroyRpcClient();

	std::shared_ptr<SupplicantRpcMessageHandle> getMessageHandle();
	void registerAvailabilityHandler(SomeipAvailabilityHandler handler);

	bool init();
	void deinit();

	bool start();
	void stop();

private:
	SupplicantSomeipClient();
	~SupplicantSomeipClient() = default;

	void rpcServiceAailabilityHandler(bool available);

	static SupplicantSomeipClient* rpc_client_;

	enum class RpcState {STOPPED, STARTED, AVAILABLE};
        RpcState state_;

	std::shared_ptr<std::thread> thread_;
	std::shared_ptr<SomeipClient> client_;

	SomeipAvailabilityHandler available_callback_;
	std::shared_ptr<SupplicantRpcMessageHandle> message_handle_;
};

} // rpc
} // hal
} // qti

#endif /* SUPPLICANT_RPC_CLIENT_H */
