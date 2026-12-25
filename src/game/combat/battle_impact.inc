/* Cosmetic-only impacts: fixed pool, deterministic directions, no gameplay RNG. */
#define IMPACT_PARTICLES 72
typedef struct {
    double x, y, vx, vy, age, life, radius;
    double ox, oy, nx, ny, max_forward;
    int blood, source_kind; /* -3 unknown, -2 enemy, -1 player, >=0 remote slot */
} ImpactParticle;
static ImpactParticle impact_particles[IMPACT_PARTICLES];
static unsigned impact_next, impact_serial;

static void impact_reset(void) {
    memset(impact_particles, 0, sizeof(impact_particles));
    impact_next = impact_serial = 0;
}
/* Emit from the front edge of the struck sprite, towards the attacker.
 * Use the rotated sprite footprint, not its collision box. Bound travel to
 * the near side of the attacker's footprint, never through and behind it. */
static void impact_emit(double x, double y, double sx, double sy, double angle,
                        double scale, double source_scale, int source_kind) {
    double dx = sx - x, dy = sy - y;
    double distance = sqrt(dx * dx + dy * dy);
    if (distance < 0.001) { dx = cos(angle); dy = sin(angle); distance = 0; }
    else { dx /= distance; dy /= distance; }
    double rot = sprite_a(angle), ca = cos(rot), sa = sin(rot);
    double local_x = ca * dx + sa * dy, local_y = -sa * dx + ca * dy;
    double half = 25 * cube_scale * scale * 1.12;
    /* A bounding circle prevents crossing even a rotated attacker. When
     * sprites overlap, stop before the attacker's centre as a fallback. */
    double source_radius = 25 * cube_scale * source_scale * 1.12 * 1.41421356237;
    unsigned serial = impact_serial++;
    for (int i = 0; i < 12; ++i) {
        ImpactParticle *p = &impact_particles[impact_next++ % IMPACT_PARTICLES];
        double phase = (double)((i * 137u + serial * 53u) % 360u) * 0.0174532925199433;
        double side = sin(phase);
        double lateral = side * fmin(half * 0.16, 7);
        double side_lx = ca * (-dy * lateral) + sa * (dx * lateral);
        double side_ly = -sa * (-dy * lateral) + ca * (dx * lateral);
        double ex = fabs(local_x) > 1e-9 ?
                    ((local_x > 0 ? half : -half) - side_lx) / local_x : 1e30;
        double ey = fabs(local_y) > 1e-9 ?
                    ((local_y > 0 ? half : -half) - side_ly) / local_y : 1e30;
        double edge = fmax(0, fmin(ex, ey));
        if (distance > 0) edge = fmin(edge, fmax(0, distance - 3));
        double max_forward = fmax(edge, distance - source_radius - 3);
        double forward_speed = 24 + (i * 17u + serial * 11u) % 28u;
        double side_speed = cos(phase) * (22 + i % 4 * 4);
        p->ox = x; p->oy = y; p->nx = dx; p->ny = dy; p->max_forward = max_forward;
        p->source_kind = source_kind;
        p->x = x + dx * edge - dy * lateral;
        p->y = y + dy * edge + dx * lateral;
        p->vx = dx * forward_speed - dy * side_speed;
        p->vy = dy * forward_speed + dx * side_speed;
        p->age = 0; p->life = i < 7 ? 0.38 + (i % 3) * 0.04 : 0.50 + (i % 3) * 0.08;
        p->radius = i < 7 ? 1.5 + (i % 3) * 0.35 : 1.7 + (i % 3) * 0.35;
        p->blood = i >= 7;
    }
}
static void impact_tick(void) {
    double step = clamp(dt, 0, 0.1);
    for (int i = 0; i < IMPACT_PARTICLES; ++i) {
        ImpactParticle *p = &impact_particles[i];
        if (p->life <= 0) continue;
        p->age += step;
        if (p->age >= p->life) { p->life = 0; continue; }
        p->x += p->vx * step; p->y += p->vy * step;
        p->vx *= fmax(0, 1 - step * 3);
        p->vy = p->vy * fmax(0, 1 - step * 3) + (p->blood ? 20 * step : 0);
        double limit = p->max_forward, sx = 0, sy = 0;
        int source_valid = 0;
        if (p->source_kind == -1 && player != NULL) {
            sx = player->x; sy = player->y; source_valid = 1;
        } else if (p->source_kind == -2 && enemy != NULL) {
            sx = enemy->x; sy = enemy->y; source_valid = 1;
        } else if (p->source_kind >= 0 && p->source_kind < max_players && game_state == ST_ONLINE) {
            double base = p->source_kind * remote_fields;
            if (arr_get(remotes, base) == 1) {
                sx = arr_get(remotes, base + 1); sy = arr_get(remotes, base + 2); source_valid = 1;
            }
        }
        if (source_valid) {
            double source_forward = (sx - p->ox) * p->nx + (sy - p->oy) * p->ny;
            limit = fmin(limit, fmax(0, source_forward - 3));
        }
        double forward = (p->x - p->ox) * p->nx + (p->y - p->oy) * p->ny;
        if (forward > limit) {
            p->x -= (forward - limit) * p->nx;
            p->y -= (forward - limit) * p->ny;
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
