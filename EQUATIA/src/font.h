#ifndef FONT_H
#define FONT_H

typedef struct {
    unsigned cp;
    short adv;
    short x0, y0, x1, y1;
    int off;
    int len;
} GlyphDef;

typedef struct {
    int ascent;
    int descent;
    int count;
    const GlyphDef *glyphs;
    const short *ops;
} FontFace;

extern const FontFace font_faces[];
extern const int font_face_count;

#endif
