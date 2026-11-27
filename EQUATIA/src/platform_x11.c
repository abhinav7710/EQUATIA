#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <X11/cursorfont.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <time.h>
#include "platform.h"

static Display *dpy;
static Window win;
static GC gc;
static Atom wm_delete;
static int cur_w, cur_h;
static Cursor cursors[8];
static int last_cursor = -1;
static Event queue[64];
static int qhead, qtail;
static double last_click_t;
static int last_click_x, last_click_y;

static void push(Event e)
{
    int next = (qtail + 1) % 64;
    if (next == qhead) return;
    queue[qtail] = e;
    qtail = next;
}

static bool pop(Event *e)
{
    if (qhead == qtail) return false;
    *e = queue[qhead];
    qhead = (qhead + 1) % 64;
    return true;
}

double plat_time(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec * 1e-9;
}

bool plat_open(int w, int h, const char *title)
{
    dpy = XOpenDisplay(NULL);
    if (!dpy) return false;
    int scr = DefaultScreen(dpy);
    win = XCreateSimpleWindow(dpy, RootWindow(dpy, scr), 60, 40, (unsigned)w, (unsigned)h, 0, 0, 0x0A0F1F);
    XStoreName(dpy, win, title);
    XSelectInput(dpy, win, ExposureMask | KeyPressMask | ButtonPressMask | ButtonReleaseMask | PointerMotionMask | StructureNotifyMask | LeaveWindowMask);
    wm_delete = XInternAtom(dpy, "WM_DELETE_WINDOW", False);
    XSetWMProtocols(dpy, win, &wm_delete, 1);
    XSizeHints *sh = XAllocSizeHints();
    sh->flags = PMinSize;
    sh->min_width = 640;
    sh->min_height = 420;
    XSetWMNormalHints(dpy, win, sh);
    XFree(sh);
    gc = XCreateGC(dpy, win, 0, NULL);
    XMapWindow(dpy, win);
    cur_w = w;
    cur_h = h;
    static const unsigned shapes[7] = { XC_left_ptr, XC_xterm, XC_hand2, XC_fleur, XC_sb_h_double_arrow, XC_sb_v_double_arrow, XC_crosshair };
    for (int i = 0; i < 7; i++) cursors[i] = XCreateFontCursor(dpy, shapes[i]);
    return true;
}

void plat_close(void)
{
    if (dpy) {
        XFreeGC(dpy, gc);
        XDestroyWindow(dpy, win);
        XCloseDisplay(dpy);
        dpy = NULL;
    }
}

void plat_get_size(int *w, int *h)
{
    *w = cur_w;
    *h = cur_h;
}

float plat_dpi_scale(void)
{
    const char *s = getenv("EQUATIA_SCALE");
    if (s && atof(s) > 0.3) return (float)atof(s);
    return 1.0f;
}

void plat_present(const uint32_t *px, int w, int h)
{
    if (!dpy) return;
    XImage *img = XCreateImage(dpy, DefaultVisual(dpy, DefaultScreen(dpy)), (unsigned)DefaultDepth(dpy, DefaultScreen(dpy)), ZPixmap, 0, (char *)px, (unsigned)w, (unsigned)h, 32, 0);
    if (!img) return;
    XPutImage(dpy, win, gc, img, 0, 0, 0, 0, (unsigned)w, (unsigned)h);
    img->data = NULL;
    XDestroyImage(img);
    XFlush(dpy);
}

void plat_cursor(int kind)
{
    if (!dpy || kind == last_cursor) return;
    last_cursor = kind;
    if (kind < 0 || kind > 6) kind = 0;
    XDefineCursor(dpy, win, cursors[kind]);
}

bool plat_clipboard_set(const char *text) { (void)text; return false; }
bool plat_clipboard_get(char *out, int cap) { (void)out; (void)cap; return false; }
void plat_fullscreen(bool on) { (void)on; }

static int mods_of(unsigned state)
{
    int m = 0;
    if (state & ShiftMask) m |= MOD_SHIFT;
    if (state & ControlMask) m |= MOD_CTRL;
    if (state & Mod1Mask) m |= MOD_ALT;
    return m;
}

static void handle(XEvent *xe)
{
    Event e;
    memset(&e, 0, sizeof e);
    switch (xe->type) {
    case ClientMessage:
        if ((Atom)xe->xclient.data.l[0] == wm_delete) { e.type = EV_QUIT; push(e); }
        break;
    case ConfigureNotify:
        if (xe->xconfigure.width != cur_w || xe->xconfigure.height != cur_h) {
            cur_w = xe->xconfigure.width;
            cur_h = xe->xconfigure.height;
            e.type = EV_RESIZE; e.w = cur_w; e.h = cur_h;
            push(e);
        }
        break;
    case Expose:
        if (xe->xexpose.count == 0) { e.type = EV_REDRAW; push(e); }
        break;
    case MotionNotify:
        e.type = EV_MOVE; e.x = xe->xmotion.x; e.y = xe->xmotion.y; e.mods = mods_of(xe->xmotion.state);
        push(e);
        break;
    case LeaveNotify:
        e.type = EV_LEAVE; push(e);
        break;
    case ButtonPress:
    case ButtonRelease: {
        unsigned b = xe->xbutton.button;
        e.x = xe->xbutton.x; e.y = xe->xbutton.y; e.mods = mods_of(xe->xbutton.state);
        if (b == 4 || b == 5) {
            if (xe->type == ButtonPress) { e.type = EV_WHEEL; e.wheel = b == 4 ? 120 : -120; push(e); }
            break;
        }
        e.type = xe->type == ButtonPress ? EV_DOWN : EV_UP;
        e.button = b == 1 ? 1 : (b == 3 ? 2 : 3);
        if (e.type == EV_DOWN && e.button == 1) {
            double now = plat_time();
            if (now - last_click_t < 0.35 && abs(e.x - last_click_x) < 5 && abs(e.y - last_click_y) < 5) { e.key = 1; last_click_t = 0; }
            else { last_click_t = now; last_click_x = e.x; last_click_y = e.y; }
        }
        push(e);
        break;
    }
    case KeyPress: {
        char buf[16];
        KeySym ks;
        int n = XLookupString(&xe->xkey, buf, sizeof buf - 1, &ks, NULL);
        int mods = mods_of(xe->xkey.state);
        int key = 0;
        switch (ks) {
        case XK_Left: key = KEY_LEFT; break;
        case XK_Right: key = KEY_RIGHT; break;
        case XK_Up: key = KEY_UP; break;
        case XK_Down: key = KEY_DOWN; break;
        case XK_Home: key = KEY_HOME; break;
        case XK_End: key = KEY_END; break;
        case XK_Page_Up: key = KEY_PGUP; break;
        case XK_Page_Down: key = KEY_PGDN; break;
        case XK_BackSpace: key = KEY_BACKSPACE; break;
        case XK_Delete: key = KEY_DELETE; break;
        case XK_Return: case XK_KP_Enter: key = KEY_ENTER; break;
        case XK_Escape: key = KEY_ESC; break;
        case XK_Tab: case XK_ISO_Left_Tab: key = KEY_TAB; if (ks == XK_ISO_Left_Tab) mods |= MOD_SHIFT; break;
        case XK_F1: key = KEY_F1; break;
        case XK_F11: key = KEY_F11; break;
        case XK_KP_Add: key = '+'; break;
        case XK_KP_Subtract: key = '-'; break;
        default:
            if (ks >= 'A' && ks <= 'Z') key = (int)ks + 32;
            else if (ks >= 32 && ks < 127) key = (int)ks;
            break;
        }
        if (key) { e.type = EV_KEY; e.key = key; e.mods = mods; push(e); }
        if (n > 0 && !(mods & (MOD_CTRL | MOD_ALT)) && (unsigned char)buf[0] >= 32 && buf[0] != 127) {
            Event c;
            memset(&c, 0, sizeof c);
            c.type = EV_CHAR;
            c.mods = mods;
            if (n > 7) n = 7;
            memcpy(c.text, buf, (size_t)n);
            push(c);
        }
        break;
    }
    default: break;
    }
}

bool plat_wait(Event *e, int timeout_ms)
{
    if (pop(e)) return true;
    if (!dpy) return false;
    for (;;) {
        while (XPending(dpy)) {
            XEvent xe;
            XNextEvent(dpy, &xe);
            handle(&xe);
        }
        if (pop(e)) return true;
        if (timeout_ms == 0) return false;
        fd_set fds;
        FD_ZERO(&fds);
        int fd = ConnectionNumber(dpy);
        FD_SET(fd, &fds);
        struct timeval tv;
        struct timeval *ptv = NULL;
        if (timeout_ms > 0) {
            tv.tv_sec = timeout_ms / 1000;
            tv.tv_usec = (timeout_ms % 1000) * 1000;
            ptv = &tv;
        }
        int r = select(fd + 1, &fds, NULL, NULL, ptv);
        if (r == 0) return false;
        if (timeout_ms > 0) timeout_ms = 0;
    }
}
