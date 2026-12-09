#define PUNCH_CHARGE_SHOT_SCALE 0.49

static double punch_charge_ratio_for_time(double t) {
    if (punch_charge_time <= 0.001) {
        return 0;
    }
    return clamp(t / punch_charge_time, 0, 1);
}

/* Charge rides in the fractional part of the existing punch sequence. Older
 * clients still see a changed sequence; updated clients also recover power. */
static double punch_charge_from_shot(double shot) {
    double frac = shot - floor(shot);
    return clamp(frac / PUNCH_CHARGE_SHOT_SCALE, 0, 1);
}

static double punch_damage_multiplier_for_charge(double level) {
    return 1 + clamp(level, 0, 1) * punch_charge_damage_bonus;
}

static double punch_damage_multiplier(void) {
    return punch_damage_multiplier_for_charge(punch_charge_level);
}

static void cancel_punch_charge(void) {
    punch_charge_active = 0;
    punch_charge_id = -1;
    punch_charge_t = 0;
}

static void start_punch_with_charge(double level) {
    level = clamp(level, 0, 1);
    astra_cancel_parry_for_punch();
    punch->x = player->x;
    punch->y = player->y;
    punch->dx = cos(player->angle);
    punch->dy = sin(player->angle);
    punch->active = 1;
    punch->shot = floor(punch->shot) + 1 + level * PUNCH_CHARGE_SHOT_SCALE;
    punch->hit = 0;
    punch_left = punch_time;
    punch_cd = player_class == CLASS_ORDINARY ? punch_cooldown * 0.80 : punch_cooldown;
    punch_charge_level = level;
    punch_lunge_total = punch_lunge_min + punch_lunge_bonus * level;
    punch_lunge_left = punch_lunge_total;
    cancel_punch_charge();
    queued_punch = 0;
    punch_snd();
}

static void start_punch_now(void) {
    start_punch_with_charge(0);
}

static double punch_visual_stretch_for(double level, double progress) {
    double wave = sin(pi * clamp(progress, 0, 1));
    return punch_stretch_max * (0.55 + 0.45 * clamp(level, 0, 1)) * wave;
}

static double punch_visual_stretch(void) {
    if (death_active() == 1) {
        return 0;
    }
    if (punch_charge_active == 1) {
        /* Charging needs a clear squash-and-stretch tell before release. Keep
         * its range separate from the shorter impact wobble so stronger hold
         * feedback does not make the released punch look rubbery. */
        return punch_charge_stretch_min +
               (punch_charge_stretch_max - punch_charge_stretch_min) *
                   punch_charge_ratio_for_time(punch_charge_t);
    }
    if (punch->active == 1 && punch_left > 0 && punch_time > 0.001) {
        return punch_visual_stretch_for(punch_charge_level, 1 - punch_left / punch_time);
    }
    return 0;
}

static void begin_punch_charge(double id) {
    if (finished != 0 || t_dir == 1 || (game_state == ST_ONLINE && chat_open == 1) ||
        dash_active > 0 || quick_dash_t > 0 || player_stun > 0 || player_block == 1 ||
        astra_state != 0 || player_grabbed() == 1 || punch_left > 0 || punch_cd > 0 ||
        ultimate_visual_busy() == 1 || punch_charge_active == 1) {
        return;
    }
    astra_cancel_parry_for_punch();
    punch_charge_active = 1;
    punch_charge_id = id;
    punch_charge_t = 0;
    queued_punch = 0;
}

static void release_punch_charge(double id) {
    if (punch_charge_active == 0 || id != punch_charge_id) {
        return;
    }
    double level = punch_charge_ratio_for_time(punch_charge_t);
    cancel_punch_charge();
    if (finished != 0 || t_dir == 1 || (game_state == ST_ONLINE && chat_open == 1) ||
        dash_active > 0 || quick_dash_t > 0 || player_stun > 0 || player_block == 1 ||
        astra_state != 0 || player_grabbed() == 1 || punch_left > 0 || punch_cd > 0 ||
        ultimate_visual_busy() == 1) {
        return;
    }
    start_punch_with_charge(level);
}

static void tick_punch_charge(void) {
    if (punch_charge_active == 0) {
        return;
    }
    if (finished != 0 || death_active() == 1 || t_dir == 1 ||
        (game_state == ST_ONLINE && chat_open == 1) || player_stun > 0 || player_grabbed() == 1 ||
        dash_active > 0 || quick_dash_t > 0 || player_block == 1 || astra_state != 0) {
        cancel_punch_charge();
        return;
    }
    punch_charge_t = punch_charge_t + dt;
    if (punch_charge_t > punch_charge_time) {
        punch_charge_t = punch_charge_time;
    }
}

static double station_boom_visual_busy(void) {
    double i = 0;
    while (i < arr_len(station_boom_ts)) {
        if (arr_get(station_boom_ts, i) > 0) {
            return 1;
        }
        i = i + 1;
    }
    return 0;
}

static double ultimate_visual_busy(void) {
    if (gift->active == 1 || universe_active == 1 || boom_t > 0) {
        return 1;
    }
    if (astra_locked() == 1) {
        return 1;
    }
    if (station_boom_visual_busy() == 1) {
        return 1;
    }
    double i = 0;
    while (i < turret_max) {
        if (arr_get(turret_spawn_t, i) > 0) {
            return 1;
        }
        i = i + 1;
    }
    return 0;
}

static void fire_punch(void) {
    if (dash_active > 0 || quick_dash_t > 0 || player_stun > 0 || player_block == 1) {
        return;
    }
    if (astra_state != 0 || player_grabbed() == 1) {
        queued_punch = 0;
        return;
    }
    if (punch_left > 0 || punch_cd > 0) {
        queued_punch = 0;
        return;
    }
    if (ultimate_visual_busy() == 1) {
        queued_punch = 1;
        return;
    }
    start_punch_now();
}

static void start_dash_now(void) {
    cancel_punch_charge();
    punch_lunge_left = 0;
    punch_lunge_total = 0;
    dash_active = 1;
    dash_windup_t = azum_dash_delay;
    dash_t = azum_dash_time;
    dash_dx = cos(player->angle);
    dash_dy = sin(player->angle);
    dash_hit = 0;
    dash_x0 = player->x;
    dash_y0 = player->y;
    dash_travel = 0;
    dash_cd = admin_cheat_nocd() == 1 ? 0 : azum_dash_cd;
    dash_seq = dash_seq + 1;
    dash_pub = 0;
    standard_dash_ability_snd();
    queued_super = 0;
    punch->active = 0;
    punch->hit = 0;
    punch_left = 0;
}

static void fire_quick_dash(void) {
    double jm;
    if (finished != 0 || quick_dash_t > 0 || quick_dash_cd > 0 || player_stun > 0 || player_freeze > 0 ||
        player_grabbed() == 1 || plates_lock_me == 1 || astra_locked() == 1 || player_block == 1) {
        return;
    }
    jm = sqrt(joy.dx * joy.dx + joy.dy * joy.dy);
    if (jm > 0.15) {
        quick_dash_dx = joy.dx / jm;
        quick_dash_dy = joy.dy / jm;
        player_dir_x = quick_dash_dx;
        player_dir_y = quick_dash_dy;
        player->angle = atan2(quick_dash_dy, quick_dash_dx);
    } else {
        quick_dash_dx = cos(player->angle);
        quick_dash_dy = sin(player->angle);
    }
    cancel_punch_charge();
    punch_lunge_left = 0;
    punch_lunge_total = 0;
    quick_dash_t = quick_dash_time;
    quick_dash_boost_t = 0;
    quick_dash_boost_suppressed = 0;
    quick_dash_cd = admin_cheat_nocd() == 1 ? 0 : quick_dash_cd_time;
    punch->active = 0;
    punch->hit = 0;
    punch_left = 0;
    queued_punch = 0;
    dash_snd();
}

static void start_super_effect_now(void);

static void fire_super(void) {
    if (player_grabbed() == 1 || quick_dash_t > 0) {
        queued_super = 0;
        return;
    }
    if (class_is_astra(player_class) == 1) {
        if (astra_state != 0 || player_stun > 0 || player_grabbed() == 1) {
            queued_super = 0;
            return;
        }
        player_block = 0;
        blk_id = -1;
        if (astra_cd > 0 || astra_parry_t > 0 || astra_strike_unlock_t > 0 || astra_grab_ready_t > 0) {
            queued_super = 0;
            return;
        }
        queued_super = 0;
        start_astra_parry_now();
        return;
    }
    if (player_block == 1) {
        queued_super = 0;
        return;
    }
    if (player_class == CLASS_AZUM) {
        if (dash_cd > 0) {
            queued_super = 0;
            return;
        }
        if (player_stun > 0 || player_freeze > 0) {
            queued_super = 0;
            return;
        }
        if (punch_left > 0 || punch_cd > 0 || ultimate_visual_busy() == 1) {
            queued_super = 1;
            return;
        }
        queued_super = 0;
        start_dash_now();
        return;
    }
    if (player_class == CLASS_IZUM) {
        izum_fire_first_ability();
        return;
    }
    if (player_class == CLASS_CODECRACKER) {
        if (codecracker_on() == 0 || super_cd > 0 || codecracker_super_t > 0) {
            queued_super = 0;
            return;
        }
        if (player_stun > 0 || player_freeze > 0) {
            queued_super = 0;
            return;
        }
        if (punch_left > 0 || punch_cd > 0 || ultimate_visual_busy() == 1) {
            queued_super = 1;
            return;
        }
        queued_super = 0;
        codecracker_super_t = codecracker_super_time;
        ability_snd(OVERCLOCK_SOUND);
                return;
    }
    if (player_class != 2 && player_class != 3) {
        return;
    }
    if (super_cd > 0) {
        return;
    }
    if (punch_left > 0 || punch_cd > 0 || gift->active == 1 || universe_active == 1 || boom_t > 0 ||
        station_boom_visual_busy() == 1) {
        queued_super = 1;
        return;
    }
    queued_super = 0;
    punch_left = 0;
    punch->active = 0;
    punch->hit = 0;
    ability_snd(player_class == CLASS_SANTA ? SNOWFLAKE_SOUND : STATION_SOUND);
    if (admin_cheat_nocd() == 1) {
        super_cd = 0;
    } else if (player_class == CLASS_EBUC) {
        super_cd = ebuc_station_cd;
    } else {
        super_cd = super_cd_time;
    }
    start_super_effect_now();
}

static void start_snowflake_now(void) {
    if (finished != 0) return;
    gift->x = player->x; gift->y = player->y;
    gift->x0 = player->x; gift->y0 = player->y;
    gift->dx = cos(player->angle); gift->dy = sin(player->angle);
    gift->active = 1; gift->t = 0;
    gift->shot = gift->shot + 1; gift->pierce = 0;
    if (game_state == ST_ONLINE)
        net_publish_snow(gift->x / battle_world_w(), gift->y / battle_world_h(), gift->dx, gift->dy, gift->shot);
}

static void start_super_effect_now(void) {
    if (finished != 0) return;
    if (player_class == CLASS_SANTA) {
        start_snowflake_now();
        return;
    }
    if (player_class == CLASS_EBUC) {
        place_turret();
        ds_log("Turret placed, alive %g/%g", turret_count_alive(), turret_max);
    }
}

static double snow_is_zigzag(double shot) {
    if (shot < 2) {
        return 0;
    }
    return (((int)floor(shot + 0.5)) % 2) == 0 ? 1 : 0;
}

static double snow_scale_for(double shot) {
    return snow_is_zigzag(shot) == 1 ? 0.9 : 1.0;
}

static double snow_radius_for(double shot) {
    return snow_ball_r * snow_scale_for(shot);
}

static double snow_zigzag_lateral(double t) {
    double period = 0.20 / 1.5;
    double u = fmod(t, period) / period;
    double w;
    if (u < 0) {
        u = u + 1;
    }
    w = u < 0.25 ? 4 * u : (u < 0.75 ? 2 - 4 * u : 4 * u - 4);
    return w * 32.0 * 1.5;
}

static void snow_step_pos(double x0, double y0, double dx, double dy, double t, double shot, double *ox, double *oy) {
    double fwd = super_speed * t;
    double lat = snow_is_zigzag(shot) == 1 ? snow_zigzag_lateral(t) : 0;
    *ox = x0 + dx * fwd - dy * lat;
    *oy = y0 + dy * fwd + dx * lat;
}

static void update_gift(void) {
    if (gift->active == 0) {
        return;
    }
    if (gift->t == 0) {
        gift->x0 = gift->x;
        gift->y0 = gift->y;
    }
    gift->t = gift->t + dt;
    double nx, ny;
    double r = snow_radius_for(gift->shot);
    snow_step_pos(gift->x0, gift->y0, gift->dx, gift->dy, gift->t, gift->shot, &nx, &ny);
    double touched = ice_move_body(&gift->x, &gift->y, r, nx, ny);
    if (game_state == ST_ONLINE) {
        if (gift->t > super_range / super_speed) {
            touched = 1;
        }
    } else {
        snow_chip_enemy_turrets();
        if (circle_hits_enemy(gift->x, gift->y, r) == 1) {
            touched = 1;
        }
        if (gift->t > super_range / super_speed) {
            touched = 1;
        }
    }
    if (touched == 0) {
        return;
    }
    gift->active = 0;
    boom_x = gift->x;
    boom_y = gift->y;
    boom_t = boom_time;
    if (game_state != ST_ONLINE) {
        if (circle_hits_enemy(boom_x, boom_y, super_radius) == 1 && enemy_revive_prot <= 0) {
            freeze_enemy(player_santa_freeze_time_for(player_level), super_freeze_slow);
            enemy_apply_damage_at(player_damage_bonus(player_santa_super_damage()), boom_x, boom_y);
        }
    }
}

static void draw_gift(void) {
    if (gift->active == 0) {
        return;
    }
    double sc = snow_scale_for(gift->shot);
    double hw = 16 * sc;
    double rot = gift->t * 3;
    tex(gift->x - hw, gift->y - hw, SNOWFLAKE_TEX, rot, 0.5 * sc);
}

static void draw_boom_at_r(double x, double y, double bt, double rad) {
    if (bt <= 0) {
        return;
    }
    double p = 1 - bt / boom_time;
    double r = rad * p;
    double fade_in = clamp(p / boom_fade_in, 0, 1);
    double fade_out = clamp(bt / (boom_time * boom_fade_out), 0, 1);
    double a = floor(fade_in * fade_out * 255);
    if (a <= 0) {
        return;
    }
    double c0 = (((unsigned)(int)a) << 24) | 0x00B3E5FC;
    double c1 = (((unsigned)(int)a) << 24) | 0x00E1F5FE;
    ring(x, y, r, 9, c0);
    ring(x, y, r * 0.6, 6, c1);
    circle(x, y, rad * 0.3, c0);
}

static void draw_boom_at(double x, double y, double bt) {
    draw_boom_at_r(x, y, bt, super_radius);
}

static void draw_boom(void) {
    draw_boom_at(boom_x, boom_y, boom_t);
}
