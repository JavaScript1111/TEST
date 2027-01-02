#ifdef CB_ASYNC_LOGIN
/* the http authentication sequence can take several network timeouts. it must
 * never run on the thread responsible for drawing and android input. only one
 * request may exist: net_auth also changes the active session and progress. */
#ifdef _WIN32
static SRWLOCK login_job_lock = SRWLOCK_INIT;
#define login_lock() AcquireSRWLockExclusive(&login_job_lock)
#define login_unlock() ReleaseSRWLockExclusive(&login_job_lock)
#else
static pthread_mutex_t login_job_lock = PTHREAD_MUTEX_INITIALIZER;
#define login_lock() pthread_mutex_lock(&login_job_lock)
#define login_unlock() pthread_mutex_unlock(&login_job_lock)
#endif
static int login_job_state; /* 0 idle, 1 running, 2 finished (not yet consumed) */
static double login_job_result;
static char login_job_nick[256];
static char login_job_pass[256];
static double login_loading_time;

static int login_auth_busy(void) {
    int busy;
    login_lock();
    busy = login_job_state != 0;
    login_unlock();
    return busy;
}

static void *login_auth_thread(void *unused) {
    double result;
    (void)unused;
    result = net_auth(FIREBASE, login_job_nick, login_job_pass);
    login_lock();
    memset(login_job_pass, 0, sizeof(login_job_pass));
    memset(login_job_nick, 0, sizeof(login_job_nick));
    login_job_result = result;
    login_job_state = 2;
    login_unlock();
    return NULL;
}

#ifdef _WIN32
static DWORD WINAPI login_auth_win_thread(LPVOID unused) {
    login_auth_thread(unused);
    return 0;
}
#endif

static int login_auth_start(const char *nick, const char *pass) {
#ifdef _WIN32
    HANDLE thread;
#else
    pthread_t thread;
#endif
    int error;
    if (strlen(nick) >= sizeof(login_job_nick) || strlen(pass) >= sizeof(login_job_pass))
        return 0;
    login_lock();
    if (login_job_state != 0) {
        login_unlock();
        return 0;
    }
    snprintf(login_job_nick, sizeof(login_job_nick), "%s", nick);
    snprintf(login_job_pass, sizeof(login_job_pass), "%s", pass);
    login_job_state = 1;
    login_loading_time = 0;
#ifdef _WIN32
    thread = CreateThread(NULL, 0, login_auth_win_thread, NULL, 0, NULL);
    error = thread == NULL;
#else
    error = pthread_create(&thread, NULL, login_auth_thread, NULL);
#endif
    if (error != 0) {
        memset(login_job_nick, 0, sizeof(login_job_nick));
        memset(login_job_pass, 0, sizeof(login_job_pass));
        login_job_state = 0;
    }
    login_unlock();
    if (error != 0) return 0;
#ifdef _WIN32
    CloseHandle(thread);
#else
    pthread_detach(thread);
#endif
    return 1;
}

static int login_auth_take_result(double *result) {
    int ready;
    login_lock();
    ready = login_job_state == 2;
    if (ready) {
        *result = login_job_result;
        login_job_state = 0;
    }
    login_unlock();
    return ready;
}

static void draw_login_loading(void) {
    const char *title = language == 1 ? "ВХОД В АККАУНТ" : "SIGNING IN";
    const char *message = login_loading_time > 12
        ? (language == 1 ? "Сервер отвечает долго. Подождите" : "The server is taking longer. Please wait")
        : (language == 1 ? "Загрузка аккаунта" : "Loading account");
    const char *dots[] = {".", "..", "..."};
    /* avoid reading account/network state while the worker owns auth. */
    rect(0, 0, screen_w, screen_h, 0x101c38);
    ctext_scaled(title, screen_h * 0.33, 0xf5f8ff, 0.8);
    ctext_scaled(message, screen_h * 0.50, text_color, fit_text_scale(message, fit_w(screen_w) - 24, 0.55));
    ctext_scaled(dots[((int)(login_loading_time * 2)) % 3], screen_h * 0.65, text_color, 0.8);
}
#endif

static const char *tr_login_pin2(void) { return language == 1 ? "Доп. пароль" : "Extra password"; }
static const char *tr_login_pin2_ph(void) { return language == 1 ? "Введите доп. пароль" : "Enter extra password"; }
static const char *tr_login_pin2_error(void) { return language == 1 ? "Неверный доп. пароль" : "Wrong extra password"; }
static const char *tr_local_account(void) { return language == 1 ? "Локальный аккаунт" : "Local Account"; }
static const char *tr_online_account(void) { return language == 1 ? "Онлайн аккаунт" : "Online Account"; }
static const char *tr_local_create(void) { return language == 1 ? "Создать локальный аккаунт" : "Create Local Account"; }

static const char *login_error_text(void) {
    if (login_status == 10) {
        return tr_login_pin2_error();
    }
    if (login_status == 4) {
        return tr_no_connection();
    }
    if (login_status == 5) {
        return tr_bad_nick();
    }
    if (login_status == 6) {
        return tr_wrong_pass();
    }
    if (login_status == 7) {
        return tr_bad_pass();
    }
    if (login_status == 8) {
        return tr_consent_needed();
    }
    if (login_status == 9) {
        return tr_bad_nick_rules();
    }
    return "";
}

static void draw_login_field(const char *label, const char *value, const char *placeholder, double y, double focused) {
    double x = login_draw_x(login_x());
    text(label, x + login_lab_ox, y - login_lab, text_color);
    roundrect(x, y, login_w, login_fh, field_radius, card_bg);
    double caret = 0;
    if (focused == 1 && keyboard_visible() == 1) {
        caret = 1;
    }
    const char *shown = value;
    if (str_len(value) == 0 && caret == 0) {
        shown = placeholder;
    }
    if (caret == 1) {
        shown = ds_concat(value, "|");
    }
    text_in_field(shown, x + field_text_pad, y, login_fh, text_color, 0.6);
}

static const char *login_masked(const char *value) {
    static char masked[128];
    const unsigned char *s = (const unsigned char *)(value ? value : "");
    int n = 0;
    while (*s && n < (int)sizeof(masked) - 1) {
        if ((*s & 0xC0) != 0x80)
            masked[n++] = '*';
        s++;
    }
    masked[n] = 0;
    return masked;
}

static void draw_login(void) {
    screen_fill();
    draw_login_field(tr_nick(), login_nick, tr_nick_ph(), login_nick_y(), login_field == 1);
    if (login_local_mode == 0) {
        /* the main password is masked exactly like the extra password. */
        draw_login_field(tr_pass(), login_masked(login_pass), tr_pass_ph(), login_pass_y(), login_field == 2);
        /* keep the extra-password field visible but blank until the user types;
         * a newly installed app learns whether the account uses it after sign-in. */
        draw_login_field(tr_login_pin2(), login_masked(login_pin2), tr_login_pin2_ph(), login_pin2_y(), login_field == 3);
    }
    login_button_scaled(login_local_mode == 1 ? tr_local_create() : tr_login_btn(), login_btn_x(), login_btn_y(),
                        login_btn_w, btn_h, 0.65);
    login_button_scaled(login_local_mode == 1 ? tr_online_account() : tr_local_account(), login_mode_x(), login_mode_y(),
                        login_mode_w(), btn_h * 0.76, 0.57);
    const char *err = login_error_text();
    if (str_len(err) > 0) {
        login_ctext_scaled(err, login_msg_y(), text_color, 1);
    } else {
        /* 152-fz: the nick must stay a pseudonym, so no personal data is collected. */
        const char *hint1 = login_local_mode == 1
                                ? (language == 1 ? "Сохраняется только на этом устройстве." : "Saved only on this device.")
                                : (language == 1 ? "Ник - это псевдоним." : "A nick is a pseudonym.");
        const char *hint2 = login_local_mode == 1
                                ? (language == 1 ? "Пароль и серверный аккаунт не нужны." : "No password or server account is needed.")
                                : (language == 1 ? "Не пишите настоящее имя, фамилию, телефон или почту."
                                                 : "Never use your real name, phone or email.");
        login_ctext_scaled(hint1, login_msg_y() - 6, text_color, fit_text_scale(hint1, fit_w(screen_w) - 24, 0.46));
        login_ctext_scaled(hint2, login_msg_y() + 16, text_color, fit_text_scale(hint2, fit_w(screen_w) - 24, 0.46));
    }
    if (login_local_mode == 0)
        draw_login_consent();
    login_button_scaled(tr_back(), (screen_w - btn_w) / 2, back_y, btn_w, btn_h, 1);
}

static void login_sync_field(void) {
    if (keyboard_visible() == 0) {
        return;
    }
    if (login_field == 1) {
        keyboard_get_text_to(login_nick_buf, sizeof(login_nick_buf));
        login_nick = login_nick_buf;
    } else if (login_field == 2) {
        keyboard_get_text_to(login_pass_buf, sizeof(login_pass_buf));
        login_pass = login_pass_buf;
    } else if (login_field == 3) {
        keyboard_get_text_to(login_pin2_buf, sizeof(login_pin2_buf));
        login_pin2 = login_pin2_buf;
    }
}

static void login_focus(double field, const char *value) {
    login_sync_field();
    login_field = field;
    keyboard_clear();
    if (str_len(value) > 0) {
        keyboard_type(value);
    }
    keyboard_show();
}

static void login_focus_nick(void) {
    login_focus(1, login_nick);
}

static void login_focus_pass(void) {
    login_focus(2, login_pass);
}

static void login_focus_pin2(void) {
    login_focus(3, login_pin2);
}

static void login_open(void) {
    login_field = 1;
    login_status = 0;
    login_local_mode = 0;
    /* a remembered account restored at startup pre-fills its fields, so
     * re-entering the game asks only for the extra password when one is
     * set instead of throwing the whole form at the player every launch. */
    if (net_login_status() == 2 && net_local_profile_active() == 0 && net_login_nick()[0]) {
        snprintf(login_nick_buf, sizeof(login_nick_buf), "%s", net_login_nick());
        snprintf(login_pass_buf, sizeof(login_pass_buf), "%s", net_login_pass());
        login_nick = login_nick_buf;
        login_pass = login_pass_buf;
    } else {
        login_nick = "";
        login_pass = "";
    }
    login_pin2 = "";
    login_pin2_buf[0] = '\0';
    /* the consent checkbox follows the stored consent. */
    login_consent = consent_ok();
    keyboard_clear();
    keyboard_hide();
}

static void login_finish(double res) {
    if (res != 2) {
        login_status = res;
        return;
    }
    /* a fresh install has no local pin cache. the authenticated account syncs
     * its private pin hash during net_auth, so verify it before entering. */
    if (net_load_pin2() > 0 && pin2_hash(login_pin2) != net_load_pin2()) {
        /* wrong extra password: drop only the just-opened session, then
         * restore the remembered one from auth.dat. never log out here -
         * that would wipe the progress file and lose characters that have
         * not reached the cloud yet, and one mistyped extra password must
         * not throw the player out to retyping nick and password. */
        net_auth_abort_session();
        net_autologin(FIREBASE);
        login_pin2_buf[0] = '\0';
        login_pin2 = "";
        login_status = 10;
        keyboard_hide();
        return;
    }
    login_status = 0;
    keyboard_hide();
    keyboard_clear();
    consent_give();
    progress_from_storage();
    settings_from_storage();
    start_transition(login_after);
}

static void login_do(void) {
    login_sync_field();
    /* fields left empty fall back to the remembered account restored at
     * startup, so re-entry never demands retyping nick and password. */
    if (login_local_mode == 0 && net_login_status() == 2 && net_local_profile_active() == 0 &&
        net_login_nick()[0]) {
        if (str_len(login_nick) == 0) {
            snprintf(login_nick_buf, sizeof(login_nick_buf), "%s", net_login_nick());
            login_nick = login_nick_buf;
        }
        if (str_len(login_pass) == 0) {
            snprintf(login_pass_buf, sizeof(login_pass_buf), "%s", net_login_pass());
            login_pass = login_pass_buf;
        }
    }
    if (str_len(login_nick) == 0) {
        login_status = 5;
        keyboard_hide();
        return;
    }
    if (login_local_mode == 1) {
        if (net_local_profile_create(login_nick) != 1) {
            login_status = 5;
            keyboard_hide();
            return;
        }
        login_status = 0;
        keyboard_hide();
        keyboard_clear();
        progress_from_storage();
        settings_from_storage();
        start_transition(login_after);
        return;
    }
    if (str_len(login_pass) == 0) {
        login_status = 7;
        keyboard_hide();
        return;
    }
    if (nick_blocked(login_nick) == 1) {
        login_status = 9;
        keyboard_hide();
        return;
    }
    if (login_consent != 1) {
        login_status = 8;
        keyboard_hide();
        return;
    }
    /* remembered account + correct extra password: the cached sign-in was
     * already restored at startup, so unlock locally instead of forcing a
     * fresh cloud sign-in on every launch. */
    if (net_load_pin2() > 0 && net_local_profile_active() == 0 && net_login_status() == 2 &&
        net_login_nick()[0] && strcmp(login_nick, net_login_nick()) == 0 &&
        pin2_hash(login_pin2) == net_load_pin2()) {
        login_finish(2);
        return;
    }
#ifdef CB_ASYNC_LOGIN
    keyboard_hide();
    if (!login_auth_start(login_nick, login_pass))
        login_status = NET_ERROR;
#else
    login_finish(net_auth(FIREBASE, login_nick, login_pass));
#endif
}

static void update_login(void) {
    if (t_dir != 0) {
        return;
    }
    if (keyboard_visible() == 1) {
        login_sync_field();
    }
    if (keyboard_enter_pressed() == 1) {
        if (login_field == 1 && login_local_mode == 0) {
            login_focus_pass();
        } else if (login_field == 2 && login_local_mode == 0) {
            login_focus_pin2();
        } else {
            login_do();
        }
    }
}

static double studio_rgb(double rgb) {
    return (1 + floor(studio_a * 254)) * 0x1000000 + rgb;
}

static double studio_bg_rgb(double rgb) {
    return (1 + floor(studio_bg_a * 254)) * 0x1000000 + rgb;
}

static void draw_studio(void) {
    rect(0, 0, screen_w, screen_h, studio_bg_rgb(0));
    uint32_t body = studio_rgb(text_color);
    double y = screen_h / 2 - 30;
    ctext_scaled(STUDIO_NAME, y, body, 1.1);
    double lw = fit_w(320);
    rect(center_x(lw), y + 34, lw, 2, body);
}

static void open_online(void) {
    /* a device-only identity has no server credentials or room presence. */
    if (net_login_status() != 2 || net_local_profile_active() == 1) {
        login_after = ST_ROOMS;
        start_transition(ST_LOGIN);
        return;
    }
        /* online play and chat process data: no entry without consent. */
    if (consent_ok() == 0) {
        docs_transition(LEGAL_PAGE_CONSENT, 1);
        return;
    }
    if (net_is_banned(net_login_nick()) == 1) {
        banned_msg = tr_banned();
        start_transition(ST_LOBBY);
        return;
    }
    /* online is a room list now, not one shared room for everyone. */
    start_transition(ST_ROOMS);
}


static void open_leaderboard(void) {
    lb_wait = 0;
    leaderboard_profile = -1;
    net_leaderboard_fetch(FIREBASE);
    start_transition(ST_LEADERBOARD);
}

/* a lobby control is claimed on touch-down and activated on touch-up: while
 * the finger rests on it, the control keeps its dark pressed face and only
 * the release opens the screen. */
#define LOBBY_CTRL_NONE 0
#define LOBBY_CTRL_PLAY 1
#define LOBBY_CTRL_SHOP 2
#define LOBBY_CTRL_SETTINGS 3
#define LOBBY_CTRL_ACCOUNT 4
#define LOBBY_CTRL_ACHIEVEMENTS 5
#define LOBBY_CTRL_WHEEL 6
#define LOBBY_CTRL_BPASS 7
#define LOBBY_CTRL_PACKS 8

/* which lobby control lies under this point, if any. */
static double lobby_control_at(double x, double y) {
    double i = 0;
    while (i <= 4) {
        if (hit_menu_row(x, y, i) == 1) {
            return i + LOBBY_CTRL_PLAY;
        }
        i = i + 1;
    }
    if (hit_button(x, y, lobby_wheel_button_x(), lobby_wheel_button_y(), btn_w, btn_h) == 1) {
        return LOBBY_CTRL_WHEEL;
    }
    if (bpass_allowed() == 1 && hit_bpass_corner(x, y) == 1) {
        return LOBBY_CTRL_BPASS;
    }
    if (hit_packs_lobby_button(x, y) == 1) {
        return LOBBY_CTRL_PACKS;
    }
    return LOBBY_CTRL_NONE;
}

/* open the screen or the panel that the released control owns. */
static void lobby_activate(double kind) {
    if (kind == LOBBY_CTRL_PLAY) {
        start_transition(ST_MODES);
        return;
    }
    if (kind == LOBBY_CTRL_SHOP) {
        start_transition(ST_CLASSES);
        return;
    }
    if (kind == LOBBY_CTRL_SETTINGS) {
        start_transition(ST_SETTINGS);
        return;
    }
    if (kind == LOBBY_CTRL_ACCOUNT) {
        /* open account panel when signed in, or login screen otherwise. */
        if (net_login_status() == 2) {
            acct_pending = 1;
            start_transition(ST_LOBBY);
            return;
        }
        login_after = ST_LOBBY;
        start_transition(ST_LOGIN);
        return;
    }
    if (kind == LOBBY_CTRL_ACHIEVEMENTS) {
        start_transition(ST_ACHIEVEMENTS);
        return;
    }
    if (kind == LOBBY_CTRL_WHEEL) {
        start_transition(ST_WHEEL);
        return;
    }
    if (kind == LOBBY_CTRL_BPASS) {
        start_transition(ST_BPASS);
        return;
    }
    if (kind == LOBBY_CTRL_PACKS) {
        packs_open_screen();
        return;
    }
}

static void touch_lobby(double x, double y, double action, double id) {
    if (action == 3) {
        /* a cancelled touch never activates a lobby control. */
        (void)ui_act_take(id);
        return;
    }
    if (action == 1) {
        /* the control acts when the finger lifts on it. */
        double kind = ui_act_release(id, lobby_control_at(x, y));
        if (kind == LOBBY_CTRL_NONE) {
            return;
        }
        play_button_click();
        lobby_activate(kind);
        return;
    }
    if (action != 0) {
        return;
    }
    /* advance/close helpy's dialogue first so it shields the menu underneath. */
    if (new_theme == 1 && cube_npc_dialogue_active == 1) {
        play_button_click();
        cube_npc_tap(1);
        (void)ui_act_take(id);
        return;
    }
    /* the control is only claimed here: it waits for the release. */
    {
        double kind = lobby_control_at(x, y);
        if (kind != LOBBY_CTRL_NONE) {
            ui_act_claim(kind, id);
            return;
        }
    }
    /* menu controls take priority over helpy where their hit areas overlap. */
    if (new_theme == 1 && hit_npc_helpy(x, y) == 1) {
        play_button_click();
        cube_npc_tap(1);
        return;
    }
}

/* the play/modes screen owns six rows and the promo corner. every control
 * waits for the release before it runs its command. */
#define MODES_CTRL_NONE 0
#define MODES_CTRL_PROMO 1
#define MODES_CTRL_ROW0 2

static double modes_control_at(double x, double y) {
    if (hit_promo_corner(x, y) == 1) {
        return MODES_CTRL_PROMO;
    }
    double i = 0;
    while (i < modes_rows) {
        if (hit_modes_row(x, y, i) == 1) return MODES_CTRL_ROW0 + i;
        i = i + 1;
    }
    return MODES_CTRL_NONE;
}

static void modes_activate(double kind) {
    if (kind == MODES_CTRL_PROMO) {
        start_transition(ST_PROMO);
        return;
    }
    double row = kind - MODES_CTRL_ROW0;
    if (row == 4) {
        /* one press = next theme. start from the effective one. */
        theme_mode = active_theme_mode() + 1;
        if (theme_mode > 1) {
            theme_mode = 0;
        }
        theme_chosen = 1;
        apply_theme();
        apply_winter_theme();
        save_settings();
        return;
    }
    if (row == 5) {
        start_transition(ST_BOSS_LEVELS);
        return;
    }
    if (row == 0) {
        start_transition(ST_LOBBY);
        return;
    }
    if (row == 1) {
        start_transition(ST_SOLO);
        return;
    }
    if (row == 2) {
        open_online();
        return;
    }
    if (row == 3) {
        open_leaderboard();
        return;
    }
}

static void touch_modes(double x, double y, double action, double id) {
    if (action == 3) {
        (void)ui_act_take(id);
        return;
    }
    if (action == 1) {
        double kind = ui_act_release(id, modes_control_at(x, y));
        if (kind == MODES_CTRL_NONE) {
            return;
        }
        play_button_click();
        modes_activate(kind);
        return;
    }
    if (action != 0) {
        return;
    }
    double kind = modes_control_at(x, y);
    if (kind != MODES_CTRL_NONE) {
        ui_act_claim(kind, id);
    }
}

/* the settings rows are ordinary buttons: they cycle their value when the
 * finger lifts on them. */
#define SETTINGS_CTRL_NONE 0
#define SETTINGS_CTRL_ROW0 1
#define SETTINGS_CTRL_VOLUME_DOWN 20
#define SETTINGS_CTRL_VOLUME_UP 21

static double settings_control_at(double x, double y) {
    double i = 0;
    while (i < SETTINGS_ROWS) {
        if (i == 4) {
            double y0 = settings_row_y(i);
            if (hit_button(x, y, menu_x(), y0, settings_volume_side_w(), settings_btn_h()) == 1)
                return SETTINGS_CTRL_VOLUME_DOWN;
            if (hit_button(x, y, settings_volume_plus_x(), y0, settings_volume_side_w(), settings_btn_h()) == 1)
                return SETTINGS_CTRL_VOLUME_UP;
        } else if (i == 5) {
            if (hit_settings_row(x, y, i) == 1)
                return SETTINGS_CTRL_ROW0 + i;
        } else if (hit_settings_row(x, y, i) == 1) {
            return SETTINGS_CTRL_ROW0 + i;
        }
        i = i + 1;
    }
    return SETTINGS_CTRL_NONE;
}

static void settings_activate(double kind) {
    if (kind == SETTINGS_CTRL_VOLUME_DOWN) {
        music_volume = clamp(music_volume - 10, 0, 100);
        net_save_music_volume(music_volume);
        return;
    }
    if (kind == SETTINGS_CTRL_VOLUME_UP) {
        music_volume = clamp(music_volume + 10, 0, 100);
        net_save_music_volume(music_volume);
        return;
    }
    double row = kind - SETTINGS_CTRL_ROW0;
    if (row == 0) {
        start_transition(ST_LOBBY);
        return;
    }
    if (row == 1) {
        /* english is the fresh-install default; the only language button
         * simply moves to the next available language. */
        language = language == 0 ? 1 : 0;
        save_settings();
        return;
    }
    if (row == 2) {
        show_hitboxes = 1 - show_hitboxes;
        save_settings();
        return;
    }
    if (row == 3) {
        docs_transition(0, 0);
        return;
    }
    if (row == 5) {
        recording_open_picker();
        return;
    }
    if (row == 6) {
        ultra_graphics = 1 - ultra_graphics;
        net_save_ultra_graphics(ultra_graphics);
        return;
    }
}

static void touch_settings(double x, double y, double action, double id) {
    if (action == 3) {
        (void)ui_act_take(id);
        return;
    }
    if (action == 1) {
        double kind = ui_act_release(id, settings_control_at(x, y));
        if (kind == SETTINGS_CTRL_NONE) {
            return;
        }
        play_button_click();
        settings_activate(kind);
        return;
    }
    if (action != 0) {
        return;
    }
    double kind = settings_control_at(x, y);
    if (kind == SETTINGS_CTRL_VOLUME_DOWN || kind == SETTINGS_CTRL_VOLUME_UP) {
        /* volume responds on touch-down, so it changes immediately instead of
         * requiring a long hold followed by release. */
        play_button_click();
        settings_activate(kind);
        return;
    }
    if (kind != SETTINGS_CTRL_NONE) {
        ui_act_claim(kind, id);
    }
}

/* the levels rows and the back control both wait for the release. */
#define LEVELS_CTRL_NONE 0
#define LEVELS_CTRL_BACK 1
#define LEVELS_CTRL_ROW0 2

static double levels_control_at(double x, double y) {
    if (back_hit(x, y) == 1) {
        return LEVELS_CTRL_BACK;
    }
    double n = 1;
    while (n <= max_level) {
        if (hit_level_row(x, y, n) == 1) {
            return LEVELS_CTRL_ROW0 + n;
        }
        n = n + 1;
    }
    return LEVELS_CTRL_NONE;
}

static void levels_activate(double kind) {
    if (kind == LEVELS_CTRL_BACK) {
        start_transition(ST_CLASSES);
        return;
    }
    level_action(player_class, kind - LEVELS_CTRL_ROW0);
}

static void touch_levels(double x, double y, double action, double id) {
    if (action == 3) {
        (void)ui_act_take(id);
        return;
    }
    if (action == 1) {
        double kind = ui_act_release(id, levels_control_at(x, y));
        if (kind == LEVELS_CTRL_NONE) {
            return;
        }
        play_button_click();
        levels_activate(kind);
        return;
    }
    if (action != 0) {
        return;
    }
    double kind = levels_control_at(x, y);
    if (kind != LEVELS_CTRL_NONE) {
        ui_act_claim(kind, id);
    }
}

/* the skin cards and the back control both wait for the release. */
#define SKINS_CTRL_NONE 0
#define SKINS_CTRL_BACK 1
#define SKINS_CTRL_CARD0 2

static double skins_control_at(double x, double y) {
    if (back_hit(x, y) == 1) {
        return SKINS_CTRL_BACK;
    }
    double skin = 0;
    while (skin < skin_count_for(player_class)) {
        if (hit_skin_card(x, y, skin) == 1) {
            return SKINS_CTRL_CARD0 + skin;
        }
        skin = skin + 1;
    }
    return SKINS_CTRL_NONE;
}

static void skins_activate(double kind) {
    if (kind == SKINS_CTRL_BACK) {
        start_transition(ST_CLASSES);
        return;
    }
    pick_skin(kind - SKINS_CTRL_CARD0);
}

static void touch_skins(double x, double y, double action, double id) {
    if (action == 3) {
        (void)ui_act_take(id);
        return;
    }
    if (action == 1) {
        double kind = ui_act_release(id, skins_control_at(x, y));
        if (kind == SKINS_CTRL_NONE) {
            return;
        }
        play_button_click();
        skins_activate(kind);
        return;
    }
    if (action != 0) {
        return;
    }
    double kind = skins_control_at(x, y);
    if (kind != SKINS_CTRL_NONE) {
        ui_act_claim(kind, id);
    }
}

static double leaderboard_row_at(double x, double y) {
    double count = net_leaderboard_count();
    if (x < lb_x() || x > lb_x() + lb_w()) return -1;
    for (double i = 0; i < count; i = i + 1) {
        if (y >= lb_row_y(i) && y <= lb_row_y(i) + lb_row_h) return i;
    }
    return -1;
}

static void touch_leaderboard(double x, double y, double action, double id) {
    if (action == 3) {
        (void)ui_act_take(id);
        return;
    }
    if (leaderboard_profile >= 0) {
        if (action == 0) ui_act_claim(900, id);
        if (action == 1 && ui_act_release(id, 900) == 900) {
            double w = clamp(screen_w - 42, 300, 430);
            double h = clamp(screen_h - 42, 350, 410);
            double px = (screen_w - w) / 2;
            double py = (screen_h - h) / 2;
            double cs = 36;
            double close = x >= px + w - cs - 12 && x <= px + w - 12 && y >= py + 17 && y <= py + 17 + cs;
            double outside = x < px || x > px + w || y < py || y > py + h;
            if (close == 1 || outside == 1) {
                play_button_click();
                leaderboard_profile = -1;
            }
        }
        return;
    }
    if (action == 1) {
        double row = leaderboard_row_at(x, y);
        if (row >= 0 && ui_act_release(id, 100 + row) == 100 + row) {
            play_button_click();
            leaderboard_profile = row;
            return;
        }
        if (back_hit(x, y) != 1 || ui_act_release(id, 1) != 1) return;
        play_button_click();
        start_transition(ST_MODES);
        return;
    }
    if (action != 0) return;
    double row = leaderboard_row_at(x, y);
    if (row >= 0) ui_act_claim(100 + row, id);
    else if (back_hit(x, y) == 1) ui_act_claim(1, id);
}

/* the login screen mixes three kinds of control: the text fields stay a field
 * interaction, the consent box stays a toggle, and every real button waits
 * for the release. */
#define LOGIN_CTRL_NONE 0
#define LOGIN_CTRL_BTN 1
#define LOGIN_CTRL_MODE 2
#define LOGIN_CTRL_MORE 3
#define LOGIN_CTRL_BACK 4

static double login_control_at(double x, double y) {
    if (hit_login_btn(x, y) == 1) {
        return LOGIN_CTRL_BTN;
    }
    if (hit_login_mode(x, y) == 1) {
        return LOGIN_CTRL_MODE;
    }
    if (login_local_mode == 0 && hit_login_more(x, y) == 1) {
        return LOGIN_CTRL_MORE;
    }
    if (back_hit(x, y) == 1) {
        return LOGIN_CTRL_BACK;
    }
    return LOGIN_CTRL_NONE;
}

static void login_activate(double kind) {
    if (kind == LOGIN_CTRL_BTN) {
        login_do();
        keyboard_hide();
        return;
    }
    if (kind == LOGIN_CTRL_MODE) {
        login_sync_field();
        login_local_mode = 1 - login_local_mode;
        login_status = 0;
        login_field = 1;
        login_pass = "";
        login_pin2 = "";
        keyboard_clear();
        keyboard_hide();
        return;
    }
    if (kind == LOGIN_CTRL_MORE) {
        login_sync_field();
        docs_transition(LEGAL_PAGE_CONSENT - 2, 0);
        return;
    }
    if (kind == LOGIN_CTRL_BACK) {
        login_sync_field();
        keyboard_hide();
        keyboard_clear();
        /* the first account choice is mandatory.  once an account is active,
         * back retains its normal navigation behavior. */
        if (net_login_status() != 2) {
            return;
        }
        if (login_after == ST_ONLINE) {
            start_transition(ST_MODES);
        } else {
            start_transition(ST_LOBBY);
        }
        return;
    }
}

static void touch_login(double x, double y, double action, double id) {
    if (action == 3) {
        (void)ui_act_take(id);
        return;
    }
    if (action == 1) {
        double kind = ui_act_release(id, login_control_at(x, y));
        if (kind == LOGIN_CTRL_NONE) {
            return;
        }
        play_button_click();
        login_activate(kind);
        return;
    }
    if (action != 0) {
        return;
    }
    /* the text fields keep their own behaviour: they open the keyboard on the
     * touch itself, not on a release. */
    if (hit_login_field(x, y, login_nick_y()) == 1) {
        login_focus_nick();
        return;
    }
    if (login_local_mode == 0 && hit_login_field(x, y, login_pass_y()) == 1) {
        login_focus_pass();
        return;
    }
    if (login_local_mode == 0 && hit_login_field(x, y, login_pin2_y()) == 1) {
        login_focus_pin2();
        return;
    }
    /* the order of the old screen is kept: the sign-in button, the account
     * chooser and the documents link come first, then the consent checkbox,
     * and back last. */
    double kind = login_control_at(x, y);
    if (kind == LOGIN_CTRL_BTN || kind == LOGIN_CTRL_MODE || kind == LOGIN_CTRL_MORE) {
        ui_act_claim(kind, id);
        return;
    }
    /* the consent box is a toggle, not a command: it flips on the touch. */
    if (login_local_mode == 0 && hit_login_consent(x, y) == 1) {
        login_consent = 1 - login_consent;
        if (login_status == 8) {
            login_status = 0;
        }
        play_button_click();
        return;
    }
    if (kind == LOGIN_CTRL_BACK) {
        ui_act_claim(kind, id);
        return;
    }
    login_sync_field();
    keyboard_hide();
}


static void update_wheel(void) {
    wheel_spins = net_load_wheel_spins();
    wheel_wins = net_load_wheel_wins();
    if (wheel_anim_t > 0) {
        wheel_anim_t = wheel_anim_t - dt;
        if (wheel_anim_t <= 0) {
            wheel_anim_t = 0;
            wheel_rotation = fmod(wheel_spin_start + wheel_spin_delta, 360.0);
            if (wheel_rotation < 0) wheel_rotation = wheel_rotation + 360.0;
        } else {
            double progress = clamp(1 - wheel_anim_t / WHEEL_SPIN_DURATION, 0, 1);
            double eased = progress * progress * (3 - 2 * progress);
            wheel_rotation = wheel_spin_start + wheel_spin_delta * eased;
        }
    }
}

/* reject the short tail of a uniformly built range so a +100 result is
 * exactly one of 100,000 equally likely values (0.001%), not a modulo-biased
 * approximation.  android and desktop libc have a large rand_max, but build
 * the range from several draws too so a valid smaller c runtime cannot loop
 * forever with a zero rejection limit. */
static double wheel_jackpot_roll(void) {
    const unsigned long long target = 100000ULL;
    const unsigned long long base = (unsigned long long)RAND_MAX + 1ULL;
    unsigned long long span, limit, value;
    do {
        span = 1;
        value = 0;
        while (span < target) {
            value = value * base + (unsigned long long)rand();
            span = span * base;
        }
        limit = span - span % target;
    } while (value >= limit);
    return value % target == 0 ? 1 : 0;
}

static void wheel_spin_do(void) {
    int spins = net_load_wheel_spins();
    int wins = net_load_wheel_wins();
    if (wheel_anim_t > 0) return;
    if (spins <= 0) {
        wheel_result_kind = 3;
        return;
    }
    spins--;
    wheel_result_kind = 0;
    wheel_result_cups = 0;
    int selected_slice;
    /* pumpkin cube is an existing exclusive skin, never a wheel reward.
     * the only exceptional wheel result is the visible +100-cup jackpot. */
    if (wheel_jackpot_roll() == 1) {
        cups = cups + 100;
        wheel_result_cups = 100;
        wheel_result_kind = 2;
        selected_slice = 5;
    } else {
        int prize = rand() % 100;
        int amount = prize < 30 ? 1 : prize < 55 ? 3 : prize < 75 ? 5 : prize < 92 ? 10 : 15;
        cups = cups + amount;
        wheel_result_cups = amount;
        wheel_result_kind = 2;
        selected_slice = amount == 1 ? 0 : amount == 3 ? 1 : amount == 5 ? 2 : amount == 10 ? 3 : 4;
    }
    save_progress();
    wheel_result_slice = selected_slice;
    wheel_spin_start = fmod(wheel_rotation, 360.0);
    if (wheel_spin_start < 0) wheel_spin_start = wheel_spin_start + 360.0;
    double align = fmod(360.0 - (selected_slice * (360.0 / 6.0) + wheel_spin_start), 360.0);
    if (align < 0) align = align + 360.0;
    wheel_spin_delta = 5 * 360.0 + align;
    wheel_anim_t = WHEEL_SPIN_DURATION;
    net_save_wheel_progress(spins, wins);
}

/* the wheel has two ordinary controls: back and the spin button. */
#define WHEEL_CTRL_NONE 0
#define WHEEL_CTRL_BACK 1
#define WHEEL_CTRL_SPIN 2

static double wheel_control_at(double x, double y) {
    if (back_hit(x, y) == 1) {
        return WHEEL_CTRL_BACK;
    }
    if (hit_button(x, y, center_x(btn_w), wheel_ui_button_y(), btn_w, btn_h) == 1) {
        return WHEEL_CTRL_SPIN;
    }
    return WHEEL_CTRL_NONE;
}

static void wheel_activate(double kind) {
    if (kind == WHEEL_CTRL_BACK) {
        start_transition(ST_LOBBY);
        return;
    }
    wheel_spin_do();
}

static void touch_wheel(double x, double y, double action, double id) {
    if (action == 3) {
        (void)ui_act_take(id);
        return;
    }
    if (action == 1) {
        double kind = ui_act_release(id, wheel_control_at(x, y));
        if (kind == WHEEL_CTRL_NONE) {
            return;
        }
        play_button_click();
        wheel_activate(kind);
        return;
    }
    if (action != 0) {
        return;
    }
    double kind = wheel_control_at(x, y);
    if (kind != WHEEL_CTRL_NONE) {
        ui_act_claim(kind, id);
    }
}
