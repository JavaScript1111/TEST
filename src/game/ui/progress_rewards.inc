static double nick_is_dimasi229(const char *nick) {
    const char *want = ADMIN_NICK;
    if (!nick) {
        return 0;
    }
    while (*want && *nick) {
        char a = *nick, b = *want;
        if (a >= 'A' && a <= 'Z')
            a = (char)(a - 'A' + 'a');
        if (b >= 'A' && b <= 'Z')
            b = (char)(b - 'A' + 'a');
        if (a != b)
            return 0;
        nick++;
        want++;
    }
    return *want == 0 && *nick == 0 ? 1 : 0;
}

static double has_achievement(double bit) {
    if (bit == ACH_EAX229 && nick_is_dimasi229(net_login_nick()) == 1) {
        return 0;
    }
    double shifted = floor(achievement_mask / bit);
    return shifted - floor(shifted * 0.5) * 2;
}

static void show_achievement_toast(double bit) {
    ach_toast_bit = bit;
    ach_toast_t = ACH_TOAST_DURATION;
}

static double grant_achievement(double bit) {
    if (has_achievement(bit) == 1) {
        return 0;
    }
    achievement_mask = achievement_mask + bit;
    net_mark_achievement_flag(bit);
    show_achievement_toast(bit);
    return 1;
}

static void check_achievements(void) {
    if (class_owned_of(CLASS_AZUM) == 1 && class_owned_of(CLASS_SANTA) == 1 && class_owned_of(CLASS_EBUC) == 1) {
        grant_achievement(ACH_ALL_CHARACTERS);
    }
    check_meet_eax229();
    check_buk_elf_achievement();
}

static void check_buk_elf_achievement(void) {
    /* Achievement "Подарок буКа" removed from standard gameplay; restricted to Battle Pass only */
    return;
}

/* Award ACH_EAX229 when sharing an online room with Dimasi4ek229. */
static void check_meet_eax229(void) {
    if (nick_is_dimasi229(net_login_nick()) == 1) {
        return;
    }
    if (has_achievement(ACH_EAX229) == 1) {
        return;
    }
    if (game_state != ST_ONLINE) {
        return;
    }
    double s = 0;
    while (s < NET_SLOTS) {
        if (s != net_slot() && net_player_online(s) == 1 && nick_is_dimasi229(net_player_nick(s)) == 1) {
            grant_achievement(ACH_EAX229);
            return;
        }
        s = s + 1;
    }
}

static void save_progress(void) {
    net_set_bp_xp(bp_xp);
    net_save_ground_won(ground_won);
    double bp_lv = bp_claimed;
    net_save_codecracker(class_owned_of(CLASS_CODECRACKER), class_level_of(CLASS_CODECRACKER),
                         class_unlocked_of(CLASS_CODECRACKER));
    net_save_izum(class_owned_of(CLASS_IZUM), class_level_of(CLASS_IZUM), class_unlocked_of(CLASS_IZUM));
    net_save_astra(class_owned_of(CLASS_ASTRA), class_level_of(CLASS_ASTRA), class_unlocked_of(CLASS_ASTRA));
    net_save_progress_all(cups, candies, player_class == CLASS_RUBY ? CLASS_ORDINARY : player_class, class_owned_of(CLASS_AZUM), class_owned_of(CLASS_SANTA),
                          class_owned_of(CLASS_EBUC), player_class == CLASS_RUBY ? class_level_of(CLASS_ORDINARY) : player_level,
                          player_class == CLASS_RUBY ? class_unlocked_of(CLASS_ORDINARY) : levels_unlocked, class_level_of(CLASS_ORDINARY),
                          class_unlocked_of(CLASS_ORDINARY), class_level_of(CLASS_AZUM), class_unlocked_of(CLASS_AZUM),
                          class_level_of(CLASS_SANTA), class_unlocked_of(CLASS_SANTA), class_level_of(CLASS_EBUC),
                          class_unlocked_of(CLASS_EBUC), bp_lv, skin_flags());
    progress_push_to_net();
}

static void wheel_award_win(void) {
    int spins = net_load_wheel_spins();
    int wins = net_load_wheel_wins() + 1;
    if (wins >= 6) {
        wins = 0;
        if (spins < 999) spins++;
        ds_log("Wheel quest complete: +1 spin");
    }
    wheel_spins = spins;
    wheel_wins = wins;
    net_save_wheel_progress(spins, wins);
}

/* Keep the original low bits readable by old clients. New ownership bits are
 * independent of which skin is currently equipped, so claiming a pass reward
 * can never be lost merely by choosing the normal appearance later. */
static double skin_flags(void) {
    double f = 0;
    if (azum_skin == SKIN_ZOMBIE) {
        f = f + 1;
    }
    if (ebuc_skin == SKIN_SPECIAL) {
        f = f + 2;
    }
    if (astra_skin == SKIN_SPECIAL) {
        f = f + 4;
    }
    if (astra_arctic_owned == 1) {
        f = f + 8;
    }
    if (ordinary_gold_owned == 1) {
        f = f + 16;
    }
    if (ordinary_gold_skin == SKIN_SPECIAL) {
        f = f + 32;
    }
    if (santa_skin == SKIN_SPECIAL) {
        f = f + 64;
    }
    if (ebuc_elf_owned == 1) {
        f = f + 128;
    }
    if (astra_skin == SKIN_ASTRA_ARCTIC) {
        f = f + 256;
    }
    if (ordinary_gold_skin == SKIN_GARLAND) {
        f = f + 512;
    }
    /* Bit 10 persists the personal Meme Azum selection independently of the
     * Zombie skin bit, including across fights and account reloads. */
    if (meme_skin_selected == 1 && meme_skin_user() == 1) {
        f = f + 1024;
    }
    if (codecracker_skin == SKIN_PUPPET) {
        f = f + 2048;
    }
    return f;
}

static void progress_push_to_net(void) {
    double network_skin = current_skin();
    /* Wire-compatible private class: the otherwise invalid Ordinary/skin 3
     * combination identifies Ruby only when the authenticated nick is owner.
     * Old clients fall back to Ordinary and existing Firebase rules still work. */
    net_set_class(player_class == CLASS_RUBY ? CLASS_ORDINARY : player_class);
    net_set_level(player_level);
    net_set_skin(player_class == CLASS_RUBY ? 3 : network_skin);
}

static void progress_normalize(void) {
    astra_ability_refresh();
    codecracker_refresh();
    /* Map legacy Astra variant ID 5 to CLASS_ASTRA. */
    if (player_class == 5) {
        player_class = CLASS_ASTRA;
    }
    /* A claimed tier remains its entitlement after sign-in or a later update. */
    if (bp_claimed >= 3) {
        ebuc_elf_owned = 1;
    }
    if (bp_claimed >= 8) {
        astra_arctic_owned = 1;
    }
    /* The claim level is the durable entitlement for Santa and his final-tier
     * Arctic skin, including profiles created before this reward was added. */
    if (bp_claimed >= 10) {
        set_class_owned(CLASS_SANTA, 1);
    }
    if (bp_claimed >= 5) {
        ordinary_garland_owned = 1;
    }
    ebuc_elf_owned = ebuc_elf_owned == 1 ? 1 : 0;
    astra_arctic_owned = astra_arctic_owned == 1 ? 1 : 0;
    ordinary_garland_owned = ordinary_garland_owned == 1 ? 1 : 0;
    /* Validate every equipped value as a class/skin pair. Numeric skin IDs are
     * shared, so a range check alone can preserve another class's skin. */
    if (skin_valid_for_class(CLASS_AZUM, azum_skin) != 1 || azum_skin == SKIN_MEME) {
        azum_skin = SKIN_NORMAL;
    }
    if (meme_skin_selected != 1 || meme_skin_user() != 1) {
        meme_skin_selected = 0;
    }
    if (skin_valid_for_class(CLASS_EBUC, ebuc_skin) != 1) ebuc_skin = SKIN_NORMAL;
    if (skin_valid_for_class(CLASS_CODECRACKER, codecracker_skin) != 1) codecracker_skin = SKIN_NORMAL;
    if (codecracker_skin == SKIN_PUPPET && has_achievement(ACH_TRUE_PUPPET) == 0) {
        codecracker_skin = SKIN_NORMAL;
    }
    if (skin_valid_for_class(CLASS_ASTRA, astra_skin) != 1 || class_owned_of(CLASS_ASTRA) == 0) {
        astra_skin = SKIN_NORMAL;
    }
    if (skin_valid_for_class(CLASS_SANTA, santa_skin) != 1 || class_owned_of(CLASS_SANTA) == 0 ||
        (santa_skin == SKIN_SPECIAL && bp_claimed < 12)) {
        santa_skin = SKIN_NORMAL;
    }
    ordinary_gold_owned = ordinary_gold_owned == 1 ? 1 : 0;
    if (skin_valid_for_class(CLASS_ORDINARY, ordinary_gold_skin) != 1) {
        ordinary_gold_skin = SKIN_NORMAL;
    }
    if (ordinary_gold_skin == SKIN_SPECIAL && ordinary_gold_owned == 0) {
        ordinary_gold_skin = SKIN_NORMAL;
    }
    if (ordinary_gold_skin == SKIN_GARLAND && ordinary_garland_owned == 0) {
        ordinary_gold_skin = SKIN_NORMAL;
    }
    if (azum_skin == SKIN_ZOMBIE && has_achievement(ACH_LEGENDS) == 0) {
        azum_skin = SKIN_NORMAL;
    }
    if (astra_skin == SKIN_ASTRA_ARCTIC && astra_arctic_owned == 0) {
        astra_skin = SKIN_NORMAL;
    }
    if (ebuc_skin == SKIN_SPECIAL && ebuc_elf_owned == 0) {
        ebuc_skin = SKIN_NORMAL;
    }
    double order = 0;
    while (order < class_count) {
        double cls = class_at_order(order);
        double un = clamp(class_unlocked_of(cls), 0, max_level);
        double lv = clamp(class_level_of(cls), 0, max_level);
        /* A reached level is never dropped: unlock lags behind it, not the other way. */
        if (un < lv)
            un = lv;
        set_class_progress(cls, lv, un);
        order = order + 1;
    }
    if (player_class == CLASS_SANTA && class_owned_of(CLASS_SANTA) == 0) {
        player_class = CLASS_ORDINARY;
    }
    if (class_id_valid(player_class) == 0 || class_visible(player_class) == 0 || class_owned_of(player_class) == 0) {
        player_class = CLASS_ORDINARY;
    }
    levels_unlocked = clamp(levels_unlocked, 0, max_level);
    player_level = clamp(player_level, 0, max_level);
    if (levels_unlocked < player_level)
        levels_unlocked = player_level;
}

static void progress_from_storage(void) {
    bp_xp = net_load_bp_xp();
    wheel_spins = net_load_wheel_spins();
    wheel_wins = net_load_wheel_wins();
    bp_claimed = net_load_bp_level();
    if (bp_claimed < 0) bp_claimed = 0;
    /* New Year pass has twelve sequential rewards. Santa unlocks at tier ten;
     * the persisted final claim is also the Arctic Santa entitlement. */
    if (bp_claimed > 12) bp_claimed = 12;
    cups = net_load_cups();
    candies = net_load_candies();
    achievement_mask = net_load_achievement_flags();
    azum_revive_count = net_load_azum_revives();
    player_class = net_load_class();
    set_class_owned(CLASS_AZUM, net_load_azum());
    set_class_owned(CLASS_SANTA, net_load_santa());
    set_class_owned(CLASS_EBUC, net_load_ebuc());
    set_class_owned(CLASS_ASTRA, net_load_astra());
    set_class_owned(CLASS_CODECRACKER, net_load_codecracker());
    set_class_owned(CLASS_IZUM, net_load_izum());
    player_level = net_load_level();
    levels_unlocked = net_load_levels_unlocked();
    set_class_progress(CLASS_ORDINARY, net_load_ordinary_level(), net_load_ordinary_levels_unlocked());
    set_class_progress(CLASS_AZUM, net_load_azum_level(), net_load_azum_levels_unlocked());
    set_class_progress(CLASS_SANTA, net_load_santa_level(), net_load_santa_levels_unlocked());
    set_class_progress(CLASS_EBUC, net_load_ebuc_level(), net_load_ebuc_levels_unlocked());
    set_class_progress(CLASS_ASTRA, net_load_astra_level(), net_load_astra_levels_unlocked());
    set_class_progress(CLASS_CODECRACKER, net_load_codecracker_level(), net_load_codecracker_levels_unlocked());
    set_class_progress(CLASS_IZUM, net_load_izum_level(), net_load_izum_levels_unlocked());
    set_class_progress(CLASS_RUBY, net_load_ruby_level(), net_load_ruby_levels_unlocked());
    void_skin_owned = net_load_void_owned();
    void_skin_selected = net_load_void_selected();
    astra_ability_refresh();
    codecracker_refresh();
    double skins = net_load_azum_skin();
    double legacy_elf_equipped = floor(skins / 2) - floor(skins / 4) * 2;
    azum_skin = skins - floor(skins / 2) * 2;
    meme_skin_selected = floor(skins / 1024) - floor(skins / 2048) * 2;
    codecracker_skin = floor(skins / 2048) - floor(skins / 4096) * 2;
    ebuc_skin = legacy_elf_equipped;
    astra_skin = floor(skins / 4) - floor(skins / 8) * 2;
    if (floor(skins / 256) - floor(skins / 512) * 2 == 1) {
        astra_skin = SKIN_ASTRA_ARCTIC;
    }
    astra_arctic_owned = floor(skins / 8) - floor(skins / 16) * 2;
    ordinary_gold_owned = floor(skins / 16) - floor(skins / 32) * 2;
    ordinary_gold_skin = floor(skins / 32) - floor(skins / 64) * 2;
    if (floor(skins / 512) - floor(skins / 1024) * 2 == 1) {
        ordinary_gold_skin = SKIN_GARLAND;
    }
    santa_skin = floor(skins / 64) - floor(skins / 128) * 2;
    ebuc_elf_owned = floor(skins / 128) - floor(skins / 256) * 2;
    /* A legacy equipped Elf meant it had already been unlocked. */
    if (legacy_elf_equipped == 1) {
        ebuc_elf_owned = 1;
    }
    if (azum_skin == SKIN_ZOMBIE && has_achievement(ACH_LEGENDS) == 0) {
        grant_achievement(ACH_LEGENDS);
    }
    progress_normalize();
    sync_selected_class();
    progress_push_to_net();
    check_achievements();
}

/* Reset live UI progress to its guest state after any kind of sign-out. */
static void progress_reset_on_signout(void) {
    bp_xp = 0;
    bp_claimed = 0;
    cups = 0;
    candies = 0;
    set_class_owned(CLASS_AZUM, 0);
    set_class_owned(CLASS_SANTA, 0);
    set_class_owned(CLASS_EBUC, 0);
    set_class_owned(CLASS_ASTRA, 0);
    set_class_owned(CLASS_CODECRACKER, 0);
    set_class_owned(CLASS_IZUM, 0);
    double i = 0;
    while (i < class_count) {
        set_class_progress(class_at_order(i), 0, 0);
        i = i + 1;
    }
    player_class = CLASS_ORDINARY;
    player_level = 0;
    levels_unlocked = 0;
    azum_skin = SKIN_NORMAL;
    meme_skin_selected = 0;
    codecracker_skin = SKIN_NORMAL;
    void_skin_owned = 0; void_skin_selected = 0;
    ebuc_skin = SKIN_NORMAL;
    astra_skin = SKIN_NORMAL;
    santa_skin = SKIN_NORMAL;
    ordinary_gold_skin = SKIN_NORMAL;
    ordinary_gold_owned = 0;
    ordinary_garland_owned = 0;
    ebuc_elf_owned = 0;
    astra_arctic_owned = 0;
    wheel_spins = 0;
    wheel_wins = 0;
    ground_won = 0;
    achievement_mask = 0;
    azum_revive_count = 0;
    cheat_god = 0;
    cheat_damage = 0;
    cheat_speed = 0;
    cheat_nocd = 0;
    cheat_cc = 0;
    cheat_estun = 0;
    cheat_ball_path = 0;
    cheat_enemy_path = 0;
    cheat_stain = 0;
    cheat_estun_mark = 0;
    admin_panel_open = 0;
    sync_selected_class();
    /* net_logout has already erased a server account's generic cache.  A
     * local-profile logout deliberately keeps its named files, so this helper
     * must only clear the live UI state and never write guest zeroes back to
     * an unrelated profile cache. */
}

static void settings_from_storage(void) {
    language = net_load_language();
    show_hitboxes = net_load_hitboxes();
    music_volume = clamp(net_load_music_volume(), 0, 100);
    winter_theme = net_load_winter_theme();
    new_theme = net_load_new_theme();
    theme_mode = net_load_theme_mode();
    if (theme_mode < 0 || theme_mode > 1)
        theme_mode = 0;
    theme_chosen = net_load_theme_chosen();
    /* Rendering quality is fixed to MSAA; old saved selectors are ignored. */
    graphics_mode = 1;
    ground_won = net_load_ground_won();
    if (ground_won < 0 || ground_won > 6)
        ground_won = 0;
    ds_graphics_set_quality_mode((int)graphics_mode);
    apply_theme();
}

static void save_settings(void) {
    net_save_settings(language, show_hitboxes);
    net_save_music_volume(music_volume);
    net_save_winter_theme(winter_theme);
    net_save_new_theme(new_theme);
    net_save_theme_mode(theme_mode);
    net_save_theme_chosen(theme_chosen);
    net_save_graphics_mode(graphics_mode);
}
