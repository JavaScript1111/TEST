static void play_button_click(void) {
    if (button_click_ok == 1) {
        /* Play preloaded UI click sound on press. */
        snd_play(BUTTON_CLICK_SOUND);
    }
}

static const char *lobby_music_for_theme(void) {
    /* The New Year music plays only when the New Year theme is selected AND
     * the seasonal content flag is confirmed online (or locally if offline).
     * When entering the Shop (packs_open == 1) or during network theme checks,
     * the music should remain New Year's if it was already playing, and only
     * switch to ordinary AFTER the check completes and winter_theme_on() == 0.
     * To prevent the music from jumping to ordinary while the theme request
     * is pending or while in the Shop, we preserve the current music if the
     * transition is in progress, or if we're in the Shop and the theme was
     * New Year's previously.
     */
    if (active_theme_mode() == 1 && winter_theme_on() == 1) {
        return LOBBY_MUSIC_WINTER;
    }
    /* If we are in the Shop (packs_open == 1) and the music was already
     * the winter music, keep it playing until the check finishes and the
     * theme is officially switched off. This avoids the "ordinary" restart
     * during the network request or shop navigation.
     */
    if (packs_open == 1 && lobby_music_current != NULL && strcmp(lobby_music_current, LOBBY_MUSIC_WINTER) == 0) {
        return LOBBY_MUSIC_WINTER;
    }
    return LOBBY_MUSIC;
}

static void select_lobby_music(void) {
    const char *wanted = lobby_music_for_theme();
    if (lobby_music_current != NULL && strcmp(lobby_music_current, wanted) == 0) {
        return;
    }
    if (lobby_music_current != NULL && snd_playing(lobby_music_current) == 1) {
        snd_stop(lobby_music_current);
    }
    lobby_music_current = wanted;
    music_level = 0;
    music_ok = snd_load(lobby_music_current);
}

static void start_music(void) {
    lobby_music_current = NULL;
    select_lobby_music();
    if (music_ok == 1) {
        music_level = 1;
        snd_volume(lobby_music_current, music_volume / 100 * lobby_music_gain);
        snd_loop(lobby_music_current);
        ds_log("init: lobby music on (%s)", lobby_music_current);
    } else {
        ds_log("init: no lobby music (%s)", lobby_music_current);
    }
}

/* A remembered local or online session resumes at the lobby. Opening Account is
 * an explicit lobby action, never an automatic destination on app relaunch. */
static void startup_open_session_screen(void) {
    if (net_login_status() == 2) {
        acct_close();
        game_state = ST_LOBBY;
        return;
    }
    game_state = ST_LOGIN;
    login_open();
}

static void logic_init(void) {
    /* Texture pack first: every later asset load picks pack files over built-in ones. */
    packs_init();
    ui_act_reset();
    ds_log("init: loading textures");
    load_textures();
    button_click_ok = snd_load(BUTTON_CLICK_SOUND);
    if (button_click_ok != 1)
        ds_log("init: no button click sound (%s)", BUTTON_CLICK_SOUND);
    if (button_click_ok == 1) {
        snd_volume(BUTTON_CLICK_SOUND, 0.7);
    }
    ability_sounds_init();
    net_set_firebase_key(FB_KEY);
    if (net_load_pin2() == 0) {
        net_autologin(FIREBASE);
    } else {
        /* A password lock protects cached cloud sign-in only; a local profile
         * has no password and must still restore from this device. */
        net_local_profile_restore();
    }
    progress_from_storage();
    settings_from_storage();
    startup_open_session_screen();
    start_gate_init();
    apply_theme();
    apply_winter_theme();
    start_music();
    update_christmas_jingle();
    cube_npc_tex_ok = png_load(CUBE_NPC_TEX);
    helpy_npc_tex_ok = png_load(HELPY_NPC_TEX);
    cube_npc_d0 = "Привет! Я Куб-НПС!";
    cube_npc_d1 = "Добро пожаловать в Cubic Battle 4!";
    cube_npc_d2 = "Попробуй режим Solo или Online!";
    cube_npc_d3 = "Кстати, Азум ушёл к Астре и теперь дерётся за неё!";
    cube_npc_d4 = "Удачи в битве!";
    ds_log("init: ready");
}

/* Quiet ambient bed under the menus: the ordinary bed on the normal theme, the
 * winter bed on the New Year theme. It fades out for a fight, for the winter
 * jingle (which is the New Year lobby's own music) and for the disco loop. */
static const char *ambient_for_theme(void) {
    return winter_theme_on() == 1 ? AMBIENT_WINTER : AMBIENT_ORDINARY;
}

static int ambient_allowed(void) {
    if (game_state == ST_SOLO || game_state == ST_ONLINE || game_state == ST_BOSS) {
        return 0;
    }
    if (disco_music_blocks() == 1 || eclipse_music_blocks() == 1) {
        return 0;
    }
    if (winter_theme_on() == 1 && christmas_music_active() == 1) {
        return 0;
    }
    return 1;
}

static void update_ambient(void) {
    double target = clamp(music_volume / 100.0 * ambient_volume_pct / 100.0, 0, 1);
    if (ambient_allowed() == 1) {
        const char *want = ambient_for_theme();
        if (ambient_current == NULL || strcmp(ambient_current, want) != 0) {
            if (ambient_current != NULL && snd_playing(ambient_current) == 1) {
                snd_stop(ambient_current);
            }
            ambient_current = want;
            ambient_level = 0;
            ambient_ok = snd_load(ambient_current);
            if (ambient_ok != 1) {
                ds_log("ambient: no bed (%s)", ambient_current);
                return;
            }
            ds_log("ambient: bed ready (%s)", ambient_current);
        }
        if (ambient_ok != 1) {
            return;
        }
        if (snd_playing(ambient_current) == 0) {
            ambient_level = 0;
            snd_volume(ambient_current, 0);
            if (snd_loop(ambient_current) == 0) {
                ambient_ok = 0;
                return;
            }
        }
        ambient_level = clamp(ambient_level + dt / 1.2, 0, 1);
        snd_volume(ambient_current, target * ambient_level);
        return;
    }
    if (ambient_ok != 1 || ambient_level <= 0 || ambient_current == NULL) {
        return;
    }
    ambient_level = clamp(ambient_level - dt / 1.2, 0, 1);
    snd_volume(ambient_current, target * ambient_level);
    if (ambient_level <= 0 && snd_playing(ambient_current) == 1) {
        snd_stop(ambient_current);
    }
}

static void update_music(void) {
    if (disco_music_blocks() == 1 || eclipse_music_blocks() == 1) {
        return;
    }
    select_lobby_music();
    if (music_ok == 0) {
        return;
    }
    if (game_state == ST_SOLO || game_state == ST_ONLINE || game_state == ST_BOSS || christmas_music_active() == 1) {
        music_level = clamp(music_level - dt / music_fade_out_time, 0, 1);
        snd_volume(lobby_music_current, music_volume / 100 * lobby_music_gain * music_level);
        if (music_level <= 0 && snd_playing(lobby_music_current) == 1) {
            snd_stop(lobby_music_current);
        }
        return;
    }
    if (snd_playing(lobby_music_current) == 0) {
        music_level = 0;
        snd_loop(lobby_music_current);
    }
    music_level = clamp(music_level + dt / music_fade_in_time, 0, 1);
    snd_volume(lobby_music_current, music_volume / 100 * lobby_music_gain * music_level);
}

static void logic_update(void) {
    tick_visual_animation_clock();
    update_recording();
    if (net_login_status() == NET_LOGIN_OK) net_playtime_tick(dt);
    update_warning();
    docs_tick();
    acct_tick();
    update_studio();
    update_transition();
    update_disco_music();
    update_eclipse_music();
    update_music();
    update_ambient();
    reload_textures();
    tick_achievement_toast();
    gift_shimmer_tick();
    update_button_press();
    if (packs_open == 1) {
        packs_tick();
    }
    admin_tick();
    if (game_state == ST_LOBBY) {
        cube_npc_bob_t = cube_npc_bob_t + dt;
        cube_npc_tick();
        if (cube_npc_dialogue_active == 1) {
            double max_chars = utf8_len(cube_npc_dialogue_text());
            if (cube_npc_dialogue_chars < max_chars) {
                cube_npc_dialogue_chars = cube_npc_dialogue_chars + cube_npc_dialogue_speed * dt;
                if (cube_npc_dialogue_chars > max_chars) {
                    cube_npc_dialogue_chars = max_chars;
                }
            }
        }
    }
    if (game_state == ST_SOLO || game_state == ST_ONLINE || game_state == ST_BOSS) impact_tick();
    if (game_state == ST_SOLO) {
        update_game();
    } else if (game_state == ST_BOSS) {
        update_boss_stage();
    } else if (game_state == ST_ONLINE) {
        update_online();
    } else if (game_state == ST_LOGIN && acct_open == 0) {
        update_login();
    } else if (game_state == ST_PROMO) {
        update_promo();
    } else if (game_state == ST_ROOMS) {
        update_rooms();
    } else if (game_state == ST_WHEEL) {
        update_wheel();
    } else if (game_state == ST_ACHIEVEMENTS) {
        ach_scroll_tick();
    } else if (game_state == ST_BPASS) {
        bpass_scroll_tick();
    } else if (game_state == ST_CLASSES) {
        classes_scroll_tick();
    }
    update_christmas();
    update_weather();
}

static void draw_screen(void) {
    if (game_state == ST_LOBBY) {
        draw_lobby();
    } else if (game_state == ST_SOLO) {
        draw_game();
    } else if (game_state == ST_BOSS) {
        draw_boss_stage();
    } else if (game_state == ST_BOSS_LEVELS) {
        draw_boss_levels();
    } else if (game_state == ST_MODES) {
        draw_modes();
    } else if (game_state == ST_SETTINGS) {
        draw_settings();
    } else if (game_state == ST_LOGIN) {
        draw_login();
    } else if (game_state == ST_CLASSES) {
        draw_classes();
    } else if (game_state == ST_LEVELS) {
        draw_levels();
    } else if (game_state == ST_BPASS) {
        draw_bpass();
    } else if (game_state == ST_SKINS) {
        draw_skins();
    } else if (game_state == ST_LEADERBOARD) {
        draw_leaderboard();
    } else if (game_state == ST_ACHIEVEMENTS) {
        draw_achievements();
    } else if (game_state == ST_PROMO) {
        draw_promo();
    } else if (game_state == ST_ROOMS) {
        draw_rooms();
    } else if (game_state == ST_WHEEL) {
        draw_wheel();
    } else {
        draw_online();
    }
}

static void logic_draw(void) {
    ds_gfx_set_winter_font((int)winter_theme_on());
    if (game_state != ST_SOLO && game_state != ST_ONLINE && game_state != ST_BOSS) {
        recording_hide_native_controls();
    }
    draw_screen();
    if (game_state != ST_SOLO && game_state != ST_ONLINE && game_state != ST_BOSS &&
        !(game_state == ST_BOSS_LEVELS && winter_theme_on() == 1)) {
        draw_vignette();
    }
    draw_countdown();
    if (packs_open == 1) {
        if (packs_fs_open == 1)
            draw_fs_picker();
        else
            draw_packs();
    }
    if (warn_open == 1) {
        draw_warning();
    }
    if (studio_open == 1) {
        draw_studio();
    }
    /* Draw winter snow above studio splash but below epilepsy warning. */
    draw_christmas_over_notices();
    /* Draw legal documents modal above notices and screens. */
    if (docs_open == 1) {
        draw_docs();
    }
    if (acct_open != 0) {
        draw_account();
    }
    if (t_fade > 0) {
        /* The curtain fades in while buttons leave, then fades away over the
         * next static screen. */
        double a = t_fade * t_fade * (3 - 2 * t_fade);
        rect(0, 0, screen_w, screen_h, (1 + floor(a * 254)) * 0x1000000);
    }
    /* Progress banners must remain visible while a completed fight is fading
     * away; drawing them before the curtain made achievement notices vanish. */
    draw_achievement_toast();

    /* Recording keeps the captured battle free of floating controls. */
    /* Recording never changes live moderation/admin presentation. */
    admin_draw();
    draw_recording_overlay();
    /* Claimed touches remain held across draw frames until up/cancel. */
    press_points_clear_unclaimed();
}

/* Post an exit notification on half of app exits. */
static void bye_notice_roll(void) {
    const char *nick;
    double pick;
    if (rand() % 100 >= 50) {
        return;
    }
    nick = net_login_nick();
    pick = rand() % 3;
    if (pick >= 2 && str_len(nick) == 0) {
        pick = rand() % 2;
    }
    if (pick >= 2) {
        bye_notice_show(ds_concat(ds_concat(tr_bye_nick_pre(), nick), tr_bye_nick_post()));
        return;
    }
    if (pick == 1) {
        bye_notice_show(tr_bye_cubes());
        return;
    }
    bye_notice_show(tr_bye_sorry());
}

static double logic_back(void) {
    if (recording_back() == 1) return 1;
    /* Route back key to admin panel first when open. */
    if (admin_panel_open == 1) {
        admin_panel_close();
        return 1;
    }
    if (t_dir != 0) {
        return 1;
    }
    if (game_state == ST_LEADERBOARD && leaderboard_profile >= 0) {
        leaderboard_profile = -1;
        return 1;
    }
    if (packs_open == 1) {
        /* The Packs window closes with its own animation; the file picker is
         * a plain child screen and steps out immediately. */
        if (packs_fs_open == 1) {
            fs_close_picker();
        } else {
            packs_close_screen();
        }
        return 1;
    }
    if (acct_open != 0) {
        start_action_transition(acct_back);
        return 1;
    }
    if (docs_open == 1) {
        start_action_transition(docs_close);
        return 1;
    }
    if (warn_open == 1) {
        return 0;
    }
    if (studio_open == 1) {
        return 1;
    }
    if (game_state == ST_ONLINE && chat_open == 1) {
        chat_set_open(0);
        return 1;
    }
    if (game_state == ST_SOLO || game_state == ST_ONLINE || game_state == ST_BOSS) {
        /* The shared death animation owns the round: the back button must not
         * cut the death sequence short. */
        if (death_active() == 1) {
            return 1;
        }
        if (finished != 0 && finish_t < alert_hold) {
            return 1;
        }
        /* The boss level returns to the levels screen, not the lobby. */
        start_transition(game_state == ST_BOSS ? ST_BOSS_LEVELS : ST_LOBBY);
        return 1;
    }
    if (game_state == ST_BOSS_LEVELS) {
        start_transition(ST_MODES);
        return 1;
    }
    if (game_state == ST_LEVELS || game_state == ST_SKINS) {
        start_transition(ST_CLASSES);
        return 1;
    }
    if (game_state == ST_BPASS || game_state == ST_WHEEL) {
        start_transition(ST_LOBBY);
        return 1;
    }
    if (game_state == ST_LEADERBOARD || game_state == ST_PROMO || game_state == ST_ROOMS) {
        keyboard_hide();
        start_transition(ST_MODES);
        return 1;
    }
    if (game_state == ST_LOGIN) {
        keyboard_hide();
        keyboard_clear();
        /* Until a local or online account exists, Login is the only allowed
         * screen after the warning; Back cannot reveal a guest session. */
        if (net_login_status() != 2) {
            return 1;
        }
        if (login_after == ST_ONLINE) {
            start_transition(ST_MODES);
        } else {
            start_transition(ST_LOBBY);
        }
        return 1;
    }
    if (game_state != ST_LOBBY) {
        start_transition(ST_LOBBY);
        return 1;
    }
    /* Close app when back is pressed in lobby. */
    return 0;
}

static void logic_touch(double x, double y, double action, double id) {
    if (action == 3 && id < 0) press_points_clear();
    if (recording_touch(x, y, action, id) == 1) return;
    /* Queue touch-down coordinates for button press animations; ignore drag-over. */
    if (action == 0) {
        press_points_add(x, y, id);
    } else if (action == 1 || action == 3) {
        press_points_drop(id);
    } else if (action == 2) {
        press_points_move(x, y, id);
    }
    /* Route touch to admin orb and panel first. */
    if (admin_touch(x, y, action, id) == 1) {
        press_points_drop(id);
        /* The admin orb owns this finger: no menu control waits for it. */
        (void)ui_act_take(id);
        return;
    }
    if (t_dir != 0) {
        press_points_drop(id);
        (void)ui_act_take(id);
        classes_swipe_reset();
        ach_scroll_reset();
        rooms_scroll_reset();
        acct_gift_scroll_reset();
        return;
    }
    if (game_state != ST_CLASSES || acct_open != 0 || docs_open == 1 || warn_open == 1 || studio_open == 1) {
        classes_swipe_reset();
    }
    if (game_state != ST_ACHIEVEMENTS || acct_open != 0 || docs_open == 1 || warn_open == 1 || studio_open == 1) {
        ach_scroll_reset();
    }
    if (game_state != ST_ROOMS || acct_open != 0 || docs_open == 1 || warn_open == 1 || studio_open == 1) {
        rooms_scroll_reset();
    }
    if (game_state != ST_BPASS || acct_open != 0 || docs_open == 1 || warn_open == 1 || studio_open == 1) {
        bpass_scroll_reset();
    }
    if (packs_open == 1) {
        if (packs_fs_open == 1)
            touch_fs_picker(x, y, action, id);
        else
            touch_packs(x, y, action, id);
        return;
    }
    if (acct_open != 0) {
        touch_account(x, y, action, id);
        return;
    }
    if (docs_open == 1) {
        touch_docs(x, y, action, id);
        return;
    }
    if (warn_open == 1) {
        touch_warn(x, y, action, id);
        return;
    }
    if (studio_open == 1) {
        press_points_drop(id);
        return;
    }
    /* Advance active lobby NPC dialogue without triggering underlying menu rows. */
    double dialog_skip = game_state == ST_LOBBY && new_theme == 1 && cube_npc_dialogue_active == 1;
    if (dialog_skip == 1) {
        press_points_drop(id);
    }
    /* Combat keeps its own press semantics for the game pads; the battle
     * buttons inside it wait for the release like every other control. */
    if (game_state == ST_SOLO || game_state == ST_ONLINE || game_state == ST_BOSS) {
        touch_game(x, y, action, id);
        return;
    }
    /* Every ordinary control claims itself on the touch and runs on the
     * release, so the whole gesture reaches the screen. */
    if (game_state == ST_LOBBY) {
        touch_lobby(x, y, action, id);
        return;
    }
    touch_menu(x, y, action, id);
}
