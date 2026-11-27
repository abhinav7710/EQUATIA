#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include "expr.h"

Env env;

struct Chunk {
    Chunk *next;
    int used;
    Node nodes[96];
};

struct Extra {
    Extra *next;
    Node *items[1];
};

static Node *anew(Arena *ar, int op)
{
    if (!ar->chunks || ar->chunks->used >= 96) {
        Chunk *c = calloc(1, sizeof(Chunk));
        c->next = ar->chunks;
        ar->chunks = c;
    }
    Node *n = &ar->chunks->nodes[ar->chunks->used++];
    memset(n, 0, sizeof(Node));
    n->op = op;
    return n;
}

static Node **anew_args(Arena *ar, int count)
{
    Extra *e = calloc(1, sizeof(Extra) + sizeof(Node *) * (size_t)(count > 1 ? count : 1));
    e->next = ar->extras;
    ar->extras = e;
    return e->items;
}

void parsed_free(Parsed *p)
{
    Chunk *c = p->arena.chunks;
    while (c) { Chunk *n = c->next; free(c); c = n; }
    Extra *e = p->arena.extras;
    while (e) { Extra *n = e->next; free(e); e = n; }
    memset(p, 0, sizeof(*p));
}

int slot_of_letter(int ch)
{
    if (ch >= 'a' && ch <= 'z') return ch - 'a';
    if (ch >= 'A' && ch <= 'Z') return 26 + ch - 'A';
    return -1;
}

char letter_of_slot(int slot)
{
    if (slot < 26) return (char)('a' + slot);
    if (slot < 52) return (char)('A' + slot - 26);
    return '?';
}

static double d2r(double v) { return v * 0.017453292519943295; }
static double r2d(double v) { return v * 57.29577951308232; }

double fn_gamma(double x)
{
    if (x <= 0 && x == floor(x)) return NAN;
    return tgamma(x);
}

static double f_fact(double x)
{
    if (x < 0 && x == floor(x)) return NAN;
    return tgamma(x + 1.0);
}

static double f_sec(double x) { return 1.0 / cos(x); }
static double f_csc(double x) { return 1.0 / sin(x); }
static double f_cot(double x) { return 1.0 / tan(x); }
static double f_acot(double x) { return atan(1.0 / x); }
static double f_asec(double x) { return acos(1.0 / x); }
static double f_acsc(double x) { return asin(1.0 / x); }
static double f_coth(double x) { return 1.0 / tanh(x); }
static double f_sech(double x) { return 1.0 / cosh(x); }
static double f_csch(double x) { return 1.0 / sinh(x); }
static double f_ln(double x) { return x > 0 ? log(x) : (x == 0 ? -INFINITY : NAN); }
static double f_log10(double x) { return x > 0 ? log10(x) : (x == 0 ? -INFINITY : NAN); }
static double f_log2(double x) { return x > 0 ? log2(x) : (x == 0 ? -INFINITY : NAN); }
static double f_sqrt(double x) { return x >= 0 ? sqrt(x) : NAN; }
static double f_sign(double x) { return x > 0 ? 1.0 : (x < 0 ? -1.0 : (x == 0 ? 0.0 : NAN)); }
static double f_fract(double x) { return x - floor(x); }
static double f_sinc(double x) { return x == 0 ? 1.0 : sin(x) / x; }
static double f_step(double x) { return x >= 0 ? 1.0 : 0.0; }
static double f_saw(double x) { return 2.0 * (x - floor(x + 0.5)); }
static double f_sqw(double x) { double s = sin(6.283185307179586 * x); return s > 0 ? 1.0 : (s < 0 ? -1.0 : 0.0); }
static double f_tri(double x) { return 0.6366197723675814 * asin(sin(6.283185307179586 * x)); }
static double f_sq(double x) { return x * x; }
static double f_exp(double x) { return exp(x); }
static double f_abs(double x) { return fabs(x); }
static double f_sin(double x) { return sin(x); }
static double f_cos(double x) { return cos(x); }
static double f_tan(double x) { return tan(x); }
static double f_asin(double x) { return asin(x); }
static double f_acos(double x) { return acos(x); }
static double f_atan(double x) { return atan(x); }
static double f_sinh(double x) { return sinh(x); }
static double f_cosh(double x) { return cosh(x); }
static double f_tanh(double x) { return tanh(x); }
static double f_asinh(double x) { return asinh(x); }
static double f_acosh(double x) { return acosh(x); }
static double f_atanh(double x) { return atanh(x); }
static double f_cbrt(double x) { return cbrt(x); }
static double f_floor(double x) { return floor(x); }
static double f_ceil(double x) { return ceil(x); }
static double f_round(double x) { return round(x); }
static double f_trunc(double x) { return trunc(x); }
static double f_gamma(double x) { return fn_gamma(x); }
static double f_lgamma(double x) { return lgamma(x); }
static double f_erf(double x) { return erf(x); }
static double f_erfc(double x) { return erfc(x); }
static double f_deg(double x) { return r2d(x); }
static double f_rad(double x) { return d2r(x); }
static double f_fib(double x)
{
    if (x < 0 || x > 1400) return NAN;
    const double phi = 1.618033988749895;
    return round((pow(phi, x) - pow(-1.0 / phi, x)) / 2.23606797749979);
}
static double f_isprime(double x)
{
    if (x < 2 || x != floor(x) || x > 9e15) return 0.0;
    if (x < 4) return 1.0;
    if (fmod(x, 2.0) == 0.0) return 0.0;
    for (double d = 3; d * d <= x; d += 2) if (fmod(x, d) == 0.0) return 0.0;
    return 1.0;
}

double fn_gcd(double a, double b)
{
    a = fabs(round(a));
    b = fabs(round(b));
    while (b > 0.5) { double t = fmod(a, b); a = b; b = t; }
    return a;
}

static double f_lcm(double a, double b)
{
    double g = fn_gcd(a, b);
    return g == 0 ? 0 : fabs(round(a) * round(b)) / g;
}

double nCr(double n, double k)
{
    if (n != floor(n) || k != floor(k) || k < 0 || n < 0 || k > n) return NAN;
    if (k > n - k) k = n - k;
    double r = 1.0;
    for (double i = 1; i <= k; i++) r = r * (n - k + i) / i;
    return round(r);
}

static double f_nPr(double n, double k)
{
    if (n != floor(n) || k != floor(k) || k < 0 || n < 0 || k > n) return NAN;
    double r = 1.0;
    for (double i = 0; i < k; i++) r *= (n - i);
    return r;
}

static double f_mod(double a, double b)
{
    if (b == 0) return NAN;
    double r = fmod(a, b);
    if (r != 0 && ((r < 0) != (b < 0))) r += b;
    return r;
}

static double f_atan2(double y, double x) { return atan2(y, x); }
static double f_hypot(double a, double b) { return hypot(a, b); }
static double f_logb(double x, double b)
{
    if (x <= 0 || b <= 0 || b == 1) return NAN;
    return log(x) / log(b);
}
static double f_roundn(double x, double n)
{
    double p = pow(10.0, round(n));
    return round(x * p) / p;
}

static double powr(double b, double e)
{
    if (b >= 0 || e == floor(e) || isnan(b) || isnan(e)) return pow(b, e);
    for (int q = 3; q <= 15; q += 2) {
        double p = e * q;
        double rp = round(p);
        if (fabs(p - rp) < 1e-9 * q) {
            double m = pow(-b, e);
            return ((long long)fabs(rp) & 1) ? -m : m;
        }
    }
    return NAN;
}

static double f_root(double n, double x)
{
    if (n == 0) return NAN;
    return powr(x, 1.0 / n);
}

static int cmp_d(const void *a, const void *b)
{
    double x = *(const double *)a, y = *(const double *)b;
    return x < y ? -1 : (x > y ? 1 : 0);
}

static double v_min(const double *v, int n) { double m = v[0]; for (int i = 1; i < n; i++) { if (isnan(v[i])) return NAN; if (v[i] < m) m = v[i]; } return m; }
static double v_max(const double *v, int n) { double m = v[0]; for (int i = 1; i < n; i++) { if (isnan(v[i])) return NAN; if (v[i] > m) m = v[i]; } return m; }
static double v_total(const double *v, int n) { double s = 0; for (int i = 0; i < n; i++) s += v[i]; return s; }
static double v_mean(const double *v, int n) { return v_total(v, n) / n; }
static double v_median(const double *v, int n)
{
    double t[16];
    for (int i = 0; i < n; i++) t[i] = v[i];
    qsort(t, (size_t)n, sizeof(double), cmp_d);
    return n & 1 ? t[n / 2] : 0.5 * (t[n / 2 - 1] + t[n / 2]);
}
static double v_stdev(const double *v, int n)
{
    if (n < 2) return 0;
    double m = v_mean(v, n), s = 0;
    for (int i = 0; i < n; i++) s += (v[i] - m) * (v[i] - m);
    return sqrt(s / (n - 1));
}
static double v_clamp(const double *v, int n)
{
    (void)n;
    return v[0] < v[1] ? v[1] : (v[0] > v[2] ? v[2] : v[0]);
}
static double v_lerp(const double *v, int n)
{
    (void)n;
    return v[0] + (v[1] - v[0]) * v[2];
}

typedef struct {
    const char *name;
    int kind;
    int trig;
    int minargs, maxargs;
    double (*f1)(double);
    double (*f2)(double, double);
    double (*fn)(const double *, int);
    const char *help;
} Builtin;

enum { B1 = 1, B2 = 2, BN = 3 };

static const Builtin builtins[] = {
    { "sin", B1, 1, 1, 1, f_sin, 0, 0, "sine" },
    { "cos", B1, 1, 1, 1, f_cos, 0, 0, "cosine" },
    { "tan", B1, 1, 1, 1, f_tan, 0, 0, "tangent" },
    { "cot", B1, 1, 1, 1, f_cot, 0, 0, "cotangent" },
    { "sec", B1, 1, 1, 1, f_sec, 0, 0, "secant" },
    { "csc", B1, 1, 1, 1, f_csc, 0, 0, "cosecant" },
    { "asin", B1, 2, 1, 1, f_asin, 0, 0, "inverse sine" },
    { "acos", B1, 2, 1, 1, f_acos, 0, 0, "inverse cosine" },
    { "atan", B1, 2, 1, 1, f_atan, 0, 0, "inverse tangent" },
    { "acot", B1, 2, 1, 1, f_acot, 0, 0, "inverse cotangent" },
    { "asec", B1, 2, 1, 1, f_asec, 0, 0, "inverse secant" },
    { "acsc", B1, 2, 1, 1, f_acsc, 0, 0, "inverse cosecant" },
    { "arcsin", B1, 2, 1, 1, f_asin, 0, 0, "inverse sine" },
    { "arccos", B1, 2, 1, 1, f_acos, 0, 0, "inverse cosine" },
    { "arctan", B1, 2, 1, 1, f_atan, 0, 0, "inverse tangent" },
    { "sinh", B1, 0, 1, 1, f_sinh, 0, 0, "hyperbolic sine" },
    { "cosh", B1, 0, 1, 1, f_cosh, 0, 0, "hyperbolic cosine" },
    { "tanh", B1, 0, 1, 1, f_tanh, 0, 0, "hyperbolic tangent" },
    { "coth", B1, 0, 1, 1, f_coth, 0, 0, "hyperbolic cotangent" },
    { "sech", B1, 0, 1, 1, f_sech, 0, 0, "hyperbolic secant" },
    { "csch", B1, 0, 1, 1, f_csch, 0, 0, "hyperbolic cosecant" },
    { "asinh", B1, 0, 1, 1, f_asinh, 0, 0, "inverse hyperbolic sine" },
    { "acosh", B1, 0, 1, 1, f_acosh, 0, 0, "inverse hyperbolic cosine" },
    { "atanh", B1, 0, 1, 1, f_atanh, 0, 0, "inverse hyperbolic tangent" },
    { "exp", B1, 0, 1, 1, f_exp, 0, 0, "e to the x" },
    { "ln", B1, 0, 1, 1, f_ln, 0, 0, "natural logarithm" },
    { "log", B1, 0, 1, 2, f_log10, 0, 0, "log10(x) or log(x, base)" },
    { "log10", B1, 0, 1, 1, f_log10, 0, 0, "base 10 logarithm" },
    { "log2", B1, 0, 1, 1, f_log2, 0, 0, "base 2 logarithm" },
    { "sqrt", B1, 0, 1, 1, f_sqrt, 0, 0, "square root" },
    { "cbrt", B1, 0, 1, 1, f_cbrt, 0, 0, "cube root" },
    { "sq", B1, 0, 1, 1, f_sq, 0, 0, "square" },
    { "abs", B1, 0, 1, 1, f_abs, 0, 0, "absolute value" },
    { "sign", B1, 0, 1, 1, f_sign, 0, 0, "sign" },
    { "sgn", B1, 0, 1, 1, f_sign, 0, 0, "sign" },
    { "floor", B1, 0, 1, 1, f_floor, 0, 0, "floor" },
    { "ceil", B1, 0, 1, 1, f_ceil, 0, 0, "ceiling" },
    { "round", B1, 0, 1, 2, f_round, 0, 0, "round(x) or round(x, digits)" },
    { "trunc", B1, 0, 1, 1, f_trunc, 0, 0, "truncate" },
    { "fract", B1, 0, 1, 1, f_fract, 0, 0, "fractional part" },
    { "gamma", B1, 0, 1, 1, f_gamma, 0, 0, "gamma function" },
    { "lgamma", B1, 0, 1, 1, f_lgamma, 0, 0, "log gamma" },
    { "fact", B1, 0, 1, 1, f_fact, 0, 0, "factorial" },
    { "erf", B1, 0, 1, 1, f_erf, 0, 0, "error function" },
    { "erfc", B1, 0, 1, 1, f_erfc, 0, 0, "complementary error function" },
    { "sinc", B1, 0, 1, 1, f_sinc, 0, 0, "sin(x)/x" },
    { "step", B1, 0, 1, 1, f_step, 0, 0, "Heaviside step" },
    { "saw", B1, 0, 1, 1, f_saw, 0, 0, "sawtooth wave, period 1" },
    { "sqw", B1, 0, 1, 1, f_sqw, 0, 0, "square wave, period 1" },
    { "tri", B1, 0, 1, 1, f_tri, 0, 0, "triangle wave, period 1" },
    { "deg", B1, 0, 1, 1, f_deg, 0, 0, "radians to degrees" },
    { "rad", B1, 0, 1, 1, f_rad, 0, 0, "degrees to radians" },
    { "fib", B1, 0, 1, 1, f_fib, 0, 0, "Fibonacci number" },
    { "isprime", B1, 0, 1, 1, f_isprime, 0, 0, "1 if prime else 0" },
    { "mod", B2, 0, 2, 2, 0, f_mod, 0, "modulo" },
    { "atan2", B2, 2, 2, 2, 0, f_atan2, 0, "atan2(y, x)" },
    { "pow", B2, 0, 2, 2, 0, powr, 0, "power" },
    { "hypot", B2, 0, 2, 2, 0, f_hypot, 0, "sqrt(a^2+b^2)" },
    { "root", B2, 0, 2, 2, 0, f_root, 0, "root(n, x)" },
    { "gcd", B2, 0, 2, 2, 0, fn_gcd, 0, "greatest common divisor" },
    { "lcm", B2, 0, 2, 2, 0, f_lcm, 0, "least common multiple" },
    { "nCr", B2, 0, 2, 2, 0, nCr, 0, "combinations" },
    { "nPr", B2, 0, 2, 2, 0, f_nPr, 0, "permutations" },
    { "min", BN, 0, 1, 16, 0, 0, v_min, "minimum" },
    { "max", BN, 0, 1, 16, 0, 0, v_max, "maximum" },
    { "mean", BN, 0, 1, 16, 0, 0, v_mean, "average" },
    { "median", BN, 0, 1, 16, 0, 0, v_median, "median" },
    { "stdev", BN, 0, 1, 16, 0, 0, v_stdev, "sample standard deviation" },
    { "total", BN, 0, 1, 16, 0, 0, v_total, "sum of arguments" },
    { "clamp", BN, 0, 3, 3, 0, 0, v_clamp, "clamp(x, lo, hi)" },
    { "lerp", BN, 0, 3, 3, 0, 0, v_lerp, "lerp(a, b, t)" },
};

#define NBUILTIN ((int)(sizeof(builtins) / sizeof(builtins[0])))

static const BuiltinInfo *info_cache;

int builtin_count(void) { return NBUILTIN; }

const BuiltinInfo *builtin_info(int i)
{
    static BuiltinInfo infos[NBUILTIN];
    if (!info_cache) {
        for (int k = 0; k < NBUILTIN; k++) {
            infos[k].name = builtins[k].name;
            infos[k].arity = builtins[k].maxargs;
            infos[k].trig = builtins[k].trig;
            infos[k].help = builtins[k].help;
        }
        info_cache = infos;
    }
    return &infos[i];
}

static int find_builtin(const char *name)
{
    for (int i = 0; i < NBUILTIN; i++) if (strcmp(builtins[i].name, name) == 0) return i;
    return -1;
}

static const char *special_names[] = { "sum", "prod", "int", "deriv", "deriv2" };
static const char *const_names[] = { "pi", "tau", "phi", "e", "inf", "infinity", "theta" };

typedef struct {
    int type;
    double num;
    char name[16];
    int op;
    int pos;
} Tok;

enum { T_END, T_NUM, T_ID, T_OP };
enum { O_LE = 256, O_GE, O_NE, O_EQ2 };

void expr_normalize(const char *src, char *dst, int cap)
{
    int n = 0;
    const unsigned char *s = (const unsigned char *)src;
#define EMIT(str) do { const char *q_ = (str); while (*q_ && n < cap - 1) dst[n++] = *q_++; } while (0)
    while (*s && n < cap - 1) {
        unsigned c = *s;
        if (c < 0x80) {
            if (c == '\t' || c == '\r' || c == '\n') c = ' ';
            dst[n++] = (char)c;
            s++;
            continue;
        }
        int len = c >= 0xF0 ? 4 : (c >= 0xE0 ? 3 : 2);
        unsigned cp = c >= 0xF0 ? (c & 7) : (c >= 0xE0 ? (c & 15) : (c & 31));
        for (int i = 1; i < len && s[i]; i++) cp = (cp << 6) | (s[i] & 63);
        s += len;
        switch (cp) {
        case 0x3C0: EMIT("pi"); break;
        case 0x3B8: EMIT("theta"); break;
        case 0x3C6: EMIT("phi"); break;
        case 0x3C4: EMIT("tau"); break;
        case 0x2264: EMIT("<="); break;
        case 0x2265: EMIT(">="); break;
        case 0x2260: EMIT("!="); break;
        case 0xD7: case 0xB7: case 0x22C5: EMIT("*"); break;
        case 0xF7: EMIT("/"); break;
        case 0x2212: case 0x2013: case 0x2014: EMIT("-"); break;
        case 0x221A: EMIT("sqrt"); break;
        case 0xB2: EMIT("^2"); break;
        case 0xB3: EMIT("^3"); break;
        case 0x221E: EMIT("inf"); break;
        case 0x201C: case 0x201D: EMIT("\""); break;
        case 0x2018: case 0x2019: EMIT("'"); break;
        default: EMIT("?"); break;
        }
    }
#undef EMIT
    dst[n] = 0;
}

typedef struct {
    Tok t[600];
    int n;
    int pos;
    int end;
    Arena *ar;
    uint64_t used;
    char *err;
    int errpos;
    int bars;
    bool failed;
} P;

static void fail(P *p, const char *fmt, const char *arg)
{
    if (p->failed) return;
    p->failed = true;
    if (arg) snprintf(p->err, 112, fmt, arg);
    else snprintf(p->err, 112, "%s", fmt);
}

static bool is_known_prefix(const char *s, int *len, int *kind, int *idx)
{
    int best = 0;
    *kind = 0;
    for (int i = 0; i < NBUILTIN; i++) {
        int l = (int)strlen(builtins[i].name);
        if (l > best && strncmp(s, builtins[i].name, (size_t)l) == 0) { best = l; *kind = 1; *idx = i; }
    }
    for (size_t i = 0; i < sizeof(special_names) / sizeof(special_names[0]); i++) {
        int l = (int)strlen(special_names[i]);
        if (l > best && strncmp(s, special_names[i], (size_t)l) == 0) { best = l; *kind = 2; *idx = (int)i; }
    }
    for (size_t i = 0; i < sizeof(const_names) / sizeof(const_names[0]); i++) {
        int l = (int)strlen(const_names[i]);
        if (l > best && strncmp(s, const_names[i], (size_t)l) == 0) { best = l; *kind = 3; *idx = (int)i; }
    }
    *len = best;
    return best > 0;
}

static bool tokenize(P *p, const char *s)
{
    p->n = 0;
    int i = 0;
    while (s[i]) {
        if (p->n >= 590) { fail(p, "Expression too long", NULL); return false; }
        char c = s[i];
        if (c == ' ') { i++; continue; }
        Tok *t = &p->t[p->n];
        memset(t, 0, sizeof(*t));
        t->pos = i;
        if (isdigit((unsigned char)c) || (c == '.' && isdigit((unsigned char)s[i + 1]))) {
            int j = i;
            while (isdigit((unsigned char)s[j])) j++;
            if (s[j] == '.') {
                j++;
                while (isdigit((unsigned char)s[j])) j++;
            }
            if ((s[j] == 'e' || s[j] == 'E') && (isdigit((unsigned char)s[j + 1]) || ((s[j + 1] == '-' || s[j + 1] == '+') && isdigit((unsigned char)s[j + 2])))) {
                j += 2;
                while (isdigit((unsigned char)s[j])) j++;
            }
            char tmp[64];
            int len = j - i > 60 ? 60 : j - i;
            memcpy(tmp, s + i, (size_t)len);
            tmp[len] = 0;
            t->type = T_NUM;
            t->num = strtod(tmp, NULL);
            i = j;
            p->n++;
            continue;
        }
        if (isalpha((unsigned char)c)) {
            int j = i;
            while (isalpha((unsigned char)s[j])) j++;
            int pos = i;
            while (pos < j) {
                int len, kind, idx;
                Tok *u = &p->t[p->n];
                memset(u, 0, sizeof(*u));
                u->pos = pos;
                if (p->n >= 590) { fail(p, "Expression too long", NULL); return false; }
                static const char *digit_names[] = { "atan2", "log10", "log2", "deriv2" };
                int dn = -1;
                for (size_t k = 0; k < sizeof(digit_names) / sizeof(digit_names[0]); k++) {
                    size_t l = strlen(digit_names[k]);
                    if (strncmp(s + pos, digit_names[k], l) == 0) { dn = (int)k; len = (int)l; break; }
                }
                if (dn >= 0) {
                    memcpy(u->name, s + pos, (size_t)len);
                    u->name[len] = 0;
                    u->type = T_ID;
                    pos += len;
                    if (pos > j) j = pos;
                } else if (is_known_prefix(s + pos, &len, &kind, &idx) && pos + len <= j) {
                    memcpy(u->name, s + pos, (size_t)len);
                    u->name[len] = 0;
                    u->type = T_ID;
                    pos += len;
                } else {
                    u->type = T_ID;
                    u->name[0] = s[pos];
                    u->name[1] = 0;
                    pos++;
                }
                p->n++;
            }
            i = j;
            continue;
        }
        t->type = T_OP;
        switch (c) {
        case '<':
            if (s[i + 1] == '=') { t->op = O_LE; i += 2; }
            else if (s[i + 1] == '>') { t->op = O_NE; i += 2; }
            else { t->op = '<'; i++; }
            break;
        case '>':
            if (s[i + 1] == '=') { t->op = O_GE; i += 2; }
            else { t->op = '>'; i++; }
            break;
        case '=':
            if (s[i + 1] == '=') { t->op = O_EQ2; i += 2; }
            else { t->op = '='; i++; }
            break;
        case '!':
            if (s[i + 1] == '=') { t->op = O_NE; i += 2; }
            else { t->op = '!'; i++; }
            break;
        case '+': case '-': case '*': case '/': case '^': case '(': case ')': case ',': case '|':
        case '{': case '}': case ':': case '[': case ']':
            t->op = c;
            i++;
            break;
        default: {
            char buf[8];
            snprintf(buf, sizeof buf, "%c", c);
            fail(p, "Unexpected character '%s'", buf);
            return false;
        }
        }
        p->n++;
    }
    p->t[p->n].type = T_END;
    return true;
}

static Tok *peek(P *p) { return p->pos < p->end ? &p->t[p->pos] : &p->t[p->n]; }
static bool at_op(P *p, int op) { Tok *t = peek(p); return p->pos < p->end && t->type == T_OP && t->op == op; }
static bool eat_op(P *p, int op) { if (at_op(p, op)) { p->pos++; return true; } return false; }

static Node *mk(P *p, int op) { return anew(p->ar, op); }
static Node *mk_num(P *p, double v) { Node *n = mk(p, N_NUM); n->val = v; return n; }

static Node *p_expr(P *p);
static Node *p_pow(P *p);
static Node *p_unary(P *p);

static bool is_rel(Tok *t)
{
    if (t->type != T_OP) return false;
    int o = t->op;
    return o == '<' || o == '>' || o == O_LE || o == O_GE || o == '=' || o == O_EQ2 || o == O_NE;
}

static int rel_code(int op)
{
    switch (op) {
    case '<': return R_LT;
    case '>': return R_GT;
    case O_LE: return R_LE;
    case O_GE: return R_GE;
    case O_NE: return R_NE;
    default: return R_EQ;
    }
}

static bool starts_primary(P *p)
{
    if (p->pos >= p->end) return false;
    Tok *t = &p->t[p->pos];
    if (t->type == T_NUM || t->type == T_ID) return true;
    if (t->type == T_OP) {
        if (t->op == '(') return true;
        if (t->op == '|') return p->bars == 0;
        if (t->op == '{') return false;
    }
    return false;
}

static Node *p_cond(P *p)
{
    Node *ops[6];
    int rels[5];
    int n = 0;
    ops[0] = p_expr(p);
    while (!p->failed && p->pos < p->end && is_rel(&p->t[p->pos]) && n < 4) {
        rels[n] = rel_code(p->t[p->pos].op);
        p->pos++;
        ops[n + 1] = p_expr(p);
        n++;
    }
    if (n == 0) { fail(p, "Expected a comparison like x>0", NULL); return mk_num(p, 0); }
    if (n == 1) {
        Node *c = mk(p, N_CMP);
        c->fn = rels[0];
        c->a = ops[0];
        c->b = ops[1];
        return c;
    }
    Node *a = mk(p, N_AND);
    a->aux = n;
    a->args = anew_args(p->ar, n);
    for (int i = 0; i < n; i++) {
        Node *c = mk(p, N_CMP);
        c->fn = rels[i];
        c->a = ops[i];
        c->b = ops[i + 1];
        a->args[i] = c;
    }
    return a;
}

static void expect(P *p, int op, const char *what)
{
    if (!eat_op(p, op)) fail(p, "Expected %s", what);
}

static Node *make_call(P *p, int bi, Node **args, int na)
{
    const Builtin *b = &builtins[bi];
    if (na < b->minargs || na > b->maxargs) {
        fail(p, "Wrong number of arguments for %s", b->name);
        return mk_num(p, NAN);
    }
    if (b->kind == B1) {
        if (na == 2) {
            Node *n = mk(p, N_F2);
            n->fn = strcmp(b->name, "log") == 0 ? -1 : -2;
            n->a = args[0];
            n->b = args[1];
            return n;
        }
        Node *n = mk(p, N_F1);
        n->fn = bi;
        n->a = args[0];
        return n;
    }
    if (b->kind == B2) {
        Node *n = mk(p, N_F2);
        n->fn = bi;
        n->a = args[0];
        n->b = args[1];
        return n;
    }
    Node *n = mk(p, N_FN);
    n->fn = bi;
    n->aux = na;
    n->args = anew_args(p->ar, na);
    for (int i = 0; i < na; i++) n->args[i] = args[i];
    return n;
}

static int parse_args(P *p, Node **args, int cap)
{
    int n = 0;
    if (eat_op(p, ')')) return 0;
    for (;;) {
        if (n >= cap) { fail(p, "Too many arguments", NULL); return n; }
        args[n++] = p_expr(p);
        if (p->failed) return n;
        if (eat_op(p, ',')) continue;
        expect(p, ')', "')'");
        return n;
    }
}

static int inverse_of(const char *name)
{
    static const char *pairs[][2] = {
        { "sin", "asin" }, { "cos", "acos" }, { "tan", "atan" }, { "cot", "acot" }, { "sec", "asec" },
        { "csc", "acsc" }, { "sinh", "asinh" }, { "cosh", "acosh" }, { "tanh", "atanh" }
    };
    for (size_t i = 0; i < sizeof(pairs) / sizeof(pairs[0]); i++)
        if (strcmp(pairs[i][0], name) == 0) return find_builtin(pairs[i][1]);
    return -1;
}

static Node *p_noparen_arg(P *p)
{
    Node *a = p_pow(p);
    for (;;) {
        if (p->pos >= p->end) break;
        Tok *t = &p->t[p->pos];
        bool ok = false;
        if (t->type == T_NUM) ok = true;
        else if (t->type == T_ID) {
            int len, kind, idx;
            ok = !(is_known_prefix(t->name, &len, &kind, &idx) && kind != 3 && len == (int)strlen(t->name));
        } else if (t->type == T_OP && t->op == '(') ok = true;
        if (!ok) break;
        Node *m = mk(p, N_MUL);
        m->a = a;
        m->b = p_pow(p);
        a = m;
    }
    return a;
}

static Node *p_special(P *p, const char *name)
{
    Node *n;
    uint64_t saved = p->used;
    p->used = 0;
    if (!eat_op(p, '(')) { fail(p, "Expected '(' after %s", name); return mk_num(p, NAN); }
    if (strcmp(name, "sum") == 0 || strcmp(name, "prod") == 0) {
        n = mk(p, name[1] == 'u' ? N_SUM : N_PROD);
        n->a = p_expr(p);
        uint64_t body = p->used;
        expect(p, ',', "','");
        Tok *v = peek(p);
        int slot = -1;
        if (v->type == T_ID && v->name[1] == 0) slot = slot_of_letter(v->name[0]);
        if (slot < 0) { fail(p, "Loop variable must be a letter", NULL); return n; }
        p->pos++;
        n->aux = slot;
        expect(p, ',', "','");
        p->used = 0;
        n->b = p_expr(p);
        expect(p, ',', "','");
        n->c = p_expr(p);
        expect(p, ')', "')'");
        p->used = saved | (body & ~BIT(slot)) | p->used;
        return n;
    }
    if (strcmp(name, "int") == 0) {
        n = mk(p, N_INT);
        n->a = p_expr(p);
        uint64_t body = p->used;
        expect(p, ',', "','");
        int slot = SLOT_X;
        Tok *v = peek(p);
        if (v->type == T_ID && v->name[1] == 0 && slot_of_letter(v->name[0]) >= 0 && p->pos + 1 < p->end &&
            p->t[p->pos + 1].type == T_OP && p->t[p->pos + 1].op == ',') {
            slot = slot_of_letter(v->name[0]);
            p->pos += 2;
        }
        n->aux = slot;
        p->used = 0;
        n->b = p_expr(p);
        expect(p, ',', "','");
        n->c = p_expr(p);
        expect(p, ')', "')'");
        p->used = saved | (body & ~BIT(slot)) | p->used;
        return n;
    }
    n = mk(p, strcmp(name, "deriv") == 0 ? N_DERIV : N_DERIV2);
    n->a = p_expr(p);
    expect(p, ')', "')'");
    p->used |= saved;
    return n;
}

static Node *p_prim(P *p)
{
    if (p->failed) return mk_num(p, NAN);
    if (p->pos >= p->end) { fail(p, "Unexpected end of expression", NULL); return mk_num(p, NAN); }
    Tok *t = &p->t[p->pos];
    if (t->type == T_NUM) { p->pos++; return mk_num(p, t->num); }
    if (t->type == T_ID) {
        char name[16];
        strcpy(name, t->name);
        p->pos++;
        int bi = find_builtin(name);
        if (bi >= 0) {
            Node *pw = NULL;
            if (at_op(p, '^')) {
                p->pos++;
                bool neg = eat_op(p, '-');
                Node *e = p_pow(p);
                if (neg) { Node *ng = mk(p, N_NEG); ng->a = e; e = ng; }
                pw = e;
            }
            Node *args[16];
            int na;
            if (eat_op(p, '(')) na = parse_args(p, args, 16);
            else { args[0] = p_noparen_arg(p); na = 1; }
            if (p->failed) return mk_num(p, NAN);
            if (pw && pw->op == N_NEG && pw->a->op == N_NUM && pw->a->val == 1.0) {
                int inv = inverse_of(name);
                if (inv >= 0) return make_call(p, inv, args, na);
            }
            Node *call = make_call(p, bi, args, na);
            if (pw) {
                Node *pn = mk(p, N_POW);
                pn->a = call;
                pn->b = pw;
                return pn;
            }
            return call;
        }
        for (size_t i = 0; i < sizeof(special_names) / sizeof(special_names[0]); i++)
            if (strcmp(name, special_names[i]) == 0) return p_special(p, name);
        if (strcmp(name, "pi") == 0) return mk_num(p, 3.14159265358979323846);
        if (strcmp(name, "tau") == 0) return mk_num(p, 6.28318530717958647692);
        if (strcmp(name, "phi") == 0) return mk_num(p, 1.61803398874989484820);
        if (strcmp(name, "e") == 0) return mk_num(p, 2.71828182845904523536);
        if (strcmp(name, "inf") == 0 || strcmp(name, "infinity") == 0) return mk_num(p, INFINITY);
        if (strcmp(name, "theta") == 0) {
            p->used |= BIT(SLOT_THETA);
            Node *v = mk(p, N_VAR);
            v->aux = SLOT_THETA;
            return v;
        }
        int slot = slot_of_letter(name[0]);
        if (slot < 0 || name[1]) { fail(p, "Unknown name '%s'", name); return mk_num(p, NAN); }
        if (env.fn[slot].defined && at_op(p, '(')) {
            p->pos++;
            Node *args[4];
            int na = parse_args(p, args, 4);
            if (p->failed) return mk_num(p, NAN);
            if (na != env.fn[slot].nargs) { fail(p, "Wrong number of arguments for %s", name); return mk_num(p, NAN); }
            Node *f = mk(p, N_UFN);
            f->aux = slot;
            f->fn = na;
            f->a = args[0];
            f->b = na > 1 ? args[1] : NULL;
            p->used |= BIT(slot);
            return f;
        }
        p->used |= BIT(slot);
        Node *v = mk(p, N_VAR);
        v->aux = slot;
        return v;
    }
    if (t->type == T_OP) {
        if (t->op == '(') {
            p->pos++;
            int save_bars = p->bars;
            p->bars = 0;
            Node *e = p_expr(p);
            if (eat_op(p, ',')) {
                Node *tp = mk(p, N_TUPLE);
                Node *items[3];
                items[0] = e;
                int k = 1;
                do {
                    if (k >= 3) { fail(p, "Too many coordinates", NULL); break; }
                    items[k++] = p_expr(p);
                } while (!p->failed && eat_op(p, ','));
                tp->aux = k;
                tp->args = anew_args(p->ar, k);
                for (int i = 0; i < k; i++) tp->args[i] = items[i];
                e = tp;
            }
            p->bars = save_bars;
            expect(p, ')', "')'");
            return e;
        }
        if (t->op == '|') {
            p->pos++;
            p->bars++;
            Node *e = p_expr(p);
            p->bars--;
            expect(p, '|', "closing '|'");
            Node *n = mk(p, N_F1);
            n->fn = find_builtin("abs");
            n->a = e;
            return n;
        }
        if (t->op == '{') {
            p->pos++;
            Node *items[40];
            int k = 0;
            for (;;) {
                if (k >= 38) { fail(p, "Piecewise too long", NULL); break; }
                int start = p->pos;
                int depth = 0, has_rel = 0;
                for (int i = start; i < p->end; i++) {
                    Tok *u = &p->t[i];
                    if (u->type == T_OP) {
                        if (u->op == '(' || u->op == '[' || u->op == '{') depth++;
                        else if (u->op == ')' || u->op == ']') depth--;
                        else if (u->op == '}') { if (depth == 0) break; depth--; }
                        else if (depth == 0 && u->op == ',') break;
                        else if (depth == 0 && u->op == ':') { has_rel = 2; break; }
                        else if (depth == 0 && is_rel(u)) has_rel = 1;
                    }
                }
                if (has_rel == 2) {
                    items[k++] = p_cond(p);
                    expect(p, ':', "':'");
                    items[k++] = p_expr(p);
                } else if (has_rel == 1) {
                    items[k++] = p_cond(p);
                    items[k++] = mk_num(p, 1.0);
                } else {
                    items[k++] = p_expr(p);
                }
                if (p->failed) break;
                if (eat_op(p, ',')) continue;
                break;
            }
            expect(p, '}', "'}'");
            Node *n = mk(p, N_PIECE);
            n->aux = k;
            n->args = anew_args(p->ar, k);
            for (int i = 0; i < k; i++) n->args[i] = items[i];
            return n;
        }
        if (t->op == '[') {
            p->pos++;
            Node *items[64];
            int k = 0;
            if (!eat_op(p, ']')) {
                for (;;) {
                    if (k >= 64) { fail(p, "List too long", NULL); break; }
                    items[k++] = p_expr(p);
                    if (p->failed) break;
                    if (eat_op(p, ',')) continue;
                    expect(p, ']', "']'");
                    break;
                }
            }
            Node *n = mk(p, N_LIST);
            n->aux = k;
            n->args = anew_args(p->ar, k);
            for (int i = 0; i < k; i++) n->args[i] = items[i];
            return n;
        }
    }
    if (t->type == T_OP && (t->op == ')' || t->op == ']' || t->op == '}')) fail(p, "Unexpected closing bracket", NULL);
    else fail(p, "Unexpected symbol", NULL);
    return mk_num(p, NAN);
}

static Node *p_post(P *p)
{
    Node *e = p_prim(p);
    while (!p->failed && p->pos < p->end && p->t[p->pos].type == T_OP && p->t[p->pos].op == '!') {
        p->pos++;
        Node *f = mk(p, N_FACT);
        f->a = e;
        e = f;
    }
    return e;
}

static Node *p_signed_pow(P *p)
{
    if (eat_op(p, '-')) { Node *n = mk(p, N_NEG); n->a = p_signed_pow(p); return n; }
    if (eat_op(p, '+')) return p_signed_pow(p);
    return p_pow(p);
}

static Node *p_pow(P *p)
{
    Node *base = p_post(p);
    if (!p->failed && at_op(p, '^')) {
        p->pos++;
        Node *n = mk(p, N_POW);
        n->a = base;
        n->b = p_signed_pow(p);
        return n;
    }
    return base;
}

static Node *p_unary(P *p)
{
    if (eat_op(p, '-')) { Node *n = mk(p, N_NEG); n->a = p_unary(p); return n; }
    if (eat_op(p, '+')) return p_unary(p);
    return p_pow(p);
}

static Node *p_term(P *p)
{
    Node *l = p_unary(p);
    while (!p->failed) {
        if (at_op(p, '*')) {
            p->pos++;
            Node *n = mk(p, N_MUL);
            n->a = l;
            n->b = p_unary(p);
            l = n;
        } else if (at_op(p, '/')) {
            p->pos++;
            Node *n = mk(p, N_DIV);
            n->a = l;
            n->b = p_unary(p);
            l = n;
        } else if (starts_primary(p)) {
            Node *n = mk(p, N_MUL);
            n->a = l;
            n->b = p_pow(p);
            l = n;
        } else break;
    }
    return l;
}

static Node *p_expr(P *p)
{
    Node *l = p_term(p);
    while (!p->failed) {
        if (at_op(p, '+')) {
            p->pos++;
            Node *n = mk(p, N_ADD);
            n->a = l;
            n->b = p_term(p);
            l = n;
        } else if (at_op(p, '-')) {
            p->pos++;
            Node *n = mk(p, N_SUB);
            n->a = l;
            n->b = p_term(p);
            l = n;
        } else break;
    }
    return l;
}

static Node *parse_range(P *p, int lo, int hi, uint64_t *mask)
{
    int sp = p->pos, se = p->end;
    uint64_t before = p->used;
    p->used = 0;
    p->pos = lo;
    p->end = hi;
    p->bars = 0;
    Node *n = NULL;
    if (hi <= lo) fail(p, "Missing expression", NULL);
    else {
        n = p_expr(p);
        if (!p->failed && p->pos < hi) fail(p, "Unexpected symbol", NULL);
    }
    if (!n) n = mk_num(p, NAN);
    if (mask) *mask = p->used;
    p->used |= before;
    p->pos = sp;
    p->end = se;
    return n;
}

static int find_matching(P *p, int open, int limit)
{
    int depth = 0;
    for (int i = open; i < limit; i++) {
        Tok *t = &p->t[i];
        if (t->type != T_OP) continue;
        if (t->op == '(' || t->op == '[' || t->op == '{') depth++;
        else if (t->op == ')' || t->op == ']' || t->op == '}') { depth--; if (depth == 0) return i; }
    }
    return -1;
}

static bool has_top_comma(P *p, int lo, int hi)
{
    int depth = 0;
    for (int i = lo; i < hi; i++) {
        Tok *t = &p->t[i];
        if (t->type != T_OP) continue;
        if (t->op == '(' || t->op == '[' || t->op == '{') depth++;
        else if (t->op == ')' || t->op == ']' || t->op == '}') depth--;
        else if (t->op == ',' && depth == 0) return true;
    }
    return false;
}

static void parse_restrict(P *p, Parsed *out, int lo, int hi)
{
    Node *items[16];
    int k = 0;
    int start = lo;
    int depth = 0;
    for (int i = lo; i <= hi; i++) {
        bool split = (i == hi);
        if (!split) {
            Tok *t = &p->t[i];
            if (t->type == T_OP) {
                if (t->op == '(' || t->op == '[' || t->op == '{') depth++;
                else if (t->op == ')' || t->op == ']' || t->op == '}') depth--;
                else if (t->op == ',' && depth == 0) split = true;
            }
        }
        if (split) {
            if (i > start) {
                int sp = p->pos, se = p->end;
                uint64_t before = p->used;
                p->used = 0;
                p->pos = start;
                p->end = i;
                p->bars = 0;
                if (k < 16) items[k++] = p_cond(p);
                if (!p->failed && p->pos < i) fail(p, "Unexpected symbol in restriction", NULL);
                out->used_restrict |= p->used;
                p->used |= before;
                p->pos = sp;
                p->end = se;
            }
            start = i + 1;
        }
    }
    if (k == 0) { fail(p, "Empty restriction", NULL); return; }
    if (k == 1) { out->restrict_ = items[0]; return; }
    Node *a = mk(p, N_AND);
    a->aux = k;
    a->args = anew_args(p->ar, k);
    for (int i = 0; i < k; i++) a->args[i] = items[i];
    out->restrict_ = a;
}

static bool detect_fn_def(P *p, int end, int *slot, int *nargs, int *args, int *body)
{
    if (end < 5 || p->t[0].type != T_ID || p->t[0].name[1] != 0 || slot_of_letter(p->t[0].name[0]) < 0) return false;
    if (p->t[0].name[0] == 'e' || p->t[1].type != T_OP || p->t[1].op != '(') return false;
    int i = 2, na = 0;
    args[0] = args[1] = -1;
    while (i < end && na < 2) {
        if (p->t[i].type == T_ID && p->t[i].name[1] == 0 && slot_of_letter(p->t[i].name[0]) >= 0) args[na++] = slot_of_letter(p->t[i].name[0]);
        else return false;
        i++;
        if (p->t[i].type == T_OP && p->t[i].op == ',') { i++; continue; }
        break;
    }
    if (na == 0 || i + 2 >= end + 0 || p->t[i].type != T_OP || p->t[i].op != ')') return false;
    if (p->t[i + 1].type != T_OP || p->t[i + 1].op != '=') return false;
    *slot = slot_of_letter(p->t[0].name[0]);
    *nargs = na;
    *body = i + 2;
    return *body < end;
}

bool expr_prescan(const char *text, int *kind, int *slot, int *nargs, int *argslot)
{
    char norm[600];
    expr_normalize(text, norm, sizeof norm);
    P *p = calloc(1, sizeof(P));
    Arena tmp = {0};
    char err[112];
    p->ar = &tmp;
    p->err = err;
    bool ok = false;
    *kind = K_EMPTY;
    if (tokenize(p, norm) && p->n >= 3) {
        int body;
        if (detect_fn_def(p, p->n, slot, nargs, argslot, &body)) {
            *kind = K_FUNC;
            ok = true;
        } else if (p->t[0].type == T_ID && p->t[0].name[1] == 0 && p->t[1].type == T_OP && p->t[1].op == '=') {
            int s = slot_of_letter(p->t[0].name[0]);
            bool clean = s >= 0 && s != SLOT_X && s != SLOT_Y && s != SLOT_R && p->t[0].name[0] != 'e';
            for (int i = 2; i < p->n && clean; i++) {
                Tok *t = &p->t[i];
                if (t->type == T_OP && (is_rel(t) || t->op == '{' || t->op == ',')) clean = false;
                if (t->type == T_ID && (strcmp(t->name, "x") == 0 || strcmp(t->name, "y") == 0 || strcmp(t->name, "theta") == 0)) clean = false;
            }
            if (clean) {
                *kind = K_PARAM;
                *slot = s;
                ok = true;
            }
        }
    }
    free(p);
    return ok;
}

bool parse_row(const char *text, Parsed *out)
{
    memset(out, 0, sizeof(*out));
    out->kind = K_EMPTY;
    out->slot = -1;
    char norm[600];
    const char *q = text;
    while (*q == ' ') q++;
    if (*q == 0) return true;
    if (*q == '"' || (q[0] == '/' && q[1] == '/')) { out->kind = K_NOTE; return true; }
    expr_normalize(q, norm, sizeof norm);
    P *p = calloc(1, sizeof(P));
    p->ar = &out->arena;
    p->err = out->err;
    bool ok = false;
    do {
        if (!tokenize(p, norm)) break;
        if (p->n == 0) { out->kind = K_EMPTY; ok = true; break; }
        int end = p->n;
        int rs = -1, re = -1;
        {
            int depth = 0;
            for (int i = 0; i < p->n; i++) {
                Tok *t = &p->t[i];
                if (t->type != T_OP) continue;
                if (t->op == '(' || t->op == '[') depth++;
                else if (t->op == ')' || t->op == ']') depth--;
                else if (t->op == '{') {
                    if (depth == 0 && i > 0) {
                        Tok *pv = &p->t[i - 1];
                        bool operand = pv->type == T_NUM || pv->type == T_ID || (pv->type == T_OP && (pv->op == ')' || pv->op == ']' || pv->op == '}' || pv->op == '!' || pv->op == '|'));
                        if (operand) {
                            int m = find_matching(p, i, p->n);
                            if (m < 0) { fail(p, "Missing '}'", NULL); break; }
                            if (m != p->n - 1) { fail(p, "Restriction must be at the end", NULL); break; }
                            rs = i;
                            re = m;
                            break;
                        }
                    }
                    depth++;
                } else if (t->op == '}') depth--;
            }
        }
        if (p->failed) break;
        if (rs >= 0) {
            end = rs;
            parse_restrict(p, out, rs + 1, re);
            if (p->failed) break;
        }
        int slot, nargs, args[2], body;
        if (detect_fn_def(p, end, &slot, &nargs, args, &body)) {
            uint64_t mask = 0;
            out->a = parse_range(p, body, end, &mask);
            if (p->failed) break;
            out->kind = K_FUNC;
            out->slot = slot;
            out->nargs = nargs;
            out->argslot[0] = args[0];
            out->argslot[1] = args[1];
            out->used = mask & ~(BIT(args[0]) | (nargs > 1 ? BIT(args[1]) : 0));
            ok = true;
            break;
        }
        int rels[6], nr = 0;
        {
            int depth = 0;
            for (int i = 0; i < end; i++) {
                Tok *t = &p->t[i];
                if (t->type != T_OP) continue;
                if (t->op == '(' || t->op == '[' || t->op == '{') depth++;
                else if (t->op == ')' || t->op == ']' || t->op == '}') depth--;
                else if (depth == 0 && is_rel(t)) {
                    if (nr >= 5) { fail(p, "Too many comparisons", NULL); break; }
                    rels[nr++] = i;
                }
            }
        }
        if (p->failed) break;
        if (nr == 0) {
            if (p->t[0].type == T_OP && (p->t[0].op == '(' || p->t[0].op == '[')) {
                int m = find_matching(p, 0, end);
                if (m == end - 1 && has_top_comma(p, 1, m) && p->t[0].op == '(') {
                    uint64_t mask = 0;
                    Node *tp = parse_range(p, 0, end, &mask);
                    if (p->failed) break;
                    if (tp->op != N_TUPLE || tp->aux != 2) { fail(p, "A point needs exactly two coordinates", NULL); break; }
                    out->a = tp->args[0];
                    out->b = tp->args[1];
                    out->used = mask;
                    out->kind = (mask & BIT(SLOT_T)) ? K_PARAMETRIC : K_POINT;
                    if (mask & (BIT(SLOT_X) | BIT(SLOT_Y))) { fail(p, "Use t for parametric curves", NULL); break; }
                    ok = true;
                    break;
                }
                if (m == end - 1 && p->t[0].op == '[') {
                    uint64_t mask = 0;
                    Node *ls = parse_range(p, 0, end, &mask);
                    if (p->failed) break;
                    out->a = ls;
                    out->used = mask;
                    bool all_points = ls->aux > 0;
                    for (int i = 0; i < ls->aux; i++) if (ls->args[i]->op != N_TUPLE || ls->args[i]->aux != 2) all_points = false;
                    out->kind = all_points ? K_POINTS : K_VALUE;
                    ok = true;
                    break;
                }
            }
            uint64_t mask = 0;
            Node *e = parse_range(p, 0, end, &mask);
            if (p->failed) break;
            out->used = mask;
            if (mask & BIT(SLOT_X)) { out->kind = K_EXPLICIT; out->a = e; }
            else if (mask & BIT(SLOT_THETA)) { out->kind = K_POLAR; out->a = e; }
            else if (mask & BIT(SLOT_Y)) { fail(p, "Add a relation, e.g. x = ...", NULL); break; }
            else { out->kind = K_VALUE; out->a = e; }
            ok = true;
            break;
        }
        bool all_eq = true, any_ineq = false;
        for (int i = 0; i < nr; i++) {
            int op = p->t[rels[i]].op;
            if (op == '=' || op == O_EQ2) {} else all_eq = false;
            if (op == '<' || op == '>' || op == O_LE || op == O_GE || op == O_NE) any_ineq = true;
        }
        if (nr == 1 && all_eq) {
            int ri = rels[0];
            uint64_t ml = 0, mr = 0;
            Node *L = parse_range(p, 0, ri, &ml);
            Node *Rr = parse_range(p, ri + 1, end, &mr);
            if (p->failed) break;
            bool lsingle = ri == 1 && p->t[0].type == T_ID;
            bool rsingle = end - ri == 2 && p->t[ri + 1].type == T_ID;
            const char *ln = lsingle ? p->t[0].name : "";
            const char *rn = rsingle ? p->t[ri + 1].name : "";
            out->used = ml | mr;
            if (lsingle && strcmp(ln, "y") == 0 && !(mr & BIT(SLOT_Y))) { out->kind = K_EXPLICIT; out->a = Rr; ok = true; }
            else if (rsingle && strcmp(rn, "y") == 0 && !(ml & BIT(SLOT_Y))) { out->kind = K_EXPLICIT; out->a = L; ok = true; }
            else if (lsingle && strcmp(ln, "x") == 0 && !(mr & BIT(SLOT_X))) { out->kind = K_EXPLICIT_X; out->a = Rr; ok = true; }
            else if (rsingle && strcmp(rn, "x") == 0 && !(ml & BIT(SLOT_X))) { out->kind = K_EXPLICIT_X; out->a = L; ok = true; }
            else if (lsingle && strcmp(ln, "r") == 0 && !(mr & (BIT(SLOT_R) | BIT(SLOT_X) | BIT(SLOT_Y)))) { out->kind = K_POLAR; out->a = Rr; ok = true; }
            else if (lsingle && ln[1] == 0 && slot_of_letter(ln[0]) >= 0 && strcmp(ln, "x") && strcmp(ln, "y") && strcmp(ln, "r") && strcmp(ln, "e") &&
                     !(mr & (BIT(SLOT_X) | BIT(SLOT_Y) | BIT(SLOT_THETA) | BIT(slot_of_letter(ln[0]))))) {
                out->slot = slot_of_letter(ln[0]);
                out->a = Rr;
                out->used = mr;
                out->kind = mr == 0 ? K_PARAM : K_COMPUTED;
                ok = true;
            } else {
                Node *d = mk(p, N_SUB);
                d->a = L;
                d->b = Rr;
                out->a = d;
                if (!((ml | mr) & (BIT(SLOT_X) | BIT(SLOT_Y)))) { fail(p, "Nothing to graph: use x or y", NULL); break; }
                out->kind = K_IMPLICIT;
                ok = true;
            }
            break;
        }
        if (!any_ineq) { fail(p, "Use one '=' per equation", NULL); break; }
        {
            int bounds[8];
            bounds[0] = 0;
            for (int i = 0; i < nr; i++) bounds[i + 1] = rels[i] + 1;
            uint64_t all = 0;
            out->nrel = nr;
            for (int i = 0; i <= nr; i++) {
                int lo = bounds[i];
                int hi = (i == nr) ? end : rels[i];
                uint64_t mk_ = 0;
                out->chain[i] = parse_range(p, lo, hi, &mk_);
                if (p->failed) break;
                all |= mk_;
            }
            if (p->failed) break;
            for (int i = 0; i < nr; i++) out->rel[i] = rel_code(p->t[rels[i]].op);
            out->used = all;
            if (!(all & (BIT(SLOT_X) | BIT(SLOT_Y)))) { fail(p, "Nothing to shade: use x or y", NULL); break; }
            out->kind = K_INEQ;
            ok = true;
        }
    } while (0);
    if (p->failed) {
        ok = false;
        out->kind = K_ERROR;
    }
    out->used |= out->used_restrict;
    free(p);
    return ok;
}

bool parse_single(const char *text, Node **root, Arena *ar, uint64_t *used, char *err)
{
    char norm[600];
    expr_normalize(text, norm, sizeof norm);
    P *p = calloc(1, sizeof(P));
    p->ar = ar;
    p->err = err;
    err[0] = 0;
    bool ok = false;
    if (tokenize(p, norm)) {
        if (p->n == 0) fail(p, "Empty expression", NULL);
        else {
            uint64_t m = 0;
            *root = parse_range(p, 0, p->n, &m);
            if (used) *used = m;
        }
    }
    ok = !p->failed;
    free(p);
    return ok;
}

static int g_int_slot = SLOT_X;

static double ev_at(const Node *n, int slot, double v)
{
    double old = env.v[slot];
    env.v[slot] = v;
    double r = ev(n);
    env.v[slot] = old;
    return r;
}

double fn_deriv_at(const Node *body, double x)
{
    double h = 1e-3 * (1.0 + fabs(x));
    double f1 = ev_at(body, SLOT_X, x - 2 * h), f2 = ev_at(body, SLOT_X, x - h);
    double f3 = ev_at(body, SLOT_X, x + h), f4 = ev_at(body, SLOT_X, x + 2 * h);
    double d1 = (f1 - 8 * f2 + 8 * f3 - f4) / (12 * h);
    double h2 = h * 0.25;
    f1 = ev_at(body, SLOT_X, x - 2 * h2); f2 = ev_at(body, SLOT_X, x - h2);
    f3 = ev_at(body, SLOT_X, x + h2); f4 = ev_at(body, SLOT_X, x + 2 * h2);
    double d2 = (f1 - 8 * f2 + 8 * f3 - f4) / (12 * h2);
    return (16.0 * d2 - d1) / 15.0;
}

static double deriv2_at(const Node *body, double x)
{
    double h = 2e-3 * (1.0 + fabs(x));
    double f0 = ev_at(body, SLOT_X, x);
    double fm2 = ev_at(body, SLOT_X, x - 2 * h), fm1 = ev_at(body, SLOT_X, x - h);
    double fp1 = ev_at(body, SLOT_X, x + h), fp2 = ev_at(body, SLOT_X, x + 2 * h);
    return (-fp2 + 16 * fp1 - 30 * f0 + 16 * fm1 - fm2) / (12 * h * h);
}

static const double gk_x[8] = {
    0.991455371120812639206854697526329, 0.949107912342758524526189684047851, 0.864864423359769072789712788640926,
    0.741531185599394439863864773280788, 0.586087235467691130294144838258730, 0.405845151377397166906606412076961,
    0.207784955007898467600689403773245, 0.000000000000000000000000000000000
};
static const double gk_wk[8] = {
    0.022935322010529224963732008058970, 0.063092092629978553290700663189204, 0.104790010322250183839876322541518,
    0.140653259715525918745189590510238, 0.169004726639267902826583426598550, 0.190350578064785409913256402421014,
    0.204432940075298892414161999234649, 0.209482141084727828012999174891714
};
static const double gk_wg[4] = {
    0.129484966168869693270611432679082, 0.279705391489276667901467771423780,
    0.381830050505118944950369775488975, 0.417959183673469387755102040816327
};

static double gk15(const Node *body, double a, double b, double *err)
{
    double c = 0.5 * (a + b), h = 0.5 * (b - a);
    double fc = ev_at(body, g_int_slot, c);
    double rk = fc * gk_wk[7], rg = fc * gk_wg[3];
    for (int j = 0; j < 7; j++) {
        double dx = h * gk_x[j];
        double f = ev_at(body, g_int_slot, c - dx) + ev_at(body, g_int_slot, c + dx);
        rk += gk_wk[j] * f;
        if (j & 1) rg += gk_wg[j >> 1] * f;
    }
    *err = fabs((rk - rg) * h);
    return rk * h;
}

static double gk_rec(const Node *body, double a, double b, double tol, int depth)
{
    double err;
    double v = gk15(body, a, b, &err);
    if (isnan(v)) return NAN;
    if (err <= tol || depth >= 14) return v;
    double m = 0.5 * (a + b);
    return gk_rec(body, a, m, tol * 0.6, depth + 1) + gk_rec(body, m, b, tol * 0.6, depth + 1);
}

static double tail_integral(const Node *body, double start, double dir)
{
    double total = 0, width = 8.0, x = start;
    for (int k = 0; k < 24; k++) {
        double nx = x + dir * width;
        total += gk_rec(body, dir > 0 ? x : nx, dir > 0 ? nx : x, 1e-10, 0);
        x = nx;
        width *= 2.0;
    }
    return total;
}

double fn_integrate(const Node *body, double a, double b)
{
    if (isnan(a) || isnan(b)) return NAN;
    if (a == b) return 0.0;
    if (a > b) return -fn_integrate(body, b, a);
    if (isinf(a) && isinf(b)) return tail_integral(body, 0.0, 1.0) + tail_integral(body, 0.0, -1.0);
    if (isinf(b)) return tail_integral(body, a, 1.0);
    if (isinf(a)) return tail_integral(body, b, -1.0);
    return gk_rec(body, a, b, 1e-10 * (1.0 + fabs(b - a)), 0);
}

static double sum_loop(const Node *n, bool prod)
{
    double lo = ev(n->b), hi = ev(n->c);
    if (isnan(lo) || isnan(hi)) return NAN;
    lo = ceil(lo);
    hi = floor(hi);
    if (hi - lo > 2e6) return NAN;
    double old = env.v[n->aux];
    double acc = prod ? 1.0 : 0.0;
    for (double k = lo; k <= hi; k += 1.0) {
        env.v[n->aux] = k;
        double v = ev(n->a);
        if (prod) acc *= v;
        else acc += v;
    }
    env.v[n->aux] = old;
    return acc;
}

static bool cmp_holds(int op, double a, double b)
{
    switch (op) {
    case R_LT: return a < b;
    case R_GT: return a > b;
    case R_LE: return a <= b + 1e-12 * fabs(b);
    case R_GE: return a >= b - 1e-12 * fabs(b);
    case R_NE: return a != b;
    default: return fabs(a - b) <= 1e-9 * (1.0 + fabs(b));
    }
}

double ev(const Node *n)
{
    switch (n->op) {
    case N_NUM: return n->val;
    case N_VAR: return env.v[n->aux];
    case N_NEG: return -ev(n->a);
    case N_ADD: return ev(n->a) + ev(n->b);
    case N_SUB: return ev(n->a) - ev(n->b);
    case N_MUL: return ev(n->a) * ev(n->b);
    case N_DIV: return ev(n->a) / ev(n->b);
    case N_POW: return powr(ev(n->a), ev(n->b));
    case N_F1: {
        const Builtin *b = &builtins[n->fn];
        double x = ev(n->a);
        if (b->trig == 1 && env.deg) x = d2r(x);
        double r = b->f1(x);
        if (b->trig == 2 && env.deg) r = r2d(r);
        return r;
    }
    case N_F2: {
        double x = ev(n->a), y = ev(n->b);
        if (n->fn == -1) return f_logb(x, y);
        if (n->fn == -2) return f_roundn(x, y);
        const Builtin *b = &builtins[n->fn];
        double r = b->f2(x, y);
        if (b->trig == 2 && env.deg) r = r2d(r);
        return r;
    }
    case N_FN: {
        double v[16];
        for (int i = 0; i < n->aux; i++) v[i] = ev(n->args[i]);
        return builtins[n->fn].fn(v, n->aux);
    }
    case N_UFN: {
        FnDef *f = &env.fn[n->aux];
        if (!f->body || env.depth > 40) return NAN;
        double a0 = ev(n->a);
        double a1 = n->fn > 1 ? ev(n->b) : 0.0;
        double o0 = env.v[f->arg[0]], o1 = f->arg[1] >= 0 ? env.v[f->arg[1]] : 0.0;
        env.v[f->arg[0]] = a0;
        if (n->fn > 1) env.v[f->arg[1]] = a1;
        env.depth++;
        double r = ev(f->body);
        env.depth--;
        env.v[f->arg[0]] = o0;
        if (n->fn > 1) env.v[f->arg[1]] = o1;
        return r;
    }
    case N_PIECE: {
        int k = n->aux;
        for (int i = 0; i + 1 < k; i += 2) {
            if (ev(n->args[i]) != 0.0) return ev(n->args[i + 1]);
        }
        if (k & 1) return ev(n->args[k - 1]);
        return NAN;
    }
    case N_CMP: {
        double a = ev(n->a), b = ev(n->b);
        if (isnan(a) || isnan(b)) return 0.0;
        return cmp_holds(n->fn, a, b) ? 1.0 : 0.0;
    }
    case N_AND:
        for (int i = 0; i < n->aux; i++) if (ev(n->args[i]) == 0.0) return 0.0;
        return 1.0;
    case N_SUM: return sum_loop(n, false);
    case N_PROD: return sum_loop(n, true);
    case N_INT: {
        double lo = ev(n->b), hi = ev(n->c);
        int old = g_int_slot;
        g_int_slot = n->aux;
        double r = fn_integrate(n->a, lo, hi);
        g_int_slot = old;
        return r;
    }
    case N_DERIV: return fn_deriv_at(n->a, env.v[SLOT_X]);
    case N_DERIV2: return deriv2_at(n->a, env.v[SLOT_X]);
    case N_FACT: return f_fact(ev(n->a));
    case N_TUPLE:
    case N_LIST: return NAN;
    }
    return NAN;
}

bool node_uses(const Node *n, int slot)
{
    if (!n) return false;
    if (n->op == N_VAR) return n->aux == slot;
    if (node_uses(n->a, slot) || node_uses(n->b, slot) || node_uses(n->c, slot)) return true;
    if (n->args) for (int i = 0; i < n->aux; i++) if (node_uses(n->args[i], slot)) return true;
    return false;
}

double eval_text(const char *text, char *err)
{
    Parsed p;
    parse_row(text, &p);
    double v = NAN;
    if (p.kind == K_ERROR) {
        if (err) snprintf(err, 112, "%s", p.err);
    } else if (p.kind == K_VALUE && p.a) {
        v = ev(p.a);
        if (err) err[0] = 0;
    } else if (err) snprintf(err, 112, "Not a numeric expression");
    parsed_free(&p);
    return v;
}
