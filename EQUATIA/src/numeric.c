#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "numeric.h"

#define PI 3.14159265358979323846

void fmt_sig(double v, int sig, char *out, int n)
{
    if (isnan(v)) { snprintf(out, (size_t)n, "undefined"); return; }
    if (isinf(v)) { snprintf(out, (size_t)n, v > 0 ? "\xE2\x88\x9E" : "-\xE2\x88\x9E"); return; }
    if (fabs(v) < 1e-13) { snprintf(out, (size_t)n, "0"); return; }
    if (fabs(v - round(v)) < 1e-9 * fmax(1.0, fabs(v)) && fabs(v) < 1e15) {
        snprintf(out, (size_t)n, "%.0f", round(v));
        return;
    }
    char tmp[64];
    snprintf(tmp, sizeof tmp, "%.*g", sig, v);
    char *e = strchr(tmp, 'e');
    if (e) {
        int ex = atoi(e + 1);
        *e = 0;
        snprintf(out, (size_t)n, "%s\xC3\x97" "10^%d", tmp, ex);
        return;
    }
    snprintf(out, (size_t)n, "%s", tmp);
}

void fmt_num(double v, char *out, int n)
{
    fmt_sig(v, 8, out, n);
}

bool fmt_pi(double v, char *out, int n)
{
    if (fabs(v) < 1e-12) { snprintf(out, (size_t)n, "0"); return true; }
    double r = v / PI;
    static const int dens[] = { 1, 2, 3, 4, 6, 8, 12 };
    for (size_t i = 0; i < sizeof(dens) / sizeof(dens[0]); i++) {
        double p = r * dens[i];
        if (fabs(p - round(p)) < 1e-9 && fabs(p) < 200) {
            long pi_ = (long)round(p);
            long g = labs(pi_), d = dens[i];
            while (d) { long t = g % d; g = d; d = t; }
            long num = pi_ / g, den = dens[i] / g;
            const char *sign = num < 0 ? "-" : "";
            num = labs(num);
            if (den == 1) {
                if (num == 1) snprintf(out, (size_t)n, "%s\xCF\x80", sign);
                else snprintf(out, (size_t)n, "%s%ld\xCF\x80", sign, num);
            } else {
                if (num == 1) snprintf(out, (size_t)n, "%s\xCF\x80/%ld", sign, den);
                else snprintf(out, (size_t)n, "%s%ld\xCF\x80/%ld", sign, num, den);
            }
            return true;
        }
    }
    return false;
}

void fmt_nice(double v, char *out, int n)
{
    if (!isfinite(v)) { fmt_num(v, out, n); return; }
    if (fabs(v) > 1e-9 && fmt_pi(v, out, n)) return;
    fmt_num(v, out, n);
}

bool rationalize(double v, long *p, long *q, long maxden)
{
    if (!isfinite(v)) return false;
    double x = fabs(v);
    long h0 = 0, h1 = 1, k0 = 1, k1 = 0;
    double r = x;
    for (int i = 0; i < 40; i++) {
        double a = floor(r);
        long ai = (long)a;
        long h2 = ai * h1 + h0, k2 = ai * k1 + k0;
        if (k2 > maxden) break;
        h0 = h1; h1 = h2; k0 = k1; k1 = k2;
        if (fabs(x - (double)h1 / k1) < 1e-11 * fmax(1.0, x)) {
            *p = v < 0 ? -h1 : h1;
            *q = k1;
            return true;
        }
        double fr = r - a;
        if (fr < 1e-15) break;
        r = 1.0 / fr;
    }
    return false;
}

double bisect_root(Fn1 f, void *ctx, double a, double b, double fa, double fb)
{
    (void)fb;
    for (int i = 0; i < 200; i++) {
        double m = 0.5 * (a + b);
        if (m == a || m == b) break;
        double fm = f(ctx, m);
        if (isnan(fm)) break;
        if (fm == 0) return m;
        if ((fm < 0) == (fa < 0)) { a = m; fa = fm; }
        else { b = m; fb = fm; }
    }
    return 0.5 * (a + b);
}

double golden_extremum(Fn1 f, void *ctx, double a, double b, bool maximize, double *fx)
{
    const double g = 0.6180339887498949;
    double sgn = maximize ? -1.0 : 1.0;
    double c = b - g * (b - a), d = a + g * (b - a);
    double fc = sgn * f(ctx, c), fd = sgn * f(ctx, d);
    for (int i = 0; i < 120; i++) {
        if (fc < fd) { b = d; d = c; fd = fc; c = b - g * (b - a); fc = sgn * f(ctx, c); }
        else { a = c; c = d; fc = fd; d = a + g * (b - a); fd = sgn * f(ctx, d); }
        if (fabs(b - a) < 1e-13 * (1.0 + fabs(a))) break;
    }
    double x = 0.5 * (a + b);
    if (fx) *fx = f(ctx, x);
    return x;
}

int find_roots(Fn1 f, void *ctx, double a, double b, int samples, double *out, int max)
{
    int n = 0;
    double dx = (b - a) / samples;
    double px = a, pf = f(ctx, a);
    double ppf = NAN;
    for (int i = 1; i <= samples && n < max; i++) {
        double x = a + dx * i, fx = f(ctx, x);
        if (isfinite(pf) && isfinite(fx)) {
            if (pf == 0) {
                if (n == 0 || fabs(out[n - 1] - px) > dx * 0.5) out[n++] = px;
            } else if ((pf < 0) != (fx < 0) && fx != 0) {
                double r = bisect_root(f, ctx, px, x, pf, fx);
                double fr = f(ctx, r);
                if (isfinite(fr) && fabs(fr) < 1e-6 * (1 + fabs(pf) + fabs(fx))) {
                    if (n == 0 || fabs(out[n - 1] - r) > dx * 1e-3) out[n++] = r;
                }
            } else if (isfinite(ppf) && fabs(pf) < fabs(ppf) && fabs(pf) < fabs(fx) && (pf < 0) == (fx < 0) && (ppf < 0) == (pf < 0)) {
                double m = golden_extremum(f, ctx, px - dx, x, pf > 0 ? false : true, NULL);
                double fm = f(ctx, m);
                if (isfinite(fm) && fabs(fm) < 1e-9 && (n == 0 || fabs(out[n - 1] - m) > dx * 0.5)) out[n++] = m;
            }
        }
        ppf = pf;
        px = x;
        pf = fx;
    }
    return n;
}

int find_extrema(Fn1 f, void *ctx, double a, double b, int samples, double *xs, bool *is_max, int max)
{
    int n = 0;
    double dx = (b - a) / samples;
    double *v = malloc(sizeof(double) * (size_t)(samples + 1));
    for (int i = 0; i <= samples; i++) v[i] = f(ctx, a + dx * i);
    for (int i = 1; i < samples && n < max; i++) {
        if (!isfinite(v[i - 1]) || !isfinite(v[i]) || !isfinite(v[i + 1])) continue;
        bool mx = v[i] > v[i - 1] && v[i] >= v[i + 1];
        bool mn = v[i] < v[i - 1] && v[i] <= v[i + 1];
        if (!mx && !mn) continue;
        double lo = a + dx * (i - 1), hi = a + dx * (i + 1);
        double fx;
        double x = golden_extremum(f, ctx, lo, hi, mx, &fx);
        double scale = fabs(v[i]) + fabs(v[i - 1]) + fabs(v[i + 1]) + 1e-9;
        if (!isfinite(fx) || fabs(fx) > 1e12) continue;
        if (fabs(v[i + 1] - v[i - 1]) > 0.5 * scale && fabs(v[i] - v[i - 1]) > 0.4 * scale) continue;
        if (fabs(x) < 1e-7) x = 0;
        if (n > 0 && fabs(xs[n - 1] - x) < dx * 0.5) continue;
        xs[n] = x;
        is_max[n] = mx;
        n++;
    }
    free(v);
    return n;
}

double diff_at(Fn1 f, void *ctx, double x)
{
    double h = 1e-3 * (1.0 + fabs(x));
    double best = NAN, besterr = INFINITY;
    double table[6][6];
    double hh = h;
    for (int i = 0; i < 6; i++) {
        table[i][0] = (f(ctx, x + hh) - f(ctx, x - hh)) / (2 * hh);
        double fac = 4.0;
        for (int j = 1; j <= i; j++) {
            table[i][j] = (table[i][j - 1] * fac - table[i - 1][j - 1]) / (fac - 1);
            fac *= 4.0;
            double err = fmax(fabs(table[i][j] - table[i][j - 1]), fabs(table[i][j] - table[i - 1][j - 1]));
            if (err <= besterr) { besterr = err; best = table[i][j]; }
        }
        hh /= 1.4;
    }
    return best;
}

double diff2_at(Fn1 f, void *ctx, double x)
{
    double h = 2e-3 * (1.0 + fabs(x));
    double f0 = f(ctx, x);
    return (-f(ctx, x + 2 * h) + 16 * f(ctx, x + h) - 30 * f0 + 16 * f(ctx, x - h) - f(ctx, x - 2 * h)) / (12 * h * h);
}

double limit_at(Fn1 f, void *ctx, double x0, int side, bool *infinite)
{
    double vals[8];
    double h = 1e-2;
    for (int i = 0; i < 8; i++) {
        vals[i] = f(ctx, x0 + side * h);
        h *= 0.1;
    }
    if (infinite) *infinite = false;
    if (fabs(vals[7]) > 1e6 && fabs(vals[7]) > 10 * fabs(vals[5])) {
        if (infinite) *infinite = true;
        return vals[7] > 0 ? INFINITY : -INFINITY;
    }
    if (fabs(vals[6] - vals[5]) < fabs(vals[5] - vals[4]) || fabs(vals[6] - vals[5]) < 1e-9) return vals[6];
    return vals[5];
}

static int cmp_dbl(const void *a, const void *b)
{
    double x = *(const double *)a, y = *(const double *)b;
    return x < y ? -1 : (x > y ? 1 : 0);
}

static bool defined_at(double x, double v)
{
    return !isnan(v) && (isfinite(v) || fabs(x) > 60.0);
}

static double nice_snap(double v)
{
    double r6 = round(v * 1e6) / 1e6;
    if (fabs(r6 - v) <= 1e-9) return r6;
    double step = PI / 12.0;
    double pm = round(v / step) * step;
    if (fabs(pm - v) <= 1e-9) return pm;
    return v;
}

static double refine_edge(Fn1 f, void *ctx, double good, double bad)
{
    for (int i = 0; i < 200; i++) {
        double m = 0.5 * (good + bad);
        if (m == good || m == bad) break;
        if (defined_at(m, f(ctx, m))) good = m;
        else bad = m;
    }
    return good;
}

static void fmt_bound(double v, char *out, int n)
{
    if (v <= -1e300) { snprintf(out, (size_t)n, "-\xE2\x88\x9E"); return; }
    if (v >= 1e300) { snprintf(out, (size_t)n, "\xE2\x88\x9E"); return; }
    double r = round(v);
    if (fabs(v - r) < 1e-9 * fmax(1, fabs(v))) v = r;
    if (fmt_pi(v, out, n)) return;
    fmt_sig(v, 6, out, n);
}

static void append(char *dst, int cap, const char *s)
{
    size_t l = strlen(dst);
    snprintf(dst + l, (size_t)cap - l, "%s", s);
}

typedef struct {
    double lo, hi;
    bool lc, hc;
} Interval;

static void fmt_intervals(const Interval *iv, int n, char *out, int cap)
{
    out[0] = 0;
    if (n == 0) { snprintf(out, (size_t)cap, "\xE2\x88\x85 (empty)"); return; }
    if (n > 8) {
        snprintf(out, (size_t)cap, "%d separate intervals", n);
        return;
    }
    for (int i = 0; i < n; i++) {
        char a[40], b[40], seg[100];
        bool linf = iv[i].lo <= -1e300, hinf = iv[i].hi >= 1e300;
        fmt_bound(iv[i].lo, a, sizeof a);
        fmt_bound(iv[i].hi, b, sizeof b);
        if (!linf && !hinf && iv[i].lo == iv[i].hi) snprintf(seg, sizeof seg, "{%s}", a);
        else snprintf(seg, sizeof seg, "%c%s, %s%c", (iv[i].lc && !linf) ? '[' : '(', a, b, (iv[i].hc && !hinf) ? ']' : ')');
        if (i) append(out, cap, " \xE2\x88\xAA ");
        append(out, cap, seg);
    }
}

static int build_samples(double *xs, int cap)
{
    int n = 0;
    for (int i = -6000; i <= 6000 && n < cap; i++) xs[n++] = i * 0.01 + 1e-9 * ((i % 7) - 3);
    for (int i = -200; i <= 200 && n < cap; i++) xs[n++] = i;
    for (int i = -200; i <= 200 && n < cap; i++) xs[n++] = i * PI / 4.0;
    for (int i = 0; i < 400 && n + 2 < cap; i++) {
        double u = 60.0 * pow(1e9 / 60.0, i / 399.0);
        xs[n++] = u;
        xs[n++] = -u;
    }
    qsort(xs, (size_t)n, sizeof(double), cmp_dbl);
    int m = 0;
    for (int i = 0; i < n; i++) if (m == 0 || xs[i] > xs[m - 1]) xs[m++] = xs[i];
    return m;
}

static bool growth_test(Fn1 f, void *ctx, double x0, int dir, bool at_infinity, bool above)
{
    double best[10];
    int nb = 0;
    for (int k = 0; k < 10; k++) {
        double b = above ? -INFINITY : INFINITY;
        double lo = at_infinity ? pow(10.0, k + 2) : pow(10.0, -(k + 3) * 1.0);
        double hi = at_infinity ? pow(10.0, k + 3) : pow(10.0, -(k + 2) * 1.0);
        for (int i = 0; i < 300; i++) {
            double d = lo + (hi - lo) * i / 299.0;
            double x = at_infinity ? dir * d : x0 + dir * d * fmax(1.0, fabs(x0));
            double v = f(ctx, x);
            if (!isfinite(v)) continue;
            if (above ? v > b : v < b) b = v;
        }
        if (!isfinite(b)) return false;
        best[nb++] = b;
    }
    double sgn = above ? 1.0 : -1.0;
    if (sgn * best[nb - 1] > 1e9) return true;
    for (int k = 3; k < nb; k++) if (sgn * (best[k] - best[k - 1]) <= 1e-9) return false;
    double first = sgn * (best[3] - best[2]);
    double last = sgn * (best[nb - 1] - best[nb - 2]);
    return last >= 0.5 * first;
}

typedef struct {
    double x;
    int type;
} Special;

static int detect_breaks(Fn1 f, void *ctx, const double *xs, const double *ys, const bool *ok, int n, Special *sp, int maxsp)
{
    int ns = 0;
    for (int i = 2; i < n - 2 && ns < maxsp; i++) {
        if (xs[i] < -60.2 || xs[i] > 60.2) continue;
        if (!ok[i - 1] || !ok[i] || !ok[i + 1] || !isfinite(ys[i])) continue;
        double ai = fabs(ys[i]);
        double ref = fmax(fabs(ys[i - 1]), fabs(ys[i + 1]));
        bool peak = ai > 20.0 && ai >= ref && ai > fmin(fabs(ys[i - 1]), fabs(ys[i + 1]));
        if (peak) {
            double lo = xs[i - 1], hi = xs[i + 1];
            double a = lo, b = hi;
            for (int k = 0; k < 200; k++) {
                double m1 = a + (b - a) / 3, m2 = b - (b - a) / 3;
                double v1 = fabs(f(ctx, m1)), v2 = fabs(f(ctx, m2));
                if (isnan(v1)) v1 = INFINITY;
                if (isnan(v2)) v2 = INFINITY;
                if (v1 < v2) a = m1; else b = m2;
                if (b - a < 1e-14) break;
            }
            double px = 0.5 * (a + b);
            double best = fabs(f(ctx, px));
            if (isnan(best)) best = INFINITY;
            double span = hi - lo;
            for (int k = 3; k <= 12; k++) {
                double dd = span * pow(10.0, -k);
                double v1 = fabs(f(ctx, px + dd)), v2 = fabs(f(ctx, px - dd));
                if (isnan(v1)) v1 = INFINITY;
                if (isnan(v2)) v2 = INFINITY;
                best = fmax(best, fmax(v1, v2));
            }
            if (best > 1e3 * ref) {
                double x = nice_snap(px);
                if (ns == 0 || fabs(sp[ns - 1].x - x) > 1e-6) {
                    sp[ns].x = x;
                    sp[ns].type = 1;
                    ns++;
                }
                continue;
            }
        }
        double d = fabs(ys[i] - ys[i - 1]);
        double dprev = ok[i - 2] ? fabs(ys[i - 1] - ys[i - 2]) : d;
        double dnext = ok[i + 2] ? fabs(ys[i + 2] - ys[i + 1]) : d;
        double neigh = fmax(dprev, dnext);
        if (d < 1e-3 || d < 12.0 * neigh + 1e-6 || xs[i] - xs[i - 1] > 0.5) continue;
        double a = xs[i - 1], b = xs[i], fa = ys[i - 1], fb = ys[i];
        bool lost = false;
        for (int k = 0; k < 60; k++) {
            double m = 0.5 * (a + b);
            double fm = f(ctx, m);
            if (!defined_at(m, fm)) { lost = true; break; }
            if (fabs(fm - fa) > fabs(fb - fm)) { b = m; fb = fm; }
            else { a = m; fa = fm; }
        }
        if (lost || fabs(fb - fa) > 0.3 * d) {
            double x = nice_snap(0.5 * (a + b));
            if (ns == 0 || fabs(sp[ns - 1].x - x) > 1e-6) {
                sp[ns].x = x;
                sp[ns].type = (fabs(fa) > 1e5 || fabs(fb) > 1e5) ? 1 : 2;
                ns++;
            }
        }
    }
    return ns;
}

typedef struct {
    double v;
    bool att;
} Cand;

static void cand_min(Cand *c, double v, bool att)
{
    if (v < c->v) { c->v = v; c->att = att; }
    else if (att && fabs(v - c->v) <= 1e-9 * (1 + fabs(v))) c->att = true;
}

static void cand_max(Cand *c, double v, bool att)
{
    if (v > c->v) { c->v = v; c->att = att; }
    else if (att && fabs(v - c->v) <= 1e-9 * (1 + fabs(v))) c->att = true;
}

static double edge_limit(Fn1 f, void *ctx, double x0, double dir, double w)
{
    double prev = NAN, best = NAN, besterr = INFINITY;
    for (int k = 4; k <= 11; k++) {
        double v = f(ctx, x0 + dir * w * pow(10.0, -k));
        if (isfinite(v) && isfinite(prev)) {
            double err = fabs(v - prev);
            if (err <= besterr) { besterr = err; best = v; }
        }
        prev = v;
    }
    if (isfinite(best)) return best;
    return f(ctx, x0 + dir * w * 1e-8);
}

static void range_of_piece(Fn1 f, void *ctx, const double *xs, const double *ys, const bool *ok, int n, double a, double b, bool aopen, bool bopen, Interval *out, bool *valid)
{
    Cand mn = { INFINITY, false }, mx = { -INFINITY, false };
    double xmn = 0, xmx = 0;
    int cnt = 0;
    double margin_a = isfinite(a) ? 1e-9 * fmax(1.0, fabs(a)) : 0.0;
    double margin_b = isfinite(b) ? 1e-9 * fmax(1.0, fabs(b)) : 0.0;
    for (int s = 0; s < n; s++) {
        double x = xs[s];
        if (x <= a + margin_a || x >= b - margin_b || !ok[s] || !isfinite(ys[s])) continue;
        cnt++;
        bool far = fabs(x) > 1e5;
        bool inner = s > 0 && s + 1 < n && ok[s - 1] && ok[s + 1] && xs[s - 1] > a + margin_a && xs[s + 1] < b - margin_b &&
                     isfinite(ys[s - 1]) && isfinite(ys[s + 1]);
        if (fabs(ys[s]) < 1e-300 && fabs(x) > 20.0) far = true;
        bool is_min = inner && !far && ys[s] <= ys[s - 1] && ys[s] <= ys[s + 1];
        bool is_max = inner && !far && ys[s] >= ys[s - 1] && ys[s] >= ys[s + 1];
        if (ys[s] < mn.v - 1e-9 * (1 + fabs(mn.v)) || cnt == 1) xmn = x;
        if (ys[s] > mx.v + 1e-9 * (1 + fabs(mx.v)) || cnt == 1) xmx = x;
        cand_min(&mn, ys[s], is_min);
        cand_max(&mx, ys[s], is_max);
    }
    if (cnt == 0) { *valid = false; return; }
    double ends[2] = { a, b };
    bool opens[2] = { aopen, bopen };
    bool lo_inf = false, hi_inf = false;
    for (int q = 0; q < 2; q++) {
        double x0 = ends[q];
        if (fabs(x0) > 1e300) {
            double far = (q == 0 ? -1.0 : 1.0) * 1e15;
            double v = f(ctx, far);
            if (isfinite(v)) { cand_min(&mn, v, false); cand_max(&mx, v, false); }
            continue;
        }
        double dir = q == 0 ? 1.0 : -1.0;
        double w = fmax(1.0, fabs(x0));
        double v = edge_limit(f, ctx, x0, dir, w);
        if (isfinite(v)) { cand_min(&mn, v, false); cand_max(&mx, v, false); }
        if (!opens[q]) {
            double ve = f(ctx, x0);
            if (isfinite(ve)) { cand_min(&mn, ve, true); cand_max(&mx, ve, true); }
        }
        if (growth_test(f, ctx, x0, (int)dir, false, true)) hi_inf = true;
        if (growth_test(f, ctx, x0, (int)dir, false, false)) lo_inf = true;
    }
    if (a <= -1e300) {
        if (growth_test(f, ctx, 0, -1, true, true)) hi_inf = true;
        if (growth_test(f, ctx, 0, -1, true, false)) lo_inf = true;
    }
    if (b >= 1e300) {
        if (growth_test(f, ctx, 0, 1, true, true)) hi_inf = true;
        if (growth_test(f, ctx, 0, 1, true, false)) lo_inf = true;
    }
    if (mx.v > 1e9) hi_inf = true;
    if (mn.v < -1e9) lo_inf = true;
    if (!lo_inf && mn.att && fabs(xmn) < 1e5) {
        double span = 0.02 * fmax(1.0, fabs(xmn));
        double fx;
        golden_extremum(f, ctx, fmax(xmn - span, a), fmin(xmn + span, b), false, &fx);
        if (isfinite(fx) && fx < mn.v) mn.v = fx;
    }
    if (!hi_inf && mx.att && fabs(xmx) < 1e5) {
        double span = 0.02 * fmax(1.0, fabs(xmx));
        double fx;
        golden_extremum(f, ctx, fmax(xmx - span, a), fmin(xmx + span, b), true, &fx);
        if (isfinite(fx) && fx > mx.v) mx.v = fx;
    }
    out->lo = lo_inf ? -INFINITY : mn.v;
    out->hi = hi_inf ? INFINITY : mx.v;
    out->lc = !lo_inf && mn.att;
    out->hc = !hi_inf && mx.att;
    *valid = true;
}

static bool intervals_touch(const Interval *pv, const Interval *r)
{
    if (r->lo <= -1e300 || pv->hi >= 1e300) return r->lo <= pv->hi;
    double tol = 1e-6 * fmax(1.0, fabs(pv->hi));
    if (r->lo < pv->hi - tol) return true;
    return fabs(r->lo - pv->hi) <= tol && (r->lc || pv->hc);
}

static void sort_intervals(Interval *iv, int n)
{
    for (int a = 1; a < n; a++) {
        Interval t = iv[a];
        int b = a - 1;
        while (b >= 0 && (iv[b].lo > t.lo || (iv[b].lo == t.lo && !iv[b].lc && t.lc))) { iv[b + 1] = iv[b]; b--; }
        iv[b + 1] = t;
    }
}

void analyze_function(Fn1 f, void *ctx, DomainRange *out)
{
    enum { CAP = 14000 };
    double *xs = malloc(sizeof(double) * CAP);
    double *ys = malloc(sizeof(double) * CAP);
    bool *ok = malloc(sizeof(bool) * CAP);
    int n = build_samples(xs, CAP);
    int nvalid = 0;
    for (int i = 0; i < n; i++) {
        ys[i] = f(ctx, xs[i]);
        ok[i] = defined_at(xs[i], ys[i]);
        nvalid += ok[i];
    }
    if (nvalid == 0) {
        snprintf(out->domain, sizeof out->domain, "\xE2\x88\x85 (no real values)");
        snprintf(out->range, sizeof out->range, "\xE2\x88\x85");
        free(xs); free(ys); free(ok);
        return;
    }
    double excl[400];
    int ne = 0;
    bool *filled = malloc(sizeof(bool) * CAP);
    memcpy(filled, ok, sizeof(bool) * (size_t)n);
    for (int i = 1; i < n - 1; i++) {
        if (!ok[i] && ok[i - 1] && ok[i + 1] && xs[i + 1] - xs[i - 1] < 0.5 && ne < 390) {
            excl[ne++] = nice_snap(xs[i]);
            filled[i] = true;
        }
    }
    Special sp[100];
    int nsp = detect_breaks(f, ctx, xs, ys, filled, n, sp, 100);
    double jumps[100];
    int nj = 0;
    for (int k = 0; k < nsp; k++) {
        if (sp[k].type == 1) { if (ne < 399) excl[ne++] = sp[k].x; }
        else jumps[nj++] = sp[k].x;
    }
    qsort(excl, (size_t)ne, sizeof(double), cmp_dbl);
    int m = 0;
    for (int k = 0; k < ne; k++) if (m == 0 || fabs(excl[k] - excl[m - 1]) > 1e-6) excl[m++] = excl[k];
    ne = m;

    Interval dom[64];
    int nd = 0;
    int i = 0;
    while (i < n && nd < 64) {
        if (!filled[i]) { i++; continue; }
        int j = i;
        while (j + 1 < n && filled[j + 1]) j++;
        Interval iv;
        if (i > 0) {
            double g = refine_edge(f, ctx, xs[i], xs[i - 1]);
            double sn = nice_snap(g);
            if (sn != g) { iv.lo = sn; iv.lc = defined_at(sn, f(ctx, sn)); }
            else { iv.lo = g; iv.lc = true; }
        } else { iv.lo = -INFINITY; iv.lc = false; }
        if (j < n - 1) {
            double g = refine_edge(f, ctx, xs[j], xs[j + 1]);
            double sn = nice_snap(g);
            if (sn != g) { iv.hi = sn; iv.hc = defined_at(sn, f(ctx, sn)); }
            else { iv.hi = g; iv.hc = true; }
        } else { iv.hi = INFINITY; iv.hc = false; }
        dom[nd++] = iv;
        i = j + 1;
    }

    bool periodic = false;
    double per = 0, base = 0;
    if (ne >= 6) {
        double d = excl[1] - excl[0];
        bool good = d > 1e-3;
        for (int k = 2; k < ne && good; k++) if (fabs((excl[k] - excl[k - 1]) - d) > 1e-5 * fmax(1.0, d)) good = false;
        if (good) {
            periodic = true;
            per = d;
            base = fmod(excl[0], d);
            if (base < 0) base += d;
            if (fabs(base - d) < 1e-6) base = 0;
        }
    }
    bool full = nd == 1 && dom[0].lo <= -1e300 && dom[0].hi >= 1e300 && ne == 0;
    if (periodic && nd == 1 && dom[0].lo <= -1e300 && dom[0].hi >= 1e300) {
        char b[40], p[40];
        if (!fmt_pi(base, b, sizeof b)) fmt_sig(base, 6, b, sizeof b);
        if (!fmt_pi(per, p, sizeof p)) fmt_sig(per, 6, p, sizeof p);
        if (fabs(base) < 1e-9) snprintf(out->domain, sizeof out->domain, "x \xE2\x89\xA0 n\xC2\xB7%s,  n \xE2\x88\x88 \xE2\x84\xA4", p);
        else snprintf(out->domain, sizeof out->domain, "x \xE2\x89\xA0 %s + n\xC2\xB7%s,  n \xE2\x88\x88 \xE2\x84\xA4", b, p);
    } else if (full) {
        snprintf(out->domain, sizeof out->domain, "(-\xE2\x88\x9E, \xE2\x88\x9E)");
    } else {
        Interval parts[120];
        int np = 0;
        for (int k = 0; k < nd; k++) {
            double lo = dom[k].lo;
            bool lc = dom[k].lc;
            for (int e = 0; e < ne; e++) {
                if (excl[e] > lo && excl[e] < dom[k].hi && np < 110) {
                    parts[np].lo = lo; parts[np].lc = lc;
                    parts[np].hi = excl[e]; parts[np].hc = false;
                    np++;
                    lo = excl[e];
                    lc = false;
                }
            }
            if (np < 118) {
                parts[np].lo = lo; parts[np].lc = lc;
                parts[np].hi = dom[k].hi; parts[np].hc = dom[k].hc;
                np++;
            }
        }
        fmt_intervals(parts, np, out->domain, sizeof out->domain);
    }

    double brk[500];
    int nb = 0;
    for (int k = 0; k < ne; k++) brk[nb++] = excl[k];
    for (int k = 0; k < nj; k++) brk[nb++] = jumps[k];
    qsort(brk, (size_t)nb, sizeof(double), cmp_dbl);
    Interval rng[200];
    int nr = 0;
    for (int k = 0; k < nd; k++) {
        double edges[510];
        int ned = 0;
        edges[ned++] = dom[k].lo;
        for (int q = 0; q < nb; q++) if (brk[q] > dom[k].lo && brk[q] < dom[k].hi && (ned == 1 || brk[q] - edges[ned - 1] > 1e-9)) edges[ned++] = brk[q];
        edges[ned++] = dom[k].hi;
        for (int e = 0; e + 1 < ned && nr < 190; e++) {
            bool aopen = e > 0 || !dom[k].lc;
            bool bopen = e + 2 < ned || !dom[k].hc;
            Interval r;
            bool valid;
            if (periodic && (!isfinite(edges[e]) || !isfinite(edges[e + 1]))) continue;
            range_of_piece(f, ctx, xs, ys, filled, n, edges[e], edges[e + 1], aopen, bopen, &r, &valid);
            if (valid) rng[nr++] = r;
        }
    }
    for (int k = 0; k < nj && nr < 199; k++) {
        double v = f(ctx, jumps[k]);
        if (isfinite(v)) {
            rng[nr].lo = rng[nr].hi = v;
            rng[nr].lc = rng[nr].hc = true;
            nr++;
        }
    }
    sort_intervals(rng, nr);
    Interval rm[200];
    int nrm = 0;
    for (int k = 0; k < nr; k++) {
        if (nrm > 0 && intervals_touch(&rm[nrm - 1], &rng[k])) {
            Interval *pv = &rm[nrm - 1];
            double tol = isfinite(pv->hi) ? 1e-6 * fmax(1.0, fabs(pv->hi)) : 0;
            if (rng[k].hi > pv->hi + tol) { pv->hi = rng[k].hi; pv->hc = rng[k].hc; }
            else if (fabs(rng[k].hi - pv->hi) <= tol || (isinf(rng[k].hi) && isinf(pv->hi))) pv->hc = pv->hc || rng[k].hc;
            continue;
        }
        rm[nrm++] = rng[k];
    }
    if (nj >= 10) {
        int keep = 0;
        for (int k = 0; k < nrm; k++) if (isfinite(rm[k].lo) && isfinite(rm[k].hi)) rm[keep++] = rm[k];
        nrm = keep;
    }
    bool discrete = nrm > 6;
    for (int k = 0; k < nrm && discrete; k++) if (fabs(rm[k].hi - rm[k].lo) > 1e-9) discrete = false;
    if (discrete) {
        double step = rm[1].lo - rm[0].lo;
        bool arith = step > 0;
        for (int k = 2; k < nrm; k++) if (fabs((rm[k].lo - rm[k - 1].lo) - step) > 1e-9) arith = false;
        if (arith && fabs(step - 1.0) < 1e-12 && fabs(fmod(rm[0].lo, 1.0)) < 1e-12) snprintf(out->range, sizeof out->range, "integers \xE2\x84\xA4");
        else if (arith) {
            char st[40], off[40];
            fmt_sig(step, 6, st, sizeof st);
            fmt_sig(fmod(rm[0].lo, step), 6, off, sizeof off);
            snprintf(out->range, sizeof out->range, "{%s\xC2\xB7n + %s : n \xE2\x88\x88 \xE2\x84\xA4}", st, off);
        } else snprintf(out->range, sizeof out->range, "%d discrete values", nrm);
    } else {
        fmt_intervals(rm, nrm, out->range, sizeof out->range);
    }
    free(xs); free(ys); free(ok); free(filled);
}

void analyze_minmax(Fn1 fx, Fn1 fy, void *ctx, double t0, double t1, char *xr, char *yr, int n)
{
    double x0 = INFINITY, x1 = -INFINITY, y0 = INFINITY, y1 = -INFINITY;
    int N = 6000;
    for (int i = 0; i <= N; i++) {
        double t = t0 + (t1 - t0) * i / N;
        double x = fx(ctx, t), y = fy(ctx, t);
        if (!isfinite(x) || !isfinite(y)) continue;
        if (x < x0) x0 = x;
        if (x > x1) x1 = x;
        if (y < y0) y0 = y;
        if (y > y1) y1 = y;
    }
    if (x0 > x1) { snprintf(xr, (size_t)n, "no real points"); snprintf(yr, (size_t)n, "no real points"); return; }
    char a[40], b[40], c[40], d[40];
    fmt_bound(x0, a, sizeof a); fmt_bound(x1, b, sizeof b);
    fmt_bound(y0, c, sizeof c); fmt_bound(y1, d, sizeof d);
    snprintf(xr, (size_t)n, "[%s, %s]", a, b);
    snprintf(yr, (size_t)n, "[%s, %s]", c, d);
}

bool solve_linear(double *a, double *b, int n)
{
    for (int i = 0; i < n; i++) {
        int piv = i;
        for (int r = i + 1; r < n; r++) if (fabs(a[r * n + i]) > fabs(a[piv * n + i])) piv = r;
        if (fabs(a[piv * n + i]) < 1e-14) return false;
        if (piv != i) {
            for (int c = 0; c < n; c++) { double t = a[i * n + c]; a[i * n + c] = a[piv * n + c]; a[piv * n + c] = t; }
            double t = b[i]; b[i] = b[piv]; b[piv] = t;
        }
        for (int r = i + 1; r < n; r++) {
            double f = a[r * n + i] / a[i * n + i];
            for (int c = i; c < n; c++) a[r * n + c] -= f * a[i * n + c];
            b[r] -= f * b[i];
        }
    }
    for (int i = n - 1; i >= 0; i--) {
        double s = b[i];
        for (int c = i + 1; c < n; c++) s -= a[i * n + c] * b[c];
        b[i] = s / a[i * n + i];
    }
    return true;
}

bool poly_fit(const double *xs, const double *ys, int n, int deg, double *coef)
{
    if (deg < 0 || deg > 8 || n <= deg) return false;
    int m = deg + 1;
    double A[81], B[9];
    memset(A, 0, sizeof A);
    memset(B, 0, sizeof B);
    for (int i = 0; i < n; i++) {
        double pw[17];
        pw[0] = 1;
        for (int k = 1; k <= 2 * deg; k++) pw[k] = pw[k - 1] * xs[i];
        for (int r = 0; r < m; r++) {
            for (int c = 0; c < m; c++) A[r * m + c] += pw[r + c];
            B[r] += pw[r] * ys[i];
        }
    }
    if (!solve_linear(A, B, m)) return false;
    for (int k = 0; k < m; k++) coef[k] = B[k];
    return true;
}

double poly_eval(const double *coef, int deg, double x)
{
    double r = 0;
    for (int k = deg; k >= 0; k--) r = r * x + coef[k];
    return r;
}

double r_squared(const double *xs, const double *ys, int n, double (*model)(const double *, double), const double *par)
{
    double mean = 0;
    for (int i = 0; i < n; i++) mean += ys[i];
    mean /= n;
    double ss_res = 0, ss_tot = 0;
    for (int i = 0; i < n; i++) {
        double e = ys[i] - model(par, xs[i]);
        ss_res += e * e;
        ss_tot += (ys[i] - mean) * (ys[i] - mean);
    }
    return ss_tot > 0 ? 1.0 - ss_res / ss_tot : 1.0;
}

int poly_roots(const double *coef, int deg, double *re, double *im)
{
    while (deg > 0 && fabs(coef[deg]) < 1e-300) deg--;
    if (deg < 1) return 0;
    double c[20];
    for (int i = 0; i <= deg; i++) c[i] = coef[i] / coef[deg];
    double zr[20], zi[20];
    double radius = 1.0;
    for (int i = 0; i < deg; i++) radius = fmax(radius, 1.0 + fabs(c[i]));
    for (int i = 0; i < deg; i++) {
        double ang = 2 * PI * i / deg + 0.4;
        zr[i] = radius * 0.5 * cos(ang);
        zi[i] = radius * 0.5 * sin(ang);
    }
    for (int it = 0; it < 500; it++) {
        double change = 0;
        for (int i = 0; i < deg; i++) {
            double pr = 1, pi_ = 0;
            for (int k = deg - 1; k >= 0; k--) {
                double nr = pr * zr[i] - pi_ * zi[i] + c[k];
                double ni = pr * zi[i] + pi_ * zr[i];
                pr = nr; pi_ = ni;
            }
            double dr = 1, di = 0;
            for (int j = 0; j < deg; j++) {
                if (j == i) continue;
                double ar = zr[i] - zr[j], ai = zi[i] - zi[j];
                double nr = dr * ar - di * ai, ni = dr * ai + di * ar;
                dr = nr; di = ni;
            }
            double den = dr * dr + di * di;
            if (den < 1e-300) continue;
            double qr = (pr * dr + pi_ * di) / den, qi = (pi_ * dr - pr * di) / den;
            zr[i] -= qr;
            zi[i] -= qi;
            change = fmax(change, fabs(qr) + fabs(qi));
        }
        if (change < 1e-14) break;
    }
    for (int i = 0; i < deg; i++) {
        re[i] = fabs(zr[i]) < 1e-10 ? 0 : zr[i];
        im[i] = fabs(zi[i]) < 1e-10 ? 0 : zi[i];
    }
    return deg;
}

void stats_of(const double *v, int n, Stats *s)
{
    memset(s, 0, sizeof *s);
    s->n = n;
    if (n == 0) return;
    double *t = malloc(sizeof(double) * (size_t)n);
    memcpy(t, v, sizeof(double) * (size_t)n);
    qsort(t, (size_t)n, sizeof(double), cmp_dbl);
    for (int i = 0; i < n; i++) s->sum += t[i];
    s->mean = s->sum / n;
    double ss = 0;
    for (int i = 0; i < n; i++) ss += (t[i] - s->mean) * (t[i] - s->mean);
    s->var = n > 1 ? ss / (n - 1) : 0;
    s->sd = sqrt(s->var);
    s->min = t[0];
    s->max = t[n - 1];
    s->median = n & 1 ? t[n / 2] : 0.5 * (t[n / 2 - 1] + t[n / 2]);
    int h = n / 2;
    if (n >= 2) {
        double *lo = t, *hi = t + (n & 1 ? h + 1 : h);
        int nl = h, nh_ = n - (n & 1 ? h + 1 : h);
        s->q1 = nl & 1 ? lo[nl / 2] : 0.5 * (lo[nl / 2 - 1] + lo[nl / 2]);
        s->q3 = nh_ & 1 ? hi[nh_ / 2] : 0.5 * (hi[nh_ / 2 - 1] + hi[nh_ / 2]);
    } else s->q1 = s->q3 = t[0];
    free(t);
}

int prime_factors(unsigned long long n, unsigned long long *out, int max)
{
    int k = 0;
    for (unsigned long long d = 2; d * d <= n && k < max; d += (d == 2 ? 1 : 2)) {
        while (n % d == 0 && k < max) { out[k++] = d; n /= d; }
    }
    if (n > 1 && k < max) out[k++] = n;
    return k;
}
