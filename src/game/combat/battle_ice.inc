/* New Year ice blocks: light blue semi-transparent cubes that appear on their
 * own during the winter theme. They are solid for both fighters, steer the bot
 * around them and bounce ebuC's projectiles and the snowballs. */

#define ICE_MAX 4
#define ICE_HALF 30.0        /* half size of one ice cube, in pixels */
#define ICE_LIFE_MIN 7.0
#define ICE_LIFE_MAX 12.0
#define ICE_SPAWN_MIN 3.0
#define ICE_SPAWN_MAX 6.0
#define ICE_MARGIN 120.0     /* keep ice away from the arena border */

typedef struct {
    double on;
    double x, y, r;
    double rx, ry; /* wall half-extents; zero for winter ice */
    double wall;
    double t;      /* age */
    double life;   /* full lifetime */
    double a;      /* current alpha 0..1 */
} IceBlock;

static IceBlock ice_blocks[ICE_MAX];
static double ice_spawn_cd;
static int obstacle_mode; /* 1 winter ice, 2 permanent solo walls */
static double obstacle_rx(const IceBlock *b) { return b->wall == 1 ? b->rx : b->r; }
static double obstacle_ry(const IceBlock *b) { return b->wall == 1 ? b->ry : b->r; }

static double ice_active(void) {
    if (game_state != ST_SOLO && game_state != ST_ONLINE) {
        return 0;
    }
    if (finished != 0) {
        return 0;
    }
    return winter_theme_on();
}

/* Ice only exists while the winter theme is on, so any other mode clears it. */
static void ice_reset(void) {
    int i;
    for (i = 0; i < ICE_MAX; i++) {
        ice_blocks[i].on = 0;
        ice_blocks[i].a = 0;
        ice_blocks[i].wall = 0;
    }
    ice_spawn_cd = 1.0;
    obstacle_mode = 0;
}

double ice_near_fighter(double x, double y, double gap) {
    if (dist(x, y, player->x, player->y) < gap) {
        return 1;
    }
    if (game_state != ST_ONLINE && dist(x, y, enemy->x, enemy->y) < gap) {
        return 1;
    }
    return 0;
}

/* Do not build a wall from touching ice cubes: it leaves an escape route on
 * every side and makes the swept slide solver predictable. */
static double ice_near_block(double x, double y, double gap) {
    int i;
    for (i = 0; i < ICE_MAX; i++) {
        if (ice_blocks[i].on == 1 && dist(x, y, ice_blocks[i].x, ice_blocks[i].y) < gap) {
            return 1;
        }
    }
    return 0;
}

/* Return whether a real ice block is in front of the punch target.  This is
 * deliberately separate from ice_near_fighter(), which only keeps randomly
 * spawned blocks away from fighters. */
static double ice_blocks_punch(double px, double py, double pdx, double pdy, double reach, double width,
                               double tx, double ty) {
    double target_at = along(px, py, pdx, pdy, tx, ty);
    int i;
    for (i = 0; i < ICE_MAX; i++) {
        IceBlock *b = &ice_blocks[i];
        if (b->on == 0 || target_is_forward(px, py, pdx, pdy, b->x, b->y) == 0) {
            continue;
        }
        if (rects_overlap(px + pdx * (punch_forward_offset + reach / 2),
                          py + pdy * (punch_forward_offset + reach / 2), pdx, pdy,
                          reach / 2, width / 2, b->x, b->y, 1, 0,
                          obstacle_rx(b), obstacle_ry(b)) == 1 &&
            along(px, py, pdx, pdy, b->x, b->y) <= target_at) {
            return 1;
        }
    }
    return 0;
}

static int ice_free_slot(void) {
    int i;
    for (i = 0; i < ICE_MAX; i++) {
        if (ice_blocks[i].on == 0) {
            return i;
        }
    }
    return -1;
}

static void ice_spawn_one(void) {
    int slot = ice_free_slot();
    int tries = 0;
    if (slot < 0) {
        return;
    }
    while (tries < 20) {
        double x = ICE_MARGIN + (rand() % 1000) / 1000.0 * (battle_world_w() - 2 * ICE_MARGIN);
        double y = ICE_MARGIN + (rand() % 1000) / 1000.0 * (battle_world_h() - 2 * ICE_MARGIN);
        tries++;
        if (ice_near_fighter(x, y, 170) == 1 || ice_near_block(x, y, ICE_HALF * 3.2) == 1) {
            continue;
        }
        ice_blocks[slot].on = 1;
        ice_blocks[slot].x = x;
        ice_blocks[slot].y = y;
        ice_blocks[slot].r = ICE_HALF;
        ice_blocks[slot].wall = 0;
        ice_blocks[slot].t = 0;
        ice_blocks[slot].life = ICE_LIFE_MIN + (rand() % 1000) / 1000.0 * (ICE_LIFE_MAX - ICE_LIFE_MIN);
        ice_blocks[slot].a = 0;
        return;
    }
}

/* Normal-theme walls last for the whole solo match. Generate only after both
 * fighters have been placed; leave wide passages around all obstacles. */
static void walls_spawn_solo(void) {
    int slot;
    for (slot = 0; slot < 3; ++slot) {
        int tries;
        for (tries = 0; tries < 80; ++tries) {
            double rx = 25 + rand() % 56, ry = 25 + rand() % 56;
            double margin_x = rx + 100, margin_y = ry + 100;
            double ww = battle_world_w(), wh = battle_world_h();
            if (ww <= 2 * margin_x || wh <= 2 * margin_y) continue;
            double x = margin_x + (rand() % 1000) / 1000.0 * (ww - 2 * margin_x);
            double y = margin_y + (rand() % 1000) / 1000.0 * (wh - 2 * margin_y);
            double bound = sqrt(rx * rx + ry * ry);
            if (ice_near_fighter(x, y, bound + 100) == 1 ||
                ice_near_block(x, y, bound + 200) == 1) continue;
            IceBlock *b = &ice_blocks[slot];
            b->on = b->wall = b->a = 1;
            b->x = x; b->y = y; b->rx = rx; b->ry = ry;
            b->r = fmax(rx, ry); b->t = 0; b->life = 0;
            break;
        }
    }
}

/* Spawn, age and fade the blocks. Called once per battle frame. */
static void ice_tick(void) {
    int i;
    int wanted = ice_active() == 1 ? 1 :
        (game_state == ST_SOLO && winter_theme_on() != 1 && finished == 0 ? 2 : 0);
    if (wanted != obstacle_mode) {
        ice_reset();
        obstacle_mode = wanted;
        if (wanted == 2) walls_spawn_solo();
    }
    if (wanted != 1) return;
    ice_spawn_cd = ice_spawn_cd - dt;
    if (ice_spawn_cd <= 0) {
        ice_spawn_one();
        ice_spawn_cd = ICE_SPAWN_MIN + (rand() % 1000) / 1000.0 * (ICE_SPAWN_MAX - ICE_SPAWN_MIN);
    }
    for (i = 0; i < ICE_MAX; i++) {
        IceBlock *b = &ice_blocks[i];
        if (b->on == 0) {
            continue;
        }
        b->t = b->t + dt;
        if (b->t >= b->life) {
            b->on = 0;
            b->a = 0;
            continue;
        }
        /* Fade in during the first 0.6 s and out during the last 1.2 s. */
        double a = 1;
        if (b->t < 0.6) {
            a = b->t / 0.6;
        } else if (b->life - b->t < 1.2) {
            a = (b->life - b->t) / 1.2;
        }
        b->a = clamp(a, 0, 1);
    }
}

/* Test the same round body used by movement against the obstacle rectangle. */
static double ice_point_overlaps(double x, double y, double half) {
    int i;
    for (i = 0; i < ICE_MAX; i++) {
        IceBlock *b = &ice_blocks[i];
        if (b->on == 0) continue;
        double cx = clamp(x, b->x - obstacle_rx(b), b->x + obstacle_rx(b));
        double cy = clamp(y, b->y - obstacle_ry(b), b->y + obstacle_ry(b));
        double dx = x - cx, dy = y - cy;
        if (dx * dx + dy * dy < half * half - 0.000001) return 1;
    }
    return 0;
}

/* Recover an embedded body to the nearest available candidate outside ALL
 * blocks. A single nearest-face push can be clamped back into a wall at the
 * arena edge, or into a second overlapping obstacle. Four blocks give at most
 * 11 positions per axis, and this search only runs when already embedded. */
static void ice_push_point(double *px, double *py, double half) {
    double xs[3 + 2 * ICE_MAX], ys[3 + 2 * ICE_MAX];
    double minx = half, maxx = battle_world_w() - half;
    double miny = half, maxy = battle_world_h() - half;
    int nx = 0, ny = 0, i, j;
    double best_x = *px, best_y = *py, best_d = 1e100;
    if (ice_point_overlaps(*px, *py, half) == 0 || maxx < minx || maxy < miny) return;
    xs[nx++] = clamp(*px, minx, maxx);
    xs[nx++] = minx; xs[nx++] = maxx;
    ys[ny++] = clamp(*py, miny, maxy);
    ys[ny++] = miny; ys[ny++] = maxy;
    for (i = 0; i < ICE_MAX; i++) {
        IceBlock *b = &ice_blocks[i];
        if (b->on == 0) continue;
        xs[nx++] = clamp(b->x - obstacle_rx(b) - half - 0.05, minx, maxx);
        xs[nx++] = clamp(b->x + obstacle_rx(b) + half + 0.05, minx, maxx);
        ys[ny++] = clamp(b->y - obstacle_ry(b) - half - 0.05, miny, maxy);
        ys[ny++] = clamp(b->y + obstacle_ry(b) + half + 0.05, miny, maxy);
    }
    for (i = 0; i < nx; i++) {
        for (j = 0; j < ny; j++) {
            double dx = xs[i] - *px, dy = ys[j] - *py;
            double d = dx * dx + dy * dy;
            if (d < best_d && ice_point_overlaps(xs[i], ys[j], half) == 0) {
                best_d = d; best_x = xs[i]; best_y = ys[j];
            }
        }
    }
    if (best_d < 1e99) { *px = best_x; *py = best_y; }
}

/* Test a swept round object against one block expanded by its radius. */
static double ice_segment_hit_block(const IceBlock *b, double x0, double y0, double x1, double y1, double rad,
                                    double *at, double *nx, double *ny) {
    double minx = b->x - obstacle_rx(b) - rad;
    double maxx = b->x + obstacle_rx(b) + rad;
    double miny = b->y - obstacle_ry(b) - rad;
    double maxy = b->y + obstacle_ry(b) + rad;
    double dx = x1 - x0;
    double dy = y1 - y0;
    double enter = 0;
    double leave = 1;
    double normal_x = 0;
    double normal_y = 0;
    double t1, t2, n1;

    if (fabs(dx) < 0.000001) {
        if (x0 <= minx || x0 >= maxx) {
            return 0;
        }
    } else {
        t1 = (minx - x0) / dx;
        t2 = (maxx - x0) / dx;
        n1 = -1;
        if (t1 > t2) {
            double tmp = t1;
            t1 = t2;
            t2 = tmp;
            n1 = 1;
        }
        if (t1 > enter) {
            enter = t1;
            normal_x = n1;
            normal_y = 0;
        }
        if (t2 < leave) {
            leave = t2;
        }
        if (enter > leave) {
            return 0;
        }
    }
    if (fabs(dy) < 0.000001) {
        if (y0 <= miny || y0 >= maxy) {
            return 0;
        }
    } else {
        t1 = (miny - y0) / dy;
        t2 = (maxy - y0) / dy;
        n1 = -1;
        if (t1 > t2) {
            double tmp = t1;
            t1 = t2;
            t2 = tmp;
            n1 = 1;
        }
        if (t1 > enter) {
            enter = t1;
            normal_x = 0;
            normal_y = n1;
        }
        if (t2 < leave) {
            leave = t2;
        }
        if (enter > leave) {
            return 0;
        }
    }
    if (leave < 0 || enter > 1) {
        return 0;
    }
    *at = clamp(enter, 0, 1);
    *nx = normal_x;
    *ny = normal_y;
    return 1;
}

/* Return whether a segment reaches ice. Snow effects use this to stop rather
 * than skipping through a block on a long frame. */
static double ice_segment_hits(double x0, double y0, double x1, double y1, double rad) {
    int i;
    for (i = 0; i < ICE_MAX; i++) {
        double at, nx, ny;
        if (ice_blocks[i].on == 1 && ice_segment_hit_block(&ice_blocks[i], x0, y0, x1, y1, rad, &at, &nx, &ny) == 1) {
            return 1;
        }
    }
    return 0;
}

/* Move a fighter without tunnelling through ice. On impact the leftover part
 * of the step is projected along the touched face, so walking diagonally
 * slides around a cube instead of pinning the player in its corner. */
static double ice_move_body(double *px, double *py, double half, double nx, double ny) {
    double x = *px;
    double y = *py;
    double tx = nx;
    double ty = ny;
    double touched = 0;
    int pass;

    ice_push_point(&x, &y, half);
    /* Preserve the intended movement relative to the recovered position. */
    tx += x - *px;
    ty += y - *py;
    for (pass = 0; pass < 3; pass++) {
        double hit_at = 2;
        double hit_nx = 0;
        double hit_ny = 0;
        int i;
        for (i = 0; i < ICE_MAX; i++) {
            double at, normal_x, normal_y;
            if (ice_blocks[i].on == 1 &&
                ice_segment_hit_block(&ice_blocks[i], x, y, tx, ty, half, &at, &normal_x, &normal_y) == 1 &&
                at < hit_at) {
                hit_at = at;
                hit_nx = normal_x;
                hit_ny = normal_y;
            }
        }
        if (hit_at > 1) {
            x = tx;
            y = ty;
            break;
        }
        {
            double dx = tx - x;
            double dy = ty - y;
            double remain_x;
            double remain_y;
            double into;
            x = x + dx * hit_at + hit_nx * 0.05;
            y = y + dy * hit_at + hit_ny * 0.05;
            remain_x = dx * (1 - hit_at);
            remain_y = dy * (1 - hit_at);
            into = remain_x * hit_nx + remain_y * hit_ny;
            if (into < 0) {
                remain_x = remain_x - hit_nx * into;
                remain_y = remain_y - hit_ny * into;
            }
            tx = x + remain_x;
            ty = y + remain_y;
            touched = 1;
        }
        ice_push_point(&x, &y, half);
    }
    *px = clamp(x, half, battle_world_w() - half);
    *py = clamp(y, half, battle_world_h() - half);
    ice_push_point(px, py, half);
    return touched;
}

/* Ice is solid for the enemy too: the bot walks around a cube instead of
 * passing through it, and the swept solver slides it along the touched face
 * so a diagonal approach keeps going around the block. */
static void ice_move_enemy_body(double *px, double *py, double half, double nx, double ny) {
    ice_move_body(px, py, half, nx, ny);
}

/* Steer the bot around an ice cube instead of pushing into it. The cube
 * bends the wanted route along its face towards the shorter way round, so
 * the enemy walks around the block rather than grinding against it. */
static void ice_avoid_vector(double x, double y, double gx, double gy, double *vx, double *vy) {
    int i;
    for (i = 0; i < ICE_MAX; i++) {
        IceBlock *b = &ice_blocks[i];
        double dx, dy, d, reach, k, ux, uy, into, px, py, side, push;
        if (b->on == 0) {
            continue;
        }
        dx = x - b->x;
        dy = y - b->y;
        d = sqrt(dx * dx + dy * dy);
        reach = b->r + 110.0;
        if (d > reach || d < 0.001) {
            continue;
        }
        ux = dx / d;
        uy = dy / d;
        /* How much of the wanted route runs into the cube. */
        into = -((*vx) * ux + (*vy) * uy);
        if (into <= 0) {
            continue; /* the route already misses the cube */
        }
        k = (reach - d) / reach;
        /* Follow the face of the cube towards the goal. */
        px = -uy;
        py = ux;
        side = px * (gx - x) + py * (gy - y);
        if (side < 0) {
            px = -px;
            py = -py;
        }
        push = k * 200.0 * (into > 260.0 ? 1.0 : into / 260.0);
        *vx = *vx + px * push;
        *vy = *vy + py * push;
    }
}

/* Bounce a swept projectile off the first block it reaches. */
static double ice_bounce_ball(double ox, double oy, double *x, double *y, double rad, double *vx, double *vy) {
    double hit_at = 2;
    double hit_nx = 0, hit_ny = 0;
    int i;
    for (i = 0; i < ICE_MAX; i++) {
        double at, nx, ny;
        if (ice_blocks[i].on == 1 &&
            ice_segment_hit_block(&ice_blocks[i], ox, oy, *x, *y, rad, &at, &nx, &ny) == 1 && at < hit_at) {
            hit_at = at;
            hit_nx = nx;
            hit_ny = ny;
        }
    }
    if (hit_at > 1) {
        return 0;
    }
    *x = ox + (*x - ox) * hit_at + hit_nx * 0.01;
    *y = oy + (*y - oy) * hit_at + hit_ny * 0.01;
    if (hit_nx != 0) {
        *vx = -*vx;
    } else {
        *vy = -*vy;
    }
    *vx = *vx * 0.98;
    *vy = *vy * 0.98;
    return 1;
}

/* Light blue, semi-transparent cube with a pale edge highlight. */
static void draw_ice(void) {
    int i;
    for (i = 0; i < ICE_MAX; i++) {
        IceBlock *b = &ice_blocks[i];
        unsigned a, edge, core;
        double inset;
        if (b->on == 0 || b->a <= 0.01) {
            continue;
        }
        if (b->wall == 1) {
            double w = b->rx * 2, h = b->ry * 2;
            double x = b->x - b->rx, y = b->y - b->ry;
            double radius = fmin(14, fmin(w, h) / 2);
            /* An opaque base ensures even transparent texture pixels cannot
             * show the arena. Clip both texture and darkening to the corners. */
            roundrect(x, y, w, h, radius, 0xFF9AA8ADu);
            tex_region_round(x, y, SNOW_TEX, 0, 1, 0, 0, w, h, 0, 0, radius);
            roundrect(x, y, w, h, radius, 0x66000000u);
            /* Thin, inset highlights keep the rounded silhouette intact. */
            roundrect(x + radius, y + 3, fmax(1, w - 2 * radius), 3, 1.5, 0x45FFFFFFu);
            roundrect(x + w - 6, y + radius, 3, fmax(1, h - 2 * radius), 1.5, 0x35FFFFFFu);
            continue;
        }
        a = (unsigned)(int)(0.42 * b->a * 255.0 + 0.5);
        edge = (unsigned)(int)(0.85 * b->a * 255.0 + 0.5);
        core = (unsigned)(int)(0.26 * b->a * 255.0 + 0.5);
        if (a < 1) {
            continue;
        }
        roundrect(b->x - b->r, b->y - b->r, b->r * 2, b->r * 2, 10, (a << 24) | 0x9BD8F7u);
        roundrect_outline(b->x - b->r, b->y - b->r, b->r * 2, b->r * 2, 10, 3, (edge << 24) | 0xE8F6FFu);
        unsigned shine = (unsigned)(0.40 * b->a * 255.0 + 0.5);
        if (shine) {
            roundrect(b->x - b->r + 10, b->y - b->r + 3, fmax(1, b->r * 2 - 20), 3, 1.5, (shine << 24) | 0xFFFFFFu);
            roundrect(b->x + b->r - 6, b->y - b->r + 10, 3, fmax(1, b->r * 2 - 20), 1.5, (shine << 24) | 0xFFFFFFu);
        }
        inset = b->r * 0.45;
        rect(b->x - inset, b->y - inset, inset, inset, (core << 24) | 0xFFFFFFu);
        rect(b->x + inset * 0.2, b->y + inset * 0.2, inset * 0.7, inset * 0.7, (core << 24) | 0xFFFFFFu);
    }
}
