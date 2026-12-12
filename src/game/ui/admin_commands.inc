#define ADMIN_CMD_EVENT_COUNT 7
#define ADMIN_CMD_EVENT_W 68
#define ADMIN_CMD_EVENT_H 56

/* Event 5 (Columns) was removed. Keep the public ids of later events stable
 * while omitting 5 from the launcher entirely. */
static const int admin_cmd_event_ids[ADMIN_CMD_EVENT_COUNT] = {0, 1, 2, 3, 4, 6, 7};

static double admin_cmd_selected = -1;
static double admin_cmd_status;
static double admin_cmd_status_t;
static double admin_cmd_scroll;
static double admin_cmd_drag_id = -1;
static char admin_cmd_write_text[128];
static double admin_cmd_drag_x;
static double admin_cmd_drag_last_x;
static double admin_cmd_drag_moved;

static double admin_commands_allowed(void) { return admin_events_allowed(); }
static double admin_cmd_x(void) { return admin_panel_x() + admin_pad(); }
static double admin_cmd_w(void) { return admin_panel_w() - 2 * admin_pad(); }
static double admin_cmd_top(void) { return admin_grid_top(); }
static double admin_cmd_caption_h(void) { return 30; }
static double admin_cmd_write_y(void) { return admin_cmd_top() + admin_cmd_caption_h() + admin_gap(); }
static double admin_cmd_write_h(void) { return 52; }
static double admin_cmd_write_btn_w(void) { return 112; }
static double admin_cmd_write_field_w(void) {
    return admin_cmd_w() - admin_cmd_write_btn_w() - admin_gap();
}
static double admin_cmd_event_caption_y(void) {
    return admin_cmd_write_y() + admin_cmd_write_h() + 12;
}
static double admin_cmd_number_y(void) {
    return admin_cmd_event_caption_y() + admin_cmd_caption_h() + 10;
}
static double admin_cmd_event_step(void) { return ADMIN_CMD_EVENT_W + admin_gap(); }
static double admin_cmd_event_content_w(void) {
    return ADMIN_CMD_EVENT_COUNT * ADMIN_CMD_EVENT_W + (ADMIN_CMD_EVENT_COUNT - 1) * admin_gap();
}
static double admin_cmd_scroll_max(void) {
    double extra = admin_cmd_event_content_w() - admin_cmd_w();
    return extra > 0 ? extra : 0;
}
static void admin_cmd_scroll_clamp(void) {
    admin_cmd_scroll = clamp(admin_cmd_scroll, 0, admin_cmd_scroll_max());
}
static double admin_cmd_content_h(void) {
    return admin_cmd_caption_h() + admin_gap() + admin_cmd_write_h() + 12 + admin_cmd_caption_h() +
           10 + ADMIN_CMD_EVENT_H + 8;
}
static double admin_cmd_view_active(void) {
    return admin_panel_open == 1 && admin_tab == 2 && admin_commands_allowed() == 1;
}

static void admin_cmd_reset(void) {
    admin_cmd_selected = -1;
    admin_cmd_status = 0;
    admin_cmd_status_t = 0;
    admin_cmd_scroll = 0;
    admin_cmd_drag_id = -1;
    admin_cmd_drag_moved = 0;
}

static const char *admin_cmd_caption(void) {
    if (admin_cmd_status_t > 0) {
        if (admin_cmd_status == 3) return language == 1 ? "Все события выключены" : "All events switched off";
        if (admin_cmd_status == 4)
            return language == 1 ? "Выберите доступный ивент" : "Choose an available event";
        if (admin_cmd_status == 5)
            return language == 1 ? "Рейд H4c4k0r только для главного админа" : "The H4c4k0r raid is root-admin only";
        if (admin_cmd_status == 6) return language == 1 ? "Введите текст" : "Enter some text";
        if (admin_cmd_status == 7)
            return language == 1 ? "Писать объявления может только главный админ" : "Only the full admin can write banners";
        return language == 1 ? "Ивент запущен" : "Event launched";
    }
    return language == 1 ? "Запустить ивент" : "Run event";
}

static const char *admin_cmd_write_title(void) {
    return language == 1 ? "Что написать?" : "What do you want to write?";
}
static const char *admin_cmd_write_hint(void) {
    return language == 1 ? "Введите текст..." : "Enter text...";
}
static const char *admin_cmd_write_button(void) {
    return language == 1 ? "Написать" : "Write";
}

static double admin_cmd_event_allowed(double event_id) {
    for (int i = 0; i < ADMIN_CMD_EVENT_COUNT; i++) {
        if (admin_cmd_event_ids[i] == (int)event_id) return 1;
    }
    return 0;
}

static double admin_cmd_event_number(void) {
    return admin_cmd_event_allowed(admin_cmd_selected) == 1 ? admin_cmd_selected : -1;
}

static double admin_cmd_event_at(int slot) {
    if (slot < 0 || slot >= ADMIN_CMD_EVENT_COUNT) return -1;
    return admin_cmd_event_ids[slot];
}

/* One horizontal, clipped event strip. Drag or use the mouse wheel to reach
 * the final event when the row is wider than the panel. */
static void admin_cmd_event_rect(int slot, double *x, double *y) {
    admin_cmd_scroll_clamp();
    *x = admin_cmd_x() + slot * admin_cmd_event_step() - admin_cmd_scroll;
    *y = admin_cmd_number_y();
}

static void admin_cmd_turn_off_all(void) {
    if (admin_commands_allowed() == 0) return;
    play_button_click();
    net_event_set(0);
    admin_cmd_selected = 0;
    admin_cmd_status = 3;
    admin_cmd_status_t = 2.5;
    ds_log("admin: all events switched off");
}

static void admin_cmd_send(void) {
    double idx;
    if (admin_commands_allowed() == 0) return;
    idx = admin_cmd_event_number();
    if (idx < 0) {
        admin_cmd_status = 4;
        admin_cmd_status_t = 2.5;
        return;
    }
    if (idx == 7 && admin_hack_event_allowed() == 0) {
        admin_cmd_status = 5;
        admin_cmd_status_t = 2.5;
        return;
    }
    if (idx == 0) {
        /* Number zero is the single, obvious control for stopping any event. */
        admin_cmd_turn_off_all();
        return;
    }
    play_button_click();
    admin_handle(ds_concat("event ", ds_num_to_string(idx)));
    admin_cmd_status = 2;
    admin_cmd_status_t = 2.5;
}

static void admin_cmd_write_sync(void) {
    if (keyboard_visible() == 1) keyboard_get_text_to(admin_cmd_write_text, sizeof(admin_cmd_write_text));
}

static void admin_cmd_write_focus(void) {
    admin_cmd_write_sync();
    keyboard_clear();
    if (admin_cmd_write_text[0]) keyboard_type(admin_cmd_write_text);
    keyboard_show();
}

static void admin_cmd_write_send(void) {
    char clean[sizeof(admin_cmd_write_text)];
    char banner[sizeof(admin_cmd_write_text) + 40];
    int i, n = 0;
    admin_cmd_write_sync();
    keyboard_hide();
    for (i = 0; admin_cmd_write_text[i] && n < (int)sizeof(clean) - 1; i++) {
        char c = admin_cmd_write_text[i];
        if (c != '"' && c != '\n' && c != '\r') clean[n++] = c;
    }
    clean[n] = 0;
    if (n == 0) {
        admin_cmd_status = 6;
        admin_cmd_status_t = 2.5;
        return;
    }
    if (is_admin() == 0) {
        admin_cmd_status = 7;
        admin_cmd_status_t = 2.5;
        return;
    }
    snprintf(banner, sizeof(banner), "%s: %s", net_login_nick(), clean);
    net_banner_send(banner, "white");
    admin_cmd_write_text[0] = 0;
    keyboard_clear();
    admin_cmd_status = 0;
    admin_cmd_status_t = 0;
    ds_log("admin banner sent: %s", banner);
}

static void admin_cmd_event_press(double idx) {
    if (admin_commands_allowed() == 0 || admin_cmd_event_allowed(idx) == 0) return;
    if (keyboard_visible() == 1) {
        admin_cmd_write_sync();
        keyboard_hide();
    }
    admin_cmd_selected = idx;
    admin_cmd_send();
}

static void admin_cmd_press(double x, double y) {
    double x0 = admin_cmd_x();
    double write_y = admin_cmd_write_y();
    if (admin_cmd_view_active() == 0) return;
    if (hit_rect(x, y, x0, write_y, admin_cmd_write_field_w(), admin_cmd_write_h()) == 1) {
        admin_cmd_write_focus();
        return;
    }
    if (hit_rect(x, y, x0 + admin_cmd_write_field_w() + admin_gap(), write_y,
                 admin_cmd_write_btn_w(), admin_cmd_write_h()) == 1) {
        admin_cmd_write_send();
        return;
    }
}

static double admin_cmd_touch(double x, double y, double action, double id) {
    double vx = admin_cmd_x();
    double vy = admin_cmd_number_y();
    double vw = admin_cmd_w();
    if (admin_cmd_view_active() == 0) return 0;

    if (action == 3 && id == admin_cmd_drag_id) {
        admin_cmd_drag_id = -1;
        admin_cmd_drag_moved = 0;
        return 1;
    }
    if (admin_cmd_drag_id >= 0) {
        if (id != admin_cmd_drag_id) return 1;
        if (action == 2) {
            double dx = x - admin_cmd_drag_last_x;
            admin_cmd_drag_last_x = x;
            if (fabs(x - admin_cmd_drag_x) > 9) admin_cmd_drag_moved = 1;
            if (admin_cmd_scroll_max() > 0) {
                admin_cmd_scroll = clamp(admin_cmd_scroll - dx, 0, admin_cmd_scroll_max());
            }
            return 1;
        }
        if (action == 1) {
            double moved = admin_cmd_drag_moved;
            admin_cmd_drag_id = -1;
            admin_cmd_drag_moved = 0;
            if (moved == 0 && x >= vx && x <= vx + vw && y >= vy && y <= vy + ADMIN_CMD_EVENT_H) {
                double content_x = x - vx + admin_cmd_scroll;
                int slot = (int)floor(content_x / admin_cmd_event_step());
                double within = content_x - slot * admin_cmd_event_step();
                if (slot >= 0 && slot < ADMIN_CMD_EVENT_COUNT && within <= ADMIN_CMD_EVENT_W) {
                    admin_cmd_event_press(admin_cmd_event_at(slot));
                }
            }
            return 1;
        }
        return 1;
    }

    if (action == 0 && x >= vx && x <= vx + vw &&
        y >= vy && y <= vy + ADMIN_CMD_EVENT_H) {
        admin_cmd_drag_id = id;
        admin_cmd_drag_x = x;
        admin_cmd_drag_last_x = x;
        admin_cmd_drag_moved = 0;
        return 1;
    }
    return 0;
}

static double admin_cmd_wheel(double steps) {
    if (admin_cmd_view_active() == 0 || admin_cmd_scroll_max() <= 0) return 0;
    admin_cmd_scroll = clamp(admin_cmd_scroll - steps * 64, 0, admin_cmd_scroll_max());
    return 1;
}
static void admin_cmd_tick(void) {
    if (admin_cmd_view_active() == 1 && keyboard_visible() == 1) admin_cmd_write_sync();
    if (admin_cmd_status_t > 0) admin_cmd_status_t = tick_down(admin_cmd_status_t);
}

static void admin_cmd_black_btn(const char *label, double x, double y, double w, double h, double selected,
                                double scale) {
    /* Match the warning dialogue exactly: white is a rim/text colour only. */
    roundrect(x, y, w, h, 9, selected == 1 ? admin_on() : admin_off());
    roundrect_outline(x, y, w, h, 9, 2, admin_frame());
    text_in_box(label, x, y, w, h, admin_ink(), scale);
}

static void admin_cmd_draw(void) {
    double x, w, bx, by, selected, write_y, field_w;
    const char *caption, *title, *shown;
    if (admin_cmd_view_active() == 0) return;
    x = admin_cmd_x();
    w = admin_cmd_w();
    write_y = admin_cmd_write_y();
    field_w = admin_cmd_write_field_w();

    title = admin_cmd_write_title();
    text_in_field(title, x + 4, admin_cmd_top(), admin_cmd_caption_h(), admin_frame(),
                  fit_text_scale(title, w - 8, 0.58));
    roundrect(x, write_y, field_w, admin_cmd_write_h(), 10, admin_off());
    roundrect_outline(x, write_y, field_w, admin_cmd_write_h(), 10, 2, admin_frame());
    shown = admin_cmd_write_text;
    if (keyboard_visible() == 1 && admin_cmd_view_active() == 1) shown = ds_concat(shown, "|");
    if (admin_cmd_write_text[0] == 0 && keyboard_visible() == 0) {
        const char *hint = admin_cmd_write_hint();
        text_in_field(hint, x + 10, write_y, admin_cmd_write_h(), 0xFF888888u,
                      fit_text_scale(hint, field_w - 20, 0.55));
    } else if (shown[0]) {
        text_in_field(shown, x + 10, write_y, admin_cmd_write_h(), admin_frame(),
                      fit_text_scale(shown, field_w - 20, 0.55));
    }
    {
        const char *write = admin_cmd_write_button();
        double button_x = x + field_w + admin_gap();
        admin_cmd_black_btn(write, button_x, write_y, admin_cmd_write_btn_w(), admin_cmd_write_h(), 0,
                            fit_text_scale(write, admin_cmd_write_btn_w() - 10, 0.42));
    }

    caption = admin_cmd_caption();
    text_in_field(caption, x + 4, admin_cmd_event_caption_y(), admin_cmd_caption_h(), admin_frame(),
                  fit_text_scale(caption, w - 8, 0.58));

    selected = admin_cmd_event_number();
    admin_cmd_scroll_clamp();
    /* Leave a small antialiasing margin so the round top and outline are never
     * shaved off by the horizontal viewport. */
    ds_gfx_scissor(x - 3, admin_cmd_number_y() - 3, w + 6, ADMIN_CMD_EVENT_H + 6);
    for (int i = 0; i < ADMIN_CMD_EVENT_COUNT; i++) {
        double event_id = admin_cmd_event_at(i);
        const char *number = ds_num_to_string(event_id);
        admin_cmd_event_rect(i, &bx, &by);
        if (bx + ADMIN_CMD_EVENT_W < x || bx > x + w) continue;
        admin_cmd_black_btn(number, bx, by, ADMIN_CMD_EVENT_W, ADMIN_CMD_EVENT_H, selected == event_id,
                            fit_text_scale(number, ADMIN_CMD_EVENT_W - 10, 0.52));
    }
    ds_gfx_scissor(0, 0, 0, 0);

    if (admin_cmd_scroll_max() > 0) {
        double track_y = admin_cmd_number_y() + ADMIN_CMD_EVENT_H + 4;
        double track_w = w;
        double thumb_w = fmax(28, track_w * track_w / admin_cmd_event_content_w());
        if (thumb_w > track_w) thumb_w = track_w;
        roundrect(x, track_y, track_w, 3, 1.5, 0xFF454545u);
        roundrect(x + (track_w - thumb_w) * admin_cmd_scroll / admin_cmd_scroll_max(),
                  track_y, thumb_w, 3, 1.5, admin_frame());
    }
}
