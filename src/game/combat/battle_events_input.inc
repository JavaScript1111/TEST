static double disco_color(double phase) {
    double r = 127 + 127 * sin(phase);
    double g = 127 + 127 * sin(phase + 2.094);
    double b = 127 + 127 * sin(phase + 4.188);
    double a = 55 + 90 * (0.5 + 0.5 * sin(disco_t * 5));
    return ((((unsigned)(int)a) << 24) | (((unsigned)(int)r) << 16) | (((unsigned)(int)g) << 8) | ((unsigned)(int)b));
}

static void draw_disco(void) {
    if (event_mode != 1) {
        return;
    }
    double col = disco_color(disco_t * 6);
    rect(0, 0, screen_w, screen_h, col);
    double ct = disco_t * 4;
    double r = 110 + 40 * sin(ct);
    ring(screen_w / 2, screen_h / 2, r, 7, 0xC0FFFFFF);
}

static void update_event(void) {
    /* Event numbering keeps retired id 5 empty: 0 off, 1 disco, 2 plates,
     * 3 Ded Moroz, 4 cube, 6 weak-hit plates, 7 H4c4k0r raid. */
    if (net_flags_reachable() == 1) {
        /* Online: the server-run global event, solo battles included. */
        event_mode = net_event();
    } else if (game_state == ST_SOLO) {
        /* Offline solo: events launched from the CCP admin commands tab run
         * locally; without one this is just 0 and the battle is ordinary. */
        event_mode = net_event();
    } else {
        event_mode = 0;
    }
    /* Clear a stale server value from builds that still had Columns. */
    if (event_mode == 5) {
        event_mode = 0;
    }
    if (plates_round_on() == 1 && candies_on() == 0) {
        event_mode = 0;
    }
    /* Online clients use the event's shared UTC activation time. This keeps
     * timed labels, disco animation, and event phase visuals aligned even when
     * individual Firebase polls arrive on different frames. */
    if (net_event_ts() > 0 && net_wall_time_ms() >= net_event_ts()) {
        event_t = clamp((net_wall_time_ms() - net_event_ts()) / 1000.0, 0, 100000);
    } else {
        event_t = event_t + dt;
        if (event_t > 100000) event_t = 0;
    }
    if (event_mode == 1) {
        disco_t = event_t;
    } else {
        disco_t = 0;
    }
    tick_plates_event();
    update_dice_event();
    update_hacker_event();
    /* Unlock ebuC's gift achievement when playing Santa online during event 3. */
    if (game_state == ST_ONLINE && event_mode == 3 && player_class == CLASS_SANTA && online_ready == 1) {
        /* Achievement "Подарок буКа" removed from standard gameplay; restricted to Battle Pass only */
        /* if (has_achievement(ACH_BUK_GIFT) == 0) { */
        /*     grant_achievement(ACH_BUK_GIFT); */
        /* } */
    }
}

static double banner_named_color(const char *name) {
    if (str_eq(name, "red") == 1) {
        return 0x00FF5252;
    }
    if (str_eq(name, "green") == 1) {
        return 0x0000E676;
    }
    if (str_eq(name, "blue") == 1) {
        return 0x004FC3F7;
    }
    if (str_eq(name, "yellow") == 1) {
        return 0x00FFD54A;
    }
    if (str_eq(name, "orange") == 1) {
        return 0x00FF9800;
    }
    if (str_eq(name, "purple") == 1) {
        return 0x00AB47BC;
    }
    if (str_eq(name, "pink") == 1) {
        return 0x00FF80AB;
    }
    if (str_eq(name, "cyan") == 1) {
        return 0x0000E5FF;
    }
    if (str_eq(name, "black") == 1) {
        return 0x00222222;
    }
    return 0x00FFFFFF;
}

static double banner_color_now(const char *name) {
    return banner_named_color(name);
}

static void update_banner(void) {
    double ts, at, until, now;
    /* A lobby banner is a live server message; hide it while offline. */
    if (game_state != ST_ONLINE || net_flags_reachable() != 1) {
        banner_t = 0;
        return;
    }
    ts = net_banner_ts();
    if (ts <= 0) {
        /* Hide banner immediately when cleared on server. */
        banner_t = 0;
        return;
    }
    at = net_banner_at();
    until = net_banner_until();
    now = net_wall_time_ms();
    if (ts != banner_seen_ts) {
        banner_seen_ts = ts;
        banner_t = banner_show_time;
    }
    if (at > 0 && until > at) {
        /* New banners have one absolute display window. Poll delay can no
         * longer give every player a different six-second countdown. */
        if (now < at || now >= until) {
            banner_t = 0;
        } else {
            banner_t = clamp((until - now) / 1000.0, 0, banner_show_time);
        }
        return;
    }
    /* Compatibility with an old server record written before shared UTC
     * windows existed. It expires locally but is never allowed to clear a
     * newer banner for the other players. */
    if (banner_t > 0) banner_t = tick_down(banner_t);
}

static void draw_banner(void) {
    if (banner_t <= 0) {
        return;
    }
    const char *txt = net_banner_text();
    if (str_len(txt) == 0) {
        return;
    }
    double elapsed = banner_show_time - banner_t;
    double a = elapsed;
    if (a > banner_t) {
        a = banner_t;
    }
    double alpha = floor(clamp(a / banner_fade, 0, 1) * 230);
    if (alpha <= 0) {
        return;
    }
    double sc = 1.05;
    double w = text_ink_width(txt) * sc;
    if (w > screen_w - 40) {
        sc = (screen_w - 40) / w;
        w = text_ink_width(txt) * sc;
    }
    double x = (screen_w - w) / 2;
    /* Admin banner sits a little lower, clear of the HP bar and the FPS meter. */
    double y = banner_y;
    uint32_t col = banner_color_now(net_banner_color());
    text_scaled(txt, x, y, ((((unsigned)(int)alpha) << 24) | col), sc);
}

static void draw_overhead_nick(const char *nick, double cx, double top_y, uint32_t col) {
    double scale = 0.5;
    double w = nick_render_width(nick, scale);
    double th = text_ink_height(nick) * scale;
    double tt = text_ink_top(nick) * scale;
    draw_styled_nick(nick, cx - w / 2, top_y - 12 - th - tt, col, scale);
}

static void draw_online(void) {
    if (chat_open == 1) {
        draw_chat();
        return;
    }
    resolve_fighter_looks();
    motion_blur_track();
    battle_camera_follow();
    battle_camera_begin();
    draw_arena_background();
    battle_camera_end();
    draw_disco();
    draw_field();
    battle_camera_begin();
    draw_event_plates();
    draw_event_candies();
    draw_dice_cubes();
    /* The scripted H4c4k0r props stay screen-space with their own input. */
    battle_camera_end();
    draw_hacker_world();
    battle_camera_begin();
    draw_dust();
    draw_player_shadow_layer();
    double i = 0;
    double b = 0;
    double rb = 0;
    double rx = 0;
    double ry = 0;
    double ra = 0;
    double punching = 0;
    while (i < max_players) {
        b = i * remote_fields;
        rb = i * punch_fields;
        if (arr_get(remotes, b + 5) == 1 || death_remote_dying(i) == 1) {
            rx = arr_get(remotes, b + 1);
            ry = arr_get(remotes, b + 2);
            ra = arr_get(remotes, b + 3);
            punching = 0;
            if (arr_get(remote_punches, rb) > 0) {
                punching = 1;
                ra = atan2(arr_get(remote_punches, rb + 4), arr_get(remote_punches, rb + 3));
            } else if (remote_grab_punching(i) == 1 || remote_dash_get(i, DASH_ACTIVE) == 1) {
                punching = 1;
            }
            if (class_is_astra(arr_get(remotes, b + 10)) == 1) {
                if (remote_grab_punching(i) == 1) {
                    punching = 1;
                } else if (net_player_codecracker_super(i) == 1 && punching == 0) {
                    punching = 2;
                }
            }
            double rsh = death_active() == 1 ? 0 : astra_strike_shift(remote_grab_get(i, GRAB_ACTIVE) == 1, remote_grab_get(i, GRAB_T));
            double sxa = rx + cos(ra) * rsh;
            double sya = ry + sin(ra) * rsh;
            double salpha = death_fade_of(FLOOK_REMOTE + i) * death_killer_fade_of(FLOOK_REMOTE + i);
            if (death_killer == DEATH_KILLER_REMOTE && i == death_killer_index) {
                /* The remote killer walks the last step toward the victim. */
                death_killer_pose(&rx, &ry, &ra);
                sxa = rx + cos(ra) * rsh;
                sya = ry + sin(ra) * rsh;
            }
            death_collapse_pose(FLOOK_REMOTE + i, &sxa, &sya, &ra);
            if (arr_get(remotes, b + 10) == CLASS_SANTA && remote_dash_get(i, DASH_ACTIVE) == 1)
                ra += (1 - remote_dash_get(i, DASH_TIME_LEFT) / (quick_dash_time * SANTA_BACK_DASH_SCALE)) * 4 * pi;
            ra = fighter_loutka_draw_angle(FLOOK_REMOTE + i, fighter_look_of(FLOOK_REMOTE + i), ra);
            draw_fighter_shadow(sxa, sya, ra, fighter_look_of(FLOOK_REMOTE + i),
                                fighter_pose_of(FLOOK_REMOTE + i, death_strike_pose(FLOOK_REMOTE + i, punching)),
                                salpha);
        }
        i = i + 1;
    }
    draw_turret_shadows();
    draw_player_hitbox_layer();
    if (show_hitboxes == 1 && death_active() == 0) {
        i = 0;
        while (i < max_players) {
            rb = i * punch_fields;
            if (arr_get(rpunch_a, i) > 0) {
                double ruby_push = arr_get(remote_punches, rb + 6) == 1 &&
                                   arr_get(remotes, i * remote_fields + 10) == CLASS_RUBY;
                if (ruby_push) {
                    draw_hit_circle(arr_get(remote_punches, rb + 1), arr_get(remote_punches, rb + 2),
                                    RUBY_PUSH_RADIUS, arr_get(rpunch_a, i));
                } else {
                    draw_punch_box(arr_get(remote_punches, rb + 1), arr_get(remote_punches, rb + 2),
                                   arr_get(remote_punches, rb + 3), arr_get(remote_punches, rb + 4),
                                   punch_reach, punch_width, arr_get(rpunch_a, i));
                }
            }
            i = i + 1;
        }
    }
    draw_ability_hitboxes();
    draw_ball();
    draw_remote_bricks();
    draw_gift();
    draw_boom();
    draw_christmas_snowballs();
    draw_ice();
    draw_remote_snow();
    draw_universe();
    draw_remote_universe();
    draw_station();
    draw_remote_station();
    draw_codecracker_fx_local();
    draw_player_body_layer();
    double hw = fighter_sprite_half(player_scale);
    const char *myn = net_player_nick(net_slot());
    if (str_len(myn) > 0) {
        uint32_t ncol = admin_head_color_of(myn, 0xFFFFFF);
        draw_overhead_nick(myn, player->x, player->y - hw, ncol);
    }
    i = 0;
    while (i < max_players) {
        b = i * remote_fields;
        rb = i * punch_fields;
        if (arr_get(remotes, b + 5) == 1 || death_remote_dying(i) == 1) {
            rx = arr_get(remotes, b + 1);
            ry = arr_get(remotes, b + 2);
            ra = arr_get(remotes, b + 3);
            punching = 0;
            if (arr_get(remote_punches, rb) > 0) {
                punching = 1;
                ra = atan2(arr_get(remote_punches, rb + 4), arr_get(remote_punches, rb + 3));
            } else if (remote_grab_punching(i) == 1 || remote_dash_get(i, DASH_ACTIVE) == 1) {
                punching = 1;
            }
            if (class_is_astra(arr_get(remotes, b + 10)) == 1) {
                if (remote_grab_punching(i) == 1) {
                    /* The counterattack is a hit, not a continuation of the
                     * block pose published before it. */
                    punching = 1;
                } else if (net_player_codecracker_super(i) == 1 && punching == 0) {
                    punching = 2;
                }
            }
            if (death_killer == DEATH_KILLER_REMOTE && i == death_killer_index) {
                /* The remote killer walks the last step toward the victim. */
                death_killer_pose(&rx, &ry, &ra);
            }
            if (i != net_slot() && i >= 0 && i < 8 && arr_get(remotes, b + 5) == 1)
                draw_enemy_path(rx, ry, rpred_vx[(int)i], rpred_vy[(int)i], player_half());
            draw_codecracker_fx_slot(i, rx, ry, ra);
            double rsh = death_active() == 1 ? 0 : astra_strike_shift(remote_grab_get(i, GRAB_ACTIVE) == 1, remote_grab_get(i, GRAB_T));
            double bxa = rx + cos(ra) * rsh;
            double bya = ry + sin(ra) * rsh;
            double balpha = death_fade_of(FLOOK_REMOTE + i) * death_killer_fade_of(FLOOK_REMOTE + i);
            death_collapse_pose(FLOOK_REMOTE + i, &bxa, &bya, &ra);
            double bpose = fighter_pose_of(FLOOK_REMOTE + i, death_strike_pose(FLOOK_REMOTE + i, punching));
            if (arr_get(remotes, b + 10) == CLASS_SANTA && remote_dash_get(i, DASH_ACTIVE) == 1)
                ra += (1 - remote_dash_get(i, DASH_TIME_LEFT) / (quick_dash_time * SANTA_BACK_DASH_SCALE)) * 4 * pi;
            double draw_angle = fighter_loutka_draw_angle(FLOOK_REMOTE + i, fighter_look_of(FLOOK_REMOTE + i), ra);
            double remote_stretch = 0;
            if (death_active() == 0 && arr_get(remote_punches, rb) > 0 && punch_time > 0.001) {
                remote_stretch = punch_visual_stretch_for(arr_get(remote_punches, rb + 6),
                                                           arr_get(remote_punches, rb + 5) / punch_time);
            }
            draw_fighter_body_stretched(bxa, bya, draw_angle, fighter_look_of(FLOOK_REMOTE + i), bpose, balpha,
                                        remote_stretch);
            double remote_tint = arr_get(remotes, b + 10) == CLASS_RUBY
                                     ? (net_player_codecracker_super(i) == 1 ? 0x70A0A0A0 : 0x70D82040)
                                     : codecracker_tint_slot(i);
            draw_fighter_tint(bxa, bya, draw_angle, fighter_look_of(FLOOK_REMOTE + i), bpose, player_scale,
                              death_tint_alpha(remote_tint, balpha));
            if (finished == 0) {
                draw_guard(rx, ry, ra, net_player_block(i) * balpha, player_scale);
                draw_purple_guard(rx, ry,
                                  (arr_get(remotes, b + 10) == CLASS_IZUM &&
                                   net_player_codecracker_super(i) == 1) * balpha,
                                  player_scale);
            }
            const char *rn = net_player_nick(i);
            if (str_len(rn) > 0) {
                uint32_t rncol = admin_head_color_of(rn, 0xFFFFFF);
                draw_overhead_nick(rn, rx, ry - hw, rncol);
            }
        }
        i = i + 1;
    }
    draw_dice_event();
    draw_event_santa();
    draw_chat_bubbles();
    draw_status_aura(player->x, player->y, player->size, freeze_rgb, freeze_rim, pfreeze_a * death_killer_fade_of(FLOOK_ME));
    draw_status_aura(player->x, player->y, player->size, poison_rgb, poison_rim, ppoison_a * death_killer_fade_of(FLOOK_ME));
    draw_status_aura(player->x, player->y, player->size, stun_rgb, stun_rim, pstun_a * death_killer_fade_of(FLOOK_ME));
    draw_azum_revive_fx();
    draw_impact_particles();
    battle_camera_end();
    draw_snow();
    draw_screen_fx();
    double w = screen_w / 3;
    draw_battle_hud_bar(20, 20, w, 28, player->hp, player->max_hp, 0x7ED321, 0);
    draw_controls();
    draw_hurt_flash();
    draw_battle_back();
    draw_fps_meter();
    /* Chat is part of the normal game presentation and must not disappear
     * from the phone when the in-game recorder starts. */
    draw_chat();
    if (net_status() != NET_PLAYING && finished == 0) {
        const char *message = net_status() == NET_FULL ? (language == 1 ? "Комната заполнена" : "Room is full") :
                              net_status() == NET_ERROR ? (language == 1 ? "Ошибка подключения" : "Connection error") :
                              (language == 1 ? "Подключение..." : "Connecting...");
        ctext_scaled(message, screen_h * 0.22, 0xFFFFFFFFu, 0.7);
    }
    draw_plates_hud();
    draw_hacker_event();
    draw_alone_wait();
    if (finished == 1) {
        draw_result(tr_victory());
    } else if (finished == 2) {
        draw_result(tr_defeat());
    }
    draw_banner();
    draw_battle_intro();
}

static void drop_joy(void) {
    joy_id = -1;
    joy.dx = 0;
    joy.dy = 0;
    joy.ox = 0;
    joy.oy = 0;
}

static void joy_touch(double x, double y, double action, double id) {
    if (action == 1) {
        if (id == joy_id) {
            drop_joy();
        }
        return;
    }
    if (action == 0) {
        if (joy_id != -1) {
            return;
        }
        /* Shrink only the generous stick touch margin on narrow layouts;
         * never let it extend into either dodge's actual touch circle. */
        double joy_hit_r = fmin(150, fmax(0, dist(joy.x, joy.y, dodge_pad_x(-1), dodge_pad_y()) - dodge_pad_r() - 1));
        if (sqrt((x - joy.x) * (x - joy.x) + (y - joy.y) * (y - joy.y)) > joy_hit_r) {
            return;
        }
        joy_id = id;
    }
    if (id != joy_id) {
        return;
    }
    double dx = x - joy.x;
    double dy = y - joy.y;
    double d = sqrt(dx * dx + dy * dy);
    double knob_d = d;
    if (knob_d > joy.r) {
        knob_d = joy.r;
    }
    if (d > 0) {
        joy.ox = dx * knob_d / d;
        joy.oy = dy * knob_d / d;
    } else {
        joy.ox = 0;
        joy.oy = 0;
    }
    if (d > joy.r * 0.15) {
        /* Normalize stick direction outside deadzone. */
        joy.dx = dx / d;
        joy.dy = dy / d;
    } else {
        joy.dx = 0;
        joy.dy = 0;
    }
}

/* The battle screen has two ordinary controls: the Back button and the
 * tap-to-return of the result screen. Both wait for the release; the combat
 * pads keep their own press semantics. */
#define BATTLE_CTRL_NONE 0
#define BATTLE_CTRL_BACK 1
#define BATTLE_CTRL_RESULT 2

static void touch_game(double x, double y, double action, double id) {
    /* Chat owns its close button even though it occupies the same position as
     * the battle exit. Closing it must never leave the online room. */
    if (game_state == ST_ONLINE && chat_open == 1) {
        (void)touch_chat(x, y, action, id);
        return;
    }
    /* The shared death animation owns the round: no combat input and no
     * tap-to-return until the collapse delivered the result. */
    if (death_active() == 1) {
        return;
    }
    if (finished != 0) {
        if (action == 0) {
            if (finish_t >= alert_hold) {
                ui_act_claim(BATTLE_CTRL_RESULT, id);
            }
            return;
        }
        if (action == 1) {
            double kind = ui_act_release(id, BATTLE_CTRL_RESULT);
            if (kind == BATTLE_CTRL_RESULT) {
                play_button_click();
                start_transition(game_state == ST_BOSS ? ST_BOSS_LEVELS : 0);
            }
            return;
        }
        if (action == 3) {
            (void)ui_act_take(id);
        }
        return;
    }
    /* The hacker's junk buttons swallow touches: they click and do nothing. */
    if (hack_touch(x, y, action, id) == 1) {
        return;
    }
    if (action == 3) {
        (void)ui_act_take(id);
        blk_id = -1;
        player_block = 0;
        drop_joy();
        return;
    }
    /* When chat is closed this is the battle exit. */
    if (battle_back_hit(x, y) == 1) {
        if (action == 0) {
            ui_act_claim(BATTLE_CTRL_BACK, id);
            return;
        }
        if (action == 1) {
            double kind = ui_act_release(id, BATTLE_CTRL_BACK);
            if (kind == BATTLE_CTRL_BACK) {
                play_button_click();
                start_transition(game_state == ST_BOSS ? ST_BOSS_LEVELS : 0);
            }
            return;
        }
        return;
    }
    if (game_state == ST_ONLINE) {
        if (touch_chat(x, y, action, id) == 1) {
            if (chat_open == 1) {
                drop_joy();
            }
            return;
        }
        if (chat_open == 1) {
            return;
        }
    }
    if (battle_intro_active() == 1) {
        battle_intro_hold();
        return;
    }
    /* Christmas snowball pad: one throw per second for every class, aimed
     * along the fighter's facing in solo and online play. */
    if (action == 0 && christmas_pad_hit(x, y) == 1) {
        christmas_pad_throw(x, y);
        return;
    }
    /* Dodges, punch and both class supers fire on press. */
    if (game_state == ST_SOLO || game_state == ST_ONLINE || game_state == ST_BOSS) {
        double pr = battle_pad_r() * ui_battle_controls_scale();
        double sr = battle_super_pad_r() * ui_battle_controls_scale();
        double dp = dist(x, y, ui_battle_control_x(atk_x), atk_y);
        double dsu = class_has_super(player_class) == 1 ? dist(x, y, ui_battle_control_x(atk2_x), atk2_y) : 1e9;
        double dsu2 = class_has_super(player_class) == 1 ? dist(x, y, ui_battle_control_x(atk3_x), atk3_y) : 1e9;
        double dl = dist(x, y, ui_battle_control_x(dodge_pad_x(-1)), dodge_pad_y());
        double dr = dist(x, y, ui_battle_control_x(dodge_pad_x(1)), dodge_pad_y());
        double dodge_r = dodge_pad_r() * ui_battle_controls_scale();
        if (pr <= 0.001 || sr <= 0.001) {
            return;
        }
        if (action == 0 && (dl <= dodge_r || dr <= dodge_r)) {
            fire_dodge(dl <= dr ? -1 : 1);
            return;
        }
        if (class_has_super(player_class) == 1 && action == 0 && dsu <= sr &&
            (player_block == 0 || class_is_astra(player_class) == 1)) {
            if (game_state == ST_ONLINE) {
                if (online_ready == 1) {
                    fire_super();
                }
            } else if (game_state == ST_SOLO || game_state == ST_BOSS) {
                fire_super();
            }
            return;
        }
        if (class_has_super(player_class) == 1 && action == 0 && dsu2 <= sr &&
            (player_block == 0 || class_is_astra(player_class) == 1)) {
            if (game_state == ST_ONLINE) {
                if (online_ready == 1) {
                    fire_super2();
                }
            } else if (game_state == ST_SOLO || game_state == ST_BOSS) {
                fire_super2();
            }
            return;
        }
        if (action == 0 && dp <= pr) {
            if (game_state == ST_SOLO || game_state == ST_BOSS || online_ready == 1) {
                fire_punch();
            }
            return;
        }
    }
    joy_touch(x, y, action, id);
}