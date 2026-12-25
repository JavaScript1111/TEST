static void clear_remote_punch(double s) {
    double rb = s * punch_fields;
    arr_set(remote_punches, rb, 0);
    arr_set(remote_punches, rb + 5, 0);
    arr_set(remote_punches, rb + 6, 0);
}

static void start_remote_punch(double s) {
    double rb = s * punch_fields;
    arr_set(remote_punches, rb, 1);
    arr_set(remote_punches, rb + 1, net_player_punch_x(s) * battle_world_w());
    arr_set(remote_punches, rb + 2, net_player_punch_y(s) * battle_world_h());
    arr_set(remote_punches, rb + 3, net_player_punch_dx(s));
    arr_set(remote_punches, rb + 4, net_player_punch_dy(s));
    arr_set(remote_punches, rb + 5, 0);
    /* Only the owner's private wire identity may use a fractional push marker. */
    arr_set(remote_punches, rb + 6,
            net_player_class(s) == CLASS_ORDINARY && net_player_skin(s) == 3 && admin_nick_equal(net_player_nick((int)s), ADMIN_NICK) == 1 &&
            net_player_punch(s) - floor(net_player_punch(s)) > 0.4 ? 1 : 0);
}

static double finite_or(double v, double fb) {
    if (v != v || v > 1000000000 || v < 0 - 1000000000) {
        return fb;
    }
    return v;
}

static void read_remotes(void) {
    if (net_slot() < 0) {
        return;
    }
    double s = 0;
    while (s < max_players) {
        double b = s * remote_fields;
        if (net_player_online(s) == 1 && s != net_slot()) {
            double x = finite_or(net_player_x(s), 0.5) * battle_world_w();
            double y = finite_or(net_player_y(s), 0.5) * battle_world_h();
            double a = finite_or(net_player_angle(s), arr_get(remotes, b + 9));
            if (arr_get(remotes, b) == 0) {
                arr_set(remotes, b, 1);
                arr_set(remotes, b + 1, x);
                arr_set(remotes, b + 2, y);
                arr_set(remotes, b + 3, a);
                arr_set(remotes, b + 7, x);
                arr_set(remotes, b + 8, y);
                arr_set(remotes, b + 9, a);
                arr_set(remotes, b + 6, net_player_punch(s));
                reset_remote_smooth_slot((int)s);
                baseline_remote_slot(s);
                double rcls = finite_or(net_player_class(s), CLASS_ORDINARY);
                double rskin = finite_or(net_player_skin(s), SKIN_NORMAL);
                if (rcls == CLASS_ORDINARY && rskin == 3 &&
                    admin_nick_equal(net_player_nick((int)s), ADMIN_NICK) == 1) {
                    rcls = CLASS_RUBY;
                    rskin = SKIN_NORMAL;
                }
                if (rcls == 5) {
                    rcls = CLASS_ASTRA;
                }
                if (rcls != CLASS_ORDINARY && rcls != CLASS_AZUM && rcls != CLASS_SANTA && rcls != CLASS_EBUC &&
                    rcls != CLASS_ASTRA && rcls != CLASS_CODECRACKER && rcls != CLASS_IZUM &&
                    !(rcls == CLASS_RUBY && admin_nick_equal(net_player_nick((int)s), ADMIN_NICK) == 1)) {
                    rcls = CLASS_ORDINARY;
                }
                rcls = floor(rcls);
                if (rskin != floor(rskin)) rskin = -1;
                else rskin = floor(rskin);
                if (skin_valid_for_class(rcls, rskin) != 1 ||
                    (rcls == CLASS_AZUM && rskin == SKIN_MEME &&
                     meme_skin_nick(net_player_nick((int)s)) != 1)) {
                    rskin = SKIN_NORMAL;
                }
                arr_set(remotes, b + 10, rcls);
                arr_set(remotes, b + 11, rskin);
            } else {
                arr_set(remotes, b + 7, x);
                arr_set(remotes, b + 8, y);
                arr_set(remotes, b + 9, a);
            }
            arr_set(remotes, b + 4, finite_or(net_player_hp(s), arr_get(remotes, b + 4)));
            arr_set(remotes, b + 5, net_player_alive(s) == 1);
            double net_p = finite_or(net_player_punch(s), arr_get(remotes, b + 6));
            double prev_p = arr_get(remotes, b + 6);
            if (net_p != prev_p) {
                arr_set(remotes, b + 6, net_p);
                start_remote_punch(s);
            }
        } else {
            arr_set(remotes, b, 0);
            arr_set(remotes, b + 5, 0);
            clear_remote_punch(s);
        }
        s = s + 1;
    }
}

static void tick_remote_punches(void) {
    double s = 0;
    while (s < max_players) {
        double rb = s * punch_fields;
        if (arr_get(remote_punches, rb) > 0) {
            double b = s * remote_fields;
            double t = arr_get(remote_punches, rb + 5) + dt;
            if (t > PUNCH_WINDUP + punch_time) {
                clear_remote_punch(s);
            } else {
                arr_set(remote_punches, rb + 5, t);
                if (arr_get(remote_punches, rb + 6) != 1 && arr_get(remotes, b) == 1 && arr_get(remotes, b + 5) == 1) {
                    double ra = arr_get(remotes, b + 3);
                    arr_set(remote_punches, rb + 1, arr_get(remotes, b + 1));
                    arr_set(remote_punches, rb + 2, arr_get(remotes, b + 2));
                    arr_set(remote_punches, rb + 3, cos(ra));
                    arr_set(remote_punches, rb + 4, sin(ra));
                }
            }
        }
        s = s + 1;
    }
}

static void update_remote_punches(void) {
    double s = 0;
    while (s < max_players) {
        double rb = s * punch_fields;
        if (arr_get(remote_punches, rb) > 0) {
            if (arr_get(remotes, s * remote_fields + 5) == 0) {
                clear_remote_punch(s);
            } else if (arr_get(remote_punches, rb) == 1 && arr_get(remote_punches, rb + 5) >= PUNCH_WINDUP - 1e-9) {
                double ruby_push = arr_get(remotes, s * remote_fields + 10) == CLASS_RUBY &&
                                   arr_get(remote_punches, rb + 6) == 1;
                double reach = punch_reach;
                double width = punch_width;
                double target = ruby_push
                    ? (circle_hits_player(arr_get(remote_punches, rb + 1), arr_get(remote_punches, rb + 2),
                                         RUBY_PUSH_RADIUS) == 1 ? 0 : -1)
                    : punch_resolve_target(arr_get(remote_punches, rb + 1), arr_get(remote_punches, rb + 2),
                                           arr_get(remote_punches, rb + 3), arr_get(remote_punches, rb + 4),
                                           reach, width);
                /* A push is resolved once at cast time, like the Solo action;
                 * a target cannot walk into an already missed network hit. */
                if (ruby_push && target < 0) {
                    arr_set(remote_punches, rb, 2);
                    s = s + 1;
                    continue;
                }
                if (target == 0 || (target >= 1 && target <= turret_max)) {
                    double rcls = arr_get(remotes, s * remote_fields + 10);
                    double rdmg = astra_ability_punch_damage_net(rcls, net_player_level(s),
                                                                 arr_get(remotes, s * remote_fields + 11));
                    double rlevel = net_player_level(s);
                    double px = arr_get(remote_punches, rb + 1);
                    double py = arr_get(remote_punches, rb + 2);
                    double pdx = arr_get(remote_punches, rb + 3);
                    double pdy = arr_get(remote_punches, rb + 4);
                    if (rcls == CLASS_RUBY && arr_get(remote_punches, rb + 6) == 1 && target != 0) {
                        arr_set(remote_punches, rb, 2);
                        s = s + 1;
                        continue;
                    }
                    if (target == 0) {
                        if ((ruby_push ? ice_segment_hits(px, py, player->x, player->y, 0)
                                       : ice_blocks_punch(px, py, pdx, pdy, reach, width, player->x, player->y)) == 1) {
                            ds_log("remote punch blocked by ice");
                        } else if (revive_prot <= 0) {
                            double parried = astra_parry_active();
                            if (rcls == CLASS_RUBY && arr_get(remote_punches, rb + 6) == 1) {
                                double stone = player_class == CLASS_RUBY && ruby_stone_t > 0;
                                double killed = take_damage_at(RUBY_PUSH_DAMAGE, px, py);
                                if (!parried && !stone && !killed) {
                                    punch_knockback_player(player->x - px, player->y - py);
                                    player_push_distance = RUBY_PUSH_DISTANCE;
                                }
                                arr_set(remote_punches, rb, 2);
                                s = s + 1;
                                continue;
                            }
                            death_punch_context = 1;
                            death_punch_remote_slot = s;
                            double hit_dead = take_damage_at(rdmg, arr_get(remotes, s * remote_fields + 1),
                                                             arr_get(remotes, s * remote_fields + 2));
                            death_punch_context = 0;
                            death_punch_remote_slot = -1;
                            if (hit_dead == 0 && parried == 0) {
                                punch_knockback_player(pdx, pdy);
                            }
                            if (astra_parry_active() == 0 && rcls == CLASS_SANTA) {
                                if (player_poison <= 0) {
                                    player_poison_tick = santa_poison_tick_interval;
                                }
                                player_poison = santa_poison_time_for(rlevel);
                                player_poison_damage = player_damage_bonus(player_santa_poison_damage_for(rlevel));
                            }
                        }
                    } else {
                        if (ice_blocks_punch(px, py, pdx, pdy, punch_reach, punch_width,
                                             arr_get(turret_x, target - 1), arr_get(turret_y, target - 1)) == 1) {
                            ds_log("remote turret punch blocked by ice");
                        } else {
                            damage_turret(target - 1, rdmg);
                            thud_seq = thud_seq + 1;
                            net_publish_thud(thud_seq);
                            ds_log("remote punch hit turret %g, hp %g", target - 1, arr_get(turret_hp, target - 1));
                        }
                    }
                    arr_set(remote_punches, rb, 2);
                    if (finished != 0 || death_active() == 1) {
                        return;
                    }
                }
            }
        }
        s = s + 1;
    }
}

static void update_remote_thuds(void) {
    if (net_slot() < 0) {
        return;
    }
    double s = 0;
    while (s < max_players) {
        if (s == net_slot() || net_player_online(s) != 1) {
            arr_set(remote_thuds, s, 0);
        } else {
            double gen = net_player_thud(s);
            double prev = arr_get(remote_thuds, s);
            if (gen != prev) {
                arr_set(remote_thuds, s, gen);
                if (gen > 0 && revive_prot <= 0 && finished == 0) {
                    take_damage(player_damage_bonus(turret_counter_damage));
                    ds_log("turret thud from %g, hp %g", s, player->hp);
                }
            }
        }
        s = s + 1;
    }
}

static void update_remote_snow(void) {
    if (net_slot() < 0) {
        return;
    }
    double s = 0;
    while (s < max_players) {
        double b = s * snow_fields;
        if (s == net_slot() || net_player_online(s) != 1) {
            arr_set(remote_snow, b + 1, 0);
            arr_set(remote_snow, b + 5, 0);
        } else {
            double cnt = net_player_snow(s);
            double prev = arr_get(remote_snow, b);
            if (cnt != prev && cnt > 0) {
                double sx0 = net_player_snow_x(s) * battle_world_w();
                double sy0 = net_player_snow_y(s) * battle_world_h();
                arr_set(remote_snow, b, cnt);
                arr_set(remote_snow, b + 1, 1);
                arr_set(remote_snow, b + 2, 0);
                arr_set(remote_snow, b + 3, sx0);
                arr_set(remote_snow, b + 4, sy0);
                arr_set(remote_snow, b + 8, sx0);
                arr_set(remote_snow, b + 9, sy0);
            }
            if (arr_get(remote_snow, b + 1) == 1) {
                double t = arr_get(remote_snow, b + 2) + dt;
                double x = arr_get(remote_snow, b + 3);
                double y = arr_get(remote_snow, b + 4);
                double nx = 0, ny = 0;
                double r = snow_radius_for(arr_get(remote_snow, b));
                snow_step_pos(arr_get(remote_snow, b + 8), arr_get(remote_snow, b + 9), net_player_snow_dx(s),
                              net_player_snow_dy(s), t, arr_get(remote_snow, b), &nx, &ny);
                double hit = ice_move_body(&x, &y, r, nx, ny);
                arr_set(remote_snow, b + 2, t);
                arr_set(remote_snow, b + 3, x);
                arr_set(remote_snow, b + 4, y);
                hit = hit == 1 || circle_hits_player(x, y, r) == 1 || t > super_range / super_speed ? 1 : 0;
                if (hit == 1) {
                    arr_set(remote_snow, b + 1, 0);
                    arr_set(remote_snow, b + 5, boom_time);
                    arr_set(remote_snow, b + 6, x);
                    arr_set(remote_snow, b + 7, y);
                    if (circle_hits_player(x, y, super_radius) == 1) {
                        double rcls = arr_get(remotes, s * remote_fields + 10);
                        double rlevel = net_player_level(s);
                        if (astra_parry_active() == 0) {
                            if (rcls == CLASS_SANTA) {
                                /* Santa's snowflake slows movement but must not lock
                                 * the recipient out of attacks or abilities. */
                                apply_santa_snow_slow(player_santa_freeze_time_for(rlevel));
                            } else if (player_freeze < super_freeze) {
                                /* Borrowed/non-Santa snow abilities retain their
                                 * established hard-freeze behaviour. */
                                player_freeze = super_freeze;
                                player_freeze_slow = super_freeze_slow;
                            }
                        }
                    }
                }
            }
            if (arr_get(remote_snow, b + 5) > 0) {
                arr_set(remote_snow, b + 5, tick_down(arr_get(remote_snow, b + 5)));
            }
        }
        s = s + 1;
    }
}

static double count_living_remotes(void) {
    double count = 0;
    double s = 0;
    while (s < max_players) {
        if (s != net_slot() && arr_get(remotes, s * remote_fields + 5) == 1) {
            count = count + 1;
        }
        s = s + 1;
    }
    return count;
}

static double count_online_remotes(void) {
    if (net_slot() < 0) {
        return 0;
    }
    double count = 0;
    double s = 0;
    while (s < max_players) {
        if (s != net_slot() && net_player_online(s) == 1) {
            count = count + 1;
        }
        s = s + 1;
    }
    return count;
}

static void check_online_finish(void) {
    if (online_ready == 0 || finished != 0) {
        return;
    }
    double enemies_alive = count_living_remotes();
    if (enemies_alive > 0) {
        foes_seen_t = foes_seen_t + dt;
        if (foes_seen_t > foes_seen_min) {
            match_seen_foe = 1;
        }
        foes_gone_t = 0;
        alone_t = 0;
        return;
    }
    if (net_status() != net_st_playing) {
        foes_gone_t = 0;
        alone_t = 0;
        return;
    }
    if (count_online_remotes() > 0 && match_seen_foe == 1) {
        alone_t = 0;
        foes_gone_t = foes_gone_t + dt;
        if (foes_gone_t >= foes_dead_min) {
            /* Only a local ordinary punch triggers the death animation; any
             * ability, projectile or hazard kill finishes immediately. */
            double slot = death_pick_dead_remote();
            if (slot >= 0 && death_local_punch_t > 0) {
                death_begin_remote(slot);
            } else if (slot >= 0) {
                death_kill_instant(DEATH_ACTOR_REMOTE, slot, 1);
            } else {
                finish_game(1);
            }
        }
        return;
    }
    foes_gone_t = 0;
    alone_t = alone_t + dt;
    if (alone_t >= alone_wait_time) {
        alone_t = 0;
        ds_log("online: alone in room for %g s, back to room list", alone_wait_time);
        start_transition(ST_ROOMS);
    }
}

static void draw_alone_wait(void) {
    if (online_ready == 0 || finished != 0 || alone_t <= 0) {
        return;
    }
    if (count_living_remotes() > 0) {
        return;
    }
    double left = alone_wait_time - alone_t;
    if (left < 0) {
        left = 0;
    }
    const char *s = ds_concat(ds_concat(language == 1 ? "Ожидание игроков: " : "Waiting for players: ",
                                        ds_num_to_string((double)(int)(left + 0.999))),
                              language == 1 ? " с" : " s");
    ctext_scaled(s, back_y + btn_h + 44, RGB(255,255,255), 0.6);
}

static void push_self(void) {
    if (net_slot() < 0) {
        return;
    }
    double alive = player->hp <= 0 ? 0 : 1;
    progress_push_to_net();
    net_publish_block(player_block);
    net_publish_codecracker_super((codecracker_super_t > 0 || astra_parry_active() == 1 ||
                                   (player_class == CLASS_RUBY && ruby_stone_t > 0)) ? 1 : 0);
    net_publish_punch(punch->x / battle_world_w(), punch->y / battle_world_h(), punch->dx, punch->dy, punch->shot);
    if (player_class == CLASS_EBUC || player_class == CLASS_IZUM) {
        /* Borrowed turrets are synced shields. */
        double x1 = 0, y1 = 0, h1 = 0;
        double x2 = 0, y2 = 0, h2 = 0;
        double x3 = 0, y3 = 0, h3 = 0;
        if (turret_alive(0) == 1) {
            x1 = arr_get(turret_x, 0) / battle_world_w();
            y1 = arr_get(turret_y, 0) / battle_world_h();
            h1 = arr_get(turret_hp, 0);
        }
        if (turret_alive(1) == 1) {
            x2 = arr_get(turret_x, 1) / battle_world_w();
            y2 = arr_get(turret_y, 1) / battle_world_h();
            h2 = arr_get(turret_hp, 1);
        }
        if (turret_alive(2) == 1) {
            x3 = arr_get(turret_x, 2) / battle_world_w();
            y3 = arr_get(turret_y, 2) / battle_world_h();
            h3 = arr_get(turret_hp, 2);
        }
        net_publish_turrets(x1, y1, h1, x2, y2, h2, x3, y3, h3, turret_count_alive());
        if (universe_active == 1) {
            net_publish_universe(universe_x / battle_world_w(), universe_y / battle_world_h(), universe_id);
        } else {
            net_publish_universe(0, 0, 0);
        }
    }
    push_astra_grab();
    if (player_class == CLASS_AZUM || player_class == CLASS_IZUM) {
        if (dash_active == 1 && dash_windup_t <= 0 && dash_pub == 0) {
            net_publish_dash(dash_x0 / battle_world_w(), dash_y0 / battle_world_h(), dash_dx, dash_dy, dash_seq);
            dash_pub = 1;
        } else if (dash_active == 0 && dash_pub == 1) {
            net_publish_dash(0, 0, 0, 0, 0);
            dash_pub = 0;
        }
    }
    if (player_class == CLASS_SANTA) {
        if (santa_back_active && quick_dash_t > 0 && dash_pub == 0) {
            net_publish_dash(dash_x0 / battle_world_w(), dash_y0 / battle_world_h(), dash_dx, dash_dy, dash_seq);
            dash_pub = 1;
        } else if ((!santa_back_active || quick_dash_t <= 0) && dash_pub == 1) {
            net_publish_dash(0, 0, 0, 0, 0);
            dash_pub = 0;
        }
    }
    net_publish(player->x / battle_world_w(), player->y / battle_world_h(), player->angle, player->hp, alive);
}

static void update_online(void) {
    /* The shared death animation owns the frame while it runs: every other
     * combat system stays frozen until the collapse delivers the result. */
    if (death_active() == 1) {
        death_update();
        return;
    }
    if (finished != 0) {
        tick_alert_hold();
        return;
    }
    ice_push_point(&player->x, &player->y, fmax(player_half(), player->size));
    check_meet_eax229();
    if (net_banned() == 1) {
        banned_msg = tr_banned();
        start_transition(0);
        return;
    }
    if (hack_cinematic_lock() == 1) {
        update_event();
        drop_joy();
        player_block = 0;
        quick_dash_t = 0;
        quick_dash_boost_t = 0;
        blk_id = -1;
        if (punch) {
            punch->active = 0;
        }
        return;
    }
    tick_alert_hold();
    update_banner();
    tick_revive();
    tick_freeze();
    tick_player_stun();
    tick_player_poison();
    tick_turrets();
    tick_universe();
    tick_astra();
    tick_status_fades();
    tick_hurt_fades();
    if (net_slot() >= 0) {
        if (online_ready == 0) {
            place_online();
        }
        read_remotes();
        smooth_remotes();
    }
    ice_push_point(&player->x, &player->y, fmax(player_half(), player->size));
    if (battle_intro_tick() == 1) {
        battle_intro_hold();
        if (net_slot() >= 0) {
            push_self();
        }
        return;
    }
    tick_remote_punches();
    tick_hitbox_fades();
    update_aim();
    ball_online_tick();
    christmas_tick();
    if (finished != 0) {
        return;
    }
    if (player->hp <= 0) {
        if (try_revive() == 0) {
            death_resolve_player();
            return;
        }
    }
    move_player();
    /* Remote fighters are non-solid. */
    ice_tick();
    ice_push_point(&player->x, &player->y, fmax(player_half(), player->size));
    tick_dash();
    tick_quick_dash();
    punch_left = tick_down(punch_left);
    follow_punch();
    death_track_online_local_punch();
    if (punch->active == 1 && punch_left <= 0) {
        punch->active = 0;
        punch_lunge_left = 0;
        punch_lunge_total = 0;
    }
    super_cd = tick_down(super_cd);
    if (admin_cheat_nocd() == 1) {
        super_cd = 0;
    }
    tick_second_super();
    boom_t = tick_down(boom_t);
    update_dust();
    update_gift();
    flush_queued_action();
    if (finished != 0) {
        return;
    }
    if (net_slot() >= 0) {
        codecracker_tick_online();
        if (finished != 0) {
            return;
        }
        update_remote_punches();
        update_remote_thuds();
        update_remote_snow();
        update_remote_dashes();
        update_remote_grabs();
        if (finished != 0) {
            return;
        }
        update_remote_station();
        update_remote_universe();
        check_online_finish();
        push_self();
    }
    update_event();
    chat_bubbles_watch();
    chat_update();
}
