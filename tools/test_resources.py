#!/usr/bin/env python3
"""Checks the game assets and the network storage schema."""

from __future__ import annotations

import json
import re
import sys
import wave
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def header_secret(prefix: str) -> str:
    """Rebuilds a secret from the pieces in engine/network.h (every byte xored)."""
    text = (ROOT / "src" / "engine" / "network.h").read_text(encoding="utf-8")
    mask = int(re.search(r"#define\s+NET_SECRET_XOR\s+0x([0-9a-fA-F]+)", text).group(1), 16)
    parts = []
    index = 0
    while True:
        chunk = re.search(r'#define\s+%s_%d\s+"((?:\\[0-7]{3})*)"' % (prefix, index), text)
        if not chunk:
            break
        parts.append("".join(chr(int(octet, 8) ^ mask) for octet in re.findall(r"\\([0-7]{3})", chunk.group(1))))
        index += 1
    assert index >= 2, f"network.h has no secret chunks for {prefix}"
    return "".join(parts)


def body_keys(name: str) -> set[str]:
    text = (ROOT / "src" / "engine" / "network" / name).read_text(encoding="utf-8")
    return set(re.findall(r'\\"([a-z0-9_]+)\\":', text))


def declared(node: dict) -> set[str]:
    return {key for key in node if not key.startswith((".", "$"))}


def check_firebase_rules() -> None:
    rules = json.loads((ROOT / "firebase.rules.json").read_text(encoding="utf-8"))["rules"]
    slot = declared(rules["rooms"]["$room"]["players"]["$slot"])
    user = declared(rules["users"]["$nick"])
    banner = declared(rules["banner"])
    event = declared(rules["event"])
    message = declared(rules["rooms"]["$room"]["chat"]["$msg"])

    room = body_keys("room_sync.inc") | body_keys("room_chat.inc") | body_keys("room_threads.inc")
    missing = room - slot
    assert not missing, f"Rules for a game slot lack fields: {sorted(missing)}"
    assert {"gbx", "gby", "gbdx", "gbdy", "grab"} <= room

    auth_only = {"email", "password", "grant_type", "refresh_token"}
    profile = (
        body_keys("state_storage.inc")
        | body_keys("cloud_patch.inc")
        | (body_keys("settings_storage.inc") - {"pin2"})
        | body_keys("promo.inc")
        | (body_keys("auth_session.inc") - auth_only)
    )
    # Ruby uses optional profile fields accepted by the existing authenticated
    # wildcard; no Firebase rules deployment is needed for the private class.
    optional_ruby = {"ruby_level", "ruby_levels", "void_owned", "void_selected"}
    wildcard = rules["users"]["$nick"]["$other"][".validate"]
    assert "auth != null" in wildcard and wildcard != "false"
    missing = profile - user - optional_ruby
    assert not missing, f"Profile rules lack fields: {sorted(missing)}"
    private_settings = declared(rules["user_settings"]["$nick"])
    assert "pin2" in private_settings and "pin2" not in user, \
        "The secondary-password hash must stay in its owner-only settings node"
    assert {"astra", "astra_level", "astra_levels"} <= profile
    assert {"codecracker", "codecracker_level", "codecracker_levels"} <= profile
    assert {"izum", "izum_level", "izum_levels"} <= profile
    assert "<= 7" in rules["users"]["$nick"]["cls"][".validate"]
    assert "<= 7" in rules["rooms"]["$room"]["players"]["$slot"]["cls"][".validate"]

    missing = body_keys("player_api.inc") - message
    assert not missing, f"Chat rules lack fields: {sorted(missing)}"
    missing = body_keys("room_control.inc") - banner - event
    assert not missing, f"Global event/banner rules lack fields: {sorted(missing)}"

    ban_write = rules["bans"]["$nick"][".write"]
    assert "newData.exists()" in ban_write
    # The owner is the sole moderator and may not ban themself.
    assert "$nick.toLowerCase() != 'dimasi4ek229'" in ban_write
    assert "qwertyuiopaj1234@cb4.game" not in ban_write


def check_write_secret() -> None:
    """Writes are gated by the secret: the client sends it, the rules require it."""
    write_secret = header_secret("NET_WRITE_SECRET")
    pass_secret = header_secret("NET_PASS_SECRET")
    for name, secret in (("write", write_secret), ("password", pass_secret)):
        assert len(secret) == 32, f"Secret {name} is too short: {len(secret)} characters"
        assert secret.isascii() and secret.isalnum(), f"Secret {name} must be letters and digits"
    assert write_secret != pass_secret, "The write secret and the password tail must differ"

    rules_text = (ROOT / "firebase.rules.json").read_text(encoding="utf-8")
    assert pass_secret not in rules_text, "The password tail leaks into the database rules"
    assert "|cb4v1" not in rules_text, "The old guessable password tail is in the rules"
    rules = json.loads(rules_text)["rules"]
    nick = rules["users"]["$nick"]
    slot = rules["rooms"]["$room"]["players"]["$slot"]
    message = rules["rooms"]["$room"]["chat"]["$msg"]
    wants = "newData.child('w').val() == '%s'" % write_secret
    for node, rule in ((nick, nick[".write"]), (nick, nick[".validate"]),
                       (slot, slot[".write"]), (slot, slot[".validate"]),
                       (message, message[".write"]), (message, message[".validate"])):
        assert wants in rule, f"Rule without the write-secret check: {rule[:60]}..."
        assert "w" in node, "The rules have no w field"
    for node in (nick, slot, message):
        assert "newData.val() == '%s'" % write_secret in node["w"][".validate"]

    net = ROOT / "src" / "engine" / "network"
    assert "write_secret.inc" in (ROOT / "src" / "engine" / "network.c").read_text(encoding="utf-8")
    for name, expected in (("cloud_patch.inc", 1), ("room_sync.inc", 2),
                           ("auth_session.inc", 1), ("leaderboard.inc", 1)):
        text = (net / name).read_text(encoding="utf-8")
        assert text.count("net_seal_body(") == expected, f"{name}: the write body is not sealed with the secret"
    assert "#define FB_PASS_SUFFIX" not in (net / "http_json.inc").read_text(encoding="utf-8"), \
        "The old guessable password tail is back"
    for name in ("auth_session.inc", "presence.inc"):
        assert "net_pass_suffix()" in (net / name).read_text(encoding="utf-8"), \
            f"{name}: the password is built without the secret tail"


def check_assets() -> None:
    names: set[str] = set()
    game = ROOT / "src" / "game"
    for directory in (game / "core", game / "ui", game / "combat", game / "fx", game / "state"):
        for source in directory.rglob("*.inc"):
            names |= set(re.findall(r'"([A-Za-z0-9_./-]+\.png)"', source.read_text(encoding="utf-8")))
    assert names, "No texture references found in the sources"
    # Android's asset packager rejects the old non-ASCII import names.  Texture
    # packs use these names as their public API too, so keep them lowercase,
    # ASCII, and free of spaces.
    texture_names = [path.relative_to(ROOT / "assets" / "textures").as_posix()
                     for path in (ROOT / "assets" / "textures").rglob("*") if path.is_file()]
    bad_texture_names = [name for name in texture_names
                         if not name.isascii() or name != name.lower() or " " in name]
    assert not bad_texture_names, f"Invalid texture filenames: {bad_texture_names}"
    # The uploaded Azum portrait is used unchanged for the normal class card.
    azum_card = ROOT / "assets/textures/azum_card.png"
    azum_source = ROOT / "artwork/source/azum/azum_card_original.png"
    assert azum_card.read_bytes() == azum_source.read_bytes(), "Azum portrait must match the uploaded render"
    header = azum_card.read_bytes()[:24]
    assert header[:8] == b"\x89PNG\r\n\x1a\n" and \
        (int.from_bytes(header[16:20], "big"), int.from_bytes(header[20:24], "big")) == (512, 512)
    assert not list(ROOT.glob("Без названия758_*.png")), "Archive the uploaded Azum render outside the repository root"
    rules = (ROOT / "src/game/combat/battle_rules.inc").read_text(encoding="utf-8")
    textures = (ROOT / "src/game/core/textures.inc").read_text(encoding="utf-8")
    assert 'cls == CLASS_AZUM && skin == SKIN_NORMAL' in rules and 'return AZUM_CARD_TEX;' in rules
    assert 'png_load(AZUM_CARD_TEX);' in textures
    loutka_names = ("codecracker_loutka.png", "codecracker_loutka_punch.png")
    for name in loutka_names:
        path = ROOT / "assets" / "textures" / name
        header = path.read_bytes()[:24]
        assert header[:8] == b"\x89PNG\r\n\x1a\n", f"{name} must be PNG"
        assert (int.from_bytes(header[16:20], "big"), int.from_bytes(header[20:24], "big")) == (50, 50), \
            f"{name} must be a 50x50 fighter sprite"
    assert not list(ROOT.glob("Без названия889_*.png")), \
        "The uploaded Loutka art must be moved out of the repository root"
    meme_source = ROOT / "artwork" / "source" / "azum_meme"
    for original in ("azum_meme_idle_original.png", "azum_meme_punch_original.png",
                     "azum_meme_avatar_original.jpg"):
        assert (meme_source / original).is_file(), f"Missing archived Meme Azum source: {original}"
    for meme_sprite in ("azum_meme.png", "azum_meme_punch.png"):
        path = ROOT / "assets" / "textures" / meme_sprite
        header = path.read_bytes()[:24]
        assert header[:8] == b"\x89PNG\r\n\x1a\n", f"{meme_sprite} must be PNG"
        assert (int.from_bytes(header[16:20], "big"), int.from_bytes(header[20:24], "big")) == (50, 50), \
            f"{meme_sprite} must be a 50x50 sprite"
    import hashlib
    expected_meme_sprites = {
        "azum_meme.png": "6ab10a8a70329c2e9a21826b5eeb6962113990c096b6cea4cdc73e2a3d9ad310",
        "azum_meme_punch.png": "20d6c5a95f617384c3208ba086572676ea5e482e3b52ad12a1513ed5a4b8dd2d",
    }
    for name, digest in expected_meme_sprites.items():
        assert hashlib.sha256((ROOT / "assets" / "textures" / name).read_bytes()).hexdigest() == digest, \
            f"{name} must use the uploaded Azum skin sprite"
    avatar = ROOT / "assets" / "textures" / "azum_meme_avatar.png"
    assert hashlib.sha256(avatar.read_bytes()).hexdigest() == "c3d52699c4a871d85b2802f3c399bf66675ce19d64e5674f8ccf312917dc3aae", \
        "Meme Azum must keep its original portrait"
    avatar_header = avatar.read_bytes()[:24]
    assert avatar_header[:8] == b"\x89PNG\r\n\x1a\n", "Meme Azum avatar must be PNG"
    assert (int.from_bytes(avatar_header[16:20], "big"), int.from_bytes(avatar_header[20:24], "big")) == (500, 500), \
        "Meme Azum avatar must be a flat 500x500 image"
    skin_nick = 'AZUM_MEME_PRIMARY_NICK = "Dimasi4ek229";'
    assert skin_nick in (game / "state" / "create" / "core" / "config_part2.inc").read_text(encoding="utf-8"), \
        "Meme Azum skin must be tied to the requested nickname"
    look_source = (game / "combat" / "battle_fighter_look.inc").read_text(encoding="utf-8")
    look_rules = (game / "combat" / "battle_rules.inc").read_text(encoding="utf-8")
    assert "skin == SKIN_MEME && meme_skin_nick(nick) == 1" in look_source and "LOOK_MEME" in look_rules, \
        "Only the selected Meme skin on a permitted account should use its dedicated sprite pair"
    network_skin = (ROOT / "src" / "engine" / "network" / "state_storage.inc").read_text(encoding="utf-8")
    assert "#define SKIN_MAX 3" in network_skin, "The selected Meme appearance must be sent to online fighters"
    skins_source = (game / "ui" / "progress_classes.inc").read_text(encoding="utf-8")
    assert "meme_skin_user() == 1 ? 3 : 2" in skins_source and "Personal joke skin" in skins_source, \
        "The Azum joke skin must be limited to the permitted accounts"
    assert "skin == SKIN_MEME" in skins_source and "meme_skin_selected = 1" in skins_source, \
        "The joke-skin card must be selectable"
    assert '"Meme"' in skins_source, "The personal skin must be named Meme"
    assert "return AZUM_MEME_AVATAR_TEX;" in look_rules, \
        "The Meme Azum portrait must appear in the Azum joke-skin card"
    assert "LOOK_CODECRACKER_LOUTKA" in look_source and \
        "pair.idle = CODECRACKER_LOUTKA_TEX" in look_rules and \
        "pair.punch = CODECRACKER_LOUTKA_PUNCH_TEX" in look_rules, \
        "The selected Loutka skin must use both uploaded CodeCracker sprites"
    layout = (game / "ui" / "layout.inc").read_text(encoding="utf-8")
    assert "skins_card_w_fit" in layout, "All four Azum skins must fit the available screen width"
    assert "skin == SKIN_MEME ? 0.9 : 1.0" in layout, "The Meme skin card must be about 10% smaller"
    sound_actions = (game / "fx" / "ability_sounds.inc").read_text(encoding="utf-8")
    dash_sound = sound_actions.split("static void dash_snd", 1)[1].split("static void standard_dash_ability_snd", 1)[0]
    assert "player_is_meme_azum()" not in dash_sound and \
        "ability_snd(player_is_zombie_azum() == 1 ? ZOMBIE_DASH_SOUND : DASH_SOUND);" in dash_sound, \
        "Quick/class dashes must not trigger the Meme shout"
    standard_dash_sound = sound_actions.split("static void standard_dash_ability_snd", 1)[1]
    actions = (game / "combat" / "battle_actions_fx.inc").read_text(encoding="utf-8")
    standard_dash = actions.split("static void start_dash_now", 1)[1].split("static void fire_quick_dash", 1)[0]
    assert "player_is_meme_azum() == 1" in standard_dash_sound and \
        "ability_snd(AZUM_MEME_DASH_SOUND);" in standard_dash_sound and "standard_dash_ability_snd();" in standard_dash, \
        "Only the standard dash ability should play the Meme shout"
    death_source = (game / "combat" / "battle_death.inc").read_text(encoding="utf-8")
    assert "death_struck < 2 ? DEATH_PHASE_RECOVER : DEATH_PHASE_COLLAPSE" in death_source, \
        "The finisher animation must punch twice before the victim collapses"
    assert "death_phase = DEATH_PHASE_DONE;" in death_source and "return 0;" in death_source, \
        "The victim must stay hidden after the result is triggered"
    assert "DEATH_COLLAPSE_TIME 0.52" in death_source and "DEATH_VICTIM_FADE_TIME 0.09" in death_source, \
        "The full collapse beat should remain while the body disappears quickly"
    assert "DEATH_PHASE_ZOMBIE_FADE_OUT" in death_source and "death_zombie_teleport_behind" in death_source, \
        "Zombie Azum's finisher should blink behind the victim between two strikes"
    assert "DEATH_APPROACH_TURN_TIME 0.22" in death_source and \
        "DEATH_APPROACH_FACE_TIME 0.16" in death_source and \
        "*x = death_kx;" in death_source and "*ang = path_angle;" in death_source, \
        "The killer should turn in place, walk along a path, then face the victim"
    render_source = (ROOT / "src" / "game" / "combat" / "battle_render.inc").read_text(encoding="utf-8")
    hitbox_source = (ROOT / "src" / "game" / "combat" / "battle_hitboxes.inc").read_text(encoding="utf-8")
    assert "if (show_hitboxes == 0 || death_active() == 1)" in render_source and \
        "if (show_hitboxes == 0 || death_active() == 1)" in hitbox_source, \
        "Combat hitboxes should disappear while the death sequence plays"
    assert "ui_alpha_color(col, alpha)" in render_source and "shade(col, 0.48)" not in render_source, \
        "Ability pad colors should stay stable while disabled or cooling down"
    assert "death_draw_impact" not in death_source and "ring(death_" not in death_source, \
        "The kill sequence should keep its animation but not draw impact effects"
    assert "if (faded_a < 1)" in death_source and "return 0;" in death_source, \
        "A fully transparent victim must not leave an opaque color-tint overlay"
    hitbox_source = (game / "combat" / "battle_hitbox_fades.inc").read_text(encoding="utf-8")
    assert "return active > 0 ? 1 : 0;" in hitbox_source and "hb_env(fade_down_a(a, tout))" in hitbox_source, \
        "Hitbox visibility should normalize active state and clamp completed fades"
    ai_source = (game / "combat" / "battle_ai.inc").read_text(encoding="utf-8")
    assert "ENEMY_ATTACK_WINDUP_MIN 0.18" in ai_source and "ENEMY_ATTACK_WINDUP_MAX 0.45" in ai_source and \
        "enemy->state = 5; /* visible turning windup before the punch */" in ai_source and \
        "enemy->angle = ta;" not in ai_source, \
        "The enemy should turn visibly before its attack instead of snapping instantly"
    dash_ai_source = (game / "combat" / "battle_enemy_dash.inc").read_text(encoding="utf-8")
    move_ai_source = (game / "combat" / "battle_movement.inc").read_text(encoding="utf-8")
    ball_source = (game / "combat" / "battle_ball.inc").read_text(encoding="utf-8")
    assert "enemy_tactics_tick(d, reach);" in ai_source and \
        "enemy_observed_punch_threat" in ai_source and \
        "enemy_attack_lane_target(enemy->angle) < 0" in ai_source and \
        "enemy->dodge_x * quick_dash_speed" in ai_source, \
        "Solo AI should remember player pressure, react fairly, abort stale swings and commit to a dodge route"
    assert "enemy_evade_score" in dash_ai_source and "double cx[5]" in dash_ai_source and \
        "enemy->plan == ENEMY_PLAN_PRESSURE" in dash_ai_source and \
        "rand() % 100 < (player_class == CLASS_ORDINARY ? 3 : 8)" not in dash_ai_source, \
        "Dodging and gap-closing should use scored tactical decisions instead of per-frame luck"
    assert "enemy_flank_score" in move_ai_source and "ice_segment_hits" in move_ai_source and \
        "player->pvx * lead" not in move_ai_source and \
        "player->x + enemy->pvx * lead" in move_ai_source, \
        "Pursuit should use stable observed velocity and obstacle-aware flanking"
    assert "double lead = clamp(d / BALL_SPEED, 0, 0.35);" in ball_source and \
        "player->y + enemy->pvy * lead" in ball_source, \
        "The enemy ebuC projectile should lead observed player movement"
    render_source = (game / "combat" / "battle_render.inc").read_text(encoding="utf-8")
    ui_fx_source = (game / "cpp" / "ui_fx.cpp").read_text(encoding="utf-8")
    assert "kTopShade = 1.16f" in ui_fx_source and "kBottomShade = 0.84f" in ui_fx_source, \
        "Button gradients should remain visible while staying softer than the old glossy split"
    ui_source = (game / "core" / "ui.inc").read_text(encoding="utf-8")
    assert "ui_purple = RGB(82,110,186);" in ui_source and "ui_purple = RGB(75,42,150);" in ui_source, \
        "New Year buttons should lean violet and ordinary buttons should avoid the old pink cast"
    assert render_source.index("draw_codecracker_fx_local();") < render_source.index("draw_player_body_layer();") and \
        render_source.index("draw_codecracker_fx_enemy();") < render_source.index("draw_enemy_body();"), \
        "Codecracker particles should be rendered behind both fighters"
    battle_pass = (game / "ui" / "battle_pass.inc").read_text(encoding="utf-8")
    assert '"Арктическая Астра" : "Arctic Astra"' in battle_pass, \
        "Tier 8 should show the grammatically localized Arctic Astra reward name"
    assert '"Гирлянда" : "Garland"' in battle_pass and \
        "if (t == 5) return language == 1 ? \"Гирлянда\" : \"Garland\";" in battle_pass and \
        'return language == 1 ? "Арктический Дед Мороз" : "Arctic Santa";' in battle_pass and \
        "if (t == 12) {" in battle_pass and "santa_skin = SKIN_SPECIAL;" in battle_pass and \
        "cups = cups + 300;" not in battle_pass, \
        "Tier 5 should grant Garland and the final tier should grant Arctic Santa instead of cups"
    assert (ROOT / "assets/textures/ordinary_garland.png").is_file() and \
        (ROOT / "assets/textures/ordinary_garland_punch.png").is_file(), \
        "The ordinary Garland skin needs both idle and punch sprites"
    storage = (ROOT / "src" / "engine" / "network" / "state_storage.inc").read_text(encoding="utf-8")
    assert "#define BP_MAX 12" in storage, \
        "All twelve Battle Pass tiers must survive reloads"
    assert "#define SKIN_FLAGS_MAX 4095" in storage and \
        "if (cls == 0) return ((flags >> 9) & 1) ? 2" in storage, \
        "The equipped Garland skin must survive profile save/load"
    assert "((flags >> 10) & 1) ? 3" in storage, \
        "The Meme Azum skin selection must survive profile save/load"
    assert (ROOT / "assets/textures/astra_arctic.png").is_file() and \
        (ROOT / "assets/textures/astra_arctic_punch.png").is_file() and \
        (ROOT / "assets/textures/astra_arctic_card.png").is_file() and \
        not any((ROOT / f"assets/textures/azum_arctic{suffix}.png").exists()
                for suffix in ("", "_punch", "_card")), \
        "The Arctic fighter art should exist only under Astra's identity"
    santa_look = (game / "combat" / "battle_rules.inc").read_text(encoding="utf-8")
    santa_config = (ROOT / "src/game/state/create/core/config_part2.inc").read_text(encoding="utf-8")
    assert (ROOT / "assets/textures/santa_arctic.png").is_file() and \
        (ROOT / "assets/textures/santa_arctic_punch.png").is_file() and \
        not (ROOT / "Без названия866_20261201162527.png").exists() and \
        "pair.idle = SANTA_ARCTIC_TEX" in santa_look and \
        "pair.punch = SANTA_ARCTIC_PUNCH_TEX" in santa_look and \
        'SANTA_ARCTIC_PUNCH_TEX = "santa_arctic_punch.png"' in santa_config, \
        "The named cape punch sprite must replace the raw upload and be wired to Arctic Santa combat"
    ice_tex = ROOT / "assets" / "textures" / "ice.png"
    assert ice_tex.is_file() and not (ROOT / "Без названия875_20261205161916.png").exists(), \
        "The uploaded ice floor texture must be moved to assets/textures/ice.png"
    ice_header = ice_tex.read_bytes()[:24]
    assert ice_header[:8] == b"\x89PNG\r\n\x1a\n" and \
        (int.from_bytes(ice_header[16:20], "big"), int.from_bytes(ice_header[20:24], "big")) == (256, 256), \
        "assets/textures/ice.png must be a 256x256 PNG tile"
    weather_src = (game / "fx" / "weather.inc").read_text(encoding="utf-8")
    assert 'ICE_TEX = "ice.png"' in santa_config and "ICE_TEX" in weather_src and "solo_ice_active()" in weather_src, \
        "Solo winter floor must wire ICE_TEX (ice.png) through weather.inc"
    assert (ROOT / "assets/textures/astra_block_punch.png").is_file() and \
        (ROOT / "assets/textures/astra_xastra_block_punch.png").is_file() and \
        (ROOT / "assets/textures/astra_arctic_block_punch.png").is_file(), \
        "Astra base, Xastra, and Arctic Astra need their parry sprites in the texture folder"
    battle_rules = (game / "combat" / "battle_rules.inc").read_text(encoding="utf-8")
    assert "ASTRA_BLOCK_PUNCH_TEX" in battle_rules and \
        "ASTRA_XASTRA_BLOCK_PUNCH_TEX" in battle_rules and \
        "ASTRA_ARCTIC_BLOCK_PUNCH_TEX" in battle_rules, \
        "The purple-parry animation must choose the correct skin-specific sprite"
    battle_pass = (game / "ui" / "battle_pass.inc").read_text(encoding="utf-8")
    assert 'text_in_box("???"' in battle_pass and "bp_draw_locked_card_fog" not in battle_pass, \
        "Unrevealed and locked Battle Pass rewards should be simple ??? cards, without fog"
    assert "bp_draw_chapter_bar" not in battle_pass and "bp_draw_scrollbar" not in battle_pass and \
        "chapter * 4 * bp_slot_w()" in battle_pass, \
        "Keep chapter divisions while removing both horizontal bars"
    ui_source = (game / "core" / "ui.inc").read_text(encoding="utf-8")
    assert "draw_achievement_button_snow" not in ui_source, \
        "Achievement buttons must not be decorated with snowflakes"
    ui_source = (game / "core" / "ui.inc").read_text(encoding="utf-8")
    assert "draw_nick_verified_badge" in ui_source and "draw_nick_avatar" not in ui_source, \
        "The original verification badge must stay separate from the joke skin photo"
    grounds = (game / "ui" / "menu_boss_levels.inc").read_text(encoding="utf-8")
    assert "RGB(255,255,255)" in grounds and "button_fixed(tr_back()" in grounds, \
        "Grounds needs the white New Year field and a labeled Back button"
    assert "boss_lv_oval_gradient" in grounds, "Grounds level circles need their gradient"
    engine = (game / "core" / "engine.inc").read_text(encoding="utf-8")
    assert "!(game_state == ST_BOSS_LEVELS && winter_theme_on() == 1)" in engine, \
        "The New Year Grounds screen must not be darkened by the vignette"
    winter = (game / "fx" / "christmas.inc").read_text(encoding="utf-8")
    assert "game_state != ST_SOLO && game_state != ST_ONLINE && game_state != ST_BOSS" in winter, \
        "New Year snow must cover every UI screen, but stay out of gameplay"
    sound_source = (game / "fx" / "ability_sounds.inc").read_text(encoding="utf-8")
    assert "AZUM_MEME_DASH_SOUND" in sound_source, "The Meme dash must use the supplied shout sample"
    distinct_sfx = {
        "snowflake.wav", "snowball.wav", "ball.wav", "shield.wav",
        "strike.wav", "back_dash.wav", "reroll.wav", "cancel.wav",
    }
    for sound_name in distinct_sfx:
        sound_path = ROOT / "assets" / "audio" / "sfx" / sound_name
        assert sound_path.is_file() and sound_path.stat().st_size > 1000, f"Missing distinct ability sound: {sound_name}"
    second_super = (game / "combat" / "battle_second_super.inc").read_text(encoding="utf-8")
    second_super_defs = (game / "include" / "prototypes" / "combat" / "battle_second_super.inc").read_text(encoding="utf-8")
    assert "IZUM_BORROW_LIFE" not in second_super and "IZUM_BORROW_LIFE" not in second_super_defs, \
        "Izum must never roll or cast Life"
    astra_source = (game / "combat" / "battle_astra.inc").read_text(encoding="utf-8")
    astra_ability_source = (game / "combat" / "battle_astra_abilities.inc").read_text(encoding="utf-8")
    assert "IZUM_BORROW_COUNT 9" in second_super_defs and "start_grab_now();" in second_super and \
        "STRIKE_SOUND" in astra_source and "astra_lunge_local" in astra_ability_source, \
        "Izum must expose all nine non-Life borrowed abilities with the repaired Strike"
    helpy = ROOT / "assets" / "textures" / "npc_helpy.png"
    assert helpy.is_file(), "Missing the NPC Helpy texture"
    with helpy.open("rb") as sprite:
        header = sprite.read(24)
    assert header[:8] == b"\x89PNG\r\n\x1a\n", "The Helpy texture must be PNG"
    assert (int.from_bytes(header[16:20], "big"), int.from_bytes(header[20:24], "big")) == (512, 512), "The Helpy texture must be 512x512"
    placeholder = ROOT / "assets" / "textures" / "placeholder_card.png"
    with placeholder.open("rb") as card:
        card_header = card.read(26)
    assert card_header[:8] == b"\x89PNG\r\n\x1a\n", "The shared Placeholder card must be PNG"
    assert (int.from_bytes(card_header[16:20], "big"), int.from_bytes(card_header[20:24], "big")) == (512, 512), \
        "The shared Placeholder card must be 512x512"
    # A grayscale PNG is an enforceable guard against bringing back the rejected
    # purple/cyan question-mark card. The word itself is rendered by the asset.
    assert card_header[25] == 0, "The shared Placeholder card must be monochrome grayscale"
    # Class-super pads are text-only.  Keeping old icon files around makes it
    # too easy for the HUD to regress to image glyphs.
    assert not list((ROOT / "assets" / "textures").glob("super_*.png")), \
        "Ability pads must not ship image icons"
    missing = [
        name for name in sorted(names)
        if not ((ROOT / "assets" / name).is_file() if "/" in name
                else (ROOT / "assets" / "textures" / name).is_file())
    ]
    assert not missing, f"Missing textures: {missing}"

    required = (
        ROOT / "assets" / "textures" / "astra_xastra_card.png",
        ROOT / "assets" / "audio" / "tracks" / "lobby.wav",
        ROOT / "assets" / "audio" / "tracks" / "calm.wav",
        ROOT / "assets" / "audio" / "tracks" / "winter_lobby.wav",
        ROOT / "assets" / "audio" / "tracks" / "ambient_lobby.wav",
        ROOT / "assets" / "audio" / "tracks" / "ambient_winter.wav",
        ROOT / "assets" / "audio" / "tracks" / "Eclipse Of Two.wav",
        ROOT / "assets" / "audio" / "sfx" / "punch.wav",
        ROOT / "assets" / "hack" / "h4c4k0r.bin",
        ROOT / "assets" / "hack" / "h4c4k0r.so",
        ROOT / "assets" / "fonts" / "ComicRelief-Regular.ttf",
        ROOT / "assets" / "fonts" / "SorbonneZirkular.ttf",
        ROOT / "assets" / "fonts" / "SorbonneZirkular-LICENSE.txt",
        ROOT / "assets" / "shaders" / "sprite.vert",
        ROOT / "assets" / "shaders" / "solid.frag",
        ROOT / "assets" / "shaders" / "image.frag",
        ROOT / "assets" / "shaders" / "tint.frag",
    )
    for asset in required:
        assert asset.is_file(), f"Missing asset: {asset.relative_to(ROOT)}"

    # The complete runtime set is 17 distinct ability sounds, one UI click,
    # two lobby themes, two ambient beds, disco, and Eclipse Of Two. Keep room
    # for all 24 so lazy-loaded duel music cannot disappear after SFX preload.
    mixer = (ROOT / "src" / "engine" / "audio" / "decode_mixer.inc").read_text(encoding="utf-8")
    sound_slots = re.search(r"#define\s+SND_MAX_SOUNDS\s+(\d+)", mixer)
    assert sound_slots and int(sound_slots.group(1)) >= 24, \
        "The audio mixer has too few slots for all effects and Eclipse Of Two"

    manifest = (ROOT / "platform" / "android" / "AndroidManifest.xml").read_text(encoding="utf-8")
    activity = (ROOT / "platform" / "android" / "java" / "com" / "cb4" / "GameActivity.java").read_text(encoding="utf-8")
    workflow = (ROOT / ".github" / "workflows" / "main.yml").read_text(encoding="utf-8")
    pc_builder = (ROOT / "tools" / "build_pc.py").read_text(encoding="utf-8")
    assert 'android:versionCode="4"' in manifest and 'android:versionName="1.3"' in manifest, \
        "The Android package should advertise version 1.3 (version code 4)"
    assert ":app:bundleRelease" not in workflow and "CubicBattle4.aab" not in workflow, \
        "The Android workflow should publish APK only, without building an App Bundle"
    assert 'zip -qr "$GITHUB_WORKSPACE/CubicBattle4-Windows.zip"' not in workflow and \
        'gh release upload "$TAG" CubicBattle4-Windows.zip' not in workflow and \
        "CubicBattle4.exe.sha256" in workflow, \
        "The Windows workflow should publish only the standalone EXE and its checksum"
    assert '"tools/embed_assets.py"' in pc_builder and 'str(binary)' in pc_builder, \
        "The Windows builder must embed assets directly into CubicBattle4.exe"
    assert 'android:windowLayoutInDisplayCutoutMode="shortEdges"' in manifest, \
        "The Android activity must draw through a front-camera cutout"
    assert "LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES" in activity and "allowDisplayCutout();" in activity, \
        "The activity must restore cutout drawing after focus and resume"

    durations = {
        "calm.wav": 40.3,
        "lobby.wav": 70,
        "winter_lobby.wav": 70,
        "ambient_lobby.wav": 32,
        "ambient_winter.wav": 32,
        "Eclipse Of Two.wav": 55,
    }
    for name, expected in durations.items():
        path = ROOT / "assets" / "audio" / "tracks" / name
        with wave.open(str(path), "rb") as audio:
            assert audio.getnchannels() == 2 and audio.getsampwidth() == 2, f"Wrong music format: {name}"
            duration = audio.getnframes() / audio.getframerate()
            assert abs(duration - expected) < 0.001, f"Wrong duration for {name}: {duration}"

    # The user's supplied master must be the audible ordinary lobby music;
    # importing it may add metadata, but may not change the samples or speed.
    config = (ROOT / "src/game/state/create/core/config.inc").read_text(encoding="utf-8")
    assert 'LOBBY_MUSIC = "calm.wav";' in config
    with wave.open(str(ROOT / "calm.wav"), "rb") as master, \
         wave.open(str(ROOT / "assets/audio/tracks/calm.wav"), "rb") as shipped:
        assert master.getparams() == shipped.getparams(), "Calm audio format changed"
        assert master.readframes(master.getnframes()) == shipped.readframes(shipped.getnframes()), \
            "Calm PCM samples changed during import"

    # The old "Azum vs Astra" song and its reference mp3 must stay removed.
    assert not (ROOT / "assets" / "audio" / "azum_vs_astra.wav").exists(), "The old song azum_vs_astra.wav is back"
    assert not (ROOT / "assets" / "audio" / "tracks" / "azum_vs_astra.wav").exists(), "The old song is back"
    assert not (ROOT / "And_The_Seraphim_Wept.mp3").exists(), "A third-party mp3 is in the repository again"
    assert not (ROOT / "tools" / "generate_seraphim.py").exists(), "The generator of the old song is back"

    # The requested Azum-Astra theme has its own bundled WAV. The unrelated
    # removed duel track must stay absent, and quiet menu beds remain lower than themes.
    assert not (ROOT / "assets" / "audio" / "tracks" / "duel.wav").exists(), "The old duel theme is back"
    import struct, math

    def rms_of(path: Path) -> float:
        with wave.open(str(path), "rb") as audio:
            frames = audio.readframes(audio.getframerate() * 5)
        samples = struct.unpack("<" + "h" * (len(frames) // 2), frames)
        return math.sqrt(sum(x * x for x in samples) / len(samples))

    lobby_rms = rms_of(ROOT / "assets" / "audio" / "tracks" / "lobby.wav")
    assert lobby_rms >= 4000.0, f"lobby.wav is too quiet (RMS={lobby_rms:.1f})"
    for bed in ("ambient_lobby.wav", "ambient_winter.wav"):
        bed_rms = rms_of(ROOT / "assets" / "audio" / "tracks" / bed)
        assert bed_rms < lobby_rms * 0.8, f"{bed} is not a quiet bed (RMS={bed_rms:.1f})"

    assert not (ROOT / "Sorbonne Zirkular.ttf").exists(), "Sorbonne Zirkular.ttf must live under assets/fonts/"
    notices = (ROOT / "THIRD_PARTY_NOTICES.md").read_text(encoding="utf-8")
    assert "Sorbonne Zirkular" in notices and "SorbonneZirkular-LICENSE.txt" in notices, \
        "THIRD_PARTY_NOTICES.md must document the Sorbonne Zirkular font license"
    assert not (ROOT / "assets" / "audio" / "halloween_lobby.wav").exists(), "The Halloween music is back"


def check_port_layout() -> None:
    assert not list(ROOT.rglob("*.ds")), "Old language sources are left in the C port"
    assert not (ROOT / "game").exists(), "The old game directory must not be used"
    assert not (ROOT / "native").exists(), "The old native directory must not be used"
    required = (
        ROOT / "src" / "game",
        ROOT / "src" / "engine",
        ROOT / "src" / "platform" / "android",
        ROOT / "assets" / "textures",
        ROOT / "assets" / "audio",
        ROOT / "assets" / "fonts",
        ROOT / "assets" / "shaders",
        ROOT / "platform" / "android",
    )
    for directory in required:
        assert directory.is_dir(), f"Missing project directory: {directory.relative_to(ROOT)}"

    old_prefix = "ds" + "_fn_"
    for source in (ROOT / "src" / "game").rglob("*.inc"):
        assert old_prefix not in source.read_text(encoding="utf-8"), source


def check_audio_rights() -> None:
    """Generated WAVs are attributed; the user-supplied shout stays explicitly unverified."""

    sys.path.insert(0, str(ROOT / "tools"))
    import audio_rights

    files = sorted((ROOT / "assets" / "audio").rglob("*.wav"))
    assert files, "No audio files found"
    for path in files:
        info = audio_rights.read_info(path)
        name = path.relative_to(ROOT).as_posix()
        if path.name == "calm.wav":
            assert info.get("IART") == audio_rights.USER_CALM_ARTIST, f"{name}: missing user-provided attribution"
            assert info.get("ICOP") == audio_rights.USER_CALM_COPYRIGHT, f"{name}: rights status must not be overstated"
            assert info.get("ICMT") == audio_rights.USER_CALM_ORIGIN, f"{name}: missing source/permission caveat"
            assert info.get("INAM") == "calm", f"{name}: incorrect track name"
            continue
        if path.name == "azum_meme_dash.wav":
            assert info.get("IART") == audio_rights.USER_MEME_DASH_ARTIST, f"{name}: missing user-provided attribution"
            assert info.get("ICOP") == audio_rights.USER_MEME_DASH_COPYRIGHT, f"{name}: rights status must not be overstated"
            assert info.get("ICMT") == audio_rights.USER_MEME_DASH_ORIGIN, f"{name}: missing source/permission caveat"
            assert info.get("INAM") == "azum_meme_dash", f"{name}: incorrect track name"
            continue
        if path.name == "Eclipse Of Two.wav":
            assert info.get("ICOP") == audio_rights.ECLIPSE_COPYRIGHT, f"{name}: wrong Eclipse copyright notice"
            assert info.get("IART") == audio_rights.ECLIPSE_RIGHTS_HOLDER_LATIN, f"{name}: wrong Eclipse author"
        else:
            assert info.get("ICOP") == audio_rights.COPYRIGHT, f"{name}: no project copyright notice"
            assert info.get("IART") == audio_rights.RIGHTS_HOLDER_LATIN, f"{name}: wrong author"
        assert info.get("INAM"), f"{name}: no track name"
        assert info.get("ISFT", "").startswith("tools/"), f"{name}: no generator recorded"
        assert "third-party" in info.get("ICMT", ""), f"{name}: the notice must state the sound is original"

    # A leaked recording would be the one thing the notice cannot cover.
    for pattern in ("*.mp3", "*.m4a", "*.ogg", "*.flac", "*.aac"):
        stray = sorted((ROOT / "assets").rglob(pattern)) + sorted(ROOT.glob(pattern))
        assert not stray, f"Third-party audio in the repository: {[p.name for p in stray]}"


def check_pc_icon() -> None:
    """The Windows PC build must embed a multi-resolution .ico and bind it to the Win32 window."""
    sys.path.insert(0, str(ROOT / "tools"))
    import gen_pc_icon

    ico_path = ROOT / "platform" / "pc" / "CubicBattle4.ico"
    rc_path = ROOT / "platform" / "pc" / "CubicBattle4.rc"
    hdr_path = ROOT / "src" / "platform" / "pc" / "pc_icon.h"
    assert ico_path.is_file(), "Missing platform/pc/CubicBattle4.ico"
    assert rc_path.is_file(), "Missing platform/pc/CubicBattle4.rc"
    assert hdr_path.is_file(), "Missing src/platform/pc/pc_icon.h"

    entries = gen_pc_icon.parse_ico_sizes(ico_path.read_bytes())
    sizes = tuple(w for w, h, bpp, _kind in entries if w == h and bpp == 32)
    assert sizes == gen_pc_icon.ICO_SIZES, f"Unexpected PC icon sizes: {entries}"

    assert "#define PC_ICON_ID 1" in hdr_path.read_text(encoding="utf-8"), "PC_ICON_ID must be 1"
    rc_text = rc_path.read_text(encoding="utf-8")
    assert 'PC_ICON_ID ICON "CubicBattle4.ico"' in rc_text, "CubicBattle4.rc must bind PC_ICON_ID to CubicBattle4.ico"

    win_text = (ROOT / "src" / "platform" / "pc" / "pc_window.inc").read_text(encoding="utf-8")
    assert "MAKEINTRESOURCEW(PC_ICON_ID)" in win_text and "wc.hIcon =" in win_text and "wc.hIconSm =" in win_text, \
        "pc_window.inc must load PC_ICON_ID into wc.hIcon and wc.hIconSm"
    assert "WM_SETICON" in win_text, "pc_window.inc must set ICON_BIG and ICON_SMALL on the window"

    build_pc_text = (ROOT / "tools" / "build_pc.py").read_text(encoding="utf-8")
    assert "CubicBattle4.rc" in build_pc_text and '"rc"' in build_pc_text, \
        "tools/build_pc.py must compile CubicBattle4.rc into the Windows executable"
    assert "sign_pc_exe.py" in build_pc_text, \
        "tools/build_pc.py must run sign_pc_exe.py on the Windows executable"

    manifest_path = ROOT / "platform" / "pc" / "CubicBattle4.manifest"
    assert manifest_path.is_file(), "Missing platform/pc/CubicBattle4.manifest"
    manifest_text = manifest_path.read_text(encoding="utf-8")
    assert 'level="asInvoker"' in manifest_text and "CubicTeam.CubicBattle4" in manifest_text, \
        "CubicBattle4.manifest must declare asInvoker and CubicTeam.CubicBattle4"
    assert '1 24 "CubicBattle4.manifest"' in rc_text and "VERSIONINFO" in rc_text, \
        "CubicBattle4.rc must embed RT_MANIFEST (24) and VERSIONINFO"
    assert 'VALUE "CompanyName", "Cubic Team"' in rc_text and \
        'VALUE "ProductName", "Cubic Battle 4"' in rc_text and \
        'VALUE "OriginalFilename", "CubicBattle4.exe"' in rc_text, \
        "CubicBattle4.rc VERSIONINFO must declare Cubic Team publisher metadata"

    import embed_assets
    import check_embedded_assets
    import sign_pc_exe
    import tempfile

    # Verify PE checksum + CB4EMBED round-trip even when an Authenticode WIN_CERTIFICATE
    # table sits at the end of a PE32+ executable.
    with tempfile.TemporaryDirectory(prefix="cb4-pe-pub-") as tmp_dir:
        tmp = Path(tmp_dir)
        sample_assets = tmp / "assets"
        sample_assets.mkdir()
        (sample_assets / "grass.png").write_bytes(b"\x89PNG\r\n\x1a\nfake-png-body")
        fake_pe = bytearray(512)
        fake_pe[:2] = b"MZ"
        pe_off = 0x80
        fake_pe[0x3C:0x40] = pe_off.to_bytes(4, "little")
        fake_pe[pe_off : pe_off + 4] = b"PE\x00\x00"
        # num_sections=1, opt_size=240 (PE32+)
        fake_pe[pe_off + 6 : pe_off + 8] = (1).to_bytes(2, "little")
        fake_pe[pe_off + 20 : pe_off + 22] = (240).to_bytes(2, "little")
        opt_off = pe_off + 24
        fake_pe[opt_off : opt_off + 2] = (0x020B).to_bytes(2, "little")
        fake_pe[opt_off + 108 : opt_off + 112] = (16).to_bytes(4, "little")
        exe_file = tmp / "CubicBattle4.exe"
        exe_file.write_bytes(bytes(fake_pe))
        embed_assets.embed(sample_assets, exe_file)
        # Simulate an Authenticode WIN_CERTIFICATE appended at the end of the file.
        signed_bytes = bytearray(exe_file.read_bytes())
        cert_off = len(signed_bytes)
        fake_cert = (16).to_bytes(4, "little") + (0x0200).to_bytes(2, "little") + (0x0002).to_bytes(2, "little") + b"PKCS7DER"
        signed_bytes.extend(fake_cert)
        sec_dd = opt_off + 144
        signed_bytes[sec_dd : sec_dd + 8] = cert_off.to_bytes(4, "little") + len(fake_cert).to_bytes(4, "little")
        exe_file.write_bytes(bytes(signed_bytes))
        csum = sign_pc_exe.update_pe_checksum(exe_file)
        assert csum != 0
        assert check_embedded_assets.main([str(exe_file)]) == 0, \
            "check_embedded_assets.py must find CB4EMBED before Authenticode WIN_CERTIFICATE"
        # Re-embedding must cleanly strip both the Authenticode tail and old CB4EMBED.
        before_reembed = len(fake_pe)
        stripped = embed_assets.strip(exe_file.read_bytes())
        assert len(stripped) == before_reembed, f"strip() left {len(stripped)} vs {before_reembed} bytes"


def check_disco_loops() -> None:
    """The disco soundtrack lives in disco/ and must stay a real, loopable set."""
    import subprocess
    result = subprocess.run(
        [sys.executable, str(ROOT / "tools" / "test_disco_loops.py")],
        capture_output=True, text=True,
    )
    assert result.returncode == 0, f"Disco loops failed the check:\n{result.stderr}{result.stdout}"


def main() -> int:
    check_port_layout()
    check_assets()
    check_pc_icon()
    check_firebase_rules()
    check_write_secret()
    check_audio_rights()
    # The rules check depends on a migrated live database, so it is reported but
    # never hides the other problems (and never blocks the disco soundtrack).
    try:
        check_disco_loops()
    except AssertionError as error:
        raise AssertionError(f"Disco loops failed the check: {error}") from error
    print("Assets and network schema: ok")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
