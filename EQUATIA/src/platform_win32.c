#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <windowsx.h>
#include <string.h>
#include <stdlib.h>
#include "platform.h"

#ifndef IDC_HAND
#define IDC_HAND MAKEINTRESOURCEA(32649)
#endif
#ifndef WM_MOUSEWHEEL
#define WM_MOUSEWHEEL 0x020A
#endif
#ifndef WM_MOUSELEAVE
#define WM_MOUSELEAVE 0x02A3
#endif
#ifndef GET_WHEEL_DELTA_WPARAM
#define GET_WHEEL_DELTA_WPARAM(wp) ((short)HIWORD(wp))
#endif

static HWND hwnd;
static Event queue[128];
static int qhead, qtail;
static int cur_w, cur_h;
static const uint32_t *last_px;
static int last_w, last_h;
static HCURSOR cursors[7];
static int cursor_kind;
static bool tracking;
static LARGE_INTEGER freq;
static unsigned high_surrogate;

static void push(Event e)
{
    int next = (qtail + 1) % 128;
    if (next == qhead) return;
    queue[qtail] = e;
    qtail = next;
}

static bool pop(Event *e)
{
    if (qhead == qtail) return false;
    *e = queue[qhead];
    qhead = (qhead + 1) % 128;
    return true;
}

static int current_mods(void)
{
    int m = 0;
    if (GetKeyState(VK_SHIFT) & 0x8000) m |= MOD_SHIFT;
    if (GetKeyState(VK_CONTROL) & 0x8000) m |= MOD_CTRL;
    if (GetKeyState(VK_MENU) & 0x8000) m |= MOD_ALT;
    return m;
}

double plat_time(void)
{
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return (double)t.QuadPart / (double)freq.QuadPart;
}

static void blit(HDC dc)
{
    if (!last_px) return;
    BITMAPINFO bmi;
    memset(&bmi, 0, sizeof bmi);
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = last_w;
    bmi.bmiHeader.biHeight = -last_h;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    SetDIBitsToDevice(dc, 0, 0, (DWORD)last_w, (DWORD)last_h, 0, 0, 0, (UINT)last_h, last_px, &bmi, DIB_RGB_COLORS);
}

static int map_vk(WPARAM vk, int mods)
{
    switch (vk) {
    case VK_LEFT: return KEY_LEFT;
    case VK_RIGHT: return KEY_RIGHT;
    case VK_UP: return KEY_UP;
    case VK_DOWN: return KEY_DOWN;
    case VK_HOME: return KEY_HOME;
    case VK_END: return KEY_END;
    case VK_PRIOR: return KEY_PGUP;
    case VK_NEXT: return KEY_PGDN;
    case VK_BACK: return KEY_BACKSPACE;
    case VK_DELETE: return KEY_DELETE;
    case VK_RETURN: return KEY_ENTER;
    case VK_ESCAPE: return KEY_ESC;
    case VK_TAB: return KEY_TAB;
    case VK_F1: return KEY_F1;
    case VK_F11: return KEY_F11;
    case VK_OEM_PLUS: return (mods & MOD_SHIFT) ? '+' : '=';
    case VK_OEM_MINUS: return (mods & MOD_SHIFT) ? '_' : '-';
    case VK_ADD: return '+';
    case VK_SUBTRACT: return '-';
    default: break;
    }
    if (vk >= 'A' && vk <= 'Z') return (int)vk + 32;
    if (vk >= '0' && vk <= '9') return (int)vk;
    if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9) return '0' + (int)(vk - VK_NUMPAD0);
    return 0;
}

static LRESULT CALLBACK wnd_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    Event e;
    memset(&e, 0, sizeof e);
    e.mods = current_mods();
    switch (msg) {
    case WM_CLOSE:
        e.type = EV_QUIT;
        push(e);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_SIZE:
        if (wp != SIZE_MINIMIZED) {
            cur_w = LOWORD(lp);
            cur_h = HIWORD(lp);
            e.type = EV_RESIZE; e.w = cur_w; e.h = cur_h;
            push(e);
        }
        return 0;
    case WM_GETMINMAXINFO: {
        MINMAXINFO *mm = (MINMAXINFO *)lp;
        mm->ptMinTrackSize.x = 700;
        mm->ptMinTrackSize.y = 480;
        return 0;
    }
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        blit(dc);
        EndPaint(h, &ps);
        e.type = EV_REDRAW;
        push(e);
        return 0;
    }
    case WM_MOUSEMOVE:
        if (!tracking) {
            TRACKMOUSEEVENT tme;
            memset(&tme, 0, sizeof tme);
            tme.cbSize = sizeof tme;
            tme.dwFlags = TME_LEAVE;
            tme.hwndTrack = h;
            TrackMouseEvent(&tme);
            tracking = true;
        }
        e.type = EV_MOVE; e.x = GET_X_LPARAM(lp); e.y = GET_Y_LPARAM(lp);
        push(e);
        return 0;
    case WM_MOUSELEAVE:
        tracking = false;
        e.type = EV_LEAVE;
        push(e);
        return 0;
    case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK:
        SetCapture(h);
        e.type = EV_DOWN; e.button = 1; e.x = GET_X_LPARAM(lp); e.y = GET_Y_LPARAM(lp);
        e.key = msg == WM_LBUTTONDBLCLK ? 1 : 0;
        push(e);
        return 0;
    case WM_LBUTTONUP:
        ReleaseCapture();
        e.type = EV_UP; e.button = 1; e.x = GET_X_LPARAM(lp); e.y = GET_Y_LPARAM(lp);
        push(e);
        return 0;
    case WM_RBUTTONDOWN: case WM_RBUTTONDBLCLK:
        SetCapture(h);
        e.type = EV_DOWN; e.button = 2; e.x = GET_X_LPARAM(lp); e.y = GET_Y_LPARAM(lp);
        push(e);
        return 0;
    case WM_RBUTTONUP:
        ReleaseCapture();
        e.type = EV_UP; e.button = 2; e.x = GET_X_LPARAM(lp); e.y = GET_Y_LPARAM(lp);
        push(e);
        return 0;
    case WM_MOUSEWHEEL: {
        POINT pt;
        pt.x = GET_X_LPARAM(lp);
        pt.y = GET_Y_LPARAM(lp);
        ScreenToClient(h, &pt);
        e.type = EV_WHEEL; e.x = pt.x; e.y = pt.y; e.wheel = GET_WHEEL_DELTA_WPARAM(wp);
        push(e);
        return 0;
    }
    case WM_KEYDOWN: case WM_SYSKEYDOWN: {
        int key = map_vk(wp, e.mods);
        if (msg == WM_SYSKEYDOWN && wp != VK_F10 && key == 0) break;
        if (key) {
            e.type = EV_KEY; e.key = key;
            push(e);
            return 0;
        }
        break;
    }
    case WM_CHAR: {
        unsigned c = (unsigned)wp;
        if (c < 32 || c == 127) return 0;
        if (c >= 0xD800 && c <= 0xDBFF) { high_surrogate = c; return 0; }
        unsigned cp = c;
        if (c >= 0xDC00 && c <= 0xDFFF) {
            if (!high_surrogate) return 0;
            cp = 0x10000 + ((high_surrogate - 0xD800) << 10) + (c - 0xDC00);
            high_surrogate = 0;
        }
        if (e.mods & (MOD_CTRL | MOD_ALT)) return 0;
        e.type = EV_CHAR;
        if (cp < 0x80) e.text[0] = (char)cp;
        else if (cp < 0x800) { e.text[0] = (char)(0xC0 | (cp >> 6)); e.text[1] = (char)(0x80 | (cp & 63)); }
        else if (cp < 0x10000) { e.text[0] = (char)(0xE0 | (cp >> 12)); e.text[1] = (char)(0x80 | ((cp >> 6) & 63)); e.text[2] = (char)(0x80 | (cp & 63)); }
        else { e.text[0] = (char)(0xF0 | (cp >> 18)); e.text[1] = (char)(0x80 | ((cp >> 12) & 63)); e.text[2] = (char)(0x80 | ((cp >> 6) & 63)); e.text[3] = (char)(0x80 | (cp & 63)); }
        push(e);
        return 0;
    }
    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT) {
            SetCursor(cursors[cursor_kind]);
            return TRUE;
        }
        break;
    default: break;
    }
    return DefWindowProcA(h, msg, wp, lp);
}

bool plat_open(int w, int h, const char *title)
{
    QueryPerformanceFrequency(&freq);
    HMODULE user = LoadLibraryA("user32.dll");
    if (user) {
        typedef BOOL (WINAPI *DpiFn)(void);
        DpiFn fn = (DpiFn)GetProcAddress(user, "SetProcessDPIAware");
        if (fn) fn();
    }
    HINSTANCE inst = GetModuleHandleA(NULL);
    WNDCLASSEXA wc;
    memset(&wc, 0, sizeof wc);
    wc.cbSize = sizeof wc;
    wc.style = CS_DBLCLKS | CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = wnd_proc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorA(NULL, IDC_ARROW);
    wc.lpszClassName = "EquatiaWindow";
    if (!RegisterClassExA(&wc)) return false;
    RECT rc = { 0, 0, w, h };
    AdjustWindowRect(&rc, WS_OVERLAPPEDWINDOW, FALSE);
    int ww = rc.right - rc.left, wh = rc.bottom - rc.top;
    int sx = GetSystemMetrics(SM_CXSCREEN), sy = GetSystemMetrics(SM_CYSCREEN);
    if (ww > sx) ww = sx;
    if (wh > sy - 40) wh = sy - 40;
    hwnd = CreateWindowExA(0, "EquatiaWindow", title, WS_OVERLAPPEDWINDOW, (sx - ww) / 2, (sy - wh) / 2 - 10, ww, wh, NULL, NULL, inst, NULL);
    if (!hwnd) return false;
    cursors[0] = LoadCursorA(NULL, IDC_ARROW);
    cursors[1] = LoadCursorA(NULL, IDC_IBEAM);
    cursors[2] = LoadCursorA(NULL, IDC_HAND);
    cursors[3] = LoadCursorA(NULL, IDC_SIZEALL);
    cursors[4] = LoadCursorA(NULL, IDC_SIZEWE);
    cursors[5] = LoadCursorA(NULL, IDC_SIZENS);
    cursors[6] = LoadCursorA(NULL, IDC_CROSS);
    ShowWindow(hwnd, SW_SHOW);
    UpdateWindow(hwnd);
    RECT cr;
    GetClientRect(hwnd, &cr);
    cur_w = cr.right;
    cur_h = cr.bottom;
    return true;
}

void plat_close(void)
{
    if (hwnd) {
        DestroyWindow(hwnd);
        hwnd = NULL;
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
    HDC dc = GetDC(NULL);
    int dpi = GetDeviceCaps(dc, LOGPIXELSX);
    ReleaseDC(NULL, dc);
    if (dpi < 96) dpi = 96;
    return (float)dpi / 96.0f;
}

void plat_present(const uint32_t *px, int w, int h)
{
    last_px = px;
    last_w = w;
    last_h = h;
    if (!hwnd) return;
    HDC dc = GetDC(hwnd);
    blit(dc);
    ReleaseDC(hwnd, dc);
}

void plat_cursor(int kind)
{
    if (kind < 0 || kind > 6) kind = 0;
    if (kind == cursor_kind) return;
    cursor_kind = kind;
    SetCursor(cursors[kind]);
}

bool plat_clipboard_set(const char *text)
{
    if (!OpenClipboard(hwnd)) return false;
    EmptyClipboard();
    int n = MultiByteToWideChar(CP_UTF8, 0, text, -1, NULL, 0);
    HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, (SIZE_T)n * sizeof(wchar_t));
    if (!mem) { CloseClipboard(); return false; }
    wchar_t *dst = (wchar_t *)GlobalLock(mem);
    MultiByteToWideChar(CP_UTF8, 0, text, -1, dst, n);
    GlobalUnlock(mem);
    SetClipboardData(CF_UNICODETEXT, mem);
    CloseClipboard();
    return true;
}

bool plat_clipboard_get(char *out, int cap)
{
    if (!OpenClipboard(hwnd)) return false;
    HANDLE h = GetClipboardData(CF_UNICODETEXT);
    if (!h) { CloseClipboard(); return false; }
    wchar_t *src = (wchar_t *)GlobalLock(h);
    bool ok = false;
    if (src) {
        ok = WideCharToMultiByte(CP_UTF8, 0, src, -1, out, cap, NULL, NULL) > 0;
        GlobalUnlock(h);
    }
    CloseClipboard();
    return ok;
}

void plat_fullscreen(bool on) { (void)on; }

bool plat_wait(Event *e, int timeout_ms)
{
    if (pop(e)) return true;
    for (;;) {
        MSG m;
        while (PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) {
            if (m.message == WM_QUIT) {
                Event q;
                memset(&q, 0, sizeof q);
                q.type = EV_QUIT;
                push(q);
            }
            TranslateMessage(&m);
            DispatchMessageA(&m);
        }
        if (pop(e)) return true;
        if (timeout_ms == 0) return false;
        DWORD r = MsgWaitForMultipleObjects(0, NULL, FALSE, timeout_ms < 0 ? INFINITE : (DWORD)timeout_ms, QS_ALLINPUT);
        if (r == WAIT_TIMEOUT) return false;
        if (timeout_ms > 0) timeout_ms = 0;
    }
}
