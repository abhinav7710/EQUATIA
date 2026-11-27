#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include "app.h"

App app;
float g_scale = 1.0f;

const Theme themes[3] = {
    { "Aurora", 0x0A0F1F, 0x131B36, 0x1A2342, 0x2B3763, 0x93A1DE, 0x8592BF,
      0x0F1630, 0x1A2548, 0x0B1127, 0x15204A, 0xE8ECFF, 0x8793BD, 0x6C8CFF, 0xB26CFF, 0x28345E, 0xFF5C7A, 0x4EE0A0, true },
    { "Paper", 0xFFFFFF, 0xF6F8FC, 0xEDF0F6, 0xD5DAE6, 0x4B5263, 0x6C7488,
      0xF4F6FB, 0xFFFFFF, 0xFFFFFF, 0xEEF2FF, 0x1B2033, 0x7A8399, 0x3F63F5, 0x8A4DF0, 0xD8DDE9, 0xD93A55, 0x1FA971, false },
    { "Blueprint", 0x10407F, 0x0A2D5C, 0x1B5199, 0x2F6CB6, 0xDCEBFF, 0xA9C8F2,
      0x0B2C58, 0x143F78, 0x092648, 0x123A72, 0xF2F8FF, 0x9EBDE8, 0xFFD35C, 0x6EE7FF, 0x2F6CB6, 0xFF7A8A, 0x6FF0B8, true }
};

const uint32_t palette[10] = {
    0xFF5C7A, 0x4D8DFF, 0x2FD39A, 0xB26CFF, 0xFFA13D, 0x28D4E8, 0xFFD84D, 0xFF6EC7, 0x8DE04A, 0xC9D3FF
};

const Theme *theme_cur(void)
{
    return &themes[app.set.theme % 3];
}

uint32_t app_next_color(void)
{
    int used[10] = {0};
    for (int i = 0; i < app.nrows; i++)
        for (int k = 0; k < 10; k++) if (app.rows[i].color == palette[k]) used[k]++;
    int best = 0;
    for (int k = 1; k < 10; k++) if (used[k] < used[best]) best = k;
    return palette[best];
}

void app_toast(const char *msg)
{
    snprintf(app.toast, sizeof app.toast, "%s", msg);
    app.toast_until = app.now + 2.6;
}

double view_x(const View *v, double px, int w) { return v->cx + (px - w * 0.5) / v->sx; }
double view_y(const View *v, double py, int h) { return v->cy - (py - h * 0.5) / v->sy; }
double view_px(const View *v, double x, int w) { return w * 0.5 + (x - v->cx) * v->sx; }
double view_py(const View *v, double y, int h) { return h * 0.5 - (y - v->cy) * v->sy; }

void view_set_range(View *v, double x0, double x1, double y0, double y1, int w, int h)
{
    if (w < 1) w = 1;
    if (h < 1) h = 1;
    v->cx = 0.5 * (x0 + x1);
    v->cy = 0.5 * (y0 + y1);
    v->sx = w / (x1 - x0);
    v->sy = h / (y1 - y0);
}

void view_zoom_at(View *v, double px, double py, double fx, double fy, int w, int h)
{
    double wx = view_x(v, px, w), wy = view_y(v, py, h);
    double nsx = v->sx * fx, nsy = v->sy * fy;
    if (nsx < 1e-7 || nsx > 1e10 || nsy < 1e-7 || nsy > 1e10) return;
    v->sx = nsx;
    v->sy = nsy;
    v->cx = wx - (px - w * 0.5) / v->sx;
    v->cy = wy + (py - h * 0.5) / v->sy;
}

void view_pan(View *v, double dx, double dy)
{
    v->cx -= dx / v->sx;
    v->cy += dy / v->sy;
}

void view_home(void)
{
    app.target = app.home;
    app.animating = true;
}

bool row_is_function(const Row *r)
{
    if (!r->compiled || r->missing) return false;
    return r->p.kind == K_EXPLICIT || (r->p.kind == K_FUNC && r->p.nargs == 1);
}

bool row_is_plottable(const Row *r)
{
    if (!r->compiled || r->missing || !r->visible) return false;
    switch (r->p.kind) {
    case K_FUNC: return r->p.nargs == 1;
    case K_EXPLICIT: case K_EXPLICIT_X: case K_IMPLICIT: case K_INEQ: case K_PARAMETRIC:
    case K_POLAR: case K_POINT: case K_POINTS: return true;
    default: return false;
    }
}

bool row_restrict_ok(const Row *r)
{
    return !r->p.restrict_ || ev(r->p.restrict_) != 0.0;
}

double row_eval_y(const Row *r, double x)
{
    int slot = r->p.kind == K_FUNC ? r->p.argslot[0] : SLOT_X;
    env.v[SLOT_X] = x;
    env.v[slot] = x;
    if (!row_restrict_ok(r)) return NAN;
    return ev(r->p.a);
}

double row_eval_x(const Row *r, double y)
{
    env.v[SLOT_Y] = y;
    if (!row_restrict_ok(r)) return NAN;
    return ev(r->p.a);
}

static void collect_bounds(const Node *n, int slot, double *lo, double *hi)
{
    if (!n) return;
    if (n->op == N_AND) {
        for (int i = 0; i < n->aux; i++) collect_bounds(n->args[i], slot, lo, hi);
        return;
    }
    if (n->op != N_CMP) return;
    const Node *l = n->a, *r = n->b;
    int op = n->fn;
    bool var_left = l->op == N_VAR && l->aux == slot && !node_uses(r, slot);
    bool var_right = r->op == N_VAR && r->aux == slot && !node_uses(l, slot);
    if (!var_left && !var_right) return;
    double c = ev(var_left ? r : l);
    if (!isfinite(c)) return;
    if (var_right) {
        if (op == R_LT) op = R_GT;
        else if (op == R_GT) op = R_LT;
        else if (op == R_LE) op = R_GE;
        else if (op == R_GE) op = R_LE;
    }
    if (op == R_LT || op == R_LE) { if (c < *hi) *hi = c; }
    else if (op == R_GT || op == R_GE) { if (c > *lo) *lo = c; }
    else if (op == R_EQ) { *lo = *hi = c; }
}

void row_restrict_range(const Row *r, int slot, double *lo, double *hi)
{
    double a = -INFINITY, b = INFINITY;
    collect_bounds(r->p.restrict_, slot, &a, &b);
    if (isfinite(a)) *lo = a;
    if (isfinite(b)) *hi = b;
}

static double fn_row_y(void *ctx, double x) { return row_eval_y((const Row *)ctx, x); }
static double fn_row_x(void *ctx, double y) { return row_eval_x((const Row *)ctx, y); }

static double fn_par_x(void *ctx, double t)
{
    const Row *r = ctx;
    env.v[SLOT_T] = t;
    return ev(r->p.a);
}

static double fn_par_y(void *ctx, double t)
{
    const Row *r = ctx;
    env.v[SLOT_T] = t;
    return ev(r->p.b);
}

static double fn_pol_x(void *ctx, double th)
{
    const Row *r = ctx;
    env.v[SLOT_THETA] = env.deg ? th * 57.29577951308232 : th;
    double rr = ev(r->p.a);
    return rr * cos(th);
}

static double fn_pol_y(void *ctx, double th)
{
    const Row *r = ctx;
    env.v[SLOT_THETA] = env.deg ? th * 57.29577951308232 : th;
    double rr = ev(r->p.a);
    return rr * sin(th);
}

void row_analyze(Row *r)
{
    r->info_ok = false;
    if (!r->compiled || r->missing) return;
    double sx = env.v[SLOT_X], sy = env.v[SLOT_Y], st = env.v[SLOT_T], sth = env.v[SLOT_THETA];
    int k = r->p.kind;
    if (k == K_EXPLICIT || (k == K_FUNC && r->p.nargs == 1)) {
        analyze_function(fn_row_y, r, &r->dr);
        r->info_ok = true;
    } else if (k == K_EXPLICIT_X) {
        DomainRange d;
        analyze_function(fn_row_x, r, &d);
        snprintf(r->dr.domain, sizeof r->dr.domain, "%s", d.range);
        snprintf(r->dr.range, sizeof r->dr.range, "%s", d.domain);
        r->info_ok = true;
    } else if (k == K_PARAMETRIC) {
        double lo = -10, hi = 10;
        row_restrict_range(r, SLOT_T, &lo, &hi);
        analyze_minmax(fn_par_x, fn_par_y, r, lo, hi, r->xr, r->yr, sizeof r->xr);
        snprintf(r->dr.domain, sizeof r->dr.domain, "x \xE2\x88\x88 %s", r->xr);
        snprintf(r->dr.range, sizeof r->dr.range, "y \xE2\x88\x88 %s", r->yr);
        r->info_ok = true;
    } else if (k == K_POLAR) {
        double lo = 0, hi = 6.283185307179586 * 3;
        row_restrict_range(r, SLOT_THETA, &lo, &hi);
        if (env.deg) { lo *= 0.017453292519943295; hi *= 0.017453292519943295; }
        analyze_minmax(fn_pol_x, fn_pol_y, r, lo, hi, r->xr, r->yr, sizeof r->xr);
        snprintf(r->dr.domain, sizeof r->dr.domain, "x \xE2\x88\x88 %s", r->xr);
        snprintf(r->dr.range, sizeof r->dr.range, "y \xE2\x88\x88 %s", r->yr);
        r->info_ok = true;
    }
    env.v[SLOT_X] = sx; env.v[SLOT_Y] = sy; env.v[SLOT_T] = st; env.v[SLOT_THETA] = sth;
}

static void free_row(Row *r)
{
    parsed_free(&r->p);
    r->compiled = false;
}

static void row_defaults(Row *r)
{
    memset(r, 0, sizeof *r);
    r->visible = true;
    r->width = 2.6f;
    r->style = ST_SOLID;
    r->pmin = -10;
    r->pmax = 10;
    r->pstep = 0;
    r->pspeed = 1;
    r->pdir = 1;
    r->color = palette[0];
}

static void fix_slider_range(Row *r)
{
    double v = r->value;
    if (v < r->pmin || v > r->pmax) {
        double m = fmax(10.0, fabs(v) * 2.0);
        r->pmin = -m;
        r->pmax = m;
    }
    snprintf(r->smin, sizeof r->smin, "%.10g", r->pmin);
    snprintf(r->smax, sizeof r->smax, "%.10g", r->pmax);
}

void app_env_sync(void)
{
    for (int pass = 0; pass < 2; pass++) {
        for (int i = 0; i < app.nrows; i++) {
            Row *r = &app.rows[i];
            if (!r->compiled || r->missing) continue;
            if (r->p.kind == K_PARAM) env.v[r->p.slot] = r->value;
            else if (r->p.kind == K_COMPUTED) { r->value = ev(r->p.a); r->has_value = true; env.v[r->p.slot] = r->value; }
            else if (r->p.kind == K_VALUE && r->p.a && r->p.a->op != N_LIST) { r->value = ev(r->p.a); r->has_value = true; }
        }
    }
}

void app_compile_all(void)
{
    memset(env.defined, 0, sizeof env.defined);
    for (int i = 0; i < NSLOT; i++) { env.fn[i].defined = false; env.fn[i].body = NULL; }
    env.deg = app.set.deg;
    for (int i = 0; i < app.nrows; i++) {
        int kind, slot, nargs, args[2];
        if (expr_prescan(app.rows[i].text, &kind, &slot, &nargs, args)) {
            if (kind == K_FUNC) {
                env.fn[slot].defined = true;
                env.fn[slot].nargs = nargs;
                env.fn[slot].arg[0] = args[0];
                env.fn[slot].arg[1] = args[1];
            } else env.defined[slot] = true;
        }
    }
    for (int i = 0; i < app.nrows; i++) {
        Row *r = &app.rows[i];
        free_row(r);
        parse_row(r->text, &r->p);
        r->compiled = true;
        r->has_value = false;
        r->missing = 0;
        r->fast = 0;
        r->info_ok = false;
        int k = r->p.kind;
        if (k == K_FUNC) {
            env.fn[r->p.slot].body = r->p.a;
            env.fn[r->p.slot].arg[0] = r->p.argslot[0];
            env.fn[r->p.slot].arg[1] = r->p.nargs > 1 ? r->p.argslot[1] : -1;
        } else if (k == K_PARAM) {
            double v = ev(r->p.a);
            if (!isfinite(v)) v = 0;
            r->value = v;
            r->has_value = true;
            fix_slider_range(r);
            env.v[r->p.slot] = v;
        }
        if (k != K_ERROR && k != K_EMPTY && k != K_NOTE) {
            uint64_t reserved = BIT(SLOT_X) | BIT(SLOT_Y) | BIT(SLOT_THETA);
            if (k != K_PARAMETRIC) reserved |= 0;
            if (k == K_PARAMETRIC) reserved |= BIT(SLOT_T);
            if (k == K_POLAR) reserved |= BIT(SLOT_R);
            uint64_t defined = 0;
            for (int s = 0; s < NSLOT; s++) if (env.defined[s]) defined |= BIT(s);
            uint64_t need = r->p.used & ~reserved & ~defined;
            if (k == K_PARAM || k == K_COMPUTED) need &= ~BIT(r->p.slot);
            if (need & BIT(SLOT_R)) {
                snprintf(r->p.err, sizeof r->p.err, "r is only used in polar equations like r = 1 + cos(theta)");
                r->p.kind = K_ERROR;
            } else r->missing = need;
        }
        if (k == K_INEQ && r->p.nrel == 1) {
            const Node *l = r->p.chain[0], *rr = r->p.chain[1];
            if (l->op == N_VAR && l->aux == SLOT_Y && !node_uses(rr, SLOT_Y)) r->fast = 1;
            else if (rr->op == N_VAR && rr->aux == SLOT_Y && !node_uses(l, SLOT_Y)) r->fast = 2;
        }
        if (k == K_PARAMETRIC) { r->t0 = -10; r->t1 = 10; }
    }
    app_env_sync();
    for (int i = 0; i < app.nrows; i++) {
        Row *r = &app.rows[i];
        if (r->p.kind == K_PARAMETRIC && !r->missing) {
            r->t0 = -10; r->t1 = 10;
            row_restrict_range(r, SLOT_T, &r->t0, &r->t1);
        }
        if (r->info_on && !r->missing) row_analyze(r);
    }
    app.dirty = true;
    app.special_dirty = true;
}

int app_add_row(const char *text, int at)
{
    if (app.nrows >= MAXROWS) return -1;
    if (at < 0 || at > app.nrows) at = app.nrows;
    memmove(&app.rows[at + 1], &app.rows[at], sizeof(Row) * (size_t)(app.nrows - at));
    Row *r = &app.rows[at];
    row_defaults(r);
    snprintf(r->text, sizeof r->text, "%s", text);
    r->color = app_next_color();
    app.nrows++;
    return at;
}

void app_delete_row(int i)
{
    if (i < 0 || i >= app.nrows) return;
    free_row(&app.rows[i]);
    memmove(&app.rows[i], &app.rows[i + 1], sizeof(Row) * (size_t)(app.nrows - i - 1));
    app.nrows--;
    memset(&app.rows[app.nrows], 0, sizeof(Row));
    if (app.sel >= app.nrows) app.sel = app.nrows - 1;
}

void app_clear_rows(void)
{
    for (int i = 0; i < app.nrows; i++) free_row(&app.rows[i]);
    app.nrows = 0;
    app.sel = -1;
    app.npins = 0;
}

void app_set_text(int i, const char *text)
{
    if (i < 0 || i >= app.nrows) return;
    snprintf(app.rows[i].text, sizeof app.rows[i].text, "%s", text);
}

int app_add_slider_for(int row_index, uint64_t missing)
{
    int count = 0;
    int at = row_index + 1;
    for (int s = 0; s < NSLOT; s++) {
        if (!(missing & BIT(s))) continue;
        char t[32];
        snprintf(t, sizeof t, "%c=1", letter_of_slot(s));
        int idx = app_add_row(t, at);
        if (idx >= 0) { at++; count++; }
    }
    return count;
}

void app_commit_row(int i)
{
    if (i < 0 || i >= app.nrows) return;
    app_compile_all();
    Row *r = &app.rows[i];
    if (r->missing) {
        app_add_slider_for(i, r->missing);
        app_compile_all();
    }
}

int app_tool_row(void)
{
    if (app.sel >= 0 && app.sel < app.nrows && row_is_function(&app.rows[app.sel])) return app.sel;
    for (int i = 0; i < app.nrows; i++) if (row_is_plottable(&app.rows[i]) && row_is_function(&app.rows[i])) return i;
    return -1;
}

void app_set_deg(bool deg)
{
    app.set.deg = deg;
    env.deg = deg;
    app_compile_all();
}

static char *serialize(void)
{
    size_t cap = 4096;
    char *buf = malloc(cap);
    size_t n = 0;
#define APPENDF(...) do { \
        char tmp_[1024]; \
        int l_ = snprintf(tmp_, sizeof tmp_, __VA_ARGS__); \
        if (l_ < 0) l_ = 0; \
        if (l_ > 1023) l_ = 1023; \
        while (n + (size_t)l_ + 1 > cap) { cap *= 2; buf = realloc(buf, cap); } \
        memcpy(buf + n, tmp_, (size_t)l_); n += (size_t)l_; buf[n] = 0; \
    } while (0)
    APPENDF("EQUATIA 1\n");
    APPENDF("view %.17g %.17g %.17g %.17g\n", app.target.cx, app.target.cy, app.target.sx, app.target.sy);
    APPENDF("set %d %d %d %d %d %d %d %d %d %d %d\n", app.set.grid, app.set.minor, app.set.numbers, app.set.axes, app.set.deg,
            app.set.polar, app.set.lock, app.set.glow, app.set.special, app.set.pi_ticks, app.set.theme);
    for (int i = 0; i < app.nrows; i++) {
        const Row *r = &app.rows[i];
        APPENDF("row %d %d %.2f %06X %d %.10g %.10g %.10g|%s\n", r->visible, r->style, r->width, r->color, r->lines, r->pmin, r->pmax, r->pstep, r->text);
    }
    for (int i = 0; i < app.npins; i++) APPENDF("pin %.17g %.17g\n", app.pins[i].x, app.pins[i].y);
#undef APPENDF
    return buf;
}

static void restore(const char *data)
{
    app_clear_rows();
    const char *p = data;
    char line[700];
    while (*p) {
        int n = 0;
        while (*p && *p != '\n' && n < 699) line[n++] = *p++;
        line[n] = 0;
        if (*p == '\n') p++;
        if (strncmp(line, "view ", 5) == 0) {
            View v;
            if (sscanf(line + 5, "%lf %lf %lf %lf", &v.cx, &v.cy, &v.sx, &v.sy) == 4 && v.sx > 0 && v.sy > 0) { app.view = v; app.target = v; }
        } else if (strncmp(line, "set ", 4) == 0) {
            int a[11];
            if (sscanf(line + 4, "%d %d %d %d %d %d %d %d %d %d %d", &a[0], &a[1], &a[2], &a[3], &a[4], &a[5], &a[6], &a[7], &a[8], &a[9], &a[10]) == 11) {
                app.set.grid = a[0]; app.set.minor = a[1]; app.set.numbers = a[2]; app.set.axes = a[3]; app.set.deg = a[4];
                app.set.polar = a[5]; app.set.lock = a[6]; app.set.glow = a[7]; app.set.special = a[8]; app.set.pi_ticks = a[9];
                app.set.theme = a[10] % 3;
            }
        } else if (strncmp(line, "row ", 4) == 0) {
            char *bar = strchr(line, '|');
            if (!bar) continue;
            *bar = 0;
            int vis, style, lines;
            float width;
            unsigned color;
            double pmin, pmax, pstep;
            int got = sscanf(line + 4, "%d %d %f %x %d %lf %lf %lf", &vis, &style, &width, &color, &lines, &pmin, &pmax, &pstep);
            int idx = app_add_row(bar + 1, -1);
            if (idx < 0) break;
            Row *r = &app.rows[idx];
            if (got >= 5) { r->visible = vis; r->style = style; r->width = width; r->color = color; r->lines = lines; }
            if (got == 8) { r->pmin = pmin; r->pmax = pmax; r->pstep = pstep; }
        } else if (strncmp(line, "pin ", 4) == 0 && app.npins < MAXPINS) {
            sscanf(line + 4, "%lf %lf", &app.pins[app.npins].x, &app.pins[app.npins].y);
            app.npins++;
        }
    }
    app_compile_all();
}

bool app_save(const char *path)
{
    char *s = serialize();
    FILE *f = fopen(path, "wb");
    if (!f) { free(s); return false; }
    fputs(s, f);
    fclose(f);
    free(s);
    return true;
}

bool app_load(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz <= 0 || sz > 4000000) { fclose(f); return false; }
    char *buf = malloc((size_t)sz + 1);
    size_t got = fread(buf, 1, (size_t)sz, f);
    buf[got] = 0;
    fclose(f);
    if (strncmp(buf, "EQUATIA", 7) != 0) { free(buf); return false; }
    restore(buf);
    free(buf);
    return true;
}

void app_undo_push(void)
{
    char *s = serialize();
    if (app.nundo > 0 && app.undo_pos >= 0 && app.undo_pos < app.nundo && strcmp(app.undo[app.undo_pos], s) == 0) {
        free(s);
        return;
    }
    for (int i = app.undo_pos + 1; i < app.nundo; i++) free(app.undo[i]);
    app.nundo = app.undo_pos + 1;
    if (app.nundo >= 100) {
        free(app.undo[0]);
        memmove(app.undo, app.undo + 1, sizeof(char *) * (size_t)(app.nundo - 1));
        app.nundo--;
    }
    app.undo = realloc(app.undo, sizeof(char *) * (size_t)(app.nundo + 1));
    app.undo[app.nundo++] = s;
    app.undo_pos = app.nundo - 1;
}

static void apply_snapshot(int pos)
{
    View keep = app.target;
    View cur = app.view;
    int sel = app.sel;
    restore(app.undo[pos]);
    app.target = keep;
    app.view = cur;
    app.sel = sel < app.nrows ? sel : app.nrows - 1;
}

void app_undo(void)
{
    if (app.undo_pos <= 0) { app_toast("Nothing to undo"); return; }
    app.undo_pos--;
    apply_snapshot(app.undo_pos);
}

void app_redo(void)
{
    if (app.undo_pos + 1 >= app.nundo) { app_toast("Nothing to redo"); return; }
    app.undo_pos++;
    apply_snapshot(app.undo_pos);
}

void app_load_preset(int idx, bool append)
{
    if (idx < 0 || idx >= npresets) return;
    const Preset *p = &presets[idx];
    if (!append) app_clear_rows();
    for (int i = 0; i < 14 && p->rows[i]; i++) {
        char text[512];
        snprintf(text, sizeof text, "%s", p->rows[i]);
        double pmin = 0, pmax = 0, pstep = 0;
        bool has_range = false;
        char *at = strstr(text, " @");
        if (at) {
            has_range = sscanf(at + 2, "%lf %lf %lf", &pmin, &pmax, &pstep) >= 2;
            *at = 0;
        }
        int idxr = app_add_row(text, -1);
        if (idxr < 0) break;
        if (has_range) {
            app.rows[idxr].pmin = pmin;
            app.rows[idxr].pmax = pmax;
            app.rows[idxr].pstep = pstep;
        }
    }
    app_compile_all();
    if (!append) {
        View v;
        view_set_range(&v, p->view[0], p->view[1], p->view[2], p->view[3], 1000, 700);
        app.target = app.view = v;
    }
    app.sel = -1;
    app_undo_push();
}

void app_update(double dt, double now)
{
    app.now = now;
    if (app.animating) {
        double k = 1.0 - exp(-dt * 14.0);
        View *v = &app.view, *t = &app.target;
        v->cx += (t->cx - v->cx) * k;
        v->cy += (t->cy - v->cy) * k;
        v->sx = exp(log(v->sx) + (log(t->sx) - log(v->sx)) * k);
        v->sy = exp(log(v->sy) + (log(t->sy) - log(v->sy)) * k);
        double dpx = fabs(t->cx - v->cx) * t->sx, dpy = fabs(t->cy - v->cy) * t->sy;
        if (dpx < 0.05 && dpy < 0.05 && fabs(log(t->sx / v->sx)) < 2e-4 && fabs(log(t->sy / v->sy)) < 2e-4) {
            *v = *t;
            app.animating = false;
        }
        app.dirty = true;
        app.special_dirty = true;
    }
    bool moved = false;
    for (int i = 0; i < app.nrows; i++) {
        Row *r = &app.rows[i];
        if (!r->playing || !r->compiled || r->p.kind != K_PARAM) continue;
        double range = r->pmax - r->pmin;
        double v = r->value + r->pdir * r->pspeed * range / 8.0 * dt;
        if (v > r->pmax) { v = r->pmax; r->pdir = -1; }
        if (v < r->pmin) { v = r->pmin; r->pdir = 1; }
        if (r->pstep > 0) v = r->pmin + round((v - r->pmin) / r->pstep) * r->pstep;
        r->value = v;
        snprintf(r->text, sizeof r->text, "%c=%.10g", letter_of_slot(r->p.slot), v);
        moved = true;
    }
    if (moved) {
        app_env_sync();
        app.dirty = true;
        app.special_dirty = true;
    }
    if (app.splash) {
        app.splash_t += dt;
        if (app.splash_t > 1.9) app.splash = false;
    }
}

void app_init(void)
{
    memset(&app, 0, sizeof app);
    app.rows = calloc(MAXROWS + 1, sizeof(Row));
    app.set.grid = true;
    app.set.minor = true;
    app.set.numbers = true;
    app.set.axes = true;
    app.set.glow = true;
    app.set.special = true;
    app.set.hover = true;
    app.set.theme = 0;
    app.set.ui_scale = 1.0f;
    app.set.line_w = 1.0f;
    app.sidebar_w = 390;
    app.sidebar_open = true;
    app.sel = -1;
    app.undo_pos = -1;
    app.splash = false;
    view_set_range(&app.view, -10, 10, -7, 7, 1000, 700);
    app.target = app.home = app.view;
    app.tools.tan_x = 1.0;
    app.tools.int_a = 0;
    app.tools.int_b = 3;
    app.tools.int_n = 10;
    app.tools.tab_x0 = -5;
    app.tools.tab_dx = 1;
    app.tools.tab_n = 11;
    snprintf(app.tools.tan_buf, sizeof app.tools.tan_buf, "1");
    snprintf(app.tools.a_buf, sizeof app.tools.a_buf, "0");
    snprintf(app.tools.b_buf, sizeof app.tools.b_buf, "3");
    snprintf(app.tools.n_buf, sizeof app.tools.n_buf, "10");
    snprintf(app.tools.tab_x0_buf, sizeof app.tools.tab_x0_buf, "-5");
    snprintf(app.tools.tab_dx_buf, sizeof app.tools.tab_dx_buf, "1");
    app.tools.reg_row = -1;
    console_welcome();
}

void app_shutdown(void)
{
    app_clear_rows();
    free(app.rows);
    for (int i = 0; i < app.nundo; i++) free(app.undo[i]);
    free(app.undo);
}
