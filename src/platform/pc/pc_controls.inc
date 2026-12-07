/* Translate PC keyboard and mouse combat actions into virtual touch events. */
#define PC_TOUCH_STICK 900
#define PC_TOUCH_ATK 901
#define PC_TOUCH_DASH 902
#define PC_TOUCH_SUPER 903
#define PC_TOUCH_XMAS 904
#define PC_TOUCH_SUPER2 905

static int pc_ctl_stick_on = 0;
static int pc_ctl_atk_down = 0;
static int pc_ctl_dash_down = 0;
static int pc_ctl_super_down = 0;
static int pc_ctl_super2_down = 0;
static int pc_ctl_xmas_down = 0;

#ifdef _WIN32
/* Called when the window loses focus: the game must not keep a key held. */
static void pc_ctl_release_all(void) {
    float x = 0, y = 0;
    if (pc_ctl_stick_on) {
        game_pc_joy(&x, &y, NULL);
        pc_touch(x, y, 1, PC_TOUCH_STICK);
        pc_ctl_stick_on = 0;
    }
    if (pc_ctl_atk_down) {
        game_pc_pads(&x, &y, NULL, NULL, NULL, NULL, NULL);
        /* Focus loss cancels a held charge instead of releasing an unseen hit. */
        pc_touch(x, y, 3, PC_TOUCH_ATK);
        pc_ctl_atk_down = 0;
    }
    if (pc_ctl_dash_down) {
        game_pc_pads(NULL, NULL, NULL, NULL, &x, &y, NULL);
        pc_touch(x, y, 1, PC_TOUCH_DASH);
        pc_ctl_dash_down = 0;
    }
    if (pc_ctl_super_down) {
        game_pc_pads(NULL, NULL, &x, &y, NULL, NULL, NULL);
        pc_touch(x, y, 1, PC_TOUCH_SUPER);
        pc_ctl_super_down = 0;
    }
    if (pc_ctl_super2_down) {
        game_pc_super2_pad(&x, &y, NULL);
        pc_touch(x, y, 1, PC_TOUCH_SUPER2);
        pc_ctl_super2_down = 0;
    }
    if (pc_ctl_xmas_down) {
        game_pc_xmas_pad(&x, &y, NULL);
        pc_touch(x, y, 1, PC_TOUCH_XMAS);
        pc_ctl_xmas_down = 0;
    }
}
#endif

/* Update virtual joystick touch state from directional input vector. */
static void pc_ctl_stick(float dx, float dy) {
    float jx = 0, jy = 0, jr = 70, len;
    if (keyboard_visible() || !game_pc_in_battle()) {
        dx = dy = 0;
    }
    len = dx * dx + dy * dy;
    if (len > 0.0001f) {
        game_pc_joy(&jx, &jy, &jr);
        if (!pc_ctl_stick_on) {
            pc_touch(jx, jy, 0, PC_TOUCH_STICK);
            pc_ctl_stick_on = 1;
        }
        {
            float l = (float)sqrt((double)len);
            pc_touch(jx + dx / l * jr, jy + dy / l * jr, 2, PC_TOUCH_STICK);
        }
    } else if (pc_ctl_stick_on) {
        game_pc_joy(&jx, &jy, NULL);
        pc_touch(jx, jy, 1, PC_TOUCH_STICK);
        pc_ctl_stick_on = 0;
    }
}

static void pc_ctl_pad_touch(int which, int down) {
    float x = 0, y = 0, r = 60;
    int *state = which == 0 ? &pc_ctl_atk_down
                 : which == 1 ? &pc_ctl_dash_down
                 : which == 2 ? &pc_ctl_super_down
                              : &pc_ctl_super2_down;
    int touch_id = which == 0 ? PC_TOUCH_ATK : which == 1 ? PC_TOUCH_DASH : which == 2 ? PC_TOUCH_SUPER : PC_TOUCH_SUPER2;
    if (*state == down)
        return;
    if (keyboard_visible() || !game_pc_in_battle()) {
        /* Release held combat pad when leaving battle or opening text input. */
        down = 0;
        if (*state == down)
            return;
    }
    if (which == 0)
        game_pc_pads(&x, &y, NULL, NULL, NULL, NULL, &r);
    else if (which == 1)
        game_pc_pads(NULL, NULL, NULL, NULL, &x, &y, &r);
    else if (which == 2)
        game_pc_pads(NULL, NULL, &x, &y, NULL, NULL, &r);
    else
        game_pc_super2_pad(&x, &y, &r);
    pc_touch(x, y, down ? 0 : 1, touch_id);
    *state = down;
}

/* C throws a Christmas snowball through the same touch path as the pad. */
static void pc_ctl_snowball(int down) {
    float x = 0, y = 0;
    if (keyboard_visible() || !game_pc_in_battle()) {
        down = 0;
    }
    if (down == pc_ctl_xmas_down) {
        return;
    }
    game_pc_xmas_pad(&x, &y, NULL);
    pc_touch(x, y, down ? 0 : 1, PC_TOUCH_XMAS);
    pc_ctl_xmas_down = down;
}

static void pc_ctl_attack(int down) { pc_ctl_pad_touch(0, down); }
/* E triggers the short dash once; it no longer holds a guard. */
static void pc_ctl_dash(int down) { pc_ctl_pad_touch(1, down); }

/* Trigger super pad only for classes that draw one. */
static void pc_ctl_super(int down) {
    if (down == 0) {
        pc_ctl_pad_touch(2, 0);
        return;
    }
    if (game_pc_has_super())
        pc_ctl_pad_touch(2, 1);
    else
        pc_ctl_super_down = 0;
}

/* R triggers the independently drawn second class super. */
static void pc_ctl_super2(int down) {
    if (down == 0) {
        pc_ctl_pad_touch(3, 0);
        return;
    }
    if (game_pc_has_super())
        pc_ctl_pad_touch(3, 1);
    else
        pc_ctl_super2_down = 0;
}
