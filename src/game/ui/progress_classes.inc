/* Per-class ownership, level progress, flash sale pricing, and shop scrolling. */
static double class_level_of(double cls) { return arr_get(class_level_tbl, cls); }

/* Rank is cosmetic progression, separate from the combat-affecting level.
 * A completed battle grants 2 hidden XP; 6 XP (three battles) grants a Rank. */
static double class_rank_of(double cls) {
    return clamp(floor(net_load_class_rank_xp(cls) / 6), 0, 100);
}

static void show_rank_toast(double cls, double rank) {
    rank_toast_class = cls;
    rank_toast_value = rank;
    rank_toast_t = ACH_TOAST_DURATION;
}

static void award_class_rank_xp(double cls) {
    double old_rank;
    double xp;
    double new_rank;
    if (cls != CLASS_ORDINARY && cls != CLASS_AZUM && cls != CLASS_SANTA && cls != CLASS_EBUC &&
        cls != CLASS_ASTRA && cls != CLASS_CODECRACKER && cls != CLASS_IZUM) return;
    old_rank = class_rank_of(cls);
    xp = clamp(net_load_class_rank_xp(cls) + 2, 0, 600);
    net_save_class_rank_xp(cls, xp);
    new_rank = clamp(floor(xp / 6), 0, 100);
    if (new_rank > old_rank) {
        show_rank_toast(cls, new_rank);
    }
}

static double class_unlocked_of(double cls) { return arr_get(class_unlocked_tbl, cls); }

static double class_id_valid(double cls) {
    return cls == CLASS_ORDINARY || cls == CLASS_AZUM || cls == CLASS_SANTA || cls == CLASS_EBUC ||
           cls == CLASS_ASTRA || cls == CLASS_CODECRACKER || cls == CLASS_IZUM;
}

static double class_owned_of(double cls) {
    if (cls == CLASS_ORDINARY) {
        return 1;
    }
    return arr_get(class_owned_tbl, cls) == 1 ? 1 : 0;
}

static void set_class_owned(double cls, double owned) {
    arr_set(class_owned_tbl, cls, owned == 1 ? 1 : 0);
}

static void set_class_progress(double cls, double lv, double un) {
    arr_set(class_level_tbl, cls, lv);
    arr_set(class_unlocked_tbl, cls, un);
}

/* Apply 10% shop discount while live Firebase FlashSale flag is active. */
#define FLASH_SALE_FRACTION 0.10

static void update_flash_sale(void) {
    double active = net_flags_reachable() == 1 ? net_flash_sale() : 0;
    if (active != flash_sale_active) {
        ds_log("flash sale %s (Firebase FlashSale read)", active == 1 ? "ON: all prices -10%" : "off");
    }
    flash_sale_active = active;
}

static double flash_sale_price(double cost) {
    if (flash_sale_active == 1 && cost > 0) {
        return floor(cost * (1 - FLASH_SALE_FRACTION) + 0.5);
    }
    return cost;
}

static double class_base_cost_of(double cls) {
    if (cls == CLASS_AZUM) {
        return azum_cost;
    }
    if (cls == CLASS_ASTRA) {
        return astra_cost;
    }
    if (cls == CLASS_SANTA) {
        return santa_candy_cost;
    }
    if (cls == CLASS_EBUC) {
        return ebuc_cost;
    }
    if (cls == CLASS_CODECRACKER) {
        return codecracker_cost;
    }
    if (cls == CLASS_IZUM) {
        return izum_cost;
    }
    return 0;
}

/* Izum's marquee number changes with every wall-clock second while retaining
 * a fixed, honest transaction price.  73 is coprime to 900, so consecutive
 * seconds never repeat the same three-digit display. */
static double izum_display_cost(void) {
    long second = ds_wall_clock();
    long value = 100 + ((second * 73 + 431) % 900);
    if (value < 100) value = value + 900;
    return (double)value;
}

static double class_cost_of(double cls) {
    if (cls == CLASS_IZUM) return izum_cost;
    return flash_sale_price(class_base_cost_of(cls));
}

static double class_display_cost_of(double cls) {
    return cls == CLASS_IZUM ? izum_display_cost() : class_cost_of(cls);
}

static double class_pays_candies(double cls) {
    if (cls == CLASS_SANTA) {
        return 1;
    }
    return 0;
}

static const char *class_currency_of(double cls) {
    if (class_pays_candies(cls) == 1) {
        return tr_candies_unit();
    }
    return tr_cups_unit();
}

static const char *class_name_of(double cls) {
    if (cls == CLASS_AZUM) {
        return tr_class_azum();
    }
    if (cls == CLASS_ASTRA) {
        return tr_class_astra();
    }
    if (cls == CLASS_SANTA) {
        return tr_class_santa();
    }
    if (cls == CLASS_EBUC) {
        return tr_class_ebuc();
    }
    if (cls == CLASS_CODECRACKER) {
        return tr_class_codecracker();
    }
    if (cls == CLASS_IZUM) {
        return tr_class_izum();
    }
    return tr_class_ordinary();
}

static const char *class_desc_of(double cls) {
    if (cls == CLASS_AZUM) {
        return tr_class_azum_desc();
    }
    if (cls == CLASS_ASTRA) {
        return tr_class_astra_desc();
    }
    if (cls == CLASS_SANTA) {
        return tr_class_santa_desc();
    }
    if (cls == CLASS_EBUC) {
        return tr_class_ebuc_desc();
    }
    if (cls == CLASS_CODECRACKER) {
        return tr_class_codecracker_desc();
    }
    if (cls == CLASS_IZUM) {
        return tr_class_izum_desc();
    }
    return tr_class_ordinary_desc();
}

static const char *class_pick_label(double cls) {
    if (player_class == cls) {
        return tr_class_selected();
    }
    if (class_owned_of(cls) == 0) {
        /* Izum's actual, fixed 999-cup cost is deliberately not exposed by
         * the card.  The numeric marquee remains available for internal UI
         * timing, while players see the requested mystery price. */
        if (cls == CLASS_IZUM) {
            return ds_concat("??? ", class_currency_of(cls));
        }
        return tr_buy_for(class_display_cost_of(cls), class_currency_of(cls));
    }
    return tr_class_pick();
}

static const char *class_msg_text(void) {
    if (class_msg_kind == 1) {
        return tr_class_need_candies();
    }
    return tr_class_need_cups();
}

static double meme_skin_user(void) {
    return meme_skin_nick(net_login_nick());
}

/* The personal joke skin is listed only for its two permitted accounts. */
static double skin_count_for(double cls) {
    if (class_has_skins(cls) != 1) return 2;
    if (cls == CLASS_AZUM) return meme_skin_user() == 1 ? 3 : 2;
    if (cls == CLASS_ASTRA || cls == CLASS_ORDINARY) return 3;
    return 2;
}

/* Skin cards are dense UI indexes; preserve stable network IDs such as
 * Azum's Meme skin (3) while omitting the removed Arctic Azum slot (2). */
static double skin_at_index(double cls, double index) {
    if (cls == CLASS_AZUM && index == 2 && meme_skin_user() == 1) {
        return SKIN_MEME;
    }
    return index;
}

static double skin_is_active(double cls, double skin) {
    return (cls == CLASS_AZUM && skin == SKIN_ZOMBIE) || (cls == CLASS_EBUC && skin == SKIN_SPECIAL) ? 1 : 0;
}

static double class_skin_of(double cls) {
    if (cls == CLASS_EBUC) {
        return ebuc_skin;
    }
    if (cls == CLASS_AZUM) {
        if (meme_skin_selected == 1 && meme_skin_user() == 1) return SKIN_MEME;
        return azum_skin;
    }
    if (cls == CLASS_ASTRA) {
        return astra_skin;
    }
    if (cls == CLASS_SANTA) {
        return santa_skin;
    }
    if (cls == CLASS_ORDINARY) {
        return ordinary_gold_skin;
    }
    return SKIN_NORMAL;
}

static double current_skin(void) { return class_skin_of(player_class); }

static double skin_unlocked_for(double cls, double skin) {
    if (skin == SKIN_NORMAL) {
        return 1;
    }
    if (cls == CLASS_AZUM && skin == SKIN_MEME) {
        return meme_skin_user();
    }
    if (cls == CLASS_EBUC && skin == SKIN_SPECIAL) {
        return ebuc_elf_owned == 1 ? 1 : 0;
    }
    if (cls == CLASS_ORDINARY && skin == SKIN_GARLAND) {
        return ordinary_garland_owned == 1 ? 1 : 0;
    }
    if (cls == CLASS_ASTRA && skin == SKIN_ASTRA_ARCTIC) {
        return astra_arctic_owned == 1 ? 1 : 0;
    }
    if (cls == CLASS_AZUM && skin == SKIN_ZOMBIE && has_achievement(ACH_LEGENDS) == 1) {
        return 1;
    }
    if (cls == CLASS_ASTRA && class_owned_of(CLASS_ASTRA) == 1) {
        return 1;
    }
    if (cls == CLASS_SANTA && skin == SKIN_SPECIAL && bp_claimed >= 12) {
        return 1;
    }
    if (cls == CLASS_ORDINARY && skin == SKIN_SPECIAL && ordinary_gold_owned == 1) {
        return 1;
    }
    return 0;
}

static double skin_unlocked(double skin) { return skin_unlocked_for(player_class, skin); }

static const char *skin_name_for(double cls, double skin) {
    if (cls == CLASS_AZUM && skin == SKIN_MEME) {
        return language == 1 ? "Мемный" : "Meme";
    }
    if (cls == CLASS_ASTRA && skin == SKIN_ASTRA_ARCTIC) {
        /* The class card already says Astra, so the skin label stays one word. */
        return language == 1 ? "Арктическая" : "Arctic";
    }
    if (cls == CLASS_ORDINARY && skin == SKIN_GARLAND) {
        return language == 1 ? "Гирлянда" : "Garland";
    }
    if (skin != SKIN_SPECIAL ||
        (cls != CLASS_EBUC && cls != CLASS_AZUM && cls != CLASS_ASTRA && cls != CLASS_SANTA &&
         cls != CLASS_ORDINARY)) {
        return tr_skin_normal();
    }
    if (cls == CLASS_SANTA) {
        return language == 1 ? "Арктический" : "Arctic";
    }
    if (cls == CLASS_ASTRA) {
        return tr_skin_astra();
    }
    if (cls == CLASS_ORDINARY) {
        return language == 1 ? "Тыква" : "Pumpkin";
    }
    if (cls == CLASS_EBUC) {
        return tr_skin_elf();
    }
    return tr_skin_zombie();
}

static const char *skin_name_of(double skin) { return skin_name_for(player_class, skin); }

static const char *skin_hint_for(double cls, double skin) {
    if (cls == CLASS_AZUM && skin == SKIN_MEME) {
        return language == 1 ? "Личный шуточный скин" : "Personal joke skin";
    }
    if (cls == CLASS_ORDINARY && skin == SKIN_GARLAND) {
        return language == 1 ? "Награда 5-го уровня Баттл-пасса" : "Battle Pass tier 5 reward";
    }
    if (cls == CLASS_ORDINARY) {
        return language == 1 ? "Эксклюзивный скин" : "Exclusive skin";
    }
    if (cls == CLASS_EBUC) {
        return language == 1 ? "Награда 3-го уровня Баттл-пасса" : "Battle Pass tier 3 reward";
    }
    if (cls == CLASS_ASTRA && skin == SKIN_ASTRA_ARCTIC) {
        return language == 1 ? "Награда 8-го уровня Баттл-пасса" : "Battle Pass tier 8 reward";
    }
    if (cls == CLASS_ASTRA) {
        return tr_skin_astra_hint();
    }
    if (cls == CLASS_SANTA) {
        return language == 1 ? "Награда 12-го уровня Баттл-пасса" : "Battle Pass tier 12 reward";
    }
    return tr_skin_legends_hint();
}

static void pick_skin(double index) {
    if (index < 0 || index >= skin_count_for(player_class)) {
        return;
    }
    double skin = skin_at_index(player_class, index);
    if (class_has_skins(player_class) == 0) {
        return;
    }
    if (skin_unlocked(skin) == 0) {
        skin_msg_t = msg_time;
        return;
    }
    if (player_class == CLASS_AZUM && skin == SKIN_MEME) {
        meme_skin_selected = 1;
        save_progress();
        return;
    }
    if (player_class == CLASS_AZUM) {
        meme_skin_selected = 0;
    }
    if (player_class == CLASS_EBUC) {
        ebuc_skin = skin;
    } else if (player_class == CLASS_ASTRA) {
        astra_skin = skin;
    } else if (player_class == CLASS_SANTA) {
        santa_skin = skin;
    } else if (player_class == CLASS_ORDINARY) {
        ordinary_gold_skin = skin;
        if (skin != SKIN_GARLAND) {
            ordinary_gold_owned = 1;
        }
    } else {
        azum_skin = skin;
    }
    save_progress();
}

static double class_visible(double cls) {
    if (cls != CLASS_SANTA) return 1;
    /* Keep previously owned Santa playable; new availability follows Christmas. */
    return class_owned_of(CLASS_SANTA) == 1 || bpass_allowed() == 1 ? 1 : 0;
}

static double class_at_order(double i) {
    if (i == 2) {
        return CLASS_EBUC;
    }
    if (i == 3) {
        return CLASS_SANTA;
    }
    if (i == 4) {
        return CLASS_ASTRA;
    }
    if (i == 5) {
        return CLASS_CODECRACKER;
    }
    if (i == 6) {
        return CLASS_IZUM;
    }
    return i;
}

static double classes_visible_count(void) {
    double n = 0;
    double i = 0;
    while (i < class_count) {
        double cls = class_at_order(i);
        if (class_visible(cls) == 1) {
            n = n + 1;
        }
        i = i + 1;
    }
    return n;
}

static double classes_page_size(void) {
    double available = screen_w - 2 * screen_margin;
    /* Keep at least one card beyond the viewport whenever the list has more
     * than one item: class browsing is always a horizontal scroll strip. */
    double visible = classes_visible_count();
    double max_page = visible > 1 ? visible - 1 : 1;
    return clamp(floor((available + class_gap) / (class_card_min_w + class_gap)), 1, max_page);
}

/* Horizontal shop strip width and scroll limits. */
static double classes_viewport_w(void) { return screen_w - 2 * screen_margin; }

static double classes_strip_w(void) {
    double n = classes_visible_count();
    if (n <= 0) {
        return 0;
    }
    return classes_card_w() * n + class_gap * (n - 1);
}

static double classes_scroll_max(void) {
    double extra = classes_strip_w() - classes_viewport_w();
    return extra > 0 ? extra : 0;
}

static double classes_scroll_needed(void) { return classes_scroll_max() > 0 ? 1 : 0; }

static void classes_scroll_clamp(void) {
    if (classes_scroll < 0) {
        classes_scroll = 0;
    } else if (classes_scroll > classes_scroll_max()) {
        classes_scroll = classes_scroll_max();
    }
}

static double classes_row_x(void) {
    classes_scroll_clamp();
    if (classes_scroll_needed() == 0) {
        return center_x(classes_strip_w());
    }
    return screen_margin - classes_scroll;
}

static void classes_scroll_by(double dx) {
    classes_scroll = classes_scroll + dx;
    classes_scroll_clamp();
}

static double visible_class_at(double vi) {
    double n = 0;
    double i = 0;
    while (i < class_count) {
        double cls = class_at_order(i);
        if (class_visible(cls) == 1) {
            if (n == vi) {
                return cls;
            }
            n = n + 1;
        }
        i = i + 1;
    }
    return CLASS_ORDINARY;
}

static double level_cost(double n) { return flash_sale_price(level_base_cost + (n - 1) * level_cost_step); }

static void sync_selected_class(void) {
    player_level = class_level_of(player_class);
    levels_unlocked = class_unlocked_of(player_class);
}

static void select_level(double cls, double n) {
    set_class_progress(cls, n, class_unlocked_of(cls));
    if (cls == player_class) {
        sync_selected_class();
    }
    save_progress();
}

static double balance_can_pay(double bal, double cost) {
    if (cost != cost || cost <= 0 || bal != bal || bal < 0) {
        return 0;
    }
    return floor(bal + 1e-9) >= cost ? 1 : 0;
}

static double buy_level(double cls, double n) {
    double cost = level_cost(n);
    if (cups != cups || cups < 0) {
        cups = 0;
    }
        /* Admin cups are never taken: the level opens for free. */
    double free_buy = admin_playing() == 1;
    if (free_buy == 0 && balance_can_pay(cups, cost) == 0) {
        level_msg_kind = 0;
        level_msg_t = msg_time;
        return 0;
    }
    if (free_buy == 0) {
        cups = cups - cost;
        if (cups < 0) cups = 0;
    }
    set_class_progress(cls, n, n);
    if (cls == player_class) {
        sync_selected_class();
    }
    level_msg_t = 0;
    save_progress();
    return 1;
}

static void level_action(double cls, double n) {
    if (n < 1 || n > max_level) {
        return;
    }
    if (class_owned_of(cls) == 0) {
        class_msg_kind = 0;
        class_msg_t = msg_time;
        return;
    }
    double un = class_unlocked_of(cls);
    if (n <= un) {
        select_level(cls, n);
        return;
    }
    if (n == un + 1) {
        buy_level(cls, n);
        return;
    }
    level_msg_kind = 1;
    level_msg_t = msg_time;
}

static const char *level_status_of(double cls, double n) {
    if (n <= class_unlocked_of(cls)) {
        return tr_level_status_open();
    }
    if (n == class_unlocked_of(cls) + 1) {
        return tr_level_unlock_cost(level_cost(n));
    }
    return tr_level_status_locked();
}

static const char *level_msg_text(void) {
    if (level_msg_kind == 1) {
        return tr_level_locked();
    }
    return tr_level_need_cups();
}

static void select_class(double cls) {
    if (class_id_valid(cls) == 0 || class_visible(cls) == 0 || class_owned_of(cls) == 0) {
        return;
    }
    player_class = cls;
    sync_selected_class();
    save_progress();
}

static void pick_class(double cls) {
    if (class_id_valid(cls) == 0 || class_visible(cls) == 0) {
        return;
    }
    if (cls == CLASS_SANTA && class_owned_of(cls) == 0 && admin_playing() == 0) {
        return;
    }
    if (class_owned_of(cls) == 1) {
        select_class(cls);
        return;
    }
    double cost = class_cost_of(cls);
    if (cups != cups || cups < 0) cups = 0;
    if (candies != candies || candies < 0) candies = 0;
    class_msg_kind = class_pays_candies(cls);
    if (class_pays_candies(cls) == 1) {
        if (balance_can_pay(candies, cost) == 0) {
            class_msg_t = msg_time;
            return;
        }
        candies = candies - cost;
        if (candies < 0) candies = 0;
    } else if (admin_playing() == 1) {
                /* Admin cups are never taken: the class is free. */
    } else {
        if (balance_can_pay(cups, cost) == 0) {
            class_msg_t = msg_time;
            return;
        }
        cups = cups - cost;
        if (cups < 0) cups = 0;
    }
    set_class_owned(cls, 1);
    select_class(cls);
    ds_log("bought class %g", cls);
}
