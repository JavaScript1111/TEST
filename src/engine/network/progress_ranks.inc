/* Hidden per-character Rank XP. Three completed battles (2 XP each) make one
 * visible Rank; only the resulting Rank is shown by the game UI. */

#define CLASS_RANK_XP_MAX 600

static int class_rank_id_valid(int cls) {
    return cls == 0 || cls == 1 || cls == 2 || cls == 3 || cls == 4 || cls == 6 || cls == 7;
}

static int class_rank_xp_clamp(int xp) {
    if (xp < 0) return 0;
    if (xp > CLASS_RANK_XP_MAX) return CLASS_RANK_XP_MAX;
    return xp;
}

static void class_ranks_write_snapshot(const int ranks[8]) {
    char path[320], text[160];
    if (net_local_profile_active() == 1)
        local_profile_data_file_path(path, sizeof(path), CLASS_RANK_FILE);
    else
        data_file_path(path, sizeof(path), CLASS_RANK_FILE);
    snprintf(text, sizeof(text), "%d %d %d %d %d %d %d %d\n",
             ranks[0], ranks[1], ranks[2], ranks[3], ranks[4], ranks[5], ranks[6], ranks[7]);
    file_write_atomic(path, text);
}

static void class_ranks_read(void) {
    char path[320];
    FILE *f;
    int ranks[8] = {0};
    int i;
    pg_lock();
    if (pg.ranks_loaded) {
        pg_unlock();
        return;
    }
    pg_unlock();
    if (net_local_profile_active() == 1)
        local_profile_data_file_path(path, sizeof(path), CLASS_RANK_FILE);
    else
        data_file_path(path, sizeof(path), CLASS_RANK_FILE);
    f = fopen(path, "r");
    if (f) {
        (void)fscanf(f, "%d %d %d %d %d %d %d %d",
                     &ranks[0], &ranks[1], &ranks[2], &ranks[3],
                     &ranks[4], &ranks[5], &ranks[6], &ranks[7]);
        fclose(f);
    }
    for (i = 0; i < 8; i++) ranks[i] = class_rank_xp_clamp(ranks[i]);
    ranks[5] = 0;
    pg_lock();
    for (i = 0; i < 8; i++) pg.rank_xp[i] = ranks[i];
    pg.ranks_loaded = 1;
    pg_unlock();
}

static void class_ranks_queue_cloud(const int ranks[8]) {
    char nick[LOGIN_NICK_MAX + 1] = "";
    lg_lock();
    if (lg.status == NET_LOGIN_OK && lg.local_profile == 0 && lg.session_nick[0])
        snprintf(nick, sizeof(nick), "%s", lg.session_nick);
    lg_unlock();
    if (nick[0] && net.base[0]) {
        char url[URL], body[320];
        snprintf(url, sizeof(url), "%s/users/%s.json", net.base, nick);
        snprintf(body, sizeof(body),
                 "{\"rank0\":%d,\"rank1\":%d,\"rank2\":%d,\"rank3\":%d,"
                 "\"rank4\":%d,\"rank6\":%d,\"rank7\":%d}",
                 ranks[0], ranks[1], ranks[2], ranks[3], ranks[4], ranks[6], ranks[7]);
        cloud_dirty_set(1);
        queue_progress_patch(url, body);
    }
}

double net_load_class_rank_xp(double cls) {
    int id = (int)cls;
    double value = 0;
    class_ranks_read();
    if (!class_rank_id_valid(id)) return 0;
    pg_lock();
    value = (double)pg.rank_xp[id];
    pg_unlock();
    return value;
}

void net_save_class_rank_xp(double cls, double xp) {
    int id = (int)cls;
    int ranks[8];
    int i;
    int value = class_rank_xp_clamp((int)xp);
    if (!class_rank_id_valid(id)) return;
    class_ranks_read();
    pg_lock();
    /* Rank progression is monotonic; stale saves can never remove XP. */
    if (value < pg.rank_xp[id]) value = pg.rank_xp[id];
    pg.rank_xp[id] = value;
    for (i = 0; i < 8; i++) ranks[i] = pg.rank_xp[i];
    pg_unlock();
    class_ranks_write_snapshot(ranks);
    class_ranks_queue_cloud(ranks);
}

static void class_ranks_merge_cloud(const char *json) {
    static const char *keys[8] = {"rank0", "rank1", "rank2", "rank3", "rank4", NULL, "rank6", "rank7"};
    int ranks[8];
    int cloud[8];
    int changed = 0;
    int push = 0;
    int i;
    class_ranks_read();
    pg_lock();
    for (i = 0; i < 8; i++) ranks[i] = pg.rank_xp[i];
    pg_unlock();
    for (i = 0; i < 8; i++) {
        cloud[i] = keys[i] ? num_int(json, keys[i], -1) : 0;
        if (cloud[i] > ranks[i]) {
            ranks[i] = class_rank_xp_clamp(cloud[i]);
            changed = 1;
        } else if (keys[i] && ranks[i] > cloud[i] && ranks[i] > 0) {
            push = 1;
        }
    }
    ranks[5] = 0;
    if (changed) {
        pg_lock();
        for (i = 0; i < 8; i++) pg.rank_xp[i] = ranks[i];
        pg.ranks_loaded = 1;
        pg_unlock();
        class_ranks_write_snapshot(ranks);
    }
    if (push) class_ranks_queue_cloud(ranks);
}
