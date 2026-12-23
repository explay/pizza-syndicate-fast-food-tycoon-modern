/* The start-up joke: the game takes five bites out of the desktop.
 * The original draws on the live desktop, with a screen size that is wrong on
 * modern Windows, so the bites missed most of the screen and got painted over.
 * This version bites a copy of the desktop in a window of its own. */
#include "mod.h"

#define N 240               /* size of the game's bitmap */
#define STEP_MS 150
#define CLASS "PizzaModernBite"

static volatile HWND g_win;
static BYTE g_shape[N][N];  /* 255 = keep, 0 = eaten */
static DWORD *g_px;
static HDC g_mem;
static int g_w, g_h;

static LRESULT CALLBACK proc(HWND w, UINT m, WPARAM wp, LPARAM lp)
{
    PAINTSTRUCT ps;
    switch (m) {
    case WM_PAINT:
        BeginPaint(w, &ps);
        BitBlt(ps.hdc, 0, 0, g_w, g_h, g_mem, 0, 0, SRCCOPY);
        EndPaint(w, &ps);
        return 0;
    case WM_ERASEBKGND: return 1;
    case WM_SETCURSOR: SetCursor(NULL); return TRUE;
    case WM_TIMER: DestroyWindow(w); return 0;
    case WM_DESTROY: g_win = NULL; PostQuitMessage(0); return 0;
    }
    return DefWindowProcA(w, m, wp, lp);
}

static HDC canvas(int w, int h, void **bits, HGDIOBJ *old)
{
    BITMAPINFO bi = { { sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB, 0, 0, 0, 0, 0 }, { { 0 } } };
    HDC dc = CreateCompatibleDC(NULL);
    HBITMAP b = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, bits, NULL, 0);
    if (!b) { DeleteDC(dc); return NULL; }
    *old = SelectObject(dc, b);
    return dc;
}

static void drop(HDC dc, HGDIOBJ old)
{
    DeleteObject(SelectObject(dc, old));
    DeleteDC(dc);
}

static BOOL load_shape(void)
{
    HGDIOBJ old, old2;
    DWORD *px;
    HBITMAP b = LoadBitmapA(GetModuleHandleA(NULL), "BISS2");
    HDC src, dc;
    if (!b) return FALSE;
    if (!(dc = canvas(N, N, (void **)&px, &old))) { DeleteObject(b); return FALSE; }
    src = CreateCompatibleDC(NULL);
    old2 = SelectObject(src, b);
    BitBlt(dc, 0, 0, N, N, src, 0, 0, SRCCOPY);
    GdiFlush();
    for (int i = 0; i < N * N; i++) g_shape[i / N][i % N] = (BYTE)(px[i] >> 8);
    drop(src, old2);
    drop(dc, old);
    return TRUE;
}

/* Erase part of the picture; the outline is enlarged with smooth edges. */
static void bite(int x0, int y0, int w, int h, int sx, int sy, int sw, int sh)
{
    for (int y = max(0, y0); y < min(g_h, y0 + h); y++) {
        int v = max(0, (int)(((y - y0) * 2 + 1) * (LONGLONG)sh * 128 / h) - 128);
        int r = min(N - 1, sy + (v >> 8)), r2 = min(N - 1, r + 1), fy = v & 255;
        DWORD *p = g_px + y * g_w;
        for (int x = max(0, x0); x < min(g_w, x0 + w); x++) {
            int u = max(0, (int)(((x - x0) * 2 + 1) * (LONGLONG)sw * 128 / w) - 128);
            int c = min(N - 1, sx + (u >> 8)), c2 = min(N - 1, c + 1), fx = u & 255;
            int a = (g_shape[r][c] * (256 - fx) + g_shape[r][c2] * fx) * (256 - fy)
                  + (g_shape[r2][c] * (256 - fx) + g_shape[r2][c2] * fx) * fy;
            a = max(0, min(256, ((a >> 16) - 128) * 4 + 128)); /* sharpen the edge */
            if (a >= 250) continue;
            DWORD k = p[x];
            p[x] = ((k & 0xff00ff) * a >> 8 & 0xff00ff) | ((k & 0xff00) * a >> 8 & 0xff00);
        }
    }
}

static void show(HWND w)
{
    MSG m;
    InvalidateRect(w, NULL, FALSE);
    UpdateWindow(w);
    while (PeekMessageA(&m, w, 0, 0, PM_REMOVE)) DispatchMessageA(&m);
    Sleep(STEP_MS);
}

static DWORD g_game_window; /* address of the game's window handle */

/* A thread of its own: not every version of the game handles messages for
 * windows other than its main one. */
static DWORD WINAPI cover(void *bitten)
{
    WNDCLASSA c;
    HGDIOBJ old;
    HWND win;
    MSG m;
    if (!load_shape() || !(g_mem = canvas(g_w, g_h, (void **)&g_px, &old))) return 0;
    HDC screen = GetDC(NULL);
    BitBlt(g_mem, 0, 0, g_w, g_h, screen, 0, 0, SRCCOPY);
    ReleaseDC(NULL, screen);
    GdiFlush();
    memset(&c, 0, sizeof c);
    c.lpfnWndProc = proc;
    c.hInstance = GetModuleHandleA(NULL);
    c.lpszClassName = CLASS;
    RegisterClassA(&c);
    win = CreateWindowExA(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, CLASS, "",
                          WS_POPUP, 0, 0, g_w, g_h, NULL, NULL, c.hInstance, NULL);
    if (win) {
        int w = g_w, h = g_h;
        ShowWindow(win, SW_SHOWNOACTIVATE);
        bite(0, 0, w / 2, h / 2, 120, 120, 120, 120); show(win);
        bite(0, h / 2, w / 2, h - h / 2, 120, 0, 120, 120); show(win);
        bite(0, h / 16, w - w / 8, h - h / 16, 30, 0, 210, 240); show(win);
        bite(w / 4, 0, w - w / 4, h - h / 4, 0, 120, 120, 120); show(win);
        memset(g_px, 0, (size_t)w * h * 4); show(win);
        SetTimer(win, 1, 8000, NULL); /* in case the game never draws */
        g_win = win;
        SetEvent(bitten);
        while (GetMessageA(&m, NULL, 0, 0) > 0) DispatchMessageA(&m);
    }
    drop(g_mem, old);
    return 0;
}

static void bites(void)
{
    HWND game = *(HWND *)g_game_window;
    POINT zero = { 0, 0 };
    MONITORINFO mi;
    memset(&mi, 0, sizeof mi);
    mi.cbSize = sizeof mi;
    GetMonitorInfoA(MonitorFromPoint(zero, MONITOR_DEFAULTTOPRIMARY), &mi);
    g_w = mi.rcMonitor.right - mi.rcMonitor.left;
    g_h = mi.rcMonitor.bottom - mi.rcMonitor.top;
    if (cfg_int("start_animation", 1)) {
        HANDLE wait[2] = { CreateEventA(NULL, TRUE, FALSE, NULL) };
        wait[1] = CreateThread(NULL, 0, cover, wait[0], 0, NULL);
        if (wait[1]) {
            WaitForMultipleObjects(2, wait, FALSE, 5000);
            CloseHandle(wait[1]);
        }
    }
    MoveWindow(game, 0, 0, g_w, g_h, TRUE);
    ShowWindow(game, SW_SHOWNORMAL);
}

/* The game shows its first picture: take the black cover away. */
void intro_done(void)
{
    HWND w = g_win;
    if (w) PostMessageA(w, WM_TIMER, 1, 0);
}

void intro_init(void)
{
    static const BYTE head[] = { 0x83, 0xec, 0x1c, 0x8d, 0x44, 0x24, 0x0c, 0x53, 0x55, 0x56, 0x57, 0x50, 0xff, 0x15 };
    BYTE *base = (BYTE *)GetModuleHandleA(NULL);
    IMAGE_NT_HEADERS *nt = (void *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew);
    IMAGE_SECTION_HEADER *s = IMAGE_FIRST_SECTION(nt);
    BYTE *p = base + s->VirtualAddress, *end = p + s->Misc.VirtualSize - 0x200;
    for (; p < end; p++) {
        if (*p != head[0] || memcmp(p, head, sizeof head)) continue;
        /* mov ecx,[window] ... push SRCAND */
        if (p[0x2b] != 0x8b || p[0x2c] != 0x0d || memcmp(p + 0xa1, "\x68\xc6\x00\x88\x00", 5)) continue;
        BYTE jmp[5] = { 0xe9 };
        *(DWORD *)(jmp + 1) = (DWORD)bites - (DWORD)p - 5;
        g_game_window = *(DWORD *)(p + 0x2d);
        patch_mem((DWORD)p, jmp, 5);
        return;
    }
    mod_log("start animation not found");
}
