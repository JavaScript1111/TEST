static double winter_theme_on(void) {
    /* Online New Year is available to every account. An explicit theme choice
     * affects the visuals only; offline flags fall back to ordinary. */
    if (active_theme_mode() != 1) {
        return 0;
    }
    return seasonal_content_allowed();
}

/* Offline (Solo) winter rounds roll 50/50 between snow and slippery ice. */
static double solo_ice_active(void) {
    if (game_state != ST_SOLO) {
        return 0;
    }
    if (winter_theme_on() != 1) {
        return 0;
    }
    return solo_ice_floor == 1 ? 1 : 0;
}

static const char *arena_ground_tex(void) {
    if (winter_theme_on() == 1) {
        if (solo_ice_active() == 1) {
            if (ice_tex_ok == 1) {
                return ICE_TEX;
            }
            if (snow_tex_ok == 1) {
                return SNOW_TEX;
            }
        } else if (snow_tex_ok == 1) {
            return SNOW_TEX;
        }
    }
    return GRASS;
}

static double arena_ground_rgb(void) {
    if (winter_theme_on() == 1) {
        if (solo_ice_active() == 1) {
            if (ice_tex_ok == 1) {
                return ice_ground_rgb;
            }
            if (snow_tex_ok == 1) {
                return snow_ground_rgb;
            }
        } else if (snow_tex_ok == 1) {
            return snow_ground_rgb;
        }
    }
    return grass_ground_rgb;
}

static void draw_arena_background(void) {
    const char *ground = arena_ground_tex();
    double first_x = floor(battle_camera_x / arena_tile_size) * arena_tile_size;
    double first_y = floor(battle_camera_y / arena_tile_size) * arena_tile_size;
    double last_x = battle_camera_x + screen_w + arena_tile_size;
    double last_y = battle_camera_y + screen_h + arena_tile_size;
    /* The translated viewport is only a slice of the larger grass field. */
    rect(battle_camera_x, battle_camera_y, screen_w, screen_h, arena_ground_rgb());
    if (tex_ready(ground) == 0) {
        return;
    }
    double y = first_y;
    while (y < last_y) {
        double x = first_x;
        while (x < last_x) {
            tex(x, y, ground, 0, 1);
            x = x + arena_tile_size;
        }
        y = y + arena_tile_size;
    }
}

static double snow_active(void) {
    /* During the kill animation all snowflakes, rain and hail disappear:
     * the death sequence owns the frame, so winter precipitation is hidden
     * (and snow_t is frozen by update_weather) until the animation ends. */
    if (death_active() == 1) {
        return 0;
    }
    if (game_state == ST_SOLO || game_state == ST_ONLINE) {
        return winter_theme_on();
    }
    return 0;
}

static void update_weather(void) {
    if (snow_active() == 0) {
        return;
    }
    snow_t = snow_t + dt;
    if (snow_t > 100000) {
        snow_t = 0;
    }
}

static double hash01(double i) {
    double v = sin(i * 127.1 + 11.7) * 43758.5453;
    return v - floor(v);
}

static double frac01(double v) {
    return v - floor(v);
}

/* Battle snow is anchored to the arena, rather than painted at fixed HUD
 * coordinates. Repeating the local pattern keeps a full snowfall visible
 * across the map while the camera makes every flake travel with the world. */
static double snow_world_screen_coord(double hash, double camera, double view, double margin) {
    double span = view + margin * 2;
    if (span <= 0) {
        return 0;
    }
    return -margin + frac01(hash - camera / span) * span;
}

static void flake_grow(double count) {
    while (flake_cached < count) {
        double k = 0;
        while (k < flake_fields) {
            arr_push(flake_cache, -1);
            k = k + 1;
        }
        flake_cached = flake_cached + 1;
    }
}

static void flake_refresh(double b, double i, double cyc) {
    arr_set(flake_cache, b, cyc);
    arr_set(flake_cache, b + 3, hash01(i * 7 + cyc * 131 + 1));
    arr_set(flake_cache, b + 4, hash01(i * 13 + cyc * 197 + 2));
    arr_set(flake_cache, b + 5, hash01(i * 29 + cyc * 57 + 3));
    arr_set(flake_cache, b + 6, hash01(i * 17 + cyc * 83 + 4));
}

static void draw_winter_precipitation(void) {
    double i = 0;
    while (i < event_rain_drops) {
        double h1 = hash01(i * 31 + 17);
        double h2 = hash01(i * 47 + 29);
        double ph = frac01(snow_t / (0.65 + h1 * 0.45) + h2);
        double x = snow_world_screen_coord(h1, battle_camera_x, screen_w, 4) + sin(snow_t * 2.1 + i) * 4;
        double y = snow_world_screen_coord(ph, battle_camera_y, screen_h, 4);
        line(x, y, x - 1.2, y + 4.2, 0.8, 0x8FB7D5E8);
        i = i + 1;
    }
    i = 0;
    while (i < event_hail_particles) {
        double h1 = hash01(i * 53 + 41);
        double h2 = hash01(i * 71 + 59);
        double ph = frac01(snow_t / (0.9 + h1 * 0.5) + h2);
        double x = snow_world_screen_coord(h1, battle_camera_x, screen_w, 3);
        double y = snow_world_screen_coord(ph, battle_camera_y, screen_h, 3);
        circle(x, y, 0.9 + 0.35 * hash01(i * 11 + 7), 0xBFE6F2FF);
        i = i + 1;
    }
}

static void draw_snow(void) {
    if (snow_active() == 0) {
        return;
    }
    flake_grow(event_flakes);
    double i = 0;
    while (i < event_flakes) {
        double b = i * flake_fields;
        double h1 = arr_get(flake_cache, b + 1);
        double h2 = arr_get(flake_cache, b + 2);
        if (h1 < 0) {
            h1 = hash01(i);
            h2 = hash01(i + 91);
            arr_set(flake_cache, b + 1, h1);
            arr_set(flake_cache, b + 2, h2);
        }
        double life = 2.2 + 2.6 * h1;
        double cyc = floor(snow_t / life + h2);
        if (arr_get(flake_cache, b) != cyc) {
            flake_refresh(b, i, cyc);
        }
        double ph = frac01(snow_t / life + h2);
        double hx = arr_get(flake_cache, b + 3);
        double hy = arr_get(flake_cache, b + 4);
        double hs = arr_get(flake_cache, b + 5);
        double hr = arr_get(flake_cache, b + 6);
        double s0 = 0.3 + 0.7 * hs;
        double s = s0 * (1 - ph);
        if (s > 0.02) {
            double xx = snow_world_screen_coord(hx, battle_camera_x, screen_w, 36);
            double yy = snow_world_screen_coord(hy, battle_camera_y, screen_h, 36);
            double hw = 32 * s;
            tex(xx - hw, yy - hw, SNOWFLAKE_TEX, hr * 2 * pi, s);
        }
        i = i + 1;
    }
    draw_winter_precipitation();
}

