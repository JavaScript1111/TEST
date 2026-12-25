static void draw_vignette(void) {
    double peak = 0.28;
    double low = player_low_hp_amount();
    uint32_t rgb = ((uint32_t)(int)(145 * low + 0.5)) << 16;
    peak += 0.12 * low;
    int steps = 10;
    double sx = screen_w * 0.085 / steps;
    double sy = screen_h * 0.085 / steps;
    int i = 0;
    while (i < steps) {
        double k = (steps - i) / (double)steps;
        unsigned ai = (unsigned)(int)(peak * k * k * 255.0 + 0.5);
        if (ai >= 1) {
            uint32_t c = (((uint32_t)ai) << 24) | rgb;
            double x = i * sx;
            double y = i * sy;
            double w = screen_w - 2 * x;
            double h = screen_h - 2 * y;
            double ih = h - 2 * sy;
            rect(x, y, w, sy, c);
            rect(x, y + h - sy, w, sy, c);
            if (ih > 0) {
                rect(x, y + sy, sx, ih, c);
                rect(x + w - sx, y + sy, sx, ih, c);
            }
        }
        i = i + 1;
    }
}

/* Peak red hit-feedback opacity; an alpha of zero is opaque to the renderer. */
#define HURT_FLASH_ALPHA 0.07
#define HURT_FLASH_RGB 0xB04848

static void draw_hurt_flash(void) {
    unsigned a = (unsigned)(int)(HURT_FLASH_ALPHA * player_hurt_a * 255.0 + 0.5);
    if (a < 1) {
        return;
    }
    rect(0, 0, screen_w, screen_h, (((uint32_t)a) << 24) | HURT_FLASH_RGB);
}

/* Draw pre-HUD screen FX. */
static void draw_screen_fx(void) {
    draw_vignette();
}

/* Record per-frame fighter displacement for motion-blur trails. */
static void motion_blur_track(void) {
    /* Keep the last real displacement while the finisher's shared alpha fades
     * its ghosts. Updating stationary bodies here used to zero the trace in a
     * single frame. */
    if (death_active() == 1) {
        return;
    }
    if (mb_ok == 0) {
        mb_px = player->x;
        mb_py = player->y;
        mb_ex = enemy->x;
        mb_ey = enemy->y;
        mb_dx = 0;
        mb_dy = 0;
        mb_edx = 0;
        mb_edy = 0;
        mb_ok = 1;
        return;
    }
    mb_dx = player->x - mb_px;
    mb_dy = player->y - mb_py;
    mb_edx = enemy->x - mb_ex;
    mb_edy = enemy->y - mb_ey;
    mb_px = player->x;
    mb_py = player->y;
    mb_ex = enemy->x;
    mb_ey = enemy->y;
}
