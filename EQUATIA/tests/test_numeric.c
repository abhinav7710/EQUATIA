#include <stdio.h>
#include <string.h>
#include <math.h>
#include "../src/expr.h"
#include "../src/numeric.h"

static int failures;

static double fx(void *ctx, double x)
{
    env.v[SLOT_X] = x;
    return ev((Node *)ctx);
}

static void check_dr(const char *src, const char *dom, const char *rng)
{
    Node *root;
    Arena ar = {0};
    uint64_t used;
    char err[112];
    if (!parse_single(src, &root, &ar, &used, err)) {
        printf("FAIL parse %s: %s\n", src, err);
        failures++;
        return;
    }
    DomainRange dr;
    analyze_function(fx, root, &dr);
    if (strcmp(dr.domain, dom) != 0 || strcmp(dr.range, rng) != 0) {
        printf("FAIL %s\n  domain %s (want %s)\n  range  %s (want %s)\n", src, dr.domain, dom, dr.range, rng);
        failures++;
    }
    Parsed holder;
    memset(&holder, 0, sizeof holder);
    holder.arena = ar;
    parsed_free(&holder);
}

static void check_num(const char *what, double got, double want, double tol)
{
    if (fabs(got - want) > tol) {
        printf("FAIL %s: got %.12g want %.12g\n", what, got, want);
        failures++;
    }
}

static double quad(void *ctx, double x) { (void)ctx; return x * x - 2.0; }
static double cubic(void *ctx, double x) { (void)ctx; return x * x * x - 3.0 * x; }

int main(void)
{
    check_dr("x^2", "(-\xE2\x88\x9E, \xE2\x88\x9E)", "[0, \xE2\x88\x9E)");
    check_dr("1/x", "(-\xE2\x88\x9E, 0) \xE2\x88\xAA (0, \xE2\x88\x9E)", "(-\xE2\x88\x9E, 0) \xE2\x88\xAA (0, \xE2\x88\x9E)");
    check_dr("sqrt(x)", "[0, \xE2\x88\x9E)", "[0, \xE2\x88\x9E)");
    check_dr("sin(x)", "(-\xE2\x88\x9E, \xE2\x88\x9E)", "[-1, 1]");
    check_dr("ln(x)", "(0, \xE2\x88\x9E)", "(-\xE2\x88\x9E, \xE2\x88\x9E)");
    check_dr("(x^2-1)/(x-1)", "(-\xE2\x88\x9E, 1) \xE2\x88\xAA (1, \xE2\x88\x9E)", "(-\xE2\x88\x9E, 2) \xE2\x88\xAA (2, \xE2\x88\x9E)");
    check_dr("atan(x)", "(-\xE2\x88\x9E, \xE2\x88\x9E)", "(-\xCF\x80/2, \xCF\x80/2)");
    check_dr("1/(x^2+1)", "(-\xE2\x88\x9E, \xE2\x88\x9E)", "(0, 1]");
    check_dr("sqrt(1-x^2)", "[-1, 1]", "[0, 1]");
    check_dr("sqrt(x^2-4)", "(-\xE2\x88\x9E, -2] \xE2\x88\xAA [2, \xE2\x88\x9E)", "[0, \xE2\x88\x9E)");
    check_dr("x^2-4x+3", "(-\xE2\x88\x9E, \xE2\x88\x9E)", "[-1, \xE2\x88\x9E)");
    check_dr("exp(-x^2)", "(-\xE2\x88\x9E, \xE2\x88\x9E)", "(0, 1]");
    check_dr("cos(x)+2", "(-\xE2\x88\x9E, \xE2\x88\x9E)", "[1, 3]");
    check_dr("floor(x)", "(-\xE2\x88\x9E, \xE2\x88\x9E)", "integers \xE2\x84\xA4");
    check_dr("1/sin(x)", "x \xE2\x89\xA0 n\xC2\xB7\xCF\x80,  n \xE2\x88\x88 \xE2\x84\xA4", "(-\xE2\x88\x9E, -1] \xE2\x88\xAA [1, \xE2\x88\x9E)");
    double roots[8];
    int n = find_roots(quad, NULL, -5, 5, 2000, roots, 8);
    check_num("root count", n, 2, 0);
    if (n == 2) { check_num("root a", roots[0], -sqrt(2.0), 1e-9); check_num("root b", roots[1], sqrt(2.0), 1e-9); }
    double xs[8];
    bool mx[8];
    n = find_extrema(cubic, NULL, -3, 3, 2000, xs, mx, 8);
    check_num("extrema count", n, 2, 0);
    if (n == 2) { check_num("max x", xs[0], -1.0, 1e-6); check_num("min x", xs[1], 1.0, 1e-6); }
    check_num("derivative", diff_at(cubic, NULL, 2.0), 9.0, 1e-6);
    double c[4];
    double px[5] = { 0, 1, 2, 3, 4 }, py[5] = { 1, 3, 5, 7, 9 };
    poly_fit(px, py, 5, 1, c);
    check_num("fit intercept", c[0], 1.0, 1e-9);
    check_num("fit slope", c[1], 2.0, 1e-9);
    double re[3], im[3];
    double poly[4] = { -6, 11, -6, 1 };
    poly_roots(poly, 3, re, im);
    double s = re[0] + re[1] + re[2];
    check_num("poly roots sum", s, 6.0, 1e-8);
    Stats st;
    double data[5] = { 1, 2, 3, 4, 5 };
    stats_of(data, 5, &st);
    check_num("mean", st.mean, 3.0, 1e-12);
    check_num("sd", st.sd, sqrt(2.5), 1e-12);
    unsigned long long f[16];
    int k = prime_factors(360, f, 16);
    check_num("factor count", k, 6, 0);
    printf(failures ? "%d failures\n" : "all numeric tests passed\n", failures);
    return failures != 0;
}
