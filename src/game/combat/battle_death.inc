/* Universal death animation.
 *
 * Every death in the game runs through this one shared pre-result state:
 * the local player, the ordinary Solo enemy, the Grounds boss, and both
 * sides of an online match. The sequence plays these beats:
 *
 *   approach   the killer closes the last step toward the victim,
 *   strike     two cosmetic punches, with a short recovery between them,
 *   collapse   after the second hit, the victim tips over and quickly fades.
 *
 * finish_game() is deferred until the collapse finishes, so the result
 * curtain never covers the death animation.  While the sequence runs every
 * other combat system is frozen: the mode update entry points hand the frame
 * to death_update() instead of running their own combat, and the cosmetic
 * strike never starts a real attack.
 */

/* How long each beat of the shared death sequence lasts. */
#define DEATH_APPROACH_TIME 0.78
#define DEATH_APPROACH_TURN_TIME 0.22
#define DEATH_APPROACH_FACE_TIME 0.16
#define DEATH_APPROACH_SIDE_STEP 6
#define DEATH_STRIKE_TIME 0.24
#define DEATH_RECOVER_TIME 0.15
#define DEATH_ZOMBIE_FADE_TIME 0.18
#define DEATH_VICTIM_FADE_TIME 0.09
#define DEATH_COLLAPSE_TIME 0.52
/* Existing movement/projectile traces linger just long enough to read, then
 * ease to transparent during the opening approach instead of being cut. */
#define DEATH_TRAIL_FADE_TIME 0.34

/* Every finisher closes to a tighter shared spacing. The visual sprites may
 * overlap slightly, while their gameplay bodies still remain separated. */
#define DEATH_MAX_STEP 112
#define DEATH_STRIKE_OVERLAP 36
#define DEATH_COLLAPSE_SLIDE 6
#define DEATH_ZOMBIE_BACK_GAP 4

/* Set only while resolving an ordinary melee punch hit; abilities, projectiles,
 * dashes, poisons and hazards skip the death animation and finish immediately. */
static double death_punch_context = 0;
static double death_punch_remote_slot = -1;
static double death_local_punch_t = 0;
static double death_local_punch_slot = -1;
static double death_local_dash_trail = 0;
static double death_enemy_dash_trail = 0;

static void death_reset(void) {
    death_phase = DEATH_PHASE_NONE;
    death_t = 0;
    death_actor = DEATH_ACTOR_NONE;
    death_role = DEATH_ROLE_NONE;
    death_killer = DEATH_KILLER_NONE;
    death_victim_index = -1;
    death_killer_index = -1;
    death_result = 0;
    death_kx = 0;
    death_ky = 0;
    death_kangle = 0;
    death_vx = 0;
    death_vy = 0;
    death_vangle = 0;
    death_struck = 0;
    death_zombie_finisher = 0;
    death_punch_context = 0;
    death_punch_remote_slot = -1;
    death_local_punch_t = 0;
    death_local_punch_slot = -1;
    death_local_dash_trail = 0;
    death_enemy_dash_trail = 0;
}

/* True only while the animation is still playing. DONE keeps the victim
 * hidden behind the result panel, but no longer blocks the result controls. */
static double death_active(void) {
    return death_phase == DEATH_PHASE_APPROACH || death_phase == DEATH_PHASE_STRIKE ||
           death_phase == DEATH_PHASE_RECOVER || death_phase == DEATH_PHASE_COLLAPSE ||
           death_phase == DEATH_PHASE_ZOMBIE_FADE_OUT || death_phase == DEATH_PHASE_ZOMBIE_FADE_IN;
}

/* Shared smooth opacity for every lingering trace. death_t is phase-local, so
 * only the first approach phase can return a non-zero value; later finisher
 * beats and the result screen keep all old trails fully gone. */
static double death_trail_alpha(void) {
    if (death_phase == DEATH_PHASE_NONE) return 1;
    if (death_phase != DEATH_PHASE_APPROACH) return 0;
    double p = clamp(death_t / DEATH_TRAIL_FADE_TIME, 0, 1);
    p = p * p * (3 - 2 * p);
    return 1 - p;
}

static double death_local_dash_trail_visible(void) {
    return death_active() == 1 && death_local_dash_trail == 1 && death_trail_alpha() > 0;
}

static double death_enemy_dash_trail_visible(void) {
    return death_active() == 1 && death_enemy_dash_trail == 1 && death_trail_alpha() > 0;
}

/* Fighter-look slot of the fighter that is dying, or -1. */
static double death_victim_slot(void) {
    if (death_actor == DEATH_ACTOR_PLAYER) {
        return FLOOK_ME;
    }
    if (death_actor == DEATH_ACTOR_ENEMY || death_actor == DEATH_ACTOR_BOSS) {
        return FLOOK_BOT;
    }
    if (death_actor == DEATH_ACTOR_REMOTE) {
        return FLOOK_REMOTE + death_victim_index;
    }
    return -1;
}

/* Fighter-look slot of the killer, or -1. */
static double death_killer_slot(void) {
    if (death_killer == DEATH_KILLER_LOCAL) {
        return FLOOK_ME;
    }
    if (death_killer == DEATH_KILLER_ENEMY) {
        return FLOOK_BOT;
    }
    if (death_killer == DEATH_KILLER_REMOTE) {
        return FLOOK_REMOTE + death_killer_index;
    }
    return -1;
}

/* Zombie Azum's finisher is keyed to the killer's selected skin, whether the
 * killer is local, the Solo bot, or a remote online player. */
static double death_killer_is_zombie_azum(void) {
    if (death_killer == DEATH_KILLER_LOCAL) {
        return player_class == CLASS_AZUM && current_skin() == SKIN_ZOMBIE;
    }
    if (death_killer == DEATH_KILLER_ENEMY) {
        return enemy_class == CLASS_AZUM && enemy_skin == SKIN_ZOMBIE;
    }
    if (death_killer == DEATH_KILLER_REMOTE) {
        double b = death_killer_index * remote_fields;
        return arr_get(remotes, b + 10) == CLASS_AZUM && arr_get(remotes, b + 11) == SKIN_ZOMBIE;
    }
    return 0;
}

static double death_killer_sprite_half(void) {
    if (death_killer == DEATH_KILLER_ENEMY) {
        return fighter_sprite_half(game_state == ST_BOSS ? boss_scale : enemy_scale);
    }
    return fighter_sprite_half(player_scale);
}

static double death_victim_sprite_half(void) {
    if (death_actor == DEATH_ACTOR_BOSS) {
        return fighter_sprite_half(boss_scale);
    }
    if (death_actor == DEATH_ACTOR_ENEMY) {
        return fighter_sprite_half(enemy_scale);
    }
    return fighter_sprite_half(player_scale);
}

/* Close shared standoff used by local, bot, boss, and online finishers. The
 * art overlaps a little so the punches connect instead of stopping far away. */
static double death_strike_distance(void) {
    return death_killer_sprite_half() + death_victim_sprite_half() - DEATH_STRIKE_OVERLAP;
}

static double death_point_in_arena(double x, double y, double margin) {
    return x >= margin && x <= battle_world_w() - margin && y >= margin && y <= battle_world_h() - margin;
}

static void death_pick_standoff_point(double vx, double vy, double dx, double dy, double stop, double side_off,
                                      double *out_x, double *out_y) {
    double margin = death_killer_sprite_half();
    double cand_x = vx - dx * stop - dy * side_off;
    double cand_y = vy - dy * stop + dx * side_off;
    if (death_point_in_arena(cand_x, cand_y, margin) == 1) {
        *out_x = cand_x;
        *out_y = cand_y;
        return;
    }
    double base_ang = atan2(-dy, -dx);
    int step;
    for (step = 1; step <= 12; step++) {
        double delta = step * (pi / 12.0);
        int sign;
        for (sign = -1; sign <= 1; sign += 2) {
            double a = base_ang + sign * delta;
            double ax = vx + cos(a) * stop;
            double ay = vy + sin(a) * stop;
            if (death_point_in_arena(ax, ay, margin) == 1) {
                *out_x = ax;
                *out_y = ay;
                return;
            }
        }
    }
    *out_x = clamp(cand_x, margin, battle_world_w() - margin);
    *out_y = clamp(cand_y, margin, battle_world_h() - margin);
}

/* Unit vector from the killer toward the victim.  The victim falls away
 * from the killer along it. */
static void death_push_dir(double *dx, double *dy) {
    double x = death_vx - death_kx;
    double y = death_vy - death_ky;
    double d = sqrt(x * x + y * y);
    if (d < 1) {
        /* No killer in reach: the fighter simply tips backwards. */
        *dx = 0 - cos(death_vangle);
        *dy = 0 - sin(death_vangle);
        return;
    }
    *dx = x / d;
    *dy = y / d;
}

/* Turn an angle toward another one along the shortest arc. */
static double death_turn_toward(double from, double to, double t) {
    double da = to - from;
    while (da > pi) {
        da = da - 2 * pi;
    }
    while (da < 0 - pi) {
        da = da + 2 * pi;
    }
    return from + da * t;
}

/* Keep the killer inside the arena on every interpolated frame. The killer
 * walks smoothly to its standoff position (see death_killer_pose): even when
 * the fight ended at point-blank range and the cubes overlap, it backs out
 * gradually during the approach instead of teleporting to strike spacing.
 * Only the arena bounds are enforced here, so the interpolated walk is never
 * snapped to the final position. */
static void death_killer_keep_in_arena(double *x, double *y) {
    double margin = death_killer_sprite_half();
    *x = clamp(*x, margin, battle_world_w() - margin);
    *y = clamp(*y, margin, battle_world_h() - margin);
}

/* Pose of the fighter that is dying: position, facing angle and fighter-look
 * slot.  A remote fighter keeps its last published position. */
static void death_victim_pose(double *x, double *y, double *ang, double *slot) {
    *x = 0;
    *y = 0;
    *ang = 0;
    *slot = -1;
    if (death_actor == DEATH_ACTOR_PLAYER) {
        *x = player->x;
        *y = player->y;
        *ang = player->angle;
        *slot = FLOOK_ME;
        return;
    }
    if (death_actor == DEATH_ACTOR_ENEMY || death_actor == DEATH_ACTOR_BOSS) {
        *x = enemy->x;
        *y = enemy->y;
        *ang = enemy->angle;
        *slot = FLOOK_BOT;
        return;
    }
    if (death_actor == DEATH_ACTOR_REMOTE) {
        double b = death_victim_index * remote_fields;
        *x = arr_get(remotes, b + 1);
        *y = arr_get(remotes, b + 2);
        *ang = arr_get(remotes, b + 3);
        *slot = FLOOK_REMOTE + death_victim_index;
    }
}

/* Pose of the killer: position, facing angle and fighter-look slot. */
static void death_killer_start_pose(double *x, double *y, double *ang, double *slot) {
    *x = 0;
    *y = 0;
    *ang = 0;
    *slot = -1;
    if (death_killer == DEATH_KILLER_LOCAL) {
        *x = player->x;
        *y = player->y;
        *ang = player->angle;
        *slot = FLOOK_ME;
        return;
    }
    if (death_killer == DEATH_KILLER_ENEMY) {
        *x = enemy->x;
        *y = enemy->y;
        *ang = enemy->angle;
        *slot = FLOOK_BOT;
        return;
    }
    if (death_killer == DEATH_KILLER_REMOTE) {
        double b = death_killer_index * remote_fields;
        *x = arr_get(remotes, b + 1);
        *y = arr_get(remotes, b + 2);
        *ang = arr_get(remotes, b + 3);
        *slot = FLOOK_REMOTE + death_killer_index;
    }
}

/* Finish immediately with the dead victim hidden, skipping the multi-phase
 * death animation.  Used for every kill that is not an ordinary melee punch. */
static void death_kill_instant(double actor, double victim_index, double result) {
    if (finished != 0 || death_active() == 1) {
        return;
    }
    death_reset();
    death_actor = actor;
    death_victim_index = victim_index;
    death_phase = DEATH_PHASE_DONE;
    finish_game(result);
}

/* Start the shared death sequence.  `result` is the finish_game() result the
 * sequence delivers when the collapse ends; 0 resumes the match instead. */
static void death_begin(double actor, double role, double killer, double victim_index, double killer_index,
                        double result) {
    if (finished != 0 || death_active() == 1) {
        return;
    }
    death_phase = DEATH_PHASE_APPROACH;
    death_t = 0;
    death_actor = actor;
    death_role = role;
    death_killer = killer;
    death_victim_index = victim_index;
    death_killer_index = killer_index;
    death_result = result;
    death_struck = 0;
    death_zombie_finisher = death_killer_is_zombie_azum();
    double vx, vy, vang, vslot, kx, ky, kang, kslot;
    death_victim_pose(&vx, &vy, &vang, &vslot);
    death_killer_start_pose(&kx, &ky, &kang, &kslot);
    death_vx = vx;
    death_vy = vy;
    death_vangle = vang;
    death_kx = kx;
    death_ky = ky;
    death_kangle = kang;
    /* Preserve whether a procedural dash trace was visible on the lethal
     * frame; movement itself still stops immediately. */
    death_local_dash_trail = dash_active > 0 && dash_windup_t <= 0 ? 1 : 0;
    death_enemy_dash_trail = ((enemy_dash_active > 0 && enemy_dash_windup_t <= 0) || enemy_quick_dash_t > 0) ? 1 : 0;
    player_vel_reset();
    enemy_ice_reset();
    dash_active = 0;
    dash_windup_t = 0;
    quick_dash_t = 0;
    punch_lunge_left = 0;
    punch_lunge_total = 0;
    punch_lunge_t = 0;
    punch_knockback_reset();
    /* Every shared finisher releases the held finger and visibly returns the
     * joystick knob to its centre before the first animation frame. */
    drop_joy();
    astra_state = 0;
    astra_t = 0;
    enemy_dash_active = 0;
    enemy_dash_windup_t = 0;
    enemy_quick_dash_t = 0;
    egrab_state = 0;
    egrab_t = 0;
    death_apply_killer_step();
}

/* The online fighter in this slot is the one that is falling over.  A dead
 * remote is normally not drawn at all, so the death sequence keeps its body
 * on screen until the collapse finishes. */
static double death_remote_dying(double slot) {
    if (death_active() == 0) {
        return 0;
    }
    if (death_actor != DEATH_ACTOR_REMOTE) {
        return 0;
    }
    return death_victim_index == slot ? 1 : 0;
}

/* The nearest living remote fighter, or -1 when there is none. */
static double death_pick_living_remote(void) {
    double best = -1;
    double best_d = 0;
    double s = 0;
    while (s < max_players) {
        if (s != net_slot() && arr_get(remotes, s * remote_fields + 5) == 1) {
            double d = dist(arr_get(remotes, s * remote_fields + 1), arr_get(remotes, s * remote_fields + 2),
                            player->x, player->y);
            if (best < 0 || d < best_d) {
                best = s;
                best_d = d;
            }
        }
        s = s + 1;
    }
    return best;
}

/* The dead remote fighter that stood closest to the local player, or -1. */
static double death_pick_dead_remote(void) {
    double best = -1;
    double best_d = 0;
    double s = 0;
    while (s < max_players) {
        double b = s * remote_fields;
        if (s != net_slot() && arr_get(remotes, b) == 1 && arr_get(remotes, b + 5) == 0) {
            double d = dist(arr_get(remotes, b + 1), arr_get(remotes, b + 2), player->x, player->y);
            if (best < 0 || d < best_d) {
                best = s;
                best_d = d;
            }
        }
        s = s + 1;
    }
    return best;
}

/* The local player is the one who dies.  In Solo and the Grounds boss the
 * shared enemy lands the finishing strike; online the punching remote (or
 * nearest living remote) does, which is the online victim role. */
static void death_begin_player(void) {
    double killer = DEATH_KILLER_ENEMY;
    double killer_index = -1;
    if (game_state == ST_ONLINE) {
        double s = -1;
        if (death_punch_remote_slot >= 0 && death_punch_remote_slot < max_players &&
            arr_get(remotes, death_punch_remote_slot * remote_fields + 5) == 1) {
            s = death_punch_remote_slot;
        } else {
            s = death_pick_living_remote();
        }
        if (s >= 0) {
            killer = DEATH_KILLER_REMOTE;
            killer_index = s;
        } else {
            /* Nobody is left to land the strike: the local player simply
             * falls over where the last hit reached them. */
            killer = DEATH_KILLER_NONE;
        }
    }
    death_begin(DEATH_ACTOR_PLAYER, DEATH_ROLE_VICTIM, killer, -1, killer_index, 2);
}

/* The shared enemy is the one who dies: the ordinary Solo bot or the Grounds
 * boss.  The local player lands the finishing strike. */
static void death_begin_enemy(void) {
    double actor = game_state == ST_BOSS ? DEATH_ACTOR_BOSS : DEATH_ACTOR_ENEMY;
    death_begin(actor, DEATH_ROLE_KILLER, DEATH_KILLER_LOCAL, -1, -1, 1);
}

/* An online fighter that the local player finished off dies. */
static void death_begin_remote(double slot) {
    death_begin(DEATH_ACTOR_REMOTE, DEATH_ROLE_KILLER, DEATH_KILLER_LOCAL, slot, -1, 1);
}

/* Route a lethal hit to the death animation ONLY when caused by an ordinary
 * melee punch; every other kill source finishes immediately. */
static void death_resolve_player(void) {
    if (death_punch_context == 1) {
        death_begin_player();
    } else {
        death_kill_instant(DEATH_ACTOR_PLAYER, -1, 2);
    }
}

static void death_resolve_enemy(void) {
    double actor = game_state == ST_BOSS ? DEATH_ACTOR_BOSS : DEATH_ACTOR_ENEMY;
    if (death_punch_context == 1) {
        death_begin_enemy();
    } else {
        death_kill_instant(actor, -1, 1);
    }
}

static void death_track_online_local_punch(void) {
    death_local_punch_t = tick_down(death_local_punch_t);
    if (death_local_punch_t <= 0) {
        death_local_punch_slot = -1;
    }
    if (punch->active == 0 || punch_left > punch_time + 1e-9) {
        return;
    }
    double s = 0;
    while (s < max_players) {
        double b = s * remote_fields;
        if (s != net_slot() && arr_get(remotes, b + 5) == 1) {
            double rx = arr_get(remotes, b + 1);
            double ry = arr_get(remotes, b + 2);
            double ra = arr_get(remotes, b + 3);
            if (target_is_forward(punch->x, punch->y, punch->dx, punch->dy, rx, ry) == 1 &&
                strip_hits_box(punch->x, punch->y, punch->dx, punch->dy, punch_forward_offset,
                               punch_forward_offset + punch_reach, punch_width / 2, rx, ry, ra, player_half()) == 1) {
                death_local_punch_t = 0.75;
                death_local_punch_slot = s;
            }
        }
        s = s + 1;
    }
}

/* Collapse progress of the fighter that is dying: 0 while it still stands,
 * 1 once it has fallen over. */
static double death_collapse_of(double slot) {
    if (death_victim_slot() != slot) {
        return 0;
    }
    if (death_phase == DEATH_PHASE_DONE) {
        return 1;
    }
    if (death_phase != DEATH_PHASE_COLLAPSE) {
        return 0;
    }
    return clamp(death_t / DEATH_COLLAPSE_TIME, 0, 1);
}

/* Fade quickly after the second hit and keep the victim fully hidden on the
 * result screen instead of resetting the render state and showing them again. */
static double death_fade_of(double slot) {
    if (death_victim_slot() != slot) {
        return 1;
    }
    if (death_phase == DEATH_PHASE_DONE) {
        return 0;
    }
    if (death_phase != DEATH_PHASE_COLLAPSE) {
        return 1;
    }
    double p = clamp((death_t - 0.01) / DEATH_VICTIM_FADE_TIME, 0, 1);
    return 1 - p;
}

/* The zombie killer vanishes after the first strike and fades back in behind
 * the victim; all other fighters remain fully visible. */
static double death_killer_fade_of(double slot) {
    if (death_zombie_finisher == 0 || death_killer_slot() != slot) {
        return 1;
    }
    double p = clamp(death_t / DEATH_ZOMBIE_FADE_TIME, 0, 1);
    p = p * p * (3 - 2 * p);
    if (death_phase == DEATH_PHASE_ZOMBIE_FADE_OUT) {
        return 1 - p;
    }
    if (death_phase == DEATH_PHASE_ZOMBIE_FADE_IN) {
        return p;
    }
    return 1;
}

/* Apply the shared death collapse to one fighter pose: the fighter tips over
 * away from the killer and slides back a little. */
static void death_collapse_pose(double slot, double *x, double *y, double *ang) {
    double c = death_collapse_of(slot);
    if (c <= 0) {
        return;
    }
    double dx, dy;
    death_push_dir(&dx, &dy);
    *x = *x + dx * DEATH_COLLAPSE_SLIDE * c;
    *y = *y + dy * DEATH_COLLAPSE_SLIDE * c;
    *ang = *ang + (pi / 2) * 0.92 * c;
}

/* Scale the alpha byte of a packed tint colour so a fighter overlay fades
 * together with the body it belongs to. */
static double death_tint_alpha(double tint, double alpha) {
    if (tint <= 0) {
        return 0;
    }
    double a = floor(tint / 0x1000000);
    double rgb = tint - a * 0x1000000;
    double faded_a = floor(a * clamp(alpha, 0, 1));
    /* A zero alpha byte is treated as opaque by pack_c(), so suppress the
     * overlay entirely once its fading alpha rounds down to zero. */
    if (faded_a < 1) {
        return 0;
    }
    return faded_a * 0x1000000 + rgb;
}

/* Cosmetic strike pose for one fighter-look slot.  During the strike beat the
 * killer holds the attack sprite.  This is presentation only: it never starts
 * a real attack, deals damage, or plays a sound. */
static double death_strike_pose(double slot, double base) {
    if (death_active() == 0) {
        return base;
    }
    if (death_killer_slot() == slot) {
        return death_phase == DEATH_PHASE_STRIKE ? 1 : 0;
    }
    if (death_victim_slot() == slot || death_phase == DEATH_PHASE_STRIKE) {
        return 0;
    }
    return base;
}

static double death_ease(double p) {
    p = clamp(p, 0, 1);
    return p * p * (3 - 2 * p);
}

/* Drawn pose of the killer follows a readable three-step path: rotate toward
 * the approach, walk to a point beside the victim, then face the victim. */
static void death_killer_pose(double *x, double *y, double *ang) {
    double vx = death_vx - death_kx;
    double vy = death_vy - death_ky;
    double d = sqrt(vx * vx + vy * vy);
    double dx, dy;
    if (d > 1) {
        dx = vx / d;
        dy = vy / d;
    } else {
        dx = cos(death_kangle);
        dy = sin(death_kangle);
    }

    /* Even if the two cubes overlap, move out to the fixed strike spacing
     * instead of clamping the walk to the current gap and leaving them
     * interpenetrating. */
    double stop = death_strike_distance();
    double side = cos(death_kangle) * dy - sin(death_kangle) * dx;
    double side_sign = side >= 0 ? 1 : -1;
    double nx, ny;
    death_pick_standoff_point(death_vx, death_vy, dx, dy, stop, side_sign * DEATH_APPROACH_SIDE_STEP, &nx, &ny);
    double mx = nx - death_kx;
    double my = ny - death_ky;
    double md = sqrt(mx * mx + my * my);
    if (d >= stop && md > DEATH_MAX_STEP) {
        mx = mx / md * DEATH_MAX_STEP;
        my = my / md * DEATH_MAX_STEP;
        nx = death_kx + mx;
        ny = death_ky + my;
    }

    double victim_angle = atan2(death_vy - ny, death_vx - nx);
    double path_angle = atan2(ny - death_ky, nx - death_kx);
    if (md < 0.001 || d < stop) {
        path_angle = victim_angle;
    }
    double walk_time = DEATH_APPROACH_TIME - DEATH_APPROACH_TURN_TIME - DEATH_APPROACH_FACE_TIME;

    if (death_zombie_finisher == 1 && death_struck > 0 &&
        death_phase != DEATH_PHASE_ZOMBIE_FADE_OUT && death_phase != DEATH_PHASE_APPROACH) {
        *x = death_kx;
        *y = death_ky;
        *ang = atan2(death_vy - death_ky, death_vx - death_kx);
        death_killer_keep_in_arena(x, y);
        return;
    }
    if (death_phase != DEATH_PHASE_APPROACH || death_t >= DEATH_APPROACH_TIME) {
        *x = nx;
        *y = ny;
        *ang = victim_angle;
    } else if (death_t < DEATH_APPROACH_TURN_TIME) {
        /* Turn in place first; do not slide forward while the body is facing
         * away from the route. */
        double turn = death_ease(death_t / DEATH_APPROACH_TURN_TIME);
        *x = death_kx;
        *y = death_ky;
        *ang = death_turn_toward(death_kangle, path_angle, turn);
    } else if (death_t < DEATH_APPROACH_TIME - DEATH_APPROACH_FACE_TIME) {
        double walk = death_ease((death_t - DEATH_APPROACH_TURN_TIME) / walk_time);
        *x = death_kx + (nx - death_kx) * walk;
        *y = death_ky + (ny - death_ky) * walk;
        *ang = path_angle;
    } else {
        /* Finish the short sidestep, then turn from the travel heading toward
         * the opponent before the strike animation begins. */
        double face = death_ease((death_t - (DEATH_APPROACH_TIME - DEATH_APPROACH_FACE_TIME)) /
                                 DEATH_APPROACH_FACE_TIME);
        *x = nx;
        *y = ny;
        *ang = death_turn_toward(path_angle, victim_angle, face);
    }
    death_killer_keep_in_arena(x, y);
}

/* Move the killer for real.  The local player and the shared enemy own their
 * own position, so they walk it; a remote fighter belongs to the other
 * client and only shifts on screen. */
static void death_apply_killer_step(void) {
    double x, y, ang;
    death_killer_pose(&x, &y, &ang);
    if (death_killer == DEATH_KILLER_LOCAL) {
        player->x = x;
        player->y = y;
        player->angle = ang;
    } else if (death_killer == DEATH_KILLER_ENEMY) {
        enemy->x = x;
        enemy->y = y;
        enemy->angle = ang;
    }
}

/* Advance the shared death sequence. The victim fades quickly during the
 * longer collapse beat; only after that beat does finish_game() run. */
static void death_zombie_teleport_behind(void) {
    double back = death_strike_distance() + DEATH_ZOMBIE_BACK_GAP;
    death_pick_standoff_point(death_vx, death_vy, cos(death_vangle), sin(death_vangle), back, 0, &death_kx, &death_ky);
    death_kangle = atan2(death_vy - death_ky, death_vx - death_kx);
}

static void death_update(void) {
    if (death_active() == 0) {
        return;
    }
    death_t = death_t + dt;
    if (death_phase == DEATH_PHASE_APPROACH) {
        if (death_t >= DEATH_APPROACH_TIME) {
            death_t = death_t - DEATH_APPROACH_TIME;
            death_phase = DEATH_PHASE_STRIKE;
        }
    } else if (death_phase == DEATH_PHASE_STRIKE) {
        if (death_t >= DEATH_STRIKE_TIME) {
            death_t = death_t - DEATH_STRIKE_TIME;
            death_struck = death_struck + 1;
            if (death_zombie_finisher == 1 && death_struck == 1) {
                death_phase = DEATH_PHASE_ZOMBIE_FADE_OUT;
            } else {
                death_phase = death_struck < 2 ? DEATH_PHASE_RECOVER : DEATH_PHASE_COLLAPSE;
            }
        }
    } else if (death_phase == DEATH_PHASE_ZOMBIE_FADE_OUT) {
        if (death_t >= DEATH_ZOMBIE_FADE_TIME) {
            death_t = death_t - DEATH_ZOMBIE_FADE_TIME;
            death_zombie_teleport_behind();
            death_phase = DEATH_PHASE_ZOMBIE_FADE_IN;
        }
    } else if (death_phase == DEATH_PHASE_ZOMBIE_FADE_IN) {
        if (death_t >= DEATH_ZOMBIE_FADE_TIME) {
            death_t = death_t - DEATH_ZOMBIE_FADE_TIME;
            death_phase = DEATH_PHASE_STRIKE;
        }
    } else if (death_phase == DEATH_PHASE_RECOVER) {
        if (death_t >= DEATH_RECOVER_TIME) {
            death_t = death_t - DEATH_RECOVER_TIME;
            death_phase = DEATH_PHASE_STRIKE;
        }
    } else if (death_phase == DEATH_PHASE_COLLAPSE) {
        if (death_t >= DEATH_COLLAPSE_TIME) {
            double result = death_result;
            if (result != 0) {
                finish_game(result);
                death_result = 0;
                death_phase = DEATH_PHASE_DONE;
                death_t = 0;
            } else {
                death_reset();
            }
            return;
        }
    }
    death_apply_killer_step();
    if (game_state == ST_ONLINE && net_slot() >= 0) {
        push_self();
    }
}
