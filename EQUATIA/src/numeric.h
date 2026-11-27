#ifndef NUMERIC_H
#define NUMERIC_H

#include <stdbool.h>

typedef double (*Fn1)(void *ctx, double x);

void fmt_num(double v, char *out, int n);
void fmt_sig(double v, int sig, char *out, int n);
bool fmt_pi(double v, char *out, int n);
void fmt_nice(double v, char *out, int n);
bool rationalize(double v, long *p, long *q, long maxden);

double bisect_root(Fn1 f, void *ctx, double a, double b, double fa, double fb);
double golden_extremum(Fn1 f, void *ctx, double a, double b, bool maximize, double *fx);
int find_roots(Fn1 f, void *ctx, double a, double b, int samples, double *out, int max);
int find_extrema(Fn1 f, void *ctx, double a, double b, int samples, double *xs, bool *is_max, int max);
double limit_at(Fn1 f, void *ctx, double x0, int side, bool *infinite);
double diff_at(Fn1 f, void *ctx, double x);
double diff2_at(Fn1 f, void *ctx, double x);

typedef struct {
    char domain[220];
    char range[220];
} DomainRange;

void analyze_function(Fn1 f, void *ctx, DomainRange *out);
void analyze_minmax(Fn1 fx, Fn1 fy, void *ctx, double t0, double t1, char *xr, char *yr, int n);

bool poly_fit(const double *xs, const double *ys, int n, int deg, double *coef);
double poly_eval(const double *coef, int deg, double x);
double r_squared(const double *xs, const double *ys, int n, double (*model)(const double *, double), const double *par);
int poly_roots(const double *coef, int deg, double *re, double *im);
bool solve_linear(double *a, double *b, int n);

typedef struct {
    int n;
    double mean, median, sd, var, min, max, q1, q3, sum;
} Stats;

void stats_of(const double *v, int n, Stats *s);
int prime_factors(unsigned long long n, unsigned long long *out, int max);

#endif