static double shade(double rgb, double k) {
    double a = floor(rgb / 16777216);
    double body = rgb - a * 16777216;
    double r = floor(body / 65536);
    double g = floor(body / 256) - r * 256;
    double b = body - floor(body / 256) * 256;
    return a * 16777216 + floor(r * k) * 65536 + floor(g * k) * 256 + floor(b * k);
}

static double blend_color(double a, double b, double t) {
    double aa = floor(a / 16777216);
    double ar = floor((a - aa * 16777216) / 65536);
    double ag = floor((a - aa * 16777216) / 256) - ar * 256;
    double ab = (a - aa * 16777216) - floor((a - aa * 16777216) / 256) * 256;
    double ba = floor(b / 16777216);
    double br = floor((b - ba * 16777216) / 65536);
    double bg = floor((b - ba * 16777216) / 256) - br * 256;
    double bb = (b - ba * 16777216) - floor((b - ba * 16777216) / 256) * 256;
    double ra = aa + (ba - aa) * t;
    double rr = ar + (br - ar) * t;
    double rg = ag + (bg - ag) * t;
    double rb = ab + (bb - ab) * t;
    return floor(ra) * 16777216 + floor(rr) * 65536 + floor(rg) * 256 + floor(rb);
}

static double locked_bg(void) { return shade(ui_purple, locked_shade); }

static double locked_text(void) { return locked_text_alpha * 16777216 + text_color; }

static double fade_color(double rgb, double t, double fade) {
    double a = clamp(t / fade, 0, 1);
    /* Smoothstep: message text eases in and out instead of ramping linearly. */
    a = a * a * (3 - 2 * a);
    return (1 + floor(a * 254)) * 0x1000000 + rgb;
}

static double hit_rect(double px, double py, double x, double y, double w, double h) {
    if (px >= x && px <= x + w && py >= y && py <= y + h) {
        return 1;
    }
    return 0;
}

static void ctext(const char *s, double y, uint32_t c) { text(s, (screen_w - text_ink_width(s)) / 2, y, c); }

static void ctext_scaled(const char *s, double y, uint32_t c, double scale) {
    text_scaled(s, (screen_w - text_ink_width(s) * scale) / 2, y, c, scale);
}

static void ctext_fade(const char *s, double y, uint32_t rgb, double t, double fade) {
    ctext(s, y, fade_color(rgb, t, fade));
}

static void text_in_box(const char *label, double x, double y, double w, double h, uint32_t c, double scale) {
    double tw = text_ink_width(label) * scale;
    double th = text_ink_height(label) * scale;
    double tt = text_ink_top(label) * scale;
    text_scaled(label, x + (w - tw) / 2, y + (h - th) / 2 - tt + 1.5, c, scale);
}

static void text_in_field(const char *label, double x, double y, double h, uint32_t c, double scale) {
    double th = text_ink_height(label) * scale;
    double tt = text_ink_top(label) * scale;
    text_scaled(label, x, y + (h - th) / 2 - tt + 1.5, c, scale);
}

static double fit_text_scale(const char *s, double w, double max_scale) {
    double tw = text_ink_width(s);
    if (tw <= 0 || w <= 0) {
        return max_scale;
    }
    double sc = w / tw;
    if (sc > max_scale) {
        sc = max_scale;
    }
    return sc;
}

static void centered_text(const char *label, double x, double w, double y, uint32_t c, double scale) {
    double tw = text_ink_width(label) * scale;
    text_scaled(label, x + (w - tw) / 2, y, c, scale);
}

/* Draw cups and candies counters side by side. */
static void money_pair(const char *left, const char *right, double x, double y, double scale, double gap) {
    double lw = text_ink_width(left) * scale;
    text_scaled(left, x, y, text_color, scale);
    text_scaled(right, x + lw + gap, y, text_color, scale);
}

static uint32_t efy_gradient_color(double t, double phase, int index) {
    const double shimmer = 0.045 * sin(phase * 2.1 - index * 1.2);
    const double gold_r = 1.0, gold_g = 0.78, gold_b = 0.20;
    const double purple_r = 0.64, purple_g = 0.30, purple_b = 1.0;
    t = clamp(t + shimmer, 0, 1);
    uint32_t r = (uint32_t)floor((gold_r + (purple_r - gold_r) * t) * 255 + 0.5);
    uint32_t g = (uint32_t)floor((gold_g + (purple_g - gold_g) * t) * 255 + 0.5);
    uint32_t b = (uint32_t)floor((gold_b + (purple_b - gold_b) * t) * 255 + 0.5);
    return RGB(0,0,0) | (r << 16) | (g << 8) | b;
}

static void draw_efy_gradient_nick(const char *nick, double x, double y, double scale) {
    if (!nick || !admin_nick_equal(nick, "Efy")) return;
    double phase = gift_shimmer_time();
    int len = (int)strlen(nick);
    for (int i = 0; i < len; i++) {
        char glyph[2] = {nick[i], 0};
        double t = len > 1 ? (double)i / (double)(len - 1) : 0;
        text_scaled(glyph, x, y, efy_gradient_color(t, phase, i), scale);
        x += text_ink_width(glyph) * scale;
    }
}

static const char *verified_nick_list[] = {"Dimasi4ek229", "USER"};

static double nick_has_verified_badge(const char *nick) {
    for (int i = 0; i < (int)(sizeof(verified_nick_list) / sizeof(verified_nick_list[0])); i++) {
        if (admin_nick_equal(nick, verified_nick_list[i]) == 1) return 1;
    }
    return 0;
}

static double nick_badge_size(const char *nick, double scale) {
    if (nick_has_verified_badge(nick) == 0) return 0;
    return clamp(text_ink_height(nick) * scale * 0.9, 10, 15);
}

static double nick_render_width(const char *nick, double scale) {
    double width = text_ink_width(nick) * scale;
    double badge = nick_badge_size(nick, scale);
    return width + (badge > 0 ? badge + 2 * scale : 0);
}

static void draw_nick_verified_badge(const char *nick, double x, double y, double scale) {
    double size = nick_badge_size(nick, scale);
    double text_w, text_h, top, cx, cy, r, thick;
    if (size <= 0) return;
    text_w = text_ink_width(nick) * scale;
    text_h = text_ink_height(nick) * scale;
    top = y + text_ink_top(nick) * scale;
    r = size * 0.5;
    cx = x + text_w + 2 * scale + r;
    cy = top + text_h * 0.5;
    thick = fmax(1.2, size * 0.12);
    circle(cx, cy, r, 0xFF3898E8u);
    ring(cx, cy, r, fmax(1.1, size * 0.09), 0xFFFFFFFFu);
    line(cx - r * 0.48, cy - r * 0.02, cx - r * 0.10, cy + r * 0.34, thick, 0xFFFFFFFFu);
    line(cx - r * 0.10, cy + r * 0.34, cx + r * 0.52, cy - r * 0.38, thick, 0xFFFFFFFFu);
}

static void draw_styled_nick(const char *nick, double x, double y, uint32_t base, double scale) {
    uint32_t col = admin_color_of(nick, base);
    if (admin_nick_equal(nick, "Efy") == 1) {
        draw_efy_gradient_nick(nick, x, y, scale);
    } else if (nick_shimmers(nick) == 1) {
        text_shimmer(nick, x, y, col, scale, gift_shimmer_time());
    } else {
        text_scaled(nick, x, y, col, scale);
    }
    draw_nick_verified_badge(nick, x, y, scale);
}

static void draw_nick_msg(const char *nick, const char *rest, double x, double y, uint32_t base, double scale) {
    double nw = nick_render_width(nick, scale);
    draw_styled_nick(nick, x, y, base, scale);
    text_scaled(rest, x + nw, y, base, scale);
}

/* A screen may still use its backdrop curtain, but controls themselves never
 * enter, leave, shrink, fade, or stagger. A press only gets its colour pulse. */
static void ui_buttons_start_enter(void) {
    ui_button_phase = 0;
    ui_button_t = 0;
}

static void ui_buttons_start_exit(void) {
    ui_button_phase = 0;
    ui_button_t = 0;
}

static void ui_buttons_tick(void) {
    ui_button_phase = 0;
    ui_button_t = 0;
}

static double ui_buttons_exit_complete(void) { return 1; }

/* Navigation never shifts, resizes, or fades controls. */
static double ui_button_draw_x(double x, double y) {
    (void)y;
    return x;
}

static double ui_button_transition_scale(void) { return 1; }

static double ui_battle_controls_scale(void) { return 1; }

static double ui_battle_controls_alpha(void) { return 1; }

static uint32_t ui_alpha_color(uint32_t rgb, double alpha) {
    unsigned a;
    alpha = clamp(alpha, 0, 1);
    a = (unsigned)floor(alpha * 254) + 1;
    if (a > 255) {
        a = 255;
    }
    return (a << 24) | (rgb & 0x00FFFFFFu);
}

static double ui_battle_control_x(double x) {
    /* The transition curtain supplies the fade; keep combat HUD geometry fixed
     * so a departing attack pad cannot visibly shoot off-screen. */
    return x;
}

/* All button helpers converge here, so liquid glass applies globally rather
 * than only restyling the Settings screen. The pane remains colour-aware for
 * disabled, pressed, and themed controls while its actual body is sampled
 * from the already-rendered backdrop. */
static void button_face_radius(double x, double y, double w, double h, double radius, double col) {
    if (liquid_glass == 1) {
        uint32_t tint = (uint32_t)col;
        double face_alpha = (double)((tint >> 24) & 255u) / 255.0;
        if (face_alpha <= 0)
            face_alpha = 1;
        roundrect(x + 1, y + 3, w, h, radius,
                  ui_alpha_color(RGB(0,0,0), 0.20 * face_alpha));
        ds_gfx_glass((float)x, (float)y, (float)w, (float)h, (float)radius, tint);
        return;
    }
    cb_button_gradient(x, y, w, h, radius, col);
}

static void button_face(double x, double y, double w, double h, double col) {
    button_face_radius(x, y, w, h, btn_radius, col);
}

static void button(const char *label, double x, double y, double w, double h) {
    button_fixed(label, x, y, w, h, ui_purple);
}

/* Draw button with custom face color. */
static void button_fixed(const char *label, double x, double y, double w, double h, double face) {
    double mx = ui_button_draw_x(x, y);
    double fade = ui_button_transition_scale();
    if (fade <= 0.001) return;
    double p = button_press_k(mx, y, w, h);
    double s = fade;
    double bx = mx + w * (1 - s) / 2;
    double by = y + h * (1 - s) / 2;
    double bw = w * s;
    double bh = h * s;
    uint32_t col = (uint32_t)shade(face, 1 - PRESS_SHADE * p);
    button_face(bx, by, bw, bh, ui_alpha_color(col, fade));
    text_in_box(label, bx, by, bw, bh, ui_alpha_color((uint32_t)shade(text_color, 1 - PRESS_SHADE * p), fade), s);
}

/* Draw disabled button without press animation. */
static void button_disabled_scaled(const char *label, double x, double y, double w, double h, double scale) {
    double mx = ui_button_draw_x(x, y);
    double fade = ui_button_transition_scale();
    if (fade <= 0.001) return;
    double bx = mx + w * (1 - fade) / 2;
    double by = y + h * (1 - fade) / 2;
    button_face(bx, by, w * fade, h * fade, ui_alpha_color(RGB(110,110,110), fade));
    text_in_box(label, bx, by, w * fade, h * fade, ui_alpha_color(RGB(180,180,180), fade), scale * fade);
}

/* Disabled card controls retain the same resting geometry as active ones. */
static void button_disabled_card(const char *label, double x, double y, double w, double h, double scale) {
    double fade = ui_button_transition_scale();
    if (fade <= 0.001) return;
    double bx = x + w * (1 - fade) / 2;
    double by = y + h * (1 - fade) / 2;
    button_face(bx, by, w * fade, h * fade, ui_alpha_color(RGB(110,110,110), fade));
    text_in_box(label, bx, by, w * fade, h * fade, ui_alpha_color(RGB(180,180,180), fade), scale * fade);
}

static void button_scaled(const char *label, double x, double y, double w, double h, double scale) {
    button_scaled_color(label, x, y, w, h, scale, text_color);
}

static void button_scaled_color(const char *label, double x, double y, double w, double h, double scale, uint32_t color) {
    double mx = ui_button_draw_x(x, y);
    double fade = ui_button_transition_scale();
    if (fade <= 0.001) return;
    double p = button_press_k(mx, y, w, h);
    double s = fade;
    double bx = mx + w * (1 - s) / 2;
    double by = y + h * (1 - s) / 2;
    double bw = w * s;
    double bh = h * s;
    button_face(bx, by, bw, bh, ui_alpha_color((uint32_t)shade(ui_purple, 1 - PRESS_SHADE * p), fade));
    text_in_box(label, bx, by, bw, bh, ui_alpha_color((uint32_t)shade(color, 1 - PRESS_SHADE * p), fade), scale * s);
}

/* A control inside a fixed card retains the card's resting bounds. */
static void button_scaled_card(const char *label, double x, double y, double w, double h, double scale,
                               uint32_t color) {
    double fade = ui_button_transition_scale();
    if (fade <= 0.001) return;
    double p = button_press_k(x, y, w, h);
    double s = fade;
    double bx = x + w * (1 - s) / 2;
    double by = y + h * (1 - s) / 2;
    double bw = w * s;
    double bh = h * s;
    button_face(bx, by, bw, bh, ui_alpha_color((uint32_t)shade(ui_purple, 1 - PRESS_SHADE * p), fade));
    text_in_box(label, bx, by, bw, bh, ui_alpha_color((uint32_t)shade(color, 1 - PRESS_SHADE * p), fade), scale * s);
}

/* Draw scaled button with custom face color. */
static void button_scaled_face(const char *label, double x, double y, double w, double h, double scale, uint32_t face) {
    double mx = ui_button_draw_x(x, y);
    double fade = ui_button_transition_scale();
    if (fade <= 0.001) return;
    double p = button_press_k(mx, y, w, h);
    double s = fade;
    double bx = mx + w * (1 - s) / 2;
    double by = y + h * (1 - s) / 2;
    double bw = w * s;
    double bh = h * s;
    button_face(bx, by, bw, bh, ui_alpha_color((uint32_t)shade(face, 1 - PRESS_SHADE * p), fade));
    text_in_box(label, bx, by, bw, bh, ui_alpha_color((uint32_t)shade(text_color, 1 - PRESS_SHADE * p), fade), scale * s);
}

static void roundrect_outline(double x, double y, double w, double h, double rad, double t, uint32_t c) {
    double o = t / 2;
    double rr = rad + o;
    line(x + rad, y - o, x + w - rad, y - o, t, c);
    line(x + rad, y + h + o, x + w - rad, y + h + o, t, c);
    line(x - o, y + rad, x - o, y + h - rad, t, c);
    line(x + w + o, y + rad, x + w + o, y + h - rad, t, c);
    outline_arc(x + rad, y + rad, rr, t, c, -1, -1);
    outline_arc(x + w - rad, y + rad, rr, t, c, 1, -1);
    outline_arc(x + w - rad, y + h - rad, rr, t, c, 1, 1);
    outline_arc(x + rad, y + h - rad, rr, t, c, -1, 1);
}

static void outline_arc(double cx, double cy, double rr, double t, uint32_t c, double mx, double my) {
    line(cx + mx * rr, cy, cx + mx * 0.9239 * rr, cy + my * 0.3827 * rr, t, c);
    line(cx + mx * 0.9239 * rr, cy + my * 0.3827 * rr, cx + mx * 0.7071 * rr, cy + my * 0.7071 * rr, t, c);
    line(cx + mx * 0.7071 * rr, cy + my * 0.7071 * rr, cx + mx * 0.3827 * rr, cy + my * 0.9239 * rr, t, c);
    line(cx + mx * 0.3827 * rr, cy + my * 0.9239 * rr, cx, cy + my * rr, t, c);
}

/* Apply active UI color palette (new purple theme vs classic rose theme). */
static void apply_theme(void) {
    if (active_theme_mode() == 1 && winter_theme_on() == 1) {
        /* New Year: frosty blue-violet rather than plain cyan-blue. */
        ui_purple = RGB(82,110,186);
        bg_screen = 0x102A40;
        bg_gradient_bottom = 0x2C5A78;
        card_bg = RGB(30,65,92);
        card_ring = RGB(153,184,231);
    } else if (new_theme == 1) {
        /* Ordinary controls use a muted violet with less magenta/pink. */
        ui_purple = RGB(75,42,150);
        bg_screen = 0x1A1A2E;
        bg_gradient_bottom = 0x4A2E82;
        card_bg = RGB(42,42,64);
        card_ring = RGB(90,90,120);
    } else {
        ui_purple = RGB(174,82,132);
        bg_screen = RGB(58,21,48);
        bg_gradient_bottom = 0x4A2E82;
        card_bg = RGB(68,32,58);
        card_ring = RGB(224,123,174);
    }
    transition_duration = 0.10;
}

static void draw_back(void) {
    button(tr_back(), (screen_w - btn_w) / 2, back_y, btn_w, btn_h);
}

static double back_hit(double x, double y) { return hit_button(x, y, (screen_w - btn_w) / 2, back_y, btn_w, btn_h); }

static double battle_back_x(void) { return (screen_w - btn_w) / 2; }

static double battle_back_y(void) { return back_y; }

/* Result cards reuse the active button palette, including the frosty New Year
 * theme, so win and defeat screens stay consistent with the current UI. */
static double result_face_color(void) { return ui_purple; }

/* Battle controls never travel sideways; transition geometry shrinks/fades
 * around their own centres while battle scenery stays in place. */
static void battle_button(const char *label, double x, double y, double w, double h, uint32_t face) {
    double alpha = ui_battle_controls_alpha();
    double p;
    double s;
    double bx, by, bw, bh;
    if (alpha <= 0.001) {
        return;
    }
    p = button_press_k(x, y, w, h);
    s = ui_battle_controls_scale();
    bx = x + w * (1 - s) / 2;
    by = y + h * (1 - s) / 2;
    bw = w * s;
    bh = h * s;
    button_face(bx, by, bw, bh, ui_alpha_color((uint32_t)shade(face, 1 - PRESS_SHADE * p), alpha));
    text_in_box(label, bx, by, bw, bh,
                ui_alpha_color((uint32_t)shade(text_color, 1 - PRESS_SHADE * p), alpha), s);
}

static void draw_battle_back(void) {
    battle_button(tr_back(), battle_back_x(), battle_back_y(), btn_w, btn_h,
                  finished != 0 ? result_face_color() : ui_purple);
}

static double battle_back_hit(double x, double y) { return hit_button(x, y, battle_back_x(), battle_back_y(), btn_w, btn_h); }

static void screen_fill(void) {
    /* Every visual theme gets the same smooth background wash.  The classic
     * ordinary theme used to bypass it entirely, which made full-screen
     * screens such as Texture packs look flat. */
    double top = bg_screen;
    double bottom = bg_gradient_bottom;
    if (active_theme_mode() == 1 && christmas_active() == 1) {
        top = christmas_bg_top;
        bottom = christmas_bg_bottom;
    }
    rect(0, 0, screen_w, screen_h, top);
    draw_bottom_gradient(top, bottom);
    /* Draw New Year snow beneath UI controls and modals. */
    draw_christmas_under_notices();
}

static void draw_bottom_gradient(double top, double bottom) {
    double h = bg_gradient_h;
    double bands = h / 2;
    double y0 = screen_h - h;
    /* Use 2 px horizontal bands for smooth gradient transitions. */
    if (bands < bg_gradient_bands) {
        bands = bg_gradient_bands;
    }
    if (bands > 400) {
        bands = 400;
    }
    double band_h = h / bands + 1;
    double i = 0;
    while (i < bands) {
        double t = (i + 1) / bands;
        double y = y0 + i * (h / bands);
        rect(0, y, screen_w, band_h, blend_color(top, bottom, t));
        i = i + 1;
    }
}

/* k = 1 is the resting look; a pressed card passes k < 1 to darken itself. */
static void card_state(double x, double y, double w, double h, double selected, double locked, double k) {
    if (selected == 1) {
        roundrect(x - card_ring_pad, y - card_ring_pad, w + 2 * card_ring_pad, h + 2 * card_ring_pad, btn_radius + 4,
                  card_ring);
    }
    if (locked == 1) {
        roundrect(x, y, w, h, btn_radius, shade(shade(card_bg, locked_shade), k));
        return;
    }
    roundrect(x, y, w, h, btn_radius, shade(card_bg, k));
}

static void panel(double x, double y, double w, double h, double locked) {
    if (locked == 1) {
        roundrect(x, y, w, h, btn_radius, locked_bg());
        return;
    }
    roundrect(x, y, w, h, btn_radius, ui_purple);
}

static double panel_text(double locked) {
    if (locked == 1) {
        return locked_text();
    }
    return text_color;
}

static void hud_bar_alpha(double bx, double by, double w, double h, double cur, double max, uint32_t c,
                          double from_right, double alpha) {
    double shown;
    double pad;
    double fh;
    double fill_w;
    if (alpha <= 0.001) {
        return;
    }
    /* The dark well already has an 0xDD opacity; apply the battle fade on
     * top of it instead of letting the alpha byte become opaque at zero. */
    roundrect(bx, by, w, h, h / 2, ui_alpha_color(0x00171923u, alpha * (0xDD / 255.0)));
    shown = clamp(cur, 0, max);
    pad = h <= 12 ? 1 : 4;
    fh = h - 2 * pad;
    if (fh < 1) {
        fh = 1;
    }
    if (max <= 0) {
        return;
    }
    fill_w = (w - 2 * pad) * shown / max;
    if (fill_w <= 0) {
        return;
    }
    if (from_right == 1) {
        roundrect(bx + w - pad - fill_w, by + pad, fill_w, fh, fh / 2, ui_alpha_color(c, alpha));
    } else {
        roundrect(bx + pad, by + pad, fill_w, fh, fh / 2, ui_alpha_color(c, alpha));
    }
}

static void hud_bar(double bx, double by, double w, double h, double cur, double max, uint32_t c, double from_right) {
    hud_bar_alpha(bx, by, w, h, cur, max, c, from_right, 1);
}

static double tick_down(double t) {
    if (t <= 0) {
        return 0;
    }
    if (t - dt <= 0) {
        return 0;
    }
    return t - dt;
}

static void draw_msg(const char *label, double y, double t) {
    if (t > 0) {
        ctext_fade(label, y, text_color, t, msg_fade);
    }
}

/* Sliding-window touch velocity tracker immune to lift-off thumb roll and batched moves. */
static void scroll_track_reset(ScrollTrack *st) { memset(st, 0, sizeof(*st)); }

static void scroll_track_move(ScrollTrack *st, double d) {
    st->frame_d += d;
    st->frame_moved = 1;
}

static void scroll_track_push(ScrollTrack *st, double d, double frame_dt) {
    double step_dt = clamp(frame_dt > 0 ? frame_dt : 0.016, 0.004, 0.05);
    if (st->hist_n < 4) {
        st->hist_d[st->hist_n] = d;
        st->hist_dt[st->hist_n] = step_dt;
        st->hist_n++;
    } else {
        memmove(&st->hist_d[0], &st->hist_d[1], 3 * sizeof(double));
        memmove(&st->hist_dt[0], &st->hist_dt[1], 3 * sizeof(double));
        st->hist_d[3] = d;
        st->hist_dt[3] = step_dt;
    }
}

static void scroll_track_tick(ScrollTrack *st) {
    scroll_track_push(st, st->frame_d, dt);
    st->frame_d = 0;
    st->frame_moved = 0;
}

static double scroll_track_release(ScrollTrack *st, double max_vel) {
    if (st->frame_moved) {
        scroll_track_push(st, st->frame_d, dt);
        st->frame_d = 0;
        st->frame_moved = 0;
    }
    if (st->hist_n <= 0)
        return 0;
    int end = st->hist_n;
    double hold_d = 0, hold_dt = 0;
    for (int i = end - 1; i >= 0 && hold_dt < 0.032; i--) {
        hold_d += fabs(st->hist_d[i]);
        hold_dt += st->hist_dt[i];
    }
    if (hold_dt >= 0.028 && hold_d < 2.0) {
        scroll_track_reset(st);
        return 0;
    }
    if (end >= 2) {
        double prev = 0;
        for (int i = 0; i < end - 1; i++)
            prev += st->hist_d[i];
        double last = st->hist_d[end - 1];
        if (st->hist_d[end - 2] * last < 0 && prev * last < 0 && fabs(last) < fabs(prev) * 0.65)
            end--;
    }
    double sum_d = 0, sum_dt = 0, sign_ref = st->hist_d[end - 1];
    for (int i = end - 1; i >= 0 && sum_dt < 0.09; i--) {
        if (i < end - 1 && sign_ref * st->hist_d[i] < 0 && fabs(st->hist_d[i]) > 2.0)
            break;
        sum_d += st->hist_d[i];
        sum_dt += st->hist_dt[i];
    }
    scroll_track_reset(st);
    if (fabs(sum_d) < 3.0)
        return 0;
    return clamp((sum_d / fmax(sum_dt, 0.012)) * 0.72, -max_vel, max_vel);
}
