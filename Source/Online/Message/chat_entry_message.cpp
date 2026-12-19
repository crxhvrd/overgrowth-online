//-----------------------------------------------------------------------------
//           Name: chat_entry_message.cpp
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
#include "chat_entry_message.h"

#include <Main/engine.h>
#include <Utility/binn_util.h>
#include <Online/online.h>
#include <Online/online_utility.h>

namespace OnlineMessages {
ChatEntryMessage::ChatEntryMessage(const std::string& entry, int sender) : OnlineMessageBase(OnlineMessageCategory::LEVEL_TRANSIENT),
                                                               sender(sender), entry(entry) {
}

binn* ChatEntryMessage::Serialize(void* object) {
    ChatEntryMessage* t = static_cast<ChatEntryMessage*>(object);
    binn* l = binn_object();

    binn_object_set_std_string(l, "entry", t->entry);

    binn_object_set_int32(l, "sender", t->sender);
    return l;
}

void ChatEntryMessage::Deserialize(void* object, binn* l) {
    ChatEntryMessage* t = static_cast<ChatEntryMessage*>(object);

    binn_object_get_int32(l, "sender", &t->sender);
    binn_object_get_std_string(l, "entry", &t->entry);
}

void ChatEntryMessage::Execute(const OnlineMessageRef& ref, void* object, PeerID from) {
    ChatEntryMessage* t = static_cast<ChatEntryMessage*>(object);

    // Overgrowth Online: printable and short, from a known player
    if (t->entry.size() > 200) {
        t->entry.resize(200);
    }
    for (char& c : t->entry) {
        if ((unsigned char)c < 32 || c == 127) {
            c = ' ';
        }
    }
    if (Online::Instance()->IsHosting() && Online::Instance()->online_session->player_states.count(from) == 0) {
        return;
    }

    // Hosts will prefix name of sender and send it to everyone, clients will simply apply it here.
    if (Online::Instance()->IsActive()) {
        if (Online::Instance()->IsHosting()) {
            Online* online = Online::Instance();
            auto line = online->online_session->player_states[from].playername + ": " + t->entry;
            online->Send<ChatEntryMessage>(line, (int)from);
            if (OnlineUtility::IsCommand(t->entry)) OnlineUtility::HandleCommand(from, t->entry);
            else if (!online->lobby.Muted(from)) online->AddLocalChatMessage(line);
        } else if (!Online::Instance()->lobby.Muted(t->sender)) {
            Online::Instance()->AddLocalChatMessage(t->entry);
        }
    }
}

void* ChatEntryMessage::Construct(void* mem) {
    return new (mem) ChatEntryMessage("");
}

void ChatEntryMessage::Destroy(void* object) {
    ChatEntryMessage* t = static_cast<ChatEntryMessage*>(object);
    t->~ChatEntryMessage();
}
}  // namespace OnlineMessages
