//-----------------------------------------------------------------------------
//           Name: lobby_messages.cpp
//      Developer: Overgrowth Online (crxhvrd)
//    Description: Lobbies: LobbyState and LobbyRequest (lobby_messages.h).
//        License: Apache-2.0, like the rest of the engine (see LICENSE)
//-----------------------------------------------------------------------------
#include "lobby_messages.h"

#include <Online/online.h>
#include <Online/clock_sync.h>

#include <cstdlib>

namespace OnlineMessages {
// TRANSIENT: also to a joiner that hasn't loaded a level yet (it must know the camp first)
LobbyState::LobbyState(const std::string& json) : OnlineMessageBase(OnlineMessageCategory::TRANSIENT), json(json) {
}

binn* LobbyState::Serialize(void* object) {
    LobbyState* m = static_cast<LobbyState*>(object);
    binn* l = binn_object();
    binn_object_set_std_string(l, "j", m->json);
    return l;
}

void LobbyState::Deserialize(void* object, binn* l) {
    LobbyState* m = static_cast<LobbyState*>(object);
    binn_object_get_std_string(l, "j", &m->json);
}

void LobbyState::Execute(const OnlineMessageRef& ref, void* object, PeerID from) {
    LobbyState* m = static_cast<LobbyState*>(object);
    Online* online = Online::Instance();
    if (online->IsClient()) {
        online->lobby.Receive(m->json, OnlineClockMs());
    }
}

void* LobbyState::Construct(void* mem) {
    return new (mem) LobbyState("");
}

void LobbyState::Destroy(void* object) {
    static_cast<LobbyState*>(object)->~LobbyState();
}

LobbyRequest::LobbyRequest(const std::string& kind, const std::string& value)
    : OnlineMessageBase(OnlineMessageCategory::TRANSIENT), kind(kind), value(value) {
}

binn* LobbyRequest::Serialize(void* object) {
    LobbyRequest* m = static_cast<LobbyRequest*>(object);
    binn* l = binn_object();
    binn_object_set_std_string(l, "k", m->kind);
    binn_object_set_std_string(l, "v", m->value);
    return l;
}

void LobbyRequest::Deserialize(void* object, binn* l) {
    LobbyRequest* m = static_cast<LobbyRequest*>(object);
    binn_object_get_std_string(l, "k", &m->kind);
    binn_object_get_std_string(l, "v", &m->value);
}

// (network thread, peers locked: queued for the main thread's LateUpdate)
void LobbyRequest::Execute(const OnlineMessageRef& ref, void* object, PeerID from) {
    LobbyRequest* m = static_cast<LobbyRequest*>(object);
    Online* online = Online::Instance();
    if (online->IsHosting() && m->kind.size() <= 32 && m->value.size() <= 256) {
        online->QueueLobbyRequest(from, m->kind, m->value);
    }
}

void* LobbyRequest::Construct(void* mem) {
    return new (mem) LobbyRequest("", "");
}

void LobbyRequest::Destroy(void* object) {
    static_cast<LobbyRequest*>(object)->~LobbyRequest();
}

LobbyTransfer::LobbyTransfer(const std::string& role, const std::string& token, const std::string& name,
                             const std::string& address, const std::string& steam, int port, const std::string& camp,
                             const std::string& card, const std::string& settings)
    : OnlineMessageBase(OnlineMessageCategory::TRANSIENT), role(role), token(token), name(name), address(address),
      steam(steam), camp(camp), card(card), settings(settings), port(port) {
}

binn* LobbyTransfer::Serialize(void* object) {
    LobbyTransfer* m = static_cast<LobbyTransfer*>(object);
    binn* l = binn_object();
    binn_object_set_std_string(l, "r", m->role);
    binn_object_set_std_string(l, "t", m->token);
    binn_object_set_std_string(l, "n", m->name);
    binn_object_set_std_string(l, "a", m->address);
    binn_object_set_std_string(l, "s", m->steam);
    binn_object_set_int32(l, "p", m->port);
    binn_object_set_std_string(l, "c", m->camp);
    binn_object_set_std_string(l, "k", m->card);
    binn_object_set_std_string(l, "x", m->settings);
    return l;
}

void LobbyTransfer::Deserialize(void* object, binn* l) {
    LobbyTransfer* m = static_cast<LobbyTransfer*>(object);
    binn_object_get_std_string(l, "r", &m->role);
    binn_object_get_std_string(l, "t", &m->token);
    binn_object_get_std_string(l, "n", &m->name);
    binn_object_get_std_string(l, "a", &m->address);
    binn_object_get_std_string(l, "s", &m->steam);
    binn_object_get_int32(l, "p", &m->port);
    binn_object_get_std_string(l, "c", &m->camp);
    binn_object_get_std_string(l, "k", &m->card);
    binn_object_get_std_string(l, "x", &m->settings);
}

// (network thread) only a guest takes it: from its host, the only peer it has
void LobbyTransfer::Execute(const OnlineMessageRef& ref, void* object, PeerID from) {
    LobbyTransfer* m = static_cast<LobbyTransfer*>(object);
    Online* online = Online::Instance();
    if (!online->IsClient() || (m->role != "host" && m->role != "join") || m->token.size() != 32 ||
        m->address.size() > 128 || m->camp.size() > 512 || m->card.size() > 8192 || m->settings.size() > 16384 ||
        m->name.size() > 64 || m->port < 0 || m->port > 65535) {
        return;
    }
    Online::CampTransfer t;
    t.become_host = m->role == "host";
    t.token = m->token;
    t.name = m->name;
    t.address = m->address;
    t.steam = m->steam.empty() ? 0 : std::strtoull(m->steam.c_str(), nullptr, 10);
    t.port = m->port;
    t.camp = m->camp;
    t.card = m->card;
    t.settings = m->settings;
    online->ReceiveTransfer(t);
}

void* LobbyTransfer::Construct(void* mem) {
    return new (mem) LobbyTransfer("", "", "", "", "", 0, "", "", "");
}

void LobbyTransfer::Destroy(void* object) {
    static_cast<LobbyTransfer*>(object)->~LobbyTransfer();
}
}  // namespace OnlineMessages
