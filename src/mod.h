#ifndef MOD_H
#define MOD_H
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

extern char g_dir[MAX_PATH]; /* game folder, no trailing backslash */

/* Addresses in the supported builds of Pizza.exe (see docs/NOTES.md). */
typedef struct {
    const char *name;
    DWORD render, idle_sleep, cursor_wait;
    DWORD tick[3];
    DWORD render_call, flip_call;
    DWORD set_view1, set_view2;
    DWORD tip_call[2], item_call, cursor_call, cursor_path, cursor_mode;
    DWORD screen_w, menu;               /* global variables */
    DWORD m_active, m_view, m_id;       /* offsets inside the menu manager */
    DWORD typing;                       /* global: the text field in use, or 0 */
} addr_t;
extern const addr_t *g_a;

void  mod_log(const char *fmt, ...);
int   cfg_int(const char *key, int def);
void  cfg_save(const char *key, int value);
void *hook_import(const char *dll, const char *name, void *repl);

void registry_init(void);
void game_init(void);
void game_free_cores(void);
void video_init(void);
void intro_init(void);
void intro_done(void);
void video_frame(void);

/* settings that can change while the game runs */
void video_set_zoom(int percent);
void video_set_cursor(int percent);
void video_set_scroll(int speed);
void video_set_smooth(int on);
void game_set_fps(int fps);
void game_set_traffic(int hz);
void game_set_speed(int percent);
int  game_speed(void);      /* 0 = cannot be changed */
void game_set_mission_speed(int percent);
int  game_mission_speed(void);
BOOL video_in_mission(void);
void video_refresh(void);   /* draw everything anew */
BYTE *find_code(const void *what, int n);

/* sharp text */
void text_init(void);
void text_set(int on);
void text_surfaces(const void *a, const void *b);
void text_lift(WORD *s, int pitch, int w, int h, BOOL tip);
void text_draw(DWORD *d, int pitch, int w, int h, BOOL tip, BOOL (*place)(int *x, int *y));

/* full hints */
void hint_init(void);
void hint_set(int on);
void hint_paper(WORD *s, int pitch, int w, int h);

BOOL panel_is_open(void);
BOOL panel_message(UINT m, WPARAM wp, int x, int y);
void panel_draw(DWORD *d, int pitch, int w, int h);

/* the buttons for the game speed, in output pixels */
#define SPEED_W 168
#define SPEED_H 32
void speed_draw(DWORD *d, int pitch, int x, int y, BOOL shown);
BOOL speed_message(UINT m, WPARAM wp, int x, int y);

/* 16-bit colour to 32-bit */
#define RGB32(c) ((DWORD)(((c) & 0xf800) << 8 | ((c) & 0xe000) << 3 | ((c) & 0x7e0) << 5 | ((c) & 0x600) >> 1 \
                        | ((c) & 0x1f) << 3 | ((c) & 0x1c) >> 2))
/* a picture that is cleaned up and doubled; only changed rows are redone */
typedef struct {
    int w, h, stride, room, version;
    DWORD *src, *row, *out;     /* original, cleaned up, doubled */
    BYTE *changed;              /* rows of src and of row */
} layer_t;
void layer_update(layer_t *l, const WORD *s, int pitch, int w, int h, BOOL city, BOOL twice);
#define layer_row(l, y) ((l)->row + (y) * (l)->stride + 8)
#define layer_out(l, y) ((l)->out + (y) * (l)->stride * 2)
void run_parallel(void (*job)(int part, int parts));

DWORD call_target(DWORD site);
DWORD patch_call(DWORD site, void *repl);
void patch_mem(DWORD addr, const void *src, int n);
void *detour(DWORD at, int n, void *repl);
#endif


