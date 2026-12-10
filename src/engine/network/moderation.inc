
void net_logout(void) {
    char path[320];
    int was_local;
    net_playtime_flush();
    lg_lock();
    was_local = lg.local_profile;
    lg_unlock();
    /* Generic callers (such as the legal flow) must sign out a device-only
     * profile without erasing its named save or letting it silently autoload. */
    if (was_local) {
        net_local_profile_logout();
        return;
    }
    lg_lock();
    lg.session_nick[0] = 0;
    lg.session_pass[0] = 0;
    lg.local_profile = 0;
    lg.status = NET_LOGIN_IDLE;
    lg_unlock();
    playtime_reset_cache();
    pg_lock();
    pg.cups = pg.candies = pg.cls = pg.azum = pg.santa = pg.ebuc = 0;
    pg.level = pg.levels_unlocked = pg.ordinary_level = pg.ordinary_levels_unlocked = 0;
    pg.azum_level = pg.azum_levels_unlocked = pg.santa_level = pg.santa_levels_unlocked = 0;
    pg.ebuc_level = pg.ebuc_levels_unlocked = pg.bp_level = pg.bp_xp = pg.azum_skin = 0;
    pg.wheel_spins = pg.wheel_wins = 0;
    pg.astra = pg.astra_level = pg.astra_levels_unlocked = 0;
    pg.codecracker = pg.codecracker_level = pg.codecracker_levels_unlocked = 0;
    pg.izum = pg.izum_level = pg.izum_levels_unlocked = 0;
    for (int ri = 0; ri < 8; ri++) pg.rank_xp[ri] = 0;
    pg.ranks_loaded = 1;
    pg.loaded = 1;
    pg_unlock();
    cloud_dirty_set(0);
    progress_write(0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0);
    {
        int empty_ranks[8] = {0};
        class_ranks_write_snapshot(empty_ranks);
    }
    ds_mutex_lock(ach_lock);
    ach_loaded = 1;
    ach_flags = 0;
    ach_revives = 0;
    ds_mutex_unlock(ach_lock);
    achievements_write(0, 0);
    promo_reset_local();
    if (lg.path[0])
        snprintf(path, sizeof(path), "%s/%s", lg.path, SESSION_FILE);
    else
        snprintf(path, sizeof(path), "%s", SESSION_FILE);
    remove(path);
}

void net_set_data_path(const char *path) {
    char next[sizeof(lg.path)] = "";
    int changed = 0;
    if (path && *path)
        snprintf(next, sizeof(next), "%s", path);
    lg_lock();
    if (strcmp(lg.path, next) != 0) {
        snprintf(lg.path, sizeof(lg.path), "%s", next);
        changed = 1;
    }
    lg_unlock();
    if (changed) {
        settings_invalidate_cache();
        pg_lock();
        pg.loaded = 0;
        pg.ranks_loaded = 0;
        pg_unlock();
        ds_mutex_lock(ach_lock);
        ach_loaded = 0;
        ds_mutex_unlock(ach_lock);
        pr_lock();
        pr.loaded = 0;
        pr_unlock();
    }
}

/* A local account is one device-only profile.  It has a normal UI nick but no
 * password, Firebase session, auth.dat record, or cloud write path. */
static void local_profile_path(char *path, size_t cap) {
    data_file_path(path, cap, LOCAL_PROFILE_FILE);
}

static void local_profile_reset_cached_data(void) {
    pg_lock();
    /* Keep Progress.lock intact; readers repopulate every data field. */
    pg.loaded = 0;
    pg.ranks_loaded = 0;
    pg_unlock();
    ds_mutex_lock(ach_lock);
    ach_loaded = 0;
    ach_flags = 0;
    ach_revives = 0;
    ds_mutex_unlock(ach_lock);
    pr_lock();
    pr.loaded = 0;
    pr.used2027 = 0;
    pr_unlock();
    playtime_reset_cache();
}

static void local_profile_write_nick(const char *nick) {
    char path[320], text[LOGIN_NICK_MAX + 4];
    local_profile_path(path, sizeof(path));
    snprintf(text, sizeof(text), "%s\n", nick);
    file_write_atomic(path, text);
}

double net_local_profile_active(void) {
    double active;
    lg_lock();
    active = lg.status == NET_LOGIN_OK && lg.local_profile == 1 ? 1 : 0;
    lg_unlock();
    return active;
}

double net_local_profile_create(const char *nick) {
    char path[320];
    if (!nick || !nick_valid(nick)) {
        return 0;
    }
    lg_lock();
    snprintf(lg.session_nick, sizeof(lg.session_nick), "%s", nick);
    lg.session_pass[0] = 0;
    lg.local_profile = 1;
    lg.status = NET_LOGIN_OK;
    if (lg.path[0])
        snprintf(path, sizeof(path), "%s/%s", lg.path, SESSION_FILE);
    else
        snprintf(path, sizeof(path), "%s", SESSION_FILE);
    lg_unlock();
    /* A local profile must not silently retain credentials or in-memory
     * Firebase tokens for a cloud account. */
    remove(path);
    fb_store_tokens("", "", 0);
    local_profile_write_nick(nick);
    local_profile_reset_cached_data();
    return 1;
}

void net_local_profile_restore(void) {
    char path[320], nick[LOGIN_NICK_MAX + 2] = "";
    FILE *f;
    lg_lock();
    if (lg.status == NET_LOGIN_OK) {
        lg_unlock();
        return;
    }
    lg_unlock();
    local_profile_path(path, sizeof(path));
    f = fopen(path, "r");
    if (!f) {
        return;
    }
    if (fscanf(f, "%17s", nick) != 1 || !nick_valid(nick)) {
        fclose(f);
        return;
    }
    fclose(f);
    lg_lock();
    snprintf(lg.session_nick, sizeof(lg.session_nick), "%s", nick);
    lg.session_pass[0] = 0;
    lg.local_profile = 1;
    lg.status = NET_LOGIN_OK;
    lg_unlock();
    local_profile_reset_cached_data();
}

void net_local_profile_logout(void) {
    char path[320];
    net_playtime_flush();
    lg_lock();
    if (lg.local_profile != 1) {
        lg_unlock();
        return;
    }
    if (lg.path[0])
        snprintf(path, sizeof(path), "%s/%s", lg.path, LOCAL_PROFILE_FILE);
    else
        snprintf(path, sizeof(path), "%s", LOCAL_PROFILE_FILE);
    lg.session_nick[0] = 0;
    lg.session_pass[0] = 0;
    lg.local_profile = 0;
    lg.status = NET_LOGIN_IDLE;
    lg_unlock();
    /* Signing out forgets only the active local identity; its named save
     * remains on-device and is restored when that name is selected again. */
    remove(path);
    local_profile_reset_cached_data();
}

void net_autologin(const char *url) {
    char path[320], nick[LOGIN_NICK_MAX + 2] = "", pass[64] = "";
    FILE *f;
    lg_lock();
    if (lg.status == NET_LOGIN_OK) {
        lg_unlock();
        return;
    }
    if (lg.path[0])
        snprintf(path, sizeof(path), "%s/%s", lg.path, SESSION_FILE);
    else
        snprintf(path, sizeof(path), "%s", SESSION_FILE);
    lg_unlock();
    f = fopen(path, "r");
    if (!f) {
        net_local_profile_restore();
        return;
    }
    int n = fscanf(f, "%17s %63s", nick, pass);
    fclose(f);
    if (n < 1 || !nick_valid(nick)) {
        net_local_profile_restore();
        return;
    }
    if (url && *url && !net.base[0]) {
        snprintf(net.base, sizeof(net.base), "%s", url);
        size_t bl = strlen(net.base);
        while (bl && net.base[bl - 1] == '/') net.base[--bl] = 0;
    }
    if (pass[0] && url && *url) {
        double res = net_auth(url, nick, pass);
        if (res == 2.0) {
            LOG("autologin (cloud): nick '%s'", nick);
            return;
        }
    }
    lg_lock();
    snprintf(lg.session_nick, sizeof(lg.session_nick), "%s", nick);
    snprintf(lg.session_pass, sizeof(lg.session_pass), "%s", pass);
    lg.local_profile = 0;
    lg.status = NET_LOGIN_OK;
    lg_unlock();
    LOG("autologin (cached): nick '%s'", nick);
}

double net_login_status(void) {
    double v;
    lg_lock();
    v = (double)lg.status;
    lg_unlock();
    return v;
}
const char *net_login_nick(void) {
    lg_lock();
    if (lg.status == NET_LOGIN_OK && lg.session_nick[0])
        snprintf(s_lg_nick_ret, sizeof(s_lg_nick_ret), "%s", lg.session_nick);
    else
        s_lg_nick_ret[0] = 0;
    lg_unlock();
    return s_lg_nick_ret;
}
const char *net_login_pass(void) {
    lg_lock();
    if (lg.status == NET_LOGIN_OK && lg.session_pass[0])
        snprintf(s_lg_pass_ret, sizeof(s_lg_pass_ret), "%s", lg.session_pass);
    else
        s_lg_pass_ret[0] = 0;
    lg_unlock();
    return s_lg_pass_ret;
}

static int ban_protected_admin_nick(const char *nick) {
    static const char *admins[] = {"Dimasi4ek229"};
    if (!nick || !*nick) {
        return 0;
    }
    for (size_t n = 0; n < sizeof(admins) / sizeof(admins[0]); n++) {
        size_t i = 0;
        while (nick[i] && admins[n][i]) {
            char a = nick[i];
            char b = admins[n][i];
            if (a >= 'A' && a <= 'Z') {
                a = a + ('a' - 'A');
            }
            if (b >= 'A' && b <= 'Z') {
                b = b + ('a' - 'A');
            }
            if (a != b) {
                break;
            }
            i++;
        }
        if (!nick[i] && !admins[n][i]) {
            return 1;
        }
    }
    return 0;
}

static void bans_file_path(char *path, size_t cap) {
    data_file_path(path, cap, BANS_FILE);
}
static int is_banned_in_file(const char *nick) {
    if (!nick || !*nick)
        return 0;
    char path[320];
    bans_file_path(path, sizeof(path));
    FILE *f = fopen(path, "r");
    if (!f)
        return 0;
    char line[64];
    int found = 0;
    while (fgets(line, sizeof(line), f)) {

        size_t len = strlen(line);
        while (len && (line[len - 1] == '\n' || line[len - 1] == '\r' || line[len - 1] == ' ' || line[len - 1] == '\t'))
            line[--len] = 0;
        char *p = line;
        while (*p == ' ' || *p == '\t') p++;
        if (strcmp(p, nick) == 0) {
            found = 1;
            break;
        }
    }
    fclose(f);
    return found;
}
static void add_ban_to_file(const char *nick) {
    if (!nick || !*nick)
        return;
    if (is_banned_in_file(nick))
        return;
    char path[320];
    bans_file_path(path, sizeof(path));
    FILE *f = fopen(path, "a");
    if (f) {
        fprintf(f, "%s\n", nick);
        fclose(f);
    }
}
static void remove_ban_from_file(const char *nick) {
    if (!nick || !*nick)
        return;
    char path[320];
    bans_file_path(path, sizeof(path));
    FILE *f = fopen(path, "r");
    if (!f)
        return;
    char lines[256][64];
    int count = 0;
    char line[64];
    while (fgets(line, sizeof(line), f) && count < 256) {
        size_t len = strlen(line);
        while (len && (line[len - 1] == '\n' || line[len - 1] == '\r')) line[--len] = 0;
        char *p = line;
        while (*p == ' ' || *p == '\t') p++;
        if (!*p)
            continue;
        if (strcmp(p, nick) != 0) {
            snprintf(lines[count], sizeof(lines[count]), "%s", p);
            count++;
        }
    }
    fclose(f);
    f = fopen(path, "w");
    if (f) {
        for (int i = 0; i < count; i++) fprintf(f, "%s\n", lines[i]);
        fclose(f);
    }
}

static int ban_cache_has(const char *nick) {
    int i, found = 0;
    if (!nick || !*nick)
        return 0;
    ban_lock();
    for (i = 0; i < banlist.count; i++) {
        if (strcmp(banlist.nick[i], nick) == 0) {
            found = 1;
            break;
        }
    }
    ban_unlock();
    return found;
}
static void ban_cache_put(const char *nick) {
    if (!nick || !*nick)
        return;
    ban_lock();
    if (banlist.count < BAN_MAX) {
        int i, dup = 0;
        for (i = 0; i < banlist.count; i++) {
            if (strcmp(banlist.nick[i], nick) == 0) {
                dup = 1;
                break;
            }
        }
        if (!dup)
            snprintf(banlist.nick[banlist.count++], LOGIN_NICK_MAX + 1, "%s", nick);
    }
    ban_unlock();
}
static void ban_cache_drop(const char *nick) {
    int i, j;
    if (!nick || !*nick)
        return;
    ban_lock();
    for (i = 0, j = 0; i < banlist.count; i++) {
        if (strcmp(banlist.nick[i], nick) == 0)
            continue;
        if (j != i)
            snprintf(banlist.nick[j], LOGIN_NICK_MAX + 1, "%s", banlist.nick[i]);
        j++;
    }
    banlist.count = j;
    ban_unlock();
}
static int ban_synced(void) {
    int v;
    ban_lock();
    v = banlist.synced;
    ban_unlock();
    return v;
}
static void ban_invalidate(void) {
    ban_lock();
    banlist.synced = 0;
    banlist.etag[0] = 0;
    ban_unlock();
}

static int ban_sync(void) {
    char url[URL], resp[RESP], keys[BAN_MAX][LOGIN_NICK_MAX + 1], etag[96], fresh[96];
    const char *p;
    int code, n = 0, prev_count = -1;
    if (!net.base[0])
        return 0;
    ban_lock();
    snprintf(etag, sizeof(etag), "%s", banlist.etag);
    ban_unlock();
    fresh[0] = 0;
    snprintf(url, sizeof(url), "%s/bans.json", net.base);
    code = etag[0] ? fb_http_ex("GET", url, NULL, resp, sizeof(resp), "if-none-match", etag, fresh, sizeof(fresh))
                   : fb_http_ex("GET", url, NULL, resp, sizeof(resp), "X-Firebase-ETag", "true", fresh, sizeof(fresh));
    if (code == 304) {
        ban_lock();
        banlist.synced = 1;
        banlist.synced_at = now_ms();
        ban_unlock();
        return 1;
    }
    if (code != 200) {
        if (net_log_ok())
            LOGERR("ban list: HTTP %d", code);
        return 0;
    }
    p = skip_ws(resp);
    if (!p || !*p || !strncmp(p, "null", 4)) {
        ban_lock();
        prev_count = banlist.synced ? banlist.count : -1;
        banlist.count = 0;
        banlist.synced = 1;
        banlist.synced_at = now_ms();
        if (fresh[0])
            snprintf(banlist.etag, sizeof(banlist.etag), "%s", fresh);
        ban_unlock();
        if (prev_count != 0)
            LOG("ban list: 0 entry(ies)");
        return 1;
    }
    if (*p != '{')
        return 0;
    for (p = skip_ws(p + 1); p && *p && *p != '}' && n < BAN_MAX;) {
        const char *kend;
        size_t kl;
        if (*p != '"')
            break;
        kend = skip_str(p);
        if (!kend)
            break;
        kl = (size_t)(kend - p - 2);
        if (kl > LOGIN_NICK_MAX)
            kl = LOGIN_NICK_MAX;
        memcpy(keys[n], p + 1, kl);
        keys[n][kl] = 0;
        n++;
        p = skip_ws(kend);
        if (*p != ':')
            break;
        p = skip_val(skip_ws(p + 1));
        if (!p)
            break;
        p = skip_ws(p);
        if (*p == ',')
            p = skip_ws(p + 1);
    }
    ban_lock();
    prev_count = banlist.synced ? banlist.count : -1;
    banlist.count = 0;
    for (int i = 0; i < n; i++) snprintf(banlist.nick[i], LOGIN_NICK_MAX + 1, "%s", keys[i]);
    banlist.count = n;
    banlist.synced = 1;
    banlist.synced_at = now_ms();
    if (fresh[0])
        snprintf(banlist.etag, sizeof(banlist.etag), "%s", fresh);
    ban_unlock();
    if (prev_count != n)
        LOG("ban list: %d entry(ies)", n);
    return 1;
}

static int nick_banned_locally(const char *nick) {
    if (!nick || !*nick)
        return 0;
    return ban_cache_has(nick) || is_banned_in_file(nick);
}

static int ban_check_cloud_sync(const char *nick) {
    char url[URL], resp[RESP];
    const char *p;
    int code;
    if (!nick || !*nick || ban_protected_admin_nick(nick))
        return 0;
    if (nick_banned_locally(nick))
        return 1;
    if (ban_synced())
        return 0;
    if (!net.base[0])
        return 0;
    snprintf(url, sizeof(url), "%s/bans/%s.json", net.base, nick);
    code = fb_http("GET", url, NULL, resp, sizeof(resp));
    if (code == 200) {
        p = skip_ws(resp);
        if (p && *p && strncmp(p, "null", 4) != 0) {

            ban_cache_put(nick);
            return 1;
        }
    } else if (net_log_ok()) {
        LOGERR("ban check '%s': HTTP %d", nick, code);
    }
    return 0;
}

typedef struct {
    char nick[LOGIN_NICK_MAX + 1];
} BanCheckJob;
static void *ban_check_job(void *arg) {
    BanCheckJob *j = (BanCheckJob *)arg;
    if (j) {
        ban_check_cloud_sync(j->nick);
        free(j);
    }
    return NULL;
}

double net_is_banned(const char *nick) {
    static long long s_last_check;
    long long t;
    if (!nick || !*nick || ban_protected_admin_nick(nick))
        return 0;
    if (nick_banned_locally(nick))
        return 1;
    if (!net.base[0])
        return 0;
    t = now_ms();
    ban_lock();
    if (t - s_last_check < 1500) {
        ban_unlock();
        return 0;
    }
    s_last_check = t;
    ban_unlock();
    {
        BanCheckJob *j = (BanCheckJob *)malloc(sizeof(*j));
        DSThread th;
        if (!j)
            return 0;
        snprintf(j->nick, sizeof(j->nick), "%s", nick);
        th = ds_thread_start(ban_check_job, j);
        if (th)
            ds_thread_detach(th);
        else
            free(j);
    }
    return 0;
}

double net_banned(void) {
    double v;
    lock();
    v = net.self_banned ? 1 : 0;
    unlock();
    return v;
}
