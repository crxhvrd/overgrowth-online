"""Phase 5: the level-script channel the Overhaul mod uses online.

    level_channel: "mp_role" reaches both machines; an "ohl" message from the
    host reaches the client with ids translated; an "ohr" request from the
    client reaches the host tagged with the sender; an object a host script
    creates appears on the client.
"""

import time

from .scenarios import script_errors, session


def _messages(inst, prefix):
    return inst.bridge.call("level_messages", prefix=prefix)["messages"]


def _common_of(inst, local_id):
    return next((c["common_id"] for c in inst.bridge.state() if c["id"] == local_id), None)


def level_channel(ctx, profile="typical"):
    m, fails = {}, []
    host, (c1,) = session(ctx, 1, profile=profile)
    time.sleep(1.0)
    for inst in (host, c1):
        _messages(inst, "")  # start clean

    # Roles
    time.sleep(3.0)
    roles = {"host": _messages(host, "mp_role"), "client": _messages(c1, "mp_role")}
    m["roles"] = {k: (v[-1] if v else None) for k, v in roles.items()}
    if not roles["host"] or "mp_role host" not in roles["host"][-1]:
        fails.append("the host's level scripts never learned their role")
    if not roles["client"] or "mp_role client" not in roles["client"][-1]:
        fails.append("the client's level scripts never learned their role")
    my_local = c1.bridge.me()["id"]
    if roles["client"] and f"#{my_local} " not in roles["client"][-1]:
        fails.append(f"the client's role names the wrong character: {roles['client'][-1]} (ours {my_local})")

    # Host -> clients, ids translated
    hid = host.bridge.me()["id"]
    cid_on_host = next(c["id"] for c in host.bridge.state() if c["common_id"] == _common_of(c1, my_local))
    host.bridge.call("exec", target="level", code=f'level.SendMessage("ohl test #{cid_on_host} 42");')
    time.sleep(1.5)
    got = _messages(c1, "ohl test")
    m["ohl_on_client"] = got
    if got != [f"ohl test #{my_local} 42"]:
        fails.append(f"ohl: expected 'ohl test #{my_local} 42' on the client, got {got}")

    # Client -> host, tagged with the sender, ids translated
    hid_on_client = next(c["id"] for c in c1.bridge.state() if c["common_id"] == hid)
    c1.bridge.call("exec", target="level", code=f'level.SendMessage("ohr ping #{hid_on_client}");')
    time.sleep(1.5)
    got = _messages(host, "ohr")
    m["ohr_on_host"] = got
    if len(got) != 1 or not got[0].startswith("ohr ") or not got[0].endswith(f" ping #{hid}"):
        fails.append(f"ohr: expected 'ohr <player> ping #{hid}' on the host, got {got}")
    if _messages(c1, "ohr"):
        fails.append("ohr: the client's own level scripts got its request too")

    # A host script creates an item: the client gets it
    before = {it["common_id"] for it in c1.bridge.call("state").get("items", [])}
    host.bridge.call("exec", target="level",
                     code='int id = CreateObject("Data/Items/flint_knife.xml", true); '
                          f'ReadObjectFromID(id).SetTranslation(ReadCharacterID({hid}).position + vec3(1.0f, 1.0f, 0.0f));')
    time.sleep(2.0)
    after = {it["common_id"] for it in c1.bridge.call("state").get("items", [])}
    m["items_created_on_client"] = len(after - before)
    if len(after - before) != 1:
        fails.append(f"CreateObject on the host: {len(after - before)} new items on the client (expected 1)")

    errs = script_errors(host) + script_errors(c1)
    if errs:
        fails.append(f"script errors: {errs[:3]}")
    return {"passed": not fails, "metrics": m, "notes": fails}


OVERHAUL = ""  # (part of the game since 0.41.59: nothing to load; the Insane AI is the insane_ai key)
