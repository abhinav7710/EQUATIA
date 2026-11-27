#ifndef APP_H
#define APP_H

#include "gfx.h"
#include "expr.h"
#include "numeric.h"

#define MAXROWS 160
#define MAXPINS 64
#define MAXSPECIAL 700
#define MAXLOG 400

typedef struct {
    double cx, cy;
    double sx, sy;
} View;

typedef struct {
    const char *name;
    uint32_t bg_top, bg_bottom, grid_minor, grid_major, axis, label;
    uint32_t panel, panel_hi, field, field_focus, text, dim, accent, accent2, border, danger, ok;
    bool dark;
} Theme;

enum { ST_SOLID, ST_DASHED, ST_DOTTED };

typedef struct {
    char text[512];
    Parsed p;
    bool compiled;
    uint32_t color;
    int style;
    float width;
    bool visible;
    double value;
    bool has_value;
    double pmin, pmax, pstep, pspeed;
    bool playing;
    int pdir;
    char smin[24], smax[24];
    bool info_on, info_ok;
    DomainRange dr;
    char xr[100], yr[100];
    double t0, t1;
    bool lines;
    int fast;
    uint64_t missing;
} Row;

typedef struct {
    bool grid, minor, numbers, axes, deg, polar, lock, glow, special, pi_ticks, hover;
    int theme;
    float ui_scale;
    float line_w;
} Settings;

typedef struct {
    double x, y;
} Pin;

enum { SP_ROOT, SP_MAX, SP_MIN, SP_CROSS, SP_YINT };

typedef struct {
    double x, y;
    int kind;
    int row, row2;
} Special;

enum { TAB_EXPR, TAB_TOOLS, TAB_CONSOLE };

typedef struct {
    bool tan_on;
    double tan_x;
    bool int_on;
    double int_a, int_b;
    int int_method, int_n;
    char tan_buf[32], a_buf[32], b_buf[32], n_buf[16];
    double tab_x0, tab_dx;
    int tab_n;
    char tab_x0_buf[32], tab_dx_buf[32];
    int reg_model;
    int reg_row;
    char reg_out[200];
    char reg_eq[200];
    double reg_r2;
    bool reg_ok;
} Tools;

typedef struct {
    Row *rows;
    int nrows;
    View view, target;
    View home;
    int sel;
    Settings set;
    int tab;
    int sidebar_w;
    float scroll;
    float tools_scroll;
    bool sidebar_open;
    bool gallery, help, settings, keypad;
    float gallery_scroll;
    Pin pins[MAXPINS];
    int npins;
    Special special[MAXSPECIAL];
    int nspecial;
    bool special_dirty;
    bool dirty;
    bool animating;
    Tools tools;
    char toast[160];
    double toast_until;
    double now;
    char **undo;
    int nundo, undo_pos;
    char logbuf[MAXLOG][200];
    int nlog;
    float log_scroll;
    char console_in[256];
    char hist[40][256];
    int nhist, hist_pos;
    double ans;
    char file[200];
    char export_name[200];
    bool quit;
    bool splash;
    double splash_t;
    int theme_anim;
    bool shot_mode;
} App;

extern App app;
extern const Theme themes[3];
extern const uint32_t palette[10];
extern float g_scale;

#define PX(v) ((int)((v) * g_scale + 0.5f))
#define PF(v) ((float)(v) * g_scale)

typedef struct {
    const char *name;
    const char *about;
    const char *rows[14];
    double view[4];
} Preset;

extern const Preset presets[];
extern const int npresets;

const Theme *theme_cur(void);
void app_init(void);
void app_shutdown(void);
int app_add_row(const char *text, int at);
void app_delete_row(int i);
void app_set_text(int i, const char *text);
void app_clear_rows(void);
void app_compile_all(void);
void app_env_sync(void);
void app_commit_row(int i);
uint32_t app_next_color(void);
void app_undo_push(void);
void app_undo(void);
void app_redo(void);
void app_toast(const char *msg);
void app_update(double dt, double now);
bool app_save(const char *path);
bool app_load(const char *path);
void app_load_preset(int idx, bool append);
void app_set_deg(bool deg);
int app_tool_row(void);
int app_add_slider_for(int row_index, uint64_t missing);
bool row_is_plottable(const Row *r);
bool row_is_function(const Row *r);
double row_eval_y(const Row *r, double x);
double row_eval_x(const Row *r, double y);
bool row_restrict_ok(const Row *r);
void row_restrict_range(const Row *r, int slot, double *lo, double *hi);
void row_analyze(Row *r);

void view_set_range(View *v, double x0, double x1, double y0, double y1, int w, int h);
void view_zoom_at(View *v, double px, double py, double fx, double fy, int w, int h);
void view_pan(View *v, double dx, double dy);
void view_home(void);
void view_fit_content(int w, int h);
double view_x(const View *v, double px, int w);
double view_y(const View *v, double py, int h);
double view_px(const View *v, double x, int w);
double view_py(const View *v, double y, int h);

void log_line(const char *fmt, ...);
void console_exec(const char *line);
void console_welcome(void);
bool regress(int model, const double *xs, const double *ys, int n, char *eq, int cap, double *r2);

void plot_render(Canvas *cv, const View *v, bool fast, bool draw_tools);
int plot_nearest(const View *v, int w, int h, double mx, double my, double *wx, double *wy, double *slope, bool *has_slope, double maxdist);
void plot_specials(const View *v, int w, int h);
double tool_integral(const Row *r, double a, double b, int method, int n);
bool tool_tangent(const Row *r, double x0, double *y0, double *m, double *f2);
void plot_thumb(Canvas *cv, const Preset *p);
void plot_background(Canvas *cv, const View *v);
void plot_grid(Canvas *cv, const View *v);
void app_row_color_for_theme(uint32_t c, uint32_t *out);

#endif
