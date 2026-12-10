static void draw_menu_button(double row, const char *label) {
    double w = menu_btn_w();
    /* Draw lobby button at uniform text scale. */
    button(label, menu_x(), menu_row(row), w, btn_h);
}

static void draw_lobby_nick(void) {
    if (net_login_status() != 2) {
        return;
    }
    const char *nick = net_login_nick();
    if (str_len(nick) == 0) {
        return;
    }
    const char *pre = tr_hello_pre();
    const char *post = tr_hello_post();
    double scale = 0.5;
    double pw = text_ink_width(pre) * scale;
    double nw = nick_render_width(nick, scale);
    double qw = text_ink_width(post) * scale;
    double y = lobby_hello_y();
    double x = ui_button_draw_x(lobby_label_x(pw + nw + qw), y);
    text_scaled(pre, x, y, text_color, scale);
    draw_styled_nick(nick, x + pw, y, text_color, scale);
    text_scaled(post, x + pw + nw, y, text_color, scale);
}

static void draw_lobby_money(void) {
    const char *cup_s = ds_concat(ds_concat(tr_cups(), ": "), ds_num_to_string((double)(cups)));
    if (candies_on() == 0) {
        double y = lobby_money_y();
        text_scaled(cup_s, ui_button_draw_x(lobby_label_x(text_ink_width(cup_s) * money_scale), y), y, text_color,
                    money_scale);
        return;
    }
    const char *cd_s = ds_concat(ds_concat(tr_candies(), ": "), ds_num_to_string((double)(candies)));
    double lw = text_ink_width(cup_s) * money_scale;
    double rw = text_ink_width(cd_s) * money_scale;
    double y = lobby_money_y();
    money_pair(cup_s, cd_s, ui_button_draw_x(lobby_label_x(lw + rw + money_gap), y), y, money_scale, money_gap);
}


static void draw_lobby(void) {
    check_achievements();
    screen_fill();
    draw_packs_lobby_button();
    if (new_theme == 1) {
        draw_lobby_npc_sprite();
    }
    double title_y = lobby_title_y();
    text("Cubic Battle 4", ui_button_draw_x(lobby_label_x(text_ink_width("Cubic Battle 4")), title_y), title_y,
         text_color);
    if (christmas_active() == 1) {
        const char *banner = tr_christmas_banner();
        double banner_y = title_y + 34;
        text_scaled(banner, ui_button_draw_x(lobby_label_x(text_ink_width(banner) * 0.6), banner_y), banner_y,
                    christmas_gold + RGB(0,0,0), 0.6);
    }
    draw_menu_button(0, tr_play());
    draw_menu_button(1, tr_shop());
    draw_menu_button(2, tr_settings());
    draw_menu_button(3, tr_account());
    draw_menu_button(4, tr_achievements());
    button(language == 1 ? "Колесо" : "Fortune wheel", lobby_wheel_button_x(), lobby_wheel_button_y(), btn_w, btn_h);
    if (bpass_allowed() == 1) {
        button(language == 1 ? "Баттл-пасс" : "Battle Pass", bpass_corner_x(), bpass_corner_y(),
               bpass_corner_w(), btn_h);
    }
    draw_lobby_nick();
    draw_lobby_money();
    if (new_theme == 1) {
        draw_lobby_npc_dialogue();
    }
    if (str_len(banned_msg) > 0) {
        ctext(banned_msg, lobby_msg_y(), text_color);
    }
}

static void draw_modes(void) {
    screen_fill();
    button(tr_back(), menu_x(), modes_row(0), menu_btn_w(), btn_h);
    button(tr_solo(), menu_x(), modes_row(1), menu_btn_w(), btn_h);
    button(tr_online(), menu_x(), modes_row(2), menu_btn_w(), btn_h);
    /* Row 3 used to be Levels/Grounds. Leave its slot empty so the other
     * controls retain their familiar positions. */
    button(tr_top(), menu_x(), modes_row(4), menu_btn_w(), btn_h);
    /* The theme switch lives here, behind the Play button, where the old winter
     * toggle used to be. A locked New Year theme stays in the cycle but is
     * drawn grey: it is selected, yet the game keeps the ordinary look. */
    if (active_theme_mode() == 1 && winter_theme_on() == 0) {
        button_disabled_scaled(tr_theme_label(), menu_x(), modes_row(5), menu_btn_w(), btn_h,
                               fit_text_scale(tr_theme_label(), menu_btn_w() - 24, 0.8));
    } else {
        button_scaled(tr_theme_label(), menu_x(), modes_row(5), menu_btn_w(), btn_h,
                      fit_text_scale(tr_theme_label(), menu_btn_w() - 24, 0.8));
    }
    /* The promo code lives in the bottom-right corner, out of the column. */
    button(tr_promo(), promo_corner_x(), promo_corner_y(), promo_corner_w(), btn_h);
}

static void draw_settings(void) {
    screen_fill();
    button(tr_back(), menu_x(), settings_row_y(0), menu_btn_w(), settings_btn_h());
    /* One control is enough: it displays the current language and advances
     * through the supported languages on each press. */
    button_scaled(tr_language_mode_name(), menu_x(), settings_row_y(1), menu_btn_w(), settings_btn_h(),
                  fit_text_scale(tr_language_mode_name(), menu_btn_w() - 24, 0.72));
    button(tr_hitboxes_toggle(), menu_x(), settings_row_y(2), menu_btn_w(), settings_btn_h());
    button_scaled(tr_legal(), menu_x(), settings_row_y(3), menu_btn_w(), settings_btn_h(),
                  fit_text_scale(tr_legal(), menu_btn_w() - 24, 0.8));

    /* One clear graphics button instead of four stacked options. It starts
     * at MSAA on a fresh install and cycles MSAA -> SMAA -> Pixelation. */
    const char *choice = tr_graphics_mode_name(graphics_mode);
    /* Keep the graphics selector on the same palette and gradient as every
     * other active settings control. */
    button_scaled(choice, menu_x(), settings_row_y(4), menu_btn_w(), settings_btn_h(),
                  fit_text_scale(choice, menu_btn_w() - 24, 0.76));

    /* Separate decrease/increase buttons make the music level adjustable in
     * predictable 10% steps without relying on an external device control. */
    double vy = settings_row_y(5);
    double vh = settings_btn_h();
    double side = settings_volume_side_w();
    const char *volume = tr_music_volume();
    button_scaled("-", menu_x(), vy, side, vh, fit_text_scale("-", side - 8, 0.8));
    button_scaled(volume, settings_volume_label_x(), vy, settings_volume_label_w(), vh,
                  fit_text_scale(volume, settings_volume_label_w() - 12, 0.68));
    button_scaled("+", settings_volume_plus_x(), vy, side, vh, fit_text_scale("+", side - 8, 0.8));

    /* UST (Unofficial Sound Track) button at the bottom-left. */
    double vy_ust = settings_row_y(6);
    button_scaled("UST", menu_x(), vy_ust, menu_btn_w(), settings_btn_h(),
                  fit_text_scale("UST", menu_btn_w() - 24, 0.76));
}

static void draw_card_look(double look, double x, double y, double scale) {
    if (look != LOOK_NONE) {
        tex(x, y, look_idle_tex(look), 0, scale);
        return;
    }
    double side = 50 * scale;
    rect(x, y, side, side, fighter_fallback_rgb);
}

/* Draw rounded class portrait, falling back to battle sprite until card art uploads. */
static void draw_class_render(double cls, double skin, double x, double y, double target_px) {
    if (class_card_render_ready(cls, skin) == 1) {
        /* Keep all class portraits at the same size inside their cards. */
        tex_round(x, y, class_card_tex(cls, skin), target_px / CARD_RENDER_PX,
                  target_px * card_render_radius_frac);
        return;
    }
    draw_card_look(card_look(cls, skin), x, y, target_px / 50);
}

/* Draw shop class card with pressed-colour feedback and stable geometry. */
static void draw_class_card(double vi) {
    double cls = visible_class_at(vi);
    double top = classes_top();
    /* Shop cards are screen content too: travel with the outgoing screen as a
     * complete unit, including portrait, labels and their action pill. */
    double x = ui_button_draw_x(classes_card_x(vi), top);
    double w = classes_card_w();
    double selected = 0;
    if (player_class == cls && class_owned_of(cls) == 1) {
        selected = 1;
    }
    double p = button_press_k(x, top, w, class_card_h);
    uint32_t tc = shade(text_color, 1 - PRESS_SHADE * p);
    card_state(x, top, w, class_card_h, selected, 0, 1 - PRESS_SHADE * p);
    double sprite = class_render_px();
    double sx = x + (w - sprite) / 2;
    /* Render base class appearance in shop regardless of equipped skin. */
    draw_class_render(cls, SKIN_NORMAL, sx, class_sprite_y(), sprite);
    centered_text(class_name_of(cls), x, w, class_title_y(),
                  cls == CLASS_AZUM && azum_buff_active == 1 ? shade(RGB(255,48,48), 1 - PRESS_SHADE * p) : tc,
                  class_title_scale());
    centered_text(ds_concat("Rank ", ds_num_to_string(class_rank_of(cls))), x, w, class_rank_y(), tc, 0.48);
    const char *motto = class_desc_of(cls);
    centered_text(motto, x, w, class_desc_y(), tc, fit_text_scale(motto, w - 16, 0.5));
    centered_text(ds_concat(ds_concat(tr_level(), " "), ds_num_to_string((double)(class_level_of(cls)))), x, w,
                  class_level_y(), tc, 0.45);
    if (flash_sale_active == 1 && class_owned_of(cls) == 0) {
        /* A discounted price is red, so the sale is visible at a glance. */
        button_scaled_card(class_pick_label(cls), x + class_pick_inset(), class_pick_y(), class_pick_w(), class_pick_h,
                           0.55, RGB(255,48,48));
    } else {
        button_scaled_card(class_pick_label(cls), x + class_pick_inset(), class_pick_y(), class_pick_w(), class_pick_h,
                           0.55, text_color);
    }
}

static void draw_class_stats(void) {
    double y = stat_motto_y();
    /* Stars and their description are one footer group: do not leave either
     * behind while the rest of the class shop enters or exits to the right. */
    double x_offset = ui_button_draw_x(0, y);
    draw_imbalance_stars(x_offset);
    const char *smotto = class_desc_of(player_class);
    double scale = fit_text_scale(smotto, screen_w - 2 * screen_margin, 0.8);
    text_scaled(smotto, center_x(text_ink_width(smotto) * scale) + x_offset, y, text_color, scale);
}

static void draw_classes(void) {
    screen_fill();
    double top = classes_top();
    if (flash_sale_active == 1) {
        const char *sale = language == 1 ? "ФЛЕШ-РАСПРОДАЖА -10%" : "FLASH SALE -10%";
        double sale_y = top - 34;
        double sale_x = ui_button_draw_x((screen_w - text_ink_width(sale) * 0.6) / 2, sale_y);
        text_scaled(sale, sale_x, sale_y, RGB(255,48,48), 0.6);
    }
    classes_scroll_clamp();
    if (classes_scroll_needed() == 1) {
        ds_gfx_scissor(ui_button_draw_x(screen_margin - 2, top), top - 8, classes_viewport_w() + 4,
                       class_card_h + 16);
    }
    double vi = 0;
    double last = classes_visible_count();
    while (vi < last) {
        double cx = ui_button_draw_x(classes_card_x(vi), top);
        if (cx + classes_card_w() > 0 && cx < screen_w) {
            draw_class_card(vi);
        }
        vi = vi + 1;
    }
    if (classes_scroll_needed() == 1) {
        ds_gfx_scissor(0, 0, 0, 0);
    }
    if (classes_scroll_needed() == 1) {
        /* Draw proportional horizontal scrollbar when strip overflows viewport. */
        double track_w = classes_viewport_w();
        double track_y = top - 14;
        double track_x = ui_button_draw_x(screen_margin, top);
        roundrect(track_x, track_y, track_w, 5, 2, card_bg);
        double thumb_w = fmax(28, track_w * classes_viewport_w() / classes_strip_w());
        if (thumb_w > track_w) thumb_w = track_w;
        double thumb_x = track_x + (track_w - thumb_w) * classes_scroll / classes_scroll_max();
        roundrect(thumb_x, track_y, thumb_w, 5, 2, text_color);
    }
    button_scaled(tr_levels(), levels_btn_x(), class_actions_y(), class_action_w(), btn_h, 0.9);
    if (skins_btn_visible() == 1) {
        button_scaled(tr_skins(), skins_btn_x(), class_actions_y(), class_action_w(), btn_h, 0.9);
    }
    class_msg_t = tick_down(class_msg_t);
    draw_msg(class_msg_text(), class_msg_y(), class_msg_t);
    draw_class_stats();
    draw_back();
}

static void draw_level_row(double n) {
    double x = levels_x();
    double w = levels_w();
    double y = levels_row_y(n);
    double selected = 0;
    if (player_level == n && n <= levels_unlocked) {
        selected = 1;
    }
    /* A level row is picked like a button, so it answers the touch like one. */
    double p = button_press_k(x, y, w, level_row_h);
    uint32_t tc = shade(text_color, 1 - PRESS_SHADE * p);
    card_state(x, y, w, level_row_h, selected, 0, 1 - PRESS_SHADE * p);
    centered_text(ds_concat(ds_concat(tr_level(), " "), ds_num_to_string((double)(n))), x, w, y + 10, tc, 0.62);
    centered_text(tr_class_level_effect(player_class, n), x, w, y + 34, tc, 0.46);
    /* During the flash sale the unlock price is red, like class prices. */
    uint32_t status_c = tc;
    if (flash_sale_active == 1 && n == class_unlocked_of(player_class) + 1) {
        status_c = shade(RGB(255,48,48), 1 - PRESS_SHADE * p);
    }
    centered_text(level_status_of(player_class, n), x, w, y + 52, status_c, 0.42);
}

static void draw_levels(void) {
    screen_fill();
    double n = 1;
    while (n <= max_level) {
        draw_level_row(n);
        n = n + 1;
    }
    level_msg_t = tick_down(level_msg_t);
    draw_msg(level_msg_text(), levels_msg_y(), level_msg_t);
    draw_back();
}

static void draw_skin_card(double index) {
    double skin = skin_at_index(player_class, index);
    double card_scale = skin_card_scale(skin);
    double base_w = skins_card_w_fit();
    double w = base_w * card_scale;
    double h = skin_card_h * card_scale;
    double top = skins_top() + (skin_card_h - h) / 2;
    double x = ui_button_draw_x(skins_card_x(index) + (base_w - w) / 2, top);
    double locked = 1 - skin_unlocked(skin);
    double selected = 0;
    if (current_skin() == skin) {
        selected = 1;
    }
    /* The Meme skin gets a slightly smaller card than the other Azum skins. */
    double p = button_press_k(x, top, w, h);
    card_state(x, top, w, h, selected, locked, 1 - PRESS_SHADE * p);
    double sprite = 50 * skin_preview_scale() * card_scale;
    double sx = x + (w - sprite) / 2;
    double preview_y = top + (skin_preview_y() - skins_top()) * card_scale;
    draw_class_render(player_class, skin, sx, preview_y, sprite);
    uint32_t c = shade(panel_text(locked), 1 - PRESS_SHADE * p);
    const char *status = skin_hint_for(player_class, skin);
    if (locked == 0) {
        status = tr_class_pick();
        if (selected == 1) {
            status = tr_class_selected();
        }
    }
    const char *name = skin_name_of(skin);
    double name_y = top + (skin_name_y() - skins_top()) * card_scale;
    double status_y = top + (skin_status_y() - skins_top()) * card_scale;
    centered_text(name, x, w, name_y, c, fit_text_scale(name, w - 10 * card_scale, 0.8 * card_scale));
    centered_text(status, x, w, status_y, c, fit_text_scale(status, w - 10 * card_scale, 0.45 * card_scale));
}

static void draw_skins(void) {
    screen_fill();
    double skin = 0;
    while (skin < skin_count_for(player_class)) {
        draw_skin_card(skin);
        skin = skin + 1;
    }
    skin_msg_t = tick_down(skin_msg_t);
    draw_msg(tr_skins_note_for(player_class), skins_msg_y(), skin_msg_t);
    draw_back();
}

/* Keep every wheel label in the wheel's moving group rather than using a
 * stationary centred-text helper during the screen transition. */
static void draw_wheel_text(const char *label, double y, uint32_t color, double scale, double x_offset) {
    text_scaled(label, center_x(text_ink_width(label) * scale) + x_offset, y, color, scale);
}

static void draw_wheel(void) {
    screen_fill();
    double radius = wheel_ui_radius();
    double cy = wheel_ui_center_y();
    /* The title, wheel art, sector labels, result and Spin control travel as
     * one group from/to the right. */
    double x_offset = ui_button_draw_x(0, cy);
    const char *title = language == 1 ? "Колесо фортуны" : "Fortune wheel";
    text(title, center_x(text_ink_width(title)) + x_offset, title_y(), text_color);
    draw_back();

    double cx = screen_w / 2 + x_offset;
    double rotation = wheel_rotation;
    if (wheel_anim_t > 0) {
        double progress = clamp(1 - wheel_anim_t / WHEEL_SPIN_DURATION, 0, 1);
        double eased = progress * progress * (3 - 2 * progress);
        rotation = wheel_spin_start + wheel_spin_delta * eased;
    }

    /* Pumpkin Cube is exclusive, so the Wheel holds only cup rewards. */
    const uint32_t colors[6] = {RGB(51,132,216), RGB(55,167,131), RGB(57,170,184),
                                RGB(216,92,104), RGB(130,99,199), RGB(218,160,39)};
    const char *values[6] = {"+1", "+3", "+5", "+10", "+15", "+100"};
    const char *units[6] = {"Кубки", "Кубки", "Кубки", "Кубки", "Кубки", "Кубки"};
    if (language == 0) {
        units[0] = "Cups";
        units[1] = "Cups";
        units[2] = "Cups";
        units[3] = "Cups";
        units[4] = "Cups";
        units[5] = "Cups";
    }

    const uint32_t wheel_outline = RGB(0,0,0);
    const double wheel_outline_px = 4;
    /* A single neutral-grey rim backs every sector; all dividers use the same stroke. */
    circle(cx, cy, radius + wheel_outline_px, wheel_outline);
    const double slice_count = 6;
    const double slice_degrees = 360.0 / slice_count;
    double slice = 0;
    while (slice < slice_count) {
        double center_deg = -90 + slice * slice_degrees + rotation;
        sector(cx, cy, radius, center_deg - slice_degrees / 2, slice_degrees, colors[(int)slice]);
        slice = slice + 1;
    }
    slice = 0;
    while (slice < slice_count) {
        double a = (-90 - slice_degrees / 2 + slice * slice_degrees + rotation) * 3.141592653589793 / 180;
        line(cx, cy, cx + cos(a) * radius, cy + sin(a) * radius,
             wheel_outline_px, wheel_outline);
        slice = slice + 1;
    }

    slice = 0;
    while (slice < slice_count) {
        double a = (-90 + slice * slice_degrees + rotation) * 3.141592653589793 / 180;
        double px = cx + cos(a) * radius * 0.58;
        double py = cy + sin(a) * radius * 0.58;
        double label_w = radius * 0.62;
        double label_h = radius * 0.38;
        double label_y = py - label_h * 0.5;
        double main_h = label_h * (units[(int)slice][0] ? 0.56 : 1.0);
        double main_scale = fmin(fit_text_scale(values[(int)slice], label_w, 0.86),
                                 fmax(0.20, (main_h - 2) / text_ink_height(values[(int)slice])));
        double main_x = px - text_ink_width(values[(int)slice]) * main_scale * 0.5;
        text_in_field(values[(int)slice], main_x, label_y, main_h, RGB(255,255,255), main_scale);
        if (units[(int)slice][0]) {
            double unit_y = label_y + main_h;
            double unit_h = label_h - main_h;
            double unit_scale = fmin(fit_text_scale(units[(int)slice], label_w, 0.48),
                                     fmax(0.20, (unit_h - 2) / text_ink_height(units[(int)slice])));
            double unit_x = px - text_ink_width(units[(int)slice]) * unit_scale * 0.5;
            text_in_field(units[(int)slice], unit_x, unit_y, unit_h, RGB(242,242,242), unit_scale);
        }
        slice = slice + 1;
    }

    /* Monochrome hub: a near-black solid centre with a neutral grey outline. */
    circle(cx, cy, radius * 0.23 - 2, RGB(16,16,16));
    ring(cx, cy, radius * 0.23, wheel_outline_px, wheel_outline);
    /* Pointer reaches the outer rim instead of stopping short of it. */
    line(cx, cy - radius - wheel_outline_px, cx, cy - radius + 24, wheel_outline_px, wheel_outline);

    const char *spins = ds_concat(language == 1 ? "Прокрутки: " : "Spins: ",
                                  ds_num_to_string((double)net_load_wheel_spins()));
    draw_wheel_text(spins, cy + radius + 24, text_color, 0.48, x_offset);
    if (wheel_anim_t > 0) {
        draw_wheel_text(language == 1 ? "Колесо крутится..." : "The wheel is spinning...",
                        cy + radius + 48, text_color, 0.46, x_offset);
    } else if (wheel_result_kind == 2) {
        const char *won = ds_concat(language == 1 ? "Выигрыш: +" : "You won +",
                                    ds_concat(ds_num_to_string(wheel_result_cups), language == 1 ? " кубков" : " cups"));
        draw_wheel_text(won, cy + radius + 48, RGB(255,209,102), 0.50, x_offset);
    } else if (wheel_result_kind == 3) {
        draw_wheel_text(language == 1 ? "Прокруток нет" : "No spins available",
                        cy + radius + 48, RGB(255,255,255), 0.50, x_offset);
    }
    double spin_y = wheel_ui_button_y();
    button_scaled_card(language == 1 ? "Крутить" : "Spin", center_x(btn_w) + x_offset, spin_y, btn_w, btn_h,
                       1.0, text_color);

}

static double lb_place_bg(double i) {
    if (i == 0) {
        return RGB(61,50,21);
    }
    if (i == 1) {
        return RGB(46,46,46);
    }
    if (i == 2) {
        return RGB(58,36,20);
    }
    return card_bg;
}

static double leaderboard_profile = -1;

static void draw_lb_row(double i) {
    double x = lb_x();
    double y = lb_row_y(i);
    double w = lb_w();
    roundrect(x, y, w, lb_row_h, 12, lb_place_bg(i));
    const char *place = ds_concat("#", ds_num_to_string((double)((i + 1))));
    const char *nick = net_leaderboard_nick(i);
    const char *cup_s = ds_concat("", ds_num_to_string((double)(floor(net_leaderboard_cups(i) + 0.5))));
    double scale = 0.6;
    double th = text_ink_height(place) * scale;
    double tt = text_ink_top(place) * scale;
    double ty = y + (lb_row_h - th) / 2 - tt + 1;
    double cw = text_ink_width(cup_s) * scale;
    double nick_x = x + 70;
    double nick_max_w = x + w - card_text_pad - cw - 10 - nick_x;
    double nick_scale = scale;
    double nick_w = nick_render_width(nick, nick_scale);
    if (nick_w > nick_max_w && nick_w > 0) nick_scale = nick_scale * nick_max_w / nick_w;
    text_scaled(place, x + card_text_pad, ty, text_color, scale);
    draw_styled_nick(nick, nick_x, ty, text_color, nick_scale);
    text_scaled(cup_s, x + w - card_text_pad - cw, ty, text_color, scale);
}

static const char *leaderboard_playtime_text(double seconds) {
    static char out[80];
    long long minutes = (long long)floor(seconds / 60);
    long long days = minutes / 1440;
    long long hours = (minutes % 1440) / 60;
    long long mins = minutes % 60;
    if (days > 0)
        snprintf(out, sizeof(out), "%lldd  %lldh  %lldm", days, hours, mins);
    else if (hours > 0)
        snprintf(out, sizeof(out), "%lldh  %lldm", hours, mins);
    else
        snprintf(out, sizeof(out), "%lldm", mins);
    return out;
}

static void draw_leaderboard_profile(void) {
    double i = leaderboard_profile;
    if (i < 0 || i >= net_leaderboard_count()) return;
    double w = clamp(screen_w - 42, 300, 430);
    double h = clamp(screen_h - 42, 350, 410);
    double x = (screen_w - w) / 2;
    double y = (screen_h - h) / 2;
    double cls = net_leaderboard_class(i);
    double skin = net_leaderboard_skin(i);
    double level = net_leaderboard_level(i);
    double rank = clamp(floor(net_leaderboard_rank_xp(i) / 6), 0, 100);
    const char *nick = net_leaderboard_nick(i);
    const char *time_s = leaderboard_playtime_text(net_leaderboard_playtime(i));
    uint32_t edge = RGB(177, 128, 255);
    uint32_t panel_bg = RGB(35, 25, 61);
    uint32_t pill_bg = RGB(57, 42, 91);

    rect(0, 0, screen_w, screen_h, 0xB0000000u);
    roundrect(x + 5, y + 7, w, h, 24, 0x80000000u);
    roundrect(x - 3, y - 3, w + 6, h + 6, 27, edge);
    roundrect(x, y, w, h, 24, panel_bg);
    roundrect(x, y, w, 12, 8, RGB(224, 185, 255));

    double portrait = clamp(h * 0.27, 100, 116);
    double px = x + (w - portrait) / 2;
    double py = y + 30;
    roundrect(px - 7, py - 7, portrait + 14, portrait + 14, 24, edge);
    draw_class_render(cls, skin, px, py, portrait);

    double close_size = 36;
    roundrect(x + w - close_size - 12, y + 17, close_size, close_size, 12, pill_bg);
    /* Draw the close mark as geometry so no platform font can replace it with
     * a question-mark glyph. */
    double close_cx = x + w - 12 - close_size / 2;
    double close_cy = y + 17 + close_size / 2;
    line(close_cx - 7, close_cy - 7, close_cx + 7, close_cy + 7, 3, text_color);
    line(close_cx + 7, close_cy - 7, close_cx - 7, close_cy + 7, 3, text_color);

    double name_y = py + portrait + 19;
    double name_scale = fit_text_scale(nick, w - 54, 0.86);
    double name_w = nick_render_width(nick, name_scale);
    if (name_w > w - 54 && name_w > 0) {
        name_scale = name_scale * (w - 54) / name_w;
        name_w = nick_render_width(nick, name_scale);
    }
    draw_styled_nick(nick, x + (w - name_w) / 2, name_y, RGB(255,255,255), name_scale);
    double info_y = name_y + 45;
    double gap = 10;
    double info_w = (w - 48 - gap) / 2;
    roundrect(x + 19, info_y, info_w, 58, 16, pill_bg);
    roundrect(x + 19 + info_w + gap, info_y, info_w, 58, 16, pill_bg);
    centered_text("RANK", x + 19, info_w, info_y + 7, RGB(202,180,255), 0.38);
    centered_text(ds_num_to_string(rank), x + 19, info_w, info_y + 27, text_color, 0.65);
    centered_text("LEVEL", x + 19 + info_w + gap, info_w, info_y + 7, RGB(202,180,255), 0.38);
    centered_text(ds_num_to_string(level), x + 19 + info_w + gap, info_w, info_y + 27, text_color, 0.65);

    double time_y = info_y + 72;
    roundrect(x + 19, time_y, w - 38, 64, 16, pill_bg);
    centered_text("PLAYTIME", x + 19, w - 38, time_y + 8, RGB(202,180,255), 0.38);
    centered_text(time_s, x + 19, w - 38, time_y + 31, text_color,
                  fit_text_scale(time_s, w - 65, 0.62));
}

static void draw_leaderboard(void) {
    screen_fill();
    double st = net_leaderboard_status();
    if (st == 1) {
        lb_wait = lb_wait + dt;
        if (lb_wait > lb_wait_max) {
            ctext(tr_no_connection(), screen_h / 2, text_color);
        } else {
            ctext(tr_loading(), screen_h / 2, text_color);
        }
        draw_back();
        return;
    }
    if (st == 4) {
        ctext(tr_no_connection(), screen_h / 2, text_color);
        draw_back();
        return;
    }
    double count = net_leaderboard_count();
    if (count == 0) {
        ctext(tr_no_data(), screen_h / 2, text_color);
    } else {
        double i = 0;
        while (i < count) {
            draw_lb_row(i);
            i = i + 1;
        }
    }
    draw_back();
    draw_leaderboard_profile();
}
