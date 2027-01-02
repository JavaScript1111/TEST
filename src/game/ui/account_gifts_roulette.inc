/* gift roulette page: stake one owned gift and let the server roll a color
 * tier that moves the whole type value up or down (black destroys it).
 * tiers: 0 black lose, 1 dark gray -50%, 2 gray -15%, 3 red +25%,
 * 4 green +60%, 5 violet maximum upgrade x2.5. */

/* strip pattern of 40 segments; tier counts match the server roll weights
 * 5/15/25/25/20/10: black 2, dark gray 6, gray 10, red 10, green 8, violet 4. */
static const int acct_spin_pattern[40] = {
    2, 3, 1, 4, 2, 3, 5, 2, 1, 3,
    4, 2, 0, 3, 2, 4, 1, 3, 2, 5,
    3, 2, 4, 1, 2, 0, 3, 4, 2, 1,
    4, 3, 5, 1, 4, 3, 2, 5, 4, 3
};

static double acct_spin_gift = -1;   /* selected gift id, -1 when none owned */
static double acct_spin_stake = -1;  /* gift riding the current spin */
static double acct_spin_state = 0;   /* 0 idle, 1 cruise, 2 decelerate, 3 done */
static double acct_spin_off = 0;     /* strip scroll offset in px */
static double acct_spin_speed = 0;
static double acct_spin_t = 0;       /* seconds spent in the current phase */
static double acct_spin_from = 0, acct_spin_to = 0, acct_spin_dur = 1;
static double acct_spin_tier = -1;   /* server result tier, -1 while unknown */
static double acct_spin_value = 0;   /* server result value */
static double acct_spin_result = 0;  /* 1 once the server answered */

/* roulette page layout: picker row, big gift, wheel strip, spin button. */
static double acct_spin_seg_w(void) { return acct_w() / 7; }
static double acct_spin_pick_y(void) { return acct_top() + 64; }
static double acct_spin_pick_h(void) { return 84; }
static double acct_spin_icon_sz(void) { return clamp(screen_h * 0.17, 64, 120); }
static double acct_spin_icon_y(void) { return acct_spin_pick_y() + acct_spin_pick_h() + 14; }
static double acct_spin_strip_y(void) { return acct_spin_icon_y() + acct_spin_icon_sz() + 62; }
static double acct_spin_strip_h(void) { return clamp(screen_h * 0.13, 64, 92); }
static double acct_spin_btn_y(void) { return acct_spin_strip_y() + acct_spin_strip_h() + 22; }
static double acct_roulette_msg_y(void) { return acct_spin_btn_y() + btn_h + 18; }

static uint32_t acct_spin_color(double tier) {
    if (tier == 0) return RGB(17, 17, 17);
    if (tier == 1) return RGB(85, 85, 85);
    if (tier == 2) return RGB(154, 154, 154);
    if (tier == 3) return RGB(229, 72, 77);
    if (tier == 4) return RGB(48, 194, 75);
    return RGB(138, 92, 246);
}

static const char *acct_spin_tier_label(double tier) {
    if (tier == 0) return language == 1 ? "Подарок потерян!" : "Gift lost!";
    if (tier == 1) return language == 1 ? "Стоимость -50%" : "Value -50%";
    if (tier == 2) return language == 1 ? "Стоимость -15%" : "Value -15%";
    if (tier == 3) return language == 1 ? "Стоимость +25%" : "Value +25%";
    if (tier == 4) return language == 1 ? "Стоимость +60%" : "Value +60%";
    return language == 1 ? "Максимум! x2.5" : "Maximum! x2.5";
}

/* keep the selected gift owned; fall back to the first owned type. */
static double acct_spin_first_owned(double prefer) {
    double i = 0;
    if (prefer >= 0 && prefer < acct_gift_type_count() && net_gift_count(prefer) >= 1)
        return prefer;
    while (i < acct_gift_type_count()) {
        if (net_gift_count(i) >= 1) return i;
        i = i + 1;
    }
    return -1;
}
static void acct_spin_ensure_pick(void) {
    acct_spin_gift = acct_spin_first_owned(acct_spin_gift);
}

/* gift shown inside the wheel segments: the staked one while a spin runs. */
static double acct_spin_strip_gift(void) {
    return acct_spin_state == 0 ? acct_spin_gift : acct_spin_stake;
}

static void acct_roulette_page(void) {
    acct_spin_state = 0;
    acct_spin_stake = -1;
    acct_spin_tier = -1;
    acct_spin_result = 0;
    acct_spin_speed = 0;
    acct_spin_ensure_pick();
    net_gift_refresh();
    acct_go(ACCT_ROULETTE);
}

static double hit_acct_gift_spin(double x, double y) {
    return acct_open == ACCT_ROULETTE &&
           hit_button(x, y, acct_x(), acct_spin_btn_y(), acct_w(), btn_h) == 1;
}

/* picker tap: claim the touch down and select that gift type. */
static double acct_spin_pick_at(double x, double y) {
    double i, slot_w;
    if (acct_spin_state == 1 || acct_spin_state == 2) return 0;
    if (y < acct_spin_pick_y() || y > acct_spin_pick_y() + acct_spin_pick_h()) return 0;
    if (x < acct_x() || x >= acct_x() + acct_w()) return 0;
    slot_w = acct_w() / acct_gift_type_count();
    i = floor((x - acct_x()) / slot_w);
    if (i < 0 || i >= acct_gift_type_count()) return 0;
    if (net_gift_count(i) < 1) return 0;
    acct_spin_gift = i;
    acct_spin_state = 0;
    acct_spin_stake = -1;
    acct_spin_tier = -1;
    acct_spin_result = 0;
    acct_msg_set("");
    play_button_click();
    return 1;
}

static void acct_gift_spin(void) {
    keyboard_hide();
    if (acct_spin_state == 1 || acct_spin_state == 2) return;
    acct_spin_ensure_pick();
    if (acct_spin_gift < 0) {
        acct_msg_set(language == 1 ? "Сначала купите подарок в магазине" : "Buy a gift in the shop first");
        return;
    }
    acct_spin_state = 1;
    acct_spin_t = 0;
    acct_spin_speed = 0;
    acct_spin_tier = -1;
    acct_spin_result = 0;
    acct_spin_stake = acct_spin_gift;
    acct_gift_acted = acct_spin_gift;
    acct_gift_busy = 1;
    acct_gift_busy_mode = 4;
    acct_msg_set(language == 1 ? "Крутим рулетку..." : "Spinning...");
    play_button_click();
    if (net_gift_action(acct_spin_gift, "", 4) == 0) {
        acct_spin_state = 0;
        acct_spin_stake = -1;
        acct_gift_refused();
    }
}

/* collect the server verdict while the wheel is still cruising. */
static void acct_poll_roulette(void) {
    double st;
    if (acct_spin_state != 1 || acct_spin_result == 1) return;
    st = net_gift_action_status();
    if (st < 2) return;
    acct_gift_busy = 0;
    acct_gift_acted = -1;
    if (st == 2) {
        acct_spin_tier = net_gift_spin_tier();
        acct_spin_value = net_gift_spin_value();
        acct_spin_result = 1;
        if (acct_spin_tier == 0) {
            net_gift_count_add(acct_spin_stake, -1);
        }
        net_gift_refresh();
    } else {
        acct_spin_state = 0;
        acct_spin_stake = -1;
        acct_msg_set(language == 1 ? "Не удалось. Проверьте подключение."
                                   : "Failed. Check your connection.");
    }
}

/* aim the deceleration at the next segment carrying the rolled tier. */
static void acct_spin_begin_decel(void) {
    double seg_w = acct_spin_seg_w();
    double view_w = acct_w();
    double ci = floor((acct_spin_off + view_w / 2) / seg_w);
    double k = ci + 14;
    double dist, dur;
    while (acct_spin_pattern[(int)fmod(k, 40)] != (int)acct_spin_tier) {
        k = k + 1;
    }
    acct_spin_from = acct_spin_off;
    acct_spin_to = k * seg_w + seg_w / 2 - view_w / 2;
    dist = acct_spin_to - acct_spin_from;
    dur = 2 * dist / (acct_spin_speed * 1.3);
    if (dur < 0.9) dur = 0.9;
    if (dur > 2.6) dur = 2.6;
    acct_spin_dur = dur;
    acct_spin_t = 0;
    acct_spin_state = 2;
}

static void acct_spin_finish(void) {
    double span = 40 * acct_spin_seg_w();
    const char *label = acct_spin_tier_label(acct_spin_tier);
    acct_spin_off = fmod(acct_spin_to, span);
    if (acct_spin_off < 0) acct_spin_off = acct_spin_off + span;
    acct_spin_state = 3;
    acct_spin_speed = 0;
    if (acct_spin_tier == 0) {
        acct_msg_set(label);
    } else {
        acct_msg_set(ds_concat(ds_concat(label, ": "), acct_gift_cups_line(acct_spin_value)));
    }
}

/* advance the wheel: cruise fast, then ease out onto the winning segment. */
static void acct_spin_tick(void) {
    double step = ds_frame_seconds();
    if (!(step > 0) || step > 0.25) step = dt;
    if (!(step > 0) || step > 0.25) return;
    if (acct_spin_state == 1) {
        acct_spin_t = acct_spin_t + step;
        acct_spin_speed = acct_spin_speed + 2600 * step;
        if (acct_spin_speed > 1700) acct_spin_speed = 1700;
        acct_spin_off = acct_spin_off + acct_spin_speed * step;
        if (acct_spin_result == 1 && acct_spin_t > 1.35) {
            acct_spin_begin_decel();
        }
    } else if (acct_spin_state == 2) {
        double u;
        acct_spin_t = acct_spin_t + step;
        u = acct_spin_t / acct_spin_dur;
        if (u >= 1) {
            acct_spin_finish();
        } else {
            /* quadratic ease-out: (2u - u^2) of the remaining distance. */
            acct_spin_off = acct_spin_from +
                (acct_spin_to - acct_spin_from) * (2 * u - u * u);
        }
    }
}

static void acct_spin_draw_strip(void) {
    double seg_w = acct_spin_seg_w();
    double sx = acct_x();
    double sy = acct_spin_strip_y();
    double sw = acct_w();
    double sh = acct_spin_strip_h();
    double gap = 6;
    double idx = floor(acct_spin_off / seg_w) - 1;
    double gift = acct_spin_strip_gift();
    roundrect(sx - 8, sy - 8, sw + 16, sh + 16, 16, card_bg);
    ds_gfx_scissor(sx, sy, sw, sh);
    while (sx + idx * seg_w - acct_spin_off < sx + sw + seg_w) {
        double x = sx + idx * seg_w - acct_spin_off;
        int p = (int)fmod(idx, 40);
        double tier;
        if (p < 0) p = p + 40;
        tier = acct_spin_pattern[p];
        roundrect(x + gap / 2, sy + gap / 2, seg_w - gap, sh - gap, 12, acct_spin_color(tier));
        if (gift >= 0) {
            double isz = sh * 0.52;
            double ix = x + (seg_w - isz) / 2, iy = sy + (sh - isz) / 2;
            if (tier == 0) {
                tex_tint(ix, iy, gift_tex(gift), 0, isz / GIFT_TEX_PX, RGB(140, 140, 140));
            } else {
                gift_icon(gift, ix, iy, isz);
            }
        }
        idx = idx + 1;
    }
    ds_gfx_scissor(0, 0, 0, 0);
    /* gold pointer over the segment in the middle. */
    roundrect(sx + sw / 2 - 3, sy - 14, 6, sh + 28, 3, RGB(255, 211, 77));
    if (acct_spin_state == 3) {
        double ci = floor((acct_spin_off + sw / 2) / seg_w);
        double x = sx + ci * seg_w - acct_spin_off;
        roundrect_outline(x + 2, sy + 2, seg_w - 4, sh - 4, 12, 4, RGB(255, 211, 77));
    }
}

static void draw_acct_roulette(void) {
    double i, slot_w, isz;
    if (acct_spin_state == 0 || acct_spin_state == 3) {
        acct_spin_ensure_pick();
    }
    acct_spin_tick();
    /* hint under the title, same slot as on the gifts page. */
    const char *hint = language == 1 ? "Выберите подарок и крутите рулетку"
                                     : "Pick a gift and spin the roulette";
    acct_ctext_scaled(hint, acct_top() + 27, text_color, fit_text_scale(hint, fit_w(screen_w), 0.5));
    /* owned gift picker. */
    slot_w = acct_w() / acct_gift_type_count();
    isz = clamp(acct_spin_pick_h() * 0.58, 30, 54);
    i = 0;
    while (i < acct_gift_type_count()) {
        double sx = acct_x() + i * slot_w;
        double cnt = net_gift_count(i);
        double ix = sx + (slot_w - isz) / 2, iy = acct_spin_pick_y() + 4;
        if (cnt >= 1) {
            gift_icon(i, ix, iy, isz);
        } else {
            tex_tint(ix, iy, gift_tex(i), 0, isz / GIFT_TEX_PX, RGB(110, 110, 110));
        }
        text_in_box(ds_concat("x", ds_num_to_string(cnt)), sx, iy + isz + 2, slot_w, 18, text_color, 0.5);
        if (acct_spin_gift == i && cnt >= 1) {
            roundrect_outline(sx + 2, acct_spin_pick_y() + 2, slot_w - 4, acct_spin_pick_h() - 4, 10, 3, RGB(255, 211, 77));
        }
        i = i + 1;
    }
    /* big selected gift with its name and current value. */
    if (acct_spin_gift >= 0) {
        double sz = acct_spin_icon_sz();
        double ix = acct_draw_x() + (acct_w() - sz) / 2;
        double iy = acct_spin_icon_y();
        const char *name = acct_gift_name(acct_spin_gift);
        const char *val = ds_concat(language == 1 ? "Стоимость: " : "Value: ",
                                    acct_gift_cups_line(acct_gift_price(acct_spin_gift)));
        gift_icon(acct_spin_gift, ix, iy, sz);
        gift_text_rarity(name, acct_x(), iy + sz + 6, acct_w(), 24, acct_spin_gift,
                         fit_text_scale(name, acct_w() - 12, 0.62));
        acct_ctext_scaled(val, iy + sz + 34, text_color, fit_text_scale(val, acct_w() - 12, 0.52));
    } else {
        const char *empty = language == 1 ? "Нет подарков для рулетки" : "No gifts for the roulette";
        acct_ctext_scaled(empty, acct_spin_icon_y() + acct_spin_icon_sz() / 2, text_color,
                          fit_text_scale(empty, acct_w() - 12, 0.55));
    }
    acct_spin_draw_strip();
    /* spin button. */
    if (acct_spin_state == 1 || acct_spin_state == 2) {
        const char *wait = language == 1 ? "Крутится..." : "Spinning...";
        acct_button_disabled_scaled(wait, acct_x(), acct_spin_btn_y(), acct_w(), btn_h,
                                    fit_text_scale(wait, acct_w() - 24, 0.6));
    } else if (acct_spin_gift < 0) {
        const char *no = language == 1 ? "Нет подарков" : "No gifts";
        acct_button_disabled_scaled(no, acct_x(), acct_spin_btn_y(), acct_w(), btn_h,
                                    fit_text_scale(no, acct_w() - 24, 0.6));
    } else {
        const char *go = acct_spin_state == 3 ? (language == 1 ? "Крутить ещё" : "Spin again")
                                              : (language == 1 ? "Крутить" : "Spin");
        acct_button_scaled(go, acct_x(), acct_spin_btn_y(), acct_w(), btn_h,
                           fit_text_scale(go, acct_w() - 24, 0.6));
    }
}
