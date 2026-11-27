#ifndef GFX_H
#define GFX_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

typedef struct { int x, y, w, h; } Rect;

typedef struct {
    int w, h;
    uint32_t *px;
    Rect clip;
} Canvas;

typedef struct {
    int w, h;
    uint8_t *a;
    int x0, y0, x1, y1;
} Mask;

enum { F_UI, F_BOLD, F_TITLE, F_MONO, F_ITALIC, F_COUNT };

static inline Rect R(int x, int y, int w, int h) { Rect r = { x, y, w, h }; return r; }
static inline bool rect_has(Rect r, int x, int y) { return x >= r.x && y >= r.y && x < r.x + r.w && y < r.y + r.h; }
static inline Rect rect_inset(Rect r, int d) { return R(r.x + d, r.y + d, r.w - 2 * d, r.h - 2 * d); }

Rect rect_isect(Rect a, Rect b);
uint32_t rgb(int r, int g, int b);
uint32_t mix(uint32_t a, uint32_t b, float t);
uint32_t shade(uint32_t c, float k);

void cv_init(Canvas *c, int w, int h);
void cv_free(Canvas *c);
void cv_resize(Canvas *c, int w, int h);
void cv_set_clip(Canvas *c, Rect r);
void cv_reset_clip(Canvas *c);
void cv_clear(Canvas *c, uint32_t col);
void cv_blend(Canvas *c, int x, int y, uint32_t col, int a);
void cv_fill(Canvas *c, Rect r, uint32_t col, int a);
void cv_rrect(Canvas *c, float x, float y, float w, float h, float r, uint32_t col, int a);
void cv_rrect_stroke(Canvas *c, float x, float y, float w, float h, float r, float th, uint32_t col, int a);
void cv_disc(Canvas *c, float cx, float cy, float r, uint32_t col, int a);
void cv_ring(Canvas *c, float cx, float cy, float r, float th, uint32_t col, int a);
void cv_line(Canvas *c, float x0, float y0, float x1, float y1, float w, uint32_t col, int a);
void cv_vgrad(Canvas *c, Rect r, uint32_t c0, uint32_t c1);
void cv_hgrad(Canvas *c, Rect r, uint32_t c0, uint32_t c1);
void cv_rrect_grad(Canvas *c, float x, float y, float w, float h, float r, uint32_t c0, uint32_t c1, int a);
extern int g_shadow_pct;
void cv_shadow(Canvas *c, float x, float y, float w, float h, float r, float blur, int a);
void cv_copy(Canvas *dst, const Canvas *src, int x, int y);
void cv_darken(Canvas *c, Rect r, uint32_t col, int a);

void mask_init(Mask *m, int w, int h);
void mask_free(Mask *m);
void mask_resize(Mask *m, int w, int h);
void mask_clear(Mask *m);
void mask_capsule(Mask *m, float x0, float y0, float x1, float y1, float hw);
void mask_disc(Mask *m, float cx, float cy, float r);
void mask_apply(Canvas *c, const Mask *m, uint32_t col, int a);

float text_width(int font, float size, const char *s);
float text_draw(Canvas *c, int font, float size, float x, float y_top, const char *s, uint32_t col, int a);
float text_mid(Canvas *c, int font, float size, float x, float cy, const char *s, uint32_t col, int a);
float text_center(Canvas *c, int font, float size, Rect r, const char *s, uint32_t col, int a);
float text_baseline(Canvas *c, int font, float size, float x, float base, const char *s, uint32_t col, int a);
float font_ascent(int font, float size);
float font_height(int font, float size);
void text_cache_flush(void);
int utf8_next(const char **s);
int utf8_encode(unsigned cp, char *out);
int text_fit(int font, float size, const char *s, float maxw);

bool png_save(const char *path, const uint32_t *px, int w, int h);

#endif
