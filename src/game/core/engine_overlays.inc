/* Startup notices, achievement/Rank banners, and battle FPS counter. */

static void update_warning(void) {
    if (warn_open != 1) {
        return;
    }
    if (warn_closing == 1) {
        warn_close_t = clamp(warn_close_t + dt / warn_fade, 0, 1);
        double p = warn_close_t;
        warn_a = 1 - p * p * (3 - 2 * p);
        if (warn_close_t >= 1) {
            warn_a = 0;
            warn_open = 0;
            warn_closing = 0;
            /* A fresh install cannot fall through to the lobby as a guest.
             * Existing local/online sessions may continue normally. */
            if (net_login_status() != 2 && game_state != ST_LOGIN) {
                require_account_login();
                ui_nav_gen = ui_nav_gen + 1;
                press_pulses_clear();
                ui_buttons_start_enter();
            }
        }
        return;
    }
    warn_a = 1;
    warn_t = warn_t + dt;
    warn_ready = clamp(warn_t / warn_wait, 0, 1);
}

static void update_studio(void) {
    if (studio_open != 1) {
        return;
    }
    studio_t = studio_t + dt;
    if (studio_t < studio_in) {
        studio_a = studio_t / studio_in;
        return;
    }
    if (studio_t <= studio_in + studio_hold) {
        studio_a = 1;
        studio_bg_a = 1;
        return;
    }
    studio_a = 1 - (studio_t - studio_in - studio_hold) / studio_fade;
    studio_bg_a = studio_a;
    if (studio_a <= 0) {
        studio_a = 0;
        studio_bg_a = 0;
        studio_open = 0;
    }
}

static char rank_toast_text_buf[128];

/* Achievement notices have priority. If a fight also raises Rank, the Rank
 * banner waits and then uses the same top slide instead of covering it. */
static void tick_achievement_toast(void) {
    if (ach_toast_t > 0) {
        ach_toast_t = tick_down(ach_toast_t);
        return;
    }
    rank_toast_t = tick_down(rank_toast_t);
}

static const char *achievement_toast_text(void) {
    if (ach_toast_bit == ACH_FIRST_WIN) {
        return tr_achievement_first_win();
    }
    if (ach_toast_bit == ACH_ALL_CHARACTERS) {
        return tr_achievement_grass();
    }
    if (ach_toast_bit == ACH_LAST_HP) {
        return tr_achievement_last_hp();
    }
    if (ach_toast_bit == ACH_EAX229) {
        return tr_achievement_eax229();
    }
    /* Achievement "Подарок буКа" removed from standard gameplay; restricted to Battle Pass only */
    /* if (ach_toast_bit == ACH_BUK_GIFT) { */
    /*     return tr_achievement_buk(); */
    /* } */
    return tr_achievement_legends();
}

static const char *rank_toast_text(void) {
    /* Keep this separator ASCII-only: the active game font used to render the
     * em dash as a question mark ("Астра ? Ранг 1"). */
    snprintf(rank_toast_text_buf, sizeof(rank_toast_text_buf), "%s %s %d",
             class_name_of(rank_toast_class), language == 1 ? "Ранг" : "Rank", (int)rank_toast_value);
    return rank_toast_text_buf;
}

static void draw_top_progress_toast(const char *head, const char *body, double timer, uint32_t color) {
    double elapsed = ACH_TOAST_DURATION - timer;
    double w = fit_w(460);
    double h = 72;
    double x = center_x(w);
    double home_y = 20;
    double off = home_y + h + 8;
    double y = home_y;
    if (elapsed < ACH_TOAST_FADE_IN) {
        double k = elapsed / ACH_TOAST_FADE_IN;
        double ease = 1 - (1 - k) * (1 - k);
        y = home_y - off * (1 - ease);
    } else if (elapsed > ACH_TOAST_FADE_IN + ACH_TOAST_HOLD) {
        double k2 = (elapsed - ACH_TOAST_FADE_IN - ACH_TOAST_HOLD) / ACH_TOAST_EXIT;
        y = home_y - off * clamp(k2, 0, 1) * clamp(k2, 0, 1);
    }
    if (y + h <= 0) {
        return;
    }
    roundrect(x, y, w, h, btn_radius, color);
    double hs = fit_text_scale(head, w - 28, 0.42);
    double bs = fit_text_scale(body, w - 28, 0.62);
    double gap = 6;
    double hh = text_ink_height(head) * hs;
    double ht = text_ink_top(head) * hs;
    double bh = text_ink_height(body) * bs;
    double bt = text_ink_top(body) * bs;
    double top = y + (h - hh - gap - bh) / 2;
    ctext_scaled(head, top - ht, text_color, hs);
    ctext_scaled(body, top + hh + gap - bt, text_color, bs);
}

static void draw_achievement_toast(void) {
    if (ach_toast_bit > 0 && ach_toast_t > 0) {
        draw_top_progress_toast(tr_achievement_toast_title(), achievement_toast_text(), ach_toast_t, ui_purple);
        return;
    }
    if (rank_toast_t > 0) {
        /* Rank uses the same regular progress-banner colour as achievements
         * and levels instead of the old orange special case. */
        draw_top_progress_toast(language == 1 ? "Ранг повышен" : "Rank up", rank_toast_text(), rank_toast_t,
                                ui_purple);
    }
}


/* Battle FPS counter sampled from unclamped frame durations over 0.5 s windows. */
#define FPS_WINDOW 0.5
#define FPS_GAP_MAX 0.5
#define FPS_SCALE 0.45
#define FPS_MARGIN 12

static double fps_acc;
static double fps_frames;
static double fps_shown;

static void tick_fps_meter(void) {
    double frame = ds_frame_seconds();
    if (!(frame > 0) || frame > FPS_GAP_MAX) {
        fps_acc = 0;
        fps_frames = 0;
        return;
    }
    fps_acc = fps_acc + frame;
    fps_frames = fps_frames + 1;
    if (fps_acc >= FPS_WINDOW) {
        fps_shown = floor(fps_frames / fps_acc + 0.5);
        fps_acc = 0;
        fps_frames = 0;
    }
}

static void draw_fps_meter(void) {
    double alpha;
    tick_fps_meter();
    alpha = ui_battle_controls_alpha();
    if (fps_shown <= 0 || alpha <= 0.001) {
        return;
    }
    const char *label = ds_concat(ds_num_to_string(fps_shown), " FPS");
    double tw = text_ink_width(label) * FPS_SCALE;
    double th = text_ink_height(label) * FPS_SCALE;
    double tt = text_ink_top(label) * FPS_SCALE;
    double x = screen_w - FPS_MARGIN - tw;
    double y = screen_h - FPS_MARGIN - th - tt;
    /* Draw 1 px shadow behind FPS readout. */
    text_scaled(label, x + 1, y + 1, ui_alpha_color(0x000000u, alpha * (0xB0 / 255.0)), FPS_SCALE);
    text_scaled(label, x, y, ui_alpha_color(0x00FFFFFFu, alpha), FPS_SCALE);
}
