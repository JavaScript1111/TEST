static void enemy_reset_class_state(void) {
    enemy_class = CLASS_ORDINARY;
    enemy_level = 0;
    enemy_skin = SKIN_NORMAL;
    enemy_super_cd = 0;
    enemy_super2_cd = 0;
    enemy_izum_ability = 0;
    enemy_izum_reroll_cd = 0;
    enemy_codecracker_t = 0;
    enemy_codecracker_touch_cd = 0;
    enemy_super_kind = 0;
    enemy_revived = 0;
    enemy_revive_prot = 0;
    enemy_gift->active = 0;
    enemy_gift->t = 0;
    enemy_gift->shot = 0;
    enemy_boom_t = 0;
    enemy_boom_x = 0;
    enemy_boom_y = 0;
    enemy_dash_active = 0;
    enemy_dash_windup_t = 0;
    enemy_dash_t = 0;
    enemy_dash_dx = 0;
    enemy_dash_dy = 0;
    enemy_dash_hit = 0;
    enemy_dash_cd = 0;
    enemy_dash_x0 = 0;
    enemy_dash_y0 = 0;
    enemy_quick_dash_t = 0;
    enemy_santa_back_active = 0; enemy_santa_back_hit = 0;
    enemy_quick_dash_cd = 0;
    enemy_quick_dash_dx = 1;
    enemy_quick_dash_dy = 0;
    enemy_quick_dash_boost_t = 0;
    enemy_quick_dash_boost_suppressed = 0;
    if (enemy != NULL) {
        enemy->pvx = 0;
        enemy->pvy = 0;
        enemy->seen = 0;
        enemy->plan = 0;
        enemy->plan_time = 0;
        enemy->attack_pressure = 0;
        enemy->player_attack_seen = 0;
        enemy->player_attack_age = 0;
        enemy->attack_clock = -1; enemy->attack_interval = 0;
        enemy->attack_samples = 0; enemy->attack_prediction_used = 0;
        enemy->dodge_x = 0;
        enemy->dodge_y = 0;
    }
    enemy_grab_clear();
    egrab_x = 0;
    egrab_y = 0;
    egrab_dx = 1;
    egrab_dy = 0;
    egrab_punch_t = 0;
    egrab_box_a = 0;
    enemy_last_turret_slot = 0;
    enemy_ball_reset();
    arr_clear(enemy_turret_x);
    arr_clear(enemy_turret_y);
    arr_clear(enemy_turret_hp);
    arr_clear(enemy_turret_maxhp);
    arr_clear(enemy_turret_spawn_t);
    arr_clear(enemy_turret_box_a);
    double i = 0;
    while (i < turret_max) {
        arr_push(enemy_turret_x, 0);
        arr_push(enemy_turret_y, 0);
        arr_push(enemy_turret_hp, 0);
        arr_push(enemy_turret_maxhp, 0);
        arr_push(enemy_turret_spawn_t, 0);
        arr_push(enemy_turret_box_a, 0);
        i = i + 1;
    }
}

static double enemy_pick_random_skin(double cls) {
    if (cls == CLASS_CODECRACKER) {
        return SKIN_NORMAL;
    }
    if (rand() % 4 == 0 && skin_valid_for_class(cls, SKIN_SPECIAL) == 1 &&
        look_ready(class_look(cls, SKIN_SPECIAL)) == 1) {
        return SKIN_SPECIAL;
    }
    return SKIN_NORMAL;
}

static void enemy_pick_random_class(void) {
    double roll = rand() % 100;
    double azum_to = enemy_class_azum_chance;
    double ebuc_to = azum_to + enemy_class_ebuc_chance;
    double santa_to = ebuc_to + enemy_class_santa_chance;
    double astra_to = santa_to + enemy_class_astra_chance;
    double codecracker_to = astra_to + enemy_class_codecracker_chance;
    double izum_to = codecracker_to + enemy_class_izum_chance;
    if (roll < azum_to) {
        enemy_class = CLASS_AZUM;
    } else if (roll < ebuc_to) {
        enemy_class = CLASS_EBUC;
    } else if (roll < santa_to) {
        enemy_class = CLASS_SANTA;
    } else if (roll < astra_to) {
        enemy_class = CLASS_ASTRA;
    } else if (roll < codecracker_to) {
        enemy_class = CLASS_CODECRACKER;
    } else if (roll < izum_to) {
        enemy_class = CLASS_IZUM;
    } else {
        enemy_class = CLASS_ORDINARY;
    }
    enemy_skin = enemy_pick_random_skin(enemy_class);
    enemy_codecracker_t = 0;
    enemy_codecracker_touch_cd = 0;
    /* Levels are the same 0..max_level scale used by the player's classes. */
    enemy_level = rand() % ((int)max_level + 1);
    enemy_revived = 0;
    enemy_revive_prot = 0;
    enemy_super_cd = enemy_first_super_min + (rand() % 100) / 100.0 * (enemy_first_super_max - enemy_first_super_min);
    enemy_super2_cd = 1.6;
    enemy_izum_reroll_cd = 0;
    if (enemy_class == CLASS_IZUM) {
        enemy_izum_ability = rand() % IZUM_BORROW_COUNT;
    } else {
        enemy_izum_ability = 0;
    }
    enemy_super_kind = 0;
    enemy_dash_cd = enemy_first_super_min + (rand() % 100) / 100.0 * 2.0;
    enemy_dash_active = 0;
    enemy_dash_windup_t = 0;
    enemy_grab_clear();
    enemy->max_hp = enemy_astra_ability_max_hp_for(enemy_class, astra_ability_of(enemy_class, SKIN_NORMAL));
    if (enemy_class == CLASS_CODECRACKER) {
        enemy->max_hp = enemy_codecracker_hp * round_hp_mult();
    }
    if (enemy_class == CLASS_ORDINARY) {
        enemy->max_hp = enemy->max_hp * ORDINARY_ENEMY_HP_BONUS;
    }
    enemy->hp = enemy->max_hp;
    ds_log("enemy class %g level %g hp %g", enemy_class, enemy_level, enemy->max_hp);
}

static double enemy_izum_reroll(void) {
    if (enemy_class != CLASS_IZUM || finished != 0 || enemy_izum_reroll_cd > 0 || enemy->hp <= 0 ||
        enemy->stun > 0 || enemy->freeze > 0) {
        return 0;
    }
    int next = rand() % (IZUM_BORROW_COUNT - 1);
    if (next >= (int)enemy_izum_ability) {
        next = next + 1;
    }
    enemy_izum_ability = next;
    enemy_izum_reroll_cd = izum_reroll_cd_time;
    ability_snd(enemy_skin == SKIN_SPECIAL ? "void_reroll.wav" : REROLL_SOUND);
    ds_log("enemy Izum reroll -> %g", enemy_izum_ability);
    return 1;
}

static double enemy_apply_damage(double dmg) {
    if (finished != 0) {
        dmg_from_k = 0;
        return 1;
    }
    /* The shared death animation owns the round once it starts: a follow-up
     * strike is presentation only and never removes more health. */
    if (death_active() == 1) {
        dmg_from_k = 0;
        return 1;
    }
    dmg = dmg * weak_hit_damage_mult();
    if (enemy_class == CLASS_SANTA && enemy_santa_back_active && enemy_quick_dash_t > 0) dmg *= 1.10;
    dmg = dmg * admin_cheat_damage_mult();
    if (enemy_revive_prot > 0) {
        dmg_from_k = 0;
        return 0;
    }
    if ((class_is_astra(enemy_class) == 1 || enemy_class == CLASS_IZUM) && egrab_parry_t > 0) {
        dmg_from_k = 0;
        if (dmg > 0) {
            enemy_on_astra_parry_block();
        }
        return 0;
    }
    double impact_sx = dmg_from_k ? dmg_from_x : enemy->x - cos(enemy->angle);
    double impact_sy = dmg_from_k ? dmg_from_y : enemy->y - sin(enemy->angle);
    dmg_from_k = 0;
    if (enemy_class == CLASS_EBUC || enemy_class == CLASS_IZUM) {
        dmg = enemy_shield_absorb(dmg);
    }
    if (dmg > max_hit_damage) {
        dmg = max_hit_damage;
    }
    if (dmg > 0 && death_punch_context == 1) impact_emit(enemy->x, enemy->y, impact_sx, impact_sy, enemy->angle, enemy_scale, player_scale, -1, -2);
    enemy->hp = enemy->hp - dmg;
    if (enemy->hp < 0) {
        enemy->hp = 0;
    }
    if (enemy->hp <= 0) {
        if (enemy_try_revive() == 1) {
            return 0;
        }
        /* Only an ordinary punch triggers the death animation; other kills finish immediately. */
        death_resolve_enemy();
        return 1;
    }
    return 0;
}

static double enemy_apply_damage_at(double dmg, double sx, double sy) {
    dmg_from_x = sx;
    dmg_from_y = sy;
    dmg_from_k = 1;
    return enemy_apply_damage(dmg);
}

/* Enemy Azum cannot auto-revive. */
static double enemy_try_revive(void) { return 0; }

static void enemy_start_snow(void) {
    enemy_gift->x = enemy->x;
    enemy_gift->y = enemy->y;
    enemy_gift->x0 = enemy->x;
    enemy_gift->y0 = enemy->y;
    double d = dist(enemy->x, enemy->y, player->x, player->y);
    double lead = clamp(d / super_speed, 0, 0.35);
    double tx = clamp(player->x + enemy->pvx * lead, player->size, battle_world_w() - player->size);
    double ty = clamp(player->y + enemy->pvy * lead, player->size, battle_world_h() - player->size);
    double a = atan2(ty - enemy->y, tx - enemy->x);
    enemy_gift->dx = cos(a);
    enemy_gift->dy = sin(a);
    enemy_gift->active = 1;
    enemy_gift->t = 0;
    enemy_gift->shot = enemy_gift->shot + 1;
    enemy_gift->pierce = 0;
    ability_snd(SNOWFLAKE_SOUND);
    ds_log("enemy snow thrown");
}

static void enemy_snow_explode(void) {
    enemy_gift->active = 0;
    enemy_boom_x = enemy_gift->x;
    enemy_boom_y = enemy_gift->y;
    enemy_boom_t = boom_time;
    if (circle_hits_player(enemy_boom_x, enemy_boom_y, super_radius) == 1) {
        if (revive_prot <= 0) {
            if (astra_parry_active() == 0) {
                /* Ded Moroz's snowflake is no longer a hard freeze. It applies
                 * only the lighter movement chill, leaving every ability usable. */
                apply_santa_snow_slow(santa_freeze_time_for(enemy_level));
            }
            take_damage_at(santa_super_damage * enemy_damage_mult_for(enemy_class), enemy_boom_x, enemy_boom_y);
        }
    }
}

static void tick_enemy_gift(void) {
    if (enemy_boom_t > 0) {
        enemy_boom_t = tick_down(enemy_boom_t);
    }
    if (enemy_gift->active == 0) {
        return;
    }
    if (finished != 0) {
        enemy_gift->active = 0;
        return;
    }
    if (enemy_gift->t == 0) {
        enemy_gift->x0 = enemy_gift->x;
        enemy_gift->y0 = enemy_gift->y;
    }
    enemy_gift->t = enemy_gift->t + dt;
    double nx, ny;
    double r = snow_radius_for(enemy_gift->shot);
    snow_step_pos(enemy_gift->x0, enemy_gift->y0, enemy_gift->dx, enemy_gift->dy, enemy_gift->t, enemy_gift->shot,
                  &nx, &ny);
    double touched = ice_move_body(&enemy_gift->x, &enemy_gift->y, r, nx, ny);
    snow_chip_player_turrets();
    if (circle_hits_player(enemy_gift->x, enemy_gift->y, r) == 1) {
        touched = 1;
    }
    if (enemy_gift->t > super_range / super_speed) {
        touched = 1;
    }
    if (touched == 1) {
        enemy_snow_explode();
    }
}

static void draw_enemy_gift(void) {
    if (enemy_gift->active == 0) {
        return;
    }
    double sc = snow_scale_for(enemy_gift->shot);
    double hw = 16 * sc;
    double rot = enemy_gift->t * 3;
    tex(enemy_gift->x - hw, enemy_gift->y - hw, SNOWFLAKE_TEX, rot, 0.5 * sc);
}

static void draw_enemy_boom(void) {
    draw_boom_at(enemy_boom_x, enemy_boom_y, enemy_boom_t);
}
