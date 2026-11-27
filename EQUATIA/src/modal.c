#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ui.h"

#define THUMB_W 340
#define THUMB_H 210

static bool thumb_ok[32];
static int thumb_scale_key;

static void dim_screen(void)
{
    cv_fill(ui.cv, R(0, 0, ui.cv->w, ui.cv->h), 0x02040C, 170);
}

static void panel(Rect r, float rad)
{
    const Theme *t = theme_cur();
    cv_shadow(ui.cv, (float)r.x, (float)r.y + PF(8), (float)r.w, (float)r.h, rad, PF(36), 190);
    cv_rrect(ui.cv, (float)r.x, (float)r.y, (float)r.w, (float)r.h, rad, t->panel, 255);
    cv_rrect_stroke(ui.cv, (float)r.x, (float)r.y, (float)r.w, (float)r.h, rad, 1.2f, t->border, 255);
}

static void ensure_thumbs(void)
{
    int key = (int)(g_scale * 100);
    if (key != thumb_scale_key) {
        for (int i = 0; i < 32; i++) { if (ui.thumbs[i].px) cv_free(&ui.thumbs[i]); thumb_ok[i] = false; }
        thumb_scale_key = key;
    }
    int made = 0;
    for (int i = 0; i < npresets && made < 2; i++) {
        if (thumb_ok[i]) continue;
        cv_init(&ui.thumbs[i], PX(THUMB_W), PX(THUMB_H));
        plot_thumb(&ui.thumbs[i], &presets[i]);
        thumb_ok[i] = true;
        made++;
    }
    for (int i = 0; i < npresets; i++) if (!thumb_ok[i]) { ui.redo = true; break; }
}

static void gallery(void)
{
    const Theme *t = theme_cur();
    Canvas *cv = ui.cv;
    dim_screen();
    int pw = cv->w - PX(80);
    if (pw > PX(1120)) pw = PX(1120);
    int ph = cv->h - PX(80);
    Rect p = R((cv->w - pw) / 2, (cv->h - ph) / 2, pw, ph);
    panel(p, PF(20));
    ensure_thumbs();
    text_mid(cv, F_TITLE, PF(24), p.x + PX(28), p.y + PX(34), "Gallery", t->text, 255);
    text_mid(cv, F_UI, PF(13), p.x + PX(28) + text_width(F_TITLE, PF(24), "Gallery") + PX(16), p.y + PX(36), "Click to open  \xC2\xB7  Ctrl+click to add to your graph  \xC2\xB7  every card is drawn live by the engine", t->dim, 255);
    Rect close = R(p.x + p.w - PX(52), p.y + PX(14), PX(36), PX(36));
    if (ui_button(9500, close, "\xE2\x9C\x95", F_UI, PF(15), 2)) app.gallery = false;
    Rect area = R(p.x + PX(20), p.y + PX(70), p.w - PX(40), p.h - PX(90));
    cv_set_clip(cv, area);
    int gap = PX(16);
    int cols = (area.w + gap) / (PX(THUMB_W) + gap);
    if (cols < 1) cols = 1;
    int cw = (area.w - gap * (cols - 1)) / cols;
    int ch = cw * THUMB_H / THUMB_W + PX(62);
    int rows = (npresets + cols - 1) / cols;
    int total = rows * (ch + gap);
    if (ui_hover(area) && ui.in.wheel) app.gallery_scroll -= ui.in.wheel * 0.6f * g_scale;
    float maxs = (float)(total - area.h);
    if (maxs < 0) maxs = 0;
    if (app.gallery_scroll > maxs) app.gallery_scroll = maxs;
    if (app.gallery_scroll < 0) app.gallery_scroll = 0;
    for (int i = 0; i < npresets; i++) {
        int rr = i / cols, cc = i % cols;
        Rect r = R(area.x + cc * (cw + gap), area.y + rr * (ch + gap) - (int)app.gallery_scroll, cw, ch);
        if (r.y + r.h < area.y || r.y > area.y + area.h) continue;
        bool hot = ui_hover(r);
        if (hot) ui.cursor_kind = CUR_HAND;
        cv_shadow(cv, (float)r.x, (float)r.y + PF(4), (float)r.w, (float)r.h, PF(14), PF(16), hot ? 150 : 80);
        cv_rrect(cv, (float)r.x, (float)r.y, (float)r.w, (float)r.h, PF(14), hot ? t->panel_hi : mix(t->panel, t->panel_hi, 0.5f), 255);
        cv_rrect_stroke(cv, (float)r.x, (float)r.y, (float)r.w, (float)r.h, PF(14), hot ? 1.8f : 1.0f, hot ? t->accent : t->border, 255);
        Rect th = R(r.x + PX(8), r.y + PX(8), r.w - PX(16), r.w * THUMB_H / THUMB_W - PX(16) * THUMB_H / THUMB_W);
        if (thumb_ok[i]) {
            Rect old = cv->clip;
            cv_set_clip(cv, rect_isect(th, old));
            for (int y = th.y; y < th.y + th.h; y++) {
                int sy = (y - th.y) * ui.thumbs[i].h / th.h;
                if (sy >= ui.thumbs[i].h) sy = ui.thumbs[i].h - 1;
                for (int x = th.x; x < th.x + th.w; x++) {
                    int sx = (x - th.x) * ui.thumbs[i].w / th.w;
                    if (x < cv->clip.x || x >= cv->clip.x + cv->clip.w || y < cv->clip.y || y >= cv->clip.y + cv->clip.h) continue;
                    cv->px[(size_t)y * cv->w + x] = ui.thumbs[i].px[(size_t)sy * ui.thumbs[i].w + sx];
                }
            }
            cv->clip = old;
            cv_rrect_stroke(cv, (float)th.x, (float)th.y, (float)th.w, (float)th.h, PF(8), 1, t->border, 255);
        } else {
            cv_rrect(cv, (float)th.x, (float)th.y, (float)th.w, (float)th.h, PF(8), t->field, 255);
            text_center(cv, F_UI, PF(12), th, "rendering...", t->dim, 255);
        }
        text_mid(cv, F_BOLD, PF(14.5f), r.x + PX(14), r.y + r.h - PX(36), presets[i].name, t->text, 255);
        text_mid(cv, F_UI, PF(11.5f), r.x + PX(14), r.y + r.h - PX(17), presets[i].about, t->dim, 255);
        if (hot && ui.in.pressed) ui.press_id = 9600 + i;
        if (ui.in.released && ui.press_id == 9600 + i) {
            ui.press_id = 0;
            if (hot) {
                app_load_preset(i, (ui.in.mods & MOD_CTRL) != 0);
                app.animating = true;
                app.gallery = false;
                app.tab = TAB_EXPR;
                char msg[160];
                snprintf(msg, sizeof msg, "Opened \xE2\x80\x9C%s\xE2\x80\x9D", presets[i].name);
                app_toast(msg);
            }
        }
    }
    cv_reset_clip(cv);
    if (ui.in.pressed && !rect_has(p, ui.in.mx, ui.in.my)) app.gallery = false;
    for (int k = 0; k < ui.in.nkeys; k++) if (ui.in.keys[k] == KEY_ESC) app.gallery = false;
}

static const char *help_left[] = {
    "TYPING MATH",
    "y = x^2 - 3x + 1          explicit function",
    "x^2 + y^2 = 9              implicit curve",
    "y > sin(x)                 shaded inequality",
    "-2 < x < 2                 chained inequality",
    "(cos(t), sin(t))           parametric, t from -10 to 10",
    "r = 1 + cos(theta)         polar curve",
    "(2, 3)    [(1,2),(3,5)]    points and point lists",
    "f(x) = x^2    g(x) = f(x)+1   your own functions",
    "a = 2                      creates a slider",
    "y = x {x > 0}              restrict any graph",
    "y = {x<0: -x, x}           piecewise functions",
    "sum(k, k, 1, 10)           sums and products",
    "int(x^2, x, 0, 3)          definite integrals",
    "deriv(sin(x))              derivative of an expression",
    "|x|  5!  2pi  3x  (x+1)(x-1)   shorthand works",
    "sin^2(x)   sin^-1(x)   log(x, 2)   sqrt(x)",
};

static const char *help_right[] = {
    "MOUSE",
    "drag                       pan with inertia",
    "wheel                      smooth zoom at cursor",
    "ctrl+wheel / shift+wheel   stretch x or y only",
    "drag near axis numbers     rescale that axis",
    "right-drag / shift+drag    zoom to a box",
    "hover a curve              coordinates and slope",
    "click a curve              pin a point",
    "right-click colour dot     style, width, dashes",
    "",
    "KEYS",
    "arrows  + -  0  F          pan, zoom, home, fit",
    "G  T                       grid, theme",
    "ctrl+Z  ctrl+Y             undo, redo",
    "ctrl+S  ctrl+E             save workspace, export PNG",
    "ctrl+K   F1                gallery, this help",
    "Up/Down/Enter              move between rows",
};

static void help(void)
{
    const Theme *t = theme_cur();
    Canvas *cv = ui.cv;
    dim_screen();
    int pw = cv->w - PX(80);
    if (pw > PX(1080)) pw = PX(1080);
    int ph = PX(560);
    if (ph > cv->h - PX(60)) ph = cv->h - PX(60);
    Rect p = R((cv->w - pw) / 2, (cv->h - ph) / 2, pw, ph);
    panel(p, PF(20));
    text_mid(cv, F_TITLE, PF(24), p.x + PX(28), p.y + PX(34), "EQUATIA quick guide", t->text, 255);
    Rect close = R(p.x + p.w - PX(52), p.y + PX(14), PX(36), PX(36));
    if (ui_button(9501, close, "\xE2\x9C\x95", F_UI, PF(15), 2)) app.help = false;
    cv_set_clip(cv, R(p.x, p.y + PX(60), p.w, p.h - PX(70)));
    int colw = (p.w - PX(70)) / 2;
    const char **cols[2] = { help_left, help_right };
    int counts[2] = { (int)(sizeof help_left / sizeof help_left[0]), (int)(sizeof help_right / sizeof help_right[0]) };
    for (int c = 0; c < 2; c++) {
        int y = p.y + PX(84);
        for (int i = 0; i < counts[c]; i++) {
            const char *s = cols[c][i];
            bool head = i == 0 || (c == 1 && strcmp(s, "KEYS") == 0);
            float x0 = (float)(p.x + PX(28) + c * (colw + PX(14)));
            if (head) text_mid(cv, F_BOLD, PF(12.5f), x0, y, s, t->accent, 255);
            else {
                const char *gap = strstr(s, "  ");
                if (gap) {
                    char code[80];
                    int n = (int)(gap - s) > 78 ? 78 : (int)(gap - s);
                    memcpy(code, s, (size_t)n);
                    code[n] = 0;
                    const char *desc = gap;
                    while (*desc == ' ') desc++;
                    text_mid(cv, F_MONO, PF(12.5f), x0, y, code, t->text, 255);
                    text_mid(cv, F_UI, PF(13), x0 + colw * 0.5f, y, desc, t->dim, 255);
                } else text_mid(cv, F_MONO, PF(12.5f), x0, y, s, t->text, 255);
            }
            y += PX(22);
        }
    }
    text_mid(cv, F_UI, PF(12.5f), p.x + PX(28), p.y + p.h - PX(24), "Tools tab: tangents, areas, tables, regression.   Console tab: solve, limits, factor, matrices, statistics and more.", t->dim, 255);
    cv_reset_clip(cv);
    if (ui.in.pressed && !rect_has(p, ui.in.mx, ui.in.my)) app.help = false;
    for (int k = 0; k < ui.in.nkeys; k++) if (ui.in.keys[k] == KEY_ESC || ui.in.keys[k] == KEY_F1) app.help = false;
}

static bool toggle_row(Rect r, const char *label, bool on, int id)
{
    const Theme *t = theme_cur();
    Canvas *cv = ui.cv;
    bool hot = ui_hover(r);
    if (hot) { ui.cursor_kind = CUR_HAND; cv_rrect(cv, (float)r.x, (float)r.y, (float)r.w, (float)r.h, PF(8), t->panel_hi, 255); }
    text_mid(cv, F_UI, PF(13.5f), r.x + PX(12), r.y + r.h * 0.5f, label, t->text, 255);
    int sw = PX(38), sh = PX(20);
    Rect s = R(r.x + r.w - sw - PX(12), r.y + (r.h - sh) / 2, sw, sh);
    cv_rrect(cv, (float)s.x, (float)s.y, (float)s.w, (float)s.h, sh * 0.5f, on ? t->accent : t->border, 255);
    float kx = on ? s.x + s.w - sh * 0.5f : s.x + sh * 0.5f;
    cv_disc(cv, kx, s.y + sh * 0.5f, sh * 0.38f, 0xFFFFFF, 255);
    if (hot && ui.in.pressed) ui.press_id = id;
    if (ui.in.released && ui.press_id == id) { ui.press_id = 0; return hot; }
    return false;
}

static void set_scale(float s)
{
    if (s < 0.7f) s = 0.7f;
    if (s > 2.2f) s = 2.2f;
    app.set.ui_scale = s;
    float base = plat_dpi_scale();
    g_scale = base * s;
    text_cache_flush();
    app.dirty = true;
}

static void settings(void)
{
    const Theme *t = theme_cur();
    Canvas *cv = ui.cv;
    int pw = PX(300);
    int rowh = PX(34);
    int items = 11;
    int ph = items * rowh + PX(210);
    Rect p = R(cv->w - pw - PX(14), ui.top.h + PX(8), pw, ph);
    cv_shadow(cv, (float)p.x, (float)p.y + PF(6), (float)p.w, (float)p.h, PF(16), PF(28), 170);
    cv_rrect(cv, (float)p.x, (float)p.y, (float)p.w, (float)p.h, PF(16), t->panel, 252);
    cv_rrect_stroke(cv, (float)p.x, (float)p.y, (float)p.w, (float)p.h, PF(16), 1.2f, t->border, 255);
    int y = p.y + PX(10);
    struct { const char *l; bool *v; } tg[] = {
        { "Grid", &app.set.grid }, { "Minor grid", &app.set.minor }, { "Axis numbers", &app.set.numbers }, { "Axes", &app.set.axes },
        { "Polar grid", &app.set.polar }, { "Lock 1:1 aspect", &app.set.lock }, { "Axis in multiples of \xCF\x80", &app.set.pi_ticks },
        { "Neon glow", &app.set.glow }, { "Special points", &app.set.special }, { "Hover trace", &app.set.hover },
    };
    for (size_t i = 0; i < sizeof tg / sizeof tg[0]; i++) {
        if (toggle_row(R(p.x + PX(6), y, p.w - PX(12), rowh), tg[i].l, *tg[i].v, 9700 + (int)i)) {
            *tg[i].v = !*tg[i].v;
            if (tg[i].v == &app.set.lock && app.set.lock) { app.target.sy = app.target.sx; app.animating = true; }
            app.dirty = true;
            app.special_dirty = true;
        }
        y += rowh;
    }
    if (toggle_row(R(p.x + PX(6), y, p.w - PX(12), rowh), "Degrees (trig)", app.set.deg, 9720)) app_set_deg(!app.set.deg);
    y += rowh + PX(6);
    char buf[64];
    snprintf(buf, sizeof buf, "Theme: %s", t->name);
    if (ui_button(9730, R(p.x + PX(12), y, p.w - PX(24), PX(34)), buf, F_BOLD, PF(13.5f), 0)) { app.set.theme = (app.set.theme + 1) % 3; app.dirty = true; text_cache_flush(); }
    y += PX(42);
    snprintf(buf, sizeof buf, "UI size  %d%%", (int)(app.set.ui_scale * 100 + 0.5f));
    text_mid(cv, F_UI, PF(13.5f), p.x + PX(14), y + PX(17), buf, t->text, 255);
    if (ui_button(9731, R(p.x + p.w - PX(92), y, PX(36), PX(34)), "\xE2\x88\x92", F_BOLD, PF(16), 0)) set_scale(app.set.ui_scale - 0.1f);
    if (ui_button(9732, R(p.x + p.w - PX(50), y, PX(36), PX(34)), "+", F_BOLD, PF(16), 0)) set_scale(app.set.ui_scale + 0.1f);
    y += PX(42);
    snprintf(buf, sizeof buf, "Line weight  %.1f", app.set.line_w);
    text_mid(cv, F_UI, PF(13.5f), p.x + PX(14), y + PX(17), buf, t->text, 255);
    if (ui_button(9733, R(p.x + p.w - PX(92), y, PX(36), PX(34)), "\xE2\x88\x92", F_BOLD, PF(16), 0)) { if (app.set.line_w > 0.6f) app.set.line_w -= 0.2f; app.dirty = true; }
    if (ui_button(9734, R(p.x + p.w - PX(50), y, PX(36), PX(34)), "+", F_BOLD, PF(16), 0)) { if (app.set.line_w < 3.0f) app.set.line_w += 0.2f; app.dirty = true; }
    y += PX(44);
    int bw = (p.w - PX(36)) / 2;
    if (ui_button(9735, R(p.x + PX(12), y, bw, PX(32)), "Reset view", F_UI, PF(13), 0)) view_home();
    if (ui_button(9736, R(p.x + PX(24) + bw, y, bw, PX(32)), "Clear pins", F_UI, PF(13), 0)) { app.npins = 0; app.dirty = true; }
    if (ui.in.pressed && !rect_has(p, ui.in.mx, ui.in.my) && ui.in.my > ui.top.h) app.settings = false;
    for (int k = 0; k < ui.in.nkeys; k++) if (ui.in.keys[k] == KEY_ESC) app.settings = false;
}

static void style_popup(void)
{
    const Theme *t = theme_cur();
    Canvas *cv = ui.cv;
    int i = ui.style_row;
    if (i < 0 || i >= app.nrows) { ui.style_row = -1; return; }
    Row *r = &app.rows[i];
    Rect p = ui.style_rect;
    cv_shadow(cv, (float)p.x, (float)p.y + PF(6), (float)p.w, (float)p.h, PF(14), PF(26), 170);
    cv_rrect(cv, (float)p.x, (float)p.y, (float)p.w, (float)p.h, PF(14), t->panel, 255);
    cv_rrect_stroke(cv, (float)p.x, (float)p.y, (float)p.w, (float)p.h, PF(14), 1.2f, t->border, 255);
    text_mid(cv, F_BOLD, PF(12.5f), p.x + PX(14), p.y + PX(20), "COLOUR", t->dim, 255);
    for (int k = 0; k < 10; k++) {
        int cx = p.x + PX(14) + (k % 5) * PX(44), cy = p.y + PX(36) + (k / 5) * PX(40);
        Rect sw = R(cx, cy, PX(36), PX(34));
        bool hot = ui_hover(sw);
        cv_rrect(cv, (float)sw.x, (float)sw.y, (float)sw.w, (float)sw.h, PF(9), palette[k], 255);
        if (r->color == palette[k]) cv_rrect_stroke(cv, (float)sw.x - 2, (float)sw.y - 2, (float)sw.w + 4, (float)sw.h + 4, PF(11), 2, t->text, 255);
        if (hot) { ui.cursor_kind = CUR_HAND; if (ui.in.pressed) { r->color = palette[k]; app.dirty = true; } }
    }
    int y = p.y + PX(122);
    static const char *styles[] = { "Solid", "Dashed", "Dotted" };
    int bw = (p.w - PX(40)) / 3;
    for (int k = 0; k < 3; k++)
        if (ui_button(9800 + k, R(p.x + PX(14) + k * (bw + PX(6)), y, bw, PX(30)), styles[k], F_UI, PF(12.5f), r->style == k ? 3 : 0)) { r->style = k; app.dirty = true; }
    y += PX(40);
    char wb[40];
    snprintf(wb, sizeof wb, "Thickness  %.1f", r->width);
    text_mid(cv, F_UI, PF(13), p.x + PX(14), y + PX(15), wb, t->text, 255);
    if (ui_button(9810, R(p.x + p.w - PX(88), y, PX(34), PX(30)), "\xE2\x88\x92", F_BOLD, PF(15), 0)) { if (r->width > 1) r->width -= 0.5f; app.dirty = true; }
    if (ui_button(9811, R(p.x + p.w - PX(48), y, PX(34), PX(30)), "+", F_BOLD, PF(15), 0)) { if (r->width < 8) r->width += 0.5f; app.dirty = true; }
    y += PX(40);
    if (ui_button(9820, R(p.x + PX(14), y, bw, PX(30)), r->visible ? "Hide" : "Show", F_UI, PF(12.5f), 0)) { r->visible = !r->visible; app.dirty = true; ui.style_row = -1; }
    if (ui_button(9821, R(p.x + PX(20) + bw, y, bw, PX(30)), "Copy", F_UI, PF(12.5f), 0)) {
        int at = app_add_row(r->text, i + 1);
        if (at >= 0) { app.rows[at].style = r->style; app.rows[at].width = r->width; app_compile_all(); app_undo_push(); }
        ui.style_row = -1;
    }
    if (ui_button(9822, R(p.x + PX(26) + 2 * bw, y, bw, PX(30)), r->lines ? "Lines on" : "Lines", F_UI, PF(12.5f), r->lines ? 3 : 0)) { r->lines = !r->lines; app.dirty = true; }
    if (ui.in.pressed && !rect_has(p, ui.in.mx, ui.in.my)) { ui.style_row = -1; app_undo_push(); }
}

void keypad_draw(void)
{
    if (!app.keypad) return;
    const Theme *t = theme_cur();
    Canvas *cv = ui.cv;
    static const struct { const char *l, *ins; } keys[] = {
        { "x", "x" }, { "y", "y" }, { "t", "t" }, { "\xCE\xB8", "theta" }, { "\xCF\x80", "pi" }, { "e", "e" },
        { "sin", "sin(" }, { "cos", "cos(" }, { "tan", "tan(" }, { "ln", "ln(" }, { "log", "log(" }, { "\xE2\x88\x9A", "sqrt(" },
        { "|x|", "abs(" }, { "x\xC2\xB2", "^2" }, { "x^y", "^" }, { "a/b", "/" }, { "(", "(" }, { ")", ")" },
        { "7", "7" }, { "8", "8" }, { "9", "9" }, { "\xC3\x97", "*" }, { "\xC3\xB7", "/" }, { "\xE2\x8C\xAB", "\b" },
        { "4", "4" }, { "5", "5" }, { "6", "6" }, { "+", "+" }, { "\xE2\x88\x92", "-" }, { "\xE2\x86\xB5", "\n" },
        { "1", "1" }, { "2", "2" }, { "3", "3" }, { "<", "<" }, { ">", ">" }, { "=", "=" },
        { "0", "0" }, { ".", "." }, { ",", "," }, { "\xE2\x89\xA4", "<=" }, { "\xE2\x89\xA5", ">=" }, { "{ }", "{" },
    };
    int n = (int)(sizeof keys / sizeof keys[0]);
    int cols = 6, bw = PX(52), bh = PX(40), gap = PX(6);
    int rows = n / cols;
    int w = cols * (bw + gap) + gap + PX(8), h = rows * (bh + gap) + gap + PX(8);
    Rect g = ui.graph;
    Rect p = R(g.x + PX(14), g.y + g.h - h - PX(54), w, h);
    ui.keypad_rect = p;
    cv_shadow(cv, (float)p.x, (float)p.y + PF(6), (float)p.w, (float)p.h, PF(16), PF(26), 170);
    cv_rrect(cv, (float)p.x, (float)p.y, (float)p.w, (float)p.h, PF(16), t->panel, 248);
    cv_rrect_stroke(cv, (float)p.x, (float)p.y, (float)p.w, (float)p.h, PF(16), 1.2f, t->border, 255);
    for (int i = 0; i < n; i++) {
        Rect r = R(p.x + PX(8) + gap + (i % cols) * (bw + gap) - gap, p.y + PX(8) + (i / cols) * (bh + gap), bw, bh);
        bool func = i < 18;
        if (ui_button(9900 + i, r, keys[i].l, F_UI, PF(15), func ? 0 : 2)) {
            if (!ui.fbuf) {
                int idx = app.nrows - 1;
                if (idx < 0) idx = app_add_row("", 0);
                ui_focus(1000 + idx);
                ui.fbuf = app.rows[idx].text;
                ui.fcap = (int)sizeof app.rows[0].text;
                ui.cur = ui.anc = (int)strlen(ui.fbuf);
            }
            const char *ins = keys[i].ins;
            if (ins[0] == '\b') {
                if (ui.cur != ui.anc) {
                    int lo = ui.cur < ui.anc ? ui.cur : ui.anc, hi = ui.cur < ui.anc ? ui.anc : ui.cur;
                    memmove(ui.fbuf + lo, ui.fbuf + hi, strlen(ui.fbuf + hi) + 1);
                    ui.cur = ui.anc = lo;
                } else if (ui.cur > 0) {
                    memmove(ui.fbuf + ui.cur - 1, ui.fbuf + ui.cur, strlen(ui.fbuf + ui.cur) + 1);
                    ui.cur--;
                    ui.anc = ui.cur;
                }
            } else if (ins[0] == '\n') {
                if (ui.focus >= 1000 && ui.focus < 1000 + MAXROWS) {
                    int row = ui.focus - 1000;
                    app_commit_row(row);
                    if (row == app.nrows - 1) app_add_row("", app.nrows);
                    app_compile_all();
                    ui_focus(1000 + row + 1);
                    ui.fbuf = app.rows[row + 1].text;
                    ui.cur = ui.anc = (int)strlen(ui.fbuf);
                }
            } else if (ins[0] == '{') {
                ui_insert_text("{}");
                ui.cur--;
                ui.anc = ui.cur;
            } else ui_insert_text(ins);
            app_compile_all();
        }
    }
}

void modals_draw(void)
{
    if (ui.style_row >= 0) { bool b = ui.blocked; ui.blocked = false; style_popup(); ui.blocked = b; }
    if (app.settings) { bool b = ui.blocked; ui.blocked = false; settings(); ui.blocked = b; }
    if (app.gallery) { bool b = ui.blocked; ui.blocked = false; gallery(); ui.blocked = b; }
    if (app.help) { bool b = ui.blocked; ui.blocked = false; help(); ui.blocked = b; }
}

void splash_draw(void)
{
    const Theme *t = theme_cur();
    Canvas *cv = ui.cv;
    double tt = app.splash_t;
    int alpha = tt > 1.4 ? (int)(255 * (1.9 - tt) / 0.5) : 255;
    if (alpha < 0) alpha = 0;
    cv_fill(cv, R(0, 0, cv->w, cv->h), t->bg_top, alpha);
    int cx = cv->w / 2, cy = cv->h / 2;
    float size = PF(72);
    float w = text_width(F_TITLE, size, "EQUATIA");
    float prog = (float)fmin(1.0, tt / 1.1);
    int steps = (int)(300 * prog);
    float px = 0, py = 0;
    for (int i = 0; i <= steps; i++) {
        float u = (float)i / 300.0f * 6.2832f;
        float x = cx + sinf(3 * u + 1.5708f) * w * 0.62f, y = cy - PF(30) + sinf(2 * u) * PF(110);
        if (i) cv_line(cv, px, py, x, y, PF(2.6f), mix(t->accent, t->accent2, (float)i / 300.0f), (int)(alpha * 0.9f));
        px = x; py = y;
    }
    draw_gradient_text(cv, F_TITLE, size, cx - w * 0.5f, cy + PF(100) + PF(20), "EQUATIA", t->accent, t->accent2);
    float tw = text_width(F_UI, PF(16), "Graphing calculator written in C");
    text_baseline(cv, F_UI, PF(16), cx - tw * 0.5f, cy + PF(150), "Graphing calculator written in C", t->dim, alpha);
}
