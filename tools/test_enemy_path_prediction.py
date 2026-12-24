#!/usr/bin/env python3
"""CCP motion estimate and the solo bot's fallible learned punch rhythm."""
import os, subprocess, tempfile
from pathlib import Path
ROOT = Path(__file__).resolve().parents[1]
SOURCE = r'''
#define main unused_full_game_test
#include "tools/test_game_state.c"
#undef main
int main(void) {
    screen_w=1280; screen_h=720; state_create(); game_state=ST_SOLO;
    player_class=CLASS_ORDINARY; reset_battle(); finished=0; dt=0.02; ice_reset();
    player->x=400; player->y=300; player->angle=0;
    enemy->x=520; enemy->y=300; enemy->hp=enemy->max_hp=50;
    enemy_class=CLASS_ORDINARY; enemy->state=0; enemy->stun=enemy->freeze=0;
    enemy_quick_dash_cd=enemy_super_cd=enemy_super2_cd=enemy_xmas_cd=999;
    enemy_reset_class_state(); enemy_class=CLASS_ORDINARY;
    enemy_quick_dash_cd=enemy_super_cd=enemy_super2_cd=enemy_xmas_cd=999;
    punch->active=1; punch_left=punch_time; enemy_tactics_tick(120,140);
    assert(enemy->attack_samples==0 && enemy_anticipates_punch(120,140)==0);
    punch->active=0; punch_left=0;
    for(int i=0;i<24;i++) enemy_tactics_tick(120,140);
    punch->active=1; punch_left=punch_time; enemy_tactics_tick(120,140);
    assert(enemy->attack_samples==1 && fabs(enemy->attack_interval-0.5)<0.02);
    punch->active=0; punch_left=0;
    for(int i=0;i<21;i++) enemy_tactics_tick(120,140);
    assert(enemy_anticipates_punch(120,140)==1);
    player->angle=pi; assert(enemy_anticipates_punch(120,140)==0); player->angle=0;
    player_stun=1; assert(enemy_anticipates_punch(120,140)==0); player_stun=0;
    ice_blocks[0].on=ice_blocks[0].wall=ice_blocks[0].a=1;
    ice_blocks[0].x=460; ice_blocks[0].y=300; ice_blocks[0].rx=15; ice_blocks[0].ry=50;
    assert(enemy_anticipates_punch(120,140)==0); ice_reset();
    enemy->state=0; enemy->dodge_cd=0; punch_enemy_push_left=0;
    update_enemy(); assert(enemy->state==4 && enemy->attack_prediction_used==1);
    assert(enemy->dodge_cd==DODGE_COOLDOWN);
    enemy->state=0; enemy->dodge_cd=0;
    assert(enemy_anticipates_punch(120,140)==0); /* one guess per observed swing */
    for(int i=0;i<130;i++) enemy_tactics_tick(120,140);
    assert(enemy->attack_samples==0 && enemy_anticipates_punch(120,140)==0);
    enemy_reset_class_state(); assert(enemy->attack_clock<0 && enemy->attack_samples==0);

    /* The panel toggle is restricted, stains rewards, and renders only a
       moving foe; the line is a local estimate, never a network write. */
    stub_login_status=2; snprintf(stub_login_nick,sizeof(stub_login_nick),"%s",ADMIN_NICK);
    assert(admin_modifiers_allowed()==1 && admin_cheat_value(7)==0);
    assert(admin_in_battle()==1);
    assert(!strcmp(admin_cheat_label(7), language==1 ? "Путь врага" : "Enemy path"));
    cheat_stain=0; admin_press_cheat(7);
    assert(admin_cheat_enemy_path()==1 && cheat_stain==1 && admin_cups_allowed()==0);
    double x=0,y=0;
    assert(enemy_path_endpoint(500,300,200,0,25,&x,&y)==1 && x>500 && y==300);
    assert(enemy_path_endpoint(500,300,0,0,25,&x,&y)==0);
    game_state=ST_ONLINE;
    assert(enemy_path_endpoint(500,300,0,300,25,&x,&y)==1 && y>300);
    game_state=ST_SOLO;
    ice_reset(); ice_blocks[0].on=ice_blocks[0].wall=ice_blocks[0].a=1;
    ice_blocks[0].x=560; ice_blocks[0].y=300; ice_blocks[0].rx=10; ice_blocks[0].ry=100;
    assert(enemy_path_endpoint(500,300,600,0,25,&x,&y)==1 && x<=525.01);
    ice_reset(); death_reset(); star_line_count=0;
    draw_enemy_path(500,300,200,0,25); assert(star_line_count==3);
    cheat_enemy_path=0; star_line_count=0;
    draw_enemy_path(500,300,200,0,25); assert(star_line_count==0);
    cheat_enemy_path=1; snprintf(stub_login_nick,sizeof(stub_login_nick),"not_admin");
    draw_enemy_path(500,300,200,0,25); assert(star_line_count==0);
    state_destroy(); puts("enemy movement estimate, access checks and learned rhythm OK");
}
'''
with tempfile.TemporaryDirectory(prefix='cb4-path-') as tmp:
    source=Path(tmp)/'test.c'; binary=Path(tmp)/'test'; source.write_text(SOURCE)
    subprocess.run([os.environ.get('CC','cc'),'-std=c99','-ffunction-sections','-fdata-sections',
        '-I',str(ROOT),'-I',str(ROOT/'src'),'-I',str(ROOT/'tools/host_test/stub'),str(source),
        '-Wl,--gc-sections','-lm','-o',str(binary)],cwd=ROOT,check=True)
    subprocess.run([str(binary)],cwd=ROOT,check=True)
