#include <math.h>
#include <string.h>
#include <ctype.h>
#include "ui.h"

static int match_group(const char *s, int i, int len)
{
    int depth = 0;
    for (int k = i; k < len; k++) {
        if (s[k] == '(') depth++;
        else if (s[k] == ')') { depth--; if (depth == 0) return k; }
    }
    return -1;
}

static int word_len(const char *s, int i, int len)
{
    static const char *names[] = {
        "asinh", "acosh", "atanh", "arcsin", "arccos", "arctan", "theta", "sinh", "cosh", "tanh", "coth", "sech", "csch",
        "asin", "acos", "atan", "acot", "asec", "acsc", "sqrt", "cbrt", "sign", "floor", "ceil", "round", "trunc", "fract",
        "gamma", "lgamma", "fact", "erfc", "erf", "sinc", "step", "saw", "sqw", "tri", "fib", "isprime", "mod", "atan2", "pow",
        "hypot", "root", "gcd", "lcm", "nCr", "nPr", "min", "max", "mean", "median", "stdev", "total", "clamp", "lerp",
        "log10", "log2", "deriv2", "deriv", "sum", "prod", "int", "sin", "cos", "tan", "cot", "sec", "csc", "exp", "ln",
        "log", "abs", "sq", "deg", "rad", "pi", "tau", "phi", "inf"
    };
    for (size_t k = 0; k < sizeof names / sizeof names[0]; k++) {
        int l = (int)strlen(names[k]);
        if (i + l <= len && strncmp(s + i, names[k], (size_t)l) == 0) return l;
    }
    return 1;
}

static int atom_end(const char *s, int i, int len)
{
    if (i >= len) return i;
    char c = s[i];
    if (isdigit((unsigned char)c) || c == '.') {
        int j = i;
        while (j < len && (isdigit((unsigned char)s[j]) || s[j] == '.')) j++;
        return j;
    }
    if (isalpha((unsigned char)c)) {
        int l = word_len(s, i, len);
        int j = i + l;
        if (l > 1 && j < len && s[j] == '(') {
            int m = match_group(s, j, len);
            if (m > 0) return m + 1;
        }
        return j;
    }
    if (c == '(') {
        int m = match_group(s, i, len);
        return m > 0 ? m + 1 : i + 1;
    }
    return i;
}

static int exp_end(const char *s, int i, int len)
{
    int j = i;
    if (j < len && (s[j] == '-' || s[j] == '+')) j++;
    int e = atom_end(s, j, len);
    if (e == j && j < len) return j;
    return e;
}

static float run(Canvas *cv, const char *s, int len, float size, float x, float base, uint32_t col, int alpha, bool draw);

static float put(Canvas *cv, int font, float size, float x, float base, const char *str, uint32_t col, int alpha, bool draw)
{
    float w = text_width(font, size, str);
    if (draw) text_baseline(cv, font, size, x, base, str, col, alpha);
    return w;
}

static float word(Canvas *cv, const char *s, int i, int j, float size, float x, float base, uint32_t col, int alpha, bool draw)
{
    char buf[40];
    int n = j - i > 38 ? 38 : j - i;
    memcpy(buf, s + i, (size_t)n);
    buf[n] = 0;
    if (strcmp(buf, "pi") == 0) return put(cv, F_UI, size, x, base, "\xCF\x80", col, alpha, draw);
    if (strcmp(buf, "theta") == 0) return put(cv, F_ITALIC, size, x, base, "\xCE\xB8", col, alpha, draw);
    if (strcmp(buf, "inf") == 0) return put(cv, F_UI, size, x, base, "\xE2\x88\x9E", col, alpha, draw);
    if (strcmp(buf, "tau") == 0) return put(cv, F_UI, size, x, base, "\xCF\x84", col, alpha, draw);
    if (strcmp(buf, "phi") == 0) return put(cv, F_UI, size, x, base, "\xCF\x86", col, alpha, draw);
    if (n > 1) return put(cv, F_UI, size, x, base, buf, col, alpha, draw);
    return put(cv, F_ITALIC, size, x, base, buf, col, alpha, draw);
}

static float strip_group(Canvas *cv, const char *s, int i, int j, float size, float x, float base, uint32_t col, int alpha, bool draw)
{
    if (j - i >= 2 && s[i] == '(' && match_group(s, i, j) == j - 1) { i++; j--; }
    return run(cv, s + i, j - i, size, x, base, col, alpha, draw);
}

static float atom(Canvas *cv, const char *s, int i, int j, float size, float x, float base, uint32_t col, int alpha, bool draw)
{
    float w = 0;
    char c = s[i];
    if (isdigit((unsigned char)c) || c == '.') {
        char buf[40];
        int n = j - i > 38 ? 38 : j - i;
        memcpy(buf, s + i, (size_t)n);
        buf[n] = 0;
        return put(cv, F_UI, size, x, base, buf, col, alpha, draw);
    }
    if (isalpha((unsigned char)c)) {
        int l = word_len(s, i, j);
        if (l == 4 && strncmp(s + i, "sqrt", 4) == 0 && i + 4 < j && s[i + 4] == '(') {
            float inner = strip_group(cv, s, i + 4, j, size, 0, base, col, alpha, false);
            float rad = put(cv, F_UI, size, x, base, "\xE2\x88\x9A", col, alpha, draw);
            if (draw) cv_line(cv, x + rad - size * 0.08f, base - size * 0.82f, x + rad + inner + size * 0.1f, base - size * 0.82f, fmaxf(1.0f, size * 0.07f), col, alpha);
            strip_group(cv, s, i + 4, j, size, x + rad + size * 0.04f, base, col, alpha, draw);
            return rad + inner + size * 0.14f;
        }
        w += word(cv, s, i, i + l, size, x, base, col, alpha, draw);
        if (i + l < j) w += run(cv, s + i + l, j - i - l, size, x + w, base, col, alpha, draw);
        return w;
    }
    if (c == '(') {
        w += put(cv, F_UI, size, x, base, "(", col, alpha, draw);
        int m = match_group(s, i, j);
        if (m < 0) m = j - 1;
        w += run(cv, s + i + 1, m - i - 1, size, x + w, base, col, alpha, draw);
        w += put(cv, F_UI, size, x + w, base, ")", col, alpha, draw);
        return w;
    }
    return 0;
}

static float run(Canvas *cv, const char *s, int len, float size, float x, float base, uint32_t col, int alpha, bool draw)
{
    float cx = x;
    int i = 0;
    while (i < len) {
        char c = s[i];
        if (c == ' ') { i++; continue; }
        int j = atom_end(s, i, len);
        if (j > i) {
            int bend = j;
            int e0 = -1, e1 = -1;
            if (bend < len && s[bend] == '^') {
                e0 = bend + 1;
                e1 = exp_end(s, e0, len);
                bend = e1;
            }
            if (bend < len && s[bend] == '/' && bend + 1 < len) {
                int d0 = bend + 1;
                int d1 = atom_end(s, d0, len);
                if (d1 > d0) {
                    int f1 = d1;
                    int g0 = -1, g1 = -1;
                    if (f1 < len && s[f1] == '^') { g0 = f1 + 1; g1 = exp_end(s, g0, len); f1 = g1; }
                    float sz = size * 0.84f;
                    float nw = atom(cv, s, i, j, sz, 0, base, col, alpha, false);
                    if (e0 >= 0) nw += run(cv, s + e0, e1 - e0, sz * 0.7f, 0, base, col, alpha, false);
                    float dw = strip_group(cv, s, d0, d1, sz, 0, base, col, alpha, false);
                    if (g0 >= 0) dw += run(cv, s + g0, g1 - g0, sz * 0.7f, 0, base, col, alpha, false);
                    float fw = fmaxf(nw, dw) + size * 0.3f;
                    float bar = base - size * 0.3f;
                    if (draw) {
                        float nx = cx + (fw - nw) * 0.5f;
                        if (j - i >= 2 && s[i] == '(' && match_group(s, i, j) == j - 1) {
                            strip_group(cv, s, i, j, sz, nx, bar - size * 0.2f, col, alpha, true);
                        } else {
                            atom(cv, s, i, j, sz, nx, bar - size * 0.2f, col, alpha, true);
                            if (e0 >= 0) run(cv, s + e0, e1 - e0, sz * 0.7f, nx + atom(cv, s, i, j, sz, 0, base, col, alpha, false), bar - size * 0.2f - sz * 0.38f, col, alpha, true);
                        }
                        float dx = cx + (fw - dw) * 0.5f;
                        float dwa = strip_group(cv, s, d0, d1, sz, dx, bar + sz * 0.78f, col, alpha, true);
                        if (g0 >= 0) run(cv, s + g0, g1 - g0, sz * 0.7f, dx + dwa, bar + sz * 0.78f - sz * 0.38f, col, alpha, true);
                        cv_fill(cv, R((int)(cx + size * 0.05f), (int)bar, (int)(fw - size * 0.1f), 1), col, alpha);
                    }
                    cx += fw + size * 0.08f;
                    i = f1;
                    continue;
                }
            }
            float w = atom(cv, s, i, j, size, cx, base, col, alpha, draw);
            cx += w;
            if (e0 >= 0) {
                float ew = strip_group(cv, s, e0, e1, size * 0.68f, cx + 1, base - size * 0.4f, col, alpha, draw);
                cx += ew + 2;
            }
            i = bend;
            continue;
        }
        if (c == '<' && i + 1 < len && s[i + 1] == '=') { cx += put(cv, F_UI, size, cx + size * 0.2f, base, "\xE2\x89\xA4", col, alpha, draw) + size * 0.4f; i += 2; continue; }
        if (c == '>' && i + 1 < len && s[i + 1] == '=') { cx += put(cv, F_UI, size, cx + size * 0.2f, base, "\xE2\x89\xA5", col, alpha, draw) + size * 0.4f; i += 2; continue; }
        if (c == '!' && i + 1 < len && s[i + 1] == '=') { cx += put(cv, F_UI, size, cx + size * 0.2f, base, "\xE2\x89\xA0", col, alpha, draw) + size * 0.4f; i += 2; continue; }
        char buf[8] = { c, 0 };
        float pad = 0;
        const char *t = buf;
        if (c == '*') { t = "\xC2\xB7"; pad = size * 0.12f; }
        else if (c == '-') { t = "\xE2\x88\x92"; pad = size * 0.2f; }
        else if (c == '+' || c == '=' || c == '<' || c == '>') pad = size * 0.2f;
        else if (c == ',' || c == ':') pad = size * 0.1f;
        cx += pad;
        cx += put(cv, F_UI, size, cx, base, t, col, alpha, draw);
        cx += pad + (c == ',' ? size * 0.12f : 0);
        i++;
    }
    return cx - x;
}

float typeset(Canvas *cv, const char *s, float size, float x, float base, uint32_t col, int alpha, bool draw)
{
    return run(cv, s, (int)strlen(s), size, x, base, col, alpha, draw);
}

void draw_gradient_text(Canvas *cv, int font, float size, float x, float base, const char *s, uint32_t c0, uint32_t c1)
{
    int n = (int)strlen(s);
    float pen = x;
    for (int i = 0; i < n; i++) {
        char t[2] = { s[i], 0 };
        pen += text_baseline(cv, font, size, pen, base, t, mix(c0, c1, n > 1 ? (float)i / (n - 1) : 0), 255);
    }
}
