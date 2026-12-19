//-----------------------------------------------------------------------------
//           Name: pcs_build_version_request_message.cpp
//      Developer: Wolfire Games LLC
//    Description:
//        License: Read below
//-----------------------------------------------------------------------------
//
//   Copyright 2022 Wolfire Games LLC
//
//   Licensed under the Apache License, Version 2.0 (the "License");
//   you may not use this file except in compliance with the License.
//   You may obtain a copy of the License at
//
//       http://www.apache.org/licenses/LICENSE-2.0
//
//   Unless required by applicable law or agreed to in writing, software
//   distributed under the License is distributed on an "AS IS" BASIS,
//   WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
//   See the License for the specific language governing permissions and
//   limitations under the License.
//
//-----------------------------------------------------------------------------
#include "pcs_build_version_request_message.h"

#include <Online/Message/pcs_build_version_message.h>
#include <Online/online.h>
#include <Online/online_utility.h>

#include <Version/version.h>
#include <Utility/binn_util.h>

namespace OnlineMessages {
PCSBuildVersionRequestMessage::PCSBuildVersionRequestMessage(const std::string& nonce) : OnlineMessageBase(OnlineMessageCategory::TRANSIENT), nonce(nonce) {
}

binn* PCSBuildVersionRequestMessage::Serialize(void* object) {
    binn* l = binn_object();
    binn_object_set_std_string(l, "nonce", static_cast<PCSBuildVersionRequestMessage*>(object)->nonce);
    return l;
}

void PCSBuildVersionRequestMessage::Deserialize(void* object, binn* l) {
    binn_object_get_std_string(l, "nonce", &static_cast<PCSBuildVersionRequestMessage*>(object)->nonce);
}

void PCSBuildVersionRequestMessage::Execute(const OnlineMessageRef& ref, void* object, PeerID from) {
    Peer* peer = Online::Instance()->GetPeerFromID(from);
    if (peer == nullptr) {
        return;  // (gone meanwhile)
    }
    Online* online = Online::Instance();
    if (!online->IsClient()) return;
    auto proof = online->lobby.Answer(static_cast<PCSBuildVersionRequestMessage*>(object)->nonce);
    if (proof != "prompt")
        online->SendTo<PCSBuildVersionMessage>(peer->conn_id, GetBuildID(), OnlineUtility::GetOvergrowthOnlineVersion(),
                                               proof, online->lobby.Access("ticket", 0, ""));
}

void* PCSBuildVersionRequestMessage::Construct(void* mem) {
    return new (mem) PCSBuildVersionRequestMessage();
}

void PCSBuildVersionRequestMessage::Destroy(void* object) {
    PCSBuildVersionRequestMessage* bvr = static_cast<PCSBuildVersionRequestMessage*>(object);
    bvr->~PCSBuildVersionRequestMessage();
}
}  // namespace OnlineMessages
