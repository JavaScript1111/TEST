/* The boss shield is defined later in the combined combat translation unit. */
static double boss_shield_t;

#define PUNCH_LUNGE_TIME 0.16
#define PUNCH_KNOCKBACK_TIME 0.18

static double player_push_distance;
static double enemy_push_distance;

/* Two sidesteps replace the former sprint/stamina control. */
#define WALK_SPEED_FACTOR 0.70
#define DODGE_TIME 0.30
#define DODGE_COOLDOWN 2.0
static double dodge_pad_r(void) { return 48; }
static double dodge_pad_x(int side) { return screen_w - (side < 0 ? 350 : 245); }
static double dodge_pad_y(void) { return atk_y; }

static double player_walk_speed(void) {
    double spd = joy_speed * CUBE_SPEED_MULT;
    /* +5% at healthy HP, smoothly falling to 75% of that speed at
     * approximately three ordinary punches remaining. Dodges are unchanged. */
    spd *= WALK_SPEED_FACTOR * 1.05 * (1 - 0.25 * player_low_hp_amount());
    if (player_class == CLASS_RUBY && ruby_stone_t > 0) spd *= 0.1;
    if (player_class == CLASS_AZUM && player_level >= 2) {
        spd = spd * (1 + azum_speed_bonus);
    } else if (player_class == CLASS_ORDINARY && player_level >= 2) {
        spd = spd * (1 + ordinary_speed_bonus);
    }
    if (codecracker_super_active() == 1) {
        spd = spd * codecracker_speed_mult;
    }
    if (quick_dash_boost_t > 0) {
        spd = spd * quick_dash_speed_mult;
    }
    spd = spd * admin_cheat_speed_mult();
    if (astra_parry_active() == 1) {
        spd = spd * ASTRA_PARRY_SPEED_K;
    } else {
        if (player_freeze > 0) {
            spd = spd * player_freeze_slow;
        }
        /* Santa's snowflake is only a lighter movement chill. Unlike a real
         * freeze it does not lock attacks, dashes, or class abilities. */
        if (player_santa_slow > 0) {
            spd = spd * santa_snow_slow;
        }
        if (player_block == 1) {
            spd = spd * block_speed_k;
        }
    }
    return spd;
}

/* Apply Santa's snowflake chill separately from `player_freeze`: the latter
 * deliberately blocks abilities, while this lighter slow must not. */
static void apply_santa_snow_slow(double t) {
    if (t > player_santa_slow) {
        player_santa_slow = t;
    }
}

static void player_vel_reset(void) {
    player_vx = 0;
    player_vy = 0;
    player_stop_from = 0;
    player_dir_x = 1;
    player_dir_y = 0;
}

static void player_walk_move(double spd) {
    double jm = sqrt(joy.dx * joy.dx + joy.dy * joy.dy);
    if (solo_ice_active() == 1) {
        double top = spd * ice_speed_mult;
        double tx = 0;
        double ty = 0;
        if (jm > 0.15) {
            player_dir_x = joy.dx / jm;
            player_dir_y = joy.dy / jm;
            tx = player_dir_x * top;
            ty = player_dir_y * top;
            player->angle = atan2(joy.dy, joy.dx);
        }
        double dvx = tx - player_vx;
        double dvy = ty - player_vy;
        double dm = sqrt(dvx * dvx + dvy * dvy);
        double rate;
        if (jm > 0.15) {
            player_stop_from = 0;
            rate = (top > 1 ? top : 1) / (ice_accel_time > 0.001 ? ice_accel_time : 0.001);
        } else {
            double cur = sqrt(player_vx * player_vx + player_vy * player_vy);
            if (player_stop_from <= 0) {
                player_stop_from = cur;
            }
            rate = player_stop_from / (ice_stop_time > 0.001 ? ice_stop_time : 0.001);
        }
        double step_v = rate * dt;
        if (step_v < 0) {
            step_v = 0;
        }
        if (dm <= step_v || dm <= 0.0001) {
            player_vx = tx;
            player_vy = ty;
            if (jm <= 0.15) {
                player_stop_from = 0;
            }
        } else {
            player_vx = player_vx + dvx / dm * step_v;
            player_vy = player_vy + dvy / dm * step_v;
        }
        double vmag = sqrt(player_vx * player_vx + player_vy * player_vy);
        double max_ice_v = top * 1.12;
        if (vmag > max_ice_v && vmag > 0.0001) {
            player_vx = player_vx / vmag * max_ice_v;
            player_vy = player_vy / vmag * max_ice_v;
            vmag = max_ice_v;
        }
        ice_move_body(&player->x, &player->y, player_half(),
                      player->x + player_vx * dt, player->y + player_vy * dt);
        if (player->x < player->size) {
            player->x = player->size;
            if (player_vx < 0) player_vx = 0;
        }
        if (player->x > battle_world_w() - player->size) {
            player->x = battle_world_w() - player->size;
            if (player_vx > 0) player_vx = 0;
        }
        if (player->y < player->size) {
            player->y = player->size;
            if (player_vy < 0) player_vy = 0;
        }
        if (player->y > battle_world_h() - player->size) {
            player->y = battle_world_h() - player->size;
            if (player_vy > 0) player_vy = 0;
        }
        if (vmag > 1) {
            tick_dust(player_vx / vmag, player_vy / vmag, vmag / (top > 1 ? top : 1));
        }
        return;
    }
    double have = sqrt(player_vx * player_vx + player_vy * player_vy);
    double want = 0;
    double step, rate;
    if (jm > 0.15) {
        player_dir_x = joy.dx / jm;
        player_dir_y = joy.dy / jm;
        want = spd;
        player->angle = atan2(joy.dy, joy.dx);
    }
    if (want > have) {
        player_stop_from = 0;
        rate = (spd > 1 ? spd : 1) / (walk_accel_time > 0 ? walk_accel_time : 0.001);
    } else {
                if (player_stop_from <= 0) {
            player_stop_from = have;
        }
        rate = player_stop_from / (walk_stop_time > 0 ? walk_stop_time : 0.001);
    }
    step = rate * dt;
    if (step < 0) {
        step = 0;
    }
    if (want >= have) {
        have = have + step;
        if (have > want) {
            have = want;
        }
    } else {
        have = have - step;
        if (have < want) {
            have = want;
        }
    }
    if (have <= 0.0001) {
        have = 0;
        player_stop_from = 0;
    }
    player_vx = player_dir_x * have;
    player_vy = player_dir_y * have;
    ice_move_body(&player->x, &player->y, player_half(), player->x + player_vx * dt, player->y + player_vy * dt);
        if (player->x < player->size) {
        player->x = player->size;
        if (player_vx < 0) player_vx = 0;
    }
    if (player->x > battle_world_w() - player->size) {
        player->x = battle_world_w() - player->size;
        if (player_vx > 0) player_vx = 0;
    }
    if (player->y < player->size) {
        player->y = player->size;
        if (player_vy < 0) player_vy = 0;
    }
    if (player->y > battle_world_h() - player->size) {
        player->y = battle_world_h() - player->size;
        if (player_vy > 0) player_vy = 0;
    }
    if (have > 1) {
                tick_dust(player_vx / have, player_vy / have, have / (spd > 1 ? spd : 1));
    }
}

static double punch_motion_ease(double p) {
    p = clamp(p, 0, 1);
    return p * p * (3 - 2 * p);
}

static void tick_punch_lunge(void) {
    if (punch_lunge_left <= 0 || punch_lunge_total <= 0 || punch->active == 0 || punch_left <= 0) {
        punch_lunge_left = 0;
        punch_lunge_t = 0;
        return;
    }
    double old_p = clamp(punch_lunge_t / PUNCH_LUNGE_TIME, 0, 1);
    punch_lunge_t = punch_lunge_t + dt;
    if (punch_lunge_t > PUNCH_LUNGE_TIME) punch_lunge_t = PUNCH_LUNGE_TIME;
    double new_p = clamp(punch_lunge_t / PUNCH_LUNGE_TIME, 0, 1);
    double step = punch_lunge_total * (punch_motion_ease(new_p) - punch_motion_ease(old_p));
    if (step > punch_lunge_left) step = punch_lunge_left;
    if (step > 0) {
        ice_move_body(&player->x, &player->y, player_half(),
                      player->x + cos(player->angle) * step, player->y + sin(player->angle) * step);
        player->x = clamp(player->x, player->size, battle_world_w() - player->size);
        player->y = clamp(player->y, player->size, battle_world_h() - player->size);
    }
    punch_lunge_left = punch_lunge_total * (1 - punch_motion_ease(new_p));
    if (new_p >= 1 || punch_lunge_left < 0.0001) punch_lunge_left = 0;
}

static void punch_knockback_reset(void) {
    punch_player_push_left = 0;
    punch_player_push_dx = 0;
    punch_player_push_dy = 0;
    punch_enemy_push_left = 0;
    punch_enemy_push_dx = 0;
    punch_enemy_push_dy = 0;
}

/* Return this frame's eased slice of the fixed knockback distance. */
static double punch_knockback_step(double *left, double distance) {
    if (*left <= 0) return 0;
    double old_p = clamp(1 - *left / PUNCH_KNOCKBACK_TIME, 0, 1);
    *left = *left - dt;
    if (*left < 0) *left = 0;
    double new_p = clamp(1 - *left / PUNCH_KNOCKBACK_TIME, 0, 1);
    return distance * (punch_motion_ease(new_p) - punch_motion_ease(old_p));
}

static void tick_punch_knockback(void) {
    double step = punch_knockback_step(&punch_player_push_left, player_push_distance);
    if (step > 0) {
        ice_move_body(&player->x, &player->y, player_half(),
                      player->x + punch_player_push_dx * step,
                      player->y + punch_player_push_dy * step);
        player->x = clamp(player->x, player->size, battle_world_w() - player->size);
        player->y = clamp(player->y, player->size, battle_world_h() - player->size);
    }
    step = punch_knockback_step(&punch_enemy_push_left, enemy_push_distance);
    if (step > 0) {
        ice_move_enemy_body(&enemy->x, &enemy->y, enemy_half(),
                            enemy->x + punch_enemy_push_dx * step,
                            enemy->y + punch_enemy_push_dy * step);
        enemy->x = clamp(enemy->x, enemy->size, battle_world_w() - enemy->size);
        enemy->y = clamp(enemy->y, enemy->size, battle_world_h() - enemy->size);
    }
}

static void punch_knockback_enemy(double dx, double dy) {
    double len = sqrt(dx * dx + dy * dy);
    if (len < 0.001 || death_active() == 1 || finished != 0) return;
    punch_enemy_push_dx = dx / len;
    punch_enemy_push_dy = dy / len;
    punch_enemy_push_left = PUNCH_KNOCKBACK_TIME;
    enemy_push_distance = punch_knockback_distance;
    enemy->svx = 0;
    enemy->svy = 0;
}

static void punch_knockback_player(double dx, double dy) {
    double len = sqrt(dx * dx + dy * dy);
    if (len < 0.001 || death_active() == 1 || finished != 0) return;
    punch_player_push_dx = dx / len;
    punch_player_push_dy = dy / len;
    punch_player_push_left = PUNCH_KNOCKBACK_TIME;
    player_push_distance = punch_knockback_distance;
    player_vx = 0;
    player_vy = 0;
    player_stop_from = 0;
}

static void move_player(void) {
    /* Also recover during stun, throws and ability locks, before early exits. */
    ice_push_point(&player->x, &player->y, fmax(player_half(), player->size));
    tick_punch_knockback();
    /* Knockback owns the local body's movement for its brief eased travel;
     * joystick movement resumes as soon as the recoil finishes. */
    if (punch_player_push_left > 0) {
        player_vel_reset();
        return;
    }
    if (pthrow_t > 0) {
        player_vel_reset();
        tick_player_throw();
        return;
    }
    if (player_stun > 0 || plates_lock_me == 1) {
        player_vel_reset();
        return;
    }
    if (pgrab_active == 1) {
        player_vel_reset();
        return;
    }
    if (astra_locked() == 1) {
        player_vx = 0;
        player_vy = 0;
        player_stop_from = 0;
        double jml = sqrt(joy.dx * joy.dx + joy.dy * joy.dy);
        if (jml > 0.15) {
            player_dir_x = joy.dx / jml;
            player_dir_y = joy.dy / jml;
            player->angle = atan2(joy.dy, joy.dx);
        }
        return;
    }
    if (quick_dash_t > 0) {
        /* Clamp the last frame so dash travel stays stable. */
        double old_x = player->x, old_y = player->y;
        double step = dt;
        if (step > quick_dash_t) {
            step = quick_dash_t;
        }
        player_vx = quick_dash_dx * quick_dash_speed;
        player_vy = quick_dash_dy * quick_dash_speed;
        player_stop_from = 0;
        ice_move_body(&player->x, &player->y, player_half(), player->x + player_vx * step, player->y + player_vy * step);
        player->x = clamp(player->x, player->size, battle_world_w() - player->size);
        player->y = clamp(player->y, player->size, battle_world_h() - player->size);
        ice_push_point(&player->x, &player->y, player_half());
        {
            double x0 = player->x;
            double y0 = player->y;
            double nx, ny;
            hack_button_push(&player->x, &player->y, player_half());
            nx = player->x;
            ny = player->y;
            player->x = x0;
            player->y = y0;
            ice_move_body(&player->x, &player->y, player_half(), nx, ny);
        }
        if (santa_back_active && !santa_back_hit &&
            (game_state == ST_SOLO || game_state == ST_BOSS) && enemy->hp > 0 &&
            ball_seg_hits_fighter(old_x, old_y, player->x, player->y, SANTA_BACK_HIT_RADIUS,
                                  enemy->x, enemy->y, enemy->angle, enemy_scale) &&
            !ice_segment_hits(player->x, player->y, enemy->x, enemy->y, 0)) {
            santa_back_hit = 1;
            if (enemy_revive_prot <= 0) {
                double dmg = player_damage_bonus(SANTA_BACK_DAMAGE);
                if (game_state == ST_BOSS && boss_shield_t > 0) dmg *= 0.25;
                enemy_apply_damage_at(dmg, player->x, player->y);
            }
        }
        tick_dust(quick_dash_dx, quick_dash_dy, 1);
        return;
    }
    if (dash_active > 0) {
        if (dash_windup_t > 0) {
            /* Brief pre-dash windup: hold origin so Azum coils before launching. */
            player_vx = 0;
            player_vy = 0;
            player_stop_from = 0;
            dash_x0 = player->x;
            dash_y0 = player->y;
            dash_travel = 0;
            return;
        }
        double jm2 = sqrt(joy.dx * joy.dx + joy.dy * joy.dy);
        if (jm2 > 0.15) {
            player->angle = atan2(joy.dy, joy.dx);
        }
        if (ice_move_body(&player->x, &player->y, player_half(),
                          player->x + dash_dx * azum_dash_speed * dt,
                          player->y + dash_dy * azum_dash_speed * dt) == 1) {
            dash_t = 0;
        }
        if (player->x < player->size) {
            player->x = player->size;
            dash_t = 0;
        }
        if (player->x > battle_world_w() - player->size) {
            player->x = battle_world_w() - player->size;
            dash_t = 0;
        }
        if (player->y < player->size) {
            player->y = player->size;
            dash_t = 0;
        }
        if (player->y > battle_world_h() - player->size) {
            player->y = battle_world_h() - player->size;
            dash_t = 0;
        }
        double tvx = player->x - dash_x0;
        double tvy = player->y - dash_y0;
        dash_travel = tvx * dash_dx + tvy * dash_dy;
        if (dash_travel < 0) {
            dash_travel = 0;
        }
    if (dash_travel > azum_dash_speed * azum_dash_time) {
        dash_travel = azum_dash_speed * azum_dash_time;
    }
    {
        double x0 = player->x;
        double y0 = player->y;
        double nx, ny;
        hack_button_push(&player->x, &player->y, player_half());
        nx = player->x;
        ny = player->y;
        player->x = x0;
        player->y = y0;
        if (ice_move_body(&player->x, &player->y, player_half(), nx, ny) == 1) {
            dash_t = 0;
        }
    }
    tick_dust(dash_dx, dash_dy, 1);
    return;
    }
    player_walk_move(player_walk_speed());
    tick_punch_lunge();
    ice_push_point(&player->x, &player->y, player_half());
    {
        double x0 = player->x;
        double y0 = player->y;
        double nx, ny;
        hack_button_push(&player->x, &player->y, player_half());
        nx = player->x;
        ny = player->y;
        player->x = x0;
        player->y = y0;
        ice_move_body(&player->x, &player->y, player_half(), nx, ny);
    }
}

/* Online resolution moves only the local fighter. */
static void separate_fighters(double both) {
    double dx = player->x - enemy->x;
    double dy = player->y - enemy->y;
    double d = sqrt(dx * dx + dy * dy);
    /* Keep visible space between the fighters, not merely avoid collider
     * overlap; sprite artwork extends beyond the body hitboxes. */
    double need = player_half() + enemy_half() + 24;
    double ux, uy, push;
    if (need <= 0 || d >= need) {
        return;
    }
    if (d < 0.0001) {
        dx = 1;
        dy = 0;
        d = 1;
    }
    ux = dx / d;
    uy = dy / d;
    push = need - d;
    if (both > 0.5) {
        ice_move_body(&player->x, &player->y, player_half(), player->x + ux * push * 0.5,
                      player->y + uy * push * 0.5);
        ice_move_enemy_body(&enemy->x, &enemy->y, enemy_half(), enemy->x - ux * push * 0.5,
                            enemy->y - uy * push * 0.5);
        player->x = clamp(player->x, player->size, battle_world_w() - player->size);
        player->y = clamp(player->y, player->size, battle_world_h() - player->size);
        enemy->x = clamp(enemy->x, enemy->size, battle_world_w() - enemy->size);
        enemy->y = clamp(enemy->y, enemy->size, battle_world_h() - enemy->size);
    } else {
        ice_move_body(&player->x, &player->y, player_half(), player->x + ux * push, player->y + uy * push);
        player->x = clamp(player->x, player->size, battle_world_w() - player->size);
        player->y = clamp(player->y, player->size, battle_world_h() - player->size);
    }
}

static double enemy_in_punch(void) {
    return punch_hits_enemy(punch->x, punch->y, punch->dx, punch->dy, punch_reach, punch_width);
}

static void update_aim(void) {
    if (punch->active == 1 && punch_left > 0 && punch_left <= punch_time + 1e-9 &&
        finished == 0) {
        aim_a = fade_up_a(aim_a, aim_fade_in);
    } else {
        aim_a = fade_down_a(aim_a, aim_fade_out);
    }
    if (punch_cd > 0) {
        punch_cd = tick_down(punch_cd);
        if (admin_cheat_nocd() == 1) {
            punch_cd = 0;
        }
    }
}

static void follow_punch(void) {
    if (punch_left <= 0) {
        return;
    }
    punch->x = player->x;
    punch->y = player->y;
    punch->dx = cos(player->angle);
    punch->dy = sin(player->angle);
}

static double enemy_freeze_factor(void) {
    if ((class_is_astra(enemy_class) == 1 || enemy_class == CLASS_IZUM) && egrab_parry_t > 0) {
        return 1;
    }
    if (enemy->freeze > 0) {
        return enemy->freeze_slow;
    }
    return 1;
}

static void freeze_enemy(double t, double slow) {
    if ((class_is_astra(enemy_class) == 1 || enemy_class == CLASS_IZUM) && egrab_parry_t > 0) {
        return;
    }
    if (t > enemy->freeze) {
        enemy->freeze = t;
        enemy->freeze_slow = slow;
    }
}

static void enemy_ice_reset(void) {
    enemy_ice_vx = 0;
    enemy_ice_vy = 0;
    enemy_ice_stop_from = 0;
    enemy_ice_moved = 0;
}

static void enemy_ice_coast(void) {
    if (solo_ice_active() == 0 || enemy_ice_moved == 1) {
        return;
    }
    double cur = sqrt(enemy_ice_vx * enemy_ice_vx + enemy_ice_vy * enemy_ice_vy);
    if (cur <= 0.0001) {
        enemy_ice_vx = 0;
        enemy_ice_vy = 0;
        enemy_ice_stop_from = 0;
        return;
    }
    if (enemy_ice_stop_from <= 0) {
        enemy_ice_stop_from = cur;
    }
    double step = (enemy_ice_stop_from / (ice_stop_time > 0.001 ? ice_stop_time : 0.001)) * dt;
    if (cur <= step) {
        enemy_ice_vx = 0;
        enemy_ice_vy = 0;
        enemy_ice_stop_from = 0;
        return;
    }
    double next = cur - step;
    enemy_ice_vx = enemy_ice_vx / cur * next;
    enemy_ice_vy = enemy_ice_vy / cur * next;
    enemy->mvx = enemy_ice_vx;
    enemy->mvy = enemy_ice_vy;
    enemy_ice_moved = 1;
    ice_move_enemy_body(&enemy->x, &enemy->y, enemy_half(),
                        enemy->x + enemy_ice_vx * dt, enemy->y + enemy_ice_vy * dt);
    if (enemy->x < enemy->size) {
        enemy->x = enemy->size;
        if (enemy_ice_vx < 0) enemy_ice_vx = 0;
    }
    if (enemy->x > battle_world_w() - enemy->size) {
        enemy->x = battle_world_w() - enemy->size;
        if (enemy_ice_vx > 0) enemy_ice_vx = 0;
    }
    if (enemy->y < enemy->size) {
        enemy->y = enemy->size;
        if (enemy_ice_vy < 0) enemy_ice_vy = 0;
    }
    if (enemy->y > battle_world_h() - enemy->size) {
        enemy->y = battle_world_h() - enemy->size;
        if (enemy_ice_vy > 0) enemy_ice_vy = 0;
    }
    tick_enemy_dust(enemy->mvx, enemy->mvy);
}

static void enemy_move(double vx, double vy) {
    double f = CUBE_SPEED_MULT * enemy_freeze_factor() * enemy->speed_var;
    if (enemy_level >= 2 && enemy_class == CLASS_ORDINARY) f *= 1 + ordinary_speed_bonus;
    else if (enemy_level >= 2 && enemy_class == CLASS_AZUM) f *= 1 + azum_speed_bonus;
    /* The junk pile and the ice cubes both bend the route: the bot walks
     * around an ice block instead of passing through it. */
    hack_avoid_vector(enemy->x, enemy->y, &vx, &vy);
    ice_avoid_vector(enemy->x, enemy->y, aim_tx, aim_ty, &vx, &vy);
    if ((class_is_astra(enemy_class) == 1 || enemy_class == CLASS_IZUM) && egrab_parry_t > 0) {
        f = f * ASTRA_PARRY_SPEED_K;
    }
    if (enemy_quick_dash_boost_t > 0) {
        f = f * quick_dash_speed_mult;
    }
    if (enemy_codecracker_overclock_active() == 1) {
        f = f * enemy_codecracker_speed_mult;
    }
    if (solo_ice_active() == 1) {
        double tx = vx * f * ice_speed_mult;
        double ty = vy * f * ice_speed_mult;
        double top_ref = bot_speed * CUBE_SPEED_MULT * ice_speed_mult;
        if (enemy_level >= 2 && enemy_class == CLASS_ORDINARY) top_ref *= 1 + ordinary_speed_bonus;
        else if (enemy_level >= 2 && enemy_class == CLASS_AZUM) top_ref *= 1 + azum_speed_bonus;
        double dvx = tx - enemy_ice_vx;
        double dvy = ty - enemy_ice_vy;
        double dm = sqrt(dvx * dvx + dvy * dvy);
        double rate;
        if (vx * vx + vy * vy > 1.0) {
            enemy_ice_stop_from = 0;
            rate = (top_ref > 1 ? top_ref : 1) / (ice_accel_time > 0.001 ? ice_accel_time : 0.001);
        } else {
            double cur = sqrt(enemy_ice_vx * enemy_ice_vx + enemy_ice_vy * enemy_ice_vy);
            if (enemy_ice_stop_from <= 0) {
                enemy_ice_stop_from = cur;
            }
            rate = enemy_ice_stop_from / (ice_stop_time > 0.001 ? ice_stop_time : 0.001);
        }
        double step_v = rate * dt;
        if (dm <= step_v || dm <= 0.0001) {
            enemy_ice_vx = tx;
            enemy_ice_vy = ty;
            if (vx * vx + vy * vy <= 1.0) {
                enemy_ice_stop_from = 0;
            }
        } else {
            enemy_ice_vx = enemy_ice_vx + dvx / dm * step_v;
            enemy_ice_vy = enemy_ice_vy + dvy / dm * step_v;
        }
        double emag = sqrt(enemy_ice_vx * enemy_ice_vx + enemy_ice_vy * enemy_ice_vy);
        double emax = top_ref * 1.12;
        if (emag > emax && emag > 0.0001) {
            enemy_ice_vx = enemy_ice_vx / emag * emax;
            enemy_ice_vy = enemy_ice_vy / emag * emax;
        }
        enemy->mvx = enemy_ice_vx;
        enemy->mvy = enemy_ice_vy;
        enemy->svx = vx;
        enemy->svy = vy;
        enemy_ice_moved = 1;
        ice_move_enemy_body(&enemy->x, &enemy->y, enemy_half(),
                            enemy->x + enemy_ice_vx * dt, enemy->y + enemy_ice_vy * dt);
        if (enemy->x < enemy->size) {
            enemy->x = enemy->size;
            if (enemy_ice_vx < 0) enemy_ice_vx = 0;
        }
        if (enemy->x > battle_world_w() - enemy->size) {
            enemy->x = battle_world_w() - enemy->size;
            if (enemy_ice_vx > 0) enemy_ice_vx = 0;
        }
        if (enemy->y < enemy->size) {
            enemy->y = enemy->size;
            if (enemy_ice_vy < 0) enemy_ice_vy = 0;
        }
        if (enemy->y > battle_world_h() - enemy->size) {
            enemy->y = battle_world_h() - enemy->size;
            if (enemy_ice_vy > 0) enemy_ice_vy = 0;
        }
        tick_enemy_dust(enemy->mvx, enemy->mvy);
        return;
    }
    enemy->mvx = vx * f;
    enemy->mvy = vy * f;
    enemy->svx = vx;
    enemy->svy = vy;
    ice_move_enemy_body(&enemy->x, &enemy->y, enemy_half(), enemy->x + vx * f * dt, enemy->y + vy * f * dt);
    if (enemy->x < enemy->size) {
        enemy->x = enemy->size;
    }
    if (enemy->x > battle_world_w() - enemy->size) {
        enemy->x = battle_world_w() - enemy->size;
    }
    if (enemy->y < enemy->size) {
        enemy->y = enemy->size;
    }
    if (enemy->y > battle_world_h() - enemy->size) {
        enemy->y = battle_world_h() - enemy->size;
    }
    tick_enemy_dust(enemy->mvx, enemy->mvy);
}

static void enemy_face_motion(void) {
    double sp = sqrt(enemy->mvx * enemy->mvx + enemy->mvy * enemy->mvy);
    if (sp < 10) {
        return;
    }
    double ta = atan2(enemy->mvy, enemy->mvx);
    double da = ta - enemy->angle;
    while (da > pi) {
        da = da - 2 * pi;
    }
    while (da < 0 - pi) {
        da = da + 2 * pi;
    }
    double turn = da * clamp(dt * enemy_face_speed, 0, 1);
    double maxturn = enemy_face_max_speed * dt;
    enemy->angle = enemy->angle + clamp(turn, 0 - maxturn, maxturn);
    while (enemy->angle > pi) {
        enemy->angle = enemy->angle - 2 * pi;
    }
    while (enemy->angle < 0 - pi) {
        enemy->angle = enemy->angle + 2 * pi;
    }
}

static void enemy_track_player(void) {
    if (enemy->seen == 0) {
        enemy->px = player->x;
        enemy->py = player->y;
        enemy->pvx = 0;
        enemy->pvy = 0;
        enemy->seen = 1;
        return;
    }
    double vx = 0;
    double vy = 0;
    if (dt > 0) {
        vx = (player->x - enemy->px) / dt;
        vy = (player->y - enemy->py) / dt;
    }
    double sp = sqrt(vx * vx + vy * vy);
    double max_track = joy_speed * CUBE_SPEED_MULT * quick_dash_speed_mult;
    if (sp > max_track) {
        vx = vx / sp * max_track;
        vy = vy / sp * max_track;
    }
    /* Smooth the measured velocity instead of injecting fresh random noise on
     * every frame.  Human aim error is applied once when an attack is chosen;
     * keeping the observation stable lets pursuit and projectile lead agree. */
    enemy->pvx = lerp(enemy->pvx, vx, 0.34);
    enemy->pvy = lerp(enemy->pvy, vy, 0.34);
    enemy->px = player->x;
    enemy->py = player->y;
}

static void enemy_predict(double lead) {
    /* The bot only extrapolates velocity it has already observed.  This is
     * deliberate prediction, not access to future player input. */
    aim_tx = clamp(player->x + enemy->pvx * lead, player->size, battle_world_w() - player->size);
    aim_ty = clamp(player->y + enemy->pvy * lead, player->size, battle_world_h() - player->size);
}

static double enemy_would_hit(void) {
    enemy_predict(enemy_lead);
    double rx = aim_tx - enemy->x;
    double ry = aim_ty - enemy->y;
    double fd = sqrt(rx * rx + ry * ry);
    double pr = player_half();
    double margin = enemy_hit_margin;
    if (sqrt(enemy->pvx * enemy->pvx + enemy->pvy * enemy->pvy) < enemy_still_speed) {
        margin = 0;
    }
    if (fd <= punch_forward_offset + enemy_punch_reach + pr - margin) {
        return 1;
    }
    return 0;
}

static double enemy_in_danger(void) {
    return punch_hits_enemy(player->x, player->y, cos(player->angle), sin(player->angle), punch_reach, punch_width);
}

static double enemy_free_window(void) {
    if (punch_left <= 0 && punch_cd > enemy_punish_react) {
        return 1;
    }
    return 0;
}

static double enemy_flank_score(double side) {
    double dx = player->x - enemy->x;
    double dy = player->y - enemy->y;
    double d = sqrt(dx * dx + dy * dy);
    if (d < 1) {
        d = 1;
    }
    double tx = 0 - dy / d * side;
    double ty = dx / d * side;
    double cx = enemy->x + tx * 120 - dx / d * 18;
    double cy = enemy->y + ty * 120 - dy / d * 18;
    double margin = enemy->size + 18;
    double room = fmin(fmin(cx - margin, battle_world_w() - margin - cx),
                       fmin(cy - margin, battle_world_h() - margin - cy));
    double score = room * 2.0;
    /* Do not orbit into the lane the player is already covering. */
    if (strip_hits_box(player->x, player->y, cos(player->angle), sin(player->angle), punch_forward_offset,
                       punch_forward_offset + punch_reach, punch_width / 2, cx, cy, enemy->angle,
                       enemy_half()) == 1) {
        score = score - 320;
    }
    if (ice_segment_hits(enemy->x, enemy->y, cx, cy, enemy_half()) == 1) {
        score = score - 600;
    }
    if ((side > 0 && enemy->strafe > 0) || (side < 0 && enemy->strafe < 0)) {
        score = score + 10; /* avoid indecisive left/right flicker on ties */
    }
    return score;
}

static void enemy_pick_flank(void) {
    double left = enemy_flank_score(1);
    double right = enemy_flank_score(-1);
    enemy->strafe = left >= right ? 1 : -1;
}

static double enemy_roll_cooldown(void) {
    double r = enemy_cooldown_min + (rand() % 1000) / 1000.0 * (enemy_cooldown_max - enemy_cooldown_min);
    enemy->speed_var = 0.85 + (rand() % 100) / 100.0 * enemy_human_speed_var;
    if (r < enemy_cooldown_min) {
        r = enemy_cooldown_min;
    }
    return r;
}
