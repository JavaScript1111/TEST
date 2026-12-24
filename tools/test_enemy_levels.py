#!/usr/bin/env python3
"""Solo enemy level, earned class bonuses and counterplay regression."""
import os, subprocess, tempfile
from pathlib import Path
ROOT = Path(__file__).resolve().parents[1]
SOURCE = r'''
#define main unused_full_game_test
#include "tools/test_game_state.c"
#undef main
static void set_strike(double level, int protected_player) {
    game_state=ST_SOLO; finished=0; death_reset(); ice_reset();
    player_class=CLASS_ORDINARY; enemy_class=CLASS_ORDINARY; enemy_level=level;
    player->x=400; player->y=300; player->angle=0; player->hp=player->max_hp=50;
    enemy->x=500; enemy->y=300; enemy->angle=pi; enemy->hp=10; enemy->max_hp=20;
    enemy->state=2; enemy->state_time=0.1; enemy->hit=0; enemy->stun=0; enemy->freeze=0;
    enemy_super_cd=enemy_quick_dash_cd=enemy_xmas_cd=999; punch_enemy_push_left=0;
    player_block=player_stun=player_freeze=0; dodge_invuln=0; revive_prot=protected_player;
    astra_parry_t=0; punch->active=0; punch_left=0; dt=0.02;
}
static double duel(int seed) {
    srand(seed); screen_w=1280; screen_h=720; state_create(); game_state=ST_SOLO;
    player_class=CLASS_ORDINARY; player_level=4; reset_battle();
    enemy_class=CLASS_ORDINARY; enemy_level=0; battle_intro_reset(); ice_reset(); new_theme=0;
    player->x=600; player->y=400; enemy->x=760; enemy->y=400;
    player->hp=player->max_hp=20; enemy->hp=enemy->max_hp=21;
    enemy_quick_dash_cd=enemy_super_cd=enemy_xmas_cd=999;
    player_scale=enemy_scale=1; joy.dx=joy.dy=0; dt=0.02;
    int hits=0; double prev=player->hp;
    for(int i=0;i<1250 && !finished && !death_active();i++) {
        player->angle=atan2(enemy->y-player->y,enemy->x-player->x);
        if(punch_cd<=0 && punch_left<=0) fire_punch();
        update_game(); if(player->hp<prev-.01) hits++; prev=player->hp;
    }
    assert(hits>=3); double hp=player->hp; state_destroy(); return hp;
}
int main(void) {
    screen_w=1280; screen_h=720; state_create(); game_state=ST_SOLO; reset_battle();
    srand(9283); int counts[5]={0};
    for(int i=0;i<500;i++) {
        enemy_pick_random_class();
        assert(enemy_level>=0 && enemy_level<=max_level && enemy_level==floor(enemy_level));
        counts[(int)enemy_level]++;
    }
    for(int i=0;i<5;i++) assert(counts[i]>40);
    player_class=CLASS_ORDINARY;
    for(int i=0;i<100;i++) { double cd=enemy_roll_cooldown(); assert(cd>=enemy_cooldown_min && cd<=enemy_cooldown_max); }
    set_strike(0,0); update_enemy();
    assert(fabs(player->hp-(50-1.575))<0.001 && fabs(enemy->hp-10.12)<0.001);
    set_strike(3,0); update_enemy();
    assert(fabs(player->hp-(50-1.764))<0.001 && fabs(enemy->hp-10.28)<0.001);
    set_strike(3,1); update_enemy(); assert(player->hp==50 && enemy->hp==10);
    set_strike(3,0); enemy->state=0; enemy->cooldown=0; enemy->stun=1;
    punch_enemy_push_left=0.15; update_enemy(); assert(enemy->state==0); /* cannot attack while stunned */
    enemy->stun=0; update_enemy(); assert(enemy->state==5 && enemy->x==500); /* wind up during recoil without cancelling it */
    enemy->state=0; enemy->cooldown=0; enemy->attack_clock=-1; enemy->attack_samples=0;
    enemy->player_attack_seen=0; punch->active=1; punch_left=punch_time;
    punch_enemy_push_left=0.15; enemy->stun=0; update_enemy();
    assert(enemy->player_attack_seen==1); /* learning continues during recoil */
    set_strike(0,0); enemy->state=0; enemy->speed_var=1; enemy_level=0;
    double x=enemy->x; enemy_move(100,0); double lv0=enemy->x-x;
    enemy->x=x; enemy_level=2; enemy_move(100,0);
    assert(fabs((enemy->x-x)/lv0-(1+ordinary_speed_bonus))<0.001);
    state_destroy();
    double hp=0; for(int seed=1;seed<=12;seed++) hp+=duel(seed);
    assert(hp/12 < 18); /* fixed scripted auto-aim sparring, not a human win-rate */
    printf("random bot levels, bonuses and scripted duel: average remaining HP %.2f/20\n",hp/12);
}
'''
with tempfile.TemporaryDirectory(prefix='cb4-level-') as tmp:
    source=Path(tmp)/'test.c'; binary=Path(tmp)/'test'; source.write_text(SOURCE)
    subprocess.run([os.environ.get('CC','cc'),'-std=c99','-ffunction-sections','-fdata-sections',
       '-I',str(ROOT),'-I',str(ROOT/'src'),'-I',str(ROOT/'tools/host_test/stub'),str(source),
       '-Wl,--gc-sections','-lm','-o',str(binary)],cwd=ROOT,check=True)
    subprocess.run([str(binary)],cwd=ROOT,check=True)
