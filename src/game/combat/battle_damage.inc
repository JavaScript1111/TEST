/* A brief red full-screen flash gives the local player hit feedback without
 * restoring fighter tinting or camera shake. */
#define PLAYER_HURT_FLASH_FADE 0.15

/* Return 1 when raised shield faces the incoming damage source. */
static double block_covers(void) {
    if (dmg_from_k == 0) {
        return 1;
    }
    double a = atan2(dmg_from_y - player->y, dmg_from_x - player->x);
    double da = a - player->angle;
    while (da > pi) {
        da = da - 2 * pi;
    }
    while (da < 0 - pi) {
        da = da + 2 * pi;
    }
    return fabs(da) <= block_front_angle;
}

static double take_damage(double dmg) {
    /* The result is final. Delayed event/projectile callbacks may still arrive
     * on the result frame, but must never restart death or alter the dead player. */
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
    /* Incoming online attacks are gated at their named remote source, where
     * the shared slot role is available. Environment and Solo damage continue
     * through this common local mitigation gateway unchanged. */
    if (dodge_invuln > 0 || (player_class == CLASS_RUBY && ruby_stone_t > 0)) { dmg_from_k = 0; return 0; }
    dmg = dmg * weak_hit_damage_mult();
    if (player_class == CLASS_SANTA && santa_back_active && quick_dash_t > 0) dmg *= 1.10;
    if (astra_parry_active() == 1) {
        dmg_from_k = 0;
        if (dmg > 0) {
            astra_on_parry_block();
        }
        return 0;
    }
    /* Ignore damage when admin god mode is active. */
    if (admin_cheat_god() == 1) {
        dmg_from_k = 0;
        return 0;
    }
    /* Record incoming hit before turret shields for flawless-win tracking. */
    if (dmg > 0) {
        player_was_hit = 1;
    }
    double real = dmg;
    /* Reduce frontal damage while blocking. */
    if (player_block == 1 && block_covers() == 1) {
        real = real * block_guard;
        if (dmg > 0) {
            block_success_t = 0.75;
        }
    }
    double impact_sx = dmg_from_k ? dmg_from_x : player->x - cos(player->angle);
    double impact_sy = dmg_from_k ? dmg_from_y : player->y - sin(player->angle);
    dmg_from_k = 0;
    if (codecracker_super_active() == 1) {
        /* Apply CodeCracker's Overclock reduction, including a borrowed cast. */
        real = real * (1 - codecracker_absorb_for(player_level));
    }
    /* Every damage source flows through this one shield hook.  That keeps an
     * ebuC turret from letting a projectile or special attack leak through. */
    real = player_shield_absorb(real);
    if (player_class == CLASS_AZUM && azum_revived >= 1 && player_level >= 1) {
        real = real * (1 - clamp(azum_second_life_damage_reduction, 0, 0.9));
    }
    /* A complete life bar needs more than two oversized hits to disappear. */
    if (real > max_hit_damage) {
        real = max_hit_damage;
    }
    if (real > 0) {
        if (death_punch_context == 1) impact_emit(player->x, player->y, impact_sx, impact_sy, player->angle, player_scale,
                                                       game_state == ST_SOLO || game_state == ST_BOSS ? enemy_scale : player_scale,
                                                       game_state == ST_ONLINE ? (death_punch_remote_slot >= 0 ? (int)death_punch_remote_slot : -3) : -2, -1);
        player_hurt_a = 1;
    }
    player->hp = clamp(player->hp - real, 0, player->max_hp);
    if (player->hp <= 0) {
        player->hp = 0;
        if (try_revive() == 0) {
            /* Only an ordinary punch triggers the death animation; other kills finish immediately. */
            death_resolve_player();
            return 1;
        }
    }
    return 0;
}

/* Apply damage from a directional source position for frontal block checks. */
static double take_damage_at(double dmg, double sx, double sy) {
    dmg_from_x = sx;
    dmg_from_y = sy;
    dmg_from_k = 1;
    return take_damage(dmg);
}

static void heal_after_attack(void) {
    double amount = 0;
    if (player_class == CLASS_AZUM && player_level >= 3) {
        amount = azum_attack_heal;
    } else if (player_class == CLASS_ORDINARY) {
        amount = player_level >= 3 ? ordinary_attack_heal : 0.12;
    }
    if (amount > 0) {
        player->hp = clamp(player->hp + amount, 0, player->max_hp);
    }
}

static void stun_enemy(double t) {
    if (class_is_astra(enemy_class) == 1 && egrab_parry_t > 0) {
        return;
    }
    if (t > enemy->stun) {
        enemy->stun = t;
    }
        /* Clear admin stun flag so combat stun ring renders. */
        cheat_estun_mark = 0;
    if ((enemy->state >= 1 && enemy->state <= 3) || enemy->state == 5) {
        enemy->state = 0;
        enemy->state_time = 0;
        enemy->cooldown = 0.25;
        enemy->think = 0.15;
    }
    enemy_super_kind = 0;
}

static void stun_player(double t) {
    if (astra_parry_active() == 1) {
        return;
    }
    if (t > player_stun) {
        player_stun = t;
    }
}

/* Choose a random landing point inside the arena, preferring one safely
 * separated from all living opponents. */
static void azum_random_teleport(void) {
    double margin = player->size + 20;
    double max_x = battle_world_w() - margin;
    double max_y = battle_world_h() - margin;
    double best_x = clamp(player->x, margin, max_x);
    double best_y = clamp(player->y, margin, max_y);
    double best_gap = -1;
    int attempt = 0;
    while (attempt < 32) {
        double x = margin + (rand() % 10000) / 9999.0 * (max_x - margin);
        double y = margin + (rand() % 10000) / 9999.0 * (max_y - margin);
        double nearest = 1000000;
        if (game_state != ST_ONLINE && enemy != NULL && enemy->hp > 0) {
            nearest = dist(x, y, enemy->x, enemy->y);
        } else if (game_state == ST_ONLINE && net_slot() >= 0) {
            double s = 0;
            while (s < max_players) {
                double base = s * remote_fields;
                if (s != net_slot() && arr_get(remotes, base) > 0 && arr_get(remotes, base + 5) > 0) {
                    double gap = dist(x, y, arr_get(remotes, base + 1), arr_get(remotes, base + 2));
                    if (gap < nearest) {
                        nearest = gap;
                    }
                }
                s = s + 1;
            }
        }
        if (nearest > best_gap) {
            best_gap = nearest;
            best_x = x;
            best_y = y;
        }
        if (nearest >= 220) {
            best_x = x;
            best_y = y;
            attempt = 32;
        } else {
            attempt = attempt + 1;
        }
    }
    player->x = best_x;
    player->y = best_y;
    player_vx = 0;
    player_vy = 0;
    quick_dash_t = 0;
    quick_dash_boost_t = 0;
    dash_active = 0;
    dash_windup_t = 0;
    dash_t = 0;
}

/* Azum's Second Life is an explicit second-super: restore the reduced health
 * bar, escape to a random spot, and leave a resurrection-powder/dust burst. */
static double azum_activate_second_life(void) {
    if (player_class != CLASS_AZUM || player->hp <= 0 || azum_revived >= 1 || finished != 0) {
        return 0;
    }
    azum_revive_from_x = player->x;
    azum_revive_from_y = player->y;
    azum_random_teleport();
    azum_revive_to_x = player->x;
    azum_revive_to_y = player->y;
    azum_revive_fx_t = 0.9;
    double i = 0;
    while (i < 8) {
        dust_spawn(azum_revive_from_x, azum_revive_from_y, 0, 0);
        dust_spawn(azum_revive_to_x, azum_revive_to_y, 0, 0);
        i = i + 1;
    }
    azum_revived = 1;
    player->hp = player->max_hp;
    revive_prot = 1.2;
    player_stun = 0;
    player_freeze = 0;
    player_santa_slow = 0;
    player_poison = 0;
    player_poison_tick = 0;
    player_poison_damage = 0;
    azum_revive_count = azum_revive_count + 1;
    net_save_azum_revives(azum_revive_count);
    ds_log("azum second life (%g/%g)", azum_revive_count, ACH_LEGENDS_NEED);
    if (azum_revive_count >= ACH_LEGENDS_NEED) {
        grant_achievement(ACH_LEGENDS);
    }
    return 1;
}

/* Defeat is final.  The formerly automatic Azum revive is deliberately not
 * called here: Second Life must be pressed before the last HP is lost. */
static double try_revive(void) { return 0; }

static void tick_revive(void) {
    if (revive_prot > 0) {
        revive_prot = revive_prot - dt;
        if (revive_prot < 0) {
            revive_prot = 0;
        }
    }
}

static void tick_hurt_fades(void) {
    player_hurt_a = fade_down_a(player_hurt_a, PLAYER_HURT_FLASH_FADE);
}

static void tick_alert_hold(void) {
    if (finished != 0 && finish_t < alert_hold) {
        finish_t = finish_t + dt;
        if (finish_t > alert_hold) {
            finish_t = alert_hold;
        }
    }
}
