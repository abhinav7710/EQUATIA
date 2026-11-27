#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <ctype.h>
#include "app.h"

void log_line(const char *fmt, ...)
{
    char buf[600];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    const char *p = buf;
    while (*p) {
        int n = 0;
        const char *q = p;
        while (*q && *q != '\n' && n < 120) { q++; n++; }
        if (app.nlog >= MAXLOG) {
            memmove(app.logbuf[0], app.logbuf[1], sizeof(app.logbuf[0]) * (MAXLOG - 1));
            app.nlog--;
        }
        memcpy(app.logbuf[app.nlog], p, (size_t)n);
        app.logbuf[app.nlog][n] = 0;
        app.nlog++;
        p = q;
        if (*p == '\n') p++;
    }
    app.log_scroll = 0;
}

void console_welcome(void)
{
    log_line("EQUATIA math console.");
    log_line("Type help for all commands, or just");
    log_line("evaluate: sin(pi/6) + 2^10");
}

static double cf(void *ctx, double x)
{
    env.v[SLOT_X] = x;
    return ev((const Node *)ctx);
}

static void show_value(const char *label, double v)
{
    char b[64];
    fmt_sig(v, 12, b, sizeof b);
    long p, q;
    if (isfinite(v) && fabs(v - round(v)) > 1e-9 && rationalize(v, &p, &q, 2000) && q > 1) log_line("%s%s  \xE2\x89\x88  %ld/%ld", label, b, p, q);
    else log_line("%s%s", label, b);
}

static bool compile(const char *text, Node **root, Arena *ar)
{
    char err[112];
    uint64_t used;
    if (!parse_single(text, root, ar, &used, err)) { log_line("error: %s", err); return false; }
    return true;
}

static void free_arena(Arena *ar)
{
    Parsed p;
    memset(&p, 0, sizeof p);
    p.arena = *ar;
    parsed_free(&p);
}

static int split_words(char *s, char **w, int max)
{
    int n = 0;
    while (*s && n < max) {
        while (*s == ' ') s++;
        if (!*s) break;
        w[n++] = s;
        while (*s && *s != ' ') s++;
        if (*s) *s++ = 0;
    }
    return n;
}

static int parse_nums(char **w, int n, double *out, int max)
{
    int k = 0;
    for (int i = 0; i < n && k < max; i++) {
        char err[112];
        double v = eval_text(w[i], err);
        if (isnan(v)) { log_line("bad number '%s'", w[i]); return -1; }
        out[k++] = v;
    }
    return k;
}

static void cmd_help(void)
{
    log_line("Evaluate:  2+3*4   sin(pi/4)   nCr(10,3)   mean(1,2,3)");
    log_line("solve <f(x)> [from a to b]    real roots of f");
    log_line("deriv <f(x)> at <x>           derivative");
    log_line("integrate <f(x)> from a to b  definite integral");
    log_line("limit <f(x)> at <x>           two-sided limit");
    log_line("tangent <f(x)> at <x>         tangent line equation");
    log_line("table <f(x)> from a to b step s");
    log_line("roots c_n ... c_0             polynomial roots, complex too");
    log_line("factor n | gcd a b | lcm a b | isprime n | primes a b");
    log_line("base n b                      convert n to base b (2-36)");
    log_line("stats x1 x2 ...               mean, median, sd, quartiles");
    log_line("fit linear|quad|cubic|exp|power|log x1 y1 x2 y2 ...");
    log_line("det|inv|transpose a11 a12 ..  square matrix, size inferred");
    log_line("lsolve a11 a12 b1 a21 a22 b2  solve a linear system");
    log_line("convert 5 km mi               length, mass, temperature");
    log_line("plot <equation>               add a graph row");
    log_line("deg | rad | theme | clear | save name | load name");
}

static void cmd_solve(char *rest)
{
    double lo = -100, hi = 100;
    char *from = strstr(rest, " from ");
    if (from) {
        *from = 0;
        char *to = strstr(from + 6, " to ");
        if (to) {
            *to = 0;
            lo = eval_text(from + 6, NULL);
            hi = eval_text(to + 4, NULL);
        }
    }
    char *eq = strchr(rest, '=');
    char buf[600];
    if (eq) { *eq = 0; snprintf(buf, sizeof buf, "(%s)-(%s)", rest, eq + 1); }
    else snprintf(buf, sizeof buf, "%s", rest);
    Node *root;
    Arena ar = {0};
    if (!compile(buf, &root, &ar)) return;
    double r[64];
    int n = find_roots(cf, root, lo, hi, 20000, r, 64);
    if (n == 0) log_line("no real roots found in [%g, %g]", lo, hi);
    for (int i = 0; i < n; i++) {
        char b[64];
        fmt_sig(r[i], 12, b, sizeof b);
        log_line("x = %s", b);
    }
    free_arena(&ar);
}

static void cmd_roots(char **w, int n)
{
    double c[20];
    int k = parse_nums(w, n, c, 20);
    if (k < 2) { log_line("give coefficients from highest degree down"); return; }
    double asc[20];
    for (int i = 0; i < k; i++) asc[i] = c[k - 1 - i];
    double re[20], im[20];
    int m = poly_roots(asc, k - 1, re, im);
    for (int i = 0; i < m; i++) {
        char a[48], b[48];
        fmt_sig(re[i], 10, a, sizeof a);
        fmt_sig(fabs(im[i]), 10, b, sizeof b);
        if (im[i] == 0) log_line("z%d = %s", i + 1, a);
        else log_line("z%d = %s %c %si", i + 1, a, im[i] < 0 ? '-' : '+', b);
    }
}

static void cmd_factor(char **w, int n)
{
    if (n < 1) return;
    double v = eval_text(w[0], NULL);
    if (!(v >= 2) || v != floor(v) || v > 1.8e19) { log_line("give an integer >= 2"); return; }
    unsigned long long f[64];
    int k = prime_factors((unsigned long long)v, f, 64);
    char out[300] = "";
    int len = 0;
    for (int i = 0; i < k; ) {
        int j = i;
        while (j < k && f[j] == f[i]) j++;
        if (j - i > 1) len += snprintf(out + len, sizeof out - (size_t)len, "%s%llu^%d", i ? " \xC3\x97 " : "", f[i], j - i);
        else len += snprintf(out + len, sizeof out - (size_t)len, "%s%llu", i ? " \xC3\x97 " : "", f[i]);
        i = j;
    }
    log_line("%.0f = %s%s", v, out, k == 1 ? "  (prime)" : "");
}

static void cmd_stats(char **w, int n)
{
    double v[200];
    int k = parse_nums(w, n, v, 200);
    if (k < 1) return;
    Stats s;
    stats_of(v, k, &s);
    show_value("count   ", s.n);
    show_value("sum     ", s.sum);
    show_value("mean    ", s.mean);
    show_value("median  ", s.median);
    show_value("std dev ", s.sd);
    show_value("variance ", s.var);
    show_value("min     ", s.min);
    show_value("Q1      ", s.q1);
    show_value("Q3      ", s.q3);
    show_value("max     ", s.max);
}

static double model_exp(const double *p, double x) { return p[0] * exp(p[1] * x); }
static double model_pow(const double *p, double x) { return p[0] * pow(x, p[1]); }
static double model_log(const double *p, double x) { return p[0] + p[1] * log(x); }
static double model_poly2(const double *p, double x) { return poly_eval(p, 2, x); }
static double model_poly3(const double *p, double x) { return poly_eval(p, 3, x); }
static double model_poly1(const double *p, double x) { return poly_eval(p, 1, x); }

bool regress(int model, const double *xs, const double *ys, int n, char *eq, int cap, double *r2)
{
    double c[10];
    char a[40], b[40], d[40], e[40];
    if (model == 0 || model == 1 || model == 2) {
        int deg = model + 1;
        if (!poly_fit(xs, ys, n, deg, c)) return false;
        double (*m)(const double *, double) = model == 0 ? model_poly1 : (model == 1 ? model_poly2 : model_poly3);
        *r2 = r_squared(xs, ys, n, m, c);
        fmt_sig(c[0], 8, a, sizeof a); fmt_sig(c[1], 8, b, sizeof b);
        if (deg == 1) snprintf(eq, (size_t)cap, "y=(%s)+(%s)*x", a, b);
        else if (deg == 2) { fmt_sig(c[2], 8, d, sizeof d); snprintf(eq, (size_t)cap, "y=(%s)+(%s)*x+(%s)*x^2", a, b, d); }
        else { fmt_sig(c[2], 8, d, sizeof d); fmt_sig(c[3], 8, e, sizeof e); snprintf(eq, (size_t)cap, "y=(%s)+(%s)*x+(%s)*x^2+(%s)*x^3", a, b, d, e); }
        return true;
    }
    double lx[400], ly[400];
    if (n > 400) n = 400;
    for (int i = 0; i < n; i++) {
        if (model == 3) { if (ys[i] <= 0) return false; lx[i] = xs[i]; ly[i] = log(ys[i]); }
        else if (model == 4) { if (xs[i] <= 0 || ys[i] <= 0) return false; lx[i] = log(xs[i]); ly[i] = log(ys[i]); }
        else { if (xs[i] <= 0) return false; lx[i] = log(xs[i]); ly[i] = ys[i]; }
    }
    double l[2];
    if (!poly_fit(lx, ly, n, 1, l)) return false;
    if (model == 3) { c[0] = exp(l[0]); c[1] = l[1]; *r2 = r_squared(xs, ys, n, model_exp, c); fmt_sig(c[0], 8, a, sizeof a); fmt_sig(c[1], 8, b, sizeof b); snprintf(eq, (size_t)cap, "y=(%s)*e^((%s)*x)", a, b); }
    else if (model == 4) { c[0] = exp(l[0]); c[1] = l[1]; *r2 = r_squared(xs, ys, n, model_pow, c); fmt_sig(c[0], 8, a, sizeof a); fmt_sig(c[1], 8, b, sizeof b); snprintf(eq, (size_t)cap, "y=(%s)*x^(%s)", a, b); }
    else { c[0] = l[0]; c[1] = l[1]; *r2 = r_squared(xs, ys, n, model_log, c); fmt_sig(c[0], 8, a, sizeof a); fmt_sig(c[1], 8, b, sizeof b); snprintf(eq, (size_t)cap, "y=(%s)+(%s)*ln(x)", a, b); }
    return true;
}

static void cmd_fit(char **w, int n)
{
    static const char *names[] = { "linear", "quad", "cubic", "exp", "power", "log" };
    int model = -1;
    for (int i = 0; i < 6; i++) if (n > 0 && strcmp(w[0], names[i]) == 0) model = i;
    if (model < 0 || n < 5 || (n - 1) % 2) { log_line("usage: fit linear|quad|cubic|exp|power|log x1 y1 x2 y2 ..."); return; }
    double v[200];
    int k = parse_nums(w + 1, n - 1, v, 200);
    if (k < 4) return;
    double xs[100], ys[100];
    for (int i = 0; i < k / 2; i++) { xs[i] = v[2 * i]; ys[i] = v[2 * i + 1]; }
    char eq[200];
    double r2;
    if (!regress(model, xs, ys, k / 2, eq, sizeof eq, &r2)) { log_line("fit failed (check data domain)"); return; }
    log_line("%s", eq);
    show_value("R\xC2\xB2 = ", r2);
}

static void cmd_matrix(const char *op, char **w, int n)
{
    double v[100];
    int k = parse_nums(w, n, v, 100);
    if (k < 1) return;
    int d = (int)lround(sqrt((double)k));
    if (d * d != k || d > 9) { log_line("need a square number of entries"); return; }
    if (strcmp(op, "transpose") == 0) {
        for (int i = 0; i < d; i++) {
            char row[300] = "";
            int len = 0;
            for (int j = 0; j < d; j++) { char b[40]; fmt_sig(v[j * d + i], 8, b, sizeof b); len += snprintf(row + len, sizeof row - (size_t)len, "%s  ", b); }
            log_line("%s", row);
        }
        return;
    }
    double a[81];
    memcpy(a, v, sizeof(double) * (size_t)k);
    double det = 1;
    for (int i = 0; i < d; i++) {
        int piv = i;
        for (int r = i + 1; r < d; r++) if (fabs(a[r * d + i]) > fabs(a[piv * d + i])) piv = r;
        if (fabs(a[piv * d + i]) < 1e-14) { det = 0; break; }
        if (piv != i) { for (int c = 0; c < d; c++) { double t = a[i * d + c]; a[i * d + c] = a[piv * d + c]; a[piv * d + c] = t; } det = -det; }
        det *= a[i * d + i];
        for (int r = i + 1; r < d; r++) {
            double f = a[r * d + i] / a[i * d + i];
            for (int c = i; c < d; c++) a[r * d + c] -= f * a[i * d + c];
        }
    }
    if (strcmp(op, "det") == 0) { show_value("det = ", det); return; }
    if (fabs(det) < 1e-12) { log_line("matrix is singular"); return; }
    for (int col = 0; col < d; col++) {
        double m[81], b[9];
        memcpy(m, v, sizeof(double) * (size_t)k);
        for (int i = 0; i < d; i++) b[i] = i == col ? 1 : 0;
        solve_linear(m, b, d);
        static double inv[81];
        for (int i = 0; i < d; i++) inv[i * d + col] = b[i];
        if (col == d - 1) {
            for (int i = 0; i < d; i++) {
                char row[300] = "";
                int len = 0;
                for (int j = 0; j < d; j++) { char t[40]; fmt_sig(inv[i * d + j], 8, t, sizeof t); len += snprintf(row + len, sizeof row - (size_t)len, "%s  ", t); }
                log_line("%s", row);
            }
        }
    }
}

static void cmd_lsolve(char **w, int n)
{
    double v[110];
    int k = parse_nums(w, n, v, 110);
    int d = 1;
    while (d * (d + 1) < k) d++;
    if (d * (d + 1) != k || d > 9) { log_line("need n*(n+1) numbers: each row has n coefficients then the constant"); return; }
    double a[81], b[9];
    for (int i = 0; i < d; i++) { for (int j = 0; j < d; j++) a[i * d + j] = v[i * (d + 1) + j]; b[i] = v[i * (d + 1) + d]; }
    if (!solve_linear(a, b, d)) { log_line("no unique solution"); return; }
    for (int i = 0; i < d; i++) { char t[48]; fmt_sig(b[i], 10, t, sizeof t); log_line("x%d = %s", i + 1, t); }
}

static bool unit_factor(const char *u, int *cat, double *f)
{
    static const struct { const char *n; int c; double f; } t[] = {
        { "m", 0, 1 }, { "km", 0, 1000 }, { "cm", 0, 0.01 }, { "mm", 0, 0.001 }, { "mi", 0, 1609.344 }, { "ft", 0, 0.3048 }, { "in", 0, 0.0254 }, { "yd", 0, 0.9144 },
        { "kg", 1, 1 }, { "g", 1, 0.001 }, { "lb", 1, 0.45359237 }, { "oz", 1, 0.028349523125 }, { "t", 1, 1000 },
        { "s", 2, 1 }, { "min", 2, 60 }, { "h", 2, 3600 }, { "day", 2, 86400 },
        { "c", 3, 0 }, { "f", 3, 0 }, { "k", 3, 0 },
    };
    for (size_t i = 0; i < sizeof t / sizeof t[0]; i++) if (strcmp(u, t[i].n) == 0) { *cat = t[i].c; *f = t[i].f; return true; }
    return false;
}

static void cmd_convert(char **w, int n)
{
    if (n < 3) { log_line("usage: convert 5 km mi"); return; }
    double v = eval_text(w[0], NULL);
    int c1, c2;
    double f1, f2;
    if (!unit_factor(w[1], &c1, &f1) || !unit_factor(w[2], &c2, &f2) || c1 != c2) { log_line("unknown or incompatible units"); return; }
    double out;
    if (c1 == 3) {
        double k = strcmp(w[1], "c") == 0 ? v + 273.15 : (strcmp(w[1], "f") == 0 ? (v - 32) * 5 / 9 + 273.15 : v);
        out = strcmp(w[2], "c") == 0 ? k - 273.15 : (strcmp(w[2], "f") == 0 ? (k - 273.15) * 9 / 5 + 32 : k);
    } else out = v * f1 / f2;
    char b[64];
    fmt_sig(out, 10, b, sizeof b);
    log_line("%g %s = %s %s", v, w[1], b, w[2]);
}

static void substitute_ans(const char *in, char *out, int cap)
{
    int n = 0;
    for (const char *p = in; *p && n < cap - 32; ) {
        if (strncmp(p, "ans", 3) == 0 && !isalpha((unsigned char)p[3]) && (p == in || !isalpha((unsigned char)p[-1]))) {
            n += snprintf(out + n, (size_t)(cap - n), "(%.15g)", app.ans);
            p += 3;
        } else out[n++] = *p++;
    }
    out[n] = 0;
}

void console_exec(const char *line_in)
{
    char line[300];
    snprintf(line, sizeof line, "%s", line_in);
    char *s = line;
    while (*s == ' ') s++;
    if (!*s) return;
    log_line("> %s", s);
    char work[320];
    snprintf(work, sizeof work, "%s", s);
    char *w[64];
    char tmp[320];
    snprintf(tmp, sizeof tmp, "%s", s);
    int nw = split_words(tmp, w, 64);
    const char *cmd = nw ? w[0] : "";
    const char *rest = s + strlen(cmd);
    while (*rest == ' ') rest++;
    char restbuf[320];
    snprintf(restbuf, sizeof restbuf, "%s", rest);
    char sub[600];
    if (!strcmp(cmd, "help") || !strcmp(cmd, "?")) cmd_help();
    else if (!strcmp(cmd, "clear")) app.nlog = 0;
    else if (!strcmp(cmd, "deg")) { app_set_deg(true); log_line("angle mode: degrees"); }
    else if (!strcmp(cmd, "rad")) { app_set_deg(false); log_line("angle mode: radians"); }
    else if (!strcmp(cmd, "theme")) { app.set.theme = (app.set.theme + 1) % 3; app.dirty = true; log_line("theme: %s", theme_cur()->name); }
    else if (!strcmp(cmd, "solve")) cmd_solve(restbuf);
    else if (!strcmp(cmd, "roots")) cmd_roots(w + 1, nw - 1);
    else if (!strcmp(cmd, "factor")) cmd_factor(w + 1, nw - 1);
    else if (!strcmp(cmd, "stats")) cmd_stats(w + 1, nw - 1);
    else if (!strcmp(cmd, "fit")) cmd_fit(w + 1, nw - 1);
    else if (!strcmp(cmd, "det") || !strcmp(cmd, "inv") || !strcmp(cmd, "transpose")) cmd_matrix(cmd, w + 1, nw - 1);
    else if (!strcmp(cmd, "lsolve")) cmd_lsolve(w + 1, nw - 1);
    else if (!strcmp(cmd, "convert")) cmd_convert(w + 1, nw - 1);
    else if (!strcmp(cmd, "gcd") || !strcmp(cmd, "lcm")) {
        double v[2];
        if (parse_nums(w + 1, nw - 1, v, 2) == 2) show_value("= ", !strcmp(cmd, "gcd") ? fn_gcd(v[0], v[1]) : fabs(v[0] * v[1]) / fmax(1, fn_gcd(v[0], v[1])));
        else log_line("usage: %s a b", cmd);
    } else if (!strcmp(cmd, "isprime")) {
        double v = nw > 1 ? eval_text(w[1], NULL) : NAN;
        if (isnan(v)) log_line("usage: isprime n");
        else {
            snprintf(sub, sizeof sub, "isprime(%.0f)", v);
            log_line(eval_text(sub, NULL) > 0.5 ? "%.0f is prime" : "%.0f is not prime", v);
        }
    } else if (!strcmp(cmd, "primes")) {
        double v[2];
        if (parse_nums(w + 1, nw - 1, v, 2) != 2 || v[1] - v[0] > 5000) { log_line("usage: primes a b   (span up to 5000)"); }
        else {
            char out[600] = "";
            int len = 0, count = 0;
            for (double x = ceil(v[0]); x <= v[1]; x++) {
                snprintf(sub, sizeof sub, "isprime(%.0f)", x);
                if (eval_text(sub, NULL) > 0.5) {
                    len += snprintf(out + len, sizeof out - (size_t)len, "%.0f ", x);
                    count++;
                    if (len > 100) { log_line("%s", out); out[0] = 0; len = 0; }
                }
            }
            if (len) log_line("%s", out);
            log_line("%d primes", count);
        }
    } else if (!strcmp(cmd, "fib")) {
        double v = nw > 1 ? eval_text(w[1], NULL) : NAN;
        if (isnan(v) || v < 0 || v > 90) log_line("usage: fib n   (0..90)");
        else { unsigned long long a = 0, b = 1; for (int i = 0; i < (int)v; i++) { unsigned long long t = a + b; a = b; b = t; } log_line("F(%d) = %llu", (int)v, a); }
    } else if (!strcmp(cmd, "base")) {
        double v[2];
        if (parse_nums(w + 1, nw - 1, v, 2) != 2 || v[1] < 2 || v[1] > 36 || v[0] < 0) log_line("usage: base n b");
        else {
            unsigned long long n = (unsigned long long)v[0];
            int b = (int)v[1];
            char digits[80];
            int k = 0;
            if (n == 0) digits[k++] = '0';
            while (n && k < 70) { int d = (int)(n % (unsigned)b); digits[k++] = (char)(d < 10 ? '0' + d : 'a' + d - 10); n /= (unsigned)b; }
            for (int i = 0; i < k / 2; i++) { char t = digits[i]; digits[i] = digits[k - 1 - i]; digits[k - 1 - i] = t; }
            digits[k] = 0;
            log_line("%.0f in base %d = %s", v[0], b, digits);
        }
    } else if (!strcmp(cmd, "plot")) {
        if (!*restbuf) log_line("usage: plot y=x^2");
        else { app_undo_push(); int at = app_add_row(restbuf, app.nrows); if (at >= 0) { app_commit_row(at); app_undo_push(); log_line("added row %d", at + 1); } }
    } else if (!strcmp(cmd, "save")) {
        char path[240];
        snprintf(path, sizeof path, "%s%s", nw > 1 ? w[1] : "workspace", strstr(nw > 1 ? w[1] : "", ".eqt") ? "" : ".eqt");
        log_line(app_save(path) ? "saved %s" : "could not write %s", path);
    } else if (!strcmp(cmd, "load")) {
        char path[240];
        snprintf(path, sizeof path, "%s%s", nw > 1 ? w[1] : "workspace", strstr(nw > 1 ? w[1] : "", ".eqt") ? "" : ".eqt");
        if (app_load(path)) { app_undo_push(); log_line("loaded %s", path); } else log_line("could not read %s", path);
    } else if (!strcmp(cmd, "deriv") || !strcmp(cmd, "tangent") || !strcmp(cmd, "limit")) {
        char *at = strstr(restbuf, " at ");
        if (!at) { log_line("usage: %s <f(x)> at <x>", cmd); return; }
        *at = 0;
        double x0 = eval_text(at + 4, NULL);
        Node *root;
        Arena ar = {0};
        if (!isnan(x0) && compile(restbuf, &root, &ar)) {
            if (!strcmp(cmd, "limit")) {
                bool inf1, inf2;
                double l = limit_at(cf, root, x0, -1, &inf1), r = limit_at(cf, root, x0, 1, &inf2);
                char a[48], b[48];
                fmt_sig(l, 10, a, sizeof a); fmt_sig(r, 10, b, sizeof b);
                log_line("from the left:  %s", a);
                log_line("from the right: %s", b);
                if (!isinf(l) && !isinf(r) && fabs(l - r) < 1e-6 * (1 + fabs(l))) log_line("the limit exists and equals %s", a);
                else if (isinf(l) && isinf(r) && (l > 0) == (r > 0)) log_line("the limit is %s", a);
                else log_line("the two-sided limit does not exist");
            } else {
                double y0 = cf(root, x0), m = diff_at(cf, root, x0);
                show_value("f'(x0) = ", m);
                if (!strcmp(cmd, "tangent")) {
                    char a[48], b[48];
                    fmt_sig(m, 8, a, sizeof a);
                    fmt_sig(y0 - m * x0, 8, b, sizeof b);
                    log_line("tangent: y = (%s)x + (%s)", a, b);
                }
            }
        }
        free_arena(&ar);
    } else if (!strcmp(cmd, "integrate")) {
        char *fr = strstr(restbuf, " from "), *to = fr ? strstr(fr, " to ") : NULL;
        if (!fr || !to) { log_line("usage: integrate <f(x)> from a to b"); return; }
        *fr = 0; *to = 0;
        double a = eval_text(fr + 6, NULL), b = eval_text(to + 4, NULL);
        Node *root;
        Arena ar = {0};
        if (compile(restbuf, &root, &ar)) show_value("\xE2\x88\xAB = ", fn_integrate(root, a, b));
        free_arena(&ar);
    } else if (!strcmp(cmd, "table")) {
        char *fr = strstr(restbuf, " from "), *to = fr ? strstr(fr, " to ") : NULL, *st = to ? strstr(to, " step ") : NULL;
        if (!st) { log_line("usage: table <f(x)> from a to b step s"); return; }
        *fr = 0; *to = 0; *st = 0;
        double a = eval_text(fr + 6, NULL), b = eval_text(to + 4, NULL), step = eval_text(st + 6, NULL);
        Node *root;
        Arena ar = {0};
        if (step > 0 && (b - a) / step <= 60 && compile(restbuf, &root, &ar)) {
            for (double x = a; x <= b + step * 1e-9; x += step) {
                char xs[40], ys[40];
                fmt_sig(x, 8, xs, sizeof xs); fmt_sig(cf(root, x), 8, ys, sizeof ys);
                log_line("%12s  %s", xs, ys);
            }
        } else log_line("bad range or step (at most 60 rows)");
        free_arena(&ar);
    } else {
        substitute_ans(s, sub, sizeof sub);
        char err[112];
        double v = eval_text(sub, err);
        if (isnan(v) && err[0]) log_line("error: %s", err);
        else {
            if (!isnan(v)) app.ans = v;
            show_value("= ", v);
        }
    }
}
