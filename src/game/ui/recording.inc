#define RECORDING_IDLE 0
#define RECORDING_PICKER 1
#define RECORDING_PREPARING 2
#define RECORDING_COUNTDOWN 3
#define RECORDING_STARTING 4
#define RECORDING_ACTIVE 5
#define RECORDING_STOPPING 6

#define RECORD_CTRL_NONE 0
#define RECORD_CTRL_STANDARD 1
#define RECORD_CTRL_TIKTOK 2
#define RECORD_CTRL_YOUTUBE 3
#define RECORD_CTRL_CANCEL 4

/* Native Android controls are shown in a secure player-only layer while the
 * app-owned video stays clean. This flag avoids JNI work once that
 * layer has already been removed. */
static double recording_native_controls_visible;

static void recording_hide_native_controls(void) {
    if (recording_native_controls_visible == 0) return;
    ds_recording_controls(NULL, 0, NULL);
    recording_native_controls_visible = 0;
}

static const char *tr_record_video(void) {
    return language == 1 ? "Запись видео" : "Record video";
}

static const char *tr_stop_recording(void) {
    return language == 1 ? "Остановить запись" : "Stop recording";
}

static const char *recording_settings_label(void) {
    return recording_phase == RECORDING_ACTIVE || recording_phase == RECORDING_STOPPING
               ? tr_stop_recording()
               : tr_record_video();
}

static double recording_clean_view(void) {
    /* The countdown and start request leave the normal game frame untouched.
     * Only frames actually entering the encoder omit joystick/action artwork. */
    return recording_phase == RECORDING_ACTIVE || recording_phase == RECORDING_STOPPING;
}

static double recording_panel_w(void) { return clamp(screen_w - 48, 360, 620); }
static double recording_panel_h(void) { return clamp(screen_h - 54, 330, 390); }
static double recording_panel_x(void) { return (screen_w - recording_panel_w()) / 2; }
static double recording_panel_y(void) { return (screen_h - recording_panel_h()) / 2; }
static double recording_option_h(void) { return 54; }
static double recording_option_gap(void) { return 10; }
static double recording_option_y(double i) {
    return recording_panel_y() + 72 + i * (recording_option_h() + recording_option_gap());
}

static const char *recording_option_label(double preset) {
    if (preset == 1) return "TikTok  1080 x 1920";
    if (preset == 2) return "YouTube  1920 x 1080";
    return language == 1 ? "Обычное  1280 x 720" : "Standard  1280 x 720";
}

static void recording_notice(double kind) {
    recording_notice_kind = kind;
    recording_notice_t = 3.5;
}

static void recording_open_picker(void) {
    if (recording_phase == RECORDING_ACTIVE || recording_phase == RECORDING_STOPPING) {
        recording_phase = RECORDING_STOPPING;
        ds_recording_stop();
        return;
    }
    if (recording_phase != RECORDING_IDLE) return;
    if (ds_recording_supported() == 0) {
        recording_notice(3);
        return;
    }
    recording_phase = RECORDING_PICKER;
    ui_act_reset();
}

static void recording_choose(double preset) {
    recording_preset = clamp(floor(preset), 0, 2);
    recording_phase = RECORDING_PREPARING;
    recording_countdown = 0;
    if (ds_recording_prepare((int)recording_preset) == 0) {
        recording_phase = RECORDING_IDLE;
        recording_notice(1);
        return;
    }
    /* Record gameplay rather than the Settings page. Recorder preparation and the
     * countdown complete over the lobby, ready for the player to press Play. */
    if (game_state == ST_SETTINGS) start_transition(ST_LOBBY);
}

static void update_recording(void) {
    int native_state = ds_recording_state();
    if (recording_notice_t > 0) recording_notice_t = tick_down(recording_notice_t);
    if (recording_phase == RECORDING_PREPARING) {
        if (native_state == 1) {
            recording_phase = RECORDING_COUNTDOWN;
            recording_countdown = 3.0;
        } else if (native_state < 0) {
            recording_phase = RECORDING_IDLE;
            recording_notice(1);
        }
        return;
    }
    if (recording_phase == RECORDING_COUNTDOWN) {
        recording_countdown = recording_countdown - dt;
        if (recording_countdown <= 0) {
            recording_countdown = 0;
            recording_phase = RECORDING_STARTING;
            if (ds_recording_begin() == 0) {
                recording_phase = RECORDING_IDLE;
                recording_notice(1);
            }
        }
        return;
    }
    if (recording_phase == RECORDING_STARTING) {
        if (native_state == 2) {
            recording_phase = RECORDING_ACTIVE;
        } else if (native_state < 0) {
            recording_phase = RECORDING_IDLE;
            recording_notice(1);
        }
        return;
    }
    if (recording_phase == RECORDING_ACTIVE && native_state <= 0) {
        recording_phase = RECORDING_IDLE;
        recording_hide_native_controls();
        recording_notice(native_state < 0 ? 1 : 2);
        return;
    }
    if (recording_phase == RECORDING_STOPPING && native_state <= 0) {
        recording_phase = RECORDING_IDLE;
        recording_hide_native_controls();
        recording_notice(native_state < 0 ? 1 : 2);
    }
}

static void draw_recording_picker(void) {
    double w = recording_panel_w();
    double h = recording_panel_h();
    double x = recording_panel_x();
    double y = recording_panel_y();
    double bx = x + 22;
    double bw = w - 44;
    rect(0, 0, screen_w, screen_h, 0xC0000000u);
    roundrect(x - 3, y - 3, w + 6, h + 6, 24, RGB(177,128,255));
    roundrect(x, y, w, h, 21, RGB(35,25,61));
    text_in_box(language == 1 ? "Формат записи" : "Recording format",
                x + 12, y + 15, w - 24, 42, text_color, 0.72);
    button_scaled(recording_option_label(0), bx, recording_option_y(0), bw, recording_option_h(),
                  fit_text_scale(recording_option_label(0), bw - 20, 0.64));
    button_scaled(recording_option_label(1), bx, recording_option_y(1), bw, recording_option_h(),
                  fit_text_scale(recording_option_label(1), bw - 20, 0.64));
    button_scaled(recording_option_label(2), bx, recording_option_y(2), bw, recording_option_h(),
                  fit_text_scale(recording_option_label(2), bw - 20, 0.64));
    button_scaled(language == 1 ? "Отмена" : "Cancel", bx, recording_option_y(3), bw,
                  recording_option_h(), 0.64);
}

static void draw_recording_overlay(void) {
    if (recording_phase == RECORDING_PICKER) {
        draw_recording_picker();
    } else if (recording_phase == RECORDING_COUNTDOWN) {
        const char *number = ds_num_to_string(floor(recording_countdown + 0.999));
        rect(0, 0, screen_w, screen_h, 0x88000000u);
        ctext_scaled(language == 1 ? "Запись начнётся через" : "Recording starts in",
                     screen_h / 2 - 78, text_color, 0.65);
        ctext_scaled(number, screen_h / 2 - 18, RGB(255,82,96), 1.8);
    } else if (recording_phase == RECORDING_STARTING) {
        rect(0, 0, screen_w, screen_h, 0x66000000u);
        ctext_scaled(language == 1 ? "Запись..." : "Starting recording...",
                     screen_h / 2 - 16, text_color, 0.72);
    }
    if (recording_notice_t > 0 && recording_phase == RECORDING_IDLE) {
        const char *msg;
        if (recording_notice_kind == 2)
            msg = language == 1 ? "Видео сохранено в Movies/CubicBattle4" : "Video saved to Movies/CubicBattle4";
        else if (recording_notice_kind == 3)
            msg = language == 1 ? "Запись доступна на Android" : "Recording is available on Android";
        else
            msg = language == 1 ? "Запись отменена или недоступна" : "Recording cancelled or unavailable";
        ctext_scaled(msg, 18, text_color, fit_text_scale(msg, screen_w - 28, 0.55));
    }
}

static double recording_control_at(double x, double y) {
    double bx = recording_panel_x() + 22;
    double bw = recording_panel_w() - 44;
    for (double i = 0; i < 4; i = i + 1) {
        if (hit_button(x, y, bx, recording_option_y(i), bw, recording_option_h()) == 1)
            return RECORD_CTRL_STANDARD + i;
    }
    return RECORD_CTRL_NONE;
}

static double recording_touch(double x, double y, double action, double id) {
    if (recording_phase == RECORDING_PREPARING || recording_phase == RECORDING_COUNTDOWN ||
        recording_phase == RECORDING_STARTING) {
        if (action == 1 || action == 3) (void)ui_act_take(id);
        return 1;
    }
    if (recording_phase != RECORDING_PICKER) return 0;
    if (action == 3) {
        (void)ui_act_take(id);
        return 1;
    }
    if (action == 0) {
        double kind = recording_control_at(x, y);
        if (kind != RECORD_CTRL_NONE) ui_act_claim(1300 + kind, id);
        return 1;
    }
    if (action == 1) {
        double kind = recording_control_at(x, y);
        if (ui_act_release(id, 1300 + kind) != 1300 + kind) return 1;
        play_button_click();
        if (kind == RECORD_CTRL_CANCEL) {
            recording_phase = RECORDING_IDLE;
        } else if (kind >= RECORD_CTRL_STANDARD && kind <= RECORD_CTRL_YOUTUBE) {
            recording_choose(kind - RECORD_CTRL_STANDARD);
        }
        return 1;
    }
    return 1;
}

static double recording_back(void) {
    if (recording_phase == RECORDING_PICKER) {
        recording_phase = RECORDING_IDLE;
        return 1;
    }
    if (recording_phase == RECORDING_PREPARING || recording_phase == RECORDING_COUNTDOWN ||
        recording_phase == RECORDING_STARTING) {
        return 1;
    }
    if (recording_phase == RECORDING_ACTIVE) {
        recording_phase = RECORDING_STOPPING;
        ds_recording_stop();
        return 1;
    }
    if (recording_phase == RECORDING_STOPPING) return 1;
    return 0;
}
