/* In-game settings panel (F10). It is drawn over the final picture, works on
 * every screen of the game and saves each change to pizza-modern.ini. */
#include "mod.h"
#include <stdio.h>

#define PW 1040
#define ROW 84
#define TOP 120
#define PH (TOP + ROWS * ROW + 130)
#define VAL 560             /* the value box and its arrows */
#define VAL_END (PW - 50)
#define ARROW 60

typedef struct {
    const char *label, *key;
    int def, n, vals[10];
    const char *fmt, *zero; /* how to show the value, and the value 0 */
    void (*apply)(int);     /* NULL = needs a restart */
    int cur;
    const char *def_fmt;    /* how to show the default, if different */
} row_t;

static row_t g_rows[] = {
    { "City zoom", "zoom", 100, 5, { 50, 75, 100, 150, 200 }, "%d%%", NULL, video_set_zoom, 0, NULL },
    { "Mouse pointer size", "cursor_size", 100, 9, { 50, 75, 100, 125, 150, 175, 200, 250, 300 },
      "%d%%", NULL, video_set_cursor, 0, NULL },
    { "Smooth graphics", "smooth_graphics", 1, 2, { 0, 1 }, "On", "Off", video_set_smooth, 0, NULL },
    { "Sharp text", "sharp_text", 1, 2, { 0, 1 }, "On", "Off", text_set, 0, NULL },
    { "Full hints at the pointer", "full_hints", 1, 2, { 0, 1 }, "On", "Off", hint_set, 0, NULL },
    { "Arrow key scrolling", "scroll_speed", 700, 6, { 0, 350, 700, 1050, 1400, 2100 },
      "%d", "Off", video_set_scroll, 0, NULL },
    { "Game speed (Page Up / Down)", "game_speed", 100, 9, { 50, 75, 100, 150, 200, 300, 400, 600, 800 },
      "%d%%", NULL, game_set_speed, 0, NULL },
    { "Traffic speed", "traffic_hz", 32, 7, { 16, 24, 28, 32, 36, 40, 48 },
      "%d / s", NULL, game_set_traffic, 0,
      "%d / s (~original)" },
    { "Frame rate limit", "max_fps", 240, 5, { 0, 60, 120, 165, 240 },
      "%d FPS", "Original", game_set_fps, 0, NULL },
    { "Widescreen (after restart)", "widescreen", 1, 2, { 0, 1 }, "On", "Off", NULL, 0, NULL },
};
#define ROWS ((int)(sizeof g_rows / sizeof *g_rows))
#define RESET ROWS
#define REFRESH (ROWS + 1)
#define CLOSE (ROWS + 2)

static BOOL g_open, g_dirty;
static int g_sel, g_px, g_py;   /* selected row, position in the picture */
static HDC g_dc;
static DWORD *g_bits;
static HFONT g_big, g_font, g_small;

BOOL panel_is_open(void) { return g_open; }

static int nearest(const row_t *r)
{
    int best = 0;
    for (int i = 1; i < r->n; i++)
        if (abs(r->vals[i] - r->cur) < abs(r->vals[best] - r->cur)) best = i;
    return best;
}

static void set(row_t *r, int v)
{
    if (v == r->cur) return;
    r->cur = v;
    cfg_save(r->key, v);
    if (r->apply) r->apply(v);
    g_dirty = TRUE;
}

static void step(int row, int dir)
{
    if (row < 0 || row >= ROWS) return;
    row_t *r = &g_rows[row];
    set(r, r->vals[max(0, min(r->n - 1, nearest(r) + dir))]);
}

static void toggle(void)
{
    g_open = !g_open;
    g_sel = 0;
    g_dirty = TRUE;
    for (int i = 0; i < ROWS; i++) g_rows[i].cur = cfg_int(g_rows[i].key, g_rows[i].def);
}

static void activate(void)
{
    if (g_sel == CLOSE) toggle();
    else if (g_sel == REFRESH) { toggle(); video_refresh(); }
    else if (g_sel == RESET) for (int i = 0; i < ROWS; i++) set(&g_rows[i], g_rows[i].def);
    else if (g_rows[g_sel].n == 2) step(g_sel, g_rows[g_sel].cur ? -1 : 1);
}

static RECT button(int i)
{
    int l = 50 + (i - RESET) * 320;
    return (RECT){ l, TOP + ROWS * ROW + 25, l + 300, PH - 35 };
}

/* What is at this position of the panel? */
static int hit(int x, int y)
{
    if (x < 0 || x >= PW) return -1;
    if (y >= TOP && y < TOP + ROWS * ROW) return (y - TOP) / ROW;
    for (int i = RESET; i <= CLOSE; i++) {
        RECT r = button(i);
        POINT p = { x, y };
        if (PtInRect(&r, p)) return i;
    }
    return -1;
}

/* Returns TRUE if the game must not see the message. x, y: mouse position in
 * the final picture. */
BOOL panel_message(UINT m, WPARAM wp, int x, int y)
{
    if ((m == WM_KEYDOWN || m == WM_SYSKEYDOWN) && wp == VK_F10) { toggle(); return TRUE; }
    if ((m == WM_KEYUP || m == WM_SYSKEYUP) && wp == VK_F10) return TRUE;
    if (!g_open) return FALSE;
    x -= g_px;
    y -= g_py;
    int h;
    switch (m) {
    case WM_MOUSEMOVE:
        h = hit(x, y);
        if (h >= 0 && h != g_sel) g_sel = h, g_dirty = TRUE;
        return TRUE;
    case WM_LBUTTONDOWN:
    case WM_LBUTTONDBLCLK:
        h = hit(x, y);
        if (h < 0) return TRUE;
        g_sel = h;
        g_dirty = TRUE;
        if (h < ROWS && x >= VAL && x < VAL_END) {
            if (x < VAL + ARROW) step(h, -1);
            else if (x >= VAL_END - ARROW) step(h, 1);
            else activate();
        } else if (h >= ROWS) activate();
        return TRUE;
    case WM_MOUSEWHEEL:
        step(g_sel, (short)HIWORD(wp) > 0 ? 1 : -1);
        return TRUE;
    case WM_KEYDOWN:
        g_dirty = TRUE;
        if (wp == VK_ESCAPE) toggle();
        else if (wp == VK_UP) g_sel = (g_sel + CLOSE) % (CLOSE + 1);
        else if (wp == VK_DOWN) g_sel = (g_sel + 1) % (CLOSE + 1);
        else if (wp == VK_LEFT || wp == VK_RIGHT) {
            if (g_sel >= ROWS) g_sel = max(RESET, min(CLOSE, g_sel + (wp == VK_LEFT ? -1 : 1)));
            else step(g_sel, wp == VK_LEFT ? -1 : 1);
        } else if (wp == VK_RETURN || wp == VK_SPACE) activate();
        return TRUE;
    case WM_CHAR:
    case WM_KEYUP:
        return TRUE;
    }
    /* button releases still reach the game, so that none gets stuck */
    return m >= WM_MOUSEFIRST && m <= WM_MBUTTONDBLCLK && m != WM_LBUTTONUP && m != WM_RBUTTONUP
        && m != WM_MBUTTONUP;
}

static void box(int l, int t, int r, int b, COLORREF c)
{
    RECT q = { l, t, r, b };
    SetBkColor(g_dc, c);
    ExtTextOutA(g_dc, 0, 0, ETO_OPAQUE, &q, NULL, 0, NULL);
}

static void text(HFONT f, COLORREF c, int l, int t, int r, int b, UINT align, const char *s)
{
    RECT q = { l, t, r, b };
    SelectObject(g_dc, f);
    SetBkMode(g_dc, TRANSPARENT);
    SetTextColor(g_dc, c);
    DrawTextA(g_dc, s, -1, &q, align | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
}

static BOOL prepare(void)
{
    BITMAPINFO bi = { { sizeof(BITMAPINFOHEADER), PW, -PH, 1, 32, BI_RGB, 0, 0, 0, 0, 0 }, { { 0 } } };
    HBITMAP bmp;
    if (g_dc) return g_bits != NULL;
    g_dc = CreateCompatibleDC(NULL);
    bmp = CreateDIBSection(g_dc, &bi, DIB_RGB_COLORS, (void **)&g_bits, NULL, 0);
    if (!bmp) { g_bits = NULL; return FALSE; }
    SelectObject(g_dc, bmp);
#define FONT(h, w) CreateFontA(-(h), 0, 0, 0, w, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, "Segoe UI")
    g_big = FONT(50, 700);
    g_font = FONT(36, 600);
    g_small = FONT(24, 400);
    return TRUE;
}

static void render(void)
{
    const COLORREF back = RGB(38, 28, 22), line = RGB(222, 140, 62), lit = RGB(84, 56, 36),
                   field = RGB(20, 14, 11), white = RGB(255, 243, 226), dim = RGB(178, 156, 134);
    char v[32];
    box(0, 0, PW, PH, line);
    box(5, 5, PW - 5, PH - 5, back);
    text(g_big, line, 50, 20, PW - 50, 100, DT_LEFT, "Mod settings");
    text(g_small, dim, 50, 20, PW - 50, 100, DT_RIGHT, "F10 or Esc to close");
    for (int i = 0; i < ROWS; i++) {
        row_t *r = &g_rows[i];
        int y = TOP + i * ROW, k = nearest(r);
        if (i == g_sel) box(25, y, PW - 25, y + ROW, lit);
        text(g_font, white, 50, y, VAL, y + ROW, DT_LEFT, r->label);
        box(VAL, y + 10, VAL_END, y + ROW - 10, field);
        snprintf(v, sizeof v, r->def_fmt && r->cur == r->def ? r->def_fmt : r->fmt, r->cur);
        text(g_font, white, VAL + ARROW, y, VAL_END - ARROW, y + ROW, DT_CENTER,
             r->cur || !r->zero ? v : r->zero);
        text(g_font, k > 0 ? line : lit, VAL, y, VAL + ARROW, y + ROW, DT_CENTER, "<");
        text(g_font, k < r->n - 1 ? line : lit, VAL_END - ARROW, y, VAL_END, y + ROW, DT_CENTER, ">");
    }
    for (int i = RESET; i <= CLOSE; i++) {
        RECT b = button(i);
        box(b.left, b.top, b.right, b.bottom, i == g_sel ? line : lit);
        text(g_font, i == g_sel ? back : white, b.left, b.top, b.right, b.bottom, DT_CENTER,
             i == RESET ? "Defaults" : i == REFRESH ? "Refresh screen" : "Close");
    }
    GdiFlush();
}

void panel_draw(DWORD *d, int pitch, int w, int h)
{
    if (!g_open || !prepare()) return;
    g_px = (w - PW) / 2;
    g_py = (h - PH) / 2;
    if (g_dirty) { g_dirty = FALSE; render(); }
    for (int y = 0; y < PH; y++)
        memcpy(d + (g_py + y) * pitch + g_px, g_bits + y * PW, PW * 4);
}

/* --- buttons for the game speed --------------------------------------------
 * [<] 1x [>] next to the clock; a click on the number is normal speed. */
#define SBTN 48
static BOOL g_speed_on, g_pressed;
static int g_sx, g_sy, g_hot = -1;

static row_t *speed_row(void)
{
    row_t *r = g_rows;
    while (r->apply != game_set_speed) r++;
    r->cur = game_speed();
    return r;
}

static int speed_now(void) { return video_in_mission() ? game_mission_speed() : game_speed(); }

/* dir: -1 slower, 0 normal, 1 faster */
static void speed_change(int dir)
{
    row_t *r = speed_row();
    if (!video_in_mission()) {
        if (dir) step(r - g_rows, dir); else set(r, r->def);
        return;
    }
    int k = 0, now = game_mission_speed();
    while (k < r->n - 1 && r->vals[k] < now) k++;
    game_set_mission_speed(dir ? r->vals[max(0, min(r->n - 1, k + dir))] : 100); /* not saved */
}

static int speed_hit(int x, int y)
{
    x -= g_sx; y -= g_sy;
    if (!g_speed_on || x < 0 || y < 0 || x >= SPEED_W || y >= SPEED_H) return -1;
    return x < SBTN ? 0 : x < SPEED_W - SBTN ? 1 : 2;
}

BOOL speed_message(UINT m, WPARAM wp, int x, int y)
{
    if (!g_speed_on) { g_hot = -1; return FALSE; }
    if (m == WM_KEYDOWN && (wp == VK_PRIOR || wp == VK_NEXT)) {
        speed_change(wp == VK_PRIOR ? 1 : -1);
        return TRUE;
    }
    if (m == WM_MOUSEMOVE) { g_hot = speed_hit(x, y); return FALSE; }
    if (m == WM_LBUTTONUP && g_pressed) { g_pressed = FALSE; return TRUE; }
    if (m != WM_LBUTTONDOWN && m != WM_LBUTTONDBLCLK) return FALSE;
    int h = speed_hit(x, y);
    if (h < 0) return FALSE;
    speed_change(h - 1);
    g_pressed = TRUE;
    return TRUE;
}

void speed_draw(DWORD *d, int pitch, int x, int y, BOOL shown)
{
    static HDC dc;
    static DWORD *bits;
    static int was = -1;
    const COLORREF line = RGB(222, 140, 62), dim = RGB(92, 84, 78), white = RGB(255, 243, 226);
    g_speed_on = shown && speed_now() && !g_open;
    if (!g_speed_on) return;
    g_sx = x; g_sy = y;
    if (!dc) {
        BITMAPINFO bi = { { sizeof(BITMAPINFOHEADER), SPEED_W, -SPEED_H, 1, 32, BI_RGB, 0, 0, 0, 0, 0 }, { { 0 } } };
        dc = CreateCompatibleDC(NULL);
        HBITMAP b = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, (void **)&bits, NULL, 0);
        if (b) SelectObject(dc, b); else bits = NULL;
        SelectObject(dc, FONT(24, 700));
    }
    if (!bits) return;
    row_t *r = speed_row();
    int pct = speed_now(), top = video_in_mission() ? 400 : r->vals[r->n - 1];
    int now = (pct * 4 + g_hot + 1) * 2 + video_in_mission();
    if (now != was) {
        char v[16];
        RECT q = { SBTN, 0, SPEED_W - SBTN, SPEED_H };
        was = now;
        snprintf(v, sizeof v, "%gx", pct / 100.0);
        SetBkColor(dc, RGB(20, 18, 18));
        ExtTextOutA(dc, 0, 0, ETO_OPAQUE, &(RECT){ 0, 0, SPEED_W, SPEED_H }, NULL, 0, NULL);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, pct == 100 ? white : line);
        DrawTextA(dc, v, -1, &q, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        GdiFlush();
        for (int i = 0; i < SPEED_H; i++)
            for (int j = 0; j < SPEED_W; j++) {
                int side = j < SBTN ? 0 : j >= SPEED_W - SBTN ? 2 : 1, a = side == 2 ? SPEED_W - 1 - j : j;
                if (side == 1) continue;
                int g = 74 - i + (g_hot == side ? 26 : 0);
                DWORD c = g << 16 | g << 8 | (g + 4);
                /* one arrow for slower, two for faster */
                int n = side ? 2 : 1, from = side ? 11 : 17, u = a - from;
                for (int s = 0; s < n; s++, u -= 13)
                    if (u >= 0 && u < 13 && abs(2 * i + 1 - SPEED_H) <= u * 3 / 2) {
                        COLORREF f = (side ? pct < top : pct > r->vals[0]) ? (g_hot == side ? white : line) : dim;
                        c = GetRValue(f) << 16 | GetGValue(f) << 8 | GetBValue(f);
                    }
                bits[i * SPEED_W + j] = c;
            }
        for (int i = 0; i < SPEED_H; i++)
            for (int j = 0; j < SPEED_W; j++)
                if (!i || !j || i == SPEED_H - 1 || j == SPEED_W - 1 || j == SBTN || j == SPEED_W - SBTN - 1)
                    bits[i * SPEED_W + j] = 0x080808;
    }
    for (int i = 0; i < SPEED_H; i++) memcpy(d + (y + i) * pitch + x, bits + i * SPEED_W, SPEED_W * 4);
}