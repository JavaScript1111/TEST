static double prev_look[4];
static double blend_t[4];

static double fighter_look_of(double slot) { return arr_get(fighter_looks, slot); }

static double fighter_pose_of(double slot, double punching) {
    if (punching == 2) {
        return 2;
    }
    return punching == 1 && arr_get(fighter_swings, slot) == 1 ? 1 : 0;
}

static void resolve_fighter_look(double slot, double cls, double skin) {
    const char *nick = NULL;
    double wanted;
    if (slot == FLOOK_ME) {
        nick = net_login_nick();
    } else if (slot >= FLOOK_REMOTE) {
        nick = net_player_nick((int)(slot - FLOOK_REMOTE));
    }
    wanted = nick && cls == CLASS_AZUM && skin == SKIN_MEME && meme_skin_nick(nick) == 1
                 ? LOOK_MEME
                 : (cls == CLASS_CODECRACKER
                        ? (slot == FLOOK_BOT ? codecracker_enemy_match_look() : codecracker_match_look())
                        : class_look(cls, skin));
    double current = arr_get(fighter_looks, slot);
    if (look_ready(wanted) == 1) {
        /* When the look actually changes, start a smooth blend. */
        if (current != wanted) {
            prev_look[(int)slot] = current;
            blend_t[(int)slot] = 1.0;
        } else {
            prev_look[(int)slot] = LOOK_NONE;
            blend_t[(int)slot] = 0.0;
        }
        /* Publish the matching idle and legacy-punch sprite pair atomically. */
        arr_set(fighter_looks, slot, wanted);
        arr_set(fighter_swings, slot, 1);
        return;
    }
    /* Fall back to solid cube only when texture upload fails. */
    arr_set(fighter_looks, slot, LOOK_NONE);
    arr_set(fighter_swings, slot, 0);
}

static void resolve_fighter_looks(void) {
    resolve_fighter_look(FLOOK_ME, player_class, current_skin());
    if (game_state == ST_ONLINE) {
        double i = 0;
        while (i < max_players) {
            double b = i * remote_fields;
            resolve_fighter_look(FLOOK_REMOTE + i, arr_get(remotes, b + 10), arr_get(remotes, b + 11));
            i = i + 1;
        }
        return;
    }
    resolve_fighter_look(FLOOK_BOT, enemy_class, enemy_skin);
}

/* Draw one shadow blur tap; skip zero alpha since engine maps alpha 0 to opaque. */
static void shadow_tap_circle(double x, double y, double r, double a) {
    unsigned ai = (unsigned)(int)(a + 0.5);
    if (ai < 1) {
        return;
    }
    circle(x, y, r, ((uint32_t)ai) << 24);
}

static void shadow_tap_tex(double x, double y, double half_px, double scale, const char *name, double ang, double a) {
    unsigned ai = (unsigned)(int)(a + 0.5);
    if (ai < 1) {
        return;
    }
    tex_tint(x - half_px, y - half_px, name, ang, scale, ((uint32_t)ai) << 24);
}

/* Draw 5-tap blurred circular shadow. */
static void draw_shadow_blur_circle(double cx, double cy, double r, double alpha, double blur) {
    double rr = blur * 0.72 * 0.70710678;
    double tap = alpha * 0.18;
    shadow_tap_circle(cx, cy, r, alpha * 0.28);
    shadow_tap_circle(cx + rr, cy + rr, r, tap);
    shadow_tap_circle(cx - rr, cy + rr, r, tap);
    shadow_tap_circle(cx - rr, cy - rr, r, tap);
    shadow_tap_circle(cx + rr, cy - rr, r, tap);
}

/* Draw 5-tap blurred sprite shadow. */
static void draw_shadow_blur_tex(double cx, double cy, double half_px, double scale, const char *name, double ang,
                                 double alpha, double blur) {
    double rr = blur * 0.72 * 0.70710678;
    double tap = alpha * 0.18;
    shadow_tap_tex(cx, cy, half_px, scale, name, ang, alpha * 0.28);
    shadow_tap_tex(cx + rr, cy + rr, half_px, scale, name, ang, tap);
    shadow_tap_tex(cx - rr, cy + rr, half_px, scale, name, ang, tap);
    shadow_tap_tex(cx - rr, cy - rr, half_px, scale, name, ang, tap);
    shadow_tap_tex(cx + rr, cy - rr, half_px, scale, name, ang, tap);
}

/* Draw semi-transparent motion-blur sprites along recent movement vector. */
static void draw_motion_ghosts(double x, double y, double dx, double dy, double half_px, double scale,
                               const char *name, double ang) {
    double trail_fade = death_trail_alpha();
    if (finished != 0 || trail_fade <= 0) {
        return;
    }
    double len = sqrt(dx * dx + dy * dy);
    double lim = half_px * 1.1;
    if (len < 2) {
        return;
    }
    if (len > lim) {
        dx = dx / len * lim;
        dy = dy / len * lim;
        len = lim;
    }
    /* Scale trail opacity with square root of speed. */
    double a = 0.40 * sqrt(len / lim) * trail_fade;
    if (a < 0.02) {
        return;
    }
    int i = 1;
    while (i <= 4) {
        double t = i / 5.0;
        double ga = a * (1 - t);
        unsigned ai = (unsigned)(int)(ga * 255.0 + 0.5);
        if (ai >= 1) {
            tex_tint(x - dx * t - half_px, y - dy * t - half_px, name, ang, scale, ((uint32_t)ai) << 24);
        }
        i = i + 1;
    }
}

/* Render art a little larger than its collision body. The hit and movement
 * code intentionally continues to use cube_scale and player/enemy_scale. */
static double fighter_sprite_scale(double gameplay_scale) {
    return cube_scale * gameplay_scale * 1.12;
}

static double fighter_sprite_half(double gameplay_scale) {
    return 25 * fighter_sprite_scale(gameplay_scale);
}

static void draw_fighter_shadow(double x, double y, double ang, double look, double punching, double alpha) {
    if (alpha <= 0) {
        return;
    }
    double half_px = fighter_sprite_half(player_scale);
    double sprite_scale = fighter_sprite_scale(player_scale);
    double sx = x - shadow_off;
    double sy = y + shadow_off;
    double a = shadow_alpha * 2.5 * clamp(alpha, 0, 1);
    if (look == LOOK_NONE) {
        draw_shadow_blur_circle(sx, sy, half_px, a, half_px * 0.07);
        return;
    }
    draw_shadow_blur_tex(sx, sy, half_px, sprite_scale, look_tex(look, punching), sprite_a(ang), a, half_px * 0.07);
}

static void draw_solid_cube_sunlight(double x, double y, double half_px) {
    rect(x - half_px, y - half_px, half_px * 2, half_px * 0.42, 0x22FFFFFF);
    rect(x + half_px * 0.58, y - half_px, half_px * 0.42, half_px * 2, 0x32FFFFFF);
}

static void draw_cube_sunlight(double x, double y, double half_px, const char *name, double ang, double scale) {
    tex_sunlight(x - half_px, y - half_px, name, ang, scale);
}

/* Lighting must not reveal which fighter is local. Use one restrained strength
 * for every class, skin and slot so the player, solo bot and online opponents
 * receive exactly the same highlight. */
static double fighter_sunlight_strength(double look) {
    (void)look;
    return 0.70;
}

static void draw_fighter_sunlight(double x, double y, double half_px, const char *name, double ang, double scale,
                                   double look) {
    tex_sunlight_strength(x - half_px, y - half_px, name, ang, scale, fighter_sunlight_strength(look));
}

/* Combat uses the class's full legacy idle/punch PNG pair.  These sprites
 * belong to fighters only; arena and ground rendering deliberately stay out of
 * this selection path. */
static void draw_fighter_body_stretched(double x, double y, double ang, double look, double punching, double alpha,
                                         double stretch) {
    double blend = blend_t[0];
    double prev = prev_look[0];
    double sprite_scale = fighter_sprite_scale(player_scale);
    /* Ordinary punches keep the cube's proportions fixed. */
    stretch = clamp(stretch, 0, punch_stretch_max);
    /* Fighter art faces upward before sprite_a() rotates it, so local Y is the
     * attack axis. Compress local X a little to reinforce the impact stretch. */
    double cross_scale = sprite_scale * (1 - stretch * 0.28);
    double forward_scale = sprite_scale * (1 + stretch);
    double half_px = fighter_sprite_half(player_scale);
    double stretch_half_x = 25 * cross_scale;
    double stretch_half_y = 25 * forward_scale;
    const char *art;
    if (alpha <= 0) {
        return;
    }
    if (look == LOOK_NONE) {
        if (blend > 0 && prev != LOOK_NONE && look_ready(prev) == 1) {
            tex_tint(x - half_px, y - half_px, look_tex(prev, punching), sprite_a(ang), sprite_scale,
                     (uint32_t)(int)(blend * 255.0));
        }
        rect(x - half_px, y - half_px, 2 * half_px, 2 * half_px, ui_alpha_color(fighter_fallback_rgb, alpha));
        draw_solid_cube_sunlight(x, y, half_px);
        return;
    }
    if (blend > 0 && prev != LOOK_NONE && look_ready(prev) == 1) {
        tex_tint(x - half_px, y - half_px, look_tex(prev, punching), sprite_a(ang), sprite_scale,
                 (uint32_t)(int)(blend * 255.0));
    }
    art = look_tex(look, punching);
    if (alpha >= 1) {
        if (stretch > 0.0001) {
            tex_stretch(x - stretch_half_x, y - stretch_half_y, art, sprite_a(ang), cross_scale, forward_scale);
        } else {
            tex(x - half_px, y - half_px, art, sprite_a(ang), sprite_scale);
        }
        draw_fighter_sunlight(x, y, half_px, art, sprite_a(ang), sprite_scale, look);
    } else {
        /* The shared death collapse fades the fallen fighter out. */
        tex_alpha(x - half_px, y - half_px, art, sprite_a(ang), sprite_scale, alpha);
    }
}

static void draw_fighter_body(double x, double y, double ang, double look, double punching, double alpha) {
    draw_fighter_body_stretched(x, y, ang, look, punching, alpha, 0);
}

/* Draw fighter sprite with optional flat color tint. */
/* Draw a small cube trail behind the fighter during a dash.
 * Each cube uses the fighter's own sprite scaled down, fading behind. */
static void draw_dash_cube_trail(double x, double y, double ang, double look, double punching,
                                  double scale) {
    double trail_fade = death_trail_alpha();
    if (finished != 0 || look == LOOK_NONE || trail_fade <= 0) {
        return;
    }
    int i = 1;
    while (i <= 3) {
        double t = i / 4.0;
        double alpha = 0.35 * (1.0 - t) * trail_fade;
        unsigned ai = (unsigned)(int)(alpha * 255.0 + 0.5);
        if (ai >= 1) {
            double small_scale = fighter_sprite_scale(scale) * 0.35;
            double half_small = 25 * small_scale;
            tex_tint(x - cos(ang) * 14 * i - half_small,
                     y - sin(ang) * 14 * i - half_small,
                     look_tex(look, punching), sprite_a(ang), small_scale,
                     ((uint32_t)ai) << 24);
        }
        i = i + 1;
    }
}

static void draw_fighter_tint(double x, double y, double ang, double look, double punching, double scale, double tint) {
    if (tint <= 0 || look == LOOK_NONE) {
        return;
    }
    double half_px = fighter_sprite_half(scale);
    tex_tint(x - half_px, y - half_px, look_tex(look, punching), sprite_a(ang), fighter_sprite_scale(scale),
             (uint32_t)(int)tint);
}

/* Decrease blend timers every frame so sprite changes fade smoothly. */
static void tick_fighter_blends(void) {
    int i;
    for (i = 0; i < 4; i++) {
        if (blend_t[i] > 0) {
            blend_t[i] = blend_t[i] - 0.10;
            if (blend_t[i] < 0) {
                blend_t[i] = 0;
            }
        }
    }
}
