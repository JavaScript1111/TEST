/* Merge locally bought progress into a freshly fetched cloud profile. */
static int apply_user_json_keep_local(const char *resp) {
    int had = 0, restored = 0, dirty = cloud_dirty_get();
    int local_azum = 0, local_santa = 0, local_ebuc = 0, local_astra = 0, local_cc = 0, local_iz = 0, local_cls = 0;
    int local_al = 0, local_au = 0, local_sl = 0, local_su = 0, local_el = 0, local_eu = 0;
    int local_atl = 0, local_atu = 0;
    int local_ccl = 0, local_ccu = 0;
    int local_izl = 0, local_izu = 0;
    int local_cups = 0, local_candies = 0, local_ol = 0, local_ou = 0, local_sk = 0;
    int local_lv = 0, local_lu = 0, local_bp = 0, local_bpx = 0;
    int local_wheel_spins = 0, local_wheel_wins = 0;
    int local_ranks[8] = {0};
    int local_rank_progress = 0;
    int cloud_wheel_spins = num_int(resp, "wheel_spins", -1);
    int cloud_wheel_wins = num_int(resp, "wheel_wins", -1);
    int cloud_bpx = num_int(resp, "bpx", -1);
    progress_read();
    class_ranks_read();
    pg_lock();
    if (pg.loaded) {
        had = 1;
        local_azum = pg.azum;
        local_santa = pg.santa;
        local_ebuc = pg.ebuc;
        local_astra = pg.astra;
        local_atl = pg.astra_level;
        local_atu = pg.astra_levels_unlocked;
        local_cc = pg.codecracker;
        local_ccl = pg.codecracker_level;
        local_ccu = pg.codecracker_levels_unlocked;
        local_iz = pg.izum;
        local_izl = pg.izum_level;
        local_izu = pg.izum_levels_unlocked;
        local_cls = pg.cls;
        local_al = pg.azum_level;
        local_au = pg.azum_levels_unlocked;
        local_sl = pg.santa_level;
        local_su = pg.santa_levels_unlocked;
        local_el = pg.ebuc_level;
        local_eu = pg.ebuc_levels_unlocked;
        local_cups = pg.cups;
        local_candies = pg.candies;
        local_lv = pg.level;
        local_lu = pg.levels_unlocked;
        local_bp = pg.bp_level;
        local_bpx = pg.bp_xp;
        local_wheel_spins = pg.wheel_spins;
        local_wheel_wins = pg.wheel_wins;
        local_ol = pg.ordinary_level;
        local_ou = pg.ordinary_levels_unlocked;
        local_sk = pg.azum_skin;
        for (int ri = 0; ri < 8; ri++) {
            local_ranks[ri] = pg.rank_xp[ri];
            if (pg.rank_xp[ri] > 0) local_rank_progress = 1;
        }
    }
    pg_unlock();
    apply_user_json(resp);
    if (!had)
        return 0;
    /* apply_user_json merged Rank XP by maximum. Flag a cloud push when this
     * device had a higher counter, including profiles whose only progress is Rank. */
    if (local_ranks[0] > num_int(resp, "rank0", 0) || local_ranks[1] > num_int(resp, "rank1", 0) ||
        local_ranks[2] > num_int(resp, "rank2", 0) || local_ranks[3] > num_int(resp, "rank3", 0) ||
        local_ranks[4] > num_int(resp, "rank4", 0) || local_ranks[6] > num_int(resp, "rank6", 0) ||
        local_ranks[7] > num_int(resp, "rank7", 0))
        restored = 1;
    /* Do not overwrite cloud profile from an empty local state. */
    int local_has_progress = local_cups > 0 || local_candies > 0 || local_azum || local_santa || local_ebuc ||
                             local_astra || local_cc || local_iz || local_cls != 0 || local_bp > 0 || local_bpx > 0 ||
                             local_lv > 0 || local_lu > 0 || local_ol > 0 || local_ou > 0 || local_al > 0 ||
                             local_au > 0 || local_sl > 0 || local_su > 0 || local_el > 0 || local_eu > 0 ||
                             local_atl > 0 || local_atu > 0 || local_ccl > 0 || local_ccu > 0 || local_izl > 0 ||
                             local_izu > 0 || local_sk != 0 || local_wheel_spins > 0 || local_wheel_wins > 0 ||
                             local_rank_progress;
    if (!local_has_progress) {
        cloud_dirty_set(0);
        return 0;
    }
    int cloud_azum, cloud_santa, cloud_ebuc, cloud_astra, cloud_cc, cloud_iz;
    pg_lock();
    cloud_azum = pg.azum;
    cloud_santa = pg.santa;
    cloud_ebuc = pg.ebuc;
    cloud_astra = pg.astra;
    cloud_cc = pg.codecracker;
    cloud_iz = pg.izum;

    if (dirty) {
        /* Keep the higher cup count between local and cloud. */
        if (local_cups > pg.cups) {
            pg.cups = local_cups;
            restored = 1;
        }
        if (pg.candies != local_candies) {
            pg.candies = local_candies;
            restored = 1;
        }
    }
    if (local_ol > pg.ordinary_level) {
        pg.ordinary_level = local_ol;
        restored = 1;
    }
    if (local_ou > pg.ordinary_levels_unlocked) {
        pg.ordinary_levels_unlocked = local_ou;
        restored = 1;
    }
    if (local_bp > pg.bp_level) {
        pg.bp_level = local_bp;
        restored = 1;
    }
    if (local_bpx > 0 && local_bpx > cloud_bpx) {
        if (local_bpx > pg.bp_xp)
            pg.bp_xp = local_bpx;
        restored = 1;
    }
    if ((dirty || cloud_wheel_spins < 0 || cloud_wheel_wins < 0) &&
        (pg.wheel_spins != local_wheel_spins || pg.wheel_wins != local_wheel_wins)) {
        pg.wheel_spins = local_wheel_spins;
        pg.wheel_wins = local_wheel_wins;
        restored = 1;
    }
    {
        int merged_sk = (pg.azum_skin | (local_sk & (95 | 512 | 1024))) & SKIN_FLAGS_MAX;
        if (dirty) {
            merged_sk = (merged_sk & ~(32 | 64 | 512 | 1024)) | (local_sk & (32 | 64 | 512 | 1024));
        }
        if (merged_sk != pg.azum_skin) {
            pg.azum_skin = merged_sk;
            restored = 1;
        }
    }
    if (local_azum == 1 && pg.azum == 0) {
        pg.azum = 1;
        restored = 1;
    }
    if (local_santa == 1 && pg.santa == 0) {
        pg.santa = 1;
        restored = 1;
    }
    if (local_ebuc == 1 && pg.ebuc == 0) {
        pg.ebuc = 1;
        restored = 1;
    }
    if (local_al > pg.azum_level) {
        pg.azum_level = local_al;
        restored = 1;
    }
    if (local_au > pg.azum_levels_unlocked) {
        pg.azum_levels_unlocked = local_au;
        restored = 1;
    }
    if (local_sl > pg.santa_level) {
        pg.santa_level = local_sl;
        restored = 1;
    }
    if (local_su > pg.santa_levels_unlocked) {
        pg.santa_levels_unlocked = local_su;
        restored = 1;
    }
    if (local_el > pg.ebuc_level) {
        pg.ebuc_level = local_el;
        restored = 1;
    }
    if (local_eu > pg.ebuc_levels_unlocked) {
        pg.ebuc_levels_unlocked = local_eu;
        restored = 1;
    }
    if (local_astra == 1 && pg.astra == 0) {
        pg.astra = 1;
        restored = 1;
    }
    if (local_atl > pg.astra_level) {
        pg.astra_level = local_atl;
        restored = 1;
    }
    if (local_atu > pg.astra_levels_unlocked) {
        pg.astra_levels_unlocked = local_atu;
        restored = 1;
    }
    if (codecracker_merge_local(local_cc, local_ccl, local_ccu) == 1) {
        restored = 1;
    }
    if (izum_merge_local(local_iz, local_izl, local_izu) == 1) {
        restored = 1;
    }

    if ((local_cls > 0 && local_cls <= 4) || local_cls == 6 || local_cls == 7) {
        int local_owned = 0, was_in_cloud = 0;
        if (local_cls == 1) {
            local_owned = local_azum;
            was_in_cloud = cloud_azum;
        } else if (local_cls == 2) {
            local_owned = local_santa;
            was_in_cloud = cloud_santa;
        } else if (local_cls == 4) {
            local_owned = local_astra;
            was_in_cloud = cloud_astra;
        } else if (local_cls == 6) {
            local_owned = local_cc;
            was_in_cloud = cloud_cc;
        } else if (local_cls == 7) {
            local_owned = local_iz;
            was_in_cloud = cloud_iz;
        } else {
            local_owned = local_ebuc;
            was_in_cloud = cloud_ebuc;
        }
        if (local_owned && !was_in_cloud && pg.cls != local_cls) {
            pg.cls = local_cls;
            restored = 1;
        } else if (dirty && local_owned && pg.cls != local_cls) {
            pg.cls = local_cls;
            restored = 1;
        }
    } else if (dirty && local_cls == 0 && pg.cls != 0) {
        pg.cls = 0;
        restored = 1;
    }

    if (pg.cls == 0) {
        pg.level = pg.ordinary_level;
        pg.levels_unlocked = pg.ordinary_levels_unlocked;
    } else if (pg.cls == 6) {
        pg.level = pg.codecracker_level;
        pg.levels_unlocked = pg.codecracker_levels_unlocked;
    } else if (pg.cls == 7) {
        pg.level = pg.izum_level;
        pg.levels_unlocked = pg.izum_levels_unlocked;
    } else if (pg.cls == 1) {
        pg.level = pg.azum_level;
        pg.levels_unlocked = pg.azum_levels_unlocked;
    } else if (pg.cls == 2) {
        pg.level = pg.santa_level;
        pg.levels_unlocked = pg.santa_levels_unlocked;
    } else if (pg.cls == 4) {
        pg.level = pg.astra_level;
        pg.levels_unlocked = pg.astra_levels_unlocked;
    } else {
        pg.level = pg.ebuc_level;
        pg.levels_unlocked = pg.ebuc_levels_unlocked;
    }
    int cups = pg.cups, candies = pg.candies, cls = pg.cls;
    int azum = pg.azum, santa = pg.santa, ebuc = pg.ebuc, lv = pg.level, lu = pg.levels_unlocked;
    int at = pg.astra, atl = pg.astra_level, atu = pg.astra_levels_unlocked;
    int cc = pg.codecracker, ccl = pg.codecracker_level, ccu = pg.codecracker_levels_unlocked;
    int iz = pg.izum, izl = pg.izum_level, izu = pg.izum_levels_unlocked;
    int ol = pg.ordinary_level, ou = pg.ordinary_levels_unlocked;
    int al = pg.azum_level, au = pg.azum_levels_unlocked;
    int sl = pg.santa_level, su = pg.santa_levels_unlocked;
    int el = pg.ebuc_level, eul = pg.ebuc_levels_unlocked;
    int bp = pg.bp_level, sk = pg.azum_skin;
    int ws = pg.wheel_spins, ww = pg.wheel_wins;
    pg_unlock();
    if (restored) {
        pending_cls = cls;
        pending_level = lv;
        pending_skin = SKIN_OF_CLASS(sk, cls);
        progress_write(cups, candies, cls, azum, santa, ebuc, lv, lu, ol, ou, al, au, sl, su, el, eul, bp, sk, at, atl,
                       atu, (int)net_load_bp_xp(), ccl, ccu, cc, ws, ww, izl, izu, iz);
        LOG("restored locally bought progress over cloud (azum=%d santa=%d ebuc=%d astra=%d codecracker=%d izum=%d cls=%d)",
            azum, santa, ebuc, at, cc, iz, cls);
        return 1;
    }

    if (cloud_dirty_get()) {
        LOG("cloud profile marked stale on device - pushing local progress");
        return 1;
    }
    return 0;
}
