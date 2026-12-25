#!/usr/bin/env python3
"""Embedded fighter recovery for walls/ice, boundaries and movement locks."""
import os, subprocess, tempfile
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
assert 'ds_num_to_string(enemy_level)' not in (ROOT/'src/game/combat/battle_render.inc').read_text()
SOURCE=r'''
#define main unused_full_game_test
#include "tools/test_game_state.c"
#undef main
#define EMPTY_SLOT_FN(name) double name(double slot) { (void)slot; return 0; }
EMPTY_SLOT_FN(net_player_station_x) EMPTY_SLOT_FN(net_player_station_y) EMPTY_SLOT_FN(net_player_station_hp)
EMPTY_SLOT_FN(net_player_station2_x) EMPTY_SLOT_FN(net_player_station2_y) EMPTY_SLOT_FN(net_player_station2_hp)
EMPTY_SLOT_FN(net_player_station3_x) EMPTY_SLOT_FN(net_player_station3_y) EMPTY_SLOT_FN(net_player_station3_hp)
EMPTY_SLOT_FN(net_player_dash_x) EMPTY_SLOT_FN(net_player_dash_y)
double net_banned(void) { return 0; }
static void wall(int i,double x,double y,double rx,double ry) {
    ice_blocks[i].on=ice_blocks[i].wall=ice_blocks[i].a=1;
    ice_blocks[i].x=x; ice_blocks[i].y=y; ice_blocks[i].rx=rx; ice_blocks[i].ry=ry;
}
static void freepoint(double x,double y,double r) {
    assert(x>=r-1e-6 && x<=battle_world_w()-r+1e-6);
    assert(y>=r-1e-6 && y<=battle_world_h()-r+1e-6);
    assert(ice_point_overlaps(x,y,r)==0);
}
int main(void) {
    screen_w=1280; screen_h=720; state_create(); game_state=ST_SOLO;
    player_class=CLASS_ORDINARY; reset_battle(); finished=0; dt=0.02; ice_reset();
    double r=fmax(player_half(),player->size);
    wall(0,500,300,60,30);
    double x=500,y=300; ice_push_point(&x,&y,r); freepoint(x,y,r);
    assert(dist(x,y,500,300)<100); /* nearest usable face, not a distant teleport */
    double ox=x,oy=y; ice_push_point(&x,&y,r); assert(x==ox && y==oy);
    /* Nearest face blocked by the arena border: pick a reachable alternative. */
    ice_reset(); wall(0,30,300,50,60); x=45; y=300;
    ice_push_point(&x,&y,r); freepoint(x,y,r); assert(x>100);
    /* Pushing through one block must not leave us inside its neighbour. */
    ice_reset(); wall(0,500,300,60,30); wall(1,500,370,70,40);
    x=500; y=330; ice_push_point(&x,&y,r); freepoint(x,y,r);
    /* Winter ice cubes use r, rather than wall rx/ry. */
    ice_reset(); ice_blocks[0].on=1; ice_blocks[0].wall=0;
    ice_blocks[0].x=500; ice_blocks[0].y=300; ice_blocks[0].r=30;
    x=500; y=300; ice_push_point(&x,&y,r); freepoint(x,y,r);
    /* Fighter remains recoverable while stunned, knocked back, or movement-locked. */
    ice_reset(); wall(0,500,300,60,30);
    player->x=500; player->y=300; player_stun=1; punch_player_push_left=0;
    move_player(); freepoint(player->x,player->y,r); player_stun=0;
    player->x=500; player->y=300; plates_lock_me=1;
    move_player(); freepoint(player->x,player->y,r); plates_lock_me=0;
    player->x=500; player->y=300; punch_player_push_left=0.1;
    punch_player_push_dx=1; punch_player_push_dy=0;
    move_player(); freepoint(player->x,player->y,r); punch_player_push_left=0;
    /* A subsequent walk away is not drawn back into the original bad point. */
    x=500; y=300; ice_move_body(&x,&y,r,500,310); freepoint(x,y,r);
    ox=x; oy=y; ice_move_body(&x,&y,r,x,y-20); freepoint(x,y,r);
    assert(dist(ox,oy,x,y)>1);
    /* Both bodies are repaired after the live Solo tick (e.g. separation). */
    ice_reset(); wall(0,500,300,60,30); obstacle_mode=2; new_theme=0;
    player->x=500; player->y=300; enemy->x=500; enemy->y=300;
    player_stun=1; enemy->stun=1; battle_intro_t=0; finished=0;
    player->hp=player->max_hp=20; enemy->hp=enemy->max_hp=20;
    update_game(); freepoint(player->x,player->y,r);
    freepoint(enemy->x,enemy->y,fmax(enemy_half(),enemy->size));
    /* Online winter ice also recovers the local player, including the intro. */
    game_state=ST_ONLINE; finished=0; ice_reset();
    theme_chosen=0; stub_christmas=1; obstacle_mode=1; ice_spawn_cd=100;
    ice_blocks[0].on=1; ice_blocks[0].wall=0; ice_blocks[0].a=1;
    ice_blocks[0].x=500; ice_blocks[0].y=300; ice_blocks[0].r=30; ice_blocks[0].life=100;
    player->x=500; player->y=300; player_stun=0; battle_intro_t=1;
    online_ready=1; stub_net_slot=-1; update_online();
    assert(ice_blocks[0].on==1); freepoint(player->x,player->y,r);
    battle_intro_t=0; player->x=500; player->y=300; player_stun=1;
    update_online(); assert(ice_blocks[0].on==1); freepoint(player->x,player->y,r);
    stub_christmas=0;
    /* No blocks means no position adjustment. */
    ice_reset(); x=500; y=300; ice_push_point(&x,&y,r); assert(x==500 && y==300);
    state_destroy(); puts("wall/ice escape, locked movement and hidden enemy level OK");
}
'''
with tempfile.TemporaryDirectory(prefix='cb4-escape-') as d:
    p=Path(d); (p/'test.c').write_text(SOURCE)
    subprocess.run([os.environ.get('CC','cc'),'-std=c99','-ffunction-sections','-fdata-sections',
       '-I',str(ROOT),'-I',str(ROOT/'src'),'-I',str(ROOT/'tools/host_test/stub'),str(p/'test.c'),
       '-Wl,--gc-sections','-lm','-o',str(p/'test')],cwd=ROOT,check=True)
    subprocess.run([str(p/'test')],cwd=ROOT,check=True)
