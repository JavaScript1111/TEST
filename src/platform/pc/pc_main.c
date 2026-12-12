/* Desktop and headless entry point for Cubic Battle 4. */
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "engine/runtime.h"
#include "engine/network.h"
#include "game/game.h"
#include "platform/pc/pc_input.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <commdlg.h>

static int pc_dialog_open(char *dst, int cap) {
    OPENFILENAMEA ofn;
    char file[MAX_PATH];
    file[0] = 0;
    memset(&ofn, 0, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = GetActiveWindow();
    ofn.lpstrFilter = "Cubic Battle 4 mod (*.zip)\0*.zip\0All files (*.*)\0*.*\0";
    ofn.lpstrFile = file;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrTitle = "Cubic Battle 4: open mod";
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_EXPLORER;
    if (!GetOpenFileNameA(&ofn))
        return 0;
    snprintf(dst, (size_t)cap, "%s", file);
    return 1;
}

static int pc_dialog_save(const char *name, char *dst, int cap) {
    OPENFILENAMEA ofn;
    char file[MAX_PATH];
    snprintf(file, sizeof(file), "%s", name && name[0] ? name : "mod.zip");
    memset(&ofn, 0, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = GetActiveWindow();
    ofn.lpstrFilter = "Cubic Battle 4 mod (*.zip)\0*.zip\0";
    ofn.lpstrFile = file;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrDefExt = "zip";
    ofn.lpstrTitle = "Cubic Battle 4: save mod";
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_EXPLORER;
    if (!GetSaveFileNameA(&ofn))
        return 0;
    snprintf(dst, (size_t)cap, "%s", file);
    return 1;
}
#else
#include <sys/stat.h>
#include <unistd.h>
#endif

static int init_done = 0;
static int game_active = 0;
static int game_started_once = 0;
static AAssetManager *game_assets = NULL;
static uint64_t restart_after_ns = 0;
static unsigned int restart_failures = 0;
static uint64_t prev_frame_ns = 0;
static uint64_t prev_loop_ns = 0;
static double frame_seconds = 0.0;
static int phys_w = 0, phys_h = 0;
static Buffer g_frame = {0};
static int pc_fixed_step_ms = 0; /* headless: deterministic 60 Hz */

/* The app-owned Android recorder is platform-specific; desktop builds keep
 * the same game API and report the recorder as unavailable. */
int ds_recording_supported(void) { return 0; }
int ds_recording_prepare(int preset) { (void)preset; return 0; }
int ds_recording_begin(void) { return 0; }
void ds_recording_stop(void) {}
int ds_recording_state(void) { return 0; }
void ds_recording_controls(const float *values, int count, const char *labels) {
    (void)values;
    (void)count;
    (void)labels;
}
#ifdef _WIN32
static int pc_quit = 0; /* the window loop owns the exit flag */
#endif

static uint64_t monotonic_ns(void) {
#ifdef _WIN32
    LARGE_INTEGER freq, now;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&now);
    if (freq.QuadPart <= 0)
        return 0;
    return (uint64_t)((double)now.QuadPart * 1e9 / (double)freq.QuadPart);
#else
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now) != 0)
        return 0;
    return (uint64_t)now.tv_sec * 1000000000ull + (uint64_t)now.tv_nsec;
#endif
}

double ds_frame_seconds(void) { return frame_seconds; }

static void apply_screen_size(void) {
    if (phys_w < 1 || phys_h < 1)
        return;
    screen_w = phys_w;
    screen_h = phys_h;
}

/* ---- game hooks, protected exactly like on Android ---------------------- */
static void protected_game_init(void *userdata) { game_init((AAssetManager *)userdata); }
static void protected_game_reset(void *userdata) {
    (void)userdata;
    game_reset();
}
static void protected_game_update(void *userdata) {
    (void)userdata;
    game_update();
}
static void protected_game_draw(void *userdata) { game_draw((Buffer *)userdata); }
static void protected_game_bye(void *userdata) {
    (void)userdata;
    game_bye();
}

typedef struct {
    float x, y;
    int action, id;
} TouchCall;

static void protected_game_touch(void *userdata) {
    TouchCall *call = (TouchCall *)userdata;
    game_touch(call->x, call->y, call->action, call->id);
}

static void pc_touch(float x, float y, int action, int id) {
    TouchCall call;
    if (!game_active)
        return;
    if (screen_w > 0) {
        if (x < 0)
            x = 0;
        if (x > (float)(screen_w - 1))
            x = (float)(screen_w - 1);
    }
    if (screen_h > 0) {
        if (y < 0)
            y = 0;
        if (y > (float)(screen_h - 1))
            y = (float)(screen_h - 1);
    }
    call.x = x;
    call.y = y;
    call.action = action;
    call.id = id;
    if (!ds_call_protected(protected_game_touch, &call, "touch"))
        ds_log_err("touch hook failed: %s", ds_runtime_error_message());
}

static int pc_back(void) {
    if (!game_active)
        return 0;
    return game_back();
}

static void mark_game_failed(const char *hook) {
    const char *message = ds_runtime_error_message();
    unsigned int shift;
    uint64_t delay;
    ds_log_err("game hook '%s' stopped: %s; scheduling a restart", hook ? hook : "unknown", message);
    ds_console_log(1, "game error: hook '%s' stopped: %s; restarting", hook ? hook : "unknown", message);
    shift = restart_failures < 5 ? restart_failures : 5;
    delay = 1000000000ull << shift;
    game_active = 0;
    ds_request_game_restart();
    restart_after_ns = monotonic_ns() + delay;
    ++restart_failures;
}

static int start_game(int reset_state) {
    int ok;
    ds_clear_runtime_error();
    ds_clear_game_restart();
    ds_string_pool_reset();
    if (reset_state) {
        ok = ds_call_protected(protected_game_reset, NULL, "reset");
        if (!ok) {
            mark_game_failed("reset");
            return 0;
        }
    }
    ds_clear_runtime_error();
    ok = ds_call_protected(protected_game_init, game_assets, "init");
    if (!ok) {
        mark_game_failed("init");
        return 0;
    }
    ds_clear_runtime_error();
    restart_failures = 0;
    game_active = 1;
    game_started_once = 1;
    return 1;
}

static void restart_game_if_due(void) {
    uint64_t now;
    if (game_active || !ds_game_restart_requested())
        return;
    now = monotonic_ns();
    if (now < restart_after_ns)
        return;
    (void)start_game(1);
}

static void say_goodbye(void) {
    if (!game_active)
        return;
    (void)ds_call_protected(protected_game_bye, NULL, "goodbye");
}

/* ---- one iteration of the game loop (shared by window and harness) ------ */
static int pc_step(void) {
    uint64_t frame_start;
    restart_game_if_due();
    frame_start = monotonic_ns();
    ds_string_pool_tick();
    if (prev_loop_ns && frame_start >= prev_loop_ns) {
        frame_seconds = (double)(frame_start - prev_loop_ns) / 1e9;
        ds_graphics_report_frame_interval(frame_seconds);
    }
    prev_loop_ns = frame_start;
    apply_screen_size();
    if (game_active) {
        uint64_t now = frame_start;
        if (pc_fixed_step_ms > 0)
            dt = (double)pc_fixed_step_ms / 1000.0;
        else
            dt = prev_frame_ns ? (double)(now - prev_frame_ns) / 1000000000.0 : 0.0;
        if (dt < 0.0)
            dt = 0.0;
        if (dt > 0.1)
            dt = 0.1;
        prev_frame_ns = now;
        keyboard_tick(monotonic_ns() / 1000000ull);
        if (!ds_call_protected(protected_game_update, NULL, "update"))
            mark_game_failed("update");
        else if (ds_game_restart_requested()) {
            game_active = 0;
            restart_after_ns = monotonic_ns();
        }
    }

    g_frame.pixels = NULL;
    g_frame.width = screen_w;
    g_frame.height = screen_h;
    g_frame.stride = screen_w;
    if (g_frame.width > 0 && g_frame.height > 0 && ds_graphics_begin_frame(&g_frame)) {
        int draw_failed = 0;
        if (game_active) {
            if (!ds_call_protected(protected_game_draw, &g_frame, "draw")) {
                mark_game_failed("draw");
                draw_failed = 1;
            } else if (ds_game_restart_requested()) {
                game_active = 0;
                restart_after_ns = monotonic_ns();
            }
        }
        if (!game_active) {
            if (draw_failed || ds_game_has_error()) {
                ds_graphics_error_screen(ds_runtime_error_message());
                ds_graphics_end_frame();
            } else
                ds_graphics_cancel_frame();
        } else
            ds_graphics_end_frame();
    }
    return 1;
}

/* ---- shared setup ------------------------------------------------------- */
#include "platform/pc/pc_args.inc"

static void pc_exe_dir(char *out, size_t cap) {
#ifdef _WIN32
    char full[1024];
    DWORD n = GetModuleFileNameA(NULL, full, sizeof(full));
    if (n == 0 || n >= sizeof(full)) {
        snprintf(out, cap, ".");
        return;
    }
    {
        char *slash = strrchr(full, '\\');
        if (slash)
            *slash = '\0';
        else
            snprintf(full, sizeof(full), ".");
    }
    snprintf(out, cap, "%s", full);
#else
    char full[1024];
    ssize_t n = readlink("/proc/self/exe", full, sizeof(full) - 1);
    if (n <= 0) {
        snprintf(out, cap, ".");
        return;
    }
    full[n] = '\0';
    {
        char *slash = strrchr(full, '/');
        if (slash)
            *slash = '\0';
        else
            snprintf(full, sizeof(full), ".");
    }
    snprintf(out, cap, "%s", full);
#endif
}

static void pc_mkdir_one(const char *p) {
    if (!p || !*p)
        return;
#ifdef _WIN32
    CreateDirectoryA(p, NULL);
#else
    mkdir(p, 0755);
#endif
}

static int pc_file_exists_at(const char *path) {
    FILE *f = path && *path ? fopen(path, "rb") : NULL;
    if (!f)
        return 0;
    fclose(f);
    return 1;
}

static void pc_copy_file_if_missing(const char *src_dir, const char *dst_dir, const char *name) {
    char src[1280], dst[1280], buf[4096];
    FILE *in, *out;
    size_t n;
    snprintf(src, sizeof(src), "%s/%s", src_dir, name);
    snprintf(dst, sizeof(dst), "%s/%s", dst_dir, name);
    if (strcmp(src, dst) == 0 || pc_file_exists_at(dst))
        return;
    in = fopen(src, "rb");
    if (!in)
        return;
    out = fopen(dst, "wb");
    if (!out) {
        fclose(in);
        return;
    }
    while ((n = fread(buf, 1, sizeof(buf), in)) > 0) {
        if (fwrite(buf, 1, n, out) != n)
            break;
    }
    fclose(out);
    fclose(in);
}

static int pc_read_settings_pin2(const char *settings_path, int *out_pin2, char *out_nick, size_t nick_cap) {
    char line[160];
    FILE *f = fopen(settings_path, "r");
    int p2 = 0;
    if (out_pin2)
        *out_pin2 = 0;
    if (out_nick && nick_cap > 0)
        out_nick[0] = 0;
    if (!f)
        return 0;
    while (fgets(line, sizeof(line), f)) {
        int val = 0;
        char nk[32] = "";
        if (sscanf(line, "pin2 %d", &val) == 1)
            p2 = val > 0 ? val : 0;
        else if (out_nick && nick_cap > 1 && sscanf(line, "pin2_nick %31s", nk) == 1)
            snprintf(out_nick, nick_cap, "%s", nk);
    }
    fclose(f);
    if (out_pin2)
        *out_pin2 = p2;
    return 1;
}

static void pc_recover_legacy_pin2(const char *src_dir, const char *dst_dir) {
    char src_set[1280], src_auth[1280], dst_set[1280], dst_vault[1280];
    char leg_nick[32] = "", dst_nick[32] = "";
    int leg_pin2 = 0, dst_pin2 = 0;
    snprintf(src_set, sizeof(src_set), "%s/settings.dat", src_dir);
    snprintf(src_auth, sizeof(src_auth), "%s/auth.dat", src_dir);
    snprintf(dst_set, sizeof(dst_set), "%s/settings.dat", dst_dir);
    snprintf(dst_vault, sizeof(dst_vault), "%s/pin2_accounts.dat", dst_dir);
    if (strcmp(src_set, dst_set) == 0 || pc_file_exists_at(dst_vault))
        return;
    if (!pc_read_settings_pin2(src_set, &leg_pin2, leg_nick, sizeof(leg_nick)) || leg_pin2 <= 0)
        return;
    if (!pc_read_settings_pin2(dst_set, &dst_pin2, dst_nick, sizeof(dst_nick)) || dst_pin2 > 0)
        return;
    if (!leg_nick[0]) {
        FILE *af = fopen(src_auth, "r");
        if (af) {
            if (fscanf(af, "%31s", leg_nick) != 1)
                leg_nick[0] = 0;
            fclose(af);
        }
    }
    if (!leg_nick[0] && dst_nick[0])
        snprintf(leg_nick, sizeof(leg_nick), "%s", dst_nick);
    if (leg_nick[0]) {
        char low[32];
        size_t i = 0;
        FILE *vf;
        for (; leg_nick[i] && i + 1 < sizeof(low); i++) {
            char c = leg_nick[i];
            low[i] = (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c;
        }
        low[i] = 0;
        vf = fopen(dst_vault, "wb");
        if (vf) {
            fprintf(vf, "version 1\naccount %s %s %d 0\n", low, leg_nick, leg_pin2);
            fclose(vf);
        }
    }
}

static void pc_migrate_from_dir(const char *src_dir, const char *dst_dir) {
    static const char *const names[] = {
        "settings.dat", "pin2_accounts.dat", "auth.dat", "progress.dat",
        "achievements.dat", "promo.dat", "progress.dirty", "local_profile.dat"
    };
    size_t i;
    if (!src_dir || !*src_dir || !dst_dir || !*dst_dir || strcmp(src_dir, dst_dir) == 0)
        return;
    for (i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
        pc_copy_file_if_missing(src_dir, dst_dir, names[i]);
    }
    pc_recover_legacy_pin2(src_dir, dst_dir);
#ifdef _WIN32
    {
        char pattern[1280];
        WIN32_FIND_DATAA fd;
        HANDLE h;
        snprintf(pattern, sizeof(pattern), "%s/local_*", src_dir);
        h = FindFirstFileA(pattern, &fd);
        if (h != INVALID_HANDLE_VALUE) {
            do {
                if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
                    pc_copy_file_if_missing(src_dir, dst_dir, fd.cFileName);
                }
            } while (FindNextFileA(h, &fd));
            FindClose(h);
        }
    }
#endif
}

/* Resolve persistent user save directory unless overridden by --data or PC_DATA_PATH,
 * migrating legacy cb4_data saves so updates across folders/versions keep extra passwords and progress. */
static void pc_data_dir(const char *dir, char *out, size_t cap) {
    char exe_dir[1024], leg[1280];
    if (dir && *dir) {
        snprintf(out, cap, "%s", dir);
        pc_mkdir_one(out);
        return;
    }
#ifdef PC_DATA_PATH
    if (PC_DATA_PATH[0] == '/' || (PC_DATA_PATH[0] && PC_DATA_PATH[1] == ':')) {
        snprintf(out, cap, "%s", PC_DATA_PATH);
    } else {
        pc_exe_dir(exe_dir, sizeof(exe_dir));
        snprintf(out, cap, "%s/%s", exe_dir, PC_DATA_PATH);
    }
    pc_mkdir_one(out);
    return;
#else
    pc_exe_dir(exe_dir, sizeof(exe_dir));
#ifdef _WIN32
    {
        const char *appdata = getenv("APPDATA");
        if (!appdata || !*appdata)
            appdata = getenv("LOCALAPPDATA");
        if (appdata && *appdata) {
            char parent_dir[1024];
            snprintf(parent_dir, sizeof(parent_dir), "%s/CubicTeam", appdata);
            pc_mkdir_one(parent_dir);
            snprintf(out, cap, "%s/CubicBattle4", parent_dir);
        } else {
            snprintf(out, cap, "%s/cb4_data", exe_dir);
        }
    }
#else
    snprintf(out, cap, "%s/cb4_data", exe_dir);
#endif
    pc_mkdir_one(out);
    snprintf(leg, sizeof(leg), "%s/cb4_data", exe_dir);
    pc_migrate_from_dir(leg, out);
    pc_migrate_from_dir("cb4_data", out);
    snprintf(leg, sizeof(leg), "%s/../cb4_data", exe_dir);
    pc_migrate_from_dir(leg, out);
#ifdef _WIN32
    {
        const char *roam = getenv("APPDATA");
        const char *loc = getenv("LOCALAPPDATA");
        if (roam && *roam) {
            snprintf(leg, sizeof(leg), "%s/CubicBattle4", roam);
            pc_migrate_from_dir(leg, out);
        }
        if (loc && *loc) {
            snprintf(leg, sizeof(leg), "%s/CubicBattle4", loc);
            pc_migrate_from_dir(leg, out);
        }
    }
#endif
#endif
}

/* Resolve asset directory from working directory or executable folder. */
static void pc_resolve_assets(const char *given, char *out, size_t cap) {
    FILE *probe;
    char exe_dir[1024];
    char marker[1200];
    if (!given || !*given) {
        snprintf(out, cap, "assets");
        return;
    }
    if (given[0] == '/' || (given[0] && given[1] == ':')) {
        snprintf(out, cap, "%s", given);
        return;
    }
    snprintf(marker, sizeof(marker), "%s/grass.png", given);
    probe = fopen(marker, "rb");
    if (probe) {
        fclose(probe);
        snprintf(out, cap, "%s", given);
        return;
    }
    pc_exe_dir(exe_dir, sizeof(exe_dir));
    snprintf(out, cap, "%s/%s", exe_dir, given);
}

/* Seed PRNG deterministically in headless mode or from clock/PID in window mode. */
static void pc_seed_random(int fixed) {
    if (fixed) {
        srand(1);
        return;
    }
#ifdef _WIN32
    srand((unsigned)(time(NULL) * 2654435761u) ^ (unsigned)GetTickCount());
#else
    srand((unsigned)(time(NULL) * 2654435761u) ^ ((unsigned)getpid() * 0x9E3779B9u));
#endif
}

/* Headless runs have no system dialog. CB4_SAVE_TO points the save hook at a
 * file, which is how the texture pack export is tested end to end. */
static int pc_dialog_save_env(const char *name, char *dst, int cap) {
    const char *wanted = getenv("CB4_SAVE_TO");
    (void)name;
    if (!wanted || !*wanted)
        return 0;
    snprintf(dst, (size_t)cap, "%s", wanted);
    return 1;
}

static void pc_boot(const PcArgs *args) {
    char data_dir[512];
    char assets_dir[1200];
    if (args->verbose == 0 && getenv("CB4_LOGS") == NULL)
        ds_log_quiet = 1;
#ifdef _WIN32
    if (args->headless == 0) {
        ds_pick_open_hook = pc_dialog_open;
        ds_pick_save_hook = pc_dialog_save;
    }
#endif
    if (args->headless != 0 && getenv("CB4_SAVE_TO") != NULL)
        ds_pick_save_hook = pc_dialog_save_env;
    pc_seed_random(args->headless);
    pc_resolve_assets(args->assets, assets_dir, sizeof(assets_dir));
    pc_assets_set_root(assets_dir);
    pc_data_dir(args->data, data_dir, sizeof(data_dir));
    net_set_data_path(data_dir);
    net_set_system_language("ru");
    net_set_firebase_key(NET_FIREBASE_KEY);
    phys_w = args->width;
    phys_h = args->height;
    apply_screen_size();
    game_assets = pc_asset_manager();
    ds_set_activity(NULL);
    ds_sound_set_java_vm(NULL);

    if (!ds_graphics_init(game_assets, NULL)) {
        ds_log_err("renderer failed: %s", ds_graphics_failure());
        return;
    }
    ds_sound_init(game_assets);
    ds_sound_resume();
    init_done = 1;
    prev_frame_ns = 0;
    prev_loop_ns = 0;
    frame_seconds = 0.0;
    (void)start_game(0);
}

static void pc_shutdown(void) {
    say_goodbye();
    init_done = 0;
    game_active = 0;
    keyboard_hide();
    net_disconnect();
    ds_graphics_shutdown();
    ds_sound_shutdown();
}

#include "platform/pc/pc_screenshot.inc"

#include "platform/pc/pc_assets.inc"
#include "platform/pc/pc_controls.inc"

#ifdef _WIN32
#include "platform/pc/pc_headless.inc"
#include "platform/pc/pc_window.inc"
#else
#include "platform/pc/pc_headless.inc"
#endif

#ifdef _WIN32
int WINAPI WinMain(HINSTANCE inst, HINSTANCE prev, LPSTR cmdline, int show) {
    PcArgs args;
    (void)inst;
    (void)prev;
    (void)cmdline;
    (void)show;
    pc_args_default(&args);
    pc_args_parse(GetCommandLineA(), &args);
    if (args.headless)
        return pc_run_headless(&args);
    return pc_run_window(&args);
}
#else
int main(int argc, char **argv) {
    PcArgs args;
    char joined[4096];
    char dump[260];
    pc_args_default(&args);
    pc_args_join(argc, argv, joined, sizeof(joined));
    pc_args_parse(joined, &args);
    if (strstr(joined, "--gfx-test")) {
        pc_args_dump_path(joined, dump, sizeof(dump));
        return pc_gfx_test(&args, dump);
    }
    return pc_run_headless(&args);
}
#endif

#include "engine/graphics.c"
#include "engine/network.c"
#include "engine/audio.c"
