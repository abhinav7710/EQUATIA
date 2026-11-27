#ifndef PLATFORM_H
#define PLATFORM_H

#include <stdbool.h>
#include <stdint.h>

enum { EV_NONE, EV_QUIT, EV_RESIZE, EV_MOVE, EV_DOWN, EV_UP, EV_WHEEL, EV_KEY, EV_CHAR, EV_LEAVE, EV_REDRAW };

enum {
    KEY_NONE = 0, KEY_LEFT = 256, KEY_RIGHT, KEY_UP, KEY_DOWN, KEY_HOME, KEY_END, KEY_PGUP, KEY_PGDN,
    KEY_BACKSPACE, KEY_DELETE, KEY_ENTER, KEY_ESC, KEY_TAB, KEY_F1, KEY_F2, KEY_F11, KEY_INSERT
};

#undef MOD_SHIFT
#undef MOD_CTRL
#undef MOD_ALT
enum { MOD_SHIFT = 1, MOD_CTRL = 2, MOD_ALT = 4 };

enum { CUR_ARROW, CUR_IBEAM, CUR_HAND, CUR_MOVE, CUR_SIZEWE, CUR_SIZENS, CUR_CROSS };

typedef struct {
    int type;
    int x, y;
    int button;
    int wheel;
    int key;
    int mods;
    int w, h;
    char text[8];
} Event;

bool plat_open(int w, int h, const char *title);
void plat_close(void);
bool plat_wait(Event *e, int timeout_ms);
void plat_present(const uint32_t *px, int w, int h);
double plat_time(void);
void plat_cursor(int kind);
void plat_get_size(int *w, int *h);
float plat_dpi_scale(void);
bool plat_clipboard_set(const char *text);
bool plat_clipboard_get(char *out, int cap);
void plat_fullscreen(bool on);

#endif
