#include <stdio.h>
#include <math.h>
#include <string.h>
#include "../src/expr.h"
static int fails;
static void chk(const char *t, double want, double x)
{
    char err[112];
    env.v[SLOT_X] = x;
    Node *root = NULL; Arena ar = {0}; uint64_t used;
    double v = NAN;
    if (parse_single(t, &root, &ar, &used, err)) v = ev(root);
    Parsed fr = { .arena = ar }; parsed_free(&fr);
    int ok = (isnan(want) && isnan(v)) || v == want || fabs(v - want) <= 1e-7 * (1 + fabs(want));
    if (!ok) { fails++; printf("FAIL %-28s x=%g got %.10g want %.10g err=%s\n", t, x, v, want, err); }
}
static void kind(const char *t, int k)
{
    Parsed p; parse_row(t, &p);
    if (p.kind != k) { fails++; printf("KIND FAIL %-30s got %d want %d (%s)\n", t, p.kind, k, p.err); }
    parsed_free(&p);
}
int main(void)
{
    env.defined[0] = 1; env.v[0] = 3;
    chk("2+3*4", 14, 0); chk("2^3^2", 512, 0); chk("-2^2", -4, 0); chk("2^-1", 0.5, 0);
    chk("sin(pi/2)", 1, 0); chk("2pi", 6.283185307179586, 0); chk("3x", 6, 2); chk("x(x+1)", 6, 2);
    chk("(x+1)(x-1)", 3, 2); chk("sqrt(16)", 4, 0); chk("|x|", 3, -3); chk("|x-5|+1", 4, 2);
    chk("5!", 120, 0); chk("sin^2(x)+cos^2(x)", 1, 1.3); chk("sin^-1(1)", M_PI / 2, 0);
    chk("sin x", sin(2), 2); chk("sin 2x", sin(4), 2); chk("(-8)^(1/3)", -2, 0); chk("log(100)", 2, 0);
    chk("log(8, 2)", 3, 0); chk("ln(e)", 1, 0); chk("max(1,5,3)", 5, 0); chk("mean(1,2,3,6)", 3, 0);
    chk("sum(k, k, 1, 10)", 55, 0); chk("prod(k, k, 1, 5)", 120, 0); chk("int(x^2, 0, 3)", 9, 0); chk("int(sin(t), t, 0, pi)", 2, 0); chk("int(sin(t), t, 0, x)", 1 - cos(2), 2);
    chk("int(exp(-x^2), -inf, inf)", sqrt(M_PI), 0); chk("deriv(x^3)", 12, 2); chk("deriv2(x^3)", 12, 2);
    chk("{x<0: -x, x}", 2, -2); chk("{x<0: -x, x}", 2, 2); chk("a*2", 6, 0); chk("mod(-7, 3)", 2, 0);
    chk("nCr(10, 3)", 120, 0); chk("gcd(12, 18)", 6, 0); chk("1/0", INFINITY, 0); chk("sqrt(-1)", NAN, 0);
    chk("round(3.14159, 2)", 3.14, 0); chk("2e3+1", 2001, 0); chk("1.5e-2", 0.015, 0); chk("x^2", 9, 3);
    chk("\xCF\x80", M_PI, 0); chk("2\xC2\xB2", 4, 0); chk("3\xC3\x97" "4", 12, 0); chk("fact(5)", 120, 0);
    chk("tan(pi/4)", 1, 0); chk("atan2(1, 1)", M_PI / 4, 0); chk("sinh(0)+cosh(0)", 1, 0); chk("abs(-3)", 3, 0);
    kind("y=x^2", K_EXPLICIT); kind("x^2+y^2=1", K_IMPLICIT); kind("y>x", K_INEQ); kind("0<x<3", K_INEQ);
    kind("(cos(t), sin(t))", K_PARAMETRIC); kind("(1,2)", K_POINT); kind("r=1+cos(theta)", K_POLAR);
    kind("x=3", K_EXPLICIT_X); kind("a=5", K_PARAM); kind("b=a+1", K_COMPUTED); kind("f(x)=x^2", K_FUNC);
    kind("sin(x)", K_EXPLICIT); kind("2+2", K_VALUE); kind("y=x^2 {x>0}", K_EXPLICIT); kind("y=", K_ERROR);
    kind("y=sin(", K_ERROR); kind("[(1,2),(3,4)]", K_POINTS); kind("\"hello", K_NOTE); kind("", K_EMPTY);
kind("y=@", K_ERROR); kind("y = {x<0: -x, x}", K_EXPLICIT);
    env.fn[5].defined = 1; env.fn[5].nargs = 1; env.fn[5].arg[0] = SLOT_X; env.fn[5].arg[1] = -1;
    Parsed fp; parse_row("f(x)=x^2+1", &fp); env.fn[5].body = fp.a;
    chk("f(3)", 10, 0); chk("f(f(2))", 26, 0); chk("2f(x)", 20, 3);
    printf(fails ? "%d failures\n" : "all expression tests passed\n", fails);
    return fails != 0;
}
