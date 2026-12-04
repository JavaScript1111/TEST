/* Second, class-specific super actions.  They are deliberately small,
 * direct actions rather than a mode switch hidden above the ultimate pad. */

/* Normal combat pads are 60 px radius, so 51 px is exactly 15% smaller. */
static double battle_super_pad_r(void) { return 51; }

/* Class supers are text-only.  Do not bring back image glyphs on these pads. */
/* Izum can borrow both super actions from every powered class: Azum (Dash,
 * Life), Santa (Snowflake, Back), eBuC (Turret, Ball), Astra (Shield, Strike),
 * and CodeCracker (Over, Cancel). Reroll only changes the borrowed action. */

static const char *izum_borrowed_label(void) {
    if (izum_first_ability == IZUM_BORROW_LIFE) return "Life";
    if (izum_first_ability == IZUM_BORROW_SNOW) return "Snowflake";
    if (izum_first_ability == IZUM_BORROW_BACK) return "Back";
    if (izum_first_ability == IZUM_BORROW_TURRET) return "Turret";
    if (izum_first_ability == IZUM_BORROW_BALL) return "Ball";
    if (izum_first_ability == IZUM_BORROW_SHIELD) return "Shield";
    if (izum_first_ability == IZUM_BORROW_STRIKE) return "Strike";
    if (izum_first_ability == IZUM_BORROW_OVERCLOCK) return "Over";
    if (izum_first_ability == IZUM_BORROW_CANCEL) return "Cancel";
    return "Dash";
}

static const char *super_label_for(double cls, double slot) {
    if (cls == CLASS_IZUM) return slot == 1 ? izum_borrowed_label() : "Reroll";
    if (cls == CLASS_AZUM) {
        return slot == 1 ? "Dash" : "Life";
    }
    if (cls == CLASS_SANTA) {
        return slot == 1 ? "Snowflake" : "Back";
    }
    if (cls == CLASS_EBUC) {
        return slot == 1 ? "Turret" : "Ball";
    }
    if (cls == CLASS_ASTRA) {
        return slot == 1 ? "Shield" : "Strike";
    }
    if (cls == CLASS_CODECRACKER) {
        return slot == 1 ? "Over" : "Cancel";
    }
    return "";
}

static void reset_second_super(void) {
    super2_cd = 0;
    izum_reroll_cd = 0;
    /* A battle opens with a real borrowed ability, not an empty pad. */
    izum_first_ability = rand() % IZUM_BORROW_COUNT;
}

static void tick_second_super(void) {
    super2_cd = tick_down(super2_cd);
    azum_revive_fx_t = tick_down(azum_revive_fx_t);
    izum_reroll_cd = tick_down(izum_reroll_cd);
    if (admin_cheat_nocd() == 1) {
        super2_cd = 0;
        izum_reroll_cd = 0;
    }
}

static double izum_borrowed_shield_active(void) {
    /* Rerolling while the shield is raised must not cancel a shield which was
     * already cast.  Its timer, not the currently displayed label, owns the
     * active effect. */
    return player_class == CLASS_IZUM && astra_parry_t > 0;
}

static void izum_start_life(void) {
    player->hp = player->max_hp;
    revive_prot = fmax(revive_prot, 1.2);
    player_stun = 0;
    player_freeze = 0;
    player_santa_slow = 0;
    ability_snd(GIFT_SOUND);
}

static void izum_start_back_dash(void) {
    quick_dash_dx = -cos(player->angle);
    quick_dash_dy = -sin(player->angle);
    quick_dash_t = quick_dash_time * 0.78;
    quick_dash_boost_t = 0;
    quick_dash_boost_suppressed = 1;
    dash_snd();
}

static void izum_start_overclock(void) {
    codecracker_super_t = codecracker_super_time;
    codecracker_touch_cd_left = 0;
    ability_snd(OVERCLOCK_SOUND);
    ds_log("izum borrowed overclock");
}

static void izum_start_cancel_dash(void) {
    codecracker_super_t = 0;
    quick_dash_dx = cos(player->angle);
    quick_dash_dy = sin(player->angle);
    quick_dash_t = quick_dash_time * 0.62;
    quick_dash_boost_t = 0;
    quick_dash_boost_suppressed = 1;
    dash_snd();
}

static void izum_fire_first_ability(void) {
    /* A borrowed action must not start its cooldown while another movement or
     * grab lock would discard its effect. In particular, CodeCracker's Cancel
     * dash shares the quick-dash movement path with these locked states. */
    if (player_class != CLASS_IZUM || finished != 0 || super_cd > 0 || player_stun > 0 || player_freeze > 0 ||
        player_grabbed() == 1 || quick_dash_t > 0 || dash_active > 0 || player_block == 1 || astra_state != 0 ||
        pthrow_t > 0 || plates_lock_me == 1 || astra_locked() == 1) {
        queued_super = 0;
        return;
    }
    if (punch_left > 0 || punch_cd > 0 || ultimate_visual_busy() == 1) {
        queued_super = 1;
        return;
    }
    queued_super = 0;
    punch_left = 0;
    punch->active = 0;
    punch->hit = 0;
    if (izum_first_ability == IZUM_BORROW_LIFE) {
        izum_start_life();
    } else if (izum_first_ability == IZUM_BORROW_SNOW) {
        ability_snd(GIFT_SOUND);
        start_snowflake_now();
    } else if (izum_first_ability == IZUM_BORROW_BACK) {
        izum_start_back_dash();
    } else if (izum_first_ability == IZUM_BORROW_TURRET) {
        ability_snd(STATION_SOUND);
        place_turret();
    } else if (izum_first_ability == IZUM_BORROW_BALL) {
        if (ball_fire() == 0) {
            return;
        }
    } else if (izum_first_ability == IZUM_BORROW_SHIELD) {
        start_astra_parry_now();
    } else if (izum_first_ability == IZUM_BORROW_STRIKE) {
        start_grab_now();
    } else if (izum_first_ability == IZUM_BORROW_OVERCLOCK) {
        izum_start_overclock();
    } else if (izum_first_ability == IZUM_BORROW_CANCEL) {
        izum_start_cancel_dash();
    } else {
        start_dash_now();
    }
    super_cd = admin_cheat_nocd() == 1 ? 0 : izum_ability_cd_time;
}

static void izum_reroll_first_ability(void) {
    if (player_class != CLASS_IZUM || finished != 0 || izum_reroll_cd > 0 || player_stun > 0 ||
        player_grabbed() == 1) return;
    /* Choose uniformly from the other borrowed kits, so each Reroll actually
     * replaces the first-pad action rather than sometimes looking unchanged. */
    int next = rand() % (IZUM_BORROW_COUNT - 1);
    if (next >= (int)izum_first_ability) next++;
    izum_first_ability = next;
    izum_reroll_cd = admin_cheat_nocd() == 1 ? 0 : izum_reroll_cd_time;
    super2_cd = izum_reroll_cd;
    queued_super = 0;
    ds_log("izum rerolled first ability to %s", izum_borrowed_label());
}

/* A backward escape uses the already collision-safe quick-dash path, but is
 * shorter and has its own cooldown: it is Santa's second super, not the
 * universal quick dash. */
static void start_santa_back_dash(void) {
    if (player_class != CLASS_SANTA || finished != 0 || super2_cd > 0 || quick_dash_t > 0 || player_stun > 0 ||
        player_freeze > 0 || player_grabbed() == 1 || plates_lock_me == 1 || astra_locked() == 1 || player_block == 1) {
        return;
    }
    quick_dash_dx = -cos(player->angle);
    quick_dash_dy = -sin(player->angle);
    quick_dash_t = quick_dash_time * SANTA_BACK_DASH_SCALE;
    quick_dash_boost_t = 0;
    quick_dash_boost_suppressed = 1;
    super2_cd = admin_cheat_nocd() == 1 ? 0 : super_cd_time;
    punch->active = 0;
    punch->hit = 0;
    punch_left = 0;
    queued_punch = 0;
    dash_snd();
}

/* CodeCracker may cut the overclock short in exchange for a compact escape.
 * The full overclock cooldown starts immediately, preventing a free cancel. */
static void codecracker_cancel_overclock_dash(void) {
    if (player_class != CLASS_CODECRACKER || codecracker_super_active() == 0 || finished != 0 || quick_dash_t > 0 ||
        player_stun > 0 || player_freeze > 0 || player_grabbed() == 1 || astra_locked() == 1) {
        return;
    }
    codecracker_super_t = 0;
    super_cd = admin_cheat_nocd() == 1 ? 0 : codecracker_super_cd_for(player_level);
    quick_dash_dx = cos(player->angle);
    quick_dash_dy = sin(player->angle);
    quick_dash_t = quick_dash_time * 0.62;
    quick_dash_boost_t = 0;
    quick_dash_boost_suppressed = 1;
    punch->active = 0;
    punch->hit = 0;
    punch_left = 0;
    queued_punch = 0;
    dash_snd();
}

/* The second pad is always a specific action for the active class.  It never
 * changes the meaning of the first pad, so Astra's shield remains visible
 * while its separate strike becomes available after a successful parry. */
static void fire_super2(void) {
    if (player_class == CLASS_IZUM) {
        izum_reroll_first_ability();
        return;
    }
    if (player_class == CLASS_AZUM) {
        azum_activate_second_life();
        return;
    }
    if (player_class == CLASS_SANTA) {
        start_santa_back_dash();
        return;
    }
    if (player_class == CLASS_EBUC) {
        ball_fire();
        return;
    }
    if (class_is_astra(player_class) == 1) {
        if (astra_state == 0 && astra_grab_ready_t > 0 && player_stun <= 0 && player_grabbed() == 0) {
            start_grab_now();
        }
        return;
    }
    if (player_class == CLASS_CODECRACKER) {
        codecracker_cancel_overclock_dash();
    }
}
