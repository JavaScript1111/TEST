#!/usr/bin/env python3
"""Actual hit feedback, temporary particles, low-HP walking and vignette."""
import os, subprocess, tempfile
from pathlib import Path
ROOT = Path(__file__).resolve().parents[1]
SOURCE = r'''
#define main unused_full_game_test
#include "tools/test_game_state.c"
#undef main
static int active(void) { int n=0; for(int i=0;i<IMPACT_PARTICLES;i++) if(impact_particles[i].life>0) n++; return n; }
int main(void) {
    screen_w=1280; screen_h=720; state_create(); game_state=ST_SOLO;
    player_class=CLASS_ORDINARY; enemy_class=CLASS_ORDINARY; reset_battle();
    finished=0; death_reset(); player->max_hp=20; player->hp=20;
    player_level=0; player_freeze=player_santa_slow=0; player_block=0; quick_dash_boost_t=0;
    double normal=player_walk_speed();
    assert(fabs(normal - joy_speed*CUBE_SPEED_MULT*0.70*1.05)<1e-6);
    assert(player_low_hp_amount()==0);
    adm_reset_log(); draw_vignette(); assert((last_ground_fill & 0xffffffu)==0);
    player->hp=3*punch_damage;
    assert(fabs(player_walk_speed()/normal-0.75)<1e-9);
    assert(player_low_hp_amount()==1);
    adm_reset_log(); draw_vignette(); assert((last_ground_fill & 0xffffffu)==0x910000u);
    player->hp=6*punch_damage; assert(fabs(player_walk_speed()/normal-1)<1e-9);
    player->hp=4.5*punch_damage; assert(fabs(player_walk_speed()/normal-0.875)<1e-9);
    player->hp=20; player->x=300;player->y=300; enemy->x=400;enemy->y=300;
    dodge_invuln=0; revive_prot=0; player_class=CLASS_ORDINARY; player_block=0;
    impact_reset(); death_punch_context=1; take_damage_at(1,400,300); death_punch_context=0;
    assert(active()==12); int drops=0; for(int i=0;i<IMPACT_PARTICLES;i++) drops+=impact_particles[i].life>0 && impact_particles[i].blood;
    assert(drops==5);
    assert(impact_opacity(&impact_particles[0])==0);
    dt=0.02; impact_tick(); double first=impact_opacity(&impact_particles[0]);
    impact_tick(); assert(impact_opacity(&impact_particles[0])>first);
    adm_reset_log(); draw_impact_particles();
    assert(adm_has_rgb(0xA81927u) && adm_has_rgb(0xFFFFFFu));
    impact_reset(); dodge_invuln=1; death_punch_context=1; take_damage_at(1,400,300); death_punch_context=0;
    assert(active()==0); dodge_invuln=0;
    enemy->hp=enemy->max_hp=20; enemy_revive_prot=0; egrab_parry_t=0;
    death_punch_context=1; enemy_apply_damage_at(1,300,300); death_punch_context=0;
    assert(active()==12); dt=0.05; for(int i=0;i<20;i++) impact_tick(); assert(active()==0);
    /* Rotated sprite: emission begins at its actual geometric front edge,
     * and no particle can fly beyond the attacker's original position. */
    for (int angle=0; angle<360; angle+=15) {
        impact_reset(); double ang=angle*pi/180, ca=cos(sprite_a(ang)), sa=sin(sprite_a(ang));
        impact_emit(300,300,600,300,ang,1,1,-3);
        double half=25*cube_scale*1.12;
        for(int j=0;j<12;j++) {
            ImpactParticle *p=&impact_particles[j]; double dx=p->x-300,dy=p->y-300;
            double lx=ca*dx+sa*dy, ly=-sa*dx+ca*dy;
            assert(fabs(fmax(fabs(lx),fabs(ly))-half)<1e-6);
        }
        dt=0.01;
        for(int k=0;k<40;k++) { impact_tick(); for(int j=0;j<12;j++) {
            ImpactParticle *p=&impact_particles[j]; if(p->life>0) assert(p->x <= 600-3+1e-6);
        } }
    }
    impact_reset(); impact_emit(300,300,350,300,0,1,1,-3);
    for(int j=0;j<12;j++) assert(impact_particles[j].x<=347.001); /* overlapping sprites */
    impact_reset(); enemy->x=600; enemy->y=300;
    impact_emit(300,300,600,300,0,1,1,-2);
    enemy->x=380; dt=0.02; impact_tick();
    for(int j=0;j<12;j++) assert(impact_particles[j].x<=enemy->x-3+1e-6);
    impact_emit(1,1,0,0,0,1,1,-3); reset_battle(); assert(active()==0);
    player->max_hp=0; assert(player_low_hp_amount()==0);
    puts("impact damage, glints, expiry, blocked hits, low HP speed and vignette OK");
    state_destroy(); return 0;
}
'''
with tempfile.TemporaryDirectory(prefix='cb4-impact-') as d:
    src, exe = Path(d)/'test.c', Path(d)/'test'
    src.write_text(SOURCE)
    subprocess.run([os.environ.get('CC','cc'),'-std=c99','-ffunction-sections','-fdata-sections',
        '-I',str(ROOT),'-I',str(ROOT/'src'),'-I',str(ROOT/'tools/host_test/stub'),str(src),
        '-Wl,--gc-sections','-lm','-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True)
