/* Cosmetic-only impacts: fixed pool, deterministic directions, no gameplay RNG. */
#define IMPACT_PARTICLES 72
typedef struct {
    double x, y, vx, vy, age, life, radius;
    int blood;
} ImpactParticle;
static ImpactParticle impact_particles[IMPACT_PARTICLES];
static unsigned impact_next, impact_serial;

static void impact_reset(void) {
    memset(impact_particles, 0, sizeof(impact_particles));
    impact_next = impact_serial = 0;
}
static void impact_emit(double x, double y, double sx, double sy) {
    double direction = atan2(y - sy, x - sx);
    unsigned serial = impact_serial++;
    for (int i = 0; i < 12; ++i) {
        ImpactParticle *p = &impact_particles[impact_next++ % IMPACT_PARTICLES];
        /* Seven quick light flecks and five small blood drops. */
        double phase = (double)((i * 137u + serial * 53u) % 360u) * 0.0174532925199433;
        double angle = direction + sin(phase) * 1.6;
        double speed = (i < 7 ? 95 : 65) + (i * 37u + serial * 11u) % 70u;
        p->x = x; p->y = y;
        p->vx = cos(angle) * speed; p->vy = sin(angle) * speed;
        p->age = 0; p->life = i < 7 ? 0.28 + (i % 3) * 0.04 : 0.48 + (i % 3) * 0.08;
        p->radius = i < 7 ? 2.2 + (i % 3) * 0.5 : 2.1 + (i % 3) * 0.55;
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
        p->vy = p->vy * fmax(0, 1 - step * 3) + (p->blood ? 28 * step : 0);
    }
}
static void draw_impact_particles(void) {
    for (int i = 0; i < IMPACT_PARTICLES; ++i) {
        ImpactParticle *p = &impact_particles[i];
        if (p->life <= 0) continue;
        double fade = clamp(1 - p->age / p->life, 0, 1);
        unsigned a = (unsigned)(fade * 220 + 0.5);
        if (a == 0) continue;
        circle(p->x, p->y, p->radius * (0.65 + 0.35 * fade), (a << 24) | (p->blood ? 0xA81927u : 0xFFD58Bu));
        /* Tiny upper-right reflection shares the scene's sunlight direction. */
        unsigned glint = (unsigned)(fade * (p->blood ? 155 : 230) + 0.5);
        if (glint) circle(p->x + p->radius * 0.24, p->y - p->radius * 0.24,
                          p->radius * 0.30, (glint << 24) | 0xFFFFFFu);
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
