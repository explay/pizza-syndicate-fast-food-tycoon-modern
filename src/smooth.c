/* Picture clean-up in 32-bit colour. It only removes what 16-bit graphics of
 * 1999 needed as a trick, and leaves the drawing itself alone:
 *  1. dedither: faint dither patterns in gradients are averaged, and
 *     checkerboard "transparent" shadows become really transparent
 *  2. double_rows: doubles the size, blending the corners of diagonal edges
 *     (the edge rule is the one of the xBR filter, reduced to one test for
 *     each point where four pixels meet) */
#include "mod.h"
#include <emmintrin.h>
#include <stdlib.h>

#define FAINT 12    /* largest difference per channel that counts as dither */
#define ALIKE 56    /* the same for the two halves of a checkerboard */

typedef __m128i V;

static inline V load(const DWORD *p) { return _mm_loadu_si128((const V *)p); }
static inline V diff(V a, V b) { return _mm_or_si128(_mm_subs_epu8(a, b), _mm_subs_epu8(b, a)); }
/* all ones in every pixel where no channel of d is above t */
static inline V within(V d, V t) { return _mm_cmpeq_epi32(_mm_subs_epu8(d, t), _mm_setzero_si128()); }
static inline V pick(V m, V a, V b) { return _mm_or_si128(_mm_and_si128(m, a), _mm_andnot_si128(m, b)); }
#define AVG _mm_avg_epu8

static void widen_row(DWORD *d, const WORD *s, int n)
{
    int x = 0;
    const V r = _mm_set1_epi32(0xf80000), g = _mm_set1_epi32(0xfc00), b = _mm_set1_epi32(0xf8);
    for (; x + 8 <= n; x += 8) {
        V v = _mm_loadu_si128((const V *)(s + x)), z = _mm_setzero_si128();
        V h[2] = { _mm_unpacklo_epi16(v, z), _mm_unpackhi_epi16(v, z) };
        for (int i = 0; i < 2; i++) {
            V c = _mm_or_si128(_mm_or_si128(_mm_and_si128(_mm_slli_epi32(h[i], 8), r),
                                            _mm_and_si128(_mm_slli_epi32(h[i], 5), g)),
                               _mm_and_si128(_mm_slli_epi32(h[i], 3), b));
            /* repeat the top bits below, so that white stays white */
            c = _mm_or_si128(c, _mm_and_si128(_mm_srli_epi32(c, 5), _mm_set1_epi32(0x070007)));
            c = _mm_or_si128(c, _mm_and_si128(_mm_srli_epi32(c, 6), _mm_set1_epi32(0x000300)));
            _mm_storeu_si128((V *)(d + x + i * 4), c);
        }
    }
    for (; x < n; x++) d[x] = RGB32(s[x]);
}

/* c is the row, u and l its neighbours; all readable from -1 to n + 3.
 * dots: also soften single dots, which make up the edges of shadows in the
 * city. Not for the interface, where they can be punctuation. */
static void dedither_row(DWORD *d, const DWORD *u, const DWORD *c, const DWORD *l, int n, BOOL dots)
{
    const V faint = _mm_set1_epi32(FAINT * 0x010101), alike = _mm_set1_epi32(ALIKE * 0x010101);
    for (int x = 0; x < n; x += 4) {
        V e = load(c + x);
        V o[4] = { load(u + x), load(l + x), load(c + x - 1), load(c + x + 1) };
        V k[4] = { load(u + x - 1), load(l + x + 1), load(u + x + 1), load(l + x - 1) };
        V os = AVG(AVG(o[0], o[1]), AVG(o[2], o[3]));
        V ks = AVG(e, AVG(AVG(k[0], k[1]), AVG(k[2], k[3])));
        V m = within(diff(o[0], o[1]), alike);
        m = _mm_and_si128(m, within(diff(o[2], o[3]), alike));
        m = _mm_and_si128(m, within(diff(o[0], o[2]), alike));
        for (int i = 0; i < 4 && !dots; i++) m = _mm_and_si128(m, within(diff(k[i], e), alike));
        if (dots) ks = e;
        m = _mm_andnot_si128(within(diff(os, e), alike), m); /* low contrast is texture */
        for (int i = 0; i < 4; i++) {
            o[i] = pick(within(diff(o[i], e), faint), o[i], e);
            k[i] = pick(within(diff(k[i], e), faint), k[i], e);
        }
        V f = AVG(AVG(e, AVG(AVG(k[0], k[1]), AVG(k[2], k[3]))), AVG(AVG(o[0], o[1]), AVG(o[2], o[3])));
        _mm_storeu_si128((V *)(d + x), pick(m, AVG(ks, os), f));
    }
}

static inline V dist(const DWORD *a, const DWORD *b)
{
    const V ff = _mm_set1_epi32(255);
    V d = diff(load(a), load(b));
    /* green counts twice, close to how bright it looks */
    return _mm_add_epi32(_mm_add_epi32(_mm_and_si128(d, ff), _mm_and_si128(_mm_srli_epi32(d, 16), ff)),
                         _mm_slli_epi32(_mm_and_si128(_mm_srli_epi32(d, 8), ff), 1));
}

/* For each point between the rows b and c (point x lies left of pixel x):
 * +1 = an edge runs like "/", -1 = like "\", 0 = none. a, b, c, d are
 * consecutive rows, readable from -2 to n + 5. */
static void edge_row(int *e, const DWORD *a, const DWORD *b, const DWORD *c, const DWORD *d, int n, BOOL strict)
{
    const int half = strict ? 0 : 1;
    for (int x = 0; x <= n; x += 4) {
        const DWORD *A = a + x, *B = b + x, *C = c + x, *D = d + x;
        V s = _mm_slli_epi32(dist(C - 1, B), 2), t = _mm_slli_epi32(dist(B - 1, C), 2);
        s = _mm_add_epi32(s, _mm_add_epi32(dist(B - 1, A), dist(C - 2, B - 1)));
        s = _mm_add_epi32(s, _mm_add_epi32(dist(C, B + 1), dist(D - 1, C)));
        t = _mm_add_epi32(t, _mm_add_epi32(dist(B - 2, C - 1), dist(C - 1, D)));
        t = _mm_add_epi32(t, _mm_add_epi32(dist(A - 1, B), dist(B, C + 1)));
        /* a real edge is clear in one direction; textures are undecided */
        const V least = _mm_set1_epi32(48);
        V up = _mm_cmpgt_epi32(t, _mm_add_epi32(_mm_add_epi32(s, _mm_srli_epi32(s, half)), least));
        V dn = _mm_cmpgt_epi32(s, _mm_add_epi32(_mm_add_epi32(t, _mm_srli_epi32(t, half)), least));
        _mm_storeu_si128((V *)(e + x), _mm_sub_epi32(dn, up));
    }
}

/* One corner: c blended with the neighbour (h or v) that is closer to it. */
static inline V corner(V c, V h, V v, V nearer_h, V edge)
{
    V n = pick(nearer_h, h, v);
    return pick(edge, AVG(c, n), c);
}

/* Double the row c into d0 and d1. eu and el are the edges above and below. */
static void double_row(DWORD *d0, DWORD *d1, const DWORD *u, const DWORD *c, const DWORD *l,
                const int *eu, const int *el, int n)
{
    const V one = _mm_set1_epi32(1), neg = _mm_set1_epi32(-1);
    for (int x = 0; x < n; x += 4) {
        V e = load(c + x), up = load(u + x), dn = load(l + x), lf = load(c + x - 1), rt = load(c + x + 1);
        V du = dist(c + x, u + x), dd = dist(c + x, l + x);
        V dl = dist(c + x, c + x - 1), dr = dist(c + x, c + x + 1);
#define IS(p, v) _mm_cmpeq_epi32(_mm_loadu_si128((const V *)(p)), v)
        V tl = corner(e, lf, up, _mm_cmpgt_epi32(du, dl), IS(eu + x, one));
        V tr = corner(e, rt, up, _mm_cmpgt_epi32(du, dr), IS(eu + x + 1, neg));
        V bl = corner(e, lf, dn, _mm_cmpgt_epi32(dd, dl), IS(el + x, neg));
        V br = corner(e, rt, dn, _mm_cmpgt_epi32(dd, dr), IS(el + x + 1, one));
#undef IS
        _mm_storeu_si128((V *)(d0 + x * 2), _mm_unpacklo_epi32(tl, tr));
        _mm_storeu_si128((V *)(d0 + x * 2 + 4), _mm_unpackhi_epi32(tl, tr));
        _mm_storeu_si128((V *)(d1 + x * 2), _mm_unpacklo_epi32(bl, br));
        _mm_storeu_si128((V *)(d1 + x * 2 + 4), _mm_unpackhi_epi32(bl, br));
    }
}

/* --- worker threads ------------------------------------------------------- */
#define MAXT 8
static HANDLE g_go[MAXT], g_done[MAXT];
static void (*volatile g_job)(int part, int parts);
static int g_parts;

static DWORD WINAPI worker(void *p)
{
    int i = (int)p;
    for (;;) {
        WaitForSingleObject(g_go[i], INFINITE);
        g_job(i, g_parts);
        SetEvent(g_done[i]);
    }
    return 0;
}

/* Run job(part, parts) for all parts at once and wait for the end. */
void run_parallel(void (*job)(int part, int parts))
{
    if (!g_parts) {
        SYSTEM_INFO si;
        GetSystemInfo(&si);
        int n = max(1, min(MAXT, (int)si.dwNumberOfProcessors / 2));
        for (int i = 1; i < n; i++) {
            g_go[i] = CreateEventA(NULL, FALSE, FALSE, NULL);
            g_done[i] = CreateEventA(NULL, FALSE, FALSE, NULL);
            HANDLE h = g_go[i] && g_done[i] ? CreateThread(NULL, 0, worker, (void *)i, 0, NULL) : NULL;
            if (!h) { n = i; break; } /* do with fewer, or wait for it forever */
            CloseHandle(h);
        }
        g_parts = n;
    }
    g_job = job;
    for (int i = 1; i < g_parts; i++) SetEvent(g_go[i]);
    job(0, g_parts);
    if (g_parts > 1) WaitForMultipleObjects(g_parts - 1, g_done + 1, TRUE, INFINITE);
}

/* --- layers --------------------------------------------------------------- */
static int g_smooth = 1, g_version = 1;

void video_set_smooth(int on) { g_smooth = on; g_version++; }

static layer_t *g_l;
static const WORD *g_s;
static int g_pitch;
static BOOL g_is_city;

#define FROM(n) ((n) * part / parts)
#define TO(n) ((n) * (part + 1) / parts)
#define CLAMP(y) max(0, min(l->h - 1, y))
#define SRC(y) (l->src + (y) * l->stride + 8)

static void pad(DWORD *p, int n)
{
    for (int i = 1; i <= 4; i++) p[-i] = p[0];
    for (int i = 0; i < 8; i++) p[n + i] = p[n - 1];
}

static void job_widen(int part, int parts)
{
    layer_t *l = g_l;
    DWORD t[4096];
    for (int y = FROM(l->h); y < TO(l->h); y++) {
        widen_row(t, g_s + y * g_pitch, l->w);
        if (!l->changed[y] && !memcmp(t, SRC(y), l->w * 4)) continue;
        memcpy(SRC(y), t, l->w * 4);
        pad(SRC(y), l->w);
        l->changed[y] = 1;
    }
}

static void job_clean(int part, int parts)
{
    layer_t *l = g_l;
    BYTE *done = l->changed + l->h;
    for (int y = FROM(l->h); y < TO(l->h); y++) {
        int a = CLAMP(y - 1), b = CLAMP(y + 1);
        done[y] = l->changed[a] | l->changed[y] | l->changed[b];
        if (!done[y]) continue;
        if (g_smooth) dedither_row(layer_row(l, y), SRC(a), SRC(y), SRC(b), l->w, g_is_city);
        else memcpy(layer_row(l, y), SRC(y), l->w * 4);
        pad(layer_row(l, y), l->w);
    }
}

static void job_double(int part, int parts)
{
    layer_t *l = g_l;
    const BYTE *done = l->changed + l->h;
    int e[2][4096], have = -1; /* e[y & 1]: edges above row y */
    if (!g_smooth) memset(e, 0, sizeof e);
#define ROW(y) layer_row(l, CLAMP(y))
#define EDGES(y) edge_row(e[(y) & 1], ROW((y) - 2), ROW((y) - 1), ROW(y), ROW((y) + 1), l->w, g_is_city)
    for (int y = FROM(l->h); y < TO(l->h); y++) {
        BOOL any = FALSE;
        for (int i = -2; i <= 2; i++) any |= done[CLAMP(y + i)];
        if (!any) continue;
        if (g_smooth) {
            if (have != y) EDGES(y);
            EDGES(y + 1);
            have = y + 1;
        }
        double_row(layer_out(l, y * 2), layer_out(l, y * 2 + 1), ROW(y - 1), ROW(y), ROW(y + 1),
                   e[y & 1], e[(y + 1) & 1], l->w);
    }
}

void layer_update(layer_t *l, const WORD *s, int pitch, int w, int h, BOOL city, BOOL twice)
{
    int stride = (w + 16 + 7) & ~7, version = g_version * 2 + twice;
    if (w != l->w || h != l->h || version != l->version) {
        if (stride * (h + 1) > l->room) {
            l->room = stride * (h + 1);
            free(l->src); free(l->row); free(l->out); free(l->changed);
            l->src = malloc(l->room * 4);
            l->row = malloc(l->room * 4);
            l->out = malloc(l->room * 16);
            l->changed = NULL;
        }
        l->changed = realloc(l->changed, h * 2);
        l->w = w; l->h = h; l->stride = stride; l->version = version;
        memset(l->changed, 1, h);
    } else memset(l->changed, 0, h);
    g_l = l; g_s = s; g_pitch = pitch; g_is_city = city;
    run_parallel(job_widen);
    run_parallel(job_clean);
    if (twice) run_parallel(job_double);
}
