static double fit_w(double w) { return clamp(w, 0, screen_w - 2 * screen_margin); }

static double center_x(double w) { return (screen_w - w) / 2; }

static double title_y(void) { return back_y + btn_h + title_gap; }

static double wheel_ui_radius(void) {
    double radius = fmin(screen_w * 0.42, screen_h * 0.30);
    /* The wheel is now only cup rewards: leave breathing room under the title
     * rather than reserving a block for an odds table. */
    double fit = (screen_h - title_y() - 36 - 70 - btn_h) * 0.5;
    radius = fmin(radius, fmin(fit, 330));
    return clamp(radius, 32, 330);
}

static double wheel_ui_center_y(void) {
    double radius = wheel_ui_radius();
    double group_height = radius * 2 + 70 + btn_h;
    double top = fmax(title_y() + 36, (screen_h - group_height) / 2);
    return top + radius;
}

static double wheel_ui_button_y(void) {
    return wheel_ui_center_y() + wheel_ui_radius() + 70;
}

static double content_top(void) { return title_y() + list_top_gap; }

static double menu_btn_w(void) { return btn_w; }

/* The new theme centres the menu; the old one keeps it at the left margin. */
static double menu_x(void) {
    if (new_theme == 1) {
        return center_x(btn_w);
    }
    return screen_margin;
}

static double menu_stride(void) { return btn_h + btn_gap; }

static double menu_top(void) { return screen_h / 2 - (lobby_rows * btn_h + (lobby_rows - 1) * btn_gap) / 2; }

static double menu_row(double i) { return menu_top() + i * menu_stride(); }

static double hit_menu_row(double px, double py, double i) {
    return hit_button(px, py, menu_x(), menu_row(i), menu_btn_w(), btn_h);
}

static double settings_stride(void) {
    double s = menu_stride();
    double fit = (screen_h - 16 - settings_top() - btn_h) / (SETTINGS_ROWS - 1);
    if (fit < s) {
        s = fit;
    }
    if (s < 24) {
        s = 24;
    }
    return s;
}

static double settings_btn_h(void) {
    double h = settings_stride();
    if (h > btn_h) {
        h = btn_h;
    }
    return h;
}

static double settings_top(void) {
        /* The settings list starts at the same height as the Play button. */
    return menu_top();
}

static double settings_row_y(double i) { return settings_top() + i * settings_stride(); }

static double hit_settings_row(double px, double py, double i) {
    return hit_button(px, py, menu_x(), settings_row_y(i), menu_btn_w(), settings_btn_h());
}

static double settings_volume_gap(void) { return fmin(btn_gap, menu_btn_w() * 0.04); }
static double settings_volume_side_w(void) { return (menu_btn_w() - 2 * settings_volume_gap()) * 0.20; }
static double settings_volume_label_x(void) { return menu_x() + settings_volume_side_w() + settings_volume_gap(); }
static double settings_volume_label_w(void) {
    return menu_btn_w() - 2 * settings_volume_side_w() - 2 * settings_volume_gap();
}
static double settings_volume_plus_x(void) {
    return settings_volume_label_x() + settings_volume_label_w() + settings_volume_gap();
}

static double lobby_title_y(void) { return menu_top() - 70; }

static double lobby_wheel_button_x(void) { return screen_margin; }

static double lobby_wheel_button_y(void) {
    double y = screen_h - screen_margin - btn_h;
    if (bpass_allowed() == 1 && lobby_wheel_button_x() + btn_w > bpass_corner_x()) {
        y = y - btn_h - btn_gap;
    }
    return y;
}

/* Center lobby caption horizontally over the button column. */
static double lobby_label_x(double w) {
    return menu_x() + (btn_w - w) / 2;
}

static double lobby_hello_y(void) { return 18; }

static double lobby_money_y(void) { return menu_row(lobby_rows - 1) + btn_h + 12; }

static double lobby_msg_y(void) { return lobby_money_y() + money_line_h + 6; }

static double classes_card_w(void) {
    double n = classes_page_size();
    double total_gap = class_gap * (n - 1);
    double w = (screen_w - 2 * screen_margin - total_gap) / n;
    /* Preserve the reserved off-screen card even on very wide displays. */
    return fmax(w, class_card_min_w);
}

static double classes_top(void) {
    double top = back_y + btn_h + title_gap;
    return top;
}

static double classes_card_x(double vi) {
    return classes_row_x() + vi * (classes_card_w() + class_gap);
}

/* Compute shop card portrait render size scaled to card width. */
static double class_render_px(void) {
    double w = classes_card_w();
    double t = (w - class_card_min_w) / (class_card_max_w - class_card_min_w);
    t = clamp(t, 0, 1);
    return (84 + t * (108 - 84)) * 0.88;
}

static double class_sprite_y(void) { return classes_top() + 14; }

static double class_title_scale(void) { return 0.85; }

static double class_title_y(void) { return classes_top() + 126; }

static double class_rank_y(void) { return classes_top() + 157; }

static double class_desc_y(void) { return classes_top() + 181; }

static double class_level_y(void) { return classes_top() + 205; }

static double class_pick_inset(void) { return 24; }

static double class_pick_w(void) { return classes_card_w() - 2 * class_pick_inset(); }

static double class_pick_y(void) { return classes_top() + class_card_h - class_pick_h - class_pick_pad; }

static double hit_class_card(double px, double py, double vi) {
    return hit_button(px, py, classes_card_x(vi), classes_top(), classes_card_w(), class_card_h);
}

/* Test whether point hits the buy/select pill inside shop card `vi`. */
static double hit_class_pill(double px, double py, double vi) {
    return hit_button(px, py, classes_card_x(vi) + class_pick_inset(), class_pick_y(), class_pick_w(), class_pick_h);
}

static double classes_swipe_zone(double px, double py) {
    /* Enable horizontal strip dragging only when cards overflow viewport. */
    return classes_scroll_needed() == 1 && px >= screen_margin && px <= screen_w - screen_margin &&
           py >= classes_top() && py <= classes_top() + class_card_h;
}

static double class_actions_y(void) { return classes_top() + class_card_h + class_gap; }

static double class_action_w(void) {
    double half = (screen_w - 2 * screen_margin - class_action_gap) / 2;
    return clamp(half, 0, btn_w);
}

static double levels_btn_x(void) {
    if (class_has_skins(player_class) == 0) {
        return screen_w / 2 - class_action_w() / 2;
    }
    return screen_w / 2 - class_action_gap / 2 - class_action_w();
}

static double skins_btn_x(void) { return screen_w / 2 + class_action_gap / 2; }

static double class_has_skins(double cls) {
    return cls == CLASS_ORDINARY || cls == CLASS_AZUM || cls == CLASS_SANTA || cls == CLASS_EBUC ||
           cls == CLASS_ASTRA;
}

static double skins_btn_visible(void) { return class_has_skins(player_class); }

static double hit_levels_btn(double px, double py) {
    return hit_button(px, py, levels_btn_x(), class_actions_y(), class_action_w(), btn_h);
}

static double hit_skins_btn(double px, double py) {
    if (skins_btn_visible() == 0) {
        return 0;
    }
    return hit_button(px, py, skins_btn_x(), class_actions_y(), class_action_w(), btn_h);
}

static double class_msg_y(void) { return class_actions_y() + btn_h + 14; }

static double stat_motto_y(void) { return screen_h - 142; }

static double levels_w(void) { return fit_w(list_w); }

static double levels_x(void) { return center_x(levels_w()); }

static double levels_top(void) { return content_top() + 30; }

static double levels_row_y(double n) { return levels_top() + (n - 1) * (level_row_h + level_row_gap); }

static double levels_msg_y(void) { return levels_row_y(max_level) + level_row_h + 12; }

static double hit_level_row(double px, double py, double n) {
    return hit_button(px, py, levels_x(), levels_row_y(n), levels_w(), level_row_h);
}

static double skins_card_gap_fit(void) {
    double count = skin_count_for(player_class);
    double available = screen_w - 2 * screen_margin;
    if (skin_card_w * count + skin_card_gap * (count - 1) <= available) return skin_card_gap;
    return 8;
}

static double skins_card_w_fit(void) {
    double count = skin_count_for(player_class);
    double gap = skins_card_gap_fit();
    double available = screen_w - 2 * screen_margin - gap * (count - 1);
    return fmin(skin_card_w, fmax(48, available / count));
}

static double skins_total_w(void) {
    double count = skin_count_for(player_class);
    return skins_card_w_fit() * count + skins_card_gap_fit() * (count - 1);
}

static double skins_card_x(double i) {
    return center_x(skins_total_w()) + i * (skins_card_w_fit() + skins_card_gap_fit());
}

static double skins_top(void) { return content_top() + 30; }

static double skin_card_scale(double skin) { return skin == SKIN_MEME ? 0.9 : 1.0; }

static double skin_preview_scale(void) { return fmin(1.8, (skins_card_w_fit() - 12) / 50); }

static double skin_preview_y(void) { return skins_top() + 16; }

static double skin_name_y(void) { return skins_top() + 118; }

static double skin_status_y(void) { return skins_top() + 146; }

static double skins_msg_y(void) { return skins_top() + skin_card_h + 16; }

static double hit_skin_card(double px, double py, double i) {
    double scale = skin_card_scale(skin_at_index(player_class, i));
    double w = skins_card_w_fit() * scale;
    double h = skin_card_h * scale;
    double x = skins_card_x(i) + (skins_card_w_fit() - w) / 2;
    double y = skins_top() + (skin_card_h - h) / 2;
    return hit_button(px, py, x, y, w, h);
}

static double ach_w(void) { return fit_w(760); }

static double ach_x(void) { return center_x(ach_w()); }

static double ach_top(void) { return content_top(); }

static double ach_card_y(double i) { return ach_top() + i * (ach_card_h + ach_card_gap); }

static double lb_w(void) { return fit_w(lb_w_max); }

static double lb_x(void) { return center_x(lb_w()); }

static double lb_top(void) { return content_top(); }

static double lb_row_y(double i) { return lb_top() + i * (lb_row_h + lb_row_gap); }

static double login_x(void) { return center_x(login_w) + login_ox; }

static double login_nick_y(void) { return screen_h / 2 - (login_local_mode == 0 ? 145 : 100) + login_oy; }

/* Login fields stay fixed with the backdrop; their action controls use the
 * shared in-place squeeze/fade rather than travelling to the right. */
static double login_content_offset(void) { return ui_button_draw_x(login_x(), login_nick_y()) - login_x(); }
static double login_draw_x(double x) { return x + login_content_offset(); }
static void login_button_scaled(const char *label, double logical_x, double y, double w, double h, double scale) {
    button_scaled_card(label, login_draw_x(logical_x), y, w, h, scale, text_color);
}
static void login_ctext_scaled(const char *s, double y, uint32_t color, double scale) {
    text_scaled(s, center_x(text_ink_width(s) * scale) + login_content_offset(), y, color, scale);
}

static double login_pass_y(void) { return login_nick_y() + login_fh + login_field_gap; }

static double login_pin2_y(void) { return login_pass_y() + login_fh + login_field_gap; }

static double login_btn_y(void) {
    if (login_local_mode == 1)
        return login_nick_y() + login_fh + login_btn_gap;
    return login_pin2_y() + login_fh + login_btn_gap;
}

static double login_btn_x(void) { return center_x(login_btn_w); }
/* The local/online chooser is a secondary action. Keep it out of the form
 * itself, in the lower-right corner, so the main button remains the obvious
 * sign-in/create action. */
static double login_mode_w(void) { return fit_w(240); }
static double login_mode_x(void) { return screen_w - screen_margin - login_mode_w(); }
static double login_mode_y(void) { return screen_h - screen_margin - btn_h * 0.76; }
static double hit_login_mode(double px, double py) {
    return hit_button(px, py, login_mode_x(), login_mode_y(), login_mode_w(), btn_h * 0.76);
}

static double login_msg_y(void) { return login_btn_y() + btn_h + 16; }

static double hit_login_field(double px, double py, double field_y) {
    return hit_rect(px, py, login_x(), field_y, login_w, login_fh);
}

static double hit_login_btn(double px, double py) {
    return hit_button(px, py, login_btn_x(), login_btn_y(), login_btn_w, btn_h);
}

static double modes_top(void) { return screen_h / 2 - (modes_rows * btn_h + (modes_rows - 1) * btn_gap) / 2; }

static double modes_row(double i) { return modes_top() + i * menu_stride(); }

static double hit_modes_row(double px, double py, double i) {
    return hit_button(px, py, menu_x(), modes_row(i), menu_btn_w(), btn_h);
}

/* Promo code: its own button in the bottom right corner of the modes screen. */
static double promo_corner_w(void) { return fit_w(220); }

static double promo_corner_x(void) { return screen_w - screen_margin - promo_corner_w(); }

static double promo_corner_y(void) { return screen_h - screen_margin - btn_h; }

static double hit_promo_corner(double px, double py) {
    return hit_button(px, py, promo_corner_x(), promo_corner_y(), promo_corner_w(), btn_h);
}

/* Lobby bottom-right battle pass button width. */
static double bpass_corner_w(void) { return fit_w(240); }

static double bpass_corner_x(void) { return screen_w - screen_margin - bpass_corner_w(); }

static double bpass_corner_y(void) { return screen_h - screen_margin - btn_h; }

static double hit_bpass_corner(double px, double py) {
    return hit_button(px, py, bpass_corner_x(), bpass_corner_y(), bpass_corner_w(), btn_h);
}

/* The warning has two actions: Documents on the left, consent on the right. */
static double warn_row_w(void) { return fit_w(920); }

static double warn_docs_w(void) { return clamp(warn_row_w() * 0.34, 150, 300); }

static double warn_docs_x(void) { return center_x(warn_row_w()); }

static double warn_btn_w(void) { return warn_row_w() - warn_docs_w() - 24; }

static double warn_btn_x(void) { return warn_docs_x() + warn_docs_w() + 24; }

static double warn_btn_y(void) { return screen_h / 2 + 176; }

static double hit_warn_btn(double px, double py) {
    return hit_button(px, py, warn_btn_x(), warn_btn_y(), warn_btn_w(), btn_h);
}

static double hit_warn_docs(double px, double py) {
    return hit_button(px, py, warn_docs_x(), warn_btn_y(), warn_docs_w(), btn_h);
}
