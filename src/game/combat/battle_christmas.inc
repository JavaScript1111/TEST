/* Christmas snowballs use ebuC projectile movement with flat damage. */

#define XMAS_SPEED BALL_SPEED
#define XMAS_RADIUS BALL_RADIUS
#define XMAS_BOUNCE_ACCEL BALL_BOUNCE_ACCEL
#define XMAS_MAX_BOUNCES BALL_MAX_BOUNCES
#define XMAS_MAX_TIME BALL_MAX_TIME
#define XMAS_COOLDOWN 1.0
#define XMAS_DAMAGE 0.5               /* damage per snowball, same as it was before the cut */
#define XMAS_PUSH 7.0                 /* a tiny nudge, ebuC has none */
#define XMAS_BOOM_RADIUS BALL_BOOM_RADIUS
#define XMAS_TRAIL BALL_TRAIL
#define XMAS_MAX_BALLS 4    /* several snowballs may fly at the same time */

typedef struct {
    double active;
    double x, y, vx, vy;
    double bounces, t, shot;
    double boom_x, boom_y, boom_t;
    double trail_x[XMAS_TRAIL], trail_y[XMAS_TRAIL], trail_a[XMAS_TRAIL];
} XmasBall;

typedef struct {
    double on;
    double x, y, vx, vy;
    double bounces, t, shot;
    double boom_x, boom_y, boom_t;
} XmasRemote;

static XmasBall xmas_balls[XMAS_MAX_BALLS];
static double xmas_shot;
static XmasRemote xmas_remote[NET_SLOTS];
static double xmas_cd;
static XmasBall enemy_xmas_balls[XMAS_MAX_BALLS];
static double enemy_xmas_shot;
static double enemy_xmas_cd;

/* The snowball gets its own full-size pad directly left of Dash. Keeping both
 * on one row makes the two quick actions easy to find without covering either
 * class-super button. */
static double christmas_pad_x(void) { return blk_x - (2 * battle_pad_r() + 18); }
static double christmas_pad_y(void) { return blk_y; }
static double christmas_pad_r(void) { return battle_pad_r(); }
static double christmas_cooldown_left(void) { return xmas_cd; }

static double christmas_pad_hit(double x, double y) {
    double r;
    if (christmas_snowballs_on() == 0) {
        return 0;
    }
    r = christmas_pad_r() * ui_battle_controls_scale();
    if (r <= 0.001) {
        return 0;
    }
    return dist(x, y, ui_battle_control_x(christmas_pad_x()), christmas_pad_y()) <= r + 14 ? 1 : 0;
}

static void xmas_ball_clear(XmasBall *b) {
    double i = 0;
    b->active = 0;
    b->x = 0;
    b->y = 0;
    b->vx = 0;
    b->vy = 0;
    b->bounces = 0;
    b->t = 0;
    b->boom_x = 0;
    b->boom_y = 0;
    b->boom_t = 0;
    while (i < XMAS_TRAIL) {
        b->trail_a[(int)i] = 0;
        i = i + 1;
    }
}

static void xmas_remote_clear(int s) {
    xmas_remote[s].on = 0;
    xmas_remote[s].boom_t = 0;
    xmas_remote[s].bounces = 0;
    xmas_remote[s].t = 0;
}

/* Baseline the shot counters so a projectile from a previous match does not
 * spawn again when a slot is (re)used. */
static void christmas_reset(void) {
    int s = 0, i = 0;
    while (i < XMAS_MAX_BALLS) {
        xmas_ball_clear(&xmas_balls[i]);
        xmas_ball_clear(&enemy_xmas_balls[i]);
        i = i + 1;
    }
    xmas_cd = 0;
    enemy_xmas_cd = 0.6;
    while (s < NET_SLOTS) {
        xmas_remote_clear(s);
        xmas_remote[s].shot = net_player_xball((double)s);
        s = s + 1;
    }
}

static void christmas_clear_after_finish(void) {
    int s = 0, i = 0;
    while (i < XMAS_MAX_BALLS) {
        xmas_balls[i].active = 0;
        xmas_balls[i].boom_t = 0;
        enemy_xmas_balls[i].active = 0;
        enemy_xmas_balls[i].boom_t = 0;
        i = i + 1;
    }
    while (s < NET_SLOTS) {
        xmas_remote_clear(s);
        s = s + 1;
    }
}

static double christmas_can_throw(void) {
    if (christmas_snowballs_on() == 0) {
        return 0;
    }
    if (game_state != ST_SOLO && game_state != ST_ONLINE) {
        return 0;
    }
    if (finished != 0 || xmas_cd > 0) {
        return 0;
    }
    if (player == NULL || player->hp <= 0) {
        return 0;
    }
    if (player_stun > 0 || player_freeze > 0 || player_block == 1 || player_grabbed() == 1) {
        return 0;
    }
    return 1;
}

/* dx/dy is a unit vector. The snowball pad launches along the fighter's facing. */
static void christmas_throw_dir(double dx, double dy) {
    double d = sqrt(dx * dx + dy * dy);
    if (christmas_can_throw() == 0) {
        return;
    }
    if (d < 0.001) {
        dx = cos(player->angle);
        dy = sin(player->angle);
    } else {
        dx = dx / d;
        dy = dy / d;
    }
    {
        int slot = 0, i;
        for (i = 0; i < XMAS_MAX_BALLS; i++) {
            if (xmas_balls[i].active == 0) {
                slot = i;
                break;
            }
        }
        XmasBall *b = &xmas_balls[slot];
        b->active = 1;
        b->x = player->x;
        b->y = player->y;
        b->vx = dx * XMAS_SPEED;
        b->vy = dy * XMAS_SPEED;
        b->bounces = 0;
        b->t = 0;
        b->boom_t = 0;
        b->shot = xmas_shot;
        xmas_shot = xmas_shot + 1;
    }
    xmas_cd = XMAS_COOLDOWN;
    if (game_state == ST_ONLINE) {
        net_publish_xball(player->x / battle_world_w(), player->y / battle_world_h(), dx, dy, xmas_shot);
    }
    ability_snd(SNOWBALL_SOUND);
    ds_log("christmas: snowball thrown");
}

/* Default launch: straight where the fighter is facing. */
static void christmas_throw(void) {
    christmas_throw_dir(cos(player->angle), sin(player->angle));
}

/* Button touch location never changes aim: the snowball follows the same
 * facing direction in solo and online play, independent of thumb placement. */
static void christmas_pad_throw(double x, double y) {
    (void)x;
    (void)y;
    christmas_throw();
}

/* Push a fighter a few pixels away from the impact point. */
static void xmas_push_away(double *px, double *py, double size, double sx, double sy, double ignore_ice) {
    double dx = *px - sx;
    double dy = *py - sy;
    double d = sqrt(dx * dx + dy * dy);
    double half = size * 0.5;
    if (d < 0.001) {
        dx = 1;
        dy = 0;
        d = 1;
    }
    if (ignore_ice == 1) {
        ice_move_enemy_body(px, py, half, *px + dx / d * XMAS_PUSH, *py + dy / d * XMAS_PUSH);
    } else {
        ice_move_body(px, py, half, *px + dx / d * XMAS_PUSH, *py + dy / d * XMAS_PUSH);
    }
    *px = clamp(*px, half, battle_world_w() - half);
    *py = clamp(*py, half, battle_world_h() - half);
}

static void xmas_trail_push(XmasBall *b) {
    double i = XMAS_TRAIL - 1;
    while (i > 0) {
        b->trail_x[(int)i] = b->trail_x[(int)(i - 1)];
        b->trail_y[(int)i] = b->trail_y[(int)(i - 1)];
        b->trail_a[(int)i] = b->trail_a[(int)(i - 1)];
        i = i - 1;
    }
    b->trail_x[0] = b->x;
    b->trail_y[0] = b->y;
    b->trail_a[0] = 1;
}

/* ebuC's burst: an area hit around the endpoint. Damage is flat - bounces
 * are counted for the flight limit only, never for extra damage. */
static void xmas_burst(XmasBall *b) {
    b->active = 0;
    b->boom_x = b->x;
    b->boom_y = b->y;
    b->boom_t = boom_time;
    if (game_state != ST_ONLINE && enemy != NULL && enemy->hp > 0 && enemy_revive_prot <= 0 &&
        ball_hits_fighter_r(b->x, b->y, XMAS_BOOM_RADIUS, enemy->x, enemy->y, enemy->angle, enemy_scale) == 1) {
        enemy_apply_damage_at(XMAS_DAMAGE, b->x, b->y);
        xmas_push_away(&enemy->x, &enemy->y, enemy->size, b->x, b->y, 1);
    }
}

static void enemy_xmas_burst(XmasBall *b) {
    b->active = 0;
    b->boom_x = b->x;
    b->boom_y = b->y;
    b->boom_t = boom_time;
    if (game_state == ST_SOLO && player != NULL && player->hp > 0 && finished == 0 && revive_prot <= 0 &&
        ball_hits_fighter_r(b->x, b->y, XMAS_BOOM_RADIUS, player->x, player->y, player->angle, player_scale) == 1) {
        take_damage_at(XMAS_DAMAGE, b->x, b->y);
        xmas_push_away(&player->x, &player->y, player->size, b->x, b->y, 0);
    }
}

static double enemy_christmas_throw(void) {
    int slot = -1, i;
    double tx, ty, dx, dy, d, lead;
    if (christmas_snowballs_on() == 0 || game_state != ST_SOLO || finished != 0 || enemy_xmas_cd > 0) {
        return 0;
    }
    if (enemy == NULL || enemy->hp <= 0 || enemy->stun > 0 || enemy->freeze > 0 || player == NULL || player->hp <= 0) {
        return 0;
    }
    for (i = 0; i < XMAS_MAX_BALLS; i++) {
        if (enemy_xmas_balls[i].active == 0) {
            slot = i;
            break;
        }
    }
    if (slot < 0) {
        return 0;
    }
    d = dist(enemy->x, enemy->y, player->x, player->y);
    lead = clamp(d / XMAS_SPEED, 0, 0.35);
    tx = clamp(player->x + enemy->pvx * lead, player->size, battle_world_w() - player->size);
    ty = clamp(player->y + enemy->pvy * lead, player->size, battle_world_h() - player->size);
    dx = tx - enemy->x;
    dy = ty - enemy->y;
    d = sqrt(dx * dx + dy * dy);
    if (d < 0.001) {
        dx = cos(enemy->angle);
        dy = sin(enemy->angle);
    } else {
        dx = dx / d;
        dy = dy / d;
    }
    enemy->angle = atan2(dy, dx);
    enemy_xmas_balls[slot].active = 1;
    enemy_xmas_balls[slot].x = enemy->x;
    enemy_xmas_balls[slot].y = enemy->y;
    enemy_xmas_balls[slot].vx = dx * XMAS_SPEED;
    enemy_xmas_balls[slot].vy = dy * XMAS_SPEED;
    enemy_xmas_balls[slot].bounces = 0;
    enemy_xmas_balls[slot].t = 0;
    enemy_xmas_balls[slot].boom_t = 0;
    enemy_xmas_balls[slot].shot = enemy_xmas_shot;
    enemy_xmas_shot = enemy_xmas_shot + 1;
    enemy_xmas_cd = XMAS_COOLDOWN * 1.45;
    ability_snd(SNOWBALL_SOUND);
    ds_log("christmas: enemy snowball thrown");
    return 1;
}

static double christmas_player_ball_threatens(double ex, double ey, double *out_dx, double *out_dy) {
    int i;
    if (christmas_snowballs_on() == 0) {
        return 0;
    }
    for (i = 0; i < XMAS_MAX_BALLS; i++) {
        if (xmas_balls[i].active == 1) {
            double rx = ex - xmas_balls[i].x;
            double ry = ey - xmas_balls[i].y;
            double d = sqrt(rx * rx + ry * ry);
            double vm = sqrt(xmas_balls[i].vx * xmas_balls[i].vx + xmas_balls[i].vy * xmas_balls[i].vy);
            if (d <= 225 && vm >= 1) {
                double vx = xmas_balls[i].vx / vm;
                double vy = xmas_balls[i].vy / vm;
                double proj = rx * vx + ry * vy;
                double perp = fabs(rx * vy - ry * vx);
                if (proj >= -15 && perp <= XMAS_RADIUS + enemy_half() + 56) {
                    if (out_dx) *out_dx = vx;
                    if (out_dy) *out_dy = vy;
                    return 1;
                }
            }
        }
    }
    return 0;
}

static void xmas_remote_burst(int s) {
    XmasRemote *r = &xmas_remote[s];
    r->on = 0;
    r->boom_x = r->x;
    r->boom_y = r->y;
    r->boom_t = boom_time;
    if (player != NULL && player->hp > 0 && finished == 0 &&
        revive_prot <= 0 && ball_hits_fighter_r(r->x, r->y, XMAS_BOOM_RADIUS, player->x, player->y, player->angle,
                                                player_scale) == 1) {
        take_damage_at(XMAS_DAMAGE, r->x, r->y);
        xmas_push_away(&player->x, &player->y, player->size, r->x, r->y, 0);
    }
}

/* Reflect off the arena walls with ebuC's bounce acceleration. */
static double xmas_bounce(double *x, double *y, double *vx, double *vy) {
    double n = 0;
    if (*x < XMAS_RADIUS) {
        *x = XMAS_RADIUS;
        *vx = (0 - *vx) * XMAS_BOUNCE_ACCEL;
        *vy = *vy * XMAS_BOUNCE_ACCEL;
        n = n + 1;
    } else if (*x > battle_world_w() - XMAS_RADIUS) {
        *x = battle_world_w() - XMAS_RADIUS;
        *vx = (0 - *vx) * XMAS_BOUNCE_ACCEL;
        *vy = *vy * XMAS_BOUNCE_ACCEL;
        n = n + 1;
    }
    if (*y < XMAS_RADIUS) {
        *y = XMAS_RADIUS;
        *vx = *vx * XMAS_BOUNCE_ACCEL;
        *vy = (0 - *vy) * XMAS_BOUNCE_ACCEL;
        n = n + 1;
    } else if (*y > battle_world_h() - XMAS_RADIUS) {
        *y = battle_world_h() - XMAS_RADIUS;
        *vx = *vx * XMAS_BOUNCE_ACCEL;
        *vy = (0 - *vy) * XMAS_BOUNCE_ACCEL;
        n = n + 1;
    }
    return n;
}
