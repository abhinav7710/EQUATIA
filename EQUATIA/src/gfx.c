#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "gfx.h"
#include "font.h"

static inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
static inline int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

Rect rect_isect(Rect a, Rect b)
{
    int x0 = a.x > b.x ? a.x : b.x;
    int y0 = a.y > b.y ? a.y : b.y;
    int x1 = (a.x + a.w) < (b.x + b.w) ? (a.x + a.w) : (b.x + b.w);
    int y1 = (a.y + a.h) < (b.y + b.h) ? (a.y + a.h) : (b.y + b.h);
    if (x1 < x0) x1 = x0;
    if (y1 < y0) y1 = y0;
    return R(x0, y0, x1 - x0, y1 - y0);
}

uint32_t rgb(int r, int g, int b)
{
    return ((uint32_t)clampi(r, 0, 255) << 16) | ((uint32_t)clampi(g, 0, 255) << 8) | (uint32_t)clampi(b, 0, 255);
}

uint32_t mix(uint32_t a, uint32_t b, float t)
{
    t = clampf(t, 0.0f, 1.0f);
    int ar = (a >> 16) & 255, ag = (a >> 8) & 255, ab = a & 255;
    int br = (b >> 16) & 255, bg = (b >> 8) & 255, bb = b & 255;
    return rgb((int)(ar + (br - ar) * t + 0.5f), (int)(ag + (bg - ag) * t + 0.5f), (int)(ab + (bb - ab) * t + 0.5f));
}

uint32_t shade(uint32_t c, float k)
{
    return rgb((int)(((c >> 16) & 255) * k + 0.5f), (int)(((c >> 8) & 255) * k + 0.5f), (int)((c & 255) * k + 0.5f));
}

void cv_init(Canvas *c, int w, int h)
{
    c->w = w;
    c->h = h;
    c->px = calloc((size_t)w * h, sizeof(uint32_t));
    c->clip = R(0, 0, w, h);
}

void cv_free(Canvas *c)
{
    free(c->px);
    c->px = NULL;
    c->w = c->h = 0;
}

void cv_resize(Canvas *c, int w, int h)
{
    if (w < 1) w = 1;
    if (h < 1) h = 1;
    if (c->px && c->w == w && c->h == h) return;
    free(c->px);
    cv_init(c, w, h);
}

void cv_set_clip(Canvas *c, Rect r)
{
    c->clip = rect_isect(r, R(0, 0, c->w, c->h));
}

void cv_reset_clip(Canvas *c)
{
    c->clip = R(0, 0, c->w, c->h);
}

void cv_clear(Canvas *c, uint32_t col)
{
    size_t n = (size_t)c->w * c->h;
    for (size_t i = 0; i < n; i++) c->px[i] = col;
}

static inline void blend_px(uint32_t *p, uint32_t col, int a)
{
    if (a <= 0) return;
    if (a >= 255) { *p = col; return; }
    uint32_t d = *p;
    int dr = (d >> 16) & 255, dg = (d >> 8) & 255, db = d & 255;
    int sr = (col >> 16) & 255, sg = (col >> 8) & 255, sb = col & 255;
    dr += ((sr - dr) * a + 127) / 255;
    dg += ((sg - dg) * a + 127) / 255;
    db += ((sb - db) * a + 127) / 255;
    *p = ((uint32_t)dr << 16) | ((uint32_t)dg << 8) | (uint32_t)db;
}

void cv_blend(Canvas *c, int x, int y, uint32_t col, int a)
{
    if (x < c->clip.x || y < c->clip.y || x >= c->clip.x + c->clip.w || y >= c->clip.y + c->clip.h) return;
    blend_px(&c->px[(size_t)y * c->w + x], col, a);
}

void cv_fill(Canvas *c, Rect r, uint32_t col, int a)
{
    Rect q = rect_isect(r, c->clip);
    for (int y = q.y; y < q.y + q.h; y++) {
        uint32_t *row = c->px + (size_t)y * c->w;
        for (int x = q.x; x < q.x + q.w; x++) blend_px(&row[x], col, a);
    }
}

static inline float rr_dist(float px, float py, float cx, float cy, float hx, float hy, float r)
{
    float qx = fabsf(px - cx) - (hx - r);
    float qy = fabsf(py - cy) - (hy - r);
    float ox = qx > 0 ? qx : 0, oy = qy > 0 ? qy : 0;
    float inner = qx > qy ? qx : qy;
    if (inner > 0) inner = 0;
    return sqrtf(ox * ox + oy * oy) + inner - r;
}

static Rect bbox_of(Canvas *c, float x0, float y0, float x1, float y1)
{
    Rect b = R((int)floorf(x0), (int)floorf(y0), (int)ceilf(x1) - (int)floorf(x0) + 1, (int)ceilf(y1) - (int)floorf(y0) + 1);
    return rect_isect(b, c->clip);
}

void cv_rrect(Canvas *c, float x, float y, float w, float h, float r, uint32_t col, int a)
{
    if (w <= 0 || h <= 0) return;
    r = clampf(r, 0, fminf(w, h) * 0.5f);
    Rect b = bbox_of(c, x - 1, y - 1, x + w + 1, y + h + 1);
    float cx = x + w * 0.5f, cy = y + h * 0.5f;
    for (int j = b.y; j < b.y + b.h; j++)
        for (int i = b.x; i < b.x + b.w; i++) {
            float d = rr_dist(i + 0.5f, j + 0.5f, cx, cy, w * 0.5f, h * 0.5f, r);
            float cov = clampf(0.5f - d, 0, 1);
            if (cov > 0) blend_px(&c->px[(size_t)j * c->w + i], col, (int)(cov * a + 0.5f));
        }
}

void cv_rrect_stroke(Canvas *c, float x, float y, float w, float h, float r, float th, uint32_t col, int a)
{
    if (w <= 0 || h <= 0) return;
    r = clampf(r, 0, fminf(w, h) * 0.5f);
    Rect b = bbox_of(c, x - th - 1, y - th - 1, x + w + th + 1, y + h + th + 1);
    float cx = x + w * 0.5f, cy = y + h * 0.5f;
    for (int j = b.y; j < b.y + b.h; j++)
        for (int i = b.x; i < b.x + b.w; i++) {
            float d = rr_dist(i + 0.5f, j + 0.5f, cx, cy, w * 0.5f, h * 0.5f, r);
            float cov = clampf(th * 0.5f + 0.5f - fabsf(d), 0, 1);
            if (cov > 0) blend_px(&c->px[(size_t)j * c->w + i], col, (int)(cov * a + 0.5f));
        }
}

void cv_rrect_grad(Canvas *c, float x, float y, float w, float h, float r, uint32_t c0, uint32_t c1, int a)
{
    if (w <= 0 || h <= 0) return;
    r = clampf(r, 0, fminf(w, h) * 0.5f);
    Rect b = bbox_of(c, x - 1, y - 1, x + w + 1, y + h + 1);
    float cx = x + w * 0.5f, cy = y + h * 0.5f;
    for (int j = b.y; j < b.y + b.h; j++) {
        uint32_t col = mix(c0, c1, (j + 0.5f - y) / h);
        for (int i = b.x; i < b.x + b.w; i++) {
            float d = rr_dist(i + 0.5f, j + 0.5f, cx, cy, w * 0.5f, h * 0.5f, r);
            float cov = clampf(0.5f - d, 0, 1);
            if (cov > 0) blend_px(&c->px[(size_t)j * c->w + i], col, (int)(cov * a + 0.5f));
        }
    }
}

void cv_disc(Canvas *c, float cx, float cy, float r, uint32_t col, int a)
{
    Rect b = bbox_of(c, cx - r - 1, cy - r - 1, cx + r + 1, cy + r + 1);
    for (int j = b.y; j < b.y + b.h; j++)
        for (int i = b.x; i < b.x + b.w; i++) {
            float dx = i + 0.5f - cx, dy = j + 0.5f - cy;
            float cov = clampf(r + 0.5f - sqrtf(dx * dx + dy * dy), 0, 1);
            if (cov > 0) blend_px(&c->px[(size_t)j * c->w + i], col, (int)(cov * a + 0.5f));
        }
}

void cv_ring(Canvas *c, float cx, float cy, float r, float th, uint32_t col, int a)
{
    Rect b = bbox_of(c, cx - r - th - 1, cy - r - th - 1, cx + r + th + 1, cy + r + th + 1);
    for (int j = b.y; j < b.y + b.h; j++)
        for (int i = b.x; i < b.x + b.w; i++) {
            float dx = i + 0.5f - cx, dy = j + 0.5f - cy;
            float d = fabsf(sqrtf(dx * dx + dy * dy) - r);
            float cov = clampf(th * 0.5f + 0.5f - d, 0, 1);
            if (cov > 0) blend_px(&c->px[(size_t)j * c->w + i], col, (int)(cov * a + 0.5f));
        }
}

static inline float seg_dist(float px, float py, float x0, float y0, float dx, float dy, float inv)
{
    float t = ((px - x0) * dx + (py - y0) * dy) * inv;
    t = t < 0 ? 0 : (t > 1 ? 1 : t);
    float qx = x0 + dx * t - px, qy = y0 + dy * t - py;
    return sqrtf(qx * qx + qy * qy);
}

void cv_line(Canvas *c, float x0, float y0, float x1, float y1, float w, uint32_t col, int a)
{
    float hw = w * 0.5f;
    Rect b = bbox_of(c, fminf(x0, x1) - hw - 1, fminf(y0, y1) - hw - 1, fmaxf(x0, x1) + hw + 1, fmaxf(y0, y1) + hw + 1);
    float dx = x1 - x0, dy = y1 - y0;
    float len2 = dx * dx + dy * dy;
    float inv = len2 > 1e-9f ? 1.0f / len2 : 0;
    for (int j = b.y; j < b.y + b.h; j++)
        for (int i = b.x; i < b.x + b.w; i++) {
            float d = seg_dist(i + 0.5f, j + 0.5f, x0, y0, dx, dy, inv);
            float cov = clampf(hw + 0.5f - d, 0, 1);
            if (cov > 0) blend_px(&c->px[(size_t)j * c->w + i], col, (int)(cov * a + 0.5f));
        }
}

void cv_vgrad(Canvas *c, Rect r, uint32_t c0, uint32_t c1)
{
    Rect q = rect_isect(r, c->clip);
    for (int y = q.y; y < q.y + q.h; y++) {
        uint32_t col = mix(c0, c1, r.h > 1 ? (float)(y - r.y) / (r.h - 1) : 0);
        uint32_t *row = c->px + (size_t)y * c->w;
        for (int x = q.x; x < q.x + q.w; x++) row[x] = col;
    }
}

void cv_hgrad(Canvas *c, Rect r, uint32_t c0, uint32_t c1)
{
    Rect q = rect_isect(r, c->clip);
    for (int y = q.y; y < q.y + q.h; y++) {
        uint32_t *row = c->px + (size_t)y * c->w;
        for (int x = q.x; x < q.x + q.w; x++) row[x] = mix(c0, c1, r.w > 1 ? (float)(x - r.x) / (r.w - 1) : 0);
    }
}

int g_shadow_pct = 100;

void cv_shadow(Canvas *c, float x, float y, float w, float h, float r, float blur, int a)
{
    a = a * g_shadow_pct / 100;
    Rect b = bbox_of(c, x - blur - 1, y - blur - 1, x + w + blur + 1, y + h + blur + 1);
    float cx = x + w * 0.5f, cy = y + h * 0.5f;
    for (int j = b.y; j < b.y + b.h; j++)
        for (int i = b.x; i < b.x + b.w; i++) {
            float d = rr_dist(i + 0.5f, j + 0.5f, cx, cy, w * 0.5f, h * 0.5f, r);
            if (d >= blur) continue;
            float t = d <= 0 ? 1.0f : 1.0f - d / blur;
            float cov = t * t * (3 - 2 * t);
            int al = (int)(cov * a * (d <= 0 ? 0.6f : 1.0f));
            if (al > 0) blend_px(&c->px[(size_t)j * c->w + i], 0x000000, al);
        }
}

void cv_darken(Canvas *c, Rect r, uint32_t col, int a)
{
    cv_fill(c, r, col, a);
}

void cv_copy(Canvas *dst, const Canvas *src, int x, int y)
{
    Rect q = rect_isect(R(x, y, src->w, src->h), dst->clip);
    for (int j = q.y; j < q.y + q.h; j++) {
        const uint32_t *s = src->px + (size_t)(j - y) * src->w + (q.x - x);
        memcpy(dst->px + (size_t)j * dst->w + q.x, s, sizeof(uint32_t) * q.w);
    }
}

void mask_init(Mask *m, int w, int h)
{
    m->w = w;
    m->h = h;
    m->a = calloc((size_t)w * h, 1);
    m->x0 = m->y0 = 1 << 30;
    m->x1 = m->y1 = -(1 << 30);
}

void mask_free(Mask *m)
{
    free(m->a);
    m->a = NULL;
}

void mask_resize(Mask *m, int w, int h)
{
    if (m->a && m->w == w && m->h == h) return;
    free(m->a);
    mask_init(m, w, h);
}

void mask_clear(Mask *m)
{
    if (m->x1 < m->x0) return;
    for (int y = m->y0; y <= m->y1; y++) memset(m->a + (size_t)y * m->w + m->x0, 0, (size_t)(m->x1 - m->x0 + 1));
    m->x0 = m->y0 = 1 << 30;
    m->x1 = m->y1 = -(1 << 30);
}

void mask_capsule(Mask *m, float x0, float y0, float x1, float y1, float hw)
{
    int bx0 = (int)floorf(fminf(x0, x1) - hw - 1), bx1 = (int)ceilf(fmaxf(x0, x1) + hw + 1);
    int by0 = (int)floorf(fminf(y0, y1) - hw - 1), by1 = (int)ceilf(fmaxf(y0, y1) + hw + 1);
    if (bx0 < 0) bx0 = 0;
    if (by0 < 0) by0 = 0;
    if (bx1 >= m->w) bx1 = m->w - 1;
    if (by1 >= m->h) by1 = m->h - 1;
    if (bx1 < bx0 || by1 < by0) return;
    if (bx0 < m->x0) m->x0 = bx0;
    if (by0 < m->y0) m->y0 = by0;
    if (bx1 > m->x1) m->x1 = bx1;
    if (by1 > m->y1) m->y1 = by1;
    float dx = x1 - x0, dy = y1 - y0;
    float len2 = dx * dx + dy * dy;
    float inv = len2 > 1e-9f ? 1.0f / len2 : 0;
    for (int j = by0; j <= by1; j++) {
        uint8_t *row = m->a + (size_t)j * m->w;
        for (int i = bx0; i <= bx1; i++) {
            float d = seg_dist(i + 0.5f, j + 0.5f, x0, y0, dx, dy, inv);
            float cov = hw + 0.5f - d;
            if (cov <= 0) continue;
            int v = cov >= 1 ? 255 : (int)(cov * 255.0f);
            if (v > row[i]) row[i] = (uint8_t)v;
        }
    }
}

void mask_disc(Mask *m, float cx, float cy, float r)
{
    mask_capsule(m, cx, cy, cx, cy, r);
}

void mask_apply(Canvas *c, const Mask *m, uint32_t col, int a)
{
    if (m->x1 < m->x0) return;
    Rect q = rect_isect(R(m->x0, m->y0, m->x1 - m->x0 + 1, m->y1 - m->y0 + 1), c->clip);
    for (int j = q.y; j < q.y + q.h; j++) {
        const uint8_t *src = m->a + (size_t)j * m->w;
        uint32_t *dst = c->px + (size_t)j * c->w;
        for (int i = q.x; i < q.x + q.w; i++) {
            int v = src[i];
            if (!v) continue;
            blend_px(&dst[i], col, (v * a + 127) / 255);
        }
    }
}

typedef struct {
    int face, sz, sub;
    unsigned cp;
    int bx, by, w, h;
    uint8_t *a;
    int used;
} GEntry;

#define GCAP 8192

static GEntry gcache[GCAP];
static int gcount;
static uint8_t gamma_lut[256];
static int lut_ready;

static const int role_face[F_COUNT] = { 0, 1, 2, 3, 4 };
static const int role_fallback[F_COUNT] = { 5, 6, 6, 5, 5 };

void text_cache_flush(void)
{
    for (int i = 0; i < GCAP; i++) {
        if (gcache[i].used) free(gcache[i].a);
        gcache[i].used = 0;
        gcache[i].a = NULL;
    }
    gcount = 0;
}

static const GlyphDef *find_def(const FontFace *f, unsigned cp)
{
    int lo = 0, hi = f->count - 1;
    while (lo <= hi) {
        int mid = (lo + hi) / 2;
        unsigned v = f->glyphs[mid].cp;
        if (v == cp) return &f->glyphs[mid];
        if (v < cp) lo = mid + 1;
        else hi = mid - 1;
    }
    return NULL;
}

static const GlyphDef *lookup(int role, unsigned cp, int *face_out)
{
    int fi = role_face[role];
    const GlyphDef *g = find_def(&font_faces[fi], cp);
    if (g) { *face_out = fi; return g; }
    fi = role_fallback[role];
    g = find_def(&font_faces[fi], cp);
    if (g) { *face_out = fi; return g; }
    fi = role_face[role];
    g = find_def(&font_faces[fi], '?');
    *face_out = fi;
    return g;
}

typedef struct {
    float *a;
    int w, h, stride;
    float cx, cy, sx, sy;
} Rz;

static void acc_line(Rz *z, float x0, float y0, float x1, float y1)
{
    if (y0 == y1) return;
    float dir = 1.0f;
    if (y0 > y1) {
        float t = x0; x0 = x1; x1 = t;
        t = y0; y0 = y1; y1 = t;
        dir = -1.0f;
    }
    float dxdy = (x1 - x0) / (y1 - y0);
    float x = x0;
    int ys = y0 < 0 ? 0 : (int)y0;
    if (y0 < 0) x -= y0 * dxdy;
    int ye = (int)ceilf(y1);
    if (ye > z->h) ye = z->h;
    float maxx = (float)(z->w - 1);
    for (int y = ys; y < ye; y++) {
        float *row = z->a + (size_t)y * z->stride;
        float dy = fminf((float)(y + 1), y1) - fmaxf((float)y, y0);
        float xn = x + dxdy * dy;
        float d = dy * dir;
        float xa = x < xn ? x : xn, xb = x < xn ? xn : x;
        xa = clampf(xa, 0, maxx);
        xb = clampf(xb, 0, maxx);
        float xaf = floorf(xa);
        int xai = (int)xaf;
        float xbc = ceilf(xb);
        int xbi = (int)xbc;
        if (xbi <= xai + 1) {
            float xmf = 0.5f * (xa + xb) - xaf;
            row[xai] += d - d * xmf;
            row[xai + 1] += d * xmf;
        } else {
            float s = 1.0f / (xb - xa);
            float x0f = xa - xaf;
            float a0 = 0.5f * s * (1.0f - x0f) * (1.0f - x0f);
            float x1f = xb - xbc + 1.0f;
            float am = 0.5f * s * x1f * x1f;
            row[xai] += d * a0;
            if (xbi == xai + 2) {
                row[xai + 1] += d * (1.0f - a0 - am);
            } else {
                float a1 = s * (1.5f - x0f);
                row[xai + 1] += d * (a1 - a0);
                for (int xi = xai + 2; xi < xbi - 1; xi++) row[xi] += d * s;
                float a2 = a1 + (float)(xbi - xai - 3) * s;
                row[xbi - 1] += d * (1.0f - a2 - am);
            }
            row[xbi] += d * am;
        }
        x = xn;
    }
}

static void rz_to(Rz *z, float x, float y)
{
    acc_line(z, z->cx, z->cy, x, y);
    z->cx = x;
    z->cy = y;
}

static void rz_close(Rz *z)
{
    acc_line(z, z->cx, z->cy, z->sx, z->sy);
    z->cx = z->sx;
    z->cy = z->sy;
}

static void rz_quad(Rz *z, float x1, float y1, float x2, float y2)
{
    float x0 = z->cx, y0 = z->cy;
    float ddx = x0 - 2 * x1 + x2, ddy = y0 - 2 * y1 + y2;
    float dd = sqrtf(ddx * ddx + ddy * ddy);
    int n = (int)ceilf(sqrtf(dd * 5.0f));
    n = clampi(n, 1, 24);
    for (int i = 1; i <= n; i++) {
        float t = (float)i / n, u = 1 - t;
        rz_to(z, u * u * x0 + 2 * u * t * x1 + t * t * x2, u * u * y0 + 2 * u * t * y1 + t * t * y2);
    }
}

static void rz_cubic(Rz *z, float x1, float y1, float x2, float y2, float x3, float y3)
{
    float x0 = z->cx, y0 = z->cy;
    float ax = x0 - 2 * x1 + x2, ay = y0 - 2 * y1 + y2;
    float bx = x1 - 2 * x2 + x3, by = y1 - 2 * y2 + y3;
    float m = fmaxf(sqrtf(ax * ax + ay * ay), sqrtf(bx * bx + by * by));
    int n = (int)ceilf(sqrtf(m * 15.0f));
    n = clampi(n, 1, 24);
    for (int i = 1; i <= n; i++) {
        float t = (float)i / n, u = 1 - t;
        float b0 = u * u * u, b1 = 3 * u * u * t, b2 = 3 * u * t * t, b3 = t * t * t;
        rz_to(z, b0 * x0 + b1 * x1 + b2 * x2 + b3 * x3, b0 * y0 + b1 * y1 + b2 * y2 + b3 * y3);
    }
}

static void build_lut(void)
{
    for (int i = 0; i < 256; i++) gamma_lut[i] = (uint8_t)(255.0f * powf(i / 255.0f, 0.82f) + 0.5f);
    lut_ready = 1;
}

static GEntry *glyph_get(int role, float size, unsigned cp, int sub)
{
    int face;
    const GlyphDef *gd = lookup(role, cp, &face);
    if (!gd) return NULL;
    int sz = (int)(size * 16.0f + 0.5f);
    unsigned h = (unsigned)face * 2654435761u ^ (unsigned)sz * 40503u ^ cp * 2246822519u ^ (unsigned)sub * 3266489917u;
    unsigned idx = (h ^ (h >> 15)) & (GCAP - 1);
    for (int probe = 0; probe < GCAP; probe++) {
        GEntry *e = &gcache[(idx + probe) & (GCAP - 1)];
        if (!e->used) {
            if (gcount > GCAP * 6 / 10) {
                text_cache_flush();
                return glyph_get(role, size, cp, sub);
            }
            if (!lut_ready) build_lut();
            e->used = 1;
            e->face = face;
            e->sz = sz;
            e->cp = cp;
            e->sub = sub;
            gcount++;
            const FontFace *ff = &font_faces[face];
            float s = size / 2000.0f;
            float fx = sub * 0.25f;
            e->a = NULL;
            e->w = e->h = 0;
            e->bx = e->by = 0;
            if (gd->len > 0) {
                int ix0 = (int)floorf(gd->x0 * s + fx) - 1;
                int ix1 = (int)ceilf(gd->x1 * s + fx) + 1;
                int iy0 = (int)floorf(-gd->y1 * s) - 1;
                int iy1 = (int)ceilf(-gd->y0 * s) + 1;
                int w = ix1 - ix0, h2 = iy1 - iy0;
                if (w > 0 && h2 > 0 && w < 2048 && h2 < 2048) {
                    Rz z;
                    z.w = w;
                    z.h = h2;
                    z.stride = w + 2;
                    z.a = calloc((size_t)z.stride * h2 + 4, sizeof(float));
                    const short *op = ff->ops + gd->off;
                    int n = gd->len, i = 0;
                    int open = 0;
                    z.cx = z.cy = z.sx = z.sy = 0;
#define PX(v) ((float)(v) * s + fx - ix0)
#define PY(v) (-(float)(v) * s - iy0)
                    while (i < n) {
                        int o = op[i++];
                        if (o == 0) {
                            if (open) rz_close(&z);
                            z.cx = z.sx = PX(op[i]);
                            z.cy = z.sy = PY(op[i + 1]);
                            i += 2;
                            open = 1;
                        } else if (o == 1) {
                            rz_to(&z, PX(op[i]), PY(op[i + 1]));
                            i += 2;
                        } else if (o == 2) {
                            rz_quad(&z, PX(op[i]), PY(op[i + 1]), PX(op[i + 2]), PY(op[i + 3]));
                            i += 4;
                        } else {
                            rz_cubic(&z, PX(op[i]), PY(op[i + 1]), PX(op[i + 2]), PY(op[i + 3]), PX(op[i + 4]), PY(op[i + 5]));
                            i += 6;
                        }
                    }
                    if (open) rz_close(&z);
#undef PX
#undef PY
                    e->a = malloc((size_t)w * h2);
                    for (int y = 0; y < h2; y++) {
                        float acc = 0;
                        float *row = z.a + (size_t)y * z.stride;
                        for (int x = 0; x < w; x++) {
                            acc += row[x];
                            float v = fabsf(acc);
                            if (v > 1) v = 1;
                            e->a[(size_t)y * w + x] = gamma_lut[(int)(v * 255.0f + 0.5f)];
                        }
                    }
                    free(z.a);
                    e->w = w;
                    e->h = h2;
                    e->bx = ix0;
                    e->by = iy0;
                }
            }
            return e;
        }
        if (e->face == face && e->sz == sz && e->cp == cp && e->sub == sub) return e;
    }
    return NULL;
}

int utf8_next(const char **sp)
{
    const unsigned char *s = (const unsigned char *)*sp;
    unsigned c = *s;
    if (c == 0) return 0;
    int n = 1;
    unsigned cp = c;
    if (c >= 0xF0) { cp = c & 7; n = 4; }
    else if (c >= 0xE0) { cp = c & 15; n = 3; }
    else if (c >= 0xC0) { cp = c & 31; n = 2; }
    for (int i = 1; i < n; i++) {
        if ((s[i] & 0xC0) != 0x80) { n = i; break; }
        cp = (cp << 6) | (s[i] & 63);
    }
    *sp += n;
    return (int)cp;
}

int utf8_encode(unsigned cp, char *out)
{
    if (cp < 0x80) { out[0] = (char)cp; return 1; }
    if (cp < 0x800) { out[0] = (char)(0xC0 | (cp >> 6)); out[1] = (char)(0x80 | (cp & 63)); return 2; }
    if (cp < 0x10000) {
        out[0] = (char)(0xE0 | (cp >> 12));
        out[1] = (char)(0x80 | ((cp >> 6) & 63));
        out[2] = (char)(0x80 | (cp & 63));
        return 3;
    }
    out[0] = (char)(0xF0 | (cp >> 18));
    out[1] = (char)(0x80 | ((cp >> 12) & 63));
    out[2] = (char)(0x80 | ((cp >> 6) & 63));
    out[3] = (char)(0x80 | (cp & 63));
    return 4;
}

static float glyph_adv(int role, unsigned cp, float size)
{
    int face;
    const GlyphDef *gd = lookup(role, cp, &face);
    return gd ? gd->adv * size / 2000.0f : 0;
}

float text_width(int font, float size, const char *s)
{
    float w = 0;
    int cp;
    while ((cp = utf8_next(&s)) != 0) w += glyph_adv(font, (unsigned)cp, size);
    return w;
}

int text_fit(int font, float size, const char *s, float maxw)
{
    float w = 0;
    const char *p = s;
    while (*p) {
        const char *q = p;
        int cp = utf8_next(&q);
        w += glyph_adv(font, (unsigned)cp, size);
        if (w > maxw) break;
        p = q;
    }
    return (int)(p - s);
}

float font_ascent(int font, float size)
{
    return font_faces[role_face[font]].ascent * size / 2000.0f;
}

float font_height(int font, float size)
{
    const FontFace *f = &font_faces[role_face[font]];
    return (f->ascent - f->descent) * size / 2000.0f;
}

float text_baseline(Canvas *c, int font, float size, float x, float base, const char *s, uint32_t col, int a)
{
    float pen = x;
    int by = (int)floorf(base + 0.5f);
    int cp;
    while ((cp = utf8_next(&s)) != 0) {
        float adv = glyph_adv(font, (unsigned)cp, size);
        if (cp != ' ') {
            float fl = floorf(pen);
            int sub = (int)((pen - fl) * 4.0f);
            if (sub > 3) sub = 3;
            GEntry *g = glyph_get(font, size, (unsigned)cp, sub);
            if (g && g->a) {
                int gx = (int)fl + g->bx, gy = by + g->by;
                Rect q = rect_isect(R(gx, gy, g->w, g->h), c->clip);
                for (int j = q.y; j < q.y + q.h; j++) {
                    const uint8_t *src = g->a + (size_t)(j - gy) * g->w + (q.x - gx);
                    uint32_t *dst = c->px + (size_t)j * c->w;
                    for (int i = 0; i < q.w; i++) {
                        int v = src[i];
                        if (!v) continue;
                        blend_px(&dst[q.x + i], col, (v * a + 127) / 255);
                    }
                }
            }
        }
        pen += adv;
    }
    return pen - x;
}

float text_draw(Canvas *c, int font, float size, float x, float y_top, const char *s, uint32_t col, int a)
{
    return text_baseline(c, font, size, x, y_top + font_ascent(font, size), s, col, a);
}

float text_mid(Canvas *c, int font, float size, float x, float cy, const char *s, uint32_t col, int a)
{
    return text_baseline(c, font, size, x, cy + size * 0.364f, s, col, a);
}

float text_center(Canvas *c, int font, float size, Rect r, const char *s, uint32_t col, int a)
{
    float w = text_width(font, size, s);
    return text_mid(c, font, size, r.x + (r.w - w) * 0.5f, r.y + r.h * 0.5f, s, col, a);
}

static uint32_t crc_table[256];
static int crc_ready;

static uint32_t crc32_update(uint32_t crc, const uint8_t *buf, size_t n)
{
    if (!crc_ready) {
        for (uint32_t i = 0; i < 256; i++) {
            uint32_t c = i;
            for (int k = 0; k < 8; k++) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            crc_table[i] = c;
        }
        crc_ready = 1;
    }
    crc = ~crc;
    for (size_t i = 0; i < n; i++) crc = crc_table[(crc ^ buf[i]) & 255] ^ (crc >> 8);
    return ~crc;
}

typedef struct {
    uint8_t *b;
    size_t n, cap;
    uint32_t acc;
    int nb;
} BitW;

static void bw_byte(BitW *w, uint8_t v)
{
    if (w->n == w->cap) {
        w->cap = w->cap ? w->cap * 2 : 65536;
        w->b = realloc(w->b, w->cap);
    }
    w->b[w->n++] = v;
}

static void bw_bits(BitW *w, uint32_t v, int n)
{
    w->acc |= v << w->nb;
    w->nb += n;
    while (w->nb >= 8) {
        bw_byte(w, (uint8_t)(w->acc & 255));
        w->acc >>= 8;
        w->nb -= 8;
    }
}

static uint32_t bit_rev(uint32_t v, int n)
{
    uint32_t r = 0;
    for (int i = 0; i < n; i++) { r = (r << 1) | (v & 1); v >>= 1; }
    return r;
}

static void emit_sym(BitW *w, int sym)
{
    if (sym < 144) bw_bits(w, bit_rev(0x30 + sym, 8), 8);
    else if (sym < 256) bw_bits(w, bit_rev(0x190 + sym - 144, 9), 9);
    else if (sym < 280) bw_bits(w, bit_rev(sym - 256, 7), 7);
    else bw_bits(w, bit_rev(0xC0 + sym - 280, 8), 8);
}

static const int len_base[29] = { 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258 };
static const int len_ext[29] = { 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0 };
static const int dist_base[30] = { 1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577 };
static const int dist_ext[30] = { 0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13 };

static void deflate_fixed(BitW *w, const uint8_t *in, size_t n)
{
    enum { WIN = 32768, HBITS = 15 };
    int32_t *head = malloc(sizeof(int32_t) * (1 << HBITS));
    int32_t *prev = malloc(sizeof(int32_t) * WIN);
    for (int i = 0; i < (1 << HBITS); i++) head[i] = -1;
    bw_bits(w, 1, 1);
    bw_bits(w, 1, 2);
    size_t i = 0;
    while (i < n) {
        int best = 0, bestd = 0;
        uint32_t h = 0;
        if (i + 3 <= n) {
            h = ((in[i] << 10) ^ (in[i + 1] << 5) ^ in[i + 2]) & ((1 << HBITS) - 1);
            int32_t cand = head[h];
            int chain = 0;
            size_t maxlen = n - i < 258 ? n - i : 258;
            while (cand >= 0 && chain < 24 && i - (size_t)cand <= WIN) {
                size_t l = 0;
                while (l < maxlen && in[cand + l] == in[i + l]) l++;
                if ((int)l > best) { best = (int)l; bestd = (int)(i - (size_t)cand); if (l == maxlen) break; }
                int32_t nx = prev[cand & (WIN - 1)];
                if (nx >= cand) break;
                cand = nx;
                chain++;
            }
        }
        size_t adv = 1;
        if (best >= 3) {
            int li = 28;
            while (len_base[li] > best) li--;
            emit_sym(w, 257 + li);
            if (len_ext[li]) bw_bits(w, (uint32_t)(best - len_base[li]), len_ext[li]);
            int di = 29;
            while (dist_base[di] > bestd) di--;
            bw_bits(w, bit_rev((uint32_t)di, 5), 5);
            if (dist_ext[di]) bw_bits(w, (uint32_t)(bestd - dist_base[di]), dist_ext[di]);
            adv = (size_t)best;
        } else {
            emit_sym(w, in[i]);
        }
        for (size_t k = 0; k < adv; k++) {
            size_t p = i + k;
            if (p + 3 <= n) {
                uint32_t hh = ((in[p] << 10) ^ (in[p + 1] << 5) ^ in[p + 2]) & ((1 << HBITS) - 1);
                prev[p & (WIN - 1)] = head[hh];
                head[hh] = (int32_t)p;
            }
        }
        i += adv;
    }
    emit_sym(w, 256);
    if (w->nb > 0) bw_bits(w, 0, 8 - w->nb);
    free(head);
    free(prev);
}

static void put_be32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v;
}

static void write_chunk(FILE *f, const char *type, const uint8_t *data, size_t n)
{
    uint8_t hdr[8];
    put_be32(hdr, (uint32_t)n);
    memcpy(hdr + 4, type, 4);
    fwrite(hdr, 1, 8, f);
    uint32_t crc = crc32_update(0, (const uint8_t *)type, 4);
    if (n) {
        fwrite(data, 1, n, f);
        crc = crc32_update(crc ^ 0, data, n);
    }
    uint8_t tail[4];
    put_be32(tail, crc);
    fwrite(tail, 1, 4, f);
}

bool png_save(const char *path, const uint32_t *px, int w, int h)
{
    size_t stride = (size_t)w * 3 + 1;
    uint8_t *raw = malloc(stride * h);
    if (!raw) return false;
    for (int y = 0; y < h; y++) {
        uint8_t *row = raw + stride * y;
        row[0] = 1;
        uint8_t pr = 0, pg = 0, pb = 0;
        for (int x = 0; x < w; x++) {
            uint32_t c = px[(size_t)y * w + x];
            uint8_t r = (uint8_t)(c >> 16), g = (uint8_t)(c >> 8), b = (uint8_t)c;
            row[1 + x * 3] = (uint8_t)(r - pr);
            row[2 + x * 3] = (uint8_t)(g - pg);
            row[3 + x * 3] = (uint8_t)(b - pb);
            pr = r; pg = g; pb = b;
        }
    }
    BitW bw = {0};
    bw_byte(&bw, 0x78);
    bw_byte(&bw, 0x01);
    deflate_fixed(&bw, raw, stride * h);
    uint32_t a = 1, b = 0;
    for (size_t i = 0; i < stride * h; i++) {
        a = (a + raw[i]) % 65521;
        b = (b + a) % 65521;
    }
    uint8_t ad[4];
    put_be32(ad, (b << 16) | a);
    for (int i = 0; i < 4; i++) bw_byte(&bw, ad[i]);
    free(raw);
    FILE *f = fopen(path, "wb");
    if (!f) { free(bw.b); return false; }
    static const uint8_t sig[8] = { 137, 80, 78, 71, 13, 10, 26, 10 };
    fwrite(sig, 1, 8, f);
    uint8_t ihdr[13];
    put_be32(ihdr, (uint32_t)w);
    put_be32(ihdr + 4, (uint32_t)h);
    ihdr[8] = 8; ihdr[9] = 2; ihdr[10] = 0; ihdr[11] = 0; ihdr[12] = 0;
    write_chunk(f, "IHDR", ihdr, 13);
    write_chunk(f, "IDAT", bw.b, bw.n);
    write_chunk(f, "IEND", NULL, 0);
    fclose(f);
    free(bw.b);
    return true;
}
