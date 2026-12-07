/* Local player ability sound effects. */

/* Play preloaded ability sound if available. */
static void ability_snd(const char *name) {
    if (snd_load(name) == 1) {
        snd_play(name);
    }
}

/* Ability sounds are one-shots, but a long sample can outlive a screen
 * transition. Stop every combat voice together when leaving the fight. */
static void ability_sounds_stop(void) {
    const char *names[] = {
        PUNCH_SOUND, DASH_SOUND, GRAB_SOUND, GIFT_SOUND, STATION_SOUND,
        SNOWFLAKE_SOUND, SNOWBALL_SOUND, BALL_SOUND, SHIELD_SOUND, STRIKE_SOUND,
        BACK_DASH_SOUND, REROLL_SOUND, CANCEL_SOUND, OVERCLOCK_SOUND,
        ZOMBIE_PUNCH_SOUND, ZOMBIE_DASH_SOUND, AZUM_MEME_DASH_SOUND
    };
    int count = (int)(sizeof(names) / sizeof(names[0]));
    int i = 0;
    while (i < count) {
        snd_stop(names[i]);
        i++;
    }
}

/* Preload ability sound samples at startup. */
static void ability_sounds_init(void) {
    const char *names[] = {
        PUNCH_SOUND, DASH_SOUND, GRAB_SOUND, GIFT_SOUND, STATION_SOUND,
        SNOWFLAKE_SOUND, SNOWBALL_SOUND, BALL_SOUND, SHIELD_SOUND, STRIKE_SOUND,
        BACK_DASH_SOUND, REROLL_SOUND, CANCEL_SOUND, OVERCLOCK_SOUND,
        ZOMBIE_PUNCH_SOUND, ZOMBIE_DASH_SOUND, AZUM_MEME_DASH_SOUND
    };
    int count = (int)(sizeof(names) / sizeof(names[0]));
    int i = 0;
    while (i < count) {
        if (snd_load(names[i]) == 1) {
            snd_volume(names[i], 0.8);
        }
        i = i + 1;
    }
}

static double player_is_zombie_azum(void) {
    return player_class == CLASS_AZUM && current_skin() == SKIN_ZOMBIE ? 1 : 0;
}

static double player_is_meme_azum(void) {
    return player_class == CLASS_AZUM && current_skin() == SKIN_MEME &&
                   meme_skin_nick(net_login_nick()) == 1
               ? 1
               : 0;
}

static void punch_snd(void) {
    ability_snd(player_is_zombie_azum() == 1 ? ZOMBIE_PUNCH_SOUND : PUNCH_SOUND);
}

static void dash_snd(void) {
    ability_snd(player_is_zombie_azum() == 1 ? ZOMBIE_DASH_SOUND : DASH_SOUND);
}

/* The Meme shout belongs only to the standard dash ability, not every
 * quick-dash or class-specific escape that reuses dash_snd(). */
static void standard_dash_ability_snd(void) {
    if (player_is_meme_azum() == 1) {
        ability_snd(AZUM_MEME_DASH_SOUND);
    } else {
        dash_snd();
    }
}
