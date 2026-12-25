#define ENEMY_ATTACK_WINDUP_MIN 0.18
#define ENEMY_ATTACK_WINDUP_MAX 0.45
#define ENEMY_PLAN_CIRCLE 0
#define ENEMY_PLAN_PRESSURE 1
#define ENEMY_PLAN_RESET 2
#define ENEMY_PLAN_INTERVAL_MIN 0.12
#define ENEMY_PLAN_INTERVAL_MAX 0.18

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

/* Return the target in the current punch lane, but reject a swing that would
 * only hit an ice block.  The target id matches punch_resolve_target(). */
static double enemy_attack_lane_target(double angle) {
    double dx = cos(angle);
    double dy = sin(angle);
    double target = punch_resolve_target(enemy->x, enemy->y, dx, dy, enemy_punch_reach, enemy_punch_width);
    if (target == 0) {
        if (ice_blocks_punch(enemy->x, enemy->y, dx, dy, enemy_punch_reach, enemy_punch_width,
                             player->x, player->y) == 1) {
            return -1;
        }
    } else if (target >= 1 && target <= turret_max) {
        if (ice_blocks_punch(enemy->x, enemy->y, dx, dy, enemy_punch_reach, enemy_punch_width,
                             arr_get(turret_x, target - 1), arr_get(turret_y, target - 1)) == 1) {
            return -1;
        }
    }
    return target;
}

static double enemy_observed_punch_threat(void) {
    if (punch == NULL || punch->active == 0 || punch_left <= 0) {
        return 0;
    }
    if (enemy->player_attack_age + 1e-9 < enemy->react) {
        return 0;
    }
    return enemy_in_danger();
}

/* A normal punch hits immediately but its animation lasts longer than the
 * old punish threshold. Recognise its visible follow-through rather than
 * waiting for a cooldown window which ordinary punches never have. */
static double enemy_counter_window(void) {
    if (enemy_free_window() == 1) return 1;
    return (enemy_class == CLASS_ORDINARY || (class_is_astra(enemy_class) == 1 && player_class == CLASS_AZUM)) &&
           punch != NULL && punch->active == 1 &&
           enemy->player_attack_seen == 1 && enemy->player_attack_age >= enemy->react && punch_left > 0 &&
           punch_cd > 0 && enemy_in_danger() == 0;
}

/* Maintain a short-lived tactical model of the player.  It records attacks
 * after they happen, measures approach/retreat from observed velocity, and
 * chooses one of three intentions.  No HP, damage, speed or cooldown value is
 * changed here: the improvement is decision quality only. */
static void enemy_tactics_tick(double d, double reach) {
    if (enemy->attack_clock >= 0) {
        enemy->attack_clock += clamp(dt, 0, 0.1);
        if (enemy->attack_clock > 2.5) {
            enemy->attack_clock = -1;
            enemy->attack_samples = 0;
        }
    }
    if (punch != NULL && punch->active == 1 && punch_left > 0) {
        if (enemy->player_attack_seen == 0) {
            /* Learn only intervals between observed swings, never future input. */
            if (enemy->attack_clock >= 0.20 && enemy->attack_clock <= 2.0) {
                enemy->attack_interval = enemy->attack_samples > 0
                    ? lerp(enemy->attack_interval, enemy->attack_clock, 0.5) : enemy->attack_clock;
                enemy->attack_samples = fmin(enemy->attack_samples + 1, 4);
            } else if (enemy->attack_clock >= 0) {
                enemy->attack_samples = 0;
            }
            enemy->attack_clock = 0;
            enemy->attack_prediction_used = 0;
            enemy->player_attack_seen = 1;
            enemy->player_attack_age = 0;
            enemy->react = enemy_human_react_min + (rand() % 100) / 100.0 *
                               (enemy_human_react_max - enemy_human_react_min);
            enemy->attack_pressure = clamp(enemy->attack_pressure + 1, 0, 3);
        } else {
            enemy->player_attack_age = enemy->player_attack_age + dt;
        }
    } else {
        enemy->player_attack_seen = 0;
        enemy->player_attack_age = 0;
    }
    enemy->attack_pressure = fmax(0, enemy->attack_pressure - dt * 0.42);
    enemy->plan_time = tick_down(enemy->plan_time);
    if (enemy->plan_time > 0) {
        return;
    }

    double rx = enemy->x - player->x;
    double ry = enemy->y - player->y;
    double approach = d > 1 ? (enemy->pvx * rx + enemy->pvy * ry) / d : 0;
    double vulnerable = player_stun > 0 || player_freeze > 0 || player_santa_slow > 0 || enemy_counter_window() == 1;
    double threatened = enemy_observed_punch_threat();

    if (vulnerable == 1 || approach < -70) {
        enemy->plan = ENEMY_PLAN_PRESSURE;
    } else if (threatened == 1 || codecracker_super_active() == 1 ||
               (enemy->cooldown > 0 && d < reach * 1.05) ||
               (approach > 80 && d < reach * 1.35) || enemy->attack_pressure >= 2.25) {
        enemy->plan = ENEMY_PLAN_RESET;
    } else {
        enemy->plan = ENEMY_PLAN_CIRCLE;
    }
    enemy->plan_time = ENEMY_PLAN_INTERVAL_MIN + (rand() % 100) / 100.0 *
                       (ENEMY_PLAN_INTERVAL_MAX - ENEMY_PLAN_INTERVAL_MIN);
}

static double enemy_tactical_distance(double reach) {
    if (enemy->plan == ENEMY_PLAN_PRESSURE) {
        return reach * 0.52;
    }
    if (enemy->plan == ENEMY_PLAN_RESET) {
        return reach * 1.18;
    }
    return reach * 0.78;
}

static double start_enemy_attack(void) {
    /* Astra has the same ordinary punch as the player. Preserve the shield
     * and its unlocked counter window instead of attacking through either. */
    if (class_is_astra(enemy_class) == 1 &&
        (egrab_parry_t > 0 || egrab_unlock_t > 0 || egrab_ready_t > 0 || egrab_state != 0)) {
        return 0;
    }
    enemy_predict(enemy_lead);
    double ta = atan2(aim_ty - enemy->y, aim_tx - enemy->x);
    double err = (rand() % 100 - 50) / 100.0 * enemy_human_wobble * pi / 180;
    if (rand() % 100 < enemy_human_miss * 100) {
        err = err + (rand() % 100 - 50) / 100.0 * 0.35;
    }
    enemy->aim_err = err;
    if (enemy_attack_lane_target(ta + err) < 0) {
        return 0;
    }
    double turn = fabs(enemy_angle_delta(ta + err, enemy->angle));
    double speed = enemy_attack_turn_speed > 0 ? enemy_attack_turn_speed : 1;
    enemy->state = 5; /* visible turning windup before the punch */
    enemy->state_time = clamp(turn / speed, ENEMY_ATTACK_WINDUP_MIN, ENEMY_ATTACK_WINDUP_MAX);
    enemy->hit = 0;
    return 1;
}

static void enemy_face_angle(double ta) {
    double da = enemy_angle_delta(ta, enemy->angle);
    double step = enemy_attack_turn_speed * dt;
    enemy->angle = enemy->angle + clamp(da, 0 - step, step);
}

static void enemy_face_player(void) {
    enemy_predict(enemy_lead);
    enemy_face_angle(atan2(aim_ty - enemy->y, aim_tx - enemy->x));
}

static void enemy_face_attack(void) {
    enemy_predict(enemy_lead);
    enemy_face_angle(atan2(aim_ty - enemy->y, aim_tx - enemy->x) + enemy->aim_err);
}

static void enemy_engage(double desired) {
    double dx = aim_tx - enemy->x;
    double dy = aim_ty - enemy->y;
    double d = sqrt(dx * dx + dy * dy);
    if (d < 1) {
        d = 1;
    }
    double radial = clamp((d - desired) * enemy_close_gain, -bot_speed, bot_speed);
    double orbit = bot_strafe_speed * enemy->strafe * 0.5;
    /* Against repeated aimed punches, approach off-axis rather than walking
     * directly into the next hit. Keep the same maximum movement speed. */
    double toward_enemy = ((enemy->x - player->x) * cos(player->angle) +
                           (enemy->y - player->y) * sin(player->angle)) / d;
    if (enemy_class == CLASS_ORDINARY && enemy->attack_pressure >= 1.0 &&
        toward_enemy > 0.65 && d < 175 && punch_cd < 0.10 && enemy_counter_window() == 0) {
        radial = fmin(radial, 0);
        orbit = bot_speed * enemy->strafe;
    }
    if (d > desired + 110) {
        orbit = orbit * 0.4;
    }
    double vx = dx / d * radial - dy / d * orbit;
    double vy = dy / d * radial + dx / d * orbit;

    /* Blend toward open arena space before speed limiting.  This prevents a
     * tactically retreating bot from grinding against a wall or corner. */
    double edge = enemy->size + 95;
    if (enemy->x < edge) {
        vx = vx + bot_speed * (edge - enemy->x) / edge;
    } else if (enemy->x > battle_world_w() - edge) {
        vx = vx - bot_speed * (enemy->x - (battle_world_w() - edge)) / edge;
    }
    if (enemy->y < edge) {
        vy = vy + bot_speed * (edge - enemy->y) / edge;
    } else if (enemy->y > battle_world_h() - edge) {
        vy = vy - bot_speed * (enemy->y - (battle_world_h() - edge)) / edge;
    }

    double cap = bot_speed * enemy->speed_var;
    double sp = sqrt(vx * vx + vy * vy);
    if (sp > cap && sp > 0.001) {
        vx = vx / sp * cap;
        vy = vy / sp * cap;
    }
    double ms = clamp(dt * enemy_move_smooth, 0, 1);
    enemy->svx = lerp(enemy->svx, vx, ms);
    enemy->svy = lerp(enemy->svy, vy, ms);
    enemy_move(enemy->svx, enemy->svy);
}

static double enemy_anticipates_punch(double d, double reach) {
    if (enemy->attack_samples < 1 || enemy->attack_prediction_used || enemy->attack_clock < 0 ||
        (punch != NULL && punch->active == 1) || player_stun > 0 || player_freeze > 0 ||
        d < 1 || d > reach * 1.35 ||
        enemy->attack_clock < enemy->attack_interval - 0.10 ||
        enemy->attack_clock > enemy->attack_interval + 0.12)
        return 0;
    double fx = cos(player->angle), fy = sin(player->angle);
    double ahead = ((enemy->x - player->x) * fx + (enemy->y - player->y) * fy) / d;
    if (ahead < 0.85 || ice_segment_hits(player->x, player->y, enemy->x, enemy->y, 0) == 1)
        return 0;
    return 1;
}

static void enemy_begin_dodge(double threat_x, double threat_y) {
    enemy_pick_evade_dir(threat_x, threat_y, &enemy->dodge_x, &enemy->dodge_y);
    double cross = threat_x * enemy->dodge_y - threat_y * enemy->dodge_x;
    enemy->strafe = cross >= 0 ? 1 : -1;
    enemy->state = 4;
    enemy->state_time = DODGE_TIME;
    enemy->dodge_cd = DODGE_COOLDOWN;
    /* Same brief immunity as the player's dodge, without shortening a
     * separate revive protection that is already running. */
    enemy_revive_prot = fmax(enemy_revive_prot, DODGE_TIME);
    enemy_ice_reset();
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
    /* Keep observing the player's attack rhythm during recoil or stun.
     * Movement/attacks still remain disabled until those effects expire. */
    double dx = player->x - enemy->x;
    double dy = player->y - enemy->y;
    double d = sqrt(dx * dx + dy * dy);
    if (d < 1) d = 1;
    double pr = player_half();
    double reach = punch_forward_offset + enemy_punch_reach + pr;
    enemy_tactics_tick(d, reach);
    if (enemy->stun > 0) {
        enemy_ice_reset();
        enemy->stun = tick_down(enemy->stun);
        return;
    }
    if (punch_enemy_push_left > 0) {
        /* Recoil still moves the enemy, but like the player it may wind up
         * and punch during that displacement. It cannot walk or dodge. */
        enemy_ice_reset();
        enemy->svx = 0;
        enemy->svy = 0;
        if (enemy->state == 0 && enemy->cooldown <= 0 && d <= reach &&
            astra_parry_active() == 0) (void)start_enemy_attack();
        if (enemy->state != 2 && enemy->state != 5) return;
    }
    if (enemy_tick_class_abilities() == 1) {
        return;
    }
    /* A committed swing cannot be cancelled, but the bot can react during
     * the visible windup or recovery instead of standing in a known threat. */
    if ((enemy->state == 5 || enemy->state == 3) && punch_enemy_push_left <= 0 &&
        enemy->freeze <= 0 && enemy->dodge_cd <= 0) {
        double tx = 0, ty = 0;
        double projectile = enemy_threat_vector(&tx, &ty);
        double observed = enemy_observed_punch_threat();
        double predicted = enemy_anticipates_punch(d, reach);
        if (projectile == 1 || observed == 1 || predicted == 1) {
            if (predicted == 1 && projectile == 0 && observed == 0) enemy->attack_prediction_used = 1;
            enemy_begin_dodge(projectile == 1 ? tx : cos(player->angle),
                              projectile == 1 ? ty : sin(player->angle));
            return;
        }
    }
    if (enemy->state == 5) {
        /* Maintain the attack lane during the readable windup instead of
         * standing still while a retreating target walks out of reach. */
        if (punch_enemy_push_left <= 0) {
            if (enemy_class == CLASS_ORDINARY || (class_is_astra(enemy_class) == 1 && player_class == CLASS_AZUM)) {
                enemy_predict(enemy_lead);
                enemy_engage(reach * 0.66);
            } else {
                enemy_ice_coast();
            }
        }
        enemy_face_attack();
        enemy->state_time = enemy->state_time - dt;
        if (enemy->state_time <= 0) {
            /* Re-evaluate after the visible windup.  A player who moved out of
             * the lane made the bot abort; it does not punch empty space. */
            if (enemy_attack_lane_target(enemy->angle) < 0) {
                enemy->state = 0;
                enemy->state_time = 0;
                enemy->hit = 0;
                enemy->think = enemy_think_min;
                return;
            }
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
        if (punch_enemy_push_left <= 0) enemy_ice_coast();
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
                    double hp_before = player->hp;
                    death_punch_context = 1;
                    double hit_dead = take_damage_at(enemy_class_punch_damage_for(enemy_class, enemy_level),
                                                     enemy->x, enemy->y);
                    death_punch_context = 0;
                    /* Same ordinary/Azum on-hit recovery as a player at that
                     * level, only after damage actually reaches the target. */
                    if (player->hp < hp_before && enemy->hp > 0) {
                        double heal = enemy_class == CLASS_ORDINARY
                            ? (enemy_level >= 3 ? ordinary_attack_heal : 0.12)
                            : (enemy_class == CLASS_AZUM && enemy_level >= 3 ? azum_attack_heal : 0);
                        enemy->hp = clamp(enemy->hp + heal, 0, enemy->max_hp);
                    }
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
        if (enemy_counter_window() == 0 && d < reach * 0.85) {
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
        double step = fmin(fmax(dt, 0), enemy->state_time);
        /* Commit to a swept dodge, at the same speed and duration as the
         * player. It must not tunnel through ice or normal-theme walls. */
        enemy->mvx = enemy->dodge_x * quick_dash_speed;
        enemy->mvy = enemy->dodge_y * quick_dash_speed;
        ice_move_enemy_body(&enemy->x, &enemy->y, enemy_half(),
                            enemy->x + enemy->mvx * step, enemy->y + enemy->mvy * step);
        hack_button_push(&enemy->x, &enemy->y, enemy_half());
        ice_push_point(&enemy->x, &enemy->y, enemy_half());
        enemy->x = clamp(enemy->x, enemy->size, battle_world_w() - enemy->size);
        enemy->y = clamp(enemy->y, enemy->size, battle_world_h() - enemy->size);
        tick_enemy_dust(enemy->mvx, enemy->mvy);
        enemy->state_time -= step;
        if (enemy->state_time <= 0.000001) {
            enemy->state_time = 0;
            enemy->state = 0;
            enemy->think = 0.04;
            /* Counter from the end of a dodge when genuinely in range;
             * never reset the punch cooldown or attack into Astra's parry. */
            if (enemy->cooldown <= 0 && astra_parry_active() == 0 &&
                dist(enemy->x, enemy->y, player->x, player->y) <= reach &&
                revive_prot <= 0 && start_enemy_attack() == 1) return;
        }
        return;
    }
    double threat_dx = 0, threat_dy = 0;
    double has_threat = enemy_threat_vector(&threat_dx, &threat_dy);
    double observed_punch = enemy_observed_punch_threat();
    if (enemy->freeze <= 0 && enemy->dodge_cd <= 0 && (has_threat == 1 || observed_punch == 1)) {
        double ref_x = has_threat == 1 ? threat_dx : cos(player->angle);
        double ref_y = has_threat == 1 ? threat_dy : sin(player->angle);
        enemy_begin_dodge(ref_x, ref_y);
        return;
    }
    /* Extrapolate a learned rhythm only after at least two observed swings.
     * This is fallible: players can pause, turn, or change timing. */
    if (enemy_anticipates_punch(d, reach) == 1 && enemy->freeze <= 0 && enemy->dodge_cd <= 0) {
        enemy->attack_prediction_used = 1;
        enemy_begin_dodge(cos(player->angle), sin(player->angle));
        return;
    }
    /* Respect Astra's purple parry shield every time: orbit and wait for the
     * real punish window instead of donating a guaranteed counter-strike. */
    if (astra_parry_active() == 1) {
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
    if (enemy_counter_window() == 1) {
        enemy->think = 0;
        if (enemy->cooldown <= 0 && (d <= reach || enemy_would_hit() == 1)) {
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
        if (start_enemy_attack() == 1) {
            return;
        }
    }
    if (enemy->think > 0) {
        enemy->think = enemy->think - dt;
    }
    if (enemy->flank <= 0) {
        enemy_pick_flank();
        enemy->flank = enemy_flank_time;
    }
    double desired = enemy_tactical_distance(reach);
    if (d < enemy_min_distance * 0.75) {
        desired = fmax(desired, enemy_min_distance * 0.75);
    }
    enemy_predict(enemy_lead);
    enemy_engage(desired);
    if (d <= reach) {
        enemy_face_player();
    } else {
        enemy_face_motion();
    }
}
