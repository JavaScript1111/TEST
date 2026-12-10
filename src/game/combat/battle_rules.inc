#define CUBE_SPEED_MULT 1.32

static FighterSpritePair look_sprite_pair(double look) {
    FighterSpritePair pair = {"", ""};
    if (look == LOOK_AZUM) {
        pair.idle = AZUM_TEX;
        pair.punch = AZUM_PUNCH_TEX;
    } else if (look == LOOK_MEME) {
        pair.idle = AZUM_MEME_TEX;
        pair.punch = AZUM_MEME_PUNCH_TEX;
    } else if (look == LOOK_ZOMBIE) {
        pair.idle = AZUM_ZOMBIE_TEX;
        pair.punch = AZUM_ZOMBIE_PUNCH_TEX;
    } else if (look == LOOK_ASTRA_ARCTIC) {
        pair.idle = ASTRA_ARCTIC_TEX;
        pair.punch = ASTRA_ARCTIC_PUNCH_TEX;
    } else if (look == LOOK_SANTA) {
        pair.idle = SANTA_TEX;
        pair.punch = SANTA_PUNCH_TEX;
    } else if (look == LOOK_SANTA_ARCTIC) {
        pair.idle = SANTA_ARCTIC_TEX;
        pair.punch = SANTA_ARCTIC_PUNCH_TEX;
    } else if (look == LOOK_EBUC) {
        pair.idle = EBUC_TEX;
        pair.punch = EBUC_PUNCH_TEX;
    } else if (look == LOOK_ELF) {
        pair.idle = EBUC_ELF_TEX;
        pair.punch = EBUC_ELF_PUNCH_TEX;
    } else if (look == LOOK_ASTRA) {
        pair.idle = ASTRA_TEX;
        pair.punch = ASTRA_PUNCH_TEX;
    } else if (look == LOOK_ASTRA_BASE) {
        pair.idle = ASTRA_BASE_TEX;
        pair.punch = ASTRA_BASE_PUNCH_TEX;
    } else if (look == LOOK_GOLD) {
        pair.idle = ORDINARY_GOLD_TEX;
        pair.punch = ORDINARY_GOLD_PUNCH_TEX;
    } else if (look == LOOK_ORDINARY_GARLAND) {
        pair.idle = ORDINARY_GARLAND_TEX;
        pair.punch = ORDINARY_GARLAND_PUNCH_TEX;
    } else if (look == LOOK_ORDINARY) {
        pair.idle = ORDINARY_TEX;
        pair.punch = PUNCH_TEX;
    }
    return pair;
}

static const char *look_idle_tex(double look) { return look_sprite_pair(look).idle; }

static const char *look_punch_tex(double look) { return look_sprite_pair(look).punch; }

static const char *look_tex(double look, double punching) {
    if (punching == 2) {
        const char *block_punch = NULL;
        if (look == LOOK_ASTRA_ARCTIC) {
            block_punch = ASTRA_ARCTIC_BLOCK_PUNCH_TEX;
        } else if (look == LOOK_ASTRA) {
            block_punch = ASTRA_XASTRA_BLOCK_PUNCH_TEX;
        } else if (look == LOOK_ASTRA_BASE) {
            block_punch = ASTRA_BLOCK_PUNCH_TEX;
        }
        if (block_punch && tex_ready(block_punch) == 1) {
            return block_punch;
        }
        return look_punch_tex(look);
    }
    if (punching == 1) {
        return look_punch_tex(look);
    }
    return look_idle_tex(look);
}

static double look_ready(double look) {
    if (look == LOOK_NONE) {
        return 0;
    }
    FighterSpritePair pair = look_sprite_pair(look);
    return tex_ready(pair.idle) == 1 && tex_ready(pair.punch) == 1;
}

static double class_is_astra(double cls) { return cls == CLASS_ASTRA; }

static double class_look(double cls, double skin) {
    if (cls == CLASS_AZUM && skin == SKIN_MEME) {
        return LOOK_MEME;
    }
    if (cls == CLASS_ASTRA && skin == SKIN_ASTRA_ARCTIC) {
        return LOOK_ASTRA_ARCTIC;
    }
    if (cls == CLASS_ORDINARY && skin == SKIN_GARLAND) {
        return LOOK_ORDINARY_GARLAND;
    }
    if (skin_is_active(cls, skin) == 1) {
        if (cls == CLASS_EBUC) {
            return LOOK_ELF;
        }
        return LOOK_ZOMBIE;
    }
    if (cls == CLASS_ASTRA && skin == SKIN_SPECIAL) {
        return LOOK_ASTRA;
    }
    if (cls == CLASS_ASTRA) {
        return LOOK_ASTRA_BASE;
    }
    if (cls == CLASS_SANTA && skin == SKIN_SPECIAL) {
        return LOOK_SANTA_ARCTIC;
    }
    if (cls == CLASS_ORDINARY && skin == SKIN_SPECIAL) {
        return LOOK_GOLD;
    }
    if (cls == CLASS_AZUM) {
        return LOOK_AZUM;
    }
    if (cls == CLASS_SANTA) {
        return LOOK_SANTA;
    }
    if (cls == CLASS_EBUC) {
        return LOOK_EBUC;
    }
    if (cls == CLASS_IZUM) {
        return LOOK_ORDINARY;
    }
    return LOOK_ORDINARY;
}

static double card_look(double cls, double skin) {
    double look = class_look(cls, skin);
    if (look_ready(look) == 1) {
        return look;
    }
    return LOOK_NONE;
}

/* Placeholder art is used only on class cards. */
static double class_uses_placeholder_card(double cls) {
    return cls == CLASS_AZUM || cls == CLASS_EBUC || cls == CLASS_ASTRA || cls == CLASS_CODECRACKER ||
           cls == CLASS_IZUM;
}

static const char *class_card_tex(double cls, double skin) {
    if (cls == CLASS_AZUM && skin == SKIN_MEME) {
        return AZUM_MEME_AVATAR_TEX;
    }
    if (cls == CLASS_ORDINARY) {
        return ORDINARY_CARD_TEX;
    }
    if (cls == CLASS_ASTRA && skin == SKIN_ASTRA_ARCTIC) {
        return ASTRA_ARCTIC_CARD_TEX;
    }
    if (cls == CLASS_SANTA) {
        return SANTA_CARD_TEX;
    }
    if (class_uses_placeholder_card(cls) == 1) {
        return PLACEHOLDER_CARD_TEX;
    }
    return "";
}

static double class_card_render_ready(double cls, double skin) { return tex_ready(class_card_tex(cls, skin)); }

static double class_has_super(double cls) {
    if (cls == CLASS_AZUM || cls == CLASS_SANTA || cls == CLASS_EBUC || cls == CLASS_CODECRACKER ||
        cls == CLASS_IZUM || class_is_astra(cls)) {
        return 1;
    }
    return 0;
}

#define PLAYER_DAMAGE_BONUS 1.02
/* Santa reductions apply only to player-owned attacks. */
#define PLAYER_SANTA_PUNCH_MULT 0.80
#define PLAYER_SANTA_POISON_MULT 0.75
#define PLAYER_SANTA_FREEZE_MULT 0.80
#define PLAYER_SANTA_SUPER_DAMAGE_MULT 0.75
#define ORDINARY_ENEMY_HP_BONUS 1.05
#define ORDINARY_ENEMY_DAMAGE_BONUS 1.05

static double class_punch_base_damage_for(double cls, double lv) {
    if (cls == CLASS_AZUM && azum_buff_active == 1) {
        return punch_damage * 1.10;
    }
    if (cls == CLASS_SANTA) {
        return santa_damage;
    }
    if (cls == CLASS_EBUC) {
        return ebuc_damage;
    }
    if (cls == CLASS_ORDINARY && lv >= 1) {
        return punch_damage * (1 + ordinary_damage_bonus);
    }
    return punch_damage;
}

static double class_punch_damage_for(double cls, double lv) {
    double dmg = class_punch_base_damage_for(cls, lv);
    if (cls == CLASS_ORDINARY && lv < 1) {
        return dmg;
    }
    if (cls == CLASS_SANTA) {
        return dmg * PLAYER_DAMAGE_BONUS * PLAYER_SANTA_PUNCH_MULT;
    }
    return dmg * PLAYER_DAMAGE_BONUS;
}

static double player_damage_bonus(double dmg) { return dmg * PLAYER_DAMAGE_BONUS; }

static double round_hp_mult(void) { return 1.0; }

static double class_base_hp_for(double cls) {
    if (cls == CLASS_CODECRACKER) {
        return codecracker_hp;
    }
    if (cls == CLASS_EBUC) {
        return ebuc_hp;
    }
    if (cls == CLASS_AZUM) {
        return azum_hp * (azum_buff_active == 1 ? 1.10 : 1);
    }
    if (class_is_astra(cls)) {
        return astra_hp;
    }
    return 20;
}

/* Azum's fragile player build has half the class health. Keep the class base
 * unchanged: Solo bots and all enemy-side calculations still receive the
 * full Azum pool. Second Life restores player->max_hp, so both player lives
 * use this same reduced maximum. */
#define PLAYER_AZUM_HP_FACTOR 0.50
static double player_max_hp_for(double cls) {
    double hp = class_base_hp_for(cls) * round_hp_mult();
    return cls == CLASS_AZUM ? hp * PLAYER_AZUM_HP_FACTOR : hp;
}

static const double codecracker_lv1_damage_bonus = 0.10;
static const double codecracker_lv2_cd_bonus = 0.25;
static const double codecracker_lv3_absorb_bonus = 0.10;

static double codecracker_bite_damage(double lv) {
    double d = codecracker_touch_damage;
    if (lv >= 1) {
        d = d * (1 + codecracker_lv1_damage_bonus);
    }
    return player_damage_bonus(d);
}

static double enemy_codecracker_bite_damage(void) { return enemy_codecracker_touch_damage; }

static double codecracker_super_cd_for(double lv) {
    double cd = codecracker_super_cd;
    if (lv >= 2) {
        cd = cd * (1 - codecracker_lv2_cd_bonus);
    }
    return cd;
}

static double codecracker_absorb_for(double lv) {
    double a = codecracker_super_absorb;
    if (lv >= 3) {
        a = a + codecracker_lv3_absorb_bonus;
    }
    return a;
}

static double ebuc_station_hp_for(double lv) {
    double h = ebuc_station_hp;
    if (lv >= 1) {
        h = h + ebuc_station_hp_bonus * 2;
    }
    return h;
}

static double ebuc_universe_damage_for(double lv) {
    double d = ebuc_universe_damage;
    if (lv >= 3) {
        d = d + ebuc_universe_damage_bonus;
    }
    return d;
}

static double santa_poison_time_for(double lv) {
    (void)lv;
    return santa_poison_time;
}

static double santa_poison_damage_for(double lv) {
    double d = santa_poison_dps;
    if (lv >= 1) {
        d = d + santa_poison_damage_bonus;
    }
    if (lv >= 2) {
        d = d + santa_poison_damage_bonus;
    }
    return d;
}

static double santa_freeze_time_for(double lv) {
    double t = super_freeze;
    if (lv >= 3) {
        t = t + santa_freeze_time_bonus;
    }
    return t * santa_stun_scale;
}

static double player_santa_poison_damage_for(double lv) {
    return santa_poison_damage_for(lv) * PLAYER_SANTA_POISON_MULT;
}

static double player_santa_freeze_time_for(double lv) {
    return santa_freeze_time_for(lv) * PLAYER_SANTA_FREEZE_MULT;
}

static double player_santa_super_damage(void) {
    return santa_super_damage * PLAYER_SANTA_SUPER_DAMAGE_MULT;
}

static double azum_dash_damage_for(void) {
    return player_damage_bonus(azum_dash_damage * (azum_buff_active == 1 ? 1.10 : 1));
}

#define ENEMY_OTHER_DAMAGE_MULT 1.00

static double enemy_damage_mult_for(double cls) {
    if (cls == CLASS_ORDINARY) {
        return ORDINARY_ENEMY_DAMAGE_BONUS;
    }
    return ENEMY_OTHER_DAMAGE_MULT;
}

static double enemy_class_punch_damage_for(double cls, double lv) {
    return class_punch_base_damage_for(cls, lv) * enemy_damage_mult_for(cls);
}

static double enemy_azum_dash_damage_for(void) {
    return enemy_dash_damage * (azum_buff_active == 1 ? 1.10 : 1);
}

static double player_astra_strike_damage_for(double lv) { return player_damage_bonus(astra_strike_damage_for(lv)); }

static double enemy_astra_strike_damage_for(double lv) {
    return astra_strike_damage_for(lv) * enemy_damage_mult_for(enemy_class);
}

static double owned_summon_damage_for(double cls) {
    return enemy_damage_mult_for(cls);
}

static void update_azum_buff(void) {
    double active = net_flags_reachable() == 1 ? net_azum_buff() : 0;
    if (active == azum_buff_active) {
        return;
    }
    double factor = active == 1 ? 1.10 : 1 / 1.10;
    azum_buff_active = active;
    if (player_class == CLASS_AZUM) {
        player->max_hp = player->max_hp * factor;
        player->hp = player->hp * factor;
    }
    if (enemy_class == CLASS_AZUM) {
        enemy->max_hp = enemy->max_hp * factor;
        enemy->hp = enemy->hp * factor;
    }
}
