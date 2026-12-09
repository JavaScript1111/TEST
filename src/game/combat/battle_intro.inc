/* Short fight introduction, matchup title, and the Azum-Astra theme. */

#define BATTLE_INTRO_SECONDS 2.1
#define ECLIPSE_OF_TWO_MUSIC "Eclipse Of Two.wav"
#define ECLIPSE_MUSIC_FADE 0.35

static double battle_intro_t;
static double eclipse_music_ok;
static double eclipse_music_level;

static double battle_intro_active(void) { return battle_intro_t > 0; }

static void battle_intro_reset(void) {
    battle_intro_t = 0;
}

static void battle_intro_start(void) {
    battle_intro_t = BATTLE_INTRO_SECONDS;
}

/* Return 1 only when an Azum fighter and an Astra fighter face each other. */
static double battle_intro_is_eclipse(void) {
    double player_azum = player_class == CLASS_AZUM;
    double player_astra = class_is_astra(player_class);
    if (game_state == ST_SOLO || game_state == ST_BOSS) {
        return (player_azum == 1 && class_is_astra(enemy_class) == 1) ||
                       (player_astra == 1 && enemy_class == CLASS_AZUM)
                   ? 1
                   : 0;
    }
    if (game_state != ST_ONLINE || net_slot() < 0) {
        return 0;
    }
    double slot = 0;
    while (slot < max_players) {
        if (slot != net_slot() && net_player_online(slot) == 1) {
            double rival = net_player_class(slot);
            if (rival == 5) {
                rival = CLASS_ASTRA;
            }
            if ((player_azum == 1 && class_is_astra(rival) == 1) ||
                (player_astra == 1 && rival == CLASS_AZUM)) {
                return 1;
            }
        }
        slot = slot + 1;
    }
    return 0;
}

static const char *battle_intro_title(void) {
    return battle_intro_is_eclipse() == 1 ? "Eclipse Of Two" : "Cubic Survival";
}

/* Tick once per combat frame. Returning 1 keeps input and combat frozen. */
static double battle_intro_tick(void) {
    if (battle_intro_t <= 0) {
        return 0;
    }
    battle_intro_t = tick_down(battle_intro_t);
    /* Once the final countdown frame has expired, let combat update in that
     * same frame. Returning the old active state left one bare arena frame
     * between Cubic Survival's intro and the live battle. */
    return battle_intro_t > 0 ? 1 : 0;
}

static void battle_intro_hold(void) {
    drop_joy();
    player_vel_reset();
    player_block = 0;
    quick_dash_t = 0;
    quick_dash_boost_t = 0;
    cancel_punch_charge();
    punch_lunge_left = 0;
    blk_id = -1;
    queued_punch = 0;
    queued_super = 0;
}

static void draw_battle_intro(void) {
    double elapsed;
    double fade;
    double curtain_alpha;
    const char *title;
    double title_scale;
    uint32_t title_color;
    if (battle_intro_active() == 0) {
        return;
    }
    elapsed = BATTLE_INTRO_SECONDS - battle_intro_t;
    fade = clamp(fmin(elapsed / 0.18, battle_intro_t / 0.22), 0, 1);
    /* pack_c() treats a zero alpha byte as opaque. Do not submit an invisible
     * frame as a black rectangle: that was the one-frame Cubic Survival blink
     * at the beginning/end of the overlay. */
    curtain_alpha = fade * (150.0 / 255.0);
    if (curtain_alpha > 0.001) {
        rect(0, 0, screen_w, screen_h, ui_alpha_color(0x0005070Du, curtain_alpha));
    }
    title = battle_intro_title();
    title_scale = fit_text_scale(title, screen_w - 32, clamp(screen_w / 1000.0, 0.72, 1.25));
    title_color = battle_intro_is_eclipse() == 1 ? 0x00E0B0FFu : 0x00EAF5FFu;
    ctext_scaled(title, screen_h * 0.36, ui_alpha_color(title_color, fade), title_scale);
    int count = (int)ceil(battle_intro_t - 0.000001);
    if (count < 1) {
        count = 1;
    }
    if (count > 3) {
        count = 3;
    }
    const char *number = ds_num_to_string((double)count);
    /* Use an integer scale and pixel-aligned origin so the 3-2-1 stays crisp
     * instead of becoming soft during a fractional pulse animation. */
    double number_scale = screen_w >= 900 ? 2 : 1;
    double number_x = floor((screen_w - text_ink_width(number) * number_scale) / 2 + 0.5);
    double number_y = floor(screen_h * 0.48 + 0.5);
    text_scaled(number, number_x, number_y, ui_alpha_color(0x00FFFFFFu, fade), number_scale);
}

static double eclipse_should_play(void) {
    if ((t_dir == 1 && t_target != game_state) || finished != 0 || event_mode == 1) {
        return 0;
    }
    if (game_state != ST_SOLO && game_state != ST_ONLINE && game_state != ST_BOSS) {
        return 0;
    }
    return battle_intro_is_eclipse();
}

static double eclipse_music_blocks(void) {
    return (eclipse_music_ok == 1 && eclipse_should_play() == 1) || eclipse_music_level > 0;
}

static void eclipse_silence_other_music(void) {
    if (lobby_music_current != NULL && snd_playing(lobby_music_current) == 1) {
        snd_stop(lobby_music_current);
        music_level = 0;
    }
    if (snd_playing(WINTER_JINGLE) == 1) {
        snd_stop(WINTER_JINGLE);
    }
    if (ambient_current != NULL && snd_playing(ambient_current) == 1) {
        snd_stop(ambient_current);
        ambient_level = 0;
    }
}

static void update_eclipse_music(void) {
    double target = clamp(music_volume / 100.0, 0, 1);
    if (eclipse_should_play() == 1) {
        if (eclipse_music_ok != 1) {
            eclipse_music_ok = snd_load(ECLIPSE_OF_TWO_MUSIC);
            if (eclipse_music_ok == 1) {
                ds_log("eclipse: duel theme ready (%s)", ECLIPSE_OF_TWO_MUSIC);
            } else {
                ds_log("eclipse: no duel theme (%s)", ECLIPSE_OF_TWO_MUSIC);
            }
        }
        if (eclipse_music_ok != 1) {
            return;
        }
        eclipse_silence_other_music();
        if (snd_playing(ECLIPSE_OF_TWO_MUSIC) == 0) {
            eclipse_music_level = 0;
            snd_volume(ECLIPSE_OF_TWO_MUSIC, 0);
            if (snd_loop(ECLIPSE_OF_TWO_MUSIC) == 0) {
                eclipse_music_ok = 0;
                return;
            }
        }
        eclipse_music_level = clamp(eclipse_music_level + dt / ECLIPSE_MUSIC_FADE, 0, 1);
        snd_volume(ECLIPSE_OF_TWO_MUSIC, target * eclipse_music_level);
        return;
    }
    if (eclipse_music_ok != 1 || eclipse_music_level <= 0) {
        return;
    }
    eclipse_music_level = clamp(eclipse_music_level - dt / ECLIPSE_MUSIC_FADE, 0, 1);
    snd_volume(ECLIPSE_OF_TWO_MUSIC, target * eclipse_music_level);
    if (eclipse_music_level <= 0 && snd_playing(ECLIPSE_OF_TWO_MUSIC) == 1) {
        snd_stop(ECLIPSE_OF_TWO_MUSIC);
    }
}
