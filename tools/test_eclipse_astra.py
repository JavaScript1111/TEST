#!/usr/bin/env python3
"""Eclipse Astra can fight with a basic punch without bypassing shield rules."""
import os, subprocess, tempfile
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
SOURCE=r'''
#define main unused_full_game_test
#include "tools/test_game_state.c"
#undef main
static double spar(int seed) {
    srand(seed); screen_w=1280; screen_h=720; state_create(); game_state=ST_SOLO;
    player_class=CLASS_AZUM; player_level=0; reset_battle();
    enemy_class=CLASS_ASTRA; enemy_level=0; battle_intro_reset(); ice_reset();
    player->x=600; player->y=400; enemy->x=760; enemy->y=400;
    player->hp=player->max_hp=40; enemy->hp=enemy->max_hp=60;
    enemy_quick_dash_cd=enemy_super_cd=enemy_xmas_cd=999;
    player_scale=enemy_scale=1; joy.dx=joy.dy=0; dt=0.02;
    int hits=0; double prev=player->hp;
    for(int i=0;i<1000 && !finished && !death_active();i++) {
        player->angle=atan2(enemy->y-player->y,enemy->x-player->x);
        if(punch_cd<=0 && punch_left<=0) fire_punch();
        enemy_super_cd=999; /* measure normal attacks, not the special counter */
        update_game(); if(player->hp<prev-.01) hits++; prev=player->hp;
    }
    double hp=player->hp; state_destroy();
    assert(hits>=2); return hp;
}
int main(void) {
    screen_w=1280; screen_h=720; state_create(); game_state=ST_SOLO;
    player_class=CLASS_AZUM; reset_battle(); enemy_class=CLASS_ASTRA; enemy_level=0;
    player->x=400; player->y=300; enemy->x=500; enemy->y=300; enemy->angle=pi;
    player->hp=player->max_hp=30; enemy->hp=enemy->max_hp=30;
    finished=0; death_reset(); ice_reset(); enemy->state=0; enemy->cooldown=0;
    enemy->stun=0; enemy->freeze=0; egrab_ready_t=egrab_unlock_t=egrab_parry_t=egrab_state=0;
    astra_parry_t=0; dodge_invuln=0; revive_prot=0; enemy_super_cd=999; dt=0.02;
    assert(battle_intro_is_eclipse()==1);
    assert(start_enemy_attack()==1 && enemy->state==5);
    int hits=0; double hp=player->hp;
    for(int i=0;i<70;i++) { update_enemy(); if(player->hp<hp-0.01) { hits++; hp=player->hp; } }
    assert(hits>=1 && enemy->cooldown>0);
    enemy->state=0; enemy->cooldown=0; enemy_start_astra_parry();
    assert(egrab_parry_t==ASTRA_PARRY_TIME && start_enemy_attack()==0);
    egrab_parry_t=0; egrab_unlock_t=0.1; assert(start_enemy_attack()==0);
    egrab_unlock_t=0; egrab_ready_t=0.4; assert(start_enemy_attack()==0);
    egrab_ready_t=0; assert(start_enemy_attack()==1);
    state_destroy();
    double total=0; for(int s=1;s<=12;s++) total+=spar(s);
    printf("Astra basic attack, guarded counter and scripted Eclipse: %.2f/40 player HP\n",total/12);
    return 0;
}
'''
with tempfile.TemporaryDirectory(prefix='cb4-astra-') as tmp:
    c=Path(tmp)/'test.c'; exe=Path(tmp)/'test'; c.write_text(SOURCE)
    subprocess.run([os.environ.get('CC','cc'),'-std=c99','-ffunction-sections','-fdata-sections',
        '-I',str(ROOT),'-I',str(ROOT/'src'),'-I',str(ROOT/'tools/host_test/stub'),str(c),
        '-Wl,--gc-sections','-lm','-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True)
