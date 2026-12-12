#define SETTINGS_FILE "settings.dat"
#define PIN2_ACCOUNTS_FILE "pin2_accounts.dat"
#define PIN2_FORMAT_VERSION 1
#define PIN2_VAULT_MAX 32
#define PIN2_EXTRA_LINES_MAX 16
#define SETTINGS_EXTRA_LINES_MAX 16

typedef struct {
    char nick_lower[LOGIN_NICK_MAX + 1];
    char nick_exact[LOGIN_NICK_MAX + 1];
    int hash;
    int cleared;
    char extra[96];
} Pin2VaultEntry;

typedef struct {
    DSMutex lock;
    int loaded, has_file;
    int language, hitboxes, musicvol, winter, theme, mode, chosen, graphics, glass;
    int legal;
    int pin2;       /* Active account extra-password hash. */
    char pin2_nick[LOGIN_NICK_MAX + 1];
    int pdc, pdv; /* Personal data consent timestamp and revision. */
    int ground;   /* Ground campaign progress: highest beaten boss level. */
    int extra_line_n;
    char extra_lines[SETTINGS_EXTRA_LINES_MAX][128];
    int pin2_file_version;
    int pin2_vault_n;
    Pin2VaultEntry pin2_vault[PIN2_VAULT_MAX];
    int pin2_future_line_n;
    char pin2_future_lines[PIN2_EXTRA_LINES_MAX][128];
} Settings;
static Settings st = {.lock = DS_MUTEX_INIT};

static void st_lock(void) { ds_mutex_lock(st.lock); }
static void st_unlock(void) { ds_mutex_unlock(st.lock); }

static void settings_invalidate_cache(void) {
    st_lock();
    st.loaded = 0;
    st.has_file = 0;
    st_unlock();
}

static void pin2_to_lower_nick(const char *src, char *dst, size_t cap) {
    size_t i = 0;
    if (!dst || cap == 0)
        return;
    if (!src) {
        dst[0] = 0;
        return;
    }
    for (; src[i] && i + 1 < cap; i++) {
        char c = src[i];
        dst[i] = (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c;
    }
    dst[i] = 0;
}

static int pin2_nick_ieq(const char *a, const char *b) {
    if (!a || !b)
        return 0;
    while (*a && *b) {
        char ca = (*a >= 'A' && *a <= 'Z') ? (char)(*a - 'A' + 'a') : *a;
        char cb = (*b >= 'A' && *b <= 'Z') ? (char)(*b - 'A' + 'a') : *b;
        if (ca != cb)
            return 0;
        a++;
        b++;
    }
    return *a == 0 && *b == 0;
}

static void settings_trim_eol(char *s) {
    size_t n;
    if (!s)
        return;
    n = strlen(s);
    while (n > 0 && (s[n - 1] == '\n' || s[n - 1] == '\r'))
        s[--n] = 0;
}

static int settings_is_retired_line(const char *line) {
    return strncmp(line, "mods ", 5) == 0 || strcmp(line, "mods") == 0 ||
           strncmp(line, "mod ", 4) == 0 || strcmp(line, "mod") == 0 ||
           strncmp(line, "ppin ", 5) == 0 || strcmp(line, "ppin") == 0 ||
           strncmp(line, "page ", 5) == 0 || strcmp(line, "page") == 0 ||
           strncmp(line, "pin2_nick", 9) == 0;
}

static int pin2_vault_find_locked(const char *nick) {
    int i;
    if (!nick || !*nick)
        return -1;
    for (i = 0; i < st.pin2_vault_n; i++) {
        if (pin2_nick_ieq(st.pin2_vault[i].nick_lower, nick) ||
            pin2_nick_ieq(st.pin2_vault[i].nick_exact, nick))
            return i;
    }
    return -1;
}

static void pin2_vault_upsert_locked(const char *nick, int hash, int cleared, const char *extra) {
    int idx;
    if (!nick || !*nick)
        return;
    idx = pin2_vault_find_locked(nick);
    if (idx < 0) {
        if (st.pin2_vault_n >= PIN2_VAULT_MAX) {
            memmove(&st.pin2_vault[0], &st.pin2_vault[1], sizeof(st.pin2_vault[0]) * (PIN2_VAULT_MAX - 1));
            idx = PIN2_VAULT_MAX - 1;
            memset(&st.pin2_vault[idx], 0, sizeof(st.pin2_vault[idx]));
        } else {
            idx = st.pin2_vault_n++;
            memset(&st.pin2_vault[idx], 0, sizeof(st.pin2_vault[idx]));
        }
    }
    pin2_to_lower_nick(nick, st.pin2_vault[idx].nick_lower, sizeof(st.pin2_vault[idx].nick_lower));
    snprintf(st.pin2_vault[idx].nick_exact, sizeof(st.pin2_vault[idx].nick_exact), "%s", nick);
    st.pin2_vault[idx].hash = hash > 0 ? hash : 0;
    st.pin2_vault[idx].cleared = cleared ? 1 : 0;
    if (extra)
        snprintf(st.pin2_vault[idx].extra, sizeof(st.pin2_vault[idx].extra), "%s", extra);
}

static void pin2_vault_write_file_locked(char *out_buf, size_t out_cap, int *has_entries) {
    size_t off = 0;
    int ver = st.pin2_file_version > PIN2_FORMAT_VERSION ? st.pin2_file_version : PIN2_FORMAT_VERSION;
    int i, count = 0;
    if (!out_buf || out_cap == 0)
        return;
    out_buf[0] = 0;
    off += (size_t)snprintf(out_buf + off, out_cap - off, "version %d\n", ver);
    for (i = 0; i < st.pin2_vault_n && off + 80 < out_cap; i++) {
        const Pin2VaultEntry *e = &st.pin2_vault[i];
        if (!e->nick_lower[0])
            continue;
        count++;
        if (e->extra[0]) {
            off += (size_t)snprintf(out_buf + off, out_cap - off, "account %s %s %d %d %s\n",
                                    e->nick_lower, e->nick_exact[0] ? e->nick_exact : e->nick_lower,
                                    e->hash, e->cleared, e->extra);
        } else {
            off += (size_t)snprintf(out_buf + off, out_cap - off, "account %s %s %d %d\n",
                                    e->nick_lower, e->nick_exact[0] ? e->nick_exact : e->nick_lower,
                                    e->hash, e->cleared);
        }
    }
    for (i = 0; i < st.pin2_future_line_n && off + 132 < out_cap; i++) {
        if (st.pin2_future_lines[i][0]) {
            count++;
            off += (size_t)snprintf(out_buf + off, out_cap - off, "%s\n", st.pin2_future_lines[i]);
        }
    }
    if (has_entries)
        *has_entries = count > 0;
}

static char sys_lang[8]; /* Device ISO 639-1 language code. */

void net_set_system_language(const char *code) {
    st_lock();
    snprintf(sys_lang, sizeof(sys_lang), "%s", code ? code : "");
    st_unlock();
}

/* Fresh installs always start in English. Language selection remains an
 * explicit in-game choice instead of following a device-locale guess. */
static int system_language_default(void) {
    return 0;
}
static void settings_read(void) {
    char path[320], vpath[320], line[160];
    FILE *f;
    /* -1: no language in the file, use the phone language. */
    int language = -1, hitboxes = 1, musicvol = 70, has_file = 0;
    int winter = 0, legal = 0, theme = 1, mode = 0, graphics = 1, glass = 0, pdc = 0, pdv = 0;
    int pin2 = 0;
    char pin2_nick[LOGIN_NICK_MAX + 1] = "";
    int ground = 0;
    /* -1 = no saved choice yet; an old style line counts as a choice. */
    int chosen = -1;
    int extra_line_n = 0;
    char extra_lines[SETTINGS_EXTRA_LINES_MAX][128];
    int vault_ver = PIN2_FORMAT_VERSION;
    int vault_n = 0;
    Pin2VaultEntry vault[PIN2_VAULT_MAX];
    int future_n = 0;
    char future_lines[PIN2_EXTRA_LINES_MAX][128];

    memset(extra_lines, 0, sizeof(extra_lines));
    memset(vault, 0, sizeof(vault));
    memset(future_lines, 0, sizeof(future_lines));

    st_lock();
    if (st.loaded) {
        st_unlock();
        return;
    }
    st_unlock();
    data_file_path(path, sizeof(path), SETTINGS_FILE);
    f = fopen(path, "r");
    if (f) {
        has_file = 1;
        while (fgets(line, sizeof(line), f)) {
            int value = 0;
            if (sscanf(line, "lang %d", &value) == 1) {
                language = value;
                continue;
            }
            if (sscanf(line, "hitboxes %d", &value) == 1) {
                hitboxes = value;
                continue;
            }
            if (sscanf(line, "musicvol %d", &value) == 1) {
                musicvol = value;
                continue;
            }
            if (sscanf(line, "winter %d", &value) == 1) {
                winter = value;
                continue;
            }
            if (sscanf(line, "theme %d", &value) == 1) {
                theme = value;
                continue;
            }
            if (sscanf(line, "style %d", &value) == 1) {
                mode = value;
                if (chosen < 0) {
                    chosen = 1;
                }
                continue;
            }
            if (sscanf(line, "chosen %d", &value) == 1) {
                chosen = value;
                continue;
            }
            if (sscanf(line, "graphics %d", &value) == 1) {
                graphics = value;
                continue;
            }
            if (sscanf(line, "glass %d", &value) == 1) {
                glass = value;
                continue;
            }
            if (sscanf(line, "legal %d", &value) == 1) {
                legal = value;
                continue;
            }
            if (sscanf(line, "pin2 %d", &value) == 1) {
                pin2 = value;
                continue;
            }
            if (sscanf(line, "pin2_nick %16s", pin2_nick) == 1) {
                continue;
            }
            if (sscanf(line, "pdc %d", &value) == 1) {
                pdc = value;
                continue;
            }
            if (sscanf(line, "pdv %d", &value) == 1) {
                pdv = value;
                continue;
            }
            if (sscanf(line, "ground %d", &value) == 1) {
                ground = value;
                continue;
            }
            settings_trim_eol(line);
            if (line[0] && !settings_is_retired_line(line) && extra_line_n < SETTINGS_EXTRA_LINES_MAX) {
                snprintf(extra_lines[extra_line_n++], sizeof(extra_lines[0]), "%s", line);
            }
        }
        fclose(f);
    }

    data_file_path(vpath, sizeof(vpath), PIN2_ACCOUNTS_FILE);
    f = fopen(vpath, "r");
    if (f) {
        while (fgets(line, sizeof(line), f)) {
            int vnum = 0, vhash = 0, vcleared = 0, consumed = 0;
            char nlow[LOGIN_NICK_MAX + 1] = "", nexact[LOGIN_NICK_MAX + 1] = "";
            settings_trim_eol(line);
            if (!line[0])
                continue;
            if (sscanf(line, "version %d", &vnum) == 1) {
                if (vnum > vault_ver)
                    vault_ver = vnum;
                continue;
            }
            if (sscanf(line, "account %16s %16s %d %d%n", nlow, nexact, &vhash, &vcleared, &consumed) >= 3) {
                int k, slot = -1;
                const char *tail = consumed > 0 ? line + consumed : "";
                while (*tail == ' ')
                    tail++;
                for (k = 0; k < vault_n; k++) {
                    if (pin2_nick_ieq(vault[k].nick_lower, nlow) || pin2_nick_ieq(vault[k].nick_exact, nexact)) {
                        slot = k;
                        break;
                    }
                }
                if (slot < 0 && vault_n < PIN2_VAULT_MAX)
                    slot = vault_n++;
                if (slot >= 0) {
                    pin2_to_lower_nick(nexact[0] ? nexact : nlow, vault[slot].nick_lower, sizeof(vault[slot].nick_lower));
                    snprintf(vault[slot].nick_exact, sizeof(vault[slot].nick_exact), "%s", nexact[0] ? nexact : nlow);
                    vault[slot].hash = vhash > 0 ? vhash : 0;
                    vault[slot].cleared = vcleared ? 1 : 0;
                    snprintf(vault[slot].extra, sizeof(vault[slot].extra), "%s", tail);
                }
                continue;
            }
            if (future_n < PIN2_EXTRA_LINES_MAX) {
                snprintf(future_lines[future_n++], sizeof(future_lines[0]), "%s", line);
            }
        }
        fclose(f);
    }

    if (language < 0)
        language = system_language_default();
    st_lock();
    st.language = language ? 1 : 0;
    st.hitboxes = hitboxes ? 1 : 0;
    st.musicvol = musicvol < 0 ? 0 : (musicvol > 100 ? 100 : musicvol);
    st.winter = winter ? 1 : 0;
    st.theme = theme ? 1 : 0;
    st.mode = mode >= 0 && mode <= 1 ? mode : 0;
    st.chosen = chosen > 0 ? 1 : 0;
    /* MSAA is the default and the removed upscale mode is migrated to it. */
    st.graphics = graphics >= 0 && graphics <= 2 ? graphics : 1;
    st.glass = glass ? 1 : 0;
    st.legal = legal;
    st.pin2 = pin2 > 0 ? pin2 : 0;
    snprintf(st.pin2_nick, sizeof(st.pin2_nick), "%s", pin2_nick);
    st.pdc = pdc > 0 ? pdc : 0;
    st.pdv = pdc > 0 && pdv > 0 ? pdv : 0;
    st.ground = ground >= 0 && ground <= 6 ? ground : 0;
    st.extra_line_n = extra_line_n;
    memcpy(st.extra_lines, extra_lines, sizeof(st.extra_lines));
    st.pin2_file_version = vault_ver;
    st.pin2_vault_n = vault_n;
    memcpy(st.pin2_vault, vault, sizeof(st.pin2_vault));
    st.pin2_future_line_n = future_n;
    memcpy(st.pin2_future_lines, future_lines, sizeof(st.pin2_future_lines));
    /* Migrate legacy settings.dat pin2 + pin2_nick into the multi-account vault,
     * and recover active account's pin2 if settings.dat had 0 while vault has it. */
    if (st.pin2_nick[0]) {
        int idx = pin2_vault_find_locked(st.pin2_nick);
        if (idx < 0 && st.pin2 > 0) {
            pin2_vault_upsert_locked(st.pin2_nick, st.pin2, 0, NULL);
        } else if (idx >= 0 && st.pin2 == 0 && st.pin2_vault[idx].hash > 0 && !st.pin2_vault[idx].cleared) {
            st.pin2 = st.pin2_vault[idx].hash;
        }
    }
    st.has_file = has_file;
    st.loaded = 1;
    st_unlock();
}
static void settings_write(void) {
    char path[320], vpath[320], text[2560], vtext[6144];
    size_t off = 0;
    int i, has_vault = 0;
    settings_read();
    data_file_path(path, sizeof(path), SETTINGS_FILE);
    data_file_path(vpath, sizeof(vpath), PIN2_ACCOUNTS_FILE);
    st_lock();
    off = (size_t)snprintf(text, sizeof(text),
                           "lang %d\nhitboxes %d\nmusicvol %d\nwinter %d\ntheme %d\nstyle %d\nchosen %d\ngraphics %d\nglass %d\nlegal %d\n"
                           "pin2 %d\npin2_nick %s\npdc %d\npdv %d\nground %d\n",
                           st.language, st.hitboxes, st.musicvol, st.winter, st.theme, st.mode, st.chosen, st.graphics,
                           st.glass, st.legal, st.pin2, st.pin2_nick, st.pdc, st.pdv, st.ground);
    for (i = 0; i < st.extra_line_n && off + 132 < sizeof(text); i++) {
        if (st.extra_lines[i][0]) {
            off += (size_t)snprintf(text + off, sizeof(text) - off, "%s\n", st.extra_lines[i]);
        }
    }
    pin2_vault_write_file_locked(vtext, sizeof(vtext), &has_vault);
    st.has_file = 1;
    st_unlock();
    file_write_atomic(path, text);
    if (has_vault)
        file_write_atomic(vpath, vtext);
    else
        remove(vpath);
}
static void settings_push_to_cloud(void) {
    char nick[LOGIN_NICK_MAX + 1] = "";
    char body[BODY];
    int language, hitboxes, musicvol, winter;
    settings_read();
    st_lock();
    language = st.language;
    hitboxes = st.hitboxes;
    musicvol = st.musicvol;
    winter = st.winter;
    st_unlock();
    lg_lock();
    if (lg.status == NET_LOGIN_OK && lg.local_profile == 0 && lg.session_nick[0]) {
        snprintf(nick, sizeof(nick), "%s", lg.session_nick);
    }
    lg_unlock();
    if (!nick[0] || !net.base[0])
        return;
    char url[URL];
    snprintf(url, sizeof(url), "%s/users/%s.json", net.base, nick);
    snprintf(body, sizeof(body), "{\"lang\":%d,\"hitboxes\":%d,\"musicvol\":%d,\"winter\":%d}",
             language, hitboxes, musicvol, winter);
    http_patch_async(url, body);
}
double net_load_language(void) {
    double v;
    settings_read();
    st_lock();
    v = (double)st.language;
    st_unlock();
    return v;
}
double net_load_hitboxes(void) {
    double v;
    settings_read();
    st_lock();
    v = (double)st.hitboxes;
    st_unlock();
    return v;
}

double net_load_music_volume(void) {
    double v;
    settings_read();
    st_lock();
    v = (double)st.musicvol;
    st_unlock();
    return v;
}

void net_save_music_volume(double volume) {
    int v = (int)volume;
    if (v < 0)
        v = 0;
    if (v > 100)
        v = 100;
    settings_read();
    st_lock();
    st.musicvol = v;
    st.loaded = 1;
    st_unlock();
    settings_write();
    settings_push_to_cloud();
}

double net_load_winter_theme(void) {
    double v;
    settings_read();
    st_lock();
    v = (double)st.winter;
    st_unlock();
    return v;
}

void net_save_winter_theme(double on) {
    settings_read();
    st_lock();
    st.winter = on ? 1 : 0;
    st.loaded = 1;
    st_unlock();
    settings_write();
    settings_push_to_cloud();
}

/* Return local menu theme flag. */
double net_load_new_theme(void) {
    double v;
    settings_read();
    st_lock();
    v = (double)st.theme;
    st_unlock();
    return v;
}

void net_save_new_theme(double on) {
    settings_read();
    st_lock();
    st.theme = on ? 1 : 0;
    st.loaded = 1;
    st_unlock();
    settings_write();
}

/* Menu theme: 0 ordinary, 1 New Year. Anything else is treated as ordinary. */
double net_load_theme_mode(void) {
    double v;
    settings_read();
    st_lock();
    v = (double)st.mode;
    st_unlock();
    return v;
}

void net_save_theme_mode(double mode) {
    settings_read();
    st_lock();
    st.mode = mode >= 0 && mode <= 1 ? (int)mode : 0;
    st.loaded = 1;
    st_unlock();
    settings_write();
}

/* Whether the player ever pressed the theme button. Old saves with a style
 * line count as an explicit choice, so their theme is respected at once. */
double net_load_theme_chosen(void) {
    double v;
    settings_read();
    st_lock();
    v = (double)st.chosen;
    st_unlock();
    return v;
}

void net_save_theme_chosen(double on) {
    settings_read();
    st_lock();
    st.chosen = on ? 1 : 0;
    st.loaded = 1;
    st_unlock();
    settings_write();
}

/* Rendering preference is device-local: a phone and a PC can support different
 * antialiasing paths, so this is intentionally not synchronized to cloud. */
double net_load_graphics_mode(void) {
    double v;
    settings_read();
    st_lock();
    v = (double)st.graphics;
    st_unlock();
    return v;
}

void net_save_graphics_mode(double mode) {
    settings_read();
    st_lock();
    st.graphics = mode >= 0 && mode <= 2 ? (int)mode : 1;
    st.loaded = 1;
    st_unlock();
    settings_write();
}

/* Liquid glass is device-local: it changes rendering cost but not gameplay. */
double net_load_glass_mode(void) {
    double v;
    settings_read();
    st_lock();
    v = (double)st.glass;
    st_unlock();
    return v;
}

void net_save_glass_mode(double on) {
    settings_read();
    st_lock();
    st.glass = on ? 1 : 0;
    st.loaded = 1;
    st_unlock();
    settings_write();
}

void net_save_settings(double language, double hitboxes) {
    settings_read();
    if (language < 0)
        language = system_language_default();
    st_lock();
    st.language = language ? 1 : 0;
    st.hitboxes = hitboxes ? 1 : 0;
    st.loaded = 1;
    st_unlock();
    settings_write();
    settings_push_to_cloud();
}

/* Grounds is player progress rather than a visual device preference.  Keep a
 * separate little file for a device-only profile so two local names cannot
 * unlock campaign stages for one another. */
static int local_ground_read(void) {
    char path[320];
    FILE *f;
    int ground = 0;
    local_profile_data_file_path(path, sizeof(path), "ground.dat");
    f = fopen(path, "r");
    if (f) {
        if (fscanf(f, "%d", &ground) != 1)
            ground = 0;
        fclose(f);
    }
    return ground >= 0 && ground <= 6 ? ground : 0;
}

static void local_ground_write(int ground) {
    char path[320], text[32];
    local_profile_data_file_path(path, sizeof(path), "ground.dat");
    snprintf(text, sizeof(text), "%d\n", ground);
    file_write_atomic(path, text);
}

double net_load_ground_won(void) {
    double v;
    if (net_local_profile_active() == 1)
        return (double)local_ground_read();
    settings_read();
    st_lock();
    v = (double)st.ground;
    st_unlock();
    return v;
}

void net_save_ground_won(double won) {
    int value = won >= 0 && won <= 6 ? (int)won : 0;
    if (net_local_profile_active() == 1) {
        local_ground_write(value);
        return;
    }
    settings_read();
    st_lock();
    st.ground = value;
    st.loaded = 1;
    st_unlock();
    settings_write();
}

int settings_sync_with_cloud(const char *resp) {
    int had_file, language, hitboxes, musicvol, winter;
    settings_read();
    st_lock();
    had_file = st.has_file;
    st_unlock();
    if (had_file) {
        settings_push_to_cloud();
        return 1;
    }
    language = num_int(resp, "lang", -1);
    hitboxes = num_int(resp, "hitboxes", -1);
    musicvol = num_int(resp, "musicvol", -1);
    winter = num_int(resp, "winter", -1);
    if (language < 0 && hitboxes < 0 && musicvol < 0 && winter < 0)
        return 0;
    st_lock();
    if (language >= 0)
        st.language = language ? 1 : 0;
    if (hitboxes >= 0)
        st.hitboxes = hitboxes ? 1 : 0;
    if (musicvol >= 0)
        st.musicvol = musicvol > 100 ? 100 : musicvol;
    if (winter >= 0)
        st.winter = winter ? 1 : 0;
    st.loaded = 1;
    st_unlock();
    settings_write();
    if (net_log_ok())
        LOG("settings restored from cloud (lang=%d hitboxes=%d musicvol=%d winter=%d)", language, hitboxes, musicvol,
            winter);
    return 0;
}

void settings_mark_legal(void) {
    settings_read();
    st_lock();
    st.legal = (int)time(NULL);
    st.loaded = 1;
    st_unlock();
    settings_write();
}

double settings_legal_ts(void) {
    double v;
    settings_read();
    st_lock();
    v = (double)st.legal;
    st_unlock();
    return v;
}

/* Record personal data consent version and timestamp locally (0 = withdrawn). */
void settings_set_pd_consent(double version) {
    settings_read();
    st_lock();
    st.pdv = version > 0 ? (int)version : 0;
    st.pdc = version > 0 ? (int)time(NULL) : 0;
    st.loaded = 1;
    st_unlock();
    settings_write();
}

double settings_pd_consent_version(void) {
    double v;
    settings_read();
    st_lock();
    v = (double)st.pdv;
    st_unlock();
    return v;
}

/* Upload personal data consent version and timestamp to cloud profile. */
void net_pd_consent_upload(void) {
    char nick[LOGIN_NICK_MAX + 1] = "", url[URL], body[BODY];
    int pdc, pdv;
    settings_read();
    st_lock();
    pdc = st.pdc;
    pdv = st.pdv;
    st_unlock();
    if (pdc <= 0 || pdv <= 0)
        return;
    lg_lock();
    if (lg.status == NET_LOGIN_OK && lg.local_profile == 0 && lg.session_nick[0])
        snprintf(nick, sizeof(nick), "%s", lg.session_nick);
    lg_unlock();
    if (!nick[0] || !net.base[0])
        return;
    snprintf(url, sizeof(url), "%s/users/%s.json", net.base, nick);
    snprintf(body, sizeof(body), "{\"pd_consent_ts\":%d,\"pd_consent_ver\":%d}", pdc, pdv);
    http_patch_async(url, body);
}

/* Keep the secondary-password hash in a private per-account node so it
 * survives reinstall without exposing it through the public user profile,
 * while also maintaining a versioned multi-account local vault for full
 * backwards and forwards compatibility across versions. */
static int settings_pin2_push_to_cloud(void);

/* Returns: 2 = found hash, 1 = missing, -2 = HTTP 403 (rule not deployed), 0 = error. */
static int settings_pin2_fetch_key(const char *key, int *out_hash) {
    char url[URL], resp[RESP];
    const char *p;
    int code, parsed;
    if (!key || !*key || !net.base[0] || !out_hash)
        return 0;
    *out_hash = 0;
    snprintf(url, sizeof(url), "%s/user_settings/%s.json", net.base, key);
    code = fb_http("GET", url, NULL, resp, sizeof(resp));
    if (code == 404)
        return 1;
    if (code == 403)
        return -2;
    if (code != 200)
        return 0;
    p = skip_ws(resp);
    if (!p || !*p)
        return 0;
    if (strncmp(p, "null", 4) == 0)
        return 1;
    if (*p >= '0' && *p <= '9') {
        long lv = strtol(p, NULL, 10);
        if (lv >= 0 && lv <= 2147483647L) {
            *out_hash = (int)lv;
            return 2;
        }
        return 1;
    }
    parsed = num_int(resp, "pin2", -1);
    if (parsed < 0)
        return 1;
    *out_hash = parsed;
    return 2;
}

static void settings_pin2_local_lookup_locked(const char *nick, const char *typed_nick,
                                              int *out_hash, int *out_cleared) {
    int idx = pin2_vault_find_locked(nick);
    if (idx < 0 && typed_nick && *typed_nick)
        idx = pin2_vault_find_locked(typed_nick);
    if (idx >= 0) {
        *out_cleared = st.pin2_vault[idx].cleared ? 1 : 0;
        *out_hash = *out_cleared ? 0 : st.pin2_vault[idx].hash;
        return;
    }
    *out_cleared = 0;
    if (st.pin2 > 0 &&
        (!st.pin2_nick[0] || pin2_nick_ieq(st.pin2_nick, nick) ||
         (typed_nick && *typed_nick && pin2_nick_ieq(st.pin2_nick, typed_nick)))) {
        *out_hash = st.pin2;
        return;
    }
    *out_hash = 0;
}

static int settings_pin2_sync_from_cloud_ex(const char *nick, const char *typed_nick) {
    char lower_nick[LOGIN_NICK_MAX + 1] = "";
    const char *keys[3];
    int key_n = 0, i;
    int local_hash = 0, local_cleared = 0;
    int hash = 0, any_found = 0, any_forbidden = 0, need_push = 0;

    if (!nick || !*nick)
        return 0;
    settings_read();
    st_lock();
    settings_pin2_local_lookup_locked(nick, typed_nick, &local_hash, &local_cleared);
    st_unlock();

    if (!fb_enabled()) {
        hash = local_cleared ? 0 : local_hash;
        st_lock();
        st.pin2 = hash;
        snprintf(st.pin2_nick, sizeof(st.pin2_nick), "%s", nick);
        pin2_vault_upsert_locked(nick, hash, local_cleared, NULL);
        st.loaded = 1;
        st_unlock();
        settings_write();
        return 1;
    }
    if (!net.base[0])
        return 0;

    pin2_to_lower_nick(nick, lower_nick, sizeof(lower_nick));
    keys[key_n++] = nick;
    if (lower_nick[0] && strcmp(lower_nick, nick) != 0)
        keys[key_n++] = lower_nick;
    if (typed_nick && *typed_nick && strcmp(typed_nick, nick) != 0 && strcmp(typed_nick, lower_nick) != 0)
        keys[key_n++] = typed_nick;

    for (i = 0; i < key_n; i++) {
        int khash = 0;
        int rc = settings_pin2_fetch_key(keys[i], &khash);
        if (rc == 0)
            return 0;
        if (rc == -2) {
            any_forbidden = 1;
            continue;
        }
        if (rc == 2) {
            if (!any_found || (hash == 0 && khash > 0)) {
                if (any_found && hash == 0 && khash > 0)
                    need_push = 1;
                hash = khash;
                if (i > 0 && khash > 0)
                    need_push = 1;
            }
            any_found = 1;
        }
    }

    if (!any_found) {
        if (any_forbidden) {
            /* Server rules do not expose /user_settings yet: preserve local vault. */
            hash = local_cleared ? 0 : local_hash;
        } else if (local_hash > 0 && !local_cleared) {
            /* Migrate pre-cloud or offline extra password into cloud. */
            hash = local_hash;
            need_push = 1;
        } else {
            hash = 0;
        }
    }

    st_lock();
    st.pin2 = hash;
    snprintf(st.pin2_nick, sizeof(st.pin2_nick), "%s", nick);
    pin2_vault_upsert_locked(nick, hash, (hash == 0 && any_found) ? 1 : (hash == 0 ? local_cleared : 0), NULL);
    st.loaded = 1;
    st_unlock();
    settings_write();
    if (need_push && hash > 0) {
        settings_pin2_push_to_cloud();
    }
    return 1;
}

static int settings_pin2_sync_from_cloud(const char *nick) {
    return settings_pin2_sync_from_cloud_ex(nick, nick);
}

static int settings_pin2_patch_key(const char *key, int hash) {
    char url[URL], body[128];
    if (!key || !*key || !net.base[0])
        return 0;
    snprintf(url, sizeof(url), "%s/user_settings/%s.json", net.base, key);
    snprintf(body, sizeof(body), "{\"pin2\":%d}", hash);
    if (!net_seal_body(body, sizeof(body)))
        return 0;
    return fb_http("PATCH", url, body, NULL, 0);
}

static int settings_pin2_push_to_cloud(void) {
    char nick[LOGIN_NICK_MAX + 1] = "", lower_nick[LOGIN_NICK_MAX + 1] = "";
    int hash, code, code_low = 200;
    if (!fb_enabled()) {
        return 1; /* legacy/local profiles retain their device-only setting */
    }
    settings_read();
    st_lock();
    hash = st.pin2;
    st_unlock();
    lg_lock();
    if (lg.status == NET_LOGIN_OK && lg.local_profile == 0 && lg.session_nick[0]) {
        snprintf(nick, sizeof(nick), "%s", lg.session_nick);
    }
    lg_unlock();
    if (!nick[0] || !net.base[0]) {
        return 1; /* no signed-in server account, so only the local value applies */
    }
    pin2_to_lower_nick(nick, lower_nick, sizeof(lower_nick));
    code = settings_pin2_patch_key(nick, hash);
    if (lower_nick[0] && strcmp(lower_nick, nick) != 0) {
        code_low = settings_pin2_patch_key(lower_nick, hash);
    }
    if (code == 403 || code_low == 403) {
        /* Keep the locally saved vault entry active if live DB rules have not
         * published user_settings yet; next login after rules publish uploads it. */
        if (net_log_ok())
            LOGERR("extra-password cloud node unavailable (HTTP 403); saved in local vault");
        return 1;
    }
    if ((code != 200 || code_low != 200) && net_log_ok()) {
        LOGERR("extra-password cloud save failed: HTTP %d / %d", code, code_low);
    }
    return code == 200 && code_low == 200;
}

static void settings_pin2_forget_account(const char *nick) {
    int i;
    settings_read();
    st_lock();
    if (nick && *nick) {
        for (i = 0; i < st.pin2_vault_n; i++) {
            if (pin2_nick_ieq(st.pin2_vault[i].nick_lower, nick) ||
                pin2_nick_ieq(st.pin2_vault[i].nick_exact, nick)) {
                memmove(&st.pin2_vault[i], &st.pin2_vault[i + 1],
                        sizeof(st.pin2_vault[0]) * (size_t)(st.pin2_vault_n - i - 1));
                st.pin2_vault_n--;
                memset(&st.pin2_vault[st.pin2_vault_n], 0, sizeof(st.pin2_vault[0]));
                break;
            }
        }
        if (pin2_nick_ieq(st.pin2_nick, nick)) {
            st.pin2 = 0;
            st.pin2_nick[0] = 0;
        }
    } else {
        st.pin2 = 0;
        st.pin2_nick[0] = 0;
    }
    st.loaded = 1;
    st_unlock();
    settings_write();
}

double net_load_pin2(void) {
    double v;
    settings_read();
    st_lock();
    v = (double)st.pin2;
    st_unlock();
    return v;
}

int net_save_pin2(int hash) {
    char nick[LOGIN_NICK_MAX + 1] = "";
    int clean_hash = hash > 0 ? hash : 0;
    settings_read();
    lg_lock();
    if (lg.status == NET_LOGIN_OK && lg.local_profile == 0) {
        snprintf(nick, sizeof(nick), "%s", lg.session_nick);
    }
    lg_unlock();
    st_lock();
    st.pin2 = clean_hash;
    if (nick[0]) {
        snprintf(st.pin2_nick, sizeof(st.pin2_nick), "%s", nick);
        pin2_vault_upsert_locked(nick, clean_hash, clean_hash == 0 ? 1 : 0, NULL);
    } else if (clean_hash == 0) {
        if (st.pin2_nick[0])
            pin2_vault_upsert_locked(st.pin2_nick, 0, 1, NULL);
        st.pin2_nick[0] = 0;
    }
    st.loaded = 1;
    st_unlock();
    settings_write();
    return settings_pin2_push_to_cloud();
}
