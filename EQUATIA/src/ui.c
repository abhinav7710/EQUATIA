#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "ui.h"

UI ui;

static char internal_clip[512];

bool ui_hover(Rect r)
{
    if (ui.blocked) return false;
    int x = ui.in.mx, y = ui.in.my;
    return rect_has(r, x, y) && rect_has(ui.cv->clip, x, y);
}

void ui_init(void)
{
    memset(&ui, 0, sizeof ui);
    ui.style_row = -1;
    ui.hover_row = -1;
    ui.tools_sel_cache = -2;
    ui.dragging_slider = -1;
    ui.last_interact = -10;
}

void ui_focus(int id)
{
    if (ui.focus != id) {
        ui.focus = id;
        ui.fscroll = 0;
        ui.blink0 = app.now;
    }
}

void ui_unfocus(void)
{
    ui.focus = 0;
    ui.fbuf = NULL;
}

void ui_text_label(Rect r, const char *s, int font, float size, uint32_t col, int align)
{
    float w = text_width(font, size, s);
    float x = r.x;
    if (align == 1) x = r.x + (r.w - w) * 0.5f;
    else if (align == 2) x = r.x + r.w - w;
    text_mid(ui.cv, font, size, x, r.y + r.h * 0.5f, s, col, 255);
}

void ui_icon_button_bg(Rect r, bool hot, bool active, uint32_t accent)
{
    const Theme *t = theme_cur();
    Canvas *cv = ui.cv;
    float rad = PF(9);
    if (active) {
        cv_rrect(cv, (float)r.x, (float)r.y, (float)r.w, (float)r.h, rad, accent, 255);
    } else {
        cv_rrect(cv, (float)r.x, (float)r.y, (float)r.w, (float)r.h, rad, hot ? t->panel_hi : t->panel, hot ? 255 : 180);
        cv_rrect_stroke(cv, (float)r.x, (float)r.y, (float)r.w, (float)r.h, rad, 1.0f, hot ? t->accent : t->border, hot ? 200 : 255);
    }
}

bool ui_button(int id, Rect r, const char *label, int font, float size, int kind)
{
    const Theme *t = theme_cur();
    Canvas *cv = ui.cv;
    bool hot = ui_hover(r);
    if (hot) ui.cursor_kind = CUR_HAND;
    if (hot && ui.in.pressed) ui.press_id = id;
    bool clicked = false;
    if (ui.in.released && ui.press_id == id) {
        clicked = hot;
        ui.press_id = 0;
    }
    uint32_t fg = t->text;
    if (kind == 2) {
        if (hot) cv_rrect(cv, (float)r.x, (float)r.y, (float)r.w, (float)r.h, PF(8), t->panel_hi, 255);
        fg = hot ? t->text : t->dim;
    } else if (kind == 1) {
        cv_rrect_grad(cv, (float)r.x, (float)r.y, (float)r.w, (float)r.h, PF(9), hot ? shade(t->accent, 1.12f) : t->accent, hot ? shade(t->accent2, 1.12f) : t->accent2, 255);
        fg = 0xFFFFFF;
    } else if (kind == 3) {
        cv_rrect(cv, (float)r.x, (float)r.y, (float)r.w, (float)r.h, PF(9), mix(t->panel_hi, t->accent, 0.35f), 255);
        cv_rrect_stroke(cv, (float)r.x, (float)r.y, (float)r.w, (float)r.h, PF(9), 1.2f, t->accent, 255);
        fg = t->text;
    } else {
        ui_icon_button_bg(r, hot, false, t->accent);
    }
    text_center(cv, font, size, r, label, fg, 255);
    return clicked;
}

static int sel_lo(void) { return ui.cur < ui.anc ? ui.cur : ui.anc; }
static int sel_hi(void) { return ui.cur < ui.anc ? ui.anc : ui.cur; }

static void delete_selection(char *buf)
{
    int lo = sel_lo(), hi = sel_hi();
    if (lo == hi) return;
    memmove(buf + lo, buf + hi, strlen(buf + hi) + 1);
    ui.cur = ui.anc = lo;
}

static void insert_str(char *buf, int cap, const char *s)
{
    delete_selection(buf);
    int n = (int)strlen(buf), l = (int)strlen(s);
    if (n + l >= cap) l = cap - 1 - n;
    if (l <= 0) return;
    memmove(buf + ui.cur + l, buf + ui.cur, (size_t)(n - ui.cur + 1));
    memcpy(buf + ui.cur, s, (size_t)l);
    ui.cur += l;
    ui.anc = ui.cur;
    ui.field_changed = true;
}

void ui_insert_text(const char *s)
{
    if (!ui.fbuf) return;
    char norm[128];
    expr_normalize(s, norm, sizeof norm);
    int n = (int)strlen(norm);
    if (n == 2 && strcmp(norm, "()") == 0) {
        insert_str(ui.fbuf, ui.fcap, "()");
        ui.cur--;
        ui.anc = ui.cur;
        return;
    }
    insert_str(ui.fbuf, ui.fcap, norm);
    int len = n;
    if (len > 0 && norm[len - 1] == '(' && ui.focus >= 1000) {
        insert_str(ui.fbuf, ui.fcap, ")");
        ui.cur--;
        ui.anc = ui.cur;
    }
    ui.field_changed = true;
}

static int word_left(const char *b, int i)
{
    while (i > 0 && b[i - 1] == ' ') i--;
    while (i > 0 && b[i - 1] != ' ' && b[i - 1] != '(' && b[i - 1] != ')' && b[i - 1] != '+' && b[i - 1] != '-' && b[i - 1] != '*' && b[i - 1] != '/') i--;
    return i;
}

static int word_right(const char *b, int i)
{
    int n = (int)strlen(b);
    while (i < n && b[i] == ' ') i++;
    while (i < n && b[i] != ' ' && b[i] != '(' && b[i] != ')' && b[i] != '+' && b[i] != '-' && b[i] != '*' && b[i] != '/') i++;
    return i;
}

static void clip_copy(const char *buf)
{
    int lo = sel_lo(), hi = sel_hi();
    if (lo == hi) return;
    int n = hi - lo > 500 ? 500 : hi - lo;
    memcpy(internal_clip, buf + lo, (size_t)n);
    internal_clip[n] = 0;
    plat_clipboard_set(internal_clip);
}

static void process_keys(char *buf, int cap, int id, bool autoclose)
{
    Input *in = &ui.in;
    for (int k = 0; k < in->nkeys; k++) {
        int key = in->keys[k], mods = in->kmods[k];
        bool shift = mods & MOD_SHIFT, ctrl = mods & MOD_CTRL;
        int n = (int)strlen(buf);
        ui.blink0 = app.now;
        switch (key) {
        case KEY_LEFT:
            if (!shift && ui.cur != ui.anc) ui.cur = sel_lo();
            else ui.cur = ctrl ? word_left(buf, ui.cur) : (ui.cur > 0 ? ui.cur - 1 : 0);
            if (!shift) ui.anc = ui.cur;
            break;
        case KEY_RIGHT:
            if (!shift && ui.cur != ui.anc) ui.cur = sel_hi();
            else ui.cur = ctrl ? word_right(buf, ui.cur) : (ui.cur < n ? ui.cur + 1 : n);
            if (!shift) ui.anc = ui.cur;
            break;
        case KEY_HOME: ui.cur = 0; if (!shift) ui.anc = 0; break;
        case KEY_END: ui.cur = n; if (!shift) ui.anc = n; break;
        case KEY_BACKSPACE:
            if (ui.cur != ui.anc) { delete_selection(buf); ui.field_changed = true; }
            else if (ui.cur > 0) {
                int del = 1;
                if (autoclose && ui.cur < n && buf[ui.cur - 1] == '(' && buf[ui.cur] == ')') {
                    memmove(buf + ui.cur, buf + ui.cur + 1, (size_t)(n - ui.cur));
                }
                memmove(buf + ui.cur - del, buf + ui.cur, (size_t)(strlen(buf + ui.cur) + 1));
                ui.cur -= del;
                ui.anc = ui.cur;
                ui.field_changed = true;
            }
            break;
        case KEY_DELETE:
            if (ui.cur != ui.anc) { delete_selection(buf); ui.field_changed = true; }
            else if (ui.cur < n) { memmove(buf + ui.cur, buf + ui.cur + 1, (size_t)(n - ui.cur)); ui.field_changed = true; }
            break;
        case KEY_ENTER: ui.enter_id = id; break;
        case KEY_ESC: ui.focus = 0; ui.fbuf = NULL; return;
        case KEY_TAB: ui.nav = shift ? -1 : 1; break;
        case KEY_UP: ui.nav = -1; break;
        case KEY_DOWN: ui.nav = 1; break;
        case 'a': case 'A':
            if (ctrl) { ui.anc = 0; ui.cur = n; }
            break;
        case 'c': case 'C': if (ctrl) clip_copy(buf); break;
        case 'x': case 'X': if (ctrl) { clip_copy(buf); delete_selection(buf); ui.field_changed = true; } break;
        case 'v': case 'V':
            if (ctrl) {
                char tmp[512];
                if (!plat_clipboard_get(tmp, sizeof tmp)) snprintf(tmp, sizeof tmp, "%s", internal_clip);
                char clean[512];
                int m = 0;
                for (char *p = tmp; *p && m < 500; p++) if (*p != '\n' && *p != '\r') clean[m++] = *p;
                clean[m] = 0;
                char norm[512];
                expr_normalize(clean, norm, sizeof norm);
                insert_str(buf, cap, norm);
            }
            break;
        default: break;
        }
    }
    const char *tp = in->text;
    while (*tp) {
        char one[8];
        int l = 1;
        unsigned char c = (unsigned char)*tp;
        if (c >= 0xF0) l = 4; else if (c >= 0xE0) l = 3; else if (c >= 0xC0) l = 2;
        memcpy(one, tp, (size_t)l);
        one[l] = 0;
        tp += l;
        if (l == 1 && c < 32) continue;
        char norm[16];
        expr_normalize(one, norm, sizeof norm);
        if (!strcmp(norm, "?") && l > 1) continue;
        int n = (int)strlen(buf);
        if (autoclose && norm[0] == ')' && norm[1] == 0 && ui.cur < n && buf[ui.cur] == ')' && ui.cur == ui.anc) { ui.cur++; ui.anc = ui.cur; continue; }
        insert_str(buf, cap, norm);
        if (autoclose && norm[0] == '(' && norm[1] == 0) {
            insert_str(buf, cap, ")");
            ui.cur--;
            ui.anc = ui.cur;
        }
        ui.blink0 = app.now;
    }
}

static int index_at(const char *buf, int font, float size, float x)
{
    int n = (int)strlen(buf);
    float acc = 0;
    for (int i = 0; i < n; i++) {
        char t[2] = { buf[i], 0 };
        float w = text_width(font, size, t);
        if (x < acc + w * 0.5f) return i;
        acc += w;
    }
    return n;
}

bool ui_field(int id, Rect r, char *buf, int cap, const char *hint, int flags)
{
    const Theme *t = theme_cur();
    Canvas *cv = ui.cv;
    bool focused = ui.focus == id;
    bool hot = ui_hover(r);
    if (hot) ui.cursor_kind = CUR_IBEAM;
    float fs = (flags & FIELD_SMALL) ? PF(13) : PF(15);
    int font = F_MONO;
    float padx = PF(10);
    bool changed = false;
    if (hot && ui.in.pressed) {
        if (!focused) { ui_focus(id); focused = true; ui.cur = ui.anc = (int)strlen(buf); }
        ui.fbuf = buf;
        ui.fcap = cap;
        ui.press_id = id;
        int idx = index_at(buf, font, fs, ui.in.mx - r.x - padx + ui.fscroll);
        ui.cur = idx;
        if (!(ui.in.mods & MOD_SHIFT)) ui.anc = idx;
        if (ui.in.dbl) { ui.anc = 0; ui.cur = (int)strlen(buf); }
        ui.blink0 = app.now;
    }
    if (focused) {
        ui.fbuf = buf;
        ui.fcap = cap;
        if (ui.press_id == id && ui.in.down && !ui.in.pressed) {
            ui.cur = index_at(buf, font, fs, ui.in.mx - r.x - padx + ui.fscroll);
        }
        if (ui.in.released && ui.press_id == id) ui.press_id = 0;
        int len = (int)strlen(buf);
        if (ui.cur > len) ui.cur = len;
        if (ui.anc > len) ui.anc = len;
        ui.field_changed = false;
        process_keys(buf, cap, id, !(flags & FIELD_SMALL) || id >= 1000);
        changed = ui.field_changed;
    }
    float rad = PF(9);
    cv_rrect(cv, (float)r.x, (float)r.y, (float)r.w, (float)r.h, rad, focused ? t->field_focus : t->field, 255);
    cv_rrect_stroke(cv, (float)r.x, (float)r.y, (float)r.w, (float)r.h, rad, focused ? 1.6f : 1.0f, focused ? t->accent : t->border, 255);
    Rect inner = R(r.x + PX(4), r.y, r.w - PX(8), r.h);
    Rect oldclip = cv->clip;
    cv_set_clip(cv, rect_isect(inner, oldclip));
    if (focused) {
        float cx = text_width(font, fs, "") ;
        char save = buf[ui.cur];
        buf[ui.cur] = 0;
        cx = text_width(font, fs, buf);
        buf[ui.cur] = save;
        float avail = r.w - padx * 2;
        if (cx - ui.fscroll > avail - PF(6)) ui.fscroll = cx - avail + PF(6);
        if (cx - ui.fscroll < 0) ui.fscroll = cx;
        if (ui.fscroll < 0) ui.fscroll = 0;
        float tx = r.x + padx - ui.fscroll;
        if (ui.cur != ui.anc) {
            int lo = sel_lo(), hi = sel_hi();
            char s1 = buf[lo];
            buf[lo] = 0;
            float x0 = text_width(font, fs, buf);
            buf[lo] = s1;
            char s2 = buf[hi];
            buf[hi] = 0;
            float x1 = text_width(font, fs, buf);
            buf[hi] = s2;
            cv_fill(cv, R((int)(tx + x0), r.y + PX(6), (int)(x1 - x0), r.h - PX(12)), t->accent, 90);
        }
        text_mid(cv, font, fs, tx, r.y + r.h * 0.5f, buf, t->text, 255);
        if (fmod(app.now - ui.blink0, 1.0) < 0.62) cv_fill(cv, R((int)(tx + cx), r.y + PX(7), PX(2) < 2 ? 2 : PX(2), r.h - PX(14)), t->accent, 255);
    } else if (buf[0] == 0 && hint) {
        text_mid(cv, F_UI, fs * 0.92f, r.x + padx, r.y + r.h * 0.5f, hint, t->dim, 200);
    } else if (flags & FIELD_MATH) {
        float base = r.y + r.h * 0.5f + fs * 0.36f;
        typeset(cv, buf, fs * 1.02f, r.x + padx, base, t->text, 255, true);
    } else {
        text_mid(cv, font, fs, r.x + padx, r.y + r.h * 0.5f, buf, t->text, 255);
    }
    cv->clip = oldclip;
    return changed;
}

bool modal_open(void)
{
    return app.gallery || app.help;
}

static bool top_btn(int id, int *x, int y, int w, const char *label, int kind)
{
    Rect r = R(*x, y, w, PX(36));
    *x += w + PX(6);
    return ui_button(id, r, label, F_BOLD, PF(15), kind);
}

void ui_export_png(void)
{
    Canvas c;
    cv_init(&c, ui.graph.w, ui.graph.h);
    plot_render(&c, &app.view, false, true);
    time_t tt = time(NULL);
    struct tm *lt = localtime(&tt);
    char name[200];
    strftime(name, sizeof name, "equatia_%Y%m%d_%H%M%S.png", lt);
    bool ok = png_save(name, c.px, c.w, c.h);
    cv_free(&c);
    char msg[240];
    snprintf(msg, sizeof msg, ok ? "Saved %s" : "Could not write %s", name);
    app_toast(msg);
    snprintf(app.export_name, sizeof app.export_name, "%s", name);
}

void ui_fit_view(void)
{
    double ymin = INFINITY, ymax = -INFINITY, xmin = INFINITY, xmax = -INFINITY;
    for (int i = 0; i < app.nrows; i++) {
        const Row *r = &app.rows[i];
        if (!row_is_plottable(r)) continue;
        if (r->p.kind == K_POINT) {
            double x = ev(r->p.a), y = ev(r->p.b);
            if (isfinite(x) && isfinite(y)) { xmin = fmin(xmin, x); xmax = fmax(xmax, x); ymin = fmin(ymin, y); ymax = fmax(ymax, y); }
        } else if (r->p.kind == K_POINTS) {
            for (int k = 0; k < r->p.a->aux; k++) {
                double x = ev(r->p.a->args[k]->args[0]), y = ev(r->p.a->args[k]->args[1]);
                if (isfinite(x) && isfinite(y)) { xmin = fmin(xmin, x); xmax = fmax(xmax, x); ymin = fmin(ymin, y); ymax = fmax(ymax, y); }
            }
        }
    }
    if (xmin > xmax) { app.target = app.home; app.animating = true; return; }
    double dx = (xmax - xmin) * 0.15 + 1e-9, dy = (ymax - ymin) * 0.15 + 1e-9;
    if (xmax - xmin < 1e-9) dx = 1;
    if (ymax - ymin < 1e-9) dy = 1;
    view_set_range(&app.target, xmin - dx, xmax + dx, ymin - dy, ymax + dy, ui.graph.w, ui.graph.h);
    app.animating = true;
}

static void draw_logo(int x, int y, int sz)
{
    const Theme *t = theme_cur();
    Canvas *cv = ui.cv;
    cv_rrect_grad(cv, (float)x, (float)y, (float)sz, (float)sz, sz * 0.28f, t->accent, t->accent2, 255);
    float prev_x = 0, prev_y = 0;
    for (int i = 0; i <= 24; i++) {
        float u = (float)i / 24.0f;
        float px = x + sz * 0.18f + u * sz * 0.64f;
        float py = y + sz * 0.5f - sinf(u * 6.2832f) * sz * 0.22f;
        if (i) cv_line(cv, prev_x, prev_y, px, py, sz * 0.085f, 0xFFFFFF, 255);
        prev_x = px; prev_y = py;
    }
}

static void topbar(void)
{
    const Theme *t = theme_cur();
    Canvas *cv = ui.cv;
    Rect tb = ui.top;
    cv_vgrad(cv, tb, mix(t->panel, t->bg_top, 0.3f), t->panel);
    cv_fill(cv, R(tb.x, tb.y + tb.h - 1, tb.w, 1), t->border, 255);
    int x = PX(12);
    int by = tb.y + (tb.h - PX(36)) / 2;
    if (top_btn(10, &x, by, PX(38), "\xE2\x98\xB0", app.sidebar_open ? 3 : 0)) app.sidebar_open = !app.sidebar_open, app.dirty = true;
    draw_logo(x, by + PX(2), PX(32));
    x += PX(42);
    draw_gradient_text(cv, F_TITLE, PF(22), (float)x, tb.y + tb.h * 0.5f + PF(7.5f), "EQUATIA", t->accent, t->accent2);
    float tw = text_width(F_TITLE, PF(22), "EQUATIA");
    text_mid(cv, F_UI, PF(11.5f), x + tw + PF(12), tb.y + tb.h * 0.5f + PF(1), "graphing calculator written in C", t->dim, 255);
    int rx = tb.w - PX(12);
    int widths[] = { 38, 38, 38, 38, 38, 38, 38, 38, 56, 52 };
    int total = 0;
    for (size_t i = 0; i < sizeof widths / sizeof widths[0]; i++) total += PX(widths[i]) + PX(6);
    x = rx - total + PX(6);
    if (x < PX(520)) x = PX(520);
    if (top_btn(20, &x, by, PX(38), "\xE2\x86\xB6", 0)) { app_undo(); }
    if (top_btn(21, &x, by, PX(38), "\xE2\x86\xB7", 0)) { app_redo(); }
    if (top_btn(22, &x, by, PX(38), "\xE2\x8C\x82", 0)) view_home();
    if (top_btn(23, &x, by, PX(38), "\xE2\x9C\xA6", app.gallery ? 3 : 0)) app.gallery = !app.gallery, app.help = false;
    if (top_btn(24, &x, by, PX(38), "\xE2\x8C\xA8", app.keypad ? 3 : 0)) app.keypad = !app.keypad;
    if (top_btn(25, &x, by, PX(38), "\xE2\x9A\x99", app.settings ? 3 : 0)) app.settings = !app.settings;
    if (top_btn(26, &x, by, PX(38), "?", app.help ? 3 : 0)) app.help = !app.help, app.gallery = false;
    if (top_btn(27, &x, by, PX(38), t->dark ? "\xE2\x98\x80" : "\xE2\x98\xBE", 0)) { app.set.theme = (app.set.theme + 1) % 3; app.dirty = true; text_cache_flush(); }
    if (top_btn(28, &x, by, PX(56), app.set.deg ? "DEG" : "RAD", 0)) { app_set_deg(!app.set.deg); }
    if (top_btn(29, &x, by, PX(52), "PNG", 1)) ui_export_png();
}

static void zoom_buttons(void)
{
    const Theme *t = theme_cur();
    Canvas *cv = ui.cv;
    Rect g = ui.graph;
    int d = PX(46), gap = PX(10);
    int x = g.x + g.w - d - PX(18), y = g.y + PX(16);
    const char *labels[4] = { "+", "\xE2\x88\x92", "\xE2\x8C\x82", "1:1" };
    for (int i = 0; i < 4; i++) {
        Rect r = R(x, y + i * (d + gap), d, d);
        ui.zoom_rects[i] = r;
        bool hot = ui_hover(r);
        cv_shadow(cv, (float)r.x, (float)r.y + PF(3), (float)r.w, (float)r.h, d * 0.5f, PF(14), 120);
        bool active = i == 3 && app.set.lock;
        cv_rrect(cv, (float)r.x, (float)r.y, (float)r.w, (float)r.h, d * 0.5f, active ? t->accent : (hot ? t->panel_hi : t->panel), 245);
        cv_rrect_stroke(cv, (float)r.x, (float)r.y, (float)r.w, (float)r.h, d * 0.5f, 1.2f, hot ? t->accent : t->border, 255);
        float sz = i == 3 ? PF(14) : PF(24);
        text_center(cv, i == 3 ? F_BOLD : F_UI, sz, r, labels[i], active ? 0xFFFFFF : t->text, 255);
        if (hot) ui.cursor_kind = CUR_HAND;
        if (hot && ui.in.pressed) ui.press_id = 500 + i;
        if (ui.in.released && ui.press_id == 500 + i) {
            ui.press_id = 0;
            if (hot) {
                double cx = ui.graph.w * 0.5, cy = ui.graph.h * 0.5;
                if (i == 0) { view_zoom_at(&app.target, cx, cy, 1.4, 1.4, g.w, g.h); app.animating = true; }
                else if (i == 1) { view_zoom_at(&app.target, cx, cy, 1 / 1.4, 1 / 1.4, g.w, g.h); app.animating = true; }
                else if (i == 2) view_home();
                else {
                    app.set.lock = !app.set.lock;
                    if (app.set.lock) { app.target.sy = app.target.sx; app.animating = true; }
                }
            }
        }
    }
}

static void status_chip(void)
{
    const Theme *t = theme_cur();
    Canvas *cv = ui.cv;
    Rect g = ui.graph;
    char buf[160];
    Input *in = &ui.in;
    int lx = in->mx - g.x, ly = in->my - g.y;
    char a[40], b[40];
    if (rect_has(g, in->mx, in->my)) {
        fmt_sig(view_x(&app.view, lx, g.w), 6, a, sizeof a);
        fmt_sig(view_y(&app.view, ly, g.h), 6, b, sizeof b);
        snprintf(buf, sizeof buf, "x %s    y %s", a, b);
    } else snprintf(buf, sizeof buf, "x \xE2\x80\x94    y \xE2\x80\x94");
    char z[60];
    fmt_sig(app.view.sx, 4, z, sizeof z);
    char sc[100];
    snprintf(sc, sizeof sc, "%s px/unit", z);
    float w1 = text_width(F_MONO, PF(12.5f), buf), w2 = text_width(F_UI, PF(11.5f), sc);
    float cw = w1 + w2 + PF(40), ch = PF(28);
    float x = g.x + PF(14), y = g.y + g.h - ch - PF(14);
    cv_rrect(cv, x, y, cw, ch, PF(9), t->panel, 235);
    cv_rrect_stroke(cv, x, y, cw, ch, PF(9), 1, t->border, 255);
    text_mid(cv, F_MONO, PF(12.5f), x + PF(12), y + ch * 0.5f, buf, t->text, 255);
    text_mid(cv, F_UI, PF(11.5f), x + PF(12) + w1 + PF(16), y + ch * 0.5f, sc, t->dim, 255);
}

static void toast_draw(void)
{
    if (app.now > app.toast_until || !app.toast[0]) return;
    const Theme *t = theme_cur();
    Canvas *cv = ui.cv;
    float w = text_width(F_BOLD, PF(14), app.toast) + PF(40), h = PF(40);
    float x = ui.graph.x + (ui.graph.w - w) * 0.5f, y = ui.graph.y + ui.graph.h - h - PF(60);
    double left = app.toast_until - app.now;
    int a = left < 0.4 ? (int)(255 * left / 0.4) : 255;
    cv_shadow(cv, x, y + PF(4), w, h, PF(14), PF(18), a / 2);
    cv_rrect(cv, x, y, w, h, PF(14), t->panel_hi, a);
    cv_rrect_stroke(cv, x, y, w, h, PF(14), 1.2f, t->accent, a);
    text_mid(cv, F_BOLD, PF(14), x + PF(20), y + h * 0.5f, app.toast, t->text, a);
}

static void hover_draw(void)
{
    if (!ui.hover_valid) return;
    const Theme *t = theme_cur();
    Canvas *cv = ui.cv;
    Rect g = ui.graph;
    double px = view_px(&app.view, ui.hover_x, g.w) + g.x, py = view_py(&app.view, ui.hover_y, g.h) + g.y;
    uint32_t col = ui.hover_row >= 0 ? app.rows[ui.hover_row].color : t->accent;
    if (!t->dark) col = shade(col, 0.8f);
    cv_ring(cv, (float)px, (float)py, PF(8), PF(2), col, 255);
    cv_disc(cv, (float)px, (float)py, PF(3.2f), col, 255);
    char a[40], b[40], l1[120], l2[120] = "";
    fmt_sig(ui.hover_x, 7, a, sizeof a);
    fmt_sig(ui.hover_y, 7, b, sizeof b);
    snprintf(l1, sizeof l1, "(%s, %s)", a, b);
    if (ui.hover_special >= 0) {
        static const char *names[] = { "Root", "Maximum", "Minimum", "Intersection", "y-intercept" };
        snprintf(l2, sizeof l2, "%s", names[app.special[ui.hover_special].kind]);
    } else if (ui.hover_has_slope) {
        char m[40];
        fmt_sig(ui.hover_slope, 5, m, sizeof m);
        snprintf(l2, sizeof l2, "slope %s", m);
    }
    float w1 = text_width(F_BOLD, PF(13.5f), l1), w2 = l2[0] ? text_width(F_UI, PF(12), l2) : 0;
    float w = fmaxf(w1, w2) + PF(24), h = l2[0] ? PF(46) : PF(30);
    float x = (float)px + PF(14), y = (float)py - h - PF(10);
    if (x + w > g.x + g.w - PF(70)) x = (float)px - w - PF(14);
    if (y < g.y + PF(6)) y = (float)py + PF(14);
    cv_shadow(cv, x, y + PF(3), w, h, PF(10), PF(14), 110);
    cv_rrect(cv, x, y, w, h, PF(10), t->panel, 245);
    cv_rrect_stroke(cv, x, y, w, h, PF(10), 1.2f, col, 255);
    text_mid(cv, F_BOLD, PF(13.5f), x + PF(12), y + (l2[0] ? PF(15) : h * 0.5f), l1, t->text, 255);
    if (l2[0]) text_mid(cv, F_UI, PF(12), x + PF(12), y + PF(33), l2, t->dim, 255);
}

static bool over_overlay(void)
{
    Rect g = ui.graph;
    for (int i = 0; i < 4; i++) if (rect_has(ui.zoom_rects[i], ui.in.mx, ui.in.my)) return true;
    if (!rect_has(g, ui.in.mx, ui.in.my)) return true;
    if (app.keypad && rect_has(ui.keypad_rect, ui.in.mx, ui.in.my)) return true;
    return false;
}

enum { DM_NONE, DM_PAN, DM_XSCALE, DM_YSCALE, DM_BOX };

static void graph_input(double dt)
{
    Input *in = &ui.in;
    Rect g = ui.graph;
    int lx = in->mx - g.x, ly = in->my - g.y;
    bool over = !ui.blocked && !over_overlay();
    if (ui.in.pressed && rect_has(g, in->mx, in->my) && !over_overlay()) {
        if (ui.focus && !(in->mods & MOD_ALT)) { app_commit_row(ui.focus >= 1000 && ui.focus < 1000 + MAXROWS ? ui.focus - 1000 : 0); ui_unfocus(); }
    }
    if (over && in->wheel) {
        double f = pow(1.0016, in->wheel);
        double fx = f, fy = f;
        if (in->mods & MOD_CTRL) fy = 1;
        if (in->mods & MOD_SHIFT) fx = 1;
        if (app.set.lock) fy = fx;
        view_zoom_at(&app.target, lx, ly, fx, fy, g.w, g.h);
        if (app.set.lock) app.target.sy = app.target.sx;
        app.animating = true;
        ui.last_interact = app.now;
        ui.inertia_x = ui.inertia_y = 0;
    }
    double axis_y = view_py(&app.view, 0, g.h), axis_x = view_px(&app.view, 0, g.w);
    bool in_xzone = ly > g.h - PX(24) || (fabs(ly - axis_y) < PX(14) && axis_y > 0 && axis_y < g.h);
    bool in_yzone = lx < PX(44) || (fabs(lx - axis_x) < PX(14) && axis_x > 0 && axis_x < g.w);
    if (over && ui.drag_mode == DM_NONE) {
        if (in_xzone && lx > PX(44)) ui.cursor_kind = CUR_SIZEWE;
        else if (in_yzone) ui.cursor_kind = CUR_SIZENS;
        else ui.cursor_kind = CUR_CROSS;
        if (in->mods & MOD_SHIFT && in->down) ui.cursor_kind = CUR_CROSS;
    }
    if (over && in->pressed) {
        ui.drag_x0 = lx; ui.drag_y0 = ly;
        ui.drag_view = app.view;
        ui.drag_moved = false;
        ui.press_t = app.now;
        ui.inertia_x = ui.inertia_y = 0;
        if (in->mods & MOD_SHIFT) { ui.drag_mode = DM_BOX; ui.box_x0 = lx; ui.box_y0 = ly; }
        else if (in_xzone && lx > PX(44)) ui.drag_mode = DM_XSCALE;
        else if (in_yzone) ui.drag_mode = DM_YSCALE;
        else ui.drag_mode = DM_PAN;
    }
    if (over && in->rpressed) {
        ui.drag_mode = DM_BOX;
        ui.box_x0 = lx; ui.box_y0 = ly;
        ui.drag_x0 = lx; ui.drag_y0 = ly;
        ui.drag_moved = false;
    }
    if (ui.drag_mode != DM_NONE && (in->down || in->rdown)) {
        double dx = lx - ui.drag_x0, dy = ly - ui.drag_y0;
        if (fabs(lx - ui.drag_x0) + fabs(ly - ui.drag_y0) > 3) ui.drag_moved = true;
        if (ui.drag_mode == DM_PAN) {
            double mx = in->mx - ui.last_mx, my = in->my - ui.last_my;
            view_pan(&app.view, mx, my);
            app.target = app.view;
            app.animating = false;
            if (dt > 0) {
                ui.inertia_x = ui.inertia_x * 0.6f + (float)(mx / dt) * 0.4f;
                ui.inertia_y = ui.inertia_y * 0.6f + (float)(my / dt) * 0.4f;
            }
            ui.last_interact = app.now;
            app.dirty = true;
            app.special_dirty = true;
        } else if (ui.drag_mode == DM_XSCALE) {
            double f = exp((in->mx - ui.last_mx) * 0.006);
            view_zoom_at(&app.view, ui.drag_x0, 0, f, 1, g.w, g.h);
            app.target = app.view;
            app.dirty = true;
            app.special_dirty = true;
            ui.last_interact = app.now;
        } else if (ui.drag_mode == DM_YSCALE) {
            double f = exp(-(in->my - ui.last_my) * 0.006);
            view_zoom_at(&app.view, 0, ui.drag_y0, 1, f, g.w, g.h);
            app.target = app.view;
            app.dirty = true;
            app.special_dirty = true;
            ui.last_interact = app.now;
        }
        (void)dx; (void)dy;
    }
    bool ended = (ui.drag_mode == DM_PAN || ui.drag_mode == DM_XSCALE || ui.drag_mode == DM_YSCALE) ? in->released : (ui.drag_mode == DM_BOX ? (in->released || in->rreleased) : false);
    if (ended) {
        if (ui.drag_mode == DM_BOX && ui.drag_moved) {
            double x0 = fmin(ui.box_x0, lx), x1 = fmax(ui.box_x0, lx), y0 = fmin(ui.box_y0, ly), y1 = fmax(ui.box_y0, ly);
            if (x1 - x0 > PX(12) && y1 - y0 > PX(12)) {
                double wx0 = view_x(&app.view, x0, g.w), wx1 = view_x(&app.view, x1, g.w);
                double wy1 = view_y(&app.view, y0, g.h), wy0 = view_y(&app.view, y1, g.h);
                view_set_range(&app.target, wx0, wx1, wy0, wy1, g.w, g.h);
                if (app.set.lock) { double s = fmin(app.target.sx, app.target.sy); app.target.sx = app.target.sy = s; }
                app.animating = true;
            }
        } else if (ui.drag_mode == DM_PAN && !ui.drag_moved) {
            bool removed = false;
            for (int i = 0; i < app.npins; i++) {
                double px = view_px(&app.view, app.pins[i].x, g.w), py = view_py(&app.view, app.pins[i].y, g.h);
                if (hypot(px - lx, py - ly) < PX(11)) {
                    memmove(&app.pins[i], &app.pins[i + 1], sizeof(Pin) * (size_t)(app.npins - i - 1));
                    app.npins--;
                    removed = true;
                    break;
                }
            }
            if (!removed && ui.hover_valid && app.npins < MAXPINS) {
                app.pins[app.npins].x = ui.hover_x;
                app.pins[app.npins].y = ui.hover_y;
                app.npins++;
            }
            app.dirty = true;
            app_undo_push();
        } else if (ui.drag_mode == DM_PAN) {
            double sp = hypot(ui.inertia_x, ui.inertia_y);
            if (sp < 120 || app.now - ui.last_move > 0.08) ui.inertia_x = ui.inertia_y = 0;
        }
        ui.drag_mode = DM_NONE;
    }
    if (ui.drag_mode == DM_NONE && (fabs(ui.inertia_x) > 12 || fabs(ui.inertia_y) > 12)) {
        view_pan(&app.view, ui.inertia_x * dt, ui.inertia_y * dt);
        app.target = app.view;
        double k = exp(-dt * 4.5);
        ui.inertia_x *= (float)k;
        ui.inertia_y *= (float)k;
        app.dirty = true;
        app.special_dirty = true;
        ui.last_interact = app.now;
    } else if (ui.drag_mode == DM_NONE) {
        ui.inertia_x = ui.inertia_y = 0;
    }
    ui.hover_valid = false;
    ui.hover_special = -1;
    if (over && app.set.hover && ui.drag_mode == DM_NONE && !in_xzone) {
        double best = PF(11);
        for (int i = 0; i < app.nspecial; i++) {
            double px = view_px(&app.view, app.special[i].x, g.w), py = view_py(&app.view, app.special[i].y, g.h);
            double d = hypot(px - lx, py - ly);
            if (d < best) { best = d; ui.hover_special = i; }
        }
        if (ui.hover_special >= 0) {
            ui.hover_valid = true;
            ui.hover_x = app.special[ui.hover_special].x;
            ui.hover_y = app.special[ui.hover_special].y;
            ui.hover_row = app.special[ui.hover_special].row;
            ui.hover_has_slope = false;
        } else {
            double wx, wy, slope;
            bool hs;
            int r = plot_nearest(&app.view, g.w, g.h, lx, ly, &wx, &wy, &slope, &hs, PF(16));
            if (r >= 0) {
                ui.hover_valid = true;
                ui.hover_row = r;
                ui.hover_x = wx; ui.hover_y = wy; ui.hover_slope = slope; ui.hover_has_slope = hs;
            }
        }
        if (ui.hover_valid) ui.cursor_kind = CUR_HAND;
    }
    if (ui.drag_mode == DM_PAN && ui.drag_moved) ui.cursor_kind = CUR_MOVE;
    if (in->mx != ui.last_mx || in->my != ui.last_my) ui.last_move = app.now;
    ui.last_mx = in->mx;
    ui.last_my = in->my;
    if (ui.focus == 0 && !ui.blocked) {
        for (int k = 0; k < in->nkeys; k++) {
            int key = in->keys[k], mods = in->kmods[k];
            double stepx = g.w * 0.12, stepy = g.h * 0.12;
            if (mods & MOD_CTRL) {
                if (key == 'z' || key == 'Z') { if (mods & MOD_SHIFT) app_redo(); else app_undo(); }
                else if (key == 'y' || key == 'Y') app_redo();
                else if (key == 's' || key == 'S') { app_save("workspace.eqt"); app_toast("Saved workspace.eqt"); }
                else if (key == 'e' || key == 'E') ui_export_png();
                else if (key == 'k' || key == 'K') app.gallery = !app.gallery;
                continue;
            }
            switch (key) {
            case KEY_LEFT: view_pan(&app.target, stepx, 0); app.animating = true; break;
            case KEY_RIGHT: view_pan(&app.target, -stepx, 0); app.animating = true; break;
            case KEY_UP: view_pan(&app.target, 0, stepy); app.animating = true; break;
            case KEY_DOWN: view_pan(&app.target, 0, -stepy); app.animating = true; break;
            case '=': case '+': view_zoom_at(&app.target, g.w * 0.5, g.h * 0.5, 1.3, 1.3, g.w, g.h); app.animating = true; break;
            case '-': case '_': view_zoom_at(&app.target, g.w * 0.5, g.h * 0.5, 1 / 1.3, 1 / 1.3, g.w, g.h); app.animating = true; break;
            case '0': case KEY_HOME: view_home(); break;
            case 'f': case 'F': ui_fit_view(); break;
            case 'g': case 'G': app.set.grid = !app.set.grid; app.dirty = true; break;
            case 't': case 'T': app.set.theme = (app.set.theme + 1) % 3; app.dirty = true; text_cache_flush(); break;
            case KEY_F1: app.help = !app.help; break;
            case KEY_F11: break;
            case KEY_ESC: app.settings = false; app.gallery = false; app.help = false; break;
            default: break;
            }
        }
    }
    if (ui.drag_mode == DM_BOX && (in->down || in->rdown) && ui.drag_moved) {
        const Theme *t = theme_cur();
        float x0 = (float)(g.x + fmin(ui.box_x0, lx)), x1 = (float)(g.x + fmax(ui.box_x0, lx));
        float y0 = (float)(g.y + fmin(ui.box_y0, ly)), y1 = (float)(g.y + fmax(ui.box_y0, ly));
        cv_rrect(ui.cv, x0, y0, x1 - x0, y1 - y0, PF(4), t->accent, 40);
        cv_rrect_stroke(ui.cv, x0, y0, x1 - x0, y1 - y0, PF(4), 1.5f, t->accent, 255);
    }
}

int ui_cursor(void) { return ui.cursor_kind; }

bool ui_animating(void)
{
    if (app.animating || app.splash) return true;
    if (fabs(ui.inertia_x) > 12 || fabs(ui.inertia_y) > 12) return true;
    if (app.now < app.toast_until) return true;
    for (int i = 0; i < app.nrows; i++) if (app.rows[i].playing) return true;
    return ui.fast_render;
}

void ui_frame(Canvas *screen, Input *in)
{
    const Theme *t = theme_cur();
    ui.in = *in;
    ui.cv = screen;
    ui.nav = 0;
    ui.enter_id = 0;
    ui.cursor_kind = CUR_ARROW;
    ui.redo = false;
    double dt = ui.last_t > 0 ? app.now - ui.last_t : 0.016;
    if (dt > 0.1) dt = 0.1;
    ui.last_t = app.now;
    ui.blocked = modal_open();
    g_shadow_pct = t->dark ? 100 : 38;
    int topbar_h = PX(54);
    ui.top = R(0, 0, screen->w, topbar_h);
    int sw = app.sidebar_open ? PX(app.sidebar_w) : 0;
    if (sw > screen->w - PX(120)) sw = screen->w - PX(120);
    ui.side = R(0, topbar_h, sw, screen->h - topbar_h);
    ui.graph = R(sw, topbar_h, screen->w - sw, screen->h - topbar_h);
    if (ui.layer.w != ui.graph.w || ui.layer.h != ui.graph.h || !ui.layer.px) {
        cv_resize(&ui.layer, ui.graph.w, ui.graph.h);
        app.dirty = true;
        app.special_dirty = true;
    }
    cv_clear(screen, t->bg_top);
    graph_input(dt);
    bool interacting = ui.drag_mode != DM_NONE || app.animating || fabs(ui.inertia_x) > 12 || fabs(ui.inertia_y) > 12 || app.now - ui.last_interact < 0.12;
    for (int i = 0; i < app.nrows; i++) if (app.rows[i].playing) interacting = true;
    if (app.dirty || (ui.rendered_fast && !interacting)) {
        bool fast = interacting;
        plot_render(&ui.layer, &app.view, fast, true);
        ui.rendered_fast = fast;
        app.dirty = false;
    }
    ui.fast_render = ui.rendered_fast;
    cv_copy(screen, &ui.layer, ui.graph.x, ui.graph.y);
    cv_set_clip(screen, ui.graph);
    hover_draw();
    zoom_buttons();
    status_chip();
    keypad_draw();
    toast_draw();
    cv_reset_clip(screen);
    if (app.sidebar_open) {
        cv_shadow(screen, (float)(ui.side.x + ui.side.w - 2), (float)ui.side.y, 8, (float)ui.side.h, 0, PF(14), 90);
        sidebar_draw();
    }
    topbar();
    modals_draw();
    if (app.splash) splash_draw();
    if (app.dirty) ui.redo = true;
}
