#define ENEMY_ATTACK_WINDUP_MIN 0.18
#define ENEMY_ATTACK_WINDUP_MAX 0.45

static double enemy_angle_delta(double target, double current) {
    double da = target - current;
    if (da > pi) {
        da = da - 2 * pi;
    }
    if (da < 0 - pi) {
        da = da + 2 * pi;
    }
    return da;
}

static double enemy_can_hit_player(void) {
    double ta = atan2(player->y - enemy->y, player->x - enemy->x);
    return punch_hits_player(enemy->x, enemy->y, cos(ta), sin(ta), enemy_punch_reach, enemy_punch_width);
}

static double start_enemy_attack(void) {
    /* Bot Astra follows the same kit as the player: shield and unlocked
     * counterattack only, never the generic punch state. */
    if (class_is_astra(enemy_class) == 1) {
        return 0;
    }
    double ta = atan2(player->y - enemy->y, player->x - enemy->x);
    double err = (rand() % 100 - 50) / 100.0 * enemy_human_wobble * pi / 180;
    if (rand() % 100 < enemy_human_miss * 100) {
        err = err + (rand() % 100 - 50) / 100.0 * 0.35;
    }
    enemy->aim_err = err;
    if (enemy_can_hit_player() == 0) {
        return 0;
    }
    double turn = fabs(enemy_angle_delta(ta, enemy->angle));
    double speed = enemy_attack_turn_speed > 0 ? enemy_attack_turn_speed : 1;
    enemy->state = 5; /* visible turning windup before the punch */
    enemy->state_time = clamp(turn / speed, ENEMY_ATTACK_WINDUP_MIN, ENEMY_ATTACK_WINDUP_MAX);
    enemy->hit = 0;
    enemy->react = enemy_human_react_min + (rand() % 100) / 100.0 * (enemy_human_react_max - enemy_human_react_min);
    return 1;
}

static void enemy_face_player(void) {
    enemy_predict(enemy_lead);
    double ta = atan2(aim_ty - enemy->y, aim_tx - enemy->x);
    double da = enemy_angle_delta(ta, enemy->angle);
    double step = enemy_attack_turn_speed * dt;
    enemy->angle = enemy->angle + clamp(da, 0 - step, step);
}

static void enemy_engage(double desired) {
    double dx = aim_tx - enemy->x;
    double dy = aim_ty - enemy->y;
    double d = sqrt(dx * dx + dy * dy);
    if (d < 1) {
        d = 1;
    }
    desired = desired + (rand() % 100 - 50) / 100.0 * 18;
    double radial = clamp((d - desired) * enemy_close_gain, -bot_speed, bot_speed);
    double orbit = bot_strafe_speed * enemy->strafe * 0.5;
    if (d > desired + 110) {
        orbit = orbit * 0.4;
    }
    double vx = dx / d * radial - dy / d * orbit;
    double vy = dy / d * radial + dx / d * orbit;
    double cap = bot_speed * enemy->speed_var;
    double sp = sqrt(vx * vx + vy * vy);
    if (sp > cap && sp > 0.001) {
        vx = vx / sp * cap;
        vy = vy / sp * cap;
    }
    if (rand() % 1000 < 8) {
        vx = vx * 0.4;
        vy = vy * 0.4;
        enemy->hesit = 0.08 + (rand() % 100) / 1000.0;
    }
    if (enemy->hesit > 0) {
        enemy->hesit = enemy->hesit - dt;
        vx = vx * 0.55;
        vy = vy * 0.55;
        if (enemy->hesit < 0) {
            enemy->hesit = 0;
        }
    }
    double ms = clamp(dt * enemy_move_smooth, 0, 1);
    enemy->svx = lerp(enemy->svx, vx, ms);
    enemy->svy = lerp(enemy->svy, vy, ms);
    enemy_move(enemy->svx, enemy->svy);
}

static void update_enemy(void) {
    enemy_track_player();
    enemy->mvx = 0;
    enemy->mvy = 0;
    enemy_ice_moved = 0;
    if (solo_ice_active() == 0) {
        enemy_ice_reset();
    }
    if (enemy->freeze > 0) {
        enemy->freeze = enemy->freeze - dt;
        if (enemy->freeze < 0) {
            enemy->freeze = 0;
        }
    }
    if (enemy->cooldown > 0) {
        enemy->cooldown = enemy->cooldown - dt * enemy_freeze_factor();
        if (enemy->cooldown < 0) {
            enemy->cooldown = 0;
        }
    }
    enemy->dodge_cd = tick_down(enemy->dodge_cd);
    if (enemy->flank > 0) {
        enemy->flank = enemy->flank - dt;
    }
    enemy->react = tick_down(enemy->react);
    if (enemy->poison > 0) {
        if (enemy->poison_tick <= 0) {
            enemy->poison_tick = santa_poison_tick_interval;
        }
        enemy->poison = tick_down(enemy->poison);
        enemy->poison_tick = enemy->poison_tick - dt;
        if (enemy->poison_tick <= 0) {
            double tick_dmg = player_damage_bonus(player_santa_poison_damage_for(player_level));
            if (player_level >= 3 && enemy->poison_damage > 0) {
                tick_dmg = enemy->poison_damage;
            }
            enemy->poison = 0;
            enemy->poison_tick = 0;
            enemy->poison_damage = 0;
            if (enemy_apply_damage(tick_dmg) == 1) {
                return;
            }
        } else if (enemy->poison <= 0) {
            enemy->poison = 0;
            enemy->poison_tick = 0;
            enemy->poison_damage = 0;
        }
    }
    if (enemy->stun > 0) {
        enemy_ice_reset();
        enemy->stun = tick_down(enemy->stun);
        return;
    }
    if (punch_enemy_push_left > 0) {
        /* The eased recoil should not be cancelled by AI walking forward. */
        enemy_ice_reset();
        enemy->svx = 0;
        enemy->svy = 0;
        return;
    }
    if (enemy_tick_class_abilities() == 1) {
        return;
    }
    double dx = player->x - enemy->x;
    double dy = player->y - enemy->y;
    double d = sqrt(dx * dx + dy * dy);
    if (d < 1) {
        d = 1;
    }
    double pr = player_half();
    double reach = punch_forward_offset + enemy_punch_reach + pr;
    if (enemy->state == 5) {
        enemy_ice_coast();
        enemy_face_player();
        enemy->state_time = enemy->state_time - dt;
        if (enemy->state_time <= 0) {
            enemy->state = 2;
            enemy->state_time = enemy_punch_time;
            enemy->hit = 0;
            enemy_punch_x = enemy->x;
            enemy_punch_y = enemy->y;
            enemy_punch_dx = cos(enemy->angle);
            enemy_punch_dy = sin(enemy->angle);
        }
        return;
    }
    if (enemy->state == 2) {
        enemy_ice_coast();
        enemy_punch_x = enemy->x;
        enemy_punch_y = enemy->y;
        enemy_punch_dx = cos(enemy->angle);
        enemy_punch_dy = sin(enemy->angle);
        enemy->state_time = enemy->state_time - dt;
        if (enemy->hit == 0) {
            double target = punch_resolve_target(enemy_punch_x, enemy_punch_y, enemy_punch_dx, enemy_punch_dy,
                                                 enemy_punch_reach, enemy_punch_width);
            if (target == 0) {
                enemy->hit = 1;
                if (ice_blocks_punch(enemy_punch_x, enemy_punch_y, enemy_punch_dx, enemy_punch_dy, enemy_punch_reach,
                                     enemy_punch_width, player->x, player->y) == 1) {
                    ds_log("enemy punch blocked by ice");
                } else if (revive_prot <= 0) {
                    double parried = astra_parry_active();
                    death_punch_context = 1;
                    double hit_dead = take_damage_at(enemy_class_punch_damage_for(enemy_class, enemy_level) *
                                                         (player_class == CLASS_ORDINARY ? 0.85 : 1.0),
                                                     enemy->x, enemy->y);
                    death_punch_context = 0;
                    if (hit_dead == 0 && parried == 0) {
                        punch_knockback_player(enemy_punch_dx, enemy_punch_dy);
                    }
                    if (astra_parry_active() == 0 && enemy_class == CLASS_SANTA) {
                        if (player_poison <= 0) {
                            player_poison_tick = santa_poison_tick_interval;
                        }
                        player_poison = santa_poison_time_for(enemy_level);
                        player_poison_damage = santa_poison_damage_for(enemy_level) * enemy_damage_mult_for(enemy_class);
                    }
                    ds_log("enemy punch! hp %g", player->hp);
                    if (finished != 0 || death_active() == 1) {
                        return;
                    }
                }
            } else if (target >= 1 && target <= turret_max) {
                enemy->hit = 1;
                if (ice_blocks_punch(enemy_punch_x, enemy_punch_y, enemy_punch_dx, enemy_punch_dy, enemy_punch_reach,
                                     enemy_punch_width, arr_get(turret_x, target - 1), arr_get(turret_y, target - 1)) == 1) {
                    ds_log("enemy turret punch blocked by ice");
                } else {
                    damage_turret(target - 1, enemy_class_punch_damage_for(enemy_class, enemy_level));
                    if (enemy_apply_damage(player_damage_bonus(turret_counter_damage)) == 1) {
                        return;
                    }
                    ds_log("enemy punch! turret hp %g", arr_get(turret_hp, target - 1));
                }
            }
        }
        if (enemy->state_time <= 0) {
            enemy->state = 3;
            enemy->state_time = enemy_recovery;
            enemy->cooldown = enemy_roll_cooldown();
            enemy->think = enemy_think_min + (rand() % 100) / 100.0 * (enemy_think_max - enemy_think_min);
        }
        return;
    }
    if (enemy->state == 3) {
        enemy->state_time = enemy->state_time - dt;
        if (enemy_free_window() == 0 && d < reach * 0.85) {
            enemy_predict(0);
            enemy_engage(reach * 0.95);
        } else {
            enemy_ice_coast();
        }
        enemy_face_player();
        if (enemy->state_time <= 0) {
            enemy->state = 0;
            if (enemy->flank <= 0) {
                enemy_pick_flank();
                enemy->flank = enemy_flank_time + (rand() % 100) / 100.0 * 0.4;
            }
        }
        return;
    }
    if (enemy->state == 4) {
        enemy->state_time = enemy->state_time - dt;
        double dpx = cos(player->angle);
        double dpy = sin(player->angle);
        double tx = 0, ty = 0;
        if (enemy_threat_vector(&tx, &ty) == 1) {
            dpx = tx;
            dpy = ty;
        }
        double dodge_err = (rand() % 100 - 50) / 100.0 * 0.22;
        double dvx = -dpy * enemy->strafe * bot_dodge_speed * (0.92 + dodge_err) - dpx * bot_speed * 0.30;
        double dvy = dpx * enemy->strafe * bot_dodge_speed * (0.92 + dodge_err) - dpy * bot_speed * 0.30;
        enemy_move(dvx, dvy);
        enemy_face_motion();
        if (enemy->state_time <= 0) {
            enemy->state = 0;
            enemy->dodge_cd = enemy_dodge_cooldown + (rand() % 100) / 100.0 * 0.2;
            enemy->cooldown = 0;
            enemy->think = 0.04;
        }
        return;
    }
    double threat_dx = 0, threat_dy = 0;
    double has_threat = enemy_threat_vector(&threat_dx, &threat_dy);
    if (enemy->dodge_cd <= 0 &&
        (has_threat == 1 || (punch_left > 0 && punch_left <= punch_time - enemy->react && enemy_in_danger() == 1))) {
        if (has_threat == 1 || enemy->react <= 0) {
            if (rand() % 100 < enemy_human_dodge_fail * 100 && dash_active == 0) {
                ds_log("enemy dodge fail (human)");
            } else {
                double ref_x = has_threat == 1 ? threat_dx : cos(player->angle);
                double ref_y = has_threat == 1 ? threat_dy : sin(player->angle);
                double side = (enemy->y - player->y) * ref_x - (enemy->x - player->x) * ref_y;
                double sgn = side >= 0 ? 1 : -1;
                /* Prefer the side with more room away from arena walls. */
                double margin = enemy->size + 52;
                double x_pos = enemy->x - ref_y * sgn * 95;
                double y_pos = enemy->y + ref_x * sgn * 95;
                if (x_pos < margin || x_pos > battle_world_w() - margin ||
                    y_pos < margin || y_pos > battle_world_h() - margin) {
                    sgn = 0 - sgn;
                }
                enemy->strafe = sgn;
                enemy->state = 4;
                enemy->state_time = enemy_dodge_time + (rand() % 100 - 50) / 100.0 * 0.06;
                enemy->react =
                    enemy_human_react_min + (rand() % 100) / 100.0 * (enemy_human_react_max - enemy_human_react_min);
                return;
            }
        }
    }
    /* Respect Astra's purple parry shield so the bot baits it out instead of
     * feeding a guaranteed counter-strike every single time. */
    if (astra_parry_active() == 1 && rand() % 100 < 72) {
        enemy_predict(enemy_lead);
        enemy_engage(reach * 1.18);
        enemy_face_player();
        return;
    }
    /* Kite away from an active player CodeCracker Overclock unless we also have Overclock. */
    if (codecracker_super_active() == 1 && enemy_codecracker_overclock_active() == 0) {
        enemy_predict(enemy_lead);
        enemy_engage(reach * 1.45);
        enemy_face_motion();
        return;
    }
    if (enemy_free_window() == 1) {
        enemy->think = 0;
        if (enemy->cooldown <= 0 && (d <= reach || enemy_would_hit() == 1)) {
            if (rand() % 100 < 7) {
                enemy_pick_flank();
                enemy->flank = enemy_flank_time;
                enemy->think = 0.08;
                enemy_engage(reach * 1.1);
                enemy_face_motion();
                return;
            }
            if (start_enemy_attack() == 1) {
                return;
            }
            enemy_predict(enemy_lead);
            enemy_engage(reach * 0.52);
            enemy_face_player();
            return;
        }
        enemy_predict(enemy_lead);
        enemy_engage(reach * 0.52);
        if (d <= reach) {
            enemy_face_player();
        } else {
            enemy_face_motion();
        }
        return;
    }
    if (enemy->cooldown <= 0 && enemy->think <= 0 && (d <= reach * 0.95 || enemy_would_hit() == 1)) {
        if (enemy->react <= 0) {
            if (start_enemy_attack() == 1) {
                return;
            }
        }
    }
    if (enemy->think > 0) {
        enemy->think = enemy->think - dt;
    }
    if (enemy->flank <= 0) {
        enemy_pick_flank();
        enemy->flank = enemy_flank_time;
    }
    double desired = reach * 0.62;
    if (d < enemy_min_distance * 0.75) {
        desired = enemy_min_distance * 0.75;
    }
    enemy_predict(enemy_lead);
    enemy_engage(desired);
    if (d <= reach) {
        enemy_face_player();
    } else {
        enemy_face_motion();
    }
}
