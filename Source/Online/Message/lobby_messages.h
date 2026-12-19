//-----------------------------------------------------------------------------
//           Name: lobby_messages.h
//      Developer: Overgrowth Online (crxhvrd)
//    Description: Lobbies ("the camp", Source/Online/lobby.h).
//                 LobbyState: the host's whole lobby as JSON, to everyone (on a
//                 change, once a second, and right before a level is announced:
//                 a joiner must know the camp before it loads it). Host only.
//                 LobbyRequest: a guest asks the host (its ready, for now); the
//                 host decides and the next LobbyState tells everyone.
//        License: Apache-2.0, like the rest of the engine (see LICENSE)
//-----------------------------------------------------------------------------
#pragma once

#include "online_message_base.h"

#include <string>

namespace OnlineMessages {
class LobbyState : public OnlineMessageBase {
   public:
    std::string json;

    explicit LobbyState(const std::string& json);

    static binn* Serialize(void* object);
    static void Deserialize(void* object, binn* source);
    static void Execute(const OnlineMessageRef& ref, void* object, PeerID from);
    static void* Construct(void* mem);
    static void Destroy(void* object);
};

class LobbyRequest : public OnlineMessageBase {
   public:
    std::string kind;
    std::string value;

    LobbyRequest(const std::string& kind, const std::string& value);

    static binn* Serialize(void* object);
    static void Deserialize(void* object, binn* source);
    static void Execute(const OnlineMessageRef& ref, void* object, PeerID from);
    static void* Construct(void* mem);
    static void Destroy(void* object);
};
// Host transfer (host -> each guest): "host" to the chosen player, with the private
// settings; "join" to everyone else, with where the new camp will be
class LobbyTransfer : public OnlineMessageBase {
   public:
    std::string role, token, name, address, steam, camp, card, settings;
    int port = 0;

    LobbyTransfer(const std::string& role, const std::string& token, const std::string& name, const std::string& address,
                  const std::string& steam, int port, const std::string& camp, const std::string& card,
                  const std::string& settings);

    static binn* Serialize(void* object);
    static void Deserialize(void* object, binn* source);
    static void Execute(const OnlineMessageRef& ref, void* object, PeerID from);
    static void* Construct(void* mem);
    static void Destroy(void* object);
};
}  // namespace OnlineMessages
