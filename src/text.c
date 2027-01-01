/* Sharp text.
 *
 * The game draws all text with one function, letter by letter, from small
 * bitmap fonts. h_glyph remembers each letter together with the pixels below
 * it. For the final picture, text_lift takes the letters off a copy of the
 * interface again, and text_draw puts them back in the output resolution.
 *
 * A letter is only replaced while its pixels are exactly as the game left them.
 * If something was drawn over it, the original stays.
 *
 * Most fonts of the game were made from Comic Sans MS. Where a letter looks the
 * same in the font that comes with Windows, that one is used, at the size and
 * position of the original. Other letters are enlarged smoothly. */
#include "mod.h"
#include <math.h>
#include <stdlib.h>

#define THISCALL __attribute__((thiscall))
#define CHARS 224           /* codes 32 to 255 */
#define SC 2                /* output pixels per interface pixel */
#define EDGE 2              /* spare output pixels around an enlarged letter */
#define MAXG 64             /* largest letter that is handled */
#define MAXREC 4096
#define EM 512              /* size the Windows font is loaded in */

/* the font object of the game */
#define F_DATA(f) ((BYTE **)((f) + 0x460))  /* bitmap of each letter, or 0 */
#define F_WIDTH(f) (f)                      /* in bytes, 2 for each pixel */
#define F_HEIGHT(f) ((f) + 0xe0)
#define F_INT(f, o) (*(int *)((f) + (o)))
#define F_X 0x9a0
#define F_Y 0x9a4
#define F_LINE 0x9b0
#define F_BLUE 0x9b8                        /* 5 bits, shifted by 5 */
#define F_GREEN 0x9bc
#define F_RED 0x9c0
/* its surface object */
#define S_WIDTH(s) (*(WORD *)((s) + 0xa))
#define S_PITCH(s) (*(int *)((s) + 0x10))
#define S_PIXELS(s) (*(WORD **)((s) + 0x14))
#define S_CLIP(s) ((int *)((s) + 0x1c))

typedef struct { int x, y, w, h; BYTE *a; } sharp_t; /* place in output pixels, coverage 0-255 */
typedef struct { BYTE *font, *data; int line; sharp_t g[CHARS]; } face_t;
static face_t g_faces[24];
static int g_nfaces;

typedef struct {
    const sharp_t *g;
    int x, y, w, h;         /* place on the surface, after clipping */
    int ox, oy;             /* the same before clipping */
    DWORD colour;
    int misses;             /* pictures since it was last seen */
    BOOL tip;               /* drawn on a surface of its own, which is where tooltips are made */
    BOOL lifted;
    BOOL cut_r, cut_b;      /* cut off at the right or at the bottom */
    int tries;              /* how often it was looked for on the clock */
    BOOL label;             /* found there */
    WORD px[];              /* w * h pixels before, then after drawing */
} rec_t;
static rec_t *g_rec[MAXREC];
static int g_nrec;
static CRITICAL_SECTION g_lock; /* never held while a surface is being locked */
static const BYTE *g_main[2];   /* pixels of the two main surfaces */
static BOOL g_on;

typedef void (THISCALL *glyph_t)(BYTE *f, BYTE *s, BYTE *data, int w2, int h, int xo, int yo);
static glyph_t o_glyph;

/* --- making the sharp letters --------------------------------------------- */

/* Unpack a letter of the game: 0, n = n clear pixels, otherwise coverage 1-15. */
static void unpack(const BYTE *p, int w, int h, float *a)
{
    memset(a, 0, w * h * sizeof *a);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w;) {
            if (*p) { a[y * w + x++] = min(*p, 15) / 15.0f; p++; }
            else { if (!p[1]) return; x += p[1]; p += 2; }
        }
}

typedef struct { int w, h, x, y; BYTE *a; } outline_t; /* x, y: from the pen position on the baseline */

/* A letter of the selected font, scaled; 0-64 in rows of whole DWORDs. */
static BOOL outline(HDC dc, WCHAR c, double sx, double sy, outline_t *o)
{
    MAT2 m;
    GLYPHMETRICS gm;
    int fx = (int)(sx * 65536), fy = (int)(sy * 65536);
    memset(&m, 0, sizeof m);
    memcpy(&m.eM11, &fx, 4);
    memcpy(&m.eM22, &fy, 4);
    DWORD n = GetGlyphOutlineW(dc, c, GGO_GRAY8_BITMAP, &gm, 0, NULL, &m);
    if (n == GDI_ERROR || !n || !(o->a = malloc(n))) return FALSE;
    GetGlyphOutlineW(dc, c, GGO_GRAY8_BITMAP, &gm, n, o->a, &m);
    o->w = gm.gmBlackBoxX;
    o->h = gm.gmBlackBoxY;
    o->x = gm.gmptGlyphOrigin.x;
    o->y = -gm.gmptGlyphOrigin.y;
    return TRUE;
}
#define OROW(o) (((o)->w + 3) & ~3)

typedef struct { double n, x, y, xx, yy; } moments_t; /* amount of ink, centre, spread */
static void finish(moments_t *m)
{
    if (!m->n) return;
    m->x /= m->n; m->y /= m->n;
    m->xx = m->xx / m->n - m->x * m->x;
    m->yy = m->yy / m->n - m->y * m->y;
}
#define INK(m, v, px, py) ((m).n += (v), (m).x += (v) * (px), (m).y += (v) * (py), \
                           (m).xx += (v) * (px) * (px), (m).yy += (v) * (py) * (py))

static moments_t ink_game(const float *a, int w, int h)
{
    moments_t m = { 0 };
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) INK(m, a[y * w + x], x + 0.5, y + 0.5);
    finish(&m);
    return m;
}

static moments_t ink_outline(const outline_t *o)
{
    moments_t m = { 0 };
    for (int y = 0; y < o->h; y++)
        for (int x = 0; x < o->w; x++) INK(m, o->a[y * OROW(o) + x] / 64.0, o->x + x + 0.5, o->y + y + 0.5);
    finish(&m);
    return m;
}

/* How much the outline, placed at x, y (output pixels), looks like the letter. */
static double likeness(const outline_t *o, int x, int y, const float *a, int w, int h)
{
    double ab = 0, aa = 0, bb = 0;
    for (int i = 0; i < o->h; i++)
        for (int j = 0; j < o->w; j++) { double v = o->a[i * OROW(o) + j]; bb += v; }
    if (!bb) return 0;
    bb = 0;
    for (int j = -2; j < h + 2; j++)
        for (int i = -2; i < w + 2; i++) {
            double b = 0, g = i >= 0 && j >= 0 && i < w && j < h ? a[j * w + i] : 0;
            for (int k = 0; k < SC * SC; k++) {
                int u = i * SC + k % SC - x, v = j * SC + k / SC - y;
                if (u >= 0 && v >= 0 && u < o->w && v < o->h) b += o->a[v * OROW(o) + u] / (64.0 * SC * SC);
            }
            ab += g * b; aa += g * g; bb += b * b;
        }
    return aa && bb ? ab / sqrt(aa * bb) : 0;
}

static WCHAR to_unicode(int c, int codepage)
{
    char s = (char)c;
    WCHAR w = 0;
    MultiByteToWideChar(codepage, 0, &s, 1, &w, 1);
    return w;
}

typedef struct { HFONT font; double sx, sy, base, like, score; } match_t; /* score: likeness and weight */

static int by_size(const void *a, const void *b)
{
    double d = *(const double *)a - *(const double *)b;
    return d < 0 ? -1 : d > 0;
}

/* Find the size of the selected Windows font that fits the game's font. */
static void measure(HDC dc, BYTE *f, match_t *m)
{
    static const char k_probe[] = "ABDEGHKMNORSTUWabdeghkmnopstuw23456890";
    double sx[64], sy[64], base[64], sum = 0, ink = 0, ink0 = 0;
    float a[MAXG * MAXG];
    outline_t o;
    int n = 0, seen = 0;
    m->score = 0;
    for (const char *p = k_probe; *p; p++) {
        int c = *p - 32, w = F_WIDTH(f)[c] / 2, h = F_HEIGHT(f)[c];
        if (!F_DATA(f)[c] || !w || !h || w > MAXG || h > MAXG) continue;
        if (!outline(dc, *p, 0.25, 0.25, &o)) continue;
        unpack(F_DATA(f)[c], w, h, a);
        moments_t g = ink_game(a, w, h), r = ink_outline(&o);
        free(o.a);
        if (g.xx <= 0 || g.yy <= 0 || r.xx <= 0 || r.yy <= 0) continue;
        sx[n] = 0.25 * SC * sqrt(g.xx / r.xx);
        sy[n++] = 0.25 * SC * sqrt(g.yy / r.yy);
    }
    if (n < 10) return;
    qsort(sx, n, sizeof *sx, by_size);
    qsort(sy, n, sizeof *sy, by_size);
    m->sx = sx[n / 2];
    m->sy = sy[n / 2];
    for (int pass = 0; pass < 2; pass++) { /* the baseline, then the result */
        n = 0;
        for (const char *p = k_probe; *p; p++) {
            int c = *p - 32, w = F_WIDTH(f)[c] / 2, h = F_HEIGHT(f)[c], yo = f[0x380 + c];
            if (!F_DATA(f)[c] || !w || !h || w > MAXG || h > MAXG) continue;
            if (!outline(dc, *p, m->sx, m->sy, &o)) continue;
            unpack(F_DATA(f)[c], w, h, a);
            moments_t g = ink_game(a, w, h), r = ink_outline(&o);
            if (!pass) base[n++] = (yo + g.y) * SC - r.y;
            else {
                int x = (int)floor(g.x * SC - r.x + o.x + 0.5);
                sum += likeness(&o, x, (int)m->base + o.y - yo * SC, a, w, h);
                seen++;
                ink += r.n / (SC * SC);
                ink0 += g.n;
            }
            free(o.a);
        }
        if (!pass) {
            if (!n) return;
            qsort(base, n, sizeof *base, by_size);
            m->base = floor(base[n / 2] + 0.5);
        }
    }
    /* the same amount of ink, so that bold stays bold */
    if (seen) m->like = sum / seen, m->score = m->like * sqrt(min(ink, ink0) / max(ink, ink0));
}

/* Enlarge a letter of the game; the curve makes the edges crisp again. */
static void enlarge_letter(sharp_t *g, const float *a, int w, int h)
{
    g->x = g->y = -EDGE;
    g->w = w * SC + 2 * EDGE;
    g->h = h * SC + 2 * EDGE;
    if (!(g->a = malloc(g->w * g->h))) return;
#define AT(x, y) ((x) < 0 || (y) < 0 || (x) >= w || (y) >= h ? 0 : a[(y) * w + (x)])
    for (int y = 0; y < g->h; y++)
        for (int x = 0; x < g->w; x++) {
            double u = (x - EDGE + 0.5) / SC - 0.5, v = (y - EDGE + 0.5) / SC - 0.5;
            int i = (int)floor(u), j = (int)floor(v);
            double fx = u - i, fy = v - j;
            double t = (AT(i, j) * (1 - fx) + AT(i + 1, j) * fx) * (1 - fy)
                     + (AT(i, j + 1) * (1 - fx) + AT(i + 1, j + 1) * fx) * fy;
            t = max(0, min(1, (t - 0.5) * 1.7 + 0.55));
            g->a[y * g->w + x] = (BYTE)(t * 255 + 0.5);
        }
#undef AT
}

static void build_face(face_t *t, BYTE *f)
{
    static const int k_cp[2] = { 1250, 1252 };
    HDC dc = CreateCompatibleDC(NULL);
    HGDIOBJ old = GetCurrentObject(dc, OBJ_FONT);
    match_t best = { 0 };
    float a[MAXG * MAXG];
    int real = 0, drawn = 0;
    memset(t, 0, sizeof *t);
    t->font = f;
    t->data = F_DATA(f)[0] ? F_DATA(f)[0] : F_DATA(f)['A' - 32];
    t->line = F_INT(f, F_LINE);
    for (int i = 0; i < 4; i++) {
        match_t m = { 0 };
        WCHAR name[LF_FACESIZE] = L"";
        m.font = CreateFontW(-EM, 0, 0, 0, i & 1 ? 700 : 400, i >> 1, 0, 0, DEFAULT_CHARSET, OUT_TT_ONLY_PRECIS,
                             0, ANTIALIASED_QUALITY, 0, L"Comic Sans MS");
        SelectObject(dc, m.font);
        GetTextFaceW(dc, LF_FACESIZE, name);
        if (!lstrcmpiW(name, L"Comic Sans MS")) measure(dc, f, &m);
        mod_log("  weight %d, italic %d: like %d%%, score %d%%", i & 1 ? 700 : 400, i >> 1, (int)(m.like * 100), (int)(m.score * 100));
        if (m.score > best.score) {
            SelectObject(dc, old);
            if (best.font) DeleteObject(best.font);
            best = m;
        } else {
            SelectObject(dc, old);
            DeleteObject(m.font);
        }
    }
    /* fonts made from Comic Sans MS reach 80% or more, the others at most 75% */
    BOOL use = best.score > 0.78;
    if (use) SelectObject(dc, best.font);
    for (int c = 0; c < CHARS; c++) {
        int w = F_WIDTH(f)[c] / 2, h = F_HEIGHT(f)[c], yo = f[0x380 + c], top = 0;
        outline_t o, keep = { 0 };
        double score = 0;
        if (!F_DATA(f)[c] || !w || !h || w > MAXG || h > MAXG) continue;
        unpack(F_DATA(f)[c], w, h, a);
        moments_t g = ink_game(a, w, h);
        if (!g.n) continue;
        for (int i = 0; use && i < (c + 32 < 128 ? 1 : 2); i++) { /* Polish or western letters */
            if (!outline(dc, to_unicode(c + 32, k_cp[i]), best.sx, best.sy, &o)) continue;
            int x = (int)floor(g.x * SC - ink_outline(&o).x + o.x + 0.5);
            int y = (int)best.base + o.y - yo * SC;
            double s = likeness(&o, x, y, a, w, h);
            if (s > score) {
                free(keep.a);
                keep = o; keep.x = x; top = y; score = s;
            } else free(o.a);
        }
        sharp_t *q = &t->g[c];
        drawn++;
        if (score > 0.6 && (q->a = malloc(keep.w * keep.h))) {
            q->x = keep.x; q->y = top; q->w = keep.w; q->h = keep.h;
            for (int y = 0; y < q->h; y++)
                for (int x = 0; x < q->w; x++) q->a[y * q->w + x] = (BYTE)(keep.a[y * OROW(&keep) + x] * 255 / 64);
            real++;
        } else enlarge_letter(q, a, w, h);
        free(keep.a);
    }
    mod_log("font with line height %d: score %d%%, %d of %d letters from Comic Sans MS", t->line,
            (int)(best.score * 100), real, drawn);
    SelectObject(dc, old);
    if (best.font) DeleteObject(best.font);
    DeleteDC(dc);
}

static const sharp_t *find_sharp(BYTE *f, const BYTE *data)
{
    face_t *t = NULL;
    const BYTE *first = F_DATA(f)[0] ? F_DATA(f)[0] : F_DATA(f)['A' - 32];
    for (int i = 0; i < g_nfaces && !t; i++)
        if (g_faces[i].font == f && g_faces[i].data == first && g_faces[i].line == F_INT(f, F_LINE)) t = &g_faces[i];
    if (!t) {
        if (g_nfaces == sizeof g_faces / sizeof *g_faces) return NULL;
        t = &g_faces[g_nfaces++];
        build_face(t, f);
    }
    for (int c = 0; c < CHARS; c++)
        if (F_DATA(f)[c] == data && t->g[c].a) return &t->g[c];
    return NULL;
}

/* --- remembering what the game draws -------------------------------------- */
static void drop(int i)
{
    free(g_rec[i]);
    memmove(g_rec + i, g_rec + i + 1, (--g_nrec - i) * sizeof *g_rec);
}

static void remember(rec_t *r)
{
    /* the same letter again: only its place in the order changes */
    for (int i = g_nrec - 1; i >= 0; i--) {
        rec_t *q = g_rec[i];
        if (q->g == r->g && q->x == r->x && q->y == r->y && q->w == r->w && q->h == r->h && q->colour == r->colour && q->tip == r->tip
            && !memcmp(q->px, r->px, r->w * r->h * 4)) { drop(i); break; }
    }
    if (g_nrec == MAXREC) drop(0);
    g_rec[g_nrec++] = r;
}

static DWORD colour(const BYTE *f)
{
#define FULL(o) (DWORD)((F_INT(f, o) >> 5 & 31) * 255 / 31)
    return FULL(F_RED) << 16 | FULL(F_GREEN) << 8 | FULL(F_BLUE);
}

static void THISCALL h_glyph(BYTE *f, BYTE *s, BYTE *data, int w2, int h, int xo, int yo)
{
    WORD *px = S_PIXELS(s);
    int ox = F_INT(f, F_X) + xo, oy = F_INT(f, F_Y) + yo, pitch = S_PITCH(s);
    const int *clip = S_CLIP(s);
    int l = max(ox, max(0, clip[0])), t = max(oy, max(0, clip[1]));
    int r = min(ox + w2 / 2, min(pitch, clip[2])), b = min(oy + h, clip[3]);
    rec_t *q = NULL;
    BOOL tip = (BYTE *)px != g_main[0] && (BYTE *)px != g_main[1];
    if (g_on && px && l < r && t < b) {
        EnterCriticalSection(&g_lock);
        const sharp_t *g = find_sharp(f, data);
        LeaveCriticalSection(&g_lock);
        if (g) q = malloc(sizeof *q + (r - l) * (b - t) * 4);
        if (q) {
            *q = (rec_t){ .g = g, .x = l, .y = t, .w = r - l, .h = b - t, .ox = ox, .oy = oy, .colour = colour(f),
                         .tip = tip, .cut_r = r < ox + w2 / 2, .cut_b = b < oy + h };
            for (int y = 0; y < q->h; y++) memcpy(q->px + y * q->w, px + (t + y) * pitch + l, q->w * 2);
        }
    }
    o_glyph(f, s, data, w2, h, xo, yo);
    if (!q) return;
    WORD *after = q->px + q->w * q->h;
    for (int y = 0; y < q->h; y++) memcpy(after + y * q->w, px + (t + y) * pitch + l, q->w * 2);
    if (!memcmp(q->px, after, q->w * q->h * 2)) { free(q); return; }
    EnterCriticalSection(&g_lock);
    remember(q);
    LeaveCriticalSection(&g_lock);
}

/* --- the final picture ---------------------------------------------------- */

/* Is the letter still there? Pixels it did not change do not matter. */
static BOOL intact(const rec_t *r, const WORD *s, int pitch)
{
    const WORD *before = r->px, *after = before + r->w * r->h;
    for (int y = 0; y < r->h; y++, before += r->w, after += r->w)
        for (int x = 0; x < r->w; x++)
            if (before[x] != after[x] && s[(r->y + y) * pitch + r->x + x] != after[x]) return FALSE;
    return TRUE;
}

/* The name of the city above the clock is made on a surface of its own and then
 * copied to the bar. Find out where a letter went. */
static void find_label(int *at, const WORD *s, int pitch, int w, int h)
{
    rec_t *r = g_rec[*at];
    int x0 = r->x, y0 = r->y;
    /* slow, so not with every frame */
    if (r->tries++ > 3 && r->tries % 32) return;
    for (r->y = 512; r->y + r->h <= min(h, 550); r->y++)
        for (r->x = 260; r->x + r->w <= min(w, 356); r->x++)
            if (intact(r, s, pitch)) {
                /* the name is drawn again and again: replace the old letter */
                for (int i = *at - 1; i >= 0; i--) {
                    const rec_t *q = g_rec[i];
                    if (q->label && q->x == r->x && q->y == r->y) { drop(i); --*at; }
                }
                r->ox += r->x - x0;
                r->oy += r->y - y0;
                r->tip = FALSE;
                r->label = TRUE;
                return;
            }
    r->x = x0;
    r->y = y0;
}

/* Take the letters off s, which is a copy of the interface or of a tooltip, w
 * columns and h rows. */
void text_lift(WORD *s, int pitch, int w, int h, BOOL tip)
{
    if (!o_glyph) return;
    EnterCriticalSection(&g_lock);
    /* backwards, because letters overlap: what the last one covers comes first */
    for (int i = g_nrec - 1; i >= 0; i--) {
        rec_t *r = g_rec[i];
        if (r->tip && !tip && r->tries < 1000) find_label(&i, s, pitch, w, h);
        if (r->tip != tip) continue;
        r->lifted = g_on && r->x + r->w <= w && r->y + r->h <= h && intact(r, s, pitch);
        if (!r->lifted) {
            /* it may be on the other surface and come back with the next flip */
            if (++r->misses > (r->label ? 20000 : 8)) drop(i); /* a label is only copied again */
            continue;
        }
        r->misses = 0;
        if (tip) r->tries = 1000; /* belongs to a tooltip */
        const WORD *before = r->px, *after = before + r->w * r->h;
        for (int k = 0; k < r->w * r->h; k++)
            if (before[k] != after[k]) s[(r->y + k / r->w) * pitch + r->x + k % r->w] = before[k];
    }
    LeaveCriticalSection(&g_lock);
}

/* Draw them again. place turns the position of a letter into output pixels, or
 * returns FALSE if that spot is not shown. */
void text_draw(DWORD *d, int pitch, int w, int h, BOOL tip, BOOL (*place)(int *x, int *y))
{
    if (!o_glyph) return;
    EnterCriticalSection(&g_lock);
    for (int i = 0; i < g_nrec; i++) {
        const rec_t *r = g_rec[i];
        const sharp_t *g = r->g;
        int x = r->x, y = r->y;
        if (r->tip != tip || !r->lifted || !place(&x, &y)) continue;
        int gx = x + (r->ox - r->x) * SC + g->x, gy = y + (r->oy - r->y) * SC + g->y;
        /* a letter that is cut off stays so; others may be a little larger */
        int l = r->x > r->ox ? x : gx, t = r->y > r->oy ? y : gy;
        int e = r->cut_r ? x + r->w * SC : gx + g->w, b = r->cut_b ? y + r->h * SC : gy + g->h;
        e = min(e, gx + g->w); b = min(b, gy + g->h);
        l = max(0, max(l, gx)); t = max(0, max(t, gy)); e = min(w, e); b = min(h, b);
        int fr = r->colour >> 16, fg = r->colour >> 8 & 255, fb = r->colour & 255;
        for (int v = t; v < b; v++) {
            const BYTE *a = g->a + (v - gy) * g->w - gx;
            DWORD *o = d + v * pitch;
            for (int u = l; u < e; u++) {
                int k = a[u];
                if (!k) continue;
                k += k >> 7; /* 0-256 */
                int br = o[u] >> 16 & 255, bg = o[u] >> 8 & 255, bb = o[u] & 255;
                o[u] = (br + ((fr - br) * k >> 8)) << 16 | (bg + ((fg - bg) * k >> 8)) << 8 | (bb + ((fb - bb) * k >> 8));
            }
        }
    }
    LeaveCriticalSection(&g_lock);
}

void text_surfaces(const void *a, const void *b)
{
    g_main[0] = a;
    g_main[1] = b;
}

void text_set(int on) { g_on = on; }

/* The function is the same in all known builds, so it is found by its bytes. */
void text_init(void)
{
    static const BYTE k_start[] = { 0x55, 0x8b, 0xec, 0x83, 0xec, 0x30, 0x8b, 0x55, 0x08, 0x53, 0x56, 0x8b, 0xf1,
                                    0x8b, 0x42, 0x14, 0x33, 0xc9, 0x3b, 0xc1, 0x57 };
    BYTE *base = (BYTE *)GetModuleHandleA(NULL), *at = NULL;
    IMAGE_NT_HEADERS *nt = (void *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew);
    BYTE *p = base + nt->OptionalHeader.BaseOfCode, *end = p + nt->OptionalHeader.SizeOfCode - sizeof k_start;
    for (; p < end; p++) {
        if (*p != k_start[0] || memcmp(p, k_start, sizeof k_start)) continue;
        if (at) { mod_log("text function found twice, text is not changed"); return; }
        at = p;
    }
    if (!at) { mod_log("text function not found, text is not changed"); return; }
    InitializeCriticalSection(&g_lock);
    text_set(cfg_int("sharp_text", 1));
    o_glyph = (glyph_t)detour((DWORD)at, 6, h_glyph);
    mod_log("text function at %p", at);
}
