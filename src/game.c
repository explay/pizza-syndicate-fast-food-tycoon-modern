/* Frame rate unlock and in-memory patches for Pizza.exe.
 * All addresses are absolute; the executable has no relocations. */
#include "mod.h"
#include <mmsystem.h>

#define THISCALL __attribute__((thiscall))

static const addr_t k_builds[] = {
    { "Pizza Syndicate 1.02 (Polish)",
      0x474d80, 0x452757, 0x49e84f, { 0x474dcd, 0x474e01, 0x474f4f },
      0x4a40f7, 0x4a3d81, 0x4751d0, 0x475030, { 0x4a3bcb, 0x4a3d5c }, 0x4a3cf7, 0x4a3d1d, 0x4a385f, 0x4a3829,
      0x54ddc8, 0x561ca4, 0x1d1fc, 0x1d214, 0x1d260, 0x561cac },
    { "Fast Food Tycoon / Pizza Syndicate (English)",
      0x4735c0, 0x450f72, 0x49cf9f, { 0x47360d, 0x473641, 0x47378f },
      0x4a2867, 0x4a24f1, 0x473a10, 0x473870, { 0x4a233b, 0x4a24cc }, 0x4a2467, 0x4a248d, 0x4a1fcf, 0x4a1f99,
      0x54ed70, 0x562d04, 0x1d204, 0x1d21c, 0x1d268, 0x562d0c },
    { "Pizza Syndicate + Mission CD (German)",
      0x477750, 0x4ab4a2, 0x51b2ff, { 0x47779d, 0x4777d1, 0x47791f },
      0x520bd7, 0x520864, 0x477ba0, 0x477a00, { 0x5206aa, 0x52083f }, 0x5207d9, 0x5207ff, 0x52033f, 0x520309,
      0x556364, 0x574b94, 0x1d204, 0x1d21c, 0x1d268, 0x574b9c },
};
const addr_t *g_a;

/* All bytes we rely on must match; an unknown build is left untouched. */
static BOOL matches(const addr_t *a)
{
    return !memcmp((void *)a->render, "\x83\xec\x10\x53\x55\x56\x57\x8b\xd9", 9)
        && !memcmp((void *)a->idle_sleep, "\x6a\x14\xff\xd7", 4)
        && !memcmp((void *)a->cursor_wait, "\x6a\x14\x57\xff\xd3", 5)
        && *(BYTE *)a->render_call == 0xe8 && *(BYTE *)a->flip_call == 0xe8
        && *(BYTE *)a->tip_call[0] == 0xe8 && *(BYTE *)a->tip_call[1] == 0xe8
        && *(BYTE *)a->item_call == 0xe8 && *(BYTE *)a->cursor_call == 0xe8
        && *(BYTE *)(a->set_view2 + 0x4c) == 0xe8 && *(BYTE *)(a->set_view2 + 0x78) == 0xe8
        && !memcmp((void *)(a->render_call - 0x117), "\x39\x1d", 2)
        && !memcmp((void *)(a->set_view2 + 0x15), "\x8d\xbe", 2)
        && *(BYTE *)a->cursor_path == 0x74
        && !memcmp((void *)a->cursor_mode, "\xf7\xdf\x83\xc7\x03", 5)
        && *(DWORD *)a->screen_w == 800 && *(DWORD *)(a->screen_w + 4) == 600;
}

void patch_mem(DWORD a, const void *src, int n)
{
    DWORD o;
    VirtualProtect((void *)a, n, PAGE_EXECUTE_READWRITE, &o);
    memcpy((void *)a, src, n);
    VirtualProtect((void *)a, n, o, &o);
    FlushInstructionCache(GetCurrentProcess(), (void *)a, n);
}

DWORD call_target(DWORD site)
{
    return site + 5 + *(DWORD *)(site + 1);
}

/* Redirect an existing "call rel32" and return its old target. */
DWORD patch_call(DWORD site, void *repl)
{
    DWORD old = call_target(site);
    DWORD rel = (DWORD)repl - site - 5;
    patch_mem(site + 1, &rel, 4);
    return old;
}

/* --- traffic: the game moves cars and people once per drawn frame -------- */
static void (THISCALL *o_iso_tick)(void *iso);
static DWORD g_tick_ms;    /* 0 = with every frame, like the original */
static double g_fast_ms;   /* the same at the chosen game speed */
static int g_fps, g_traffic, g_speed = 100, g_mission_speed = 100;
static LONG g_frames, g_flips;

typedef struct { void *iso; double next; } tick_t;
static tick_t g_ticks[128];

static double now_ms(void)
{
    static LARGE_INTEGER f;
    LARGE_INTEGER c;
    if (!f.QuadPart) QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&c);
    return c.QuadPart * 1000.0 / f.QuadPart;
}

static void THISCALL h_iso_tick(void *iso)
{
    double t = now_ms();
    int i;
    if (!g_tick_ms) { o_iso_tick(iso); return; }
    double wait = video_in_mission() ? g_tick_ms * 100.0 / g_mission_speed : g_fast_ms;
    for (i = 0; i < 128 && g_ticks[i].iso && g_ticks[i].iso != iso; i++) ;
    if (i == 128) { memset(g_ticks, 0, sizeof g_ticks); i = 0; }
    g_ticks[i].iso = iso;
    double *next = &g_ticks[i].next;
    /* more than once if the game is faster than the frame rate */
    for (int n = 0; n < 4 && t >= *next; n++) {
        *next += wait;
        o_iso_tick(iso);
    }
    if (*next < t) *next = t + wait;
}

static void apply_speed(void)
{
    /* wait of the cursor thread; the main loop is handled by h_sleep */
    BYTE wait = g_fps > 0 ? (BYTE)max(1, min(20, 1000 / g_fps)) : 20;
    patch_mem(g_a->cursor_wait + 1, &wait, 1);
    g_tick_ms = g_fps > 0 ? 1000 / max(1, min(100, g_traffic)) : 0;
    g_fast_ms = g_tick_ms * 100 / g_speed;
}

void game_set_fps(int fps) { g_fps = fps; apply_speed(); }
void game_set_traffic(int hz) { g_traffic = hz; apply_speed(); }

/* --- game speed ------------------------------------------------------------
 * One thread moves the clock on by five minutes every 3125 ms, another one runs
 * the restaurants ten times a second. Both just sleep in between. */
static DWORD g_naps[3];     /* where they return to from Sleep */
void game_set_speed(int pct) { g_speed = max(10, min(1000, pct)); apply_speed(); }
int game_speed(void) { return g_naps[0] ? g_speed : 0; }

/* Missions have a speed of their own, which begins at 100 in each of them. */
static DWORD g_mission_code;
static DWORD g_countdown;   /* where the countdown returns to from Sleep(10), one step of 10 ms */
void game_set_mission_speed(int pct) { g_mission_speed = max(10, min(400, pct)); }
int game_mission_speed(void) { return g_mission_code ? g_mission_speed : 0; }

/* Is this address in the code that runs the missions: countdown, guards, timers? */
#define MISSION_BEFORE 0xab0
#define MISSION_SIZE 0xd200
static BOOL mission_code(DWORD at) { return g_mission_code && at - g_mission_code < MISSION_SIZE; }

/* --- sounds ----------------------------------------------------------------
 * The game keeps the numbers of sounds it has unloaded, or never loaded, and
 * stops them later. It would then use freed buffers, which damages its memory. */
typedef void *(THISCALL *play_t)(BYTE *o, int n, int pitch, int volume, int loop);
typedef void *(THISCALL *stop_t)(BYTE *o, int sound);
typedef void *(THISCALL *volume_t)(BYTE *o, int sound, int volume);
static play_t o_play;
static stop_t o_stop;
static volume_t o_volume;

/* Are these voices of sound n there? */
static BOOL voices(BYTE *o, int n, int from, int to)
{
    if (n < 0 || n >= *(int *)(o + 4) || !*(BYTE **)o) return FALSE;
    void ***v = (void ***)(*(BYTE **)o + n * 52); /* 8 buffers, then the size, 0 = not loaded */
    if (!v[8]) return FALSE;
    for (int i = from; i <= to; i++)
        if (IsBadReadPtr(v[i], 4) || IsBadReadPtr(v[0], 4) || *v[i] != *v[0]) return FALSE;
    return TRUE;
}

static void *THISCALL h_play(BYTE *o, int n, int pitch, int volume, int loop)
{
    return *(int *)(o + 0x28) || voices(o, n, 0, 7) ? o_play(o, n, pitch, volume, loop) : NULL;
}

static void *THISCALL h_stop(BYTE *o, int s)
{
    return *(int *)(o + 0x28) || s == -1 || ((s & 15) < 8 && voices(o, s >> 4, s & 15, s & 15)) ? o_stop(o, s) : NULL;
}

static void *THISCALL h_volume(BYTE *o, int s, int volume)
{
    return *(int *)(o + 0x28) || s == -1 || ((s & 15) < 8 && voices(o, s >> 4, s & 15, s & 15)) ? o_volume(o, s, volume) : NULL;
}

static void hook_sounds(void)
{
    static const BYTE k_play[] = { 0x83, 0xec, 0x08, 0x53, 0x8b, 0xd9, 0x55, 0x56, 0x8b, 0x43, 0x28, 0x57, 0x85, 0xc0, 0x74, 0x0c };
    static const BYTE k_stop[] = { 0x51, 0x56, 0x57, 0x8b, 0xf9, 0x8b, 0x47, 0x28, 0x85, 0xc0, 0x75, 0x55, 0x8b, 0x4c, 0x24, 0x10 };
    static const BYTE k_volume[] = { 0x53, 0x8b, 0xd9, 0x57, 0x8b, 0x43, 0x28, 0x85, 0xc0, 0x75, 0x68, 0x8b, 0x7c, 0x24, 0x0c };
    BYTE *p = find_code(k_play, sizeof k_play), *s = find_code(k_stop, sizeof k_stop), *v = find_code(k_volume, sizeof k_volume);
    if (!p || !s || !v) { mod_log("sound functions not found"); return; }
    o_play = (play_t)detour((DWORD)p, 6, h_play);
    o_stop = (stop_t)detour((DWORD)s, 5, h_stop);
    o_volume = (volume_t)detour((DWORD)v, 7, h_volume);
}

/* --- pausing the restaurants -------------------------------------------------
 * The restaurants run on their own thread, which must stand still in missions.
 * To pause it the game sets +0x60 and waits for the answer at +0x64. The thread
 * takes the answer back up to 20 ms after it may go on. A new pause in between
 * sees the old answer and does nothing: the restaurants go on in the mission and
 * crash ("iso->DeleteAnim"). Wait for the thread to wake up first. */
static void (THISCALL *o_pause)(BYTE *o);
static void THISCALL h_pause(BYTE *o)
{
    volatile LONG *want = (LONG *)(o + 0x60), *paused = (LONG *)(o + 0x64);
    if (!*want && *paused) {
        int n = 0;
        while (!*want && *paused && n++ < 500) Sleep(1);
        mod_log("restaurants: pause after %d ms, %s", n, *paused ? "no answer" : "ok");
    }
    o_pause(o);
}

static void hook_pause(void)
{
    static const BYTE k_pause[] = { 0x53, 0x56, 0x57, 0x8b, 0xf9, 0xbe, 0x96, 0, 0, 0, 0x8b, 0x47, 0x64, 0x85, 0xc0, 0x75, 0x30 };
    BYTE *p = find_code(k_pause, sizeof k_pause);
    if (!p) { mod_log("pause of the restaurants not found"); return; }
    o_pause = detour((DWORD)p, 5, h_pause);
}

static void find_naps(void)
{
    static const BYTE k_clock[] = { 0x83, 0xff, 0x32, 0x7e, 0x0d, 0x6a, 0x32, 0xff, 0x15 };
    static const BYTE k_work[] = { 0x2b, 0xf8, 0x83, 0xc7, 0x64, 0x3b, 0xcb, 0x8b, 0xc7, 0x0f, 0x85 };
    BYTE *c = find_code(k_clock, sizeof k_clock), *w = find_code(k_work, sizeof k_work);
    if (!c || !w || c[19] != 0xff || w[30] != 0xff) { mod_log("game clock not found"); return; }
    g_naps[0] = (DWORD)c + 13;
    g_naps[1] = (DWORD)c + 25;
    g_naps[2] = (DWORD)w + 36;
}

/* People and cars walk their paths by the time of the system, and wait by it at
 * some spots. Missions count down and move their guards by it as well. Give that
 * code a clock of its own that runs at the game speed. */
static DWORD (WINAPI *o_time)(void);
static DWORD g_walk[4];     /* where it returns to from timeGetTime */
static DWORD g_blast[2];    /* the same for explosions: their begin and how far they are */
static CRITICAL_SECTION g_time_lock;
static DWORD WINAPI h_time(void)
{
    static double own;
    static DWORD last;
    DWORD from = (DWORD)__builtin_return_address(0), t = o_time();
    if (from != g_walk[0] && from != g_walk[1] && from != g_walk[2] && from != g_walk[3] &&
        from != g_blast[0] && from != g_blast[1] && !mission_code(from)) return t;
    EnterCriticalSection(&g_time_lock);
    t = o_time();
    if (!last) own = last = t;
    own += (double)(t - last) * (video_in_mission() ? g_mission_speed : g_speed) / 100;
    last = t;
    t = (DWORD)(unsigned long long)own;
    LeaveCriticalSection(&g_time_lock);
    return t;
}

static void hook_walk(void)
{
    static const struct { BYTE n, code[18]; } k[4] = {
        { 9, { 0x8b, 0x4e, 0x50, 0x8d, 0x1c, 0x39, 0x8b, 0x0c, 0x39 } },
        { 8, { 0x2b, 0x47, 0x38, 0x3d, 0xf4, 0x01, 0, 0 } },
        { 18, { 0x8b, 0x96, 0x78, 0xcf, 0, 0, 0x8b, 0x8a, 0x7c, 0x65, 0, 0, 0x8b, 0x14, 0x39, 0x89, 0x42, 0x38 } },
        { 8, { 0x2b, 0x43, 0x38, 0x3d, 0xe8, 0x03, 0, 0 } } };
    static const BYTE k_mission[] = { 0x81, 0xec, 0xb4, 0x08, 0, 0, 0x83, 0xc0, 0xfd, 0x83, 0xf8, 0x7b, 0x53, 0x55, 0x56 };
    DWORD at[4];
    for (int i = 0; i < 4; i++) {
        BYTE *p = find_code(k[i].code, k[i].n);
        if (!p || p[-6] != 0xff || p[-5] != 0x15) { mod_log("walking code %d not found", i); return; }
        at[i] = (DWORD)p;
    }
    InitializeCriticalSection(&g_time_lock);
    o_time = hook_import("WINMM.dll", "timeGetTime", h_time);
    if (!o_time) { mod_log("timeGetTime not found"); o_time = timeGetTime; return; }
    memcpy(g_walk, at, sizeof at);
    BYTE *m = find_code(k_mission, sizeof k_mission);
    static const BYTE k_count[] = { 0x83, 0xc2, 0xf6, 0x89, 0x90 };
    static const BYTE k_blast[] = { 0x8b, 0x8e, 0x78, 0xcf, 0, 0, 0x5f, 0x89, 0x81, 0x6c, 0x5b, 0, 0 };
    static const BYTE k_spread[] = { 0x8b, 0x8e, 0x78, 0xcf, 0, 0, 0xbd, 0x64, 0, 0, 0, 0x2b, 0x81, 0x6c, 0x5b, 0 };
    BYTE *c = find_code(k_count, sizeof k_count);
    /* all or nothing: people must not be faster than the countdown */
    if (m && c && c[-0x3f] == 0x6a && c[-0x3e] == 10 && c[-0x3d] == 0xff) {
        g_mission_code = (DWORD)m - 0x19 - MISSION_BEFORE;
        g_countdown = (DWORD)c - 0x37;
    }
    else mod_log("code of the missions not found");
    BYTE *b = find_code(k_blast, sizeof k_blast), *s = find_code(k_spread, sizeof k_spread);
    if (b && s && b[-6] == 0xff && s[-6] == 0xff) g_blast[0] = (DWORD)b, g_blast[1] = (DWORD)s;
    else mod_log("explosions not found");
}

/* The main loop sleeps 20 ms after each round. Sleep only for what is left of
 * the frame instead. */
static void (WINAPI *o_sleep)(DWORD);
static void WINAPI h_sleep(DWORD ms)
{
    static double due;
    if (g_fps > 0 && (DWORD)__builtin_return_address(0) == g_a->idle_sleep + 4) {
        double t = now_ms(), frame = 1000.0 / g_fps;
        due += frame;
        if (due < t - frame || due > t + frame) due = t;
        ms = max(1, (int)(due - t)); /* always give way to the game's other threads */
    }
    else if (g_mission_speed != 100 && (DWORD)__builtin_return_address(0) == g_countdown) {
        /* too short for Sleep alone at high speeds, so keep to a plan; at normal
         * speed a step really takes about 10.9 ms */
        static double next;
        double t = now_ms(), step = 1090.0 / g_mission_speed;
        next += step;
        if (next < t - 50 || next > t + step) next = t + step;
        ms = max(1, (int)(next - t));
    }
    else if (g_mission_speed != 100 && mission_code((DWORD)__builtin_return_address(0))) ms = max(1, ms * 100 / g_mission_speed);
    else if (g_speed != 100)
        for (int i = 0; i < 3; i++)
            if ((DWORD)__builtin_return_address(0) == g_naps[i]) ms = max(1, ms * 100 / g_speed);
    o_sleep(ms);
}

/* --- processor cores -----------------------------------------------------
 * The game is not safe on several cores, so cnc-ddraw (singlecpu=true) keeps
 * the whole process on one. Do that for the game's own threads only: the mod's
 * workers and the renderer may use the others. */
static HANDLE (WINAPI *o_thread)(LPSECURITY_ATTRIBUTES, SIZE_T, LPTHREAD_START_ROUTINE, LPVOID, DWORD, LPDWORD);
static HANDLE WINAPI h_thread(LPSECURITY_ATTRIBUTES a, SIZE_T n, LPTHREAD_START_ROUTINE f, LPVOID p, DWORD flags, LPDWORD id)
{
    HANDLE h = o_thread(a, n, f, p, flags | CREATE_SUSPENDED, id);
    if (h) {
        SetThreadAffinityMask(h, 1);
        if (!(flags & CREATE_SUSPENDED)) ResumeThread(h);
    }
    return h;
}

void game_free_cores(void)
{
    DWORD_PTR own, all;
    HANDLE p = GetCurrentProcess();
    if (!SetThreadAffinityMask(GetCurrentThread(), 1)) return; /* keep it safe */
    if (GetProcessAffinityMask(p, &own, &all) && own != all) SetProcessAffinityMask(p, all);
    /* changing the process mask may reset the threads */
    SetThreadAffinityMask(GetCurrentThread(), 1);
}

/* --- diagnostics --------------------------------------------------------- */
typedef int (THISCALL *render_t)(void *w, int l, int t, int r, int b);
static render_t o_render;
static int THISCALL h_render(void *w, int l, int t, int r, int b)
{
    static int pl, pr;
    if (l != pl || r != pr) mod_log("render rect %d,%d,%d,%d", l, t, r, b);
    pl = l;
    pr = r;
    g_frames++;
    BYTE *menu = *(BYTE **)g_a->menu;
    BOOL city = menu && l == *(int *)(menu + g_a->m_view);
    video_frame();
    if (city) { /* zooming changes the view */
        int *v = (int *)(menu + g_a->m_view);
        l = v[0]; t = v[1]; r = v[2]; b = v[3];
    }
    return o_render(w, l, t, r, b);
}

typedef void (THISCALL *flip_t)(void *s);
static flip_t o_flip;
static void THISCALL h_flip(void *s)
{
    g_flips++;
    o_flip(s);
}

/* The game reads videos from the disk while they play, so a busy or sleeping
 * disk makes them stutter. Let Smacker load them completely at the start. */
#define SMACKPRELOADALL 0x200
static void *(WINAPI *o_smack_open)(const char *, DWORD, DWORD);
static void *WINAPI h_smack_open(const char *name, DWORD flags, DWORD extra)
{
    double t = now_ms();
    void *s = o_smack_open(name, flags | SMACKPRELOADALL, extra);
    mod_log("video opened in %d ms", (int)(now_ms() - t));
    return s;
}

/* Videos: frames per second and the longest wait between two of them. */
static void (WINAPI *o_smack_next)(void *);
static LONG g_smack, g_smack_gap;
static void WINAPI h_smack_next(void *s)
{
    static double last;
    double t = now_ms();
    g_smack++;
    if (t - last < 2000) g_smack_gap = max(g_smack_gap, (LONG)(t - last));
    last = t;
    o_smack_next(s);
}

static DWORD WINAPI stats(void *p)
{
    (void)p;
    for (;;) {
        LONG a = g_frames, b = g_flips;
        Sleep(1000);
        mod_log("city fps %ld, flips %ld", g_frames - a, g_flips - b);
        LONG n = InterlockedExchange(&g_smack, 0), gap = InterlockedExchange(&g_smack_gap, 0);
        if (n) mod_log("video fps %ld, longest wait %ld ms", n, gap);
    }
    return 0;
}

void game_init(void)
{
    for (int i = 0; i < (int)(sizeof k_builds / sizeof *k_builds) && !g_a; i++)
        if (matches(&k_builds[i])) g_a = &k_builds[i];
    if (!g_a) { mod_log("unknown game version, nothing patched"); return; }
    mod_log("game: %s", g_a->name);

    timeBeginPeriod(1);
    g_fps = cfg_int("max_fps", 240);
    g_traffic = cfg_int("traffic_hz", 32);
    game_set_speed(cfg_int("game_speed", 100));
    find_naps();
    hook_sounds();
    hook_walk();
    hook_pause();
    o_iso_tick = (void *)patch_call(g_a->tick[0], h_iso_tick);
    patch_call(g_a->tick[1], h_iso_tick);
    patch_call(g_a->tick[2], h_iso_tick);
    o_render = (render_t)patch_call(g_a->render_call, h_render);
    o_sleep = hook_import("KERNEL32.dll", "Sleep", h_sleep);
    o_thread = hook_import("KERNEL32.dll", "CreateThread", h_thread);
    o_smack_open = hook_import("smackw32.dll", "_SmackOpen@12", h_smack_open);
    video_init();
    text_init();
    hint_init();
    intro_init();
    if (cfg_int("log", 0)) {
        o_flip = (flip_t)patch_call(g_a->flip_call, h_flip);
        o_smack_next = hook_import("smackw32.dll", "_SmackNextFrame@4", h_smack_next);
        CreateThread(NULL, 0, stats, NULL, 0, NULL);
    }
}

