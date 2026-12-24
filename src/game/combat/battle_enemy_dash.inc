static void enemy_start_dash(void) {
    double d = dist(enemy->x, enemy->y, player->x, player->y);
    double lead = clamp(d / azum_dash_speed, 0, 0.28);
    double tx = clamp(player->x + enemy->pvx * lead, player->size, battle_world_w() - player->size);
    double ty = clamp(player->y + enemy->pvy * lead, player->size, battle_world_h() - player->size);
    double a = atan2(ty - enemy->y, tx - enemy->x);
    enemy_dash_dx = cos(a);
    enemy_dash_dy = sin(a);
    enemy_dash_x0 = enemy->x;
    enemy_dash_y0 = enemy->y;
    enemy_dash_travel = 0;
    enemy_dash_active = 1;
    enemy_dash_windup_t = azum_dash_delay;
    enemy_dash_t = azum_dash_time;
    enemy_dash_hit = 0;
    enemy_dash_cd = enemy_dash_cd_time;
    enemy->angle = a;
    dash_snd();
    ds_log("enemy dash started");
}

static void tick_enemy_dash(void) {
    enemy_dash_cd = tick_down(enemy_dash_cd);
    if (enemy_dash_active == 0) {
        return;
    }
    if (finished != 0) {
        enemy_dash_active = 0;
        enemy_dash_windup_t = 0;
        return;
    }
    if (enemy_dash_windup_t > 0) {
        if (enemy->stun > 0) {
            enemy_dash_windup_t = 0;
            enemy_dash_t = 0;
            enemy_dash_active = 0;
            enemy_dash_hit = 0;
            return;
        }
        enemy_dash_windup_t = tick_down(enemy_dash_windup_t);
        enemy_dash_x0 = enemy->x;
        enemy_dash_y0 = enemy->y;
        enemy_dash_travel = 0;
        return;
    }
    if (enemy->stun > 0) {
        enemy_dash_t = enemy_dash_t - dt;
        if (enemy_dash_t <= 0) {
            enemy_dash_t = 0;
            enemy_dash_active = 0;
            enemy_dash_hit = 0;
        }
        return;
    }
    /* Ice never interrupts an enemy dash; only arena walls can end it. */
    ice_move_enemy_body(&enemy->x, &enemy->y, enemy_half(),
                        enemy->x + enemy_dash_dx * azum_dash_speed * dt,
                        enemy->y + enemy_dash_dy * azum_dash_speed * dt);
    if (enemy->x < enemy->size) {
        enemy->x = enemy->size;
        enemy_dash_t = 0;
    }
    if (enemy->x > battle_world_w() - enemy->size) {
        enemy->x = battle_world_w() - enemy->size;
        enemy_dash_t = 0;
    }
    if (enemy->y < enemy->size) {
        enemy->y = enemy->size;
        enemy_dash_t = 0;
    }
    if (enemy->y > battle_world_h() - enemy->size) {
        enemy->y = battle_world_h() - enemy->size;
        enemy_dash_t = 0;
    }
    double tvx = enemy->x - enemy_dash_x0;
    double tvy = enemy->y - enemy_dash_y0;
    enemy_dash_travel = tvx * enemy_dash_dx + tvy * enemy_dash_dy;
    if (enemy_dash_travel < 0) {
        enemy_dash_travel = 0;
    }
    if (enemy_dash_travel > azum_dash_speed * azum_dash_time) {
        enemy_dash_travel = azum_dash_speed * azum_dash_time;
    }
    tick_enemy_dust(enemy_dash_dx * azum_dash_speed, enemy_dash_dy * azum_dash_speed);
    if (enemy_dash_hit == 0) {
        double dti = 0;
        while (dti < turret_max) {
            if (enemy_dash_hit == 0 && turret_alive(dti) == 1) {
                if (strip_hits_turret(enemy_dash_x0, enemy_dash_y0, enemy_dash_dx, enemy_dash_dy, 0, enemy_dash_travel,
                                      dash_hit_radius_solo(), arr_get(turret_x, dti), arr_get(turret_y, dti)) == 1) {
                    enemy_dash_hit = 1;
                    damage_turret(dti, enemy_azum_dash_damage_for());
                    enemy_apply_damage(player_damage_bonus(turret_counter_damage));
                }
            }
            dti = dti + 1;
        }
    }
    if (enemy_dash_hit == 0 && finished == 0 && revive_prot <= 0) {
        if (strip_hits_player(enemy_dash_x0, enemy_dash_y0, enemy_dash_dx, enemy_dash_dy, 0, enemy_dash_travel,
                              dash_hit_radius_solo()) == 1) {
            enemy_dash_hit = 1;
            take_damage_at(enemy_azum_dash_damage_for(), enemy->x, enemy->y);
            stun_player(azum_dash_stun);
            ds_log("enemy dash hit player");
        }
    }
    enemy_dash_t = enemy_dash_t - dt;
    if (enemy_dash_t <= 0) {
        enemy_dash_t = 0;
        enemy_dash_active = 0;
        enemy_dash_hit = 0;
    }
}

static void tick_dash_solo_hit(void) {
    if (dash_active == 0 || dash_windup_t > 0 || dash_hit == 1 || finished != 0) {
        return;
    }
    double ti = 0;
    while (ti < turret_max) {
        if (dash_hit == 0 && enemy_turret_alive(ti) == 1) {
            if (strip_hits_turret(dash_x0, dash_y0, dash_dx, dash_dy, 0, dash_travel, dash_hit_radius_solo(),
                                  arr_get(enemy_turret_x, ti), arr_get(enemy_turret_y, ti)) == 1) {
                dash_hit = 1;
                enemy_damage_turret(ti, azum_dash_damage_for());
                if (revive_prot <= 0) {
                    take_damage(turret_counter_damage * enemy_damage_mult_for(enemy_class));
                    ds_log("dash hit enemy turret");
                }
            }
        }
        ti = ti + 1;
    }
    if (dash_hit == 1 || finished != 0) {
        return;
    }
    if (enemy_revive_prot > 0) {
        return;
    }
    if (strip_hits_enemy(dash_x0, dash_y0, dash_dx, dash_dy, 0, dash_travel, dash_hit_radius_solo()) == 1) {
        dash_hit = 1;
        stun_enemy(azum_dash_stun);
        ds_log("dash hit enemy, hp %g", enemy->hp);
        enemy_apply_damage_at(azum_dash_damage_for(), player->x, player->y);
    }
}

static void tick_enemy_class(void) {
    if (game_state != ST_SOLO) {
        return;
    }
    enemy_super_cd = tick_down(enemy_super_cd);
    enemy_super2_cd = tick_down(enemy_super2_cd);
    enemy_izum_reroll_cd = tick_down(enemy_izum_reroll_cd);
    if (enemy_revive_prot > 0) {
        enemy_revive_prot = tick_down(enemy_revive_prot);
    }
    enemy_tick_turrets();
    tick_enemy_gift();
    tick_enemy_dash();
    tick_enemy_grab();
    enemy_ball_tick();
    enemy_ball_fade_tick();
    enemy_codecracker_tick();
}

static void enemy_start_super_now(void) {
    if (enemy_super_kind == 1) {
        enemy_start_snow();
    } else if (enemy_super_kind == 2) {
        enemy_place_turret();
    } else if (enemy_super_kind == 3) {
        enemy_start_grab();
    } else if (enemy_super_kind == 4) {
        enemy_ball_fire();
    }
    enemy_super_kind = 0;
}

/* Detect incoming attacks (punch, Azum dash & windup, Santa snowflake, ebuC
 * bouncing ball, Christmas snowballs, Astra strike, CodeCracker overclock)
 * and return the incoming threat direction so the bot can sidestep cleanly. */
static double enemy_threat_vector(double *out_tx, double *out_ty) {
    double dx = enemy->x - player->x;
    double dy = enemy->y - player->y;
    double d = sqrt(dx * dx + dy * dy);
    double vx = 0, vy = 0;
    if (dash_active > 0 && d < 395) {
        double reach = dash_windup_t > 0 ? azum_dash_speed * azum_dash_time : fmax(dash_travel, 180.0);
        if (strip_hits_enemy(dash_x0, dash_y0, dash_dx, dash_dy, 0, reach, dash_hit_radius_solo() + 18) == 1) {
            if (out_tx) *out_tx = dash_dx;
            if (out_ty) *out_ty = dash_dy;
            return 1;
        }
    }
    if (astra_state == 1 && d < enemy_astra_range + 30) {
        if (out_tx) *out_tx = astra_ability_lunge_dx;
        if (out_ty) *out_ty = astra_ability_lunge_dy;
        return 1;
    }
    if (gift->active == 1) {
        double gx = enemy->x - gift->x;
        double gy = enemy->y - gift->y;
        double gd = sqrt(gx * gx + gy * gy);
        double proj = gx * gift->dx + gy * gift->dy;
        double perp = fabs(gx * gift->dy - gy * gift->dx);
        if (gd <= super_radius + 85 && proj >= -25 && perp <= super_radius + 25) {
            if (out_tx) *out_tx = gift->dx;
            if (out_ty) *out_ty = gift->dy;
            return 1;
        }
    }
    if (ball_player_threatens(enemy->x, enemy->y, &vx, &vy) == 1) {
        if (out_tx) *out_tx = vx;
        if (out_ty) *out_ty = vy;
        return 1;
    }
    if (christmas_player_ball_threatens(enemy->x, enemy->y, &vx, &vy) == 1) {
        if (out_tx) *out_tx = vx;
        if (out_ty) *out_ty = vy;
        return 1;
    }
    if (codecracker_super_active() == 1 && d < enemy->size + player->size + 52) {
        if (d > 0.001) {
            if (out_tx) *out_tx = -dx / d;
            if (out_ty) *out_ty = -dy / d;
        } else {
            if (out_tx) *out_tx = 1;
            if (out_ty) *out_ty = 0;
        }
        return 1;
    }
    return 0;
}

static double enemy_evade_score(double dx, double dy, double tx, double ty) {
    /* Score the full side-dodge length rather than an obsolete short step. */
    double ex = enemy->x + dx * (quick_dash_speed * DODGE_TIME);
    double ey = enemy->y + dy * (quick_dash_speed * DODGE_TIME);
    double margin = enemy->size + 22;
    double room = fmin(fmin(ex - margin, battle_world_w() - margin - ex),
                       fmin(ey - margin, battle_world_h() - margin - ey));
    double side_clear = fabs(dx * ty - dy * tx);
    double back_step = 0 - (dx * tx + dy * ty);
    double player_gap = dist(ex, ey, player->x, player->y);
    double score = room * 2.0 + side_clear * 110 + back_step * 34;
    /* A safe escape that leaves us near striking range permits a counter,
     * instead of repeatedly fleeing across the arena after every dodge. */
    score -= fabs(player_gap - 115) * 1.2;
    if (ice_segment_hits(enemy->x, enemy->y, ex, ey, enemy_half()) == 1) {
        score = score - 900;
    }
    if (enemy->dodge_x * dx + enemy->dodge_y * dy > 0.65) {
        score = score + 8; /* stable tie-break after chained projectiles */
    }
    return score;
}

static void enemy_pick_evade_dir(double tx, double ty, double *out_dx, double *out_dy) {
    double tm = sqrt(tx * tx + ty * ty);
    if (tm < 0.001) {
        tx = cos(player->angle);
        ty = sin(player->angle);
        tm = 1;
    }
    tx = tx / tm;
    ty = ty / tm;

    /* Evaluate lateral, diagonal-back and straight-back routes.  All candidates
     * use the same dodge speed; only the route is smarter. */
    double cx[5] = {-ty, ty, -ty - tx * 0.52, ty - tx * 0.52, -tx};
    double cy[5] = {tx, -tx, tx - ty * 0.52, -tx - ty * 0.52, -ty};
    double best = -1e18;
    double bx = -tx, by = -ty;
    int i;
    for (i = 0; i < 5; i++) {
        double cm = sqrt(cx[i] * cx[i] + cy[i] * cy[i]);
        if (cm < 0.001) {
            continue;
        }
        double ndx = cx[i] / cm;
        double ndy = cy[i] / cm;
        double score = enemy_evade_score(ndx, ndy, tx, ty);
        if (score > best) {
            best = score;
            bx = ndx;
            by = ndy;
        }
    }
    *out_dx = bx;
    *out_dy = by;
}

static void enemy_start_quick_dash_custom(double dx, double dy, double duration, double cd, double suppress_boost,
                                          const char *sound) {
    double mag = sqrt(dx * dx + dy * dy);
    if (mag < 0.001) {
        dx = cos(enemy->angle);
        dy = sin(enemy->angle);
        mag = 1;
    }
    enemy_quick_dash_dx = dx / mag;
    enemy_quick_dash_dy = dy / mag;
    enemy_quick_dash_t = duration;
    enemy_quick_dash_boost_t = 0;
    enemy_quick_dash_boost_suppressed = suppress_boost;
    enemy_quick_dash_cd = cd;
    ability_snd(sound);
}

static void enemy_activate_second_life(void) {
    double best_x = enemy->x, best_y = enemy->y, best_d = -1;
    int attempt = 0;
    while (attempt < 18) {
        double margin = enemy->size + 26;
        double x = margin + (rand() % 1000) / 1000.0 * fmax(1.0, battle_world_w() - margin * 2);
        double y = margin + (rand() % 1000) / 1000.0 * fmax(1.0, battle_world_h() - margin * 2);
        double d = dist(x, y, player->x, player->y);
        if (d > best_d) {
            best_d = d;
            best_x = x;
            best_y = y;
        }
        attempt = attempt + 1;
    }
    double i = 0;
    while (i < 6) {
        dust_spawn(enemy->x, enemy->y, 0, 0);
        dust_spawn(best_x, best_y, 0, 0);
        i = i + 1;
    }
    enemy->x = best_x;
    enemy->y = best_y;
    enemy_ice_reset();
    enemy->hp = enemy->max_hp;
    enemy_revived = 1;
    enemy_revive_prot = enemy_revive_prot_time;
    ds_log("enemy second life cast");
}

/* Every bot class shares the player's ordinary quick-dash both to evade
 * incoming attacks/projectiles and to close gaps, followed by the 1.5 s boost. */
static double enemy_tick_quick_dash(void) {
    enemy_quick_dash_cd = tick_down(enemy_quick_dash_cd);
    if (enemy_quick_dash_t > 0) {
        double old_x = enemy->x, old_y = enemy->y;
        double step = dt < enemy_quick_dash_t ? dt : enemy_quick_dash_t;
        ice_move_enemy_body(&enemy->x, &enemy->y, enemy_half(),
                            enemy->x + enemy_quick_dash_dx * quick_dash_speed * step,
                            enemy->y + enemy_quick_dash_dy * quick_dash_speed * step);
        enemy->x = clamp(enemy->x, enemy->size, battle_world_w() - enemy->size);
        enemy->y = clamp(enemy->y, enemy->size, battle_world_h() - enemy->size);
        if (enemy_santa_back_active && !enemy_santa_back_hit && player->hp > 0 &&
            ball_seg_hits_fighter(old_x, old_y, enemy->x, enemy->y, SANTA_BACK_HIT_RADIUS,
                                  player->x, player->y, player->angle, player_scale) &&
            !ice_segment_hits(enemy->x, enemy->y, player->x, player->y, 0)) {
            enemy_santa_back_hit = 1;
            if (revive_prot <= 0)
                take_damage_at(SANTA_BACK_DAMAGE * enemy_damage_mult_for(CLASS_SANTA), enemy->x, enemy->y);
        }
        enemy->angle = atan2(enemy_quick_dash_dy, enemy_quick_dash_dx);
        enemy_quick_dash_t = tick_down(enemy_quick_dash_t);
        if (enemy_quick_dash_t <= 0) {
            enemy_santa_back_active = 0;
            if (enemy_quick_dash_boost_suppressed == 0) {
                enemy_quick_dash_boost_t = quick_dash_boost_time;
            }
            enemy_quick_dash_boost_suppressed = 0;
            if (solo_ice_active() == 1) {
                double carry = bot_speed * CUBE_SPEED_MULT * ice_speed_mult * 1.08;
                enemy_ice_vx = enemy_quick_dash_dx * carry;
                enemy_ice_vy = enemy_quick_dash_dy * carry;
                enemy_ice_stop_from = 0;
                enemy_ice_moved = 1;
            }
        }
        return 1;
    }
    enemy_quick_dash_boost_t = tick_down(enemy_quick_dash_boost_t);
    if (enemy_quick_dash_cd > 0 || enemy->stun > 0 || enemy->freeze > 0 || enemy_dash_active == 1 ||
        enemy_grab_active() == 1 || enemy->state == 2 || enemy->state == 4 || enemy->state == 5) {
        return 0;
    }
    double tx = 0, ty = 0;
    if (enemy_threat_vector(&tx, &ty) == 1) {
        double edx = 1, edy = 0;
        enemy_pick_evade_dir(tx, ty, &edx, &edy);
        enemy_start_quick_dash_custom(edx, edy, quick_dash_time, quick_dash_cd_time, 0, DASH_SOUND);
        return 1;
    }
    return 0;
}

static double enemy_izum_cast_borrowed(double d) {
    double ab = enemy_izum_ability;
    if (ab == IZUM_BORROW_DASH) {
        if (d >= enemy_dash_min_range && d <= enemy_dash_max_range) {
            enemy->state = 0;
            enemy->state_time = 0;
            enemy_start_dash();
            enemy_super_cd = izum_ability_cd_time;
            return 1;
        }
        return 0;
    }
    if (ab == IZUM_BORROW_SNOW) {
        if (d <= enemy_santa_range && enemy_gift->active == 0) {
            enemy->state = 0;
            enemy->state_time = 0;
            enemy_start_snow();
            enemy_super_cd = izum_ability_cd_time;
            return 1;
        }
        return 0;
    }
    if (ab == IZUM_BORROW_BACK) {
        if (d <= 150) {
            double bx = enemy->x - player->x;
            double by = enemy->y - player->y;
            enemy_start_quick_dash_custom(bx, by, quick_dash_time * (0.78 * 1.10), enemy_quick_dash_cd, 1,
                                          BACK_DASH_SOUND);
            enemy_super_cd = izum_ability_cd_time;
            return 1;
        }
        return 0;
    }
    if (ab == IZUM_BORROW_TURRET) {
        if (enemy_turret_count_alive() < turret_max) {
            enemy->state = 0;
            enemy->state_time = 0;
            enemy_place_turret();
            enemy_super_cd = izum_ability_cd_time;
            return 1;
        }
        return 0;
    }
    if (ab == IZUM_BORROW_BALL) {
        if (enemy_ball_active() == 0) {
            enemy->state = 0;
            enemy->state_time = 0;
            enemy_ball_fire();
            enemy_super_cd = izum_ability_cd_time;
            return 1;
        }
        return 0;
    }
    if (ab == IZUM_BORROW_SHIELD) {
        if (egrab_parry_t <= 0 && d <= enemy_astra_range) {
            enemy->state = 0;
            enemy->state_time = 0;
            enemy_start_astra_parry();
            enemy_super_cd = izum_ability_cd_time;
            return 1;
        }
        return 0;
    }
    if (ab == IZUM_BORROW_STRIKE) {
        if (egrab_state == 0 && d <= enemy_astra_range) {
            enemy->state = 0;
            enemy->state_time = 0;
            enemy_face_player();
            enemy_start_grab();
            enemy_super_cd = izum_ability_cd_time;
            return 1;
        }
        return 0;
    }
    if (ab == IZUM_BORROW_OVERCLOCK) {
        if (enemy_codecracker_overclock_active() == 0 && d <= enemy_dash_max_range) {
            enemy_codecracker_start();
            enemy_super_cd = izum_ability_cd_time;
            return 1;
        }
        return 0;
    }
    if (ab == IZUM_BORROW_CANCEL) {
        if (enemy_codecracker_overclock_active() == 1 && (enemy_codecracker_t < 1.8 || enemy->hp < enemy->max_hp * 0.4)) {
            enemy_codecracker_t = 0;
            enemy_start_quick_dash_custom(enemy->x - player->x, enemy->y - player->y, quick_dash_time * 0.62,
                                          enemy_quick_dash_cd, 1, CANCEL_SOUND);
            enemy_super_cd = izum_ability_cd_time;
            return 1;
        }
        return 0;
    }
    return 0;
}

static double enemy_tick_class_abilities(void) {
    if (game_state != ST_SOLO) {
        return 0;
    }
    if (finished != 0) {
        return 0;
    }
    if (enemy_dash_active == 1) {
        return 1;
    }
    if (enemy_grab_active() == 1) {
        return 1;
    }
    if (enemy_tick_quick_dash() == 1) {
        return 1;
    }
    if (enemy->state == 2 || enemy->state == 4 || enemy->state == 5) {
        return 0;
    }
    double d = dist(enemy->x, enemy->y, player->x, player->y);
    if (enemy_class == CLASS_SANTA) {
        if (enemy_super_cd <= 0 && d <= enemy_santa_range) {
            enemy_super_kind = 1;
            enemy_super_cd = enemy_santa_cd_time;
            enemy->state = 0;
            enemy->state_time = 0;
            enemy_start_super_now();
            return 1;
        }
        if (enemy_super2_cd <= 0 && enemy_quick_dash_t <= 0 && d <= 125 && enemy->hp < enemy->max_hp * 0.85) {
            enemy_super2_cd = 4.2;
            enemy_santa_back_active = 1; enemy_santa_back_hit = 0;
            enemy_start_quick_dash_custom(enemy->x - player->x, enemy->y - player->y,
                                          quick_dash_time * SANTA_BACK_DASH_SCALE, enemy_quick_dash_cd, 1,
                                          BACK_DASH_SOUND);
            return 1;
        }
    } else if (enemy_class == CLASS_EBUC) {
        if (enemy_super_cd <= 0) {
            if (enemy_turret_count_alive() >= turret_max) {
                enemy_ball_mode = 1;
            } else if (enemy_ball_active() == 1) {
                enemy_ball_mode = 0;
            }
            if (enemy_ball_mode == 1 && enemy_ball_active() == 0) {
                enemy_super_kind = 4;
                enemy_super_cd = enemy_station_cd_time;
                enemy_super2_cd = enemy_station_cd_time * 0.75;
                enemy_ball_mode = 0;
                enemy->state = 0;
                enemy->state_time = 0;
                enemy_start_super_now();
                return 1;
            }
            if (enemy_turret_count_alive() < turret_max) {
                enemy_super_kind = 2;
                enemy_super_cd = enemy_station_cd_time;
                enemy_ball_mode = 1;
                enemy->state = 0;
                enemy->state_time = 0;
                enemy_start_super_now();
                return 1;
            }
        } else if (enemy_super2_cd <= 0 && enemy_turret_count_alive() >= 1 && enemy_ball_active() == 0) {
            enemy_super_kind = 4;
            enemy_super2_cd = enemy_station_cd_time * 0.85;
            enemy_ball_mode = 0;
            enemy->state = 0;
            enemy->state_time = 0;
            enemy_start_super_now();
            return 1;
        }
    } else if (enemy_class == CLASS_AZUM) {
        if (enemy_revived < 1 && enemy_super2_cd <= 0 && enemy->hp > 0 && enemy->hp <= enemy->max_hp * 0.35) {
            enemy_super2_cd = 1.0;
            enemy_activate_second_life();
            return 1;
        }
        if (enemy_dash_cd <= 0 && astra_parry_active() == 0 &&
            d >= enemy_dash_min_range && d <= enemy_dash_max_range) {
            enemy->state = 0;
            enemy->state_time = 0;
            enemy_start_dash();
            return 1;
        }
    } else if (class_is_astra(enemy_class) == 1) {
        if (enemy_wants_grab() == 1) {
            enemy->state = 0;
            enemy->state_time = 0;
            enemy_start_astra_parry();
        }
    } else if (enemy_class == CLASS_CODECRACKER) {
        /* Overclock before closing distance: its movement boost then creates
         * the intended contact-bite threat instead of a passive normal bot. */
        if (enemy_codecracker_overclock_active() == 0 && enemy_super_cd <= 0 && d <= enemy_dash_max_range) {
            enemy_codecracker_start();
        } else if (enemy_codecracker_overclock_active() == 1 && enemy_codecracker_t < 0.75 && d > 190 &&
                   enemy_quick_dash_t <= 0) {
            enemy_codecracker_t = 0;
            enemy_super_cd = enemy_codecracker_super_cd;
            enemy_start_quick_dash_custom(player->x - enemy->x, player->y - enemy->y, quick_dash_time * 0.62,
                                          enemy_quick_dash_cd, 1, CANCEL_SOUND);
            return 1;
        }
    } else if (enemy_class == CLASS_IZUM) {
        if (enemy_super_cd <= 0) {
            if (enemy_izum_cast_borrowed(d) == 1) {
                /* Opportunistically reroll after casting so Izum cycles kits. */
                if (enemy_izum_reroll_cd <= 0 && rand() % 100 < 65) {
                    enemy_izum_reroll();
                }
                return 1;
            }
            /* Current borrowed ability does not fit the moment (for example,
             * Cancel without Overclock or Turret with all slots full): reroll. */
            if (enemy_izum_reroll_cd <= 0) {
                enemy_izum_reroll();
                if (enemy_izum_cast_borrowed(d) == 1) {
                    return 1;
                }
            }
        } else if (enemy_izum_reroll_cd <= 0) {
            int stale = (enemy_izum_ability == IZUM_BORROW_CANCEL && enemy_codecracker_overclock_active() == 0) ||
                        (enemy_izum_ability == IZUM_BORROW_TURRET && enemy_turret_count_alive() >= turret_max);
            if (stale) {
                enemy_izum_reroll();
            }
        }
    }
    if (christmas_snowballs_on() == 1 && d >= 105 && d <= 470 && enemy_christmas_throw() == 1) {
        return 0;
    }
    /* Offensive quick-dash is now a deliberate punish / chase decision rather
     * than a low-probability dice roll.  Its speed, duration and cooldown are
     * unchanged. */
    if (enemy_quick_dash_cd <= 0 && enemy->freeze <= 0 && astra_parry_active() == 0 &&
        codecracker_super_active() == 0 && d >= 220 && d <= 360 &&
        (enemy->plan == ENEMY_PLAN_PRESSURE || enemy_free_window() == 1 || player_stun > 0 ||
         player_santa_slow > 0)) {
        enemy_predict(enemy_lead);
        double gdx = aim_tx - enemy->x;
        double gdy = aim_ty - enemy->y;
        double gm = sqrt(gdx * gdx + gdy * gdy);
        if (gm > 1) {
            double ux = gdx / gm;
            double uy = gdy / gm;
            gdx = ux - uy * enemy->strafe * 0.22;
            gdy = uy + ux * enemy->strafe * 0.22;
            enemy_start_quick_dash_custom(gdx, gdy, quick_dash_time, quick_dash_cd_time, 0, DASH_SOUND);
            return 1;
        }
    }
    return 0;
}
