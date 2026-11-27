# Third-party notices

EQUATIA is written entirely in C. The only third-party material is the typeface outlines that are embedded in `src/font_data.c` so that the program has no font files to ship and renders identically on every machine.

| Font | Used for | License |
|------|----------|---------|
| Inter (Regular, SemiBold, Bold, Italic) by Rasmus Andersson | interface text, titles, math italics | SIL Open Font License 1.1 |
| DejaVu Sans, DejaVu Sans Bold, DejaVu Sans Mono | symbols, code-style fields | Bitstream Vera / DejaVu free license |

The glyph outlines were converted to plain integer arrays by `tools/fontgen.c` (a small FreeType based generator, only needed if you want to change the fonts). At run time EQUATIA rasterizes the outlines itself with its own anti-aliased scanline rasterizer, so FreeType is **not** required to build or run the program.
