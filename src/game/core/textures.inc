static void load_textures(void) {
    grass_tex_ok = png_load(GRASS);
    ordinary_tex_ok = png_load(ORDINARY_TEX);
    ordinary_punch_tex_ok = png_load(PUNCH_TEX);
    ordinary_gold_tex_ok = png_load(ORDINARY_GOLD_TEX);
    ordinary_gold_punch_tex_ok = png_load(ORDINARY_GOLD_PUNCH_TEX);
    ordinary_garland_tex_ok = png_load(ORDINARY_GARLAND_TEX);
    ordinary_garland_punch_tex_ok = png_load(ORDINARY_GARLAND_PUNCH_TEX);
    azum_tex_ok = png_load(AZUM_TEX);
    azum_punch_tex_ok = png_load(AZUM_PUNCH_TEX);
    png_load(AZUM_MEME_TEX);
    png_load(AZUM_MEME_PUNCH_TEX);
    png_load(AZUM_MEME_AVATAR_TEX);
    azum_zombie_tex_ok = png_load(AZUM_ZOMBIE_TEX);
    azum_zombie_punch_tex_ok = png_load(AZUM_ZOMBIE_PUNCH_TEX);
    santa_tex_ok = png_load(SANTA_TEX);
    santa_punch_tex_ok = png_load(SANTA_PUNCH_TEX);
    santa_arctic_tex_ok = png_load(SANTA_ARCTIC_TEX);
    santa_arctic_punch_tex_ok = png_load(SANTA_ARCTIC_PUNCH_TEX);
    ebuc_tex_ok = png_load(EBUC_TEX);
    ebuc_punch_tex_ok = png_load(EBUC_PUNCH_TEX);
    ebuc_elf_tex_ok = png_load(EBUC_ELF_TEX);
    ebuc_elf_punch_tex_ok = png_load(EBUC_ELF_PUNCH_TEX);
    astra_tex_ok = png_load(ASTRA_TEX);
    astra_punch_tex_ok = png_load(ASTRA_PUNCH_TEX);
    astra_base_tex_ok = png_load(ASTRA_BASE_TEX);
    astra_base_punch_tex_ok = png_load(ASTRA_BASE_PUNCH_TEX);
    astra_arctic_tex_ok = png_load(ASTRA_ARCTIC_TEX);
    astra_arctic_punch_tex_ok = png_load(ASTRA_ARCTIC_PUNCH_TEX);
    png_load(ASTRA_BLOCK_PUNCH_TEX);
    png_load(ASTRA_XASTRA_BLOCK_PUNCH_TEX);
    png_load(ASTRA_ARCTIC_BLOCK_PUNCH_TEX);
    /* Queue all block-hit sprites for GPU upload during startup, not on the
     * first successful parry; otherwise that first hit falls back to a normal
     * punch until the just-requested texture upload completes. */
    (void)tex_ready(ASTRA_BLOCK_PUNCH_TEX);
    (void)tex_ready(ASTRA_XASTRA_BLOCK_PUNCH_TEX);
    (void)tex_ready(ASTRA_ARCTIC_BLOCK_PUNCH_TEX);
    png_load(ASTRA_ARCTIC_CARD_TEX);
    png_load(DESPENSER_TEX);
    png_load(EBUC_ELF_DESPENSER_TEX);
    candy_tex_ok = png_load(CANDY_TEX);
    png_load(EVENT_COLUMNS_TEX);
    png_load(SNOWFLAKE_TEX);
    /* The battle-pass panorama is a UI texture, so preload it before the
     * pass can be opened instead of making its first scroll frame load it. */
    png_load(BATTLE_PASS_BG);
    png_load(BOSS_TEX);
    png_load(BOSS_PUNCH_TEX);
    /* High-resolution class cards are real UI assets, not fallbacks.  Loading
     * them here makes newly added Santa art available in the class list and
     * card-based events from the first frame. */
    png_load(ORDINARY_CARD_TEX);
    png_load(SANTA_CARD_TEX);
    png_load(PLACEHOLDER_CARD_TEX);
    tex_reload_t = 0;
    tex_reload_left = 60;
}

static double flag_live(double flag, const char *name) {
    if (flag != 1) {
        return flag;
    }
    if (tex_ready(name) == 1) {
        return 1;
    }
    return 0;
}

static void recheck_texture_flags(void) {
    grass_tex_ok = flag_live(grass_tex_ok, GRASS);
    ordinary_tex_ok = flag_live(ordinary_tex_ok, ORDINARY_TEX);
    ordinary_punch_tex_ok = flag_live(ordinary_punch_tex_ok, PUNCH_TEX);
    ordinary_gold_tex_ok = flag_live(ordinary_gold_tex_ok, ORDINARY_GOLD_TEX);
    ordinary_gold_punch_tex_ok = flag_live(ordinary_gold_punch_tex_ok, ORDINARY_GOLD_PUNCH_TEX);
    ordinary_garland_tex_ok = flag_live(ordinary_garland_tex_ok, ORDINARY_GARLAND_TEX);
    ordinary_garland_punch_tex_ok = flag_live(ordinary_garland_punch_tex_ok, ORDINARY_GARLAND_PUNCH_TEX);
    azum_tex_ok = flag_live(azum_tex_ok, AZUM_TEX);
    azum_punch_tex_ok = flag_live(azum_punch_tex_ok, AZUM_PUNCH_TEX);
    azum_zombie_tex_ok = flag_live(azum_zombie_tex_ok, AZUM_ZOMBIE_TEX);
    azum_zombie_punch_tex_ok = flag_live(azum_zombie_punch_tex_ok, AZUM_ZOMBIE_PUNCH_TEX);
    santa_tex_ok = flag_live(santa_tex_ok, SANTA_TEX);
    santa_punch_tex_ok = flag_live(santa_punch_tex_ok, SANTA_PUNCH_TEX);
    santa_arctic_tex_ok = flag_live(santa_arctic_tex_ok, SANTA_ARCTIC_TEX);
    santa_arctic_punch_tex_ok = flag_live(santa_arctic_punch_tex_ok, SANTA_ARCTIC_PUNCH_TEX);
    ebuc_tex_ok = flag_live(ebuc_tex_ok, EBUC_TEX);
    ebuc_punch_tex_ok = flag_live(ebuc_punch_tex_ok, EBUC_PUNCH_TEX);
    ebuc_elf_tex_ok = flag_live(ebuc_elf_tex_ok, EBUC_ELF_TEX);
    ebuc_elf_punch_tex_ok = flag_live(ebuc_elf_punch_tex_ok, EBUC_ELF_PUNCH_TEX);
    astra_tex_ok = flag_live(astra_tex_ok, ASTRA_TEX);
    astra_punch_tex_ok = flag_live(astra_punch_tex_ok, ASTRA_PUNCH_TEX);
    astra_base_tex_ok = flag_live(astra_base_tex_ok, ASTRA_BASE_TEX);
    astra_base_punch_tex_ok = flag_live(astra_base_punch_tex_ok, ASTRA_BASE_PUNCH_TEX);
    astra_arctic_tex_ok = flag_live(astra_arctic_tex_ok, ASTRA_ARCTIC_TEX);
    astra_arctic_punch_tex_ok = flag_live(astra_arctic_punch_tex_ok, ASTRA_ARCTIC_PUNCH_TEX);
    candy_tex_ok = flag_live(candy_tex_ok, CANDY_TEX);
    if (winter_theme_on() == 1) {
        snow_tex_ok = flag_live(snow_tex_ok, SNOW_TEX);
        ice_tex_ok = flag_live(ice_tex_ok, ICE_TEX);
    }
}

static double textures_all_ok(void) {
    if (grass_tex_ok == 0 || ordinary_tex_ok == 0 || santa_tex_ok == 0 || ebuc_tex_ok == 0) {
        return 0;
    }
    if (ordinary_punch_tex_ok == 0 || ordinary_gold_tex_ok == 0 || ordinary_gold_punch_tex_ok == 0 ||
        ordinary_garland_tex_ok == 0 || ordinary_garland_punch_tex_ok == 0 || azum_tex_ok == 0 ||
        azum_punch_tex_ok == 0) {
        return 0;
    }
    if (azum_zombie_tex_ok == 0 || azum_zombie_punch_tex_ok == 0) {
        return 0;
    }
    if (astra_tex_ok == 0 || astra_punch_tex_ok == 0 || astra_base_tex_ok == 0 || astra_base_punch_tex_ok == 0 ||
        astra_arctic_tex_ok == 0 || astra_arctic_punch_tex_ok == 0) {
        return 0;
    }
    if (santa_punch_tex_ok == 0 || santa_arctic_tex_ok == 0 || santa_arctic_punch_tex_ok == 0 ||
        ebuc_punch_tex_ok == 0 || candy_tex_ok == 0) {
        return 0;
    }
    if (winter_theme_on() == 1 && (snow_tex_ok == 0 || ice_tex_ok == 0)) {
        return 0;
    }
    return 1;
}

static void reload_textures(void) {
    if (tex_reload_t > 0) {
        tex_reload_t = tex_reload_t - dt;
        return;
    }
    recheck_texture_flags();
    if (tex_reload_left <= 0 && textures_all_ok() == 1) {
        tex_reload_t = tex_reload_slow;
        return;
    }
    if (tex_reload_left > 0) {
        tex_reload_t = 0.5;
        tex_reload_left = tex_reload_left - 1;
    } else {
        tex_reload_t = tex_reload_slow;
    }
    if (grass_tex_ok == 0) {
        grass_tex_ok = png_load(GRASS);
    }
    if (ordinary_gold_tex_ok == 0) {
        ordinary_gold_tex_ok = png_load(ORDINARY_GOLD_TEX);
    }
    if (ordinary_gold_punch_tex_ok == 0) {
        ordinary_gold_punch_tex_ok = png_load(ORDINARY_GOLD_PUNCH_TEX);
    }
    if (ordinary_garland_tex_ok == 0) {
        ordinary_garland_tex_ok = png_load(ORDINARY_GARLAND_TEX);
    }
    if (ordinary_garland_punch_tex_ok == 0) {
        ordinary_garland_punch_tex_ok = png_load(ORDINARY_GARLAND_PUNCH_TEX);
    }
    if (ordinary_tex_ok == 0) {
        ordinary_tex_ok = png_load(ORDINARY_TEX);
    }
    if (santa_tex_ok == 0) {
        santa_tex_ok = png_load(SANTA_TEX);
    }
    if (ebuc_tex_ok == 0) {
        ebuc_tex_ok = png_load(EBUC_TEX);
    }
    if (ordinary_punch_tex_ok == 0) {
        ordinary_punch_tex_ok = png_load(PUNCH_TEX);
    }
    if (azum_tex_ok == 0) {
        azum_tex_ok = png_load(AZUM_TEX);
    }
    if (azum_punch_tex_ok == 0) {
        azum_punch_tex_ok = png_load(AZUM_PUNCH_TEX);
    }
    if (azum_zombie_tex_ok == 0) {
        azum_zombie_tex_ok = png_load(AZUM_ZOMBIE_TEX);
    }
    if (azum_zombie_punch_tex_ok == 0) {
        azum_zombie_punch_tex_ok = png_load(AZUM_ZOMBIE_PUNCH_TEX);
    }
    if (santa_punch_tex_ok == 0) {
        santa_punch_tex_ok = png_load(SANTA_PUNCH_TEX);
    }
    if (santa_arctic_tex_ok == 0) {
        santa_arctic_tex_ok = png_load(SANTA_ARCTIC_TEX);
    }
    if (santa_arctic_punch_tex_ok == 0) {
        santa_arctic_punch_tex_ok = png_load(SANTA_ARCTIC_PUNCH_TEX);
    }
    if (ebuc_punch_tex_ok == 0) {
        ebuc_punch_tex_ok = png_load(EBUC_PUNCH_TEX);
    }
    if (ebuc_elf_tex_ok == 0) {
        ebuc_elf_tex_ok = png_load(EBUC_ELF_TEX);
    }
    if (ebuc_elf_punch_tex_ok == 0) {
        ebuc_elf_punch_tex_ok = png_load(EBUC_ELF_PUNCH_TEX);
    }
    if (astra_tex_ok == 0) {
        astra_tex_ok = png_load(ASTRA_TEX);
    }
    if (astra_punch_tex_ok == 0) {
        astra_punch_tex_ok = png_load(ASTRA_PUNCH_TEX);
    }
    if (astra_base_tex_ok == 0) {
        astra_base_tex_ok = png_load(ASTRA_BASE_TEX);
    }
    if (astra_base_punch_tex_ok == 0) {
        astra_base_punch_tex_ok = png_load(ASTRA_BASE_PUNCH_TEX);
    }
    if (astra_arctic_tex_ok == 0) {
        astra_arctic_tex_ok = png_load(ASTRA_ARCTIC_TEX);
    }
    if (astra_arctic_punch_tex_ok == 0) {
        astra_arctic_punch_tex_ok = png_load(ASTRA_ARCTIC_PUNCH_TEX);
    }
    if (tex_ready(ASTRA_BLOCK_PUNCH_TEX) == 0) {
        png_load(ASTRA_BLOCK_PUNCH_TEX);
    }
    if (tex_ready(ASTRA_XASTRA_BLOCK_PUNCH_TEX) == 0) {
        png_load(ASTRA_XASTRA_BLOCK_PUNCH_TEX);
    }
    if (tex_ready(ASTRA_ARCTIC_BLOCK_PUNCH_TEX) == 0) {
        png_load(ASTRA_ARCTIC_BLOCK_PUNCH_TEX);
    }
    if (tex_ready(DESPENSER_TEX) == 0) {
        png_load(DESPENSER_TEX);
    }
    if (tex_ready(EBUC_ELF_DESPENSER_TEX) == 0) {
        png_load(EBUC_ELF_DESPENSER_TEX);
    }
    if (tex_ready(BATTLE_PASS_BG) == 0) {
        png_load(BATTLE_PASS_BG);
    }
    if (candy_tex_ok == 0) {
        candy_tex_ok = png_load(CANDY_TEX);
    }
    if (winter_theme_on() == 1 && snow_tex_ok == 0) {
        snow_tex_ok = png_load(SNOW_TEX);
    }
    if (winter_theme_on() == 1 && ice_tex_ok == 0) {
        ice_tex_ok = png_load(ICE_TEX);
    }
    if (textures_all_ok() == 1) {
        tex_reload_left = 0;
    }
}

static void apply_winter_theme(void) {
    ds_gfx_set_winter_font((int)winter_theme_on());
    if (winter_theme_on() == 1) {
        snow_tex_ok = png_load(SNOW_TEX);
        ice_tex_ok = png_load(ICE_TEX);
        return;
    }
    snow_tex_ok = 0;
    ice_tex_ok = 0;
}
