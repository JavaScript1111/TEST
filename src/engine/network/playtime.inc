/* Device-side total playtime. The live counter is intentionally local-first:
 * every completed minute is committed to the phone before its small Firebase
 * PATCH is queued. Seconds only exist in storage and are never shown in UI. */
static DSMutex playtime_lock = DS_MUTEX_INIT;
static int playtime_loaded = 0;
static long long playtime_seconds = 0;
static double playtime_fraction = 0;

static void playtime_remote_file_path(char *path, size_t cap, const char *nick) {
    char name[64];
    snprintf(name, sizeof(name), "playtime_%s.dat", nick);
    data_file_path(path, cap, name);
}

static void playtime_data_file_path(char *path, size_t cap) {
    char nick[LOGIN_NICK_MAX + 1] = "";
    int local = 0;
    lg_lock();
    if (lg.status == NET_LOGIN_OK && lg.session_nick[0]) {
        snprintf(nick, sizeof(nick), "%s", lg.session_nick);
        local = lg.local_profile;
    }
    lg_unlock();
    if (local)
        local_profile_data_file_path(path, cap, PLAYTIME_FILE);
    else if (nick[0])
        playtime_remote_file_path(path, cap, nick);
    else
        data_file_path(path, cap, PLAYTIME_FILE);
}

static long long playtime_read_path(const char *path) {
    char line[80];
    FILE *f = fopen(path, "r");
    long long value = 0;
    if (f) {
        if (fgets(line, sizeof(line), f)) value = strtoll(line, NULL, 10);
        fclose(f);
    }
    if (value < 0) value = 0;
    if (value > 1000000000LL) value = 1000000000LL;
    return value;
}

static void playtime_read_locked(void) {
    char path[320];
    if (playtime_loaded) return;
    playtime_data_file_path(path, sizeof(path));
    playtime_seconds = playtime_read_path(path);
    playtime_loaded = 1;
}

static void playtime_reset_cache(void) {
    ds_mutex_lock(playtime_lock);
    playtime_loaded = 0;
    playtime_seconds = 0;
    playtime_fraction = 0;
    ds_mutex_unlock(playtime_lock);
}

static void playtime_write_path(const char *path, long long value) {
    char text[80];
    snprintf(text, sizeof(text), "%lld\n", value);
    file_write_atomic(path, text);
}

static void playtime_write(long long value) {
    char path[320];
    playtime_data_file_path(path, sizeof(path));
    playtime_write_path(path, value);
}

static void playtime_patch_cloud_nick(const char *nick, long long value) {
    char base[URL] = "";
    lock();
    snprintf(base, sizeof(base), "%s", net.base);
    unlock();
    if (nick && nick[0] && base[0]) {
        char url[URL], body[96];
        snprintf(url, sizeof(url), "%s/users/%s.json", base, nick);
        snprintf(body, sizeof(body), "{\"playtime\":%lld}", value);
        /* Playtime is an independent field; do not replace a queued full
         * profile snapshot in the serialized progress worker. */
        http_patch_async(url, body);
    }
}

static void playtime_patch_cloud(long long value) {
    char nick[LOGIN_NICK_MAX + 1] = "";
    lg_lock();
    if (lg.status == NET_LOGIN_OK && !lg.local_profile && lg.session_nick[0])
        snprintf(nick, sizeof(nick), "%s", lg.session_nick);
    lg_unlock();
    playtime_patch_cloud_nick(nick, value);
}

void net_playtime_tick(double dt) {
    long long value = 0;
    int completed = 0;
    if (dt <= 0 || dt > 5) return;
    ds_mutex_lock(playtime_lock);
    playtime_read_locked();
    playtime_fraction += dt;
    while (playtime_fraction >= 1 && playtime_seconds < 1000000000LL) {
        playtime_fraction -= 1;
        playtime_seconds++;
        if (playtime_seconds % 60 == 0) {
            value = playtime_seconds;
            completed = 1;
        }
    }
    ds_mutex_unlock(playtime_lock);
    if (completed) {
        playtime_write(value);
        playtime_patch_cloud(value);
    }
}

double net_load_playtime(void) {
    long long value;
    ds_mutex_lock(playtime_lock);
    playtime_read_locked();
    value = playtime_seconds;
    ds_mutex_unlock(playtime_lock);
    return (double)value;
}

void net_playtime_flush(void) {
    long long value;
    ds_mutex_lock(playtime_lock);
    playtime_read_locked();
    value = playtime_seconds;
    ds_mutex_unlock(playtime_lock);
    playtime_write(value);
}

static void playtime_merge_cloud(const char *json) {
    char cloud_nick[LOGIN_NICK_MAX + 1] = "";
    char active_nick[LOGIN_NICK_MAX + 1] = "";
    char path[320];
    long long cloud = num_int(json, "playtime", 0);
    long long value, completed_minute;
    int same_account;
    strv(json, "nick", cloud_nick, sizeof(cloud_nick));
    lg_lock();
    if (lg.status == NET_LOGIN_OK && !lg.local_profile)
        snprintf(active_nick, sizeof(active_nick), "%s", lg.session_nick);
    lg_unlock();
    same_account = cloud_nick[0] && strcmp(active_nick, cloud_nick) == 0;
    if (cloud < 0) cloud = 0;
    ds_mutex_lock(playtime_lock);
    if (same_account) {
        playtime_read_locked();
    } else if (cloud_nick[0]) {
        /* Authentication fetches the new profile before publishing the new
         * session nick. Read that account's named phone save explicitly. */
        playtime_remote_file_path(path, sizeof(path), cloud_nick);
        playtime_seconds = playtime_read_path(path);
        playtime_fraction = 0;
        playtime_loaded = 1;
    } else {
        playtime_read_locked();
    }
    if (cloud > playtime_seconds) playtime_seconds = cloud;
    value = playtime_seconds;
    completed_minute = value - value % 60;
    ds_mutex_unlock(playtime_lock);
    if (!same_account && cloud_nick[0])
        playtime_write_path(path, value);
    else
        playtime_write(value);
    /* Exit flushing may preserve an incomplete local minute. Never upload
     * that remainder: Firebase advances only when a whole minute exists. */
    if (completed_minute > cloud) {
        if (cloud_nick[0]) playtime_patch_cloud_nick(cloud_nick, completed_minute);
        else playtime_patch_cloud(completed_minute);
    }
}
