#!/usr/bin/env python3
"""Normal-theme walls: stable solo obstacles, variable geometry and collision."""
import os, subprocess, tempfile
from pathlib import Path
ROOT = Path(__file__).resolve().parents[1]
SOURCE = r'''
#define main unused_full_game_test
#include "tools/test_game_state.c"
#undef main
int main(void) {
    screen_w=1280; screen_h=720; state_create(); game_state=ST_SOLO;
    new_theme=0; finished=0; dt=0.05;
    player->x=400; player->y=400; enemy->x=1100; enemy->y=400;
    for (int seed=0; seed<30; seed++) {
        srand(seed); ice_reset(); ice_tick();
        int count=0, rect=0;
        for (int i=0;i<ICE_MAX;i++) {
            IceBlock *b=&ice_blocks[i];
            if (!b->on) continue;
            count++; assert(b->wall==1 && b->rx>=25 && b->ry>=25);
            rect |= b->rx!=b->ry;
            assert(ice_near_fighter(b->x,b->y,sqrt(b->rx*b->rx+b->ry*b->ry)+99)==0);
            double x=b->x-b->rx-40,y=b->y,vx=100,vy=0;
            assert(ice_move_body(&x,&y,10,b->x+b->rx+40,y)==1);
            assert(x < b->x-b->rx-9);
            x=b->x-b->rx-40; y=b->y;
            double x1=b->x+b->rx+40,y1=y;
            assert(ice_bounce_ball(x,y,&x1,&y1,5,&vx,&vy)==1 && vx<0);
        }
        assert(count>0 && rect);
        IceBlock saved=ice_blocks[0];
        for (int t=0;t<500;t++) ice_tick();
        assert(ice_blocks[0].on==saved.on && ice_blocks[0].x==saved.x && ice_blocks[0].y==saved.y);
    }
    ice_reset(); IceBlock *wall=&ice_blocks[0];
    wall->on=wall->wall=wall->a=1; wall->x=500; wall->y=300; wall->rx=60; wall->ry=30;
    adm_reset_log(); tex_region_round_draws=0; draw_ice();
    assert(tex_region_round_draws==1 && tex_region_round_radius>0);
    assert(adm_rr_n==4 && adm_rr_colors[0]==0xFF9AA8ADu && adm_rr_colors[1]==0x66000000u);
    assert(adm_rr_colors[2]==0x45FFFFFFu && adm_rr_colors[3]==0x35FFFFFFu);
    ice_reset(); IceBlock *cube=&ice_blocks[0];
    cube->on=1; cube->wall=0; cube->a=0.5; cube->x=500; cube->y=300; cube->r=30;
    adm_reset_log(); draw_ice();
    assert(adm_rr_n==3 && adm_rr_colors[1]==0x33FFFFFFu && adm_rr_colors[2]==0x33FFFFFFu);
    ice_reset();
    screen_w=720; screen_h=400;
    player->x=battle_world_w()*0.5; player->y=battle_world_h()*0.5;
    enemy->x=battle_world_w()*0.2; enemy->y=battle_world_h()*0.2;
    for (int seed=0; seed<20; ++seed) {
        srand(seed); ice_reset(); ice_tick();
        assert(ice_blocks[0].on==1);
    }
    void_skin_owned=void_skin_selected=1;
    assert(!class_has_skins(CLASS_IZUM) && !skin_valid_for_class(CLASS_IZUM,SKIN_SPECIAL));
    assert(class_skin_of(CLASS_IZUM)==SKIN_NORMAL);
    assert(class_look(CLASS_IZUM,SKIN_SPECIAL)==class_look(CLASS_IZUM,SKIN_NORMAL));
    state_destroy(); puts("normal walls and removed Void skin OK");
}
'''
with tempfile.TemporaryDirectory(prefix='cb4-walls-') as d:
    c=Path(d)/'test.c'; exe=Path(d)/'test'; c.write_text(SOURCE)
    subprocess.run([os.environ.get('CC','cc'),'-std=c99','-ffunction-sections','-fdata-sections',
                    '-I',str(ROOT),'-I',str(ROOT/'src'),'-I',str(ROOT/'tools/host_test/stub'),str(c),
                    '-Wl,--gc-sections','-lm','-o',str(exe)],cwd=ROOT,check=True)
    subprocess.run([str(exe)],cwd=ROOT,check=True)
