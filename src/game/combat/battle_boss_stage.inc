static void init_boss_stage(void) {
    reset_battle();
    boss_init();
    battle_intro_start();
}

static void update_boss_stage(void) {
    /* The shared death animation owns the frame while it runs: every other
     * combat system stays frozen until the collapse delivers the result. */
    if (death_active() == 1) {
        death_update();
        return;
    }
    if (finished != 0) {
        tick_alert_hold();
        return;
    }
    tick_alert_hold();
    tick_revive();
    tick_freeze();
    tick_player_stun();
    tick_player_poison();
    tick_turrets();
    tick_universe();
    tick_astra();
    tick_hitbox_fades();
    tick_status_fades();
    tick_hurt_fades();
    update_aim();
    if (battle_intro_tick() == 1) {
        battle_intro_hold();
        return;
    }
    if (finished != 0) {
        return;
    }
    if (player->hp <= 0) {
        if (try_revive() == 0) {
            death_resolve_player();
            return;
        }
    }
    move_player();
    codecracker_tick_solo();
    if (finished != 0) {
        return;
    }
    tick_dash_solo_hit();
    tick_dash();
    tick_quick_dash();
    follow_punch();
    ball_tick();
    christmas_tick();
    autoblock_tick();
    ball_fade_tick();
    super_cd = tick_down(super_cd);
    if (admin_cheat_nocd() == 1) {
        super_cd = 0;
    }
    tick_second_super();
    boom_t = tick_down(boom_t);
    punch_left = tick_down(punch_left);
    if (punch->active == 1 && punch->hit == 0 && punch_left <= punch_time + 1e-9) {
        if (enemy_in_punch() == 1) {
            punch->hit = 1;
            if (enemy_revive_prot <= 0) {
                if (player_class == CLASS_SANTA) {
                    if (player_level >= 3) {
                        if (enemy->poison <= 0) {
                            enemy->poison_tick = santa_poison_tick_interval;
                            enemy->poison_damage = player_damage_bonus(player_santa_poison_damage_for(player_level));
                        } else {
                            enemy->poison_damage = enemy->poison_damage + player_damage_bonus(player_santa_poison_damage_for(player_level));
                        }
                        enemy->poison = santa_poison_time_for(player_level);
                    } else {
                        if (enemy->poison <= 0) {
                            enemy->poison_tick = santa_poison_tick_interval;
                        }
                        enemy->poison = santa_poison_time_for(player_level);
                    }
                }
                heal_after_attack();
                double pd = astra_ability_self_damage() * punch_damage_multiplier();
                if (boss_shield_t > 0) {
                    pd = pd * 0.25;
                }
                death_punch_context = 1;
                double hit_dead = enemy_apply_damage_at(pd, player->x, player->y);
                death_punch_context = 0;
                if (hit_dead == 1) {
                    return;
                }
                punch_knockback_enemy(punch->dx, punch->dy, punch_charge_level);
            }
        }
    }
    if (punch->active == 1 && punch_left <= 0) {
        punch->active = 0;
        punch_charge_level = 0;
        punch_lunge_left = 0;
        punch_lunge_total = 0;
    }
    update_dust();
    update_gift();
    flush_queued_action();
    if (finished != 0) {
        return;
    }
    boss_tick();
    if (finished != 0) {
        return;
    }
    separate_fighters(1);
}

static void draw_boss_stage(void) {
    resolve_fighter_looks();
    motion_blur_track();
    draw_arena_background();
    draw_dust();
    draw_player_shadow_layer();
    draw_player_hitbox_layer();
    tick_fighter_blends();
    draw_player_body_layer();
    draw_status_aura(player->x, player->y, player->size, freeze_rgb, freeze_rim, pfreeze_a * death_killer_fade_of(FLOOK_ME));
    draw_status_aura(player->x, player->y, player->size, poison_rgb, poison_rim, ppoison_a * death_killer_fade_of(FLOOK_ME));
    draw_status_aura(player->x, player->y, player->size, stun_rgb, stun_rim, pstun_a * death_killer_fade_of(FLOOK_ME));
    boss_draw();
    double boss_death_alpha = death_fade_of(FLOOK_BOT) * death_killer_fade_of(FLOOK_BOT);
    draw_status_aura(enemy->x, enemy->y, enemy->size, freeze_rgb, freeze_rim, freeze_a * boss_death_alpha);
    draw_status_aura(enemy->x, enemy->y, enemy->size, poison_rgb, poison_rim, poison_a * boss_death_alpha);
    draw_status_aura(enemy->x, enemy->y, enemy->size, stun_rgb, stun_rim, stun_a * boss_death_alpha);
    draw_azum_revive_fx();
    draw_snow();
    draw_screen_fx();
    double w = screen_w / 4;
    draw_battle_hud_bar(20, 20, w, 28, player->hp, player->max_hp, 0x7ED321, 0);
    draw_battle_hud_bar(screen_w - w - 20, 20, w, 28, enemy->hp, enemy->max_hp, 0xE94560, 0);
    draw_controls();
    draw_hurt_flash();
    draw_fps_meter();
    if (finished == 1) {
        draw_result(tr_victory());
    } else if (finished == 2) {
        draw_result(tr_defeat());
    }
    draw_battle_intro();
}
