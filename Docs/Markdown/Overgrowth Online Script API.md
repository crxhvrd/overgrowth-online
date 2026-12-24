# Overgrowth Online Script API

Version 1 (`Online_ApiVersion()` returns `1`). For mods that want to work with Overgrowth Online's
multiplayer: who is in the session, which character belongs to whom, and messages between your
scripts on every player's machine.

Everything here is available to every AngelScript context Overgrowth Online runs: level scripts,
mod level hooks (`<LevelHookFile>` in `mod.xml`), character scripts, hotspots, camera scripts,
campaign and menu scripts.

> **Stock Overgrowth 1.4 doesn't have these functions.** AngelScript has no `#if`, so a script that
> calls an `Online_*` function won't compile on the stock game. Keep your online code in its own
> script file (a level hook of its own, for example) or in a mod that requires Overgrowth Online.

## Players and ids

Every player in a session has an id that is **the same on every machine**:

- the host is `0`
- guests are `1`, `2`, ... in the order they joined
- `-1` means "nobody" (no session, or no such player)

| Function | |
|---|---|
| `int Online_ApiVersion()` | This API's version. Check it before relying on anything newer than 1. |
| `bool Online_IsActive()` | In a session (hosting or joined). |
| `bool Online_IsHosting()` | This machine is the host. |
| `bool Online_IsClient()` | This machine joined someone else's session. |
| `int Online_GetOwnPlayerID()` | This machine's player; `-1` without a session. |
| `int Online_GetHostPlayerID()` | `0` in a session, `-1` without one. |
| `array<int>@ Online_GetPlayerIDs()` | Everyone in the session, host first. Empty without a session. |
| `string Online_GetPlayerName(int player_id)` | The name the player chose; empty for no such player. |
| `int Online_GetPlayerCharacter(int player_id)` | That player's character on **this** machine; `-1` until it has one. |
| `int Online_GetCharacterPlayer(int character_id)` | The player whose character this is; `-1` for an NPC. |
| `bool Online_IsPlayerCharacter(int character_id)` | It is some player's character (yours too). |
| `string Online_GetVersion()` | Overgrowth Online's version, e.g. `"0.50.0"`. |

### Object ids differ between machines

The host and each guest number objects separately: character `278` on one machine can be `131` on
another. Never send a plain object id in a message. Convert it:

| Function | |
|---|---|
| `int Online_ToSharedID(int object_id)` | Before sending: the id every machine knows the object by. |
| `int Online_FromSharedID(int shared_id)` | After receiving: this machine's id for that object. |

Without a session both return what they are given, so the same code works offline.

## Messages

Your scripts on different machines talk through **channels**: any name you choose, up to 64
characters. Prefix it with your mod's id so mods don't hear each other by accident
(`"mymod:score"`, `"mymod:vote"`). Channels starting with `online:` belong to the engine.

A message is a **string** of up to 16384 bytes (UTF-8 is fine). Put numbers, ids and lists in it
however you like; `TokenIterator`, `atoi` and `atof` parse them back.

| Function | |
|---|---|
| `bool Online_Send(const string &in channel, const string &in text)` | To every **other** player. |
| `bool Online_SendToHost(const string &in channel, const string &in text)` | To the host (on the host: to itself). |
| `bool Online_SendToPlayer(int player_id, const string &in channel, const string &in text)` | To one player (yourself included). |
| `bool Online_Listen(const string &in channel, const string &in function)` | This script's function gets the channel's messages. |
| `void Online_StopListening(const string &in channel)` | No more of the channel's messages for this script. |

The send functions return `false` when the message can't go: no session, an empty, too long or
`online:` channel, or text over 16384 bytes. The reason goes to the log.

### Receiving

```angelscript
void Init(string level_name) {
    Online_Listen("mymod:score", "OnScore");
}

// from_player: who sent it (the host 0, guests 1..). The engine fills it in; it can't be faked
void OnScore(int from_player, const string &in text) {
    Log(info, Online_GetPlayerName(from_player) + " says " + text);
}
```

`Online_Listen` takes the function's name (it must be `void Name(int, const string &in)`) or a full
declaration such as `"void OnScore(int from, const string &in text)"`. It returns `false` if this
script has no such function. Several scripts can listen on the same channel: each gets every message.
Listening works offline too, so `Init` is a good place for it.

### Delivery

- **Reliable and in order** from each sender. Messages from different senders can interleave.
- **The next frame**: a message is sent with the next frame's update and handed to the listeners in
  a frame's late update, never in the middle of another script's call.
- **Not to the sender.** `Online_Send` reaches every *other* player. If your own machine should react
  as well, call your handler yourself, or send to yourself with `Online_SendToPlayer(Online_GetOwnPlayerID(), ...)`.
- **Only to players present now.** Someone who joins later doesn't get earlier messages. Answer the
  `online:joined` event (below) with what a newcomer needs to know.
- Guests' messages go through the host, which stamps the sender. The host refuses a guest's
  messages beyond 240 a second.

### Events

The engine sends these on its own channels. Listen like any other channel:

| Channel | `from_player` | `text` |
|---|---|---|
| `online:joined` | the player who joined | their name |
| `online:left` | the player who left | their name |

When a session starts, every machine hears `online:joined` for everyone already in it, itself
included. When the session ends, it hears `online:left` for everyone. A script that starts listening
later (a level loaded mid-session) should read `Online_GetPlayerIDs()` for who is there.

## Patterns

**The host decides.** Guests can't be trusted to change the shared state on their own, and they
shouldn't have to agree among themselves. Guests ask the host; the host checks the request, changes
the state and tells everyone.

```angelscript
// A shared score that only the host changes. Every machine runs this script.
array<int> scores;  // by player id

void Init(string level_name) {
    Online_Listen("mymod:point", "OnPoint");   // host: a guest asks for a point
    Online_Listen("mymod:scores", "OnScores"); // everyone: the host's table
    Online_Listen("online:joined", "OnJoined");
}

// Called by your game logic on any machine
void ScorePoint(int player_id) {
    if(!Online_IsActive()) {
        AddPoint(player_id);  // (offline: just count it)
    } else if(Online_IsHosting()) {
        AddPoint(player_id);
        Online_Send("mymod:scores", ScoresText());
    } else {
        Online_SendToHost("mymod:point", "" + player_id);
    }
}

void OnPoint(int from_player, const string &in text) {
    if(!Online_IsHosting()) {
        return;
    }
    int player_id = atoi(text);
    if(player_id != from_player) {
        return;  // (a guest may only claim its own points)
    }
    AddPoint(player_id);
    Online_Send("mymod:scores", ScoresText());
}

void OnScores(int from_player, const string &in text) {
    if(from_player != Online_GetHostPlayerID()) {
        return;  // (only the host's word counts)
    }
    // parse text back into scores ...
}

void OnJoined(int player_id, const string &in name) {
    if(Online_IsHosting() && player_id != Online_GetOwnPlayerID()) {
        Online_SendToPlayer(player_id, "mymod:scores", ScoresText());  // (the newcomer's copy)
    }
}

void AddPoint(int player_id) {
    if(player_id >= int(scores.length())) {
        scores.resize(player_id + 1);
    }
    ++scores[player_id];
}

string ScoresText() {
    string text = "";
    for(uint i = 0; i < scores.length(); ++i) {
        text += scores[i] + " ";
    }
    return text;
}
```

**Naming objects.** To tell other machines about a character or an item, send its shared id and
convert it back where it arrives:

```angelscript
// sender
Online_Send("mymod:target", "" + Online_ToSharedID(target_id));

// receiver
void OnTarget(int from_player, const string &in text) {
    int target_id = Online_FromSharedID(atoi(text));
    if(MovementObjectExists(target_id)) {
        MovementObject@ target = ReadCharacterID(target_id);
        // ...
    }
}
```

**Who runs what.** Each player's machine simulates that player's character. The host simulates
the NPCs and the world. A script on a character runs on every machine, but only the machine that
simulates the character should make decisions for it. Compare `Online_GetCharacterPlayer(this_mo.GetID())`
with `Online_GetOwnPlayerID()`, or check `Online_IsHosting()` for NPCs (`-1`).

## Versions

`Online_ApiVersion()` goes up when functions are added. Existing functions keep their meaning. If
your mod needs something newer than version 1, check the number and tell the player to update
Overgrowth Online when it's too old.

Missing something? Ask on the Overgrowth Online Discord or open an issue on the GitHub repository.
