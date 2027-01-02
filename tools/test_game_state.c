#include <assert.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dirent.h>

#include "game/game.c"

/* test-only views over fighter sprites. */
static const char *fighter_sprite(double cls, double punching, double skin) {
    double look = class_look(cls, skin);
    if (look_ready(look) != 1) {
        return "";
    }
    return look_tex(look, punching == 1);
}

static double class_hp_of(double cls) { return astra_ability_max_hp_for(cls, astra_ability_of(cls, class_skin_of(cls))); }

static double class_power_of(double cls) {
    return astra_ability_punch_damage_for(cls, class_level_of(cls), astra_ability_of(cls, class_skin_of(cls)));
}

static double class_visible_index(double cls) {
    double n = 0;
    double i = 0;
    while (i < class_count) {
        double c = class_at_order(i);
        if (class_visible(c) == 1) {
            if (c == cls) {
                return n;
            }
            n = n + 1;
        }
        i = i + 1;
    }
    return -1;
}

int screen_w = 320;
int screen_h = 180;
double dt = 1.0 / 60.0;
int mouse_clicked;
double ds_mouse_x;
double ds_mouse_y;
Joy joy;

/* --- admin panel test instrumentation -------------------------------- */
#define ADM_COLOR_MAX 16384
static int adm_color_n;
static uint32_t adm_colors[ADM_COLOR_MAX];
static int adm_text_n;
static char adm_text[64][80];
static int adm_rr_n;
static double adm_rr_x, adm_rr_y, adm_rr_w, adm_rr_h;
#define STUB_GRADIENT_MAX 64
static int stub_gradient_n;
static double stub_gradient_x, stub_gradient_y, stub_gradient_w, stub_gradient_h;
static double stub_gradient_xs[STUB_GRADIENT_MAX];
static uint32_t stub_gradient_color;
static uint32_t stub_gradient_colors[STUB_GRADIENT_MAX];
static int fighter_fade_n;
static const char *fighter_fade_name[8];
static double fighter_fade_alpha[8];
static int fighter_region_n;
static const char *fighter_region_name[8];
static double fighter_region_sx[8], fighter_region_sw[8], fighter_region_ox[8];
static double adm_last_circle_r;
static double adm_last_circle_x, adm_last_circle_y;
static int adm_circle_n;
static uint32_t adm_circle_colors[512];
static double adm_circle_xs[512], adm_circle_ys[512], adm_circle_rs[512];
static void adm_record_color(uint32_t c) {
    if (adm_color_n < ADM_COLOR_MAX)
        adm_colors[adm_color_n++] = c;
}
static void adm_record_text(const char *s) {
    if (adm_text_n < 64 && s)
        snprintf(adm_text[adm_text_n++], sizeof(adm_text[0]), "%s", s);
}
#define ADM_RR_COLOR_MAX 512
static int adm_rr_color_n;
static uint32_t adm_rr_colors[ADM_RR_COLOR_MAX];
static void adm_record_rr_color(uint32_t c) {
    if (adm_rr_color_n < ADM_RR_COLOR_MAX)
        adm_rr_colors[adm_rr_color_n++] = c;
}
static void adm_reset_log(void) {
    adm_color_n = 0;
    adm_text_n = 0;
    adm_rr_n = 0;
    adm_rr_color_n = 0;
    adm_circle_n = 0;
    stub_gradient_n = 0;
    fighter_region_n = 0;
}
static int adm_has_text(const char *needle) {
    for (int i = 0; i < adm_text_n; i++)
        if (strstr(adm_text[i], needle))
            return 1;
    return 0;
}
static int adm_has_rgb(uint32_t rgb) {
    for (int i = 0; i < adm_color_n; i++)
        if ((adm_colors[i] & 0xFFFFFFu) == (rgb & 0xFFFFFFu))
            return 1;
    return 0;
}
/* the panel paints no half-transparent shapes: fills and outlines are either
 * fully opaque (alpha 0xff) or the plain no-alpha colour the game uses. */
static int adm_all_flat(void) {
    for (int i = 0; i < adm_rr_color_n; i++) {
        uint32_t a = adm_rr_colors[i] >> 24;
        if (a != 0 && a != 0xFF)
            return 0;
    }
    return 1;
}
static int adm_has_black_fill(void) {
    for (int i = 0; i < adm_rr_color_n; i++)
        if ((adm_rr_colors[i] & 0xFFFFFF) == 0x000000)
            return 1;
    return 0;
}
static int adm_fill_count(uint32_t c) {
    int n = 0;
    for (int i = 0; i < adm_rr_color_n; i++)
        if ((adm_rr_colors[i] & 0xFFFFFF) == c)
            n++;
    return n;
}
static int adm_all_black_or_white(void) {
    for (int i = 0; i < adm_color_n; i++) {
        uint32_t rgb = adm_colors[i] & 0xFFFFFFu;
        if (rgb != 0x000000u && rgb != 0xFFFFFFu && rgb != 0x303030u && rgb != 0x454545u && rgb != 0x888888u)
            return 0;
    }
    for (int i = 0; i < adm_rr_color_n; i++) {
        uint32_t rgb = adm_rr_colors[i] & 0xFFFFFFu;
        if (rgb != 0x000000u && rgb != 0xFFFFFFu && rgb != 0x303030u && rgb != 0x454545u && rgb != 0x888888u)
            return 0;
    }
    return 1;
}

/* the players tab reads the ban list through these: a tiny in-memory list. */
static char stub_bans[8][24];
static int stub_ban_n;
static char stub_nicks[4][24];
static char stub_last_chat[128];
static uint32_t stub_circle_color;

static int ground_texture_missing;
static int ground_tiles;
static int ground_fills;
static uint32_t last_ground_fill;
static const char *last_ground;
static int lobby_playing;
static int winter_playing;
static int winter_loop_calls;
static int snowflake_draws;
static int snowflake_tinted;
static int winter_rain_draws;
static int winter_hail_draws;
static int sunlight_draws;
static double sunlight_strengths[16];
static uint32_t snowflake_tint_color;
static double snowflake_tint_scale;
static double snowflake_centres[64];
static int snowflake_centre_n;
static int star_line_count;
static double star_max_y;
static double star_min_x;
/* a stroke whose both ends sit on one circle around the fx centre is a piece
 * of a ring. the codecracker ult must not draw any of those. */
static int fx_orbit_lines;
static double fx_center_x = 200;
static double fx_center_y = 200;

struct DSArray {
    double *data;
    size_t length;
    size_t capacity;
};

DSArray *arr_new(void) {
    DSArray *array = calloc(1, sizeof(*array));
    assert(array);
    return array;
}

void arr_push(DSArray *array, double value) {
    if (array->length == array->capacity) {
        size_t capacity = array->capacity ? array->capacity * 2 : 8;
        double *data = realloc(array->data, capacity * sizeof(*data));
        assert(data);
        array->data = data;
        array->capacity = capacity;
    }
    array->data[array->length++] = value;
}

double arr_get(DSArray *array, double index) {
    size_t position = (size_t)index;
    return array && position < array->length ? array->data[position] : 0;
}

void arr_set(DSArray *array, double index, double value) {
    size_t position = (size_t)index;
    while (array->length <= position)
        arr_push(array, 0);
    array->data[position] = value;
}

double arr_len(DSArray *array) {
    return array ? (double)array->length : 0;
}

double clamp(double value, double low, double high) {
    return value < low ? low : value > high ? high : value;
}

void arr_clear(DSArray *array) {
    if (array)
        array->length = 0;
}

void arr_free(DSArray *array) {
    if (!array)
        return;
    free(array->data);
    free(array);
}

void ds_runtime_error(const char *format, ...) {
    (void)format;
    abort();
}

void ds_log(const char *format, ...) {
    (void)format;
}
void ds_gfx_gray(double on) {
    (void)on;
}
static int stub_winter_font;
void ds_gfx_set_winter_font(int winter) {
    stub_winter_font = winter ? 1 : 0;
}
int ds_gfx_winter_font(void) {
    return stub_winter_font;
}
void ds_gfx_shake(double amp, double seconds) {
    (void)amp;
    (void)seconds;
}
static double stub_world_offset_x, stub_world_offset_y;
void ds_gfx_world_offset(double x, double y) {
    stub_world_offset_x = x;
    stub_world_offset_y = y;
}
static int stub_scissor_calls;
static int stub_scissor_active;
void ds_gfx_scissor(double x, double y, double w, double h) {
    (void)x;
    (void)y;
    stub_scissor_calls++;
    stub_scissor_active = (w > 0.0 && h > 0.0) ? 1 : 0;
}
double dist(double x, double y, double a, double b) {
    return hypot(x - a, y - b);
}
double ds_mod(double value, double divisor) {
    return (double)((int)value % (int)divisor);
}
/* real frame length, the number the fps counter reads from the engine. */
static double stub_frame_seconds;
double ds_frame_seconds(void) { return stub_frame_seconds; }
static int stub_game_exit_requested = 0;
void ds_request_game_exit(void) { stub_game_exit_requested = 1; }
int ds_game_exit_requested(void) { return stub_game_exit_requested; }
void ds_clear_game_exit(void) { stub_game_exit_requested = 0; }
int str_eq(const char *a, const char *b) {
    return a && b && strcmp(a, b) == 0 ? 1 : 0;
}
double str_len(const char *s) {
    return s ? (double)strlen(s) : 0;
}
/* string join as in the runtime: two alternating buffers, so that
 * ds_concat(ds_concat(a, b), c) does not overwrite itself. */
char *ds_concat(const char *left, const char *right) {
    static char buffers[4][512];
    static int turn = 0;
    turn = (turn + 1) & 3;
    snprintf(buffers[turn], sizeof(buffers[turn]), "%s%s", left ? left : "", right ? right : "");
    return buffers[turn];
}
/* keyboard stub with a real buffer: the admin nick field is driven through the
 * same calls the platform keyboard uses. */
static char stub_kb[128];
static int stub_kb_visible;
void keyboard_hide(void) { stub_kb_visible = 0; }
void keyboard_clear(void) { stub_kb[0] = 0; }
void keyboard_show(void) { stub_kb_visible = 1; }
int keyboard_visible(void) { return stub_kb_visible; }
void keyboard_get_text_to(char *dst, size_t cap) {
    if (dst && cap)
        snprintf(dst, cap, "%s", stub_kb);
}
void keyboard_type(const char *text) { snprintf(stub_kb, sizeof(stub_kb), "%s", text ? text : ""); }
void keyboard_backspace(void) {
    size_t len = strlen(stub_kb);
    if (len > 0)
        stub_kb[len - 1] = 0;
}
int keyboard_enter_pressed(void) { return 0; }
int keyboard_uses_editor(void) { return 0; }
void keyboard_tick(uint64_t now_ms) { (void)now_ms; }
void keyboard_cancel_repeat(void) { }
int keyboard_handle_key(int keycode, int action, int meta) {
    (void)keycode;
    (void)action;
    (void)meta;
    return 0;
}
static void stub_kb_set(const char *text) { snprintf(stub_kb, sizeof(stub_kb), "%s", text ? text : ""); }
static double stub_net_slot = -1;
static double stub_online[4];
static double stub_chat_count;
static char stub_chat_keys[4][28];
static char stub_chat_uids[4][24];
static char stub_chat_texts[4][64];
static double stub_level[4];
static double stub_grab[4];
static double stub_gx[4];
static double stub_gy[4];
static double stub_gdx[4];
static double stub_gdy[4];
double net_slot(void) {
    return stub_net_slot;
}
static double stub_class[4];
static double stub_hp[4];
double net_player_online(double slot) {
    return stub_online[(int)slot];
}
double net_player_hp(double slot) {
    return stub_hp[(int)slot];
}
double net_player_class(double slot) {
    return stub_class[(int)slot];
}
double net_player_level(double slot) {
    return stub_level[(int)slot];
}
double net_player_grab(double slot) {
    return stub_grab[(int)slot];
}
double net_player_grab_x(double slot) {
    return stub_gx[(int)slot];
}
double net_player_grab_y(double slot) {
    return stub_gy[(int)slot];
}
double net_player_grab_dx(double slot) {
    return stub_gdx[(int)slot];
}
double net_player_grab_dy(double slot) {
    return stub_gdy[(int)slot];
}
static double stub_pub_hp = -1, stub_pub_alive = -1;
static int stub_pub_calls = 0;
void net_publish(double x, double y, double angle, double hp, double alive) {
    (void)x;
    (void)y;
    (void)angle;
    stub_pub_hp = hp;
    stub_pub_alive = alive;
    stub_pub_calls++;
}
void net_publish_block(double on) { (void)on; }
void net_publish_codecracker_super(double on) { (void)on; }
void net_publish_punch(double x, double y, double dx, double dy, double punch) {
    (void)x;
    (void)y;
    (void)dx;
    (void)dy;
    (void)punch;
}
void net_publish_turrets(double x1, double y1, double hp1, double x2, double y2, double hp2, double x3, double y3,
                         double hp3, double count) {
    (void)x1;
    (void)y1;
    (void)hp1;
    (void)x2;
    (void)y2;
    (void)hp2;
    (void)x3;
    (void)y3;
    (void)hp3;
    (void)count;
}
void net_publish_universe(double x, double y, double counter) {
    (void)x;
    (void)y;
    (void)counter;
}
void net_publish_dash(double x, double y, double dx, double dy, double dash) {
    (void)x;
    (void)y;
    (void)dx;
    (void)dy;
    (void)dash;
}
void net_publish_grab(double x, double y, double dx, double dy, double grab) {
    (void)x;
    (void)y;
    (void)dx;
    (void)dy;
    (void)grab;
}
static double stub_crash[4];
void net_publish_crash(double crash) {
    stub_crash[0] = crash;
}
double net_player_crash(double slot) { return stub_crash[(int)slot]; }
static double stub_form[4], stub_invis[4], stub_pubcls[4];
void net_publish_form(double form) {
    stub_form[0] = form;
}
void net_publish_invis(double on) { stub_invis[0] = on; }
void net_publish_cls(double cls) { stub_pubcls[0] = cls; }
double net_player_form(double slot) { return stub_form[(int)slot]; }
double net_player_invis(double slot) { return stub_invis[(int)slot]; }
static double stub_brick[4], stub_bkx[4], stub_bky[4], stub_bkdx[4], stub_bkdy[4];
void net_publish_brick(double x, double y, double dx, double dy, double shot) {
    (void)x;
    (void)y;
    (void)dx;
    (void)dy;
    (void)shot;
}
void net_publish_snow(double x, double y, double dx, double dy, double shot) {
    (void)x;
    (void)y;
    (void)dx;
    (void)dy;
    (void)shot;
}
void net_publish_thud(double seq) { (void)seq; }
static double stub_xball[4], stub_xbx[4], stub_xby[4], stub_xbdx[4], stub_xbdy[4];
static double stub_published_xball_dx, stub_published_xball_dy;
void net_publish_xball(double x, double y, double dx, double dy, double shot) {
    (void)x; (void)y; (void)shot;
    stub_published_xball_dx = dx;
    stub_published_xball_dy = dy;
}
double net_player_xball(double slot) { return stub_xball[(int)slot]; }
double net_player_xball_x(double slot) { return stub_xbx[(int)slot]; }
double net_player_xball_y(double slot) { return stub_xby[(int)slot]; }
double net_player_xball_dx(double slot) { return stub_xbdx[(int)slot]; }
double net_player_xball_dy(double slot) { return stub_xbdy[(int)slot]; }
double net_player_brick(double slot) { return stub_brick[(int)slot]; }
double net_player_brick_x(double slot) { return stub_bkx[(int)slot]; }
double net_player_brick_y(double slot) { return stub_bky[(int)slot]; }
double net_player_brick_dx(double slot) { return stub_bkdx[(int)slot]; }
double net_player_brick_dy(double slot) { return stub_bkdy[(int)slot]; }
static double stub_universe[4], stub_ux[4], stub_uy[4];
static double stub_snow[4], stub_sx[4], stub_sy[4], stub_sdx[4], stub_sdy[4];
static double stub_dash[4], stub_thud[4], stub_cc_super[4];
static double stub_rx[4], stub_ry[4], stub_ra[4], stub_ralive[4], stub_rpunch[4], stub_rskin[4];
double net_player_universe(double slot) { return stub_universe[(int)slot]; }
double net_player_universe_x(double slot) { return stub_ux[(int)slot]; }
double net_player_universe_y(double slot) { return stub_uy[(int)slot]; }
double net_player_snow(double slot) { return stub_snow[(int)slot]; }
double net_player_snow_x(double slot) { return stub_sx[(int)slot]; }
double net_player_snow_y(double slot) { return stub_sy[(int)slot]; }
double net_player_snow_dx(double slot) { return stub_sdx[(int)slot]; }
double net_player_snow_dy(double slot) { return stub_sdy[(int)slot]; }
double net_player_dash(double slot) { return stub_dash[(int)slot]; }
double net_player_thud(double slot) { return stub_thud[(int)slot]; }
double net_player_x(double slot) { return stub_rx[(int)slot]; }
double net_player_y(double slot) { return stub_ry[(int)slot]; }
double net_player_angle(double slot) { return stub_ra[(int)slot]; }
double net_player_alive(double slot) { return stub_ralive[(int)slot]; }
double net_player_punch(double slot) { return stub_rpunch[(int)slot]; }
double net_player_skin(double slot) { return stub_rskin[(int)slot]; }
double net_player_punch_x(double slot) { return stub_rx[(int)slot]; }
double net_player_punch_y(double slot) { return stub_ry[(int)slot]; }
double net_player_punch_dx(double slot) { (void)slot; return 1; }
double net_player_punch_dy(double slot) { (void)slot; return 0; }
void net_mark_achievement_flag(double flag) {
    (void)flag;
}
void net_save_azum_revives(double value) {
    (void)value;
}
double stub_bpx = 0;
double net_load_bp_level(void) {
    return bp_claimed;
}
void net_set_bp_xp(double v) {
    if (v > stub_bpx)
        stub_bpx = v;
}
double net_load_bp_xp(void) {
    return stub_bpx;
}
void net_set_class(double value) {
    (void)value;
}
void net_set_level(double value) {
    (void)value;
}
void net_set_skin(double value) {
    (void)value;
}
void net_save_astra(double owned, double level, double unlocked) {
    (void)owned;
    (void)level;
    (void)unlocked;
}
static double stub_login_status;
static char stub_login_nick[24];
static char stub_login_pass[24];
const char *net_player_nick(double slot) {
    int i = (int)slot;
    return (i >= 0 && i < 4) ? stub_nicks[i] : "";
}
/* extra account password: device-only hash, kept in a plain stub variable. */
static int stub_pin2;
double net_load_pin2(void) { return (double)stub_pin2; }
int net_save_pin2(int hash) { stub_pin2 = hash > 0 ? hash : 0; return 1; }

/* in-memory complaints so the owner screen can be exercised without network. */
static int stub_report_n;
static const char *stub_report_from[8], *stub_report_to[8], *stub_report_text[8], *stub_report_room[8];
double net_report_send(const char *target, const char *text, const char *room) {
    (void)text;
    (void)room;
    if (target && *target && stub_report_n < 8) {
        stub_report_from[stub_report_n] = "Tester";
        stub_report_to[stub_report_n] = target;
        stub_report_text[stub_report_n] = "rude";
        stub_report_room[stub_report_n] = "main";
        stub_report_n++;
    }
    return 1;
}
void net_reports_fetch(void) {}
double net_reports_status(void) { return 2; }
double net_reports_count(void) { return (double)stub_report_n; }
const char *net_report_from(double idx) { return idx >= 0 && idx < stub_report_n ? stub_report_from[(int)idx] : ""; }
const char *net_report_target(double idx) { return idx >= 0 && idx < stub_report_n ? stub_report_to[(int)idx] : ""; }
const char *net_report_text(double idx) { return idx >= 0 && idx < stub_report_n ? stub_report_text[(int)idx] : ""; }
const char *net_report_room(double idx) { return idx >= 0 && idx < stub_report_n ? stub_report_room[(int)idx] : ""; }
const char *net_report_key(double idx) { (void)idx; return "1_1"; }
void net_report_delete(double idx) {
    int i = (int)idx;
    if (i < 0 || i >= stub_report_n) return;
    while (i + 1 < stub_report_n) {
        stub_report_from[i] = stub_report_from[i + 1];
        stub_report_to[i] = stub_report_to[i + 1];
        stub_report_text[i] = stub_report_text[i + 1];
        stub_report_room[i] = stub_report_room[i + 1];
        i++;
    }
    stub_report_n--;
}

void net_ban_set(const char *nick, double banned) {
    int i, j = 0;
    if (!nick || !*nick)
        return;
    for (i = 0; i < stub_ban_n; i++) {
        if (strcmp(stub_bans[i], nick) == 0)
            continue;
        if (j != i)
            memcpy(stub_bans[j], stub_bans[i], sizeof(stub_bans[0]));
        j++;
    }
    stub_ban_n = j;
    if (banned >= 0.5 && stub_ban_n < 8) {
        memset(stub_bans[stub_ban_n], 0, sizeof(stub_bans[0]));
        snprintf(stub_bans[stub_ban_n], sizeof(stub_bans[0]), "%s", nick);
        stub_ban_n++;
    }
}
char *ds_num_to_string(double number) {
    static char buffers[4][24];
    static int turn = 0;
    turn = (turn + 1) & 3;
    snprintf(buffers[turn], sizeof(buffers[turn]), "%.0f", number);
    return buffers[turn];
}
void net_chat_send(const char *text) {
    snprintf(stub_last_chat, sizeof(stub_last_chat), "%s", text ? text : "");
}
double net_login_status(void) {
    return stub_login_status;
}
const char *net_login_nick(void) {
    return stub_login_nick;
}
const char *net_login_pass(void) {
    return stub_login_pass;
}
static char last_bye[256];
static int bye_calls;
void bye_notice_show(const char *text) {
    bye_calls++;
    snprintf(last_bye, sizeof(last_bye), "%s", text ? text : "");
}
static int fx_ring_count;
static int fx_big_circle_count;
static int wheel_outline_capture;
static int wheel_capture_line_n;
static uint32_t wheel_capture_line_color[16];
static float wheel_capture_line_width[16];
static float wheel_capture_line_x1[16];
static int wheel_capture_ring_n;
static uint32_t wheel_capture_ring_color[4];
static float wheel_capture_ring_width[4];
static int emerald_tint_draws;
static uint32_t last_emerald_tint;
void ring(float x, float y, float r, float t, uint32_t color) {
    fx_ring_count++;
    (void)x;
    (void)y;
    (void)r;
    if (wheel_outline_capture && wheel_capture_ring_n < 4) {
        wheel_capture_ring_color[wheel_capture_ring_n] = color;
        wheel_capture_ring_width[wheel_capture_ring_n] = t;
        wheel_capture_ring_n++;
    }
    adm_record_color(color);
}
void tex_tint(float x, float y, const char *name, float angle, float scale, uint32_t color) {
    (void)y;
    (void)angle;
    (void)scale;
    ground_tiles++;
    last_ground = name;
    if (name && strcmp(name, "gift_emerald.png") == 0) {
        emerald_tint_draws++;
        last_emerald_tint = color;
    }
    if (name && SNOWFLAKE_TEX && strcmp(name, SNOWFLAKE_TEX) == 0) {
        snowflake_tinted++;
        snowflake_tint_color = color;
        snowflake_tint_scale = scale;
        snowflake_draws++;
        if (snowflake_centre_n < 64) {
            snowflake_centres[snowflake_centre_n++] = x + 26.0 * scale;
        }
    }
}
void tex_sunlight_strength(float x, float y, const char *name, float angle, float scale, float strength) {
    (void)x;
    (void)y;
    (void)name;
    (void)angle;
    (void)scale;
    if (sunlight_draws < (int)(sizeof(sunlight_strengths) / sizeof(sunlight_strengths[0]))) {
        sunlight_strengths[sunlight_draws] = strength;
    }
    sunlight_draws++;
}
void tex_sunlight(float x, float y, const char *name, float angle, float scale) {
    tex_sunlight_strength(x, y, name, angle, scale, 1.0f);
}
void net_mark_progress_synced(void) {}
void net_progress_flush(void) {}
double stub_last_bp = -1;
void net_save_progress_all(double a, double b, double c, double d, double e, double f, double g, double h, double i,
                           double j, double k, double l, double m, double n, double o, double p, double q, double r) {
    stub_last_bp = q; /* bp_level: claimed tiers of the battle pass */
    (void)a;
    (void)b;
    (void)c;
    (void)d;
    (void)e;
    (void)f;
    (void)g;
    (void)h;
    (void)i;
    (void)j;
    (void)k;
    (void)l;
    (void)m;
    (void)n;
    (void)o;
    (void)p;
    (void)r;
}

int snd_load(const char *name) {
    return name && *name;
}
char stub_last_snd[64] = "";
static int stub_snd_play_count;
int snd_play(const char *name) {
    stub_snd_play_count++;
    if (name) {
        snprintf(stub_last_snd, sizeof(stub_last_snd), "%s", name);
    }
    return 1;
}
static int lobby_winter_playing = 0;
static int ambient_playing = 0;
static double ambient_vol = 0;
static const char *ambient_current_track = NULL; /* set by snd_loop */
static int disco_playing = 0;
static int disco_loop_calls = 0;
static int disco_loop_flag = 0;
static double disco_vol = 0;
static int eclipse_playing = 0;
static int eclipse_loop_calls = 0;
static double eclipse_vol = 0;
int snd_loop(const char *name) {
    if (name && LOBBY_MUSIC && strcmp(name, LOBBY_MUSIC) == 0) {
        lobby_playing = 1;
    }
    if (name && LOBBY_MUSIC_WINTER && strcmp(name, LOBBY_MUSIC_WINTER) == 0)
        lobby_winter_playing = 1;
    if (name && WINTER_JINGLE && strcmp(name, WINTER_JINGLE) == 0) {
        winter_playing = 1;
        winter_loop_calls++;
    }
    if (name && strcmp(name, DISCO_MUSIC) == 0) {
        disco_playing = 1;
        disco_loop_calls++;
        disco_loop_flag = 1;
    }
    if (name && strcmp(name, ECLIPSE_OF_TWO_MUSIC) == 0) {
        eclipse_playing = 1;
        eclipse_loop_calls++;
    }
    if (name && (strcmp(name, AMBIENT_ORDINARY) == 0 || strcmp(name, AMBIENT_WINTER) == 0)) {
        ambient_playing = 1;
        ambient_current_track = name;
    }
    return 1;
}
int snd_playing(const char *name) {
    if (name && LOBBY_MUSIC && strcmp(name, LOBBY_MUSIC) == 0)
        return lobby_playing;
    if (name && LOBBY_MUSIC_WINTER && strcmp(name, LOBBY_MUSIC_WINTER) == 0)
        return lobby_winter_playing;
    if (name && WINTER_JINGLE && strcmp(name, WINTER_JINGLE) == 0)
        return winter_playing;
    if (name && strcmp(name, DISCO_MUSIC) == 0) return disco_playing;
    if (name && strcmp(name, ECLIPSE_OF_TWO_MUSIC) == 0) return eclipse_playing;
    if (name && (strcmp(name, AMBIENT_ORDINARY) == 0 || strcmp(name, AMBIENT_WINTER) == 0))
        return ambient_playing;
    return 0;
}
void snd_stop(const char *name) {
    if (name && LOBBY_MUSIC && strcmp(name, LOBBY_MUSIC) == 0)
        lobby_playing = 0;
    if (name && LOBBY_MUSIC_WINTER && strcmp(name, LOBBY_MUSIC_WINTER) == 0)
        lobby_winter_playing = 0;
    if (name && WINTER_JINGLE && strcmp(name, WINTER_JINGLE) == 0)
        winter_playing = 0;
    if (name && strcmp(name, DISCO_MUSIC) == 0) disco_playing = 0;
    if (name && strcmp(name, ECLIPSE_OF_TWO_MUSIC) == 0) eclipse_playing = 0;
    if (name && (strcmp(name, AMBIENT_ORDINARY) == 0 || strcmp(name, AMBIENT_WINTER) == 0))
        ambient_playing = 0;
}
void snd_volume(const char *name, double volume) {
    if (name && strcmp(name, DISCO_MUSIC) == 0) disco_vol = volume;
    if (name && strcmp(name, ECLIPSE_OF_TWO_MUSIC) == 0) eclipse_vol = volume;
    if (name && ambient_current_track && strcmp(name, ambient_current_track) == 0)
        ambient_vol = volume;
}

int tex_ready(const char *name) {
    return name && *name && !ground_texture_missing;
}

void rect(float x, float y, float width, float height, uint32_t color) {
    (void)x;
    (void)y;
    (void)width;
    (void)height;
    last_ground_fill = color;
    ground_fills++;
    adm_record_color(color);
}

/* added for the admin panel: the game only needs these on screen, the host
 * test just records what was drawn. */
static double stub_enemy_hp_fill_x;
void roundrect(float x, float y, float w, float h, float rad, uint32_t color) {
    (void)rad;
    adm_record_color(color);
    adm_record_rr_color(color);
    if ((color & 0xFFFFFFu) == 0xE94560u) {
        stub_enemy_hp_fill_x = x;
    }
    if (adm_rr_n == 0) {
        adm_rr_x = x;
        adm_rr_y = y;
        adm_rr_w = w;
        adm_rr_h = h;
    }
    adm_rr_n++;
}
static int stub_round_sunlight_n;
void roundrect_sunlight(float x, float y, float w, float h, float rad, float strength) {
    (void)x;
    (void)y;
    (void)w;
    (void)h;
    (void)rad;
    if (strength > 0) stub_round_sunlight_n++;
}

static float stub_text_x;
static float stub_text_y;
static float stub_text_scale;
/* position of the last drawn line that contains a watched word. */
static char stub_watch_name[32];
static float stub_watch_x;
static float stub_watch_y;
static float stub_watch_scale;
static int stub_watch_hit;
static void text_watch(const char *name) {
    snprintf(stub_watch_name, sizeof(stub_watch_name), "%s", name ? name : "");
    stub_watch_hit = 0;
}
void text_scaled(const char *s, float x, float y, uint32_t c, float scale) {
    stub_text_x = x;
    stub_text_y = y;
    stub_text_scale = scale;
    if (stub_watch_name[0] && s && strstr(s, stub_watch_name)) {
        stub_watch_x = x;
        stub_watch_y = y;
        stub_watch_scale = scale;
        stub_watch_hit = 1;
    }
    adm_record_text(s);
    adm_record_color(c);
}

/* rainbow lettering runs through the engine's own command in the game, so the
 * host build only needs a stub that records the line. */
static int rainbow_text_n;
static char rainbow_text[16][48];
void text_rainbow(const char *s, float x, float y, float scale, float hue) {
    (void)x;
    (void)y;
    (void)scale;
    (void)hue;
    if (s && rainbow_text_n < 16)
        snprintf(rainbow_text[rainbow_text_n++], sizeof(rainbow_text[0]), "%s", s);
}

static int shimmer_text_n;
void text_shimmer(const char *s, float x, float y, uint32_t c, float scale, float phase) {
    (void)phase;
    shimmer_text_n++;
    text_scaled(s, x, y, c, scale);
}

int text_ink_width(const char *s) {
    return s ? (int)(9 * strlen(s)) : 0;
}

int text_ink_height(const char *s) {
    (void)s;
    return 40;
}

int text_ink_top(const char *s) {
    (void)s;
    return -34;
}

void line(float x1, float y1, float x2, float y2, float thickness, uint32_t color) {
    if ((color & 0xFFFFFFu) == 0xB7D5E8u)
        winter_rain_draws++;
    double d1 = hypot(x1 - fx_center_x, y1 - fx_center_y);
    double d2 = hypot(x2 - fx_center_x, y2 - fx_center_y);
    if (wheel_outline_capture && thickness >= 3.9 && wheel_capture_line_n < 16) {
        wheel_capture_line_color[wheel_capture_line_n] = color;
        wheel_capture_line_width[wheel_capture_line_n] = thickness;
        wheel_capture_line_x1[wheel_capture_line_n] = x1;
        wheel_capture_line_n++;
    }
    star_line_count++;
    if (x1 < star_min_x) star_min_x = x1;
    if (x2 < star_min_x) star_min_x = x2;
    if (y1 > star_max_y) star_max_y = y1;
    if (y2 > star_max_y) star_max_y = y2;
    if (d1 > 30 && d1 < 50 && fabs(d1 - d2) < 0.75) fx_orbit_lines++;
    adm_record_color(color);
}

static int candy_draws;
static double candy_alpha_drawn;
static double candy_scale_drawn;
static double candy_x_drawn;
static double candy_y_drawn;
static uint32_t candy_circle_color;
void sector(float x, float y, float r, float start_deg, float sweep_deg, uint32_t color) {
    (void)x;
    (void)y;
    (void)r;
    (void)start_deg;
    (void)sweep_deg;
    adm_record_color(color);
}

void circle(float x, float y, float r, uint32_t color) {
    if ((color & 0xFFFFFFu) == 0xE6F2FFu)
        winter_hail_draws++;
    if (r > 20) fx_big_circle_count++;
    candy_circle_color = color;
    candy_x_drawn = x;
    candy_y_drawn = y;
    stub_circle_color = color;
    adm_last_circle_r = r;
    adm_last_circle_x = x;
    adm_last_circle_y = y;
    if (adm_circle_n < (int)(sizeof(adm_circle_colors) / sizeof(adm_circle_colors[0]))) {
        adm_circle_xs[adm_circle_n] = x; adm_circle_ys[adm_circle_n] = y; adm_circle_rs[adm_circle_n] = r;
        adm_circle_colors[adm_circle_n++] = color;
    }
    adm_record_color(color);
}
/* the gradient buttons live in c++ (src/game/cpp/ui_fx.cpp); the state test
 * never draws them, so a stub keeps the host link self-contained. */
static int stub_glow_n;
static double stub_glow_x, stub_glow_y, stub_glow_alpha;
void cb_button_glow(float x, float y, float w, float h, float rad, float px, float py, float alpha) {
    (void)x; (void)y; (void)w; (void)h; (void)rad; (void)alpha;
    stub_glow_n++; stub_glow_x = px; stub_glow_y = py; stub_glow_alpha = alpha;
}
void cb_button_gradient(float x, float y, float w, float h, float rad, uint32_t color) {
    (void)rad;
    if (stub_gradient_n < STUB_GRADIENT_MAX) {
        stub_gradient_colors[stub_gradient_n] = color;
        stub_gradient_xs[stub_gradient_n] = x;
    }
    stub_gradient_n++;
    stub_gradient_x = x;
    stub_gradient_y = y;
    stub_gradient_w = w;
    stub_gradient_h = h;
    stub_gradient_color = color;
}
void tex_alpha(float x, float y, const char *name, float angle, float scale, double alpha) {
    (void)angle;
    if (fighter_fade_n < (int)(sizeof(fighter_fade_name) / sizeof(fighter_fade_name[0]))) {
        fighter_fade_name[fighter_fade_n] = name;
        fighter_fade_alpha[fighter_fade_n] = alpha;
        fighter_fade_n++;
    }
    if (name && CANDY_TEX && strcmp(name, CANDY_TEX) == 0) {
        candy_draws++;
        candy_scale_drawn = scale;
        candy_alpha_drawn = alpha;
                /* tex_alpha() wants the top left corner, the centre is 25*scale right and down. */
        candy_x_drawn = x + 25.0 * scale;
        candy_y_drawn = y + 25.0 * scale;
    }
}

static int gift_tex_draws;
static int turret_tex_draws;
static const char *last_gift_tex;
static double last_tex_scale;
static double last_tex_x, last_tex_y;
static double last_stretch_x, last_stretch_y;
static int stretch_draws;
void tex(float x, float y, const char *name, float angle, float scale) {
    (void)angle;
    ground_tiles++;
    last_ground = name;
    last_tex_x = x;
    last_tex_y = y;
    last_tex_scale = scale;
    if (name && strncmp(name, "gift_", 5) == 0) {
        gift_tex_draws++;
        last_gift_tex = name;
    }
    if (name && (strcmp(name, DESPENSER_TEX) == 0 || strcmp(name, EBUC_ELF_DESPENSER_TEX) == 0)) {
        turret_tex_draws++;
    }
    if (name && SNOWFLAKE_TEX && strcmp(name, SNOWFLAKE_TEX) == 0) {
        snowflake_draws++;
        if (snowflake_centre_n < 64) {
            /* tex() receives the top-left corner; the game sets hw = 26*scale, so the centre is 26*scale further right. */
            snowflake_centres[snowflake_centre_n++] = x + 26.0 * scale;
        }
    }
}
void tex_stretch(float x, float y, const char *name, float angle, float scale_x, float scale_y) {
    stretch_draws++;
    last_stretch_x = scale_x;
    last_stretch_y = scale_y;
    tex(x, y, name, angle, scale_x);
}
void tex_region(float x, float y, const char *name, float angle, float scale, float sx, float sy, float sw, float sh,
                float ox, float oy) {
    (void)x;
    (void)y;
    (void)angle;
    (void)scale;
    (void)sy;
    (void)sh;
    (void)oy;
    if (fighter_region_n < (int)(sizeof(fighter_region_name) / sizeof(fighter_region_name[0]))) {
        fighter_region_name[fighter_region_n] = name;
        fighter_region_sx[fighter_region_n] = sx;
        fighter_region_sw[fighter_region_n] = sw;
        fighter_region_ox[fighter_region_n] = ox;
    }
    fighter_region_n++;
    last_ground = name;
}
static int tex_region_round_draws;
static double tex_region_round_radius;
void tex_region_round(float x, float y, const char *name, float angle, float scale, float sx, float sy, float sw,
                      float sh, float ox, float oy, float radius) {
    tex_region_round_draws++;
    tex_region_round_radius = radius;
    tex_region(x, y, name, angle, scale, sx, sy, sw, sh, ox, oy);
}

/* --- engine api pulled in by the full touch dispatch: the release-tap test
 * reaches logic_touch -> touch_menu -> login -> progress_from_storage and
 * friends. these paths are not exercised here; the stubs only satisfy the
 * linker (with --gc-sections these used to be stripped as dead code). ----- */
double net_auth(const char *url, const char *nick, const char *pass) {
    (void)url;
    (void)nick;
    (void)pass;
    return 2;
}
static double stub_local_profile;
double net_local_profile_create(const char *nick) {
    if (!nick || !*nick)
        return 0;
    stub_local_profile = 1;
    stub_login_status = 2;
    snprintf(stub_login_nick, sizeof(stub_login_nick), "%s", nick);
    return 1;
}
void net_local_profile_restore(void) {}
void net_local_profile_logout(void) {
    stub_local_profile = 0;
    stub_login_status = 0;
    stub_login_nick[0] = 0;
}
double net_local_profile_active(void) { return stub_local_profile; }
/* offline/online switch for every live firebase-driven feature. */
static double stub_link = 1;
static double stub_azum_buff;
double net_azum_buff(void) { return stub_link == 1 ? stub_azum_buff : 0; }
static double stub_flash_sale;
static int stub_live_refreshes;
double net_flash_sale(void) { return stub_link == 1 ? stub_flash_sale : 0; }
static double stub_christmas;
double net_christmas(void) { return stub_link == 1 ? stub_christmas : 0; }
static double stub_bp_tier = 3;
double net_battle_pass_tier(void) { return stub_link == 1 ? stub_bp_tier : 0; }
void net_live_flags_refresh(void) { stub_live_refreshes++; }
double net_flags_reachable(void) { return stub_link; }
static long stub_wall_clock;
static double stub_banner_ts;
static double stub_banner_at;
static double stub_banner_until;
double net_banner_ts(void) { return stub_banner_ts; }
double net_banner_at(void) { return stub_banner_at; }
double net_banner_until(void) { return stub_banner_until; }
void net_banner_clear(void) { stub_banner_ts = 0; }
static double stub_event_mode;
static double stub_event_ts;
double net_event(void) { return stub_event_mode; }
double net_event_ts(void) { return stub_event_ts; }
double net_wall_time_ms(void) { return (double)stub_wall_clock * 1000.0; }
void net_event_set(double mode) { stub_event_mode = mode; }
double net_load_cups(void) { return 0; }
double net_load_candies(void) { return 0; }
double net_load_class(void) { return 0; }
double net_load_azum(void) { return 0; }
double net_load_santa(void) { return 0; }
double net_load_ebuc(void) { return 0; }
double net_load_level(void) { return 0; }
double net_load_levels_unlocked(void) { return 0; }
double net_load_ordinary_level(void) { return 0; }
double net_load_ordinary_levels_unlocked(void) { return 0; }
double net_load_azum_level(void) { return 0; }
double net_load_azum_levels_unlocked(void) { return 0; }
double net_load_santa_level(void) { return 0; }
double net_load_santa_levels_unlocked(void) { return 0; }
double net_load_ebuc_level(void) { return 0; }
double net_load_ebuc_levels_unlocked(void) { return 0; }
double net_load_azum_skin(void) { return 0; }
static int stub_wheel_spins, stub_wheel_wins;
int net_load_wheel_spins(void) { return stub_wheel_spins; }
int net_load_wheel_wins(void) { return stub_wheel_wins; }
void net_save_wheel_progress(int spins, int wins) { stub_wheel_spins = spins; stub_wheel_wins = wins; }
double net_load_astra(void) { return 0; }
double net_load_astra_level(void) { return 0; }
double net_load_astra_levels_unlocked(void) { return 0; }
static double stub_last_codecracker;
double net_load_codecracker(void) { return 0; }
double net_load_codecracker_level(void) { return 0; }
double net_load_codecracker_levels_unlocked(void) { return 0; }
void net_save_codecracker(double owned, double level, double levels_unlocked) {
    stub_last_codecracker = owned;
    (void)level;
    (void)levels_unlocked;
}
static double stub_last_izum;
static double stub_void_owned, stub_void_selected;
double net_load_void_owned(void) { return stub_void_owned; }
double net_load_void_selected(void) { return stub_void_selected; }
void net_save_void_skin(double o, double s) { stub_void_owned = o; stub_void_selected = s; }
static double stub_ruby_level, stub_ruby_unlocked;
double net_load_ruby_level(void) { return stub_ruby_level; }
double net_load_ruby_levels_unlocked(void) { return stub_ruby_unlocked; }
void net_save_ruby_levels(double l, double u) { stub_ruby_level = l; stub_ruby_unlocked = u; }
double net_load_izum(void) { return 0; }
double net_load_izum_level(void) { return 0; }
double net_load_izum_levels_unlocked(void) { return 0; }
void net_save_izum(double owned, double level, double levels_unlocked) {
    stub_last_izum = owned;
    (void)level;
    (void)levels_unlocked;
}
static double stub_class_rank_xp[8];
double net_load_class_rank_xp(double cls) {
    int id = (int)cls;
    return id >= 0 && id < 8 ? stub_class_rank_xp[id] : 0;
}
void net_save_class_rank_xp(double cls, double xp) {
    int id = (int)cls;
    if (id >= 0 && id < 8) stub_class_rank_xp[id] = xp;
}
double net_load_achievement_flags(void) { return 0; }
double net_load_azum_revives(void) { return 0; }
void net_connect(const char *url, const char *room) { (void)url; (void)room; }
static int stub_disconnect_calls;
void net_disconnect(void) { stub_disconnect_calls++; }
static int stub_promo2027_used;
double net_promo_2027_used(void) { return stub_promo2027_used; }
void net_promo_2027_mark_used(void) { stub_promo2027_used = 1; }
void net_leaderboard_fetch(const char *url) { (void)url; }
double net_load_language(void) { return 0; }
double net_load_hitboxes(void) { return 0; }
static double stub_saved_ultra = 0;
double net_load_ultra_graphics(void) { return stub_saved_ultra; }
void net_save_ultra_graphics(double enabled) { stub_saved_ultra = enabled ? 1 : 0; }
void net_save_settings(double language, double hitboxes) {
    (void)language;
    (void)hitboxes;
}
static double stub_music_volume_saved = -1;
double net_load_music_volume(void) { return 50; }
void net_save_music_volume(double volume) { stub_music_volume_saved = volume; }
double net_load_winter_theme(void) { return 0; }
void net_save_winter_theme(double on) { (void)on; }
double net_load_new_theme(void) { return 1; }
void net_save_new_theme(double on) { (void)on; }
double net_load_theme_mode(void) { return 0; }
void net_save_theme_mode(double mode) { (void)mode; }
static double stub_theme_chosen_load;
static double stub_theme_chosen_saved;
double net_load_theme_chosen(void) { return stub_theme_chosen_load; }
void net_save_theme_chosen(double on) { stub_theme_chosen_saved = on; }
static double stub_ground_won_load = 0;
static double stub_ground_won_saved = -1;
double net_load_ground_won(void) { return stub_ground_won_load; }
void net_save_ground_won(double won) { stub_ground_won_saved = won; }
static double stub_graphics_mode_load;
static double stub_graphics_mode_saved;
static int stub_graphics_quality = -1;
double net_load_graphics_mode(void) { return stub_graphics_mode_load; }
void net_save_graphics_mode(double mode) { stub_graphics_mode_saved = mode; }
void ds_graphics_set_quality_mode(int mode) { stub_graphics_quality = mode; }
int ds_graphics_quality_mode(void) { return stub_graphics_quality; }
static int stub_recording_supported = 1;
static int stub_recording_state;
static int stub_recording_preset = -1;
static int stub_recording_begin_calls;
static int stub_recording_stop_calls;
static int stub_recording_controls_count;
static float stub_recording_controls[40];
static char stub_recording_control_labels[320];
int ds_recording_supported(void) { return stub_recording_supported; }
int ds_recording_prepare(int preset) { stub_recording_preset = preset; stub_recording_state = 0; return 1; }
int ds_recording_begin(void) { stub_recording_begin_calls++; return 1; }
void ds_recording_stop(void) { stub_recording_stop_calls++; stub_recording_state = 0; }
int ds_recording_state(void) { return stub_recording_state; }
void ds_recording_controls(const float *values, int count, const char *labels) {
    int n = count < (int)(sizeof(stub_recording_controls) / sizeof(stub_recording_controls[0])) ? count :
            (int)(sizeof(stub_recording_controls) / sizeof(stub_recording_controls[0]));
    stub_recording_controls_count = count;
    if (values && n > 0) memcpy(stub_recording_controls, values, (size_t)n * sizeof(float));
    snprintf(stub_recording_control_labels, sizeof(stub_recording_control_labels), "%s", labels ? labels : "");
}
int net_fs_list(const char *dir, char *out, int cap) { (void)dir; if (cap) out[0] = 0; return 0; }
int net_fs_read(const char *path, void *buf, int cap) { (void)path; (void)buf; (void)cap; return 0; }
int net_fs_home(char *dst, size_t cap) { if (cap) dst[0] = 0; return 0; }
int net_fs_dir_readable(const char *dir) { (void)dir; return 0; }
int ds_pick_open_file(char *dst, int cap) { if (cap) dst[0] = 0; return 0; }
int ds_pick_save_file(const char *name, char *dst, int cap) { (void)name; if (cap) dst[0] = 0; return 0; }
int net_fs_write(const char *path, const void *data, int len) { (void)path; (void)data; (void)len; return 0; }
/* the android document picker hands its chosen file back asynchronously.
 * these tiny fakes let the pack tests deliver that descriptor after a frame. */
static int stub_fs_fd = -1, stub_fs_kind, stub_fs_read_len, stub_fs_closed;
static unsigned char stub_fs_read_data[64];
int net_fs_take_fd(int *kind) {
    int fd = stub_fs_fd;
    if (kind) *kind = fd >= 0 ? stub_fs_kind : 0;
    stub_fs_fd = -1;
    return fd;
}
int net_fs_read_fd(int fd, void *buf, int cap) {
    if (fd < 0 || !buf || cap < stub_fs_read_len) return -1;
    memcpy(buf, stub_fs_read_data, (size_t)stub_fs_read_len);
    return stub_fs_read_len;
}
int net_fs_write_fd(int fd, const void *data, int len) { (void)fd; (void)data; (void)len; return 0; }
void net_fs_close_fd(int fd) { if (fd >= 0) stub_fs_closed++; }
/* wall clock: the new year countdown needs a real date, so the harness pins
 * one and the test can move it. */
long ds_wall_clock(void) { return stub_wall_clock; }
void ds_assets_pack_dir(const char *dir) { (void)dir; }
int ds_assets_reload_textures(void) { return 0; }
/* texture packs touch the real file system; the state harness needs the calls
 * to exist but never reads a pack. */
int net_packs_root(char *dst, size_t cap) { if (cap) dst[0] = 0; return 0; }
int net_packs_mkdir(const char *rel) { (void)rel; return 0; }
int net_packs_exists(const char *rel) { (void)rel; return 0; }
int net_packs_write(const char *rel, const void *data, int len) { (void)rel; (void)data; (void)len; return 0; }
int net_packs_read(const char *rel, void *buf, int cap) { (void)rel; (void)buf; (void)cap; return 0; }
int net_packs_size(const char *rel) { (void)rel; return 0; }
int net_packs_list(const char *rel, char *out, int cap) { (void)rel; if (cap) out[0] = 0; return 0; }
int net_packs_remove(const char *rel) { (void)rel; return 0; }
void settings_mark_legal(void) {}
/* the game-state harness does not link the runtime pool tick; the promo
 * test only needs the calls to exist so it can prove the message text is
 * an owned copy, not a pooled pointer. */
void ds_string_pool_tick(void) {}
static double stub_legal_ts;
double settings_legal_ts(void) { return stub_legal_ts; }
/* personal data consent and account deletion: consent starts granted, so old
 * lobby checks do not run into the question window. */
static double stub_pd_ver = LEGAL_DOCS_VERSION;
static int stub_pd_uploads;
static int stub_delete_calls;
static double stub_delete_status;
static int stub_logout_calls;
void settings_set_pd_consent(double version) { stub_pd_ver = version; }
double settings_pd_consent_version(void) { return stub_pd_ver; }
void net_pd_consent_upload(void) { stub_pd_uploads++; }
static char stub_delete_pass[64];
static int stub_pass_calls;
static double stub_pass_status;
static char stub_pass_old[64], stub_pass_new[64];
void net_delete_account(const char *password) {
    stub_delete_calls++;
    snprintf(stub_delete_pass, sizeof(stub_delete_pass), "%s", password ? password : "");
    stub_delete_status = 1;
}
void net_change_password(const char *old_pass, const char *new_pass) {
    stub_pass_calls++;
    snprintf(stub_pass_old, sizeof(stub_pass_old), "%s", old_pass ? old_pass : "");
    snprintf(stub_pass_new, sizeof(stub_pass_new), "%s", new_pass ? new_pass : "");
    stub_pass_status = 1;
}
double net_change_password_status(void) {
    double v = stub_pass_status;
    if (v >= 2) {
        stub_pass_status = 0;
    }
    return v;
}
double net_delete_account_status(void) {
    double v = stub_delete_status;
    if (v >= 2) {
        stub_delete_status = 0;
    }
    return v;
}
void net_logout(void) {
    stub_logout_calls++;
    stub_login_status = 0;
}
void net_auth_abort_session(void) {
    stub_login_status = 0;
}
void net_autologin(const char *url) {
    (void)url;
}
double net_is_banned(const char *nick) {
    (void)nick;
    return 0;
}
double net_chat_is_ban(const char *msg) {
    (void)msg;
    return 0;
}
double net_chat_is_unban(const char *msg) {
    (void)msg;
    return 0;
}
const char *net_chat_ban_target(const char *msg) {
    (void)msg;
    return "";
}
const char *net_chat_unban_target(const char *msg) {
    (void)msg;
    return "";
}
static int stub_admin_reset_calls;
static char stub_admin_reset_nick[24], stub_admin_reset_new[64];
static double stub_admin_reset_status;
void net_admin_reset_password(const char *nick, const char *new_pass) {
    stub_admin_reset_calls++;
    snprintf(stub_admin_reset_nick, sizeof(stub_admin_reset_nick), "%s", nick ? nick : "");
    snprintf(stub_admin_reset_new, sizeof(stub_admin_reset_new), "%s", new_pass ? new_pass : "");
    stub_admin_reset_status = 1;
}
double net_admin_reset_status(void) {
    double v = stub_admin_reset_status;
    if (v >= 2) stub_admin_reset_status = 0;
    return v;
}
static double stub_gift_counts[8];
double net_gift_count(double gift) {
    int i = (int)gift;
    return i >= 0 && i < 8 ? stub_gift_counts[i] : 0;
}
/* a local change of one counter: the rest of the collection stays as it is. */
void net_gift_count_add(double gift, double delta) {
    int i = (int)gift;
    if (i < 0 || i >= 8) return;
    stub_gift_counts[i] = stub_gift_counts[i] + delta;
    if (stub_gift_counts[i] < 0) stub_gift_counts[i] = 0;
}
double net_gift_types(void) { return NET_GIFT_TYPE_COUNT; }
void net_gift_refresh(void) {}
/* the action can be refused (another gift operation is already running). */
static double stub_gift_action_ok = 1;
double net_gift_action(double gift, const char *recipient, double grant) {
    (void)gift; (void)recipient; (void)grant;
    return stub_gift_action_ok;
}
/* legacy gift action status; emerald color is fixed and has no profile hue. */
static double stub_gift_status;
double net_gift_action_status(void) {
    double v = stub_gift_status;
    if (v >= 2) stub_gift_status = 0;
    return v;
}
/* balance the database holds after a buy/sell; -1 means "not a shop action". */
static double stub_gift_cups = -1;
double net_gift_cups(void) {
    double v = stub_gift_cups;
    stub_gift_cups = -1;
    return v;
}
double net_gift_price(double gift) {
    int i = (int)gift;
    return i == 0 ? 25 : i == 1 ? 100 : i == 2 ? 250 : i == 3 ? 400 : i == 4 ? 500 : i == 5 ? 6666 : 0;
}
double net_gift_refund(double gift) { return (double)((int)net_gift_price(gift) * 85 / 100); }
static double stub_gift_spin_tier = -1, stub_gift_spin_value = 0;
double net_gift_spin_tier(void) {
    double v = stub_gift_spin_tier;
    stub_gift_spin_tier = -1;
    return v;
}
double net_gift_spin_value(void) {
    double v = stub_gift_spin_value;
    stub_gift_spin_value = 0;
    return v;
}
double net_chat_is_passwd(const char *msg) {
    if (!msg || strncmp(msg, "passwd ", 7) != 0) return 0;
    const char *t = msg + 7;
    while (*t == ' ' || *t == '\t') t++;
    if (!*t) return 0;
    while (*t && *t != ' ' && *t != '\t') t++;
    while (*t == ' ' || *t == '\t') t++;
    return *t ? 1 : 0;
}
static char stub_passwd_target[24], stub_passwd_new[64];
const char *net_chat_passwd_target(const char *msg) {
    const char *t = msg ? msg + 7 : "";
    size_t i = 0;
    while (*t == ' ' || *t == '\t') t++;
    while (t[i] && i < sizeof(stub_passwd_target) - 1 && t[i] != ' ' && t[i] != '\t') { stub_passwd_target[i] = t[i]; i++; }
    stub_passwd_target[i] = 0;
    return stub_passwd_target;
}
const char *net_chat_passwd_new(const char *msg) {
    const char *t = msg ? msg + 7 : "";
    size_t i = 0;
    while (*t == ' ' || *t == '\t') t++;
    while (*t && *t != ' ' && *t != '\t') t++;
    while (*t == ' ' || *t == '\t') t++;
    while (t[i] && i < sizeof(stub_passwd_new) - 1 && t[i] != ' ' && t[i] != '\t') { stub_passwd_new[i] = t[i]; i++; }
    stub_passwd_new[i] = 0;
    return stub_passwd_new;
}
/* quoted banner command, mirroring room_control.inc: text "words" [color]. */
double net_chat_is_text_cmd(const char *msg) {
    if (!msg || strlen(msg) < 5 || strncmp(msg, "text ", 5) != 0)
        return 0;
    const char *t = msg + 5;
    while (*t == ' ' || *t == '\t') t++;
    if (*t != '"')
        return 0;
    const char *close = strchr(t + 1, '"');
    return close && close > t + 1;
}
static char stub_text_cmd_buf[256];
const char *net_chat_text_cmd_text(const char *msg) {
    stub_text_cmd_buf[0] = 0;
    if (net_chat_is_text_cmd(msg) != 1)
        return stub_text_cmd_buf;
    const char *t = msg + 5;
    while (*t == ' ' || *t == '\t') t++;
    const char *close = strchr(t + 1, '"');
    size_t n = (size_t)(close - (t + 1));
    if (n >= sizeof(stub_text_cmd_buf))
        n = sizeof(stub_text_cmd_buf) - 1;
    memcpy(stub_text_cmd_buf, t + 1, n);
    stub_text_cmd_buf[n] = 0;
    return stub_text_cmd_buf;
}
const char *net_chat_text_cmd_color(const char *msg) {
    (void)msg;
    return "white";
}
static char stub_banner_sent[256], stub_banner_color_sent[32];
void net_banner_send(const char *text, const char *color) {
    snprintf(stub_banner_sent, sizeof(stub_banner_sent), "%s", text ? text : "");
    snprintf(stub_banner_color_sent, sizeof(stub_banner_color_sent), "%s", color ? color : "");
}
void net_chat_trim(double keep) { (void)keep; }
int png_load(const char *name) {
    (void)name;
    return 0;
}
/* the raid payload lives in the repo assets; the harness reads the real file
 * so the parser is exercised against the shipped container. */
int ds_asset_read(const char *name, void *buf, int cap) {
    char path[256];
    FILE *f;
    size_t got;
    if (!name || !buf || cap <= 0)
        return -1;
    snprintf(path, sizeof(path), "assets/%s", name);
    f = fopen(path, "rb");
    if (!f)
        return -1;
    got = fread(buf, 1, (size_t)cap, f);
    fclose(f);
    return (int)got;
}
/* the exporter asks the engine for a flat list of assets and then reads them
 * one by one; the harness serves the real repo assets so the produced .zip can
 * be checked with an ordinary unzip tool. */
int ds_asset_list(const char *dir, char *out, int cap) {
    DIR *d;
    struct dirent *e;
    int count = 0;
    (void)dir;
    if (!out || cap <= 0)
        return 0;
    out[0] = 0;
    d = opendir("assets/textures");
    if (!d)
        return 0;
    while ((e = readdir(d)) != NULL) {
        int used = (int)strlen(out);
        int len = (int)strlen(e->d_name);
        if (e->d_name[0] == '.' || len < 5 || strcmp(e->d_name + len - 4, ".png") != 0)
            continue;
        if (used + len + 5 >= cap)
            break;
        snprintf(out + used, (size_t)(cap - used), "f|%s|\n", e->d_name);
        count++;
    }
    closedir(d);
    return count;
}

int ds_asset_extract(const char *name, void *buf, int cap) {
    char path[256];
    FILE *f;
    size_t got;
    if (!name || !buf || cap <= 0)
        return -1;
    /* textures sit in assets/textures in the repo, the raid payload in assets/. */
    snprintf(path, sizeof(path), "assets/textures/%s", name);
    f = fopen(path, "rb");
    if (!f)
        return ds_asset_read(name, buf, cap);
    got = fread(buf, 1, (size_t)cap, f);
    fclose(f);
    return (int)got;
}

double str_index_of(const char *hay, const char *needle) {
    (void)hay;
    (void)needle;
    return -1;
}
const char *str_sub(const char *s, double start, double len) {
    (void)s;
    (void)start;
    (void)len;
    return "";
}
/* faithful little versions (the runtime ones are not linked into this
 * harness): trim + uppercase over rotating static buffers. */
const char *str_trim(const char *s) {
    static char bufs[4][128];
    static int slot;
    if (s == NULL) s = "";
    while (*s == ' ' || *s == '\t' || *s == '\n' || *s == '\r') s++;
    size_t n = strlen(s);
    while (n > 0 && (s[n - 1] == ' ' || s[n - 1] == '\t' || s[n - 1] == '\n' || s[n - 1] == '\r')) n--;
    if (n > 127) n = 127;
    char *out = bufs[slot];
    slot = (slot + 1) % 4;
    memcpy(out, s, n);
    out[n] = '\0';
    return out;
}
const char *str_upper(const char *s) {
    static char bufs[4][128];
    static int slot;
    if (s == NULL) s = "";
    char *out = bufs[slot];
    slot = (slot + 1) % 4;
    size_t i = 0;
    while (s[i] != '\0' && i < 127) {
        char c = s[i];
        if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
        out[i] = c;
        i++;
    }
    out[i] = '\0';
    return out;
}

static void assert_clean(const char *in, const char *want) {
    char out[CF_OUT_MAX];
    chat_clean_into(out, sizeof(out), in);
    if (strcmp(out, want) != 0) {
        fprintf(stderr, "chat filter: '%s' -> '%s', want '%s'\n", in, out, want);
        assert(0);
    }
}

/* drag the delete knob with finger id: from the knob by a fraction of the track. */
static void swipe_delete_knob(double frac, double id) {
    double kx = acct_knob_x() + acct_knob_w() / 2;
    double ky = acct_slider_y() + acct_slider_h() / 2;
    double span = acct_w() - acct_knob_w() - 8;
    logic_touch(kx, ky, 0, id);
    press_points_clear();
    logic_touch(kx + span * frac * 0.5, ky, 2, id);
    logic_touch(kx + span * frac, ky, 2, id);
    logic_touch(kx + span * frac, ky, 1, id);
}

/* deleting: with no password and no full swipe nothing goes to the server. */
static void test_account_delete(void) {
    int calls = stub_delete_calls;
        /* swipe without a password: ask for the password, the knob slides back. */
    swipe_delete_knob(1.2, 60);
    assert(stub_delete_calls == calls && str_eq(acct_msg, tr_acct_need_pass()) == 1);
        /* the password is there but the knob was let go halfway - no deletion. */
    logic_touch(acct_x() + acct_w() / 2, acct_field_y(0) + login_fh / 2, 0, 61);
    press_points_clear();
    assert(keyboard_visible() == 1 && acct_field == 0);
    keyboard_type("secret1");
    acct_tick();
    assert(strcmp(acct_buf[0], "secret1") == 0 && strcmp(acct_mask(0), "*******") == 0);
    acct_knob = 0;
    swipe_delete_knob(0.5, 62);
    assert(stub_delete_calls == calls && acct_knob > 0.3);
    double k = acct_knob;
    dt = 0.05;
    acct_tick();
    assert(acct_knob < k); /* springs back */
    acct_knob = 0;
        /* a plain tap on the knob does nothing either. */
    logic_touch(acct_knob_x() + acct_knob_w() / 2, acct_slider_y() + acct_slider_h() / 2, 0, 63);
    press_points_clear();
    logic_touch(acct_knob_x() + acct_knob_w() / 2, acct_slider_y() + acct_slider_h() / 2, 1, 63);
    assert(stub_delete_calls == calls);
        /* full swipe with a password: delete with that password, the field is cleared. */
    swipe_delete_knob(1.2, 64);
    assert(stub_delete_calls == calls + 1 && strcmp(stub_delete_pass, "secret1") == 0);
    assert(acct_busy == 1 && acct_buf[0][0] == 0);
        /* wrong password: a message, the player can try again. */
    stub_delete_status = 4;
    acct_tick();
    assert(acct_busy == 0 && acct_done == 0 && str_eq(acct_msg, tr_acct_wrong()) == 1);
    acct_buf[0][0] = 's';
    acct_buf[0][1] = 0;
    acct_knob = 0;
    swipe_delete_knob(1.2, 65);
    assert(stub_delete_calls == calls + 2);
    stub_delete_status = 2;
    acct_tick();
    assert(acct_busy == 0 && acct_done == 1 && str_eq(acct_msg, tr_delete_done()) == 1);
}

static void test_pin2_management(void) {
    int saved = stub_pin2;
    stub_pin2 = 0;
    acct_go(ACCT_PIN);
    snprintf(acct_buf[0], ACCT_BUF, "%s", "lock42");
    snprintf(acct_buf[1], ACCT_BUF, "%s", "lock42");
    acct_pin_save();
    assert(stub_pin2 == (int)pin2_hash("lock42"));

    acct_go(ACCT_PIN);
    assert(acct_fields() == 3);
    snprintf(acct_buf[0], ACCT_BUF, "%s", "wrong");
    snprintf(acct_buf[1], ACCT_BUF, "%s", "change7");
    snprintf(acct_buf[2], ACCT_BUF, "%s", "change7");
    acct_pin_save();
    assert(stub_pin2 == (int)pin2_hash("lock42") && str_eq(acct_msg, tr_pin2_wrong()) == 1);

    snprintf(acct_buf[0], ACCT_BUF, "%s", "lock42");
    acct_pin_remove();
    assert(stub_pin2 == 0 && str_eq(acct_msg, tr_pin2_removed()) == 1);
    acct_close();
    stub_pin2 = saved;
}

/* advance only the transition clock, without polling login or gameplay. */
static void finish_transition(void) {
    double saved_dt = dt;
    dt = 0.05;
    for (int step = 0; step < 100 && t_dir != 0; step++) update_transition();
    dt = saved_dt;
    assert(t_dir == 0 && t_fade == 0 && t_action == NULL);
}

/* account screen from the lobby: menu, password change, sign out. */
static void test_account_screen(void) {
    char saved_nick[24];
    snprintf(saved_nick, sizeof(saved_nick), "%s", stub_login_nick);
    snprintf(stub_login_nick, sizeof(stub_login_nick), "%s", "tester");
    stub_login_status = 2;
    game_state = ST_LOBBY;
    t_dir = 0;
    docs_open = 0;
    acct_open = 0;
    logic_touch(menu_x() + menu_btn_w() / 2, menu_row(3) + btn_h / 2, 0, 70);
    press_points_clear();
    /* the lobby row is only claimed by the press: the release opens it. */
    assert(acct_open == 0 && t_dir == 0 && acct_pending == 0);
    logic_touch(menu_x() + menu_btn_w() / 2, menu_row(3) + btn_h / 2, 1, 70);
    /* the account opens through the screen transition, like every other
     * screen: nothing yet, the account at the end of the fade. */
    assert(acct_open == 0 && t_dir == 1 && acct_pending == 1);
    {
        double saved_dt = dt;
        dt = 0.1;
        for (int step = 0; step < 60 && (acct_open == 0 || t_dir != 0); step++) update_transition();
        dt = saved_dt;
    }
    assert(acct_open == ACCT_MENU && t_dir == 0);
    logic_touch(acct_x() + acct_w() / 2, acct_menu_y(0) + btn_h / 2, 0, 71);
    press_points_clear();
    /* the account row is only claimed by the press: the release opens it. */
    assert(acct_open == ACCT_MENU && t_dir == 0);
    logic_touch(acct_x() + acct_w() / 2, acct_menu_y(0) + btn_h / 2, 1, 71);
    assert(acct_open == ACCT_MENU && t_dir == 1);
    finish_transition();
    assert(acct_open == ACCT_PASS);
        /* checks before the server: empty fields, mismatch, same password. */
    logic_touch(acct_x() + acct_w() / 2, acct_below_fields() + btn_h / 2, 0, 72);
    press_points_clear();
    /* the submit button waits for the release. */
    assert(stub_pass_calls == 0);
    logic_touch(acct_x() + acct_w() / 2, acct_below_fields() + btn_h / 2, 1, 72);
    assert(str_eq(acct_msg, tr_acct_need_pass()) == 1 && stub_pass_calls == 0);
    snprintf(acct_buf[0], ACCT_BUF, "%s", "old1");
    snprintf(acct_buf[1], ACCT_BUF, "%s", "new1");
    snprintf(acct_buf[2], ACCT_BUF, "%s", "new2");
    acct_pass_try();
    assert(str_eq(acct_msg, tr_acct_mismatch()) == 1 && stub_pass_calls == 0);
    snprintf(acct_buf[1], ACCT_BUF, "%s", "old1");
    snprintf(acct_buf[2], ACCT_BUF, "%s", "old1");
    acct_pass_try();
    assert(str_eq(acct_msg, tr_acct_same()) == 1 && stub_pass_calls == 0);
        /* the admin password is set in the code: changing it would cost admin rights. */
    snprintf(stub_login_nick, sizeof(stub_login_nick), "%s", ADMIN_NICK);
    snprintf(acct_buf[1], ACCT_BUF, "%s", "new1");
    snprintf(acct_buf[2], ACCT_BUF, "%s", "new1");
    acct_pass_try();
    assert(str_eq(acct_msg, tr_acct_admin()) == 1 && stub_pass_calls == 0);
    snprintf(stub_login_nick, sizeof(stub_login_nick), "%s", "tester");
        /* keyboard input: enter moves to the next field. */
    logic_touch(acct_x() + acct_w() / 2, acct_field_y(1) + login_fh / 2, 0, 73);
    press_points_clear();
    assert(acct_field == 1 && keyboard_visible() == 1);
    keyboard_type("new1");
    acct_tick();
    logic_touch(acct_x() + acct_w() / 2, acct_field_y(2) + login_fh / 2, 0, 74);
    press_points_clear();
    keyboard_type("new1");
    acct_tick();
    assert(strcmp(acct_buf[1], "new1") == 0 && strcmp(acct_buf[2], "new1") == 0);
    logic_touch(acct_x() + acct_w() / 2, acct_below_fields() + btn_h / 2, 0, 75);
    press_points_clear();
    assert(stub_pass_calls == 0);
    logic_touch(acct_x() + acct_w() / 2, acct_below_fields() + btn_h / 2, 1, 75);
    assert(stub_pass_calls == 1 && strcmp(stub_pass_old, "old1") == 0 && strcmp(stub_pass_new, "new1") == 0);
    assert(acct_busy == 2 && acct_buf[0][0] == 0 && acct_buf[1][0] == 0);
    stub_pass_status = 4;
    acct_tick();
    assert(acct_busy == 0 && str_eq(acct_msg, tr_acct_wrong()) == 1);
    acct_busy = 2;
    stub_pass_status = 2;
    acct_tick();
    assert(acct_busy == 0 && str_eq(acct_msg, tr_acct_changed()) == 1);
        /* back goes to the account menu, once more closes it. */
    assert(logic_back() == 1 && t_dir == 1 && acct_open == ACCT_PASS);
    finish_transition();
    assert(acct_open == ACCT_MENU);
        /* sign out. */
    int logouts = stub_logout_calls;
    logic_touch(acct_x() + acct_w() / 2, acct_menu_y(2) + btn_h / 2, 0, 76);
    press_points_clear();
    assert(acct_open == ACCT_MENU && stub_logout_calls == logouts && t_dir == 0);
    logic_touch(acct_x() + acct_w() / 2, acct_menu_y(2) + btn_h / 2, 1, 76);
    assert(acct_open == ACCT_MENU && stub_logout_calls == logouts && t_dir == 1);
    finish_transition();
    assert(acct_open == 0 && stub_logout_calls == logouts + 1 && game_state == ST_LOGIN && login_after == ST_LOBBY);
    /* sign-out zeroes the local progress: cups, candies, classes, levels. */
    cups = 500;
    candies = 90;
    set_class_owned(CLASS_AZUM, 1);
    set_class_progress(CLASS_AZUM, 2, 3);
    player_class = CLASS_AZUM;
    progress_reset_on_signout();
    assert(cups == 0 && candies == 0);
    assert(class_owned_of(CLASS_AZUM) == 0 && player_class == CLASS_ORDINARY);
    assert(class_level_of(CLASS_AZUM) == 0 && class_unlocked_of(CLASS_AZUM) == 0);
    assert(achievement_mask == 0 && azum_revive_count == 0);

    /* local accounts expose only switch/sign-out, never password, deletion,
     * gifting, or cloud-facing controls. */
    stub_local_profile = 1;
    stub_login_status = 2;
    snprintf(stub_login_nick, sizeof(stub_login_nick), "%s", "device_player");
    acct_show(ACCT_MENU);
    adm_reset_log();
    draw_account();
    assert(adm_has_text("Change password") == 0 && adm_has_text("Sign out") == 1);
    logouts = stub_logout_calls;
    logic_touch(acct_x() + acct_w() / 2, acct_menu_y(1) + btn_h / 2, 0, 77);
    press_points_clear();
    assert(t_dir == 0 && stub_local_profile == 1);
    logic_touch(acct_x() + acct_w() / 2, acct_menu_y(1) + btn_h / 2, 1, 77);
    assert(t_dir == 1 && stub_local_profile == 1);
    finish_transition();
    assert(acct_open == 0 && stub_local_profile == 0 && stub_login_status == 0 && stub_logout_calls == logouts &&
           game_state == ST_LOGIN);

        /* without a login the account row leads to the login screen. */
    stub_login_status = 0;
    game_state = ST_LOBBY;
    logic_touch(menu_x() + menu_btn_w() / 2, menu_row(3) + btn_h / 2, 0, 77);
    press_points_clear();
    assert(acct_open == 0 && t_dir == 0);
    logic_touch(menu_x() + menu_btn_w() / 2, menu_row(3) + btn_h / 2, 1, 77);
    assert(acct_open == 0 && t_target == ST_LOGIN);
    t_dir = 0;
    t_target = 0;
    snprintf(stub_login_nick, sizeof(stub_login_nick), "%s", saved_nick);
    puts("account: menu, password change checks, sign-out, delete needs password + full swipe right");
}

/* a cached session is a normal return to play, not an implicit request to
 * open account. this guards app relaunches after online and local autologin. */
static void test_restored_session_starts_at_lobby(void) {
    double saved_state = game_state, saved_login = stub_login_status, saved_local = stub_local_profile;
    double saved_acct = acct_open, saved_pending = acct_pending;

    stub_login_status = 2;
    stub_local_profile = 0;
    game_state = ST_LOGIN;
    acct_show(ACCT_MENU);
    acct_pending = 1;
    startup_open_session_screen();
    assert(game_state == ST_LOBBY && acct_open == 0 && acct_pending == 0);

    /* device-only profiles use the same authenticated status and must land in
     * the lobby too. */
    stub_local_profile = 1;
    game_state = ST_LOGIN;
    acct_show(ACCT_MENU);
    acct_pending = 1;
    startup_open_session_screen();
    assert(game_state == ST_LOBBY && acct_open == 0 && acct_pending == 0);

    game_state = saved_state;
    stub_login_status = saved_login;
    stub_local_profile = saved_local;
    acct_open = saved_acct;
    acct_pending = saved_pending;
    puts("startup: restored account opens the lobby, never the Account tab");
}

/* gifts: two columns, the shop on the left fits whole, the collection on the
 * right scrolls smoothly. a card is one png plus a caption in its rarity
 * colour; cards have no buttons - a tap selects, the actions sit below the
 * columns. */
static void test_gifts_page(void) {
    double saved_w = screen_w, saved_h = screen_h;
    double saved_lang = language;
    screen_w = 720;
    screen_h = 1280;
    language = 1;
    memset(stub_gift_counts, 0, sizeof(stub_gift_counts));
    acct_open = ACCT_GIFTS;
    acct_gifts_page();
    assert(acct_gift_choice < 0 && acct_gift_own_row < 0);
    assert(str_eq(acct_gift_name(0), "Какашка") == 1);
    assert(str_eq(acct_gift_name(4), "Изумруд") == 1);
    assert(str_eq(acct_gift_name(5), "Череп") == 1);
    assert(net_gift_types() == NET_GIFT_TYPE_COUNT);
    assert(net_gift_price(0) == 25 && net_gift_price(3) == 400 && net_gift_price(4) == 500);
        /* selling pays back 85% of the price, buying always costs more. */
    assert(net_gift_refund(0) == 21 && net_gift_refund(1) == 85);
    assert(net_gift_refund(2) == 212 && net_gift_refund(3) == 340 && net_gift_refund(4) == 425);
    assert(net_gift_price(5) == 6666 && net_gift_refund(5) == 5666);
        /* stickers are real pngs, one picture per gift. */
    assert(str_eq(gift_tex(0), "gift_poop.png") == 1);
    assert(str_eq(gift_tex(1), "gift_cake.png") == 1);
    assert(str_eq(gift_tex(2), "gift_bear.png") == 1);
    assert(str_eq(gift_tex(3), "gift_rocket.png") == 1);
    assert(str_eq(gift_tex(4), "gift_emerald.png") == 1);
    assert(str_eq(gift_tex(5), "gift_skull.png") == 1);
        /* rarity: common white, rare blue, epic purple, exclusive special. */
    assert(gift_rarity(0) == 0 && gift_rarity(1) == 1 && gift_rarity(2) == 2);
    assert(gift_rarity(3) == 2 && gift_rarity(4) == 3 && gift_rarity(5) == 3);
    assert(str_eq(gift_rarity_name(0), "Обычный") == 1);
    assert(str_eq(gift_rarity_name(1), "Редкий") == 1);
    assert(str_eq(gift_rarity_name(2), "Эпический") == 1);
    assert(str_eq(gift_rarity_name(4), "Эксклюзивный") == 1);
    assert((gift_rarity_color(0) & 0xFFFFFFu) == 0xFFFFFFu);
    assert((gift_rarity_color(1) & 0xFFFFFFu) == 0x5CC8FFu);
    assert((gift_rarity_color(2) & 0xFFFFFFu) == 0xC08CFFu);
        /* the columns stand side by side and do not overlap. */
    assert(acct_gift_x(0) + acct_gift_col_w() < acct_gift_x(1));
    assert(acct_gift_x(1) + acct_gift_col_w() <= acct_x() + acct_w() + 1e-9);
        /* four catalogue cards fit; the remaining rows require shop scrolling. */
    for (double i = 0; i < 4; i++) {
        double cy = acct_gift_view_top() + i * acct_gift_step();
        assert(cy >= acct_gift_view_top());
        assert(cy + acct_gift_card_h() <= acct_gift_view_bottom() + 1e-9);
        assert(hit_acct_gift(acct_gift_x(0) + 10, cy + 5, i) == 1);
    }
    assert(acct_gift_shop_scroll_needed() == 1 && acct_gift_shop_scroll_max() > 0);
        /* empty collection: no rows and no scrolling. */
    assert(acct_gift_own_total() == 0 && acct_gift_scroll_max() == 0);
    gift_tex_draws = 0;
    last_gift_tex = "";
    draw_acct_gifts();
        /* the visible shop viewport draws four catalogue pictures; lower rows scroll in. */
    assert(gift_tex_draws == 4);
    assert(str_eq(last_gift_tex, "gift_rocket.png") == 1);
        /* an empty collection says "no gifts yet" under the my gifts header, in
         * the right column, not in the middle of the screen. */
    text_watch("Пока нет подарков");
    draw_acct_gifts();
    assert(stub_watch_hit == 1);
    assert(stub_watch_x >= acct_gift_x(1) - 1);
    assert(stub_watch_x <= acct_gift_x(1) + acct_gift_col_w());
    assert(stub_watch_y < acct_gift_view_top() + 30);
    text_watch("");

        /* two poops are two separate cards, the emerald is the third. */
    stub_gift_counts[0] = 2;
    stub_gift_counts[4] = 1;
    assert(acct_gift_own_total() == 3);
    assert(acct_gift_own_id(0) == 0 && acct_gift_own_id(1) == 0);
    assert(acct_gift_own_id(2) == 4 && acct_gift_own_id(3) == -1);
    assert(acct_gift_shop_rows() == NET_GIFT_TYPE_COUNT);
    acct_gift_choice = 0;
    acct_gift_is_owned = 0;
    acct_gift_own_row = -1;
    adm_reset_log();
    draw_acct_gifts();
    assert(adm_has_text("Осмотреть") == 0);
    acct_gift_choice = 4;
    acct_gift_is_owned = 1;
    acct_gift_own_row = 2;
    adm_reset_log();
    draw_acct_gifts();
    assert(adm_has_text("Осмотреть") == 1);
    assert(hit_acct_gift_inspect(acct_x() + 10, acct_below_fields() + 5) == 1);
    assert(hit_acct_gift_send(acct_gift_action_x(1) + 10, acct_below_fields() + 5) == 1);
    assert(hit_acct_gift_sell(acct_gift_action_x(2) + 10, acct_below_fields() + 5) == 1);
    acct_gift_choice = -1;
    acct_gift_is_owned = 0;
    acct_gift_own_row = -1;
    gift_tex_draws = 0;
    rainbow_text_n = 0;
    draw_acct_gifts();
        /* four visible shop cards and three owned ones, each with its own picture. */
    assert(gift_tex_draws == 7);
        /* the emerald caption is white: the colour lives on the stone itself. */
    int rainbow_emerald = 0;
    for (int i = 0; i < rainbow_text_n; i++)
        if (str_eq(rainbow_text[i], "Изумруд") == 1 || str_eq(rainbow_text[i], "Эксклюзивный") == 1)
            rainbow_emerald = 1;
    assert(rainbow_emerald == 0);

        /* a shop card: selection and "look | buy" under the columns. */
    double y = acct_gift_view_top() + 1 * acct_gift_step() + acct_gift_card_h() / 2;
    assert(touch_acct_gift_list(acct_gift_x(0) + 20, y, 0, 11) == 1);
    assert(touch_acct_gift_list(acct_gift_x(0) + 20, y, 1, 11) == 1);
    assert(acct_gift_choice == 1 && acct_gift_is_owned == 0);
    assert(hit_acct_gift_inspect(acct_x() + 10, acct_below_fields() + 5) == 0);
    assert(hit_acct_gift_buy(acct_x() + 10, acct_below_fields() + 5) == 1);
    assert(hit_acct_gift_buy(acct_x() + acct_w() - 10, acct_below_fields() + 5) == 1);
    assert(hit_acct_gift_send(acct_x() + 10, acct_below_fields() + 5) == 0);
    assert(hit_acct_gift_sell(acct_x() + acct_w() - 10, acct_below_fields() + 5) == 0);

        /* a tap on an owned card only selects it: the buttons live in the footer. */
    double oy = acct_gift_view_top() + 6;
    assert(touch_acct_gift_list(acct_gift_x(1) + 20, oy, 0, 12) == 1);
    assert(touch_acct_gift_list(acct_gift_x(1) + 20, oy + 2, 1, 12) == 1);
    assert(acct_gift_own_sel() == 0 && acct_gift_sel_id() == 0 && acct_gift_picked() == 1);
    assert(acct_gift_drag < 0 && acct_gift_busy == 0);
    assert(hit_acct_gift_buy(acct_x() + 10, acct_below_fields() + 5) == 0);
    assert(hit_acct_gift_inspect(acct_x() + 10, acct_below_fields() + 5) == 1);
    assert(hit_acct_gift_send(acct_x() + acct_gift_inspect_w() + ACCT_GIFT_COL_GAP + 10, acct_below_fields() + 5) == 1);
    assert(hit_acct_gift_sell(acct_x() + 2 * (acct_gift_inspect_w() + ACCT_GIFT_COL_GAP) + 10, acct_below_fields() + 5) == 1);
    assert(acct_x() + 3 * acct_gift_inspect_w() + 2 * ACCT_GIFT_COL_GAP <= acct_x() + acct_w() + 1e-9);
        /* sell in the footer sells the selected card. */
    acct_gift_sell();
    assert(acct_gift_busy == 1 && acct_gift_busy_mode == 3);
    acct_gift_busy = 0;
    acct_gift_busy_mode = 0;
    acct_msg = "";

        /* buying and selling take the balance from the database: even if the
         * local cups somehow got zeroed, the server number is not overwritten
         * with a zero. */
    cups = 0;
    acct_gift_choice = 4;
    acct_gift_is_owned = 0;
    acct_gift_busy = 1;
    acct_gift_busy_mode = 2;
    stub_gift_cups = 900;
    stub_gift_status = 2;
    acct_poll_gifts();
    assert(acct_gift_busy == 0 && cups == 900);
    cups = 0;
    acct_gift_choice = 0;
    acct_gift_is_owned = 1;
    acct_gift_own_row = 0;
    acct_gift_busy = 1;
    acct_gift_busy_mode = 3;
    stub_gift_cups = 137;
    stub_gift_status = 2;
    acct_poll_gifts();
    assert(acct_gift_busy == 0 && cups == 137 && acct_gift_is_owned == 0);
    acct_msg = "";

        /* the admin buys for free: buying starts with zero cups, and the balance
         * after the purchase is the untouched server one, no price deducted. */
    {
        char saved_nick[24];
        snprintf(saved_nick, sizeof(saved_nick), "%s", stub_login_nick);
        snprintf(stub_login_nick, sizeof(stub_login_nick), "%s", ADMIN_NICK);
        assert(admin_playing() == 1);
        cups = 0;
        acct_gift_choice = 2; /* teddy, 250 cups */
        acct_gift_is_owned = 0;
        acct_gift_buy();
        assert(acct_gift_busy == 1 && acct_gift_busy_mode == 2);
        stub_gift_cups = 55; /* server balance unchanged */
        stub_gift_status = 2;
        acct_poll_gifts();
        assert(acct_gift_busy == 0 && cups == 55);
        acct_msg = "";
        net_gift_count_add(2, -1); /* revert cached teddy count */
        snprintf(stub_login_nick, sizeof(stub_login_nick), "%s", saved_nick);
    }

        /* qwerty is a cheat-only moderator; the shop treats him as a normal player. */
    {
        char saved_nick_q[24];
        snprintf(saved_nick_q, sizeof(saved_nick_q), "%s", stub_login_nick);
        snprintf(stub_login_nick, sizeof(stub_login_nick), "%s", "qwertyuiopajcb");
        assert(admin_playing() == 0 && admin_gifts_allowed() == 0);
        cups = 0;
        acct_gift_choice = 2; /* teddy, 250 cups */
        acct_gift_is_owned = 0;
        acct_msg = "";
        acct_gift_buy();
        assert(acct_gift_busy == 0 && strcmp(acct_msg, "Не хватает кубков") == 0);
        cups = 300;
        acct_gift_buy();
        assert(acct_gift_busy == 1 && acct_gift_busy_mode == 2);
        stub_gift_cups = 50; /* 300 - 250: he pays the full price */
        stub_gift_status = 2;
        acct_poll_gifts();
        assert(acct_gift_busy == 0 && cups == 50);
        acct_msg = "";
        net_gift_count_add(2, -1); /* revert cached teddy count */
        snprintf(stub_login_nick, sizeof(stub_login_nick), "%s", saved_nick_q);
    }

        /* selling removes only the sticker that was sold: the second poop and the
         * emerald stay. the list used to be wiped whole, so it looked like the
         * emerald went with the poop. */
    stub_gift_counts[0] = 2;
    stub_gift_counts[4] = 1;
    acct_gift_choice = 0;
    acct_gift_is_owned = 1;
    acct_gift_own_row = 0;
    acct_gift_busy = 1;
    acct_gift_busy_mode = 3;
    stub_gift_cups = 137;
    stub_gift_status = 2;
    acct_poll_gifts();
    assert(stub_gift_counts[0] == 1 && stub_gift_counts[4] == 1);
    assert(acct_gift_own_total() == 2);
    assert(acct_gift_own_id(0) == 0 && acct_gift_own_id(1) == 4);
    acct_msg = "";

        /* a refused action (another one is running) must not leave the page stuck
         * on "selling...". */
    stub_gift_action_ok = 0;
    stub_gift_counts[0] = 1;
    acct_gift_choice = 0;
    acct_gift_is_owned = 1;
    acct_gift_own_row = 0;
    acct_gift_sell();
    assert(acct_gift_busy == 0 && acct_gift_busy_mode == 3);
        /* the sticker of a refused request must not move into the next action:
         * otherwise selling the wrong sticker would pass silently. */
    assert(acct_gift_acted == -1);
    stub_gift_action_ok = 1;
    acct_msg = "";

        /* a purchase adds exactly one sticker and leaves the others alone. */
    acct_gift_choice = 4;
    acct_gift_is_owned = 0;
    acct_gift_busy = 1;
    acct_gift_busy_mode = 2;
    stub_gift_cups = 900;
    stub_gift_status = 2;
    acct_poll_gifts();
    assert(stub_gift_counts[4] == 2 && stub_gift_counts[0] == 1);
    acct_msg = "";

        /* while a request is in flight the selection can change: the sticker that
         * was pressed is the one applied. */
    acct_gift_choice = 3;
    acct_gift_is_owned = 0;
    acct_gift_buy();
    acct_gift_choice = 0; /* selection changed while request in flight */
    stub_gift_cups = 640;
    stub_gift_status = 2;
    acct_poll_gifts();
    assert(stub_gift_counts[3] == 1);
    assert(acct_gift_acted == -1);
    net_gift_count_add(3, -1);
    acct_msg = "";

    /* both gift columns scroll independently; compact height makes the six-row
     * shop list scroll too, while the long collection keeps its inertia checks.
     * (820 rather than 720: the roulette row below the panels eats 80px.) */
    double saved_scroll_screen_h = screen_h;
    screen_h = 820;
    stub_gift_counts[0] = 15;
    assert(acct_gift_scroll_needed() == 1 && acct_gift_scroll_max() > 0);
    acct_gift_scroll = 0;
    acct_gift_vel = 0;
    double sy = acct_gift_view_top() + 40;
    assert(acct_gift_shop_scroll_needed() == 1);
    double shop_x = acct_gift_panel_x(0) + acct_gift_panel_w() - 3;
    assert(touch_acct_gift_list(shop_x, sy, 0, 20) == 1);
    assert(touch_acct_gift_list(shop_x, sy - 45, 2, 20) == 1);
    assert(fabs(acct_gift_shop_scroll - 45) < 1e-9 && acct_gift_scroll == 0);
    assert(touch_acct_gift_list(shop_x, sy - 45, 1, 20) == 1);
    acct_gift_shop_scroll = 0;
    acct_gift_shop_vel = 0;
    double sx = acct_gift_panel_x(1) + acct_gift_panel_w() - 3;
    /* right-margin thumb swipe (outside center column) scrolls smoothly. */
    assert(touch_acct_gift_list(sx, sy, 0, 14) == 1);
    /* secondary pointer cannot hijack an active collection drag. */
    assert(touch_acct_gift_list(acct_gift_x(1) + 20, sy + 50, 0, 19) == 1);
    assert(acct_gift_drag == 14);
    assert(touch_acct_gift_list(sx, sy - 60, 2, 14) == 1);
    /* duplicate zero-delta move does not wipe velocity. */
    assert(touch_acct_gift_list(sx, sy - 60, 2, 14) == 1);
    assert(fabs(acct_gift_scroll - 60) < 1e-9 && acct_gift_shop_scroll == 0);
    assert(touch_acct_gift_list(sx, sy - 60, 1, 14) == 1);
    assert(acct_gift_drag < 0);
    assert(acct_gift_vel > 100 && fabs(acct_gift_vel) <= 2200 + 1e-9);
    assert(fabs(acct_gift_scroll - 60) < 1e-9);
    double before = acct_gift_scroll;
    acct_gift_scroll_tick();
    double moved = acct_gift_scroll - before;
    assert(moved > 0 && moved <= 2200 * dt + 1e-9);
    assert(fabs(fmod(acct_gift_scroll, acct_gift_step())) > 1e-6);
    /* thumb-lift centroid roll in opposite direction never reverses flick. */
    acct_gift_scroll = 0;
    assert(touch_acct_gift_list(acct_gift_x(1) + 20, sy + 160, 0, 17) == 1);
    assert(touch_acct_gift_list(acct_gift_x(1) + 20, sy + 110, 2, 17) == 1);
    acct_gift_scroll_tick();
    assert(touch_acct_gift_list(acct_gift_x(1) + 20, sy + 55, 2, 17) == 1);
    acct_gift_scroll_tick();
    assert(touch_acct_gift_list(acct_gift_x(1) + 20, sy + 72, 2, 17) == 1);
    assert(touch_acct_gift_list(acct_gift_x(1) + 20, sy + 72, 1, 17) == 1);
    assert(acct_gift_vel > 200);
    /* holding finger still before release stops velocity cleanly at zero. */
    assert(touch_acct_gift_list(acct_gift_x(1) + 20, sy, 0, 16) == 1);
    assert(touch_acct_gift_list(acct_gift_x(1) + 20, sy - 80, 2, 16) == 1);
    for (int i = 0; i < 4; i++) acct_gift_scroll_tick();
    assert(touch_acct_gift_list(acct_gift_x(1) + 20, sy - 80, 1, 16) == 1);
    assert(acct_gift_vel == 0);
    /* scrolling never leaves the list. */
    acct_gift_scroll = 0;
    acct_gift_vel = -500;
    for (int i = 0; i < 200; i++) acct_gift_scroll_tick();
    assert(acct_gift_scroll == 0);
    acct_gift_scroll = acct_gift_scroll_max();
    acct_gift_vel = 500;
    for (int i = 0; i < 200; i++) acct_gift_scroll_tick();
    assert(fabs(acct_gift_scroll - acct_gift_scroll_max()) < 1e-9);
    /* after scrolling a tap picks the row under the finger. */
    acct_gift_scroll = acct_gift_step() * 3;
    double ty = acct_gift_view_top() + acct_gift_step() / 2;
    assert(touch_acct_gift_list(acct_gift_x(1) + 20, ty, 0, 15) == 1);
    assert(touch_acct_gift_list(acct_gift_x(1) + 20, ty, 1, 15) == 1);
    assert(acct_gift_own_sel() == 3 && acct_gift_sel_id() == 0);
    screen_h = saved_scroll_screen_h;

    stub_scissor_calls = 0;
    stub_scissor_active = 0;
    draw_acct_gifts();
    assert(stub_scissor_calls >= 2 && stub_scissor_active == 0);
    acct_open = 0;
    acct_gift_choice = -1;
    acct_gift_own_row = -1;
    acct_gift_is_owned = 0;
    acct_gift_scroll = 0;
    acct_gift_vel = 0;
    acct_gift_drag = -1;
    acct_gift_busy = 0;
    memset(stub_gift_counts, 0, sizeof(stub_gift_counts));
    language = saved_lang;
    screen_w = saved_w;
    screen_h = saved_h;
    puts("gifts: PNG stickers, rarity colours, footer actions and a soft scroll");
}

/* legal part: chat filter, consent at login, the lobby question, the
 * documents window over the warning and account deletion. */
static void test_legal(void) {
    double saved_lang = language;
    double saved_w = screen_w, saved_h = screen_h;
    screen_w = 1280;
    screen_h = 720;
    language = 1;

        /* swearing, its latin lookalikes, noisy spellings and links become asterisks. */
    assert_clean("привет хуй", "привет ***");
    assert_clean("Пиздец!", "***");
    assert_clean("cyka blyat", "*** ***");
    assert_clean("huy", "***");
    assert_clean("х.у.й", "***");
    assert_clean("xyй", "***");
    assert_clean("заебал уже", "*** уже");
    assert_clean("fuck you", "*** you");
    assert_clean("заходи на site.ru", "заходи на ***");
    assert_clean("https://x.com/a", "***");
    assert_clean("t.me/chan", "***");
        /* ordinary words that look like banned ones are left alone. */
    assert_clean("себе хлеб небо тебе веб вебинар психуй застрахуй", "себе хлеб небо тебе веб вебинар психуй застрахуй");
    assert_clean("спидран мандарин сукно употреблять упорный оскорблять", "спидран мандарин сукно употреблять упорный оскорблять");
    assert_clean("ebuC web ebay hello pizza 12:00 1.5", "ebuC web ebay hello pizza 12:00 1.5");
    assert_clean("ebat", "***");
    assert(nick_blocked("huy228") == 1);
    assert(nick_blocked("Dimasi4ek229") == 0);
    assert(nick_blocked("ebuc_fan") == 0);
    assert(nick_blocked("tester") == 0);

        /* login: the dedicated device-only route switches to a name-only
     * form. it never asks for server consent or a password, then returns to
     * the same lobby destination as an ordinary account entry. */
    language = 0;
    stub_pd_ver = 0;
    stub_login_status = 0;
    game_state = ST_LOGIN;
    t_dir = 0;
    warn_open = 0;
    studio_open = 0;
    login_open();
    assert(login_local_mode == 0 && login_consent == 0);
    /* the local/online switch is deliberately secondary: lower-right, away
     * from the name/password form and its primary action. */
    assert(login_mode_x() > screen_w / 2 && login_mode_y() > screen_h / 2);
    logic_touch(login_mode_x() + login_mode_w() / 2, login_mode_y() + btn_h * 0.38, 0, 39);
    press_points_clear();
    assert(login_local_mode == 0);
    logic_touch(login_mode_x() + login_mode_w() / 2, login_mode_y() + btn_h * 0.38, 1, 39);
    assert(login_local_mode == 1 && login_btn_y() < login_pass_y());
    login_nick = "device_player";
    login_pass = "ignored";
    login_after = ST_LOBBY;
    login_do();
    assert(stub_local_profile == 1 && stub_login_status == 2 && str_eq(stub_login_nick, "device_player") == 1);
    assert(t_dir == 1 && t_target == ST_LOBBY && stub_pd_ver == 0);
    t_dir = 0;
    t_target = 0;
    stub_local_profile = 0;
    stub_login_status = 0;
    login_open();
    language = 1;

        /* online login still requires consent, and it starts unticked. */
    assert(login_consent == 0);
    login_nick = "tester";
    login_pass = "secret1";
    login_do();
    assert(login_status == 8 && str_eq(login_error_text(), tr_consent_needed()) == 1);
    login_nick = "huy";
    login_do();
    assert(login_status == 9);
    login_nick = "tester";
    login_status = 8;
    logic_touch(login_consent_x() + 10, login_consent_y() + 10, 0, 40);
    press_points_clear();
    assert(login_consent == 1 && login_status == 0);
    stub_pin2 = (int)pin2_hash("lock42");
    login_pin2 = "";
    login_do();
    assert(login_status == 10 && str_eq(login_error_text(), tr_login_pin2_error()) == 1);
    login_pin2 = "lock42";
    int uploads = stub_pd_uploads;
    login_do();
    assert(login_status == 0 && stub_pd_ver == LEGAL_DOCS_VERSION && stub_pd_uploads == uploads + 1);
    stub_pin2 = 0;
    t_dir = 0;
    t_target = 0;
        /* the link under the box opens the documents and the nick is kept. */
    logic_touch(center_x(login_more_w()) + login_more_w() / 2, login_more_y() + btn_h * 0.4, 0, 41);
    press_points_clear();
    assert(docs_open == 0 && t_dir == 0);
    logic_touch(center_x(login_more_w()) + login_more_w() / 2, login_more_y() + btn_h * 0.4, 1, 41);
    assert(docs_open == 0 && t_dir == 1);
    finish_transition();
    assert(docs_open == 1 && docs_page == LEGAL_PAGE_CONSENT - 2 && str_eq(login_nick, "tester") == 1);
    docs_close();
    login_open();
    /* the checkbox follows the stored consent on re-entry. */
    assert(login_consent == consent_ok());

        /* a player who signed in before consent existed is asked in the lobby, once. */
    stub_pd_ver = 0;
    stub_login_status = 2;
    game_state = ST_LOBBY;
    docs_asked = 0;
    docs_tick();
    assert(docs_open == 1 && docs_ask == 1 && docs_page == LEGAL_PAGE_CONSENT);
    logic_touch(docs_mid_x() + docs_mid_w() / 2, docs_row_y() + btn_h / 2, 0, 42);
    press_points_clear();
    assert(docs_open == 1 && t_dir == 0);
    logic_touch(docs_mid_x() + docs_mid_w() / 2, docs_row_y() + btn_h / 2, 1, 42);
    assert(docs_open == 1 && t_dir == 1);
    finish_transition();
    assert(docs_open == 0 && stub_pd_ver == LEGAL_DOCS_VERSION);
    docs_tick();
    assert(docs_open == 0);
        /* refusal: the player signs out. */
    int logouts_before_refuse = stub_logout_calls;
    stub_pd_ver = 0;
    docs_show(LEGAL_PAGE_CONSENT, 1);
    logic_touch(docs_mid_x() + docs_mid_w() / 2, docs_refuse_y() + btn_h / 2, 0, 43);
    press_points_clear();
    assert(t_dir == 0);
    logic_touch(docs_mid_x() + docs_mid_w() / 2, docs_refuse_y() + btn_h / 2, 1, 43);
    finish_transition();
    assert(docs_open == 0 && stub_logout_calls == logouts_before_refuse + 1 && stub_login_status == 0 &&
           game_state == ST_LOGIN && login_after == ST_LOBBY);
        /* online does not open without consent - the question is shown instead. */
    stub_login_status = 2;
    open_online();
    assert(docs_open == 0 && t_dir == 1);
    finish_transition();
    assert(docs_open == 1 && docs_ask == 1 && t_dir == 0);
    docs_close();
    stub_pd_ver = LEGAL_DOCS_VERSION;

        /* paging; the delete button opens the account screen over the documents. */
    docs_show(0, 0);
    assert(hit_docs_prev(docs_prev_x() + docs_nav_w() / 2, docs_row_y() + btn_h / 2) == 0);
    logic_touch(docs_next_x() + docs_nav_w() / 2, docs_row_y() + btn_h / 2, 0, 44);
    press_points_clear();
    assert(docs_page == 0 && t_dir == 0);
    logic_touch(docs_next_x() + docs_nav_w() / 2, docs_row_y() + btn_h / 2, 1, 44);
    assert(docs_page == 0 && t_dir == 1);
    finish_transition();
    assert(docs_page == 1);
    docs_show(LEGAL_PAGES - 1, 0);   /* music credits are the final legal page */
    assert(hit_docs_next(docs_next_x() + docs_nav_w() / 2, docs_row_y() + btn_h / 2) == 0);
    docs_show(LEGAL_PAGE_RIGHTS, 0);
    logic_touch(docs_mid_x() + docs_mid_w() / 2, docs_row_y() + btn_h / 2, 0, 45);
    press_points_clear();
    assert(t_dir == 0);
    logic_touch(docs_mid_x() + docs_mid_w() / 2, docs_row_y() + btn_h / 2, 1, 45);
    finish_transition();
    assert(acct_open == ACCT_DELETE && docs_open == 1 && stub_delete_calls == 0);
    test_account_delete();
        /* back closes the account screen and leaves the documents open. */
    assert(logic_back() == 1 && t_dir == 1 && acct_open == ACCT_DELETE);
    finish_transition();
    assert(acct_open == 0 && docs_open == 1);
    docs_close();
        /* without a login there is no delete button. */
    stub_login_status = 0;
    docs_show(LEGAL_PAGE_RIGHTS, 0);
    assert(docs_has_mid() == 0);
    docs_close();

        /* start-up warning: documents open a window on top of it. */
    warn_open = 1;
    warn_closing = 0;
    logic_touch(warn_docs_x() + warn_docs_w() / 2, warn_btn_y() + btn_h / 2, 0, 47);
    press_points_clear();
    assert(docs_open == 0 && t_dir == 0);
    logic_touch(warn_docs_x() + warn_docs_w() / 2, warn_btn_y() + btn_h / 2, 1, 47);
    assert(docs_open == 0 && t_dir == 1);
    finish_transition();
    assert(docs_open == 1 && warn_open == 1);
    assert(logic_back() == 1 && docs_open == 1);
    finish_transition();
    assert(docs_open == 0);
    warn_open = 0;

    test_account_screen();
    test_pin2_management();
    stub_login_status = 2;

        /* character descriptions are original phrases and are not translated; hp is kept. */
    language = 1;
    assert(str_eq(tr_class_ordinary_desc(), "I was the first") == 1);
    assert(strstr(tr_achievement_last_hp_desc(), "HP") != NULL);

    game_state = ST_LOBBY;
    language = saved_lang;
    screen_w = saved_w;
    screen_h = saved_h;
    puts("legal: chat filter, sign-in consent, lobby consent ask, documents window, account deletion");
}

/* game start: the epilepsy warning is followed by the mandatory local/online
 * account choice.  there is no guest lobby. */
static void test_start_gate(void) {
    game_reset();
    game_state = ST_LOBBY;
    stub_login_status = 0;
    stub_local_profile = 0;
    dt = 0.1;

        /* every launch starts with the warning and nothing covers it. */
    stub_legal_ts = 0;
    start_gate_init();
    assert(warn_open == 1 && warn_closing == 0 && warn_a == 1);
        /* a touch on the warning does not fall through to the lobby. */
    logic_touch(menu_x() + menu_btn_w() / 2, menu_row(1) + btn_h / 2, 0, 71);
    assert(t_dir == 0);
        /* the accept button waits until the warning is read, then fades it away
         * and immediately opens the mandatory local/online account choice. */
    int i = 0;
    while (i < 40 && warn_ready < 1) {
        update_warning();
        i = i + 1;
    }
    assert(warn_ready >= 1);
    legal_accept();
    while (i < 120 && warn_open == 1) {
        update_warning();
        ui_buttons_tick();
        i = i + 1;
    }
    while (i < 140 && ui_button_phase != 0) {
        ui_buttons_tick();
        i = i + 1;
    }
    assert(warn_open == 0 && warn_a == 0 && game_state == ST_LOGIN && login_after == ST_LOBBY && ui_button_phase == 0);
    /* back is consumed until a local or online account has been created. */
    assert(logic_back() == 1 && game_state == ST_LOGIN && t_dir == 0);
    login_local_mode = 1;
    login_nick = "first_local";
    login_do();
    assert(stub_login_status == 2 && stub_local_profile == 1 && t_dir == 1 && t_target == ST_LOBBY);
    t_dir = 0;
    t_target = 0;
    t_fade = 0;
    stub_local_profile = 0;
    stub_login_status = 2;
    press_points_clear();
    stub_legal_ts = 0;
    puts("start gate: warning requires a local or online account before the lobby");
}

/* admin panel: closing it any way also hides the keyboard. it used to stay
 * on top of the lobby and eat touches after the panel closed. */
static void test_admin_keyboard(void) {
    double saved_stat = game_state;
    double saved_open = admin_panel_open;
    double saved_dir = t_dir;
    t_dir = 0;
    game_state = ST_LOBBY;

        /* the android back button. */
    admin_panel_open = 1;
    admin_tab = 1;
    keyboard_show();
    assert(keyboard_visible() == 1);
    logic_back();
    assert(admin_panel_open == 0 && keyboard_visible() == 0);

        /* the cross in the panel header. */
    admin_panel_open = 1;
    keyboard_show();
    admin_panel_close();
    assert(admin_panel_open == 0 && keyboard_visible() == 0);

        /* switching to the players tab must not leave the gift field keyboard up. */
    admin_panel_open = 1;
    admin_tab = 1;
    keyboard_show();
    admin_panel_press(admin_panel_x() + 4, admin_content_top() + 4);
    assert(admin_tab == 0 && keyboard_visible() == 0);

    admin_panel_open = saved_open;
    game_state = saved_stat;
    t_dir = saved_dir;
    keyboard_hide();
    puts("admin panel: every way of closing it also hides the keyboard");
}

/* ccp "admin commands" tab: a fixed, button-only event grid. */
static void test_admin_commands(void) {
    double saved_w = screen_w, saved_h = screen_h, saved_stat = game_state;
    double saved_tab = admin_tab, saved_open = admin_panel_open, saved_dir = t_dir;
    double saved_event = stub_event_mode;
    screen_w = 720;
    screen_h = 1280;
    game_state = ST_LOBBY;
    t_dir = 0;
    stub_login_status = 2;
    stub_event_mode = 0;
    snprintf(stub_login_nick, sizeof(stub_login_nick), "%s", ADMIN_NICK);
    assert(admin_commands_allowed() == 1 && admin_tab_slots() == 3);
    snprintf(stub_login_nick, sizeof(stub_login_nick), "%s", "qwertyuiopajcb");
    assert(admin_commands_allowed() == 1 && admin_tab_slots() == 2);
    snprintf(stub_login_nick, sizeof(stub_login_nick), "%s", "Sanch");
    assert(admin_commands_allowed() == 0 && admin_tab_slots() == 1);
    snprintf(stub_login_nick, sizeof(stub_login_nick), "%s", ADMIN_NICK);

    /* the nominal ccp canvas is fixed; only a too-narrow screen may shrink it. */
    assert(admin_panel_w() == ADMIN_PANEL_DESIGN_W);
    assert(admin_header_h() == ADMIN_PANEL_DESIGN_HEADER_H && admin_row_h() == ADMIN_PANEL_DESIGN_ROW_H);
    admin_panel_open = 1;
    admin_tab = 0;
    {
        double full = admin_panel_w() - 2 * admin_pad();
        double tw = (full - 2 * admin_gap()) / 3;
        admin_panel_press(admin_panel_x() + admin_pad() + 2 * (tw + admin_gap()) + tw / 2,
                          admin_content_top() + 4);
    }
    assert(admin_tab == 2);
    admin_cmd_reset();
    admin_cmd_tick();
    adm_reset_log();
    admin_draw();
    assert(adm_all_black_or_white() == 1 && adm_all_flat() == 1 && adm_has_black_fill() == 1);
    assert(adm_has_text(language == 1 ? "Запустить ивент" : "Run event") == 1);
    assert(adm_has_text(admin_cmd_write_title()) == 1);
    assert(adm_has_text(admin_cmd_write_button()) == 1);
    assert(adm_has_text("0") == 1 && adm_has_text("1") == 1);
    assert(adm_has_text("5") == 0);
    assert(ADMIN_CMD_EVENT_COUNT == 7 && admin_cmd_event_at(5) == 6 && admin_cmd_event_at(6) == 7);
    assert(ADMIN_CMD_EVENT_H == 56 && ADMIN_CMD_EVENT_W == 68);
    assert(admin_cmd_number_y() + ADMIN_CMD_EVENT_H <= admin_panel_y() + admin_panel_h() - admin_pad() + 8.01);
    {
        double x0, y0, x1, y1, x4, y4;
        admin_cmd_event_rect(0, &x0, &y0);
        admin_cmd_event_rect(1, &x1, &y1);
        admin_cmd_event_rect(4, &x4, &y4);
        assert(x1 > x0 && y1 == y0 && x4 > x1 && y4 == y0);
    }
    /* the horizontal event strip scrolls by wheel or drag, and the banner write field owns the keyboard. */
    assert(admin_cmd_scroll_max() > 0);
    assert(admin_cmd_wheel(-3) == 1 && admin_cmd_scroll > 0);
    adm_reset_log();
    admin_draw();
    assert(adm_has_text("7") == 1);
    admin_cmd_scroll = 0;
    admin_cmd_press(admin_cmd_x() + 8, admin_cmd_write_y() + 8);
    assert(keyboard_visible() == 1);
    keyboard_hide();

    /* each digit is its own launch button; event zero switches all events off. */
    admin_cmd_event_press(4);
    assert(admin_cmd_selected == 4 && stub_event_mode == 4 && admin_cmd_status == 2);
    admin_cmd_event_press(0);
    assert(stub_event_mode == 0 && admin_cmd_selected == 0 && admin_cmd_status == 3);

    /* removed event 5 cannot be selected; event zero is idempotent and never
     * toggles disco on. */
    admin_cmd_event_press(6);
    assert(stub_event_mode == 6);
    admin_cmd_event_press(5);
    assert(stub_event_mode == 6 && admin_cmd_selected == 6);
    {
        double bx0, by0;
        admin_cmd_event_rect(0, &bx0, &by0);
        assert(admin_cmd_touch(bx0 + ADMIN_CMD_EVENT_W / 2, by0 + ADMIN_CMD_EVENT_H / 2, 0, 1) == 1);
        assert(admin_cmd_touch(bx0 + ADMIN_CMD_EVENT_W / 2, by0 + ADMIN_CMD_EVENT_H / 2, 1, 1) == 1);
        assert(stub_event_mode == 0 && admin_cmd_selected == 0 && admin_cmd_status == 3);
        assert(admin_cmd_touch(bx0 + ADMIN_CMD_EVENT_W / 2, by0 + ADMIN_CMD_EVENT_H / 2, 0, 1) == 1);
        assert(admin_cmd_touch(bx0 + ADMIN_CMD_EVENT_W / 2, by0 + ADMIN_CMD_EVENT_H / 2, 1, 1) == 1);
        assert(stub_event_mode == 0);
    }

    /* touching a number in the horizontal strip launches it directly. */
    {
        double bx2, by2;
        admin_cmd_event_rect(2, &bx2, &by2);
        assert(admin_cmd_touch(bx2 + ADMIN_CMD_EVENT_W / 2, by2 + ADMIN_CMD_EVENT_H / 2, 0, 2) == 1);
        assert(admin_cmd_touch(bx2 + ADMIN_CMD_EVENT_W / 2, by2 + ADMIN_CMD_EVENT_H / 2, 1, 2) == 1);
    }
    assert(admin_cmd_selected == 2 && stub_event_mode == 2 && admin_cmd_status == 2);

    /* the h4c4k0r event is an event-operator action in the launcher, not in
     * the unrelated cheats grid. */
    admin_cmd_event_press(7);
    assert(stub_event_mode == 7);
    stub_event_mode = 4;
    snprintf(stub_login_nick, sizeof(stub_login_nick), "%s", "qwertyuiopajcb");
    admin_cmd_event_press(6);
    assert(stub_event_mode == 6 && admin_cmd_status == 2);
    admin_cmd_event_press(7);
    assert(stub_event_mode == 7 && admin_cmd_status == 2);
    snprintf(stub_login_nick, sizeof(stub_login_nick), "%s", "Sanch");
    admin_cmd_event_press(7);
    assert(stub_event_mode == 7);

    snprintf(stub_login_nick, sizeof(stub_login_nick), "%s", ADMIN_NICK);
    admin_cmd_reset();
    admin_tab = saved_tab;
    admin_panel_open = saved_open;
    game_state = saved_stat;
    t_dir = saved_dir;
    screen_w = saved_w;
    screen_h = saved_h;
    stub_event_mode = saved_event;
    keyboard_hide();
    stub_kb_set("");
    puts("admin commands tab: fixed button-only event picker OK");
}

/* android exposes system.currenttimemillis() as ds_wall_clock(). the lobby
 * shows neither a countdown timer nor any new year inscription; the
 * days-left helper still feeds the lobby npc dialogue. */
static void test_lobby_greeting(void) {
    long saved_clock = stub_wall_clock;
    double saved_language = language, saved_dialogue_line = cube_npc_dialogue_line;
    double saved_state = game_state, saved_phase = ui_button_phase, saved_time = ui_button_t;

    assert(countdown_target() == 1798747200L); /* 2026-12-31 20:00 utc = utc+4 midnight */
    language = 1;
    stub_wall_clock = countdown_target() - (52L * 24L * 60L + 4L * 60L + 55L) * 60L;
    cube_npc_dialogue_line = 1;
    assert(countdown_days_left(stub_wall_clock) == 52);
    assert(strcmp(helpy_dialogue_text(), "Кажется, новогодний ивент уже через 52 дня.") == 0);

    stub_wall_clock = countdown_target();
    assert(countdown_days_left(stub_wall_clock) == 0);
    assert(strcmp(helpy_dialogue_text(), "Кажется, новогодний ивент уже через 0 дней.") == 0);

    stub_wall_clock = countdown_target() + 3L * 24L * 60L * 60L;
    assert(countdown_days_left(stub_wall_clock) == 0);
    assert(strcmp(helpy_dialogue_text(), "Кажется, новогодний ивент уже через 0 дней.") == 0);

    language = 0;
    stub_wall_clock = countdown_target() - 60;
    assert(strcmp(helpy_dialogue_text(), "Looks like the New Year event is in 0 days.") == 0);


    stub_wall_clock = saved_clock;
    language = saved_language;
    cube_npc_dialogue_line = saved_dialogue_line;
    game_state = saved_state;
    ui_button_phase = saved_phase;
    ui_button_t = saved_time;
    puts("lobby countdown helper: days-left and npc dialogue OK");
}

/* the exporter must hand out a real .zip: the packs screen tells players to
 * unzip it, repaint the pngs and import it again, so every entry has to be
 * stored with a crc a normal unzip tool accepts. */
static void test_pack_export(void) {
    int size, count = 0, seen_png = 0, seen_gift = 0, seen_guide = 0, seen_name = 0;
    double saved_language = language;
    char names[2048];
    char *cursor;
    language = 1;
    assert(strcmp(tr_packs_btn(), "Паки") == 0);
    assert(strcmp(tr_packs_example(), "Скачать пример") == 0);
    language = 0;
    assert(strcmp(tr_packs_btn(), "Packs") == 0);
    assert(strcmp(tr_packs_example(), "Download example") == 0);
    language = saved_language;
    if (ds_asset_list("", names, (int)sizeof(names)) == 0) {
        puts("texture pack export: skipped (no asset folder in the harness)");
        return;
    }
    size = pack_export_build();
    assert(size > 0);
    assert(size < PACK_EXPORT_MAX);
    assert(zip_u32((const unsigned char *)pack_export_zip) == 0x04034b50u);
    count = zip_list(pack_export_zip, size, names, (int)sizeof(names));
    assert(count >= 30);
    cursor = names;
    while (cursor && *cursor) {
        char *nl = strchr(cursor, '\n');
        if (nl)
            *nl = 0;
        /* flat names: the pack loader looks assets up by their bare name.
         * the one text entry explains those names to a pack author. */
        assert(strchr(cursor, '/') == NULL);
        if (strcmp(cursor, PACK_EXPORT_GUIDE_FILE) == 0) {
            seen_guide = 1;
        } else if (strcmp(cursor, PACK_EXPORT_NAME_FILE) == 0) {
            seen_name = 1;
        } else {
            assert(packs_ends_with(cursor, ".png") == 1);
            if (strncmp(cursor, "gift_", 5) == 0)
                seen_gift = 1;
            else
                seen_png = 1;
        }
        assert(zip_find(pack_export_zip, size, cursor, NULL, NULL, NULL, NULL) == 1);
        cursor = nl ? nl + 1 : NULL;
    }
    assert(seen_png == 1 && seen_gift == 1 && seen_guide == 1 && seen_name == 1);
    assert(zip_find(pack_export_zip, size, BATTLE_PASS_BG, NULL, NULL, NULL, NULL) == 1);
    /* the built-in textures are the base of a pack: reading one back gives the
     * same bytes as the file it was copied from. */
    {
        static unsigned char out[PACK_CHUNK_MAX];
        static unsigned char direct[PACK_CHUNK_MAX];
        int got = zip_extract(pack_export_zip, size, "grass.png", out, (int)sizeof(out));
        int want = ds_asset_extract("grass.png", direct, (int)sizeof(direct));
        assert(got == want && got > 0);
        assert(memcmp(out, direct, (size_t)got) == 0);
    }
    /* the guide identifies each fighter/pose filename and makes the
     * ordinary-to-santa swap explicit without touching pumpkin skin files. */
    {
        static unsigned char guide[8192];
        int got = zip_extract(pack_export_zip, size, PACK_EXPORT_GUIDE_FILE, guide, (int)sizeof(guide) - 1);
        assert(got > 0);
        guide[got] = 0;
        assert(strstr((const char *)guide, "ordinary.png                 Ordinary Cube - idle") != NULL);
        assert(strstr((const char *)guide, "ordinary_gold.png            Pumpkin Cube special skin - idle") != NULL);
        assert(strstr((const char *)guide, "santa_punch.png -> ordinary_punch.png") != NULL);
        assert(strstr((const char *)guide, "PACK_NAME.txt stores the name") != NULL);
        assert(strstr((const char *)guide, "never overwrites the game's") != NULL);
    }
    {
        static unsigned char label[64];
        int got = zip_extract(pack_export_zip, size, PACK_EXPORT_NAME_FILE, label, (int)sizeof(label) - 1);
        assert(got > 0);
        label[got] = 0;
        assert(strcmp((const char *)label, "Обычный\n") == 0);
    }
    /* and the archive survives a round trip through the import path. */
    {
        static unsigned char round[PACK_ZIP_MAX];
        char listed[PACKS_LIST_MAX];
        memcpy(round, pack_export_zip, (size_t)size);
        assert(zip_list(round, size, listed, (int)sizeof(listed)) == count);
    }
    /* the ready-made example download is a valid, named zip containing the
     * real built-in game textures (never placeholder circles) plus the guide. */
    size = pack_example_build();
    assert(size > 0 && size < PACK_EXPORT_MAX);
    assert(zip_find(pack_export_zip, size, "ordinary.png", NULL, NULL, NULL, NULL) == 1);
    assert(zip_find(pack_export_zip, size, "astra_punch.png", NULL, NULL, NULL, NULL) == 1);
    assert(zip_find(pack_export_zip, size, "azum.png", NULL, NULL, NULL, NULL) == 1);
    assert(zip_find(pack_export_zip, size, "santa.png", NULL, NULL, NULL, NULL) == 1);
    assert(zip_find(pack_export_zip, size, "grass.png", NULL, NULL, NULL, NULL) == 1);
    assert(zip_find(pack_export_zip, size, PACK_EXPORT_GUIDE_FILE, NULL, NULL, NULL, NULL) == 1);
    {
        static unsigned char want_ord[8192], got_ord[8192];
        static unsigned char want_astra[8192], got_astra[8192];
        int want = ds_asset_extract("ordinary.png", want_ord, (int)sizeof(want_ord));
        int got = zip_extract(pack_export_zip, size, "ordinary.png", got_ord, (int)sizeof(got_ord));
        assert(want > 0 && got == want && memcmp(got_ord, want_ord, (size_t)want) == 0);
        want = ds_asset_extract("astra_punch.png", want_astra, (int)sizeof(want_astra));
        got = zip_extract(pack_export_zip, size, "astra_punch.png", got_astra, (int)sizeof(got_astra));
        assert(want > 0 && got == want && memcmp(got_astra, want_astra, (size_t)want) == 0);
        /* distinct built-in textures must stay distinct rather than repeating a placeholder sprite. */
        assert(got != (int)zip_extract(pack_export_zip, size, "ordinary.png", got_ord, (int)sizeof(got_ord)) ||
               memcmp(got_ord, got_astra, (size_t)got) != 0);
    }
    {
        static unsigned char label[64];
        int got = zip_extract(pack_export_zip, size, PACK_EXPORT_NAME_FILE, label, (int)sizeof(label) - 1);
        assert(got > 0);
        label[got] = 0;
        assert(strcmp((const char *)label, "Пример\n") == 0);
    }
    puts("texture pack export: real .zip, names guide, textures and gift stickers OK");
}

/* the android chooser returns only after the player picks a document. import
 * must stay pending until then, consume that descriptor, and close it. */
static void test_pack_import_handoff(void) {
    pack_import_pending = 0;
    pack_import_wait = 0;
    stub_fs_fd = -1;
    stub_fs_closed = 0;
    pack_import_begin_wait();
    pack_import_tick();
    assert(pack_import_pending == 1 && stub_fs_closed == 0);
    stub_fs_fd = 71;
    stub_fs_kind = 1;
    stub_fs_read_len = 4;
    memcpy(stub_fs_read_data, "zip!", (size_t)stub_fs_read_len);
    pack_import_tick();
    assert(pack_import_pending == 0 && stub_fs_closed == 1);
}

/* quiet ambient beds: one for the normal theme, one for the new year theme,
 * never during a fight, and they step aside for the disco loop and the jingle. */
static void test_ambient_beds(void) {
    double saved_state = game_state, saved_volume = music_volume, saved_dt = dt;
    double saved_level = ambient_level, saved_ok = ambient_ok;
    const char *saved_current = ambient_current;
    double saved_winter = winter_theme, saved_mode = theme_mode, saved_chosen = theme_chosen;
    int saved_playing = ambient_playing;
    music_volume = 100; dt = 0.1;
    winter_theme = 0;
    theme_chosen = 1;
    theme_mode = 0;
    game_state = ST_LOBBY;
    ambient_ok = 0; ambient_level = 0; ambient_current = NULL; ambient_playing = 0;
    assert(strcmp(ambient_for_theme(), AMBIENT_ORDINARY) == 0);
    assert(ambient_allowed() == 1);
    update_ambient();
    assert(ambient_ok == 1 && ambient_playing == 1 && ambient_current == AMBIENT_ORDINARY);
    assert(ambient_level > 0 && ambient_level <= 1);
    for (int i = 0; i < 40; i++)
        update_ambient();
    assert(fabs(ambient_level - 1) < 1e-9);
    /* the bed is quiet on purpose: it is mixed well under the music. */
    assert(fabs(ambient_vol - ambient_volume_pct / 100.0) < 1e-6);
    assert(ambient_volume_pct <= 60);
    /* new year theme has its own bed (the theme only applies while the
     * seasonal flag is on, so the test opens it like the live game). */
    winter_theme = 1;
    theme_mode = 1;
    stub_christmas = 1;
    assert(winter_theme_on() == 1);
    assert(strcmp(ambient_for_theme(), AMBIENT_WINTER) == 0);
    update_ambient();
    assert(ambient_current == AMBIENT_WINTER);
    /* a fight is silent apart from the effects. */
    game_state = ST_SOLO;
    assert(ambient_allowed() == 0);
    for (int i = 0; i < 40; i++)
        update_ambient();
    assert(ambient_level == 0 && ambient_playing == 0);
    game_state = ST_LOBBY;
    winter_theme = saved_winter;
    theme_mode = saved_mode; theme_chosen = saved_chosen;
    stub_christmas = 0;
    music_volume = saved_volume; dt = saved_dt;
    ambient_level = saved_level; ambient_ok = saved_ok; ambient_current = saved_current;
    ambient_playing = saved_playing; game_state = saved_state;
    puts("ambient beds: normal and winter themes, quiet level, silent in a fight OK");
}

static void test_disco_music(void) {
    double saved_state = game_state, saved_event = event_mode, saved_finished = finished;
    double saved_volume = music_volume, saved_dt = dt, saved_ok = disco_ok, saved_level = disco_level;
    double saved_lobby = music_level, saved_ambient = ambient_level;
    double saved_w = screen_w, saved_h = screen_h, saved_chat = chat_open;
    double saved_jingle_ok = christmas_jingle_ok, saved_jingle_tried = christmas_jingle_tried;
    const char *saved_lobby_track = lobby_music_current;
    int saved_lp = lobby_playing, saved_ap = ambient_playing, saved_wp = winter_playing;
    double saved_ambient_ok = ambient_ok;
    const char *saved_ambient_track = ambient_current;
    screen_w = 540; screen_h = 960; chat_open = 0;
    game_state = ST_SOLO; event_mode = 1; finished = 0;
    music_volume = 50; dt = 0.1; disco_ok = -1; disco_level = 0;
    lobby_playing = 1; ambient_playing = 1; winter_playing = 1;
    ambient_ok = 1; ambient_current = AMBIENT_ORDINARY;
    lobby_music_current = LOBBY_MUSIC;
    music_level = 1; ambient_level = 1;
    christmas_jingle_ok = 1; christmas_jingle_tried = 1;
    disco_loop_calls = 0; disco_loop_flag = 0;
    update_disco_music();
    assert(disco_ok == 1 && disco_playing == 1 && disco_loop_calls == 1 && disco_loop_flag == 1);
    /* the disco loop cuts the lobby theme and the winter jingle at once; the
     * ambient bed fades out over its own 1.2 s ramp and only then stops. */
    assert(lobby_playing == 0 && winter_playing == 0);
    assert(disco_music_blocks() == 1);
    update_music();
    update_christmas_jingle();
    assert(lobby_playing == 0 && winter_playing == 0);
    for (int i = 0; i < 20; i++)
        update_ambient();
    assert(ambient_playing == 0 && ambient_level == 0);
    for (int i = 0; i < 100; i++) update_disco_music();
    assert(disco_loop_calls == 1); /* one mixer loop, not a restart every tick */
    assert(fabs(disco_vol - 0.5) < 1e-9 && fabs(disco_level - 1) < 1e-9);
    music_volume = 20;
    update_disco_music();
    assert(fabs(disco_vol - 0.2) < 1e-9);
    /* our own loop needs no third-party credit overlay in battle. */
    event_mode = 0;
    assert(disco_should_play() == 0 && disco_music_blocks() == 1);
    for (int i = 0; i < 6; i++) update_disco_music();
    assert(disco_playing == 0 && disco_level == 0 && disco_music_blocks() == 0);
    game_state = ST_LOBBY; event_mode = 1;
    assert(disco_should_play() == 0);
    update_disco_music();
    assert(disco_playing == 0);
    game_state = ST_ONLINE; event_mode = 1; finished = 1;
    assert(disco_should_play() == 0);
    finished = 0;
    assert(disco_should_play() == 1);
    game_state = saved_state; event_mode = saved_event; finished = saved_finished;
    music_volume = saved_volume; dt = saved_dt; disco_ok = saved_ok; disco_level = saved_level;
    music_level = saved_lobby; ambient_level = saved_ambient;
    screen_w = saved_w; screen_h = saved_h; chat_open = saved_chat;
    christmas_jingle_ok = saved_jingle_ok; christmas_jingle_tried = saved_jingle_tried;
    lobby_music_current = saved_lobby_track;
    lobby_playing = saved_lp; ambient_playing = saved_ap; winter_playing = saved_wp;
    ambient_ok = saved_ambient_ok; ambient_current = saved_ambient_track;
    disco_playing = 0;
    puts("disco music: our own bundled loop, volume, exclusive playback and fade OK");
}

/* battle openings freeze combat for 3, 2, 1 while showing the matchup title.
 * azum against astra gets the requested eclipse of two title and music. */
static void test_battle_intro(void) {
    double saved_state = game_state, saved_player_class = player_class, saved_enemy_class = enemy_class;
    double saved_finished = finished, saved_event = event_mode, saved_dt = dt, saved_intro = battle_intro_t;
    double saved_x = player->x, saved_y = player->y, saved_vx = player_vx, saved_vy = player_vy;
    double saved_speed = cheat_speed, saved_block = player_block;
    double saved_eclipse_ok = eclipse_music_ok, saved_eclipse_level = eclipse_music_level;
    int saved_eclipse_playing = eclipse_playing, saved_eclipse_loops = eclipse_loop_calls;
    double saved_eclipse_vol = eclipse_vol;

    game_state = ST_SOLO;
    player_class = CLASS_ORDINARY;
    enemy_class = CLASS_ORDINARY;
    finished = 0;
    event_mode = 0;
    dt = 1.0;
    assert(BATTLE_INTRO_SECONDS < 3.0);
    battle_intro_start();
    assert(battle_intro_active() == 1 && fabs(battle_intro_t - BATTLE_INTRO_SECONDS) < 1e-9);
    assert(strcmp(battle_intro_title(), "Cubic Survival") == 0);
    adm_reset_log();
    draw_battle_intro();
    assert(adm_has_text("Cubic Survival") == 1 && adm_has_text("3") == 1);
    /* countdown glyphs stay fully opaque from their first frame; only the
     * curtain fades, preventing a perceived pre-battle flash. */
    {
        int stable_title = 0, stable_number = 0;
        for (int ci = 0; ci < adm_color_n; ci++) {
            uint32_t c = adm_colors[ci];
            if ((c & 0x00FFFFFFu) == 0x00EAF5FFu && (c >> 24) == 0xFFu)
                stable_title = 1;
            if ((c & 0x00FFFFFFu) == 0x00FFFFFFu && (c >> 24) == 0xFFu)
                stable_number = 1;
        }
        assert(stable_title == 1 && stable_number == 1);
    }
    assert(battle_intro_tick() == 1 && battle_intro_active() == 1);
    assert(battle_intro_tick() == 1 && battle_intro_active() == 1);
    /* the last countdown tick immediately enters gameplay. returning 1 here
     * used to render one naked arena frame after cubic survival vanished. */
    assert(battle_intro_tick() == 0 && battle_intro_active() == 0);
    assert(battle_intro_tick() == 0);

    player_class = CLASS_AZUM;
    enemy_class = CLASS_ASTRA;
    battle_intro_start();
    assert(battle_intro_is_eclipse() == 1 && strcmp(battle_intro_title(), "Eclipse Of Two") == 0);
    /* keep the matchup title, but no artist caption crowds the countdown. */
    adm_reset_log();
    text_watch("Eclipse Of Two");
    draw_battle_intro();
    assert(adm_has_text("Eclipse Of Two") == 1 && stub_watch_hit == 1 &&
           fabs(stub_watch_y - screen_h * 0.36) < 0.001);
    text_watch("");
    player_vx = 90;
    player_vy = -30;
    player_block = 1;
    battle_intro_hold();
    assert(player_vx == 0 && player_vy == 0 && player_block == 0);

    eclipse_music_ok = -1;
    eclipse_music_level = 0;
    eclipse_playing = 0;
    eclipse_loop_calls = 0;
    eclipse_vol = 0;
    dt = 0.1;
    assert(strcmp(ECLIPSE_OF_TWO_MUSIC, "Eclipse Of Two.wav") == 0);
    assert(eclipse_should_play() == 1);
    update_eclipse_music();
    assert(eclipse_music_ok == 1 && eclipse_playing == 1 && eclipse_loop_calls == 1 && eclipse_vol > 0);
    for (int i = 0; i < 30; i++) {
        update_eclipse_music();
    }
    assert(eclipse_loop_calls == 1 && fabs(eclipse_music_level - 1) < 1e-9);
    assert(eclipse_music_blocks() == 1);
    game_state = ST_BOSS;
    assert(eclipse_should_play() == 1 && ambient_allowed() == 0);
    game_state = ST_SOLO;
    event_mode = 1;
    assert(eclipse_should_play() == 0);
    for (int i = 0; i < 5; i++) {
        update_eclipse_music();
    }
    assert(eclipse_music_level == 0 && eclipse_playing == 0);

    event_mode = 0;
    player_class = CLASS_ORDINARY;
    cheat_speed = 0;
    assert(fabs(CUBE_SPEED_MULT - 1.32) < 1e-9);
    assert(fabs(player_walk_speed() - joy_speed * CUBE_SPEED_MULT * WALK_SPEED_FACTOR * 1.05 * (1 - 0.25 * player_low_hp_amount())) < 1e-9);

    game_state = saved_state;
    player_class = saved_player_class;
    enemy_class = saved_enemy_class;
    finished = saved_finished;
    event_mode = saved_event;
    dt = saved_dt;
    battle_intro_t = saved_intro;
    player->x = saved_x;
    player->y = saved_y;
    player_vx = saved_vx;
    player_vy = saved_vy;
    cheat_speed = saved_speed;
    player_block = saved_block;
    eclipse_music_ok = saved_eclipse_ok;
    eclipse_music_level = saved_eclipse_level;
    eclipse_playing = saved_eclipse_playing;
    eclipse_loop_calls = saved_eclipse_loops;
    eclipse_vol = saved_eclipse_vol;
    puts("battle intro: 3-2-1, matchup titles, Eclipse theme, and 20 percent speed OK");
}

/* the ordinary dodge has its own short cooldown, distinct from class dashes. */
static void test_quick_dash(void) {
    double saved_state=game_state, saved_class=player_class, saved_finished=finished, saved_dt=dt;
    double saved_intro=battle_intro_t, saved_hp=player->hp, saved_angle=player->angle;
    game_state=ST_SOLO; player_class=CLASS_ORDINARY; finished=0; battle_intro_t=0;
    quick_dash_t=0; dodge_left_cd=0; dodge_right_cd=0; dodge_invuln=0; player->angle=0; player->hp=player->max_hp;
    double slider_center = (dodge_pad_x(-1) + dodge_pad_x(1)) / 2;
    touch_game(slider_center,dodge_pad_y(),0,877);
    touch_game(slider_center-38,dodge_pad_y(),2,877);
    touch_game(slider_center-38,dodge_pad_y(),1,877);
    assert(quick_dash_t>0 && quick_dash_dy<0 && dodge_invuln>0);
    game_state=saved_state; player_class=saved_class; finished=saved_finished; dt=saved_dt;
    battle_intro_t=saved_intro; player->hp=saved_hp; player->angle=saved_angle;
    quick_dash_t=0; dodge_left_cd=0; dodge_right_cd=0; dodge_invuln=0; revive_prot=0;
    puts("side dodge OK");
}

static void test_promo_message(void) {
    double saved_phase = ui_button_phase, saved_time = ui_button_t;
    game_state = ST_PROMO;
    language = 0;
    stub_login_status = 2;
    stub_promo2027_used = 0;
    promo_focus = 0;
    promo_msg_t = 0;
    /* the promo layout keeps its coordinates; navigation is an in-place
     * transition rather than a rightward button flight. */
    ui_button_phase = 2;
    ui_button_t = ui_button_out_time * 0.5;
    adm_reset_log();
    text_watch(tr_promo_title());
    draw_promo();
    assert(stub_watch_hit == 1 && fabs(stub_watch_x - (screen_w - text_ink_width(tr_promo_title())) / 2) < 0.001);
    assert(adm_rr_n > 0 && fabs(adm_rr_x - center_x(fit_w(560))) < 0.001);
    assert(stub_gradient_n >= 2 && fabs(stub_gradient_x - center_x(fit_w(560))) < 0.001);
    text_watch("");
    ui_button_phase = saved_phase;
    ui_button_t = saved_time;
    promo_input = "2027";
    double cups_before = cups;
    promo_submit();
    assert(cups == cups_before + 27 && stub_promo2027_used == 1);
    assert(promo_msg_t > 0);
    for (int i = 0; i < 4; i++) {
        ds_string_pool_tick();
        (void)ds_concat("frame noise ", ds_num_to_string((double)i));
    }
    assert(str_eq(promo_msg_text, "+27 cups!") == 1);
    /* second submit says "already redeemed" and also survives the pool. */
    promo_submit();
    for (int i = 0; i < 4; i++)
        ds_string_pool_tick();
    assert(str_eq(promo_msg_text, "Promo code already redeemed") == 1);
    promo_msg_t = 0;
    stub_login_status = 0;
    game_state = ST_LOBBY;
    puts("promo: 2027 message survives the string pool, no garbage or ? glyph");
}

static void test_azum_buff(void) {
    game_reset();
    language = 1;
    assert(azum_buff_active == 0);
    assert(strcmp(tr_class_azum(), "Азум") == 0);
    player_class = CLASS_AZUM;
    reset_battle();
    enemy_class = CLASS_AZUM;
    enemy->max_hp = enemy_astra_ability_max_hp_for(CLASS_AZUM, 0);
    enemy->hp = enemy->max_hp / 2;
    player->hp = player->max_hp / 2;
    stub_azum_buff = 1;
    update_azum_buff();
    assert(fabs(player->max_hp - azum_hp * PLAYER_AZUM_HP_FACTOR * 1.10 * round_hp_mult()) < 1e-9);
    assert(fabs(player->hp / player->max_hp - 0.5) < 1e-9);
    assert(fabs(enemy->max_hp - azum_hp * 1.10 * round_hp_mult()) < 1e-9);
    assert(fabs(enemy->hp / enemy->max_hp - 0.5) < 1e-9);
    assert(fabs(class_punch_damage_for(CLASS_AZUM, 0) - punch_damage * 1.10 * PLAYER_DAMAGE_BONUS) < 1e-9);
    assert(fabs(azum_dash_damage_for() - azum_dash_damage * 1.10 * PLAYER_DAMAGE_BONUS) < 1e-9);
    assert(fabs(enemy_azum_dash_damage_for() - enemy_dash_damage * 1.10) < 1e-9);
    assert(player_max_hp_for(CLASS_ORDINARY) == 20 * round_hp_mult());
    assert(fabs(class_punch_damage_for(CLASS_SANTA, 0) -
                santa_damage * PLAYER_DAMAGE_BONUS * PLAYER_SANTA_PUNCH_MULT) < 1e-9);
    assert(fabs(player_santa_poison_damage_for(0) - santa_poison_damage_for(0) * PLAYER_SANTA_POISON_MULT) < 1e-9);
    assert(fabs(player_santa_freeze_time_for(0) - santa_freeze_time_for(0) * PLAYER_SANTA_FREEZE_MULT) < 1e-9);
    assert(fabs(player_santa_super_damage() - santa_super_damage * PLAYER_SANTA_SUPER_DAMAGE_MULT) < 1e-9);
    assert(fabs(enemy_class_punch_damage_for(CLASS_SANTA, 0) - santa_damage) < 1e-9);
    assert(strcmp(tr_class_azum(), "@z&m") == 0);
    assert(strcmp(tr_class_azum_desc(), ">_<") == 0);
    language = 0;
    assert(strcmp(tr_class_azum_desc(), ">_<") == 0);
    /* second life is a deliberate second-super action.  defeat no longer
     * resurrects azum automatically, even while the live buff is enabled. */
    player->hp = player->max_hp * 0.25;
    enemy->hp = 0;
    assert(try_revive() == 0 && enemy_try_revive() == 0);
    assert(azum_revived == 0 && enemy_revived == 0);
    double azum_old_x = player->x, azum_old_y = player->y;
    assert(azum_activate_second_life() == 1);
    assert(player->hp == player->max_hp && azum_revived == 1 && revive_prot > 0);
    assert(fabs(player->max_hp - 5.0 * 1.10 * round_hp_mult()) < 1e-9);
    assert(dist(player->x, player->y, azum_old_x, azum_old_y) > 1);
    assert(azum_revive_fx_t > 0 && azum_revive_from_x == azum_old_x &&
           azum_revive_to_x == player->x && azum_revive_to_y == player->y);
    adm_reset_log();
    draw_azum_revive_fx();
    assert(adm_color_n >= 20); /* bright powder and dust at both teleport endpoints */
    assert(azum_activate_second_life() == 0); /* one manual life per round */
    player->hp = 0;
    assert(try_revive() == 0);
    stub_azum_buff = 0;
    update_azum_buff();
    assert(fabs(player->max_hp - azum_hp * PLAYER_AZUM_HP_FACTOR * round_hp_mult()) < 1e-9);
    assert(fabs(enemy->max_hp - azum_hp * round_hp_mult()) < 1e-9);
    assert(strcmp(tr_class_azum(), "Azum") == 0);
    assert(strcmp(tr_class_azum_desc(), ">_<") == 0);
    assert(class_punch_damage_for(CLASS_AZUM, 0) == punch_damage * PLAYER_DAMAGE_BONUS);
    assert(azum_dash_damage_for() == azum_dash_damage * PLAYER_DAMAGE_BONUS);

    /* flashsale: off keeps full prices, on cuts every price by 10%
     * (rounded to whole units), and buying charges the discounted price. */
    assert(flash_sale_active == 0);
    assert(class_cost_of(CLASS_AZUM) == azum_cost);
    /* izum keeps an internal three-digit marquee but deliberately shows the
     * requested mystery price on its card; buying still charges 999. */
    long saved_clock = stub_wall_clock;
    stub_wall_clock = 1000;
    double izum_display_a = class_display_cost_of(CLASS_IZUM);
    stub_wall_clock = 1001;
    double izum_display_b = class_display_cost_of(CLASS_IZUM);
    assert(izum_display_a >= 100 && izum_display_a <= 999 && izum_display_b >= 100 && izum_display_b <= 999);
    assert(izum_display_a != izum_display_b && class_cost_of(CLASS_IZUM) == 999);
    set_class_owned(CLASS_IZUM, 0);
    player_class = CLASS_ORDINARY;
    assert(strstr(class_pick_label(CLASS_IZUM), "???") != NULL &&
           strstr(class_pick_label(CLASS_IZUM), "999") == NULL);
    stub_wall_clock = saved_clock;
    assert(level_cost(1) == level_base_cost);
    stub_flash_sale = 1;
    update_flash_sale();
    assert(flash_sale_active == 1);
    assert(class_cost_of(CLASS_AZUM) == 77);   /* 85 - 10% -> 76.5 -> 77 */
    assert(class_cost_of(CLASS_SANTA) == 113); /* 125 candies - 10% -> 112.5 -> 113 */
    assert(class_cost_of(CLASS_ASTRA) == 158); /* 175 - 10% -> 157.5 -> 158 */
    assert(class_cost_of(CLASS_IZUM) == 999);  /* dynamic label never becomes a sale price */
    assert(level_cost(1) == 45);              /* 50 - 10% */
    assert(level_cost(3) == 81);              /* 90 - 10% */
    assert(class_cost_of(CLASS_ORDINARY) == 0);
    cups = 77;
    pick_class(CLASS_AZUM);
    assert(class_owned_of(CLASS_AZUM) == 1 && cups == 0);
    stub_flash_sale = 0;
    update_flash_sale();
    assert(flash_sale_active == 0 && class_cost_of(CLASS_EBUC) == ebuc_cost);
    assert(level_cost(1) == level_base_cost);
    puts("flash sale: -10% on all prices and purchase OK");
}

/* a high-damage ability must not erase santa or either azum life in two hits. */
static void test_heavy_hit_cap(void) {
    game_reset();
    /* a solo round copies the picked enemy's health pool to the player. */
    player_class = CLASS_CODECRACKER;
    init_game();
    assert(fabs(player->max_hp - enemy->max_hp) < 1e-9 && fabs(player->hp - enemy->hp) < 1e-9);
    reset_battle();
    game_state = ST_SOLO;
    finished = 0;
    assert(fabs(max_hit_damage - 5.0) < 1e-9);
    player->max_hp = player->hp = 20;
    player_block = 0;
    player_hurt_a = 0;
    assert(take_damage(1) == 0 && player_hurt_a == 1);
    adm_reset_log();
    draw_hurt_flash();
    assert(adm_color_n > 0 && (adm_colors[adm_color_n - 1] & 0xFFFFFFu) == HURT_FLASH_RGB);
    tick_hurt_fades();
    assert(player_hurt_a < 1 && player_hurt_a > 0);

    /* santa proves that the protection is global, rather than azum-only.
     * start through the real battle setup too: ded moroz must get the full
     * 20-hp pool before the three five-damage hits are processed. */
    player_class = CLASS_SANTA;
    player_level = 0;
    reset_battle();
    assert(fabs(player->max_hp - 20.0) < 1e-9 && fabs(player->hp - 20.0) < 1e-9);
    player_block = 0;
    revive_prot = 0;
    for (int i = 0; i < 3; i++)
        take_damage(100);
    assert(fabs(player->hp - 5.0) < 1e-9 && finished == 0);

    enemy_class = CLASS_SANTA;
    enemy->max_hp = enemy->hp = 20;
    enemy_revive_prot = 0;
    for (int i = 0; i < 3; i++)
        enemy_apply_damage(100);
    assert(fabs(enemy->hp - 5.0) < 1e-9 && finished == 0);

    /* player azum has exactly half of enemy azum's pool. the manual second
     * life restores that same 5-hp maximum rather than the enemy's 10 hp. */
    player_class = CLASS_AZUM;
    player_level = 1;
    player->max_hp = player->hp = player_max_hp_for(CLASS_AZUM);
    azum_revived = 0;
    take_damage(4);
    assert(fabs(player->hp - 1.0) < 1e-9 && azum_revived == 0);
    assert(azum_activate_second_life() == 1);
    assert(fabs(player->max_hp - 5.0 * round_hp_mult()) < 1e-9);
    assert(player->hp == player->max_hp && azum_revived == 1);
    revive_prot = 0;
    take_damage(4);
    assert(fabs(player->hp - (player->max_hp - 4 * (1 - azum_second_life_damage_reduction))) < 1e-9 &&
           finished == 0);

    enemy_class = CLASS_AZUM;
    enemy->max_hp = enemy->hp = enemy_astra_ability_max_hp_for(CLASS_AZUM, 0);
    enemy_revived = 0;
    enemy_apply_damage(100);
    assert(fabs(enemy->hp - (azum_hp - max_hit_damage)) < 1e-9 && enemy_revived == 0);
    enemy->hp = enemy->max_hp;
    enemy_revived = 1;
    enemy_revive_prot = 0;
    enemy_apply_damage(100);
    assert(fabs(enemy->hp - (azum_hp - max_hit_damage)) < 1e-9 && finished == 0);
    game_state = ST_LOBBY;
    puts("damage cap: player Azum keeps half HP on both lives; enemy Azum stays full");
}

/* a punch must resolve once even in the new year arena.  the old code used
 * the fighter-spacing helper as an ice-block test; because the punch starts at
 * the player, that helper always returned true and the same swing landed once
 * every frame.  the packs entry point must also ignore the release event. */
static void test_punch_and_packs_regressions(void) {
    double hit;
    int icy_card = 0, icy_selection = 0;

    /* the ccp's temporary x5 experiment must not leak from a previous
     * battle into an ordinary match: normal punch damage remains exactly
     * three snowballs, rather than appearing to erase half a 12-hp bar. */
    cheat_damage = 1;
    reset_battle();
    assert(cheat_damage == 0);
    game_state = ST_SOLO;
    finished = 0;
    event_mode = 0;
    player_class = CLASS_ORDINARY;
    player_level = 0;
    enemy_class = CLASS_ORDINARY;
    enemy_level = 0;
    player->x = 100;
    player->y = 80;
    player->angle = 0;
    player->max_hp = player->hp = 20;
    astra_state = 0;
    astra_ability_lunge_fx = astra_ability_lunge_tx = player->x;
    astra_ability_lunge_fy = astra_ability_lunge_ty = player->y;
    astra_ability_lunge_t = astra_ability_lunge_time;
    enemy->x = 180;
    enemy->y = 80;
    enemy->angle = pi;
    enemy->max_hp = enemy->hp = 20;
    enemy->stun = 9;
    enemy->state = 0;
    enemy_revive_prot = 0;
    player_block = 0;
    player_stun = 0;
    player_freeze = 0;
    revive_prot = 0;
    joy.dx = 0;
    joy.dy = 0;
    joy_id = -1;
    player_vel_reset();
    punch_cd = 1;
    ice_reset();
    punch->x = player->x;
    punch->y = player->y;
    punch->dx = 1;
    punch->dy = 0;
    punch->active = 1;
    punch->hit = 0;
    punch_left = punch_time;
    dt = 0.01;
    hit = astra_ability_self_damage();
    assert(fabs(hit - XMAS_DAMAGE * 3) < 1e-9);
    assert(enemy_in_punch() == 1);
    update_game();
    assert(punch->hit == 1 && fabs(enemy->hp - (20 - hit)) < 1e-9);
    for (int i = 0; i < 6; i++) {
        update_game();
        assert(fabs(enemy->hp - (20 - hit)) < 1e-9);
    }

    /* a genuine ice cube in front of the foe consumes the swing without
     * hitting through it, and still can never cause repeated damage. */
    punch_knockback_reset();
    player->x = 80;
    player->y = 80;
    enemy->hp = 20;
    enemy->x = 180;
    enemy->y = 80;
    enemy->stun = 9;
    punch->x = player->x;
    punch->y = player->y;
    ice_reset();
    ice_blocks[0].on = 1;
    ice_blocks[0].x = 130;
    ice_blocks[0].y = 80;
    /* both fighters start outside the cube; overlaps are now recovered. */
    ice_blocks[0].r = 4;
    ice_blocks[0].a = 1;
    punch->active = 1;
    punch->hit = 0;
    punch_left = punch_time;
    update_game();
    assert(punch->hit == 1 && enemy->hp == 20);
    /* update_game can age an ice block after it has blocked the punch. set up
     * the same obstacle again for direct movement and projectile checks. */
    ice_reset(); /* discard walls that solo may have spawned */
    ice_blocks[0].on = 1;
    ice_blocks[0].x = 145;
    ice_blocks[0].y = 80;
    ice_blocks[0].r = ICE_HALF;

    /* swept bodies and projectiles stop at the near face even when a frame
     * asks them to travel completely across a block. snow uses the same swept
     * body helper, so it cannot appear on the far side before exploding. */
    {
        double fx = 80, fy = 80;
        double sx = 80, sy = 80;
        double bx = 80, by = 80;
        double bvx = 240, bvy = 0;
        assert(ice_segment_hits(80, 80, 260, 80, 25) == 1);
        assert(ice_move_body(&fx, &fy, 25, 260, 80) == 1);
        assert(fx < ice_blocks[0].x - ice_blocks[0].r - 25 + 0.1);
        assert(ice_move_body(&sx, &sy, snow_radius_for(0), 260, 80) == 1);
        assert(sx < ice_blocks[0].x - ice_blocks[0].r - snow_radius_for(0) + 0.1);
        /* a diagonal walk into a cube keeps its tangential component, so a
         * fighter can slide along the face instead of becoming trapped. */
        fx = 80;
        fy = 30;
        assert(ice_move_body(&fx, &fy, 25, 260, 110) == 1);
        assert(fx < ice_blocks[0].x - ice_blocks[0].r - 25 + 0.1 && fy > 100);
        /* ice is solid for the enemy as well: it stops at the near face of
         * the cube instead of walking through it, and it slides along the
         * face when it comes at an angle. */
        fx = 80;
        fy = 80;
        ice_move_enemy_body(&fx, &fy, 25, 260, 80);
        assert(fx < ice_blocks[0].x - ice_blocks[0].r - 25 + 0.1 && fabs(fy - 80) < 1e-9);
        fx = 80;
        fy = 30;
        ice_move_enemy_body(&fx, &fy, 25, 260, 110);
        assert(fx < ice_blocks[0].x - ice_blocks[0].r - 25 + 0.1 && fy > 100);
        /* the bot also steers around the cube instead of pushing into it:
         * a route that runs into the block bends along its face, while a
         * route that already misses it is left alone. */
        {
            double vx = 200, vy = 0;
            ice_avoid_vector(80, 80, 260, 80, &vx, &vy);
            assert(fabs(vy) > 1.0);
            vx = -200;
            vy = 0;
            ice_avoid_vector(80, 80, 260, 80, &vx, &vy);
            assert(fabs(vy) < 1e-9 && fabs(vx + 200) < 1e-9);
        }
        assert(ice_segment_hits(80, 80, 260, 80, BALL_RADIUS) == 1);
        bx = 260;
        assert(ice_bounce_ball(80, 80, &bx, &by, BALL_RADIUS, &bvx, &bvy) == 1);
        assert(bx < ice_blocks[0].x - ice_blocks[0].r - BALL_RADIUS + 0.1 && bvx < 0);
    }
    ice_reset();

    /* packs is a lobby control too: the press claims it and the release
     * opens the window.  its release used to pass the lobby shortcut a
     * second time, replaying the ui click. */
    game_state = ST_LOBBY;
    packs_open = 0;
    packs_fs_open = 0;
    acct_open = docs_open = warn_open = studio_open = 0;
    t_dir = 0;
    button_click_ok = 1;
    stub_snd_play_count = 0;
    logic_touch(32, 32, 0, 901);
    assert(packs_open == 0 && stub_snd_play_count == 0);
    logic_touch(32, 32, 1, 901);
    assert(packs_open == 1 && stub_snd_play_count == 1);
    logic_touch(32, 32, 1, 901);
    assert(packs_open == 1 && stub_snd_play_count == 1);
    for (int i = 0; i < 30; i++) {
        packs_tick();
    }

    /* the packs window does not vanish on the spot: it holds the dark press
     * briefly, then travels down and fades into the lobby.  the screen stays
     * open (and ignores every touch) until that animation is really over. */
    packs_close_screen();
    assert(packs_open == 1 && packs_closing == 1);
    assert(packs_alpha() == 1 && packs_slide() == 0);
    stub_snd_play_count = 0;
    logic_touch(32, 32, 0, 902);
    assert(stub_snd_play_count == 0 && packs_open == 1);
    for (int i = 0; i < 4; i++) {
        packs_tick();
    }
    /* still holding: the sheet has not moved and the screen is still there. */
    assert(packs_open == 1 && packs_closing == 1);
    assert(packs_alpha() == 1 && packs_slide() == 0);
    for (int i = 0; i < 6; i++) {
        packs_tick();
    }
    /* the sheet is on its way down now, and the screen is still rendered. */
    assert(packs_open == 1 && packs_closing == 1);
    assert(packs_alpha() < 1 && packs_alpha() > 0);
    assert(packs_slide() > 0);
    for (int i = 0; i < 30; i++) {
        packs_tick();
    }
    /* only now does the lobby take the screen back. */
    assert(packs_open == 0 && packs_closing == 0);
    assert(packs_alpha() == 1 && packs_slide() == 0);

    /* the modal owns a full themed background.  classic ordinary screens are
     * now gradients too, while new year uses blue card and selection colours. */
    packs_open_screen();
    new_theme = 0;
    theme_chosen = 1;
    theme_mode = 0;
    stub_christmas = 0;
    stub_login_status = 0;
    apply_theme();
    ground_fills = 0;
    draw_packs();
    assert(ground_fills >= 1 + bg_gradient_h / 2);

    new_theme = 1;
    theme_chosen = 0;
    stub_christmas = 1;
    apply_theme();
    assert(winter_theme_on() == 1 && (uint32_t)card_bg == RGB(30,65,92) &&
           (uint32_t)ui_purple == RGB(82,110,186));
    adm_reset_log();
    ground_fills = 0;
    draw_packs();
    assert(ground_fills >= 1 + bg_gradient_h / 2);
    for (int i = 0; i < adm_rr_color_n; i++) {
        if ((adm_rr_colors[i] & 0xFFFFFFu) == RGB(30,65,92)) {
            icy_card = 1;
        }
    }
    for (int i = 0; i < stub_gradient_n && i < STUB_GRADIENT_MAX; i++) {
        if ((stub_gradient_colors[i] & 0xFFFFFFu) == RGB(82,110,186)) {
            icy_selection = 1;
        }
    }
    assert(icy_card == 1 && icy_selection == 1);

    /* the pack rows and the custom controls share the press darkening of the
     * other buttons: a pressed control only gets darker, never smaller. */
    packs_open = 1;
    packs_closing = 0;
    packs_close_t = 0;
    press_pulses_clear();
    {
        int resting = 0;
        int pressed = 0;
        stub_gradient_n = 0;
        draw_packs();
        for (int i = 0; i < stub_gradient_n && i < STUB_GRADIENT_MAX; i++) {
            if ((stub_gradient_colors[i] & 0xFFFFFFu) == (uint32_t)ui_purple) {
                resting++;
            }
        }
        /* press the close button and let the shared pulse run. */
        press_points_add(packs_action_x(2) + packs_action_w() / 2, packs_actions_y(1) + btn_h / 2, 771);
        draw_packs();
        for (int i = 0; i < 4; i++) {
            update_button_press();
        }
        stub_gradient_n = 0;
        draw_packs();
        for (int i = 0; i < stub_gradient_n && i < STUB_GRADIENT_MAX; i++) {
            if ((stub_gradient_colors[i] & 0xFFFFFFu) == (uint32_t)ui_purple) {
                pressed++;
            }
        }
        assert(resting > 0);
        /* the pressed control is darker, so one plain purple face is gone. */
        assert(pressed == resting - 1);
        press_points_clear();
        press_pulses_clear();
    }
    /* a custom pack row darkens on the press in exactly the same way. */
    {
        int resting = 0;
        int pressed = 0;
        stub_gradient_n = 0;
        draw_packs();
        for (int i = 0; i < stub_gradient_n && i < STUB_GRADIENT_MAX; i++) {
            if ((stub_gradient_colors[i] & 0xFFFFFFu) == (uint32_t)ui_purple) {
                resting++;
            }
        }
        press_points_add(packs_card_x() + 20 + (packs_card_w() - 40) / 2, packs_row_y(0) + (packs_row_h() - 8) / 2, 772);
        draw_packs();
        for (int i = 0; i < 4; i++) {
            update_button_press();
        }
        stub_gradient_n = 0;
        draw_packs();
        for (int i = 0; i < stub_gradient_n && i < STUB_GRADIENT_MAX; i++) {
            if ((stub_gradient_colors[i] & 0xFFFFFFu) == (uint32_t)ui_purple) {
                pressed++;
            }
        }
        assert(resting > 0);
        /* the pressed row is darker, so one plain purple face is gone. */
        assert(pressed == resting - 1);
        press_points_clear();
        press_pulses_clear();
    }

    /* the system back key closes the packs window with the same animation:
     * the screen keeps its input lock until the animation is really over. */
    packs_open = 1;
    packs_opening = 0;
    packs_closing = 0;
    packs_close_t = 0;
    packs_fs_open = 0;
    admin_panel_open = 0;
    t_dir = 0;
    assert(logic_back() == 1);
    assert(packs_open == 1 && packs_closing == 1);
    assert(packs_alpha() == 1 && packs_slide() == 0);
    stub_snd_play_count = 0;
    logic_touch(32, 32, 0, 903);
    assert(stub_snd_play_count == 0 && packs_open == 1);
    for (int i = 0; i < 40; i++) {
        packs_tick();
    }
    assert(packs_open == 0 && packs_closing == 0);
    assert(packs_alpha() == 1 && packs_slide() == 0);

    /* the import browser is a plain child screen: back steps out of it at
     * once, without taking the whole packs window down. */
    packs_open = 1;
    packs_closing = 0;
    packs_close_t = 0;
    packs_fs_open = 1;
    t_dir = 0;
    assert(logic_back() == 1);
    assert(packs_fs_open == 0 && packs_open == 1 && packs_closing == 0);

    packs_open = 0;
    packs_closing = 0;
    packs_close_t = 0;
    packs_fs_open = 0;
    packs_msg_t = 0;
    puts("punch once + packs one-click and themed gradients OK");
}

/* the bot must walk around an ice cube instead of crossing it. the test
 * drops one cube right between the foe and the player and watches the route:
 * the enemy has to leave the straight line, stay outside the cube and still
 * reach the player. */
static void test_enemy_routes_around_ice(void) {
    double saved_dt = dt;
    double saved_state = game_state;
    int saved_finished = finished;
    double saved_theme_chosen = theme_chosen, saved_christmas = stub_christmas;
    double px = 90, py = 140;
    double ex = 400, ey = 140;
    double bx = 245, by = 140;
    double start_dist, best_dist, max_off, min_gap;
    int frames = 260;
    int i;

    game_state = ST_SOLO;
    theme_chosen = 0; stub_christmas = 1;
    finished = 0;
    event_mode = 0;
    player_class = CLASS_ORDINARY;
    player_level = 0;
    enemy_class = CLASS_ORDINARY;
    enemy_level = 0;
    reset_battle();
    game_state = ST_SOLO;
    finished = 0;
    player->x = px;
    player->y = py;
    player->angle = 0;
    player->max_hp = player->hp = 20;
    player_freeze = 0;
    player_block = 0;
    joy.dx = 0;
    joy.dy = 0;
    joy_id = -1;
    player_vel_reset();
    enemy->x = ex;
    enemy->y = ey;
    enemy->angle = pi;
    enemy->max_hp = enemy->hp = 20;
    enemy->stun = 0;
    enemy->state = 0;
    enemy->think = 0;
    enemy->cooldown = 0;
    enemy->speed_var = 1;
    enemy_revive_prot = 0;
    ice_reset();
    obstacle_mode = 1; ice_spawn_cd = 999;
    ice_blocks[0].on = 1;
    ice_blocks[0].x = bx;
    ice_blocks[0].y = by;
    ice_blocks[0].r = ICE_HALF;
    ice_blocks[0].a = 1;
    ice_blocks[0].life = 999;
    ice_blocks[0].t = 0;

    dt = 1.0 / 60.0;
    start_dist = sqrt((ex - px) * (ex - px) + (ey - py) * (ey - py));
    best_dist = start_dist;
    max_off = 0;
    min_gap = 999;
    for (i = 0; i < frames; i++) {
        double off, gap, d;
        update_game();
        off = fabs(enemy->y - by);
        if (off > max_off) {
            max_off = off;
        }
        gap = sqrt((enemy->x - bx) * (enemy->x - bx) + (enemy->y - by) * (enemy->y - by)) -
              (ice_blocks[0].r + enemy_half());
        if (gap < min_gap) {
            min_gap = gap;
        }
        d = sqrt((enemy->x - px) * (enemy->x - px) + (enemy->y - py) * (enemy->y - py));
        if (d < best_dist) {
            best_dist = d;
        }
        if (finished != 0) {
            break;
        }
    }
    /* it left the straight line to reach the cube, and it never entered it. */
    assert(max_off > 25.0);
    assert(min_gap > -1.0);
    /* going around did not stop it from closing in on the player. */
    assert(best_dist < start_dist * 0.55);

    /* the player is stopped by the same cube: he never reaches its far
     * side, no matter how long he walks into it. */
    ice_reset();
    obstacle_mode = 1; ice_spawn_cd = 999;
    ice_blocks[0].on = 1;
    ice_blocks[0].x = bx;
    ice_blocks[0].y = by;
    ice_blocks[0].r = ICE_HALF;
    ice_blocks[0].a = 1;
    ice_blocks[0].life = 999;
    ice_blocks[0].t = 0;
    player->x = 90;
    player->y = by;
    player->angle = 0;
    enemy->x = screen_w - 60;
    enemy->y = screen_h - 60;
    joy.dx = 1;
    joy.dy = 0;
    joy_id = 5;
    player_vel_reset();
    for (i = 0; i < 180; i++) {
        update_game();
        assert(player->x < ice_blocks[0].x - ice_blocks[0].r - player_half() + 0.5);
    }
    joy.dx = 0;
    joy.dy = 0;
    joy_id = -1;
    ice_reset();
    dt = saved_dt;
    theme_chosen = saved_theme_chosen; stub_christmas = saved_christmas;
    game_state = saved_state;
    finished = saved_finished;
    puts("enemy walks around ice cubes and still reaches the player");
}

/* codecracker ult: nothing circles the cube - no disc, no ring, no arcs, no
 * rim of dots; the sparks are smooth. */
static void test_codecracker_fx(void) {
    fx_ring_count = 0;
    fx_big_circle_count = 0;
    fx_orbit_lines = 0;
    fx_center_x = 200;
    fx_center_y = 200;
    draw_codecracker_fx_at(200, 200, 0.3, 0.7);
    assert(fx_ring_count == 0);
    assert(fx_big_circle_count == 0);
        /* no stroke runs around the cube: the ring of arcs starts exactly like that.
         * the sparks fly backwards and never form such an outline. */
    assert(fx_orbit_lines == 0);

    /* a smooth star needs many more strokes than its diameter in pixels:
     * the old pixel step produced at most ~2*r strokes. */
    double r = stat_star_r();
    star_line_count = 0;
    draw_star(0, 0, r, 0xFFF7C948);
    assert(star_line_count > (int)(3 * r));
    puts("codecracker fx: no halo circle in the ult; stars drawn smooth, not pixelated");
}

/* battle fps is counted from the real frame length, not from the clamped dt. */
static void test_fps_meter(void) {
    int i;
    fps_acc = 0;
    fps_frames = 0;
    fps_shown = 0;
    stub_frame_seconds = 1.0 / 30.0;
    i = 0;
    while (i < 16) {
        draw_fps_meter();
        i = i + 1;
    }
    assert(fps_shown == 30);

        /* bottom right, same small font: the caption sits in the corner. */
    int saved_w = screen_w;
    int saved_h = screen_h;
    screen_w = 1280;
    screen_h = 720;
    fps_acc = 0;
    fps_frames = 0;
    fps_shown = 0;
    stub_frame_seconds = 1.0 / 60.0;
    i = 0;
    while (i < 31) {
        draw_fps_meter();
        i = i + 1;
    }
    assert(fps_shown == 60);
    assert(stub_text_x > screen_w * 0.9f && stub_text_y > screen_h * 0.9f);
    assert(stub_text_scale == (float)FPS_SCALE);
    screen_w = saved_w;
    screen_h = saved_h;

        /* 8 fps: dt is clamped to 0.1 s, which would read as 10. */
    fps_acc = 0;
    fps_frames = 0;
    fps_shown = 0;
    stub_frame_seconds = 1.0 / 8.0;
    i = 0;
    while (i < 5) {
        draw_fps_meter();
        i = i + 1;
    }
    assert(fps_shown == 8);
        /* a minimised app is not "0 fps": the window simply starts over. */
    fps_acc = 0;
    fps_frames = 0;
    fps_shown = 0;
    stub_frame_seconds = 30.0;
    draw_fps_meter();
    assert(fps_shown == 0);
    stub_frame_seconds = 0;
    puts("fps meter: real frame times, 8 fps stays 8, a pause is not a slow frame");
}

static int stub_roomlist_status;
static int stub_roomlist_count;
static char stub_room_names[32][25];
static int stub_prep_status;
static char stub_prep_name[25];
static char stub_prep_pass[64];
static int stub_prep_create;
static int stub_prep_calls;
static double stub_prep_theme;
static double stub_prep_seed;
void net_roomlist_fetch(const char *url) { (void)url; stub_roomlist_status = 2; }
double net_roomlist_status(void) { return stub_roomlist_status; }
double net_roomlist_count(void) { return stub_roomlist_count; }
const char *net_roomlist_name(double idx) {
    int i = (int)idx;
    return (i >= 0 && i < stub_roomlist_count) ? stub_room_names[i] : "";
}
static double stub_room_meta_ret;
static double stub_room_meta_theme;
static double stub_room_meta_seed;
double net_room_load_meta(const char *base, const char *name) {
    (void)base;
    (void)name;
    if (stub_room_meta_ret == 1) {
        room_theme = stub_room_meta_theme;
        room_seed = stub_room_meta_seed;
        room_meta_loaded = 1;
    } else {
        room_meta_loaded = 0;
    }
    return stub_room_meta_ret;
}
double net_room_theme(void) { return stub_room_meta_theme; }
double net_room_seed(void) { return stub_room_meta_seed; }
void net_room_prepare(const char *url, const char *name, const char *pass, double create, double theme, double seed) {
    (void)url;
    stub_prep_theme = theme;
    stub_prep_seed = seed;
    snprintf(stub_prep_name, sizeof(stub_prep_name), "%s", name ? name : "");
    snprintf(stub_prep_pass, sizeof(stub_prep_pass), "%s", pass ? pass : "");
    stub_prep_create = create ? 1 : 0;
    stub_prep_calls++;
    stub_prep_status = 1;
}
double net_room_prep_status(void) { return stub_prep_status; }
static char stub_current_room[25];
const char *net_current_room(void) { return stub_current_room; }
void net_room_prep_reset(void) { stub_prep_status = 0; }

/* the mov eax, 0x229 achievement and the password rooms screen. */

static void test_dice_alone_and_bubbles(void) {
    /* dice event: prizes, admin-only cubes, throw + collect. */
    assert(dice_prize_of(DICE_CUBE_ORDINARY) == 2);
    assert(dice_prize_of(DICE_CUBE_LEGENDARY) == 95);
    snprintf(stub_login_nick, sizeof(stub_login_nick), "%s", "tester");
    snprintf(stub_login_pass, sizeof(stub_login_pass), "%s", "x");
    stub_login_status = 2;
    astra_ability_refresh();
    assert(dev_access() == 0);
    srand(12345);
    double legendary = 0;
    double saw_santa = 0;
    double saw_cc = 0;
    double i = 0;
    while (i < 30000) {
        double f = dice_roll_cube();
        /* every class rolls for everyone, admins included or not. */
        if (f == DICE_CUBE_SANTA) saw_santa = 1;
        if (f == DICE_CUBE_CODECRACKER) saw_cc = 1;
        if (f == DICE_CUBE_LEGENDARY) legendary = legendary + 1;
        i = i + 1;
    }
    assert(legendary > 0 && legendary < 80); /* 0.08% of 30000 = ~24 */
    assert(saw_santa == 1 && saw_cc == 1);

    screen_w = 800;
    screen_h = 600;
    event_mode = 4;
    dice_event_reset();
    dt = 0.7;
    update_dice_event(); /* first cube is thrown */
    assert(arr_get(dice_cubes, 0) == 1);
    double cube = arr_get(dice_cubes, 1);
    arr_set(dice_cubes, 2, dice_flight); /* landed */
    player->x = 300;
    player->y = 300;
    player->size = 50;
    arr_set(dice_cubes, 5, 300);
    arr_set(dice_cubes, 6, 300);
    double candies_before = candies;
    update_dice_event();
    assert(candies == candies_before && arr_get(dice_cubes, 0) == 1);
    stub_link = 1;
    stub_christmas = 1;
    update_dice_event();
    assert(candies == candies_before + dice_prize_of(cube));
    assert(arr_get(dice_cubes, 0) == 0);
    stub_christmas = 0;
    event_mode = 0;
    dt = 1.0; /* the cube round survives a short blink, then stops */
    update_dice_event();
    assert(dice_active == 0);

    /* alone in a room: 40 s of waiting, then out to the room list. */
    stub_net_slot = 0;
    double s = 0;
    while (s < 4) { stub_online[(int)s] = 0; s = s + 1; }
    s = 0;
    while (s < max_players * remote_fields) { arr_set(remotes, s, 0); s = s + 1; }
    online_ready = 1;
    finished = 0;
    game_state = ST_ONLINE;
    match_seen_foe = 0;
    foes_gone_t = 0;
    alone_t = 0;
    dt = 1;
    t_dir = 0;
    i = 0;
    while (i < 39) { check_online_finish(); i = i + 1; }
    assert(alone_t == 39 && t_dir == 0); /* still waiting, not kicked */
    check_online_finish();
    assert(t_target == ST_ROOMS && t_dir != 0); /* 40 s: out */
    t_dir = 0;
    alone_t = 5;
    arr_set(remotes, remote_fields + 5, 1); /* someone joins alive */
    check_online_finish();
    assert(alone_t == 0);
    arr_set(remotes, remote_fields + 5, 0);
    online_ready = 0;
    game_state = ST_LOBBY;

    /* admin passwd command: resets a normal account, never an admin. */
    snprintf(stub_login_nick, sizeof(stub_login_nick), "%s", ADMIN_NICK);
    snprintf(stub_login_pass, sizeof(stub_login_pass), "%s", "test");
    stub_login_status = 2;
    stub_admin_reset_calls = 0;
    assert(admin_handle("passwd bob secret1") == 1);
    assert(stub_admin_reset_calls == 1);
    assert(strcmp(stub_admin_reset_nick, "bob") == 0);
    assert(strcmp(stub_admin_reset_new, "secret1") == 0);
    assert(admin_handle("passwd Dimasi4ek229 secret1") == 1);
    assert(stub_admin_reset_calls == 1); /* protected admin account */
    snprintf(stub_login_nick, sizeof(stub_login_nick), "%s", "tester");
    snprintf(stub_login_pass, sizeof(stub_login_pass), "%s", "x");

    /* chat bubbles: a second message must replace the bubble even though
     * net_chat_key() reuses one static buffer (the old aliasing bug). */
    snprintf(stub_nicks[1], sizeof(stub_nicks[1]), "%s", "bob");
    stub_chat_count = 1;
    snprintf(stub_chat_keys[0], sizeof(stub_chat_keys[0]), "%s", "k1");
    snprintf(stub_chat_uids[0], sizeof(stub_chat_uids[0]), "%s", "bob");
    snprintf(stub_chat_texts[0], sizeof(stub_chat_texts[0]), "%s", "first");
    chat_bubbles_reset();
    dt = 0.05;
    chat_bubbles_watch();
    assert(strcmp(bubble_msg(1), "first") == 0);
    stub_chat_count = 2;
    snprintf(stub_chat_keys[1], sizeof(stub_chat_keys[1]), "%s", "k2");
    snprintf(stub_chat_uids[1], sizeof(stub_chat_uids[1]), "%s", "bob");
    snprintf(stub_chat_texts[1], sizeof(stub_chat_texts[1]), "%s", "second");
    chat_bubbles_watch();
    assert(strcmp(bubble_msg(1), "second") == 0);
    stub_chat_count = 0;
    puts("dice event + alone wait + chat bubbles: OK");
}

/* events: 2 - plates, 3 - santa, 4 - cube. "event 3" used to start the same
 * plates, and the database rule allowed only 0..3, so the cube write was
 * rejected and the poller kept returning the previous event. */
static void test_battle_events(void) {
    double saved_w = screen_w, saved_h = screen_h;
    screen_w = 1280;
    screen_h = 720;
    game_reset();
    stub_net_slot = 0;
    player_class = CLASS_ORDINARY;
    reset_battle();

    /* only player azum gets the halved pool. enemy azum retains the class's
     * full base, and second life restores the same reduced player maximum. */
    assert(fabs(azum_hp - 10.0) < 1e-9);
    assert(fabs(player_max_hp_for(CLASS_AZUM) - 5.0 * round_hp_mult()) < 1e-9);
    assert(fabs(enemy_astra_ability_max_hp_for(CLASS_AZUM, 0) - 10.0 * round_hp_mult()) < 1e-9);

        /* admin commands pick three different events. */
    snprintf(stub_login_nick, sizeof(stub_login_nick), "%s", ADMIN_NICK);
    snprintf(stub_login_pass, sizeof(stub_login_pass), "%s", "test");
    stub_login_status = 2;
    stub_event_mode = 0;
    assert(admin_handle("event 2") == 1 && stub_event_mode == 2);
    assert(admin_handle("event 3") == 1 && stub_event_mode == 3);
    assert(admin_handle("event 4") == 1 && stub_event_mode == 4);
    assert(admin_handle("event 5") == 0 && stub_event_mode == 4);
    assert(admin_handle("event 6") == 1 && stub_event_mode == 6);
    snprintf(stub_login_nick, sizeof(stub_login_nick), "%s", "tester");
    snprintf(stub_login_pass, sizeof(stub_login_pass), "%s", "x");
    stub_login_status = 2;
    stub_event_mode = 0;

        /* event 3: santa shows up at once, no plates charge. */
    event_mode = 3;
    achievement_mask = 0;
    codecracker_skin = SKIN_NORMAL;
    plates_event_reset();
    plates_prev_mode = 0;
    plates_phase = 0;
    dt = 0.05;
    tick_plates_event();
    assert(plates_phase == 3);
    assert(has_achievement(ACH_TRUE_PUPPET) == 1);
    assert(skin_unlocked_for(CLASS_CODECRACKER, SKIN_PUPPET) == 1);
    assert(plates_thrown == 0);
    for (int i = 0; i < 40; i++) tick_plates_event();
    assert(plates_thrown > 0);
    draw_event_plates(); /* no plates drawn in mode 3 */
    draw_event_candies();
    draw_event_santa();
    draw_plates_hud();
        /* a round ends once: while the event stays on it does not repeat. */
    plates_santa_gone = 1;
    for (int i = 0; i < plates_candy_max; i++) arr_set(plates_candies, i * plates_candy_fields, 0);
    tick_plates_event();
    assert(plates_finished == 1 && plates_phase == 4);
    for (int i = 0; i < 10; i++) tick_plates_event();
    assert(plates_phase == 4);
        /* off and on again - a new round from the start. */
    event_mode = 0;
    tick_plates_event();
    event_mode = 3;
    tick_plates_event();
    assert(plates_phase == 3);

        /* event 4: plates do not tick under it, and the cube survives a short
         * flicker of the event value (the poller still sees the old event). */
    event_mode = 4;
    tick_plates_event();
    assert(plates_phase == 0 && plates_prev_mode == 4);
    dice_event_reset();
    dt = 0.1;
    update_dice_event();
    assert(dice_active == 1);
    event_mode = 0;
    for (int i = 0; i < 5; i++) update_dice_event();
    assert(dice_active == 1);
    dt = 1.0;
    update_dice_event();
    assert(dice_active == 0);

    /* event 5 is retired. a stale network value is sanitized to off and has
     * no projectile, figure, hud, or gameplay update path. */
    stub_event_mode = 5;
    game_state = ST_SOLO;
    update_event();
    assert(event_mode == 0);
    stub_event_mode = 0;

        /* event 2: both plates taken -> charge -> santa and candies. */
    event_mode = 2;
    plates_prev_mode = 4;
    dt = 0.05;
    tick_plates_event();
    assert(plates_phase == 0);
    player->x = plate_ax();
    player->y = plate_ay();
    arr_set(remotes, remote_fields + 1, plate_bx());
    arr_set(remotes, remote_fields + 2, plate_by());
    arr_set(remotes, remote_fields + 5, 1);
    tick_plates_event();
    assert(plates_phase == 1);
    for (int i = 0; i < 41; i++) tick_plates_event();
    assert(plates_phase == 2);
    for (int i = 0; i < 20; i++) tick_plates_event();
    assert(plates_phase == 3);
    for (int i = 0; i < 10; i++) tick_plates_event();
    assert(plates_thrown > 0);
    arr_set(remotes, remote_fields + 5, 0);
    event_mode = 0;
    tick_plates_event();
    assert(plates_prev_mode == 0 && plates_phase == 0);

    /* event 6: any fighter on either plate weakens all hits to one third. */
    game_state = ST_ONLINE;
    event_mode = 6;
    player->hp = player->max_hp = 20;
    player->x = screen_w * 0.5;
    player->y = screen_h * 0.8;
    arr_set(remotes, remote_fields + 1, plate_ax());
    arr_set(remotes, remote_fields + 2, plate_ay());
    arr_set(remotes, remote_fields + 5, 1);
    assert(weak_hit_plate_active() == 1 && fabs(weak_hit_damage_mult() - 1.0 / 3.0) < 1e-9);
    take_damage(3);
    assert(fabs(player->hp - 19.0) < 1e-9);
    arr_set(remotes, remote_fields + 5, 0);
    assert(weak_hit_plate_active() == 0 && weak_hit_damage_mult() == 1);
    event_mode = 0;
    game_state = ST_LOBBY;
    stub_net_slot = -1;
    game_state = ST_LOBBY;
    screen_w = saved_w;
    screen_h = saved_h;
    puts("events: plates 2, Santa 3, cube 4, retired 5, weak-hit plates 6, Azum HP -2%");
}

static void test_hacker_event(void) {
    double saved_w = screen_w, saved_h = screen_h;
    double candy_before;
    double bx, by, bw, bh, px, py;
    double cx, cy, dx, dy;
    int i, n, got_before;
    screen_w = 1280;
    screen_h = 720;
    game_reset();
    reset_battle();
    game_state = ST_ONLINE;
    stub_net_slot = 0;
    dt = 0.05;
    event_mode = 0;
    update_hacker_event();
    assert(hack_active == 0);

    snprintf(stub_login_nick, sizeof(stub_login_nick), "%s", ADMIN_NICK);
    snprintf(stub_login_pass, sizeof(stub_login_pass), "%s", "test");
    stub_login_status = 2;
    stub_event_mode = 0;
    assert(admin_handle("event 7") == 1 && stub_event_mode == 7);
    /* qwerty can dispatch all event commands, while sanch still has no
     * event-command route and qwerty has no unrelated admin commands. */
    stub_event_mode = 4;
    snprintf(stub_login_nick, sizeof(stub_login_nick), "%s", "qwertyuiopajcb");
    assert(admin_handle("event 6") == 1 && stub_event_mode == 6);
    assert(admin_handle("event 7") == 1 && stub_event_mode == 7);
    assert(admin_handle("ban Player2") == 0);
    snprintf(stub_login_nick, sizeof(stub_login_nick), "%s", "Sanch");
    assert(admin_handle("event 7") == 0 && stub_event_mode == 7);
    snprintf(stub_login_nick, sizeof(stub_login_nick), "%s", "tester");
    stub_event_mode = 0;
    /* the raid has no local replay switch in cheats: it can be enabled only
     * by the real global event value. */
    snprintf(stub_login_nick, sizeof(stub_login_nick), "%s", "tester");
    assert(hack_enabled() == 0);

    event_mode = HACK_EVENT;
    assert(hack_enabled() == 1);
    update_hacker_event();
    assert(hack_active == 1 && hack_glitch > 0);
#ifdef CB_PC
    assert(hack_platform == HACK_PLAT_PC && hack_detect_platform() == HACK_PLAT_PC);
#else
    assert(hack_platform == HACK_PLAT_PHONE && hack_detect_platform() == HACK_PLAT_PHONE);
#endif
    assert(hack_payload_ok == 1 && hack_payload_bytes == 36);
    assert(hack_cmd_n == 7 && hack_btn_total == 14 && hack_cane_total == 10 && hack_cane_candy == 3);
    /* once the intro window has elapsed, rendering must not draw another
     * random glitch frame even if a stale timer is left behind. */
    {
        double saved_t = hack_t;
        double saved_glitch = hack_glitch;
        int fills_before = ground_fills;
        hack_t = HACK_GLITCH_TIME + 0.01;
        hack_glitch = HACK_GLITCH_TIME;
        draw_hacker_glitch();
        assert(ground_fills == fills_before);
        hack_t = saved_t;
        hack_glitch = saved_glitch;
    }
    assert(str_len(hack_junk_label(0)) > 0 && str_len(hack_junk_label(9)) > 0);
    /* the junk buttons are written in title case, never in capitals: the first
     * word is capitalised and the rest of the words are not shouted. */
    {
        static const char *const junk_ru[10] = {"Выйти в меню", "Купить премиум", "Настройки звука",
                                                "Выбор карты", "Удалить Cubic Battle", "Получить 1 000 000 звёзд",
                                                "Настройки", "Магазин", "Достижения", "Аккаунт"};
        double saved_lang = language;
        language = 1;
        for (i = 0; i < 10; i++) {
            assert(strcmp(hack_junk_label((double)i), junk_ru[(int)i]) == 0);
            /* no capitals beyond the first letter of each word. */
            const char *lab = hack_junk_label((double)i);
            int ci = 0, caps = 0;
            while (lab[ci] != 0) {
                /* cyrillic a-z live in d0 90..d0 af, lowercase in d0 b0..d1 bf. */
                if (lab[ci] == (char)0xD0 && (unsigned char)lab[ci + 1] >= 0x90 &&
                    (unsigned char)lab[ci + 1] <= 0xAF) {
                    caps++;
                } else if (lab[ci] >= 'A' && lab[ci] <= 'Z') {
                    caps++;
                }
                ci++;
            }
            assert(caps <= 4); /* only the first letters of the words */
        }
        language = 0;
        assert(strcmp(hack_junk_label(0), "Quit to menu") == 0);
        assert(strcmp(hack_junk_label(4), "Delete Cubic Battle") == 0);
        language = saved_lang;
    }
    draw_hacker_event();
    draw_hacker_world();

    /* commands appear one by one; the cloud is not born before /event 11. */
    for (i = 0; i < 260; i++) update_hacker_event(); /* t ~= 13 */
    assert(hack_cmd_idx == 1 && hack_stub_on[0] == 1 && hack_stub_on[1] == 0);
    assert(hack_cloud_on == 0 && hack_tornado_on == 0 && hack_second_open() == 0);
    for (i = 0; i < 420; i++) update_hacker_event(); /* t ~= 34 */
    assert(hack_cmd_idx == 5);
    assert(hack_stub_on[0] == 1 && hack_stub_on[1] == 1 && hack_stub_on[2] == 1 &&
           hack_stub_on[3] == 1 && hack_stub_on[4] == 0 && hack_stub_on[5] == 1);
    assert(hack_cloud_on == 0 && hack_tornado_on == 0);
    for (i = 0; i < 180; i++) update_hacker_event(); /* t ~= 43 */
    assert(hack_cmd_idx == 7 && hack_cloud_on == 1 && hack_tornado_on == 1);
    assert(hack_second_open() == 0); /* cloud is visible first */
    for (i = 0; i < 80; i++) update_hacker_event(); /* t ~= 47 */
    /* the console is merged: azum's answer joins the hacker's own window, so
     * there is no second terminal to wait for. */
    assert(hack_second_open() == 0);
    assert(hack_line_win(11) == 0 && hack_line_win(10) == 0);
    assert(hack_line_start(11) >= hack_line_start(0));
    /* props are inert: the real event stays 7 and no reward/plate state ran. */
    assert(event_mode == HACK_EVENT && plates_phase == 0);
    draw_hacker_event();
    draw_hacker_world();

    /* the hacker loses his temper and only then the button cover rains. */
    for (i = 0; i < 560; i++) update_hacker_event(); /* t ~= 75 */
    assert(hack_btn_made >= 3);
    for (i = 0; i < 60; i++) update_hacker_event();
    assert(arr_get(hack_buttons, HB_LAND) == 1);
    bx = arr_get(hack_buttons, HB_X);
    by = arr_get(hack_buttons, HB_Y);
    bw = arr_get(hack_buttons, HB_W);
    bh = arr_get(hack_buttons, HB_H);
    px = bx + bw / 2;
    py = by + bh / 2;
    hack_button_push(&px, &py, player_half());
    assert(hit_rect(px, py, bx, by, bw, bh) == 0);
    assert(hack_touch(bx + bw / 2, by + bh / 2, 0, 1) == 1);
    assert(arr_get(hack_buttons, HB_PRESS) > 0);

    /* the merged console drags by its title bar and releases cleanly. */
    {
        double wx = hack_term_x[0];
        double wy = hack_term_y[0];
        assert(hack_touch(wx + 12, wy + 3, 0, 9) == 1);
        hack_touch(wx + 62, wy + 43, 2, 9);
        hack_touch(wx + 62, wy + 43, 1, 9);
        assert(fabs(hack_term_x[0] - (wx + 50)) < 1e-6);
        assert(fabs(hack_term_y[0] - (wy + 40)) < 1e-6);
        assert(hack_drag_win == -1);
    }
    draw_hacker_event();
    draw_hacker_world();

    /* ban: a very long blackout, then the terminal verdict and animated close. */
    for (i = 0; i < 600 && hack_ban_t == 0; i++) update_hacker_event();
    assert(hack_ban_t > 0 && hack_cinematic_lock() == 1);
    assert(hack_touch(screen_w / 2, screen_h / 2, 0, 1) == 1);
    for (i = 0; i < 340; i++) update_hacker_event(); /* +17 s */
    assert(hack_ban_t < HACK_BLACK_DUR && hack_cinematic_lock() == 1);
    draw_hacker_event();
    for (i = 0; i < 160; i++) update_hacker_event(); /* verdict / close */
    assert(hack_ban_t > HACK_BLACK_DUR);
    adm_reset_log();
    draw_hacker_event();
    assert(adm_has_text("CodeCracker - access revoked") == 1);
    assert(adm_has_text("shell@") == 0 && adm_has_text(".exe") == 0);
    stub_link = 1;
    stub_christmas = 1;
    candy_before = candies;
    got_before = (int)hack_cane_got;
    n = 0;
    while (hack_t < hack_rain_at() + 1.0 && n < 2000) {
        update_hacker_event();
        n++;
    }
    assert(hack_cinematic_lock() == 0);
    assert(hack_btn_made == 0 && hack_cloud_on == 0 && hack_tornado_on == 0 && hack_cane_made >= 2);
    for (i = 0; i < HACK_STUB_MAX; i++) assert(hack_stub_on[i] == 0);
    assert(hack_touch(screen_w / 2, screen_h / 2, 0, 1) == 0);
    cx = arr_get(hack_canes, HC_X);
    cy = arr_get(hack_canes, HC_Y);
    update_hacker_event();
    if (arr_get(hack_canes, HC_LAND) == 0) {
        dx = fabs(arr_get(hack_canes, HC_X) - cx);
        dy = arr_get(hack_canes, HC_Y) - cy;
        assert(fabs(dy - dx) < 1e-6);
    }
    draw_hacker_world();

    n = 0;
    while (hack_cane_got < hack_cane_total && n < 3000) {
        int slot = -1;
        for (i = 0; i < HACK_CANE_MAX; i++) {
            if (arr_get(hack_canes, i * HC_FIELDS + HC_ON) == 1 &&
                arr_get(hack_canes, i * HC_FIELDS + HC_POP) == 0) {
                slot = i;
                break;
            }
        }
        if (slot >= 0) {
            player->x = arr_get(hack_canes, slot * HC_FIELDS + HC_X);
            player->y = arr_get(hack_canes, slot * HC_FIELDS + HC_Y);
        }
        update_hacker_event();
        n++;
    }
    assert(hack_cane_got == 10);
    assert(candies - candy_before >= (10 - got_before) * hack_cane_candy);
    for (i = 0; i < 200 && finished == 0; i++) update_hacker_event();
    assert(finished == 1);
    draw_hacker_event();
    draw_hacker_world();

    event_mode = 0;
    update_hacker_event();
    assert(hack_active == 0 && hack_t == 0 && hack_cane_got == 0);
    stub_christmas = 0;
    game_state = ST_LOBBY;
    stub_net_slot = -1;
    screen_w = saved_w;
    screen_h = saved_h;
    puts("events: H4c4k0r raid 7 ordered dummy events, delayed second console, long ban close, cane rain");
}

static void test_eax229_and_rooms(void) {
    game_reset();
    screen_w = 1280;
    screen_h = 720;
    assert(achievement_count() == 6);
    assert(achievement_bit(4) == ACH_EAX229);
    assert(achievement_bit(5) == ACH_TRUE_PUPPET);
    assert(strcmp(tr_achievement_eax229(), "mov eax, 0x229") == 0);
    assert(strcmp(tr_achievement_eax229_desc(), "???") == 0);
    assert(strcmp(tr_achievement_true_puppet(), "True Puppet") == 0);
    assert(strstr(tr_achievement_true_puppet_desc(), "Ded Moroz") != NULL);
    language = 1;
    assert(strcmp(tr_class_ebuc(), "буК") == 0);
    assert(strcmp(bp_reward_text(3), "Эльф буК") == 0);
    assert(strcmp(bp_reward_text(4), "+5 конфет") == 0);
    assert(strcmp(bp_reward_text(12), "Арктический Дед Мороз") == 0);
    language = 0;
    assert(strcmp(tr_class_ebuc(), "ebuC") == 0);
    assert(strcmp(bp_reward_text(3), "Elf ebuC") == 0);
    assert(strcmp(bp_reward_text(4), "+5 candies") == 0);
    assert(strcmp(bp_reward_text(12), "Arctic Santa") == 0);
    language = 1;

    /* elf ebuc is a tier-three pass entitlement, not an achievement reward. */
    achievement_mask = 0;
    ebuc_elf_owned = 0;
    bp_claimed = 0;
    assert(skin_unlocked_for(CLASS_EBUC, SKIN_SPECIAL) == 0);
    bp_claimed = 3;
    progress_normalize();
    assert(skin_unlocked_for(CLASS_EBUC, SKIN_SPECIAL) == 1);
    bp_claimed = 0;
    ebuc_elf_owned = 0;
    player_class = CLASS_ORDINARY;
    game_state = ST_LOBBY;

    /* aiming the magic ball follows the joystick directly and keeps direction on release. */
    player->x = 400;
    player->y = 360;
    player->angle = 0;
    joy.x = 130;
    joy.y = 570;
    joy.r = 70;
    drop_joy();
    super_cd = 0;
    super2_cd = 0;
    finished = 0;
    player_block = 0;
    game_state = ST_SOLO;
    player_class = CLASS_EBUC;
    player->x = 400;
    player->y = 360;
    player->angle = atan2(-0.8, 0.6);
    ball_reset();
    ball_mode = 1;
    ball_fire();
    assert(ball.active == 1);
    assert(fabs(ball.vx - 0.6 * BALL_SPEED) < 1e-6 && fabs(ball.vy + 0.8 * BALL_SPEED) < 1e-6);
    ball_reset();

    /* the ordinary solo cube receives its five percent damage increase;
     * other enemy classes retain their previous attack values. */
    assert(fabs(enemy_dash_damage - 2.8) < 1e-9);
    assert(fabs(enemy_damage_mult_for(CLASS_AZUM) - 1.00) < 1e-9);
    assert(fabs(enemy_damage_mult_for(CLASS_ORDINARY) - ORDINARY_ENEMY_DAMAGE_BONUS) < 1e-9);
    assert(fabs(enemy_damage_mult_for(CLASS_EBUC) - 1.00) < 1e-9);
    assert(fabs(enemy_damage_mult_for(CLASS_SANTA) - 1.00) < 1e-9);
    assert(fabs(enemy_damage_mult_for(CLASS_ASTRA) - 1.00) < 1e-9);
    assert(bot_speed < joy_speed && enemy_cooldown_min >= 0.20);

    /* ebuc's brick keeps its original bounce-powered damage; three snowballs
     * is the ordinary punch damage, not the brick's damage. */
    assert(fabs(punch_damage - XMAS_DAMAGE * 3) < 1e-9);
    assert(fabs(BALL_BASE_DAMAGE - 0.15) < 1e-9);
    assert(fabs(ball_damage_for(-1) - BALL_BASE_DAMAGE) < 1e-9);
    assert(fabs(ball_damage_for(0) - BALL_BASE_DAMAGE) < 1e-9);
    assert(fabs(ball_damage_for(1) - (BALL_BASE_DAMAGE + BALL_BOUNCE_DAMAGE)) < 1e-9);
    assert(fabs(ball_damage_for(2) -
                (BALL_BASE_DAMAGE + BALL_BOUNCE_DAMAGE + BALL_BOUNCE_DAMAGE * BALL_BOUNCE_DAMAGE_GROW)) < 1e-9);
    assert(fabs(station_beam_pull - 26.0) < 1e-9 && fabs(station_beam_min - 54.0) < 1e-9);
    {
        /* ebuc's dispenser beam renders before ebuc's body layer in solo. */
        int beam_idx = -1, body_idx = -1;
        player_class = CLASS_EBUC;
        reset_battle();
        game_state = ST_SOLO;
        finished = 0;
        player->hp = player->max_hp = 24;
        player->x = 300;
        player->y = 400;
        player_block = 1;
        arr_set(turret_x, 0, 500);
        arr_set(turret_y, 0, 400);
        arr_set(turret_hp, 0, 10);
        arr_set(turret_maxhp, 0, 10);
        last_turret_slot = 0;
        adm_reset_log();
        draw_game();
        for (int ci = 0; ci < adm_color_n; ci++) {
            uint32_t c = adm_colors[ci];
            if ((c & 0x00FFFFFFu) == 0x00C8FAD6u && beam_idx < 0)
                beam_idx = ci;
            if (c == 0x2E4FC3F7u && body_idx < 0)
                body_idx = ci;
        }
        assert(beam_idx >= 0 && body_idx > beam_idx);
        player_block = 0;
        arr_set(turret_hp, 0, 0);
        player_class = CLASS_ORDINARY;
    }
    {
        game_state = ST_SOLO;
        finished = 0;
        enemy_class = CLASS_ORDINARY;
        enemy->max_hp = 20;
        enemy->hp = 20;
        enemy->size = 25;
        enemy->x = 460;
        enemy->y = 360;
        enemy_revive_prot = 0;
        player->x = 400;
        player->y = 360;
        player->angle = 0;
        super_cd = 0;
        super2_cd = 0;
        ball_reset();
        ball_fire();
        for (int f = 0; f < 30 && ball.active == 1; f++)
            ball_tick();
        assert(ball.active == 0 && ball.bounces == 0);
        assert(fabs(enemy->hp - (20.0 - player_damage_bonus(ball_damage_for(0)))) < 1e-6);

        /* wall bounce: speed multiplies by 1.04 while damage stays flat. */
        enemy->x = 900;
        enemy->y = 600;
        enemy->hp = 20;
        player->x = 80;
        player->y = 80;
        player->angle = atan2(-0.6, -0.8);
        super_cd = 0;
        super2_cd = 0;
        ball_reset();
        ball_fire();
        for (int f = 0; f < 120 && ball.bounces < 2; f++)
            ball_tick();
        assert(ball.bounces == 2);
        assert(fabs(hypot(ball.vx, ball.vy) - BALL_SPEED * 1.04 * 1.04) < 1e-6);
        enemy->x = ball.x;
        enemy->y = ball.y;
        ball_tick();
        assert(ball.active == 0 &&
               fabs(enemy->hp - (20.0 - fmin(player_damage_bonus(ball_damage_for(2)), max_hit_damage))) < 1e-6);

        /* expiry burst damages enemies inside ball_boom_radius (150) while sparing distant ones. */
        assert(fabs(BALL_BOOM_RADIUS - 150.0) < 1e-6 && BALL_BOOM_RADIUS > super_radius * 1.14);
        ball_reset();
        ball.active = 1;
        ball.x = 400;
        ball.y = 360;
        ball.vx = 0;
        ball.vy = 0;
        ball.bounces = 4;
        ball.t = BALL_MAX_TIME + 0.01;
        enemy->hp = 20;
        enemy->x = 400 + 145; /* outside ball_radius and old 130, inside 150 + cube half-width */
        enemy->y = 360;
        ball_tick();
        assert(ball.active == 0 && ball.boom_t > 0);
        assert(fabs(enemy->hp - (20.0 - fmin(player_damage_bonus(ball_damage_for(4)), max_hit_damage))) < 1e-6);

        ball_reset();
        ball.active = 1;
        ball.x = 400;
        ball.y = 360;
        ball.bounces = 4;
        ball.t = BALL_MAX_TIME + 0.01;
        enemy->hp = 20;
        enemy->x = 800; /* outside ball_boom_radius */
        enemy->y = 360;
        ball_tick();
        assert(ball.active == 0 && fabs(enemy->hp - 20.0) < 1e-6);

        /* online remote brick: same +4% speed per bounce and flat expiry damage. */
        game_state = ST_ONLINE;
        stub_net_slot = 0;
        stub_online[1] = 1;
        player_class = CLASS_ORDINARY;
        player->max_hp = 20;
        player->hp = 20;
        player->size = 25;
        player->x = 900;
        player->y = 600;
        player_block = 0;
        revive_prot = 0;
        remote_bricks_reset();
        stub_bkx[1] = 80.0 / screen_w;
        stub_bky[1] = 80.0 / screen_h;
        stub_bkdx[1] = -0.8;
        stub_bkdy[1] = -0.6;
        stub_brick[1] = 1;
        for (int f = 0; f < 120 && rb_bounces[1] < 2; f++)
            remote_bricks_tick();
        assert(rb_bounces[1] == 2);
        assert(fabs(hypot(rb_vx[1], rb_vy[1]) - BALL_SPEED * 1.04 * 1.04) < 1e-6);
        player->x = rb_x[1];
        player->y = rb_y[1];
        remote_bricks_tick();
        assert(rb_on[1] == 0 && fabs(player->hp - (20.0 - fmin(ball_damage_for(2), max_hit_damage))) < 1e-6);

        /* online expiry blast: clips player within ball_boom_radius when rb_t expires. */
        player->hp = 20;
        rb_on[1] = 1;
        rb_x[1] = 400;
        rb_y[1] = 360;
        rb_vx[1] = 0;
        rb_vy[1] = 0;
        rb_bounces[1] = 3;
        rb_t[1] = BALL_MAX_TIME + 0.01;
        player->x = 400 + 145;
        player->y = 360;
        remote_bricks_tick();
        assert(rb_on[1] == 0 && rb_boom_t[1] > 0);
        assert(fabs(player->hp - (20.0 - fmin(ball_damage_for(3), max_hit_damage))) < 1e-6);
        stub_online[1] = 0;
        stub_brick[1] = 0;
        game_state = ST_LOBBY;
        ball_reset();
    }

    /* dimasi4ek229 himself never gets the achievement for meeting himself
     * (even if ach_eax229 was previously in achievement_mask), sees 5 cards,
     * and has no scrolling on the achievements screen. */
    achievement_mask = 0;
    snprintf(stub_login_nick, sizeof(stub_login_nick), "%s", "dimasi4ek229");
    check_meet_eax229();
    assert(has_achievement(ACH_EAX229) == 0);
    achievement_mask = ACH_EAX229;
    assert(has_achievement(ACH_EAX229) == 0);
    assert(ach_visible_count() == 5 && ach_scroll_needed() == 0);
    {
        int saved_w = screen_w, saved_h = screen_h;
        screen_w = 1280;
        screen_h = 720;
        language = 1;
        game_state = ST_ACHIEVEMENTS;
        t_dir = 0;
        warn_open = 0;
        studio_open = 0;
        acct_open = 0;
        docs_open = 0;
        ach_open();
        adm_reset_log();
        draw_achievements();
        assert(adm_has_text("mov eax, 0x229") == 0);
        assert(adm_has_text("True Puppet") == 1);
        logic_touch(ach_x() + 80, ach_view_top() + 260, 0, 91);
        logic_touch(ach_x() + 80, ach_view_top() + 120, 2, 91);
        logic_touch(ach_x() + 80, ach_view_top() + 120, 1, 91);
        assert(ach_scroll == 0 && ach_scroll_needed() == 0);
        screen_w = saved_w;
        screen_h = saved_h;
    }

    /* anyone else: "mov eax, 0x229" is in their achievements list (locked
     * before meeting dimasi4ek229, unlocked after), so all 6 cards and vertical
     * drag scrolling are present even before unlocking it. */
    achievement_mask = 0;
    snprintf(stub_login_nick, sizeof(stub_login_nick), "%s", "tester");
    game_state = ST_LOBBY;
    check_meet_eax229();
    assert(has_achievement(ACH_EAX229) == 0);
    assert(ach_visible_count() == 6);
    {
        int saved_w = screen_w, saved_h = screen_h;
        double mid;
        screen_w = 1280;
        screen_h = 720;
        language = 1;
        game_state = ST_ACHIEVEMENTS;
        t_dir = 0;
        ach_open();
        assert(ach_scroll_needed() == 1 && ach_scroll_max() > 80);
        adm_reset_log();
        draw_achievements();
        assert(adm_has_text("mov eax, 0x229") == 1);
        /* drag upward from bottom margin on 1080p phone: full-screen scroll works! */
        screen_w = 2400;
        screen_h = 1080;
        logic_touch(screen_w - 60, screen_h - 40, 0, 92);
        /* secondary touch does not hijack active drag or trigger back. */
        logic_touch(screen_margin + 10, back_y + 10, 0, 93);
        assert(t_dir == 0 && ach_drag_id == 92);
        logic_touch(screen_w - 60, screen_h - 100, 2, 92);
        ach_scroll_tick();
        logic_touch(screen_w - 60, screen_h - 155, 2, 92);
        ach_scroll_tick();
        /* opposite thumb-lift roll + duplicate zero-delta move still flicks forward! */
        logic_touch(screen_w - 60, screen_h - 140, 2, 92);
        logic_touch(screen_w - 60, screen_h - 140, 2, 92);
        assert(press_point_n == 0);
        logic_touch(screen_w - 60, screen_h - 140, 1, 92);
        mid = ach_scroll;
        assert(mid > 80 && ach_vel > 200);
        ach_scroll_tick();
        assert(ach_scroll > mid);
        ach_scroll_by(9999);
        assert(fabs(ach_scroll - ach_scroll_max()) < 1e-6);
        stub_scissor_calls = 0;
        stub_scissor_active = 0;
        adm_reset_log();
        draw_achievements();
        assert(stub_scissor_calls >= 2 && stub_scissor_active == 0);
        assert(adm_has_text("True Puppet") == 1);
        screen_w = saved_w;
        screen_h = saved_h;
    }
    game_state = ST_ONLINE;
    stub_net_slot = 0;
    stub_online[1] = 1;
    snprintf(stub_nicks[1], sizeof(stub_nicks[1]), "%s", "Dimasi4ek229");
    check_meet_eax229();
    assert(has_achievement(ACH_EAX229) == 1);
    assert(ach_visible_count() == 6 && ach_scroll_allowed() == 1);
    stub_online[1] = 0;
    stub_nicks[1][0] = 0;
    game_state = ST_LOBBY;

    /* rooms screen: join an open room, a password room, and create one. */
    achievement_mask = 0;
    game_state = ST_ROOMS;
    t_dir = 0;
    warn_open = 0;
    studio_open = 0;
    snprintf(stub_room_names[0], sizeof(stub_room_names[0]), "%s", "main");
    snprintf(stub_room_names[1], sizeof(stub_room_names[1]), "%s", "closed-club");
    stub_roomlist_count = 2;
    stub_roomlist_status = 2;
    rooms_open();
    assert(rooms_mode == 0);
    logic_touch(rooms_x() + rooms_w() / 2, rooms_row_y(0) + rooms_row_h() / 2, 0, 81);
    press_points_clear();
    assert(stub_prep_calls == 0);
    logic_touch(rooms_x() + rooms_w() / 2, rooms_row_y(0) + rooms_row_h() / 2, 1, 81);
    assert(stub_prep_calls == 1 && stub_prep_create == 0 && strcmp(stub_prep_name, "main") == 0);
    stub_prep_status = 2; /* open room: allowed in */
    update_rooms();
    assert(t_dir == 1 && t_target == ST_ONLINE && strcmp(ROOM, "main") == 0);
    t_dir = 0;
    t_target = 0;
    game_state = ST_ROOMS;
    rooms_open();
    logic_touch(rooms_x() + rooms_w() / 2, rooms_row_y(1) + rooms_row_h() / 2, 0, 82);
    press_points_clear();
    logic_touch(rooms_x() + rooms_w() / 2, rooms_row_y(1) + rooms_row_h() / 2, 1, 82);
    stub_prep_status = 3; /* password required */
    update_rooms();
    assert(rooms_mode == 2 && str_len(rooms_msg) > 0);
    /* the password form must not repeat the room label above the field; the
     * prompt itself is enough. */
    language = 1;
    adm_reset_log();
    draw_rooms();
    assert(adm_has_text("Комнаты: closed-club") == 0);
    assert(adm_has_text("Пароль комнаты") == 1);
    rooms_pass = "s3cret";
    rooms_submit_join();
    assert(stub_prep_create == 0 && strcmp(stub_prep_pass, "s3cret") == 0);
    stub_prep_status = 2;
    update_rooms();
    assert(t_target == ST_ONLINE && strcmp(ROOM, "closed-club") == 0);
    t_dir = 0;
    t_target = 0;
    game_state = ST_ROOMS;
    rooms_open();
    rooms_mode = 1;
    rooms_name = "my-room";
    rooms_pass = "";
    rooms_submit_create();
    assert(stub_prep_create == 1 && strcmp(stub_prep_name, "my-room") == 0);
    stub_prep_status = 2;
    update_rooms();
    assert(t_target == ST_ONLINE && strcmp(ROOM, "my-room") == 0);
    t_dir = 0;
    t_target = 0;
    game_state = ST_LOBBY;
    snprintf(stub_login_nick, sizeof(stub_login_nick), "%s", "tester");

    /* chat header: after creating a room, the chat title is that room. */
    snprintf(stub_current_room, sizeof(stub_current_room), "%s", "my-room");
    language = 0;
    game_state = ST_ONLINE;
    chat_open = 1;
    adm_reset_log();
    draw_chat();
    assert(adm_has_text("Room: my-room") == 1);
    chat_open = 0;
    game_state = ST_LOBBY;
    puts("eax229 + rooms: meet-admin achievement, room list, password join, create");
}

/* drawing the complete ui retains every screen through draw_screen(). */
void text(const char *s, float x, float y, uint32_t color) { text_scaled(s, x, y, color, 1); }
void tex_round(float x, float y, const char *name, float scale, float radius) {
    (void)radius;
    tex(x, y, name, 0, scale);
}
static int stub_rect_rot_calls;
static float stub_rect_rot_w, stub_rect_rot_h;
void rect_rot(float x, float y, float w, float h, float angle, uint32_t color) {
    stub_rect_rot_calls++; stub_rect_rot_w = w; stub_rect_rot_h = h;
    (void)angle;
    rect(x, y, w, h, color);
}
double lerp(double a, double b, double t) { return a + (b - a) * t; }
int str_starts_with(const char *s, const char *pref) { return strncmp(s, pref, strlen(pref)) == 0; }
double net_chat_count(void) { return stub_chat_count; }
const char *net_chat_uid(double idx) { return stub_chat_uids[(int)idx]; }
const char *net_chat_text(double idx) { return stub_chat_texts[(int)idx]; }
/* like the real one: one shared static buffer for every call. */
const char *net_chat_key(double idx) {
    static char ret[28];
    snprintf(ret, sizeof(ret), "%s", stub_chat_keys[(int)idx]);
    return ret;
}
double net_status(void) { return net_st_playing; }
double net_write_latency_ms(void) { return -1; }
double net_receive_stream_live(void) { return 0; }
static double stub_lb_count;
static char stub_lb_nick[64];
double net_leaderboard_status(void) { return 0; }
double net_leaderboard_count(void) { return stub_lb_count; }
const char *net_leaderboard_nick(double idx) { (void)idx; return stub_lb_nick; }
double net_leaderboard_cups(double idx) { (void)idx; return 0; }
double net_leaderboard_class(double idx) { (void)idx; return 0; }
double net_leaderboard_skin(double idx) { (void)idx; return 0; }
double net_leaderboard_level(double idx) { (void)idx; return 0; }
double net_leaderboard_rank_xp(double idx) { (void)idx; return 0; }
double net_leaderboard_playtime(double idx) { (void)idx; return 0; }
void net_playtime_tick(double dt) { (void)dt; }
double net_load_playtime(void) { return 0; }
void net_playtime_flush(void) {}
double net_player_codecracker_super(double slot) { return stub_cc_super[(int)slot]; }
double net_player_block(double slot) { (void)slot; return 0; }
const char *net_banner_text(void) { return ""; }
const char *net_banner_color(void) { return "white"; }

static void test_class_stars(void) {
    game_reset();
    screen_w = 1280;
    screen_h = 720;
    assert(class_imbalance_of(CLASS_ORDINARY) == 1);
    assert(class_imbalance_of(CLASS_SANTA) == 2);
    assert(class_imbalance_of(CLASS_AZUM) == 3);
    assert(class_imbalance_of(CLASS_EBUC) == 3);
    assert(class_imbalance_of(CLASS_ASTRA) == 4);
    assert(class_imbalance_of(CLASS_CODECRACKER) == 5);
    double r = stat_star_r();
    star_line_count = 0;
    draw_star(0, 0, r * 1.1, 0xFFF7C948);
    int filled = star_line_count;
    star_line_count = 0;
    draw_star(0, 0, r, 0xFF0B0B12);
    int empty = star_line_count;
    for (int i = 0; i < 6; i++) {
        player_class = class_at_order(i);
        int rating = (int)class_imbalance_of(player_class);
        star_line_count = 0;
        star_max_y = 0;
        adm_reset_log();
        draw_class_stats();
        assert(star_line_count == rating * filled + (5 - rating) * empty);
        assert(star_max_y < stat_motto_y());
        assert(adm_has_text(class_desc_of(player_class)));
    }

    /* class rating/footer keep their layout coordinates during navigation. */
    {
        double saved_phase = ui_button_phase, saved_time = ui_button_t;
        const char *motto;
        double still_stars, still_motto, entering_stars, entering_motto;
        player_class = CLASS_ORDINARY;
        motto = class_desc_of(player_class);
        ui_button_phase = 0;
        ui_button_t = 0;
        star_min_x = 1e30;
        text_watch(motto);
        draw_class_stats();
        still_stars = star_min_x;
        still_motto = stub_watch_x;
        assert(stub_watch_hit == 1);

        ui_button_phase = 1;
        ui_button_t = ui_button_in_time * 0.5;
        star_min_x = 1e30;
        text_watch(motto);
        draw_class_stats();
        entering_stars = star_min_x;
        entering_motto = stub_watch_x;
        assert(stub_watch_hit == 1 && fabs(entering_stars - still_stars) < 0.001 &&
               fabs(entering_motto - still_motto) < 0.001);

        ui_button_phase = 2;
        ui_button_t = ui_button_out_time * 0.5;
        star_min_x = 1e30;
        text_watch(motto);
        draw_class_stats();
        assert(stub_watch_hit == 1 && fabs(star_min_x - still_stars) < 0.001 &&
               fabs(stub_watch_x - still_motto) < 0.001);
        text_watch("");
        ui_button_phase = saved_phase;
        ui_button_t = saved_time;
    }
    puts("classes: stars and description remain aligned during navigation");
}

static void assert_curtain_on_top(void) {
    double fade = t_fade;
    t_fade = 1;
    adm_reset_log();
    logic_draw();
    assert(adm_color_n > 0 && adm_color_n < ADM_COLOR_MAX);
    assert(adm_colors[adm_color_n - 1] == 0xFF000000);
    t_fade = fade;
}

static void test_instant_punch(void) {
    double saved_state = game_state, saved_dt = dt;
    double saved_class = player_class, saved_level = player_level;
    double saved_event = event_mode, saved_finished = finished;
    int saved_w = screen_w, saved_h = screen_h;

    screen_w = 1080;
    screen_h = 1920;
    reset_battle();
    game_state = ST_SOLO;
    battle_intro_t = 0;
    event_mode = 0;
    finished = 0;
    dt = 0.10;
    player_class = CLASS_ORDINARY;
    player_level = 0;
    player->x = 300;
    player->y = 360;
    player->angle = 0;
    enemy_class = CLASS_ORDINARY;
    enemy->x = 430;
    enemy->y = 360;
    enemy->max_hp = 20;
    enemy->hp = 20;
    enemy->stun = 5;
    joy.dx = joy.dy = joy.ox = joy.oy = 0;

    assert(fabs(punch_lunge_distance - 20.0) < 1e-9);
    assert(fabs(punch_knockback_distance - 18.0) < 1e-9);
    assert(fabs(punch_damage_multiplier() - 1.0) < 1e-9);
    assert(punch_stretch_max > 0 && punch_stretch_max <= 0.2);
    /* the stretch is a smooth hump: zero at the start and end of the punch
     * and a small peak in the middle, so the texture pulls in and snaps back. */
    assert(punch_visual_stretch_for(99, 0.0) == 0);
    assert(punch_visual_stretch_for(99, 1.0) == 0);
    assert(punch_visual_stretch_for(99, 0.5) > 0 &&
           punch_visual_stretch_for(99, 0.5) <= punch_stretch_max);

    /* the press itself starts the hit. release and holding time cannot charge
     * it, alter its sequence, or create a second punch. */
    touch_game(ui_battle_control_x(atk_x), atk_y, 0, 710);
    assert(punch->active == 1 && punch_left > 0);
    assert(fabs(punch_lunge_total - punch_lunge_distance) < 1e-9);
    assert(fabs(punch->shot - floor(punch->shot)) < 1e-9);
    double shot = punch->shot;
    touch_game(ui_battle_control_x(atk_x), atk_y, 1, 710);
    assert(punch->active == 1 && punch->shot == shot);

    double player_x0 = player->x;
    double enemy_x0 = enemy->x;
    double damage = astra_ability_self_damage();
    update_game();
    assert(player->x > player_x0);
    assert(player->x - player_x0 < punch_lunge_distance); /* eased, not one-frame movement */
    assert(punch_lunge_left > 0 && punch_lunge_left < punch_lunge_total);
    assert(punch_enemy_push_left > 0);
    assert(fabs(enemy->hp - (20 - damage)) < 1e-9);
    /* isolate the recoil from post-hit fighter separation. it starts without
     * teleporting, moves over several eased frames, and still totals 18 px. */
    punch_knockback_reset();
    enemy->x = 700;
    enemy->y = 700;
    enemy_x0 = enemy->x;
    punch_knockback_enemy(1, 0);
    assert(enemy->x == enemy_x0 && punch_enemy_push_left == PUNCH_KNOCKBACK_TIME);
    dt = 0.03;
    tick_punch_knockback();
    assert(enemy->x > enemy_x0 && enemy->x - enemy_x0 < punch_knockback_distance);
    while (punch_enemy_push_left > 0) tick_punch_knockback();
    assert(fabs((enemy->x - enemy_x0) - punch_knockback_distance) < 1e-6);
    dt = 0.10;

    /* attacks and class abilities show rounded-up cooldown seconds. */
    double saved_punch_cd = punch_cd;
    player_class = CLASS_SANTA;
    punch_cd = 0.1;
    quick_dash_cd = 1.1;
    super_cd = 2.1;
    super2_cd = 3.1;
    adm_reset_log();
    draw_controls();
    assert(adm_has_text("1") == 1 && adm_has_text("3") == 1 && adm_has_text("4") == 1 && adm_has_text(tr_punch()) == 0);
    assert(adm_has_rgb(0xE94560u) == 1 && adm_has_rgb(0x000000u) == 1);
    player_class = CLASS_ORDINARY;
    punch_cd = saved_punch_cd;

    /* canceling the touch after the press does not cancel an already-fired hit. */
    reset_battle();
    game_state = ST_SOLO;
    battle_intro_t = 0;
    player_class = CLASS_ORDINARY;
    touch_game(ui_battle_control_x(atk_x), atk_y, 0, 712);
    assert(punch->active == 1);
    touch_game(ui_battle_control_x(atk_x), atk_y, 3, 712);
    assert(punch->active == 1);
    reset_battle();
    assert(punch->active == 0 && punch_lunge_left == 0);

    screen_w = saved_w;
    screen_h = saved_h;
    game_state = saved_state;
    dt = saved_dt;
    player_class = saved_class;
    player_level = saved_level;
    event_mode = saved_event;
    finished = saved_finished;
    puts("instant punch: fixed hit, no hold stretch/charge, eased lunge and knockback OK");
}

static void test_remote_fixed_punch(void) {
    double saved_state = game_state, saved_dt = dt;
    int saved_w = screen_w, saved_h = screen_h;

    screen_w = 1280;
    screen_h = 720;
    dt = 1.0 / 60.0;
    reset_battle();
    game_state = ST_ONLINE;
    battle_intro_t = 0;
    finished = 0;
    stub_net_slot = 0;
    revive_prot = 0;
    player_class = CLASS_ORDINARY;
    player->x = 460;
    player->y = 400;
    player->hp = player->max_hp = 20;
    arr_set(remotes, 1 * remote_fields, 1);
    arr_set(remotes, 1 * remote_fields + 1, 400);
    arr_set(remotes, 1 * remote_fields + 2, 400);
    arr_set(remotes, 1 * remote_fields + 3, 0);
    arr_set(remotes, 1 * remote_fields + 4, 20);
    arr_set(remotes, 1 * remote_fields + 5, 1);
    arr_set(remotes, 1 * remote_fields + 10, CLASS_ORDINARY);
    stub_rx[1] = 400;
    stub_ry[1] = 400;
    /* a fractional sequence from an older charging client is treated as an
     * ordinary fixed punch by this build. */
    stub_rpunch[1] = 9.49;
    start_remote_punch(1);
    assert(arr_get(remote_punches, 1 * punch_fields + 6) == 0);

    double base = astra_ability_punch_damage_net(CLASS_ORDINARY, net_player_level(1), 0);
    double x0 = player->x;
    tick_remote_punches();
    update_remote_punches();
    assert(fabs(player->hp - (20 - base)) < 1e-9);
    assert(player->x == x0 && punch_player_push_left == PUNCH_KNOCKBACK_TIME);
    tick_punch_knockback();
    assert(player->x > x0 && player->x - x0 < punch_knockback_distance);
    while (punch_player_push_left > 0) tick_punch_knockback();
    assert(fabs((player->x - x0) - punch_knockback_distance) < 1e-6);

    clear_remote_punch(1);
    arr_set(remotes, 1 * remote_fields, 0);
    arr_set(remotes, 1 * remote_fields + 5, 0);
    stub_rpunch[1] = 0;
    stub_net_slot = -1;
    reset_battle();
    screen_w = saved_w;
    screen_h = saved_h;
    dt = saved_dt;
    game_state = saved_state;
    puts("online punch: legacy charge metadata is fixed and recoil is eased");
}

/* run the shared death animation to its end with a fixed step so the
 * regression stays deterministic. */
static void run_death_sequence(void) {
    double saved_dt = dt;
    int guard = 0;
    dt = 0.01;
    while (death_active() == 1 && guard < 1000) {
        death_update();
        guard++;
    }
    dt = saved_dt;
}

/* the universal death animation: one shared pre-result state for the local
 * player, the ordinary solo enemy, the grounds boss and both online roles. */
static void test_death_animation(void) {
    double saved_state = game_state, saved_finished = finished, saved_dt = dt;
    double saved_class = player_class, saved_eclass = enemy_class, saved_azum_skin = azum_skin;
    double saved_php = player->hp, saved_pmax = player->max_hp, saved_px = player->x, saved_py = player->y,
           saved_pa = player->angle;
    double saved_ehp = enemy->hp, saved_emax = enemy->max_hp, saved_ex = enemy->x, saved_ey = enemy->y,
           saved_ea = enemy->angle;
    double saved_slot = stub_net_slot;
    double saved_online1 = stub_online[1], saved_alive1 = stub_ralive[1];
    int saved_sounds = stub_snd_play_count;

    game_state = ST_SOLO;
    dt = 0.01;
    player_class = CLASS_ORDINARY;
    enemy_class = CLASS_ORDINARY;
    finished = 0;
    cups_awarded = 0;
    player->max_hp = 20;
    player->hp = 20;
    player->x = 200;
    player->y = 200;
    player->angle = 0;
    enemy->max_hp = 20;
    enemy->hp = 20;
    enemy->x = 420;
    enemy->y = 200;
    enemy->angle = 0; /* facing away: the kill approach must turn before moving. */
    death_reset();

    /* if the killer starts inside the victim, it backs out smoothly instead
     * of teleporting to strike spacing on the first animation frame. */
    enemy->x = player->x + 8;
    enemy->angle = pi;
    double close_start_x = enemy->x;
    double close_start_y = enemy->y;
    joy_id = 77;
    joy.dx = 0.8;
    joy.dy = -0.6;
    joy.ox = 42;
    joy.oy = -31;
    death_begin(DEATH_ACTOR_PLAYER, DEATH_ROLE_VICTIM, DEATH_KILLER_ENEMY, -1, -1, 2);
    assert(enemy->x == close_start_x && enemy->y == close_start_y);
    assert(joy_id == -1 && joy.dx == 0 && joy.dy == 0 && joy.ox == 0 && joy.oy == 0);
    double close_prev_x = enemy->x;
    double close_prev_y = enemy->y;
    double close_max_step = 0;
    double close_moved = 0;
    while (death_phase == DEATH_PHASE_APPROACH) {
        death_update();
        double step = dist(enemy->x, enemy->y, close_prev_x, close_prev_y);
        if (step > close_max_step) {
            close_max_step = step;
        }
        if (step > 0.001) {
            close_moved = 1;
        }
        close_prev_x = enemy->x;
        close_prev_y = enemy->y;
    }
    assert(close_moved == 1 && close_max_step < 10);
    assert(dist(enemy->x, enemy->y, player->x, player->y) >= death_strike_distance() - 1);
    death_reset();
    enemy->x = 420;
    enemy->y = 200;
    enemy->angle = 0;

    /* non-punch lethal hits skip the death animation and finish immediately. */
    player->hp = 1;
    assert(take_damage(5) == 1);
    assert(death_active() == 0 && finished == 2 && death_fade_of(FLOOK_ME) == 0);
    finished = 0;
    cups_awarded = 0;
    death_reset();

    /* an ordinary punch lethal hit starts the shared death sequence, not the result. */
    player->hp = 1;
    death_punch_context = 1;
    assert(take_damage(5) == 1);
    death_punch_context = 0;
    assert(death_active() == 1 && finished == 0);
    assert(death_actor == DEATH_ACTOR_PLAYER && death_role == DEATH_ROLE_VICTIM);
    assert(death_killer == DEATH_KILLER_ENEMY && death_phase == DEATH_PHASE_APPROACH);

    /* weather and projectile bodies leave the finisher immediately, but
     * already-emitted trails ease from opaque to zero instead of popping. */
    double saved_christmas = stub_christmas;
    stub_christmas = 1;
    assert(christmas_snowballs_on() == 1 && snow_active() == 0);
    snowflake_centre_n = 0;
    draw_snow();
    assert(snowflake_centre_n == 0);
    xmas_balls[0].active = 1;
    xmas_balls[0].x = 300;
    xmas_balls[0].y = 200;
    xmas_balls[0].trail_x[0] = 280;
    xmas_balls[0].trail_y[0] = 200;
    xmas_balls[0].trail_a[0] = 1;
    death_t = 0;
    assert(death_trail_alpha() == 1);
    adm_reset_log();
    draw_christmas_snowballs();
    assert(adm_circle_n == 1); /* trail only; active snowball body is hidden */
    death_t = DEATH_TRAIL_FADE_TIME * 0.5;
    assert(death_trail_alpha() > 0 && death_trail_alpha() < 1);
    adm_reset_log();
    draw_christmas_snowballs();
    assert(adm_circle_n == 1);
    death_t = DEATH_TRAIL_FADE_TIME;
    assert(death_trail_alpha() == 0);
    adm_reset_log();
    draw_christmas_snowballs();
    assert(adm_circle_n == 0);
    /* per-frame tracking freezes its last displacement while the same shared
     * alpha removes fighter ghosts. */
    mb_ok = 1;
    mb_dx = 14;
    mb_dy = 3;
    motion_blur_track();
    assert(mb_dx == 14 && mb_dy == 3);
    mb_ok = 0;
    death_t = 0;
    xmas_ball_clear(&xmas_balls[0]);
    double remote_snow_on = arr_get(remote_snow, 1);
    double remote_snow_x = arr_get(remote_snow, 3);
    double remote_snow_y = arr_get(remote_snow, 4);
    arr_set(remote_snow, 1, 1);
    arr_set(remote_snow, 3, 300);
    arr_set(remote_snow, 4, 200);
    draw_remote_snow();
    assert(snowflake_centre_n == 0);
    arr_set(remote_snow, 1, remote_snow_on);
    arr_set(remote_snow, 3, remote_snow_x);
    arr_set(remote_snow, 4, remote_snow_y);
    stub_christmas = saved_christmas;

    /* the killer first turns toward its route without moving, then walks to
     * the victim and turns from the path toward the opponent. */
    double gap0 = dist(enemy->x, enemy->y, player->x, player->y);
    double x0 = enemy->x, y0 = enemy->y, angle0 = enemy->angle;
    death_update();
    assert(enemy->x == x0 && enemy->y == y0 && enemy->angle != angle0);
    while (death_t < DEATH_APPROACH_TURN_TIME) {
        death_update();
    }
    double turn_angle = enemy->angle;
    death_update();
    double gap1 = dist(enemy->x, enemy->y, player->x, player->y);
    assert(gap1 < gap0 && enemy->angle == turn_angle);

    /* the strike beat is cosmetic: the killer holds the attack sprite, no
     * real attack is started and no sound is played. */
    while (death_phase == DEATH_PHASE_APPROACH) {
        death_update();
    }
    assert(death_phase == DEATH_PHASE_STRIKE);
    assert(death_strike_pose(FLOOK_BOT, 0) == 1 && death_strike_pose(FLOOK_ME, 0) == 0);
    assert(punch->active == 0 && punch_left == 0);
    assert(stub_snd_play_count == saved_sounds);

    /* a follow-up strike while the sequence runs is presentation only. */
    double hp_before = player->hp;
    assert(take_damage(5) == 1);
    assert(player->hp == hp_before);

    /* the first strike and recovery keep the victim fully visible. only the
     * second impact begins the quick fade/collapse. */
    while (death_phase == DEATH_PHASE_STRIKE) {
        death_update();
    }
    assert(death_phase == DEATH_PHASE_RECOVER && death_fade_of(FLOOK_ME) == 1);
    while (death_phase == DEATH_PHASE_RECOVER) {
        death_update();
    }
    assert(death_phase == DEATH_PHASE_STRIKE && death_fade_of(FLOOK_ME) == 1);
    while (death_phase == DEATH_PHASE_STRIKE) {
        death_update();
    }
    assert(death_phase == DEATH_PHASE_COLLAPSE && death_fade_of(FLOOK_ME) == 1);
    /* any hitbox held through the death-animation pause is discarded when
     * the result becomes final. */
    dash_box_a = 1;
    edash_box_a = 1;
    astra_box_a = 1;
    double cx = player->x;
    double cy = player->y;
    double cang = player->angle;
    death_collapse_pose(FLOOK_ME, &cx, &cy, &cang);
    assert(cang != player->angle);
    assert(dist(cx, cy, player->x, player->y) <= DEATH_COLLAPSE_SLIDE + 1e-9);
    double fade_min = 1;
    double fade_last = 1;
    int guard = 0;
    while (death_phase == DEATH_PHASE_COLLAPSE && guard < 1000) {
        double f = death_fade_of(FLOOK_ME);
        if (f < fade_min) {
            fade_min = f;
        }
        fade_last = f;
        death_update();
        guard++;
    }
    /* the victim faded out completely while it fell over. */
    assert(fade_min < 1 && fade_last < 0.2);
    assert(death_active() == 0 && finished == 2);
    assert(dash_box_a == 0 && edash_box_a == 0 && astra_box_a == 0);
    double dead_hp = player->hp;
    assert(take_damage(5) == 1);
    assert(player->hp == dead_hp && finished == 2 && death_phase == DEATH_PHASE_DONE);
    double saved_event_mode = event_mode, saved_santa_time = plates_santa_t;
    event_mode = 3;
    plates_santa_t = 12;
    update_game();
    assert(plates_santa_t == 12 && finished == 2);
    event_mode = saved_event_mode;
    plates_santa_t = saved_santa_time;

    /* a zombie-skinned azum lands the first hit, fades away, reappears behind
     * the victim, and only then delivers the finishing second strike. */
    finished = 0;
    death_reset();
    player_class = CLASS_AZUM;
    azum_skin = SKIN_ZOMBIE;
    player->x = 200;
    player->y = 200;
    player->angle = 0;
    enemy_class = CLASS_ORDINARY;
    enemy->x = 320;
    enemy->y = 200;
    enemy->angle = pi;
    death_begin_enemy();
    assert(death_zombie_finisher == 1);
    while (death_phase == DEATH_PHASE_APPROACH) {
        death_update();
    }
    assert(death_phase == DEATH_PHASE_STRIKE && death_strike_pose(FLOOK_ME, 0) == 1);
    while (death_phase == DEATH_PHASE_STRIKE) {
        death_update();
    }
    assert(death_phase == DEATH_PHASE_ZOMBIE_FADE_OUT && death_fade_of(FLOOK_BOT) == 1);
    death_update();
    assert(death_killer_fade_of(FLOOK_ME) < 1 && death_killer_fade_of(FLOOK_ME) > 0);
    while (death_phase == DEATH_PHASE_ZOMBIE_FADE_OUT) {
        death_update();
    }
    assert(death_phase == DEATH_PHASE_ZOMBIE_FADE_IN && player->x > enemy->x);
    while (death_phase == DEATH_PHASE_ZOMBIE_FADE_IN) {
        death_update();
    }
    assert(death_phase == DEATH_PHASE_STRIKE && death_struck == 1 && player->x > enemy->x);
    while (death_phase == DEATH_PHASE_STRIKE) {
        death_update();
    }
    assert(death_phase == DEATH_PHASE_COLLAPSE && death_fade_of(FLOOK_BOT) == 1);
    run_death_sequence();
    assert(finished == 1 && death_phase == DEATH_PHASE_DONE);
    death_reset();
    finished = 0;
    player_class = CLASS_ORDINARY;

    /* non-punch lethal hit on the solo enemy finishes immediately with no death animation. */
    finished = 0;
    cups_awarded = 0;
    death_reset();
    enemy->hp = 1;
    enemy->max_hp = 20;
    assert(enemy_apply_damage(5) == 1);
    assert(death_active() == 0 && finished == 1 && death_fade_of(FLOOK_BOT) == 0);

    /* an ordinary punch killing the solo enemy plays the shared death sequence. */
    finished = 0;
    cups_awarded = 0;
    death_reset();
    enemy->hp = 1;
    enemy->max_hp = 20;
    death_punch_context = 1;
    assert(enemy_apply_damage(5) == 1);
    death_punch_context = 0;
    assert(death_active() == 1 && finished == 0);
    assert(death_actor == DEATH_ACTOR_ENEMY && death_role == DEATH_ROLE_KILLER);
    assert(death_killer == DEATH_KILLER_LOCAL);
    run_death_sequence();
    assert(death_active() == 0 && finished == 1);

    /* the grounds boss uses the same ordinary-punch-only rule. */
    game_state = ST_BOSS;
    finished = 0;
    cups_awarded = 0;
    death_reset();
    enemy->hp = 1;
    enemy->max_hp = 20;
    assert(enemy_apply_damage(5) == 1);
    assert(death_active() == 0 && finished == 1);
    finished = 0;
    cups_awarded = 0;
    death_reset();
    enemy->hp = 1;
    death_punch_context = 1;
    assert(enemy_apply_damage(5) == 1);
    death_punch_context = 0;
    assert(death_actor == DEATH_ACTOR_BOSS && death_role == DEATH_ROLE_KILLER);
    run_death_sequence();
    assert(death_active() == 0 && finished == 1);
    game_state = ST_SOLO;

    /* online victim role: a remote ordinary punch lands the finishing strike on
     * the local player, while non-punch remote damage finishes immediately. */
    game_state = ST_ONLINE;
    finished = 0;
    cups_awarded = 0;
    death_reset();
    stub_net_slot = 0;
    stub_online[1] = 1;
    stub_ralive[1] = 1;
    arr_set(remotes, 1 * remote_fields, 1);
    arr_set(remotes, 1 * remote_fields + 1, 260);
    arr_set(remotes, 1 * remote_fields + 2, 200);
    arr_set(remotes, 1 * remote_fields + 3, pi);
    arr_set(remotes, 1 * remote_fields + 5, 1);
    arr_set(remotes, 1 * remote_fields + 10, CLASS_AZUM);
    arr_set(remotes, 1 * remote_fields + 11, SKIN_ZOMBIE);
    player->x = 200;
    player->y = 200;
    player->hp = 1;
    assert(take_damage(5) == 1);
    assert(death_active() == 0 && finished == 2);
    finished = 0;
    cups_awarded = 0;
    death_reset();
    player->hp = 1;
    death_punch_context = 1;
    death_punch_remote_slot = 1;
    assert(take_damage(5) == 1);
    death_punch_context = 0;
    death_punch_remote_slot = -1;
    assert(death_actor == DEATH_ACTOR_PLAYER && death_role == DEATH_ROLE_VICTIM);
    assert(death_killer == DEATH_KILLER_REMOTE && death_killer_index == 1);
    assert(death_zombie_finisher == 1);
    run_death_sequence();
    assert(death_active() == 0 && finished == 2);

    /* online killer role: the last remote fighter falls over before the
     * local player is declared the winner. */
    finished = 0;
    cups_awarded = 0;
    death_reset();
    arr_set(remotes, 1 * remote_fields + 5, 0);
    death_begin_remote(1);
    assert(death_actor == DEATH_ACTOR_REMOTE && death_role == DEATH_ROLE_KILLER);
    assert(death_killer == DEATH_KILLER_LOCAL && death_victim_index == 1);
    assert(death_remote_dying(1) == 1 && death_remote_dying(0) == 0);
    run_death_sequence();
    assert(death_active() == 0 && finished == 1);

    stub_net_slot = saved_slot;
    stub_online[1] = saved_online1;
    stub_ralive[1] = saved_alive1;
    game_state = saved_state;
    finished = saved_finished;
    dt = saved_dt;
    player_class = saved_class;
    enemy_class = saved_eclass;
    azum_skin = saved_azum_skin;
    player->hp = saved_php;
    player->max_hp = saved_pmax;
    player->x = saved_px;
    player->y = saved_py;
    player->angle = saved_pa;
    enemy->hp = saved_ehp;
    enemy->max_hp = saved_emax;
    enemy->x = saved_ex;
    enemy->y = saved_ey;
    enemy->angle = saved_ea;
    death_reset();
    puts("death animation: one shared state for player, enemy, boss and both online roles");
}

/* a solo cube must turn a valid close-range pursuit into a real hit. */
static void test_solo_enemy_attack(void) {
    double saved_state = game_state, saved_finished = finished, saved_dt = dt;
    double saved_player_class = player_class, saved_enemy_class = enemy_class, saved_enemy_level = enemy_level;
    double saved_php = player->hp, saved_pmax = player->max_hp, saved_px = player->x, saved_py = player->y,
           saved_pa = player->angle;
    double saved_ehp = enemy->hp, saved_emax = enemy->max_hp, saved_ex = enemy->x, saved_ey = enemy->y,
           saved_ea = enemy->angle, saved_estate = enemy->state, saved_estate_t = enemy->state_time,
           saved_ehit = enemy->hit, saved_efreeze = enemy->freeze, saved_estun = enemy->stun;
    double saved_player_block = player_block, saved_revival = revive_prot,
           saved_event = event_mode, saved_god = cheat_god;

    game_state = ST_SOLO;
    finished = 0;
    dt = 0.01;
    event_mode = 0;
    cheat_god = 0;
    player_class = CLASS_ORDINARY;
    player->x = 200;
    player->y = 200;
    player->angle = 0;
    player->max_hp = 20;
    player->hp = 20;
    player_block = 0;
    revive_prot = 0;
    enemy_class = CLASS_ORDINARY;
    enemy_level = 0;
    enemy->x = 130;
    enemy->y = 200;
    enemy->angle = pi;
    enemy->state = 0;
    enemy->state_time = 0;
    enemy->hit = 0;
    enemy->freeze = 0;
    enemy->stun = 0;

    assert(enemy_can_hit_player() == 1);
    double attack_start_angle = enemy->angle;
    assert(start_enemy_attack() == 1 && enemy->state == 5);
    assert(enemy->angle == attack_start_angle && enemy->hit == 0 && player->hp == 20);
    update_enemy();
    assert(enemy->angle != attack_start_angle && enemy->state == 5 && enemy->hit == 0 && player->hp == 20);
    int windup_frames = 0;
    while (enemy->state == 5 && windup_frames < 100) {
        update_enemy();
        windup_frames++;
    }
    assert(windup_frames < 100 && enemy->state == 2 && player->hp == 20);
    update_enemy();
    assert(enemy->hit == 1 && player->hp < 20);

    game_state = saved_state;
    finished = saved_finished;
    dt = saved_dt;
    player_class = saved_player_class;
    enemy_class = saved_enemy_class;
    enemy_level = saved_enemy_level;
    player->hp = saved_php;
    player->max_hp = saved_pmax;
    player->x = saved_px;
    player->y = saved_py;
    player->angle = saved_pa;
    enemy->hp = saved_ehp;
    enemy->max_hp = saved_emax;
    enemy->x = saved_ex;
    enemy->y = saved_ey;
    enemy->angle = saved_ea;
    enemy->state = saved_estate;
    enemy->state_time = saved_estate_t;
    enemy->hit = saved_ehit;
    enemy->freeze = saved_efreeze;
    enemy->stun = saved_estun;
    player_block = saved_player_block;
    revive_prot = saved_revival;
    event_mode = saved_event;
    cheat_god = saved_god;
    puts("solo enemy: a valid punch range now starts and lands an attack");
}

/* the smarter bot changes decisions, never combat strength: it observes a
 * punch for a human reaction interval, commits to the safest escape route,
 * changes spacing with context, leads projectiles, and cancels a stale swing. */
static void test_enemy_tactical_ai(void) {
    Player saved_player = *player;
    Enemy saved_enemy = *enemy;
    Punch saved_punch = *punch;
    Gift saved_gift = *gift;
    Gift saved_enemy_gift = *enemy_gift;
    UltBall saved_enemy_ball = enemy_ball;
    IceBlock saved_ice[ICE_MAX];
    memcpy(saved_ice, ice_blocks, sizeof(saved_ice));
    double saved_ice_spawn_cd = ice_spawn_cd;
    double saved_state = game_state, saved_finished = finished, saved_dt = dt;
    double saved_player_class = player_class, saved_enemy_class = enemy_class, saved_enemy_level = enemy_level;
    double saved_punch_left = punch_left, saved_punch_cd = punch_cd;
    double saved_player_stun = player_stun, saved_player_freeze = player_freeze;
    double saved_player_slow = player_santa_slow, saved_revive = revive_prot;
    double saved_quick_t = enemy_quick_dash_t, saved_quick_cd = enemy_quick_dash_cd;
    double saved_super_cd = enemy_super_cd, saved_xmas_cd = enemy_xmas_cd;
    double saved_dash_active = dash_active, saved_astra_parry = astra_parry_t;
    double saved_codecracker_t = codecracker_super_t;

    game_state = ST_SOLO;
    finished = 0;
    dt = 0.02;
    player_class = CLASS_ORDINARY;
    enemy_class = CLASS_ORDINARY;
    enemy_level = 0;
    player->size = 25 * player_scale;
    enemy->size = 25 * enemy_scale;
    player->hp = player->max_hp = 20;
    enemy->hp = enemy->max_hp = 20;
    player_stun = 0;
    player_freeze = 0;
    player_santa_slow = 0;
    revive_prot = 0;
    dash_active = 0;
    astra_parry_t = 0;
    codecracker_super_t = 0;
    gift->active = 0;
    enemy_gift->active = 0;
    enemy_ball.active = 0;
    enemy_quick_dash_t = 0;
    enemy_quick_dash_cd = 999;
    enemy_super_cd = 999;
    enemy_xmas_cd = 999;
    ice_reset();

    /* raw balance values are intentionally untouched. */
    assert(fabs(bot_speed - 190.0) < 1e-9 && fabs(bot_dodge_speed - 305.0) < 1e-9);
    assert(fabs(enemy_cooldown_min - 0.42) < 1e-9 && fabs(enemy_cooldown_max - 0.62) < 1e-9);
    assert(fabs(enemy_punch_reach - 82.0) < 1e-9 && fabs(enemy_punch_width - 82.0) < 1e-9);

    /* route scoring chooses open arena space instead of dodging into the top wall. */
    player->x = 220;
    player->y = enemy->size + 8;
    player->angle = 0;
    enemy->x = 380;
    enemy->y = enemy->size + 8;
    enemy->dodge_x = 0;
    enemy->dodge_y = 0;
    double edx = 0, edy = 0;
    enemy_pick_evade_dir(1, 0, &edx, &edy);
    assert(edy > 0.25 && fabs(sqrt(edx * edx + edy * edy) - 1.0) < 1e-9);

    /* a fresh ordinary punch is not read on frame one.  once the sampled
     * reaction interval passes, the same threat produces a committed dodge. */
    player->x = 300;
    player->y = 300;
    player->angle = 0;
    enemy->x = 380;
    enemy->y = 300;
    enemy->state = 0;
    enemy->cooldown = 0;
    enemy->plan_time = 0;
    enemy->player_attack_seen = 0;
    enemy->attack_pressure = 0;
    punch->active = 1;
    punch_left = punch_time;
    punch_cd = punch_cooldown;
    enemy_tactics_tick(80, punch_forward_offset + enemy_punch_reach + player_half());
    assert(enemy->player_attack_seen == 1 && enemy->player_attack_age == 0);
    assert(enemy_observed_punch_threat() == 0);
    enemy->player_attack_age = enemy->react + 0.01;
    assert(enemy_observed_punch_threat() == 1);
    enemy_begin_dodge(cos(player->angle), sin(player->angle));
    assert(enemy->state == 4 && enemy->state_time == DODGE_TIME);
    assert(fabs(sqrt(enemy->dodge_x * enemy->dodge_x + enemy->dodge_y * enemy->dodge_y) - 1.0) < 1e-9);

    /* tactical intent closes on a disabled player and resets while the bot's
     * own punch is cooling down at dangerous range. */
    punch->active = 0;
    punch_left = 0;
    punch_cd = 0;
    enemy->player_attack_seen = 0;
    enemy->attack_pressure = 0;
    enemy->plan_time = 0;
    enemy->cooldown = 1;
    player_stun = 0;
    enemy->pvx = 0;
    enemy->pvy = 0;
    enemy_tactics_tick(90, 137);
    assert(enemy->plan == ENEMY_PLAN_RESET && enemy_tactical_distance(137) > 137);
    enemy->plan_time = 0;
    player_stun = 0.5;
    enemy_tactics_tick(90, 137);
    assert(enemy->plan == ENEMY_PLAN_PRESSURE && enemy_tactical_distance(137) < 137);
    player_stun = 0;

    /* moving out during the readable windup cancels an obsolete punch rather
     * than letting the bot knowingly attack empty space. */
    player->x = 370;
    player->y = 300;
    player->angle = pi;
    enemy->x = 300;
    enemy->y = 300;
    enemy->angle = 0;
    enemy->state = 0;
    enemy->cooldown = 0;
    enemy->think = 0;
    enemy->seen = 0;
    enemy->aim_err = 0;
    assert(start_enemy_attack() == 1 && enemy->state == 5);
    player->y = 620;
    enemy->state_time = dt * 0.5;
    update_enemy();
    assert(enemy->state == 0 && enemy->hit == 0);

    /* ebuc's projectile leads observed lateral movement without changing its speed. */
    player->x = 600;
    player->y = 300;
    enemy->x = 250;
    enemy->y = 300;
    enemy->pvx = 0;
    enemy->pvy = 120;
    enemy_ball.active = 0;
    enemy_ball_fire();
    assert(enemy_ball.active == 1 && enemy_ball.vy > 0);
    assert(fabs(sqrt(enemy_ball.vx * enemy_ball.vx + enemy_ball.vy * enemy_ball.vy) - BALL_SPEED) < 1e-6);

    *player = saved_player;
    *enemy = saved_enemy;
    *punch = saved_punch;
    *gift = saved_gift;
    *enemy_gift = saved_enemy_gift;
    enemy_ball = saved_enemy_ball;
    memcpy(ice_blocks, saved_ice, sizeof(saved_ice));
    ice_spawn_cd = saved_ice_spawn_cd;
    game_state = saved_state;
    finished = saved_finished;
    dt = saved_dt;
    player_class = saved_player_class;
    enemy_class = saved_enemy_class;
    enemy_level = saved_enemy_level;
    punch_left = saved_punch_left;
    punch_cd = saved_punch_cd;
    player_stun = saved_player_stun;
    player_freeze = saved_player_freeze;
    player_santa_slow = saved_player_slow;
    revive_prot = saved_revive;
    enemy_quick_dash_t = saved_quick_t;
    enemy_quick_dash_cd = saved_quick_cd;
    enemy_super_cd = saved_super_cd;
    enemy_xmas_cd = saved_xmas_cd;
    dash_active = saved_dash_active;
    astra_parry_t = saved_astra_parry;
    codecracker_super_t = saved_codecracker_t;
    puts("solo enemy tactics: fair reaction, safe dodge, spacing, attack abort and projectile lead OK");
}

/* new-class solo bots use their own ability state rather than the retired
 * generic guard.  codecracker's overclock must pick up speed/contact damage
 * without sharing the local player's timer. */
static void test_enemy_class_abilities(void) {
    double saved_state = game_state, saved_finished = finished, saved_dt = dt;
    double saved_class = enemy_class, saved_skin = enemy_skin, saved_level = enemy_level;
    double saved_cd = enemy_super_cd, saved_cc_t = enemy_codecracker_t, saved_cc_touch = enemy_codecracker_touch_cd;
    double saved_php = player->hp, saved_pmax = player->max_hp, saved_px = player->x, saved_py = player->y;
    double saved_player_block = player_block, saved_revival = revive_prot;
    double saved_ehp = enemy->hp, saved_emax = enemy->max_hp, saved_ex = enemy->x, saved_ey = enemy->y;
    double saved_enemy_state = enemy->state, saved_enemy_state_t = enemy->state_time;
    double saved_quick_t = enemy_quick_dash_t, saved_quick_cd = enemy_quick_dash_cd;
    double saved_quick_dx = enemy_quick_dash_dx, saved_quick_dy = enemy_quick_dash_dy;
    double saved_dash_active = dash_active, saved_dash_x0 = dash_x0, saved_dash_y0 = dash_y0;
    double saved_dash_dx = dash_dx, saved_dash_dy = dash_dy, saved_dash_travel = dash_travel;
    double saved_azum = enemy_class_azum_chance, saved_ebuc = enemy_class_ebuc_chance;
    double saved_santa = enemy_class_santa_chance, saved_astra = enemy_class_astra_chance;
    double saved_codecracker = enemy_class_codecracker_chance;

    game_state = ST_SOLO;
    finished = 0;
    enemy_class_azum_chance = 0;
    enemy_class_ebuc_chance = 0;
    enemy_class_santa_chance = 0;
    enemy_class_astra_chance = 0;
    enemy_class_codecracker_chance = 100;
    enemy_pick_random_class();
    assert(enemy_class == CLASS_CODECRACKER && enemy_skin == SKIN_NORMAL);
    assert(enemy->max_hp == enemy_codecracker_hp && enemy->hp == enemy_codecracker_hp);

    player->x = 300;
    player->y = 300;
    player->max_hp = player->hp = 20;
    player_block = 0;
    revive_prot = 0;
    enemy->x = 305;
    enemy->y = 300;
    enemy->state = 0;
    enemy->state_time = 0;
    enemy->max_hp = enemy->hp = 12;
    enemy_level = 0;
    enemy_super_cd = 0;
    enemy_codecracker_t = 0;
    enemy_codecracker_touch_cd = 0;
    enemy_tick_class_abilities();
    assert(enemy_codecracker_overclock_active() == 1 && enemy_codecracker_t == enemy_codecracker_super_time);
    double hp_before_bite = player->hp;
    enemy->hp = 10;
    dt = 0.01;
    enemy_codecracker_tick();
    assert(player->hp < hp_before_bite && enemy->hp > 10 && enemy_codecracker_touch_cd > 0);
    assert(enemy_codecracker_overclock_active() == 1);

    /* every bot class can quick-dash out of a player azum dash path. */
    enemy->x = 305;
    enemy->y = 300;
    enemy->state = 0;
    enemy->stun = 0;
    enemy_quick_dash_t = 0;
    enemy_quick_dash_cd = 0;
    dash_active = 1;
    dash_x0 = 200;
    dash_y0 = 300;
    dash_dx = 1;
    dash_dy = 0;
    dash_travel = 110;
    assert(enemy_tick_class_abilities() == 1);
    assert(enemy_quick_dash_t == quick_dash_time && enemy_quick_dash_cd == quick_dash_cd_time);
    double bot_x_before_dash_step = enemy->x, bot_y_before_dash_step = enemy->y;
    assert(enemy_tick_class_abilities() == 1);
    assert(enemy->x != bot_x_before_dash_step || enemy->y != bot_y_before_dash_step);

    enemy_class_azum_chance = saved_azum;
    enemy_class_ebuc_chance = saved_ebuc;
    enemy_class_santa_chance = saved_santa;
    enemy_class_astra_chance = saved_astra;
    enemy_class_codecracker_chance = saved_codecracker;
    game_state = saved_state;
    finished = saved_finished;
    dt = saved_dt;
    enemy_class = saved_class;
    enemy_skin = saved_skin;
    enemy_level = saved_level;
    enemy_super_cd = saved_cd;
    enemy_codecracker_t = saved_cc_t;
    enemy_codecracker_touch_cd = saved_cc_touch;
    player->hp = saved_php;
    player->max_hp = saved_pmax;
    player->x = saved_px;
    player->y = saved_py;
    player_block = saved_player_block;
    revive_prot = saved_revival;
    enemy->hp = saved_ehp;
    enemy->max_hp = saved_emax;
    enemy->x = saved_ex;
    enemy->y = saved_ey;
    enemy_quick_dash_t = saved_quick_t;
    enemy_quick_dash_cd = saved_quick_cd;
    enemy_quick_dash_dx = saved_quick_dx;
    enemy_quick_dash_dy = saved_quick_dy;
    dash_active = saved_dash_active;
    dash_x0 = saved_dash_x0;
    dash_y0 = saved_dash_y0;
    dash_dx = saved_dash_dx;
    dash_dy = saved_dash_dy;
    dash_travel = saved_dash_travel;
    enemy->state = saved_enemy_state;
    enemy->state_time = saved_enemy_state_t;
    puts("solo classes: generic bot guard removed; CodeCracker overclock bites independently");
}

static void test_battle_hud_exit(void) {
    double phase = ui_button_phase;
    double elapsed = ui_button_t;
    ui_button_phase = 2;
    ui_button_t = ui_button_out_time * 0.5;
    /* button presses and screen changes retain fixed control geometry. only
     * the backdrop curtain marks navigation. */
    assert(ui_battle_control_x(123.0) == 123.0);
    assert(ui_battle_control_x(atk_x) == atk_x);
    assert(ui_battle_controls_scale() == 1);
    adm_reset_log();
    draw_battle_hud_bar(20, 20, 100, 20, 10, 10, 0x7ED321, 0);
    assert(adm_rr_n > 0 && fabs(adm_rr_x - 20) < 0.001 && fabs(adm_rr_w - 100) < 0.001);
    assert((adm_rr_colors[0] >> 24) == 0xDD);
    /* ordinary menus no longer leave to the right either. */
    assert(ui_button_draw_x(menu_x(), menu_row(0)) == menu_x());
    assert(ui_button_draw_x(lobby_label_x(100), lobby_title_y()) == lobby_label_x(100));
    ui_button_phase = phase;
    ui_button_t = elapsed;
    puts("battle exit: HUD remains in place under the fade-to-black curtain");
}

static void test_sliding_content_battle_fades_and_arm_pose(void) {
    double saved_phase = ui_button_phase, saved_time = ui_button_t, saved_finished = finished;
    double saved_state = game_state, saved_theme = new_theme, saved_left = punch_left, saved_time_left = punch_time;
    double saved_blend = blend_t[0], saved_prev = prev_look[0], saved_acct_open = acct_open;
    double saved_docs_open = docs_open, saved_docs_page = docs_page, saved_docs_ask = docs_ask;
    double saved_login_local = login_local_mode, saved_login_field = login_field, saved_login_consent = login_consent;
    double title_x, helpy_x, card_x, greet_x;

    /* battle controls and back keep their positions, dimensions and opacity
     * through a transition; the separate curtain handles the screen swap. */
    ui_button_phase = 2;
    ui_button_t = ui_button_out_time * 0.5;
    finished = 0;
    assert(ui_battle_controls_alpha() == 1);
    assert((ui_alpha_color(0x00112233u, ui_battle_controls_alpha()) >> 24) == 255);
    adm_reset_log();
    draw_battle_back();
    assert(stub_gradient_n == 1 && fabs(stub_gradient_x - battle_back_x()) < 0.001 &&
           fabs(stub_gradient_y - battle_back_y()) < 0.001);
    assert((stub_gradient_color >> 24) == 255);

    /* lobby art and buttons stay in their resting layout. */
    game_state = ST_LOBBY;
    new_theme = 1;
    helpy_npc_tex_ok = 1;
    ui_button_phase = 0;
    title_x = lobby_label_x(text_ink_width("Cubic Battle 4"));
    helpy_x = 20;
    card_x = classes_card_x(0);
    greet_x = lobby_label_x(text_ink_width("Cubic Battle 4") * 0.7);
    ui_button_phase = 2;
    ui_button_t = ui_button_out_time * 0.5;
    text_watch("Cubic Battle 4");
    draw_lobby();
    assert(stub_watch_hit == 1 && fabs(stub_watch_x - title_x) < 0.001);
    assert(last_ground && strcmp(last_ground, HELPY_NPC_TEX) == 0 && fabs(last_tex_x - helpy_x) < 0.001);
    assert(ui_button_draw_x(card_x, classes_top()) == card_x &&
           ui_button_draw_x(greet_x, 60) == greet_x);
    /* the select/buy control retains its full resting bounds. */
    adm_reset_log();
    draw_class_card(0);
    assert(stub_gradient_n == 1 && fabs(stub_gradient_x - (card_x + class_pick_inset())) < 0.001);
    text_watch("");

    /* account remains stationary whenever the player explicitly opens it. */
    acct_open = ACCT_MENU;
    adm_reset_log();
    text_watch(tr_acct_title());
    draw_account();
    assert(stub_gradient_n >= 7);
    double account_draw_x = acct_x() + acct_content_offset();
    assert(acct_content_offset() == 0);
    assert(fabs(stub_gradient_xs[0] - (screen_w - btn_w) / 2) < 0.001);
    for (int row = 0; row < 6; row++) {
        assert(fabs(stub_gradient_xs[row + 1] - account_draw_x) < 0.001);
        assert(fabs(stub_gradient_xs[row + 1] - acct_x()) < 0.001);
    }
    assert(stub_watch_hit == 1 && stub_watch_x <= (screen_w - text_ink_width(tr_acct_title()) * 0.8) / 2);
    text_watch("");

    /* legal information also preserves its logical layout during navigation. */
    docs_open = 1;
    docs_page = 1;
    docs_ask = 0;
    adm_reset_log();
    draw_docs();
    assert(stub_gradient_n == 3);
    assert(fabs(stub_gradient_xs[0] - docs_draw_x((screen_w - btn_w) / 2)) < 0.001);
    assert(fabs(stub_gradient_xs[1] - docs_draw_x(docs_prev_x())) < 0.001);
    assert(fabs(stub_gradient_xs[2] - docs_draw_x(docs_next_x())) < 0.001);
    assert(docs_content_offset() == 0);

    /* login fields, consent and every action remain in their layout too. */
    game_state = ST_LOGIN;
    login_local_mode = 0;
    login_field = 0;
    login_consent = 1;
    adm_reset_log();
    text_watch(tr_nick());
    draw_login();
    assert(stub_watch_hit == 1 && stub_watch_x > login_x());
    assert(fabs(adm_rr_x - login_draw_x(login_x())) < 0.001);
    assert(stub_gradient_n >= 4);
    assert(fabs(stub_gradient_xs[0] - login_draw_x(login_btn_x())) < 0.001);
    assert(fabs(stub_gradient_xs[1] - login_draw_x(login_mode_x())) < 0.001);
    assert(fabs(stub_gradient_xs[2] - login_draw_x(center_x(login_more_w()))) < 0.001);
    assert(fabs(stub_gradient_xs[3] - login_draw_x((screen_w - btn_w) / 2)) < 0.001);
    assert(login_content_offset() == 0);
    text_watch("");

    /* achievement cards, their clip and scrollbar keep one fixed column. */
    game_state = ST_ACHIEVEMENTS;
    ach_open();
    ui_button_phase = 0;
    ui_button_t = 0;
    const char *ach_title = achievement_title(ach_visible_item(0));
    adm_reset_log();
    text_watch(ach_title);
    draw_achievements();
    assert(stub_watch_hit == 1 && stub_gradient_n > 1); /* cards + back */
    double still_achievement_x = stub_watch_x;
    ui_button_phase = 2;
    ui_button_t = ui_button_out_time * 0.5;
    adm_reset_log();
    text_watch(ach_title);
    draw_achievements();
    assert(stub_watch_hit == 1 && stub_gradient_n > 1 && fabs(stub_watch_x - still_achievement_x) < 0.001 &&
           ach_draw_x() == ach_x());
    text_watch("");

    /* a hit uses the complete legacy punch image; it no longer slices and
     * translates the idle sprite's right arm. */
    blend_t[0] = 0;
    prev_look[0] = LOOK_NONE;
    punch_time = 0.30;
    punch_left = punch_time * 0.5;
    arr_set(fighter_swings, FLOOK_ME, 1);
    assert(player_punching_now() == 1 && player_visual_punching() == 1);
    fighter_fade_n = 0;
    fighter_region_n = 0;
    draw_fighter_body(120, 90, 0, LOOK_ORDINARY, fighter_pose_of(FLOOK_ME, player_visual_punching()), 1);
    assert(fighter_fade_n == 0 && fighter_region_n == 0);
    assert(last_ground && strcmp(last_ground, PUNCH_TEX) == 0);

    ui_button_phase = saved_phase;
    ui_button_t = saved_time;
    finished = saved_finished;
    game_state = saved_state;
    new_theme = saved_theme;
    punch_left = saved_left;
    punch_time = saved_time_left;
    blend_t[0] = saved_blend;
    prev_look[0] = saved_prev;
    acct_open = saved_acct_open;
    docs_open = saved_docs_open;
    docs_page = saved_docs_page;
    docs_ask = saved_docs_ask;
    login_local_mode = saved_login_local;
    login_field = saved_login_field;
    login_consent = saved_login_consent;
    puts("transitions: controls keep full-size bounds, achievement cards use gradients, legacy punch sprite OK");
}

static void test_fighter_punch_sprites(void) {
    const double looks[] = {LOOK_ORDINARY, LOOK_GOLD, LOOK_AZUM, LOOK_ZOMBIE, LOOK_SANTA,
                            LOOK_SANTA_ARCTIC, LOOK_EBUC, LOOK_ELF, LOOK_ASTRA_BASE, LOOK_ASTRA};
    double saved_blend = blend_t[0], saved_prev = prev_look[0];
    int i;

    blend_t[0] = 0;
    prev_look[0] = LOOK_NONE;
    for (i = 0; i < (int)(sizeof(looks) / sizeof(looks[0])); i++) {
        const char *punch = look_punch_tex(looks[i]);
        fighter_fade_n = 0;
        fighter_region_n = 0;
        draw_fighter_body(120, 90, 0, looks[i], 1, 1);
        assert(fighter_fade_n == 0 && fighter_region_n == 0);
        assert(last_ground && strcmp(last_ground, punch) == 0);
    }
    blend_t[0] = saved_blend;
    prev_look[0] = saved_prev;
    puts("fighter sprites: every class and skin uses its legacy punch PNG");
}

static void test_overlay_transitions(void) {
    game_reset();
    screen_w = 1280;
    screen_h = 720;
    stub_login_status = 2;
    snprintf(stub_login_nick, sizeof(stub_login_nick), "%s", "tester");
    warn_open = 0;
    studio_open = 0;
    /* the account stays behind the curtain, including opening from lobby. */
    logic_touch(menu_x() + menu_btn_w() / 2, menu_row(3) + btn_h / 2, 0, 90);
    assert(t_dir == 0 && acct_open == 0);
    logic_touch(menu_x() + menu_btn_w() / 2, menu_row(3) + btn_h / 2, 1, 90);
    assert(t_dir == 1 && acct_open == 0);
    finish_transition();
    assert(acct_open == ACCT_MENU);
    logic_touch(acct_x() + acct_w() / 2, acct_menu_y(0) + btn_h / 2, 0, 91);
    assert(t_dir == 0 && acct_open == ACCT_MENU);
    double generation = ui_nav_gen;
    logic_draw();
    update_button_press();
    press_overlay = 3;
    /* the finger is still down: the button keeps its dark face. */
    assert(button_press_k(acct_x(), acct_menu_y(0), acct_w(), btn_h) > 0);
    press_overlay = 0;
    assert(ui_nav_gen == generation);
    logic_touch(acct_x() + acct_w() / 2, acct_menu_y(0) + btn_h / 2, 1, 91);
    assert(t_dir == 1 && acct_open == ACCT_MENU);
    /* a second tap or back cannot overwrite a pending navigation action. */
    assert(logic_back() == 1 && acct_open == ACCT_MENU);
    logic_touch(acct_x() + acct_w() / 2, acct_menu_y(3) + btn_h / 2, 0, 92);
    assert(acct_open == ACCT_MENU && t_dir == 1);
    logic_touch(acct_x() + acct_w() / 2, acct_menu_y(3) + btn_h / 2, 1, 92);
    assert(acct_open == ACCT_MENU && t_dir == 1);
    assert_curtain_on_top();
    finish_transition();
    assert(acct_open == ACCT_PASS);
    assert(logic_back() == 1 && acct_open == ACCT_PASS);
    finish_transition();
    assert(acct_open == ACCT_MENU);
    logic_touch(acct_x() + acct_w() / 2, acct_menu_y(3) + btn_h / 2, 0, 93);
    assert(acct_open == ACCT_MENU && t_dir == 0);
    logic_touch(acct_x() + acct_w() / 2, acct_menu_y(3) + btn_h / 2, 1, 93);
    assert(acct_open == ACCT_MENU && t_dir == 1);
    finish_transition();
    assert(acct_open == ACCT_DELETE);
    assert(logic_back() == 1);
    finish_transition();
    /* switch-account used to hide the old window before any fade. */
    logic_touch(acct_x() + acct_w() / 2, acct_menu_y(1) + btn_h / 2, 0, 94);
    assert(acct_open == ACCT_MENU && t_dir == 0);
    logic_touch(acct_x() + acct_w() / 2, acct_menu_y(1) + btn_h / 2, 1, 94);
    assert(acct_open == ACCT_MENU && t_dir == 1);
    assert_curtain_on_top();
    finish_transition();
    assert(acct_open == 0 && game_state == ST_LOGIN);
    /* opening, paging and closing documents share that very same curtain. */
    docs_transition(0, 0);
    assert(docs_open == 0 && t_dir == 1);
    finish_transition();
    assert(docs_open == 1 && game_state == ST_LOGIN);
    touch_docs(docs_next_x() + docs_nav_w() / 2, docs_row_y() + btn_h / 2, 0, 95);
    assert(docs_page == 0 && t_dir == 0);
    touch_docs(docs_next_x() + docs_nav_w() / 2, docs_row_y() + btn_h / 2, 1, 95);
    assert(docs_page == 0 && t_dir == 1);
    assert_curtain_on_top();
    finish_transition();
    assert(docs_page == 1);
    touch_docs(docs_prev_x() + docs_nav_w() / 2, docs_row_y() + btn_h / 2, 0, 96);
    assert(t_dir == 0);
    touch_docs(docs_prev_x() + docs_nav_w() / 2, docs_row_y() + btn_h / 2, 1, 96);
    finish_transition();
    assert(docs_page == 0);
    assert(logic_back() == 1 && docs_open == 1);
    finish_transition();
    assert(docs_open == 0 && game_state == ST_LOGIN);
    /* a covered documents button may not claim an account's press. */
    docs_show(0, 0);
    acct_show(ACCT_MENU);
    press_points_clear();
    press_points_add(acct_x() + acct_w() / 2, acct_menu_y(0) + btn_h / 2, 7);
    press_overlay = 2;
    assert(button_press_k(acct_x(), acct_menu_y(0), acct_w(), btn_h) == 0);
    /* the finger is still waiting: the covered button took nothing. */
    assert(press_point_n == 1);
    press_overlay = 3;
    (void)button_press_k(acct_x(), acct_menu_y(0), acct_w(), btn_h);
    assert(press_point_n == 0 && press_phase[0] == 1);
    press_overlay = 0;
    press_points_clear();
    acct_close();
    docs_close();
    /* reset must discard callbacks as well as the transition clock. */
    docs_transition(0, 0);
    assert(t_action != NULL);
    game_reset();
    assert(t_action == NULL && t_dir == 0);
    puts("navigation: deferred overlays, outgoing press, topmost curtain and input lock OK");
}

/* --- pressed-face helpers ------------------------------------------------ */
#define PRESS_COLOR_MAX 32768
static uint32_t press_colors[PRESS_COLOR_MAX];
static int press_color_n;

/* collect every colour a screen paints while it is drawn. */
static void press_collect(void (*fn)(void)) {
    press_color_n = 0;
    adm_reset_log();
    fn();
    for (int i = 0; i < adm_color_n && press_color_n < PRESS_COLOR_MAX; i++) {
        press_colors[press_color_n++] = adm_colors[i];
    }
    for (int i = 0; i < stub_gradient_n && press_color_n < PRESS_COLOR_MAX; i++) {
        press_colors[press_color_n++] = stub_gradient_colors[i];
    }
}

/* was this exact colour painted? */
static int press_has(uint32_t c) {
    for (int i = 0; i < press_color_n; i++) {
        if ((press_colors[i] & 0xFFFFFFu) == (c & 0xFFFFFFu)) {
            return 1;
        }
    }
    return 0;
}

/* put a finger on a control and draw the screen again. */
static void press_hold_at(void (*fn)(void), double x, double y, double id) {
    press_points_clear();
    press_pulses_clear();
    press_points_add(x, y, id);
    press_collect(fn);
}

/* the new year pass keeps its next tier in a plain grey box and shows
 * firebase-locked tiers without an overlay, using only the ??? label. */
static void test_battle_pass_grey_gifts(void) {
    double saved_claimed = bp_claimed;
    double saved_xp = bp_xp;
    double saved_scroll = bp_scroll;
    double saved_xmas = stub_christmas, saved_tier = stub_bp_tier;
    uint32_t face;
    int r, g, b;

    stub_christmas = 1;
    stub_bp_tier = 3;
    bp_claimed = 0;
    bp_xp = 0;
    bp_scroll = 0;

    /* the next tier: one grey plate, all three channels equal, no violet. */
    adm_reset_log();
    bp_draw_card(1);
    assert(adm_rr_n == 1);
    face = adm_rr_colors[0];
    r = (face >> 16) & 0xFF;
    g = (face >> 8) & 0xFF;
    b = face & 0xFF;
    assert(r == g && g == b);
    assert(face != 0xC0423158u);

    /* later tiers stay hidden until the previous tier is claimed, regardless
     * of the remote chapter setting: no fog overlay or locked label, only ???. */
    stub_bp_tier = 1;
    adm_reset_log();
    bp_draw_card(6);
    assert(adm_rr_n == 1);
    face = adm_rr_colors[0];
    assert(((face >> 16) & 0xFF) <= 20 && ((face >> 8) & 0xFF) <= 24 &&
           (face & 0xFF) <= 38); /* about 50% darker than the original locked face */
    assert(adm_has_rgb(0x888888u) == 1 && adm_has_rgb(0xFFD45Au) == 0);
    assert(adm_has_text("???") == 1);
    assert(adm_has_text("LOCKED") == 0);
    assert(adm_has_text(language == 1 ? "Заблокировано" : "Locked") == 0);

    /* without the remote event flag, unclaimed tiers stay hidden behind ???;
     * once the event flag is on and xp/cost are met, tier 1 is claim-ready. */
    stub_christmas = 0;
    bp_xp = bp_xp_req(1);
    adm_reset_log();
    bp_draw_card(1);
    assert(adm_has_text("???") == 1 && adm_has_rgb(0xFFD45Au) == 0);

    double saved_cups_bp = cups;
    cups = 100;
    stub_christmas = 1;
    adm_reset_log();
    bp_draw_card(1);
    assert(adm_has_text(bp_reward_text(1)) == 1 && adm_has_text("???") == 0);
    assert(adm_has_rgb(0xFFD45Au) == 1);
    cups = saved_cups_bp;

    /* reveal the immediate next reward, but hide later-tier details behind ???. */
    stub_christmas = 1;
    bp_xp = 0;
    stub_bp_tier = 3;
    adm_reset_log();
    bp_draw_card(1);
    assert(adm_has_text(bp_reward_text(1)) == 1 && adm_has_text("???") == 0);
    adm_reset_log();
    bp_draw_card(2);
    assert(adm_has_text("???") == 1 && adm_has_text("Needs") == 0);

    /* a claimed tier still wears its green plate and its own marker. */
    bp_claimed = 3;
    adm_reset_log();
    bp_draw_card(2);
    assert(adm_rr_n == 2);

    bp_claimed = saved_claimed;
    bp_xp = saved_xp;
    bp_scroll = saved_scroll;
    stub_christmas = saved_xmas;
    stub_bp_tier = saved_tier;
    puts("battle pass: grey next tier, no placeholder shapes on locked tiers");
}

/* menu controls show their pressed face while the finger rests on them. a
 * button that opens a screen fades out with it, so the pressed face has to be
 * there from the first frame; combat pads instead keep stable action colours. */
static void test_button_press_feedback(void) {
    double saved_state = game_state;
    double saved_ground = ground_won;
    double saved_warn = warn_open;
    double saved_warn_a = warn_a;
    uint32_t purple_pressed = (uint32_t)blend_color(ui_purple, RGB(255,255,255), 0.05);

    /* the modes and settings rows, and the lobby play row, are plain purple
     * buttons: they darken as soon as the finger lands on them. */
    game_state = ST_MODES;
    press_points_clear();
    press_pulses_clear();
    press_collect(draw_modes);
    assert(press_has((uint32_t)ui_purple));
    press_hold_at(draw_modes, menu_x() + menu_btn_w() / 2, modes_row(0) + modes_btn_h() / 2, 601);
    assert(press_has(purple_pressed));

    game_state = ST_SETTINGS;
    press_hold_at(draw_settings, menu_x() + menu_btn_w() / 2, settings_row_y(0) + settings_btn_h() / 2, 602);
    assert(press_has(purple_pressed));

    game_state = ST_LOBBY;
    press_hold_at(draw_lobby, menu_x() + menu_btn_w() / 2, menu_row(0) + btn_h / 2, 603);
    assert(press_has(purple_pressed));

    /* a shop card darkens its own plate. */
    game_state = ST_CLASSES;
    press_hold_at(draw_classes, classes_card_x(0) + classes_card_w() / 2, classes_top() + class_card_h / 2, 604);
    assert(press_has((uint32_t)shade(card_bg, 1 - PRESS_SHADE)));

    /* the grounds path has its own oval nodes and a labeled back button: both
     * answer the finger like every other control. */
    game_state = ST_BOSS_LEVELS;
    ground_won = -1;
    press_hold_at(draw_boss_levels, boss_level_node_x(0), boss_level_node_y(0), 605);
    assert(press_has((uint32_t)shade(RGB(120, 120, 120), 1 - PRESS_SHADE)));
    press_hold_at(draw_boss_levels, boss_lv_back_x() + boss_lv_back_w() / 2,
                  boss_lv_back_y() + boss_lv_back_h() / 2, 606);
    assert(press_has(purple_pressed));

    /* the startup warning draws outline buttons; their outline brightens
     * into the pressed shade. */
    game_state = ST_LOBBY;
    warn_open = 1;
    warn_a = 1;
    press_hold_at(draw_warning, warn_btn_x() + warn_btn_w() / 2, warn_btn_y() + btn_h / 2, 607);
    assert(press_has((uint32_t)shade(0xFFFFFF, 1 - PRESS_SHADE)));
    warn_open = saved_warn;
    warn_a = saved_warn_a;

    /* combat pads are the deliberate exception: they keep their identifying
     * action colour while held and use numeric labels for cooldown state. */
    game_state = ST_SOLO;
    player_class = CLASS_ORDINARY;
    punch_cd = 0;
    press_hold_at(draw_controls, (dodge_pad_x(-1) + dodge_pad_x(1)) / 2, dodge_pad_y(), 608);
    assert(press_has(0x000000u));

    press_points_clear();
    press_pulses_clear();
    ground_won = saved_ground;
    game_state = saved_state;
    puts("pressed face: menus darken; combat pads keep stable cooldown colours");
}

/* the account overlay and its gifts page own real controls, so they have to
 * answer the finger the same way the lobby rows do. the studio splash owns
 * none: it is a passive notice whose touch is swallowed, so there is nothing
 * there to hold. */
static void test_account_gifts_held_press(void) {
    double saved_w = screen_w, saved_h = screen_h;
    double saved_acct = acct_open;
    double saved_login = stub_login_status;
    double saved_local = stub_local_profile;
    double saved_studio = studio_open;
    double saved_cups = cups;
    char saved_nick[sizeof(stub_login_nick)];
    uint32_t purple_pressed = (uint32_t)blend_color(ui_purple, RGB(255,255,255), 0.05);
    snprintf(saved_nick, sizeof(saved_nick), "%s", stub_login_nick);

    screen_w = 720;
    screen_h = 1280;
    stub_login_status = 2;
    stub_local_profile = 0;
    snprintf(stub_login_nick, sizeof(stub_login_nick), "%s", "tester");
    cups = 1000;

    /* an account menu row and the account back button darken under the
     * finger, exactly like a lobby row. */
    acct_open = ACCT_MENU;
    press_points_clear();
    press_pulses_clear();
    press_collect(draw_account);
    assert(!press_has(purple_pressed));
    press_hold_at(draw_account, acct_x() + acct_w() / 2, acct_menu_y(0) + btn_h / 2, 620);
    assert(press_has(purple_pressed));
    press_hold_at(draw_account, (screen_w - btn_w) / 2, back_y + btn_h / 2, 621);
    assert(press_has(purple_pressed));

    /* a gift card darkens its own plate, and the footer button under the
     * finger darkens as well. */
    acct_open = ACCT_GIFTS;
    acct_gift_choice = -1;
    acct_gift_is_owned = 0;
    acct_gift_own_row = -1;
    acct_gift_view_open = 0;
    acct_gift_busy = 0;
    press_points_clear();
    press_pulses_clear();
    press_collect(draw_account);
    assert(!press_has(purple_pressed));
    press_hold_at(draw_account, acct_gift_draw_x(0) + 10, acct_gift_view_top() + 5, 622);
    assert(press_has((uint32_t)shade(ui_purple, 1 - PRESS_SHADE)));

    acct_gift_choice = 0;
    acct_gift_is_owned = 0;
    press_hold_at(draw_account, acct_x() + acct_w() / 2, acct_below_fields() + btn_h / 2, 623);
    assert(press_has(purple_pressed));

    /* the studio splash is a passive notice: it paints no control at all and
     * it swallows the touch, so there is nothing there to press. */
    acct_open = 0;
    studio_open = 1;
    press_points_clear();
    press_pulses_clear();
    logic_touch(screen_w / 2, screen_h / 2, 0, 624);
    assert(press_point_n == 0);
    stub_gradient_n = 0;
    adm_reset_log();
    draw_studio();
    assert(stub_gradient_n == 0);
    studio_open = saved_studio;

    acct_gift_choice = -1;
    acct_gift_is_owned = 0;
    acct_gift_own_row = -1;
    acct_open = saved_acct;
    cups = saved_cups;
    screen_w = saved_w;
    screen_h = saved_h;
    stub_login_status = saved_login;
    stub_local_profile = saved_local;
    snprintf(stub_login_nick, sizeof(stub_login_nick), "%s", saved_nick);
    press_points_clear();
    press_pulses_clear();
    puts("account and gifts: every control darkens under the finger");
}

/* a lobby control is claimed on the press and acts on the release: while the
 * finger rests on it, the control keeps its dark pressed face, and only the
 * release opens the screen it owns. */
static void test_lobby_held_press(void) {
    double saved_w = screen_w, saved_h = screen_h;
    double saved_login = stub_login_status;
    double saved_local = stub_local_profile;
    double saved_theme = new_theme;
    double saved_state = game_state;
    double saved_dir = t_dir, saved_target = t_target, saved_fade = t_fade;
    double saved_pending = acct_pending;
    char saved_nick[sizeof(stub_login_nick)];
    snprintf(saved_nick, sizeof(saved_nick), "%s", stub_login_nick);
    screen_w = 1280;
    screen_h = 720;
    stub_login_status = 2;
    stub_local_profile = 0;
    snprintf(stub_login_nick, sizeof(stub_login_nick), "%s", "tester");
    game_state = ST_LOBBY;
    t_dir = 0;
    t_target = 0;
    t_fade = 0;
    packs_open = 0;
    packs_fs_open = 0;
    packs_closing = 0;
    acct_open = 0;
    docs_open = 0;
    warn_open = 0;
    studio_open = 0;
    cube_npc_dialogue_active = 0;
    new_theme = 0;
    press_points_clear();
    press_pulses_clear();
    ui_act_reset();

    /* every lobby control rests in its plain purple face. */
    int resting = 0;
    stub_gradient_n = 0;
    draw_lobby();
    for (int i = 0; i < stub_gradient_n && i < STUB_GRADIENT_MAX; i++) {
        if ((stub_gradient_colors[i] & 0xFFFFFFu) == (uint32_t)ui_purple) resting++;
    }
    assert(resting >= 6);

    /* the play row is claimed by the press: nothing opens while it is held. */
    double tx = menu_x() + menu_btn_w() / 2;
    double ty = menu_row(0) + btn_h / 2;
    logic_touch(tx, ty, 0, 41);
    assert(t_dir == 0 && t_target == 0);
    draw_lobby(); /* the draw pass claims the press for the button */
    for (int i = 0; i < 8; i++) {
        update_button_press();
    }
    int held = 0;
    stub_gradient_n = 0;
    draw_lobby();
    for (int i = 0; i < stub_gradient_n && i < STUB_GRADIENT_MAX; i++) {
        if ((stub_gradient_colors[i] & 0xFFFFFFu) == (uint32_t)ui_purple) held++;
    }
    /* the pressed control is darker, so one plain purple face is gone. */
    assert(held == resting - 1);
    /* the finger stays down: the control keeps its dark face. */
    for (int i = 0; i < 120; i++) {
        update_button_press();
    }
    stub_gradient_n = 0;
    draw_lobby();
    held = 0;
    for (int i = 0; i < stub_gradient_n && i < STUB_GRADIENT_MAX; i++) {
        if ((stub_gradient_colors[i] & 0xFFFFFFu) == (uint32_t)ui_purple) held++;
    }
    assert(held == resting - 1);
    /* the release opens the screen the control owns. */
    logic_touch(tx, ty, 1, 41);
    assert(t_dir == 1 && t_target == ST_MODES);
    t_dir = 0;
    t_target = 0;
    press_pulses_clear();
    ui_act_reset();

    /* every other lobby control waits for its release as well. */
    {
        double x = menu_x() + menu_btn_w() / 2;
        double y = menu_row(1) + btn_h / 2;
        logic_touch(x, y, 0, 42);
        assert(t_dir == 0);
        logic_touch(x, y, 1, 42);
        assert(t_dir == 1 && t_target == ST_CLASSES);
    }
    t_dir = 0;
    t_target = 0;
    press_pulses_clear();
    {
        double x = menu_x() + menu_btn_w() / 2;
        double y = menu_row(2) + btn_h / 2;
        logic_touch(x, y, 0, 43);
        assert(t_dir == 0);
        logic_touch(x, y, 1, 43);
        assert(t_dir == 1 && t_target == ST_SETTINGS);
    }
    t_dir = 0;
    t_target = 0;
    press_pulses_clear();
    {
        double x = menu_x() + menu_btn_w() / 2;
        double y = menu_row(3) + btn_h / 2;
        logic_touch(x, y, 0, 44);
        assert(t_dir == 0 && acct_pending == 0);
        logic_touch(x, y, 1, 44);
        assert(t_dir == 1 && acct_pending == 1);
    }
    t_dir = 0;
    t_target = 0;
    acct_pending = 0;
    press_pulses_clear();
    {
        double x = menu_x() + menu_btn_w() / 2;
        double y = menu_row(4) + btn_h / 2;
        logic_touch(x, y, 0, 45);
        assert(t_dir == 0);
        logic_touch(x, y, 1, 45);
        assert(t_dir == 1 && t_target == ST_ACHIEVEMENTS);
    }
    t_dir = 0;
    t_target = 0;
    press_pulses_clear();
    {
        double x = lobby_wheel_button_x() + btn_w / 2;
        double y = lobby_wheel_button_y() + btn_h / 2;
        logic_touch(x, y, 0, 46);
        assert(t_dir == 0);
        logic_touch(x, y, 1, 46);
        assert(t_dir == 1 && t_target == ST_WHEEL);
    }
    t_dir = 0;
    t_target = 0;
    press_pulses_clear();
    /* the battle pass button is visible during the christmas event, and it waits for the release. */
    stub_link = 1;
    stub_christmas = 1;
    assert(bpass_allowed() == 1);
    {
        double x = bpass_corner_x() + bpass_corner_w() / 2;
        double y = bpass_corner_y() + btn_h / 2;
        logic_touch(x, y, 0, 47);
        assert(t_dir == 0);
        logic_touch(x, y, 1, 47);
        assert(t_dir == 1 && t_target == ST_BPASS);
    }
    t_dir = 0;
    t_target = 0;
    press_pulses_clear();
    stub_christmas = 0;
    /* the texture packs button is a lobby control too. */
    {
        logic_touch(32, 32, 0, 48);
        assert(packs_open == 0 && t_dir == 0);
        logic_touch(32, 32, 1, 48);
        assert(packs_open == 1);
    }
    packs_open = 0;
    packs_fs_open = 0;
    packs_closing = 0;
    packs_close_t = 0;
    packs_close_press = 0;
    t_dir = 0;
    t_target = 0;
    press_pulses_clear();
    ui_act_reset();

    /* a cancelled touch never opens a lobby control. */
    logic_touch(tx, ty, 0, 49);
    assert(t_dir == 0);
    logic_touch(tx, ty, 3, 49);
    assert(t_dir == 0 && t_target == 0);
    /* a release away from the claimed control opens nothing either. */
    logic_touch(tx, ty, 0, 50);
    assert(t_dir == 0);
    logic_touch(5, 5, 1, 50);
    assert(t_dir == 0 && t_target == 0);

    screen_w = saved_w;
    screen_h = saved_h;
    stub_login_status = saved_login;
    stub_local_profile = saved_local;
    snprintf(stub_login_nick, sizeof(stub_login_nick), "%s", saved_nick);
    new_theme = saved_theme;
    game_state = saved_state;
    t_dir = saved_dir;
    t_target = saved_target;
    t_fade = saved_fade;
    acct_pending = saved_pending;
    press_points_clear();
    press_pulses_clear();
    ui_act_reset();
    puts("lobby: held controls keep their dark face and act on the release OK");
}

/* every ordinary command button waits for the release: the touch itself does
 * nothing, the command runs exactly once when the finger lifts on the very
 * same control, and a finger that slides away or is cancelled never fires. */
static void test_deferred_activation(void) {
    double saved_w = screen_w, saved_h = screen_h;
    double saved_state = game_state;
    double saved_dir = t_dir, saved_target = t_target, saved_fade = t_fade;
    double saved_login = stub_login_status, saved_local = stub_local_profile;
    double saved_consent = login_consent, saved_theme = new_theme;
    int saved_sounds = stub_snd_play_count;

    screen_w = 1280;
    screen_h = 720;
    stub_login_status = 2;
    stub_local_profile = 0;
    new_theme = 0;
    button_click_ok = 1;

    /* the play row of the lobby is the plainest case: the touch only claims
     * the control, the release opens the modes screen. */
    game_state = ST_LOBBY;
    t_dir = 0;
    t_target = 0;
    ui_act_reset();
    press_points_clear();
    press_pulses_clear();
    stub_snd_play_count = 0;
    {
        double x = menu_x() + menu_btn_w() / 2;
        double y = menu_row(0) + btn_h / 2;
        logic_touch(x, y, 0, 700);
        /* nothing happens on the touch: no screen, no sound. */
        assert(t_dir == 0 && t_target == 0 && stub_snd_play_count == 0);
        /* a second touch of the same control still does nothing. */
        logic_touch(x, y, 0, 700);
        assert(t_dir == 0 && t_target == 0 && stub_snd_play_count == 0);
        /* the release runs the command exactly once. */
        logic_touch(x, y, 1, 700);
        assert(t_dir == 1 && t_target == ST_MODES && stub_snd_play_count == 1);
        /* a second release of the same finger fires nothing. */
        logic_touch(x, y, 1, 700);
        assert(stub_snd_play_count == 1);
    }
    t_dir = 0;
    t_target = 0;
    ui_act_reset();
    press_points_clear();
    press_pulses_clear();
    stub_snd_play_count = 0;

    /* a finger that slides off the claimed control before it lifts opens
     * nothing, and a cancelled touch opens nothing either. */
    {
        double x = menu_x() + menu_btn_w() / 2;
        double y = menu_row(0) + btn_h / 2;
        logic_touch(x, y, 0, 701);
        assert(t_dir == 0 && t_target == 0);
        logic_touch(x + 240, y + 120, 1, 701);
        assert(t_dir == 0 && t_target == 0 && stub_snd_play_count == 0);
        logic_touch(x, y, 0, 702);
        assert(t_dir == 0 && t_target == 0);
        logic_touch(x, y, 3, 702);
        assert(t_dir == 0 && t_target == 0 && stub_snd_play_count == 0);
    }

    /* the modes rows behave the same way, and the promo corner is a button
     * of its own. */
    game_state = ST_MODES;
    t_dir = 0;
    t_target = 0;
    ui_act_reset();
    press_points_clear();
    press_pulses_clear();
    stub_snd_play_count = 0;
    {
        double x = menu_x() + menu_btn_w() / 2;
        double y = modes_row(3) + modes_btn_h() / 2;
        logic_touch(x, y, 0, 703);
        assert(t_dir == 0 && t_target == 0 && stub_snd_play_count == 0);
        logic_touch(x, y, 1, 703);
        assert(t_dir == 1 && t_target == ST_LEADERBOARD && stub_snd_play_count == 1);
    }
    t_dir = 0;
    t_target = 0;
    ui_act_reset();
    press_points_clear();
    press_pulses_clear();
    stub_snd_play_count = 0;
    {
        double x = promo_corner_x() + promo_corner_w() / 2;
        double y = promo_corner_y() + btn_h / 2;
        logic_touch(x, y, 0, 704);
        assert(t_dir == 0 && t_target == 0 && stub_snd_play_count == 0);
        logic_touch(x, y, 1, 704);
        assert(t_dir == 1 && t_target == ST_PROMO && stub_snd_play_count == 1);
    }
    t_dir = 0;
    t_target = 0;
    ui_act_reset();
    press_points_clear();
    press_pulses_clear();

    /* the settings rows cycle their value on the release only. */
    game_state = ST_SETTINGS;
    language = 0;
    ui_act_reset();
    press_points_clear();
    press_pulses_clear();
    stub_snd_play_count = 0;
    {
        double x = menu_x() + menu_btn_w() / 2;
        double y = settings_row_y(1) + settings_btn_h() / 2;
        logic_touch(x, y, 0, 705);
        assert(language == 0 && stub_snd_play_count == 0);
        logic_touch(x, y, 1, 705);
        assert(language == 1 && stub_snd_play_count == 1);
    }
    language = 0;

    /* the leaderboard has a single back control, and it waits as well. */
    game_state = ST_LEADERBOARD;
    t_dir = 0;
    t_target = 0;
    ui_act_reset();
    press_points_clear();
    press_pulses_clear();
    stub_snd_play_count = 0;
    {
        double x = (screen_w - btn_w) / 2;
        double y = back_y + btn_h / 2;
        logic_touch(x, y, 0, 706);
        assert(t_dir == 0 && t_target == 0 && stub_snd_play_count == 0);
        logic_touch(x, y, 1, 706);
        assert(t_dir == 1 && t_target == ST_MODES && stub_snd_play_count == 1);
    }
    t_dir = 0;
    t_target = 0;
    ui_act_reset();
    press_points_clear();
    press_pulses_clear();

    /* the wheel spins on the release, never on the touch. */
    game_state = ST_WHEEL;
    t_dir = 0;
    t_target = 0;
    ui_act_reset();
    press_points_clear();
    press_pulses_clear();
    {
        int saved_wheel_spins = stub_wheel_spins;
        double x = center_x(btn_w);
        double y = wheel_ui_button_y() + btn_h / 2;
        stub_wheel_spins = 1;
        wheel_anim_t = 0;
        logic_touch(x, y, 0, 707);
        assert(stub_wheel_spins == 1 && wheel_anim_t == 0);
        logic_touch(x, y, 1, 707);
        assert(stub_wheel_spins == 0 && wheel_anim_t > 0);
        wheel_anim_t = 0;
        stub_wheel_spins = saved_wheel_spins;
    }
    t_dir = 0;
    t_target = 0;
    ui_act_reset();
    press_points_clear();
    press_pulses_clear();

    /* the shop's top buttons wait for the release; the card itself stays a
     * swipe card that only pages. */
    game_state = ST_CLASSES;
    player_class = CLASS_ORDINARY;
    t_dir = 0;
    t_target = 0;
    ui_act_reset();
    press_points_clear();
    press_pulses_clear();
    {
        double x = levels_btn_x() + class_action_w() / 2;
        double y = class_actions_y() + btn_h / 2;
        logic_touch(x, y, 0, 708);
        assert(t_dir == 0 && t_target == 0);
        logic_touch(x, y, 1, 708);
        assert(t_dir == 1 && t_target == ST_LEVELS);
    }
    t_dir = 0;
    t_target = 0;
    ui_act_reset();
    press_points_clear();
    press_pulses_clear();

    /* the battle pass back control waits, too. */
    game_state = ST_BPASS;
    t_dir = 0;
    t_target = 0;
    ui_act_reset();
    press_points_clear();
    press_pulses_clear();
    {
        double x = (screen_w - btn_w) / 2;
        double y = back_y + btn_h / 2;
        logic_touch(x, y, 0, 709);
        assert(t_dir == 0 && t_target == 0);
        logic_touch(x, y, 1, 709);
        assert(t_dir == 1 && t_target == ST_LOBBY);
    }
    t_dir = 0;
    t_target = 0;
    ui_act_reset();
    press_points_clear();
    press_pulses_clear();

    /* the legal documents: the paging buttons wait for the release. */
    docs_open = 1;
    docs_page = 0;
    docs_ask = 0;
    ui_act_reset();
    press_points_clear();
    press_pulses_clear();
    stub_snd_play_count = 0;
    {
        double x = docs_next_x() + docs_nav_w() / 2;
        double y = docs_row_y() + btn_h / 2;
        touch_docs(x, y, 0, 710);
        assert(docs_page == 0 && stub_snd_play_count == 0);
        touch_docs(x, y, 1, 710);
        assert(docs_page == 0 && stub_snd_play_count == 1);
    }
    t_dir = 0;
    t_target = 0;
    ui_act_reset();
    press_points_clear();
    press_pulses_clear();
    docs_open = 0;

    /* the startup warning: the accept button waits for the release. */
    warn_open = 1;
    warn_ready = 1;
    warn_closing = 0;
    stub_pd_ver = 0;
    ui_act_reset();
    press_points_clear();
    press_pulses_clear();
    {
        double x = warn_btn_x() + warn_btn_w() / 2;
        double y = warn_btn_y() + btn_h / 2;
        logic_touch(x, y, 0, 711);
        assert(warn_closing == 0);
        logic_touch(x, y, 1, 711);
        assert(warn_closing == 1);
    }
    warn_closing = 0;
    stub_pd_ver = LEGAL_DOCS_VERSION;
    warn_ready = 0;
    warn_open = 0;
    ui_act_reset();
    press_points_clear();
    press_pulses_clear();

    /* the boss grounds: the level nodes wait for the release as well. */
    game_state = ST_BOSS_LEVELS;
    ground_won = 0;
    t_dir = 0;
    t_target = 0;
    ui_act_reset();
    press_points_clear();
    press_pulses_clear();
    {
        double x = boss_level_node_x(0);
        double y = boss_level_node_y(0);
        logic_touch(x, y, 0, 712);
        assert(t_dir == 0 && t_target == 0);
        logic_touch(x, y, 1, 712);
        assert(t_dir == 1 && t_target == ST_BOSS && boss_level == 1);
    }
    t_dir = 0;
    t_target = 0;
    ui_act_reset();
    press_points_clear();
    press_pulses_clear();

    /* the account menu rows wait for the release. */
    game_state = ST_LOBBY;
    acct_open = ACCT_MENU;
    t_dir = 0;
    t_target = 0;
    t_action = NULL;
    ui_act_reset();
    press_points_clear();
    press_pulses_clear();
    {
        double x = acct_x() + acct_w() / 2;
        double y = acct_menu_y(2) + btn_h / 2;
        logic_touch(x, y, 0, 713);
        assert(t_dir == 0 && acct_open == ACCT_MENU);
        logic_touch(x, y, 1,  713);
        assert(t_dir == 1 && acct_open == ACCT_MENU);
        /* the pending action belongs to this screen alone. */
        finish_transition();
    }
    t_dir = 0;
    t_target = 0;
    t_action = NULL;
    acct_open = 0;
    game_state = ST_LOBBY;
    ui_act_reset();
    press_points_clear();
    press_pulses_clear();

    /* the packs window: its rows and its buttons wait for the release. */
    packs_open = 1;
    packs_opening = 0;
    packs_fs_open = 0;
    packs_closing = 0;
    ui_act_reset();
    press_points_clear();
    press_pulses_clear();
    stub_snd_play_count = 0;
    {
        /* the refresh button of the packs window. */
        double x = packs_action_x(1) + packs_action_w() / 2;
        double y = packs_actions_y(0) + btn_h / 2;
        int before = stub_snd_play_count;
        logic_touch(x, y, 0, 714);
        assert(stub_snd_play_count == before);
        logic_touch(x, y, 1, 714);
        assert(stub_snd_play_count == before + 1);
    }
    packs_open = 0;
    packs_closing = 0;
    ui_act_reset();
    press_points_clear();
    press_pulses_clear();

    stub_snd_play_count = saved_sounds;
    login_consent = saved_consent;
    new_theme = saved_theme;
    game_state = saved_state;
    t_dir = saved_dir;
    t_target = saved_target;
    t_fade = saved_fade;
    stub_login_status = saved_login;
    stub_local_profile = saved_local;
    screen_w = saved_w;
    screen_h = saved_h;
    press_points_clear();
    press_pulses_clear();
    ui_act_reset();
    puts("deferred activation: every command button acts once, on the release");
}

/* the playable field is now a further 25% smaller, while camera tracking
 * stays centred on the local fighter, eases 5% more gently toward each target,
 * and stops only at arena edges. new year flakes use that same camera position
 * instead of staying fixed in hud space. */
static void test_battle_camera_and_world_snow(void) {
    int saved_w = screen_w, saved_h = screen_h;
    double saved_state = game_state, saved_dt = dt;
    double saved_px = player->x, saved_py = player->y;
    double saved_cx = battle_camera_x, saved_cy = battle_camera_y;
    double saved_snow_t = snow_t;
    double saved_christmas = stub_christmas;
    double saved_theme_mode = theme_mode, saved_theme_chosen = theme_chosen;
    double saved_login = stub_login_status;
    char saved_nick[sizeof(stub_login_nick)];
    double before[64];
    int before_n, moved = 0;

    snprintf(saved_nick, sizeof(saved_nick), "%s", stub_login_nick);
    screen_w = 640;
    screen_h = 360;
    game_state = ST_SOLO;
    dt = 1.0 / 60.0;
    assert(fabs(BATTLE_WORLD_SCALE - 1.61568) < 1e-9);
    assert(fabs(BATTLE_WORLD_MIN_W - 646.272) < 1e-9 && fabs(BATTLE_WORLD_MIN_H - 363.528) < 1e-9);
    assert(fabs(battle_world_w() - screen_w * BATTLE_WORLD_SCALE) < 1e-9);
    assert(fabs(battle_world_h() - screen_h * BATTLE_WORLD_SCALE) < 1e-9);

    /* a player at the far edge makes the camera move, but never jump directly
     * to the target. the 4.0375-per-second exponential follow is a further 5%
     * gentler than the prior 4.25 setting. */
    player->x = battle_world_w() - player->size;
    player->y = battle_world_h() - player->size;
    battle_camera_x = 0;
    battle_camera_y = 0;
    battle_camera_follow();
    assert(battle_camera_x > 0 && battle_camera_x < battle_camera_max_x());
    assert(battle_camera_y > 0 && battle_camera_y < battle_camera_max_y());
    assert(fabs(BATTLE_CAMERA_FOLLOW - 4.0375) < 1e-9);
    for (int i = 0; i < 300; i++) {
        battle_camera_follow();
    }
    assert(fabs(battle_camera_x - battle_camera_max_x()) < 1e-6);
    assert(fabs(battle_camera_y - battle_camera_max_y()) < 1e-6);

    /* at an edge the target clamps instead of letting the camera reveal space
     * beyond the map. */
    player->x = player->size;
    player->y = player->size;
    for (int i = 0; i < 300; i++) {
        battle_camera_follow();
    }
    assert(battle_camera_x >= 0 && battle_camera_y >= 0);
    assert(battle_camera_x < 1e-6 && battle_camera_y < 1e-6);

    /* the snow field remains full-sized but its world anchor shifts every
     * visible flake opposite to camera movement, as terrain does. */
    stub_christmas = 1;
    stub_login_status = 2;
    snprintf(stub_login_nick, sizeof(stub_login_nick), "Player2");
    theme_chosen = 0;
    theme_mode = 0;
    assert(snow_active() == 1);
    snow_t = 1.25;
    arr_clear(flake_cache);
    flake_cached = 0;
    battle_camera_x = 120;
    battle_camera_y = 90;
    snowflake_centre_n = 0;
    draw_snow();
    before_n = snowflake_centre_n;
    assert(before_n > 0 && before_n <= (int)(sizeof(before) / sizeof(before[0])));
    for (int i = 0; i < before_n; i++) {
        before[i] = snowflake_centres[i];
    }
    battle_camera_x = battle_camera_x + 24;
    snowflake_centre_n = 0;
    draw_snow();
    assert(snowflake_centre_n == before_n);
    for (int i = 0; i < before_n; i++) {
        if (fabs((snowflake_centres[i] - before[i]) + 24) < 1e-6) {
            moved = 1;
        }
    }
    assert(moved == 1);

    screen_w = saved_w;
    screen_h = saved_h;
    game_state = saved_state;
    dt = saved_dt;
    player->x = saved_px;
    player->y = saved_py;
    battle_camera_x = saved_cx;
    battle_camera_y = saved_cy;
    snow_t = saved_snow_t;
    stub_christmas = saved_christmas;
    theme_mode = saved_theme_mode;
    theme_chosen = saved_theme_chosen;
    stub_login_status = saved_login;
    snprintf(stub_login_nick, sizeof(stub_login_nick), "%s", saved_nick);
    puts("battle camera: 25 percent tighter arena, 5 percent gentler follow, edge-clamped world-moving New Year snow OK");
}

/* santa's snowflake is deliberately a lighter chill: it keeps its visual
 * frost/status and movement penalty, but never writes the hard-freeze state
 * that ability gates consult. */
static void test_santa_snow_chill(void) {
    double saved_state = game_state, saved_finished = finished, saved_dt = dt;
    double saved_class = player_class, saved_level = player_level;
    double saved_enemy_class = enemy_class, saved_enemy_level = enemy_level;
    double saved_hp = player->hp, saved_max_hp = player->max_hp, saved_x = player->x, saved_y = player->y;
    double saved_freeze = player_freeze, saved_freeze_slow = player_freeze_slow, saved_santa_slow = player_santa_slow;
    double saved_stun = player_stun, saved_block = player_block, saved_revive = revive_prot;
    double saved_quick = quick_dash_t, saved_quick_cd = quick_dash_cd, saved_jx = joy.dx, saved_jy = joy.dy;
    double saved_boom_x = enemy_boom_x, saved_boom_y = enemy_boom_y, saved_boom_t = enemy_boom_t;
    double saved_enemy_gift_active = enemy_gift->active, saved_enemy_gift_x = enemy_gift->x,
           saved_enemy_gift_y = enemy_gift->y;
    double unchilled, chilled;

    game_state = ST_SOLO;
    finished = 0;
    dt = 1.0 / 60.0;
    player_class = CLASS_ORDINARY;
    player_level = 0;
    player->max_hp = 20;
    player->hp = 20;
    player->x = 360;
    player->y = 240;
    enemy_class = CLASS_SANTA;
    enemy_level = 0;
    enemy_boom_x = player->x;
    enemy_boom_y = player->y;
    enemy_boom_t = 0;
    enemy_gift->x = player->x;
    enemy_gift->y = player->y;
    enemy_gift->active = 1;
    revive_prot = 0;
    player_stun = 0;
    player_block = 0;
    player_freeze = 0;
    player_freeze_slow = 1;
    player_santa_slow = 0;
    quick_dash_t = 0;
    quick_dash_cd = 0;

    enemy_snow_explode();
    assert(player_freeze == 0);
    assert(fabs(player_santa_slow - santa_freeze_time_for(enemy_level)) < 1e-9);
    player_santa_slow = 0;
    unchilled = player_walk_speed();
    apply_santa_snow_slow(santa_freeze_time_for(enemy_level));
    chilled = player_walk_speed();
    assert(fabs(chilled - unchilled * santa_snow_slow) < 1e-9);

    /* the chill is present, but a movement ability still starts immediately. */
    joy.dx = 1;
    joy.dy = 0;
    fire_quick_dash();
    assert(quick_dash_t == quick_dash_time && player_freeze == 0 && player_santa_slow > 0);

    game_state = saved_state;
    finished = saved_finished;
    dt = saved_dt;
    player_class = saved_class;
    player_level = saved_level;
    enemy_class = saved_enemy_class;
    enemy_level = saved_enemy_level;
    player->hp = saved_hp;
    player->max_hp = saved_max_hp;
    player->x = saved_x;
    player->y = saved_y;
    player_freeze = saved_freeze;
    player_freeze_slow = saved_freeze_slow;
    player_santa_slow = saved_santa_slow;
    player_stun = saved_stun;
    player_block = saved_block;
    revive_prot = saved_revive;
    quick_dash_t = saved_quick;
    quick_dash_cd = saved_quick_cd;
    joy.dx = saved_jx;
    joy.dy = saved_jy;
    enemy_boom_x = saved_boom_x;
    enemy_boom_y = saved_boom_y;
    enemy_boom_t = saved_boom_t;
    enemy_gift->active = saved_enemy_gift_active;
    enemy_gift->x = saved_enemy_gift_x;
    enemy_gift->y = saved_enemy_gift_y;
    puts("Santa snowflake: lighter movement chill, abilities remain usable");
}

/* winter achievements retain page snowfall behind the list, with no flakes
 * drawn over achievement cards or their buttons. */
static void test_achievement_winter_snow(void) {
    double saved_state = game_state, saved_christmas = stub_christmas;
    double saved_theme = theme_mode, saved_chosen = theme_chosen, saved_snow_t = christmas_snow_t;
    double saved_warn = warn_open, saved_warn_a = warn_a, saved_studio = studio_open;
    double saved_scroll = ach_scroll, saved_vel = ach_vel, saved_drag = ach_drag_id;
    int saved_snowflake_draws = snowflake_draws;

    game_state = ST_ACHIEVEMENTS;
    stub_christmas = 1;
    theme_mode = 1;
    theme_chosen = 1;
    christmas_snow_t = 1.25;
    warn_open = 0;
    warn_a = 0;
    studio_open = 0;
    snowflake_draws = 0;
    draw_achievements();
    assert(snowflake_draws == (int)christmas_menu_flakes);

    stub_christmas = 0;
    theme_mode = 0;
    theme_chosen = 1;
    snowflake_draws = 0;
    draw_achievements();
    assert(snowflake_draws == 0);

    game_state = saved_state;
    stub_christmas = saved_christmas;
    theme_mode = saved_theme;
    theme_chosen = saved_chosen;
    christmas_snow_t = saved_snow_t;
    warn_open = saved_warn;
    warn_a = saved_warn_a;
    studio_open = saved_studio;
    ach_scroll = saved_scroll;
    ach_vel = saved_vel;
    ach_drag_id = saved_drag;
    snowflake_draws = saved_snowflake_draws;
    puts("achievements: page snowfall remains behind cards; buttons and cards stay snow-free");
}

/* christmas snowballs: ebuc's exact projectile but flat damage, a 1 s
 * cooldown, a compact central pad, free aiming, and the sanch / admin rules. */
static void test_christmas_snowballs(void) {
    double saved_login = stub_login_status;
    char saved_nick[sizeof(stub_login_nick)];
    double saved_state = game_state;
    double saved_finished = finished;
    double saved_cls = player_class;
    double saved_slot = stub_net_slot;
    double saved_hp = player->hp;
    double saved_px = player->x, saved_py = player->y, saved_pa = player->angle;
    double saved_ehp = enemy->hp, saved_ex = enemy->x, saved_ey = enemy->y;
    double saved_esize = enemy->size;
    double saved_bounces = xmas_balls[0].bounces;
    double saved_theme_mode = theme_mode, saved_theme_chosen = theme_chosen;
    int i, k;
    (void)saved_bounces;
    snprintf(saved_nick, sizeof(saved_nick), "%s", stub_login_nick);

    /* exactly ebuc's projectile, except a bounce never adds damage and the
     * hit uses its own flat damage, which is back at 0.5 per ball. */
    assert(XMAS_RADIUS == BALL_RADIUS && XMAS_SPEED == BALL_SPEED);
    assert(XMAS_MAX_BOUNCES == BALL_MAX_BOUNCES && XMAS_MAX_TIME == BALL_MAX_TIME);
    assert(XMAS_BOOM_RADIUS == BALL_BOOM_RADIUS);
    assert(XMAS_DAMAGE == 0.5 && XMAS_COOLDOWN == 1.0);
    assert(christmas_pad_r() == 45); /* fits between both abilities */
    assert(XMAS_PUSH > 0 && XMAS_PUSH < 12.0);

    /* flag off, guest: no snowballs. */
    stub_login_status = 0;
    theme_mode = 0;
    theme_chosen = 0;
    stub_christmas = 0;
    assert(christmas_snowballs_on() == 0 && christmas_pad_hit(10, 10) == 0);
    assert(winter_theme_on() == 0);

    /* christmas enables seasonal gameplay for everyone; the player can opt in
     * to the new year visuals independently. */
    stub_christmas = 1;
    theme_mode = 1;
    assert(christmas_snowballs_on() == 1 && christmas_pad_hit(christmas_pad_x(), christmas_pad_y()) == 1);
    assert(active_theme_mode() == 1 && winter_theme_on() == 1 && christmas_active() == 1);
    assert(candies_on() == 1 && bpass_allowed() == 1 && candy_awards_allowed() == 1);
    /* a saved visual choice still works without disabling the global event. */
    theme_chosen = 1;
    theme_mode = 0;
    assert(winter_theme_on() == 0 && christmas_active() == 0);
    assert(christmas_snowballs_on() == 1 && candies_on() == 1 && bpass_allowed() == 1);
    stub_login_status = 2;
    snprintf(stub_login_nick, sizeof(stub_login_nick), "Player2");
    assert(seasonal_content_allowed() == 1 && candies_on() == 1 && bpass_allowed() == 1);

    game_state = ST_SOLO;
    finished = 0;
    player_class = CLASS_ORDINARY;
    player->hp = 20;
    player->x = 60;
    player->y = 90;
    player->angle = 0;
    enemy->hp = 0;          /* keep the enemy out of the flight path */
    enemy->x = -500;
    enemy->y = -500;
    enemy->size = 25 * enemy_scale;
    player_stun = 0;
    player_freeze = 0;
    player_block = 0;
    revive_prot = 0;
    christmas_reset();

    christmas_throw();
    assert(xmas_balls[0].active == 1);
    assert(xmas_cd > 0.99 && xmas_cd < 1.01);
    assert(strcmp(stub_last_snd, "snowball.wav") == 0);
    adm_reset_log();
    draw_christmas_pad();
    assert(adm_has_text("1") == 1 && adm_has_rgb(0x6FA6C7u) == 1);
    snowflake_draws = snowflake_tinted = 0;
    snowflake_tint_scale = 0;
    adm_reset_log();
    draw_christmas_snowballs();
    assert(snowflake_draws == 1 && snowflake_tinted == 1);
    assert((snowflake_tint_color & 0xFFFFFFu) == 0xFFFFFFu && fabs(snowflake_tint_scale - 0.72) < 1e-6);
    for (int c = 0; c < adm_color_n; c++) assert(adm_colors[c] != 0xFFFF2D2Du);
    /* a second throw is blocked by the cooldown and the live snowball. */
    christmas_throw();
    assert(xmas_balls[0].active == 1);

    /* ebuc's bounce limit, then the snowball bursts. */
    k = 0;
    while (k < 600 && xmas_balls[0].active == 1) {
        christmas_tick();
        assert(xmas_balls[0].bounces <= XMAS_MAX_BOUNCES + 2);
        k++;
    }
    assert(xmas_balls[0].active == 0 && k < 600);
    assert(xmas_balls[0].bounces <= XMAS_MAX_BOUNCES + 2);

    /* cooldown expires in one second; the burst deals flat base damage. */
    k = 0;
    while (k < 70) {
        christmas_tick();
        k++;
    }
    assert(xmas_cd == 0);
    enemy->hp = 20;
    enemy->x = player->x + 45;
    enemy->y = player->y;
    enemy->angle = pi;
    christmas_throw();
    k = 0;
    while (k < 20 && xmas_balls[0].active == 1) {
        christmas_tick();
        k++;
    }
    assert(fabs(enemy->hp - (20.0 - XMAS_DAMAGE)) < 1e-9);
    assert(enemy->x > player->x + 45);   /* knocked away, but only slightly */

    /* pad touch position does not steer: the ball follows the fighter's aim. */
    k = 0;
    while (k < 70) { christmas_tick(); k++; }
    xmas_cd = 0;
    enemy->hp = 0;
    enemy->x = -500;
    enemy->y = -500;
    player->angle = pi / 4;
    christmas_pad_throw(christmas_pad_x(), christmas_pad_y() - christmas_pad_r());
    assert(xmas_balls[0].active == 1 && xmas_balls[0].vx > 0 && xmas_balls[0].vy > 0 &&
           fabs(xmas_balls[0].vx - xmas_balls[0].vy) < 1e-6);
    christmas_reset();

    /* the global new year event keeps its visuals for every account, including sanch. */
    stub_login_status = 2;
    snprintf(stub_login_nick, sizeof(stub_login_nick), "Sanch");
    assert(christmas_snowballs_on() == 1 && winter_theme_on() == 0);
    assert(christmas_pad_hit(christmas_pad_x(), christmas_pad_y()) == 1);
    assert(bpass_allowed() == 1 && candies_on() == 1 && bpass_rewards_allowed() == 1);
    assert(candy_awards_allowed() == 1);
    christmas_reset();
    {
        double shot_before = xmas_balls[0].shot;
        christmas_throw();
        assert(xmas_balls[0].active == 1 && xmas_balls[0].shot == shot_before + 1);
    }

    /* with the global flag off, even admins stay on the ordinary season. */
    theme_chosen = 0;
    stub_christmas = 0;
    snprintf(stub_login_nick, sizeof(stub_login_nick), "%s", ADMIN_NICK);
    assert(christmas_snowballs_on() == 0 && winter_theme_on() == 0 && christmas_active() == 0);
    assert(bpass_allowed() == 0 && bpass_rewards_allowed() == 0);
    snprintf(stub_login_nick, sizeof(stub_login_nick), "qwertyuiopajcb");
    assert(christmas_snowballs_on() == 0 && winter_theme_on() == 0);
    assert(admin_modifiers_allowed() == 1 && admin_gifts_allowed() == 0);

    /* a remote shot is simulated on the other clients with ebuc's limits. */
    stub_login_status = 0;
    stub_christmas = 1;
    game_state = ST_ONLINE;
    stub_net_slot = 0;
    for (i = 0; i < 4; i++) {
        stub_online[i] = 0;
        stub_xball[i] = 0;
        arr_set(remotes, i * remote_fields + 5, 0);
    }
    player->x = 5;
    player->y = 5;
    player->angle = pi / 4;
    christmas_reset();
    /* online throws publish the facing vector, not the tap offset on the pad. */
    christmas_pad_throw(christmas_pad_x(), christmas_pad_y() - christmas_pad_r());
    assert(stub_published_xball_dx > 0 && stub_published_xball_dy > 0 &&
           fabs(stub_published_xball_dx - stub_published_xball_dy) < 1e-6);
    christmas_reset();
    stub_online[1] = 1;
    stub_xball[1] = 1;
    stub_xbx[1] = 0.5;
    stub_xby[1] = 0.5;
    stub_xbdx[1] = 1;
    stub_xbdy[1] = 0;
    christmas_tick();
    assert(xmas_remote[1].on == 1);
    k = 0;
    while (k < 600 && xmas_remote[1].on == 1) {
        christmas_tick();
        assert(xmas_remote[1].bounces <= XMAS_MAX_BOUNCES + 2);
        k++;
    }
    assert(xmas_remote[1].on == 0);

    /* restore everything the rest of the suite may rely on. */
    for (i = 0; i < 4; i++) {
        stub_online[i] = 0;
        stub_xball[i] = 0;
        stub_xbdx[i] = 0;
        stub_xbdy[i] = 0;
    }
    christmas_reset();
    stub_christmas = 0;
    stub_login_status = saved_login;
    snprintf(stub_login_nick, sizeof(stub_login_nick), "%s", saved_nick);
    stub_net_slot = saved_slot;
    game_state = saved_state;
    finished = saved_finished;
    player_class = saved_cls;
    player->hp = saved_hp;
    player->x = saved_px;
    player->y = saved_py;
    player->angle = saved_pa;
    theme_mode = saved_theme_mode;
    theme_chosen = saved_theme_chosen;
    enemy->hp = saved_ehp;
    enemy->x = saved_ex;
    enemy->y = saved_ey;
    enemy->size = saved_esize;
    puts("christmas: ebuC physics, flat damage, full snowflake, central pad, global event OK");
}


/* with the internet switched off every live server feature falls back to the
 * ordinary game: no new year, no azumbuff, no flashsale, no event, no banner. */
static void test_offline_ordinary(void) {
    double saved_link = stub_link, saved_login = stub_login_status;
    double saved_xmas = stub_christmas, saved_ab = stub_azum_buff, saved_fs = stub_flash_sale;
    double saved_ev = stub_event_mode, saved_state = game_state;
    double saved_cls = player_class, saved_ecls = enemy_class;
    double saved_max = player->max_hp, saved_hp = player->hp;
    char saved_nick[sizeof(stub_login_nick)];
    snprintf(saved_nick, sizeof(saved_nick), "%s", stub_login_nick);

    player_class = CLASS_ORDINARY;
    enemy_class = CLASS_ORDINARY;
    game_state = ST_LOBBY;
    stub_link = 1;
    stub_login_status = 2;
    snprintf(stub_login_nick, sizeof(stub_login_nick), "%s", ADMIN_NICK);
    stub_christmas = 1;
    stub_azum_buff = 1;
    stub_flash_sale = 1;
    stub_event_mode = 3;
    azum_buff_active = 0;
    flash_sale_active = 0;
    assert(seasonal_content_allowed() == 1);
    assert(christmas_snowballs_on() == 1 && winter_theme_on() == 1);
    update_azum_buff();
    update_flash_sale();
    assert(azum_buff_active == 1 && flash_sale_active == 1);
    update_event();
    assert(event_mode == 3);

    /* one failed poll is enough: offline means the ordinary game. */
    stub_link = 0;
    assert(net_flags_reachable() == 0);
    assert(seasonal_content_allowed() == 0);
    assert(christmas_snowballs_on() == 0 && winter_theme_on() == 0 && christmas_active() == 0);
    update_azum_buff();
    update_flash_sale();
    assert(azum_buff_active == 0 && flash_sale_active == 0);
    update_event();
    assert(event_mode == 0);
    banner_t = 5;
    game_state = ST_ONLINE;
    update_banner();
    assert(banner_t == 0);

    stub_link = saved_link;
    stub_login_status = saved_login;
    snprintf(stub_login_nick, sizeof(stub_login_nick), "%s", saved_nick);
    stub_christmas = saved_xmas;
    stub_azum_buff = saved_ab;
    stub_flash_sale = saved_fs;
    stub_event_mode = saved_ev;
    azum_buff_active = 0;
    flash_sale_active = 0;
    event_mode = 0;
    game_state = saved_state;
    player_class = saved_cls;
    enemy_class = saved_ecls;
    player->max_hp = saved_max;
    player->hp = saved_hp;
    puts("offline: ordinary theme, no Christmas/buffs/sale/event/banner OK");
}
/* an explicit ordinary or halloween theme wipes every christmas visual from an
 * admin account. a guest who picks the new year theme while it is locked
 * keeps the ordinary look and sees the grey button in the cycle. */
static void test_admin_theme_clears_christmas(void) {
    double saved_link = stub_link, saved_login = stub_login_status;
    double saved_xmas = stub_christmas, saved_mode = theme_mode;
    double saved_chosen = theme_chosen, saved_candy = candy_enabled;
    double saved_lang = language, saved_state = game_state;
    double saved_snow_tex = snow_tex_ok, saved_jingle = christmas_jingle_ok;
    double saved_jingle_tried = christmas_jingle_tried;
    char saved_nick[sizeof(stub_login_nick)];
    snprintf(saved_nick, sizeof(saved_nick), "%s", stub_login_nick);

    stub_link = 1;
    stub_christmas = 1;   /* live christmas flag active while testing theme toggle */
    stub_login_status = 2;
    snprintf(stub_login_nick, sizeof(stub_login_nick), "%s", ADMIN_NICK);
    astra_ability_refresh();
    candy_enabled = 1;
    language = 1;
    snow_tex_ok = 1;
    christmas_jingle_ok = 1;
    christmas_jingle_tried = 1;
    theme_chosen = 0;
    theme_mode = 0;
    game_state = ST_LOBBY;

    /* no explicit choice yet: the holiday admin keeps the new year look. */
    assert(active_theme_mode() == 1 && winter_theme_on() == 1);
    assert(christmas_active() == 1 && christmas_menu_active() == 1);
    assert(christmas_music_active() == 1 && christmas_snowballs_on() == 1);
    assert(candies_on() == 1);
    apply_theme();
    assert((uint32_t)ui_purple == RGB(82,110,186));
    adm_reset_log();
    draw_lobby();
    assert(adm_has_text("С Новым годом!") == 0); /* no new year inscription anywhere */
    assert(adm_has_text(tr_candies()) == 1);
    game_state = ST_SOLO;
    draw_arena_background();
    assert(strcmp(last_ground, SNOW_TEX) == 0 && snow_active() == 1);

    /* ordinary theme chosen during the live event: visuals switch to ordinary
     * while live seasonal progression (candies, snowballs, bp) stays on. */
    theme_chosen = 1;
    theme_mode = 0;
    apply_theme();
    assert(active_theme_mode() == 0 && winter_theme_on() == 0);
    assert(christmas_active() == 0 && christmas_menu_active() == 0);
    assert(christmas_music_active() == 0 && christmas_snowballs_on() == 1);
    assert(candies_on() == 1 && snow_active() == 0);
    assert(christmas_snow_under_notice_active() == 0);
    assert(strcmp(arena_ground_tex(), GRASS) == 0);
    assert(strcmp(tr_theme_label(), "Тема: Обычная") == 0);
    assert((uint32_t)ui_purple == RGB(75,42,150));
    game_state = ST_LOBBY;
    adm_reset_log();
    draw_lobby();
    assert(adm_has_text("С Новым годом!") == 0);
    assert(adm_has_text(tr_candies()) == 1);
    assert(bpass_allowed() == 1);   /* earned progression is not deleted */

    /* a legacy saved halloween value is clamped back to the ordinary theme on
     * load and in the cycle (progress_rewards, menu_input); clamp it the same
     * way before the theme is applied. */
    theme_mode = 2;
    if (theme_mode > 1) {
        theme_mode = 0;
    }
    apply_theme();
    assert(active_theme_mode() == 0);
    assert(strcmp(tr_theme_label(), "Тема: Обычная") == 0);

    /* new year theme brings the holiday visuals back. */
    theme_mode = 1;
    apply_theme();
    assert(active_theme_mode() == 1 && winter_theme_on() == 1);
    assert(christmas_active() == 1 && christmas_snowballs_on() == 1);
    assert(candies_on() == 1 && (uint32_t)ui_purple == RGB(82,110,186));

    /* a guest selects new year while it is locked: the button is grey and
     * selected, but the game still draws the ordinary theme. */
    stub_christmas = 0;
    stub_login_status = 0;
    astra_ability_refresh();
    theme_chosen = 1;
    theme_mode = 1;
    apply_theme();
    assert(active_theme_mode() == 1 && winter_theme_on() == 0);
    assert(christmas_active() == 0 && strcmp(arena_ground_tex(), GRASS) == 0);
    assert(strcmp(tr_theme_label(), "Тема: Новогодняя (недоступна)") == 0);
    assert((uint32_t)ui_purple == RGB(75,42,150));
    game_state = ST_MODES;
    adm_reset_log();
    draw_modes();
    assert(adm_has_text("недоступна") == 1);
    {
        int grey = 0, i = 0;
        while (i < adm_color_n) {
            /* a grey is a grey: the disabled label uses one value for all
             * three channels. */
            if ((adm_colors[i] & 0xFFFFFFu) == 0xB4B4B4u) {
                grey = 1;
            }
            i = i + 1;
        }
        assert(grey == 1);   /* disabled button text colour */
    }
    /* the flag unlocks the very same selection without another press. */
    stub_christmas = 1;
    assert(winter_theme_on() == 1 && christmas_active() == 1);
    apply_theme();
    assert((uint32_t)ui_purple == RGB(82,110,186));

    stub_link = saved_link;
    stub_login_status = saved_login;
    stub_christmas = saved_xmas;
    theme_mode = saved_mode;
    theme_chosen = saved_chosen;
    candy_enabled = saved_candy;
    language = saved_lang;
    game_state = saved_state;
    snow_tex_ok = saved_snow_tex;
    christmas_jingle_ok = saved_jingle;
    christmas_jingle_tried = saved_jingle_tried;
    snprintf(stub_login_nick, sizeof(stub_login_nick), "%s", saved_nick);
    astra_ability_refresh();
    apply_theme();
    puts("Темы: кнопка на «Играть», серая зима без флага, у админа обычная/Новый год без новогоднего контента - OK");
}

/* regression coverage for the two text-pad super layout and each requested kit.
 * ordinary deliberately remains without a class super. */
static void test_two_super_kits(void) {
    screen_w = 1280;
    screen_h = 720;
    game_state = ST_SOLO;
    finished = 0;
    cheat_nocd = 0;
    double saved_dt = dt, saved_joy_dx = joy.dx, saved_joy_dy = joy.dy;
    assert(class_has_super(CLASS_ORDINARY) == 0);
    assert(battle_super_pad_r() == 51 && battle_super_pad_r() == battle_pad_r() * 0.85);
    assert(strcmp(super_label_for(CLASS_AZUM, 1), "Dash") == 0);
    assert(strcmp(super_label_for(CLASS_SANTA, 1), "Snowflake") == 0);
    assert(strcmp(super_label_for(CLASS_CODECRACKER, 2), "Cancel") == 0);

    player_class = CLASS_IZUM;
    reset_battle();
    assert(class_has_super(CLASS_IZUM) == 1 && strcmp(super_label_for(CLASS_IZUM, 2), "Reroll") == 0);
    assert(IZUM_BORROW_COUNT == 9 && fabs(izum_ability_cd_time - super_cd_time) < 1e-9 &&
           fabs(izum_reroll_cd_time - 2.5) < 1e-9);
    assert(strcmp(tr_class_izum_desc(), "IDK") == 0);

    izum_first_ability = IZUM_BORROW_DASH;
    fire_super();
    assert(dash_active == 1 && fabs(super_cd - izum_ability_cd_time) < 1e-9);

    reset_battle();
    izum_first_ability = IZUM_BORROW_SNOW;
    fire_super();
    assert(gift->active == 1 && fabs(super_cd - izum_ability_cd_time) < 1e-9 &&
           strcmp(stub_last_snd, "snowflake.wav") == 0);

    reset_battle();
    izum_first_ability = IZUM_BORROW_BACK;
    fire_super();
    assert(quick_dash_t > 0 && fabs(super_cd - izum_ability_cd_time) < 1e-9 &&
           strcmp(stub_last_snd, "back_dash.wav") == 0);

    reset_battle();
    izum_first_ability = IZUM_BORROW_TURRET;
    fire_super();
    assert(turret_count_alive() == 1 && fabs(super_cd - izum_ability_cd_time) < 1e-9 &&
           strcmp(stub_last_snd, "station.wav") == 0);
    double izum_turret_hp = arr_get(turret_hp, 0);
    double izum_hp = player->hp;
    assert(take_damage(1) == 0 && player->hp == izum_hp && arr_get(turret_hp, 0) == izum_turret_hp - 1);

    reset_battle();
    izum_first_ability = IZUM_BORROW_BALL;
    fire_super();
    assert(ball.active == 1 && fabs(super_cd - izum_ability_cd_time) < 1e-9 && super2_cd == 0 &&
           strcmp(stub_last_snd, "ball.wav") == 0);

    reset_battle();
    izum_first_ability = IZUM_BORROW_SHIELD;
    fire_super();
    assert(astra_parry_active() == 1 && fabs(super_cd - izum_ability_cd_time) < 1e-9 &&
           strcmp(stub_last_snd, "shield.wav") == 0);

    reset_battle();
    player->angle = 0;
    joy.dx = joy.dy = 0;
    double izum_strike_x = player->x;
    izum_first_ability = IZUM_BORROW_STRIKE;
    fire_super();
    assert(astra_state == 1 && fabs(super_cd - izum_ability_cd_time) < 1e-9 &&
           astra_ability_lunge_tx > izum_strike_x && strcmp(stub_last_snd, "strike.wav") == 0);
    tick_astra();
    assert(player->x > izum_strike_x); /* borrowed strike now performs astra's physical dash */

    reset_battle();
    izum_first_ability = IZUM_BORROW_OVERCLOCK;
    fire_super();
    assert(codecracker_super_active() == 1 && fabs(super_cd - izum_ability_cd_time) < 1e-9 &&
           strcmp(stub_last_snd, "overclock.wav") == 0);

    reset_battle();
    izum_first_ability = IZUM_BORROW_CANCEL;
    fire_super();
    assert(codecracker_super_t == 0 && quick_dash_t == 0 && super_cd == 0);
    codecracker_super_t = 2;
    fire_super();
    assert(codecracker_super_t == 0 && quick_dash_t > 0 && fabs(super_cd - izum_ability_cd_time) < 1e-9 &&
           strcmp(stub_last_snd, "cancel.wav") == 0);

    reset_battle();
    izum_first_ability = IZUM_BORROW_SHIELD;
    izum_reroll_cd = 0;
    double before_reroll = izum_first_ability;
    fire_super2();
    assert(fabs(izum_reroll_cd - 2.5) < 1e-9 && izum_first_ability >= 0 && izum_first_ability < IZUM_BORROW_COUNT &&
           izum_first_ability != before_reroll && strcmp(stub_last_snd, "reroll.wav") == 0);

    player_class = CLASS_AZUM;
    reset_battle();
    player->hp = 3;
    fire_super2();
    assert(azum_revived == 1 && player->hp == player->max_hp && revive_prot > 0);
    player->hp = 0;
    assert(try_revive() == 0); /* defeat is no longer an automatic life */

    player_class = CLASS_SANTA;
    reset_battle();
    player->angle = 0;
    joy.dx = 0;
    joy.dy = 0;
    fire_super2();
    assert(fabs(quick_dash_t - quick_dash_time * SANTA_BACK_DASH_SCALE) < 1e-9 && quick_dash_dx < -0.99 &&
           fabs(quick_dash_dy) < 1e-9 && super2_cd > 0);
    /* a completed back dash stays at its destination instead of carrying the
     * former facing velocity into the next ordinary movement frame. */
    dt = quick_dash_t;
    move_player();
    tick_quick_dash();
    double santa_x_after_dash = player->x;
    move_player();
    assert(fabs(player->x - santa_x_after_dash) < 1e-9 && player_vx == 0 && player_vy == 0);

    player_class = CLASS_EBUC;
    reset_battle();
    fire_super();
    assert(turret_count_alive() == 1);
    super2_cd = 0;
    ball_reset();
    fire_super2();
    assert(ball.active == 1); /* direct ball pad; no mode toggle */

    player_class = CLASS_ASTRA;
    reset_battle();
    fire_super();
    assert(astra_parry_active() == 1);
    astra_parry_t = 0;
    astra_grab_ready_t = ASTRA_STRIKE_WINDOW;
    fire_super2();
    assert(astra_state == 1 && astra_grab_ready_t == 0);

    player_class = CLASS_CODECRACKER;
    reset_battle();
    codecracker_super_t = 2;
    fire_super2();
    assert(codecracker_super_t == 0 && quick_dash_t > 0 && super_cd > 0);
    dt = saved_dt;
    joy.dx = saved_joy_dx;
    joy.dy = saved_joy_dy;
    game_state = ST_LOBBY;
    puts("two supers: smaller circular text pads and direct class actions OK");
}

static void test_shared_global_timing(void) {
    double saved_state = game_state, saved_link = stub_link, saved_event = stub_event_mode;
    double saved_event_ts = stub_event_ts, saved_banner_ts = stub_banner_ts;
    double saved_banner_at = stub_banner_at, saved_banner_until = stub_banner_until;
    long saved_wall = stub_wall_clock;

    game_state = ST_ONLINE;
    stub_link = 1;
    stub_banner_ts = 42;
    stub_banner_at = 100000;
    stub_banner_until = 106000;
    banner_seen_ts = 0;
    banner_t = 0;
    stub_wall_clock = 99;
    update_banner();
    assert(banner_t == 0); /* scheduled, but not visible early */
    stub_wall_clock = 100;
    update_banner();
    assert(fabs(banner_t - 6) < 1e-9);
    stub_wall_clock = 103;
    update_banner();
    assert(fabs(banner_t - 3) < 1e-9);
    stub_wall_clock = 106;
    update_banner();
    assert(banner_t == 0 && stub_banner_ts == 42); /* no client clears it for everyone */

    stub_event_mode = 1;
    stub_event_ts = 100000;
    stub_wall_clock = 103;
    event_t = 0;
    disco_t = 0;
    update_event();
    assert(fabs(event_t - 3) < 1e-9 && fabs(disco_t - 3) < 1e-9);

    game_state = saved_state;
    stub_link = saved_link;
    stub_event_mode = saved_event;
    stub_event_ts = saved_event_ts;
    stub_banner_ts = saved_banner_ts;
    stub_banner_at = saved_banner_at;
    stub_banner_until = saved_banner_until;
    stub_wall_clock = saved_wall;
    banner_t = 0;
    banner_seen_ts = 0;
    puts("global timing: banners and events share one online UTC window");
}

static void test_skin_metadata_matrix(void) {
    double classes[] = {
        CLASS_ORDINARY, CLASS_ORDINARY, CLASS_ORDINARY,
        CLASS_AZUM, CLASS_AZUM, CLASS_AZUM,
        CLASS_SANTA, CLASS_SANTA,
        CLASS_EBUC, CLASS_EBUC,
        CLASS_ASTRA, CLASS_ASTRA, CLASS_ASTRA,
        CLASS_CODECRACKER, CLASS_CODECRACKER
    };
    double skins[] = {
        SKIN_NORMAL, SKIN_SPECIAL, SKIN_GARLAND,
        SKIN_NORMAL, SKIN_ZOMBIE, SKIN_MEME,
        SKIN_NORMAL, SKIN_SPECIAL,
        SKIN_NORMAL, SKIN_SPECIAL,
        SKIN_NORMAL, SKIN_SPECIAL, SKIN_ASTRA_ARCTIC,
        SKIN_NORMAL, SKIN_PUPPET
    };
    double looks[] = {
        LOOK_ORDINARY, LOOK_GOLD, LOOK_ORDINARY_GARLAND,
        LOOK_AZUM, LOOK_ZOMBIE, LOOK_MEME,
        LOOK_SANTA, LOOK_SANTA_ARCTIC,
        LOOK_EBUC, LOOK_ELF,
        LOOK_ASTRA_BASE, LOOK_ASTRA, LOOK_ASTRA_ARCTIC,
        LOOK_ORDINARY, LOOK_CODECRACKER_LOUTKA
    };
    const char *names_en[] = {
        "Normal", "Pumpkin", "Garland",
        "Normal", "Zombie", "Meme",
        "Normal", "Arctic",
        "Normal", "Elf",
        "Normal", "Xastra", "Arctic",
        "Normal", "Puppet"
    };
    const char *names_ru[] = {
        "Обычный", "Тыква", "Гирлянда",
        "Обычный", "Зомби", "Мемный",
        "Обычный", "Арктический",
        "Обычный", "Эльф",
        "Обычный", "Xastra", "Арктическая",
        "Обычный", "Puppet"
    };
    const char *hints_en[] = {
        "", "Exclusive skin", "Battle Pass tier 5 reward",
        "", "Legends never die...", "Personal joke skin",
        "", "Battle Pass tier 12 reward",
        "", "Battle Pass tier 3 reward",
        "", "Unlocked with Astra", "Battle Pass tier 8 reward",
        "", "True Puppet reward"
    };
    const char *hints_ru[] = {
        "", "Эксклюзивный скин", "Награда 5-го уровня Баттл-пасса",
        "", "Легенды не умирают...", "Личный шуточный скин",
        "", "Награда 12-го уровня Баттл-пасса",
        "", "Награда 3-го уровня Баттл-пасса",
        "", "Открывается при покупке Астры", "Награда 8-го уровня Баттл-пасса",
        "", "Награда за True Puppet"
    };
    const size_t pair_count = sizeof(classes) / sizeof(classes[0]);
    double saved_language = language, saved_login = stub_login_status;
    char saved_nick[sizeof(stub_login_nick)];
    snprintf(saved_nick, sizeof(saved_nick), "%s", stub_login_nick);
    stub_login_status = 2;
    snprintf(stub_login_nick, sizeof(stub_login_nick), "%s", ADMIN_NICK);

    assert(skin_count_for(CLASS_ORDINARY) == 3 && skin_at_index(CLASS_ORDINARY, 2) == SKIN_GARLAND);
    assert(skin_count_for(CLASS_AZUM) == 3 && skin_at_index(CLASS_AZUM, 2) == SKIN_MEME);
    assert(skin_count_for(CLASS_SANTA) == 2 && skin_count_for(CLASS_EBUC) == 2);
    assert(skin_count_for(CLASS_ASTRA) == 3 && skin_at_index(CLASS_ASTRA, 2) == SKIN_ASTRA_ARCTIC);
    assert(skin_count_for(CLASS_CODECRACKER) == 2 && skin_count_for(CLASS_IZUM) == 0);

    language = 0;
    for (size_t i = 0; i < pair_count; i++) {
        assert(skin_valid_for_class(classes[i], skins[i]) == 1);
        assert(skin_listed_for(classes[i], skins[i]) == 1);
        assert(strcmp(skin_name_for(classes[i], skins[i]), names_en[i]) == 0);
        assert(strcmp(skin_hint_for(classes[i], skins[i]), hints_en[i]) == 0);
        assert(strcmp(tr_skins_note_for(classes[i], skins[i]), hints_en[i]) == 0);
        assert(class_look(classes[i], skins[i]) == looks[i]);
        if (!(classes[i] == CLASS_AZUM && skins[i] == SKIN_ZOMBIE)) {
            assert(strstr(skin_hint_for(classes[i], skins[i]), "Legends") == NULL);
        }
    }
    language = 1;
    for (size_t i = 0; i < pair_count; i++) {
        assert(strcmp(skin_name_for(classes[i], skins[i]), names_ru[i]) == 0);
        assert(strcmp(skin_hint_for(classes[i], skins[i]), hints_ru[i]) == 0);
        assert(strcmp(tr_skins_note_for(classes[i], skins[i]), hints_ru[i]) == 0);
        if (!(classes[i] == CLASS_AZUM && skins[i] == SKIN_ZOMBIE)) {
            assert(strstr(skin_hint_for(classes[i], skins[i]), "Легенды") == NULL);
        }
    }

    /* shared ids cannot import another class's name, requirement or preview. */
    {
        double bad_classes[] = { CLASS_ORDINARY, CLASS_AZUM, CLASS_SANTA, CLASS_EBUC,
                                 CLASS_ASTRA, CLASS_CODECRACKER };
        double bad_skins[] = { SKIN_MEME, SKIN_ASTRA_ARCTIC, SKIN_GARLAND, SKIN_GARLAND,
                               SKIN_MEME, SKIN_GARLAND };
        for (size_t i = 0; i < sizeof(bad_classes) / sizeof(bad_classes[0]); i++) {
            assert(skin_valid_for_class(bad_classes[i], bad_skins[i]) == 0);
            assert(skin_listed_for(bad_classes[i], bad_skins[i]) == 0);
            assert(skin_unlocked_for(bad_classes[i], bad_skins[i]) == 0);
            assert(strcmp(skin_name_for(bad_classes[i], bad_skins[i]), "") == 0);
            assert(strcmp(skin_hint_for(bad_classes[i], bad_skins[i]), "") == 0);
            assert(strcmp(tr_skins_note_for(bad_classes[i], bad_skins[i]), "") == 0);
            assert(class_look(bad_classes[i], bad_skins[i]) == class_look(bad_classes[i], SKIN_NORMAL));
        }
    }

    /* meme remains a valid azum id but is not listed for other accounts. */
    snprintf(stub_login_nick, sizeof(stub_login_nick), "%s", "ordinary_player");
    assert(skin_valid_for_class(CLASS_AZUM, SKIN_MEME) == 1);
    assert(skin_count_for(CLASS_AZUM) == 2 && skin_listed_for(CLASS_AZUM, SKIN_MEME) == 0);
    assert(strcmp(skin_name_for(CLASS_AZUM, SKIN_MEME), "") == 0);
    snprintf(stub_login_nick, sizeof(stub_login_nick), "%s", ADMIN_NICK);

    /* non-default cards show their own preview; meme azum uniquely uses its
     * dedicated original portrait instead of its in-battle fighter sprite. */
    {
        double saved_cls = player_class;
        const char *saved_ground = last_ground;
        for (size_t i = 0; i < pair_count; i++) {
            if (skins[i] == SKIN_NORMAL) continue;
            player_class = classes[i];
            double index = 0;
            while (index < skin_count_for(classes[i]) && skin_at_index(classes[i], index) != skins[i]) {
                index = index + 1;
            }
            assert(index < skin_count_for(classes[i]));
            last_ground = NULL;
            draw_skin_card(index);
            const char *expected = look_idle_tex(looks[i]);
            if (classes[i] == CLASS_AZUM && skins[i] == SKIN_MEME) expected = AZUM_MEME_AVATAR_TEX;
            if (classes[i] == CLASS_AZUM && skins[i] == SKIN_ZOMBIE) expected = AZUM_ZOMBIE_CARD_TEX;
            if (classes[i] == CLASS_EBUC && skins[i] == SKIN_SPECIAL) expected = EBUC_ELF_CARD_TEX;
            if (classes[i] == CLASS_ASTRA && skins[i] == SKIN_SPECIAL) expected = ASTRA_XASTRA_CARD_TEX;
            if (classes[i] == CLASS_ASTRA && skins[i] == SKIN_ASTRA_ARCTIC) expected = ASTRA_ARCTIC_CARD_TEX;
            assert(last_ground != NULL && strcmp(last_ground, expected) == 0);
        }
        player_class = saved_cls;
        last_ground = saved_ground;
    }

    /* achievement and battle pass metadata names the same class/skin reward,
     * and invalid indexes never fall through to legends or arctic santa. */
    language = 0;
    assert(achievement_bit(0) == ACH_LEGENDS && achievement_bit(5) == ACH_TRUE_PUPPET);
    assert(strcmp(achievement_title(5), "True Puppet") == 0);
    assert(strstr(achievement_desc(0), "Azum's Zombie skin") != NULL);
    assert(strstr(achievement_desc(5), "CodeCracker's Puppet skin") != NULL);
    assert(achievement_bit(6) == 0 && strcmp(achievement_title(6), "") == 0 &&
           strcmp(achievement_desc(6), "") == 0);
    assert(strcmp(bp_reward_text(3), "Elf ebuC") == 0);
    assert(strcmp(bp_reward_text(5), "Garland") == 0);
    assert(strcmp(bp_reward_text(8), "Arctic Astra") == 0);
    assert(strcmp(bp_reward_text(12), "Arctic Santa") == 0);
    assert(strcmp(bp_reward_text(0), "") == 0 && strcmp(bp_reward_text(13), "") == 0);
    language = 1;
    assert(strstr(achievement_desc(0), "скин «Зомби» для Азума") != NULL);
    assert(strstr(achievement_desc(5), "скин Puppet для CodeCracker") != NULL);
    assert(strcmp(bp_reward_text(3), "Эльф буК") == 0);
    assert(strcmp(bp_reward_text(5), "Гирлянда") == 0);
    assert(strcmp(bp_reward_text(8), "Арктическая Астра") == 0);
    assert(strcmp(bp_reward_text(12), "Арктический Дед Мороз") == 0);

    /* every unlock source is tied to its exact class/skin pair. in particular,
     * owning astra unlocks xastra, but not the tier-eight arctic skin. */
    {
        double saved_ach = achievement_mask, saved_bp = bp_claimed;
        double saved_gold = ordinary_gold_owned, saved_garland = ordinary_garland_owned;
        double saved_elf = ebuc_elf_owned, saved_arctic = astra_arctic_owned;
        double saved_astra_owned = class_owned_of(CLASS_ASTRA);
        double saved_santa_owned = class_owned_of(CLASS_SANTA);
        achievement_mask = 0;
        bp_claimed = 0;
        ordinary_gold_owned = 0;
        ordinary_garland_owned = 0;
        ebuc_elf_owned = 0;
        astra_arctic_owned = 0;
        set_class_owned(CLASS_ASTRA, 1);
        set_class_owned(CLASS_SANTA, 1);
        assert(skin_unlocked_for(CLASS_ORDINARY, SKIN_SPECIAL) == 0);
        assert(skin_unlocked_for(CLASS_ORDINARY, SKIN_GARLAND) == 0);
        assert(skin_unlocked_for(CLASS_AZUM, SKIN_ZOMBIE) == 0);
        assert(skin_unlocked_for(CLASS_AZUM, SKIN_MEME) == 1);
        assert(skin_unlocked_for(CLASS_SANTA, SKIN_SPECIAL) == 0);
        assert(skin_unlocked_for(CLASS_EBUC, SKIN_SPECIAL) == 0);
        assert(skin_unlocked_for(CLASS_ASTRA, SKIN_SPECIAL) == 1);
        assert(skin_unlocked_for(CLASS_ASTRA, SKIN_ASTRA_ARCTIC) == 0);
        assert(skin_unlocked_for(CLASS_CODECRACKER, SKIN_PUPPET) == 0);

        achievement_mask = (double)((int)ACH_LEGENDS | (int)ACH_TRUE_PUPPET);
        bp_claimed = 12;
        ordinary_gold_owned = 1;
        ordinary_garland_owned = 1;
        ebuc_elf_owned = 1;
        astra_arctic_owned = 1;
        assert(skin_unlocked_for(CLASS_ORDINARY, SKIN_SPECIAL) == 1);
        assert(skin_unlocked_for(CLASS_ORDINARY, SKIN_GARLAND) == 1);
        assert(skin_unlocked_for(CLASS_AZUM, SKIN_ZOMBIE) == 1);
        assert(skin_unlocked_for(CLASS_SANTA, SKIN_SPECIAL) == 1);
        assert(skin_unlocked_for(CLASS_EBUC, SKIN_SPECIAL) == 1);
        assert(skin_unlocked_for(CLASS_ASTRA, SKIN_ASTRA_ARCTIC) == 1);
        assert(skin_unlocked_for(CLASS_CODECRACKER, SKIN_PUPPET) == 1);

        achievement_mask = saved_ach;
        bp_claimed = saved_bp;
        ordinary_gold_owned = saved_gold;
        ordinary_garland_owned = saved_garland;
        ebuc_elf_owned = saved_elf;
        astra_arctic_owned = saved_arctic;
        set_class_owned(CLASS_ASTRA, saved_astra_owned);
        set_class_owned(CLASS_SANTA, saved_santa_owned);
    }

    /* the locked loutka click stores both halves of the identity. */
    {
        double saved_cls = player_class, saved_code_skin = codecracker_skin;
        double saved_ach = achievement_mask, saved_msg_t = skin_msg_t;
        double saved_msg_class = skin_msg_class, saved_msg_skin = skin_msg_skin;
        player_class = CLASS_CODECRACKER;
        codecracker_skin = SKIN_NORMAL;
        achievement_mask = 0;
        skin_msg_t = 0;
        pick_skin(1);
        assert(skin_msg_t == msg_time && skin_msg_class == CLASS_CODECRACKER && skin_msg_skin == SKIN_PUPPET);
        language = 0;
        assert(strcmp(tr_skins_note_for(skin_msg_class, skin_msg_skin), "True Puppet reward") == 0);
        assert(strstr(tr_skins_note_for(skin_msg_class, skin_msg_skin), "Legends") == NULL);
        language = 1;
        assert(strcmp(tr_skins_note_for(skin_msg_class, skin_msg_skin), "Награда за True Puppet") == 0);
        assert(strstr(tr_skins_note_for(skin_msg_class, skin_msg_skin), "Легенды") == NULL);
        player_class = saved_cls;
        codecracker_skin = saved_code_skin;
        achievement_mask = saved_ach;
        skin_msg_t = saved_msg_t;
        skin_msg_class = saved_msg_class;
        skin_msg_skin = saved_msg_skin;
    }

    language = saved_language;
    stub_login_status = saved_login;
    snprintf(stub_login_nick, sizeof(stub_login_nick), "%s", saved_nick);
    puts("skin metadata: all class/skin names, hints, unlocks, notes and looks OK");
}

/* result panels use the same rounded gradient face as buttons. */
static void assert_result_card_gradient(double result, uint32_t face) {
    finished = result;
    adm_reset_log();
    draw_result(result == 1 ? tr_victory() : tr_defeat());
    assert(stub_gradient_n == 1);
    assert(fabs(stub_gradient_x - (screen_w - 430) / 2) < 0.001);
    assert(fabs(stub_gradient_y - (screen_h / 2 - 125)) < 0.001);
    assert(fabs(stub_gradient_w - 430) < 0.001 && fabs(stub_gradient_h - 250) < 0.001);
    assert((stub_gradient_color & 0xFFFFFFu) == (face & 0xFFFFFFu));
}


int main(void) {
    state_create();
    state_ready = 1;
    assert(player && enemy && punch && gift && enemy_gift);
    assert(ST_LOBBY == 0 && ST_SOLO == 1 && ST_ONLINE == 5);
    /* fighters are born with the bare placeholder pool; reset_battle applies
     * the class pool and the round multiplier before any fight starts. */
    assert(player->hp == class_base_hp_for(CLASS_ORDINARY) &&
           enemy->hp == class_base_hp_for(CLASS_ORDINARY));
    assert(class_level_tbl && remote_punches && plates_candies && flake_cache);
    test_skin_metadata_matrix();
    test_shared_global_timing();
    /* leaderboard profiles format whole minutes only, promoting naturally to
     * hours and days without ever exposing seconds. */
    assert(strcmp(leaderboard_playtime_text(59), "0m") == 0);
    assert(strcmp(leaderboard_playtime_text(3661), "1h  1m") == 0);
    assert(strcmp(leaderboard_playtime_text(183845), "2d  3h  4m") == 0);
    /* a complete leaderboard-row tap opens its profile. the modal consumes
     * input and closes cleanly from the dimmed backdrop. */
    stub_lb_count = 1;
    leaderboard_profile = -1;
    touch_leaderboard(lb_x() + 10, lb_row_y(0) + 10, 0, 77);
    touch_leaderboard(lb_x() + 10, lb_row_y(0) + 10, 1, 77);
    assert(leaderboard_profile == 0);
    /* profile headings use the same styled-nickname path as leaderboard rows:
     * efy keeps the per-glyph gradient and verified names keep their badge. */
    snprintf(stub_lb_nick, sizeof(stub_lb_nick), "%s", "Efy");
    adm_reset_log();
    draw_leaderboard_profile();
    assert(adm_has_text("E") == 1 && adm_has_text("f") == 1 && adm_has_text("y") == 1);
    assert(adm_has_text("Efy") == 0 && adm_has_text("?") == 0);
    snprintf(stub_lb_nick, sizeof(stub_lb_nick), "%s", "USER");
    adm_reset_log();
    draw_leaderboard_profile();
    assert(adm_has_text("USER") == 1 && adm_circle_n > 0);
    touch_leaderboard(0, 0, 0, 78);
    touch_leaderboard(0, 0, 1, 78);
    assert(leaderboard_profile == -1);
    stub_lb_count = 0;
    stub_lb_nick[0] = 0;

    /* english is the fresh-install language; settings can cycle to russian. */
    assert(language == 0);
    assert(graphics_mode == 1); /* fresh settings begin with msaa. */
    assert(strcmp(tr_play(), "Play") == 0);
    language = 1;
    assert(strcmp(tr_play(), "Играть") == 0);
    language = 0;
    assert(strcmp(tr_play(), "Play") == 0);

    assert(class_count == 8 && CLASS_ASTRA == 4 && CLASS_CODECRACKER == 6 && CLASS_IZUM == 7 && CLASS_RUBY == 8);
    assert(fabs(lobby_music_gain - 0.65) < 1e-9); /* 35% quieter than the music setting */
    assert(winter_theme == 0 && winter_theme_on() == 0); /* the normal theme remains the default */
    assert(strcmp(tr_class_level_effect(CLASS_ASTRA, 1), tr_class_level_effect(CLASS_ASTRA, 1)) == 0);
    assert(strcmp(tr_class_level_effect(CLASS_ASTRA, 2), tr_class_level_effect(CLASS_ASTRA, 2)) == 0);
    assert(strcmp(tr_class_level_effect(CLASS_ASTRA, 3), tr_class_level_effect(CLASS_ASTRA, 3)) == 0);
    assert(punch_forward_offset == 19 && astra_grab_forward_offset == 19);
    assert(fabs(ASTRA_PARRY_TIME - 0.5) < 1e-9);
    assert(fabs(ASTRA_PARRY_SPEED_K - 0.90) < 1e-9);
    assert(fabs(ASTRA_STRIKE_UNLOCK_DELAY - 0.42) < 1e-9);
    assert(fabs(ASTRA_STRIKE_WINDOW - 0.85) < 1e-9);
    assert(fabs(ASTRA_PULLBACK_TIME) < 1e-9);
    assert(fabs(ASTRA_PULLBACK_DIST) < 1e-9);
    assert(fabs(ASTRA_DASH_TIME - 0.44) < 1e-9);
    assert(fabs(ASTRA_STRIKE_DELAY - 0.0) < 1e-9);
    assert(fabs(astra_ability_lunge_time - (ASTRA_STRIKE_DELAY + ASTRA_DASH_TIME)) < 1e-9);
    assert(fabs(astra_ability_lunge_dist - 245.0) < 1e-9);
    assert(astra_ability_lunge_dist < azum_dash_speed * azum_dash_time);
    assert(fabs(PUNCH_WINDUP) < 1e-9);          /* no attack windups */
    assert(fabs(punch_cooldown - 0.45) < 1e-9);
    assert(fabs(ASTRA_STRIKE_STUN - 0.65) < 1e-9);
    assert(fabs(ASTRA_STRIKE_DAMAGE - 4.5) < 1e-9);
    assert(class_cost_of(CLASS_AZUM) == 85);
    assert(class_cost_of(CLASS_SANTA) == 125);
    assert(class_cost_of(CLASS_EBUC) == 155);
    assert(class_cost_of(CLASS_ASTRA) == 175);
    assert(class_has_super(CLASS_ASTRA) == 1);
    assert(astra_cd_for(0) == 6);
    assert(astra_cd_for(1) < astra_cd_for(0));
    assert(astra_zone_reach(2) > astra_zone_reach(1));
    assert(astra_strike_damage_for(3) > astra_strike_damage_for(2));
    assert(strcmp(WINTER_JINGLE, "winter_lobby.wav") == 0);
    assert(strcmp(fighter_sprite(CLASS_ORDINARY, 0, SKIN_NORMAL), ORDINARY_TEX) == 0);
    assert(strcmp(fighter_sprite(CLASS_ORDINARY, 1, SKIN_NORMAL), PUNCH_TEX) == 0);
    /* astra keeps its dedicated battle sprites.  cards are a separate
     * presentation policy and use the shared placeholder outside combat. */
    assert(strcmp(fighter_sprite(CLASS_ASTRA, 0, SKIN_NORMAL), ASTRA_BASE_TEX) == 0);
    assert(strcmp(fighter_sprite(CLASS_ASTRA, 1, SKIN_NORMAL), ASTRA_BASE_PUNCH_TEX) == 0);
    assert(strcmp(fighter_sprite(CLASS_ASTRA, 0, SKIN_SPECIAL), ASTRA_TEX) == 0);
    assert(strcmp(fighter_sprite(CLASS_ASTRA, 1, SKIN_SPECIAL), ASTRA_PUNCH_TEX) == 0);
    FighterSpritePair astra_pair = look_sprite_pair(LOOK_ASTRA_BASE);
    assert(strcmp(astra_pair.idle, ASTRA_BASE_TEX) == 0 && strcmp(astra_pair.punch, ASTRA_BASE_PUNCH_TEX) == 0);
    assert(strcmp(class_card_tex(CLASS_ASTRA, SKIN_NORMAL), ASTRA_CARD_TEX) == 0);
    assert(strcmp(class_card_tex(CLASS_AZUM, SKIN_NORMAL), AZUM_CARD_TEX) == 0);
    assert(strcmp(class_card_tex(CLASS_RUBY, SKIN_NORMAL), RUBY_CARD_TEX) == 0);
    /* english is the current test language here. */
    assert(strcmp(class_name_of(CLASS_RUBY), "Ruby") == 0);
    language = 1;
    assert(strcmp(class_name_of(CLASS_RUBY), "Руби") == 0);
    language = 0;
    assert(strcmp(class_card_tex(CLASS_AZUM, SKIN_ZOMBIE), AZUM_ZOMBIE_CARD_TEX) == 0);
    assert(strcmp(class_card_tex(CLASS_EBUC, SKIN_NORMAL), PLACEHOLDER_CARD_TEX) == 0);
    assert(strcmp(class_card_tex(CLASS_CODECRACKER, SKIN_NORMAL), PLACEHOLDER_CARD_TEX) == 0);
    assert(strcmp(class_card_tex(CLASS_IZUM, SKIN_NORMAL), PLACEHOLDER_CARD_TEX) == 0);
    /* izum uses the ordinary fighter look in combat; the shared card never replaces battle art. */
    assert(strcmp(fighter_sprite(CLASS_IZUM, 0, SKIN_NORMAL), ORDINARY_TEX) == 0);
    assert(meme_skin_nick("USER") == 1 && meme_skin_nick("user") == 1);
    assert(meme_skin_nick("notUSER") == 0);
    /* normal santa stays unchanged. arctic santa is a separate skin pair. */
    assert(strcmp(fighter_sprite(CLASS_SANTA, 0, SKIN_NORMAL), SANTA_TEX) == 0);
    assert(strcmp(fighter_sprite(CLASS_SANTA, 1, SKIN_NORMAL), SANTA_PUNCH_TEX) == 0);
    assert(strcmp(SANTA_ARCTIC_PUNCH_TEX, "santa_arctic_punch.png") == 0);
    assert(strcmp(fighter_sprite(CLASS_SANTA, 0, SKIN_SPECIAL), SANTA_ARCTIC_TEX) == 0);
    assert(strcmp(fighter_sprite(CLASS_SANTA, 1, SKIN_SPECIAL), SANTA_ARCTIC_PUNCH_TEX) == 0);
    FighterSpritePair arctic_pair = look_sprite_pair(LOOK_SANTA_ARCTIC);
    assert(strcmp(arctic_pair.idle, SANTA_ARCTIC_TEX) == 0 &&
           strcmp(arctic_pair.punch, SANTA_ARCTIC_PUNCH_TEX) == 0);
    assert(strcmp(class_card_tex(CLASS_SANTA, SKIN_SPECIAL), SANTA_CARD_TEX) == 0);
    assert(class_has_super(CLASS_ASTRA) == 1 && player_max_hp_for(CLASS_ASTRA) == astra_hp * round_hp_mult());
    /* player base pools remain unchanged; an ordinary solo enemy has 21 hp. */
    assert(player_max_hp_for(CLASS_ORDINARY) == 20 * round_hp_mult() &&
           player_max_hp_for(CLASS_SANTA) == 20 * round_hp_mult());
    assert(fabs(enemy_base_hp * ORDINARY_ENEMY_HP_BONUS - 21.0) < 1e-9);
    assert(fabs(azum_hp - 10.0) < 1e-9 && astra_hp == 20 && ebuc_hp == 24 && enemy_base_hp == 20);
    assert(fabs(enemy_damage_mult_for(CLASS_ORDINARY) - ORDINARY_ENEMY_DAMAGE_BONUS) < 1e-9);
    assert(fabs(enemy_class_punch_damage_for(CLASS_ORDINARY, 0) - punch_damage * ORDINARY_ENEMY_DAMAGE_BONUS) < 1e-9);
    assert(fabs(class_hp_of(CLASS_ASTRA) - 19.0) < 1e-9);
    assert(max_level == 4 && level_base_cost == 50 && level_cost_step == 20 && level_cost(1) == 50 &&
           level_cost(2) == 70 && level_cost(3) == 90 && level_cost(4) == 110);
    assert(punch_damage == 1.5 && santa_damage == 0.25 && ebuc_damage == 1.0);
    assert(ebuc_universe_damage >= ebuc_hp);
    azum_tex_ok = azum_punch_tex_ok = 1;
    azum_zombie_tex_ok = azum_zombie_punch_tex_ok = 1;
    astra_arctic_tex_ok = astra_arctic_punch_tex_ok = 1;
    ordinary_garland_tex_ok = ordinary_garland_punch_tex_ok = 1;
    codecracker_loutka_tex_ok = codecracker_loutka_punch_tex_ok = 1;
    assert(strcmp(fighter_sprite(CLASS_AZUM, 0, SKIN_NORMAL), AZUM_TEX) == 0);
    assert(strcmp(fighter_sprite(CLASS_AZUM, 1, SKIN_NORMAL), AZUM_PUNCH_TEX) == 0);
    assert(strcmp(fighter_sprite(CLASS_AZUM, 0, SKIN_ZOMBIE), AZUM_ZOMBIE_TEX) == 0);
    assert(strcmp(fighter_sprite(CLASS_AZUM, 1, SKIN_ZOMBIE), AZUM_ZOMBIE_PUNCH_TEX) == 0);
    assert(strcmp(fighter_sprite(CLASS_ASTRA, 0, SKIN_ASTRA_ARCTIC), ASTRA_ARCTIC_TEX) == 0);
    assert(strcmp(fighter_sprite(CLASS_ASTRA, 1, SKIN_ASTRA_ARCTIC), ASTRA_ARCTIC_PUNCH_TEX) == 0);
    assert(strcmp(class_card_tex(CLASS_ASTRA, SKIN_ASTRA_ARCTIC), ASTRA_ARCTIC_CARD_TEX) == 0);
    FighterSpritePair azum_pair = look_sprite_pair(LOOK_AZUM);
    FighterSpritePair zombie_pair = look_sprite_pair(LOOK_ZOMBIE);
    FighterSpritePair arctic_astra_pair = look_sprite_pair(LOOK_ASTRA_ARCTIC);
    FighterSpritePair garland_pair = look_sprite_pair(LOOK_ORDINARY_GARLAND);
    FighterSpritePair loutka_pair = look_sprite_pair(LOOK_CODECRACKER_LOUTKA);
    assert(strcmp(loutka_pair.idle, CODECRACKER_LOUTKA_TEX) == 0 &&
           strcmp(loutka_pair.punch, CODECRACKER_LOUTKA_PUNCH_TEX) == 0);
    assert(strcmp(garland_pair.idle, ORDINARY_GARLAND_TEX) == 0 &&
           strcmp(garland_pair.punch, ORDINARY_GARLAND_PUNCH_TEX) == 0);
    assert(strcmp(azum_pair.idle, AZUM_TEX) == 0 && strcmp(azum_pair.punch, AZUM_PUNCH_TEX) == 0);
    assert(strcmp(zombie_pair.idle, AZUM_ZOMBIE_TEX) == 0 &&
           strcmp(zombie_pair.punch, AZUM_ZOMBIE_PUNCH_TEX) == 0);
    assert(strcmp(arctic_astra_pair.idle, ASTRA_ARCTIC_TEX) == 0 &&
           strcmp(arctic_astra_pair.punch, ASTRA_ARCTIC_PUNCH_TEX) == 0);
    resolve_fighter_look(FLOOK_ME, CLASS_ORDINARY, SKIN_NORMAL);
    assert(fighter_look_of(FLOOK_ME) == LOOK_ORDINARY);
    assert(strcmp(look_tex(fighter_look_of(FLOOK_ME), fighter_pose_of(FLOOK_ME, 1)), PUNCH_TEX) == 0);
    resolve_fighter_look(FLOOK_ME, CLASS_AZUM, SKIN_NORMAL);
    assert(fighter_look_of(FLOOK_ME) == LOOK_AZUM);
    assert(strcmp(look_tex(fighter_look_of(FLOOK_ME), fighter_pose_of(FLOOK_ME, 1)), AZUM_PUNCH_TEX) == 0);
    /* user's selection is available locally and the online remote fighter
     * renders the same meme idle/punch pair from their reported skin. */
    snprintf(stub_login_nick, sizeof(stub_login_nick), "USER");
    resolve_fighter_look(FLOOK_ME, CLASS_AZUM, SKIN_MEME);
    assert(fighter_look_of(FLOOK_ME) == LOOK_MEME);
    assert(strcmp(look_tex(fighter_look_of(FLOOK_ME), 0), AZUM_MEME_TEX) == 0);
    assert(strcmp(look_tex(fighter_look_of(FLOOK_ME), 1), AZUM_MEME_PUNCH_TEX) == 0);
    snprintf(stub_nicks[0], sizeof(stub_nicks[0]), "USER");
    resolve_fighter_look(FLOOK_REMOTE, CLASS_AZUM, SKIN_MEME);
    assert(fighter_look_of(FLOOK_REMOTE) == LOOK_MEME);
    assert(strcmp(look_tex(fighter_look_of(FLOOK_REMOTE), 0), AZUM_MEME_TEX) == 0);
    assert(strcmp(look_tex(fighter_look_of(FLOOK_REMOTE), 1), AZUM_MEME_PUNCH_TEX) == 0);
    resolve_fighter_look(FLOOK_ME, CLASS_CODECRACKER, SKIN_PUPPET);
    assert(fighter_look_of(FLOOK_ME) == LOOK_CODECRACKER_LOUTKA);
    assert(strcmp(look_tex(fighter_look_of(FLOOK_ME), 0), CODECRACKER_LOUTKA_TEX) == 0);
    assert(strcmp(look_tex(fighter_look_of(FLOOK_ME), 1), CODECRACKER_LOUTKA_PUNCH_TEX) == 0);
    resolve_fighter_look(FLOOK_REMOTE, CLASS_CODECRACKER, SKIN_PUPPET);
    assert(fighter_look_of(FLOOK_REMOTE) == LOOK_CODECRACKER_LOUTKA);
    stub_login_nick[0] = 0;
    stub_nicks[0][0] = 0;
    /* local, solo-enemy and online fighters share one restrained light strength
     * even when their classes or skins differ. */
    {
        double saved_state = game_state;
        game_state = ST_SOLO;
        player_class = CLASS_ORDINARY;
        ordinary_gold_skin = SKIN_NORMAL;
        enemy_class = CLASS_ORDINARY;
        enemy_skin = SKIN_NORMAL;
        finished = 0;
        death_reset();
        resolve_fighter_look(FLOOK_ME, player_class, current_skin());
        resolve_fighter_look(FLOOK_BOT, enemy_class, enemy_skin);
        sunlight_draws = 0;
        draw_player_body_layer();
        draw_enemy_body();
        assert(sunlight_draws == 2);
        assert(fabs(sunlight_strengths[0] - 0.70) < 1e-6 &&
               fabs(sunlight_strengths[1] - 0.70) < 1e-6);
        draw_fighter_body(180, 90, 0, LOOK_AZUM, 0, 1);
        assert(sunlight_draws == 3 && fabs(sunlight_strengths[2] - 0.70) < 1e-6);
        assert(fabs(fighter_sunlight_strength(LOOK_ORDINARY) -
                    fighter_sunlight_strength(LOOK_SANTA_ARCTIC)) < 1e-9);
        game_state = saved_state;
    }
    assert(remote_fields == 12);

    assert(rects_overlap(0, 0, 1, 0, 10, 10, 15, 0, 1, 0, 10, 10) == 1);
    assert(rects_overlap(0, 0, 1, 0, 10, 10, 25, 0, 1, 0, 10, 10) == 0);
    assert(circle_hits_box(0, 0, 5, 8, 0, 0, 4) == 1);
    assert(circle_hits_box(0, 0, 2, 8, 0, 0, 4) == 0);

    /* the virtual stick now gives full directional speed beyond its small
     * deadzone: near-center and rim positions travel the same distance. */
    joy.x = 120;
    joy.y = 90;
    joy.r = 70;
    joy_id = -1;
    player_class = CLASS_ORDINARY;
    player->x = 160;
    player->y = 90;
    player_vx = 0;
    player_vy = 0;
    player_stop_from = 0;
    joy_touch(joy.x + 14, joy.y, 0, 7);
    assert(fabs(joy.dx - 1) < 1e-9 && fabs(joy.dy) < 1e-9);
    move_player();
    double near_stick_move = player->x - 160;
        /* acceleration: the first frame from a standstill moves less than a steady walk. */
    double first_step = near_stick_move;
    player->x = 160;
    move_player();
    double second_step = player->x - 160;
    assert(second_step > first_step);
    player->x = 160;
    player_vx = 0;
    player_vy = 0;
    player_stop_from = 0;
    joy_touch(joy.x + joy.r, joy.y, 2, 7);
    assert(fabs(joy.dx - 1) < 1e-9 && fabs(joy.dy) < 1e-9);
    move_player();
    assert(fabs((player->x - 160) - near_stick_move) < 1e-9);
    player->x = 160;
    player_vx = 0;
    player_vy = 0;
    player_stop_from = 0;
    joy_touch(joy.x + 5, joy.y, 2, 7);
    assert(joy.dx == 0 && joy.dy == 0);
    move_player();
    assert(fabs(player->x - 160) < 1e-9);
    joy_touch(joy.x + 5, joy.y, 1, 7);

        /* braking: a released stick does not stop the cube in the same frame, it
         * fades the speed over walk_stop_time. */
    {
        joy_touch(joy.x + joy.r, joy.y, 0, 9);
        double frames_to_stop = 0;
        player->x = 160;
        player_vx = 0;
        player_vy = 0;
        player_stop_from = 0;
        if (joy_id < 0) joy_touch(joy.x + joy.r, joy.y, 0, 9);
        while (frames_to_stop < 60) {
            move_player();
            frames_to_stop = frames_to_stop + 1;
            if (frames_to_stop > 30) break;
            if (player_vx >= player_walk_speed() - 0.01) break;
        }
        assert(fabs(player_vx - player_walk_speed()) < 0.5);
        joy_touch(joy.x + joy.r, joy.y, 1, 9);
        assert(joy.dx == 0 && joy.dy == 0);
        player_stop_from = 0;
        frames_to_stop = 0;
        player->x = 160;
        while (frames_to_stop < 60 && fabs(player_vx) > 0.001) {
            move_player();
            frames_to_stop = frames_to_stop + 1;
        }
                /* at dt = 1/60 this is 5 frames, about 0.08 s */
        assert(frames_to_stop >= 4 && frames_to_stop <= 8);
        move_player();
        assert(fabs(player_vx) < 1e-9);
    }

    player->x = 400;
    player->y = 400;
    enemy->x = 399;
    enemy->y = 400;
    enemy->angle = 0.75;
    assert(punch_hits_enemy(player->x, player->y, 1, 0, punch_reach, punch_width) == 0);
    assert(astra_zone_hits_enemy(player->x, player->y, 1, 0, 0) == 0);
    enemy->x = 470;
    assert(punch_hits_enemy(player->x, player->y, 1, 0, punch_reach, punch_width) == 1);
    assert(astra_zone_hits_enemy(player->x, player->y, 1, 0, 0) == 1);

    winter_theme = 0;
    snow_tex_ok = 1;
    game_state = ST_SOLO;
    ground_tiles = ground_fills = 0;
    draw_arena_background();
    assert(ground_tiles > 0 && ground_fills == 1);
    assert(last_ground_fill == (uint32_t)grass_ground_rgb);
    assert(strcmp(last_ground, GRASS) == 0);

    ground_texture_missing = 1;
    ground_tiles = ground_fills = 0;
    draw_arena_background();
    assert(ground_tiles == 0 && ground_fills == 1);
    ground_texture_missing = 0;

    /* every player can select and use the new year theme while the seasonal flag is on. */
    stub_christmas = 1;
    winter_theme = 1;
    theme_mode = 1;
    theme_chosen = 1;
    stub_login_status = 0;
    astra_ability_ok = 0;
    assert(dev_access() == 0 && seasonal_content_allowed() == 1 && winter_theme_on() == 1 && candies_on() == 1);
    assert(class_visible(CLASS_SANTA) == 1);
    ground_tiles = ground_fills = 0;
    draw_arena_background();
    assert(strcmp(last_ground, SNOW_TEX) == 0);
    stub_login_status = 2;
    snprintf(stub_login_nick, sizeof(stub_login_nick), "%s", ADMIN_NICK);
    astra_ability_refresh();
    assert(dev_access() == 1 && seasonal_content_allowed() == 1 && winter_theme_on() == 1 && candies_on() == 1);
    assert(class_visible(CLASS_SANTA) == 1);
    ground_tiles = ground_fills = 0;
    draw_arena_background();
    assert(ground_tiles > 0 && ground_fills == 1);
    assert(strcmp(last_ground, SNOW_TEX) == 0);
    assert(snow_active() == 1);
    assert(christmas_active() == 1);
    assert(christmas_menu_active() == 0);
    /* developer access stays on through the winter/candy sections below;
     * the admin-login section further down refreshes it from credentials. */

    /* the lobby gradient is one smooth wash in every theme: hundreds of ~2 px
     * bands instead of the old thirty 14 px strips. */
    double saved_w = screen_w;
    double saved_h = screen_h;
    double saved_winter = winter_theme;
    screen_w = 1080;
    screen_h = 2400;
    winter_theme = 0;
    ground_tiles = ground_fills = 0;
    screen_fill();
    assert(ground_fills >= 1 + bg_gradient_h / 2);
    winter_theme = 1;
    ground_tiles = ground_fills = 0;
    screen_fill();
    assert(ground_fills >= 1 + bg_gradient_h / 2);
    winter_theme = saved_winter;
    screen_w = saved_w;
    screen_h = saved_h;

    game_state = ST_LOBBY;
    warn_open = 1;
    studio_open = 0;
    christmas_jingle_ok = 1;
    assert(snow_active() == 0);
    /* the startup notice and transitions do not pause the snow clock. */
    assert(christmas_menu_active() == 1);
    assert(christmas_music_active() == 1);
    christmas_snow_t = 0;
    update_christmas_snow();
    assert(christmas_snow_t > 0);
    t_fade = 0.5;
    t_dir = 1;
    update_christmas_snow();
    t_fade = 0;
    t_dir = 0;
    assert(christmas_snow_t >= 2 * dt);
    assert(christmas_menu_flakes == 46);
    assert(event_flakes == 58 && event_rain_drops == 10 && event_hail_particles == 8);
    assert(christmas_menu_rain_drops == 8 && christmas_menu_hail_particles == 6);
    winter_rain_draws = winter_hail_draws = 0;
    draw_winter_precipitation();
    assert(winter_rain_draws == (int)event_rain_drops && winter_hail_draws == (int)event_hail_particles);

    /* startup notice open and fully opaque: the epilepsy warning keeps every
     * flake under its panel, and nothing is ever drawn above its text. */
    snowflake_draws = 0;
    snowflake_tinted = 0;
    warn_open = 1;
    warn_a = 1;
    assert(christmas_snow_under_notice_active() == 0 && christmas_snow_over_notice_active() == 0);
    draw_christmas_under_notices();
    assert(snowflake_draws == 0);
    draw_christmas_over_notices();
    assert(snowflake_draws == 0);

    /* the panel is fading: the lobby - and its snow - shows through beneath it,
     * still never on top of the legal text, and still in the lobby layout. */
    warn_a = 0.4;
    assert(christmas_snow_under_notice_active() == 1 && christmas_snow_over_notice_active() == 0);
    snowflake_draws = 0;
    snowflake_tinted = 0;
    winter_rain_draws = winter_hail_draws = 0;
    draw_christmas_under_notices();
    /* the bundled flake texture is blue; the lobby snow has to be tinted white
     * so the winter menu shows white flakes instead of blue blobs. */
    assert(snowflake_draws == (int)christmas_menu_flakes && snowflake_tinted == (int)christmas_menu_flakes);
    assert(winter_rain_draws == (int)christmas_menu_rain_drops &&
           winter_hail_draws == (int)christmas_menu_hail_particles);
    /* menu snow is tinted opaque white; alpha 0 is the engine's opaque form. */
    assert((snowflake_tint_color & 0xFFFFFFu) == 0xFFFFFFu);
    /* the over-pass is inactive while the warning still shows, so the count
     * does not change. */
    draw_christmas_over_notices();
    assert(snowflake_draws == (int)christmas_menu_flakes);
    warn_a = 1;

    /* snow falls across the full width in both passes - the button column
     * included, since the snow is drawn behind the buttons now. closing the
     * splash must not move any flake: the over-pass at zero opacity has to
     * match the lobby layout exactly. */
    {
        int saved_w = screen_w;
        int saved_h = screen_h;
        double saved_t = christmas_snow_t;
        double lo = 0;
        double hi = 0;
        double lobby_x[64];
        int centre_over = 0;
        int centre_lobby = 0;
        int handoff_mismatch = 0;
        int k = 0;

        assert(christmas_menu_flakes <= 64);
        screen_w = 1080;
        screen_h = 2400;
        lo = menu_x() - 30;
        hi = menu_x() + btn_w + 30;
        for (k = 0; k < 200; k++) {
            int j = 0;
            christmas_snow_t = 1.0 + k * 0.173;

            studio_open = 0;
            studio_a = 0;
            warn_open = 0;
            warn_a = 0;
            snowflake_centre_n = 0;
            draw_christmas_under_notices();
            assert(snowflake_centre_n == (int)christmas_menu_flakes);
            for (j = 0; j < snowflake_centre_n; j++) {
                lobby_x[j] = snowflake_centres[j];
                if (lobby_x[j] >= lo && lobby_x[j] <= hi) {
                    centre_lobby++;
                }
            }

            studio_open = 1;
            studio_a = 0;
            snowflake_centre_n = 0;
            draw_christmas_over_notices();
            assert(snowflake_centre_n == (int)christmas_menu_flakes);
            for (j = 0; j < snowflake_centre_n; j++) {
                double d = snowflake_centres[j] - lobby_x[j];
                if (d > 1e-3 || d < -1e-3) {
                    handoff_mismatch++;
                }
            }

            studio_a = 1;
            snowflake_centre_n = 0;
            draw_christmas_over_notices();
            assert(snowflake_centre_n == (int)christmas_menu_flakes);
            for (j = 0; j < snowflake_centre_n; j++) {
                if (snowflake_centres[j] >= lo && snowflake_centres[j] <= hi) {
                    centre_over++;
                }
            }
        }
        /* the button column is about 31% of a 1080 px screen; flakes reach it
         * in both passes, so require at least 10% of draws there. */
        assert(centre_lobby >= 200 * (int)christmas_menu_flakes / 10);
        assert(handoff_mismatch == 0);
        assert(centre_over >= 200 * (int)christmas_menu_flakes / 10);

        screen_w = saved_w;
        screen_h = saved_h;
        christmas_snow_t = saved_t;
        studio_open = 0;
        studio_a = 0;
        warn_open = 1;
        warn_a = 1;
    }

    /* a transition curtain over the studio splash: no flakes are drawn above
     * black, and the epilepsy warning is never snowed over either. */
    studio_open = 1;
    studio_a = 1;
    t_fade = 0.5;
    t_dir = 1;
    snowflake_draws = 0;
    assert(christmas_snow_over_notice_active() == 0);
    assert(christmas_snow_under_notice_active() == 0);
    draw_christmas_over_notices();
    assert(snowflake_draws == 0);
    studio_open = 0;
    studio_a = 0;
    warn_open = 1;
    warn_a = 1;
    snowflake_draws = 0;
    draw_christmas_under_notices();
    assert(snowflake_draws == 0);
    t_fade = 0;
    t_dir = 0;

    /* notice closed: flakes draw beneath the curtain and keep drawing through a fade. */
    warn_open = 0;
    assert(christmas_snow_under_notice_active() == 1 && christmas_snow_over_notice_active() == 0);
    snowflake_draws = 0;
    draw_christmas_under_notices();
    assert(snowflake_draws == (int)christmas_menu_flakes);
    t_fade = 0.5;
    t_dir = 1;
    snowflake_draws = 0;
    draw_christmas_under_notices();
    assert(snowflake_draws == (int)christmas_menu_flakes);
    t_fade = 0;
    t_dir = 0;

    /* the studio splash is an opaque notice too. */
    studio_open = 1;
    assert(christmas_snow_under_notice_active() == 0 && christmas_snow_over_notice_active() == 1);
    studio_open = 0;

    t_fade = 0;
    t_dir = 0;
    studio_open = 0;
    warn_open = 1;
    /* the jingle must take over even while the startup notice is visible; do
     * not let either lobby loop block it. */
    music_ok = 1;
    music_level = 1;
    lobby_playing = 1;
    winter_playing = 0;
    winter_loop_calls = 0;
    update_christmas_jingle();
    assert(lobby_playing == 0 && winter_playing == 1);
    assert(winter_loop_calls == 1 && music_level == 0);
    update_music();
    assert(lobby_playing == 0);
    /* the saved new year theme and music are available to regular players. */
    winter_theme = 0;
    stub_login_status = 0;
    update_christmas_jingle();
    assert(winter_playing == 1);
    stub_login_status = 2;
    /* disco event: the game plays our own loop - never a third-party recording -
     * and it cuts the lobby theme while the fight runs. */
    assert(strcmp(DISCO_MUSIC, "disco_01_roller_rink_sunset.wav") == 0);
    disco_ok = 0;
    disco_level = 0;
    disco_playing = 0;
    disco_loop_calls = 0;
    disco_vol = 0;
    lobby_music_current = LOBBY_MUSIC;
    lobby_playing = 1;
    ambient_playing = 0;
    game_state = ST_ONLINE;
    finished = 0;
    event_mode = 1;
    assert(disco_should_play() == 1);
    update_disco_music();
    assert(disco_ok == 1 && disco_playing == 1 && lobby_playing == 0);
    assert(disco_loop_calls == 1);
    for (int f = 0; f < 30; f++) {
        update_disco_music();
    }
    /* the loop is never restarted on a tick, only faded up once. */
    assert(disco_loop_calls == 1 && disco_vol > 0.2);
    assert(disco_music_blocks() == 1);
    /* outside the event nothing of it stays: the level falls to zero and stops. */
    event_mode = 0;
    for (int f = 0; f < 60; f++) {
        update_disco_music();
    }
    assert(disco_level == 0 && disco_playing == 0 && disco_music_blocks() == 0);
    /* solo fight with event 1 plays it too. */
    game_state = ST_SOLO;
    event_mode = 1;
    update_disco_music();
    assert(disco_playing == 1);
    event_mode = 0;
    game_state = ST_LOBBY;
    finished = 0;
    for (int f = 0; f < 60; f++) {
        update_disco_music();
    }
    assert(disco_playing == 0);
    /* azum against astra uses the bundled eclipse of two theme; ambient music
     * stays silent during every fight. */
    game_state = ST_SOLO;
    player_class = CLASS_AZUM;
    enemy_class = CLASS_ASTRA;
    ambient_level = 0;
    update_ambient();
    assert(ambient_playing == 0);
    game_state = ST_LOBBY;
    player_class = CLASS_ORDINARY;
    enemy_class = CLASS_ORDINARY;
    winter_theme = 1;
    warn_open = 0;

    /* candies appear by fading in only: same place, same size, alpha 0 -> 1. */
    {
        double cx = 0;
        double cy = 0;
        double x0 = 0;
        double y0 = 0;
        candy_enabled = 1;
        arr_set(candy_pick, 0, 0);
        cx = arr_get(candy_x, 0);
        cy = arr_get(candy_y, 0);
        candy_tex_ok = 1;
        arr_set(candy_t, 0, 0);
        candy_draws = 0;
        draw_candies();
        assert(candy_draws == 0);

        arr_set(candy_t, 0, candy_pop_time * 0.05);
        candy_alpha_drawn = -1;
        candy_scale_drawn = -1;
        draw_candies();
        assert(candy_draws == 1);
                /* scale arrives as a float, so compare with a tolerance */
        assert(candy_scale_drawn > candy_scale - 1e-5 && candy_scale_drawn < candy_scale + 1e-5);
        assert(candy_alpha_drawn > 0 && candy_alpha_drawn < 0.2);
        x0 = candy_x_drawn;
        y0 = candy_y_drawn;
        assert(fabs(x0 - cx) < 1e-3 && fabs(y0 - cy) < 1e-3);

        arr_set(candy_t, 0, candy_pop_time * 0.5);
        candy_scale_drawn = -1;
        draw_candies();
        assert(candy_scale_drawn > candy_scale - 1e-5 && candy_scale_drawn < candy_scale + 1e-5);
        assert(candy_alpha_drawn > 0.4 && candy_alpha_drawn < 1);
                /* no growth and no fly-in: same place as at the start of the appearance. */
        assert(fabs(candy_x_drawn - x0) < 1e-3 && fabs(candy_y_drawn - y0) < 1e-3);

        arr_set(candy_t, 0, candy_pop_time);
        candy_scale_drawn = -1;
        draw_candies();
        assert(candy_scale_drawn > candy_scale - 1e-5 && candy_scale_drawn < candy_scale + 1e-5);
        assert(candy_alpha_drawn > 0.99);
        assert(fabs(candy_x_drawn - x0) < 1e-3 && fabs(candy_y_drawn - y0) < 1e-3);

                /* no texture - the same alpha channel in the circle colour. */
        candy_tex_ok = 0;
        arr_set(candy_t, 0, candy_pop_time * 0.05);
        candy_circle_color = 0;
        draw_candies();
        assert(((candy_circle_color >> 24) & 0xff) > 0 && ((candy_circle_color >> 24) & 0xff) < 60);
        assert((candy_circle_color & 0x00FFFFFF) == 0x00FF4081);
        assert(fabs(candy_x_drawn - cx) < 1e-3 && fabs(candy_y_drawn - cy) < 1e-3);
        arr_set(candy_t, 0, candy_pop_time);
        candy_circle_color = 0;
        draw_candies();
        assert(((candy_circle_color >> 24) & 0xff) > 250);
        candy_tex_ok = 0;
    }

    /* ordinary punch strips are tightened equally for local/remote players
     * and the solo bot; supers keep their separate geometry. */
    assert(punch_reach == 82 && punch_width == 82);
    assert(enemy_punch_reach == 82 && enemy_punch_width == 82);

    /* character rank is hidden xp: every completed win or loss grants exactly
     * 2 xp once, three battles make rank 1, and characters progress alone. */
    {
        int fight;
        double saved_language = language;
        memset(stub_class_rank_xp, 0, sizeof(stub_class_rank_xp));
        ach_toast_bit = 0;
        ach_toast_t = 0;
        rank_toast_t = 0;
        game_state = ST_SOLO;
        player_class = CLASS_ASTRA;
        cheat_stain = 0;
        cups = 100;
        for (fight = 0; fight < 3; fight++) {
            finished = 0;
            cups_awarded = 0;
            finish_game(fight == 1 ? 2 : 1);
            finish_game(1); /* repeated result rendering must not grant again */
        }
        assert(stub_class_rank_xp[(int)CLASS_ASTRA] == 6);
        assert(class_rank_of(CLASS_ASTRA) == 1);
        assert(rank_toast_class == CLASS_ASTRA && rank_toast_value == 1 && rank_toast_t == ACH_TOAST_DURATION);
        assert(stub_class_rank_xp[(int)CLASS_ORDINARY] == 0);

        /* achievement and rank use one queued banner that slides from the top.
         * achievement has priority; rank appears as soon as it has finished. */
        language = 1;
        show_achievement_toast(ACH_FIRST_WIN);
        ach_toast_t = ACH_TOAST_DURATION - ACH_TOAST_FADE_IN;
        adm_reset_log();
        draw_achievement_toast();
        assert(adm_has_text("Достижение выполнено") == 1 && adm_has_text("Ранг повышен") == 0);
        ach_toast_t = 0;
        rank_toast_t = ACH_TOAST_DURATION - ACH_TOAST_FADE_IN;
        adm_reset_log();
        draw_achievement_toast();
        assert(adm_has_text("Ранг повышен") == 1 && adm_has_text("Астра Ранг 1") == 1);
        assert(adm_has_text("?") == 0);
        assert(adm_rr_color_n > 0 && (adm_rr_colors[0] & 0xFFFFFFu) == ((uint32_t)ui_purple & 0xFFFFFFu));

        stub_class_rank_xp[(int)CLASS_ASTRA] = 599;
        finished = 0;
        cups_awarded = 0;
        finish_game(2);
        assert(stub_class_rank_xp[(int)CLASS_ASTRA] == 600);
        assert(class_rank_of(CLASS_ASTRA) == 100);
        assert(rank_toast_value == 100);
        language = saved_language;
        ach_toast_t = 0;
        rank_toast_t = 0;
    }

    /* flawless victory requires full health and no incoming hit. */
    {
        game_state = ST_SOLO;
        finished = 0;
        cups_awarded = 0;
        achievement_mask = 0;
        player_class = CLASS_ORDINARY;
        player->max_hp = 10;
        player->hp = 10;
        player_was_hit = 0;
        enemy->hp = 0;
        finish_game(1);
        assert(has_achievement(ACH_FIRST_WIN) == 1);
        assert(has_achievement(ACH_LAST_HP) == 1);

        /* the former one-hp condition no longer qualifies. */
        finished = 0;
        cups_awarded = 0;
        achievement_mask = 0;
        player->hp = 1;
        player_was_hit = 0;
        finish_game(1);
        assert(has_achievement(ACH_LAST_HP) == 0);

        /* being healed back to full does not erase damage taken earlier. */
        finished = 0;
        cups_awarded = 0;
        achievement_mask = 0;
        player->hp = 10;
        player_was_hit = 0;
        assert(take_damage(1) == 0);
        assert(player_was_hit == 1 && player->hp < player->max_hp);
        player->hp = player->max_hp;
        finish_game(1);
        assert(player->hp == player->max_hp);
        assert(has_achievement(ACH_LAST_HP) == 0);

        /* ebuc's turret shield absorbs damage, which still disqualifies ach_last_hp. */
        finished = 0;
        cups_awarded = 0;
        achievement_mask = 0;
        player_class = CLASS_EBUC;
        player->max_hp = ebuc_hp;
        player->hp = player->max_hp;
        player_was_hit = 0;
        arr_clear(turret_x);
        arr_clear(turret_y);
        arr_clear(turret_hp);
        arr_clear(turret_maxhp);
        arr_clear(turret_spawn_t);
        arr_push(turret_x, player->x);
        arr_push(turret_y, player->y);
        arr_push(turret_hp, 5);
        arr_push(turret_maxhp, 5);
        arr_push(turret_spawn_t, 0);
        assert(take_damage(1) == 0);
        assert(player->hp == player->max_hp);
        assert(arr_get(turret_hp, 0) == 4);
        assert(player_was_hit == 1);
        finish_game(1);
        assert(has_achievement(ACH_LAST_HP) == 0);

        assert(achievement_count() == 6);
        assert(achievement_bit(3) == ACH_LAST_HP);
        assert(achievement_bit(4) == ACH_EAX229);
        finished = 0;
        cups_awarded = 0;
        achievement_mask = 0;
        player_class = CLASS_ORDINARY;
        player->max_hp = 10;
        player->hp = 10;
        player_was_hit = 0;
        enemy->hp = 10;
        arr_clear(turret_x);
        arr_clear(turret_y);
        arr_clear(turret_hp);
        arr_clear(turret_maxhp);
        arr_clear(turret_spawn_t);
    }

    /* leaving the game (game_bye, called when the activity pauses or stops):
     * half of the exits stay silent, the rest say one of the three farewells,
     * and the nick line needs a logged-in account. */
    {
        int i = 0;
        int silent = 0;
        int sorry = 0;
        int cubes = 0;
        int nick_line = 0;
        int empty_nick = 0;
        int other = 0;
        game_state = ST_LOBBY;
        warn_open = 0;
        studio_open = 0;
        t_dir = 0;
        t_fade = 0;
        language = 1;
        stub_login_status = 2;
        snprintf(stub_login_nick, sizeof(stub_login_nick), "%s", "Дима");
        for (i = 0; i < 4000; i++) {
            bye_calls = 0;
            last_bye[0] = 0;
            game_bye();
            if (bye_calls == 0) {
                silent++;
                continue;
            }
            assert(bye_calls == 1);
            if (strcmp(last_bye, "Нам жаль что вы вышли, удачи!") == 0) {
                sorry++;
            } else if (strcmp(last_bye, "Пока, кубы будут вас ждать!") == 0) {
                cubes++;
            } else if (strcmp(last_bye, "Пока, Дима, удачи!") == 0) {
                nick_line++;
            } else {
                other++;
            }
        }
        assert(other == 0);
        /* a 50/50 roll over 4000 exits, with a wide band for the random draw. */
        assert(silent > 1700 && silent < 2300);
        assert(sorry > 400 && cubes > 400 && nick_line > 400);

                /* without an account the nick line is never picked: no "bye, , good luck!". */
        stub_login_nick[0] = 0;
        empty_nick = 0;
        for (i = 0; i < 4000; i++) {
            bye_calls = 0;
            last_bye[0] = 0;
            game_bye();
            if (bye_calls == 1 && strstr(last_bye, ", , ") != NULL) {
                empty_nick++;
            }
        }
        assert(empty_nick == 0);

        /* the english wording follows the language setting. */
        language = 0;
        snprintf(stub_login_nick, sizeof(stub_login_nick), "%s", "Dima");
        other = 0;
        for (i = 0; i < 4000; i++) {
            bye_calls = 0;
            last_bye[0] = 0;
            game_bye();
            if (bye_calls == 0) {
                continue;
            }
            if (strcmp(last_bye, "Sorry that you left, good luck!") != 0 &&
                strcmp(last_bye, "Bye, the cubes will be waiting for you!") != 0 &&
                strcmp(last_bye, "Bye, Dima, good luck!") != 0) {
                other++;
            }
        }
        assert(other == 0);

        /* back in the lobby closes the game, but the farewell itself is said by
         * the lifecycle hook (game_bye): one goodbye per exit, whichever way the
         * player leaves - back button, swipe-up gesture, swipe out of recents.
         * an ordinary back from a sub-screen only returns to the lobby. */
        language = 1;
        game_state = ST_LOBBY;
        bye_calls = 0;
        assert(logic_back() == 0);
        assert(bye_calls == 0);
        game_state = ST_SETTINGS;
        assert(logic_back() == 1);
        assert(bye_calls == 0);
        t_dir = 0;
        t_target = ST_LOBBY;
        game_state = ST_LOBBY;
    }

    /* the ordinary astra class now always uses the fast ability kit. */
    assert(astra_ability_of(CLASS_ASTRA, SKIN_NORMAL) == 1);
    assert(astra_ability_of(CLASS_ASTRA, SKIN_SPECIAL) == 1);
    assert(astra_ability_of(CLASS_AZUM, SKIN_SPECIAL) == 0);
    assert(admin_slot("DIMASI4EK229") == 1);
    assert(admin_slot("QWERTYUIOPAJCB") == 0);
    assert(admin_slot("qwertyuiopajcb") == 0);
    assert(admin_slot("regular_player") == 0);
    assert(admin_slot("Efy") == 0 && admin_slot("efy") == 0);
    /* special nicks carry plain rgb colours; alpha 0 is the engine's opaque. */
    assert(((uint32_t)admin_color_of("EFY", 0xFFFFFFFFu) & 0xFFFFFFu) == 0xFFD54Au);
    assert(((uint32_t)admin_head_color_of("efy", 0xFFFFFFFFu) & 0xFFFFFFu) == 0xB388FFu);
    assert(nick_shimmers("eFy") == 1);
    assert(efy_gradient_color(0, 0, 0) != efy_gradient_color(1, 0, 2));
    {
        double saved_efy_shimmer = gift_shimmer_t;
        gift_shimmer_t = 0;
        adm_reset_log();
        draw_styled_nick("Efy", 10, 10, 0xFFFFFFFFu, 0.6);
        int e_nick_gold = 0, e_nick_purple = 0, e_nick_white = 0;
        for (int ci = 0; ci < adm_color_n; ci++) {
            /* gradient glyphs are plain rgb; alpha 0 is the engine's opaque. */
            uint32_t rgb = adm_colors[ci] & 0xFFFFFFu;
            if (rgb == 0xFFC733u) e_nick_gold = 1;
            if (rgb == 0xFFFFFFu) e_nick_white = 1;
            if (((rgb >> 8) & 255u) < 128u && (rgb & 255u) > 192u) e_nick_purple = 1;
        }
        assert(e_nick_gold == 1 && e_nick_purple == 1 && e_nick_white == 0);
        adm_reset_log();
        draw_overhead_nick("Efy", 100, 100, 0xFFFFFFFFu);
        assert(adm_color_n == 3 && adm_colors[0] != 0xFFFFFFFFu && adm_colors[2] != 0xFFFFFFFFu);
        gift_shimmer_t = saved_efy_shimmer;
    }
    /* user carries the verified checkmark badge without inheriting admin rights. */
    assert(nick_has_verified_badge("Dimasi4ek229") == 1);
    assert(nick_has_verified_badge("USER") == 1 && nick_has_verified_badge("user") == 1);
    assert(nick_has_verified_badge("notUSER") == 0 && nick_has_verified_badge("regular_player") == 0);
    assert(admin_slot("USER") == 0 && admin_slot("user") == 0);
    assert(nick_badge_size("USER", 0.6) > 0);
    assert(nick_render_width("USER", 0.6) > text_ink_width("USER") * 0.6);
    {
        stub_circle_color = 0;
        draw_styled_nick("USER", 10, 10, 0xFFFFFFFFu, 0.6);
        assert(stub_circle_color == 0xFF3898E8u);
        stub_circle_color = 0;
        draw_overhead_nick("user", 100, 100, 0xFFFFFFFFu);
        assert(stub_circle_color == 0xFF3898E8u);
    }
        /* dev rights come from the profile (nick), not the password: the password
         * can be changed as often as you like, the right stays; only nick and login
         * matter. */
    stub_login_status = 2;
    snprintf(stub_login_nick, sizeof(stub_login_nick), "%s", ADMIN_NICK);
    snprintf(stub_login_pass, sizeof(stub_login_pass), "%s", "test");
    astra_ability_refresh();
    assert(astra_ability_allowed() == 1);
    assert(astra_ability_is_dev() == 1);
    assert(acct_is_admin_nick() == 1);
    snprintf(stub_login_pass, sizeof(stub_login_pass), "%s", "completely-different");
    astra_ability_refresh();
    assert(astra_ability_allowed() == 1 && astra_ability_is_dev() == 1);
    snprintf(stub_login_nick, sizeof(stub_login_nick), "%s", "regular_player");
    astra_ability_refresh();
    assert(astra_ability_allowed() == 0 && astra_ability_is_dev() == 0);
    assert(acct_is_admin_nick() == 0);
    snprintf(stub_login_nick, sizeof(stub_login_nick), "%s", "qwertyuiopajcb");
    astra_ability_refresh();
    assert(astra_ability_allowed() == 0 && astra_ability_is_dev() == 0 && is_admin() == 0);
    assert(acct_is_admin_nick() == 0 && admin_modifiers_allowed() == 1);
    stub_login_status = 0;
    astra_ability_refresh();
    assert(astra_ability_allowed() == 0 && astra_ability_is_dev() == 0);
    stub_login_status = 2;
    snprintf(stub_login_nick, sizeof(stub_login_nick), "%s", ADMIN_NICK);
    astra_ability_refresh();
    assert(astra_ability_allowed() == 1);

    player_class = CLASS_ASTRA;
    player_level = 0;
    set_class_owned(CLASS_ASTRA, 1);
    assert(astra_ability_on() == 1 && astra_ability_local() == 1);
    assert(class_skin_of(CLASS_ASTRA) == SKIN_NORMAL && current_skin() == SKIN_NORMAL);
    assert(class_owned_of(CLASS_ASTRA) == 1 && class_visible(CLASS_ASTRA) == 1);
    assert(strcmp(class_name_of(CLASS_ASTRA), tr_class_astra()) == 0);
    assert(fabs(astra_ability_max_hp_for(CLASS_ASTRA, 1) - astra_hp * 0.95 * round_hp_mult()) < 1e-9);
    assert(astra_ability_max_hp_for(CLASS_ASTRA, 1) < astra_hp * round_hp_mult());
    assert(astra_ability_max_hp_for(CLASS_AZUM, 1) ==
           azum_hp * PLAYER_AZUM_HP_FACTOR * round_hp_mult());
    assert(enemy_astra_ability_max_hp_for(CLASS_AZUM, 1) == azum_hp * round_hp_mult());
    assert(fabs(astra_ability_punch_damage_for(CLASS_ASTRA, 0, 1) -
                punch_damage * PLAYER_DAMAGE_BONUS * 0.93) < 1e-9);
    assert(astra_ability_punch_damage_for(CLASS_ASTRA, 0, 1) <
           astra_ability_punch_damage_for(CLASS_ASTRA, 0, 0));
    assert(fabs(astra_ability_punch_damage_net(CLASS_ASTRA, 0, SKIN_NORMAL) -
                astra_ability_punch_damage_for(CLASS_ASTRA, 0, 1)) < 1e-9);
    assert(fabs(class_hp_of(CLASS_ASTRA) - astra_hp * 0.95 * round_hp_mult()) < 1e-9);
    assert(fabs(class_power_of(CLASS_ASTRA) - punch_damage * PLAYER_DAMAGE_BONUS * 0.93) < 1e-9);
    classes_scroll = 0;
    codecracker_refresh();
    assert(class_visible(CLASS_CODECRACKER) == 1 && astra_ability_allowed() == 1);
    assert(player_max_hp_for(CLASS_CODECRACKER) == 16 * round_hp_mult() && codecracker_hp == 16);
    assert(codecracker_speed_mult == 3.5 && fabs(codecracker_touch_damage - 2.16) < 1e-9 && codecracker_touch_heal == 0.8);
    assert(codecracker_super_time == 8 && codecracker_super_absorb == 0.65 && codecracker_touch_cd == 0.25);
    assert(codecracker_super_cd == 4);
    assert(enemy_codecracker_hp == 11 && enemy_codecracker_speed_mult == 2.85 &&
           enemy_codecracker_super_time == 6.5 && enemy_codecracker_super_cd == 4.25 &&
           fabs(enemy_codecracker_touch_damage - 1.305) < 1e-9 && enemy_codecracker_touch_heal == 0.50 &&
           enemy_codecracker_touch_interval == 0.37);
    assert(class_has_super(CLASS_CODECRACKER) == 1 && codecracker_super_active() == 0);
    player_class = CLASS_CODECRACKER;
    codecracker_super_t = codecracker_super_time;
    assert(codecracker_super_active() == 1);
    {
        double keep_dt = dt;
        double keep_cd = super_cd;
        dt = 0.05;
        super_cd = 0;
        codecracker_super_t = 1;
        codecracker_tick_super_timer();
        assert(codecracker_super_t > 0 && super_cd == 0);
        codecracker_super_t = 0.03;
        codecracker_tick_super_timer();
        assert(codecracker_super_t == 0 && super_cd == codecracker_super_cd_for(player_level));
        super_cd = keep_cd;
        codecracker_super_t = codecracker_super_time;
        dt = keep_dt;
    }
    assert(fabs(player_walk_speed() - joy_speed * CUBE_SPEED_MULT * WALK_SPEED_FACTOR * 1.05 * (1 - 0.25 * player_low_hp_amount()) * codecracker_speed_mult * admin_cheat_speed_mult()) < 1e-6);
    {
        double hp_before = player->hp;
        player->max_hp = codecracker_hp;
        player->hp = codecracker_hp;
        take_damage(2);
        assert(fabs(player->hp - (codecracker_hp - 0.7)) < 1e-9);
        player->hp = hp_before;
    }
    codecracker_super_t = 0;
    assert(fabs(player_walk_speed() - joy_speed * CUBE_SPEED_MULT * WALK_SPEED_FACTOR * 1.05 * (1 - 0.25 * player_low_hp_amount()) * admin_cheat_speed_mult()) < 1e-6);
    {
        double ordinary_lv = class_level_of(CLASS_ORDINARY);
        double ordinary_un = class_unlocked_of(CLASS_ORDINARY);
        set_class_progress(CLASS_ORDINARY, 1, 2);
        set_class_progress(CLASS_CODECRACKER, 3, 3);
        assert(class_level_of(CLASS_ORDINARY) == 1 && class_unlocked_of(CLASS_ORDINARY) == 2);
        assert(class_level_of(CLASS_CODECRACKER) == 3 && class_unlocked_of(CLASS_CODECRACKER) == 3);
        player_class = CLASS_CODECRACKER;
        sync_selected_class();
        assert(player_level == 3 && levels_unlocked == 3);
        player_class = CLASS_ORDINARY;
        sync_selected_class();
        assert(player_level == 1 && levels_unlocked == 2);
        set_class_progress(CLASS_ORDINARY, ordinary_lv, ordinary_un);
        set_class_progress(CLASS_CODECRACKER, 0, 0);
    }
    {
        assert(fabs(codecracker_bite_damage(0) - codecracker_touch_damage * PLAYER_DAMAGE_BONUS) < 1e-9);
        assert(fabs(codecracker_bite_damage(1) - codecracker_touch_damage * 1.10 * PLAYER_DAMAGE_BONUS) < 1e-9);
        assert(fabs(codecracker_bite_damage(3) - codecracker_bite_damage(1)) < 1e-9);
        /* each overclock hit decays damage down to the 40% minimum floor. */
        assert(codecracker_bite_damage_hit(1, 0) > codecracker_bite_damage_hit(1, 1));
        assert(codecracker_bite_damage_hit(1, 1) > codecracker_bite_damage_hit(1, 2));
        assert(fabs(codecracker_bite_damage_hit(1, 4) - codecracker_bite_damage(1) * 0.40) < 1e-9);
        assert(fabs(codecracker_bite_damage_hit(1, 10) - codecracker_bite_damage(1) * 0.40) < 1e-9);
        assert(codecracker_super_cd_for(0) == codecracker_super_cd);
        assert(codecracker_super_cd_for(1) == codecracker_super_cd);
        assert(codecracker_super_cd_for(2) == 3 && codecracker_super_cd_for(3) == 3);
        assert(codecracker_absorb_for(0) == codecracker_super_absorb);
        assert(codecracker_absorb_for(2) == codecracker_super_absorb);
        assert(codecracker_absorb_for(3) == 0.75);
        int saved_language = language;
        language = 0;
        assert(strcmp(tr_class_level_effect(CLASS_CODECRACKER, 1), "Overclock: contact damage +10%") == 0);
        language = 1;
        assert(strcmp(tr_class_level_effect(CLASS_CODECRACKER, 1), "Разгон: урон касанием +10%") == 0);
        language = saved_language;
        assert(strcmp(tr_class_level_effect(CLASS_CODECRACKER, 1),
                      tr_class_level_effect(CLASS_ORDINARY, 1)) != 0);
        assert(strcmp(tr_class_level_effect(CLASS_CODECRACKER, 2),
                      tr_class_level_effect(CLASS_ORDINARY, 2)) != 0);
        assert(strcmp(tr_class_level_effect(CLASS_CODECRACKER, 3),
                      tr_class_level_effect(CLASS_ORDINARY, 3)) != 0);
        player_class = CLASS_CODECRACKER;
        player_level = 3;
        codecracker_super_t = codecracker_super_time;
        player->max_hp = codecracker_hp;
        player->hp = codecracker_hp;
        take_damage(2);
        assert(fabs(player->hp - (codecracker_hp - 0.5)) < 1e-9);
        player_level = 0;
        player->hp = codecracker_hp;
        take_damage(2);
        assert(fabs(player->hp - (codecracker_hp - 0.7)) < 1e-9);
        codecracker_super_t = 0;
    }
    /* ability sounds: every ability plays its own effect, and the zombie
     * azum skin swaps both of its sounds for the custom zombie ones. */
    {
        player_class = CLASS_AZUM;
        azum_skin = SKIN_NORMAL;
        start_punch_now();
        assert(strcmp(stub_last_snd, "punch.wav") == 0);
        azum_skin = SKIN_ZOMBIE;
        start_punch_now();
        assert(strcmp(stub_last_snd, "zombie_punch.wav") == 0);
        start_dash_now();
        assert(strcmp(stub_last_snd, "zombie_dash.wav") == 0);
        azum_skin = SKIN_NORMAL;
        start_dash_now();
        assert(strcmp(stub_last_snd, "dash.wav") == 0);
        player_class = CLASS_CODECRACKER;
        punch_left = 0;
        punch_cd = 0;
        super_cd = 0;
        codecracker_super_t = 0;
        fire_super();
        assert(strcmp(stub_last_snd, "overclock.wav") == 0);
        codecracker_super_t = 0;
        player_class = CLASS_SANTA;
        punch_left = 0;
        punch_cd = 0;
        super_cd = 0;
        fire_super();
        assert(strcmp(stub_last_snd, "snowflake.wav") == 0);
        assert(gift->active == 1); /* santa launches immediately */
        gift->active = 0; /* the immediate santa cast finishes before testing ebuc's station */
        player_class = CLASS_EBUC;
        punch_left = 0;
        punch_cd = 0;
        super_cd = 0;
        fire_super();
        assert(strcmp(stub_last_snd, "station.wav") == 0);
        assert(turret_count_alive() > 0); /* ebuc's station appears immediately */
        player_class = CLASS_EBUC;
        super2_cd = 0;
        ball_reset();
        assert(ball_fire() == 1 && strcmp(stub_last_snd, "ball.wav") == 0);
        ball_reset();
        player_class = CLASS_ASTRA;
        player->hp = 18;
        finished = 0;
        stub_last_snd[0] = 0;
        start_astra_parry_now();
        assert(strcmp(stub_last_snd, "shield.wav") == 0);
        start_grab_now();
        assert(strcmp(stub_last_snd, "strike.wav") == 0);
        astra_state = 0;
        astra_punch_t = 0;
        player_class = CLASS_ORDINARY;
        super_cd = 0;
    }
    /* victory and defeat cards use the button gradient in the classic,
     * purple, and frosty new year palettes. */
    {
        double saved_mode = theme_mode, saved_chosen = theme_chosen;
        double saved_link = stub_link, saved_christmas = stub_christmas;
        new_theme = 0;
        theme_mode = 0;
        theme_chosen = 1;
        stub_link = 0;
        stub_christmas = 0;
        apply_theme();
        assert((uint32_t)result_face_color() == RGB(174,82,132));
        assert_result_card_gradient(1, RGB(174,82,132));
        assert_result_card_gradient(2, RGB(174,82,132));

        new_theme = 1;
        apply_theme();
        assert((uint32_t)result_face_color() == RGB(75,42,150));
        assert_result_card_gradient(1, RGB(75,42,150));
        assert_result_card_gradient(2, RGB(75,42,150));

        theme_mode = 1;
        theme_chosen = 1;
        stub_link = 1;
        stub_christmas = 1;
        apply_theme();
        assert((uint32_t)result_face_color() == RGB(82,110,186));
        assert_result_card_gradient(1, RGB(82,110,186));
        assert_result_card_gradient(2, RGB(82,110,186));

        stub_link = saved_link;
        stub_christmas = saved_christmas;
        theme_mode = saved_mode;
        theme_chosen = saved_chosen;
        apply_theme();
        finished = 0;
    }
    /* emerald tint cycles through rainbow hues and the renderer uses that color. */
    {
        double saved_shimmer = gift_shimmer_t;
        gift_shimmer_t = 0;
        uint32_t c0 = gift_emerald_tint();
        gift_shimmer_t = 1.25;
        uint32_t c1 = gift_emerald_tint();
        gift_shimmer_t = 2.50;
        uint32_t c2 = gift_emerald_tint();
        assert(gift_rarity(4) == 3 && strcmp(gift_tex(4), "gift_emerald.png") == 0);
        assert(c0 != c1 && c1 != c2 && c0 != c2);
        emerald_tint_draws = 0;
        gift_icon(4, 8, 9, 48);
        assert(emerald_tint_draws == 1 && last_emerald_tint == c2);
        gift_shimmer_t = saved_shimmer;
    }
    /* ccp gift tab has 8 rows (tabs + 5 gifts + nick + grant) without any hue picker. */
    {
        int saved_w = screen_w, saved_h = screen_h;
        screen_w = 1280;
        screen_h = 720;
        admin_tab = 1;
        admin_gift_choice = 4;
        assert(fabs(admin_content_h() - (9 * admin_row_h() + 8 * admin_gap())) < 1e-9);
        snprintf(admin_gift_target, sizeof(admin_gift_target), "%s", "tester");
        admin_gift_busy = 0;
        double grant_y = admin_content_top() + 8 * (admin_row_h() + admin_gap()) + admin_row_h() / 2;
        admin_panel_press(admin_panel_x() + admin_pad() + 20, grant_y);
        assert(admin_gift_busy == 1);
        admin_gift_busy = 0;
        admin_gift_target[0] = 0;
        admin_tab = 0;
        screen_w = saved_w;
        screen_h = saved_h;
    }
    player_class = CLASS_ORDINARY;
    assert(class_owned_of(CLASS_CODECRACKER) == 0 && class_visible(CLASS_CODECRACKER) == 1);
    assert(class_base_cost_of(CLASS_CODECRACKER) == 550 && class_cost_of(CLASS_CODECRACKER) == 550);
    assert(strcmp(class_desc_of(CLASS_CODECRACKER), "MOL Edits...") == 0);
    /* admin gets shop classes without spending cups; persistence still saves ownership. */
    cups = 100;
    stub_last_codecracker = 0;
    pick_class(CLASS_CODECRACKER);
    assert(cups == 100 && class_owned_of(CLASS_CODECRACKER) == 1 && player_class == CLASS_CODECRACKER);
    assert(stub_last_codecracker == 1);
    player_class = CLASS_ORDINARY;
    assert(class_owned_of(CLASS_CODECRACKER) == 1 && class_visible(CLASS_CODECRACKER) == 1);
    assert(visible_class_at(5) == CLASS_CODECRACKER);
    assert(visible_class_at(6) == CLASS_IZUM && class_visible(CLASS_IZUM) == 1);
    screen_w = 320;
    assert(classes_page_size() == 1 && classes_scroll_needed() == 1);
    assert(classes_scroll == 0 && visible_class_at(5) == CLASS_CODECRACKER);
    classes_scroll_by(100000);
    assert(classes_scroll == classes_scroll_max() && classes_scroll > 0);
    classes_scroll_by(-100000);
    assert(classes_scroll == 0);
    screen_w = 600;
    assert(classes_page_size() == 3 && classes_scroll_needed() == 1);
    assert(visible_class_at(5) == CLASS_CODECRACKER);
    classes_scroll = 0;
    screen_w = 900;
    assert(classes_page_size() == 5 && classes_scroll_needed() == 1);
    double swipe_y = classes_top() + class_card_h / 2;
    double swipe_x = classes_card_x(0) + classes_card_w() / 2;
    double selected_before_swipe = player_class;
    assert(classes_swipe_zone(swipe_x, swipe_y) == 1);
    touch_classes(swipe_x, swipe_y, 0, 7);
    touch_classes(swipe_x - 100, swipe_y, 2, 7);
    touch_classes(swipe_x - 100, swipe_y, 1, 7);
    assert(classes_scroll > 0 && player_class == selected_before_swipe);
    double scroll_after_drag = classes_scroll;
    swipe_x = classes_card_x(1) + classes_card_w() / 2;
    touch_classes(swipe_x, swipe_y, 0, 7);
    touch_classes(swipe_x + 100, swipe_y, 2, 7);
    touch_classes(swipe_x + 100, swipe_y, 1, 7);
    assert(classes_scroll < scroll_after_drag && player_class == selected_before_swipe);
    double had_astra_access = astra_ability_ok;
    astra_ability_ok = 0;
    assert(classes_visible_count() == 7 + ruby_allowed() && classes_scroll_needed() == 1); /* legacy santa and izum remain visible; ruby is owner-only. */
    assert(classes_swipe_zone(swipe_x, swipe_y) == 1);
    astra_ability_ok = had_astra_access;
    codecracker_refresh();
    classes_scroll = 0;
    screen_w = 320;
    player_class = CLASS_ASTRA;
    progress_normalize();
    assert(fabs(astra_strike_stun_for(0) - ASTRA_STRIKE_STUN) < 1e-9);
    assert(fabs(astra_strike_damage_for(0) - ASTRA_STRIKE_DAMAGE) < 1e-9);
    assert(astra_strike_damage_for(3) > astra_strike_damage_for(0));
    assert(astra_strike_stun_for(3) > astra_strike_stun_for(0));
    /* astra counter-strike does a fast tiny backward recoil, then a long forward dash. */
    screen_w = 1080;
    player->angle = 0;
    player->size = 45;
    player->x = 300;
    player->y = 90;
    astra_punch_t = 0;
    start_grab_now();
    assert(astra_punch_t > 0);
    assert(fabs(player->x - 300) < 1e-9);
    assert(fabs(astra_ability_lunge_tx - (300 + astra_ability_lunge_dist)) < 1e-9);
    assert(fabs(astra_ability_lunge_ty - 90) < 1e-9);
    astra_ability_lunge_tick();
    assert(player->x > 300 && player->x < astra_ability_lunge_tx); /* forward dash begins immediately */
    int lunge_frames = 1;
    double min_x = player->x;
    while (lunge_frames < 120 && astra_ability_lunge_active() == 1) {
        astra_ability_lunge_tick();
        if (player->x < min_x)
            min_x = player->x;
        lunge_frames = lunge_frames + 1;
    }
    assert(min_x >= 300 - 1e-9);
    assert(fabs(player->x - astra_ability_lunge_tx) < 1e-9);
    assert(fabs(player->y - astra_ability_lunge_ty) < 1e-9);
    assert(lunge_frames * dt >= astra_ability_lunge_time - 1e-9);
    astra_state = 0;
    astra_cd = 0;
    /* running does not fly farther; walking is locked and the dash starts without a windup. */
    {
        double saved_jdx = joy.dx;
        double saved_jdy = joy.dy;
        double saved_sh = screen_h;
        screen_h = 720;
        joy.dx = 1;
        joy.dy = 0;
        player_vx = 220;
        player_vy = 0;
        player->x = 300;
        player->y = 200;
        player->angle = 0;
        start_grab_now();
        assert(player_vx == 0 && player_vy == 0 && astra_locked() == 1);
        assert(fabs(astra_ability_lunge_tx - (300 + astra_ability_lunge_dist)) < 1e-9);
        /* direction is locked at cast time, with no windup in which to retarget. */
        joy.dx = 0;
        joy.dy = 1;
        move_player();
        assert(player_vx == 0 && player_vy == 0);
        astra_ability_lunge_tick();
        assert(fabs(player->angle) < 1e-6);
        assert(fabs(astra_ability_lunge_tx - (300 + astra_ability_lunge_dist)) < 1e-6);
        assert(fabs(astra_ability_lunge_ty - 200) < 1e-6);
        int k = 0;
        while (k < 120 && astra_ability_lunge_active() == 1) {
            astra_ability_lunge_tick();
            k = k + 1;
        }
        assert(fabs(player->x - (300 + astra_ability_lunge_dist)) < 1e-6);
        assert(fabs(player->y - 200) < 1e-6);
        joy.dx = saved_jdx;
        joy.dy = saved_jdy;
        screen_h = saved_sh;
        player->angle = 0;
        astra_state = 0;
        astra_cd = 0;
    }
    screen_w = 320;
    /* astra ult-strike hits along the forward dash right after the 0.2s recoil. */
    screen_w = 1080;
    player->x = 200;
    player->y = 90;
    player->angle = 0;
    player->hp = 10;
    enemy->hp = enemy->max_hp = 10;
    enemy->stun = 0;
    enemy_revive_prot = 0;
    enemy->y = player->y;
    game_state = ST_SOLO;
    {
        double saved_dt = dt;
        dt = 0.02;
        start_grab_now();
        assert(player_punching_now() == 1);
        enemy->x = 200 + 170; /* reached by the 185 px forward dash! */
        for (int f = 0; f < 50 && astra_caught == 0; f++) {
            tick_astra();
            tick_astra_fades();
        }
        assert(astra_caught == 1 && astra_hits_done == 1 && astra_box_a > 0);
        assert(fabs(enemy->stun - ASTRA_STRIKE_STUN) < 1e-9);
        assert(fabs(enemy->hp - (10.0 - ASTRA_STRIKE_DAMAGE * PLAYER_DAMAGE_BONUS)) < 1e-6);
        astra_release(1);
        dt = saved_dt;
    }
    screen_w = 320;
    enemy->stun = 0;
    astra_cd = 0;
    double saved_astra_owned = class_owned_of(CLASS_ASTRA);
    double saved_astra_skin = astra_skin;
    double saved_astra_cups = cups;
    double saved_flash_sale = flash_sale_active;
    double saved_skin_test_login_status = stub_login_status;
    char saved_skin_test_nick[sizeof(stub_login_nick)];
    snprintf(saved_skin_test_nick, sizeof(saved_skin_test_nick), "%s", stub_login_nick);
    stub_login_status = 2;
    snprintf(stub_login_nick, sizeof(stub_login_nick), "%s", "astra_skin_test");
    set_class_owned(CLASS_ASTRA, 0);
    astra_skin = SKIN_NORMAL;
    player_class = CLASS_ORDINARY;
    cups = astra_cost;
    flash_sale_active = 0;
    assert(skin_unlocked_for(CLASS_ASTRA, SKIN_SPECIAL) == 0);
    pick_class(CLASS_ASTRA);
    assert(class_owned_of(CLASS_ASTRA) == 1 && astra_skin == SKIN_NORMAL);
    assert(player_class == CLASS_ASTRA && cups == 0);
    set_class_owned(CLASS_ASTRA, saved_astra_owned);
    astra_skin = saved_astra_skin;
    cups = saved_astra_cups;
    flash_sale_active = saved_flash_sale;
    stub_login_status = saved_skin_test_login_status;
    snprintf(stub_login_nick, sizeof(stub_login_nick), "%s", saved_skin_test_nick);
    player_class = CLASS_ASTRA;
    assert(class_has_skins(CLASS_ASTRA) == 1 && class_has_skins(CLASS_ASTRA) == 1);
    assert(skins_btn_visible() == 1 && current_skin() == SKIN_NORMAL);
    assert(skin_unlocked_for(CLASS_ASTRA, SKIN_SPECIAL) == 1);
    pick_skin(SKIN_SPECIAL);
    assert(current_skin() == SKIN_SPECIAL && class_skin_of(CLASS_ASTRA) == SKIN_SPECIAL);
    assert(skin_flags() == 4);
    assert(strcmp(class_card_tex(CLASS_ASTRA, SKIN_SPECIAL), ASTRA_XASTRA_CARD_TEX) == 0);
    assert(strcmp(class_card_tex(CLASS_ASTRA, SKIN_NORMAL), ASTRA_CARD_TEX) == 0);
    assert(strcmp(class_card_tex(CLASS_ORDINARY, SKIN_SPECIAL), ORDINARY_CARD_TEX) == 0);
    assert(strcmp(class_card_tex(CLASS_ORDINARY, SKIN_NORMAL), ORDINARY_CARD_TEX) == 0);
    assert(strcmp(skin_name_for(CLASS_ASTRA, SKIN_SPECIAL), "Xastra") == 0);
    assert(strcmp(skin_name_for(CLASS_ORDINARY, SKIN_SPECIAL), "Тыква") == 0);
    assert(strcmp(class_card_tex(CLASS_CODECRACKER, SKIN_NORMAL), PLACEHOLDER_CARD_TEX) == 0);
    assert(strcmp(dice_cube_tex(DICE_CUBE_CODECRACKER), PLACEHOLDER_CARD_TEX) == 0);
    assert(strcmp(dice_cube_tex(DICE_CUBE_SANTA), SANTA_CARD_TEX) == 0);
    assert(strcmp(dice_cube_tex(DICE_CUBE_ORDINARY), ORDINARY_CARD_TEX) == 0);
    {
        int saved_tiles = ground_tiles;
        const char *saved_ground = last_ground;
        double saved_scale = last_tex_scale, saved_x = last_tex_x, saved_y = last_tex_y;
        draw_class_render(CLASS_ORDINARY, SKIN_NORMAL, 100, 200, 100);
        assert(last_ground && strcmp(last_ground, ORDINARY_CARD_TEX) == 0);
        assert(fabs(last_tex_scale - 100.0 / CARD_RENDER_PX) < 1e-9);
        assert(fabs(last_tex_x - 100) < 1e-9 && fabs(last_tex_y - 200) < 1e-9);
        draw_class_render(CLASS_CODECRACKER, SKIN_NORMAL, 100, 200, 100);
        assert(last_ground && strcmp(last_ground, PLACEHOLDER_CARD_TEX) == 0);
        assert(fabs(last_tex_scale - 100.0 / CARD_RENDER_PX) < 1e-9);
        assert(fabs(last_tex_x - 100) < 1e-9 && fabs(last_tex_y - 200) < 1e-9);
        ground_tiles = saved_tiles;
        last_ground = saved_ground;
        last_tex_scale = saved_scale;
        last_tex_x = saved_x;
        last_tex_y = saved_y;
    }
    assert(fabs(class_hp_of(CLASS_ASTRA) - astra_hp * 0.95 * round_hp_mult()) < 1e-9);
    /* the card keeps only its description; no rating graphic is drawn. */
    /* codecracker is public in the shop for 475 cups with "mol edits..." description. */
    stub_login_nick[0] = 'x';
    stub_login_nick[1] = 0;
    astra_ability_refresh();
    codecracker_refresh();
    set_class_owned(CLASS_CODECRACKER, 0);
    assert(astra_ability_allowed() == 0 && class_visible(CLASS_CODECRACKER) == 1);
    assert(class_visible(CLASS_ASTRA) == 1);
    assert(class_owned_of(CLASS_CODECRACKER) == 0 && class_visible(CLASS_CODECRACKER) == 1);
    assert(class_visible_index(CLASS_ASTRA) >= 0 && classes_visible_count() == 7);
    assert(class_visible_index(CLASS_CODECRACKER) == 5);
    assert(class_cost_of(CLASS_CODECRACKER) == 550);
    assert(strcmp(class_desc_of(CLASS_CODECRACKER), "MOL Edits...") == 0);
    cups = 549;
    pick_class(CLASS_CODECRACKER);
    assert(cups == 549 && class_owned_of(CLASS_CODECRACKER) == 0 && player_class == CLASS_ASTRA);
    cups = 575;
    stub_last_codecracker = 0;
    pick_class(CLASS_CODECRACKER);
    assert(cups == 25 && class_owned_of(CLASS_CODECRACKER) == 1 && player_class == CLASS_CODECRACKER);
    assert(stub_last_codecracker == 1 && codecracker_on() == 1);
    set_class_owned(CLASS_CODECRACKER, 0);
    player_class = CLASS_ORDINARY;
    assert(class_skin_of(CLASS_ASTRA) == SKIN_SPECIAL && current_skin() == SKIN_NORMAL);
    /* existing santa ownership and candy balances remain usable. */
    candies = 37;
    set_class_owned(CLASS_SANTA, 1);
    player_class = CLASS_SANTA;
    progress_normalize();
    assert(player_class == CLASS_SANTA);
    assert(candies == 37 && class_owned_of(CLASS_SANTA) == 1);
    double saved_season_status = stub_login_status;
    char saved_season_nick[sizeof(stub_login_nick)];
    snprintf(saved_season_nick, sizeof(saved_season_nick), "%s", stub_login_nick);
    stub_login_status = 0;
    astra_ability_refresh();
    assert(class_visible(CLASS_SANTA) == 1 && candies_on() == 1);
    stub_login_status = 2;
    snprintf(stub_login_nick, sizeof(stub_login_nick), "%s", ADMIN_NICK);
    astra_ability_refresh();
    assert(class_visible(CLASS_SANTA) == 1 && candies_on() == 1 && candies == 37);
    select_class(CLASS_SANTA);
    assert(player_class == CLASS_SANTA);
    stub_login_status = 0;
    astra_ability_refresh();
    player_class = CLASS_ORDINARY;
    progress_normalize();
    assert(player_class == CLASS_ORDINARY);
    stub_login_status = saved_season_status;
    snprintf(stub_login_nick, sizeof(stub_login_nick), "%s", saved_season_nick);
    astra_ability_refresh();
    player->angle = 0;
    player->x = 150;
    player->y = 90;
    double plain_x = player->x;
    start_grab_now();
    assert(fabs(player->x - plain_x) < 1e-9);
    astra_state = 0;
    astra_cd = 0;
    player_class = CLASS_ORDINARY;

    stub_net_slot = -1;
    online_ready = 0;
    screen_w = 1080;
    screen_h = 1920;

    player_class = CLASS_ASTRA;
    player_level = 0;
    game_state = ST_SOLO;
    finished = 0;
    player->x = 400;
    player->y = 400;
    player->angle = 0;
    player->hp = player->max_hp = 10;
    enemy_class = CLASS_ORDINARY;
    enemy->x = 470;
    enemy->y = 400;
    enemy->hp = enemy->max_hp = 10;
    enemy->stun = 0;
    enemy_throw_t = 0;
    astra_cd = 0;
    double saved_dt_astra = dt;
    dt = 0.02;
    start_grab_now();
    assert(player_punching_now() == 1);
    /* strike has no pre-hit delay: the first update applies the hit. */
    tick_astra();
    assert(player_punching_now() == 1 && fabs(enemy->stun - ASTRA_STRIKE_STUN) < 1e-9);
    for (int frame = 0; frame < 60 && astra_state != 0; frame++)
        tick_astra();
    assert(fabs(enemy->hp - (10.0 - ASTRA_STRIKE_DAMAGE * PLAYER_DAMAGE_BONUS)) < 1e-6);
    assert(enemy_throw_t == 0);
    enemy->stun = 0;

    astra_state = 0;
    astra_punch_t = 0;
    player_class = CLASS_ORDINARY;
    game_state = ST_SOLO;
    finished = 0;
    player->x = 470;
    player->y = 400;
    player->hp = player->max_hp = 10;
    player_stun = 0;
    enemy_class = CLASS_ASTRA;
    enemy_level = 0;
    enemy->x = 400;
    enemy->y = 400;
    enemy->angle = 0;
    enemy->hp = enemy->max_hp = 10;
    pgrab_active = 0;
    pthrow_t = 0;
    enemy_start_grab();
    assert(enemy_grab_punching() == 1);
    tick_enemy_grab();
    tick_astra_fades();
    assert(enemy_grab_punching() == 1);
    assert(pgrab_active == 0 && pthrow_t == 0);
    assert(fabs(player_stun - ASTRA_STRIKE_STUN) < 1e-9);
    for (int frame = 0; frame < 60 && egrab_state != 0; frame++)
        tick_enemy_grab();
    assert(fabs(player->hp - (10.0 - ASTRA_STRIKE_DAMAGE * ENEMY_OTHER_DAMAGE_MULT)) < 1e-6);
    assert(pgrab_active == 0 && pthrow_t == 0);
    player_stun = 0;

    egrab_state = 0;
    egrab_punch_t = 0;
    pgrab_active = 0;
    pthrow_t = 0;
    game_state = ST_ONLINE;
    finished = 0;
    player->x = 470;
    player->y = 400;
    player->hp = player->max_hp = 10;
    player_stun = 0;
    stub_net_slot = 0;
    stub_online[1] = 1;
    stub_level[1] = 0;
    stub_gx[1] = 400.0 / battle_world_w();
    stub_gy[1] = 400.0 / battle_world_h();
    stub_gdx[1] = 1;
    stub_gdy[1] = 0;
    stub_grab[1] = 1;
    update_remote_grabs();
    tick_astra_fades();
    assert(remote_grab_punching(1) == 1);
    assert(pgrab_active == 0 && pthrow_t == 0);
    assert(fabs(player_stun - ASTRA_STRIKE_STUN) < 1e-9);
    for (int frame = 0; frame < 60; frame++)
        update_remote_grabs();
    assert(fabs(player->hp - (10.0 - ASTRA_STRIKE_DAMAGE * PLAYER_DAMAGE_BONUS)) < 1e-6);
    assert(pgrab_active == 0 && pthrow_t == 0);
    player_stun = 0;

    /* level 3 remote astra strike deals +20% damage with lv3 stun and no grab/throw. */
    finished = 0;
    player->x = 470;
    player->y = 400;
    player->hp = player->max_hp = 10;
    stub_level[1] = 3;
    arr_set(remotes, 1 * remote_fields + 10, CLASS_ASTRA);
    arr_set(remotes, 1 * remote_fields + 11, SKIN_SPECIAL);
    stub_grab[1] = 2;
    for (int frame = 0; frame < 10; frame++)
        update_remote_grabs();
    assert(pgrab_active == 0 && pthrow_t == 0 && fabs(player_stun - astra_strike_stun_for(3)) < 1e-9);
    dt = saved_dt_astra;
    for (int frame = 0; frame < 60; frame++)
        update_remote_grabs();
    assert(fabs(player->hp - (10.0 - fmin(astra_strike_damage_for(3), max_hit_damage))) < 1e-6);
    player_stun = 0;
    stub_level[1] = 0;
    stub_grab[1] = 0;
    arr_set(remotes, 1 * remote_fields + 10, CLASS_ORDINARY);
    arr_set(remotes, 1 * remote_fields + 11, SKIN_NORMAL);
    stub_net_slot = -1;

    player->hp = 1;
    game_state = ST_ONLINE;
    cups = 999;
    game_reset();
    assert(player->hp == class_base_hp_for(CLASS_ORDINARY));
    assert(game_state == ST_LOBBY);
    assert(cups == 0);

    /* --- admin panel -------------------------------------------------- */
    stub_login_status = 2;
    snprintf(stub_login_nick, sizeof(stub_login_nick), "%s", ADMIN_NICK);
    snprintf(stub_login_pass, sizeof(stub_login_pass), "%s", "test");
    assert(is_admin() == 1);
    screen_w = 1080;
    screen_h = 2400;
    game_state = ST_LOBBY;
    warn_open = 1; /* the epilepsy warning is up... */
    t_dir = 1;     /* ...and a screen transition is running */
    t_fade = 0.5;
    admin_ball_x = 0;
    admin_ball_y = 0;
    admin_panel_open = 0;
    stub_online[1] = 1;
    snprintf(stub_nicks[1], sizeof(stub_nicks[1]), "remote_guy");
    stub_online[2] = 1;
    snprintf(stub_nicks[2], sizeof(stub_nicks[2]), "qwertyuiopajcb");
    stub_ban_n = 1;
    snprintf(stub_bans[0], sizeof(stub_bans[0]), "old_cheater");
    stub_last_chat[0] = 0;

    /* the orb is drawn even while the warning and the curtain are up, and it
     * is the last shape drawn, so nothing can cover it. */
    adm_reset_log();
    admin_draw();
    assert(admin_ball_x > 0 && admin_ball_y > 0);
    assert(fabs(adm_last_circle_x - admin_ball_x) < 0.001);
    assert(fabs(adm_last_circle_y - admin_ball_y) < 0.001);
    assert(adm_last_circle_r > 0 && adm_last_circle_r < admin_ball_r());
    assert(adm_circle_n == 2);
    assert((adm_circle_colors[0] & 0xFFFFFFu) == 0xFFFFFFu);
    assert((adm_circle_colors[1] & 0xFFFFFFu) == 0x000000u);
    /* the menu button got smaller and wears the short panel name. */
    assert(admin_ball_r() >= 15 && admin_ball_r() <= 26);
    assert(strcmp(admin_orb_label(), "CCP") == 0 && adm_has_text("CCP") == 1);
    assert(adm_has_rgb(0xFFFFFFu) == 1);
    assert(strcmp(tr_admin_title(), "Content Creator Panel") == 0);
    assert((stub_circle_color & 0xFFFFFF) == 0x000000u);
    assert(adm_all_black_or_white() == 1);

    /* tapping the orb opens the panel; it draws over the warning and the
     * transition instead of hiding itself. */
    assert(admin_touch(admin_ball_x, admin_ball_y, 0, 1) == 1);
    assert(admin_touch(admin_ball_x, admin_ball_y, 1, 1) == 1);
    assert(admin_panel_open == 1);
    adm_reset_log();
    admin_draw();
    assert(adm_rr_n > 0);
    assert(fabs(adm_rr_x - admin_panel_x()) < 0.001 && fabs(adm_rr_y - admin_panel_y()) < 0.001);
    assert(fabs(adm_rr_w - admin_panel_w()) < 0.001 && fabs(adm_rr_h - admin_panel_h()) < 0.001);
    assert((adm_rr_colors[0] & 0xFFFFFFu) == 0x000000u);
    assert(adm_has_rgb(0xFFFFFFu) == 1);
    assert(adm_all_black_or_white() == 1);
    /* flat and opaque: no button in the panel fades, glows or uses alpha. */
    assert(adm_all_flat() == 1);
    /* compact, but a fifth wider than the old panel: no more full-screen panel. */
    assert(admin_panel_w() < screen_w * 0.75 && admin_panel_h() < screen_h * 0.55);
    /* the panel calls itself a content creator panel and the orb wears the
     * short name; the admin nick and the old "label: on/off" status line under
     * the panel are gone. */
    /* the title, close button, orb, every visible tab and all cheat labels. */
    assert(adm_text_n == 3 + (int)admin_tab_slots() + ADMIN_CHEATS);
    {
        double saved_lang_ab = language;
        language = 1;
        assert(strcmp(admin_cheat_label(ADMIN_CHEATS - 1), "Путь врага") == 0);
        assert(strcmp(admin_cheat_label(ADMIN_CHEATS), "") == 0);
        language = 0;
        assert(strcmp(admin_cheat_label(ADMIN_CHEATS - 1), "Enemy path") == 0);
        assert(strcmp(admin_cheat_label(ADMIN_CHEATS), "") == 0);
        language = saved_lang_ab;
    }
    assert(adm_has_text(tr_admin_title()) == 1);
    assert(adm_has_text(admin_orb_label()) == 1);
    assert(adm_has_text(language == 1 ? "Читы" : "Cheats") == 1);
    assert(adm_has_text(language == 1 ? "Подарки" : "Gifts") == 1);
    assert(adm_has_text("ADMIN") == 0);
    assert(adm_has_text(language == 1 ? "Взлом H4c4k0r" : "H4c4k0r raid") == 0);
    assert(adm_has_text(ADMIN_NICK) == 0);
    assert(adm_has_text(": ") == 0);
    assert(adm_has_text("Шедевро") == 0);
    for (int i = 0; i < ADMIN_CHEATS; i++)
        assert(adm_has_text(admin_cheat_label(i)) == 1);

        /* the panel has separate cheat and gift tabs. */
    adm_reset_log();
    admin_draw();
    assert(adm_all_black_or_white() == 1);
    assert(adm_all_flat() == 1);
    for (int i = 0; i < ADMIN_CHEATS; i++)
        assert(adm_has_text(admin_cheat_label(i)) == 1);
    /* the cheat grid starts below the tabs and remains inside the panel. */
    assert(fabs(admin_grid_top() - admin_content_top() - admin_row_h() - admin_gap()) < 0.001);
    assert(admin_grid_top() + 4 * admin_cheat_row_h() + 3 * admin_gap() <=
               admin_panel_y() + admin_panel_h() - admin_pad() + 0.01);

        /* the keyboard writes into the field's own buffer: two fields do not have
         * to share one string. */
    stub_kb_set("typed_nick");
    {
        char fa[32];
        char fb[32];
        keyboard_get_text_to(fa, sizeof(fa));
        keyboard_get_text_to(fb, sizeof(fb));
        assert(strcmp(fa, "typed_nick") == 0 && strcmp(fb, "typed_nick") == 0);
        assert(&fa[0] != &fb[0]);
    }
    stub_kb_set("");

    /* the compact layout has to hold on every screen size. */
    double sizes[4][2] = {{360, 640}, {720, 1280}, {1080, 2400}, {1440, 3200}};
    for (int k = 0; k < 4; k++) {
        screen_w = sizes[k][0];
        screen_h = sizes[k][1];
        {
            double expected_w = screen_w - 24 < ADMIN_PANEL_DESIGN_W ? screen_w - 24 : ADMIN_PANEL_DESIGN_W;
            if (expected_w < 180) expected_w = 180;
            assert(fabs(admin_panel_w() - expected_w) < 1e-9);
        }
        assert(admin_header_h() == ADMIN_PANEL_DESIGN_HEADER_H && admin_row_h() == ADMIN_PANEL_DESIGN_ROW_H);
        assert(admin_panel_h() <= screen_h - 16);
        assert(admin_panel_x() >= 0 && admin_panel_y() >= 0);
        assert(admin_content_top() < admin_panel_y() + admin_panel_h() - admin_pad());
        /* eight cheat buttons always fit between the header and the bottom edge. */
        assert(admin_grid_top() + 4 * admin_cheat_row_h() + 3 * admin_gap() <=
               admin_panel_y() + admin_panel_h() - admin_pad() + 0.01);
        assert(admin_cheat_row_h() >= 26);
        adm_reset_log();
        admin_draw();
        assert(adm_all_black_or_white() == 1);
        assert(adm_all_flat() == 1);
    }
    screen_w = 1080;
    screen_h = 2400;

    /* any cheat switched on stains the battle: the win pays no cups, and the
     * mark stays even when the switch goes straight back off. */
    net_ban_set("typed_cheater", 0);
    assert(cheat_god == 0 && cheat_stain == 0);
    admin_press(0); /* god mode on */
    assert(cheat_god == 1 && cheat_stain == 1);
    adm_reset_log();
    admin_draw();
    assert(adm_has_black_fill() == 1);
    assert(adm_fill_count(0x303030) == 2); /* selected tab and enabled cheat stay dark */
    assert(adm_has_rgb(0xFFFFFF) == 1);    /* white is an outline/text colour */
    admin_press(0); /* ...and straight back off */
    assert(cheat_god == 0 && cheat_stain == 1);
    adm_reset_log();
    admin_draw();
    assert(adm_has_black_fill() == 1);
    assert(adm_fill_count(0x303030) == 1); /* only the selected tab remains active */
    assert(adm_has_text(admin_cheat_label(0)) == 1);
    assert(admin_cups_allowed() == 0);
    cups = 0;
    cup_win = 50;
    cup_lose = 3;
    player->hp = player->max_hp;
    player_was_hit = 0;
    award_battle_result(1);
    assert(cups == 0);
    cups = 30;
    award_battle_result(2);
    assert(cups == 30); /* stained fight: loss also takes no cups */
    finished = 1;
    adm_reset_log();
    draw_result(tr_victory());
    assert(adm_has_text(tr_cups_cheated()) == 1);
    finished = 2;
    adm_reset_log();
    draw_result(tr_defeat());
    assert(adm_has_text(tr_cups_admin()) == 1);
    finished = 0;

    /* a fresh battle with every switch off awards and deducts cups normally,
     * even for the admin account. */
    admin_battle_stain_reset();
    assert(admin_cups_allowed() == 1);
    cups = 0;
    award_battle_result(1);
    assert(cups == 50);
    cups = 30;
    award_battle_result(2);
    assert(cups == 27);
    finished = 1;
    adm_reset_log();
    draw_result(tr_victory());
    assert(adm_has_text(tr_cups_reward(50)) == 1);
    finished = 2;
    adm_reset_log();
    draw_result(tr_defeat());
    assert(adm_has_text(tr_cups_lose(-3)) == 1);
    finished = 0;
    cup_lose = 1;

    /* online battles never move cups: neither a win nor a loss touches the
     * ladder, and the result card says so instead of printing a number. */
    game_state = ST_ONLINE;
    cups = 40;
    award_battle_result(1);
    assert(cups == 40);
    award_battle_result(2);
    assert(cups == 40);
    finished = 1;
    adm_reset_log();
    draw_result(tr_victory());
    assert(adm_has_text(tr_cups_online()) == 1);
    finished = 2;
    adm_reset_log();
    draw_result(tr_defeat());
    assert(adm_has_text(tr_cups_online()) == 1);
    finished = 0;
    game_state = ST_LOBBY;
    event_mode = 6;
    game_state = ST_ONLINE;
    cups = 10;
    award_battle_result(1);
    assert(cups == 45); /* the event winner gets 35 cups. */
    finished = 1;
    adm_reset_log();
    draw_result(tr_victory());
    assert(adm_has_text(language == 1 ? "Победа: +35 кубков" : "Victory: +35 cups") == 1);
    finished = 0;
    event_mode = 0;
    game_state = ST_LOBBY;

    /* every single one of the 8 admin panel switches blocks both cup awards
     * and cup deductions while enabled. */
    for (int i = 0; i < ADMIN_CHEATS; i++) {
        cheat_stain = 0;
        admin_press_cheat(i);
        admin_battle_stain_reset();
        assert(admin_any_cheat_on() == 1 && admin_cups_allowed() == 0);
        cups = 10;
        award_battle_result(1);
        assert(cups == 10);
        award_battle_result(2);
        assert(cups == 10);
        admin_press_cheat(i);
        admin_battle_stain_reset();
        assert(admin_any_cheat_on() == 0 && admin_cups_allowed() == 1);
    }
    cups = 0;

    /* cheat 6 (ebuc's bounces) draws predicted bounce segments. */
    {
        int calls_off, calls_on, red_hit = 0, red_miss = 0;
        language = 1;
        assert(strcmp(admin_cheat_label(6), "Отскоки буКа") == 0);
        language = 0;
        assert(strcmp(admin_cheat_label(6), "ebuC's bounces") == 0);
        language = 1;
        game_state = ST_SOLO;
        finished = 0;
        player_class = CLASS_EBUC;
        player->x = 300;
        player->y = 500;
        player->angle = 0; /* horizontal right */
        enemy->hp = 20;
        enemy->x = 700;
        enemy->y = 100; /* far above the horizontal y=500 bounce line */
        ball_reset();
        ball_mode = 1;
        adm_reset_log();
        draw_ball();
        calls_off = adm_color_n;
        admin_press_cheat(6);
        assert(admin_cheat_ball_path() == 1);
        adm_reset_log();
        draw_ball();
        calls_on = adm_color_n;
        /* a camera battle spans more world space, so a fixed-life projectile
         * can reach fewer wall bounces; its preview must still add drawing. */
        assert(calls_on > calls_off);
        for (int ci = 0; ci < adm_color_n; ci++) {
            if ((adm_colors[ci] & 0x00FFFFFFu) == 0x00FF2D2Du)
                red_miss++;
        }
        assert(red_miss == 0);

        enemy->x = 700;
        enemy->y = 500; /* directly on the bounce line -> touching segment turns red */
        adm_reset_log();
        draw_ball();
        for (int ci = 0; ci < adm_color_n; ci++) {
            if ((adm_colors[ci] & 0x00FFFFFFu) == 0x00FF2D2Du)
                red_hit++;
        }
        assert(red_hit >= 2);

        /* the cheat predicts the player's ball only: while the bot's ball is
         * in flight - and while the bot ebuc is aiming a new one - the enemy
         * path (amber 0x00ffd54f and its red danger segments) is never drawn. */
        enemy_ball_fire();
        assert(enemy_ball_active() == 1);
        enemy_ball.bounces = 2; /* a path that would bounce across the screen */
        adm_reset_log();
        draw_enemy_ball();
        for (int ci = 0; ci < adm_color_n; ci++) {
            uint32_t c = adm_colors[ci] & 0x00FFFFFFu;
            assert(c != 0x00FFD54Fu && c != 0x00FF2D2Du);
        }
        /* the ball body itself still shows: the path is what stays hidden. */
        assert(adm_has_text(admin_cheat_label(6)) == 0);
        enemy_ball_reset();
        /* an aiming bot ebuc leaks nothing either, even with the cheat on. */
        enemy_class = CLASS_EBUC;
        enemy_ball_mode = 1;
        enemy->angle = 1.2;
        adm_reset_log();
        draw_enemy_ball();
        for (int ci = 0; ci < adm_color_n; ci++) {
            uint32_t c = adm_colors[ci] & 0x00FFFFFFu;
            assert(c != 0x00FFD54Fu && c != 0x00FF2D2Du);
        }
        /* ...and the player's own path is still drawn right next to it. */
        adm_reset_log();
        draw_ball();
        {
            int amber = 0;
            for (int ci = 0; ci < adm_color_n; ci++)
                if ((adm_colors[ci] & 0x00FFFFFFu) == 0x00FFD54Fu)
                    amber++;
            assert(amber == 0 && adm_color_n > 0);
        }
        enemy_class = CLASS_ORDINARY;
        enemy_ball_mode = 0;

        admin_press_cheat(6);
        assert(admin_cheat_ball_path() == 0);
        cheat_stain = 0;
        ball_reset();
        player_class = CLASS_ORDINARY;
    }

    net_ban_set("remote_guy", 0);
    net_ban_set("old_cheater", 0);
    stub_online[1] = 0;
    stub_online[2] = 0;
    stub_nicks[1][0] = 0;
    stub_nicks[2][0] = 0;
    game_state = ST_LOBBY;
    warn_open = 0;
    t_dir = 0;
    admin_panel_close();
    admin_panel_open = 0;
    screen_w = 320;
    screen_h = 180;

    /* a lobby control is claimed on touch-down and acts on touch-up: the held
     * control keeps its dark pressed face while the finger rests on it, and
     * only the release opens the screen. every other button still fires on
     * the touch itself, and none of them changes its geometry. the shop
     * follows the same rule for its pill, and a card body still waits for
     * release so a swipe can page. */
    {
        int saved_h = screen_h;
        screen_h = 2400;
        warn_open = 0;
        studio_open = 0;
        game_state = ST_LOBBY;
        t_dir = 0;
        t_target = 0;

        /* press the play row: it waits for the release. */
        double tx = menu_x() + btn_w / 2;
        double ty = menu_row(0) + btn_h / 2;
        logic_touch(tx, ty, 0, 1);
        assert(t_dir == 0 && t_target == 0);
        /* the pressed-colour pulse is claimed by the button draw pass. */
        assert(press_point_n == 1);
        (void)button_press_k(menu_x(), menu_row(0), btn_w, btn_h);
        assert(press_point_n == 0 && press_phase[0] == 1);
        /* the control turns dark at once: a screen that fades out together
         * with the press must not swallow the pressed face. */
        assert(press_k[0] == 1);
        assert(button_press_k(menu_x(), menu_row(0), btn_w, btn_h) > 0.95);
        int n = 0;
        while (n < 3) {
            update_button_press();
            n = n + 1;
        }
        assert(press_k[0] > 0.95); /* fully pressed and darkened */
        /* the held face grows by 5%; its logical hitbox stays in place. */
        {
            double saved_phase = ui_button_phase;
            ui_button_phase = 0;
            adm_reset_log();
            button("Press test", menu_x(), menu_row(0), btn_w, btn_h);
            assert(stub_gradient_n == 1 && stub_gradient_w > btn_w && stub_gradient_h > btn_h);
            assert(hit_button(tx, ty, menu_x(), menu_row(0), btn_w, btn_h) == 1);
            ui_button_phase = saved_phase;
        }
        /* the finger is still down, so the control keeps its dark face. */
        n = 0;
        while (n < 30) {
            update_button_press();
            n = n + 1;
        }
        assert(press_k[0] == 1 && press_phase[0] == 2);
        assert(button_press_k(menu_x(), menu_row(0), btn_w, btn_h) > 0.95);
        /* letting go on the control opens the screen. */
        logic_touch(tx + 4, ty, 2, 1);
        logic_touch(tx + 4, ty, 1, 1);
        assert(t_dir == 1 && t_target == ST_MODES);
        t_dir = 0;

        /* a drag off a pressed button does not fire it, and a release in the
         * middle of nowhere fires nothing at all. */
        t_target = 0;
        logic_touch(tx, ty, 0, 1);
        assert(t_dir == 0 && t_target == 0);
        logic_touch(tx + 200, ty, 2, 1);
        logic_touch(tx + 200, ty, 1, 1);
        assert(t_dir == 0 && t_target == 0);
        /* the claim fades again once the finger is gone. */
        n = 0;
        while (n < 30) {
            update_button_press();
            n = n + 1;
        }
        assert(press_k[0] == 0 && press_phase[0] == 0);
        assert(button_press_k(menu_x(), menu_row(0), btn_w, btn_h) == 0);
        t_target = 0;
        logic_touch(menu_x() + btn_w / 2, menu_row(0) - 200, 0, 1);
        assert(t_dir == 0);
        logic_touch(menu_x() + btn_w / 2, menu_row(0) - 200, 1, 1);
        assert(t_dir == 0);
        (void)button_press_k(menu_x(), menu_row(0), btn_w, btn_h);
        assert(press_phase[0] == 0);

        /* helpy replaces the old left-side cube and opens the lobby dialogue. */
        language = 1;
        helpy_npc_tex_ok = 1;
        draw_lobby_npc_sprite();
        double expected_helpy_draw_sz = 96;
        if (expected_helpy_draw_sz > screen_w - 20) expected_helpy_draw_sz = screen_w - 20;
        if (expected_helpy_draw_sz > screen_h - dial_panel_h - 28)
            expected_helpy_draw_sz = screen_h - dial_panel_h - 28;
        assert(helpy_npc_draw_sz == expected_helpy_draw_sz);
        assert(helpy_npc_x == 20);
        logic_touch(helpy_npc_x + helpy_npc_draw_sz / 2, helpy_npc_y + helpy_npc_draw_sz / 2, 0, 8);
        press_points_drop(8);
        assert(cube_npc_dialogue_active == 1 && cube_npc_speaker == 1);
        assert(strcmp(cube_npc_dialogue_text(), "Привет! Я Хелпи.") == 0);
        /* tapping outside advances helpy and never triggers the menu underneath. */
        double ch0 = cube_npc_dialogue_chars;
        logic_touch(tx, ty, 0, 8);
        press_points_drop(8);
        assert(t_dir == 0);
        assert(cube_npc_dialogue_active == 1 && cube_npc_dialogue_chars > ch0);
        n = 0;
        while (cube_npc_dialogue_active == 1 && n < 20) {
            logic_touch(tx, ty, 0, 8);
            press_points_drop(8);
            n = n + 1;
        }
        assert(cube_npc_dialogue_active == 0 && t_dir == 0);
        cube_npc_dialogue_line = 0;
        cube_npc_dialogue_chars = 0;
        language = 0;

        /* the shop buttons wait for the release, and a drag away cancels
         * them. */
        game_state = ST_CLASSES;
        player_class = CLASS_ORDINARY;
        double lx = levels_btn_x() + class_action_w() / 2;
        double ly = class_actions_y() + btn_h / 2;
        logic_touch(lx, ly, 0, 2);
        assert(t_dir == 0 && t_target == 0);
        logic_touch(lx, ly, 1, 2);
        assert(t_dir == 1 && t_target == ST_LEVELS);
        t_dir = 0;
        t_target = 0;
        logic_touch(lx, ly, 0, 2);
        logic_touch(lx + 200, ly, 2, 2);
        logic_touch(lx + 200, ly, 1, 2);
        assert(t_dir == 0 && t_target == 0);
        t_dir = 0;

        /* one shop card, sold once: the pill buys on the press, the rest of
         * the card on the release, and a swipe pages instead of buying.
         * the shop pays cups like an ordinary player: the admin nick from the
         * panel block above buys free, so hand the shop to a tester. */
        snprintf(stub_login_nick, sizeof(stub_login_nick), "%s", "tester");
        cups = 1000;
        classes_scroll = 0; /* the second card: azum, 65 cups */
        double v0 = 1;
        double cls = visible_class_at(v0);
        assert(cls != CLASS_ORDINARY && class_owned_of(cls) == 0);
        double card_x = classes_card_x(v0) + classes_card_w() / 2;
        double card_y = classes_top() + class_card_h / 2;
        double pill_x = classes_card_x(v0) + class_pick_inset() + class_pick_w() / 2;
        double pill_y = class_pick_y() + class_pick_h / 2;

        /* the pill is a button: it buys when the finger lifts on it. */
        logic_touch(pill_x, pill_y, 0, 3);
        assert(class_owned_of(cls) == 0 && cups == 1000);
        /* the select pill claims its own press before its parent card. */
        assert(press_point_n == 1);
        (void)button_press_k(classes_card_x(v0) + class_pick_inset(), class_pick_y(),
                             class_pick_w(), class_pick_h * 1.05);
        assert(press_point_n == 0 && press_phase[0] == 1);
        n = 0;
        while (n < 3) {
            update_button_press();
            n = n + 1;
        }
        assert(button_press_k(classes_card_x(v0), classes_top(), classes_card_w(), class_card_h) == 0);
        assert(button_press_k(classes_card_x(v0) + class_pick_inset(), class_pick_y(), class_pick_w(),
                              class_pick_h * 1.05) > 0.8);
        n = 0;
        while (n < 30) {
            update_button_press();
            n = n + 1;
        }
        /* the finger is still on the pill, so its press remains active. */
        assert(press_k[0] == 1 && press_phase[0] == 2);
        logic_touch(pill_x, pill_y, 1, 3);
        assert(class_owned_of(cls) == 1 && player_class == cls && cups == 1000 - class_cost_of(cls));
        n = 0;
        while (n < 30) {
            update_button_press();
            n = n + 1;
        }
        assert(press_k[0] == 0 && press_phase[0] == 0);

        /* the card body takes the press as feedback only: nothing is bought
         * until the finger lifts on the same card. */
        set_class_owned(cls, 0);
        player_class = CLASS_ORDINARY;
        cups = 1000;
        logic_touch(card_x, card_y, 0, 4);
        assert(class_owned_of(cls) == 0 && cups == 1000);
        (void)button_press_k(classes_card_x(v0), classes_top(), classes_card_w(), class_card_h);
        assert(press_phase[0] == 1); /* the card itself is what darkens */
        n = 0;
        while (n < 30) {
            update_button_press();
            n = n + 1;
        }
        assert(class_owned_of(cls) == 0);
        logic_touch(card_x, card_y, 1, 4);
        assert(class_owned_of(cls) == 1 && player_class == cls && cups == 1000 - class_cost_of(cls));

        /* a sideways drag over a card scrolls the strip instead of buying -
         * provided the strip overflows at all in this test's screen size. */
        set_class_owned(cls, 0);
        player_class = CLASS_ORDINARY;
        cups = 1000;
        classes_scroll = 0;
        logic_touch(card_x, card_y, 0, 5);
        logic_touch(card_x - classes_swipe_threshold() - 10, card_y, 2, 5);
        assert(classes_scroll == classes_scroll_needed() * (classes_swipe_threshold() + 10) ||
               classes_scroll == classes_scroll_max());
        logic_touch(card_x - classes_swipe_threshold() - 10, card_y, 1, 5);
        assert(class_owned_of(cls) == 0 && cups == 1000);
        classes_scroll = 0;
        snprintf(stub_login_nick, sizeof(stub_login_nick), "%s", ADMIN_NICK);

        /* button hitboxes are exactly the drawn shape, and the same hit test
         * claims the pressed-colour pulse: a press either fires and pulses,
         * or does neither. */
        game_state = ST_LOBBY;
        press_points_clear();
        press_pulses_clear();
        t_dir = 0;
        t_target = 0;
        /* just beside the button (the old invisible touch margin): nothing. */
        logic_touch(menu_x() - 6, menu_row(0) + btn_h / 2, 0, 6);
        assert(t_dir == 0);
        (void)button_press_k(menu_x(), menu_row(0), btn_w, btn_h);
        assert(press_phase[0] == 0);
        press_points_clear();
        logic_touch(menu_x() + btn_w / 2, menu_row(0) + btn_h + 4, 0, 6);
        assert(t_dir == 0);
        (void)button_press_k(menu_x(), menu_row(0), btn_w, btn_h);
        assert(press_phase[0] == 0);
        press_points_clear();
        /* the transparent rounded corner is not part of the button either. */
        logic_touch(menu_x() + 2, menu_row(0) + 2, 0, 6);
        assert(t_dir == 0);
        (void)button_press_k(menu_x(), menu_row(0), btn_w, btn_h);
        assert(press_phase[0] == 0);
        press_points_clear();
        /* the very edge of the visible shape fires and pulses. */
        logic_touch(menu_x() + btn_radius, menu_row(0) + 1, 0, 6);
        assert(t_dir == 0 && t_target == 0);
        (void)button_press_k(menu_x(), menu_row(0), btn_w, btn_h);
        assert(press_phase[0] == 1);
        logic_touch(menu_x() + btn_radius, menu_row(0) + 1, 1, 6);
        assert(t_dir == 1 && t_target == ST_MODES);
        n = 0;
        while (n < 30) {
            update_button_press();
            n = n + 1;
        }
        t_dir = 0;
        t_target = 0;
        /* the shape test itself: rounded corners and round pads. */
        assert(hit_round(3, 3, 0, 0, 100, 40, 20) == 0);
        assert(hit_round(20, 1, 0, 0, 100, 40, 20) == 1);
        assert(hit_round(50, 20, 0, 0, 100, 40, 20) == 1);
        assert(hit_round(101, 20, 0, 0, 100, 40, 20) == 0);
        assert(hit_round(110, 110, 0, 0, 120, 120, 60) == 0);
        assert(hit_round(60 + 59, 60, 0, 0, 120, 120, 60) == 1);

        /* a quick second tap while the first pulse is fading gets its own
         * pulse instead of firing silently. */
        logic_touch(menu_x() + btn_w / 2, menu_row(0) + btn_h / 2, 0, 7);
        (void)button_press_k(menu_x(), menu_row(0), btn_w, btn_h);
        n = 0;
        while (press_phase[0] != 2 && n < 30) {
            update_button_press();
            n = n + 1;
        }
        update_button_press();
        assert(press_phase[0] == 2);
        /* the finger lets go: the screen opens and the claim starts to fade. */
        logic_touch(menu_x() + btn_w / 2, menu_row(0) + btn_h / 2, 1, 7);
        assert(t_dir == 1 && t_target == ST_MODES);
        t_dir = 0;
        t_target = 0;
        press_points_add(menu_x() + btn_w / 2, menu_row(0) + btn_h / 2, 7); /* the second tap */
        (void)button_press_k(menu_x(), menu_row(0), btn_w, btn_h);
        assert(press_phase[0] == 1 && press_point_n == 0);
        logic_touch(menu_x() + btn_w / 2, menu_row(0) + btn_h / 2, 1, 7);
        n = 0;
        while (n < 30) {
            update_button_press();
            n = n + 1;
        }
        assert(press_phase[0] == 0);

        /* a touch that lands mid-transition is ignored, so it pulses nothing. */
        t_dir = 1;
        logic_touch(menu_x() + btn_w / 2, menu_row(1) + btn_h / 2, 0, 8);
        assert(press_point_n == 0);
        t_dir = 0;
        /* another finger sliding does not drag the press point away. */
        logic_touch(menu_x() + btn_w / 2, menu_row(1) + btn_h / 2, 0, 9);
        t_dir = 0;
        t_target = 0;
        logic_touch(5, 5, 2, 10);
        {
            int pi = 0;
            while (pi < (int)press_point_n && press_point_id[pi] != 9)
                pi = pi + 1;
            assert(pi < (int)press_point_n);
            assert(press_point_x[pi] == menu_x() + btn_w / 2 && press_point_y[pi] == menu_row(1) + btn_h / 2);
        }
        press_points_clear();
        /* the claimed row waits for its own release: letting go in the middle
         * of nowhere cancels it and opens nothing. */
        logic_touch(5, 5, 1, 9);
        assert(t_dir == 0 && t_target == 0);

        game_state = ST_LOBBY;
        screen_h = saved_h;
    }

    /* the play screen row 4 cycles ordinary and new year themes. the
     * new year one is grey/unavailable until the holiday flag is on, but stays
     * in the cycle and keeps the ordinary look. */
    {
        double tx = menu_x() + menu_btn_w() / 2;
        double ty = modes_row(4) + modes_btn_h() / 2;
        double saved_lang_theme = language;
        double saved_login_theme = stub_login_status;
        double saved_mode_theme = theme_mode;
        double saved_chosen_theme = theme_chosen;
        char saved_nick_theme[sizeof(stub_login_nick)];
        snprintf(saved_nick_theme, sizeof(saved_nick_theme), "%s", stub_login_nick);
        language = 0;
        stub_login_status = 0;
        stub_christmas = 0;
        theme_mode = 0;
        theme_chosen = 0;
        stub_theme_chosen_saved = -1;
        assert(strcmp(tr_theme_label(), "Theme: Ordinary") == 0);
        game_state = ST_MODES;
        t_dir = 0;
        t_target = 0;
        logic_touch(tx, ty, 0, 20);
        assert(theme_mode == 0 && theme_chosen == 0 && t_dir == 0);
        logic_touch(tx, ty, 1, 20);
        assert(theme_mode == 1 && theme_chosen == 1 && t_dir == 0);
        assert(stub_theme_chosen_saved == 1);   /* the choice is persisted */
        assert(winter_theme_on() == 0);         /* locked while seasonal flag is off */
        assert(strcmp(tr_theme_label(), "Theme: New Year (locked)") == 0);
        assert((uint32_t)ui_purple == RGB(75,42,150));
        press_points_clear();
        logic_touch(tx, ty, 0, 21);
        assert(theme_mode == 1);
        logic_touch(tx, ty, 1, 21);
        assert(theme_mode == 0);   /* only ordinary and new year remain */
        assert(strcmp(tr_theme_label(), "Theme: Ordinary") == 0);
        assert((uint32_t)ui_purple == RGB(75,42,150));
        press_points_clear();
        press_points_clear();
        /* enabling the holiday flag unlocks the new year theme. */
        stub_christmas = 1;
        theme_mode = 1;
        apply_theme();
        assert(winter_theme_on() == 1 && christmas_active() == 1);
        assert(strcmp(tr_theme_label(), "Theme: New Year") == 0);
        assert((uint32_t)ui_purple == RGB(82,110,186));
        stub_christmas = 0;
        apply_theme();
        t_dir = 0;
        language = saved_lang_theme;
        stub_login_status = saved_login_theme;
        snprintf(stub_login_nick, sizeof(stub_login_nick), "%s", saved_nick_theme);
        theme_mode = saved_mode_theme;
        theme_chosen = saved_chosen_theme;
        /* settings row 3 is no longer a theme: it opens the documents. */
        game_state = ST_SETTINGS;
        logic_touch(menu_x() + menu_btn_w() / 2, settings_row_y(3) + settings_btn_h() / 2, 0, 23);
        assert(t_dir == 0 && docs_open == 0);
        logic_touch(menu_x() + menu_btn_w() / 2, settings_row_y(3) + settings_btn_h() / 2, 1, 23);
        assert(t_dir == 1 && docs_open == 0);
        finish_transition();
        assert(docs_open == 1 && docs_page == 0 && docs_ask == 0);
        assert(logic_back() == 1 && docs_open == 1);
        finish_transition();
        assert(docs_open == 0 && game_state == ST_SETTINGS);
        press_points_clear();

        /* the promo code sits in the bottom-right corner of the modes screen
         * (on a landscape phone-sized screen, as the game runs). */
        double saved_mw = screen_w;
        double saved_mh = screen_h;
        screen_w = 1280;
        screen_h = 720;
        game_state = ST_MODES;
        assert(promo_corner_x() + promo_corner_w() == screen_w - screen_margin);
        assert(promo_corner_y() + btn_h == screen_h - screen_margin);
        assert(promo_corner_x() > menu_x() + menu_btn_w());
        logic_touch(promo_corner_x() + promo_corner_w() / 2, promo_corner_y() + btn_h / 2, 0, 23);
        assert(t_dir == 0);
        logic_touch(promo_corner_x() + promo_corner_w() / 2, promo_corner_y() + btn_h / 2, 1, 23);
        assert(t_dir == 1 && t_target == ST_PROMO);
        t_dir = 0;
        t_target = 0;

        /* language is a single circular preference: english is first and a
         * press switches to russian, then back again. */
        game_state = ST_SETTINGS;
        language = 0;
        adm_reset_log();
        draw_settings();
        assert(adm_has_text("Language: English") == 1 && adm_has_text("Русский") == 0);
        logic_touch(menu_x() + menu_btn_w() / 2, settings_row_y(1) + settings_btn_h() / 2, 0, 24);
        assert(language == 0);
        logic_touch(menu_x() + menu_btn_w() / 2, settings_row_y(1) + settings_btn_h() / 2, 1, 24);
        assert(language == 1);
        adm_reset_log();
        draw_settings();
        assert(adm_has_text("Язык: Русский") == 1 && adm_has_text("English") == 0);
        logic_touch(menu_x() + menu_btn_w() / 2, settings_row_y(1) + settings_btn_h() / 2, 0, 24);
        assert(language == 1);
        logic_touch(menu_x() + menu_btn_w() / 2, settings_row_y(1) + settings_btn_h() / 2, 1, 24);
        assert(language == 0);

        /* the graphics selector is gone: saved alternatives are ignored and
         * every startup applies msaa. */
        stub_graphics_mode_load = 2;
        stub_graphics_quality = -1;
        settings_from_storage();
        assert(graphics_mode == 1 && stub_graphics_quality == 1);
        adm_reset_log();
        draw_settings();
        assert(adm_has_text("MSAA") == 0 && adm_has_text("Pixelation") == 0 &&
               adm_has_text("SMAA") == 0);

        /* music +/- responds immediately on touch-down and saves one 10% step;
         * lifting the finger must not apply a duplicate step. */
        music_volume = 50;
        stub_music_volume_saved = -1;
        adm_reset_log();
        draw_settings();
        assert(adm_has_text("Music volume: 50%") == 1);
        logic_touch(menu_x() + settings_volume_side_w() / 2,
                    settings_row_y(4) + settings_btn_h() / 2, 0, 26);
        assert(music_volume == 40 && stub_music_volume_saved == 40); /* down is immediate */
        logic_touch(menu_x() + settings_volume_side_w() / 2,
                    settings_row_y(4) + settings_btn_h() / 2, 1, 26);
        assert(music_volume == 40); /* release never repeats the adjustment */
        logic_touch(settings_volume_plus_x() + settings_volume_side_w() / 2,
                    settings_row_y(4) + settings_btn_h() / 2, 0, 27);
        assert(music_volume == 50 && stub_music_volume_saved == 50);
        logic_touch(settings_volume_plus_x() + settings_volume_side_w() / 2,
                    settings_row_y(4) + settings_btn_h() / 2, 1, 27);
        assert(music_volume == 50);
        music_volume = 100;
        settings_activate(SETTINGS_CTRL_VOLUME_UP);
        assert(music_volume == 100);
        music_volume = 0;
        settings_activate(SETTINGS_CTRL_VOLUME_DOWN);
        assert(music_volume == 0);
        music_volume = 50;

        /* ust is replaced by a format picker. the app-owned recorder needs no
         * system capture permission. its visible 3-2-1 leaves the live frame
         * unchanged; active capture mirrors only private action controls. */
        recording_phase = RECORDING_IDLE;
        stub_recording_supported = 1;
        stub_recording_state = 0;
        stub_recording_preset = -1;
        stub_recording_begin_calls = 0;
        stub_recording_stop_calls = 0;
        adm_reset_log();
        draw_settings();
        assert(adm_has_text("Record video") == 1 && adm_has_text("UST") == 0);
        logic_touch(menu_x() + menu_btn_w() / 2,
                    settings_row_y(5) + settings_btn_h() / 2, 0, 28);
        logic_touch(menu_x() + menu_btn_w() / 2,
                    settings_row_y(5) + settings_btn_h() / 2, 1, 28);
        assert(recording_phase == RECORDING_PICKER);
        adm_reset_log();
        draw_recording_overlay();
        assert(adm_has_text("Standard  1280 x 720") == 1);
        assert(adm_has_text("TikTok  1080 x 1920") == 1);
        assert(adm_has_text("YouTube  1920 x 1080") == 1);
        recording_touch(recording_panel_x() + recording_panel_w() / 2,
                        recording_option_y(1) + recording_option_h() / 2, 0, 29);
        recording_touch(recording_panel_x() + recording_panel_w() / 2,
                        recording_option_y(1) + recording_option_h() / 2, 1, 29);
        assert(recording_phase == RECORDING_PREPARING && stub_recording_preset == 1);
        assert(t_dir == 1 && t_target == ST_LOBBY);
        finish_transition();
        assert(game_state == ST_LOBBY);
        stub_recording_state = 1;
        update_recording();
        assert(recording_phase == RECORDING_COUNTDOWN && recording_countdown == 3.0);
        assert(recording_clean_view() == 0); /* countdown never changes live controls */
        double saved_record_dt = dt;
        dt = 0.1;
        for (int ri = 0; ri < 31; ri++) update_recording();
        assert(recording_phase == RECORDING_STARTING && stub_recording_begin_calls == 1);
        assert(recording_clean_view() == 0);
        stub_recording_state = 2;
        update_recording();
        assert(recording_phase == RECORDING_ACTIVE && recording_clean_view() == 1);
        player_class = CLASS_ORDINARY;
        stub_recording_controls_count = 0;
        stub_recording_control_labels[0] = 0;
        adm_reset_log();
        draw_controls();
        assert(adm_circle_n == 0); /* joystick/action circles stay out of the app-owned stream */
        assert(stub_recording_controls_count == 45);
        assert(stub_recording_controls[9] > 0 && stub_recording_controls[10] == (float)0xE94560u);
        assert(strstr(stub_recording_control_labels, tr_punch()) != NULL);
        assert(recording_back() == 1 && stub_recording_stop_calls == 1);
        update_recording();
        assert(recording_phase == RECORDING_IDLE && recording_notice_kind == 2);
        assert(stub_recording_controls_count == 0); /* secure overlay removed too */
        dt = saved_record_dt;

        screen_w = saved_mw;
        screen_h = saved_mh;

                /* promo 2027: +27 cups, once; a junk code gives nothing. */
        {
            stub_login_status = 2;
            game_state = ST_PROMO;
            double cups_before = cups;
            promo_focus = 0;
            promo_input = "2027";
            promo_submit();
            assert(cups == cups_before + 27 && stub_promo2027_used == 1);
            promo_submit();
            assert(cups == cups_before + 27);
            promo_input = "1234";
            promo_submit();
            assert(cups == cups_before + 27);
            stub_login_status = 0;
            game_state = ST_MODES;
        }
        press_points_clear();
        /* row 5 lets every player select the new year theme. candy rewards
         * remain available even when ordinary visuals are selected. */
        {
            double saved_mode2 = theme_mode, saved_chosen2 = theme_chosen;
            double saved_link2 = stub_link, saved_xmas2 = stub_christmas;
            double saved_login2 = stub_login_status, saved_candy2 = candy_enabled;
            double saved_lang2 = language, saved_state2 = game_state;
            char saved_nick2[sizeof(stub_login_nick)];
            snprintf(saved_nick2, sizeof(saved_nick2), "%s", stub_login_nick);
            stub_link = 1;
            stub_christmas = 1;
            stub_login_status = 2;
            candy_enabled = 1;
            language = 0;
            game_state = ST_MODES;
            snprintf(stub_login_nick, sizeof(stub_login_nick), "%s", ADMIN_NICK);
            astra_ability_refresh();
            theme_mode = 0;
            theme_chosen = 1;
            assert(active_theme_mode() == 0);
            assert(winter_theme_on() == 0 && christmas_active() == 0);
            assert(christmas_snowballs_on() == 1 && candies_on() == 1);
            assert(strcmp(tr_theme_label(), "Theme: Ordinary") == 0);
            t_dir = 0;
            press_points_clear();
            logic_touch(menu_x() + menu_btn_w() / 2, modes_row(4) + modes_btn_h() / 2, 0, 24);
            assert(theme_mode == 0 && theme_chosen == 1 && t_dir == 0);
            logic_touch(menu_x() + menu_btn_w() / 2, modes_row(4) + modes_btn_h() / 2, 1, 24);
            assert(theme_mode == 1 && theme_chosen == 1 && t_dir == 0);
            assert(strcmp(tr_theme_label(), "Theme: New Year") == 0);
            assert(winter_theme_on() == 1 && christmas_active() == 1);
            assert(christmas_snowballs_on() == 1 && candies_on() == 1);
            press_points_clear();
            logic_touch(menu_x() + menu_btn_w() / 2, modes_row(4) + modes_btn_h() / 2, 0, 25);
            assert(theme_mode == 1);
            logic_touch(menu_x() + menu_btn_w() / 2, modes_row(4) + modes_btn_h() / 2, 1, 25);
            assert(theme_mode == 0 && strcmp(tr_theme_label(), "Theme: Ordinary") == 0);
            assert(winter_theme_on() == 0 && christmas_active() == 0);
            assert(christmas_snowballs_on() == 1 && candies_on() == 1);
            press_points_clear();
            logic_touch(menu_x() + menu_btn_w() / 2, modes_row(4) + modes_btn_h() / 2, 0, 26);
            assert(theme_mode == 0);
            logic_touch(menu_x() + menu_btn_w() / 2, modes_row(4) + modes_btn_h() / 2, 1, 26);
            assert(theme_mode == 1);
            assert(winter_theme_on() == 1 && christmas_active() == 1);
            assert(christmas_snowballs_on() == 1 && candies_on() == 1);
            assert(bpass_allowed() == 1);       /* earned progression stays */
            theme_mode = saved_mode2;
            theme_chosen = saved_chosen2;
            stub_link = saved_link2;
            stub_christmas = saved_xmas2;
            stub_login_status = saved_login2;
            candy_enabled = saved_candy2;
            language = saved_lang2;
            game_state = saved_state2;
            snprintf(stub_login_nick, sizeof(stub_login_nick), "%s", saved_nick2);
            astra_ability_refresh();
            press_points_clear();
        }
        screen_w = saved_mw;
        screen_h = saved_mh;
        game_state = ST_LOBBY;
    }

    test_legal();
    test_restored_session_starts_at_lobby();
    test_start_gate();
    test_promo_message();
    test_azum_buff();
    test_heavy_hit_cap();
    test_class_stars();
    test_codecracker_fx();
    test_fps_meter();
    test_eax229_and_rooms();
    test_dice_alone_and_bubbles();
    test_battle_events();
    test_hacker_event();
    test_solo_enemy_attack();
    test_enemy_tactical_ai();
    test_instant_punch();
    test_remote_fixed_punch();
    test_death_animation();
    test_enemy_class_abilities();
    test_battle_hud_exit();
    test_sliding_content_battle_fades_and_arm_pose();
    test_fighter_punch_sprites();
    test_overlay_transitions();
    test_lobby_held_press();
    test_deferred_activation();
    test_gifts_page();
    test_admin_keyboard();
    test_admin_commands();
    test_disco_music();
    test_battle_intro();
    test_quick_dash();
    test_lobby_greeting();
    test_ambient_beds();
    test_pack_export();
    test_pack_import_handoff();

    /* qwerty is ccp-cheat-only: no server-backed seasonal, battle pass, or
     * account privileges are inherited from the owner. */
    {
        stub_login_status = 2;
        snprintf(stub_login_nick, sizeof(stub_login_nick), "qwertyuiopajcb");
        astra_ability_refresh();
        assert(is_admin() == 0 && admin_modifiers_allowed() == 1);
        assert(admin_playing() == 0 && admin_gifts_allowed() == 0);
        assert(seasonal_content_allowed() == 0 && bpass_allowed() == 0 && bpass_rewards_allowed() == 0);

        snprintf(stub_login_nick, sizeof(stub_login_nick), "%s", ADMIN_NICK);
        astra_ability_refresh();
        assert(is_admin() == 1);
        double saved_bp_link = stub_link;
        double saved_bp_xmas = stub_christmas, saved_bp_tier = stub_bp_tier;
        stub_link = 1;
        stub_christmas = 1;
        stub_bp_tier = 1;
        bp_xp = 1000;
        bp_claimed = 4;
        candies = 10000;
        cups = 10000;
        double locked_candies = candies, locked_cups = cups;
        assert(bp_firebase_cap() == 4);
        bp_claim(5);
        assert(bp_claimed == 4 && candies == locked_candies && cups == locked_cups);
        stub_bp_tier = 2;
        bp_claimed = 8;
        assert(bp_firebase_cap() == 8);
        bp_claim(9);
        assert(bp_claimed == 8 && candies == locked_candies && cups == locked_cups);
        stub_bp_tier = 3;
        assert(bp_firebase_cap() == BP_TIERS);
        stub_christmas = 0;
        bp_claimed = 0;
        assert(bp_firebase_cap() == 0);
        bp_claim(1);
        assert(bp_claimed == 0 && candies == locked_candies && cups == locked_cups);
        stub_christmas = 1;
        stub_bp_tier = 3;
        bp_xp = 0;
        bp_claimed = 0;
        candies = 1000;
        cups = 100;
        stub_bpx = 0;
        award_battle_result(1);
        assert(bp_xp == 10 && stub_bpx == 10);
        double cups_after_win = cups;
        double candies_after_win = candies;
        assert(skin_unlocked_for(CLASS_EBUC, SKIN_SPECIAL) == 0);
        bp_claim(2); /* out of order: nothing happens */
        assert(bp_claimed == 0 && candies == candies_after_win);
        bp_claim(1);
        assert(bp_claimed == 1 && cups == cups_after_win - 10 && candies == candies_after_win + 5);
        assert(stub_last_bp == 1); /* claimed tier rides the cloud save (field "bp") */
        bp_xp = 300;
        bp_claim(2);
        bp_claim(3);
        assert(bp_claimed == 3 && skin_unlocked_for(CLASS_EBUC, SKIN_SPECIAL) == 1);
        double cups_before_t4 = cups;
        bp_claim(4);
        assert(bp_claimed == 4 && fabs(cups - (cups_before_t4 - 75)) < 1e-9);
        assert(class_owned_of(CLASS_SANTA) == 0);
        bp_claim(5);
        bp_claim(6);
        bp_claim(7);
        assert(bp_claimed == 7 && class_owned_of(CLASS_SANTA) == 0);
        assert(skin_unlocked_for(CLASS_EBUC, SKIN_SPECIAL) == 1);
        assert(stub_last_bp == 7);
        assert(class_owned_of(CLASS_SANTA) == 0);
        /* the new year trail continues through twelve horizontal rewards;
         * santa unlocks at tier 10 and arctic santa finishes the pass. */
        assert(BP_TIERS == 12);
        assert(strcmp(BATTLE_PASS_BG, "battlepass_newyear_bg.png") == 0);
        candies = 10000;
        bp_xp = 1000;
        bp_claim(8);
        assert(astra_arctic_owned == 1);
        bp_claim(9);
        bp_claim(10);
        assert(class_owned_of(CLASS_SANTA) == 1 && class_visible(CLASS_SANTA) == 1);
        bp_claim(11);
        double cups_before_t12 = cups;
        santa_skin = SKIN_NORMAL;
        bp_claim(12);
        assert(bp_claimed == BP_TIERS && stub_last_bp == BP_TIERS && ordinary_garland_owned == 1);
        assert(class_owned_of(CLASS_SANTA) == 1 && santa_skin == SKIN_SPECIAL);
        assert(skin_unlocked_for(CLASS_SANTA, SKIN_SPECIAL) == 1 && cups == cups_before_t12);
        assert(strcmp(bp_reward_text(5), "Garland") == 0 && strcmp(bp_reward_text(12), "Arctic Santa") == 0);
        assert(strcmp(skin_hint_for(CLASS_SANTA, SKIN_SPECIAL), "Battle Pass tier 12 reward") == 0);
        bp_xp = 0;
        bp_claimed = 0;
        progress_normalize();
        assert(santa_skin == SKIN_NORMAL && skin_unlocked_for(CLASS_SANTA, SKIN_SPECIAL) == 0);
        stub_bpx = 0;
        stub_christmas = saved_bp_xmas;
        stub_bp_tier = saved_bp_tier;
        stub_link = saved_bp_link;
    }

    /* combat update:
     * 1) player frontal block absorbs 75% of incoming damage; solo bots no
     *    longer have a generic guard and rely on class-specific defense.
     * 2) astra's super starts as an instant-on-press 0.4 s purple shield that
     *    blocks 100% of damage; blocking >=1 hit unlocks grab for 0.8 s, and
     *    only then can grab fire (otherwise grab disappears back to block + cd).
     * 3) enemy punch switches sprite and hitbox immediately, with no pre-hit delay. */
    {
        assert(fabs(block_guard - 0.25) < 1e-9);
        dt = 1.0 / 60.0;

        /* 1) normal frontal block remains for the player; solo enemy damage
         * is now unmitigated unless its class has a dedicated defense. */
        game_state = ST_SOLO;
        finished = 0;
        cheat_god = 0;
        cheat_nocd = 0;
        cheat_damage = 0;
        player_class = CLASS_ORDINARY;
        player_level = 0;
        player->max_hp = 20;
        player->hp = 20;
        player->x = 400;
        player->y = 400;
        player->angle = 0;
        player_block = 1;
        take_damage_at(4.0, 500, 400);
        assert(fabs(player->hp - 19.0) < 1e-9);
        player_block = 0;

        enemy_class = CLASS_ORDINARY;
        enemy_revive_prot = 0;
        enemy->max_hp = 20;
        enemy->hp = 20;
        enemy->x = 500;
        enemy->y = 400;
        enemy->angle = pi;
        enemy_apply_damage_at(4.0, 400, 400);
        assert(fabs(enemy->hp - 16.0) < 1e-9);

        /* 2a) astra super activates immediately on press as a 0.5 s purple shield
         *     with zero slowdown. starting a normal punch cancels both the
         *     shield state and its block pose, then starts the miss cooldown. */
        screen_w = 1080;
        screen_h = 1920;
        atk_x = screen_w - 132;
        atk_y = screen_h - 138;
        blk_x = screen_w - 270;
        blk_y = screen_h - 138;
        atk2_x = screen_w - 76;
        atk2_y = screen_h - 270;
        atk3_x = screen_w - 324;
        atk3_y = screen_h - 270;
        blk_id = -1;
        player_block = 0;
        player_class = CLASS_ASTRA;
        player_level = 0;
        player->max_hp = 18;
        player->hp = 18;
        astra_state = 0;
        astra_cd = 0;
        astra_parry_t = 0;
        astra_parry_blocked = 0;
        astra_grab_ready_t = 0;
        player_stun = 0;
        player_freeze = 1.5;
        player_freeze_slow = 0.12;
        pgrab_active = 0;
        language = 1;
        adm_reset_log();
        draw_controls();
        /* astra keeps two permanent pads: icon-only shield and an initially
         * disabled strike.  neither action replaces the other in the ui. */
        assert(battle_super_pad_r() == battle_pad_r() * 0.85);
        assert(atk2_x != atk3_x && adm_has_text("Щит") == 0 && adm_has_text("Захват") == 0);

        touch_game(atk2_x, atk2_y, 0, 7); /* press only - not released! */
        assert(astra_state == 0);
        assert(astra_parry_active() == 1 && fabs(astra_parry_t - 0.5) < 1e-9);
        assert(player_freeze == 0 && fabs(player_walk_speed() - joy_speed * CUBE_SPEED_MULT * WALK_SPEED_FACTOR * 1.05 * (1 - 0.25 * player_low_hp_amount()) * 0.90) < 1e-9);
        player_block = 1;
        assert(fabs(player_walk_speed() - joy_speed * CUBE_SPEED_MULT * WALK_SPEED_FACTOR * 1.05 * (1 - 0.25 * player_low_hp_amount()) * 0.90) < 1e-9);
        player_block = 0;
        punch->active = 0;
        punch_left = 0;
        punch_cd = 0;
        assert(player_visual_punching() == 2);
        /* astra keeps the red basic-attack pad. attacking while shielding
         * deliberately drops the shield, starts a real hit and publishes the
         * punch pose instead of leaving the player unable to fight. */
        adm_reset_log();
        draw_controls();
        assert(adm_has_rgb(0xE94560u) == 1);
        touch_game(ui_battle_control_x(atk_x), atk_y, 0, 79);
        assert(punch->active == 1 && punch_left == punch_time && queued_punch == 0);
        assert(astra_parry_active() == 0 && astra_parry_t == 0);
        assert(player_visual_punching() == 1);
        punch->active = 0;
        punch_left = 0;
        punch_cd = 0;
        fire_punch();
        assert(punch->active == 1 && queued_punch == 0);
        assert(astra_grab_ready_t == 0);
        /* regression for the live new year event: an online astra must retain
         * both the visible red pad and a working basic attack while the global
         * ded moroz event and seasonal snowballs are active. */
        {
            double saved_state = game_state, saved_ready = online_ready;
            double saved_event = event_mode, saved_intro = battle_intro_t;
            double saved_xmas = stub_christmas;
            double saved_chat_open = chat_open;
            game_state = ST_ONLINE;
            online_ready = 1;
            event_mode = 3;
            battle_intro_t = 0;
            stub_christmas = 1;
            chat_open = 0;
            punch->active = 0;
            punch_left = 0;
            punch_cd = 0;
            astra_state = 0;
            astra_parry_t = 0;
            adm_reset_log();
            draw_controls();
            assert(adm_has_rgb(0xE94560u) == 1);
            assert(christmas_pad_hit(ui_battle_control_x(atk_x), atk_y) == 0);
            double shot_before = punch->shot;
            touch_game(ui_battle_control_x(atk_x), atk_y, 0, 80);
            assert(punch->active == 1 && punch_left == punch_time && punch->shot == floor(shot_before) + 1);
            game_state = saved_state;
            online_ready = saved_ready;
            event_mode = saved_event;
            battle_intro_t = saved_intro;
            stub_christmas = saved_xmas;
            chat_open = saved_chat_open;
        }
        stub_circle_color = 0;
        draw_purple_guard(player->x, player->y, astra_parry_active(), player_scale);
        assert(stub_circle_color == 0); /* basic attack cancelled the shield */
        astra_parry_t = 0;
        astra_parry_blocked = 0;
        astra_cd = 0;
        /* dash activates attack sprite for both player and bot azum. */
        dash_active = 1;
        assert(player_punching_now() == 1);
        dash_active = 0;
        enemy_dash_active = 1;
        assert(enemy_punching_now() == 1);
        enemy_dash_active = 0;

        /* bot astra follows the same rule: its purple block cannot fall
         * through into the generic punch state either. */
        enemy_class = CLASS_ASTRA;
        enemy->x = 500;
        enemy->y = 400;
        player->x = 400;
        player->y = 400;
        enemy_start_astra_parry();
        assert(egrab_parry_t > 0 && enemy_tick_class_abilities() == 0);
        enemy->state = 0;
        assert(enemy_visual_punching() == 2);
        assert(start_enemy_attack() == 0 && egrab_parry_t > 0 && enemy->state == 0);
        egrab_parry_t = 0;
        touch_game(atk2_x, atk2_y, 1, 7);

        /* 2b) blocking >=1 hit absorbs 100% of damage + stun, waits 0.42 s before
         *     strike can be pressed, then keeps it open for 0.85 s. */
        astra_cd = 0;
        player->hp = 19;
        touch_game(atk2_x, atk2_y, 0, 7);
        touch_game(atk2_x, atk2_y, 1, 7);
        assert(astra_parry_active() == 1);
        take_damage_at(6.5, 500, 400);
        stun_player(0.55);
        assert(fabs(player->hp - 19.0) < 1e-9 && player_stun == 0);
        assert(fabs(astra_strike_unlock_t - 0.42) < 1e-9 && astra_grab_ready_t == 0);
        /* the dedicated strike pad does nothing during the 0.42 s pause. */
        touch_game(atk3_x, atk3_y, 0, 8);
        touch_game(atk3_x, atk3_y, 1, 8);
        assert(astra_state == 0 && astra_grab_ready_t == 0 && astra_strike_unlock_t > 0);
        int unlock_ticks = 0;
        while (astra_strike_unlock_t > 0 && unlock_ticks < 40) {
            tick_astra();
            unlock_ticks++;
        }
        assert(unlock_ticks >= 25 && unlock_ticks <= 26);
        assert(fabs(astra_grab_ready_t - 0.85) < 1e-9);
        adm_reset_log();
        draw_controls();
        assert(adm_has_text("Щит") == 0 && adm_has_text("Захват") == 0);
        /* both icon pads remain present; readiness enables only atk3. */
        assert(astra_grab_ready_t > 0 && atk2_x != atk3_x);

        for (int f = 0; f < 50; f++)
            tick_astra();
        assert(astra_grab_ready_t > 0 && astra_cd == 0);
        tick_astra();
        tick_astra();
        assert(astra_grab_ready_t == 0 && astra_state == 0);
        assert(fabs(astra_cd - astra_grab_miss_cd) < 0.05);

        /* 2c) pressing after the 0.42 s unlock pause performs pullback + 245 px forward dash + stun. */
        astra_cd = 0;
        player->x = 400;
        player->y = 400;
        player->angle = 0;
        arr_set(fighter_swings, FLOOK_ME, 1);
        enemy_class = CLASS_ORDINARY;
        enemy->x = 470;
        enemy->y = 400;
        enemy->hp = enemy->max_hp = 20;
        enemy->stun = 0;
        touch_game(atk2_x, atk2_y, 0, 7);
        touch_game(atk2_x, atk2_y, 1, 7);
        take_damage_at(3.0, 500, 400);
        assert(fabs(astra_strike_unlock_t - 0.42) < 1e-9 && fabs(player->hp - 19.0) < 1e-9);
        while (astra_strike_unlock_t > 0)
            tick_astra();
        assert(fabs(astra_grab_ready_t - 0.85) < 1e-9);
        /* strike is a second button; shield remains its own first button. */
        touch_game(atk3_x, atk3_y, 0, 8);
        touch_game(atk3_x, atk3_y, 1, 8);
        assert(astra_state == 1 && astra_grab_ready_t == 0 && astra_parry_t == 0);
        assert(fabs(astra_ability_lunge_tx - (400.0 + astra_ability_lunge_dist)) < 1e-6 && player_punching_now() == 1);
        {
            double saved_dt2 = dt;
            dt = 0.02;
            int ab_frames = (int)(ASTRA_STRIKE_DELAY / dt + 0.999) - 1;
            for (int f = 0; f < ab_frames; f++)
                tick_astra();
            assert(enemy->stun == 0);
            tick_astra();
            assert(player_punching_now() == 1 && fighter_pose_of(FLOOK_ME, player_punching_now()) == 1);
            assert(fabs(enemy->stun - ASTRA_STRIKE_STUN) < 1e-9 &&
               fabs(enemy->hp - (20.0 - ASTRA_STRIKE_DAMAGE * PLAYER_DAMAGE_BONUS)) < 1e-6);
            for (int f = 0; f < 60 && astra_state != 0; f++)
                tick_astra();
            assert(astra_state == 0 && fabs(astra_cd - astra_cd_for(0)) < 1e-9);
            for (int f = 0; f < 60 && player_punching_now() == 1; f++)
                tick_astra();
            assert(player_punching_now() == 0);
            dt = saved_dt2;
        }
        /* enemy hp bar fills left-to-right like player's hp bar. */
        enemy->hp = 10;
        enemy->max_hp = 20;
        stub_enemy_hp_fill_x = -1;
        draw_game();
        assert(fabs(stub_enemy_hp_fill_x - (screen_w - screen_w / 4 - 20 + 4)) < 0.05);
        enemy->stun = 0;
        astra_cd = 0;

        /* 3) enemy turns through a visible windup before punching and activating its hitbox. */
        player_class = CLASS_ORDINARY;
        player->x = 460;
        player->y = 400;
        player->hp = 20;
        player->max_hp = 20;
        revive_prot = 0;
        enemy_class = CLASS_ORDINARY;
        enemy->x = 400;
        enemy->y = 400;
        enemy->angle = 0;
        enemy->hp = 20;
        enemy->max_hp = 20;
        enemy->stun = 0;
        enemy->state = 0;
        enemy_punch_a = 0;
        assert(start_enemy_attack() == 1);
        assert(enemy->state == 5 && enemy_punching_now() == 0 && player->hp == 20);
        update_enemy();
        tick_hitbox_fades();
        assert(enemy_punch_a == 0 && player->hp == 20);
        int windup_frames = 0;
        while (enemy->state == 5 && windup_frames < 100) {
            update_enemy();
            windup_frames++;
        }
        assert(windup_frames < 100 && enemy->state == 2 && enemy_punching_now() == 1);
        tick_hitbox_fades();
        assert(enemy_punch_a > 0 && player->hp == 20);
        update_enemy();
        assert(player->hp < 20.0);
        enemy->state = 0;
        enemy_punch_a = 0;
        game_state = ST_LOBBY;
    }

    /* ccp modifiers remain separate from full admin rights and gift access. */
    {
        assert(admin_slot("Dimasi4ek229") == 1 && admin_slot("dimasi4ek229") == 1);
        assert(admin_slot("Sanch") == 0 && admin_slot("sanch") == 0 && admin_slot("SANCH") == 0);
        assert(admin_slot("qwertyuiopajcb") == 0 && admin_slot("QWERTYUIOPAJCB") == 0);
        assert(strcmp(admin_nick_of(1), "Dimasi4ek229") == 0);
        assert(((uint32_t)admin_color_of("Sanch", 0xFFFFFFFF) & 0xFFFFFFu) == 0xFFD54Au);
        assert(((uint32_t)admin_head_color_of("Sanch", 0xFFFFFFFF) & 0xFFFFFFu) == 0xFFDD33u);
        assert(((uint32_t)admin_color_of("qwertyuiopajcb", 0xFFFFFFFF) & 0xFFFFFFu) == 0x4FC3F7u);
        assert(((uint32_t)admin_head_color_of("qwertyuiopajcb", 0xFFFFFFFF) & 0xFFFFFFu) == 0x33A8FFu);
        assert(((uint32_t)admin_color_of("Dimasi4ek229", 0xFFFFFFFF) & 0xFFFFFFu) == 0xFF4444u);
        assert((uint32_t)admin_color_of("Player2", 0xFFFFFFFF) == 0xFFFFFFFFu);
        assert(nick_shimmers("Dimasi4ek229") == 1 && nick_shimmers("Sanch") == 1 &&
               nick_shimmers("qwertyuiopajcb") == 1 && nick_shimmers("Player2") == 0);

        /* qwertyuiopajcb keeps only local cheats plus the narrow event tab.
         * there is no full admin identity or seasonal/server privilege. */
        stub_login_status = 2;
        snprintf(stub_login_nick, sizeof(stub_login_nick), "qwertyuiopajcb");
        astra_ability_refresh();
        stub_christmas = 0;
        assert(is_admin() == 0 && admin_playing() == 0 && dev_access() == 0);
        assert(seasonal_content_allowed() == 0 && bpass_allowed() == 0 && bpass_rewards_allowed() == 0);
        assert(admin_modifiers_allowed() == 1 && admin_gifts_allowed() == 0 && admin_events_allowed() == 1);
        assert(strcmp(admin_nick_of(0), "qwertyuiopajcb") == 0);
        /* the retired operator nick is an ordinary account now: no events,
         * no ccp modifiers, no meme skin, no operator colors. */
        snprintf(stub_login_nick, sizeof(stub_login_nick), "%s", "qwertyuiopaj1234");
        assert(admin_events_allowed() == 0 && admin_modifiers_allowed() == 0 && admin_gifts_allowed() == 0);
        assert(meme_skin_nick("qwertyuiopaj1234") == 0 && nick_shimmers("qwertyuiopaj1234") == 0);
        assert((uint32_t)admin_color_of("qwertyuiopaj1234", 0xFFFFFFFF) == 0xFFFFFFFFu);
        assert((uint32_t)admin_head_color_of("qwertyuiopaj1234", 0xFFFFFFFF) == 0xFFFFFFFFu);
        snprintf(stub_login_nick, sizeof(stub_login_nick), "%s", "qwertyuiopajcb");
        language = 1;
        game_state = ST_LOBBY;
        admin_panel_open = 1;
        admin_tab = 0;
        assert(admin_commands_allowed() == 1 && admin_tab_slots() == 2 && admin_has_tabs() == 1);
        adm_reset_log();
        admin_draw();
        assert(adm_has_text("CCP") == 1 && adm_has_text("Бессмертие") == 1);
        assert(adm_has_text("Админ команды") == 1 && adm_has_text("Подарки") == 0 &&
               adm_has_text("Модификаторы") == 0);
        admin_panel_open = 0;

        /* without the global flag, sanch has ordinary visuals and no event.
         * stored rewards remain, but the live event does not grant new candy
         * awards or battle pass access to non-admin accounts. */
        double saved_global_xmas = stub_christmas;
        stub_christmas = 0;
        stub_login_status = 2;
        snprintf(stub_login_nick, sizeof(stub_login_nick), "Sanch");
        astra_ability_refresh();
        winter_theme = 1;
        candy_enabled = 1;
        bp_claimed = 7;
        bp_xp = 300;
        candies = 77;
        set_class_owned(CLASS_SANTA, 1);
        player_class = CLASS_SANTA;
        assert(is_admin() == 0 && admin_playing() == 0);
        assert(dev_access() == 0);
        assert(seasonal_content_allowed() == 0 && winter_theme_on() == 0 && christmas_active() == 0);
        assert(christmas_snowballs_on() == 0 && christmas_pad_hit(10, 10) == 0);
        assert(bpass_allowed() == 0 && bpass_rewards_allowed() == 0 && candies_on() == 0);
        assert(admin_modifiers_allowed() == 1 && admin_gifts_allowed() == 0);

        double saved_theme_mode_sanch = theme_mode;
        double saved_theme_chosen_sanch = theme_chosen;
        stub_christmas = 1;
        theme_chosen = 1;
        theme_mode = 0; /* chosen ordinary visuals do not hide the live event */
        assert(seasonal_content_allowed() == 1 && winter_theme_on() == 0);
        assert(bpass_allowed() == 1 && bpass_rewards_allowed() == 1 && candies_on() == 1);
        assert(candy_awards_allowed() == 1 && christmas_snowballs_on() == 1);
        stub_christmas = 0;
        theme_mode = saved_theme_mode_sanch;
        theme_chosen = saved_theme_chosen_sanch;

        progress_normalize();
        assert(fabs(candies - 77.0) < 1e-9);
        assert(class_owned_of(CLASS_SANTA) == 1 && class_visible(CLASS_SANTA) == 1 && player_class == CLASS_SANTA);
        /* a hidden battle pass cannot be claimed or spend his candies. */
        bp_claim(1);
        assert(bp_claimed == 7 && fabs(candies - 77.0) < 1e-9);
        adm_reset_log();
        language = 1;
        draw_lobby_money();
        assert(candies_on() == 0 && fabs(candies - 77.0) < 1e-9);
        /* elf ebuc is retained only by its tier-three battle pass entitlement. */
        achievement_mask = 0;
        ebuc_elf_owned = 0;
        bp_claimed = 0;
        ebuc_skin = SKIN_SPECIAL;
        progress_normalize();
        assert(skin_unlocked_for(CLASS_EBUC, SKIN_SPECIAL) == 0 && ebuc_skin == SKIN_NORMAL);
        bp_claimed = 3;
        progress_normalize();
        assert(skin_unlocked_for(CLASS_EBUC, SKIN_SPECIAL) == 1);

        /* efy gets the moderator ccp without gift management or primary admin rights. */
        snprintf(stub_login_nick, sizeof(stub_login_nick), "Efy");
        astra_ability_refresh();
        assert(is_admin() == 0 && admin_playing() == 0 && admin_slot("Efy") == 0);
        assert(admin_modifiers_allowed() == 1 && admin_gifts_allowed() == 0);
        admin_panel_open = 1;
        admin_tab = 1;
        admin_panel_press(admin_panel_x() + admin_panel_w() * 0.25, admin_content_top() + 8);
        assert(admin_tab == 0);
        adm_reset_log();
        admin_draw();
        assert(adm_has_text("CCP") == 1 && adm_has_text("Подарки") == 0 && adm_has_text("Выдать подарок") == 0);
        admin_panel_open = 0;

        /* sanch sees ccp with regular modifiers only and no gift management tab. */
        adm_reset_log();
        game_state = ST_LOBBY;
        admin_panel_open = 1;
        admin_tab = 1;
        admin_panel_press(admin_panel_x() + admin_panel_w() * 0.25, admin_content_top() + 8);
        assert(admin_tab == 0);
        adm_reset_log();
        language = 1;
        admin_draw();
        assert(adm_has_text("CCP") == 1 && adm_has_text("Бессмертие") == 1);
        assert(adm_has_text("Модификаторы") == 0 && adm_has_text("Подарки") == 0 &&
               adm_has_text("Выдать подарок") == 0 && adm_has_text("Админ команды") == 0);
        cheat_god = 1;
        cheat_damage = 1;
        assert(admin_cheat_god() == 1 && fabs(admin_cheat_damage_mult() - 5.0) < 1e-9);
        cheat_god = 0;
        cheat_damage = 0;
        admin_panel_open = 0;
        bp_claimed = 0;
        bp_xp = 0;
        winter_theme = 0;
        player_class = CLASS_ORDINARY;
        set_class_owned(CLASS_SANTA, 0);

        stub_christmas = 1;

        /* dimasi4ek229 retains full ccp (both cheats & gifts), winter theme, and bp (tier 6 = +100 cups). */
        snprintf(stub_login_nick, sizeof(stub_login_nick), "Dimasi4ek229");
        astra_ability_refresh();
        winter_theme = 1;
        theme_mode = 1;
        theme_chosen = 1;
        assert(is_admin() == 1 && dev_access() == 1 && winter_theme_on() == 1);
        assert(bpass_allowed() == 1 && candies_on() == 1 && admin_gifts_allowed() == 1);
        adm_reset_log();
        language = 1;
        admin_panel_open = 1;
        admin_draw();
        assert(adm_has_text("CCP") == 1 && adm_has_text("Читы") == 1 && adm_has_text("Подарки") == 1);
        assert(adm_has_text("Админ команды") == 1 && admin_tab_slots() == 3);
        admin_panel_open = 0;
        winter_theme = 0;

        /* first four requested rewards: 10 cups -> 5 candies; 50 candies
         * -> 15 cups; 100 candies -> elf ebuc; 75 cups -> 5 candies.
         * tier 8 grants arctic astra for 50 candies; tier 9 returns cups;
         * tier 10 unlocks santa. every later unlock is paid with candies. */
        candies = 2000;
        cups = 200;
        bp_xp = 1000;
        bp_claimed = 0;
        ebuc_elf_owned = 0;
        astra_arctic_owned = 0;
        ordinary_garland_owned = 0;
        set_class_owned(CLASS_SANTA, 0);
        language = 0;
        assert(strcmp(bp_reward_text(1), "+5 candies") == 0);
        assert(strcmp(bp_reward_text(2), "+15 cups") == 0);
        assert(strcmp(bp_reward_text(3), "Elf ebuC") == 0);
        assert(strcmp(bp_reward_text(4), "+5 candies") == 0);
        assert(strcmp(bp_reward_text(8), "Arctic Astra") == 0);
        assert(strcmp(bp_reward_text(9), "+150 cups") == 0);
        assert(strcmp(bp_reward_text(10), "Santa") == 0);
        assert(bp_cost(1) == 10 && bp_cost_uses_cups(1) == 1);
        assert(bp_cost(2) == 50 && bp_cost_uses_cups(2) == 0);
        assert(bp_cost(3) == 100 && bp_cost_uses_cups(3) == 0);
        assert(bp_cost(4) == 75 && bp_cost_uses_cups(4) == 1);
        assert(bp_cost(8) == 50 && bp_cost_uses_cups(8) == 0);
        for (int t = 5; t <= BP_TIERS; t++) assert(bp_cost_uses_cups(t) == 0);
        /* only the immediately claimable tier is revealed; distant cards use
         * a plain unknown-reward label, without fog or a top progress bar. */
        bpass_open();
        tex_region_round_draws = 0;
        tex_region_round_radius = 0;
        adm_reset_log();
        draw_bpass();
        assert(adm_has_text("+5 candies") == 1 && adm_has_text("???") == 1);
        assert(tex_region_round_draws == 1 && tex_region_round_radius >= 20);
        double cups_before_t1 = cups;
        double candies_before_t1 = candies;
        bp_claim(1);
        assert(bp_claimed == 1 && fabs(cups - (cups_before_t1 - 10)) < 1e-9 &&
               fabs(candies - (candies_before_t1 + 5)) < 1e-9);
        double cups_before_t2 = cups;
        double candies_before_t2 = candies;
        bp_claim(2);
        assert(bp_claimed == 2 && fabs(cups - (cups_before_t2 + 15)) < 1e-9 &&
               fabs(candies - (candies_before_t2 - 50)) < 1e-9);
        bp_claim(3);
        assert(bp_claimed == 3 && ebuc_elf_owned == 1);
        double cups_before_t4 = cups;
        double candies_before_t4 = candies;
        bp_claim(4);
        assert(bp_claimed == 4 && fabs(cups - (cups_before_t4 - 75)) < 1e-9 &&
               fabs(candies - (candies_before_t4 + 5)) < 1e-9);
        bp_claim(5);
        bp_claim(6);
        bp_claim(7);
        bp_claim(8);
        assert(bp_claimed == 8 && astra_arctic_owned == 1);
        double cups_before_t9 = cups;
        bp_claim(9);
        assert(bp_claimed == 9 && fabs(cups - (cups_before_t9 + 150)) < 1e-9);
        bp_claim(10);
        assert(bp_claimed == 10 && class_owned_of(CLASS_SANTA) == 1);
        bp_claimed = 0;
        bp_xp = 0;

        stub_frame_seconds = 0.05;
        gift_shimmer_t = 0;
        uint32_t hue0 = gift_emerald_tint();
        for (int f = 0; f < 16; f++) gift_shimmer_tick();
        uint32_t hue1 = gift_emerald_tint();
        for (int f = 0; f < 16; f++) gift_shimmer_tick();
        uint32_t hue2 = gift_emerald_tint();
        assert(gift_shimmer_t > 0 && hue0 != hue1 && hue1 != hue2 && hue0 != hue2);
        stub_frame_seconds = 0;
        stub_christmas = saved_global_xmas;
    }

    /* combat & ui regressions: single-collapse remote universe, join baselining,
     * try_revive debuff clear + tiny-screen guard, revive_prot guards, and rooms_open reset. */
    {
        /* 1) remote universe collapses once per cast counter increment (no infinite loop). */
        screen_w = 1280;
        screen_h = 720;
        dt = 0.1;
        finished = 0;
        game_state = ST_ONLINE;
        stub_net_slot = 0;
        stub_online[2] = 1;
        stub_level[2] = 0;
        stub_universe[2] = 1;
        stub_ux[2] = 0.5;
        stub_uy[2] = 0.5;
        player_class = CLASS_ORDINARY;
        player->max_hp = 100;
        player->hp = 100;
        player_block = 0;
        revive_prot = 0;
        arr_set(remote_universe, 2 * universe_fields, 0);
        arr_set(remote_universe, 2 * universe_fields + 1, 0);
        for (int f = 0; f < 40; f++)
            update_remote_universe();
        double hp_after_one = player->hp;
        assert(hp_after_one < 100.0 && hp_after_one > 0.0);
        for (int f = 0; f < 40; f++)
            update_remote_universe();
        assert(fabs(player->hp - hp_after_one) < 1e-9);

        /* 2) joining mid-match baselines remote counters so pre-join abilities do not replay. */
        stub_universe[3] = 7;
        stub_brick[3] = 4;
        stub_online[3] = 1;
        stub_ralive[3] = 1;
        stub_hp[3] = 20;
        stub_class[3] = CLASS_EBUC;
        arr_set(remotes, 3 * remote_fields, 0);
        remote_bricks_reset();
        read_remotes();
        remote_bricks_tick();
        assert(rb_on[3] == 0);
        for (int f = 0; f < 40; f++)
            update_remote_universe();
        assert(fabs(player->hp - hp_after_one) < 1e-9);
        stub_online[2] = 0;
        stub_online[3] = 0;

        /* 3) rb_burst and online codecracker bite respect revive_prot invulnerability. */
        player->x = 400;
        player->y = 300;
        player->hp = 20;
        player->max_hp = 20;
        revive_prot = 1.0;
        rb_bounces[1] = 3;
        rb_burst(1, 400, 300);
        assert(fabs(player->hp - 20.0) < 1e-9);

        stub_online[1] = 1;
        stub_ralive[1] = 1;
        stub_hp[1] = 12;
        stub_class[1] = CLASS_CODECRACKER;
        stub_cc_super[1] = 1;
        stub_rx[1] = 400.0 / screen_w;
        stub_ry[1] = 300.0 / screen_h;
        arr_set(remotes, 1 * remote_fields, 0);
        read_remotes();
        arr_set(codecracker_touch_cds, max_players + 1, 0);
        codecracker_tick_online();
        assert(fabs(player->hp - 20.0) < 1e-9);
        stub_online[1] = 0;
        stub_cc_super[1] = 0;
        revive_prot = 0;

        /* 3b) network skins are validated as exact class/skin pairs. private
         * meme also requires its permitted nickname; shared numeric ids cannot
         * turn codecracker into astra arctic or another class's skin. */
        {
            char saved_remote_nick[sizeof(stub_nicks[1])];
            snprintf(saved_remote_nick, sizeof(saved_remote_nick), "%s", stub_nicks[1]);
            stub_online[1] = 1;
            stub_ralive[1] = 1;
            stub_hp[1] = 10;
            stub_class[1] = CLASS_AZUM;
            stub_rskin[1] = SKIN_MEME;
            snprintf(stub_nicks[1], sizeof(stub_nicks[1]), "%s", "ordinary_player");
            arr_set(remotes, 1 * remote_fields, 0);
            read_remotes();
            assert(arr_get(remotes, 1 * remote_fields + 11) == SKIN_NORMAL);
            snprintf(stub_nicks[1], sizeof(stub_nicks[1]), "%s", ADMIN_NICK);
            arr_set(remotes, 1 * remote_fields, 0);
            read_remotes();
            assert(arr_get(remotes, 1 * remote_fields + 11) == SKIN_MEME);
            stub_rskin[1] = SKIN_ASTRA_ARCTIC; /* unused azum slot */
            arr_set(remotes, 1 * remote_fields, 0);
            read_remotes();
            assert(arr_get(remotes, 1 * remote_fields + 11) == SKIN_NORMAL);
            stub_class[1] = CLASS_ASTRA;
            stub_rskin[1] = SKIN_ASTRA_ARCTIC;
            arr_set(remotes, 1 * remote_fields, 0);
            read_remotes();
            assert(arr_get(remotes, 1 * remote_fields + 11) == SKIN_ASTRA_ARCTIC);
            stub_class[1] = CLASS_CODECRACKER;
            arr_set(remotes, 1 * remote_fields, 0);
            read_remotes();
            assert(arr_get(remotes, 1 * remote_fields + 11) == SKIN_NORMAL);
            stub_rskin[1] = SKIN_PUPPET;
            arr_set(remotes, 1 * remote_fields, 0);
            read_remotes();
            assert(arr_get(remotes, 1 * remote_fields + 11) == SKIN_PUPPET);
            snprintf(stub_nicks[1], sizeof(stub_nicks[1]), "%s", saved_remote_nick);
            stub_online[1] = 0;
            stub_rskin[1] = 0;
        }

        /* 4) azum's manual second life clears status effects while alive;
         * defeat itself no longer causes an automatic revive. */
        game_state = ST_SOLO;
        player_class = CLASS_AZUM;
        azum_revived = 0;
        player->max_hp = player_max_hp_for(CLASS_AZUM);
        player->hp = 4;
        player_stun = 0;
        player_freeze = 2.0;
        player_santa_slow = 2.0;
        player_poison = 3.0;
        screen_w = 120;
        screen_h = 100;
        player->x = 60;
        player->y = 50;
        assert(azum_activate_second_life() == 1);
        assert(fabs(player->hp - player_max_hp_for(CLASS_AZUM)) < 1e-9);
        assert(player_stun == 0 && player_freeze == 0 && player_santa_slow == 0 && player_poison == 0);
        player->hp = 0;
        assert(try_revive() == 0);
        screen_w = 1280;
        screen_h = 720;

        /* 5) rooms_open clears stale create/join input buffers. */
        snprintf(rooms_name_buf, sizeof(rooms_name_buf), "%s", "stale-room");
        snprintf(rooms_pass_buf, sizeof(rooms_pass_buf), "%s", "stale-pass");
        rooms_name = rooms_name_buf;
        rooms_pass = rooms_pass_buf;
        rooms_open();
        assert(rooms_name_buf[0] == 0 && rooms_pass_buf[0] == 0);
        assert(str_len(rooms_name) == 0 && str_len(rooms_pass) == 0);
        game_state = ST_LOBBY;
        dt = 1.0 / 60.0;
    }

    /* bot ebuc mode switching and santa alternating straight / zigzag (-10% size) snowflakes. */
    {
        /* 1) bot ebuc alternates between dispenser turret (mode 0) and bouncing projectile (mode 1). */
        screen_w = 1280;
        screen_h = 720;
        dt = 0.05;
        finished = 0;
        game_state = ST_SOLO;
        enemy_reset_class_state();
        enemy_class = CLASS_EBUC;
        enemy->x = 300;
        enemy->y = 360;
        enemy->hp = 20;
        enemy->max_hp = 20;
        enemy->state = 0;
        player->x = 700;
        player->y = 360;
        player->hp = 20;
        player->max_hp = 20;
        player_block = 0;
        revive_prot = 0;
        assert(enemy_ball_mode == 0 && enemy_turret_count_alive() == 0);

        /* first cast: places turret and switches enemy_ball_mode to 1. */
        enemy_super_cd = 0;
        assert(enemy_tick_class_abilities() == 1);
        assert(enemy_super_kind == 0 && enemy_ball_mode == 1);
        assert(enemy_turret_count_alive() == 1 && enemy_ball_active() == 0);

        /* second cast: fires bouncing projectile and switches enemy_ball_mode back to 0. */
        enemy_super_cd = 0;
        assert(enemy_tick_class_abilities() == 1);
        assert(enemy_super_kind == 0 && enemy_ball_mode == 0);
        assert(enemy_ball_active() == 1);
        for (int f = 0; f < 40 && enemy_ball_active() == 1; f++)
            tick_enemy_class();
        assert(enemy_ball_active() == 0 && player->hp < 20.0);

        /* when all 3 turret slots are full, bot ebuc forces projectile mode even if mode was 0. */
        enemy_place_turret();
        enemy_place_turret();
        assert(enemy_turret_count_alive() == 3);
        enemy_ball_mode = 0;
        enemy_super_cd = 0;
        assert(enemy_tick_class_abilities() == 1);
        assert(enemy_super_kind == 0 && enemy_ball_active() == 1);
        enemy_reset_class_state();

        /* 2) santa alternates: cast 1 normal straight, cast 2 10%-smaller left-right zigzag, cast 3 straight, cast 4 zigzag. */
        assert(snow_is_zigzag(1) == 0 && fabs(snow_scale_for(1) - 1.0) < 1e-9 && fabs(snow_radius_for(1) - 24.0) < 1e-9);
        assert(snow_is_zigzag(2) == 1 && fabs(snow_scale_for(2) - 0.9) < 1e-9 && fabs(snow_radius_for(2) - 21.6) < 1e-9);
        assert(snow_is_zigzag(3) == 0 && fabs(snow_scale_for(3) - 1.0) < 1e-9);
        assert(snow_is_zigzag(4) == 1 && fabs(snow_scale_for(4) - 0.9) < 1e-9);
        /* zigzag amplitude and frequency are both about 1.5x the old values. */
        assert(fabs(snow_zigzag_lateral((0.20 / 1.5) * 0.25) - 48.0) < 1e-9);
        assert(fabs(snow_zigzag_lateral((0.20 / 1.5) * 0.75) + 48.0) < 1e-9);
        assert(fabs(snow_zigzag_lateral(0.20 / 1.5)) < 1e-9);

        player_class = CLASS_SANTA;
        player->x = 200;
        player->y = 360;
        player->angle = 0;
        enemy->x = 1100;
        enemy->y = 360;
        enemy->hp = 20;
        gift->active = 0;
        gift->shot = 0;
        dt = 0.025;

        /* cast 1: straight normal snowflake along +x (y stays at 360). */
        start_super_effect_now();
        assert(gift->active == 1 && gift->shot == 1);
        for (int f = 0; f < 10; f++) {
            update_gift();
            assert(fabs(gift->y - 360.0) < 1e-9);
        }
        assert(gift->x > 200.0);
        gift->active = 0;

        /* cast 2: 10%-smaller zigzag snowflake moves forward along +x while oscillating both +y and -y. */
        start_super_effect_now();
        assert(gift->active == 1 && gift->shot == 2);
        double min_y = 360.0, max_y = 360.0, prev_x = gift->x;
        for (int f = 0; f < 12; f++) {
            update_gift();
            assert(gift->x > prev_x);
            prev_x = gift->x;
            if (gift->y < min_y) min_y = gift->y;
            if (gift->y > max_y) max_y = gift->y;
        }
        assert(max_y > 375.0 && min_y < 345.0);
        gift->active = 0;

        /* bot santa and online remote santa also alternate straight (shot 1) then zigzag (shot 2). */
        enemy_class = CLASS_SANTA;
        enemy->x = 900;
        enemy->y = 360;
        player->x = 200;
        player->y = 360;
        enemy_gift->shot = 0;
        enemy_start_snow();
        assert(enemy_gift->shot == 1);
        tick_enemy_gift();
        assert(fabs(enemy_gift->y - 360.0) < 1e-9);
        enemy_gift->active = 0;
        enemy_start_snow();
        assert(enemy_gift->shot == 2);
        tick_enemy_gift();
        tick_enemy_gift();
        assert(fabs(enemy_gift->y - 360.0) > 5.0 && enemy_gift->x < 900.0);
        enemy_gift->active = 0;

        game_state = ST_ONLINE;
        stub_net_slot = 0;
        stub_online[1] = 1;
        stub_snow[1] = 2;
        stub_sx[1] = 300.0 / screen_w;
        stub_sy[1] = 360.0 / screen_h;
        stub_sdx[1] = 1.0;
        stub_sdy[1] = 0.0;
        player->x = 1100;
        player->y = 360;
        arr_set(remote_snow, 1 * snow_fields, 1);
        arr_set(remote_snow, 1 * snow_fields + 1, 0);
        update_remote_snow();
        update_remote_snow();
        assert(fabs(arr_get(remote_snow, 1 * snow_fields + 4) - 360.0) > 5.0);
        assert(arr_get(remote_snow, 1 * snow_fields + 3) > 300.0);
        arr_set(remote_snow, 1 * snow_fields + 1, 0);
        stub_online[1] = 0;
        stub_snow[1] = 0;
        game_state = ST_LOBBY;
        dt = 1.0 / 60.0;
    }

    /* ebuc's projectile bursts on online remote contact, side-hand touch, and slow frames,
     * remote dead-reckoning decays cleanly on stop, and online defeat publishes alive == 0. */
    {
        screen_w = 1280;
        screen_h = 720;
        dt = 1.0 / 60.0;
        reset_battle();

        /* 1. online shooter's projectile bursts on living remote fighter instead of flying through. */
        game_state = ST_ONLINE;
        stub_net_slot = 0;
        player_class = CLASS_EBUC;
        ball_mode = 1;
        player->x = 300;
        player->y = 360;
        player->angle = 0;
        super_cd = 0;
        arr_set(remotes, 1 * remote_fields, 1);
        arr_set(remotes, 1 * remote_fields + 1, 480);
        arr_set(remotes, 1 * remote_fields + 2, 360);
        arr_set(remotes, 1 * remote_fields + 3, 0);
        arr_set(remotes, 1 * remote_fields + 4, 20);
        arr_set(remotes, 1 * remote_fields + 5, 1);
        ball_fire();
        assert(ball.active == 1);
        for (int f = 0; f < 30 && ball.active == 1; f++)
            ball_tick();
        assert(ball.active == 0 && ball.boom_t > 0);
        assert(ball.boom_x < 480);

        /* 2. grazing visible side hands of a fighter bursts the projectile in solo and online. */
        game_state = ST_SOLO;
        ball_reset();
        enemy->hp = 20;
        enemy->x = 500;
        enemy->y = 360;
        enemy->angle = 0; /* facing right: side hands extend vertically to +-23*cube_scale*enemy_scale (~58 px). */
        ball.active = 1;
        ball.x = 475;
        ball.y = 360 + 74; /* center offset 74 px: misses 40.3+24=64.3 old box, touches 58+24=82 visible hand! */
        ball.vx = BALL_SPEED;
        ball.vy = 0;
        ball.bounces = 0;
        ball.t = 0;
        dt = 0.08; /* slow frame spike: swept segment prevents tunneling past thin 4.5-texel hand! */
        ball_tick();
        assert(ball.active == 0 && ball.boom_t > 0);
        assert(enemy->hp < 20.0);
        dt = 1.0 / 60.0;

        /* 3. remote dead-reckoning has zero join velocity spike and settles onto nx,ny when stopped. */
        game_state = ST_ONLINE;
        reset_remote_smooth();
        arr_set(remotes, 1 * remote_fields, 1);
        arr_set(remotes, 1 * remote_fields + 1, 600);
        arr_set(remotes, 1 * remote_fields + 2, 360);
        arr_set(remotes, 1 * remote_fields + 5, 1);
        arr_set(remotes, 1 * remote_fields + 7, 600);
        arr_set(remotes, 1 * remote_fields + 8, 360);
        smooth_remotes();
        assert(fabs(arr_get(remotes, 1 * remote_fields + 1) - 600.0) < 1e-6);
        /* snapshot moves right by 18 px after 3 frames (360 px/s). */
        for (int f = 0; f < 3; f++)
            smooth_remotes();
        arr_set(remotes, 1 * remote_fields + 7, 618);
        for (int f = 0; f < 4; f++)
            smooth_remotes();
        assert(arr_get(remotes, 1 * remote_fields + 1) > 618.0);
        /* remote stops moving: smoothed position settles back onto 618 instead of staying offset. */
        for (int f = 0; f < 45; f++)
            smooth_remotes();
        assert(fabs(arr_get(remotes, 1 * remote_fields + 1) - 618.0) < 0.5);

        /* 4. online defeat immediately publishes hp == 0 and alive == 0. */
        stub_net_slot = 0;
        stub_pub_calls = 0;
        stub_pub_hp = 20;
        stub_pub_alive = 1;
        player_class = CLASS_ORDINARY;
        player->hp = 0;
        finish_game(2);
        assert(stub_pub_calls > 0 && stub_pub_hp == 0 && stub_pub_alive == 0);

        arr_set(remotes, 1 * remote_fields, 0);
        arr_set(remotes, 1 * remote_fields + 5, 0);
        stub_net_slot = -1;
        finished = 0;
        game_state = ST_LOBBY;
    }

    /* drag-over does not pulse buttons; normal punches hit after 0.2 s for player & remote. */
    {
        /* 1. dragging/moving over a button (action == 2) never triggers a press pulse. */
        game_state = ST_LOBBY;
        t_dir = 0;
        press_points_clear();
        press_pulses_clear();
        logic_touch(menu_x() + btn_w / 2, menu_row(0) + btn_h / 2, 2, 11);
        assert(press_point_n == 0);
        assert(button_press_k(menu_x(), menu_row(0), btn_w, btn_h) == 0);
        assert(press_phase[0] == 0);

        /* 2. player normal punch: pose immediate, hitbox/damage after 0.2 s. */
        game_state = ST_SOLO;
        finished = 0;
        dt = 0.02;
        player_class = CLASS_ORDINARY;
        player_level = 0;
        player->x = 400;
        player->y = 400;
        player->angle = 0;
        player->hp = player->max_hp = 20;
        enemy_class = CLASS_ORDINARY;
        enemy->x = 460;
        enemy->y = 400;
        enemy->hp = enemy->max_hp = 20;
        enemy->stun = 99; /* keep enemy stationary while checking immediate punch damage */
        punch->active = 0;
        punch_left = 0;
        punch_cd = 0;
        aim_a = 0;
        fire_punch();
        assert(punch->active == 1 && player_punching_now() == 1);
        update_game();
        assert(enemy->hp < 20.0);
        enemy->stun = 0;
        punch->active = 0;
        punch_left = 0;
        punch_cd = 0;

        /* 3. online remote normal punch: pose and hitbox are immediate. */
        game_state = ST_ONLINE;
        stub_net_slot = 0;
        finished = 0;
        player->x = 460;
        player->y = 400;
        player->hp = player->max_hp = 20;
        revive_prot = 0;
        arr_set(remotes, 1 * remote_fields, 1);
        arr_set(remotes, 1 * remote_fields + 1, 400);
        arr_set(remotes, 1 * remote_fields + 2, 400);
        arr_set(remotes, 1 * remote_fields + 3, 0);
        arr_set(remotes, 1 * remote_fields + 4, 20);
        arr_set(remotes, 1 * remote_fields + 5, 1);
        arr_set(remotes, 1 * remote_fields + 10, CLASS_ORDINARY);
        arr_set(remote_punches, 1 * punch_fields, 1);
        arr_set(remote_punches, 1 * punch_fields + 1, 400);
        arr_set(remote_punches, 1 * punch_fields + 2, 400);
        arr_set(remote_punches, 1 * punch_fields + 3, 1);
        arr_set(remote_punches, 1 * punch_fields + 4, 0);
        arr_set(remote_punches, 1 * punch_fields + 5, 0);
        arr_set(remote_punches, 1 * punch_fields + 6, 0);
        double remote_base_damage = astra_ability_punch_damage_net(CLASS_ORDINARY, net_player_level(1), 0);
        double remote_player_x0 = player->x;
        tick_remote_punches();
        update_remote_punches();
        assert(fabs(player->hp - (20.0 - remote_base_damage)) < 1e-9 && player->x == remote_player_x0 &&
               punch_player_push_left > 0 && arr_get(remote_punches, 1 * punch_fields) == 2);
        tick_punch_knockback();
        assert(player->x > remote_player_x0); /* recoil begins smoothly on following frames */
        punch_knockback_reset();
        clear_remote_punch(1);
        arr_set(remotes, 1 * remote_fields, 0);
        arr_set(remotes, 1 * remote_fields + 5, 0);
        stub_net_slot = -1;
        dt = 1.0 / 60.0;
        game_state = ST_LOBBY;
    }

    /* regression suite: room list scroll + search, event cube/santa scale & nicks,
     * elf ebuc custom dispenser + monochrome white beam, and 0-cup purchase guards. */
    {
        /* 1. st_rooms vertical scrolling, inertia, wheel, and case-insensitive search. */
        screen_w = 1280;
        screen_h = 720;
        t_dir = 0;
        acct_open = 0;
        docs_open = 0;
        warn_open = 0;
        studio_open = 0;
        admin_panel_open = 0;
        language = 1;
        stub_roomlist_count = 20;
        for (int i = 0; i < 20; i++) {
            snprintf(stub_room_names[i], sizeof(stub_room_names[i]), i % 5 == 0 ? "Alpha-%02d" : "Room-%02d", i);
        }
        game_state = ST_ROOMS;
        rooms_open();
        assert(rooms_filtered_count() == 20 && rooms_scroll_needed() == 1 && rooms_scroll_max() > 0);
        int pre_calls = stub_prep_calls;
        int sc_before = stub_scissor_calls;
        draw_rooms();
        assert(stub_scissor_calls >= sc_before + 2 && stub_scissor_active == 0);
        double sx = rooms_x() + rooms_w() / 2;
        double sy = rooms_list_y() + 180;
        logic_touch(sx, sy, 0, 201);
        logic_touch(sx, sy - 90, 2, 201);
        update_rooms();
        logic_touch(sx, sy - 160, 2, 201);
        logic_touch(sx, sy - 160, 1, 201);
        assert(stub_prep_calls == pre_calls && rooms_scroll > 100 && rooms_vel > 0);
        double scrolled = rooms_scroll;
        update_rooms();
        assert(rooms_scroll > scrolled);
        rooms_vel = 0;
        rooms_scroll_by(5000);
        assert(fabs(rooms_scroll - rooms_scroll_max()) < 1e-9);
        /* tap a visible bottom row after scrolling to join it. */
        double last_ry = rooms_row_y(19) + rooms_row_h() / 2;
        assert(last_ry >= rooms_list_y() && last_ry <= rooms_list_bottom());
        logic_touch(sx, last_ry, 0, 202);
        logic_touch(sx, last_ry, 1, 202);
        assert(stub_prep_calls == pre_calls + 1 && strcmp(stub_prep_name, "Room-19") == 0);
        rooms_waiting = 0;
        stub_prep_status = 0;
        /* search filter + clear button. */
        logic_touch(rooms_x() + 40, rooms_search_y() + rooms_search_h() / 2, 0, 203);
        assert(rooms_field == 3 && keyboard_visible() == 1);
        stub_kb_set("alpha");
        update_rooms();
        assert(rooms_filtered_count() == 4 && rooms_scroll_needed() == 0 && rooms_scroll == 0);
        assert(strcmp(rooms_filtered_name(0), "Alpha-00") == 0 && strcmp(rooms_filtered_name(3), "Alpha-15") == 0);
        stub_kb_set("no-such-room");
        update_rooms();
        assert(rooms_filtered_count() == 0);
        adm_reset_log();
        draw_rooms();
        assert(adm_has_text("Комнаты не найдены") == 1);
        /* clear search button restores full list. */
        logic_touch(rooms_x() + rooms_w() - rooms_search_h() / 2, rooms_search_y() + rooms_search_h() / 2, 0, 204);
        assert(str_len(rooms_search) != 0);
        logic_touch(rooms_x() + rooms_w() - rooms_search_h() / 2, rooms_search_y() + rooms_search_h() / 2, 1, 204);
        assert(str_len(rooms_search) == 0 && rooms_filtered_count() == 20);
        keyboard_hide();
        keyboard_clear();

        /* 2. event 4 cube & event 3 santa use the enlarged visual scale while
         * combat collision dimensions remain unchanged. */
        game_state = ST_ONLINE;
        event_mode = 4;
        event_t = 1.0;
        dice_event_reset();
        adm_reset_log();
        draw_dice_event();
        assert(last_ground && strcmp(last_ground, ORDINARY_TEX) == 0);
        assert(fabs(last_tex_scale - fighter_sprite_scale(player_scale)) < 1e-6);
        assert(adm_has_text("Кубик") == 1);
        event_mode = 3;
        santa_event_begin();
        plates_santa_t = 1.0;
        adm_reset_log();
        draw_event_santa();
        assert(last_ground && strcmp(last_ground, SANTA_TEX) == 0);
        assert(fabs(last_tex_scale - fighter_sprite_scale(player_scale)) < 1e-6);
        assert(adm_has_text("Дед Мороз") == 1);
        event_mode = 0;
        plates_phase = 0;

        /* 3. elf ebuc custom dispenser, white beam, and snow-white ball
         * (local, solo bot, and remote online player). */
        assert(strcmp(EBUC_ELF_DESPENSER_TEX, "ebuc_elf_dispenser.png") == 0);
        finished = 0;
        player_class = CLASS_EBUC;
        ebuc_skin = SKIN_SPECIAL;
        player->hp = 20;
        player->x = 500;
        player->y = 300;
        arr_set(turret_x, 0, 340);
        arr_set(turret_y, 0, 300);
        arr_set(turret_hp, 0, 10);
        arr_set(turret_maxhp, 0, 10);
        arr_set(turret_spawn_t, 0, 0);
        last_turret_slot = 0;
        adm_reset_log();
        draw_station();
        assert(last_ground && strcmp(last_ground, EBUC_ELF_DESPENSER_TEX) == 0);
        assert(adm_color_n >= 2);
        assert((adm_colors[0] & 0xFFFFFFu) == 0xFFFFFFu && (adm_colors[1] & 0xFFFFFFu) == 0xFFFFFFu);
        /* elf ball uses the same soft white/snowy palette as a snowball. */
        ball_reset();
        ball.active = 1;
        ball.x = 420;
        ball.y = 260;
        ball.trail_x[0] = 390;
        ball.trail_y[0] = 260;
        ball.trail_a[0] = 1;
        adm_reset_log();
        draw_ball();
        assert(adm_has_rgb(RGB(251,251,251)) == 1 && adm_has_rgb(0xEAF7FFu) == 1);
        /* a solo elf bot gets the same custom white ball. */
        game_state = ST_SOLO;
        enemy_class = CLASS_EBUC;
        enemy_skin = SKIN_SPECIAL;
        enemy_ball.active = 1;
        enemy_ball.x = 450;
        enemy_ball.y = 280;
        enemy_ball.trail_x[0] = 470;
        enemy_ball.trail_y[0] = 280;
        enemy_ball.trail_a[0] = 1;
        adm_reset_log();
        draw_enemy_ball();
        assert(adm_has_rgb(RGB(251,251,251)) == 1 && adm_has_rgb(0xEAF7FFu) == 1);
        game_state = ST_ONLINE;
        /* normal ebuc still uses the regular dispenser, green beam, and blue ball. */
        ebuc_skin = SKIN_NORMAL;
        adm_reset_log();
        draw_station();
        assert(last_ground && strcmp(last_ground, DESPENSER_TEX) == 0);
        assert(adm_color_n >= 2 && (adm_colors[0] & 0xFFFFFFu) != 0xFFFFFFu);
        adm_reset_log();
        draw_ball();
        assert(adm_has_rgb(RGB(58,139,255)) == 1 && adm_has_rgb(0x3A8BFFu) == 1);
        arr_set(turret_hp, 0, 0);
        /* remote online elf ebuc also renders custom dispenser + monochrome white beam. */
        stub_net_slot = 0;
        for (int k = 0; k < (int)(max_players * station_fields); k++) {
            arr_set(remote_station, k, 0);
        }
        arr_set(remotes, 1 * remote_fields, 1);
        arr_set(remotes, 1 * remote_fields + 1, 520);
        arr_set(remotes, 1 * remote_fields + 2, 320);
        arr_set(remotes, 1 * remote_fields + 4, 20);
        arr_set(remotes, 1 * remote_fields + 5, 1);
        arr_set(remotes, 1 * remote_fields + 10, CLASS_EBUC);
        arr_set(remotes, 1 * remote_fields + 11, SKIN_SPECIAL);
        arr_set(remote_station, 1 * station_fields, 1);
        arr_set(remote_station, 1 * station_fields + 1, 1);
        arr_set(remote_station, 1 * station_fields + 2, 360);
        arr_set(remote_station, 1 * station_fields + 3, 320);
        arr_set(remote_station, 1 * station_fields + 4, 10);
        adm_reset_log();
        draw_remote_station();
        assert(last_ground && strcmp(last_ground, EBUC_ELF_DESPENSER_TEX) == 0);
        assert(adm_color_n >= 2);
        assert((adm_colors[0] & 0xFFFFFFu) == 0xFFFFFFu && (adm_colors[1] & 0xFFFFFFu) == 0xFFFFFFu);
        rb_on[1] = 1;
        rb_x[1] = 410;
        rb_y[1] = 300;
        rb_trail_x[1][0] = 390;
        rb_trail_y[1][0] = 300;
        rb_trail_a[1][0] = 1;
        adm_reset_log();
        draw_remote_bricks();
        assert(adm_has_rgb(RGB(251,251,251)) == 1 && adm_has_rgb(0xEAF7FFu) == 1);
        /* the same remote class with its normal skin remains blue. */
        arr_set(remotes, 1 * remote_fields + 11, SKIN_NORMAL);
        adm_reset_log();
        draw_remote_bricks();
        assert(adm_has_rgb(RGB(58,139,255)) == 1 && adm_has_rgb(0x3A8BFFu) == 1);
        remote_bricks_reset();
        ball_reset();
        enemy_class = CLASS_ORDINARY;
        enemy_skin = SKIN_NORMAL;
        arr_set(remote_station, 1 * station_fields + 1, 0);
        arr_set(remotes, 1 * remote_fields, 0);
        arr_set(remotes, 1 * remote_fields + 5, 0);
        stub_net_slot = -1;

        /* 4. 0-cup / negative / nan / fractional balance purchase rejection. */
        stub_login_status = 2;
        snprintf(stub_login_nick, sizeof(stub_login_nick), "%s", "ZeroCupFriend");
        assert(admin_playing() == 0);
        set_class_owned(CLASS_AZUM, 0);
        set_class_owned(CLASS_EBUC, 0);
        set_class_owned(CLASS_ASTRA, 0);
        set_class_owned(CLASS_CODECRACKER, 0);
        player_class = CLASS_ORDINARY;
        set_class_progress(CLASS_ORDINARY, 0, 0);
        double bad_balances[5] = {0.0, -50.0, 0.0 / 0.0, 49.99, 84.99};
        for (int bi = 0; bi < 5; bi++) {
            cups = bad_balances[bi];
            candies = 0;
            pick_class(CLASS_AZUM);
            pick_class(CLASS_EBUC);
            pick_class(CLASS_ASTRA);
            pick_class(CLASS_CODECRACKER);
            assert(class_owned_of(CLASS_AZUM) == 0 && class_owned_of(CLASS_EBUC) == 0);
            assert(class_owned_of(CLASS_ASTRA) == 0 && class_owned_of(CLASS_CODECRACKER) == 0);
            assert(player_class == CLASS_ORDINARY);
            if (!(cups >= level_cost(1))) {
                assert(buy_level(CLASS_ORDINARY, 1) == 0 && class_unlocked_of(CLASS_ORDINARY) == 0);
            }
        }
        /* corrupt non-1 value in class_owned_tbl does not count as owned. */
        set_class_owned(CLASS_AZUM, 2);
        assert(class_owned_of(CLASS_AZUM) == 0);
        game_state = ST_LOBBY;
    }

    test_battle_camera_and_world_snow();
    test_santa_snow_chill();
    test_achievement_winter_snow();
    test_christmas_snowballs();
    test_offline_ordinary();
    test_admin_theme_clears_christmas();
    ordinary_gold_owned = 1;
    ordinary_gold_skin = SKIN_SPECIAL;
    ordinary_garland_owned = 0;
    ebuc_elf_owned = 0;
    astra_arctic_owned = 0;
    azum_skin = SKIN_NORMAL;
    assert(class_look(CLASS_ORDINARY, ordinary_gold_skin) == LOOK_GOLD);
    assert(strcmp(look_idle_tex(LOOK_GOLD), ORDINARY_GOLD_TEX) == 0);
    assert(strcmp(look_punch_tex(LOOK_GOLD), ORDINARY_GOLD_PUNCH_TEX) == 0);
    assert(look_ready(LOOK_GOLD) == 1);
    assert((int)skin_flags() == 48);
    santa_skin = SKIN_SPECIAL;
    assert((int)skin_flags() == 112);
    santa_skin = SKIN_NORMAL;
    ordinary_gold_owned = 0;
    ordinary_gold_skin = SKIN_NORMAL;
    ordinary_garland_owned = 1;
    ebuc_elf_owned = 1;
    astra_arctic_owned = 1;
    astra_skin = SKIN_ASTRA_ARCTIC;
    assert((int)skin_flags() == 392);
    ordinary_gold_skin = SKIN_GARLAND;
    assert((int)skin_flags() == 904);
    assert(skin_count_for(CLASS_ORDINARY) == 3 && skin_at_index(CLASS_ORDINARY, 2) == SKIN_GARLAND);
    assert(skin_unlocked_for(CLASS_ORDINARY, SKIN_GARLAND) == 1);
    assert(class_look(CLASS_ORDINARY, SKIN_GARLAND) == LOOK_ORDINARY_GARLAND);
    language = 0;
    assert(strcmp(skin_name_for(CLASS_ORDINARY, SKIN_GARLAND), "Garland") == 0);
    language = 1;
    assert(strcmp(skin_name_for(CLASS_ORDINARY, SKIN_GARLAND), "Гирлянда") == 0);
    assert(skin_count_for(CLASS_AZUM) == 2 && skin_count_for(CLASS_ASTRA) == 3 &&
           skin_count_for(CLASS_EBUC) == 2 && skin_count_for(CLASS_CODECRACKER) == 2);
    achievement_mask = ACH_TRUE_PUPPET;
    codecracker_skin = SKIN_NORMAL;
    player_class = CLASS_CODECRACKER;
    assert(class_has_skins(CLASS_CODECRACKER) == 1);
    assert(strcmp(skin_name_for(CLASS_CODECRACKER, SKIN_PUPPET), "Puppet") == 0);
    assert(skin_unlocked_for(CLASS_CODECRACKER, SKIN_PUPPET) == 1);
    pick_skin(1);
    assert(current_skin() == SKIN_PUPPET && ((int)skin_flags() & 2048) == 2048);
    assert(class_look(CLASS_CODECRACKER, SKIN_PUPPET) == LOOK_CODECRACKER_LOUTKA);
    assert(strcmp(fighter_sprite(CLASS_CODECRACKER, 0, SKIN_PUPPET), CODECRACKER_LOUTKA_TEX) == 0);
    assert(strcmp(fighter_sprite(CLASS_CODECRACKER, 1, SKIN_PUPPET), CODECRACKER_LOUTKA_PUNCH_TEX) == 0);
    player_class = CLASS_ORDINARY;
    codecracker_skin = SKIN_NORMAL;
    assert(skin_at_index(CLASS_ASTRA, 2) == SKIN_ASTRA_ARCTIC);
    {
        char saved_nick[sizeof(stub_login_nick)];
        double saved_cls = player_class, saved_login = stub_login_status;
        snprintf(saved_nick, sizeof(saved_nick), "%s", stub_login_nick);
        stub_login_status = 2;
        snprintf(stub_login_nick, sizeof(stub_login_nick), "%s", ADMIN_NICK);
        assert(skin_count_for(CLASS_AZUM) == 3 && skin_at_index(CLASS_AZUM, 2) == SKIN_MEME);
        int old_meme = meme_skin_selected;
        player_class = CLASS_AZUM;
        meme_skin_selected = 1;
        azum_skin = SKIN_NORMAL;
        assert(current_skin() == SKIN_MEME && ((int)skin_flags() & 1024) == 1024);
        meme_skin_selected = old_meme;
        player_class = saved_cls;
        stub_login_status = saved_login;
        snprintf(stub_login_nick, sizeof(stub_login_nick), "%s", saved_nick);
    }
    assert(skin_unlocked_for(CLASS_ASTRA, SKIN_ASTRA_ARCTIC) == 1);
    assert(skin_unlocked_for(CLASS_AZUM, SKIN_ASTRA_ARCTIC) == 0);
    assert(class_look(CLASS_AZUM, SKIN_ASTRA_ARCTIC) == LOOK_AZUM);
    assert(class_look(CLASS_ASTRA, SKIN_ASTRA_ARCTIC) == LOOK_ASTRA_ARCTIC);
    assert(strcmp(skin_name_for(CLASS_ASTRA, SKIN_ASTRA_ARCTIC), "Арктическая") == 0);
    assert(strcmp(skin_name_for(CLASS_SANTA, SKIN_SPECIAL), "Арктический") == 0);
    language = 0;
    assert(strcmp(skin_name_for(CLASS_ASTRA, SKIN_ASTRA_ARCTIC), "Arctic") == 0);
    assert(strcmp(skin_name_for(CLASS_SANTA, SKIN_SPECIAL), "Arctic") == 0);
    language = 1;
    astra_skin = SKIN_NORMAL;
    ebuc_elf_owned = 0;
    astra_arctic_owned = 0;
    {
        double saved_login = stub_login_status;
        char saved_nick[sizeof(stub_login_nick)];
        snprintf(saved_nick, sizeof(saved_nick), "%s", stub_login_nick);
        stub_login_status = 2;
        snprintf(stub_login_nick, sizeof(stub_login_nick), "%s", "ordinary_player");
        stub_wheel_spins = 2;
        stub_wheel_wins = 4;
        wheel_award_win();
        assert(stub_wheel_spins == 2 && stub_wheel_wins == 5); /* every win is stored */
        wheel_award_win();
        assert(stub_wheel_spins == 3 && stub_wheel_wins == 0); /* one spin for six wins. */
        /* the wheel screen itself stays admin-only. */
        snprintf(stub_login_nick, sizeof(stub_login_nick), "%s", ADMIN_NICK);
        int saved_language = language;
        language = 0;
        adm_reset_log();
        draw_lobby();
        assert(adm_has_text("Fortune wheel") == 1);
        /* the wheel button is public and deliberately hides the spin count. */
        snprintf(stub_login_nick, sizeof(stub_login_nick), "%s", "ordinary_player");
        adm_reset_log();
        draw_lobby();
        assert(adm_has_text("Fortune wheel") == 1);
        snprintf(stub_login_nick, sizeof(stub_login_nick), "%s", ADMIN_NICK);
        double saved_wheel_phase = ui_button_phase, saved_wheel_time = ui_button_t;
        double still_wheel_title_x, still_wheel_pointer_x, still_wheel_spin_x;
        ui_button_phase = 0;
        ui_button_t = 0;
        adm_reset_log();
        text_watch("Fortune wheel");
        wheel_capture_line_n = 0;
        wheel_capture_ring_n = 0;
        wheel_outline_capture = 1;
        draw_wheel();
        wheel_outline_capture = 0;
        assert(stub_watch_hit == 1 && wheel_capture_line_n == 7);
        still_wheel_title_x = stub_watch_x;
        still_wheel_pointer_x = wheel_capture_line_x1[6];
        still_wheel_spin_x = stub_gradient_x;
        assert(adm_has_text("Fortune wheel") == 1 && adm_has_text("Wins:") == 0);
        assert(adm_has_text("Cups") == 1);   /* sector units; no hidden "???" slice anymore */
        int hub_fill = 0, black_outline = 0, old_outline_color = 0;
        for (int ci = 0; ci < adm_color_n; ci++) {
            uint32_t rgb = adm_colors[ci] & 0xFFFFFFu;
            if (rgb == 0x101010u) hub_fill = 1;
            if (rgb == 0x000000u) black_outline = 1;
            if (rgb == 0x6A6A6Au || rgb == 0xB0B0B0u || rgb == 0x3C3C3Cu ||
                rgb == 0x828282u) old_outline_color = 1;
        }
        assert(hub_fill == 1 && black_outline == 1 && old_outline_color == 0);
        assert(wheel_capture_line_n == 7 && wheel_capture_ring_n == 1); /* 6 dividers + pointer */
        for (int oi = 0; oi < wheel_capture_line_n; oi++) {
            assert((wheel_capture_line_color[oi] & 0xFFFFFFu) == 0x000000u);
            assert(fabs(wheel_capture_line_width[oi] - 4.0) < 1e-6);
        }
        assert((wheel_capture_ring_color[0] & 0xFFFFFFu) == 0x000000u);
        assert(fabs(wheel_capture_ring_width[0] - 4.0) < 1e-6);
        /* odds are intentionally not printed above the wheel, and pumpkin
         * remains an exclusive skin rather than a wheel sector. */
        assert(adm_has_text("Reward chances") == 0);
        assert(adm_has_text("Pumpkin") == 0);
        assert(adm_has_text("CUPS") == 0 && adm_has_text("GOLD") == 0);
        assert(btn_w >= 156 && btn_h >= 42);

        double saved_wheel_anim = wheel_anim_t, saved_wheel_result = wheel_result_kind;
        double saved_wheel_cups = wheel_result_cups, still_wheel_spinning_x, still_wheel_reward_x;
        wheel_anim_t = WHEEL_SPIN_DURATION / 2;
        wheel_result_kind = 0;
        text_watch("The wheel is spinning...");
        draw_wheel();
        assert(stub_watch_hit == 1);
        still_wheel_spinning_x = stub_watch_x;
        wheel_anim_t = 0;
        wheel_result_kind = 2;
        wheel_result_cups = 35;
        text_watch("You won +35 cups");
        draw_wheel();
        assert(stub_watch_hit == 1);
        still_wheel_reward_x = stub_watch_x;

        /* wheel art, text, and its spin button retain fixed bounds. */
        for (int leaving = 0; leaving < 2; leaving++) {
            ui_button_phase = leaving ? 2 : 1;
            ui_button_t = (leaving ? ui_button_out_time : ui_button_in_time) * 0.5;
            adm_reset_log();
            text_watch("Fortune wheel");
            wheel_capture_line_n = 0;
            wheel_outline_capture = 1;
            draw_wheel();
            wheel_outline_capture = 0;
            assert(stub_watch_hit == 1 && wheel_capture_line_n == 7 &&
                   fabs(stub_watch_x - still_wheel_title_x) < 0.001 &&
                   fabs(wheel_capture_line_x1[6] - still_wheel_pointer_x) < 0.001 &&
                   fabs(stub_gradient_x - still_wheel_spin_x) < 0.001);

            wheel_anim_t = WHEEL_SPIN_DURATION / 2;
            wheel_result_kind = 0;
            text_watch("The wheel is spinning...");
            draw_wheel();
            assert(stub_watch_hit == 1 && fabs(stub_watch_x - still_wheel_spinning_x) < 0.001);
            wheel_anim_t = 0;
            wheel_result_kind = 2;
            wheel_result_cups = 35;
            text_watch("You won +35 cups");
            draw_wheel();
            assert(stub_watch_hit == 1 && fabs(stub_watch_x - still_wheel_reward_x) < 0.001);
        }
        text_watch("");
        ui_button_phase = saved_wheel_phase;
        ui_button_t = saved_wheel_time;
        wheel_anim_t = saved_wheel_anim;
        wheel_result_kind = saved_wheel_result;
        wheel_result_cups = saved_wheel_cups;

        assert(hit_button(lobby_wheel_button_x() + btn_w / 2, lobby_wheel_button_y() + btn_h / 2,
                          lobby_wheel_button_x(), lobby_wheel_button_y(), btn_w, btn_h) == 1);
        assert(adm_has_text("Back") == 1);
        language = saved_language;
        stub_wheel_spins = 999;
        stub_wheel_wins = 5;
        wheel_award_win();
        assert(stub_wheel_spins == 999 && stub_wheel_wins == 0);

        /* the wheel eases through several turns and stops on its selected slice. */
        stub_wheel_spins = 1;
        stub_wheel_wins = 0;
        wheel_anim_t = 0;
        wheel_rotation = 0;
        wheel_result_kind = 0;
        double saved_dt_wheel = dt;
        dt = 0.05;
        wheel_spin_do();
        assert(fabs(wheel_anim_t - WHEEL_SPIN_DURATION) < 1e-9);
        update_wheel();
        double first_rotation = wheel_rotation;
        dt = 0.20;
        update_wheel();
        assert(wheel_rotation > first_rotation && wheel_rotation < wheel_spin_start + wheel_spin_delta);
        while (wheel_anim_t > 0) update_wheel();
        double alignment = fmod(wheel_result_slice * (360.0 / 6.0) + wheel_rotation, 360.0);
        assert(alignment < 1e-6 || 360.0 - alignment < 1e-6);
        assert(ordinary_gold_owned == 0); /* pumpkin stays exclusive. */
        dt = saved_dt_wheel;
        stub_login_status = saved_login;
        snprintf(stub_login_nick, sizeof(stub_login_nick), "%s", saved_nick);
    }
    puts("wheel quest: public button, one spin per six wins, capped at 999");

    /* complaints are submitted only through a private chat command; neither
     * command text nor feedback is posted as a public room message. */
    {
        double saved_lang = language;
        double saved_login = stub_login_status;
        char saved_nick[sizeof(stub_login_nick)];
        snprintf(saved_nick, sizeof(saved_nick), "%s", stub_login_nick);
        stub_report_n = 0;
        language = 0;
        stub_login_status = 2;
        snprintf(stub_login_nick, sizeof(stub_login_nick), "%s", "Tester");
        assert(chat_report_command("/report Rude rude") == 1);
        assert(net_reports_count() == 1 && str_eq(chat_notice, "Report sent") == 1);
        assert(chat_report_command("/report Tester rude") == 1);
        assert(net_reports_count() == 1 && str_eq(chat_notice, "You cannot report yourself") == 1);
        assert(chat_report_command("/report Rude") == 1);
        assert(net_reports_count() == 1 && str_eq(chat_notice, "Format: /report Nick reason") == 1);
        assert(chat_report_command("ordinary room message") == 0);
        language = 1;
        assert(chat_report_command("/жалоба Грубиян оскорбления") == 1);
        assert(net_reports_count() == 2 && str_eq(chat_notice, "Жалоба отправлена") == 1);
        language = saved_lang;
        stub_login_status = saved_login;
        snprintf(stub_login_nick, sizeof(stub_login_nick), "%s", saved_nick);
        stub_report_n = 0;
    }

    /* the grounds gauntlet screen (numbered nodes in each boss signature
     * color on an orange field, dotted yellow trails) hangs on the levels
     * button next to solo and online. every grounds level is a different
     * boss character: own hp pool, fire pattern (single, spread, burst,
     * radial), movement style (chase, kite, orbit, zigzag), signature
     * ability (snow bomb, ball + shield, dash, parry, overclock, hunger
     * heal, blink), and a locked node cannot be entered until the previous
     * boss is beaten. the shared kit: shots fly at the spot where the player
     * stood boss_aim_delay seconds ago, bounce into lasers that hurt on
     * crossing and fade (boss_laser_life, boss_max_lasers at once), the boss
     * takes punch damage from its big hp pool, and past half of its hp it
     * enrages: faster shots, longer lasers, more damage and the enraged
     * fire pattern. */
    {
        double saved_w2 = screen_w;
        double saved_h2 = screen_h;
        double saved_dt2 = dt;
        double saved_lang2 = language;
        language = 1;
        screen_w = 1080;
        screen_h = 1920;
        dt = 1.0 / 60.0;
        joy.ox = 0;
        joy.oy = 0;
        cheat_god = 0;
        cheat_nocd = 0;
        cheat_damage = 0;
        event_mode = 0;
        double es0 = enemy_scale;
        ground_won = 0;
        stub_ground_won_saved = -1;

        /* play exposes grounds without changing top or the separate class-level screen. */
        game_state = ST_MODES;
        t_dir = 0;
        t_target = 0;
        adm_reset_log();
        draw_modes();
        assert(modes_rows == 6 && adm_has_text("Grounds") == 1);
        assert(adm_has_text(tr_levels()) == 0);
        /* rows remain visible and distinct from promo in portrait and compact landscape. */
        {
            const int widths[] = {540, 1280, 854};
            const int heights[] = {960, 720, 480};
            for (int size=0; size<3; size++) {
                screen_w=widths[size]; screen_h=heights[size];
                assert(modes_row(0) >= 0 && modes_row(5) + modes_btn_h() < promo_corner_y());
                for (int row=0; row<6; row++) {
                    assert(modes_control_at(menu_x()+menu_btn_w()/2, modes_row(row)+modes_btn_h()/2)
                           == MODES_CTRL_ROW0+row);
                }
                assert(modes_control_at(promo_corner_x()+promo_corner_w()/2, promo_corner_y()+btn_h/2)
                       == MODES_CTRL_PROMO);
            }
            screen_w=1080; screen_h=1920;
        }
        {
            double x = menu_x() + menu_btn_w() / 2;
            double y = modes_row(5) + modes_btn_h() / 2;
            ground_won = 2;
            logic_touch(x, y, 0, 800);
            assert(t_dir == 0); /* activate only on release */
            logic_touch(x, y, 1, 800);
            assert(t_dir == 1 && t_target == ST_BOSS_LEVELS);
            finish_transition();
            assert(game_state == ST_BOSS_LEVELS && ground_won == 2); /* progress is preserved */
            ground_won = 0;
            assert(logic_back() == 1 && t_target == ST_MODES);
            finish_transition();
            assert(game_state == ST_MODES);
        }
        logic_touch(menu_x() + menu_btn_w() / 2, modes_row(3) + modes_btn_h() / 2, 0, 801);
        logic_touch(menu_x() + menu_btn_w() / 2, modes_row(3) + modes_btn_h() / 2, 1, 801);
        assert(t_dir == 1 && t_target == ST_LEADERBOARD);
        finish_transition();
        assert(game_state == ST_LEADERBOARD);

        game_state = ST_CLASSES;
        t_dir = 0;
        t_target = 0;
        adm_reset_log();
        draw_classes();
        assert(adm_has_text(tr_levels()) == 1);
        logic_touch(levels_btn_x() + class_action_w() / 2,
                    class_actions_y() + btn_h / 2, 0, 802);
        logic_touch(levels_btn_x() + class_action_w() / 2,
                    class_actions_y() + btn_h / 2, 1, 802);
        assert(t_dir == 1 && t_target == ST_LEVELS);

        /* back from the restored grounds screen returns to modes. */
        game_state = ST_BOSS_LEVELS;
        t_dir = 0;
        t_target = 0;
        draw_boss_levels();
        assert(logic_back() == 1 && t_target == ST_MODES);
        finish_transition();
        assert(game_state == ST_MODES);

        /* the gauntlet nodes are named grounds 1..8; taps outside the nodes
         * do nothing and locked nodes (beyond ground_won) never open. */
        assert(strcmp(boss_level_name(2), "Grounds 2") == 0);
        assert(hit_boss_levels_node(5, 5) == -1);
        assert(boss_lv_nodes_n == 8 && hit_boss_levels_node(boss_level_node_x(7), boss_level_node_y(7)) == 7);
        game_state = ST_BOSS_LEVELS;
        t_dir = 0;
        t_target = 0;
        logic_touch(5, 5, 0, 81);
        press_points_clear();
        assert(t_dir == 0);
        /* node 2 is locked while ground_won is 0: tapping it does nothing. */
        logic_touch(boss_level_node_x(1), boss_level_node_y(1), 0, 81);
        press_points_clear();
        assert(t_dir == 0 && game_state == ST_BOSS_LEVELS);
        logic_touch(boss_level_node_x(1), boss_level_node_y(1), 1, 81);
        assert(t_dir == 0 && game_state == ST_BOSS_LEVELS);
        logic_touch(boss_level_node_x(0), boss_level_node_y(0), 0, 82);
        press_points_clear();
        assert(t_dir == 0);
        logic_touch(boss_level_node_x(0), boss_level_node_y(0), 1, 82);
        assert(t_dir == 1 && t_target == ST_BOSS && boss_level == 1);
        finish_transition();
        assert(game_state == ST_BOSS && boss_is_active() == 1);
        assert(boss_hp == 70 && fabs(enemy->hp - boss_hp) < 1e-9);
        assert(fabs(boss_shot_interval - 2.6) < 1e-9 && fabs(boss_aim_delay - 2.0) < 1e-9 && boss_max_lasers == 8);
        /* grounds 1 is the plain brute: shared kit only, aimed single shots
         * even when enraged, plain chase, and reduced damage. */
        assert(boss_ability_kind == BOSS_ABILITY_NONE && enemy_class == CLASS_ORDINARY);
        assert(strcmp(boss_idle_tex, BOSS_TEX) == 0 && strcmp(boss_punch_tex, BOSS_PUNCH_TEX) == 0);
        assert(boss_fire_mode == BOSS_FIRE_SINGLE && boss_fire_mode_enraged == BOSS_FIRE_SINGLE);
        assert(boss_move_mode == BOSS_MOVE_CHASE && boss_volley_n_enraged == 1);
        assert(boss_laser_damage == 1 && fabs(boss_enrage_damage_mult - 1.0) < 1e-9);
        assert(strcmp(boss_name_of(1), "Громила") == 0 && strcmp(boss_display_name, "Громила") == 0);
        /* codecracker overclock must reach across separate_fighters()'s 24 px gap. */
        assert(codecracker_touch_reach(enemy_half()) > player_half() + enemy_half() + 24);
        /* no camera in bosses: arena border matches the visible screen. */
        assert(fabs(battle_world_w() - screen_w) < 1e-9 && fabs(battle_world_h() - screen_h) < 1e-9);
        /* losing to brute does not deduct cups. */
        {
            double saved_cups = cups;
            double saved_awarded = cups_awarded;
            cups = 50;
            cups_awarded = 0;
            award_battle_result(0);
            assert(fabs(cups - 50) < 1e-9);
            cups = saved_cups;
            cups_awarded = saved_awarded;
        }
        /* boss body must use a sprite/square shadow, never a giant circle. */
        {
            double saved_shield = boss_shield_t;
            double saved_parry = egrab_parry_t;
            boss_shield_t = 0;
            egrab_parry_t = 0;
            fx_big_circle_count = 0;
            boss_draw_body();
            assert(fx_big_circle_count == 0);
            boss_shield_t = saved_shield;
            egrab_parry_t = saved_parry;
        }
        /* boss stage must render ebuc turrets and hit bosses with ball preview. */
        {
            double saved_cls = player_class;
            double saved_ex = enemy->x, saved_ey = enemy->y;
            double saved_px = player->x, saved_py = player->y;
            player_class = CLASS_EBUC;
            player->x = 300;
            player->y = 300;
            place_turret();
            assert(turret_count_alive() == 1);
            turret_tex_draws = 0;
            draw_boss_stage();
            assert(turret_tex_draws >= 1);
            enemy->x = 400;
            enemy->y = 400;
            assert(ball_seg_hits_target(350, 400, 450, 400, BALL_RADIUS, 1) == 1);
            destroy_turret(last_turret_slot);
            player_class = saved_cls;
            enemy->x = saved_ex;
            enemy->y = saved_ey;
            player->x = saved_px;
            player->y = saved_py;
        }
        /* azum (10 hp) must not get a red low-hp screen at full or 60% hp. */
        {
            double saved_max = player->max_hp;
            double saved_hp = player->hp;
            player->max_hp = azum_hp;
            player->hp = azum_hp;
            assert(fabs(player_low_hp_amount()) < 1e-9);
            player->hp = azum_hp * 0.6;
            assert(fabs(player_low_hp_amount()) < 1e-9);
            player->hp = azum_hp * 0.3;
            assert(fabs(player_low_hp_amount() - 1.0) < 1e-9);
            player->max_hp = saved_max;
            player->hp = saved_hp;
        }

        /* the battle back button returns to the levels screen and restores
         * the ordinary enemy scale for the next solo battle. */
        logic_touch(battle_back_x() + btn_w / 2, battle_back_y() + btn_h / 2, 0, 83);
        press_points_clear();
        assert(t_dir == 0);
        logic_touch(battle_back_x() + btn_w / 2, battle_back_y() + btn_h / 2, 1, 83);
        assert(t_dir == 1 && t_target == ST_BOSS_LEVELS);
        finish_transition();
        assert(game_state == ST_BOSS_LEVELS && boss_is_active() == 0 && fabs(enemy_scale - es0) < 1e-9);

        /* beating the first boss unlocks the next node. enter grounds 2:
         * ded moroz / santa dodge-only battle. */
        ground_won = 1;
        logic_touch(boss_level_node_x(1), boss_level_node_y(1), 0, 84);
        press_points_clear();
        logic_touch(boss_level_node_x(1), boss_level_node_y(1), 1, 84);
        finish_transition();
        assert(game_state == ST_BOSS && boss_is_active() == 1 && boss_level == 2);
        assert(enemy_class == CLASS_SANTA && boss_ability_kind == BOSS_ABILITY_NONE);
        assert(strcmp(boss_idle_tex, SANTA_TEX) == 0 && strcmp(boss_punch_tex, SANTA_PUNCH_TEX) == 0);
        language = 1;
        assert(strcmp(boss_name_of(2), "Дед Мороз") == 0);
        language = 0;
        assert(strcmp(boss_name_of(2), "Santa") == 0);
        language = saved_lang2;
        assert(boss_speed == 0 && boss_max_lasers == 0 && boss_ability_cd == 0);
        assert(fabs(enemy->x - (enemy_half() + 24)) < 1e-9 && fabs(enemy->angle) < 1e-9);
        assert(fabs(player->x - screen_w * 0.78) < 1e-9 && fabs(player->angle - pi) < 1e-9);
        /* only the joystick works: punch, super, dodge and quick-dash are blocked. */
        battle_intro_reset();
        punch->active = 0;
        punch_left = 0;
        punch_cd = 0;
        quick_dash_t = 0;
        fire_punch();
        assert(punch->active == 0);
        fire_dodge(1);
        fire_quick_dash();
        assert(quick_dash_t == 0);
        /* santa throws fast full-size snowflakes straight right with no lasers. */
        boss_shot_t = 0.01;
        boss_tick();
        assert(boss_proj_life[0] > 0 && boss_proj_vx[0] > 350 && boss_laser_n == 0);
        /* full-size snowflake_tex drawn for santa's projectile. */
        {
            double prev_sc = last_tex_scale;
            const char *prev_name = last_ground;
            last_tex_scale = 0;
            boss_draw_projectiles();
            assert(last_ground != NULL && strcmp(last_ground, SNOWFLAKE_TEX) == 0);
            assert(fabs(last_tex_scale - 1.0) < 1e-9);
            last_tex_scale = prev_sc;
            last_ground = prev_name;
        }
        /* surviving the timer wins the level (no attacks needed). */
        boss_time = BOSS_SANTA_SURVIVE_TIME;
        boss_tick();
        assert(finished == 1);
        boss_cleanup();
        assert(ground_won >= 2);
        finished = 0;

        /* switch to grounds 3 (ebuc) for the shared boss mechanics checks:
         * aimed shots, wall-bounce lasers, enrage scaling and punch win. */
        boss_level = 3;
        boss_init();
        boss_scale = 2.7;
        boss_aim_delay = 0.9;
        boss_laser_life = 2.6;
        boss_enrage_laser_life = 3.5;
        boss_enrage_damage_mult = 1.5;
        boss_enrage_interval = 1.7;
        boss_max_lasers = 10;
        battle_intro_reset();

        /* the shot aims at the place where the player stood previously. */
        boss_clear();
        player->x = 200;
        player->y = 300;
        double k = 0;
        while (k < 150) {
            boss_time = boss_time + dt;
            boss_record_player();
            k = k + 1;
        }
        player->x = 800;
        player->y = 1500;
        enemy->x = 540;
        enemy->y = 400;
        boss_fire_mode = BOSS_FIRE_SINGLE;
        boss_fire();
        assert(boss_proj_life[0] > 0);
        /* toward the old spot (200,300): up-left, not down-right. */
        assert(boss_proj_vx[0] < 0 && boss_proj_vy[0] < 0);
        boss_fire_mode = BOSS_FIRE_RADIAL;

        /* a wall bounce leaves a laser behind the flying shot. */
        boss_proj_x[0] = 12;
        boss_proj_y[0] = 800;
        boss_proj_vx[0] = -300;
        boss_proj_vy[0] = 0;
        boss_proj_life[0] = 2;
        boss_proj_hit[0] = 0;
        boss_proj_bx[0] = 200;
        boss_proj_by[0] = 800;
        boss_tick_projectiles();
        assert(boss_laser_n == 1);
        assert(boss_proj_vx[0] > 0);
        assert(fabs(boss_laser_x1[0] - 200) < 1e-9 && fabs(boss_laser_x2[0] - 10) < 1e-9);
        /* the laser lives about 3 seconds: it fades on the 3rd second. */
        assert(boss_laser_left[0] <= 3.0 + 1e-9);

        /* crossing a laser removes hp. */
        player->x = 100;
        player->y = 800;
        player->max_hp = 20;
        player->hp = 20;
        revive_prot = 0;
        player_block = 0;
        player_stun = 0;
        player_freeze = 0;
        astra_state = 0;
        boss_tick_lasers();
        assert(player->hp < 20 && player->hp > 0);

        /* the laser is gone after its 3 seconds of life. */
        player->x = 900;
        player->y = 1500;
        k = 0;
        while (k < 181) {
            boss_tick_lasers();
            k = k + 1;
        }
        assert(boss_laser_n == 0);

        /* never more than max lasers at once. */
        k = 0;
        while (k < 13) {
            boss_spawn_laser(100 + k, 100, 200 + k, 100);
            k = k + 1;
        }
        assert(boss_laser_n == boss_max_lasers);
        boss_clear();

        /* ebuc boss alternates between ball+short shield and unshielded fan. */
        boss_ability_t = 0;
        player->x = 300;
        player->y = 300;
        enemy->x = 540;
        enemy->y = 400;
        boss_tick_ability();
        assert(boss_shield_t > 0 && boss_ebuc_phase == 1);
        boss_shield_t = 0;
        boss_ability_t = 0;
        boss_tick_ability();
        assert(boss_shield_t == 0 && boss_ebuc_phase == 2);

        /* the boss has two stages: past half of its hp it enrages and its
         * damage doubles, shots come faster and lasers live longer. */
        enemy->max_hp = 120;
        enemy->hp = 70;
        boss_shot_t = 999;
        boss_ability_t = 999;
        boss_tick();
        assert(boss_stage == 0);
        assert(boss_projectile_damage_now() == boss_projectile_damage);
        assert(boss_laser_damage_now() == boss_laser_damage);
        enemy->hp = 60;
        boss_tick();
        assert(boss_stage == 1);
        assert(boss_interval() == boss_enrage_interval && boss_interval() < 2.0);
        assert(boss_laser_life_now() == boss_enrage_laser_life && boss_laser_life_now() > 3.0);
        assert(boss_projectile_damage_now() == boss_projectile_damage * boss_enrage_damage_mult);
        assert(boss_laser_damage_now() == boss_laser_damage * boss_enrage_damage_mult);

        /* punches cost the boss hp; the last punch wins the level. */
        astra_ability_lunge_t = 0;
        astra_ability_lunge_fx = 0;
        astra_ability_lunge_fy = 0;
        astra_ability_lunge_tx = 0;
        astra_ability_lunge_ty = 0;
        player->x = 300;
        player->y = 700;
        player->angle = 0;
        enemy->x = 360;
        enemy->y = 700;
        enemy->max_hp = boss_hp;
        enemy->hp = 3;
        enemy_revive_prot = 0;
        boss_shot_t = 999;
        boss_ability_t = 999;
        boss_shield_t = 0;
        finished = 0;
        player_class = CLASS_ORDINARY;
        player_level = 0;
        punch->active = 0;
        punch->hit = 0;
        punch_left = 0;
        punch_cd = 0;
        player_vel_reset();
        fire_punch();
        assert(punch->active == 1);
        update_boss_stage();
        assert(finished == 0 && enemy->hp < 3 && enemy->hp > 0);
        enemy->hp = 1;
        punch->active = 0;
        punch->hit = 0;
        punch_left = 0;
        punch_cd = 0;
        player_vel_reset();
        fire_punch();
        update_boss_stage();
        /* the shared death animation defers the result until the boss has
         * fallen over. */
        assert(finished == 0 && death_active() == 1);
        assert(death_actor == DEATH_ACTOR_BOSS && death_role == DEATH_ROLE_KILLER);
        run_death_sequence();
        assert(finished == 1 && death_active() == 0);

        /* tapping the result returns to the levels screen, not the lobby.
         * beating grounds 2 unlocks grounds 3 and is saved. */
        finish_t = alert_hold;
        touch_game(screen_w / 2, screen_h / 2, 0, 85);
        press_points_clear();
        assert(t_dir == 0);
        touch_game(screen_w / 2, screen_h / 2, 1, 85);
        assert(t_dir == 1 && t_target == ST_BOSS_LEVELS);
        finish_transition();
        assert(game_state == ST_BOSS_LEVELS && boss_is_active() == 0 && fabs(enemy_scale - es0) < 1e-9);
        assert(ground_won == 3 && stub_ground_won_saved == 3);

        /* grounds 4 stays locked while ground_won is 2: the tap is ignored. */
        ground_won = 2;
        t_dir = 0;
        t_target = 0;
        logic_touch(boss_level_node_x(3), boss_level_node_y(3), 0, 86);
        press_points_clear();
        logic_touch(boss_level_node_x(3), boss_level_node_y(3), 1, 86);
        assert(t_dir == 0 && game_state == ST_BOSS_LEVELS);

        /* grounds 3 is ebuc: the ball roll plus a short shield phase. */
        logic_touch(boss_level_node_x(2), boss_level_node_y(2), 0, 87);
        press_points_clear();
        logic_touch(boss_level_node_x(2), boss_level_node_y(2), 1, 87);
        finish_transition();
        assert(game_state == ST_BOSS && boss_level == 3);
        assert(enemy_class == CLASS_EBUC && boss_ability_kind == BOSS_ABILITY_BALL);
        language = 1;
        assert(strcmp(boss_name_of(3), "буК") == 0);
        language = 0;
        assert(strcmp(boss_name_of(3), "ebuC") == 0);
        language = saved_lang2;
        assert(strcmp(boss_idle_tex, EBUC_TEX) == 0 && strcmp(boss_punch_tex, EBUC_PUNCH_TEX) == 0);
        boss_ability_t = 0;
        boss_tick_ability();
        {
            double ball_seen = 0;
            double j = 0;
            while (j < BOSS_PROJ_N) {
                if (boss_proj_life[(int)j] > 0 && boss_proj_ball[(int)j] == 1) {
                    ball_seen = 1;
                }
                j = j + 1;
            }
            assert(ball_seen == 1 && boss_shield_t > 0);
            boss_shield_t = 0;
        }
        logic_touch(battle_back_x() + btn_w / 2, battle_back_y() + btn_h / 2, 0, 88);
        press_points_clear();
        logic_touch(battle_back_x() + btn_w / 2, battle_back_y() + btn_h / 2, 1, 88);
        finish_transition();
        assert(game_state == ST_BOSS_LEVELS);

        /* grounds 4 is azum: a dash strike; second life is player-triggered,
         * so defeated boss azum does not revive automatically. */
        boss_level = 4;
        boss_init();
        assert(enemy_class == CLASS_AZUM && boss_ability_kind == BOSS_ABILITY_DASH);
        assert(strcmp(boss_idle_tex, AZUM_TEX) == 0);
        boss_ability_t = 0;
        boss_tick_ability();
        assert(boss_dash_t > 0);
        boss_dash_t = 0;
        {
            double own0 = class_owned_of(CLASS_AZUM);
            set_class_owned(CLASS_AZUM, 1);
            enemy_revived = 0;
            enemy_revive_prot = 0;
            enemy->max_hp = 100;
            enemy->hp = 1;
            player->x = 200;
            player->y = 200;
            enemy->x = 800;
            enemy->y = 1600;
            /* non-punch lethal hit on azum boss does not revive and finishes immediately. */
            assert(enemy_apply_damage_at(5, player->x, player->y) == 1);
            assert(enemy_revived == 0 && enemy->hp == 0);
            assert(death_active() == 0 && finished == 1);
            set_class_owned(CLASS_AZUM, own0);
        }
        boss_cleanup();
        finished = 0;

        /* grounds 5 is astra: a parry stance that nullifies the next hits. */
        boss_level = 5;
        boss_init();
        assert(enemy_class == CLASS_ASTRA && boss_ability_kind == BOSS_ABILITY_PARRY);
        assert(strcmp(boss_idle_tex, ASTRA_TEX) == 0);
        boss_ability_t = 0;
        boss_tick_ability();
        assert(egrab_parry_t > 0);
        enemy->max_hp = 100;
        enemy->hp = 50;
        assert(enemy_apply_damage_at(5, player->x, player->y) == 0);
        assert(fabs(enemy->hp - 50) < 1e-9);
        boss_cleanup();

        /* grounds 6 is the golden boss: overclocked moves and fire rate. */
        boss_level = 6;
        boss_init();
        assert(boss_ability_kind == BOSS_ABILITY_OVERCLOCK && enemy_class == CLASS_ORDINARY);
        assert(strcmp(boss_idle_tex, ORDINARY_GOLD_TEX) == 0);
        assert(strcmp(boss_level_name(6), "Grounds 6") == 0);
        assert(fabs(boss_hp_now() - boss_hp) < 1e-9 && boss_hp == 175);
        assert(boss_fire_mode == BOSS_FIRE_SPREAD && boss_fire_mode_enraged == BOSS_FIRE_RADIAL);
        assert(boss_move_mode == BOSS_MOVE_ZIGZAG && boss_proj_radius == 11);
        boss_ability_t = 0;
        boss_tick_ability();
        assert(boss_overclock_t > 0 && boss_interval() == boss_shot_interval * 0.5);
        boss_cleanup();

        /* every boss wears a distinct signature color on the ladder. */
        {
            int distinct = 0;
            int a = 1;
            while (a <= 8) {
                int other = 1;
                int seen = 0;
                while (other < a) {
                    if (boss_level_color(other) == boss_level_color(a)) {
                        seen = 1;
                    }
                    other = other + 1;
                }
                if (seen == 0) {
                    distinct = distinct + 1;
                }
                a = a + 1;
            }
            assert(distinct == 8);
        }

        /* beating grounds 6 unlocks the new grounds 7 node for old saves:
         * ground_won == 6 opens level 7, and the tap enters zombie azum. */
        game_state = ST_BOSS_LEVELS;
        t_dir = 0;
        t_target = 0;
        ground_won = 6;
        logic_touch(boss_level_node_x(6), boss_level_node_y(6), 0, 89);
        press_points_clear();
        assert(t_dir == 0);
        logic_touch(boss_level_node_x(6), boss_level_node_y(6), 1, 89);
        assert(t_dir == 1 && t_target == ST_BOSS && boss_level == 7);
        finish_transition();
        assert(game_state == ST_BOSS && boss_is_active() == 1 && boss_level == 7);
        assert(enemy_class == CLASS_AZUM && boss_ability_kind == BOSS_ABILITY_HEAL);
        assert(strcmp(boss_idle_tex, AZUM_ZOMBIE_TEX) == 0 && strcmp(boss_punch_tex, AZUM_ZOMBIE_PUNCH_TEX) == 0);
        /* zombie azum: fat slow shots, hunger heal instead of a class burst. */
        assert(boss_hp == 190 && boss_proj_radius == 14 && boss_move_mode == BOSS_MOVE_CHASE);
        assert(boss_fire_mode == BOSS_FIRE_SINGLE && boss_fire_mode_enraged == BOSS_FIRE_SPREAD);
        assert(strcmp(boss_name_of(7), "Зомби-Азум") == 0);
        battle_intro_reset();
        enemy->hp = 50;
        boss_ability_t = 0;
        boss_tick_ability();
        assert(enemy->hp > 50 && enemy->hp <= enemy->max_hp);
        /* healing never overfills the pool. */
        boss_ability_t = 0;
        boss_tick_ability();
        boss_ability_t = 0;
        boss_tick_ability();
        assert(enemy->hp <= enemy->max_hp);
        logic_touch(battle_back_x() + btn_w / 2, battle_back_y() + btn_h / 2, 0, 90);
        press_points_clear();
        logic_touch(battle_back_x() + btn_w / 2, battle_back_y() + btn_h / 2, 1, 90);
        finish_transition();
        assert(game_state == ST_BOSS_LEVELS && boss_is_active() == 0);

        /* grounds 8 is void: burst fire, orbit movement and a blink that
         * lands next to the player; the intro title names him. */
        game_state = ST_BOSS;
        boss_level = 8;
        boss_init();
        assert(boss_ability_kind == BOSS_ABILITY_BLINK && enemy_class == CLASS_ORDINARY);
        assert(strcmp(boss_idle_tex, "void_idle.png") == 0 && strcmp(boss_punch_tex, "void_punch.png") == 0);
        assert(boss_fire_mode == BOSS_FIRE_BURST && boss_fire_mode_enraged == BOSS_FIRE_RADIAL);
        assert(boss_move_mode == BOSS_MOVE_ORBIT && boss_hp == 210 && boss_max_lasers == 14);
        assert(strcmp(boss_name_of(8), "Пустота") == 0 && strcmp(battle_intro_title(), "Пустота") == 0);
        player->x = 540;
        player->y = 960;
        enemy->x = 120;
        enemy->y = 160;
        boss_ability_t = 0;
        boss_tick_ability();
        assert(fabs(dist(player->x, player->y, enemy->x, enemy->y) - boss_blink_dist) < 2);
        boss_cleanup();

        /* fire patterns: astra fans three shots, ebuc rolls out a radial
         * ring, azum queues a burst whose rounds re-aim one by one. */
        boss_level = 5;
        boss_init();
        boss_clear();
        player->x = 300;
        player->y = 300;
        enemy->x = 540;
        enemy->y = 400;
        boss_fire();
        {
            double active = 0;
            double j = 0;
            while (j < BOSS_PROJ_N) {
                if (boss_proj_life[(int)j] > 0 && boss_proj_ball[(int)j] == 0) {
                    active = active + 1;
                }
                j = j + 1;
            }
            assert(active == 3);
        }
        boss_cleanup();
        boss_level = 3;
        boss_init();
        boss_clear();
        player->x = 300;
        player->y = 300;
        enemy->x = 540;
        enemy->y = 400;
        boss_fire();
        {
            double active = 0;
            double j = 0;
            while (j < BOSS_PROJ_N) {
                if (boss_proj_life[(int)j] > 0 && boss_proj_ball[(int)j] == 0) {
                    active = active + 1;
                }
                j = j + 1;
            }
            assert(active == 4);
        }
        /* azum dash crash into an arena wall deals self-damage once. */
        {
            double saved_cls = player_class, saved_hp = player->hp, saved_max = player->max_hp;
            double saved_prot = revive_prot, saved_px = player->x, saved_py = player->y;
            double saved_dash = dash_active, saved_windup = dash_windup_t, saved_t = dash_t;
            double saved_dx = dash_dx, saved_dy = dash_dy;
            double saved_crashed = dash_crashed, saved_state = game_state;
            player_class = CLASS_AZUM;
            game_state = ST_SOLO;
            player->max_hp = 20;
            player->hp = 20;
            revive_prot = 0;
            dash_active = 1;
            dash_windup_t = 0;
            dash_t = 0.5;
            dash_dx = -1;
            dash_dy = 0;
            dash_crashed = 0;
            player->x = player->size + 2;
            player->y = 400;
            move_player();
            assert(dash_crashed == 1 && player->hp < 20 && dash_t == 0);
            double hp_after_first = player->hp;
            move_player();
            assert(fabs(player->hp - hp_after_first) < 1e-9);
            player_class = saved_cls;
            player->hp = saved_hp;
            player->max_hp = saved_max;
            revive_prot = saved_prot;
            player->x = saved_px;
            player->y = saved_py;
            dash_active = saved_dash;
            dash_windup_t = saved_windup;
            dash_t = saved_t;
            dash_dx = saved_dx;
            dash_dy = saved_dy;
            dash_crashed = saved_crashed;
            game_state = saved_state;
        }
        /* ice blocks and normal walls both use directional roundrect_sunlight. */
        {
            stub_round_sunlight_n = 0;
            ice_blocks[0].on = 1;
            ice_blocks[0].wall = 0;
            ice_blocks[0].x = 200;
            ice_blocks[0].y = 200;
            ice_blocks[0].r = 40;
            ice_blocks[0].a = 1;
            ice_blocks[1].on = 1;
            ice_blocks[1].wall = 1;
            ice_blocks[1].x = 400;
            ice_blocks[1].y = 400;
            ice_blocks[1].rx = 60;
            ice_blocks[1].ry = 30;
            ice_blocks[1].a = 1;
            draw_ice();
            assert(stub_round_sunlight_n == 2);
            ice_blocks[0].on = 0;
            ice_blocks[1].on = 0;
        }
        boss_cleanup();
        boss_level = 4;
        boss_init();
        boss_clear();
        player->x = 300;
        player->y = 300;
        enemy->x = 540;
        enemy->y = 400;
        boss_fire();
        assert(boss_burst_left == 2);
        {
            double active = 0;
            double j = 0;
            int steps = 0;
            while (j < BOSS_PROJ_N) {
                if (boss_proj_life[(int)j] > 0 && boss_proj_ball[(int)j] == 0) {
                    active = active + 1;
                }
                j = j + 1;
            }
            assert(active == 1);
            while (steps < 60 && boss_burst_left > 0) {
                boss_tick_burst();
                steps = steps + 1;
            }
            active = 0;
            j = 0;
            while (j < BOSS_PROJ_N) {
                if (boss_proj_life[(int)j] > 0 && boss_proj_ball[(int)j] == 0) {
                    active = active + 1;
                }
                j = j + 1;
            }
            assert(active == 3 && boss_burst_left == 0);
        }
        boss_cleanup();

        /* brute stays single-shot even after dropping under half hp. */
        boss_level = 1;
        boss_init();
        boss_clear();
        player->x = 300;
        player->y = 300;
        enemy->x = 540;
        enemy->y = 400;
        enemy->hp = enemy->max_hp * 0.4;
        boss_shot_t = 0.01;
        boss_ability_t = 999;
        boss_tick();
        assert(boss_stage == 1);
        {
            double active = 0;
            double j = 0;
            while (j < BOSS_PROJ_N) {
                if (boss_proj_life[(int)j] > 0 && boss_proj_ball[(int)j] == 0) {
                    active = active + 1;
                }
                j = j + 1;
            }
            assert(active == 1);
        }
        boss_cleanup();

        /* movement styles: astra keeps orbiting at fighting distance instead
         * of closing to contact. */
        boss_level = 5;
        boss_init();
        boss_clear();
        boss_shot_t = 999;
        boss_ability_t = 999;
        player->x = 540;
        player->y = 960;
        enemy->x = 540 + 260;
        enemy->y = 960;
        {
            double ex0 = enemy->x;
            int steps = 0;
            while (steps < 60) {
                boss_tick();
                steps = steps + 1;
            }
            assert(fabs(enemy->x - ex0) > 5 || fabs(enemy->y - 960) > 5);
            assert(dist(player->x, player->y, enemy->x, enemy->y) > 150);
        }
        boss_cleanup();

        language = saved_lang2;
        dt = saved_dt2;
        screen_w = saved_w2;
        screen_h = saved_h2;
        game_state = ST_LOBBY;
    }
    puts("levels: Grounds gauntlet, sequential unlocks, eight diverse bosses (profiles, fire/move patterns, abilities), two stages, punch win");

    puts("complaints: chat command only; private success and validation notices");
    test_two_super_kits();
    test_punch_and_packs_regressions();
    test_enemy_routes_around_ice();
    test_button_press_feedback();
    test_account_gifts_held_press();
    test_battle_pass_grey_gifts();
    {
        /* cubic team studio identity, 30% faster cubes, bigger ordinary dash,
         * azum pre-dash delay, purple/green super pads, and smarter enemy ai
         * with dodging, izum + reroll, snowballs, and quick-dash. */
        double saved_state = game_state, saved_pcls = player_class, saved_ecls = enemy_class;
        double saved_dt = dt, saved_xmas = stub_christmas, saved_fin = finished;
        assert(strcmp(STUDIO_NAME, "CUBIC TEAM") == 0);
        assert(fabs(CUBE_SPEED_MULT - 1.32) < 1e-9);
        assert(fabs(azum_dash_delay - 0.04) < 1e-9);
        assert(azum_dash_speed > 850 && azum_dash_time > 0.45);

        /* 1st super pad is purple (super_pad_first_col), 2nd is green (super_pad_second_col) across classes. */
        game_state = ST_SOLO;
        finished = 0;
        stub_christmas = 0;
        ui_button_phase = 1;
        ui_button_t = ui_button_in_time;
        int powered_classes[] = {CLASS_AZUM, CLASS_SANTA, CLASS_EBUC, CLASS_ASTRA, CLASS_CODECRACKER, CLASS_IZUM};
        for (size_t ci = 0; ci < sizeof(powered_classes) / sizeof(powered_classes[0]); ci++) {
            player_class = powered_classes[ci];
            adm_reset_log();
            draw_controls();
            assert(adm_has_rgb(SUPER_PAD_FIRST_COL) == 1);
            assert(adm_has_rgb(SUPER_PAD_SECOND_COL) == 1);
        }

        /* azum's dash waits through azum_dash_delay before moving or dealing hit damage. */
        player_class = CLASS_AZUM;
        reset_battle();
        player->x = 200;
        player->y = 300;
        player->angle = 0;
        enemy->x = 250;
        enemy->y = 300;
        enemy->hp = enemy->max_hp = 20;
        enemy_revive_prot = 0;
        joy.dx = 0;
        joy.dy = 0;
        start_dash_now();
        assert(dash_active == 1 && fabs(dash_windup_t - azum_dash_delay) < 1e-9);
        dt = 0.02;
        move_player();
        tick_dash_solo_hit();
        tick_dash();
        assert(fabs(player->x - 200.0) < 1e-6 && dash_hit == 0 && fabs(enemy->hp - 20.0) < 1e-6);
        assert(dash_windup_t > 0);
        dt = 0.03;
        tick_dash(); /* finishes the shorter remaining windup */
        assert(dash_windup_t == 0 && dash_active == 1);
        dt = 0.10;
        move_player();
        tick_dash_solo_hit();
        assert(player->x > 250.0 && dash_hit == 1 && enemy->hp < 20.0);
        dash_active = 0;
        dash_t = 0;

        /* enemy azum dash also coils through enemy_dash_windup_t before lunging. */
        enemy_class = CLASS_AZUM;
        enemy->stun = 0;
        enemy->x = 400;
        enemy->y = 300;
        player->x = 260;
        player->y = 300;
        player->hp = player->max_hp = 20;
        revive_prot = 0;
        enemy_start_dash();
        assert(enemy_dash_active == 1 && fabs(enemy_dash_windup_t - azum_dash_delay) < 1e-9);
        dt = 0.02;
        tick_enemy_dash();
        assert(fabs(enemy->x - 400.0) < 1e-6 && fabs(player->hp - 20.0) < 1e-6 && enemy_dash_windup_t > 0);
        dt = 0.03;
        tick_enemy_dash();
        assert(enemy_dash_windup_t == 0 && enemy_dash_active == 1);
        dt = 0.20;
        tick_enemy_dash();
        assert(enemy->x < 400.0 && enemy_dash_hit == 1 && player->hp < 20.0);
        enemy_dash_active = 0;
        enemy_dash_t = 0;

        /* enemy izum rolls class_izum, casts borrowed abilities, and uses reroll. */
        {
            double s_az = enemy_class_azum_chance, s_eb = enemy_class_ebuc_chance;
            double s_sa = enemy_class_santa_chance, s_as = enemy_class_astra_chance;
            double s_cc = enemy_class_codecracker_chance, s_iz = enemy_class_izum_chance;
            enemy_class_azum_chance = 0;
            enemy_class_ebuc_chance = 0;
            enemy_class_santa_chance = 0;
            enemy_class_astra_chance = 0;
            enemy_class_codecracker_chance = 0;
            enemy_class_izum_chance = 100;
            enemy_pick_random_class();
            assert(enemy_class == CLASS_IZUM && enemy_izum_ability >= 0 && enemy_izum_ability < IZUM_BORROW_COUNT);
            double prev_ab = enemy_izum_ability;
            enemy_izum_reroll_cd = 0;
            assert(enemy_izum_reroll() == 1);
            assert(enemy_izum_ability != prev_ab && fabs(enemy_izum_reroll_cd - izum_reroll_cd_time) < 1e-9);
            /* stale cancel without overclock triggers automatic reroll on enemy_tick_class_abilities(). */
            enemy_izum_ability = IZUM_BORROW_CANCEL;
            enemy_codecracker_t = 0;
            enemy_izum_reroll_cd = 0;
            enemy_super_cd = 0;
            enemy_quick_dash_cd = 5;
            enemy->state = 0;
            enemy_tick_class_abilities();
            assert(enemy_izum_ability != IZUM_BORROW_CANCEL && enemy_izum_reroll_cd > 0);
            enemy_class_azum_chance = s_az;
            enemy_class_ebuc_chance = s_eb;
            enemy_class_santa_chance = s_sa;
            enemy_class_astra_chance = s_as;
            enemy_class_codecracker_chance = s_cc;
            enemy_class_izum_chance = s_iz;
        }

        /* enemy dodges incoming projectiles (santa snowflake / ebuc ball) and throws snowballs in winter mode. */
        enemy_class = CLASS_ORDINARY;
        enemy_reset_class_state();
        enemy->x = 340;
        enemy->y = 300;
        enemy->hp = enemy->max_hp = 20;
        player->x = 180;
        player->y = 300;
        player->hp = player->max_hp = 20;
        gift->active = 1;
        gift->x = 250;
        gift->y = 300;
        gift->dx = 1;
        gift->dy = 0;
        enemy_quick_dash_cd = 0;
        enemy_quick_dash_t = 0;
        assert(enemy_tick_class_abilities() == 1 && enemy_quick_dash_t == quick_dash_time);
        dt = quick_dash_time;
        enemy_tick_quick_dash();
        assert(enemy_quick_dash_t == 0 && fabs(enemy_quick_dash_boost_t - quick_dash_boost_time) < 1e-9);
        gift->active = 0;

        stub_christmas = 1;
        christmas_reset();
        enemy_xmas_cd = 0;
        player->x = 180;
        player->y = 300;
        player->hp = player->max_hp = 20;
        revive_prot = 0;
        enemy->x = 320;
        enemy->y = 300;
        assert(enemy_christmas_throw() == 1 && enemy_xmas_balls[0].active == 1);
        dt = 0.02;
        for (int step = 0; step < 30 && enemy_xmas_balls[0].active == 1; step++) {
            christmas_tick();
        }
        assert(enemy_xmas_balls[0].active == 0 && player->hp < 20.0);
        christmas_reset();

        /* offline (solo) winter floor: 50/50 snow vs ice per round, online stays snow,
         * and both player and enemy slide on ice. */
        {
            double s_link = stub_link, s_mode = theme_mode, s_chosen = theme_chosen;
            double s_snow_ok = snow_tex_ok, s_ice_ok = ice_tex_ok;
            stub_link = 1;
            stub_christmas = 1;
            theme_chosen = 1;
            theme_mode = 1;
            snow_tex_ok = 1;
            ice_tex_ok = 1;
            assert(winter_theme_on() == 1);

            srand(4242);
            int ice_rounds = 0;
            for (int r = 0; r < 400; r++) {
                game_state = ST_SOLO;
                init_game();
                if (solo_ice_floor == 1) {
                    ice_rounds++;
                    assert(solo_ice_active() == 1);
                    assert(strcmp(arena_ground_tex(), ICE_TEX) == 0);
                    assert(arena_ground_rgb() == ice_ground_rgb);
                } else {
                    assert(solo_ice_active() == 0);
                    assert(strcmp(arena_ground_tex(), SNOW_TEX) == 0);
                    assert(arena_ground_rgb() == snow_ground_rgb);
                }
            }
            assert(ice_rounds >= 150 && ice_rounds <= 250);

            /* online always keeps snow and disables ice sliding even if solo_ice_floor was 1. */
            solo_ice_floor = 1;
            game_state = ST_ONLINE;
            assert(solo_ice_active() == 0);
            assert(strcmp(arena_ground_tex(), SNOW_TEX) == 0);

            /* ultra graphics upgrades the snow floor to the high-resolution snow
             * tile; with it off the ordinary snow tile stays in use. */
            {
                double s_ultra = ultra_graphics, s_snow_ultra = snow_ultra_tex_ok;
                ultra_graphics = 1;
                snow_ultra_tex_ok = 1;
                assert(strcmp(arena_ground_tex(), SNOW_ULTRA) == 0);
                ultra_graphics = 0;
                assert(strcmp(arena_ground_tex(), SNOW_TEX) == 0);
                ultra_graphics = s_ultra;
                snow_ultra_tex_ok = s_snow_ultra;
            }

            /* measure player stopping distance on snow vs ice. */
            dt = 1.0 / 60.0;
            game_state = ST_SOLO;
            reset_battle();
            snow_tex_ok = 1;
            ice_tex_ok = 1;
            solo_ice_floor = 0;
            player->x = 240;
            player->y = 360;
            player_vel_reset();
            joy_touch(joy.x + joy.r, joy.y, 0, 11);
            for (int f = 0; f < 40; f++) {
                move_player();
            }
            double snow_release_x = player->x;
            joy_touch(joy.x + joy.r, joy.y, 1, 11);
            for (int f = 0; f < 70; f++) {
                move_player();
            }
            double snow_slide_dist = player->x - snow_release_x;

            reset_battle();
            snow_tex_ok = 1;
            ice_tex_ok = 1;
            solo_ice_floor = 1;
            player->x = 240;
            player->y = 360;
            player_vel_reset();
            joy_touch(joy.x + joy.r, joy.y, 0, 12);
            for (int f = 0; f < 40; f++) {
                move_player();
            }
            /* turning 90 degrees on ice preserves horizontal drift while curving upward. */
            double pre_turn_vx = player_vx;
            assert(pre_turn_vx > 150.0);
            joy_touch(joy.x, joy.y - joy.r, 2, 12);
            move_player();
            assert(player_vx > pre_turn_vx * 0.7 && player_vy < 0.0);
            double ice_release_x = player->x;
            joy_touch(joy.x, joy.y - joy.r, 1, 12);
            for (int f = 0; f < 70; f++) {
                move_player();
            }
            double ice_slide_dist = hypot(player->x - ice_release_x, player->y - 360.0);
            assert(ice_slide_dist > snow_slide_dist * 2.5 && ice_slide_dist > 20.0 && ice_slide_dist < 80.0);

            /* measure enemy coasting on ice during attack windup vs snow (where it stops immediately). */
            reset_battle();
            game_state = ST_SOLO;
            solo_ice_floor = 1;
            enemy->x = 300;
            enemy->y = 360;
            player->x = 560;
            player->y = 360;
            enemy_ice_reset();
            for (int f = 0; f < 30; f++) {
                enemy_move(bot_speed, 0);
            }
            assert(enemy_ice_vx > 120.0);
            double enemy_before_coast = enemy->x;
            enemy->state = 5;
            enemy->state_time = 0.35;
            for (int f = 0; f < 18; f++) {
                update_enemy();
            }
            assert(enemy->x - enemy_before_coast > 20.0 && enemy->x - enemy_before_coast < 75.0);

            solo_ice_floor = 0;
            enemy_ice_reset();
            stub_link = s_link;
            theme_mode = s_mode;
            theme_chosen = s_chosen;
            snow_tex_ok = s_snow_ok;
            ice_tex_ok = s_ice_ok;
        }

        /* 9. astra shield sprite during active shield, fixed kill standoff distance, and no red ring inside azum. */
        {
            double s_astra_skin = astra_skin;
            reset_battle();
            game_state = ST_SOLO;

            /* local astra shows skin-specific block_punch sprite throughout active shield. */
            player_class = CLASS_ASTRA;
            astra_skin = 0;
            resolve_fighter_looks();
            start_astra_parry_now();
            assert(astra_parry_active() == 1);
            assert(player_visual_punching() == 2);
            assert(fighter_pose_of(FLOOK_ME, player_visual_punching()) == 2);
            assert(strcmp(look_tex(fighter_look_of(FLOOK_ME), fighter_pose_of(FLOOK_ME, player_visual_punching())),
                          ASTRA_BLOCK_PUNCH_TEX) == 0);

            astra_skin = SKIN_SPECIAL;
            resolve_fighter_looks();
            assert(strcmp(look_tex(fighter_look_of(FLOOK_ME), fighter_pose_of(FLOOK_ME, player_visual_punching())),
                          ASTRA_XASTRA_BLOCK_PUNCH_TEX) == 0);

            astra_skin = SKIN_ASTRA_ARCTIC;
            resolve_fighter_looks();
            assert(strcmp(look_tex(fighter_look_of(FLOOK_ME), fighter_pose_of(FLOOK_ME, player_visual_punching())),
                          ASTRA_ARCTIC_BLOCK_PUNCH_TEX) == 0);

            /* the unlocked strike after that block must switch to punch art. */
            astra_parry_t = 0;
            astra_parry_hit_t = 0.5;
            assert(player_visual_punching() == 1);
            assert(strcmp(look_tex(fighter_look_of(FLOOK_ME), fighter_pose_of(FLOOK_ME, player_visual_punching())),
                          ASTRA_ARCTIC_PUNCH_TEX) == 0);
            astra_parry_hit_t = 0;
            assert(player_visual_punching() == 0);

            /* bot astra follows the same block-then-punch pose split. */
            enemy_class = CLASS_ASTRA;
            egrab_parry_t = ASTRA_PARRY_TIME;
            assert(enemy_visual_punching() == 2);
            assert(fighter_pose_of(FLOOK_BOT, enemy_visual_punching()) == 2);
            egrab_parry_t = 0;
            egrab_punch_t = 0.5;
            assert(enemy_visual_punching() == 1);
            egrab_punch_t = 0;
            assert(enemy_visual_punching() == 0);
            astra_skin = s_astra_skin;

            /* point-blank / inside-enemy kills move the killer smoothly to the
             * fixed standoff position instead of snapping there immediately. */
            reset_battle();
            game_state = ST_SOLO;
            finished = 0;
            death_reset();
            player_class = CLASS_ASTRA;
            astra_state = 1;
            astra_t = 0.08;
            player->x = 400;
            player->y = 360;
            player->angle = 0;
            enemy->x = 406;
            enemy->y = 360;
            enemy->hp = 1;
            enemy->max_hp = 20;
            double fixed_stop = death_strike_distance();
            assert(DEATH_MAX_STEP == 112 && DEATH_STRIKE_OVERLAP == 36 &&
                   DEATH_COLLAPSE_SLIDE == 6 && DEATH_ZOMBIE_BACK_GAP == 4);
            assert(fabs(fixed_stop - (fighter_sprite_half(player_scale) + fighter_sprite_half(enemy_scale) -
                                      DEATH_STRIKE_OVERLAP) * 1.10) < 1e-9);
            assert(fixed_stop < fighter_sprite_half(player_scale) + fighter_sprite_half(enemy_scale));
            assert(fixed_stop > player_half() + enemy_half());
            double point_start_x = player->x;
            double point_start_y = player->y;
            death_punch_context = 1;
            assert(enemy_apply_damage(5) == 1);
            death_punch_context = 0;
            assert(death_active() == 1);
            assert(astra_state == 0);
            assert(player->x == point_start_x && player->y == point_start_y);
            assert(dist(player->x, player->y, enemy->x, enemy->y) < fixed_stop);
            assert(snow_active() == 0);
            double point_prev_x = player->x;
            double point_prev_y = player->y;
            double point_max_step = 0;
            while (death_phase == DEATH_PHASE_APPROACH) {
                death_update();
                double step = dist(player->x, player->y, point_prev_x, point_prev_y);
                if (step > point_max_step) {
                    point_max_step = step;
                }
                point_prev_x = player->x;
                point_prev_y = player->y;
            }
            assert(point_max_step > 0 && point_max_step < 10);
            assert(dist(player->x, player->y, enemy->x, enemy->y) >= fixed_stop - 1.0);
            while (death_phase == DEATH_PHASE_STRIKE || death_phase == DEATH_PHASE_RECOVER) {
                death_update();
            }
            death_reset();
            finished = 0;

            /* a cornered victim still gets the smooth approach, and the killer
             * remains inside the arena before reaching its standoff point. */
            player->x = 48;
            player->y = 48;
            player->angle = pi;
            enemy->x = 52;
            enemy->y = 52;
            enemy->hp = 1;
            death_punch_context = 1;
            assert(enemy_apply_damage(5) == 1);
            death_punch_context = 0;
            assert(player->x >= fighter_sprite_half(player_scale) - 0.5 &&
                   player->y >= fighter_sprite_half(player_scale) - 0.5);
            while (death_phase == DEATH_PHASE_APPROACH) {
                death_update();
                assert(player->x >= fighter_sprite_half(player_scale) - 0.5 &&
                       player->y >= fighter_sprite_half(player_scale) - 0.5);
            }
            assert(dist(player->x, player->y, enemy->x, enemy->y) >= fixed_stop - 1.0);
            death_reset();
            finished = 0;

            /* azum dash windup draws no red ring inside azum. */
            player_class = CLASS_AZUM;
            enemy_class = CLASS_AZUM;
            player->x = 300;
            player->y = 360;
            enemy->x = 600;
            enemy->y = 360;
            start_dash_now();
            enemy_start_dash();
            assert(dash_active == 1 && dash_windup_t > 0);
            assert(enemy_dash_active == 1 && enemy_dash_windup_t > 0);
            adm_reset_log();
            draw_player_body_layer();
            draw_enemy_body();
            assert(adm_has_rgb(0xFF5252u) == 0);
            assert(adm_has_rgb(0x9B4DFFu) == 0);
            dash_active = 0;
            dash_windup_t = 0;
            enemy_dash_active = 0;
            enemy_dash_windup_t = 0;

            /* kill animation plays only on an ordinary punch; abilities skip it. */
            stub_christmas = 0;
            game_state = ST_SOLO;
            reset_battle();
            battle_intro_t = 0;
            player_class = CLASS_AZUM;
            enemy_class = CLASS_ORDINARY;
            player->x = 300;
            player->y = 360;
            player->angle = 0;
            enemy->x = 345;
            enemy->y = 360;
            enemy->hp = 1;
            enemy->stun = 5.0;
            start_dash_now();
            dash_windup_t = 0;
            dt = 0.02;
            for (int step = 0; step < 50 && finished == 0; step++) {
                update_game();
            }
            assert(enemy->hp == 0 && death_active() == 0 && finished == 1);

            /* ordinary punch kill does play the death animation. */
            reset_battle();
            battle_intro_t = 0;
            player_class = CLASS_ORDINARY;
            enemy_class = CLASS_ORDINARY;
            player->x = 300;
            player->y = 360;
            player->angle = 0;
            enemy->x = 335;
            enemy->y = 360;
            enemy->hp = 0.5;
            dt = 0.02;
            fire_punch();
            for (int step = 0; step < 8 && death_active() == 0 && finished == 0; step++) {
                update_game();
            }
            assert(enemy->hp == 0 && death_active() == 1 && finished == 0);
            run_death_sequence();
            assert(death_active() == 0 && finished == 1);

            /* win and loss immediately clear codecracker trails, azum revive
             * particles, dust, motion ghosts, status auras and booms. */
            for (int res = 1; res <= 2; res++) {
                reset_battle();
                battle_intro_t = 0;
                player_class = CLASS_CODECRACKER;
                enemy_class = CLASS_IZUM;
                enemy_izum_ability = IZUM_BORROW_OVERCLOCK;
                codecracker_super_t = 4.0;
                enemy_codecracker_t = 4.0;
                azum_revive_fx_t = 0.8;
                revive_prot = 1.0;
                enemy_revive_prot = 1.0;
                pfreeze_a = 1.0;
                ppoison_a = 1.0;
                pstun_a = 1.0;
                freeze_a = 1.0;
                poison_a = 1.0;
                stun_a = 1.0;
                player_hurt_a = 1.0;
                mb_ok = 1;
                mb_dx = 25;
                mb_edx = 25;
                dust_spawn(300, 300, 1, 0);
                push_station_boom(320, 320);
                finish_game(res);
                assert(codecracker_super_t == 0 && enemy_codecracker_t == 0);
                assert(azum_revive_fx_t == 0 && revive_prot == 0 && enemy_revive_prot == 0);
                assert(pfreeze_a == 0 && ppoison_a == 0 && pstun_a == 0);
                assert(freeze_a == 0 && poison_a == 0 && stun_a == 0 && player_hurt_a == 0);
                assert(mb_ok == 0 && arr_len(station_boom_ts) == 0);
                adm_reset_log();
                draw_codecracker_fx_local();
                draw_codecracker_fx_enemy();
                draw_azum_revive_fx();
                draw_dust();
                assert(adm_color_n == 0);
            }
            reset_battle();

            /* sorbonne zirkular font activates only when the new year theme is active. */
            {
                double saved_tm = theme_mode, saved_tc = theme_chosen, saved_lk = stub_link;
                stub_link = 1;
                stub_christmas = 1;
                theme_chosen = 1;
                theme_mode = 0;
                apply_winter_theme();
                assert(winter_theme_on() == 0 && ds_gfx_winter_font() == 0);
                theme_mode = 1;
                apply_winter_theme();
                assert(winter_theme_on() == 1 && ds_gfx_winter_font() == 1);
                /* offline / seasonal locked falls back to the ordinary font. */
                stub_link = 0;
                stub_christmas = 0;
                logic_draw();
                assert(winter_theme_on() == 0 && ds_gfx_winter_font() == 0);
                stub_link = saved_lk;
                theme_mode = saved_tm;
                theme_chosen = saved_tc;
                apply_winter_theme();
            }

            /* 65% class_ordinary solo spawn rate and fairer ordinary cube combat balance. */
            {
                double special_sum = enemy_class_azum_chance + enemy_class_ebuc_chance +
                                     enemy_class_santa_chance + enemy_class_astra_chance +
                                     enemy_class_codecracker_chance + enemy_class_izum_chance;
                assert(fabs((100.0 - special_sum) - 65.0) < 1e-9);
                int ord_rolls = 0, az_rolls = 0, eb_rolls = 0, sa_rolls = 0, as_rolls = 0, cc_rolls = 0, iz_rolls = 0;
                srand(12345);
                for (int r = 0; r < 4000; r++) {
                    enemy_pick_random_class();
                    if (enemy_class == CLASS_ORDINARY) ord_rolls++;
                    else if (enemy_class == CLASS_AZUM) az_rolls++;
                    else if (enemy_class == CLASS_EBUC) eb_rolls++;
                    else if (enemy_class == CLASS_SANTA) sa_rolls++;
                    else if (enemy_class == CLASS_ASTRA) as_rolls++;
                    else if (enemy_class == CLASS_CODECRACKER) cc_rolls++;
                    else if (enemy_class == CLASS_IZUM) iz_rolls++;
                }
                assert(ord_rolls >= 2450 && ord_rolls <= 2750);
                assert(az_rolls > 0 && eb_rolls > 0 && sa_rolls > 0 &&
                       as_rolls > 0 && cc_rolls > 0 && iz_rolls > 0);

                /* enemy does not frame-1 input-read an ordinary punch windup via enemy_threat_vector. */
                reset_battle();
                game_state = ST_SOLO;
                player_class = CLASS_ORDINARY;
                player_level = 0;
                enemy_class = CLASS_ORDINARY;
                player->x = 300;
                player->y = 300;
                player->angle = 0;
                enemy->x = 355;
                enemy->y = 300;
                punch_cd = 0;
                punch_left = 0;
                start_punch_now();
                assert(fabs(punch_cd - punch_cooldown * 0.80) < 1e-9);
                double tx = 0, ty = 0;
                assert(punch->active == 1 && enemy_in_punch() == 1);
                assert(enemy_threat_vector(&tx, &ty) == 0);
                punch->active = 0;
                punch_left = 0;

                /* ordinary cube passively heals +0.12 hp per hit at lv0 and +0.28 hp at lv3. */
                player->max_hp = 20;
                player->hp = 15.0;
                heal_after_attack();
                assert(fabs(player->hp - 15.12) < 1e-9);
                player_level = 3;
                heal_after_attack();
                assert(fabs(player->hp - (15.12 + ordinary_attack_heal)) < 1e-9);
                player_level = 0;
            }
        }

        stub_christmas = saved_xmas;
        dt = saved_dt;
        finished = saved_fin;
        player_class = saved_pcls;
        enemy_class = saved_ecls;
        game_state = saved_state;
        puts("Cubic Team, +10% speed, gentler ice slide, bigger quick dash, Azum windup, purple/green pads, and enemy AI upgrades OK");
    }
    state_destroy();
    state_ready = 0;
    puts("Состояние полной C-версии: норма");
    return 0;
}
