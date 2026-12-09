/* Astra purple parry shield and stun counter-strike. */

#define ASTRA_PARRY_TIME 0.7
#define ASTRA_STRIKE_UNLOCK_DELAY 0.42
#define ASTRA_STRIKE_WINDOW 0.85
#define ASTRA_GRAB_WINDOW ASTRA_STRIKE_WINDOW

static double astra_zone_reach(double lv) {
    if (lv >= 2) {
        return astra_grab_reach * (1 + astra_level_zone_bonus);
    }
    return astra_grab_reach;
}

static double astra_zone_width(double lv) {
    if (lv >= 2) {
        return astra_grab_width * (1 + astra_level_zone_bonus);
    }
    return astra_grab_width;
}

static double astra_cd_for(double lv) {
    double c = astra_grab_cd;
    if (lv >= 1) {
        c = c - astra_level_cd_bonus;
    }
    if (c < 1) {
        c = 1;
    }
    return c;
}

static void astra_swing_now(void) { astra_punch_t = fmax(punch_time, ASTRA_STRIKE_TIME); }

static void tick_astra_poses(void) {
    astra_punch_t = tick_down(astra_punch_t);
    /* A hit can resolve earlier in this same update (turrets/universe run
     * before tick_astra). Keep the event visible for that render instead of
     * consuming its first frame before drawing. */
    if (astra_parry_hit_fresh == 1) {
        astra_parry_hit_fresh = 0;
    } else {
        astra_parry_hit_t = tick_down(astra_parry_hit_t);
    }
    egrab_punch_t = tick_down(egrab_punch_t);
    double s = 0;
    while (s < max_players) {
        arr_set(rgrab_punch_t, s, tick_down(arr_get(rgrab_punch_t, s)));
        s = s + 1;
    }
}

static void tick_grab_quiet(void) {
    player_grab_quiet = tick_down(player_grab_quiet);
    enemy_grab_quiet = tick_down(enemy_grab_quiet);
}

static double astra_zone_hits_enemy(double gx, double gy, double gdx, double gdy, double lv) {
    if (target_is_forward(gx, gy, gdx, gdy, enemy->x, enemy->y) == 0) {
        return 0;
    }
    return strip_hits_enemy(gx, gy, gdx, gdy, astra_grab_forward_offset,
                            astra_grab_forward_offset + astra_zone_reach(lv), astra_zone_width(lv) / 2);
}

static double astra_locked(void) {
    if (astra_state != 1) {
        return 0;
    }
    return class_is_astra(player_class) == 1 || player_class == CLASS_IZUM ? 1 : 0;
}

static double astra_parry_active(void) {
    if ((class_is_astra(player_class) == 1 || izum_borrowed_shield_active() == 1) && astra_parry_t > 0) {
        return 1;
    }
    return 0;
}

/* A normal punch is mutually exclusive with Astra's block. Clear the actual
 * parry state—not only render priority—so the block pose cannot return after
 * the short punch animation or remain published to online opponents. */
static void astra_cancel_parry_for_punch(void) {
    double had_parry;
    if (class_is_astra(player_class) == 0) {
        return;
    }
    had_parry = astra_parry_t > 0;
    astra_parry_t = 0;
    astra_parry_blocked = 0;
    astra_parry_hit_t = 0;
    astra_parry_hit_fresh = 0;
    if (had_parry == 1 && astra_strike_unlock_t <= 0 && astra_grab_ready_t <= 0 && astra_state == 0) {
        astra_cd = fmax(astra_cd, astra_grab_miss_cd);
    }
}

static void start_astra_parry_now(void) {
    astra_parry_t = ASTRA_PARRY_TIME;
    astra_parry_blocked = 0;
    astra_strike_unlock_t = 0;
    astra_grab_ready_t = 0;
    player_freeze = 0;
    queued_super = 0;
    ability_snd(SHIELD_SOUND);
    ds_log("astra purple shield cast");
}

static void astra_on_parry_block(void) {
    astra_parry_blocked = 1;
    /* Astra returns to her ordinary pose after the block. The hit pose is
     * reserved for the counterattack input in start_grab_now(). */
    if (class_is_astra(player_class) == 1) {
        astra_parry_hit_t = 0;
        astra_parry_hit_fresh = 0;
    } else {
        /* Preserve the borrowed shield's existing block feedback. */
        astra_parry_hit_t = fmax(0.75, ASTRA_STRIKE_TIME);
        astra_parry_hit_fresh = 1;
    }
    block_success_t = 0.75;
    if (astra_grab_ready_t > 0) {
        astra_grab_ready_t = ASTRA_STRIKE_WINDOW;
    } else if (astra_strike_unlock_t <= 0) {
        astra_strike_unlock_t = ASTRA_STRIKE_UNLOCK_DELAY;
    }
    ds_log("astra parry unlocked strike");
}

static double player_grabbed(void) { return pgrab_active; }

static void start_grab_now(void) {
    /* Keep the ordinary post-block pose until this input, then show the
     * skin-specific counterattack sprite immediately. */
    astra_parry_hit_t = fmax(0.75, ASTRA_STRIKE_TIME);
    astra_parry_hit_fresh = 1;
    /* Trigger pullback followed by forward counter-dash. */
    astra_parry_t = 0;
    astra_parry_blocked = 0;
    astra_strike_unlock_t = 0;
    astra_grab_ready_t = 0;
    astra_x = player->x;
    astra_y = player->y;
    astra_dx = cos(player->angle);
    astra_dy = sin(player->angle);
    astra_ability_lunge_start();
    astra_state = 1;
    astra_t = 0;
    astra_hits_done = 0;
    astra_caught = 0;
    astra_box_a = 0;
    astra_swing_now();
    ability_snd(STRIKE_SOUND);
    astra_seq = astra_seq + 1;
    astra_pub = 0;
    queued_super = 0;
    punch->active = 0;
    punch->hit = 0;
    punch_left = 0;
    ds_log("astra strike cast");
}

static void astra_release(double landed) {
    astra_state = 0;
    astra_t = 0;
    astra_caught = 0;
    astra_hits_done = 0;
    if (finished != 0 || player->hp <= 0) {
        astra_punch_t = 0;
    }
    if (admin_cheat_nocd() == 1) {
        astra_cd = 0;
    } else if (landed == 1) {
        astra_cd = astra_cd_for(player_level);
    } else {
        astra_cd = astra_grab_miss_cd;
    }
}

static void tick_player_throw(void) {
    if (pthrow_t <= 0) {
        return;
    }
    double step = dt;
    if (step > pthrow_t) {
        step = pthrow_t;
    }
    ice_move_body(&player->x, &player->y, player_half(), player->x + pthrow_dx * pthrow_speed * step,
                  player->y + pthrow_dy * pthrow_speed * step);
    player->x = clamp(player->x, player->size, battle_world_w() - player->size);
    player->y = clamp(player->y, player->size, battle_world_h() - player->size);
    pthrow_t = tick_down(pthrow_t);
}

static void tick_enemy_throw(void) {
    if (enemy_throw_t <= 0) {
        return;
    }
    double m = enemy->size;
    double step = dt;
    if (step > enemy_throw_t) {
        step = enemy_throw_t;
    }
    ice_move_enemy_body(&enemy->x, &enemy->y, enemy_half(), enemy->x + enemy_throw_dx * enemy_throw_speed * step,
                        enemy->y + enemy_throw_dy * enemy_throw_speed * step);
    enemy->x = clamp(enemy->x, m, battle_world_w() - m);
    enemy->y = clamp(enemy->y, m, battle_world_h() - m);
    enemy_throw_t = tick_down(enemy_throw_t);
}

static double astra_strike_hit_check(double step_back) {
    double f0 = astra_grab_forward_offset - step_back;
    double f1 = astra_grab_forward_offset + astra_zone_reach(player_level);
    double hw = astra_zone_width(player_level) / 2;
    if (game_state == ST_ONLINE) {
        double s = 0;
        while (s < max_players) {
            double b = s * remote_fields;
            if (s != net_slot() && arr_get(remotes, b + 5) == 1) {
                double tx = arr_get(remotes, b + 1);
                double ty = arr_get(remotes, b + 2);
                if (strip_hits_box(astra_x, astra_y, astra_dx, astra_dy, f0, f1, hw, tx, ty, arr_get(remotes, b + 3),
                                   player_half()) == 1) {
                    astra_caught = 1;
                    astra_hits_done = 1;
                    astra_box_a = 1;
                    ds_log("astra strike hit slot %g", s);
                    return 0;
                }
            }
            s = s + 1;
        }
        return 0;
    }
    double turret_target = enemy_punch_turret_target(astra_x, astra_y, astra_dx, astra_dy);
    if (turret_target >= 1) {
        astra_caught = 1;
        astra_hits_done = 1;
        astra_box_a = 1;
        if (ice_blocks_punch(astra_x, astra_y, astra_dx, astra_dy, astra_zone_reach(player_level),
                             astra_zone_width(player_level), arr_get(enemy_turret_x, turret_target - 1),
                             arr_get(enemy_turret_y, turret_target - 1)) == 1) {
            ds_log("Astra turret strike blocked by ice");
        } else {
            enemy_damage_turret(turret_target - 1, player_astra_strike_damage_for(player_level));
            if (revive_prot <= 0) {
                if (take_damage(turret_counter_damage * enemy_damage_mult_for(enemy_class)) == 1) {
                    return 1;
                }
            }
        }
        return 0;
    }
    if (enemy->hp <= 0 || enemy_revive_prot > 0) {
        return 0;
    }
    if (strip_hits_enemy(astra_x, astra_y, astra_dx, astra_dy, f0, f1, hw) == 1) {
        astra_caught = 1;
        astra_hits_done = 1;
        astra_box_a = 1;
        if (ice_blocks_punch(astra_x, astra_y, astra_dx, astra_dy, astra_zone_reach(player_level),
                             astra_zone_width(player_level), enemy->x, enemy->y) == 1) {
            ds_log("Astra strike blocked by ice");
            return 0;
        }
        stun_enemy(astra_strike_stun_for(player_level));
        ds_log("astra strike stunned bot");
        return enemy_apply_damage_at(player_astra_strike_damage_for(player_level), player->x, player->y);
    }
    return 0;
}

static void tick_astra(void) {
    astra_cd = tick_down(astra_cd);
    if (admin_cheat_nocd() == 1) {
        astra_cd = 0;
    }
    tick_astra_poses();
    double prev_px = player->x;
    double prev_py = player->y;
    astra_ability_lunge_tick();
    tick_grab_quiet();
    if (game_state != ST_ONLINE) {
        tick_enemy_throw();
    }
    if (finished != 0 || player->hp <= 0) {
        astra_parry_t = 0;
        astra_parry_blocked = 0;
        astra_strike_unlock_t = 0;
        astra_grab_ready_t = 0;
    } else {
        double had_parry = astra_parry_t > 0;
        astra_parry_t = tick_down(astra_parry_t);
        if (had_parry == 1 && astra_parry_t <= 0) {
            if (astra_parry_blocked == 0 && astra_strike_unlock_t <= 0 && astra_grab_ready_t <= 0 && astra_state == 0) {
                astra_cd = admin_cheat_nocd() == 1 ? 0 : astra_grab_miss_cd;
            }
            astra_parry_blocked = 0;
        }
        double had_ready = astra_grab_ready_t > 0;
        astra_grab_ready_t = tick_down(astra_grab_ready_t);
        if (had_ready == 1 && astra_grab_ready_t <= 0 && astra_state == 0) {
            astra_parry_t = 0;
            astra_parry_blocked = 0;
            astra_cd = admin_cheat_nocd() == 1 ? 0 : astra_grab_miss_cd;
        }
        double had_unlock = astra_strike_unlock_t > 0;
        astra_strike_unlock_t = tick_down(astra_strike_unlock_t);
        if (had_unlock == 1 && astra_strike_unlock_t <= 0 && astra_state == 0) {
            astra_grab_ready_t = ASTRA_STRIKE_WINDOW;
        }
    }
    if (astra_state == 0) {
        return;
    }
    if (finished != 0 || player->hp <= 0) {
        astra_release(1);
        return;
    }
    astra_x = player->x;
    astra_y = player->y;
    astra_dx = cos(player->angle);
    astra_dy = sin(player->angle);
    astra_t = astra_t + dt;
    if (astra_t >= ASTRA_STRIKE_DELAY - 1e-9 && astra_caught == 0) {
        double step_back = fmax(0.0, (astra_x - prev_px) * astra_dx + (astra_y - prev_py) * astra_dy);
        if (astra_strike_hit_check(step_back) == 1) {
            astra_release(1);
            return;
        }
    }
    if (astra_t >= ASTRA_STRIKE_TIME - 1e-9) {
        astra_release(astra_caught);
    }
}
