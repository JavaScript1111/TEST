/* Boss fight core logic for the Grounds levels (offline, not online).
 * Every Grounds level is its own boss character with a signature ability
 * (see battle_boss_ability.inc), and beating a boss unlocks the next one.
 * The shared boss kit: the boss shoots at the place where the player stood
 * 2 seconds ago; shots bounce off walls and every bounce leaves a laser
 * that hurts on crossing and fades after 3 seconds (up to 10 at once).
 * Punches cost the boss its big HP pool; past half of it the boss enrages
 * (stage 2): faster shots, longer lasers, double damage. */

#define BOSS_HIST_N 300
#define BOSS_PROJ_N 4
#define BOSS_LASER_N 10

static double boss_time;
static double boss_shot_t;
static double boss_shoot_t;
static double boss_stage;
static double boss_saved_enemy_scale;
static double boss_dash_t;
static double boss_dash_hit;
static double boss_overclock_t;
static double boss_shield_t;
static double boss_hist_x[BOSS_HIST_N];
static double boss_hist_y[BOSS_HIST_N];
static double boss_hist_t[BOSS_HIST_N];
static double boss_hist_head;
static double boss_proj_x[BOSS_PROJ_N];
static double boss_proj_y[BOSS_PROJ_N];
static double boss_proj_vx[BOSS_PROJ_N];
static double boss_proj_vy[BOSS_PROJ_N];
static double boss_proj_life[BOSS_PROJ_N];
static double boss_proj_hit[BOSS_PROJ_N];
static double boss_proj_bx[BOSS_PROJ_N];
static double boss_proj_by[BOSS_PROJ_N];
static double boss_proj_ball[BOSS_PROJ_N];
static double boss_laser_x1[BOSS_LASER_N];
static double boss_laser_y1[BOSS_LASER_N];
static double boss_laser_x2[BOSS_LASER_N];
static double boss_laser_y2[BOSS_LASER_N];
static double boss_laser_left[BOSS_LASER_N];
static double boss_laser_cd[BOSS_LASER_N];
static double boss_laser_n;

static double boss_is_active(void) { return boss_active; }

/* The levels are named Grounds 1..6, one boss per level. */
static const char *boss_level_name(double n) { return ds_concat("Grounds ", ds_num_to_string(n)); }

/* Enraged past half HP: faster shots, longer lasers, double damage. */
static double boss_interval(void) {
    if (boss_stage >= 1) {
        return boss_enrage_interval;
    }
    if (boss_overclock_t > 0) {
        return boss_shot_interval * 0.5;
    }
    return boss_shot_interval;
}

static double boss_laser_life_now(void) {
    if (boss_stage >= 1) {
        return boss_enrage_laser_life;
    }
    return boss_laser_life;
}

static double boss_projectile_damage_now(void) {
    if (boss_stage >= 1) {
        return boss_projectile_damage * boss_enrage_damage_mult;
    }
    return boss_projectile_damage;
}

static double boss_laser_damage_now(void) {
    if (boss_stage >= 1) {
        return boss_laser_damage * boss_enrage_damage_mult;
    }
    return boss_laser_damage;
}

static void boss_clear(void) {
    double i = 0;
    while (i < BOSS_PROJ_N) {
        boss_proj_life[(int)i] = 0;
        boss_proj_hit[(int)i] = 0;
        i = i + 1;
    }
    i = 0;
    while (i < BOSS_LASER_N) {
        boss_laser_left[(int)i] = 0;
        boss_laser_cd[(int)i] = 0;
        i = i + 1;
    }
    boss_laser_n = 0;
    boss_shot_t = 0;
    boss_shoot_t = 0;
    boss_stage = 0;
    boss_time = 0;
    boss_hist_head = 0;
    boss_ability_t = 0;
    boss_dash_t = 0;
    boss_dash_hit = 0;
    boss_overclock_t = 0;
    boss_shield_t = 0;
    egrab_parry_t = 0;
}

static void boss_clear_after_finish(void) {
    double i = 0;
    while (i < BOSS_PROJ_N) {
        boss_proj_life[(int)i] = 0;
        boss_proj_hit[(int)i] = 0;
        i = i + 1;
    }
    i = 0;
    while (i < BOSS_LASER_N) {
        boss_laser_left[(int)i] = 0;
        boss_laser_cd[(int)i] = 0;
        i = i + 1;
    }
    boss_laser_n = 0;
    boss_shoot_t = 0;
    boss_dash_t = 0;
    boss_dash_hit = 0;
    boss_overclock_t = 0;
    boss_shield_t = 0;
    egrab_parry_t = 0;
}

/* The boss is bigger than a normal enemy: enemy_scale swaps, then restores. */
static void boss_init(void) {
    boss_clear();
    boss_saved_enemy_scale = enemy_scale;
    enemy_scale = boss_scale;
    boss_active = 1;
    boss_shot_t = 1.0;
    boss_setup_level();
    enemy_level = 0;
    enemy->max_hp = boss_hp_now();
    enemy->hp = boss_hp_now();
    enemy->size = 25 * boss_scale;
    enemy->x = screen_w / 2;
    enemy->y = enemy_half() + 20;
    enemy->angle = pi / 2;
    enemy->state = 0;
    enemy->state_time = 0;
    enemy->cooldown = 0;
    enemy->hit = 0;
    enemy->freeze = 0;
    enemy->freeze_slow = 1;
    enemy->poison = 0;
    enemy->poison_tick = 0;
    enemy->poison_damage = 0;
    enemy->stun = 0;
    enemy->mvx = 0;
    enemy->mvy = 0;
    enemy->svx = 0;
    enemy->svy = 0;
    player->x = screen_w / 2;
    player->y = screen_h - 120;
    player_vel_reset();
    ds_log("%s started, boss hp %g", boss_level_name(boss_level), boss_hp_now());
}

static void boss_cleanup(void) {
    /* Beating the boss unlocks the next Grounds level. */
    if (finished == 1 && boss_level > ground_won) {
        ground_won = boss_level;
        ds_log("Grounds %g beaten, unlocked up to %g", boss_level, ground_won);
    }
    boss_active = 0;
    boss_clear();
    enemy_scale = boss_saved_enemy_scale;
}

static void boss_record_player(void) {
    double h = boss_hist_head;
    boss_hist_x[(int)h] = player->x;
    boss_hist_y[(int)h] = player->y;
    boss_hist_t[(int)h] = boss_time;
    boss_hist_head = h + 1;
    if (boss_hist_head >= BOSS_HIST_N) {
        boss_hist_head = 0;
    }
}

/* The point where the player was boss_aim_delay seconds ago. */
static void boss_aim_point(double *ax, double *ay) {
    double want = boss_time - boss_aim_delay;
    double best_t = -1;
    double bx = player->x;
    double by = player->y;
    double i = 0;
    while (i < BOSS_HIST_N) {
        double t = boss_hist_t[(int)i];
        if (t <= want && t >= best_t) {
            best_t = t;
            bx = boss_hist_x[(int)i];
            by = boss_hist_y[(int)i];
        }
        i = i + 1;
    }
    *ax = bx;
    *ay = by;
}

static void boss_spawn_laser(double x1, double y1, double x2, double y2) {
    if (dist(x1, y1, x2, y2) < 12) {
        return;
    }
    /* At most boss_max_lasers lasers live at once: the oldest one drops. */
    if (boss_laser_n >= boss_max_lasers) {
        double i = 0;
        while (i < BOSS_LASER_N - 1) {
            boss_laser_x1[(int)i] = boss_laser_x1[(int)i + 1];
            boss_laser_y1[(int)i] = boss_laser_y1[(int)i + 1];
            boss_laser_x2[(int)i] = boss_laser_x2[(int)i + 1];
            boss_laser_y2[(int)i] = boss_laser_y2[(int)i + 1];
            boss_laser_left[(int)i] = boss_laser_left[(int)i + 1];
            boss_laser_cd[(int)i] = boss_laser_cd[(int)i + 1];
            i = i + 1;
        }
        boss_laser_n = boss_max_lasers - 1;
    }
    double n = boss_laser_n;
    boss_laser_x1[(int)n] = x1;
    boss_laser_y1[(int)n] = y1;
    boss_laser_x2[(int)n] = x2;
    boss_laser_y2[(int)n] = y2;
    boss_laser_left[(int)n] = boss_laser_life_now();
    boss_laser_cd[(int)n] = 0;
    boss_laser_n = n + 1;
}

static void boss_fire(void) {
    double ax = player->x;
    double ay = player->y;
    boss_aim_point(&ax, &ay);
    double dx = ax - enemy->x;
    double dy = ay - enemy->y;
    double d = sqrt(dx * dx + dy * dy);
    if (d < 1) {
        dx = player->x - enemy->x;
        dy = player->y - enemy->y;
        d = sqrt(dx * dx + dy * dy);
    }
    if (d < 1) {
        dx = 1;
        dy = 0;
        d = 1;
    }
    dx = dx / d;
    dy = dy / d;
    enemy->angle = atan2(dy, dx);
    double i = 0;
    while (i < BOSS_PROJ_N) {
        if (boss_proj_life[(int)i] <= 0) {
            boss_proj_x[(int)i] = enemy->x + dx * 40;
            boss_proj_y[(int)i] = enemy->y + dy * 40;
            boss_proj_vx[(int)i] = dx * boss_projectile_speed;
            boss_proj_vy[(int)i] = dy * boss_projectile_speed;
            boss_proj_life[(int)i] = boss_projectile_life;
            boss_proj_hit[(int)i] = 0;
            boss_proj_ball[(int)i] = 0;
            boss_proj_bx[(int)i] = boss_proj_x[(int)i];
            boss_proj_by[(int)i] = boss_proj_y[(int)i];
            boss_shoot_t = 0.25;
            ds_log("boss shot at old player position");
            return;
        }
        i = i + 1;
    }
}

/* Ability and hazard ticks live in battle_boss_ability.inc. */

static void boss_tick_projectiles(void) {
    double i = 0;
    while (i < BOSS_PROJ_N) {
        if (boss_proj_life[(int)i] > 0) {
            boss_proj_life[(int)i] = boss_proj_life[(int)i] - dt;
            if (boss_proj_life[(int)i] <= 0) {
                boss_proj_life[(int)i] = 0;
            } else {
                double r = 10;
                double bounced = 0;
                if (boss_proj_ball[(int)i] == 1) {
                    r = boss_ball_radius;
                }
                boss_proj_x[(int)i] = boss_proj_x[(int)i] + boss_proj_vx[(int)i] * dt;
                boss_proj_y[(int)i] = boss_proj_y[(int)i] + boss_proj_vy[(int)i] * dt;
                if (boss_proj_x[(int)i] < r) {
                    boss_proj_x[(int)i] = r;
                    boss_proj_vx[(int)i] = 0 - boss_proj_vx[(int)i];
                    bounced = 1;
                }
                if (boss_proj_x[(int)i] > screen_w - r) {
                    boss_proj_x[(int)i] = screen_w - r;
                    boss_proj_vx[(int)i] = 0 - boss_proj_vx[(int)i];
                    bounced = 1;
                }
                if (boss_proj_y[(int)i] < r) {
                    boss_proj_y[(int)i] = r;
                    boss_proj_vy[(int)i] = 0 - boss_proj_vy[(int)i];
                    bounced = 1;
                }
                if (boss_proj_y[(int)i] > screen_h - r) {
                    boss_proj_y[(int)i] = screen_h - r;
                    boss_proj_vy[(int)i] = 0 - boss_proj_vy[(int)i];
                    bounced = 1;
                }
                /* Every bounce leaves a laser behind the flying shot. */
                if (bounced == 1) {
                    boss_spawn_laser(boss_proj_bx[(int)i], boss_proj_by[(int)i], boss_proj_x[(int)i],
                                     boss_proj_y[(int)i]);
                    boss_proj_bx[(int)i] = boss_proj_x[(int)i];
                    boss_proj_by[(int)i] = boss_proj_y[(int)i];
                }
                if (boss_proj_hit[(int)i] == 0 &&
                    dist(boss_proj_x[(int)i], boss_proj_y[(int)i], player->x, player->y) < player_half() + r) {
                    boss_proj_hit[(int)i] = 1;
                    if (revive_prot <= 0) {
                        double dmg = boss_projectile_damage_now();
                        if (boss_proj_ball[(int)i] == 1) {
                            dmg = boss_ball_damage_now();
                        }
                        if (take_damage_at(dmg, boss_proj_x[(int)i], boss_proj_y[(int)i]) == 1) {
                            return;
                        }
                    }
                }
            }
        }
        i = i + 1;
    }
}

static void boss_tick_lasers(void) {
    double i = 0;
    while (i < boss_laser_n) {
        boss_laser_left[(int)i] = boss_laser_left[(int)i] - dt;
        if (boss_laser_cd[(int)i] > 0) {
            boss_laser_cd[(int)i] = boss_laser_cd[(int)i] - dt;
            if (boss_laser_cd[(int)i] < 0) {
                boss_laser_cd[(int)i] = 0;
            }
        }
        if (boss_laser_left[(int)i] <= 0) {
            double k = i;
            while (k < boss_laser_n - 1) {
                boss_laser_x1[(int)k] = boss_laser_x1[(int)k + 1];
                boss_laser_y1[(int)k] = boss_laser_y1[(int)k + 1];
                boss_laser_x2[(int)k] = boss_laser_x2[(int)k + 1];
                boss_laser_y2[(int)k] = boss_laser_y2[(int)k + 1];
                boss_laser_left[(int)k] = boss_laser_left[(int)k + 1];
                boss_laser_cd[(int)k] = boss_laser_cd[(int)k + 1];
                k = k + 1;
            }
            boss_laser_n = boss_laser_n - 1;
        } else {
            /* Touching a laser costs HP, then it needs a short rest. */
            if (boss_laser_cd[(int)i] <= 0 && revive_prot <= 0) {
                double d = boss_seg_dist(player->x, player->y, boss_laser_x1[(int)i], boss_laser_y1[(int)i],
                                         boss_laser_x2[(int)i], boss_laser_y2[(int)i]);
                if (d < player_half() + boss_laser_half_w) {
                    boss_laser_cd[(int)i] = 0.8;
                    double mx = (boss_laser_x1[(int)i] + boss_laser_x2[(int)i]) / 2;
                    double my = (boss_laser_y1[(int)i] + boss_laser_y2[(int)i]) / 2;
                    if (take_damage_at(boss_laser_damage_now(), mx, my) == 1) {
                        return;
                    }
                }
            }
            i = i + 1;
        }
    }
}

static void boss_tick(void) {
    if (finished != 0) {
        return;
    }
    boss_time = boss_time + dt;
    boss_record_player();
    if (boss_shoot_t > 0) {
        boss_shoot_t = boss_shoot_t - dt;
        if (boss_shoot_t < 0) {
            boss_shoot_t = 0;
        }
    }
    /* The one boss has two stages: past half of its HP it enrages. */
    double frac = 1;
    if (enemy->max_hp > 0) {
        frac = enemy->hp / enemy->max_hp;
    }
    double stage = 0;
    if (frac <= 0.5) {
        stage = 1;
    }
    if (stage > boss_stage) {
        boss_stage = stage;
        ds_gfx_shake(4, 0.15);
        ds_log("Grounds %g boss enraged, stage %g", boss_level, boss_stage);
    }
    boss_tick_poison();
    if (finished != 0) {
        return;
    }
    if (enemy->freeze > 0) {
        enemy->freeze = enemy->freeze - dt;
        if (enemy->freeze < 0) {
            enemy->freeze = 0;
        }
    }
    if (enemy->stun > 0) {
        enemy->stun = enemy->stun - dt;
        if (enemy->stun < 0) {
            enemy->stun = 0;
        }
    }
    /* The boss slowly walks toward the player. */
    double dx = player->x - enemy->x;
    double dy = player->y - enemy->y;
    double d = sqrt(dx * dx + dy * dy);
    if (d > 0.001) {
        enemy->angle = atan2(dy, dx);
    }
    double spd = boss_speed * CUBE_SPEED_MULT;
    if (boss_dash_t > 0) {
        spd = spd * boss_dash_speed_mult;
    }
    if (boss_overclock_t > 0) {
        spd = spd * 1.9;
    }
    if (enemy->freeze > 0) {
        spd = spd * enemy->freeze_slow;
    }
    if (enemy->stun > 0 || punch_enemy_push_left > 0) {
        spd = 0;
    }
    if (d > 1 && spd > 0) {
        enemy->x = enemy->x + dx / d * spd * dt;
        enemy->y = enemy->y + dy / d * spd * dt;
        if (enemy->x < enemy_half()) {
            enemy->x = enemy_half();
        }
        if (enemy->x > screen_w - enemy_half()) {
            enemy->x = screen_w - enemy_half();
        }
        if (enemy->y < enemy_half()) {
            enemy->y = enemy_half();
        }
        if (enemy->y > screen_h - enemy_half()) {
            enemy->y = screen_h - enemy_half();
        }
    }
    boss_shot_t = boss_shot_t - dt;
    if (boss_shot_t <= 0) {
        boss_fire();
        boss_shot_t = boss_interval();
    }
    boss_tick_projectiles();
    if (finished != 0) {
        return;
    }
    boss_tick_ability();
    tick_enemy_gift();
    if (finished != 0) {
        return;
    }
    boss_tick_lasers();
}
