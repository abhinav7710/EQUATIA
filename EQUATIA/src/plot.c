#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "app.h"

#define PI 3.14159265358979323846

typedef struct { float x0, y0, x1, y1; } Seg;

static Mask g_mask;
static Seg *g_segs;
static int g_nsegs, g_capsegs;
static double g_dash_pos;
static int g_style;
static int g_w, g_h;

static uint32_t row_color(uint32_t c)
{
    if (theme_cur()->dark) return c;
    return shade(c, 0.78f);
}

static void seg_push(float x0, float y0, float x1, float y1)
{
    if (g_nsegs == g_capsegs) {
        g_capsegs = g_capsegs ? g_capsegs * 2 : 8192;
        g_segs = realloc(g_segs, sizeof(Seg) * (size_t)g_capsegs);
    }
    Seg *s = &g_segs[g_nsegs++];
    s->x0 = x0; s->y0 = y0; s->x1 = x1; s->y1 = y1;
}

static bool clip_line(double *x0, double *y0, double *x1, double *y1, double xmin, double ymin, double xmax, double ymax)
{
    double t0 = 0, t1 = 1, dx = *x1 - *x0, dy = *y1 - *y0;
    double p[4] = { -dx, dx, -dy, dy };
    double q[4] = { *x0 - xmin, xmax - *x0, *y0 - ymin, ymax - *y0 };
    for (int i = 0; i < 4; i++) {
        if (p[i] == 0) { if (q[i] < 0) return false; }
        else {
            double r = q[i] / p[i];
            if (p[i] < 0) { if (r > t1) return false; if (r > t0) t0 = r; }
            else { if (r < t0) return false; if (r < t1) t1 = r; }
        }
    }
    double ax = *x0, ay = *y0;
    *x0 = ax + t0 * dx; *y0 = ay + t0 * dy;
    *x1 = ax + t1 * dx; *y1 = ay + t1 * dy;
    return true;
}

static void emit(double x0, double y0, double x1, double y1)
{
    if (!clip_line(&x0, &y0, &x1, &y1, -40, -40, g_w + 40, g_h + 40)) {
        double dx = x1 - x0, dy = y1 - y0;
        g_dash_pos += sqrt(dx * dx + dy * dy);
        return;
    }
    if (g_style == ST_SOLID) { seg_push((float)x0, (float)y0, (float)x1, (float)y1); return; }
    double dx = x1 - x0, dy = y1 - y0;
    double len = sqrt(dx * dx + dy * dy);
    if (len < 1e-9) return;
    double on = g_style == ST_DASHED ? PF(9) : PF(0.6), off = g_style == ST_DASHED ? PF(6) : PF(5.5);
    double period = on + off;
    double pos = 0;
    while (pos < len) {
        double ph = fmod(g_dash_pos + pos, period);
        if (ph < on) {
            double run = fmin(on - ph, len - pos);
            double a = pos / len, b = (pos + run) / len;
            seg_push((float)(x0 + dx * a), (float)(y0 + dy * a), (float)(x0 + dx * b), (float)(y0 + dy * b));
            pos += run + 1e-6;
        } else {
            pos += period - ph + 1e-6;
        }
    }
    g_dash_pos += len;
}

typedef struct {
    const View *v;
    int w, h;
    const Row *row;
    int mode;
} TC;

typedef bool (*PtFn)(const TC *tc, double u, double *px, double *py);

static bool scr_ok(double *px, double *py)
{
    if (!isfinite(*px) || !isfinite(*py)) return false;
    if (fabs(*px) > 1e9 || fabs(*py) > 1e9) return false;
    return true;
}

static bool pt_explicit(const TC *tc, double u, double *px, double *py)
{
    double y = row_eval_y(tc->row, u);
    if (isnan(y) || isinf(y)) return false;
    *px = view_px(tc->v, u, tc->w);
    *py = view_py(tc->v, y, tc->h);
    return scr_ok(px, py);
}

static bool pt_explicit_x(const TC *tc, double u, double *px, double *py)
{
    double x = row_eval_x(tc->row, u);
    if (isnan(x) || isinf(x)) return false;
    *px = view_px(tc->v, x, tc->w);
    *py = view_py(tc->v, u, tc->h);
    return scr_ok(px, py);
}

static bool pt_param(const TC *tc, double u, double *px, double *py)
{
    const Row *r = tc->row;
    env.v[SLOT_T] = u;
    if (r->p.restrict_ && ev(r->p.restrict_) == 0.0) return false;
    double x = ev(r->p.a), y = ev(r->p.b);
    if (!isfinite(x) || !isfinite(y)) return false;
    *px = view_px(tc->v, x, tc->w);
    *py = view_py(tc->v, y, tc->h);
    return scr_ok(px, py);
}

static bool pt_polar(const TC *tc, double u, double *px, double *py)
{
    const Row *r = tc->row;
    env.v[SLOT_THETA] = env.deg ? u * 57.29577951308232 : u;
    if (r->p.restrict_ && ev(r->p.restrict_) == 0.0) return false;
    double rr = ev(r->p.a);
    if (!isfinite(rr)) return false;
    *px = view_px(tc->v, rr * cos(u), tc->w);
    *py = view_py(tc->v, rr * sin(u), tc->h);
    return scr_ok(px, py);
}

typedef struct {
    const TC *tc;
    PtFn fn;
    double lim2;
} Tr;

static bool offscreen_same_side(double xa, double ya, double xb, double yb)
{
    const double m = 30;
    if (xa < -m && xb < -m) return true;
    if (ya < -m && yb < -m) return true;
    if (xa > g_w + m && xb > g_w + m) return true;
    if (ya > g_h + m && yb > g_h + m) return true;
    return false;
}

static void tr_seg(Tr *t, double ua, double xa, double ya, bool oka, double ub, double xb, double yb, bool okb, int depth)
{
    const int MAXD = 20;
    if (!oka && !okb) {
        if (depth < 2) {
            double um = 0.5 * (ua + ub), xm, ym;
            if (t->fn(t->tc, um, &xm, &ym)) {
                tr_seg(t, ua, xa, ya, false, um, xm, ym, true, depth + 1);
                tr_seg(t, um, xm, ym, true, ub, xb, yb, false, depth + 1);
            }
        }
        return;
    }
    if (oka != okb) {
        double lu = oka ? ua : ub, bu = oka ? ub : ua;
        double lx = oka ? xa : xb, ly = oka ? ya : yb;
        for (int i = 0; i < 40; i++) {
            double mu = 0.5 * (lu + bu), mx, my;
            if (mu == lu || mu == bu) break;
            if (t->fn(t->tc, mu, &mx, &my)) { lu = mu; lx = mx; ly = my; }
            else bu = mu;
        }
        if (oka) emit(xa, ya, lx, ly);
        else emit(lx, ly, xb, yb);
        return;
    }
    if (offscreen_same_side(xa, ya, xb, yb) && depth > 0) return;
    double dx = xb - xa, dy = yb - ya, d2 = dx * dx + dy * dy;
    double um = 0.5 * (ua + ub), xm, ym;
    bool okm = t->fn(t->tc, um, &xm, &ym);
    if (!okm) {
        if (depth >= MAXD) return;
        tr_seg(t, ua, xa, ya, true, um, xm, ym, false, depth + 1);
        tr_seg(t, um, xm, ym, false, ub, xb, yb, true, depth + 1);
        return;
    }
    if (depth >= MAXD) {
        if (d2 < t->lim2) { emit(xa, ya, xm, ym); emit(xm, ym, xb, yb); }
        return;
    }
    double len = sqrt(d2);
    double dev = len > 1e-9 ? fabs((xm - xa) * dy - (ym - ya) * dx) / len : hypot(xm - xa, ym - ya);
    bool split = dev > 0.08 || d2 > 28.0 * 28.0 * g_scale * g_scale;
    if (!split && d2 > 1.0) {
        double along = ((xm - xa) * dx + (ym - ya) * dy) / d2;
        if (along < 0.2 || along > 0.8) split = true;
    }
    if (split) {
        tr_seg(t, ua, xa, ya, true, um, xm, ym, true, depth + 1);
        tr_seg(t, um, xm, ym, true, ub, xb, yb, true, depth + 1);
    } else {
        emit(xa, ya, xm, ym);
        emit(xm, ym, xb, yb);
    }
}

static void trace_curve(const TC *tc, PtFn fn, double u0, double u1, int n0)
{
    Tr t = { tc, fn, (double)g_w * g_w * 0.25 };
    double pu = u0, px = 0, py = 0;
    bool pok = fn(tc, pu, &px, &py);
    for (int i = 1; i <= n0; i++) {
        double u = u0 + (u1 - u0) * i / n0, x = 0, y = 0;
        bool ok = fn(tc, u, &x, &y);
        tr_seg(&t, pu, px, py, pok, u, x, y, ok, 0);
        pu = u; px = x; py = y; pok = ok;
    }
}

static void raster_segs(float hw)
{
    for (int i = 0; i < g_nsegs; i++) mask_capsule(&g_mask, g_segs[i].x0, g_segs[i].y0, g_segs[i].x1, g_segs[i].y1, hw);
}

static void flush_curve(Canvas *cv, const Row *r, bool fast, int alpha)
{
    if (g_nsegs == 0) return;
    float hw = PF(r->width) * 0.5f * app.set.line_w;
    uint32_t col = row_color(r->color);
    bool dots = g_style == ST_DOTTED;
    if (app.set.glow && theme_cur()->dark && !fast) {
        raster_segs(hw * 3.4f);
        mask_apply(cv, &g_mask, col, 34);
        mask_clear(&g_mask);
    }
    raster_segs(dots ? hw * 1.15f : hw);
    mask_apply(cv, &g_mask, col, alpha);
    mask_clear(&g_mask);
    g_nsegs = 0;
}

static void draw_explicit(Canvas *cv, const View *v, const Row *r, bool fast, bool swap)
{
    TC tc = { v, g_w, g_h, r, 0 };
    g_nsegs = 0;
    g_dash_pos = 0;
    g_style = r->style;
    int n0 = swap ? g_h / 2 : g_w / 2;
    if (n0 < 32) n0 = 32;
    if (fast) n0 = n0 * 2 / 3;
    if (!swap) {
        double x0 = view_x(v, -20, g_w), x1 = view_x(v, g_w + 20, g_w);
        trace_curve(&tc, pt_explicit, x0, x1, n0);
    } else {
        double y1 = view_y(v, -20, g_h), y0 = view_y(v, g_h + 20, g_h);
        trace_curve(&tc, pt_explicit_x, y0, y1, n0);
    }
    flush_curve(cv, r, fast, 255);
}

static void draw_parametric(Canvas *cv, const View *v, const Row *r, bool fast)
{
    TC tc = { v, g_w, g_h, r, 0 };
    g_nsegs = 0;
    g_dash_pos = 0;
    g_style = r->style;
    double lo = -10, hi = 10;
    row_restrict_range(r, SLOT_T, &lo, &hi);
    if (hi < lo) return;
    int n0 = (int)((hi - lo) * 40);
    if (n0 < 300) n0 = 300;
    if (n0 > 5000) n0 = 5000;
    if (fast) n0 /= 2;
    trace_curve(&tc, pt_param, lo, hi, n0);
    flush_curve(cv, r, fast, 255);
}

static void draw_polar(Canvas *cv, const View *v, const Row *r, bool fast)
{
    TC tc = { v, g_w, g_h, r, 0 };
    g_nsegs = 0;
    g_dash_pos = 0;
    g_style = r->style;
    double lo = 0, hi = env.deg ? 1080.0 : 6.0 * PI;
    row_restrict_range(r, SLOT_THETA, &lo, &hi);
    if (env.deg) { lo *= PI / 180.0; hi *= PI / 180.0; }
    if (hi < lo) return;
    int n0 = (int)((hi - lo) * 60);
    if (n0 < 400) n0 = 400;
    if (n0 > 8000) n0 = 8000;
    if (fast) n0 /= 2;
    trace_curve(&tc, pt_polar, lo, hi, n0);
    flush_curve(cv, r, fast, 255);
}

static double *g_grid;
static size_t g_grid_cap;

static void ms_cell(double v0, double v1, double v2, double v3, double x0, double y0, double s)
{
    double px[4], py[4];
    int n = 0;
    bool s0 = v0 > 0, s1 = v1 > 0, s2 = v2 > 0, s3 = v3 > 0;
    if (s0 != s1) { double t = v0 / (v0 - v1); px[n] = x0 + t * s; py[n] = y0; n++; }
    if (s1 != s3) { double t = v1 / (v1 - v3); px[n] = x0 + s; py[n] = y0 + t * s; n++; }
    if (s3 != s2) { double t = v2 / (v2 - v3); px[n] = x0 + t * s; py[n] = y0 + s; n++; }
    if (s2 != s0) { double t = v0 / (v0 - v2); px[n] = x0; py[n] = y0 + t * s; n++; }
    if (n == 2) emit(px[0], py[0], px[1], py[1]);
    else if (n == 4) {
        double c = 0.25 * (v0 + v1 + v2 + v3);
        if ((c > 0) == s0) {
            emit(px[0], py[0], px[1], py[1]);
            emit(px[2], py[2], px[3], py[3]);
        } else {
            emit(px[3], py[3], px[0], py[0]);
            emit(px[1], py[1], px[2], py[2]);
        }
    }
}

static double eval_xy(const Node *F, const Row *r, const View *v, double sx_, double sy_, int w, int h)
{
    env.v[SLOT_X] = view_x(v, sx_, w);
    env.v[SLOT_Y] = view_y(v, sy_, h);
    if (r->p.restrict_ && ev(r->p.restrict_) == 0.0) return NAN;
    double f = ev(F);
    return isfinite(f) ? f : NAN;
}

static void implicit_curve(const Node *F, const Row *r, const View *v, int w, int h, int cell)
{
    int nx = w / cell + 2, ny = h / cell + 2;
    size_t need = (size_t)(nx + 1) * (ny + 1);
    if (need > g_grid_cap) { g_grid_cap = need; g_grid = realloc(g_grid, sizeof(double) * g_grid_cap); }
    for (int j = 0; j <= ny; j++)
        for (int i = 0; i <= nx; i++) g_grid[(size_t)j * (nx + 1) + i] = eval_xy(F, r, v, (double)i * cell, (double)j * cell, w, h);
    const int sub = 4;
    double sg[(sub + 1) * (sub + 1)];
    for (int j = 0; j < ny; j++)
        for (int i = 0; i < nx; i++) {
            double a = g_grid[(size_t)j * (nx + 1) + i], b = g_grid[(size_t)j * (nx + 1) + i + 1];
            double c = g_grid[(size_t)(j + 1) * (nx + 1) + i], d = g_grid[(size_t)(j + 1) * (nx + 1) + i + 1];
            if (isnan(a) || isnan(b) || isnan(c) || isnan(d)) continue;
            bool pa = a > 0, pb = b > 0, pc = c > 0, pd = d > 0;
            double mn = fmin(fmin(fabs(a), fabs(b)), fmin(fabs(c), fabs(d)));
            double span = fmax(fmax(fabs(a - b), fabs(a - c)), fmax(fabs(d - b), fabs(d - c)));
            bool flagged = !(pa == pb && pb == pc && pc == pd);
            if (!flagged && mn > 0.35 * span) continue;
            double x0 = (double)i * cell, y0 = (double)j * cell;
            double s = (double)cell / sub;
            for (int q = 0; q <= sub; q++)
                for (int p = 0; p <= sub; p++) sg[q * (sub + 1) + p] = eval_xy(F, r, v, x0 + p * s, y0 + q * s, w, h);
            for (int q = 0; q < sub; q++)
                for (int p = 0; p < sub; p++) {
                    double v0 = sg[q * (sub + 1) + p], v1 = sg[q * (sub + 1) + p + 1];
                    double v2 = sg[(q + 1) * (sub + 1) + p], v3 = sg[(q + 1) * (sub + 1) + p + 1];
                    if (isnan(v0) || isnan(v1) || isnan(v2) || isnan(v3)) continue;
                    if (fmax(fmax(fabs(v0), fabs(v1)), fmax(fabs(v2), fabs(v3))) > 1e12) continue;
                    ms_cell(v0, v1, v2, v3, x0 + p * s, y0 + q * s, s);
                }
        }
}

static void draw_implicit(Canvas *cv, const View *v, const Row *r, bool fast)
{
    g_nsegs = 0;
    g_style = ST_SOLID;
    g_dash_pos = 0;
    implicit_curve(r->p.a, r, v, g_w, g_h, fast ? PX(8) : PX(4));
    flush_curve(cv, r, fast, 255);
}

static bool ineq_holds(const Row *r)
{
    for (int k = 0; k < r->p.nrel; k++) {
        double a = ev(r->p.chain[k]), b = ev(r->p.chain[k + 1]);
        if (isnan(a) || isnan(b)) return false;
        double d = a - b;
        int op = r->p.rel[k];
        bool ok;
        switch (op) {
        case R_LT: ok = d < 0; break;
        case R_GT: ok = d > 0; break;
        case R_LE: ok = d <= 1e-12 * (fabs(a) + fabs(b)); break;
        case R_GE: ok = d >= -1e-12 * (fabs(a) + fabs(b)); break;
        case R_NE: ok = d != 0; break;
        default: ok = fabs(d) < 1e-9; break;
        }
        if (!ok) return false;
    }
    return true;
}

static void mask_block(int x0, int y0, int x1, int y1)
{
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > g_mask.w) x1 = g_mask.w;
    if (y1 > g_mask.h) y1 = g_mask.h;
    if (x1 <= x0 || y1 <= y0) return;
    for (int y = y0; y < y1; y++) memset(g_mask.a + (size_t)y * g_mask.w + x0, 255, (size_t)(x1 - x0));
    if (x0 < g_mask.x0) g_mask.x0 = x0;
    if (y0 < g_mask.y0) g_mask.y0 = y0;
    if (x1 - 1 > g_mask.x1) g_mask.x1 = x1 - 1;
    if (y1 - 1 > g_mask.y1) g_mask.y1 = y1 - 1;
}

static void fill_ineq(const Row *r, const View *v, bool fast)
{
    int block = fast ? PX(5) : PX(2);
    if (block < 2) block = 2;
    bool fastpath = r->fast && !(r->p.restrict_ && node_uses(r->p.restrict_, SLOT_Y));
    if (fastpath) {
        const Node *rhs = r->fast == 1 ? r->p.chain[1] : r->p.chain[0];
        int op = r->p.rel[0];
        if (r->fast == 2) {
            if (op == R_LT) op = R_GT;
            else if (op == R_GT) op = R_LT;
            else if (op == R_LE) op = R_GE;
            else if (op == R_GE) op = R_LE;
        }
        for (int bx = 0; bx < g_w; bx += 1) {
            double x = view_x(v, bx + 0.5, g_w);
            env.v[SLOT_X] = x;
            env.v[SLOT_Y] = 0;
            if (r->p.restrict_ && ev(r->p.restrict_) == 0.0) continue;
            double f = ev(rhs);
            if (isnan(f)) continue;
            double py = view_py(v, f, g_h);
            if (op == R_NE) continue;
            if (op == R_GT || op == R_GE) mask_block(bx, 0, bx + 1, (int)ceil(fmin(py, g_h + 2.0)));
            else if (op == R_LT || op == R_LE) mask_block(bx, (int)floor(fmax(py, -2.0)), bx + 1, g_h);
        }
        return;
    }
    for (int by = 0; by < g_h; by += block)
        for (int bx = 0; bx < g_w; bx += block) {
            env.v[SLOT_X] = view_x(v, bx + block * 0.5, g_w);
            env.v[SLOT_Y] = view_y(v, by + block * 0.5, g_h);
            if (r->p.restrict_ && ev(r->p.restrict_) == 0.0) continue;
            if (ineq_holds(r)) mask_block(bx, by, bx + block, by + block);
        }
}

static void draw_ineq(Canvas *cv, const View *v, const Row *r, bool fast)
{
    uint32_t col = row_color(r->color);
    fill_ineq(r, v, fast);
    mask_apply(cv, &g_mask, col, theme_cur()->dark ? 62 : 52);
    mask_clear(&g_mask);
    for (int k = 0; k < r->p.nrel; k++) {
        Node sub;
        memset(&sub, 0, sizeof sub);
        sub.op = N_SUB;
        sub.a = r->p.chain[k];
        sub.b = r->p.chain[k + 1];
        if (!node_uses(sub.a, SLOT_X) && !node_uses(sub.a, SLOT_Y) && !node_uses(sub.b, SLOT_X) && !node_uses(sub.b, SLOT_Y)) continue;
        int op = r->p.rel[k];
        g_nsegs = 0;
        g_style = ST_SOLID;
        implicit_curve(&sub, r, v, g_w, g_h, fast ? PX(8) : PX(4));
        flush_curve(cv, r, true, (op == R_LT || op == R_GT) ? 150 : 255);
    }
}

static void draw_dot(Canvas *cv, const View *v, double x, double y, uint32_t col, float rad, const char *label, bool selected)
{
    double px = view_px(v, x, g_w), py = view_py(v, y, g_h);
    if (px < -30 || py < -30 || px > g_w + 30 || py > g_h + 30) return;
    cv_disc(cv, (float)px, (float)py, rad + PF(2.2), theme_cur()->bg_top, 230);
    cv_disc(cv, (float)px, (float)py, rad, col, 255);
    if (selected) cv_ring(cv, (float)px, (float)py, rad + PF(4), PF(1.4), col, 180);
    if (label) {
        float tw = text_width(F_UI, PF(12), label);
        float lx = (float)px + rad + PF(6), ly = (float)py - rad - PF(20);
        if (lx + tw + PF(12) > g_w) lx = (float)px - tw - PF(16);
        cv_rrect(cv, lx - PF(5), ly - PF(2), tw + PF(10), PF(19), PF(6), theme_cur()->panel, 235);
        cv_rrect_stroke(cv, lx - PF(5), ly - PF(2), tw + PF(10), PF(19), PF(6), 1, col, 160);
        text_mid(cv, F_UI, PF(12), lx, ly + PF(7.5f), label, theme_cur()->text, 255);
    }
}

static void draw_points(Canvas *cv, const View *v, const Row *r)
{
    uint32_t col = row_color(r->color);
    if (r->p.kind == K_POINT) {
        double x = ev(r->p.a), y = ev(r->p.b);
        if (!isfinite(x) || !isfinite(y)) return;
        char a[40], b[40], lab[100];
        fmt_sig(x, 5, a, sizeof a);
        fmt_sig(y, 5, b, sizeof b);
        snprintf(lab, sizeof lab, "(%s, %s)", a, b);
        draw_dot(cv, v, x, y, col, PF(5.2f), lab, false);
        return;
    }
    const Node *ls = r->p.a;
    double px0 = 0, py0 = 0;
    bool have = false;
    if (r->lines) g_style = ST_SOLID;
    for (int i = 0; i < ls->aux; i++) {
        double x = ev(ls->args[i]->args[0]), y = ev(ls->args[i]->args[1]);
        if (!isfinite(x) || !isfinite(y)) { have = false; continue; }
        double sx_ = view_px(v, x, g_w), sy_ = view_py(v, y, g_h);
        if (r->lines && have) mask_capsule(&g_mask, (float)px0, (float)py0, (float)sx_, (float)sy_, PF(r->width) * 0.5f);
        px0 = sx_; py0 = sy_; have = true;
    }
    if (r->lines) { mask_apply(cv, &g_mask, col, 255); mask_clear(&g_mask); }
    for (int i = 0; i < ls->aux; i++) {
        double x = ev(ls->args[i]->args[0]), y = ev(ls->args[i]->args[1]);
        if (isfinite(x) && isfinite(y)) draw_dot(cv, v, x, y, col, PF(4.6f), NULL, false);
    }
}

static double nice_step(double target)
{
    double e = pow(10.0, floor(log10(target)));
    double m = target / e;
    double s = m <= 1 ? 1 : (m <= 2 ? 2 : (m <= 5 ? 5 : 10));
    return s * e;
}

static void fmt_tick(double v, double step, char *out, int n)
{
    if (fabs(v) < step * 1e-6) { snprintf(out, (size_t)n, "0"); return; }
    int dec = 0;
    double s = step;
    while (s < 0.999 && dec < 9) { s *= 10; dec++; }
    if (fabs(v) >= 1e6 || (fabs(v) < 1e-4)) { fmt_sig(v, 4, out, n); return; }
    snprintf(out, (size_t)n, "%.*f", dec, v);
}

void plot_background(Canvas *cv, const View *v)
{
    (void)v;
    const Theme *t = theme_cur();
    cv_vgrad(cv, R(0, 0, cv->w, cv->h), t->bg_top, t->bg_bottom);
}

static void label_halo(Canvas *cv, float x, float y_mid, const char *s, uint32_t col)
{
    const Theme *t = theme_cur();
    float sz = PF(11.5f);
    for (int dy = -1; dy <= 1; dy++)
        for (int dx = -1; dx <= 1; dx++)
            if (dx || dy) text_mid(cv, F_UI, sz, x + dx, y_mid + dy, s, mix(t->bg_top, t->bg_bottom, 0.5f), 200);
    text_mid(cv, F_UI, sz, x, y_mid, s, col, 255);
}

static void vline(Canvas *cv, double px, int w, uint32_t col, int a)
{
    int x = (int)floor(px);
    cv_fill(cv, R(x, 0, w, cv->h), col, a);
}

static void hline(Canvas *cv, double py, int w, uint32_t col, int a)
{
    int y = (int)floor(py);
    cv_fill(cv, R(0, y, cv->w, w), col, a);
}

static void grid_cartesian(Canvas *cv, const View *v)
{
    const Theme *t = theme_cur();
    int w = cv->w, h = cv->h;
    double stepx = nice_step(PF(92) / v->sx), stepy = nice_step(PF(92) / v->sy);
    if (app.set.pi_ticks) {
        static const double mult[] = { 1.0 / 12, 1.0 / 6, 0.25, 0.5, 1, 2, 5, 10, 20, 50, 100, 200, 500, 1000 };
        stepx = PI * 1000;
        for (size_t i = 0; i < sizeof mult / sizeof mult[0]; i++) if (PI * mult[i] * v->sx >= PF(70)) { stepx = PI * mult[i]; break; }
    }
    double x0 = view_x(v, 0, w), x1 = view_x(v, w, w);
    double y1 = view_y(v, 0, h), y0 = view_y(v, h, h);
    double axis_x = view_px(v, 0, w), axis_y = view_py(v, 0, h);
    if (app.set.grid) {
        if (app.set.minor) {
            double mx = stepx / (app.set.pi_ticks ? 4.0 : 5.0), my = stepy / 5.0;
            if (mx * v->sx >= PF(9))
                for (double x = ceil(x0 / mx) * mx; x <= x1; x += mx) vline(cv, view_px(v, x, w), 1, t->grid_minor, 255);
            if (my * v->sy >= PF(9))
                for (double y = ceil(y0 / my) * my; y <= y1; y += my) hline(cv, view_py(v, y, h), 1, t->grid_minor, 255);
        }
        for (double x = ceil(x0 / stepx) * stepx; x <= x1; x += stepx) vline(cv, view_px(v, x, w), 1, t->grid_major, 255);
        for (double y = ceil(y0 / stepy) * stepy; y <= y1; y += stepy) hline(cv, view_py(v, y, h), 1, t->grid_major, 255);
    }
    if (app.set.axes) {
        if (axis_x >= -2 && axis_x <= w + 2) vline(cv, axis_x - 0.5, PX(2) < 2 ? 2 : PX(2), t->axis, 235);
        if (axis_y >= -2 && axis_y <= h + 2) hline(cv, axis_y - 0.5, PX(2) < 2 ? 2 : PX(2), t->axis, 235);
    }
    if (app.set.numbers) {
        double ay = axis_y;
        float ly = (float)(ay + PF(13));
        if (ay < PF(8)) ly = PF(15);
        if (ay > h - PF(20)) ly = h - PF(11);
        double ax = axis_x;
        char buf[40];
        for (double x = ceil(x0 / stepx) * stepx; x <= x1; x += stepx) {
            if (fabs(x) < stepx * 1e-6) continue;
            if (app.set.pi_ticks && fmt_pi(x, buf, sizeof buf)) {}
            else fmt_tick(x, stepx, buf, sizeof buf);
            float tw = text_width(F_UI, PF(11.5f), buf);
            label_halo(cv, (float)view_px(v, x, w) - tw * 0.5f, ly, buf, t->label);
        }
        float lx = (float)ax - PF(6);
        bool right_side = false;
        if (ax < PF(30)) { lx = PF(8); right_side = true; }
        if (ax > w - PF(8)) lx = w - PF(8);
        for (double y = ceil(y0 / stepy) * stepy; y <= y1; y += stepy) {
            if (fabs(y) < stepy * 1e-6) continue;
            fmt_tick(y, stepy, buf, sizeof buf);
            float tw = text_width(F_UI, PF(11.5f), buf);
            float px_ = right_side ? lx : lx - tw;
            if (ax > w - PF(8)) px_ = w - tw - PF(8);
            label_halo(cv, px_, (float)view_py(v, y, h), buf, t->label);
        }
        if (axis_x > -10 && axis_x < w + 10 && axis_y > -10 && axis_y < h + 10) {
            float tw = text_width(F_UI, PF(11.5f), "0");
            label_halo(cv, (float)axis_x - tw - PF(5), (float)axis_y + PF(13), "0", t->label);
        }
    }
}

static void grid_polar(Canvas *cv, const View *v)
{
    const Theme *t = theme_cur();
    int w = cv->w, h = cv->h;
    double ox = view_px(v, 0, w), oy = view_py(v, 0, h);
    double step = nice_step(PF(92) / fmin(v->sx, v->sy));
    double corner = 0;
    double cx[4] = { 0, (double)w, 0, (double)w }, cy[4] = { 0, 0, (double)h, (double)h };
    for (int i = 0; i < 4; i++) corner = fmax(corner, hypot(cx[i] - ox, cy[i] - oy));
    double maxr = corner / fmin(v->sx, v->sy);
    int count = (int)(maxr / step) + 1;
    if (count > 200) count = 200;
    for (int k = 1; k <= count; k++) {
        double r = k * step;
        g_nsegs = 0;
        int n = 180;
        double px = 0, py = 0;
        for (int i = 0; i <= n; i++) {
            double a = 2 * PI * i / n;
            double qx = ox + r * v->sx * cos(a), qy = oy - r * v->sy * sin(a);
            if (i) {
                double a0 = px, b0 = py, a1 = qx, b1 = qy;
                if (clip_line(&a0, &b0, &a1, &b1, -5, -5, w + 5, h + 5)) mask_capsule(&g_mask, (float)a0, (float)b0, (float)a1, (float)b1, 0.6f);
            }
            px = qx; py = qy;
        }
        mask_apply(cv, &g_mask, k % 2 ? t->grid_major : t->grid_minor, 255);
        mask_clear(&g_mask);
        char buf[40];
        fmt_sig(r, 4, buf, sizeof buf);
        label_halo(cv, (float)(ox + r * v->sx) + PF(3), (float)oy + PF(12), buf, t->label);
    }
    for (int d = 0; d < 360; d += 15) {
        double a = d * PI / 180.0;
        double ex = ox + corner * cos(a), ey = oy - corner * sin(a);
        double a0 = ox, b0 = oy, a1 = ex, b1 = ey;
        if (clip_line(&a0, &b0, &a1, &b1, -5, -5, w + 5, h + 5)) mask_capsule(&g_mask, (float)a0, (float)b0, (float)a1, (float)b1, d % 30 == 0 ? 0.7f : 0.45f);
    }
    mask_apply(cv, &g_mask, t->grid_major, 200);
    mask_clear(&g_mask);
    if (app.set.axes) {
        vline(cv, ox - 0.5, 2, t->axis, 235);
        hline(cv, oy - 0.5, 2, t->axis, 235);
    }
}

void plot_grid(Canvas *cv, const View *v)
{
    if (app.set.polar) grid_polar(cv, v);
    else grid_cartesian(cv, v);
}

typedef struct { const Row *a, *b; int mode; } Pair;

static double f_row_y(void *ctx, double x) { return row_eval_y((const Row *)ctx, x); }

static double f_pair(void *ctx, double x)
{
    const Pair *p = ctx;
    double ya = row_eval_y(p->a, x);
    if (!isfinite(ya)) return NAN;
    const Row *b = p->b;
    int k = b->p.kind;
    if (k == K_EXPLICIT || k == K_FUNC) {
        double yb = row_eval_y(b, x);
        return isfinite(yb) ? ya - yb : NAN;
    }
    if (k == K_EXPLICIT_X) {
        env.v[SLOT_Y] = ya;
        double gx = ev(b->p.a);
        return isfinite(gx) ? gx - x : NAN;
    }
    env.v[SLOT_X] = x;
    env.v[SLOT_Y] = ya;
    double f = ev(b->p.a);
    return isfinite(f) ? f : NAN;
}

static void add_special(double x, double y, int kind, int r1, int r2)
{
    if (app.nspecial >= MAXSPECIAL || !isfinite(x) || !isfinite(y)) return;
    for (int i = 0; i < app.nspecial; i++)
        if (app.special[i].kind == kind && fabs(app.special[i].x - x) < 1e-7 * (1 + fabs(x)) && fabs(app.special[i].y - y) < 1e-7 * (1 + fabs(y)) && app.special[i].row == r1) return;
    Special *s = &app.special[app.nspecial++];
    s->x = x; s->y = y; s->kind = kind; s->row = r1; s->row2 = r2;
}

void plot_specials(const View *v, int w, int h)
{
    (void)h;
    app.nspecial = 0;
    double x0 = view_x(v, 0, w), x1 = view_x(v, w, w);
    double pad = (x1 - x0) * 0.02;
    x0 -= pad; x1 += pad;
    int funcs[40], nf = 0;
    for (int i = 0; i < app.nrows && nf < 40; i++) if (row_is_plottable(&app.rows[i]) && row_is_function(&app.rows[i])) funcs[nf++] = i;
    for (int q = 0; q < nf; q++) {
        int i = funcs[q];
        const Row *r = &app.rows[i];
        double roots[40];
        int n = find_roots(f_row_y, (void *)r, x0, x1, 900, roots, 40);
        for (int k = 0; k < n; k++) add_special(roots[k], 0, SP_ROOT, i, -1);
        double xs[40];
        bool mx[40];
        n = find_extrema(f_row_y, (void *)r, x0, x1, 900, xs, mx, 40);
        for (int k = 0; k < n; k++) add_special(xs[k], row_eval_y(r, xs[k]), mx[k] ? SP_MAX : SP_MIN, i, -1);
        if (x0 < 0 && x1 > 0) {
            double y = row_eval_y(r, 0);
            if (isfinite(y)) add_special(0, y, SP_YINT, i, -1);
        }
    }
    int nrows = app.nrows;
    for (int q = 0; q < nf; q++)
        for (int j = 0; j < nrows; j++) {
            int i = funcs[q];
            if (j == i) continue;
            const Row *b = &app.rows[j];
            if (!row_is_plottable(b)) continue;
            int k = b->p.kind;
            if (!(k == K_EXPLICIT || k == K_FUNC || k == K_EXPLICIT_X || k == K_IMPLICIT)) continue;
            if (k == K_EXPLICIT || k == K_FUNC) { if (j < i) continue; if (b->p.nargs > 1) continue; }
            Pair p = { &app.rows[i], b, 0 };
            double roots[24];
            int n = find_roots(f_pair, &p, x0, x1, 700, roots, 24);
            for (int m = 0; m < n; m++) add_special(roots[m], row_eval_y(&app.rows[i], roots[m]), SP_CROSS, i, j);
        }
}

static void draw_specials(Canvas *cv, const View *v)
{
    const Theme *t = theme_cur();
    for (int i = 0; i < app.nspecial; i++) {
        const Special *s = &app.special[i];
        double px = view_px(v, s->x, g_w), py = view_py(v, s->y, g_h);
        if (px < -10 || py < -10 || px > g_w + 10 || py > g_h + 10) continue;
        uint32_t col = row_color(app.rows[s->row].color);
        if (s->kind == SP_CROSS) col = t->text;
        cv_disc(cv, (float)px, (float)py, PF(5.6f), t->bg_top, 255);
        cv_disc(cv, (float)px, (float)py, PF(4.2f), col, 255);
        cv_disc(cv, (float)px, (float)py, PF(1.8f), t->bg_top, 255);
    }
}

double tool_integral(const Row *r, double a, double b, int method, int n)
{
    if (!row_is_function(r) || a == b) return 0;
    if (n < 1) n = 1;
    if (n > 5000) n = 5000;
    double dx = (b - a) / n, s = 0;
    switch (method) {
    case 1: for (int i = 0; i < n; i++) s += row_eval_y(r, a + i * dx); return s * dx;
    case 2: for (int i = 1; i <= n; i++) s += row_eval_y(r, a + i * dx); return s * dx;
    case 3: for (int i = 0; i < n; i++) s += row_eval_y(r, a + (i + 0.5) * dx); return s * dx;
    case 4:
        s = 0.5 * (row_eval_y(r, a) + row_eval_y(r, b));
        for (int i = 1; i < n; i++) s += row_eval_y(r, a + i * dx);
        return s * dx;
    default: {
        int m = 4000;
        double h = (b - a) / m;
        s = row_eval_y(r, a) + row_eval_y(r, b);
        for (int i = 1; i < m; i++) s += row_eval_y(r, a + i * h) * (i & 1 ? 4 : 2);
        return s * h / 3.0;
    }
    }
}

bool tool_tangent(const Row *r, double x0, double *y0, double *m, double *f2)
{
    if (!row_is_function(r)) return false;
    *y0 = row_eval_y(r, x0);
    if (!isfinite(*y0)) return false;
    *m = diff_at(f_row_y, (void *)r, x0);
    *f2 = diff2_at(f_row_y, (void *)r, x0);
    return isfinite(*m);
}

static void draw_tools(Canvas *cv, const View *v)
{
    const Theme *t = theme_cur();
    int ri = app_tool_row();
    if (ri < 0) return;
    const Row *r = &app.rows[ri];
    if (!row_is_function(r)) return;
    if (app.tools.int_on) {
        double a = app.tools.int_a, b = app.tools.int_b;
        if (a > b) { double tmp = a; a = b; b = tmp; }
        double py0 = view_py(v, 0, g_h);
        int xa = (int)floor(view_px(v, a, g_w)), xb = (int)ceil(view_px(v, b, g_w));
        for (int px = xa; px <= xb; px++) {
            if (px < 0 || px >= g_w) continue;
            double x = view_x(v, px + 0.5, g_w);
            if (x < a || x > b) continue;
            double y = row_eval_y(r, x);
            if (!isfinite(y)) continue;
            double py = view_py(v, y, g_h);
            int lo = (int)floor(fmin(py, py0)), hi = (int)ceil(fmax(py, py0));
            mask_block(px, lo, px + 1, hi);
        }
        mask_apply(cv, &g_mask, row_color(r->color), 70);
        mask_clear(&g_mask);
        int meth = app.tools.int_method;
        if (meth > 0) {
            int n = app.tools.int_n;
            if (n > 400) n = 400;
            double dx = (b - a) / n;
            for (int i = 0; i < n; i++) {
                double xl = a + i * dx, xr = xl + dx;
                double hgt = meth == 1 ? row_eval_y(r, xl) : (meth == 2 ? row_eval_y(r, xr) : (meth == 3 ? row_eval_y(r, 0.5 * (xl + xr)) : 0));
                double pl = view_px(v, xl, g_w), pr = view_px(v, xr, g_w), pz = view_py(v, 0, g_h);
                if (meth == 4) {
                    double yl = row_eval_y(r, xl), yr = row_eval_y(r, xr);
                    if (!isfinite(yl) || !isfinite(yr)) continue;
                    float ql = (float)view_py(v, yl, g_h), qr = (float)view_py(v, yr, g_h);
                    mask_capsule(&g_mask, (float)pl, (float)pz, (float)pl, ql, 0.6f);
                    mask_capsule(&g_mask, (float)pl, ql, (float)pr, qr, 0.6f);
                    mask_capsule(&g_mask, (float)pr, qr, (float)pr, (float)pz, 0.6f);
                } else if (isfinite(hgt)) {
                    float ph = (float)view_py(v, hgt, g_h);
                    mask_capsule(&g_mask, (float)pl, (float)pz, (float)pl, ph, 0.6f);
                    mask_capsule(&g_mask, (float)pl, ph, (float)pr, ph, 0.6f);
                    mask_capsule(&g_mask, (float)pr, ph, (float)pr, (float)pz, 0.6f);
                }
            }
            mask_apply(cv, &g_mask, row_color(r->color), 230);
            mask_clear(&g_mask);
        }
        for (int e = 0; e < 2; e++) {
            double xe = e ? b : a;
            double pxx = view_px(v, xe, g_w);
            cv_line(cv, (float)pxx, 0, (float)pxx, (float)g_h, 1.2f, t->accent, 140);
        }
    }
    if (app.tools.tan_on) {
        double x0 = app.tools.tan_x, y0, m, f2;
        if (tool_tangent(r, x0, &y0, &m, &f2)) {
            double xl = view_x(v, -50, g_w), xr = view_x(v, g_w + 50, g_w);
            double ya = y0 + m * (xl - x0), yb = y0 + m * (xr - x0);
            g_nsegs = 0;
            g_style = ST_SOLID;
            g_dash_pos = 0;
            emit(view_px(v, xl, g_w), view_py(v, ya, g_h), view_px(v, xr, g_w), view_py(v, yb, g_h));
            raster_segs(PF(1.3f));
            mask_apply(cv, &g_mask, t->accent, 255);
            mask_clear(&g_mask);
            g_nsegs = 0;
            if (fabs(m) > 1e-12) {
                double nm = -1.0 / m;
                double ya2 = y0 + nm * (xl - x0), yb2 = y0 + nm * (xr - x0);
                g_style = ST_DASHED;
                g_dash_pos = 0;
                emit(view_px(v, xl, g_w), view_py(v, ya2, g_h), view_px(v, xr, g_w), view_py(v, yb2, g_h));
                raster_segs(PF(1.0f));
                mask_apply(cv, &g_mask, t->accent2, 200);
                mask_clear(&g_mask);
                g_nsegs = 0;
            } else {
                double px = view_px(v, x0, g_w);
                cv_line(cv, (float)px, 0, (float)px, (float)g_h, 1.0f, t->accent2, 160);
            }
            draw_dot(cv, v, x0, y0, t->accent, PF(5.5f), NULL, true);
        }
    }
}

void plot_render(Canvas *cv, const View *v, bool fast, bool with_tools)
{
    g_w = cv->w;
    g_h = cv->h;
    mask_resize(&g_mask, cv->w, cv->h);
    plot_background(cv, v);
    plot_grid(cv, v);
    double sx = env.v[SLOT_X], sy = env.v[SLOT_Y], st = env.v[SLOT_T], sth = env.v[SLOT_THETA];
    for (int i = 0; i < app.nrows; i++) {
        const Row *r = &app.rows[i];
        if (!row_is_plottable(r)) continue;
        g_style = r->style;
        switch (r->p.kind) {
        case K_EXPLICIT: case K_FUNC: draw_explicit(cv, v, r, fast, false); break;
        case K_EXPLICIT_X: draw_explicit(cv, v, r, fast, true); break;
        case K_IMPLICIT: draw_implicit(cv, v, r, fast); break;
        case K_INEQ: draw_ineq(cv, v, r, fast); break;
        case K_PARAMETRIC: draw_parametric(cv, v, r, fast); break;
        case K_POLAR: draw_polar(cv, v, r, fast); break;
        case K_POINT: case K_POINTS: draw_points(cv, v, r); break;
        default: break;
        }
    }
    env.v[SLOT_X] = sx; env.v[SLOT_Y] = sy; env.v[SLOT_T] = st; env.v[SLOT_THETA] = sth;
    if (with_tools) {
        draw_tools(cv, v);
        if (!fast && app.set.special) {
            if (app.special_dirty) { plot_specials(v, cv->w, cv->h); app.special_dirty = false; }
            draw_specials(cv, v);
        }
        for (int i = 0; i < app.npins; i++) {
            char a[40], b[40], lab[100];
            fmt_sig(app.pins[i].x, 5, a, sizeof a);
            fmt_sig(app.pins[i].y, 5, b, sizeof b);
            snprintf(lab, sizeof lab, "(%s, %s)", a, b);
            draw_dot(cv, v, app.pins[i].x, app.pins[i].y, theme_cur()->accent, PF(5), lab, true);
        }
    }
    env.v[SLOT_X] = sx; env.v[SLOT_Y] = sy; env.v[SLOT_T] = st; env.v[SLOT_THETA] = sth;
}

static double fn_scalar_for_newton(const Row *r, double x, double y)
{
    env.v[SLOT_X] = x;
    env.v[SLOT_Y] = y;
    return ev(r->p.a);
}

int plot_nearest(const View *v, int w, int h, double mx, double my, double *wx, double *wy, double *slope, bool *has_slope, double maxdist)
{
    int best = -1;
    double bestd = maxdist;
    double sx = env.v[SLOT_X], sy = env.v[SLOT_Y], st = env.v[SLOT_T], sth = env.v[SLOT_THETA];
    *has_slope = false;
    for (int i = 0; i < app.nrows; i++) {
        const Row *r = &app.rows[i];
        if (!row_is_plottable(r)) continue;
        int k = r->p.kind;
        if (k == K_EXPLICIT || k == K_FUNC) {
            double x0 = view_x(v, mx - maxdist, w), x1 = view_x(v, mx + maxdist, w);
            int n = (int)(2 * maxdist) + 1;
            double bd = 1e18, bxv = 0, byv = 0;
            for (int q = 0; q <= n; q++) {
                double x = x0 + (x1 - x0) * q / n;
                double y = row_eval_y(r, x);
                if (!isfinite(y)) continue;
                double d = hypot(view_px(v, x, w) - mx, view_py(v, y, h) - my);
                if (d < bd) { bd = d; bxv = x; byv = y; }
            }
            if (bd < bestd) {
                bestd = bd; best = i; *wx = bxv; *wy = byv;
                *slope = diff_at(f_row_y, (void *)r, bxv);
                *has_slope = isfinite(*slope);
            }
        } else if (k == K_EXPLICIT_X) {
            double y0 = view_y(v, my + maxdist, h), y1 = view_y(v, my - maxdist, h);
            int n = (int)(2 * maxdist) + 1;
            double bd = 1e18, bxv = 0, byv = 0;
            for (int q = 0; q <= n; q++) {
                double y = y0 + (y1 - y0) * q / n;
                double x = row_eval_x(r, y);
                if (!isfinite(x)) continue;
                double d = hypot(view_px(v, x, w) - mx, view_py(v, y, h) - my);
                if (d < bd) { bd = d; bxv = x; byv = y; }
            }
            if (bd < bestd) { bestd = bd; best = i; *wx = bxv; *wy = byv; }
        } else if (k == K_PARAMETRIC || k == K_POLAR) {
            TC tc = { v, w, h, r, 0 };
            double lo, hi;
            PtFn fn;
            if (k == K_PARAMETRIC) { lo = -10; hi = 10; row_restrict_range(r, SLOT_T, &lo, &hi); fn = pt_param; }
            else { lo = 0; hi = env.deg ? 1080.0 : 6 * PI; row_restrict_range(r, SLOT_THETA, &lo, &hi); if (env.deg) { lo *= PI / 180; hi *= PI / 180; } fn = pt_polar; }
            if (hi < lo) continue;
            int n = 2500;
            double bd = 1e18, bu = lo;
            for (int q = 0; q <= n; q++) {
                double u = lo + (hi - lo) * q / n, px, py;
                if (!fn(&tc, u, &px, &py)) continue;
                double d = hypot(px - mx, py - my);
                if (d < bd) { bd = d; bu = u; }
            }
            if (bd < bestd) {
                double px, py;
                fn(&tc, bu, &px, &py);
                bestd = bd; best = i;
                *wx = view_x(v, px, w); *wy = view_y(v, py, h);
            }
        } else if (k == K_IMPLICIT) {
            double x = view_x(v, mx, w), y = view_y(v, my, h);
            bool conv = false;
            for (int it = 0; it < 30; it++) {
                double f = fn_scalar_for_newton(r, x, y);
                if (!isfinite(f)) break;
                double hx = 1e-6 * (1 + fabs(x)), hy = 1e-6 * (1 + fabs(y));
                double fx = (fn_scalar_for_newton(r, x + hx, y) - fn_scalar_for_newton(r, x - hx, y)) / (2 * hx);
                double fy = (fn_scalar_for_newton(r, x, y + hy) - fn_scalar_for_newton(r, x, y - hy)) / (2 * hy);
                double g2 = fx * fx + fy * fy;
                if (!(g2 > 1e-30)) break;
                x -= f * fx / g2;
                y -= f * fy / g2;
                if (fabs(f) < 1e-12 * (1 + fabs(x) + fabs(y))) { conv = true; break; }
            }
            if (conv && fabs(fn_scalar_for_newton(r, x, y)) < 1e-6) {
                double d = hypot(view_px(v, x, w) - mx, view_py(v, y, h) - my);
                if (d < bestd) { bestd = d; best = i; *wx = x; *wy = y; }
            }
        } else if (k == K_POINT) {
            double x = ev(r->p.a), y = ev(r->p.b);
            double d = hypot(view_px(v, x, w) - mx, view_py(v, y, h) - my);
            if (d < bestd) { bestd = d; best = i; *wx = x; *wy = y; }
        }
    }
    env.v[SLOT_X] = sx; env.v[SLOT_Y] = sy; env.v[SLOT_T] = st; env.v[SLOT_THETA] = sth;
    return best;
}

void plot_thumb(Canvas *cv, const Preset *p)
{
    Row *save_rows = app.rows;
    int save_n = app.nrows;
    Settings save_set = app.set;
    int save_sel = app.sel, save_pins = app.npins;
    Row *tmp = calloc(MAXROWS + 1, sizeof(Row));
    app.rows = tmp;
    app.nrows = 0;
    app.npins = 0;
    for (int i = 0; i < 14 && p->rows[i]; i++) {
        char text[512];
        snprintf(text, sizeof text, "%s", p->rows[i]);
        char *at = strstr(text, " @");
        double a = 0, b = 0, c = 0;
        bool has = false;
        if (at) { has = sscanf(at + 2, "%lf %lf %lf", &a, &b, &c) >= 2; *at = 0; }
        int idx = app_add_row(text, -1);
        if (idx >= 0 && has) { app.rows[idx].pmin = a; app.rows[idx].pmax = b; app.rows[idx].pstep = c; }
    }
    app_compile_all();
    app.set.numbers = false;
    app.set.minor = false;
    app.set.special = false;
    app.set.line_w = 1.0f;
    View v;
    view_set_range(&v, p->view[0], p->view[1], p->view[2], p->view[3], cv->w, cv->h);
    plot_render(cv, &v, false, false);
    for (int i = 0; i < app.nrows; i++) parsed_free(&app.rows[i].p);
    free(tmp);
    app.rows = save_rows;
    app.nrows = save_n;
    app.set = save_set;
    app.sel = save_sel;
    app.npins = save_pins;
    app_compile_all();
}
