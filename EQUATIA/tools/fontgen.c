#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_OUTLINE_H

#define EM 2000

typedef struct {
    short *v;
    int n;
    int cap;
    double k;
} Path;

static void put(Path *p, int value)
{
    if (p->n == p->cap) {
        p->cap = p->cap ? p->cap * 2 : 256;
        p->v = realloc(p->v, sizeof(short) * p->cap);
    }
    p->v[p->n++] = (short)value;
}

static int sc(Path *p, FT_Pos v)
{
    return (int)lround(v * p->k);
}

static int on_move(const FT_Vector *to, void *u)
{
    Path *p = u;
    put(p, 0); put(p, sc(p, to->x)); put(p, sc(p, to->y));
    return 0;
}

static int on_line(const FT_Vector *to, void *u)
{
    Path *p = u;
    put(p, 1); put(p, sc(p, to->x)); put(p, sc(p, to->y));
    return 0;
}

static int on_conic(const FT_Vector *c, const FT_Vector *to, void *u)
{
    Path *p = u;
    put(p, 2); put(p, sc(p, c->x)); put(p, sc(p, c->y));
    put(p, sc(p, to->x)); put(p, sc(p, to->y));
    return 0;
}

static int on_cubic(const FT_Vector *c1, const FT_Vector *c2, const FT_Vector *to, void *u)
{
    Path *p = u;
    put(p, 3); put(p, sc(p, c1->x)); put(p, sc(p, c1->y));
    put(p, sc(p, c2->x)); put(p, sc(p, c2->y));
    put(p, sc(p, to->x)); put(p, sc(p, to->y));
    return 0;
}

static const unsigned extra[] = {
    0x3C0, 0x3B8, 0x3C6, 0x3BB, 0x3BC, 0x3C3, 0x3C9, 0x3B1, 0x3B2, 0x3B3, 0x394, 0x3A3, 0x3A9,
    0x221A, 0x221E, 0x2264, 0x2265, 0x2260, 0x2248, 0xB1, 0xD7, 0xF7, 0xB7, 0xB2, 0xB3, 0xB9, 0xB0,
    0x222B, 0x2211, 0x220F, 0x2202, 0x2208, 0x222A, 0x2229, 0x211D, 0x2124, 0x2115,
    0x2190, 0x2191, 0x2192, 0x2193, 0x2194, 0x21B6, 0x21B7, 0x27F2, 0x21BB, 0x21BA, 0x21B5, 0x21E5, 0x232B,
    0x2302, 0x2699, 0x2600, 0x263E, 0x25B6, 0x25C0, 0x23F8, 0x25A0, 0x25CF, 0x25CB, 0x25C6, 0x2715, 0x2713,
    0x270E, 0x2605, 0x2630, 0x2328, 0x229E, 0x2295, 0x2296, 0x192, 0x2026, 0x2013, 0x2014, 0x2022,
    0x2018, 0x2019, 0x201C, 0x201D, 0x207B, 0x207A, 0x2070, 0x2074, 0x2075, 0x2076, 0x2077, 0x2078, 0x2079,
    0xBD, 0xBC, 0x2220, 0x22A5, 0x2225, 0x2261, 0x221D, 0x2234, 0x2726, 0x2922, 0x2315, 0x26F6,
    0x2212, 0x25B2, 0x25BC, 0x2B07, 0x2B06, 0x2B1A, 0x25A6, 0x2593, 0x2B50, 0x21A9
};

typedef struct {
    unsigned cp;
    int adv, x0, y0, x1, y1, off, len;
} G;

int main(int argc, char **argv)
{
    if (argc < 3) {
        fprintf(stderr, "usage: fontgen out.c font1 font2 ...\n");
        return 1;
    }
    FT_Library lib;
    if (FT_Init_FreeType(&lib)) return 1;
    FILE *out = fopen(argv[1], "w");
    if (!out) return 1;
    int nf = argc - 2;
    fprintf(out, "#include \"font.h\"\n\n");
    unsigned cps[512];
    int ncp = 0;
    for (unsigned c = 32; c < 127; c++) cps[ncp++] = c;
    for (size_t i = 0; i < sizeof(extra) / sizeof(extra[0]); i++) {
        int dup = 0;
        for (int j = 0; j < ncp; j++) if (cps[j] == extra[i]) dup = 1;
        if (!dup) cps[ncp++] = extra[i];
    }
    for (int a = 0; a < ncp; a++)
        for (int b = a + 1; b < ncp; b++)
            if (cps[b] < cps[a]) { unsigned t = cps[a]; cps[a] = cps[b]; cps[b] = t; }

    int asc[16], desc[16], counts[16];
    for (int f = 0; f < nf; f++) {
        FT_Face face;
        if (FT_New_Face(lib, argv[2 + f], 0, &face)) {
            fprintf(stderr, "cannot open %s\n", argv[2 + f]);
            return 1;
        }
        double k = (double)EM / face->units_per_EM;
        asc[f] = (int)lround(face->ascender * k);
        desc[f] = (int)lround(face->descender * k);
        Path p = {0};
        p.k = k;
        G *gl = calloc(ncp, sizeof(G));
        int ng = 0;
        FT_Outline_Funcs fn = { on_move, on_line, on_conic, on_cubic, 0, 0 };
        for (int i = 0; i < ncp; i++) {
            FT_UInt gi = FT_Get_Char_Index(face, cps[i]);
            if (!gi) {
                if (cps[i] > 126) fprintf(stderr, "face %d missing U+%04X\n", f, cps[i]);
                continue;
            }
            if (FT_Load_Glyph(face, gi, FT_LOAD_NO_SCALE | FT_LOAD_NO_HINTING | FT_LOAD_NO_BITMAP)) continue;
            FT_GlyphSlot s = face->glyph;
            G *g = &gl[ng++];
            g->cp = cps[i];
            g->adv = (int)lround(s->metrics.horiAdvance * k);
            g->off = p.n;
            if (s->format == FT_GLYPH_FORMAT_OUTLINE && s->outline.n_points > 0) {
                FT_BBox bb;
                FT_Outline_Get_CBox(&s->outline, &bb);
                g->x0 = (int)floor(bb.xMin * k); g->y0 = (int)floor(bb.yMin * k);
                g->x1 = (int)ceil(bb.xMax * k); g->y1 = (int)ceil(bb.yMax * k);
                FT_Outline_Decompose(&s->outline, &fn, &p);
            }
            g->len = p.n - g->off;
        }
        counts[f] = ng;
        fprintf(out, "static const short ops%d[] = {\n", f);
        for (int i = 0; i < p.n; i++) {
            fprintf(out, "%d,", p.v[i]);
            if (i % 24 == 23) fputc('\n', out);
        }
        fprintf(out, "0};\n\nstatic const GlyphDef glyphs%d[] = {\n", f);
        for (int i = 0; i < ng; i++)
            fprintf(out, "{%u,%d,%d,%d,%d,%d,%d,%d},\n", gl[i].cp, gl[i].adv, gl[i].x0, gl[i].y0, gl[i].x1, gl[i].y1, gl[i].off, gl[i].len);
        fprintf(out, "};\n\n");
        free(gl);
        free(p.v);
        FT_Done_Face(face);
    }
    fprintf(out, "const FontFace font_faces[%d] = {\n", nf);
    for (int f = 0; f < nf; f++)
        fprintf(out, "{%d,%d,%d,glyphs%d,ops%d},\n", asc[f], desc[f], counts[f], f, f);
    fprintf(out, "};\n\nconst int font_face_count = %d;\n", nf);
    fclose(out);
    FT_Done_FreeType(lib);
    return 0;
}
