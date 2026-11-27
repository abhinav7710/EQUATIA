#ifndef UI_H
#define UI_H

#include "app.h"
#include "platform.h"

typedef struct {
    int mx, my;
    bool down, rdown, pressed, released, rpressed, rreleased, dbl;
    int wheel;
    int mods;
    int nkeys;
    int keys[32];
    int kmods[32];
    char text[64];
    int w, h;
} Input;

#define FIELD_MATH 1
#define FIELD_MONO 2
#define FIELD_SMALL 4

typedef struct {
    Input in;
    Canvas *cv;
    Rect graph, side, top;
    bool blocked;
    int press_id;
    int focus;
    int cur, anc;
    float fscroll;
    char *fbuf;
    int fcap;
    bool field_changed;
    int enter_id;
    int cursor_kind;
    int mouse_in_ui;
    int style_row;
    Rect style_rect;
    bool picking;
    double blink0;
    int hist_nav;
    float inertia_x, inertia_y;
    double last_move_t;
    int drag_mode;
    double drag_x0, drag_y0;
    View drag_view;
    bool drag_moved;
    double press_t;
    int hover_row;
    double hover_x, hover_y, hover_slope;
    bool hover_has_slope, hover_valid;
    int hover_special;
    bool box_zoom;
    double box_x0, box_y0;
    bool fast_render;
    double last_interact;
    bool layer_valid;
    bool thumbs_ready;
    Canvas thumbs[32];
    int help_page;
    int tools_sel_cache;
    char tools_dom[220], tools_rng[220];
    bool tools_info_ok;
    int nav;
    bool redo;
    double last_t;
    Canvas layer;
    bool rendered_fast;
    double last_move;
    int last_mx, last_my;
    Rect zoom_rects[4];
    Rect keypad_rect;
    char clip[512];
    int dragging_slider;
} UI;

extern UI ui;

bool ui_hover(Rect r);
bool ui_button(int id, Rect r, const char *label, int font, float size, int kind);
bool ui_field(int id, Rect r, char *buf, int cap, const char *hint, int flags);
void ui_insert_text(const char *s);
void ui_focus(int id);
void ui_unfocus(void);
void ui_icon_button_bg(Rect r, bool hot, bool active, uint32_t accent);
float typeset(Canvas *cv, const char *s, float size, float x, float base, uint32_t col, int alpha, bool draw);
void draw_gradient_text(Canvas *cv, int font, float size, float x, float base, const char *s, uint32_t c0, uint32_t c1);
void sidebar_draw(void);
void modals_draw(void);
void splash_draw(void);
void keypad_draw(void);
bool modal_open(void);
void ui_export_png(void);
void ui_zoom_buttons(void);
void ui_frame(Canvas *screen, Input *in);
int ui_cursor(void);
bool ui_animating(void);
void ui_init(void);
void ui_fit_view(void);
void ui_text_label(Rect r, const char *s, int font, float size, uint32_t col, int align);

#endif
