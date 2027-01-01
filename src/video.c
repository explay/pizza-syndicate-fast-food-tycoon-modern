/* Widescreen compositor.
 *
 * The game keeps drawing its 800x600 interface at the left of an oversized
 * surface. The city view is redirected to a hidden area on the right of that
 * surface, where it can be as large as we like. On every flip the final picture
 * is assembled as: left panel | wide city view | right panel. Screens without
 * a city view are centred. Mouse coordinates are mapped the same way.
 *
 * The final picture has OS times the resolution of the interface. The city is
 * scaled separately, so zooming out shows more of it without losing detail. */
#include "mod.h"
#include <math.h>
#include <mmsystem.h>
#include <ddraw.h>
#include <stdio.h>
#include <stdlib.h>

#define THISCALL __attribute__((thiscall))
#define UI_W 800
#define H 600
/* city view inside the original interface */
#define HL 85
#define HT 67
#define HR 625
#define HB 523
#define VH (HB - HT)
#define OS 2                /* output pixels per interface pixel */
#define MAXW 1600           /* widest supported interface */
#define PAD 64              /* spare room around the relocated view */
#define VX (UI_W + PAD)
#define TIP 400             /* scratch strip where tooltips are drawn */
#define KEY 0x0020          /* "nothing drawn here"; almost black */
#define CUR 320             /* size of the scratch squares for the cursor ... */
#define ITEM 600            /* ... and for a dragged item, such as a pizza topping */
#define ITEM_AT 160         /* the pointer in it: items hang by their top left corner */
#define CUT_TOP 330         /* column where the top bar is widened */
#define CUT_RIM 560         /* ... and the rim above the icon panel */
#define HP 537              /* top row of the icon panel in the bottom bar */
#define GAPS 6
#define CLOCK 340           /* the icon panel is between the clock ... */
#define PANEL_END 762       /* ... and the help button */

/* The icon panel is widened between its seven icons. A lit icon is larger than
 * a plain one and overlaps the gaps, so it is drawn separately on top. */
static const int k_gap[GAPS] = { 410, 470, 530, 592, 650, 694 };
static const int k_lit[GAPS + 1][2] = { /* extent of the lit icons */
    { 344, 423 }, { 404, 480 }, { 465, 538 }, { 523, 604 }, { 582, 659 }, { 644, 703 }, { 681, 762 }
};
static BOOL g_lit[GAPS + 1];
static WORD g_idle[H - HB][UI_W]; /* the bottom bar without any lit icon */
static int g_idle_menu = -1;      /* the screen it was taken from */
/* The bar before the pointer lit a second icon. What has changed since then is
 * that icon, even where it covers its neighbour. */
static WORD g_base[H - HB][UI_W];
static int g_base_menu = -1, g_base_lit;
static BOOL g_hot[GAPS + 1];      /* icons lit after g_base was taken */

static int g_extra;         /* additional width, 0 = 4:3 */
static int g_out, g_gw, g_sw, g_vw; /* interface, game, surface, view width */
static int g_gh;            /* game surface height */

/* Zoom steps in half output pixels per city pixel; all of them scale evenly. */
static const int k_zoom[] = { 2, 3, 4, 6, 8 };
#define ZOOMS 5
static int g_zoom_want = 2; /* what the player chose */
static int g_zoom_now = 2;  /* what is shown; small maps cannot be zoomed out */
static int g_zoom = 2;      /* the same for the graphics in use, see "detail" */
#define ZS k_zoom[g_zoom]
static volatile LONG g_wheel; /* zoom steps not handled yet */
static int g_cursor_pct = 100;
static int g_scroll_speed;  /* arrow keys, interface pixels per second */
static BOOL g_tip;
static int g_rekey;         /* clear the hole for this many frames */
static int g_hole = HB;     /* its bottom; popups may sit below */
static RECT g_popup;        /* popups drawn over the city so far */

/* The first magnifier shows the city on the whole screen, with one button that
 * moves into the corner. The game still draws parts of its hidden interface;
 * only the button and popups in the middle are used. A click on a house opens
 * a panel on the right, which leaves the rest of the screen to the city. */
static enum { NORMAL, FULL, SIDE, MISSION } g_full; /* MISSION: like SIDE, above the bottom bar */
#define X0 (g_full ? 0 : HL)
#define Y0 (g_full ? 0 : HT)
#define VIEW_W (g_full == FULL ? g_out : g_full ? HR + g_extra : g_vw)
#define VIEW_H (g_full == MISSION ? HB : g_full ? H : VH)
#define U0 (g_full ? 0 : HL)            /* interface columns above the view */
#define U1 (g_full == FULL ? UI_W : HR)
#define CORNER(x, y) (g_full == FULL && (x) >= CX && (y) >= CY)
#define CX 700
#define CY 530
#define PANEL(x) (g_full >= SIDE && (x) >= HR)
#define LOW(y) (g_full == MISSION && (y) >= HB)
#define CUT_LOW 745         /* where the bottom bar of a mission is widened */
#define SHOWN(x, y) (CORNER(x, y) || PANEL(x) || LOW(y) || (g_full == MISSION ? (x) >= ML && (y) >= MT && (y) < MB : \
    ((x) >= HL && (x) < HR && (y) >= HT && (y) < HB)))
#define ML 15               /* the view of a mission inside its frame */
#define MT 15
#define MR 626
#define MB 522
static int g_tip_dx, g_tip_dy;
static BOOL g_city, g_was_city;
static BOOL g_bar;           /* a screen without the city, but with the bottom bar */
static int g_cur_x, g_cur_y; /* pointer in game coordinates */
static int g_out_x, g_out_y; /* and in the final picture */
static BOOL g_pass;          /* the game has drawn cursor or tooltip, not shown yet */
static BOOL g_cur_on, g_item_on; /* ... and which of them */
static CRITICAL_SECTION g_cs;
static BYTE g_mask[H][UI_W]; /* interface pixels lying on top of the view, and where they are shown */
enum { MIDDLE = 1, LEFT, RIGHT };
#define SHIFT(m) ((m) == LEFT ? 0 : (m) == RIGHT ? g_extra : g_extra / 2)
static BYTE g_covered[H];    /* does the row have any? */
static WORD g_ui[H][MAXW];   /* the picture without the city */

typedef IDirectDrawSurface S;
static S *g_front, *g_back, *g_rfront, *g_rback;

static HRESULT (WINAPI *o_ddcreate)(GUID *, IDirectDraw **, IUnknown *);
static HRESULT (WINAPI *o_setmode)(IDirectDraw *, DWORD, DWORD, DWORD);
static HRESULT (WINAPI *o_create)(IDirectDraw *, DDSURFACEDESC *, S **, IUnknown *);
static HRESULT (WINAPI *o_flip)(S *, S *, DWORD);
static HRESULT (WINAPI *o_attached)(S *, DDSCAPS *, S **);
static HRESULT (WINAPI *o_blt)(S *, RECT *, S *, RECT *, DWORD, DDBLTFX *);
static HRESULT (WINAPI *o_bltfast)(S *, DWORD, DWORD, S *, RECT *, DWORD);
static HRESULT (WINAPI *o_lock)(S *, RECT *, DDSURFACEDESC *, DWORD, HANDLE);
static HRESULT (WINAPI *o_unlock)(S *, void *);
static ATOM (WINAPI *o_register)(const WNDCLASSA *);
static BOOL (WINAPI *o_setcursor)(int, int);
static WNDPROC o_wndproc;
static BOOL g_test;
static void ui_to_screen(int *px, int y);
static HWND volatile g_wnd;

static WORD *lock(S *s, int *pitch)
{
    DDSURFACEDESC d;
    memset(&d, 0, sizeof d);
    d.dwSize = sizeof d;
    if (FAILED(o_lock(s, NULL, &d, DDLOCK_WAIT, NULL))) return NULL;
    *pitch = d.lPitch / 2;
    return d.lpSurface;
}

/* The real screen is 32-bit, the game's own surfaces stay 16-bit. */
static DWORD *lock32(S *s, int *pitch)
{
    DWORD *p = (DWORD *)lock(s, pitch);
    *pitch /= 2;
    return p;
}

static void fill(WORD *p, int pitch, int x0, int y0, int x1, int y1)
{
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++) p[y * pitch + x] = KEY;
}

/* Is the game showing the relocated city view right now? */
static BOOL city_active(void)
{
    BYTE *menu = *(BYTE **)g_a->menu;
    return menu && *(int *)(menu + g_a->m_active) && *(int *)(menu + g_a->m_view) >= VX;
}

#define FADE 6
/* a * (n - t) / n + b * t / n */
static WORD mix(WORD a, WORD b, int t, int n)
{
    int r = ((a >> 11) * (n - t) + (b >> 11) * t + n / 2) / n;
    int g = ((a >> 5 & 63) * (n - t) + (b >> 5 & 63) * t + n / 2) / n;
    int l = ((a & 31) * (n - t) + (b & 31) * t + n / 2) / n;
    return (WORD)(r << 11 | g << 5 | l);
}

/* One row of a horizontal bar, widened by mirroring a plain stretch of it. */
static void bar(WORD *d, const WORD *s, int cut, int n)
{
    memcpy(d, s, cut * 2);
    /* stretch the tile slightly so that a whole number of them fits */
    int tiles = max(1, (g_extra + n) / (2 * n));
    for (int i = 0; i < g_extra; i++) {
        int k = i * tiles * 2 * n / g_extra % (2 * n);
        d[cut + i] = s[cut - 1 - (k < n ? k : 2 * n - 1 - k)];
    }
    memcpy(d + cut + g_extra, s + cut, (UI_W - cut) * 2);
}

/* How far the piece of the icon panel after gap i is moved. */
static int shift_after(int i)
{
    return i < 0 ? 0 : g_extra * (i + 1) / GAPS & ~1;
}

static int gap_end(int i)
{
    return k_gap[i] + shift_after(i);
}

static int chroma(WORD c)
{
    return abs((c >> 11) - (c & 31)) + abs((c >> 11) - (c >> 6 & 31));
}

static int g_odd;           /* pictures in a row with another bar */
/* How many places between the icons look like the normal bottom bar? s is its
 * first row. The bar of a mission has none. */
static int bar_gaps(const WORD *s, int sp)
{
    int same = 0;
    for (int i = 0; i < GAPS; i++) {
        int n = 0;
        for (int y = HP + 8 - HB; y < H - 8 - HB; y++) n += !memcmp(s + y * sp + k_gap[i] - 1, g_idle[y] + k_gap[i] - 1, 4);
        same += n > (H - HP - 16) * 3 / 4;
    }
    return same;
}

/* Find the lit icons; plain ones are grey. Without any, remember the bar. */
static void find_lit(const WORD *s, int sp)
{
    int total = 0, lit = 0, menu = *(int *)(*(BYTE **)g_a->menu + g_a->m_id);
    for (int i = 0; i <= GAPS; i++) {
        int n = 0, mid = (k_lit[i][0] + k_lit[i][1]) / 2;
        for (int y = HP + 8; y < H - 10; y += 2)
            for (int x = mid - 14; x < mid + 14; x += 2) n += chroma(s[y * sp + x]) > 8;
        g_lit[i] = n > 20;
        total += n;
        lit += g_lit[i];
    }
    /* on a screen without an icon of its own, the lit one is under the pointer */
    if (!lit || (lit == 1 && !(g_base_menu == menu && g_base_lit < 0))) {
        for (int y = HB; y < H; y++) memcpy(g_base[y - HB], s + y * sp, UI_W * 2);
        g_base_menu = menu;
        g_base_lit = -1;
        for (int i = 0; i <= GAPS; i++) if (g_lit[i]) g_base_lit = i;
    }
    BOOL known = g_base_menu == menu && (g_base_lit < 0 || g_lit[g_base_lit]);
    for (int i = 0; i <= GAPS; i++) g_hot[i] = known && g_lit[i] && i != g_base_lit;
    if (total || !g_city) return;
    /* the last picture of a mission or the first of a city can be a mix */
    if (g_idle_menu >= 0 && bar_gaps(s + HB * sp, sp) < GAPS / 2) {
        if (++g_odd < 20) return;
    }
    g_odd = 0;
    for (int y = HB; y < H; y++) memcpy(g_idle[y - HB], s + y * sp, UI_W * 2);
    g_idle_menu = menu;
}

/* Is a only a shadow on b? */
static BOOL shade(WORD a, WORD b)
{
    return a >> 11 <= b >> 11 && (a >> 5 & 63) <= (b >> 5 & 63) && (a & 31) <= (b & 31);
}

static int light_of(WORD c)
{
    return max(max(c >> 11, c >> 6 & 31), c & 31);
}

/* What a shadow or a glow that is s on old looks like on d instead. */
static WORD moved(WORD s, WORD old, WORD d)
{
    int r = 0;
    BOOL dark = shade(s, old);
    int a = light_of(s) - light_of(old), n = max(1, 28 - light_of(old));
    a = max(0, min(n, a)); /* strength of the glow, a / n */
    for (int i = 0; i < 3; i++) {
        static const int at[3] = { 11, 5, 0 }, top[3] = { 31, 63, 31 };
        int p = s >> at[i] & top[i], q = old >> at[i] & top[i], b = d >> at[i] & top[i];
        int v = dark ? (q ? b * p / q : b) : p + (b - q) * (n - a) / n;
        r |= max(0, min(top[i], v)) << at[i];
    }
    return (WORD)r;
}

/* Draw icon i in its place: all that differs between the rows s and old. Its
 * edges lie on the neighbours there, but not here. */
static void one_icon(WORD *d, const WORD *s, const WORD *old, int i, int a, int b, BOOL top)
{
    int l = i ? k_gap[i - 1] : 0, r = i < GAPS ? k_gap[i] : UI_W, to = shift_after(i - 1);
#define SOLID(x) (s[x] != old[x] && !shade(s[x], old[x]))
    for (int x = max(CLOCK, a); x < b; x++) {
        BOOL out = x < l || x >= r;
        /* the black outline, even where the neighbour is just as dark */
        if (out && g_hot[i] && !(s[x] & 0xe71c) && (SOLID(x - 1) || SOLID(x + 1) || SOLID(x - 2) || SOLID(x + 2))) d[x + to] = s[x];
        else if (s[x] == old[x]) continue;
        else if (shade(s[x], old[x])) {
            if (top || (out && (!g_hot[i] || x < l - 5 || x >= r + 5))) continue;
            d[x + to] = out ? moved(s[x], old[x], d[x + to]) : s[x];
        }
        else d[x + to] = out && !g_hot[i] ? moved(s[x], old[x], d[x + to]) : s[x];
    }
#undef SOLID
}

/* Draw the lit icons: first the one of this screen, as it was before the
 * pointer lit another, then that one. */
static void lit_icons(WORD *d, const WORD *s, const WORD *idle, int count, int y)
{
    const WORD *base = g_base[y - HB];
    BOOL hot = FALSE, top = y < HP + 6; /* some screens cast a shadow on the top rows */
    for (int i = 0; i <= GAPS; i++) hot |= g_hot[i];
    for (int pass = 0; pass < 2; pass++)
        for (int i = 0; i < count; i++) {
            if (!g_lit[i] || g_hot[i] != pass) continue;
            int a = k_lit[i][0], b = k_lit[i][1];
            if (i && g_lit[i - 1] && g_hot[i - 1] == pass) a = k_gap[i - 1];
            if (i < GAPS && g_lit[i + 1] && g_hot[i + 1] == pass) b = k_gap[i];
            if (pass) one_icon(d, s, base, i, a, b, FALSE);
            else one_icon(d, hot ? base : s, idle, i, a, b, top);
        }
}

static int by_value(const void *a, const void *b)
{
    return *(const WORD *)a - *(const WORD *)b;
}

/* The plain panel texture in this row. Its columns alternate; the median of
 * the samples between the icons ignores the shadows they cast. */
static void panel_texture(WORD *t, const WORD *s)
{
    for (int k = 0; k < 4; k++) {
        WORD v[GAPS * 4];
        int n = 0;
        for (int i = 0; i < GAPS; i++)
            for (int x = k_gap[i] - 8; x < k_gap[i] + 8; x++)
                if ((x & 3) == k) v[n++] = s[x];
        qsort(v, n, sizeof *v, by_value);
        t[k] = v[n / 2];
    }
}

/* Bottom bar: icons keep their size and are spread over the whole width. */
static void bottom_bar(WORD *d, const WORD *s, int y)
{
    BOOL have = g_idle_menu >= 0;
    const WORD *idle = have ? g_idle[y - HB] : s;
    WORD t[UI_W], tex[4];
    memcpy(t, s, sizeof t);
    if (y < HP) {
        /* the rim above the panel; only the tips of lit icons reach into it.
         * The last two icons are next to the side panel, which varies. */
        int menu = *(int *)(*(BYTE **)g_a->menu + g_a->m_id);
        int count = menu == g_idle_menu ? GAPS : GAPS - 1;
        for (int i = 0; i < count; i++)
            if (g_lit[i]) memcpy(t + k_lit[i][0] - 4, idle + k_lit[i][0] - 4, (k_lit[i][1] - k_lit[i][0] + 8) * 2);
        bar(d, t, CUT_RIM, 40);
        if (have) lit_icons(d, s, idle, count, y);
        return;
    }
    memcpy(t + CLOCK, idle + CLOCK, (PANEL_END - CLOCK) * 2);
    panel_texture(tex, t);
    for (int i = 0; i < GAPS; i++) /* icon shadows fade out towards the gaps */
        for (int k = 0; k < FADE; k++) {
            int l = k_gap[i] - 1 - k, q = k_gap[i] + k;
            t[l] = mix(tex[l & 3], t[l], k + 1, FADE + 1);
            t[q] = mix(tex[q & 3], t[q], k + 1, FADE + 1);
        }
    int from = 0, to = 0;
    for (int i = 0; i < GAPS; i++) {
        memcpy(d + to, t + from, (k_gap[i] - from) * 2);
        for (int x = to + k_gap[i] - from; x < gap_end(i); x++) d[x] = tex[x & 3];
        from = k_gap[i];
        to = gap_end(i);
    }
    memcpy(d + to, t + from, (UI_W - from) * 2);
    if (have) lit_icons(d, s, idle, GAPS + 1, y);
}

/* --- windows over the bar --------------------------------------------------
 * The news and the help hang down over the bottom bar. The wide bar is drawn
 * without them, from what it was like before, and they are laid on top in the
 * middle of the screen. */
static const WORD *g_raw;   /* the interface with its text */
static int g_raw_pitch;
static WORD g_snap[H - HB][UI_W]; /* the bar before the window opened, with text */
static BOOL g_snap_ok;
static WORD g_book[H - HB][UI_W]; /* the window */
static BYTE g_book_mask[H - HB][UI_W];
static BOOL g_book_on;
static int g_book_at;         /* how far it is moved to the right */
static BOOL g_hanging;        /* it is only a list, see lift_popup */
#define ON_BOOK(x, y) (g_book_on && (y) >= HB && (y) < H && (x) >= 0 && (x) < UI_W && g_book_mask[(y) - HB][x])
static BOOL g_news_covered; /* also the line with the news */

/* Does something cover the bar? Look at the left, where the money is. */
static BOOL bar_covered(const WORD *s, int sp)
{
    int n = 0;
    for (int y = HP + 3; y < HP + 23; y++)
        for (int x = 60; x < 200; x++) n += s[y * sp + x] != g_idle[y - HB][x];
    return n > 400;
}

static void keep_bar(const WORD *s, int sp)
{
    if (g_idle_menu < 0 || bar_covered(s, sp)) return;
    /* the news at the left lights up under the pointer */
    if (g_snap_ok && g_cur_x < CLOCK && g_cur_y >= HB - 10) return;
    for (int i = 0; i <= GAPS; i++) if (g_hot[i]) return;
    for (int y = HB; y < H; y++) memcpy(g_snap[y - HB], g_raw + y * g_raw_pitch, UI_W * 2);
    g_snap_ok = TRUE;
}

/* Is there something else than before? Only shadows reach the line with the
 * news, which changes and lights up by itself, or the help covers all of it. */
static BOOL differs(int x, int y)
{
    WORD v = g_raw[y * g_raw_pitch + x];
    return v != g_snap[y - HB][x] && (g_news_covered || x > 262 || y < 564 || light_of(v) < 4);
}

/* Take such a window off the bar. */
static void lift_book(WORD *s, int sp)
{
    static DWORD opened;
    int same = 0, all = 0;
    BOOL was = g_book_on && !g_hanging; /* the help unrolls and starts like a list */
    g_book_on = g_hanging = FALSE;
    if (!g_extra || g_idle_menu < 0 || !g_snap_ok || !bar_covered(s, sp)) return;
    /* the face at the left stays free; otherwise it is another screen */
    for (int y = HP + 3; y < HP + 25; y++)
        for (int x = 2; x < 50; x++, all++) same += g_raw[y * g_raw_pitch + x] == g_snap[y - HB][x];
    if (same < all * 3 / 4) return;
    g_book_on = TRUE;
    g_book_at = g_extra / 2;
    if (!was) opened = GetTickCount();
    BOOL fresh = GetTickCount() - opened < 500;
    if (fresh) memset(g_book_mask, 0, sizeof g_book_mask);
    int paper = 0;
    for (int x = 150; x < 260; x++) {
        WORD v = g_raw[568 * g_raw_pitch + x];
        paper += v != g_snap[568 - HB][x] && (v >> 11) > 12 && (v & 31) > 12;
    }
    g_news_covered = paper > 80;
    for (int x = 0; x < UI_W; x++) {
        /* it hangs down from above; later only its buttons change, but the
         * clock and the money go on */
        if (!fresh && x < CLOCK + 5) continue;
        int end = HB;
        for (int y = HB; y < H && y < end + 7; y++)
            if (differs(x, y)) end = y + 1;
        for (int y = HB; y < end; y++) g_book_mask[y - HB][x] = 1;
    }
    /* and everything that is joined to it, such as its shadow */
    static short todo[(H - HB) * UI_W][2];
    int n = 0;
    for (int y = HB; fresh && y < H; y++)
        for (int x = 0; x < UI_W; x++)
            if (g_book_mask[y - HB][x]) todo[n][0] = x, todo[n++][1] = y;
    while (n) {
        int cx = todo[--n][0], cy = todo[n][1];
        for (int y = max(HB, cy - 2); y <= min(H - 1, cy + 2); y++)
            for (int x = max(0, cx - 2); x <= min(UI_W - 1, cx + 2); x++)
                if (!g_book_mask[y - HB][x] && differs(x, y)) {
                    g_book_mask[y - HB][x] = 1;
                    todo[n][0] = x, todo[n++][1] = y;
                }
    }
    /* the black shadow on the black lantern looks like no change */
    for (int x = 176; fresh && x < 216; x++)
        for (int y = HB; y <= 538 - (x - 176) / 6; y++) g_book_mask[y - HB][x] = 1;
    for (int y = HB; y < H; y++)
        for (int x = 0; x < UI_W; x++)
            if (g_book_mask[y - HB][x]) {
                g_book[y - HB][x] = s[y * sp + x];
                s[y * sp + x] = g_snap[y - HB][x];
            }
}

#define LOW_UP 6
static WORD g_low[H - HB + LOW_UP][UI_W]; /* the bar and the rows above it, before a popup */
static int g_low_menu = -1;
static BOOL g_low_city, g_low_ok;

static void low_snap(void)
{
    for (int y = HB - LOW_UP; y < H; y++)
        memcpy(g_low[y - HB + LOW_UP], g_raw + y * g_raw_pitch, UI_W * 2);
}

/* Changed since the snapshot. In the city hole a popup is what is not KEY. */
static BOOL low_diff(int x, int y)
{
    if (g_city && y < HB && x >= HL && x < HR) return g_raw[y * g_raw_pitch + x] != KEY;
    return g_raw[y * g_raw_pitch + x] != g_low[y - HB + LOW_UP][x];
}

/* Take any popup hanging over the bar off it, like lift_book does for the
 * news and the help. */
static void lift_popup(WORD *s, int sp)
{
    BYTE *menu = g_a->menu ? *(BYTE **)g_a->menu : NULL;
    if (!g_extra || !menu || (g_city && g_full != NORMAL) || g_idle_menu < 0) {
        g_low_ok = FALSE;
        return;
    }
    if (g_book_on) return;
    static DWORD since;
    int id = *(int *)(menu + g_a->m_id);
    if (!g_low_ok || id != g_low_menu || g_city != g_low_city) {
        low_snap();
        g_low_menu = id;
        g_low_city = g_city;
        g_low_ok = TRUE;
        since = GetTickCount();
        return;
    }
    if (GetTickCount() - since < 300) { /* still a mix of both screens */
        low_snap();
        return;
    }
    int n = 0, wide = 0;
    for (int x = 0; x < UI_W; x++) {
        n += low_diff(x, HB);
        for (int y = HB; y < H; y++) if (low_diff(x, y)) { wide++; break; }
    }
    /* another screen: a popup leaves part of the bar alone, and it cannot
     * bring back a bar that was not there, as after a mission */
    if (n > 560 || wide > 700 || (!bar_gaps(g_low[LOW_UP], UI_W) && bar_gaps(g_raw + HB * g_raw_pitch, g_raw_pitch))) {
        low_snap();
        return;
    }
    BYTE seed[UI_W];
    memset(seed, 0, sizeof seed);
    for (int x = 0; x < UI_W; x++) {
        if (!low_diff(x, HB) || !low_diff(x, HB + 1)) continue;
        int a = 0;
        for (int y = HB - LOW_UP; y < HB; y++) a += low_diff(x, y);
        seed[x] = a >= LOW_UP - 2;
    }
    int runs[32][2], nr = 0, l = -1, r = -1;
    for (int x = 0; x < UI_W; x++) {
        if (seed[x]) { if (l < 0) l = x; r = x; }
        else if (l >= 0 && x - r > 3) {
            if (r - l + 1 >= 24 && nr < 32) runs[nr][0] = l, runs[nr++][1] = r;
            l = -1;
        }
    }
    if (l >= 0 && r - l + 1 >= 24 && nr < 32) runs[nr][0] = l, runs[nr++][1] = r;
    if (!nr) {
        low_snap();
        return;
    }
    memset(g_book_mask, 0, sizeof g_book_mask);
    static short todo[(H - HB) * UI_W][4];
    int tn = 0;
    for (int i = 0; i < nr; i++) {
        int xl = max(0, runs[i][0] - 12), xr = min(UI_W - 1, runs[i][1] + 12);
        for (int x = runs[i][0]; x <= runs[i][1]; x++)
            if (seed[x])
                for (int y = HB; y <= HB + 1; y++)
                    if (!g_book_mask[y - HB][x]) {
                        g_book_mask[y - HB][x] = 1;
                        todo[tn][0] = x, todo[tn][1] = y, todo[tn][2] = xl, todo[tn][3] = xr, tn++;
                    }
    }
    while (tn) {
        int cx = todo[tn - 1][0], cy = todo[tn - 1][1], xl = todo[tn - 1][2], xr = todo[tn - 1][3];
        tn--;
        for (int y = max(HB, cy - 2); y <= min(H - 1, cy + 2); y++)
            for (int x = max(xl, cx - 2); x <= min(xr, cx + 2); x++)
                if (!g_book_mask[y - HB][x] && low_diff(x, y)) {
                    g_book_mask[y - HB][x] = 1;
                    todo[tn][0] = x, todo[tn][1] = y, todo[tn][2] = xl, todo[tn][3] = xr, tn++;
                }
    }
    /* an icon that went out, or a bar that came back, is no popup */
    int changed = 0, plain = 0;
    for (int y = HB; y < H; y++)
        for (int x = 0; x < UI_W; x++)
            if (g_book_mask[y - HB][x]) changed++, plain += g_raw[y * g_raw_pitch + x] == g_idle[y - HB][x];
    if (plain > changed / 2) {
        low_snap();
        return;
    }
    /* close holes: black on black looks like no change */
    for (int i = 0; i < nr; i++) {
        int xl = max(0, runs[i][0] - 12), xr = min(UI_W - 1, runs[i][1] + 12), w = runs[i][1] - runs[i][0] + 1;
        for (int y = HB; y < H; y++) {
            int first = -1, gap = -1;
            for (int x = xl; x <= xr; x++) {
                if (g_book_mask[y - HB][x]) {
                    if (first < 0) first = x;
                    else if (gap >= 0 && x - gap <= w)
                        for (int q = gap; q < x; q++) g_book_mask[y - HB][q] = 1;
                    gap = -1;
                } else if (first >= 0 && gap < 0) gap = x;
            }
        }
        for (int x = xl; x <= xr; x++) {
            int b = -1;
            for (int y = H - 1; y >= HB; y--)
                if (g_book_mask[y - HB][x]) { b = y; break; }
            for (int y = HB; b >= 0 && y <= b; y++) g_book_mask[y - HB][x] = 1;
        }
    }
    BOOL any = FALSE;
    for (int y = HB; y < H && !any; y++)
        for (int x = 0; x < UI_W; x++) any |= g_book_mask[y - HB][x] != 0;
    if (any) {
        g_book_on = g_hanging = g_news_covered = TRUE;
        int w = 0;
        for (int i = 1; i < nr; i++) if (runs[i][1] - runs[i][0] > runs[w][1] - runs[w][0]) w = i;
        g_book_at = !g_city ? g_extra / 2 : runs[w][1] >= HR ? g_extra : runs[w][0] < HL ? 0 : -1;
        for (int y = HB; y < H; y++)
            for (int x = 0; x < UI_W; x++)
                if (g_book_mask[y - HB][x]) {
                    g_book[y - HB][x] = s[y * sp + x];
                    s[y * sp + x] = g_low[y - HB + LOW_UP][x];
                }
    }
    for (int y = HB - LOW_UP; y < H; y++) {
        WORD *dst = g_low[y - HB + LOW_UP];
        const WORD *src = g_raw + y * g_raw_pitch;
        for (int x = 0; x < UI_W; x++) {
            if (y >= HB) { if (!g_book_mask[y - HB][x]) dst[x] = src[x]; }
            else {
                BOOL in = FALSE;
                for (int i = 0; i < nr; i++) in |= x >= runs[i][0] && x <= runs[i][1];
                if (!in) dst[x] = src[x];
            }
        }
    }
}

/* Does this screen have the bottom bar? Look at the panel between the icons.
 * The icon of the screen and the one under the pointer are lit, and each covers
 * two of the six places. Needs find_lit. */
static BOOL has_bar(const WORD *s, int sp)
{
    static int last;
    int same = 0, covered = 0, menu = *(int *)(*(BYTE **)g_a->menu + g_a->m_id);
    BOOL had = g_bar && menu == last;
    last = menu;
    if (g_idle_menu < 0 || !g_extra) return FALSE;
    for (int i = 0; i < GAPS; i++) {
        int n = 0;
        for (int y = HP + 8; y < H - 8; y++) n += !memcmp(s + y * sp + k_gap[i] - 1, g_idle[y - HB] + k_gap[i] - 1, 4);
        if (n > (H - HP - 16) * 3 / 4) same++;
        else covered += g_lit[i] || g_lit[i + 1];
    }
    /* while the glow fades in or out, stay with what it was */
    return same >= GAPS / 2 || (same && (had || same + covered == GAPS));
}

/* The bottom bar of a screen that is 4:3 above it. */
static void menu_bar(WORD *d, const WORD *s, int y)
{
    int l = 0, r = -1;
    if (y >= HP) { bottom_bar(d, s, y); return; }
    /* The rim is plain, but other screens reach into it. Take its colour from
     * the city screen, and only the money, the date and the city from here. */
    WORD v[160];
    memcpy(v, g_idle[y - HB] + 380, sizeof v);
    qsort(v, 160, sizeof *v, by_value);
    for (int x = 0; x < g_out; x++) d[x] = v[80];
    if (y > HB + 2) memcpy(d, s, 166 * 2);
    memcpy(d + 178, y >= HB + 2 ? s + 178 : g_idle[y - HB] + 178, (CLOCK + 5 - 178) * 2);
    if (y >= HP - 7) /* the tip of the icon under the pointer */
        for (int i = 0; i <= GAPS; i++)
            for (int x = k_lit[i][0]; g_hot[i] && x < k_lit[i][1]; x++)
                if (s[x] != g_base[y - HB][x]) d[x + shift_after(i - 1)] = s[x];
    /* the green buttons in the corner hang over it */
    for (int x = 650; x < UI_W; x++) {
        int a = s[x] >> 11, g = s[x] >> 6 & 31, b = s[x] & 31;
        if (g > a + 3 && g > b + 1) { if (r < 0) l = x; r = x; }
        if (r >= 0 && (x - r > 24 || x == UI_W - 1)) {
            l = max(0, l - 1);
            memcpy(d + g_extra / 2 + l, s + l, (min(UI_W, r + 2) - l) * 2);
            r = -1;
        }
    }
}

/* The areas next to a 4:3 screen: its own colours, blurred until no shapes are
 * left, darker and paler, with a soft shadow along the screen. Drawn straight
 * into the final picture, as 16-bit colour would show steps. */
#define WX 32
#define WY 24
static int g_wash[WY][WX][3];
static void wash_update(const WORD *s, int sp)
{
    static int t[WY][WX][3];
    int h = g_bar ? HB - 5 : H;
    for (int y = 0; y < WY; y++)
        for (int x = 0; x < WX; x++) {
            int c[3] = { 0 };
            for (int j = 2; j < 25; j += 5)
                for (int i = 2; i < 25; i += 5) {
                    WORD v = s[(y * 25 + j) * h / H * sp + x * 25 + i];
                    c[0] += v >> 11; c[1] += v >> 6; c[2] += v & 31;
                    c[1] -= v >> 11 << 5;
                }
            for (int k = 0; k < 3; k++) g_wash[y][x][k] = c[k] * 255 * 256 / (31 * 25);
        }
#define AT(v, n) max(0, min((n) - 1, v))
    for (int pass = 0; pass < 3; pass++) {
        for (int y = 0; y < WY; y++)
            for (int x = 0; x < WX; x++)
                for (int k = 0; k < 3; k++) {
                    int n = 0;
                    for (int i = -2; i <= 2; i++) n += g_wash[y][AT(x + i, WX)][k];
                    t[y][x][k] = n / 5;
                }
        for (int y = 0; y < WY; y++)
            for (int x = 0; x < WX; x++)
                for (int k = 0; k < 3; k++) {
                    int n = 0;
                    for (int i = -2; i <= 2; i++) n += t[AT(y + i, WY)][x][k];
                    g_wash[y][x][k] = n / 5;
                }
    }
#undef AT
    for (int y = 0; y < WY; y++)
        for (int x = 0; x < WX; x++) {
            int *c = g_wash[y][x], grey = (c[0] + c[1] + c[2]) / 3;
            for (int k = 0; k < 3; k++) c[k] = grey + (c[k] - grey) * 6 / 10;
        }
}

/* One row of both areas; half is their width in output pixels. */
static void wash_row(DWORD *d, int y, int half)
{
    static const int k_dither[4][4] = { {0,8,2,10}, {12,4,14,6}, {3,11,1,9}, {15,7,13,5} };
    static int light[MAXW * OS], known;
    int full = g_out * OS, v = max(0, min((WY - 1) * 256 - 1, (y * 2 + 1) * WY * 128 / (H * OS) - 128)), line[WX + 1][3];
    if (known != half) {
        known = half;
        for (int i = 0; i < half; i++) { /* i = distance from the screen */
            double q = (double)i / half, shadow = 1 - .65 * exp(-i / (14.0 * OS));
            light[i] = (int)(256 * .44 * shadow * (1 - .45 * q * q));
        }
    }
    for (int x = 0; x <= WX; x++)
        for (int k = 0; k < 3; k++) {
            const int (*c)[WX][3] = (const int (*)[WX][3])g_wash + (v >> 8);
            int u = min(x, WX - 1);
            line[x][k] = (c[0][u][k] * (256 - (v & 255)) + c[1][u][k] * (v & 255)) >> 8;
        }
    for (int side = 0; side < 2; side++)
        for (int i = 0; i < half; i++) {
            int x = side ? full - half + i : half - 1 - i;
            int u = max(0, min(WX * 256 - 257, (x * 2 + 1) * WX * 128 / full - 128)), f = u & 255, c[3];
            const int (*p)[3] = (const int (*)[3])line + (u >> 8);
            for (int k = 0; k < 3; k++)
                c[k] = (((p[0][k] * (256 - f) + p[1][k] * f) >> 8) * light[i] / 256 + k_dither[y & 3][x & 3] * 16) >> 8;
            d[x] = min(255, c[0]) << 16 | min(255, c[1]) << 8 | min(255, c[2]);
        }
}

static const WORD *g_src;
static int g_src_pitch;

/* Popups are shown in the middle of the city. But the arrows of the tutorial
 * reach over from the panels next to it, and the cook on the left talks in a
 * bubble that is as wide as the original view: they stay where they belong. */
static void anchor_from(int x0, int side)
{
    static short todo[VH * (HR - HL)][2];
    int n = 0, count = 0, blue = 0, l = x0, r = x0;
    for (int y = HT; y < HB - 1; y++) /* the last row can belong to the bar */
        if (g_mask[y][x0] == MIDDLE) g_mask[y][x0] = side, todo[n][0] = x0, todo[n++][1] = y;
    while (count < n) {
        int x = todo[count][0], y = todo[count++][1];
        WORD c = g_src[y * g_src_pitch + x];
        blue += (c & 31) > (c >> 11) + 5;
        l = min(l, x); r = max(r, x);
        for (int i = 0; i < 4; i++) {
            int u = x + (i == 0) - (i == 1), v = y + (i == 2) - (i == 3);
            if (u < HL || u >= HR || v < HT || v >= HB - 1 || g_mask[v][u] != MIDDLE) continue;
            g_mask[v][u] = side;
            todo[n][0] = u, todo[n++][1] = v;
        }
    }
    /* a list that was opened on the panel goes on there */
    int rows = 0, same = 0, next = side == LEFT ? HL - 1 : HR;
    for (int y = HT; y < HB - 1; y++)
        if (g_mask[y][x0] == side) rows++, same += g_src[y * g_src_pitch + x0] == g_src[y * g_src_pitch + next];
    if (rows > 10 && same > rows / 2) return;
    if (r - l < 100 || (side == LEFT && blue > n / 2 && n > 20000)) return;
    while (n--) g_mask[todo[n][1]][todo[n][0]] = MIDDLE;
}

static void compose_city(int part, int parts)
{
    int sp = g_src_pitch;
    for (int y = H * part / parts; y < H * (part + 1) / parts; y++) {
        WORD *d = g_ui[y];
        const WORD *s = g_src + y * sp;
        if (LOW(y)) bar(d, s, CUT_LOW, 16);
        else if (g_full) {
            g_covered[y] = 0;
            if (g_full >= SIDE) memcpy(d + HR + g_extra, s + HR, (UI_W - HR) * 2);
            for (int x = 0; x < U1; x++) {
                g_mask[y][x] = s[x] == KEY || !SHOWN(x, y) ? 0 : CORNER(x, y) ? RIGHT : MIDDLE;
                if (g_mask[y][x]) g_covered[y] = 1;
            }
        }
        else if (y < HT) bar(d, s, CUT_TOP, 40);
        else if (y >= HB) bottom_bar(d, s, y);
        else {
            memcpy(d, s, HL * 2);
            g_covered[y] = 0;
            memcpy(d + HR + g_extra, s + HR, (UI_W - HR) * 2);
            for (int x = HL; x < HR; x++) {
                g_mask[y][x] = s[x] != KEY ? MIDDLE : 0;
                if (s[x] != KEY) g_covered[y] = 1;
            }
        }
    }
}

static void compose(WORD *d, int dp, WORD *s, int sp)
{
    int half = g_extra / 2;
    if (!g_city) {
        lift_book(s, sp);
        lift_popup(s, sp);
        find_lit(s, sp);
        g_bar = has_bar(s, sp);
        if (g_bar && !g_book_on) keep_bar(s, sp);
        if (g_book_on && !g_bar) { /* put it back */
            for (int y = HB; y < H; y++)
                for (int x = 0; x < UI_W; x++)
                    if (g_book_mask[y - HB][x]) s[y * sp + x] = g_book[y - HB][x];
            g_book_on = FALSE;
        }
        if (g_extra) wash_update(s, sp);
        for (int y = 0; y < H; y++, d += dp, s += sp)
            if (g_bar && y >= HB) {
                menu_bar(d, s, y);
                for (int x = 0; g_book_on && x < UI_W; x++)
                    if (g_book_mask[y - HB][x]) d[half + x] = g_book[y - HB][x];
            }
            else {
                memset(d, 0, half * 2);
                memcpy(d + half, s, UI_W * 2);
                memset(d + half + UI_W, 0, (g_out - half - UI_W) * 2);
            }
        return;
    }
    static BOOL at_clock;
    BOOL had = g_hanging;
    g_bar = g_book_on = g_hanging = FALSE;
    if (!g_full) {
        lift_popup(s, sp);
        find_lit(s, sp);
        if (!g_book_on) keep_bar(s, sp);
    }
    g_src = s;
    g_src_pitch = sp;
    run_parallel(compose_city);
    if (!g_full && g_extra) {
        anchor_from(HL, LEFT);
        anchor_from(HR - 1, RIGHT);
        for (int x = HL; x < HR; x++) /* the last row goes with the one above */
            if (g_mask[HB - 1][x] && g_mask[HB - 2][x]) g_mask[HB - 1][x] = g_mask[HB - 2][x];
    }
    /* the list of the clock opens above it and not in the middle */
    if (g_hanging && !had) at_clock = g_book_at < 0 && g_cur_y >= HB && g_cur_x < CLOCK + 5;
    if (g_hanging && at_clock) {
        int l = UI_W, r = 0;
        for (int x = 0; x < UI_W; x++) if (g_book_mask[0][x]) l = min(l, x), r = x;
        for (int y = HT; y < HB; y++)
            for (int x = max(HL, l - 12); x < min(HR, r + 13); x++)
                if (g_mask[y][x]) g_mask[y][x] = LEFT;
        g_book_at = 0;
    }
    if (g_book_on) {
        if (g_book_at < 0) { /* inside the view: below its upper part */
            g_book_at = half;
            for (int x = HL; x < HR; x++)
                if (g_book_mask[0][x] && g_mask[HB - 2][x]) { g_book_at = SHIFT(g_mask[HB - 2][x]); break; }
        }
        for (int y = HB; y < H; y++)
            for (int x = 0; x < UI_W; x++)
                if (g_book_mask[y - HB][x]) g_ui[y][g_book_at + x] = g_book[y - HB][x];
    }
}

/* Average of two pixels. */
static inline DWORD avg(DWORD a, DWORD b)
{
    return (a & b) + (((a ^ b) & 0xfefefe) >> 1);
}

static layer_t g_lui, g_lcity, g_ltip;

/* One row of the city, scaled horizontally to n output pixels; zs / 2 is the
 * scale. */
static void city_row(DWORD *d, const DWORD *s, int n, int zs)
{
    if (zs == 2) memcpy(d, s, n * 4);
    else if (zs == 3)
        for (int i = 0, x = 0; x < n; i += 2, x += 3) {
            d[x] = s[i];
            d[x + 1] = avg(s[i], s[i + 1]);
            d[x + 2] = s[i + 1];
        }
    else
        for (int i = 0, x = 0; x < n; i++, x += 2) d[x] = d[x + 1] = s[i];
}

static DWORD *g_dst;
static int g_dst_pitch;

/* Put the interface and the city together, for a part of the rows. */
static void assemble(int part, int parts)
{
    DWORD a[MAXW * OS + 8], b[MAXW * OS + 8];
    int w = VIEW_W * OS, half = g_extra / 2, have = -1;
    /* the city was doubled already, except when zoomed out */
    int big = ZS >= 4, zs = big ? ZS / 2 : ZS;
    int rows = big ? g_lcity.h * 2 : g_lcity.h;
#define CITY(y) (big ? layer_out(&g_lcity, min(y, rows - 1)) : layer_row(&g_lcity, min(y, rows - 1)))
    for (int y = H * OS * part / parts; y < H * OS * (part + 1) / parts; y++) {
        DWORD *d = g_dst + y * g_dst_pitch;
        const DWORD *u = layer_out(&g_lui, y);
        if (!g_city || y < Y0 * OS || y >= (Y0 + VIEW_H) * OS) {
            memcpy(d, u, g_out * OS * 4);
            if (!g_city && g_extra && (!g_bar || y < HB * OS)) wash_row(d, y, half * OS);
            continue;
        }
        memcpy(d, u, X0 * OS * 4);
        memcpy(d + X0 * OS + w, u + X0 * OS + w, (g_out * OS - X0 * OS - w) * 4);
        int j = y - Y0 * OS;
        if (zs == 2) memcpy(d + X0 * OS, CITY(j), w * 4);
        else {
            /* rows that show the same city line are only scaled once */
            int id = zs == 3 ? j : j / 2;
            if (id != have) {
                have = id;
                if (zs == 4) city_row(a, CITY(id), w, zs);
                else {
                    int c = j / 3 * 2 + (j % 3 == 2);
                    city_row(a, CITY(c), w, zs);
                    if (j % 3 == 1) {
                        city_row(b, CITY(c + 1), w, zs);
                        for (int x = 0; x < w; x++) a[x] = avg(a[x], b[x]);
                    }
                }
            }
            memcpy(d + X0 * OS, a, w * 4);
        }
        if (g_covered[y / OS])
            for (int x = U0; x < U1; x++)
                if (g_mask[y / OS][x]) {
                    int to = (x + SHIFT(g_mask[y / OS][x])) * 2;
                    d[to] = u[to]; d[to + 1] = u[to + 1];
                }
    }
#undef CITY
}

/* With log=1: average time of each stage in microseconds, once a second. */
#define STAGES 9
static LONGLONG g_time[STAGES], g_mark;
static void stage(int i)
{
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    if (g_mark) g_time[i] += t.QuadPart - g_mark;
    g_mark = t.QuadPart;
}

static void stage_log(void)
{
    static int n;
    static DWORD last;
    LARGE_INTEGER f;
    char s[200];
    int k = 0;
    n++;
    if (GetTickCount() - last < 1000) return;
    QueryPerformanceFrequency(&f);
    for (int i = 0; i < STAGES; i++) {
        k += snprintf(s + k, sizeof s - k, " %d", (int)(g_time[i] * 1000000 / f.QuadPart / n));
        g_time[i] = 0;
    }
    mod_log("%d frames; us game lock swap compose ui city assemble sprites flip:%s", n, s);
    n = 0;
    last = GetTickCount();
}

/* The interface, enlarged, with the city in the hole. */
static void enlarge(DWORD *d, int dp, const WORD *s, int sp)
{
    if (g_city) /* leave only popups in the hole, the rest is old */
        for (int y = Y0; y < Y0 + VIEW_H; y++) {
            static WORD row[MAXW];
            WORD *u = g_ui[y];
            if (g_covered[y]) {
                memset(row, 0, sizeof row);
                for (int x = U0; x < U1; x++)
                    if (g_mask[y][x]) row[x + SHIFT(g_mask[y][x])] = g_src[y * g_src_pitch + x];
                memcpy(u + X0, row + X0, VIEW_W * 2);
            } else memset(u + X0, 0, VIEW_W * 2);
        }
    layer_update(&g_lui, g_ui[0], MAXW, g_out, H, FALSE, TRUE);
    stage(4);
    if (g_city) {
        int w = VIEW_W * OS * 2, h = VIEW_H * OS * 2;
        layer_update(&g_lcity, s + HT * sp + VX, sp, (w + ZS - 1) / ZS, (h + ZS - 1) / ZS, TRUE, ZS >= 4);
    }
    stage(5);
    g_dst = d;
    g_dst_pitch = dp;
    run_parallel(assemble);
}

static int g_tip_x, g_tip_y; /* where the tooltip is in the final picture */
static BOOL place_tip(int *x, int *y)
{
    *x = g_tip_x + *x * OS;
    *y = g_tip_y + *y * OS;
    return TRUE;
}

/* Tooltips are placed relative to the cursor, so they can cross panel borders.
 * The game draws them into the scratch strip; paste them in one piece. */
static void compose_tip(DWORD *d, int dp, const WORD *s, int sp)
{
    static WORD plain[H][TIP];
    int w = 0, h = 0, x, y;
    s += g_gw;
    for (int j = 0; j < H; j++) memcpy(plain[j], s + j * sp, sizeof plain[j]);
    s = plain[0];
    sp = TIP;
    for (int j = 0; j < H; j++)
        for (int i = TIP - 1; i >= 0; i--)
            if (s[j * sp + i] != KEY) { w = max(w, i + 1); h = j + 1; break; }
    if (!w) return;
    text_lift(plain[0], TIP, w, h, TRUE);
    hint_paper(plain[0], TIP, w, h);
    layer_update(&g_ltip, s, sp, w, h, FALSE, TRUE);
    x = max(0, min((g_out - w) * OS, g_out_x + g_tip_dx * OS));
    y = g_out_y + g_tip_dy * OS;
    if (y + h * OS > H * OS) y = g_out_y - (h + 4) * OS;
    y = max(0, y);
    for (int j = 0; j < h * OS && y + j < H * OS; j++) {
        const DWORD *c = layer_out(&g_ltip, j);
        for (int i = 0; i < w * OS; i++)
            if (s[j / OS * sp + i / OS] != KEY) d[(y + j) * dp + x + i] = c[i];
    }
    g_tip_x = x;
    g_tip_y = y;
    text_draw(d, dp, g_out * OS, H * OS, TRUE, place_tip);
}

/* Paste the cursor or the dragged item, scaled by pct / 100 output pixels.
 * It was drawn on black and on white, which tells both its colour and how much
 * of the background shows through. */
static void compose_sprite(DWORD *d, int dp, const WORD *b, int bp, int size, int c, int pct)
{
    int l = size, t = size, r = 0, e = 0;
    for (int y = 0; y < size; y++) {
        const DWORD *p = (const DWORD *)(b + y * bp);
        DWORD any = 0;
        for (int x = 0; x < size / 2; x++) any |= p[x] | ~p[size / 2 + x];
        if (!any) continue; /* most rows are empty */
        for (int x = 0; x < size; x++)
            if (b[y * bp + x] || b[y * bp + size + x] != 0xffff) {
                l = min(l, x); r = max(r, x);
                t = min(t, y); e = max(e, y);
            }
    }
    if (l > r) return;
    int x0 = g_out_x + (l - 1 - c) * pct / 100, x1 = g_out_x + (r + 2 - c) * pct / 100;
    int y0 = g_out_y + (t - 1 - c) * pct / 100, y1 = g_out_y + (e + 2 - c) * pct / 100;
    x0 = max(0, x0); x1 = min(g_out * OS - 1, x1);
    y0 = max(0, y0); y1 = min(H * OS - 1, y1);
    for (int y = y0; y <= y1; y++) {
        /* source position of the pixel centre in 1/256, relative to pixel centres;
         * blend only where an output pixel straddles two source pixels */
        int v = ((y - g_out_y) * 2 + 1) * 12800 / pct + c * 256 - 128, sy = v >> 8;
        int fy = max(0, min(256, ((v & 255) - 128) * max(100, pct) / 100 + 128));
        if (sy < 0 || sy >= size - 1) continue;
        for (int x = x0; x <= x1; x++) {
            int u = ((x - g_out_x) * 2 + 1) * 12800 / pct + c * 256 - 128, sx = u >> 8;
            int fx = max(0, min(256, ((u & 255) - 128) * max(100, pct) / 100 + 128));
            if (sx < 0 || sx >= size - 1) continue;
            const WORD *p = b + sy * bp + sx;
            int f[4] = { (256 - fx) * (256 - fy), fx * (256 - fy), (256 - fx) * fy, fx * fy };
            const WORD *q[4] = { p, p + 1, p + bp, p + bp + 1 };
            int k[3] = { 0 }, w[3] = { 0 };
            for (int i = 0; i < 4; i++) {
                if (!f[i]) continue;
                DWORD m = RGB32(q[i][0]), n = RGB32(q[i][size]);
                k[0] += (m >> 16) * f[i]; k[1] += (m >> 8 & 255) * f[i]; k[2] += (m & 255) * f[i];
                w[0] += (n >> 16) * f[i]; w[1] += (n >> 8 & 255) * f[i]; w[2] += (n & 255) * f[i];
            }
            DWORD *o = d + y * dp + x;
            int bg[3] = { *o >> 16 & 255, *o >> 8 & 255, *o & 255 };
            for (int i = 0; i < 3; i++) {
                k[i] = (k[i] + bg[i] * (max(0, w[i] - k[i]) / 255) + 32768) >> 16;
                k[i] = min(k[i], 255);
            }
            *o = k[0] << 16 | k[1] << 8 | k[2];
        }
    }
}

static void dump(const void *s, int pitch, int w, int h, int bytes, const char *name)
{
    char p[MAX_PATH + 32];
    BITMAPFILEHEADER f = { 0x4d42, 0, 0, 0, 14 + 40 + 12 };
    BITMAPINFOHEADER b = { 40, w, -h, 1, bytes * 8, BI_BITFIELDS, 0, 0, 0, 0, 0 };
    DWORD masks[2][3] = { { 0xf800, 0x7e0, 0x1f }, { 0xff0000, 0xff00, 0xff } };
    snprintf(p, sizeof p, "%s\\%s", g_dir, name);
    FILE *o = fopen(p, "wb");
    if (!o) return;
    fwrite(&f, 14, 1, o); fwrite(&b, 40, 1, o); fwrite(masks[bytes == 4], 12, 1, o);
    for (int y = 0; y < h; y++)
        fwrite((const BYTE *)s + y * pitch * bytes, (w * bytes + 3) & ~3, 1, o);
    fclose(o);
}

/* Where a spot of the interface is in the final picture. */
static BOOL place_text(int *x, int *y)
{
    if (g_city && g_full && !SHOWN(*x, *y)) return FALSE;
    BOOL news = g_book_on && !g_news_covered && *x < 262 && *y >= 560;
    BOOL below = (!g_city ? g_bar : !g_full) && *y >= HB && (news || !ON_BOOK(*x, *y));
    if (!news) ui_to_screen(x, *y);
    if (below && ON_BOOK(*x - g_book_at + 4, *y + 6)) return FALSE; /* hidden by the window */
    *x *= OS;
    *y *= OS;
    return TRUE;
}

static WORD *g_sb, *g_sf;
static int g_sbp, g_sfp;
static void swap_rows(int part, int parts)
{
    WORD row[MAXW * OS + PAD];
    int vw = (VIEW_W * OS * 2 / ZS + 2) * 2, vh = HT + VIEW_H * OS * 2 / ZS + 2;
    for (int y = g_gh * part / parts; y < g_gh * (part + 1) / parts; y++) {
        WORD *p = g_sb + y * g_sbp, *q = g_sf + y * g_sfp;
        if (y < H) {
            memcpy(row, p, UI_W * 2); memcpy(p, q, UI_W * 2); memcpy(q, row, UI_W * 2);
        }
        if (g_city && y >= HT && y < vh) {
            p += VX; q += VX;
            memcpy(row, p, vw); memcpy(p, q, vw); memcpy(q, row, vw);
        }
    }
}

static WORD g_plain[H][UI_W]; /* the interface without its text */

/* The buttons for the game speed are on the rim of the bottom bar, next to the
 * clock. Is it there, and is nothing lying on it? s: the interface */
#define SPEED_X (CLOCK + 12)
#define SPEED_Y (HB + 1)
static BOOL speed_fits(const WORD *s, int p)
{
    int w = SPEED_W / OS, y = SPEED_Y + 6;
    if (g_city ? g_full && g_full != MISSION : !g_bar) return FALSE;
    for (int x = SPEED_X; x <= SPEED_X + w; x += w / 6) {
        if (ON_BOOK(x - g_book_at, y)) return FALSE;
        if (!g_city || ON_BOOK(x, y)) continue;
        WORD c = s[y * p + x];
        if (light_of(c) > 15 || light_of(c) - min(min(c >> 11, c >> 6 & 31), c & 31) > 3) return FALSE;
    }
    return TRUE;
}

/* "Refresh screen" in the settings: forget everything that was remembered from
 * earlier pictures. Only the plain bar is kept until the city shows it again,
 * as the other screens cannot be widened without it. */
static volatile LONG g_refresh;
void video_refresh(void) { InterlockedExchange(&g_refresh, 1); }

static void forget(void)
{
    g_low_ok = g_snap_ok = g_book_on = g_hanging = g_news_covered = g_bar = FALSE;
    g_base_menu = -1;
    g_odd = 20;
    memset(g_mask, 0, sizeof g_mask);
    memset(g_ui, 0, sizeof g_ui);
    g_lui.w = g_lcity.w = g_ltip.w = 0;
    if (g_city && g_full == NORMAL && IsRectEmpty(&g_popup)) g_rekey = 4; /* leftovers over the city */
    mod_log("screen refreshed");
}

static void present(BOOL swap)
{
    stage(0);
    int bp, fp, rp;
    WORD *b, *f;
    DWORD *r;
    EnterCriticalSection(&g_cs);
    g_city = city_active();
    if (InterlockedExchange(&g_refresh, 0)) forget();
    b = lock(g_back, &bp);
    f = lock(g_front, &fp);
    r = lock32(g_rback, &rp);
    stage(1);
    if (b && f && r) {
        if (swap) {
            /* the interface and the part of the view in use */
            g_sb = b; g_sf = f; g_sbp = bp; g_sfp = fp;
            run_parallel(swap_rows);
        }
        stage(2);
        for (int y = 0; y < H; y++) memcpy(g_plain[y], f + y * fp, UI_W * 2);
        text_lift(g_plain[0], UI_W, UI_W, H, FALSE);
        g_raw = f;
        g_raw_pitch = fp;
        compose(g_ui[0], MAXW, g_plain[0], UI_W);
        stage(3);
        enlarge(r, rp, f, fp);
        text_draw(r, rp, g_out * OS, H * OS, FALSE, place_text);
        stage(6);
        speed_draw(r, rp, SPEED_X * OS, SPEED_Y * OS, speed_fits(f, fp));
        panel_draw(r, rp, g_out * OS, H * OS);
        /* The strips keep their content until the game draws them again. */
        static BOOL on_front, tip, cur, item;
        BYTE *menu = *(BYTE **)g_a->menu;
        if (g_pass || swap) {
            tip = g_pass && g_tip;
            cur = g_pass && g_cur_on;
            item = g_pass && g_item_on;
            on_front = !swap;
            g_pass = FALSE;
        }
        const WORD *strips = on_front ? f : b;
        int pitch = on_front ? fp : bp;
        if (menu) { /* the game hides the pointer, but not the item, above a pizza */
            const WORD *c = strips + g_gw + TIP;
            BOOL over = g_city && g_cur_x >= UI_W; /* items fit the city's scale */
            if (item) compose_sprite(r, rp, c + 2 * CUR, pitch, ITEM, ITEM_AT, over ? ZS * 50 : OS * 100);
            if (cur && *(int *)(menu + 0x18a74)) compose_sprite(r, rp, c, pitch, CUR, CUR / 2, OS * g_cursor_pct);
        }
        if (menu && tip && !panel_is_open() && *(int *)(menu + 0x18a68)) compose_tip(r, rp, strips, pitch);
        if (cfg_int("dump", 0)) {
            static DWORD last;
            if (GetTickCount() - last > 1500) {
                last = GetTickCount();
                dump(f, fp, g_sw, g_gh, 2, "dump-game.bmp");
                dump(r, rp, g_out * OS, H * OS, 4, "dump-out.bmp");
            }
        }
    }
    stage(7);
    if (r) o_unlock(g_rback, NULL);
    if (f) o_unlock(g_front, NULL);
    if (b) o_unlock(g_back, NULL);
    LeaveCriticalSection(&g_cs);
    o_flip(g_rfront, NULL, DDFLIP_WAIT);
    intro_done();
    stage(8);
    stage_log();
}

/* --- DirectDraw hooks ---------------------------------------------------- */
static HRESULT WINAPI h_flip(S *s, S *t, DWORD f)
{
    if (s != g_front) return o_flip(s, t, f);
    present(TRUE);
    return DD_OK;
}

static HRESULT WINAPI h_attached(S *s, DDSCAPS *c, S **out)
{
    if (s != g_front) return o_attached(s, c, out);
    *out = g_back;
    IDirectDrawSurface_AddRef(g_back);
    return DD_OK;
}

static HRESULT WINAPI h_blt(S *s, RECT *dr, S *src, RECT *sr, DWORD f, DDBLTFX *fx)
{
    HRESULT r = o_blt(s, dr, src, sr, f, fx);
    if (s == g_front && g_front) present(FALSE);
    return r;
}

static HRESULT WINAPI h_bltfast(S *s, DWORD x, DWORD y, S *src, RECT *sr, DWORD f)
{
    HRESULT r = o_bltfast(s, x, y, src, sr, f);
    if (s == g_front && g_front) present(FALSE);
    return r;
}

static HRESULT WINAPI h_unlock(S *s, void *p)
{
    HRESULT r = o_unlock(s, p);
    if (s == g_front && g_front) present(FALSE);
    return r;
}

static void *swap_slot(void *obj, int slot, void *repl)
{
    void **v = *(void ***)obj + slot, *old = *v;
    if (old != repl) patch_mem((DWORD)v, &repl, 4);
    return old;
}

static HRESULT WINAPI h_create(IDirectDraw *dd, DDSURFACEDESC *d, S **out, IUnknown *u)
{
    DDSURFACEDESC o;
    DDSCAPS back = { DDSCAPS_BACKBUFFER };
    static const DDPIXELFORMAT rgb565 = { sizeof(DDPIXELFORMAT), DDPF_RGB, 0, { 16 }, { 0xf800 }, { 0x7e0 }, { 0x1f }, { 0 } };
    HRESULT r;
    if (!(d->ddsCaps.dwCaps & (DDSCAPS_PRIMARYSURFACE | DDSCAPS_ZBUFFER)) && !(d->dwFlags & DDSD_PIXELFORMAT)
        && d->dwSize == sizeof o) {
        /* the game expects surfaces in the format of a 16-bit screen */
        o = *d;
        o.dwFlags |= DDSD_PIXELFORMAT;
        o.ddpfPixelFormat = rgb565;
        r = o_create(dd, &o, out, u);
    } else r = o_create(dd, d, out, u);
    int p;
    WORD *px;
    if (FAILED(r) || !(d->ddsCaps.dwCaps & DDSCAPS_PRIMARYSURFACE) || g_front) return r;

    g_rfront = *out;
    if (FAILED(IDirectDrawSurface_GetAttachedSurface(g_rfront, &back, &g_rback))) return r;
    memset(&o, 0, sizeof o);
    o.dwSize = sizeof o;
    o.dwFlags = DDSD_CAPS | DDSD_WIDTH | DDSD_HEIGHT | DDSD_PIXELFORMAT;
    o.ddpfPixelFormat = rgb565;
    o.ddsCaps.dwCaps = DDSCAPS_OFFSCREENPLAIN;
    o.dwWidth = g_sw;
    o.dwHeight = g_gh;
    S *f = NULL, *b = NULL;
    if (FAILED(o_create(dd, &o, &f, NULL)) || FAILED(o_create(dd, &o, &b, NULL))) {
        mod_log("cannot create the wide surfaces");
        return r;
    }
    o_flip = swap_slot(f, 11, h_flip);
    o_attached = swap_slot(f, 12, h_attached);
    o_blt = swap_slot(f, 5, h_blt);
    o_bltfast = swap_slot(f, 7, h_bltfast);
    o_lock = (*(void ***)f)[25];
    o_unlock = swap_slot(f, 32, h_unlock);
    const void *mem[2] = { NULL, NULL };
    if ((mem[0] = px = lock(f, &p))) { fill(px, p, UI_W, 0, g_sw, g_gh); o_unlock(f, NULL); }
    if ((mem[1] = px = lock(b, &p))) { fill(px, p, UI_W, 0, g_sw, g_gh); o_unlock(b, NULL); }
    text_surfaces(mem[0], mem[1]);
    g_back = b;
    g_front = f;
    *out = f;
    mod_log("output %dx%d, game surface %dx%d", g_out * OS, H * OS, g_sw, g_gh);
    return r;
}

static HRESULT WINAPI h_setmode(IDirectDraw *dd, DWORD w, DWORD h, DWORD bpp)
{
    mod_log("SetDisplayMode %lux%lux%lu", w, h, bpp);
    return o_setmode(dd, g_out * OS, H * OS, 32);
}

static HRESULT WINAPI h_ddcreate(GUID *g, IDirectDraw **out, IUnknown *u)
{
    HRESULT r = o_ddcreate(g, out, u);
    game_free_cores();
    if (SUCCEEDED(r)) {
        o_setmode = swap_slot(*out, 21, h_setmode);
        o_create = swap_slot(*out, 6, h_create);
    }
    return r;
}

/* the wide part of a menu screen, see menu_bar */
#define ON_BAR(x, y) (g_bar && (y) >= HB && ((y) >= HP || (x) < CLOCK))

/* --- mouse --------------------------------------------------------------- */
/* a popup that belongs to the right panel but reaches over the city */
#define ON_RIGHT(x, y) ((x) >= HL + g_extra && (x) < HR + g_extra && g_mask[y][(x) - g_extra] == RIGHT)
static void ui_to_game(int *px, int y)
{
    int x = *px, half = g_extra / 2;
    if ((!g_city || !g_full) && ON_BOOK(x - g_book_at, y)) { *px = x - g_book_at; return; }
    if (g_city && LOW(y)) x = x < CUT_LOW ? x : x < CUT_LOW + g_extra ? CUT_LOW : x - g_extra;
    else if (g_city && g_full) x = CORNER(x - g_extra, y) || PANEL(x - g_extra) ? x - g_extra : min(U1 - 1, x - half);
    else if (!g_city && ON_BAR(x, y) && y < HP) return;
    else if (!g_city && !ON_BAR(x, y)) x -= half;
    if (g_full && g_city) x = max(0, min(UI_W - 1, x));
    else if (!g_city && !ON_BAR(*px, y)) x = max(0, min(UI_W - 1, x));
    else if (y < HT || (y >= HB && y < HP)) {
        int cut = y < HT ? CUT_TOP : CUT_RIM;
        x = x < cut ? x : x < cut + g_extra ? cut : x - g_extra;
    } else if (y >= HP) {
        int from = 0, to = 0, i;
        for (i = 0; i < GAPS && x >= to + k_gap[i] - from; i++) {
            from = k_gap[i];
            to = gap_end(i);
            if (x < to) { *px = from; return; }
        }
        x = x - to + from;
    } else if (x >= HR + g_extra) x -= g_extra;
    else if (x >= HL) x = x < HR && g_mask[y][x] == LEFT ? x : ON_RIGHT(x, y) ? x - g_extra : x - half;
    *px = x;
}

/* Is this interface position a spot where the city shows? */
static BOOL on_city(int x, int y)
{
    int u = x - g_extra / 2;
    if (g_city && g_full) {
        if (PANEL(x - g_extra) || LOW(y)) return FALSE;
        if (CORNER(x - g_extra, y)) return !g_mask[y][x - g_extra];
        return !(u >= 0 && u < U1 && !CORNER(u, y) && g_mask[y][u]);
    }
    if (!g_city || y < HT || y >= HB || x < HL || x >= HR + g_extra) return FALSE;
    if ((x < HR && g_mask[y][x] == LEFT) || ON_RIGHT(x, y)) return FALSE;
    return !(u >= HL && u < HR && g_mask[y][u] == MIDDLE);
}

static void to_game(int *px, int *py)
{
    int x = *px / OS, y = *py / OS;
    if (on_city(x, y)) {
        *px = VX + (*px - X0 * OS) * 2 / ZS;
        *py = HT + (*py - Y0 * OS) * 2 / ZS;
        return;
    }
    ui_to_game(&x, y);
    *px = x;
    *py = y;
}

static void ui_to_screen(int *px, int y)
{
    int x = *px;
    if (g_city && LOW(y)) x += x < CUT_LOW ? 0 : g_extra;
    else if (g_city && g_full) x += CORNER(x, y) || PANEL(x) ? g_extra : g_extra / 2;
    else if (!(g_city && g_full) && ON_BOOK(x, y)) x += g_book_at;
    else if (!g_city && !ON_BAR(x, y)) x += g_extra / 2;
    else if (g_city && y < HT) x = x < CUT_TOP ? x : x + g_extra;
    else if (y >= HP) {
        int i = 0;
        while (i < GAPS && x >= k_gap[i]) i++;
        x += shift_after(i - 1);
    } else if (y >= HB) x = x < CUT_RIM ? x : x + g_extra;
    else if (x >= HR) x += g_extra;
    else if (x >= HL) x += SHIFT(y >= HT ? g_mask[y][x] : MIDDLE);
    *px = x;
}

static void to_screen(int *px, int *py)
{
    int x = *px, y = *py;
    if (g_city && x >= UI_W) {
        *px = X0 * OS + (x - VX) * ZS / 2;
        *py = Y0 * OS + (y - HT) * ZS / 2;
        return;
    }
    ui_to_screen(&x, y);
    *px = x * OS;
    *py = y * OS;
}

/* cnc-ddraw confines the pointer only after a first click, which it swallows.
 * With several monitors the pointer wanders off, so send that click ourselves
 * each time the borderless window comes to the front. It is marked, so that we
 * can drop it if the pointer was confined already and it gets through. */
#define FAKE_CLICK 0x5a00
static DWORD WINAPI confine_pointer(void *p)
{
    int ticks = 0;
    char ini[MAX_PATH + 16], v[8];
    (void)p;
    snprintf(ini, sizeof ini, "%s\\ddraw.ini", g_dir);
    GetPrivateProfileStringA("ddraw", "fullscreen", "false", v, sizeof v, ini);
    if (lstrcmpiA(v, "true")) return 0;
    for (;; Sleep(100)) {
        HWND h = g_wnd;
        if (!h || !g_front || GetForegroundWindow() != h) { ticks = 0; continue; }
        if (ticks < 4 && ++ticks == 4)
            PostMessageA(h, WM_LBUTTONUP, FAKE_CLICK, MAKELPARAM(g_out * OS / 2, H * OS / 2));
    }
    return 0;
}

/* --- moving the city with the right or middle mouse button ---------------
 * The game puts the pointer back after every mouse message while the right
 * button is held. Moves that are already on their way are then counted twice,
 * and the picture jumps. So the game does not see these moves; the pointer
 * stands still, and is only put back when it gets near the edge. */
static int g_drag;          /* mouse key that is held (MK_...), or 0 */
static int g_drag_x, g_drag_y; /* the last position */
static BOOL g_warped;       /* old positions may still arrive */
static DWORD g_warp_time;
static BOOL g_keep_pointer; /* the game is about to move the pointer itself */
static DWORD g_sliding;     /* when the wheel moved a slider; the real pointer stays */
#define SLIDING (GetTickCount() - g_sliding < 150)
static volatile LONG g_pan_x, g_pan_y; /* output pixels, not scrolled yet */

#define MENU(o) (*(int *)(*(BYTE **)g_a->menu + (o)))
#define M_DRAG_ON (g_a->m_active + 8)   /* the right button scrolls this view */
#define M_STATE (g_a->m_active + 0x80)  /* 2 = the game is dragging the view */
#define M_INVERT 0x18a80                /* option: the city follows the hand */

static void warp(int x, int y)
{
    o_setcursor(x, y);
    g_drag_x = x;
    g_drag_y = y;
    g_warped = TRUE;
    g_warp_time = GetTickCount();
}

/* Is a message box or another window in front of the city? */
static BOOL modal(void)
{
    BYTE *a = (BYTE *)MENU(0x1d1b8), *b = (BYTE *)MENU(0x1d1b4);
    return (a && a[0x24] & 1) || (b && b[0x24] & 1);
}

/* Returns TRUE if the game should not get this message. */
static BOOL drag_message(HWND w, UINT m, WPARAM wp, int x, int y)
{
    if (g_warped && m == WM_MOUSEMOVE) { /* ignore positions from before the jump */
        if (abs(x - g_drag_x) + abs(y - g_drag_y) > 200 && GetTickCount() - g_warp_time < 100) return TRUE;
        g_warped = FALSE;
    }
    if (!g_drag) {
        int key = m == WM_RBUTTONDOWN ? MK_RBUTTON : m == WM_MBUTTONDOWN || m == WM_MBUTTONDBLCLK ? MK_MBUTTON : 0;
        if (!key || !city_active() || !on_city(x / OS, y / OS) || modal()) return FALSE;
        if (key == MK_RBUTTON && !MENU(M_DRAG_ON)) return FALSE; /* it means something else here */
        g_drag = key;
        g_drag_x = x;
        g_drag_y = y;
        return key == MK_MBUTTON;
    }
    BOOL up = m == (g_drag == MK_RBUTTON ? WM_RBUTTONUP : WM_MBUTTONUP);
    if (up || !(wp & g_drag) || !city_active()) { /* let go, maybe outside the window */
        BOOL right = g_drag == MK_RBUTTON;
        g_drag = 0;
        if (right) g_keep_pointer = MENU(M_STATE) == 2;
        warp(g_out_x, g_out_y);
        if (right && !up) o_wndproc(w, WM_RBUTTONUP, 0, MAKELPARAM(g_cur_x, g_cur_y));
        return !up || !right;
    }
    if (m != WM_MOUSEMOVE) return TRUE; /* no clicks meanwhile */
    int k = MENU(M_INVERT) ? -1 : 1;
    if (wp & MK_CONTROL) k *= 3; /* like the game */
    InterlockedExchangeAdd(&g_pan_x, (x - g_drag_x) * k);
    InterlockedExchangeAdd(&g_pan_y, (y - g_drag_y) * k);
    g_drag_x = x;
    g_drag_y = y;
    int ex = g_out * OS / 6, ey = H * OS / 6;
    if (x < ex || y < ey || x >= g_out * OS - ex || y >= H * OS - ey) warp(g_out * OS / 2, H * OS / 2);
    return TRUE;
}

void video_set_cursor(int pct) { g_cursor_pct = max(30, min(300, pct)); }
void video_set_scroll(int speed) { g_scroll_speed = max(0, speed); }

void video_set_zoom(int pct)
{
    g_zoom_want = 0;
    for (int i = 0; i < ZOOMS; i++) if (k_zoom[i] * 25 <= pct) g_zoom_want = i;
}

/* Show a change of the settings panel or the pointer; the game itself only
 * draws a new picture when something of its own changes. */
static void refresh(void)
{
    if (g_front) present(FALSE);
}

/* --- mouse wheel on lists and long texts ----------------------------------
 * The game's windows are trees of objects. A slider (type 14) is moved by
 * taking its handle with the mouse, so that is what the wheel does. The game
 * handles the three messages in one go. */
typedef struct { int x, y, y0, y1; double pos, lines; } slider_t;
#define INT(p, o) (*(int *)((p) + (o)))
#define FLT(p, o) (*(float *)((p) + (o)))

static void find_slider(BYTE *o, int dx, int dy, int depth, int mx, int my, slider_t *best, int *score)
{
    for (; o && depth < 12; o = *(BYTE **)(o + 0xc)) {
        int f = INT(o, 0x24), x = dx, y = dy;
        if (!(f & 1)) continue;
        if (f & 0x10) x += *(short *)(o + 0x44), y += *(short *)(o + 0x46);
        if (INT(o, 0x14) == 14 && INT(o, 0x13c) && !INT(o, 0x138) && FLT(o, 0xfc) > FLT(o, 0xf8)) {
            slider_t s;
            BYTE *pic = *(BYTE **)(o + 0x38);
            int px = 0, py = 0;
            if (pic && pic[4] & 4) px = *(short *)(pic + 0xa), py = *(short *)(pic + 0xc);
            s.x = (int)FLT(o, 0x104) + x + px;
            s.y0 = (int)FLT(o, 0x114) + y + py;
            s.y1 = (int)FLT(o, 0x118) + y + py;
            s.lines = FLT(o, 0xfc) - FLT(o, 0xf8);
            s.pos = (FLT(o, 0x100) - FLT(o, 0xf8)) / s.lines;
            s.y = s.y0 + (int)(s.pos * (s.y1 - s.y0) + .5);
            /* the list is left of its slider, at the same height */
            int n = abs(s.x - mx) + (mx > s.x + 20 ? 300 : 0) + (my < s.y0 - 30 || my > s.y1 + 30 ? 1000 : 0);
            if (s.y1 > s.y0 && n < *score) *best = s, *score = n;
        }
        find_slider(*(BYTE **)(o + 0x10), x, y, depth + 1, mx, my, best, score);
    }
}

/* A slider is switched off until the game has finished with the last move.
 * What the wheel does until then is kept for the next one. */
#define SCROLL_TIMER 0x5a01
static int g_notches, g_slid_from;
static BOOL slider_busy(int y)
{
    DWORD t = GetTickCount() - g_sliding;
    return g_sliding && (t < 40 || (t < 250 && y == g_slid_from));
}

/* n: notches, added to those that wait. FALSE if there is no slider. */
static BOOL wheel_slider(HWND w, int n)
{
    if (!g_a || !*(BYTE **)g_a->menu || g_cur_x >= UI_W) { g_notches = 0; return FALSE; }
    int score = 1 << 30;
    slider_t s;
    BYTE *top[3] = { (BYTE *)MENU(0x1d1b8), (BYTE *)MENU(0x1d1b4), (BYTE *)MENU(g_a->m_id - 0x20) };
    for (int i = 0; i < 3 && score == 1 << 30; i++)
        if (top[i] && top[i][0x24] & 1) find_slider(*(BYTE **)(top[i] + 0x10), 0, 0, 0, g_cur_x, g_cur_y, &s, &score);
    n = g_notches += n;
    if (score == 1 << 30 ? g_sliding && GetTickCount() - g_sliding < 1000 : slider_busy(s.y)) {
        SetTimer(w, SCROLL_TIMER, 15, NULL);
        return TRUE;
    }
    g_notches = 0;
    KillTimer(w, SCROLL_TIMER);
    if (score == 1 << 30) return FALSE;
    int len = s.y1 - s.y0, to;
    if (s.lines >= 2) { /* whole lines, up to three */
        int line = (int)(s.pos * s.lines + .5) - n * max(1, min(3, (int)(s.lines / 4)));
        to = s.y0 + (int)(max(0, min(s.lines, line)) * len / s.lines + .5);
    } else to = max(s.y0, min(s.y1, s.y - n * len / 10));
    if (to == s.y) return TRUE;
    g_sliding = GetTickCount();
    g_slid_from = s.y;
    o_wndproc(w, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(s.x, s.y));
    o_wndproc(w, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(s.x, to));
    o_wndproc(w, WM_LBUTTONUP, 0, MAKELPARAM(s.x, to));
    o_wndproc(w, WM_MOUSEMOVE, 0, MAKELPARAM(g_cur_x, g_cur_y));
    return TRUE;
}

static LRESULT CALLBACK h_wndproc(HWND w, UINT m, WPARAM wp, LPARAM lp)
{
    g_wnd = w;
    if (m == WM_LBUTTONUP && wp == FAKE_CLICK) return 0;
    /* automated tests: synthetic input that bypasses cnc-ddraw */
    if (g_test && m >= WM_APP && m < WM_APP + 0x400) m -= WM_APP;
    BOOL was_open = panel_is_open(), mouse = m >= WM_MOUSEMOVE && m <= WM_MBUTTONDBLCLK;
    int ox = (short)LOWORD(lp), oy = (short)HIWORD(lp);
    /* The game hides the Windows pointer each time the mouse moves. It does not
     * see all of the moves, so do it here, or there would be two pointers. */
    if (m == WM_MOUSEMOVE) SetCursor(NULL);
    if (m == WM_SETCURSOR && LOWORD(lp) == HTCLIENT) { SetCursor(NULL); return TRUE; }
    if (panel_message(m, wp, ox, oy) || speed_message(m, wp, ox, oy)) {
        if (mouse) {
            g_out_x = max(0, min(g_out * OS - 1, ox));
            g_out_y = max(0, min(H * OS - 1, oy));
        }
        refresh();
        return 0;
    }
    if (was_open && mouse) lp = MAKELPARAM(0, 0); /* a release; click nothing */
    else if (mouse) {
        int x = max(0, min(g_out * OS - 1, (short)LOWORD(lp)));
        int y = max(0, min(H * OS - 1, (short)HIWORD(lp)));
        if (g_a && *(BYTE **)g_a->menu) {
            BOOL dragged = g_drag != 0;
            if (m == WM_RBUTTONDBLCLK) m = WM_RBUTTONDOWN; /* a quick second drag */
            if (drag_message(w, m, wp, x, y)) return 0;
            if (dragged) x = g_out_x, y = g_out_y; /* released where it started */
        }
        g_out_x = x;
        g_out_y = y;
        to_game(&x, &y);
        g_cur_x = x;
        g_cur_y = y;
        lp = MAKELPARAM(x, y);

    }
    if (m == WM_MOUSEWHEEL) {
        int n = (short)HIWORD(wp) / WHEEL_DELTA; /* more than 1 when turned quickly */
        if (!n) n = (short)HIWORD(wp) > 0 ? 1 : -1;
        if (wp & MK_CONTROL) {
            video_set_cursor(g_cursor_pct + n * 10);
            cfg_save("cursor_size", g_cursor_pct);
            refresh();
        }
        else if (wp & (MK_LBUTTON | MK_RBUTTON) || !wheel_slider(w, n)) InterlockedExchangeAdd(&g_wheel, n);
        return 0;
    }
    if (m == WM_TIMER && wp == SCROLL_TIMER) { wheel_slider(w, 0); return 0; }
    if (m == WM_KEYDOWN && (wp == VK_ADD || wp == VK_SUBTRACT))
        InterlockedExchangeAdd(&g_wheel, wp == VK_ADD ? 1 : -1);
    /* the game goes to sleep if the mode is not the one it asked for */
    if (m == WM_DISPLAYCHANGE) wp = 16, lp = MAKELPARAM(g_gw, g_gh);
    return o_wndproc(w, m, wp, lp);
}

static ATOM WINAPI h_register(const WNDCLASSA *c)
{
    WNDCLASSA n = *c;
    o_wndproc = c->lpfnWndProc;
    n.lpfnWndProc = h_wndproc;
    CreateThread(NULL, 0, confine_pointer, NULL, 0, NULL);
    return o_register(&n);
}

static BOOL WINAPI h_setcursor(int x, int y)
{
    if (SLIDING) return TRUE;
    if (g_keep_pointer) { /* the end of a drag, see above */
        g_keep_pointer = FALSE;
        return TRUE;
    }
    /* keep the fraction of a city pixel, or slow drags would get lost */
    int fx = 0, fy = 0;
    if (g_city && x >= UI_W && g_cur_x >= UI_W) {
        int u = g_cur_x, v = g_cur_y;
        to_screen(&u, &v);
        fx = max(0, min(ZS / 2, g_out_x - u));
        fy = max(0, min(ZS / 2, g_out_y - v));
    }
    g_cur_x = x;
    g_cur_y = y;
    to_screen(&x, &y);
    x += fx;
    y += fy;
    g_out_x = x;
    g_out_y = y;
    return o_setcursor(x, y);
}

/* --- city view relocation ------------------------------------------------ */
typedef void (THISCALL *view_t)(void *w, int l, int t, int r, int b);
static view_t o_view1, o_view2;

static void clear_hole(S *t, BOOL corner)
{
    int p;
    WORD *px = lock(t, &p);
    if (!px) return;
    if (!g_full) fill(px, p, HL, HT, HR, g_hole);
    else if (g_full == SIDE) fill(px, p, 0, 0, HR, H);
    else if (g_full == MISSION) fill(px, p, ML, MT, HR, MB);
    else {
        fill(px, p, 0, 0, UI_W, CY);
        fill(px, p, 0, CY, corner ? UI_W : CX, H);
    }
    o_unlock(t, NULL);
}

/* The button in the corner is only drawn once, so keep it unless told not to. */
static void key_hole(BOOL corner)
{
    if (!g_front) return;
    EnterCriticalSection(&g_cs);
    clear_hole(g_front, corner);
    clear_hole(g_back, corner);
    LeaveCriticalSection(&g_cs);
}

static int view_w(int zoom) { return (VIEW_W * OS * 2 + k_zoom[zoom] - 1) / k_zoom[zoom]; }
static int view_h(int zoom) { return (VIEW_H * OS * 2 + k_zoom[zoom] - 1) / k_zoom[zoom]; }

void *detour(DWORD at, int n, void *repl);
static void *g_world;       /* owner of the relocated view */
static RECT g_view;         /* where the game believes the view to be */
static BOOL g_window;       /* a window was drawn over the city since it opened */

static void to_nominal(void);

/* The hidden view always has its full height; popups that make the game shrink
 * it are drawn on the interface and simply cover it. */
static void relocate(const char *who, void *w, int *l, int *t, int *r, int *b)
{
    mod_log("%s %d,%d,%d,%d", who, *l, *t, *r, *b);
    int full = *l || *t || *b != H ? NORMAL : *r == UI_W ? FULL : *r == HR ? SIDE : NORMAL;
    g_view = (RECT){ *l, *t, *r, *b };
    if (full || (*l >= HL - 1 && *l <= HL + 1 && *r >= HR - 1 && *r <= HR + 1)) {
        to_nominal();
        g_world = w;
        g_full = full;
        /* the game now repaints its background panel over the hole */
        g_hole = full ? H : max(HT, min(HB, *b));
        g_rekey = 4;
        g_window = FALSE;
        if (full) key_hole(TRUE);
        *l = VX;
        *t = HT;
        *r = VX + view_w(g_zoom);
        *b = HT + view_h(g_zoom);
    }
}

static void THISCALL h_view1(void *w, int l, int t, int r, int b)
{
    relocate("SetView1", w, &l, &t, &r, &b);
    o_view1(w, l, t, r, b);
}

static void THISCALL h_view2(void *w, int l, int t, int r, int b)
{
    relocate("SetView2", w, &l, &t, &r, &b);
    o_view2(w, l, t, r, b);
}

/* --- zoom and keyboard scrolling ----------------------------------------- */
static BYTE *(THISCALL *g_get_map)(void *world, int which);
static void (THISCALL *g_set_scroll)(void *map, int x, int y);
static int *g_scrolled;
static int g_world_view;    /* offset of the view rect in the world object */
#define MAP(o) (*(int *)(map + (o)))

#define VIEW(i) (((int *)(map + 0xcf7c))[i])
#define SCALE (*(int *)(*(BYTE **)(map + 0xcf78) + 0x5b64))

/* --- detail ----------------------------------------------------------------
 * The magnifiers show the city at 1/1, 1/2 or 1/4 of its size, each with its
 * own graphics. Enlarging the small ones looks coarse. So the most detailed
 * graphics are used that give the same picture: 1/4 at 200% is 1/1 at 50%.
 * Whenever the game sets a scale or a view itself, it finds its own scale. */
static int g_scale = 1;     /* what the game asked for */
static BYTE *g_ours;        /* the map that has a different one from us */
static void (THISCALL *o_level)(BYTE *map, int w, int h, int scale, int zero);

static int zoom_index(int k)
{
    for (int i = 0; i < ZOOMS; i++) if (k_zoom[i] == k) return i;
    return -1;
}

/* A map of a city, at one of these three scales? */
static BOOL is_city_map(BYTE *map)
{
    int w = MAP(0x84);
    return MAP(0xcf9c) == 2 && MAP(0x88) * 2 == w && (w == 64 || w == 32 || w == 16) && g_scale <= 4;
}

static void to_nominal(void)
{
    BYTE *map = g_ours;
    if (!map) return;
    g_ours = NULL;
    int old = 64 / MAP(0x84);
    double x = (MAP(0x6c) + (VIEW(2) - VIEW(0)) / 2.0) * old / g_scale;
    double y = (MAP(0x70) + (VIEW(3) - VIEW(1)) / 2.0) * old / g_scale;
    o_level(map, 64 / g_scale, 32 / g_scale, g_scale, 0);
    g_zoom = g_zoom_now;
    /* the game keeps the view in three places */
    int *view[3] = { &VIEW(0), (int *)((BYTE *)g_world + g_world_view), (int *)(*(BYTE **)g_a->menu + g_a->m_view) };
    for (int i = 0; i < 3; i++)
        if (view[i][0] == VX) view[i][2] = VX + view_w(g_zoom), view[i][3] = HT + view_h(g_zoom);
    g_set_scroll(map, max(0, (int)(x - (VIEW(2) - VIEW(0)) / 2.0)), max(0, (int)(y - (VIEW(3) - VIEW(1)) / 2.0)));
}

static void THISCALL h_level(BYTE *map, int w, int h, int scale, int zero)
{
    const BYTE *from = __builtin_return_address(0);
    /* one function copies the scale of the current map to another map */
    BOOL copy = from[0] == 0x81 && from[1] == 0xc7 && !memcmp(from + 6, "\x8d\x8e\x7c\xcf", 4);
    if (copy && g_ours) scale = g_scale, w = 64 / scale, h = 32 / scale;
    to_nominal();
    o_level(map, w, h, scale, zero);
    g_scale = max(1, scale);
}

/* The function is the same in all known builds, so it is found by its bytes. */
static void hook_level(void)
{
    BYTE *base = (BYTE *)GetModuleHandleA(NULL), *at = NULL;
    IMAGE_NT_HEADERS *nt = (void *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew);
    BYTE *p = base + nt->OptionalHeader.BaseOfCode, *end = p + nt->OptionalHeader.SizeOfCode - 0x100;
    for (; p < end && !at; p++)
        if (*p == 0x56 && !memcmp(p, "\x56\x8b\xf1\x57\x8b\x86\x78\xcf\0\0\x83\xc0\x04\x50\xff\x15", 16)
            && !memcmp(p + 0x14, "\x8b\x96\x78\xcf\0\0\x33\xc9\x8b\x7c\x24\x14\xb0\x01\x89\x8a\xa4\x5b", 18)) at = p;
    if (at) o_level = detour((DWORD)at, 10, h_level);
    else mod_log("scale function not found");
}

#define MAP_W (MAP(0x84) * MAP(0xcfa0))
#define MAP_H (MAP(0x88) / 2 * MAP(0xcfa4))

/* The inside of a building can be smaller than the view. The game crashes if it
 * has to draw more than the map, so its view is made smaller, with black around. */
static int g_pad_x, g_pad_y;
static BYTE *g_stub[2];     /* code that knows where the view begins */
static void pad_view(BYTE *map, int zoom, int *rect)
{
    int w = view_w(zoom), h = view_h(zoom);
    g_pad_x = g_full == MISSION ? max(0, (w - MAP_W) / 2) : 0;
    g_pad_y = g_full == MISSION ? max(0, (h - MAP_H) / 2) : 0;
    rect[0] = VX + g_pad_x;
    rect[1] = HT + g_pad_y;
    rect[2] = g_pad_x ? rect[0] + MAP_W : VX + w;
    rect[3] = g_pad_y ? rect[1] + MAP_H : HT + h;
    if (g_full != MISSION || !g_stub[0]) return;
    *(int *)(g_stub[0] + 2) = 0x10 - ML + rect[0];
    *(int *)(g_stub[0] + 8) = 0x10 - MT + rect[1];
    *(int *)(g_stub[1] + 2) = 0x57 - ML + rect[0];
    *(int *)(g_stub[1] + 12) = 0x40 - MT + rect[1];
    FlushInstructionCache(GetCurrentProcess(), g_stub[0], 64);
    FlushInstructionCache(GetCurrentProcess(), g_stub[1], 64);
    if (!g_pad_x && !g_pad_y) return;
    for (int i = 0; i < 2; i++) {
        S *s = i ? g_back : g_front;
        int p;
        WORD *px = s ? lock(s, &p) : NULL;
        if (!px) continue;
        for (int y = HT; y < HT + h; y++) memset(px + y * p + VX, 0, w * 2);
        o_unlock(s, NULL);
    }
}

/* Does the map fill the view at this zoom? scale: what the map has, compared to
 * what the zoom is meant for. */
static BOOL map_fits(BYTE *map, int zoom, int has, int meant)
{
    /* the inside of a building: until all of it is shown */
    if (g_full == MISSION) return zoom == ZOOMS - 1 || MAP_W > view_w(zoom + 1) || MAP_H > view_h(zoom + 1);
    return MAP(0x84) * MAP(0xcfa0) * has * k_zoom[zoom] >= VIEW_W * OS * 2 * meant
        && MAP(0x88) / 2 * MAP(0xcfa4) * has * k_zoom[zoom] >= VIEW_H * OS * 2 * meant;
}

static void scroll_to(BYTE *map, int x, int y)
{
    g_set_scroll(map, max(0, x), max(0, y));
    *g_scrolled = 1; /* updates the frame on the small map */
}

/* The map changes from scale has to scale use, and to a zoom step for it. */
static void show_zoom(BYTE *map, int zoom, int has, int use)
{
    int px = VIEW_W * OS / 2, py = VIEW_H * OS / 2, old = ZS;
    int *rect = (int *)(*(BYTE **)g_a->menu + g_a->m_view);
    /* keep the spot under the pointer in place */
    if (g_cur_x >= UI_W) px = g_out_x - X0 * OS, py = g_out_y - Y0 * OS;
    double u = (MAP(0x6c) - g_pad_x + px * 2.0 / old) * has / use, v = (MAP(0x70) - g_pad_y + py * 2.0 / old) * has / use;
    if (use != has) o_level(map, 64 / use, 32 / use, use, 0);
    g_zoom = zoom;
    int x = (int)floor(u - px * 2.0 / ZS + .5), y = (int)floor(v - py * 2.0 / ZS + .5);
    /* like the game's own function, but that one repaints the whole screen */
    pad_view(map, zoom, rect);
    if (g_full != MISSION) memcpy((BYTE *)g_world + g_world_view, rect, 16);
    memcpy(map + 0xcf7c, rect, 16);
    scroll_to(map, x + g_pad_x, y + g_pad_y);
    (*(BYTE **)(map + 0xcf78))[0x5b96] = 0; /* redraw everything, not just what moved */
    if (g_cur_x >= UI_W) {
        g_cur_x = g_out_x;
        g_cur_y = g_out_y;
        to_game(&g_cur_x, &g_cur_y);
    }
    mod_log("zoom %d%% at 1/%d for 1/%d, map %dx%d, scroll %d,%d", ZS * 25, use, g_scale, MAP(0x84) * MAP(0xcfa0),
            MAP(0x88) / 2 * MAP(0xcfa4), MAP(0x6c), MAP(0x70));
}

static BOOL g_opened;       /* a mission has just begun */

static void zoom_and_scroll(void)
{
    static DWORD last;
    static double rx, ry, qx, qy;
    int n = InterlockedExchange(&g_wheel, 0), z, dx = 0, dy = 0;
    DWORD now = timeGetTime(), dt = min(50, now - last);
    BYTE *map = g_world ? g_get_map(g_world, 0) : NULL;
    last = now;
    int px = InterlockedExchange(&g_pan_x, 0), py = InterlockedExchange(&g_pan_y, 0);
    if (!map) return;
    /* another magnifier: stay at the same place. The game tries that too, but
     * for the size of its own view. */
    static BYTE *last_map;
    static int last_scale;
    static double cx, cy;
    if (g_ours && g_ours != map) to_nominal();
    BOOL city = is_city_map(map);
    int has = city ? 64 / MAP(0x84) : 1, meant = city ? g_scale : 1;
    if (city && map == last_map && g_scale != last_scale)
        g_set_scroll(map, max(0, (int)(cx / has - view_w(g_zoom) / 2)), max(0, (int)(cy / has - view_h(g_zoom) / 2)));
    if (n) {
        g_zoom_want = max(0, min(ZOOMS - 1, g_zoom_now + n));
        while (g_zoom_want < ZOOMS - 1 && !map_fits(map, g_zoom_want, has, meant)) g_zoom_want++;
        cfg_save("zoom", k_zoom[g_zoom_want] * 25);
    }
    for (z = g_zoom_want; z < ZOOMS - 1 && !map_fits(map, z, has, meant); z++) ;
    g_zoom_now = z;
    int use = o_level ? 1 : meant, k;
    while (use < meant && (k_zoom[z] * use % meant || zoom_index(k_zoom[z] * use / meant) < 0)) use *= 2;
    k = zoom_index(k_zoom[z] * use / meant);
    int sx = MAP(0x6c), sy = MAP(0x70);
    if (k != g_zoom || use != has || g_opened) show_zoom(map, k, has, use);
    if (g_opened) /* the game put its man in the middle of a view of 540x480 */
        scroll_to(map, sx + 270 - view_w(k) / 2 + g_pad_x, sy + 240 - view_h(k) / 2 + g_pad_y);
    g_opened = FALSE;
    g_ours = use != meant ? map : NULL;

    if (px || py) { /* the city moves exactly as far as the mouse */
        qx += px * 2.0 / ZS;
        qy += py * 2.0 / ZS;
        scroll_to(map, MAP(0x6c) + (int)qx, MAP(0x70) + (int)qy);
        qx -= (int)qx;
        qy -= (int)qy;
    }

    if (g_scroll_speed && !panel_is_open() && GetForegroundWindow() == g_wnd) {
#define HELD(k) (GetAsyncKeyState(k) < 0)
        /* no letters while a name is being typed */
        BOOL wasd = !*(DWORD *)g_a->typing && !HELD(VK_CONTROL) && !HELD(VK_MENU);
        dx = (HELD(VK_RIGHT) || (wasd && HELD('D'))) - (HELD(VK_LEFT) || (wasd && HELD('A')));
        dy = (HELD(VK_DOWN) || (wasd && HELD('S'))) - (HELD(VK_UP) || (wasd && HELD('W')));
    }
    if (!dx && !dy) rx = ry = 0;
    /* the speed is per interface pixel, so it looks the same at any zoom */
    rx += dx * (double)g_scroll_speed * dt / 1000 * 4 / ZS;
    ry += dy * (double)g_scroll_speed * dt / 1000 * 4 / ZS;
    if ((int)rx || (int)ry) {
        scroll_to(map, MAP(0x6c) + (int)rx, MAP(0x70) + (int)ry);
        rx -= (int)rx;
        ry -= (int)ry;
    }
    last_map = city ? map : NULL;
    last_scale = g_scale;
    cx = (MAP(0x6c) + view_w(g_zoom) / 2.0) * use;
    cy = (MAP(0x70) + view_h(g_zoom) / 2.0) * use;
}

typedef void (THISCALL *sprite_t)(void *s, void *surface, int x, int y);
static sprite_t o_sprite;

/* Two scratch squares, a black and a white one. */
static void wipe_pair(WORD *px, int p, int size)
{
    for (int i = 0; i < size; i++, px += p) {
        memset(px, 0, size * 2);
        memset(px + size, 0xff, size * 2);
    }
}

/* First cursor or tooltip of a frame: wipe the strips of the surface in use. */
static void begin_pass(void *surface)
{
    int p;
    WORD *px;
    S *t = *(int *)((BYTE *)surface + 0x48) ? g_back : g_front;
    if (g_pass || !t) return;
    g_pass = TRUE;
    g_tip = g_cur_on = g_item_on = FALSE;
    if (!(px = lock(t, &p))) return;
    fill(px, p, g_gw, 0, g_gw + TIP, H);
    wipe_pair(px + g_gw + TIP, p, CUR);
    o_unlock(t, NULL);
}

static void THISCALL h_tip(void *s, void *surface, int x, int y)
{
    begin_pass(surface);
    g_tip_dx = x - g_cur_x;
    g_tip_dy = y - g_cur_y;
    g_tip = TRUE;
    o_sprite(s, surface, g_gw, 0);
}

/* Draw into a pair of scratch squares, relative to the pointer. */
static void draw_pair(sprite_t fn, void *s, void *surface, int at, int size, int dx, int dy)
{
    fn(s, surface, at + dx, dy);
    fn(s, surface, at + dx + size, dy);
}

/* The pointer may have jumped between screen areas since x, y were computed. */
static void offset(int *d, int x, int y, int most)
{
    if (!SLIDING && abs(x - g_cur_x) < most && abs(y - g_cur_y) < most)
        d[0] = x - g_cur_x, d[1] = y - g_cur_y;
}

static void THISCALL h_item(void *s, void *surface, int x, int y)
{
    static int d[2];
    int p, at = g_gw + TIP + 2 * CUR;
    begin_pass(surface);
    if (!g_item_on) {
        S *t = *(int *)((BYTE *)surface + 0x48) ? g_back : g_front;
        WORD *px = t ? lock(t, &p) : NULL;
        if (!px) return;
        wipe_pair(px + at, p, ITEM);
        o_unlock(t, NULL);
    }
    g_item_on = TRUE;
    offset(d, x, y, ITEM_AT);
    draw_pair(o_sprite, s, surface, at + ITEM_AT, ITEM, d[0], ITEM_AT + d[1]);
}

static sprite_t o_cursor;
static void THISCALL h_cursor(void *s, void *surface, int x, int y)
{
    static int d[2];
    int at = g_gw + TIP + CUR / 2;
    begin_pass(surface);
    g_cur_on = TRUE;
    offset(d, x, y, 40);
    draw_pair(o_cursor, s, surface, at, CUR, d[0], CUR / 2 + d[1]);
    /* the position it remembers */
    *(int *)((BYTE *)s + 0x98) += x - (at + d[0] + CUR);
    *(int *)((BYTE *)s + 0x9c) += y - (CUR / 2 + d[1]);
}

/* --- repainting the interface ---------------------------------------------
 * The game repaints its interface in rectangles. It leaves out the background
 * picture where the city covers it, and has to compare with the place where
 * the city was meant to be for that. Popups are then drawn on a clean hole. */
static void (THISCALL *o_clip)(void *surface, int l, int t, int r, int b);
static void (THISCALL *o_draw)(BYTE *o, int x, int y);
static RECT g_dirty;        /* what is being repainted */

static void clean_hole(const RECT *part)
{
    RECT c;
    int p;
    WORD *px;
    if (!city_active() || !IntersectRect(&c, &g_view, &g_dirty) || (part && !IntersectRect(&c, &c, part))) return;
    if (!g_back || !(px = lock(g_back, &p))) return;
    fill(px, p, c.left, c.top, min(UI_W, c.right), min(H, c.bottom));
    o_unlock(g_back, NULL);
}

static void THISCALL h_clip(void *surface, int l, int t, int r, int b)
{
    g_dirty = (RECT){ l, t, r, b };
    SetRectEmpty(&g_popup);
    clean_hole(NULL);
    o_clip(surface, l, t, r, b);
}

static void THISCALL h_draw(BYTE *o, int x, int y)
{
    POINT at = { x, y };
    int type = *(int *)(o + 0x14);
    BYTE *pic = *(BYTE **)(o + 0x38);
    o_draw(o, x, y);
    if (type == 2) { clean_hole(NULL); return; } /* the background */
    if (type == 17 || g_full != NORMAL || !city_active() || modal()) return; /* 17: arrows of the tutorial */
    /* an icon next to the city that reaches into it, unless a popup is there */
    RECT r = { x, y, x, y }, both;
    if (pic && type != 10) r.right += *(short *)(pic + 6), r.bottom += *(short *)(pic + 8);
    if (PtInRect(&g_view, at)) {
        UnionRect(&g_popup, &g_popup, &r);
        if (r.right - r.left >= 200) g_window = TRUE;
    }
    else if (IsRectEmpty(&g_popup)) clean_hole(NULL);
    else if (!IntersectRect(&both, &g_popup, &r)) clean_hole(&r);
}

/* The function is the same in all known builds, so it is found by its bytes. */
static void hook_repaint(void)
{
    BYTE *base = (BYTE *)GetModuleHandleA(NULL), *at = NULL;
    IMAGE_NT_HEADERS *nt = (void *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew);
    BYTE *p = base + nt->OptionalHeader.BaseOfCode, *end = p + nt->OptionalHeader.SizeOfCode - 0x100;
    BYTE find[] = { 0x39, 0xb8, 0, 0, 0, 0, 0x74, 0x1a, 0x05, 0, 0, 0, 0, 0x50, 0x8d, 0x45, 0xf8, 0x50, 0xe8 };
    BYTE rect[5] = { 0xb8 }; /* "add eax, m_view" becomes "mov eax, &g_view" */
    memcpy(find + 2, &g_a->m_active, 4);
    memcpy(find + 9, &g_a->m_view, 4);
    for (; p < end && !at; p++) if (*p == find[0] && !memcmp(p, find, sizeof find)) at = p;
    if (!at || at[-0x13] != 0xe8 || memcmp(at + 0x7e, find + 8, 5) || at[0xa7] != 0xe8) {
        mod_log("repaint function not found");
        return;
    }
    *(DWORD *)(rect + 1) = (DWORD)&g_view;
    patch_mem((DWORD)at + 8, rect, 5);
    patch_mem((DWORD)at + 0x7e, rect, 5);
    o_clip = (void *)patch_call((DWORD)at - 0x13, h_clip);
    o_draw = (void *)patch_call((DWORD)at + 0xa7, h_draw);
}

/* Hook a function entry whose first n bytes are position independent. */
void *detour(DWORD at, int n, void *repl)
{
    BYTE *t = VirtualAlloc(NULL, 32, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    BYTE j[5] = { 0xe9 };
    memcpy(t, (void *)at, n);
    t[n] = 0xe9;
    *(DWORD *)(t + n + 1) = at + n - (DWORD)(t + n) - 5;
    *(DWORD *)(j + 1) = (DWORD)repl - at - 5;
    patch_mem(at, j, 5);
    return t;
}

/* Find code that is the same in all known builds. */
BYTE *find_code(const void *what, int n)
{
    BYTE *base = (BYTE *)GetModuleHandleA(NULL);
    IMAGE_NT_HEADERS *nt = (void *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew);
    BYTE *p = base + nt->OptionalHeader.BaseOfCode, *end = p + nt->OptionalHeader.SizeOfCode - n;
    for (; p < end; p++) if (*p == *(const BYTE *)what && !memcmp(p, what, n)) return p;
    return NULL;
}

/* The game limits the pointer to 800x600 when it moves, so over the relocated
 * view everything seemed to happen at its edge. */
static void hook_limit(void)
{
    BYTE find[22] = { 0x8b, 0x97, 0, 0, 0, 0, 0x3b, 0xca, 0x7e, 0x06, 0x89, 0x54, 0x24, 0x34, 0x8b, 0xca, 0x8b, 0x97 };
    BYTE load[6] = { 0xba, 0, 0, 0, 0, 0x90 }; /* mov edx, imm32; nop */
    int w = g_a->m_id - 8, h = g_a->m_id - 4;
    memcpy(find + 2, &w, 4);
    memcpy(find + 18, &h, 4);
    BYTE *p = find_code(find, sizeof find);
    if (!p) { mod_log("pointer limit not found"); return; }
    memcpy(load + 1, &g_gw, 4);
    patch_mem((DWORD)p, load, sizeof load);
    memcpy(load + 1, &g_gh, 4);
    patch_mem((DWORD)p + 16, load, sizeof load);
}

/* Placing furniture: the place of the original view is written into the code as
 * numbers. The game checks whether the pointer is inside, and takes 100 and 40
 * off its position, which is 14 more than the left edge of the view. */
static void hook_furniture(void)
{
    static const BYTE k_inside[] = { 0x8b, 0x01, 0x83, 0xf8, 0x56, 0x7e, 0x1b, 0x3d, 0x72, 0x02, 0, 0, 0x7d, 0x14 };
    static const BYTE k_off[3][6] = { { 0x83, 0xc3, 0x9c, 0x83, 0xc7, 0xd8 }, { 0x83, 0xc2, 0x9c, 0x83, 0xc1, 0xd8 },
                                      { 0x83, 0xc1, 0x9c, 0x83, 0xc0, 0xd8 } };
    BYTE *in = find_code(k_inside, sizeof k_inside), *at[3];
    for (int i = 0; i < 3; i++) at[i] = find_code(k_off[i], 6);
    if (!in || !at[0] || !at[1] || !at[2]) { mod_log("furniture code not found"); return; }
    /* mov ecx, [g_cur_x]; cmp ecx, UI_W; setge al; jmp to the end of the check */
    BYTE c[17] = { 0x8b, 0x0d, 0, 0, 0, 0, 0x81, 0xf9, 0, 0, 0, 0, 0x0f, 0x9d, 0xc0, 0xeb, 0x24 - 17 };
    *(DWORD *)(c + 2) = (DWORD)&g_cur_x;
    *(DWORD *)(c + 8) = UI_W;
    patch_mem((DWORD)in, c, sizeof c);
    BYTE *t = VirtualAlloc(NULL, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    for (int i = 0; i < 3; i++, t += 16) { /* the same two additions with a larger number */
        BYTE call[6] = { 0xe8, 0, 0, 0, 0, 0x90 };
        t[0] = 0x81; t[1] = k_off[i][1];
        *(int *)(t + 2) = -100 - (VX - HL - 1);
        memcpy(t + 6, k_off[i] + 3, 3);
        t[9] = 0xc3;
        *(DWORD *)(call + 1) = (DWORD)t - (DWORD)at[i] - 5;
        patch_mem((DWORD)at[i], call, sizeof call);
    }
}

/* --- missions of the syndicate ---------------------------------------------
 * They have a map and a view of their own. The game takes its place from one
 * rectangle; with a size that is not used anywhere else, it tells us when a
 * mission begins. Two pieces of code know the old place as numbers. */
#define MARK 701
static int g_mission;       /* the screen of the mission */

static BYTE *call_to(BYTE *at, int size, const BYTE *code, int n)
{
    BYTE *t = VirtualAlloc(NULL, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE), c[16];
    memset(c, 0x90, sizeof c);
    memcpy(t, code, n);
    c[0] = 0xe8;
    *(DWORD *)(c + 1) = (DWORD)t - (DWORD)at - 5;
    patch_mem((DWORD)at, c, size);
    return t;
}

static void hook_mission(void)
{
    static const int k_view[4] = { ML, MT, MR, MB };
    static const BYTE k_hit[] = { 0x83, 0xee, 0x10, 0x83, 0xef, 0x10 };
    static const BYTE k_aim[] = { 0x83, 0xc3, 0x57, 0x89, 0x5c, 0x24, 0x60, 0x83, 0xc5, 0x40 };
    BYTE *base = (BYTE *)GetModuleHandleA(NULL), *view = NULL;
    IMAGE_NT_HEADERS *nt = (void *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew);
    IMAGE_SECTION_HEADER *s = IMAGE_FIRST_SECTION(nt);
    for (int i = 0; i < nt->FileHeader.NumberOfSections; i++)
        for (DWORD k = 0; !view && k + 16 <= min(s[i].Misc.VirtualSize, s[i].SizeOfRawData); k += 4)
            if (!memcmp(base + s[i].VirtualAddress + k, k_view, 16)) view = base + s[i].VirtualAddress + k;
    BYTE *hit = find_code(k_hit, sizeof k_hit), *aim = find_code(k_aim, sizeof k_aim);
    if (!view || !hit || !aim) { mod_log("missions not found"); return; }
    int wide[4] = { VX, HT, VX + MARK, HT + MARK };
    patch_mem((DWORD)view, wide, sizeof wide);
    /* sub esi, x; sub edi, y; ret */
    BYTE a[13] = { 0x81, 0xee, 0, 0, 0, 0, 0x81, 0xef, 0, 0, 0, 0, 0xc3 };
    *(int *)(a + 2) = 0x10 - ML + VX;
    *(int *)(a + 8) = 0x10 - MT + HT;
    g_stub[0] = call_to(hit, sizeof k_hit, a, sizeof a);
    /* add ebx, x; mov [esp + 60h], ebx (one deeper in here); add ebp, y; ret */
    BYTE b[17] = { 0x81, 0xc3, 0, 0, 0, 0, 0x89, 0x5c, 0x24, 0x64, 0x81, 0xc5, 0, 0, 0, 0, 0xc3 };
    *(int *)(b + 2) = 0x57 - ML + VX;
    *(int *)(b + 12) = 0x40 - MT + HT;
    g_stub[1] = call_to(aim, sizeof k_aim, b, sizeof b);
}

BOOL video_in_mission(void) { return g_full == MISSION; }

/* Has a mission begun or ended? */
static void watch_mission(BOOL city, int menu)
{
    static int before;
    static RECT view;
    if (city && MENU(g_a->m_view + 8) == VX + MARK) {
        to_nominal();
        if (g_full != MISSION) {
            before = g_full, view = g_view;
            game_set_mission_speed(100);
        }
        g_full = MISSION;
        g_view = (RECT){ ML, MT, MR, MB };
        g_mission = menu;
        g_hole = HB;
        g_rekey = 4;
        g_window = FALSE;
        g_opened = TRUE;
        g_pad_x = g_pad_y = 0;
    }
    else if (g_full == MISSION && (!city || menu != g_mission)) {
        g_full = before;
        g_view = view;
    }
}

/* cnc-ddraw replaces our hook with its own when it starts. Ours has to come
 * first: it turns the game's coordinates into those of the final picture. */
static void hook_setcursor(void)
{
    void *old = hook_import("USER32.dll", "SetCursorPos", h_setcursor);
    if (old && old != (void *)h_setcursor) o_setcursor = old;
}

void video_frame(void)
{
    static int last_menu;
    static DWORD checked;
    if (GetTickCount() - checked > 500) {
        checked = GetTickCount();
        hook_setcursor();
    }
    BOOL c = city_active();
    int menu = c ? *(int *)(*(BYTE **)g_a->menu + g_a->m_id) : 0;
    watch_mission(c, menu);
    /* a newly opened screen has just painted its background over the hole */
    if (!c) g_window = FALSE;
    if (c && (!g_was_city || g_rekey || menu != last_menu)) {
        if (!g_window) key_hole(FALSE);
        if (g_rekey) g_rekey--;
    }
    last_menu = menu;
    g_was_city = c;
    if (c) zoom_and_scroll();
    else InterlockedExchange(&g_wheel, 0);
}

void video_init(void)
{
    int w = cfg_int("width", 0);
    g_test = cfg_int("test_input", 0);
    if (!w) w = MulDiv(H, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN));
    if (!cfg_int("widescreen", 1)) w = UI_W;
    g_out = max(UI_W, min(MAXW, w)) & ~1;
    g_extra = g_out - UI_W;
    g_vw = HR - HL + g_extra;
    g_gw = VX + g_out * OS + PAD;
    g_gh = HT + H * OS + PAD;
    g_sw = g_gw + TIP + 2 * CUR + 2 * ITEM;
    video_set_cursor(cfg_int("cursor_size", 100));
    video_set_scroll(cfg_int("scroll_speed", 700));
    video_set_smooth(cfg_int("smooth_graphics", 1));
    video_set_zoom(cfg_int("zoom", 100));
    /* set_view2 calls these two; the bytes are checked in game.c */
    g_get_map = (void *)call_target(g_a->set_view2 + 0x4c);
    g_world_view = *(int *)(g_a->set_view2 + 0x17);
    g_scrolled = *(int **)(g_a->render_call - 0x115);
    g_set_scroll = (void *)call_target(g_a->set_view2 + 0x78);
    InitializeCriticalSection(&g_cs);
    patch_mem(g_a->screen_w, &g_gw, 4);
    patch_mem(g_a->screen_w + 4, &g_gh, 4);
    o_view1 = detour(g_a->set_view1, 7, h_view1);
    o_view2 = detour(g_a->set_view2, 7, h_view2);
    hook_repaint();
    hook_level();
    hook_furniture();
    hook_mission();
    hook_limit();
    o_sprite = (sprite_t)patch_call(g_a->tip_call[0], h_tip);
    patch_call(g_a->tip_call[1], h_tip);
    patch_call(g_a->item_call, h_item);
    o_cursor = (sprite_t)patch_call(g_a->cursor_call, h_cursor);
    /* never use drawing mode 4 (small moves), it bypasses these hooks */
    patch_mem(g_a->cursor_path, "\xeb", 1);
    patch_mem(g_a->cursor_mode, "\x33\xff", 2);
    o_ddcreate = hook_import("DDRAW.dll", "DirectDrawCreate", h_ddcreate);
    o_register = hook_import("USER32.dll", "RegisterClassA", h_register);
    hook_setcursor();
}
