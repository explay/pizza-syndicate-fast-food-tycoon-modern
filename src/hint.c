/* Full hints.
 *
 * The box next to the pointer has a title and up to two more lines. A longer
 * explanation replaces the title after a while and scrolls through that one
 * line. Here the game only makes the box, in the size that everything needs,
 * and the text is laid out by the mod with the font of the game. */
#include "mod.h"

#define THISCALL __attribute__((thiscall))
#define WRAP 280            /* longest line, in interface pixels */
#define LINES 24            /* most lines of the explanation */
#define PAD 8               /* left and right of the text */
#define ABOVE 3
#define BELOW 6
#define LEAD 2              /* extra space between lines */
#define GAP 9               /* between the title and the explanation, with a rule in it */
#define TITLE RGB(0xa8, 0x18, 0x08)
#define INK RGB(0x20, 0x14, 0x0c)
#define RULE 0xdd0f         /* 16-bit colour */
#define INT(o, a) (*(int *)((BYTE *)(o) + (a)))
#define FONT(o) (*(BYTE **)((BYTE *)(o) + 0x108))

static BOOL g_on;
static char g_text[4096];
static const char *g_line[LINES], *g_head[3];
static int g_n, g_heads;    /* lines of the explanation and above it */
static int g_wide, g_high, g_cw, g_ch;
static BYTE *g_box;         /* the box being made by us, or NULL */

static void *(THISCALL *o_set)(void *o, const char *a, const char *b, const char *c, const char *more);
static int (THISCALL *o_width)(void *font, const char *s);
static int (THISCALL *o_line)(void *font);
static void (THISCALL *o_colour)(void *font, int c);
static void (THISCALL *o_pos)(void *font, int x, int y, int z);
static void (THISCALL *o_text)(void *font, void *surface, const char *s);
static void (THISCALL *o_corner)(void *sprite, int *w, int *h);
static void (THISCALL *o_done)(void *surface);

/* Break the text into lines of at most this width. Returns their number, or 0
 * if there are too many. A single letter stays with the word after it. */
static int wrap(void *font, const char *s, int most)
{
    char *line = g_text, *space = NULL, *o = g_text, *p;
    int n = 0;
    for (; *s && o < g_text + sizeof g_text - 1; s++) {
        char c = *s == '\n' || *s == '\r' || *s == '\t' ? ' ' : *s;
        if (c != ' ' || (o > g_text && o[-1] != ' ')) *o++ = c;
    }
    if (o > g_text && o[-1] == ' ') o--;
    *o = 0;
    for (p = line; *line; p++) {
        if (*p && *p != ' ') continue;
        char was = *p;
        *p = 0;
        int w = o_width(font, line);
        *p = was;
        if (w > most && space) p = space; /* the last word goes to the next line */
        else if (was) {
            if (p - line > 1 && p[-2] != ' ') space = p;
            continue;
        }
        if (n == LINES) return 0;
        g_line[n++] = line;
        if (!*p) break;
        *p = 0;
        line = p + 1;
        space = NULL;
    }
    return n;
}

static void *THISCALL h_set(BYTE *o, const char *a, const char *b, const char *c, const char *more)
{
    BYTE *f = FONT(o);
    const char *head[3] = { a, b, c };
    if (!g_on || !f) return o_set(o, a, b, c, more);
    g_heads = g_n = 0;
    for (int i = 0; i < 3; i++) if (head[i] && *head[i]) g_head[g_heads++] = head[i];
    if (more && INT(o, 0x5ac) != -1) { /* -1: explanations are switched off in the game */
        g_n = wrap(f, more, WRAP);
        if (!g_n && *more) return o_set(o, a, b, c, more);
        /* lines of similar length: the narrowest box with as many lines */
        int most = WRAP;
        while (g_n > 1 && most > 120 && wrap(f, more, most - 8) == g_n) most -= 8;
        if (g_n) wrap(f, more, most);
    }
    if (!g_heads && !g_n) return o_set(o, a, b, c, more);
    g_wide = 0;
    for (int i = 0; i < g_heads; i++) g_wide = max(g_wide, o_width(f, g_head[i]));
    for (int i = 0; i < g_n; i++) g_wide = max(g_wide, o_width(f, g_line[i]));
    g_wide = min(g_wide, WRAP);
    g_high = ABOVE + (g_heads + g_n) * (o_line(f) + LEAD) + (g_heads && g_n ? GAP : 0) + BELOW;
    g_box = o;
    void *r = o_set(o, NULL, NULL, NULL, NULL);
    g_box = NULL;
    INT(o, 0x5a4) = -1; /* nothing moves, so never draw it again */
    return r;
}

/* Called after the size of the text is known and before it is used. */
static void THISCALL h_corner(void *sprite, int *w, int *h)
{
    o_corner(sprite, w, h);
    if (!g_box) return;
    g_cw = *w;
    g_ch = *h;
    INT(g_box, 0x180) = g_wide + 2 * PAD;
    INT(g_box, 0x184) = 0; /* one line, as high as h_line says */
}

static int THISCALL h_line(void *font) { return g_box ? g_high : o_line(font); }

/* The game makes room for three lines. */
static int THISCALL h_room(void *font) { return o_line(font) * 12; }

/* The game has drawn the empty box. */
static void THISCALL h_done(BYTE *surface)
{
    if (g_box) {
        BYTE *f = FONT(g_box);
        int step = o_line(f) + LEAD, x = g_cw / 2 + PAD, y = g_ch / 2 + ABOVE;
        for (int i = 0; i < g_heads + g_n; i++, y += step) {
            if (i == g_heads && i) { /* the rule */
                WORD *px = *(WORD **)(surface + 0x14) + (y + GAP / 2 - 1) * INT(surface, 0x10) + x;
                if (*(WORD **)(surface + 0x14)) for (int k = 0; k < g_wide; k++) px[k] = RULE;
                y += GAP;
            }
            o_colour(f, i || !g_heads ? INK : TITLE);
            o_pos(f, x, y + INT(f, 0x9b4), 0);
            o_text(f, surface, i < g_heads ? g_head[i] : g_line[i - g_heads]);
        }
        o_colour(f, 0);
    }
    o_done(surface);
}

/* The box is white in the game. Give it the colour of paper, once the letters
 * have been taken off. */
void hint_paper(WORD *s, int pitch, int w, int h)
{
    if (!g_on || !o_set) return;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            WORD *c = s + y * pitch + x; /* the tail is not quite white */
            if (*c >> 11 >= 28 && (*c >> 5 & 63) >= 56 && (*c & 31) >= 28) *c = 0xffbb;
        }
}

void hint_set(int on) { g_on = on; }

/* The functions are the same in all known builds, so they are found by their bytes. */
void hint_init(void)
{
    static const BYTE k_start[] = { 0x56, 0x8b, 0xf1, 0x8b, 0x86, 0x08, 0x01, 0, 0, 0x85, 0xc0, 0x75, 0x06,
                                    0x33, 0xc0, 0x5e, 0xc2, 0x10, 0 };
    static const int k_calls[] = { 0x47, 0xf2, 0x1ce, 0x1f1, 0x2a1, 0x42f, 0x475, 0x4c7, 0x4e1, 0x504 };
    BYTE *base = (BYTE *)GetModuleHandleA(NULL);
    IMAGE_NT_HEADERS *nt = (void *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew);
    BYTE *p = base + nt->OptionalHeader.BaseOfCode, *end = p + nt->OptionalHeader.SizeOfCode - 0x600;
    while (p < end && memcmp(p, k_start, sizeof k_start)) p++;
    BOOL ok = p < end && !memcmp(p + 0x1e5, "\x81\xc2\xca\0\0\0", 6);
    for (int i = 0; ok && i < (int)(sizeof k_calls / sizeof *k_calls); i++) ok = p[k_calls[i]] == 0xe8;
    if (!ok) { mod_log("hint function not found, hints are not changed"); return; }
    DWORD at = (DWORD)p, room = WRAP + 2 * PAD + 4;
    hint_set(cfg_int("full_hints", 1));
    o_width = (void *)call_target(at + 0xf2);
    o_colour = (void *)call_target(at + 0x475);
    o_pos = (void *)call_target(at + 0x4c7);
    o_text = (void *)call_target(at + 0x4e1);
    patch_mem(at + 0x1e7, &room, 4);
    o_corner = (void *)patch_call(at + 0x1ce, h_corner);
    o_line = (void *)patch_call(at + 0x1f1, h_room);
    patch_call(at + 0x2a1, h_line);
    patch_call(at + 0x42f, h_line);
    o_done = (void *)patch_call(at + 0x504, h_done);
    o_set = detour(at, 9, h_set);
}
