/* Twelve-tier New Year battle pass: a horizontally scrollable reward trail
 * over one continuous winter illustration. */

#define BP_TIERS 12

/* Firebase Christmas gates the Pass; Tier opens four tiers per chapter. */
static double bp_firebase_cap(void) {
    if (net_christmas() != 1) return 0;
    double tier = net_battle_pass_tier();
    if (tier < 1 || tier > 3) return 0;
    return tier * 4;
}

static double bp_is_firebase_locked(double t) {
    return t > bp_firebase_cap() && t > bp_claimed ? 1 : 0;
}


static double bp_msg_t;
static char bp_msg_buf[160];
static const char *bp_msg;
static double bp_scroll;
static double bp_vel;
static double bp_drag_id = -1;
static double bp_drag_x;
static double bp_drag_moved;
static ScrollTrack bp_track;

static double bp_xp_req(double t) {
    if (t <= 1) return 10;
    if (t == 2) return 30;
    if (t == 3) return 60;
    if (t == 4) return 100;
    if (t == 5) return 150;
    if (t == 6) return 220;
    if (t == 7) return 300;
    if (t == 8) return 390;
    if (t == 9) return 490;
    if (t == 10) return 600;
    if (t == 11) return 720;
    return 850;
}

/* The first four tiers deliberately alternate their price currency. From
 * tier five onward every unlock is paid for with Candies. */
static double bp_cost(double t) {
    if (t <= 1) return 10;
    if (t == 2) return 50;
    if (t == 3) return 100;
    if (t == 4) return 75;
    if (t == 5) return 70;
    if (t == 6) return 95;
    if (t == 7) return 120;
    if (t == 8) return 50;
    if (t == 9) return 175;
    if (t == 10) return 210;
    if (t == 11) return 250;
    return 300;
}

static double bp_cost_uses_cups(double t) { return t == 1 || t == 4 ? 1 : 0; }

static const char *bp_cost_unit(double t) { return bp_cost_uses_cups(t) == 1 ? tr_cups_unit() : tr_candies_unit(); }

static void bp_set_msg(const char *text) {
    double i = 0;
    if (!text) {
        text = "";
    }
    while (text[(int)i] != 0 && i < (double)(sizeof(bp_msg_buf) - 1)) {
        bp_msg_buf[(int)i] = text[(int)i];
        i = i + 1;
    }
    bp_msg_buf[(int)i] = 0;
    bp_msg = bp_msg_buf;
    bp_msg_t = msg_time;
}

static const char *bp_reward_text(double t) {
    if (t == 1) return ds_concat("+5 ", tr_candies_unit());
    if (t == 2) return ds_concat("+15 ", tr_cups_unit());
    if (t == 3) return language == 1 ? "Эльф буКа" : "Elf ebuC";
    if (t == 4) return ds_concat("+5 ", tr_candies_unit());
    if (t == 5) return language == 1 ? "Гирлянда" : "Garland";
    if (t == 6) return ds_concat("+100 ", tr_cups_unit());
    if (t == 7) return ds_concat("+125 ", tr_cups_unit());
    if (t == 8) return language == 1 ? "Арктическая Астра" : "Arctic Astra";
    if (t == 9) return ds_concat("+150 ", tr_cups_unit());
    if (t == 10) return language == 1 ? "Дед Мороз" : "Santa";
    if (t == 11) return ds_concat("+225 ", tr_cups_unit());
    return language == 1 ? "Арктический Дед Мороз" : "Arctic Santa";
}

static void bp_grant(double t) {
    if (t == 1) {
        candies = candies + 5;
    } else if (t == 2) {
        cups = cups + 15;
    } else if (t == 3) {
        ebuc_elf_owned = 1;
    } else if (t == 4) {
        candies = candies + 5;
    } else if (t == 5) {
        ordinary_garland_owned = 1;
    } else if (t == 6) {
        cups = cups + 100;
    } else if (t == 7) {
        cups = cups + 125;
    } else if (t == 8) {
        astra_arctic_owned = 1;
    } else if (t == 9) {
        cups = cups + 150;
    } else if (t == 10) {
        set_class_owned(CLASS_SANTA, 1);
    } else if (t == 11) {
        cups = cups + 225;
    } else if (t == 12) {
        /* The final reward is the Arctic Santa skin.  Equip it immediately so
         * the permanent tier entitlement is visible as soon as it is claimed. */
        set_class_owned(CLASS_SANTA, 1);
        santa_skin = SKIN_SPECIAL;
    }
}

static void bp_claim(double t) {
    if (bpass_allowed() != 1) {
        return;
    }
    if (t <= bp_claimed) {
        return;
    }
    if (t > bp_firebase_cap()) {
        bp_set_msg(language == 1 ? "Тир заблокирован в настройках события" : "Tier locked by the event setting");
        return;
    }
    if (t > bp_claimed + 1) {
        bp_set_msg(language == 1 ? "Сначала открой прошлый уровень" : "Open the previous tier first");
        return;
    }
    if (bp_xp < bp_xp_req(t)) {
        bp_set_msg(language == 1 ? "Не хватает XP - выигрывай бои" : "Not enough XP - win battles");
        return;
    }
    if (bp_cost_uses_cups(t) == 1 && cups < bp_cost(t)) {
        bp_set_msg(language == 1 ? "Не хватает кубков" : "Not enough cups");
        return;
    }
    if (bp_cost_uses_cups(t) == 0 && candies < bp_cost(t)) {
        bp_set_msg(language == 1 ? "Не хватает конфет" : "Not enough candies");
        return;
    }
    if (bp_cost_uses_cups(t) == 1) {
        cups = cups - bp_cost(t);
    } else {
        candies = candies - bp_cost(t);
    }
    bp_claimed = t;
    bp_grant(t);
    save_progress();
    check_achievements();
    bp_set_msg(ds_concat(language == 1 ? "Получено: " : "Claimed: ", bp_reward_text(t)));
    ds_log("battle pass: tier %g claimed, xp %g", t, bp_xp);
}

/* The source art is 3840 x 960: twelve adjacent 320 px-wide scenes.  Keep
 * each reward in one of those scenes so the illustration remains continuous
 * while the player drags the reward trail. */
static double bp_view_x(void) { return screen_margin; }
static double bp_view_w(void) { return screen_w - 2 * screen_margin; }
static double bp_view_y(void) { return content_top() + 84; }
static double bp_view_h(void) {
    double available = screen_h - bp_view_y() - screen_margin - 44;
    return clamp(available, 270, 760);
}
static double bp_slot_w(void) { return bp_view_h() / 3; }
static double bp_strip_w(void) { return BP_TIERS * bp_slot_w(); }
static double bp_scroll_max(void) {
    double extra = bp_strip_w() - bp_view_w();
    return extra > 0 ? extra : 0;
}
static double bp_scroll_needed(void) { return bp_scroll_max() > 0 ? 1 : 0; }
static void bp_scroll_clamp(void) { bp_scroll = clamp(bp_scroll, 0, bp_scroll_max()); }
static void bp_scroll_by(double dx) {
    if (bp_scroll_needed() == 0) {
        bp_scroll = 0;
        bp_vel = 0;
        return;
    }
    bp_scroll = clamp(bp_scroll + dx, 0, bp_scroll_max());
}
static double bp_strip_x(void) {
    bp_scroll_clamp();
    return bp_view_x() - bp_scroll;
}
static double bp_slot_x(double t) { return bp_strip_x() + (t - 1) * bp_slot_w(); }
static double bp_card_x(double t) { return bp_slot_x(t) + 12; }
static double bp_card_y(void) { return bp_view_y() + bp_view_h() * 0.14; }
static double bp_card_w(void) { return bp_slot_w() - 24; }
static double bp_card_h(void) { return bp_view_h() * 0.72; }

static const char *bp_status_text(double t) {
    if (t <= bp_claimed) {
        return language == 1 ? "Получено" : "Claimed";
    }
    if (bp_xp < bp_xp_req(t)) {
        return ds_concat(ds_concat(language == 1 ? "Нужно " : "Needs ", ds_num_to_string(bp_xp_req(t))), " XP");
    }
    if (t > bp_claimed + 1) {
        return language == 1 ? "Сначала прошлый" : "Previous first";
    }
    return ds_concat(ds_concat(ds_num_to_string(bp_cost(t)), ds_concat(" ", bp_cost_unit(t))),
                     language == 1 ? " · Открыть" : " · Open");
}

static void bp_draw_card(double t) {
    double x = bp_card_x(t), y = bp_card_y(), w = bp_card_w(), h = bp_card_h();
    double claimed = t <= bp_claimed;
    double hidden = bp_is_firebase_locked(t) == 1 || t > bp_claimed + 1;
    double ready = hidden == 0 && t == bp_claimed + 1 && bp_xp >= bp_xp_req(t);
    /* The next tier waits in a neutral grey box: a grey is a grey, so all three
     * channels carry the very same value. Later tiers keep their own darker
     * shade, and only a claimable tier wears the gold edge. */
    uint32_t face = claimed == 1 ? 0xBB1D6442u : t == bp_claimed + 1 ? 0xC06E6E6Eu : 0xA928304Du;
    uint32_t edge = claimed == 1 ? 0xFF4AC96Fu : ready == 1 ? 0xFFFFD45Au : 0xBFD6D6D6u;
    if (hidden == 1) {
        face = (uint32_t)shade(face, 0.5);
        edge = 0xFF888888u;
    }
    const char *tier = ds_concat(language == 1 ? "Уровень " : "Tier ", ds_num_to_string(t));
    /* Later tiers must remain a surprise rather than leaking their rewards
     * through the locked card. */
    const char *reward = t > bp_claimed + 1 ? "???" : bp_reward_text(t);
    const char *status = bp_status_text(t);
    double p = button_press_k(x, y, w, h);
    uint32_t pressed_face = (uint32_t)shade(face, 1 - PRESS_SHADE * p);

    button_face_radius(x, y, w, h, 22, pressed_face);
    roundrect_outline(x, y, w, h, 22, ready == 1 ? 3 : 2, edge);
    if (hidden == 1) {
        text_in_box(tier, x + 12, y + 14, w - 24, 26, 0xFFD5DCE6u,
                    fit_text_scale(tier, w - 24, 0.48));
        text_in_box("???", x + 14, y + h * 0.40, w - 28, h * 0.24, 0xFFFFE8B8u,
                    fit_text_scale("???", w - 28, 0.72));
        return;
    }
    if (claimed == 1) {
        roundrect(x + 10, y + 10, w - 20, 30, 12, 0xA82F9E44u);
    }
    text_in_box(tier, x + 12, y + 14, w - 24, 26, edge, fit_text_scale(tier, w - 24, 0.48));
    text_in_box(reward, x + 14, y + h * 0.28, w - 28, h * 0.25, text_color,
                fit_text_scale(reward, w - 28, 0.62));
    text_in_box(status, x + 14, y + h * 0.70, w - 28, h * 0.15,
                claimed == 1 ? 0xFFB9FFD0u : ready == 1 ? 0xFFFFEEA8u : 0xFFD6D6D6u,
                fit_text_scale(status, w - 28, 0.48));
}

static void bp_draw_background(void) {
    double x = bp_strip_x();
    double y = bp_view_y();
    double w = bp_view_w();
    double h = bp_view_h();
    double radius = 22;
    double scale = bp_slot_w() / 320.0;
    /* The image itself is cropped into this rounded viewport. A rectangular
     * scissor alone used to leave four square artwork corners. */
    roundrect(bp_view_x(), y, w, h, radius, 0xFFE8ECF6u);
    if (tex_ready(BATTLE_PASS_BG) == 1 && scale > 0) {
        double sx = bp_scroll / scale;
        tex_region_round(x, y, BATTLE_PASS_BG, 0, scale, sx, 0, w / scale, h / scale, 0, 0, radius);
    } else {
        /* Safe rounded fallback while the art is still loading. */
        roundrect(bp_view_x(), y, w, h, radius, 0xFFE5DCE8u);
    }
    /* Keep only the chapter divisions; the separate progress/scroll bar stays
     * removed. */
    for (int chapter = 1; chapter <= 2; chapter++) {
        double separator_x = bp_strip_x() + chapter * 4 * bp_slot_w();
        if (separator_x > bp_view_x() && separator_x < bp_view_x() + bp_view_w()) {
            rect(separator_x - 1, y + 30, 2, h - 60, 0xA7F4E8C8u);
        }
    }
    roundrect_outline(bp_view_x(), y, w, h, radius, 2, 0xFFDDE8FFu);
}

static void bpass_open(void) {
    bp_scroll = 0;
    bp_vel = 0;
    bp_drag_id = -1;
    bp_drag_moved = 0;
    scroll_track_reset(&bp_track);
}

static void bpass_scroll_reset(void) {
    bp_drag_id = -1;
    bp_drag_moved = 0;
    bp_vel = 0;
    scroll_track_reset(&bp_track);
}

static void bpass_scroll_tick(void) {
    if (bp_scroll_needed() == 0) {
        bp_scroll = 0;
        bpass_scroll_reset();
        return;
    }
    bp_scroll_clamp();
    if (bp_drag_id >= 0) {
        bp_vel = 0;
        scroll_track_tick(&bp_track);
        return;
    }
    if (fabs(bp_vel) < 0.6) {
        bp_vel = 0;
        return;
    }
    bp_scroll = bp_scroll + bp_vel * dt;
    bp_vel = bp_vel * exp(-4.8 * dt);
    bp_scroll_clamp();
    if (bp_scroll <= 0 || bp_scroll >= bp_scroll_max()) {
        bp_vel = 0;
    }
}

static void draw_bpass(void) {
    if (bpass_allowed() != 1) {
        screen_fill();
        draw_back();
        return;
    }
    screen_fill();
    const char *title = language == 1 ? "Новогодний баттл-пасс" : "New Year Battle Pass";
    ctext_scaled(title, content_top() + 6, christmas_gold + RGB(0,0,0), fit_text_scale(title, screen_w - 32, 0.85));
    double next = bp_claimed + 1;
    const char *xp_line;
    if (next > BP_TIERS) {
        xp_line = ds_concat("XP: ", ds_num_to_string((double)(int)bp_xp));
    } else {
        xp_line = ds_concat(ds_concat(ds_concat("XP: ", ds_num_to_string((double)(int)bp_xp)), " / "),
                            ds_num_to_string(bp_xp_req(next)));
    }
    ctext_scaled(ds_concat(xp_line, language == 1 ? " (победа = 10 XP)" : " (a win = 10 XP)"), content_top() + 44,
                 text_color, 0.55);

    ds_gfx_scissor(bp_view_x(), bp_view_y(), bp_view_w(), bp_view_h());
    bp_draw_background();
    double t = 1;
    while (t <= BP_TIERS) {
        double x = bp_card_x(t);
        if (x + bp_card_w() > bp_view_x() && x < bp_view_x() + bp_view_w()) {
            bp_draw_card(t);
        }
        t = t + 1;
    }
    ds_gfx_scissor(0, 0, 0, 0);
    bp_msg_t = tick_down(bp_msg_t);
    draw_msg(bp_msg, fmin(bp_view_y() + bp_view_h() + 16, screen_h - 28), bp_msg_t);
    draw_back();
}

static double bp_view_hit(double x, double y) {
    return x >= bp_view_x() && x <= bp_view_x() + bp_view_w() && y >= bp_view_y() && y <= bp_view_y() + bp_view_h();
}

static double bp_card_hit(double x, double y, double *out_t) {
    double t = 1;
    while (t <= BP_TIERS) {
        if (hit_button(x, y, bp_card_x(t), bp_card_y(), bp_card_w(), bp_card_h()) == 1) {
            if (out_t) {
                *out_t = t;
            }
            return 1;
        }
        t = t + 1;
    }
    return 0;
}

/* The battle pass has one ordinary button, the Back control; the tier cards
 * keep their own drag and claim behaviour. */
#define BPASS_CTRL_NONE 0
#define BPASS_CTRL_BACK 1

static double bpass_control_at(double x, double y) {
    return back_hit(x, y) == 1 ? BPASS_CTRL_BACK : BPASS_CTRL_NONE;
}

static void touch_bpass(double x, double y, double action, double id) {
    if (bpass_allowed() != 1) {
        /* Without the pass the screen only offers the way back. */
        if (action == 3) {
            (void)ui_act_take(id);
            return;
        }
        if (action == 1) {
            double kind = ui_act_release(id, bpass_control_at(x, y));
            if (kind == BPASS_CTRL_NONE) {
                return;
            }
            play_button_click();
            start_transition(ST_LOBBY);
            return;
        }
        if (action == 0) {
            ui_act_claim(BPASS_CTRL_BACK, id);
        }
        return;
    }
    if (action == 3) {
        (void)ui_act_take(id);
        if (bp_drag_id < 0 || bp_drag_id == id) {
            bpass_scroll_reset();
        }
        return;
    }
    if (action == 2) {
        if (bp_drag_id < 0 || bp_drag_id != id) {
            return;
        }
        double d = bp_drag_x - x;
        bp_drag_x = x;
        if (fabs(d) < 1e-6) {
            return;
        }
        if (bp_scroll_needed() == 1) {
            bp_scroll_by(d);
            scroll_track_move(&bp_track, d);
            if (fabs(d) > 1 || bp_drag_moved == 1) {
                bp_drag_moved = 1;
                press_points_drop(id);
            }
        }
        return;
    }
    if (action == 1) {
        /* The Back control acts when the finger lifts on it. */
        double kind = ui_act_release(id, bpass_control_at(x, y));
        if (kind != BPASS_CTRL_NONE) {
            bpass_scroll_reset();
            play_button_click();
            start_transition(ST_LOBBY);
            return;
        }
        if (bp_drag_id != id) {
            return;
        }
        double moved = bp_drag_moved;
        bp_drag_id = -1;
        bp_drag_moved = 0;
        bp_vel = bp_scroll_needed() == 1 ? scroll_track_release(&bp_track, 2400.0) : 0;
        if (moved == 0) {
            double t = 0;
            if (bp_card_hit(x, y, &t) == 1) {
                bp_vel = 0;
                play_button_click();
                bp_claim(t);
            }
        }
        return;
    }
    if (action != 0) {
        return;
    }
    if (bp_drag_id >= 0 && bp_drag_id != id) {
        press_points_drop(id);
        return;
    }
    if (back_hit(x, y) == 1) {
        bpass_scroll_reset();
        ui_act_claim(BPASS_CTRL_BACK, id);
        return;
    }
    if (bp_view_hit(x, y) == 1) {
        bp_vel = 0;
        scroll_track_reset(&bp_track);
        bp_drag_id = id;
        bp_drag_x = x;
        bp_drag_moved = 0;
    }
}
