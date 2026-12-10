#!/usr/bin/env python3
"""Validation checks for Firebase bounds and qwerty's narrow event-operator role."""
import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "test"))
import fake_firebase

ROOT = Path(__file__).resolve().parents[1]
RULES = ROOT / "firebase.rules.json"
OWNER = "dimasi4ek229@cb4.game"
QWERTY = "qwertyuiopaj1234@cb4.game"
SANCH = "sanch@cb4.game"


def fail(message: str) -> int:
    print(message, file=sys.stderr)
    return 1


def main() -> int:
    raw = RULES.read_text(encoding="utf-8")
    rules = json.loads(raw)["rules"]
    if SANCH in raw:
        return fail("Sanch must not occur in Firebase admin rules")

    # Global flags remain public to read, but only the owner can change them.
    for node in ("AzumBuff", "FlashSale", "Christmas"):
        value = rules.get(node, {})
        if value.get(".read") is not True or OWNER not in value.get(".write", ""):
            return fail(f"{node} must be public-read and owner-write")
        if "newData.val() == 0" not in value.get(".validate", ""):
            return fail(f"{node} must validate a 0/1 value")

    tier = rules.get("Tier", {})
    if tier.get(".read") is not True or OWNER not in tier.get(".write", ""):
        return fail("Tier must be public-read and owner-write")
    tier_validate = tier.get(".validate", "")
    if any(f"newData.val() == {value}" not in tier_validate for value in (1, 2, 3)):
        return fail("Tier must accept only event categories 1, 2 and 3")

    event = rules["event"]
    event_write = event.get(".write", "")
    event_mode_rule = event.get("mode", {}).get(".validate", "")
    event_at_rule = event.get("at", {}).get(".validate", "")
    if "<= 7" not in event_mode_rule or "!= 5" not in event_mode_rule or \
       "1500000000000" not in event_at_rule or \
       "newData.child('at').val() > data.child('at').val()" not in event.get(".validate", "") or \
       event_write.count(OWNER) != 1:
        return fail("the owner must retain ordered access to available events, with retired event 5 rejected")
    if QWERTY not in event_write:
        return fail("qwerty must be able to launch every validated event")
    for node in ("banner", "reports"):
        if OWNER not in json.dumps(rules[node]):
            return fail(f"{node} lost its owner maintenance access")
    banner = rules["banner"]
    if "['ts','at','until','text','color']" not in banner.get(".validate", "") or \
       "newData.child('ts').val() > data.child('ts').val()" not in banner.get(".validate", "") or \
       "until" not in banner or "at" not in banner:
        return fail("online banners need one shared scheduled display window")
    if OWNER not in rules["bans"]["$nick"][".write"]:
        return fail("the owner must retain ban cleanup access")

    profile = rules["users"]["$nick"]
    owner_write = profile[".write"]
    if OWNER not in owner_write or "newData.exists()" not in owner_write:
        return fail("owner profile writes must still require an existing profile")
    gifts = profile["gifts"]
    for key in ("poop", "cake", "bear", "rocket", "emerald"):
        if key not in gifts or ".write" not in gifts[key] or ".validate" not in gifts[key]:
            return fail(f"gift rule is missing or incomplete: {key}")
    if "pumpkin_cube" in gifts or "emerald_hue" in gifts or gifts["$other"].get(".validate") is not False:
        return fail("unknown and retired gift fields must be rejected")
    for key in ("candies", "santa", "bp", "bpx"):
        rule = profile.get(key, {}).get(".validate", "")
        if "newData.val() == data.val()" not in rule or "newData.val() == 0" not in rule:
            return fail(f"{key} no longer protects new rewards from ordinary accounts")
    for key, maximum in (("wheel_spins", "999"), ("wheel_wins", "5")):
        if f"<= {maximum}" not in profile.get(key, {}).get(".validate", ""):
            return fail(f"{key} validation is missing or too narrow")
    for key in ("rank0", "rank1", "rank2", "rank3", "rank4", "rank6", "rank7"):
        rule = profile.get(key, {}).get(".validate", "")
        if "newData.val() >= 0" not in rule or "newData.val() <= 600" not in rule or \
           "newData.val() >= data.val()" not in rule:
            return fail(f"{key} must preserve monotonic hidden Rank XP from 0 through 600")
    if "rank5" in profile:
        return fail("retired class id 5 must not have Rank progression")
    playtime_rule = profile.get("playtime", {}).get(".validate", "")
    if "newData.val() <= 1000000000" not in playtime_rule or "newData.val() >= data.val()" not in playtime_rule:
        return fail("playtime must be bounded and monotonic")
    if "<= 12" not in profile.get("bp", {}).get(".validate", ""):
        return fail("the complete 12-tier Battle Pass cannot be saved")
    if "<= 2047" not in profile.get("azum_skin", {}).get(".validate", ""):
        return fail("Battle Pass skin entitlement and selection flags cannot be saved")
    private_settings = rules.get("user_settings", {}).get("$nick", {})
    own_account = private_settings.get(".read", "")
    if "== $nick.toLowerCase()" not in own_account or \
       "== $nick.toLowerCase()" not in private_settings.get(".write", ""):
        return fail("extra-password hashes must be readable and writable only by their account")
    if "<= 2147483647" not in private_settings.get("pin2", {}).get(".validate", "") or \
       private_settings.get("$other", {}).get(".validate") is not False:
        return fail("private extra-password data needs a bounded hash and no extra fields")
    if "pin2" in profile:
        return fail("extra-password hashes must never be stored in the public user profile")
    if not fake_firebase.can_read(["user_settings", "tester"], "tester@cb4.game") or \
       fake_firebase.can_read(["user_settings", "tester"], "other@cb4.game") or \
       not fake_firebase.can_write(["user_settings", "tester"], "tester@cb4.game") or \
       fake_firebase.can_write(["user_settings", "tester"], "other@cb4.game"):
        return fail("private extra-password settings must remain owner-only")

    room = rules["rooms"]["$room"]
    meta = room["meta"]
    if "mode" in meta or "versus" in raw.lower():
        return fail("unused Versus room metadata must be removed")
    if "newData.hasChildren(['owner','ph','w'])" not in meta.get(".validate", ""):
        return fail("room metadata must retain the owner, password hash, and write guard")

    slots = room["players"]["$slot"]
    slot_write = slots.get(".write", "")
    slot_validate = slots.get(".validate", "")
    if "$slot.matches(/^[0-3]$/)" not in slot_write or "$slot.matches(/^[0-3]$/)" not in slot_validate:
        return fail("standard rooms must permit all four validated player slots")
    if "<= 3" not in slots.get("skin", {}).get(".validate", ""):
        return fail("online rooms cannot synchronize Meme Azum skin 3 and Arctic Astra skin 2")
    for key in ("xbx", "xby", "xbdx", "xbdy", "xball"):
        if key not in slots:
            return fail(f"slot rule is missing Christmas field: {key}")

    # The fake RTDB intentionally mirrors the authorization shape, so a direct
    # request cannot regain powers that the game UI no longer exposes.
    fake = fake_firebase
    player = "Player2"
    existing = fake.DB["users"].get(player)
    fake.DB["users"][player] = {"cups": 100, "w": fake.SECRET, "gifts": {"poop": 1}}
    try:
        if not fake.can_write(["event"], QWERTY) or fake.can_write(["event"], SANCH):
            return fail("only qwerty must retain the narrow event path")
        if fake.can_write(["bans", "Spammer"], QWERTY) or fake.can_write(["users", player, "cups"], QWERTY):
            return fail("qwerty retains database administration outside events")
        if not fake.can_write(["users", "qwertyuiopaj1234", "cups"], QWERTY):
            return fail("qwerty lost normal own-profile access")
        if not fake.can_write(["event"], OWNER) or not fake.can_write(["bans", "Spammer"], OWNER):
            return fail("owner lost database administration access")
        if not fake.can_write(["users", player, "gifts", "poop"], OWNER):
            return fail("owner cannot maintain player gifts")
        if fake.can_write(["bans", "dimasi4ek229"], OWNER):
            return fail("owner must remain protected from self-ban")
        if not fake.can_write(["bans", "qwertyuiopaj1234"], OWNER):
            return fail("qwerty is still incorrectly protected as an admin")
        kept = {"cups": 99, "w": fake.SECRET, "gifts": {"poop": 2}}
        lost = {"cups": 99, "w": "x", "gifts": {"poop": 2}}
        if not fake.owner_profile_write_ok(["users", player], "player2@cb4.game", "PUT", json.dumps(kept).encode()):
            return fail("fake Firebase rejected a valid ordinary profile save")
        if fake.owner_profile_write_ok(["users", player], "player2@cb4.game", "PUT", json.dumps(lost).encode()):
            return fail("fake Firebase allowed a profile save that drops the write secret")
    finally:
        if existing is None:
            del fake.DB["users"][player]
        else:
            fake.DB["users"][player] = existing

    print("db rules: qwerty operates events only; owner retains all other server powers; profile and wheel bounds OK")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
