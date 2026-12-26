/* Cosmetic-only impacts: fixed pool, deterministic directions, no gameplay RNG. */
#define IMPACT_PARTICLES 72
typedef struct {
    double x, y, angle, half;
} ImpactBox;
typedef struct {
    double x, y, vx, vy, age, life, radius;
    ImpactBox target, source;
    int blood, source_kind, target_kind, stopped;
} ImpactParticle;
static ImpactParticle impact_particles[IMPACT_PARTICLES];
static unsigned impact_next, impact_serial;

static void impact_reset(void) {
    memset(impact_particles, 0, sizeof(impact_particles));
    impact_next = impact_serial = 0;
}
static ImpactBox impact_box(double x, double y, double angle, double scale) {
    ImpactBox box = {x, y, sprite_a(angle), 25 * cube_scale * scale * 1.12};
    return box;
}
/* -3 = fixed snapshot, -2 = solo enemy, -1 = local, >=0 = online slot. */
static void impact_live_box(ImpactBox *box, int kind) {
    if (kind == -1 && player) {
        *box = impact_box(player->x, player->y, player->angle, player_scale);
    } else if (kind == -2 && enemy) {
        *box = impact_box(enemy->x, enemy->y, enemy->angle, enemy_scale);
    } else if (kind >= 0 && kind < max_players && game_state == ST_ONLINE) {
        double base = kind * remote_fields;
        if (arr_get(remotes, base) == 1)
            *box = impact_box(arr_get(remotes, base + 1), arr_get(remotes, base + 2),
                              arr_get(remotes, base + 3), player_scale);
    }
}
static void impact_box_local(const ImpactBox *b, double x, double y, double *lx, double *ly) {
    double c = cos(b->angle), s = sin(b->angle), dx = x - b->x, dy = y - b->y;
    *lx = c * dx + s * dy; *ly = -s * dx + c * dy;
}
static int impact_box_contains(const ImpactBox *b, double x, double y, double pad) {
    double lx, ly;
    impact_box_local(b, x, y, &lx, &ly);
    return fabs(lx) <= b->half + pad && fabs(ly) <= b->half + pad;
}
/* Segment against a rotated and expanded sprite; returns first entry time. */
static double impact_box_entry(const ImpactBox *b, double x0, double y0, double x1, double y1, double pad) {
    double ax, ay, bx, by, lo = 0, hi = 1, h = b->half + pad;
    impact_box_local(b, x0, y0, &ax, &ay);
    impact_box_local(b, x1, y1, &bx, &by);
    double a[2] = {ax, ay}, d[2] = {bx - ax, by - ay};
    for (int k = 0; k < 2; ++k) {
        if (fabs(d[k]) < 1e-9) {
            if (fabs(a[k]) > h) return 2;
        } else {
            double t0 = (-h - a[k]) / d[k], t1 = (h - a[k]) / d[k];
            if (t0 > t1) { double tmp = t0; t0 = t1; t1 = tmp; }
            lo = fmax(lo, t0); hi = fmin(hi, t1);
            if (lo > hi) return 2;
        }
    }
    return hi >= 0 && lo <= 1 ? lo : 2;
}
/* Place pixels at the nearest visible part of the hit-facing edge. When
 * sprites overlap, use an exposed side rather than moving the spawn into the
 * target or hiding it inside the attacker. Fully enclosed targets emit none. */
static void impact_emit(double x, double y, double sx, double sy, double angle,
                        double scale, double source_scale, int source_kind, int target_kind) {
    ImpactBox target = impact_box(x, y, angle, scale);
    ImpactBox source = impact_box(sx, sy, 0, source_scale);
    impact_live_box(&source, source_kind);
    double dx = sx - x, dy = sy - y, distance = sqrt(dx * dx + dy * dy);
    if (distance < 0.001) { dx = cos(angle); dy = sin(angle); }
    else { dx /= distance; dy /= distance; }
    double c = cos(target.angle), s = sin(target.angle);
    double front_x = c * dx + s * dy, front_y = -s * dx + c * dy;
    double edge = target.half / fmax(fabs(front_x), fabs(front_y));
    unsigned serial = impact_serial++;
    for (int i = 0; i < 12; ++i) {
        double phase = (double)((i * 137u + serial * 53u) % 360u) * 0.0174532925199433;
        double radius = i < 7 ? 1.5 + (i % 3) * 0.35 : 1.7 + (i % 3) * 0.35;
        double pad = radius * 1.41421356237 + 0.75;
        double desired_x = x + dx * edge - dy * sin(phase) * target.half * 0.22;
        double desired_y = y + dy * edge + dx * sin(phase) * target.half * 0.22;
        double best = 1e100, px = 0, py = 0, normal_x = 0, normal_y = 0;
        for (int face = 0; face < 4; ++face) {
            double nx = face == 0 ? 1 : face == 1 ? -1 : 0;
            double ny = face == 2 ? 1 : face == 3 ? -1 : 0;
            for (int j = 0; j <= 48; ++j) {
                double along = target.half * (2.0 * j / 48.0 - 1.0);
                double lx = nx * (target.half + pad + 0.2) - ny * along;
                double ly = ny * (target.half + pad + 0.2) + nx * along;
                double wx = x + c * lx - s * ly, wy = y + s * lx + c * ly;
                if (impact_box_contains(&source, wx, wy, pad + 0.2)) continue;
                double ddx = wx - desired_x, ddy = wy - desired_y;
                double score = ddx * ddx + ddy * ddy;
                if (score < best) {
                    best = score; px = wx; py = wy;
                    normal_x = c * nx - s * ny; normal_y = s * nx + c * ny;
                }
            }
        }
        if (best >= 1e99) continue;
        ImpactParticle *p = &impact_particles[impact_next++ % IMPACT_PARTICLES];
        double speed = 24 + (i * 17u + serial * 11u) % 28u;
        double sideways = cos(phase) * (12 + i % 4 * 3);
        p->x = px; p->y = py;
        p->vx = normal_x * speed - normal_y * sideways;
        p->vy = normal_y * speed + normal_x * sideways;
        p->age = 0; p->life = i < 7 ? 0.38 + (i % 3) * 0.04 : 0.50 + (i % 3) * 0.08;
        p->radius = radius; p->blood = i >= 7; p->stopped = 0;
        p->target = target; p->source = source;
        p->source_kind = source_kind; p->target_kind = target_kind;
    }
}
static void impact_tick(void) {
    double step = clamp(dt, 0, 0.1);
    for (int i = 0; i < IMPACT_PARTICLES; ++i) {
        ImpactParticle *p = &impact_particles[i];
        if (p->life <= 0) continue;
        p->age += step;
        if (p->age >= p->life) { p->life = 0; continue; }
        impact_live_box(&p->target, p->target_kind);
        impact_live_box(&p->source, p->source_kind);
        double pad = p->radius * 1.41421356237 + 0.75;
        /* If a fighter moves over a particle, hide it rather than draw it
         * through the body. The pool is cosmetic and resets every fight. */
        if (impact_box_contains(&p->target, p->x, p->y, pad) ||
            impact_box_contains(&p->source, p->x, p->y, pad)) { p->life = 0; continue; }
        if (p->stopped) continue;
        double x1 = p->x + p->vx * step, y1 = p->y + p->vy * step;
        double hit = fmin(impact_box_entry(&p->target, p->x, p->y, x1, y1, pad),
                          impact_box_entry(&p->source, p->x, p->y, x1, y1, pad));
        if (hit <= 1) {
            double t = fmax(0, hit - 0.005);
            p->x += (x1 - p->x) * t; p->y += (y1 - p->y) * t;
            p->vx = p->vy = 0; p->stopped = 1;
        } else {
            p->x = x1; p->y = y1;
            p->vx *= fmax(0, 1 - step * 3);
            p->vy = p->vy * fmax(0, 1 - step * 3) + (p->blood ? 20 * step : 0);
        }
    }
}
static double impact_opacity(const ImpactParticle *p) {
    if (p->life <= 0 || p->age <= 0 || p->age >= p->life) return 0;
    double in = clamp(p->age / 0.08, 0, 1);
    double out = clamp((p->life - p->age) / 0.22, 0, 1);
    in = in * in * (3 - 2 * in);
    out = out * out * (3 - 2 * out);
    return in * out;
}
static void draw_impact_particles(void) {
    for (int i = 0; i < IMPACT_PARTICLES; ++i) {
        ImpactParticle *p = &impact_particles[i];
        double fade = impact_opacity(p);
        if (fade <= 0) continue;
        /* Fighters can move after the effects tick but before rendering. */
        ImpactBox target = p->target, source = p->source;
        impact_live_box(&target, p->target_kind);
        impact_live_box(&source, p->source_kind);
        double pad = p->radius * 1.41421356237 + 0.75;
        if (impact_box_contains(&target, p->x, p->y, pad) ||
            impact_box_contains(&source, p->x, p->y, pad)) continue;
        unsigned a = (unsigned)(fade * 220 + 0.5);
        if (a == 0) continue;
        double r = p->radius;
        rect(p->x-r, p->y-r, r*2, r*2, (a << 24) | (p->blood ? 0xA81927u : 0xFFD58Bu));
        unsigned glint = (unsigned)(fade * (p->blood ? 155 : 230) + 0.5);
        if (glint) rect(p->x, p->y-r, r, fmax(1, r * 0.55), (glint << 24) | 0xFFFFFFu);
    }
}

/* Three ordinary punches, independent of buffs, is an approximate critical HP. */
static double player_critical_hp(void) {
    return player && player->max_hp > 0 ? fmin(player->max_hp, 3 * punch_damage) : 0;
}
static double player_low_hp_amount(void) {
    double critical = player_critical_hp();
    if (critical <= 0 || player->hp <= 0) return 0;
    return clamp((2 * critical - player->hp) / critical, 0, 1);
}
