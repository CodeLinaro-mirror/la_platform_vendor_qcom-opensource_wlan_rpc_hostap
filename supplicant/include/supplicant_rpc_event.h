/*
 * Copyright (c) 2024 Qualcomm Innovation Center, Inc. All rights reserved.
 * SPDX-License-Identifier: BSD-3-Clause-Clear
 */

#ifndef SUPPLICANT_RPC_EVENT_H
#define SUPPLICANT_RPC_EVENT_H

#include "supplicant_rpc_message.h"

namespace aidl {
namespace android {
namespace hardware {
namespace wifi {
namespace supplicant {

using qti::hal::rpc::SupplicantRpcMessageHandle;
bool SupplicantRpcInitEvents(
	std::shared_ptr<SupplicantRpcMessageHandle> messageHandle);

}  // namespace supplicant
}  // namespace wifi
}  // namespace hardware
}  // namespace android
}  // namespace aidl

#endif
