#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ui.h"

static int wrap_text(const char *s, float maxw, int font, float size, char out[][160], int maxlines)
{
    int n = 0;
    const char *p = s;
    while (*p && n < maxlines) {
        int fit = text_fit(font, size, p, maxw);
        if (fit <= 0) fit = 1;
        int cut = fit;
        if (p[fit]) {
            int k = fit;
            while (k > 0 && p[k] != ' ') k--;
            if (k > fit / 3) cut = k;
        }
        if (cut > 158) cut = 158;
        memcpy(out[n], p, (size_t)cut);
        out[n][cut] = 0;
        n++;
        p += cut;
        while (*p == ' ') p++;
    }
    return n;
}

static bool row_has_info(const Row *r)
{
    if (!r->compiled || r->missing) return false;
    int k = r->p.kind;
    return k == K_EXPLICIT || k == K_EXPLICIT_X || k == K_PARAMETRIC || k == K_POLAR || (k == K_FUNC && r->p.nargs == 1);
}

static int row_height(int i, float inner_w)
{
    const Row *r = &app.rows[i];
    int h = PX(64);
    int k = r->p.kind;
    if (k == K_ERROR && r->text[0]) h += PX(24);
    else if (r->missing) h += PX(26);
    if ((k == K_VALUE && r->has_value) || (k == K_COMPUTED && r->has_value)) h += PX(24);
    if (k == K_PARAM && !r->missing) h += PX(50);
    if (r->info_on && row_has_info(r)) {
        char buf[3][160];
        int a = wrap_text(r->dr.domain, inner_w - PX(70), F_UI, PF(12.5f), buf, 3);
        int b = wrap_text(r->dr.range, inner_w - PX(70), F_UI, PF(12.5f), buf, 3);
        h += (a + b) * PX(17) + PX(14);
    }
    return h;
}

static void commit_focus_change(void)
{
    static int last = -1;
    int cur = (ui.focus >= 1000 && ui.focus < 1000 + MAXROWS) ? ui.focus - 1000 : -1;
    if (cur != last) {
        if (last >= 0 && last < app.nrows) {
            app_commit_row(last);
            app_undo_push();
        }
        last = cur;
        if (cur >= 0) app.sel = cur;
    }
}

static void ensure_trailing_row(void)
{
    if (app.nrows == 0 || app.rows[app.nrows - 1].text[0]) {
        int at = app_add_row("", app.nrows);
        if (at >= 0) app_compile_all();
    }
}

static void open_style(int i, int mx, int my)
{
    ui.style_row = i;
    ui.style_rect = R(mx - PX(20), my + PX(10), PX(250), PX(230));
    if (ui.style_rect.x + ui.style_rect.w > ui.cv->w - PX(10)) ui.style_rect.x = ui.cv->w - ui.style_rect.w - PX(10);
    if (ui.style_rect.y + ui.style_rect.h > ui.cv->h - PX(10)) ui.style_rect.y = ui.cv->h - ui.style_rect.h - PX(10);
}

static void draw_slider(int i, Rect card, int y)
{
    const Theme *t = theme_cur();
    Canvas *cv = ui.cv;
    Row *r = &app.rows[i];
    int x = card.x + PX(12), w = card.w - PX(24);
    Rect fmin_ = R(x, y, PX(58), PX(30));
    Rect fmax_ = R(x + w - PX(58) - PX(40), y, PX(58), PX(30));
    Rect play = R(x + w - PX(34), y, PX(34), PX(30));
    if (ui_field(4000 + i * 2, fmin_, r->smin, 24, NULL, FIELD_SMALL)) {
        double v = atof(r->smin);
        if (v < r->pmax) r->pmin = v;
    }
    if (ui_field(4001 + i * 2, fmax_, r->smax, 24, NULL, FIELD_SMALL)) {
        double v = atof(r->smax);
        if (v > r->pmin) r->pmax = v;
    }
    Rect track = R(fmin_.x + fmin_.w + PX(14), y, fmax_.x - fmin_.x - fmin_.w - PX(28), PX(30));
    int ty = track.y + track.h / 2;
    cv_rrect(cv, (float)track.x, (float)ty - PF(2.5f), (float)track.w, PF(5), PF(2.5f), t->border, 255);
    double frac = (r->value - r->pmin) / (r->pmax - r->pmin);
    if (frac < 0) frac = 0;
    if (frac > 1) frac = 1;
    float kx = track.x + (float)(frac * track.w);
    cv_rrect_grad(cv, (float)track.x, (float)ty - PF(2.5f), kx - track.x, PF(5), PF(2.5f), r->color, t->accent2, 255);
    bool hot = ui_hover(R(track.x - PX(8), track.y, track.w + PX(16), track.h));
    if (hot) ui.cursor_kind = CUR_HAND;
    if (hot && ui.in.pressed) ui.dragging_slider = i;
    if (ui.dragging_slider == i && ui.in.down) {
        double f = (ui.in.mx - track.x) / (double)track.w;
        if (f < 0) f = 0;
        if (f > 1) f = 1;
        double v = r->pmin + f * (r->pmax - r->pmin);
        if (r->pstep > 0) v = r->pmin + round((v - r->pmin) / r->pstep) * r->pstep;
        if (v != r->value) {
            r->value = v;
            snprintf(r->text, sizeof r->text, "%c=%.10g", letter_of_slot(r->p.slot), v);
            app_env_sync();
            app.dirty = true;
            app.special_dirty = true;
        }
        ui.cursor_kind = CUR_SIZEWE;
    }
    if (ui.dragging_slider == i && ui.in.released) { ui.dragging_slider = -1; app_undo_push(); }
    cv_disc(cv, kx, (float)ty, PF(9.5f), r->color, 70);
    cv_disc(cv, kx, (float)ty, PF(7), r->color, 255);
    cv_disc(cv, kx, (float)ty, PF(2.6f), t->panel, 255);
    if (ui_button(5000 + i, play, r->playing ? "\xE2\x8F\xB8" : "\xE2\x96\xB6", F_BOLD, PF(13), r->playing ? 3 : 0)) {
        r->playing = !r->playing;
        if (r->playing && r->value >= r->pmax) r->pdir = -1;
        app.dirty = true;
    }
}

static void draw_row(int i, Rect cell)
{
    const Theme *t = theme_cur();
    Canvas *cv = ui.cv;
    Row *r = &app.rows[i];
    Rect card = R(cell.x + PX(10), cell.y + PX(5), cell.w - PX(20), cell.h - PX(10));
    bool focused = ui.focus == 1000 + i;
    bool hot_card = ui_hover(card);
    cv_rrect(cv, (float)card.x, (float)card.y, (float)card.w, (float)card.h, PF(12), focused ? t->panel_hi : t->panel, focused ? 255 : 210);
    cv_rrect_stroke(cv, (float)card.x, (float)card.y, (float)card.w, (float)card.h, PF(12), focused ? 1.6f : 1.0f, focused ? t->accent : t->border, 255);
    uint32_t col = t->dark ? r->color : shade(r->color, 0.8f);
    Rect dot = R(card.x + PX(10), card.y + PX(10), PX(34), PX(36));
    bool hot_dot = ui_hover(dot);
    float dcx = (float)card.x + PF(26), dcy = (float)card.y + PF(28);
    bool plottable = r->compiled && !r->missing && r->p.kind != K_EMPTY && r->p.kind != K_NOTE && r->p.kind != K_ERROR;
    if (plottable) {
        if (r->visible) {
            cv_disc(cv, dcx, dcy, PF(12.5f), col, 60);
            cv_disc(cv, dcx, dcy, PF(10), col, 255);
        } else {
            cv_ring(cv, dcx, dcy, PF(9.5f), PF(2), col, 255);
        }
        if (hot_dot) {
            ui.cursor_kind = CUR_HAND;
            cv_ring(cv, dcx, dcy, PF(13.5f), PF(1.4f), t->text, 160);
            if (ui.in.pressed) ui.press_id = 6000 + i;
            if (ui.in.rpressed) open_style(i, ui.in.mx, ui.in.my);
        }
        if (ui.in.released && ui.press_id == 6000 + i) {
            ui.press_id = 0;
            if (hot_dot) { r->visible = !r->visible; app.dirty = true; app.special_dirty = true; app_undo_push(); }
        }
    } else {
        char num[16];
        snprintf(num, sizeof num, "%d", i + 1);
        text_center(cv, F_UI, PF(12.5f), dot, num, t->dim, 255);
    }
    bool show_btn = hot_card || focused;
    int right = PX(30) * (row_has_info(r) ? 3 : 2) + PX(6);
    Rect fr = R(card.x + PX(46), card.y + PX(10), card.w - PX(46) - (show_btn ? right : PX(8)) - PX(6), PX(36));
    bool was_empty = r->text[0] == 0;
    bool bs = false;
    for (int k = 0; k < ui.in.nkeys; k++) if (ui.in.keys[k] == KEY_BACKSPACE) bs = true;
    bool changed = ui_field(1000 + i, fr, r->text, (int)sizeof r->text, i == app.nrows - 1 && was_empty ? "Type an equation, e.g. y = sin(x)" : NULL, FIELD_MATH);
    if (ui.focus == 1000 + i && was_empty && bs && app.nrows > 1 && !changed) {
        app_delete_row(i);
        app_compile_all();
        ui_focus(1000 + (i > 0 ? i - 1 : 0));
        ui.fbuf = app.rows[i > 0 ? i - 1 : 0].text;
        ui.fcap = (int)sizeof app.rows[0].text;
        ui.cur = ui.anc = (int)strlen(ui.fbuf);
        app_undo_push();
        return;
    }
    if (changed) { r->info_ok = false; app_compile_all(); }
    if (ui.focus == 1000 + i) {
        if (ui.enter_id == 1000 + i || ui.nav != 0) {
            int target = i + (ui.nav < 0 ? -1 : 1);
            if (ui.enter_id == 1000 + i) {
                app_commit_row(i);
                app_undo_push();
                if (i == app.nrows - 1) { app_add_row("", app.nrows); app_compile_all(); }
                target = i + 1;
            }
            if (target >= 0 && target < app.nrows) {
                ui_focus(1000 + target);
                ui.fbuf = app.rows[target].text;
                ui.fcap = (int)sizeof app.rows[0].text;
                ui.cur = ui.anc = (int)strlen(ui.fbuf);
            }
        }
    }
    if (show_btn) {
        int bx = card.x + card.w - PX(30) * (row_has_info(r) ? 3 : 2) - PX(4);
        int by = card.y + PX(14);
        if (row_has_info(r)) {
            if (ui_button(6100 + i, R(bx, by, PX(28), PX(28)), "\xC6\x92", F_ITALIC, PF(15), r->info_on ? 3 : 2)) {
                r->info_on = !r->info_on;
                if (r->info_on) row_analyze(r);
            }
            bx += PX(30);
        }
        if (ui_button(6200 + i, R(bx, by, PX(28), PX(28)), "\xC2\xB7\xC2\xB7\xC2\xB7", F_BOLD, PF(15), 2)) open_style(i, bx, by + PX(30));
        bx += PX(30);
        if (ui_button(6300 + i, R(bx, by, PX(28), PX(28)), "\xE2\x9C\x95", F_UI, PF(13), 2)) {
            app_delete_row(i);
            if (app.nrows == 0) app_add_row("", 0);
            app_compile_all();
            app_undo_push();
            return;
        }
    }
    int y = card.y + PX(52);
    int k = r->p.kind;
    if (k == K_ERROR && r->text[0]) {
        text_mid(cv, F_UI, PF(12.5f), card.x + PX(16), y + PX(8), r->p.err, t->danger, 255);
        y += PX(24);
    } else if (r->missing) {
        char names[100] = "Undefined: ";
        int n = (int)strlen(names);
        for (int s = 0; s < NSLOT && n < 90; s++) if (r->missing & BIT(s)) { names[n++] = letter_of_slot(s); names[n++] = ' '; }
        names[n] = 0;
        text_mid(cv, F_UI, PF(12.5f), card.x + PX(16), y + PX(9), names, 0xFFB454, 255);
        if (ui_button(6400 + i, R(card.x + card.w - PX(112), y - PX(2), PX(100), PX(24)), "Add sliders", F_UI, PF(12), 1)) {
            app_add_slider_for(i, r->missing);
            app_compile_all();
            app_undo_push();
            return;
        }
        y += PX(26);
    }
    if ((k == K_VALUE || k == K_COMPUTED) && r->has_value) {
        char b[64], line[100];
        fmt_sig(r->value, 12, b, sizeof b);
        if (k == K_COMPUTED) snprintf(line, sizeof line, "%c = %s", letter_of_slot(r->p.slot), b);
        else snprintf(line, sizeof line, "= %s", b);
        text_mid(cv, F_BOLD, PF(14), card.x + PX(16), y + PX(8), line, t->accent, 255);
        y += PX(24);
    }
    if (k == K_PARAM && !r->missing) {
        draw_slider(i, card, y - PX(2));
        y += PX(50);
    }
    if (r->info_on && row_has_info(r)) {
        char buf[3][160];
        float w = (float)card.w - PX(86);
        text_mid(cv, F_BOLD, PF(11.5f), card.x + PX(16), y + PX(6), r->p.kind == K_PARAMETRIC || r->p.kind == K_POLAR ? "X" : "Domain", t->dim, 255);
        int a = wrap_text(r->dr.domain, w, F_UI, PF(12.5f), buf, 3);
        for (int q = 0; q < a; q++) text_mid(cv, F_UI, PF(12.5f), card.x + PX(76), y + PX(6) + q * PX(17), buf[q], t->text, 255);
        y += a * PX(17) + PX(4);
        text_mid(cv, F_BOLD, PF(11.5f), card.x + PX(16), y + PX(6), r->p.kind == K_PARAMETRIC || r->p.kind == K_POLAR ? "Y" : "Range", t->dim, 255);
        int b2 = wrap_text(r->dr.range, w, F_UI, PF(12.5f), buf, 3);
        for (int q = 0; q < b2; q++) text_mid(cv, F_UI, PF(12.5f), card.x + PX(76), y + PX(6) + q * PX(17), buf[q], t->text, 255);
    }
}

static void expressions(Rect c)
{
    const Theme *t = theme_cur();
    Canvas *cv = ui.cv;
    cv_set_clip(cv, c);
    ensure_trailing_row();
    commit_focus_change();
    float yy = (float)c.y - app.scroll + PX(6);
    int total = PX(6);
    for (int i = 0; i < app.nrows; i++) {
        int h = row_height(i, (float)c.w);
        if (yy + h > c.y - PX(10) && yy < c.y + c.h + PX(10)) draw_row(i, R(c.x, (int)yy, c.w, h));
        if (i >= app.nrows) break;
        yy += h;
        total += h;
    }
    Rect add = R(c.x + PX(10), (int)yy + PX(4), c.w - PX(20), PX(40));
    if (ui_button(7000, add, "+  Add expression", F_UI, PF(14), 2)) {
        int at = app.nrows;
        if (app.nrows > 0 && !app.rows[app.nrows - 1].text[0]) at = app.nrows - 1;
        else at = app_add_row("", app.nrows);
        app_compile_all();
        ui_focus(1000 + at);
        ui.fbuf = app.rows[at].text;
        ui.fcap = (int)sizeof app.rows[0].text;
        ui.cur = ui.anc = 0;
    }
    cv_rrect_stroke(cv, (float)add.x, (float)add.y, (float)add.w, (float)add.h, PF(10), 1.0f, t->border, 160);
    total += PX(60);
    if (ui_hover(c) && ui.in.wheel) app.scroll -= ui.in.wheel * 0.55f * g_scale;
    float maxs = (float)(total - c.h);
    if (maxs < 0) maxs = 0;
    if (app.scroll > maxs) app.scroll = maxs;
    if (app.scroll < 0) app.scroll = 0;
    if (maxs > 0) {
        float th = (float)c.h * c.h / (c.h + maxs);
        float ty = c.y + (c.h - th) * app.scroll / maxs;
        cv_rrect(cv, (float)(c.x + c.w - PX(6)), ty, PF(3.5f), th, PF(2), t->dim, 120);
    }
}

static void section(Canvas *cv, Rect c, int *y, const char *title)
{
    const Theme *t = theme_cur();
    *y += PX(12);
    float tw = text_width(F_BOLD, PF(13.5f), title);
    text_mid(cv, F_BOLD, PF(13.5f), c.x + PX(16), *y + PX(10), title, t->text, 255);
    cv_fill(cv, R(c.x + PX(16) + (int)tw + PX(10), *y + PX(10), c.w - PX(32) - (int)tw - PX(10), 1), t->border, 255);
    *y += PX(28);
}

static void info_line(Canvas *cv, Rect c, int *y, const char *label, const char *value, bool mono)
{
    const Theme *t = theme_cur();
    text_mid(cv, F_UI, PF(12.5f), c.x + PX(16), *y + PX(9), label, t->dim, 255);
    float lw = PF(78);
    char buf[3][160];
    int n = wrap_text(value, (float)c.w - PX(32) - lw, mono ? F_MONO : F_UI, PF(12.5f), buf, 3);
    if (n == 0) { n = 1; buf[0][0] = 0; }
    for (int i = 0; i < n; i++) text_mid(cv, mono ? F_MONO : F_UI, PF(12.5f), c.x + PX(16) + lw, *y + PX(9) + i * PX(17), buf[i], t->text, 255);
    *y += n * PX(17) + PX(5);
}

static double field_val(const char *s, double fallback)
{
    double v = eval_text(s, NULL);
    return isnan(v) ? fallback : v;
}

static bool labeled_field(Canvas *cv, Rect c, int *y, int id, const char *label, char *buf, int cap)
{
    const Theme *t = theme_cur();
    text_mid(cv, F_UI, PF(13), c.x + PX(16), *y + PX(15), label, t->dim, 255);
    Rect r = R(c.x + PX(100), *y, c.w - PX(116), PX(30));
    bool ch = ui_field(id, r, buf, cap, NULL, FIELD_SMALL);
    *y += PX(36);
    return ch;
}

static int button_row(Rect c, int *y, int id, const char **labels, int n, int active)
{
    int clicked = -1;
    int gap = PX(6);
    int w = (c.w - PX(32) - gap * (n - 1)) / n;
    for (int i = 0; i < n; i++) {
        Rect r = R(c.x + PX(16) + i * (w + gap), *y, w, PX(30));
        if (ui_button(id + i, r, labels[i], F_UI, PF(12.5f), i == active ? 3 : 0)) clicked = i;
    }
    *y += PX(38);
    return clicked;
}

static void points_of(const Row *r, double *xs, double *ys, int *n, int max)
{
    *n = 0;
    if (r->p.kind != K_POINTS) return;
    for (int k = 0; k < r->p.a->aux && *n < max; k++) {
        double x = ev(r->p.a->args[k]->args[0]), y = ev(r->p.a->args[k]->args[1]);
        if (isfinite(x) && isfinite(y)) { xs[*n] = x; ys[*n] = y; (*n)++; }
    }
}

static void tools_tab(Rect c)
{
    const Theme *t = theme_cur();
    Canvas *cv = ui.cv;
    cv_set_clip(cv, c);
    int y = c.y - (int)app.tools_scroll + PX(2);
    int y0 = y;
    int ri = app_tool_row();
    Tools *tl = &app.tools;
    char b1[64], b2[64], b3[64], line[300];
    section(cv, c, &y, "Selected curve");
    if (ri < 0) {
        text_mid(cv, F_UI, PF(13), c.x + PX(16), y + PX(10), "Add a function such as y = x^2 to unlock the tools.", t->dim, 255);
        y += PX(30);
    } else {
        Row *r = &app.rows[ri];
        static char last_text[512];
        static int last_ri = -1;
        if (last_ri != ri || strcmp(last_text, r->text) != 0 || !r->info_ok) {
            last_ri = ri;
            snprintf(last_text, sizeof last_text, "%s", r->text);
            row_analyze(r);
        }
        text_mid(cv, F_MONO, PF(13), c.x + PX(16), y + PX(8), r->text, t->accent, 255);
        y += PX(26);
        info_line(cv, c, &y, "Domain", r->dr.domain, false);
        info_line(cv, c, &y, "Range", r->dr.range, false);
    }

    section(cv, c, &y, "Tangent and normal");
    if (ui_button(8001, R(c.x + PX(16), y, c.w - PX(32), PX(32)), tl->tan_on ? "Tangent line: ON" : "Tangent line: OFF", F_BOLD, PF(13), tl->tan_on ? 3 : 0)) { tl->tan_on = !tl->tan_on; app.dirty = true; }
    y += PX(40);
    if (labeled_field(cv, c, &y, 3001, "x =", tl->tan_buf, sizeof tl->tan_buf)) { tl->tan_x = field_val(tl->tan_buf, tl->tan_x); app.dirty = true; }
    if (ri >= 0 && tl->tan_on) {
        double y0v, m, f2;
        if (tool_tangent(&app.rows[ri], tl->tan_x, &y0v, &m, &f2)) {
            fmt_sig(y0v, 8, b1, sizeof b1);
            info_line(cv, c, &y, "f(x)", b1, true);
            fmt_sig(m, 8, b1, sizeof b1);
            info_line(cv, c, &y, "f'(x)", b1, true);
            fmt_sig(f2, 8, b1, sizeof b1);
            info_line(cv, c, &y, "f''(x)", b1, true);
            fmt_sig(y0v - m * tl->tan_x, 8, b2, sizeof b2);
            fmt_sig(m, 8, b1, sizeof b1);
            snprintf(line, sizeof line, "y = %s x + (%s)", b1, b2);
            info_line(cv, c, &y, "tangent", line, true);
            if (fabs(m) > 1e-12) {
                fmt_sig(-1.0 / m, 8, b1, sizeof b1);
                fmt_sig(y0v + tl->tan_x / m, 8, b2, sizeof b2);
                snprintf(line, sizeof line, "y = %s x + (%s)", b1, b2);
            } else snprintf(line, sizeof line, "x = %.8g", tl->tan_x);
            info_line(cv, c, &y, "normal", line, true);
            fmt_sig(fabs(f2) / pow(1 + m * m, 1.5), 8, b1, sizeof b1);
            info_line(cv, c, &y, "curvature", b1, true);
            if (ui_button(8002, R(c.x + PX(16), y, c.w - PX(32), PX(30)), "Add tangent as a new row", F_UI, PF(12.5f), 0)) {
                fmt_sig(m, 10, b1, sizeof b1);
                fmt_sig(y0v - m * tl->tan_x, 10, b2, sizeof b2);
                snprintf(line, sizeof line, "y=(%s)*x+(%s)", b1, b2);
                int at = app_add_row(line, app.nrows - 1 >= 0 && !app.rows[app.nrows - 1].text[0] ? app.nrows - 1 : app.nrows);
                if (at >= 0) { app_compile_all(); app_undo_push(); }
            }
            y += PX(38);
        } else {
            info_line(cv, c, &y, "status", "undefined at this x", false);
        }
    }

    section(cv, c, &y, "Area under the curve");
    if (ui_button(8010, R(c.x + PX(16), y, c.w - PX(32), PX(32)), tl->int_on ? "Integral: ON" : "Integral: OFF", F_BOLD, PF(13), tl->int_on ? 3 : 0)) { tl->int_on = !tl->int_on; app.dirty = true; }
    y += PX(40);
    if (labeled_field(cv, c, &y, 3002, "from a =", tl->a_buf, sizeof tl->a_buf)) { tl->int_a = field_val(tl->a_buf, tl->int_a); app.dirty = true; }
    if (labeled_field(cv, c, &y, 3003, "to b =", tl->b_buf, sizeof tl->b_buf)) { tl->int_b = field_val(tl->b_buf, tl->int_b); app.dirty = true; }
    if (labeled_field(cv, c, &y, 3004, "rectangles n", tl->n_buf, sizeof tl->n_buf)) { tl->int_n = (int)field_val(tl->n_buf, tl->int_n); if (tl->int_n < 1) tl->int_n = 1; app.dirty = true; }
    static const char *meths[] = { "Exact", "Left", "Right", "Mid", "Trap" };
    int m = button_row(c, &y, 8020, meths, 5, tl->int_method);
    if (m >= 0) { tl->int_method = m; app.dirty = true; }
    if (ri >= 0 && tl->int_on) {
        double exact = tool_integral(&app.rows[ri], tl->int_a, tl->int_b, 0, 0);
        fmt_sig(exact, 10, b1, sizeof b1);
        info_line(cv, c, &y, "\xE2\x88\xAB f dx", b1, true);
        if (tl->int_method > 0) {
            double approx = tool_integral(&app.rows[ri], tl->int_a, tl->int_b, tl->int_method, tl->int_n);
            fmt_sig(approx, 10, b2, sizeof b2);
            info_line(cv, c, &y, "sum", b2, true);
            fmt_sig(approx - exact, 5, b3, sizeof b3);
            info_line(cv, c, &y, "error", b3, true);
        }
    }

    section(cv, c, &y, "Table of values");
    if (labeled_field(cv, c, &y, 3005, "start x", tl->tab_x0_buf, sizeof tl->tab_x0_buf)) tl->tab_x0 = field_val(tl->tab_x0_buf, tl->tab_x0);
    if (labeled_field(cv, c, &y, 3006, "step", tl->tab_dx_buf, sizeof tl->tab_dx_buf)) tl->tab_dx = field_val(tl->tab_dx_buf, tl->tab_dx);
    if (ri >= 0 && tl->tab_dx != 0) {
        Rect tb = R(c.x + PX(16), y, c.w - PX(32), PX(24) * 11 + PX(8));
        cv_rrect(cv, (float)tb.x, (float)tb.y, (float)tb.w, (float)tb.h, PF(10), t->field, 255);
        cv_rrect_stroke(cv, (float)tb.x, (float)tb.y, (float)tb.w, (float)tb.h, PF(10), 1, t->border, 255);
        text_mid(cv, F_BOLD, PF(12), tb.x + PX(14), tb.y + PX(14), "x", t->dim, 255);
        text_mid(cv, F_BOLD, PF(12), tb.x + tb.w / 2, tb.y + PX(14), "f(x)", t->dim, 255);
        for (int i = 0; i < 10; i++) {
            double x = tl->tab_x0 + i * tl->tab_dx;
            fmt_sig(x, 7, b1, sizeof b1);
            fmt_sig(row_eval_y(&app.rows[ri], x), 7, b2, sizeof b2);
            int ry = tb.y + PX(14) + (i + 1) * PX(24);
            text_mid(cv, F_MONO, PF(12.5f), tb.x + PX(14), ry, b1, t->text, 255);
            text_mid(cv, F_MONO, PF(12.5f), tb.x + tb.w / 2, ry, b2, t->accent, 255);
        }
        y += tb.h + PX(8);
    }

    section(cv, c, &y, "Regression");
    int pts_rows[40], np = 0;
    for (int i = 0; i < app.nrows && np < 40; i++) if (app.rows[i].p.kind == K_POINTS && !app.rows[i].missing) pts_rows[np++] = i;
    if (np == 0) {
        text_mid(cv, F_UI, PF(12.5f), c.x + PX(16), y + PX(10), "Add data as a row:  [(1,2),(2,4.1),(3,5.9)]", t->dim, 255);
        y += PX(30);
    } else {
        bool valid = false;
        for (int i = 0; i < np; i++) if (pts_rows[i] == tl->reg_row) valid = true;
        if (!valid) tl->reg_row = pts_rows[0];
        snprintf(line, sizeof line, "Data: row %d  (tap to switch)", tl->reg_row + 1);
        if (ui_button(8040, R(c.x + PX(16), y, c.w - PX(32), PX(30)), line, F_UI, PF(12.5f), 0)) {
            for (int i = 0; i < np; i++) if (pts_rows[i] == tl->reg_row) { tl->reg_row = pts_rows[(i + 1) % np]; break; }
        }
        y += PX(38);
        static const char *names1[] = { "Linear", "Quadratic", "Cubic" };
        static const char *names2[] = { "Exp", "Power", "Log" };
        int a = button_row(c, &y, 8050, names1, 3, tl->reg_ok ? tl->reg_model : -1);
        int b = button_row(c, &y, 8060, names2, 3, tl->reg_ok ? tl->reg_model - 3 : -1);
        int model = a >= 0 ? a : (b >= 0 ? b + 3 : -1);
        if (model >= 0) {
            double xs[200], ys[200];
            int n;
            points_of(&app.rows[tl->reg_row], xs, ys, &n, 200);
            tl->reg_model = model;
            tl->reg_ok = n >= 2 && regress(model, xs, ys, n, tl->reg_eq, sizeof tl->reg_eq, &tl->reg_r2);
            if (!tl->reg_ok) app_toast("Fit failed: check the data or model domain");
        }
        if (tl->reg_ok) {
            info_line(cv, c, &y, "equation", tl->reg_eq, true);
            fmt_sig(tl->reg_r2, 8, b1, sizeof b1);
            info_line(cv, c, &y, "R\xC2\xB2", b1, true);
            if (ui_button(8070, R(c.x + PX(16), y, c.w - PX(32), PX(32)), "Plot this fit as a new row", F_BOLD, PF(13), 1)) {
                int at = app_add_row(tl->reg_eq, app.nrows - 1 >= 0 && !app.rows[app.nrows - 1].text[0] ? app.nrows - 1 : app.nrows);
                if (at >= 0) { app_compile_all(); app_undo_push(); }
            }
            y += PX(40);
        }
    }

    section(cv, c, &y, "Window");
    static char wb[4][32];
    static const char *wl[] = { "x min", "x max", "y min", "y max" };
    Rect g = ui.graph;
    double ext[4] = { view_x(&app.target, 0, g.w), view_x(&app.target, g.w, g.w), view_y(&app.target, g.h, g.h), view_y(&app.target, 0, g.h) };
    for (int i = 0; i < 4; i++) {
        if (ui.focus != 3010 + i) snprintf(wb[i], sizeof wb[i], "%.6g", ext[i]);
        labeled_field(cv, c, &y, 3010 + i, wl[i], wb[i], sizeof wb[i]);
    }
    if (ui_button(8080, R(c.x + PX(16), y, (c.w - PX(38)) / 2, PX(32)), "Apply window", F_BOLD, PF(13), 1)) {
        double x0 = field_val(wb[0], ext[0]), x1 = field_val(wb[1], ext[1]), y1v = field_val(wb[3], ext[3]), y0v = field_val(wb[2], ext[2]);
        if (x1 > x0 && y1v > y0v) { view_set_range(&app.target, x0, x1, y0v, y1v, g.w, g.h); app.animating = true; ui_unfocus(); }
        else app_toast("Max must be greater than min");
    }
    if (ui_button(8081, R(c.x + PX(22) + (c.w - PX(38)) / 2, y, (c.w - PX(38)) / 2, PX(32)), "Fit to points", F_UI, PF(13), 0)) ui_fit_view();
    y += PX(40);
    if (ui_button(8082, R(c.x + PX(16), y, c.w - PX(32), PX(32)), "Square the axes (1:1)", F_UI, PF(13), 0)) {
        double s = fmin(app.target.sx, app.target.sy);
        app.target.sx = app.target.sy = s;
        app.animating = true;
    }
    y += PX(44);

    int total = y - y0 + PX(20);
    if (ui_hover(c) && ui.in.wheel) app.tools_scroll -= ui.in.wheel * 0.55f * g_scale;
    float maxs = (float)(total - c.h);
    if (maxs < 0) maxs = 0;
    if (app.tools_scroll > maxs) app.tools_scroll = maxs;
    if (app.tools_scroll < 0) app.tools_scroll = 0;
    if (maxs > 0) {
        float th = (float)c.h * c.h / (c.h + maxs);
        float ty = c.y + (c.h - th) * app.tools_scroll / maxs;
        cv_rrect(cv, (float)(c.x + c.w - PX(6)), ty, PF(3.5f), th, PF(2), t->dim, 120);
    }
}

static void console_tab(Rect c)
{
    const Theme *t = theme_cur();
    Canvas *cv = ui.cv;
    int lh = PX(19);
    Rect input = R(c.x + PX(12), c.y + c.h - PX(48), c.w - PX(24), PX(36));
    Rect out = R(c.x, c.y, c.w, c.h - PX(56));
    cv_set_clip(cv, c);
    cv_rrect(cv, (float)(c.x + PX(8)), (float)(c.y + PX(6)), (float)(c.w - PX(16)), (float)(out.h - PX(8)), PF(12), t->field, 255);
    cv_rrect_stroke(cv, (float)(c.x + PX(8)), (float)(c.y + PX(6)), (float)(c.w - PX(16)), (float)(out.h - PX(8)), PF(12), 1, t->border, 255);
    cv_set_clip(cv, rect_isect(R(out.x + PX(8), out.y + PX(8), out.w - PX(16), out.h - PX(12)), c));
    int visible = (out.h - PX(20)) / lh;
    int maxscroll = app.nlog - visible;
    if (maxscroll < 0) maxscroll = 0;
    if (ui_hover(out) && ui.in.wheel) app.log_scroll += ui.in.wheel / 120.0f * 3;
    if (app.log_scroll < 0) app.log_scroll = 0;
    if (app.log_scroll > maxscroll) app.log_scroll = (float)maxscroll;
    int last = app.nlog - 1 - (int)app.log_scroll;
    int first = last - visible + 1;
    if (first < 0) first = 0;
    int y = out.y + PX(14);
    for (int i = first; i <= last && i < app.nlog; i++) {
        const char *s = app.logbuf[i];
        uint32_t col = t->text;
        if (s[0] == '>') col = t->accent;
        else if (strncmp(s, "error", 5) == 0) col = t->danger;
        text_mid(cv, F_MONO, PF(13), out.x + PX(18), y + lh / 2, s, col, 255);
        y += lh;
    }
    cv_set_clip(cv, c);
    if (ui_field(2, input, app.console_in, sizeof app.console_in, "Type a command or expression, e.g. solve x^2-2", FIELD_SMALL)) {}
    if (ui.focus == 2) {
        if (ui.enter_id == 2 && app.console_in[0]) {
            console_exec(app.console_in);
            if (app.nhist < 40) snprintf(app.hist[app.nhist++], 256, "%s", app.console_in);
            else { memmove(app.hist[0], app.hist[1], 256 * 39); snprintf(app.hist[39], 256, "%s", app.console_in); }
            app.hist_pos = app.nhist;
            app.console_in[0] = 0;
            ui.cur = ui.anc = 0;
        }
        if (ui.nav != 0 && app.nhist > 0) {
            app.hist_pos += ui.nav;
            if (app.hist_pos < 0) app.hist_pos = 0;
            if (app.hist_pos >= app.nhist) { app.hist_pos = app.nhist; app.console_in[0] = 0; }
            else snprintf(app.console_in, sizeof app.console_in, "%s", app.hist[app.hist_pos]);
            ui.cur = ui.anc = (int)strlen(app.console_in);
        }
    }
}

void sidebar_draw(void)
{
    const Theme *t = theme_cur();
    Canvas *cv = ui.cv;
    Rect s = ui.side;
    cv_set_clip(cv, s);
    cv_vgrad(cv, s, mix(t->panel, t->bg_top, 0.35f), t->panel);
    cv_fill(cv, R(s.x + s.w - 1, s.y, 1, s.h), t->border, 255);
    int th = PX(46);
    static const char *tabs[3] = { "Expressions", "Tools", "Console" };
    int tw = s.w / 3;
    for (int i = 0; i < 3; i++) {
        Rect r = R(s.x + i * tw, s.y, tw, th);
        bool hot = ui_hover(r);
        if (hot) ui.cursor_kind = CUR_HAND;
        if (hot && ui.in.pressed) ui.press_id = 9000 + i;
        if (ui.in.released && ui.press_id == 9000 + i) { ui.press_id = 0; if (hot) app.tab = i; }
        bool on = app.tab == i;
        text_center(cv, on ? F_BOLD : F_UI, PF(14), r, tabs[i], on ? t->text : (hot ? t->text : t->dim), 255);
        if (on) cv_rrect_grad(cv, (float)(r.x + PX(14)), (float)(r.y + r.h - PX(3)), (float)(r.w - PX(28)), PF(3), PF(1.5f), t->accent, t->accent2, 255);
    }
    cv_fill(cv, R(s.x, s.y + th - 1, s.w, 1), t->border, 255);
    Rect c = R(s.x, s.y + th, s.w, s.h - th);
    if (app.tab == TAB_EXPR) expressions(c);
    else if (app.tab == TAB_TOOLS) tools_tab(c);
    else console_tab(c);
    cv_reset_clip(cv);
}
