#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "ui.h"

#define SESSION_FILE "equatia_session.eqt"

static void input_reset_transient(Input *in)
{
    in->pressed = in->released = in->rpressed = in->rreleased = in->dbl = false;
    in->wheel = 0;
    in->nkeys = 0;
    in->text[0] = 0;
}

static void input_feed(Input *in, const Event *e)
{
    in->mods = e->mods;
    switch (e->type) {
    case EV_MOVE:
        in->mx = e->x; in->my = e->y;
        break;
    case EV_DOWN:
        in->mx = e->x; in->my = e->y;
        if (e->button == 1) { in->down = in->pressed = true; in->dbl = e->key == 1; }
        else if (e->button == 2) in->rdown = in->rpressed = true;
        break;
    case EV_UP:
        in->mx = e->x; in->my = e->y;
        if (e->button == 1) { in->down = false; in->released = true; }
        else if (e->button == 2) { in->rdown = false; in->rreleased = true; }
        break;
    case EV_WHEEL:
        in->mx = e->x; in->my = e->y;
        in->wheel += e->wheel;
        break;
    case EV_KEY:
        if (in->nkeys < 32) { in->keys[in->nkeys] = e->key; in->kmods[in->nkeys] = e->mods; in->nkeys++; }
        break;
    case EV_CHAR: {
        size_t l = strlen(in->text);
        if (l + strlen(e->text) < sizeof in->text) strcat(in->text, e->text);
        break;
    }
    case EV_LEAVE:
        in->mx = -1000; in->my = -1000;
        break;
    default: break;
    }
}

static void default_scene(void)
{
    app_add_row("y=2*sin(x)", -1);
    app_add_row("y=0.25*x^2-3", -1);
    app_add_row("x^2+y^2=9", -1);
    app_compile_all();
    app_undo_push();
}

static void frame(Canvas *screen, Input *in, double now, double dt)
{
    app_update(dt, now);
    ui_frame(screen, in);
}

static void run_script(const char *path, Canvas *screen, Input *in, double *now)
{
    FILE *f = fopen(path, "r");
    if (!f) { fprintf(stderr, "cannot open script %s\n", path); return; }
    char line[512];
    while (fgets(line, sizeof line, f)) {
        char *nl = strchr(line, '\n');
        if (nl) *nl = 0;
        char cmd[32] = "";
        int a = 0, b = 0, c = 0, d = 0;
        char rest[480] = "";
        if (sscanf(line, "%31s", cmd) != 1) continue;
        const char *args = line + strlen(cmd);
        while (*args == ' ') args++;
        snprintf(rest, sizeof rest, "%s", args);
        Event e;
        memset(&e, 0, sizeof e);
        input_reset_transient(in);
        if (!strcmp(cmd, "size")) {
            sscanf(args, "%d %d", &a, &b);
            cv_resize(screen, a, b);
            in->w = a; in->h = b;
        } else if (!strcmp(cmd, "preset")) {
            sscanf(args, "%d", &a);
            app_load_preset(a, false);
        } else if (!strcmp(cmd, "rows")) {
            app_clear_rows();
            char *p = rest;
            while (p && *p) {
                char *sep = strstr(p, " || ");
                if (sep) *sep = 0;
                app_add_row(p, -1);
                p = sep ? sep + 4 : NULL;
            }
            app_compile_all();
        } else if (!strcmp(cmd, "theme")) {
            sscanf(args, "%d", &a);
            app.set.theme = a % 3;
            app.dirty = true;
        } else if (!strcmp(cmd, "set")) {
            char key[32];
            sscanf(args, "%31s %d", key, &a);
            if (!strcmp(key, "polar")) app.set.polar = a;
            else if (!strcmp(key, "grid")) app.set.grid = a;
            else if (!strcmp(key, "deg")) app_set_deg(a);
            else if (!strcmp(key, "glow")) app.set.glow = a;
            else if (!strcmp(key, "pi")) app.set.pi_ticks = a;
            else if (!strcmp(key, "tab")) app.tab = a;
            else if (!strcmp(key, "keypad")) app.keypad = a;
            else if (!strcmp(key, "gallery")) app.gallery = a;
            else if (!strcmp(key, "help")) app.help = a;
            else if (!strcmp(key, "settings")) app.settings = a;
            else if (!strcmp(key, "tan")) { app.tools.tan_on = a; }
            else if (!strcmp(key, "int")) { app.tools.int_on = a; }
            app.dirty = true;
        } else if (!strcmp(cmd, "view")) {
            double x0, x1, y0, y1;
            if (sscanf(args, "%lf %lf %lf %lf", &x0, &x1, &y0, &y1) == 4) {
                view_set_range(&app.view, x0, x1, y0, y1, ui.graph.w > 0 ? ui.graph.w : 800, ui.graph.h > 0 ? ui.graph.h : 600);
                app.target = app.view;
                app.dirty = true;
            }
        } else if (!strcmp(cmd, "move")) {
            sscanf(args, "%d %d", &a, &b);
            e.type = EV_MOVE; e.x = a; e.y = b;
            input_feed(in, &e);
        } else if (!strcmp(cmd, "click") || !strcmp(cmd, "rclick")) {
            sscanf(args, "%d %d", &a, &b);
            bool right = cmd[0] == 'r';
            e.x = a; e.y = b; e.button = right ? 2 : 1;
            e.type = EV_MOVE;
            input_feed(in, &e);
            frame(screen, in, *now += 0.016, 0.016);
            input_reset_transient(in);
            e.type = EV_DOWN;
            input_feed(in, &e);
            frame(screen, in, *now += 0.016, 0.016);
            input_reset_transient(in);
            e.type = EV_UP;
            input_feed(in, &e);
        } else if (!strcmp(cmd, "drag")) {
            sscanf(args, "%d %d %d %d", &a, &b, &c, &d);
            e.x = a; e.y = b; e.button = 1;
            e.type = EV_MOVE; input_feed(in, &e);
            frame(screen, in, *now += 0.016, 0.016);
            input_reset_transient(in);
            e.type = EV_DOWN; input_feed(in, &e);
            frame(screen, in, *now += 0.016, 0.016);
            input_reset_transient(in);
            for (int i = 1; i <= 8; i++) {
                e.type = EV_MOVE; e.x = a + (c - a) * i / 8; e.y = b + (d - b) * i / 8;
                input_feed(in, &e);
                frame(screen, in, *now += 0.016, 0.016);
                input_reset_transient(in);
            }
            e.type = EV_UP; input_feed(in, &e);
        } else if (!strcmp(cmd, "wheel")) {
            sscanf(args, "%d %d %d", &a, &b, &c);
            e.type = EV_WHEEL; e.x = a; e.y = b; e.wheel = c;
            input_feed(in, &e);
        } else if (!strcmp(cmd, "type")) {
            e.type = EV_CHAR;
            for (const char *p = rest; *p; p++) {
                e.text[0] = *p; e.text[1] = 0;
                input_feed(in, &e);
            }
        } else if (!strcmp(cmd, "key")) {
            char name[32];
            int mods = 0;
            sscanf(args, "%31s %d", name, &mods);
            int key = 0;
            if (!strcmp(name, "enter")) key = KEY_ENTER;
            else if (!strcmp(name, "backspace")) key = KEY_BACKSPACE;
            else if (!strcmp(name, "left")) key = KEY_LEFT;
            else if (!strcmp(name, "right")) key = KEY_RIGHT;
            else if (!strcmp(name, "up")) key = KEY_UP;
            else if (!strcmp(name, "down")) key = KEY_DOWN;
            else if (!strcmp(name, "esc")) key = KEY_ESC;
            else if (!strcmp(name, "tab")) key = KEY_TAB;
            else key = name[0];
            e.type = EV_KEY; e.key = key; e.mods = mods;
            input_feed(in, &e);
        } else if (!strcmp(cmd, "wait")) {
            double secs = atof(args);
            for (double t = 0; t < secs; t += 0.016) {
                frame(screen, in, *now += 0.016, 0.016);
                input_reset_transient(in);
            }
        } else if (!strcmp(cmd, "console")) {
            console_exec(rest);
        } else if (!strcmp(cmd, "shot")) {
            frame(screen, in, *now += 0.016, 0.016);
            for (int i = 0; i < 60 && ui.redo; i++) { input_reset_transient(in); frame(screen, in, *now += 0.016, 0.016); }
            png_save(rest, screen->px, screen->w, screen->h);
            printf("wrote %s\n", rest);
            continue;
        } else if (cmd[0] == '#') {
            continue;
        }
        frame(screen, in, *now += 0.016, 0.016);
        for (int i = 0; i < 4 && ui.redo; i++) { input_reset_transient(in); frame(screen, in, *now += 0.016, 0.016); }
    }
    fclose(f);
}

static void usage(void)
{
    printf("EQUATIA - graphing calculator written in C\n\n"
           "usage: equatia [file.eqt] [options]\n"
           "  --shot out.png     render one frame to a PNG and exit (headless)\n"
           "  --size WxH         window or screenshot size (default 1400x860)\n"
           "  --preset N         start with gallery preset N\n"
           "  --theme N          0 Aurora, 1 Paper, 2 Blueprint\n"
           "  --script file      run a UI script headlessly (see docs)\n"
           "  --scale F          UI scale factor\n"
           "  --fresh            ignore the saved session\n"
           "  --list-presets     print the gallery names\n");
}

int main(int argc, char **argv)
{
    int width = 1400, height = 860;
    const char *shot = NULL, *script = NULL, *file = NULL;
    int preset = -1, theme = -1;
    bool fresh = false;
    float scale_arg = 0;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--help") || !strcmp(argv[i], "-h")) { usage(); return 0; }
        else if (!strcmp(argv[i], "--shot") && i + 1 < argc) shot = argv[++i];
        else if (!strcmp(argv[i], "--size") && i + 1 < argc) sscanf(argv[++i], "%dx%d", &width, &height);
        else if (!strcmp(argv[i], "--preset") && i + 1 < argc) preset = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--theme") && i + 1 < argc) theme = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--script") && i + 1 < argc) script = argv[++i];
        else if (!strcmp(argv[i], "--scale") && i + 1 < argc) scale_arg = (float)atof(argv[++i]);
        else if (!strcmp(argv[i], "--fresh")) fresh = true;
        else if (!strcmp(argv[i], "--list-presets")) { for (int k = 0; k < npresets; k++) printf("%2d  %s\n", k, presets[k].name); return 0; }
        else if (argv[i][0] != '-') file = argv[i];
    }
    app_init();
    ui_init();
    bool headless = shot || script;
    float base = headless ? (scale_arg > 0 ? scale_arg : 1.0f) : (scale_arg > 0 ? scale_arg : 1.0f);
    bool loaded = false;
    if (file) loaded = app_load(file);
    if (!loaded && !fresh && !headless) loaded = app_load(SESSION_FILE);
    if (!headless && !plat_open(width, height, "EQUATIA \xE2\x80\x94 graphing calculator in C")) {
        fprintf(stderr, "could not open a window\n");
        return 1;
    }
    if (!headless && scale_arg <= 0) base = plat_dpi_scale();
    g_scale = base;
    if (!loaded) default_scene();
    if (preset >= 0) app_load_preset(preset, false);
    if (theme >= 0) app.set.theme = theme % 3;
    app_undo_push();
    if (!headless) app.splash = !loaded;
    Canvas screen;
    cv_init(&screen, width, height);
    Input in;
    memset(&in, 0, sizeof in);
    in.mx = in.my = -1000;
    double now = 0;
    if (headless) {
        app.shot_mode = true;
        frame(&screen, &in, now += 0.016, 0.016);
        if (script) run_script(script, &screen, &in, &now);
        if (shot) {
            for (int i = 0; i < 60; i++) {
                input_reset_transient(&in);
                frame(&screen, &in, now += 0.016, 0.016);
                if (!ui.redo && !app.animating) break;
            }
            png_save(shot, screen.px, screen.w, screen.h);
            printf("wrote %s (%dx%d)\n", shot, screen.w, screen.h);
        }
        cv_free(&screen);
        app_shutdown();
        return 0;
    }
    double last = plat_time();
    bool running = true;
    double last_save = last;
    while (running) {
        int timeout = ui_animating() ? 4 : (ui.focus ? 250 : 1000);
        Event e;
        if (plat_wait(&e, timeout)) {
            do {
                if (e.type == EV_QUIT) running = false;
                else if (e.type == EV_RESIZE) {
                    in.w = e.w; in.h = e.h;
                    cv_resize(&screen, e.w, e.h);
                } else input_feed(&in, &e);
            } while (plat_wait(&e, 0));
        }
        double t = plat_time();
        double dt = t - last;
        last = t;
        int w, h;
        plat_get_size(&w, &h);
        if (w != screen.w || h != screen.h) cv_resize(&screen, w, h);
        frame(&screen, &in, t, dt);
        input_reset_transient(&in);
        plat_present(screen.px, screen.w, screen.h);
        plat_cursor(ui_cursor());
        for (int i = 0; i < 40 && ui.redo; i++) {
            frame(&screen, &in, plat_time(), 0.001);
            plat_present(screen.px, screen.w, screen.h);
        }
        if (t - last_save > 20.0) { app_save(SESSION_FILE); last_save = t; }
    }
    app_save(SESSION_FILE);
    plat_close();
    cv_free(&screen);
    app_shutdown();
    return 0;
}
