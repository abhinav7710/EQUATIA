#!/bin/sh
set -e
cd "$(dirname "$0")"
gcc -std=gnu11 -O2 -Wall -Wextra -o equatia \
    src/main.c src/app.c src/plot.c src/presets.c src/console.c src/expr.c src/numeric.c \
    src/gfx.c src/font_data.c src/typeset.c src/ui.c src/sidebar.c src/modal.c src/platform_x11.c \
    -lX11 -lm
echo "built ./equatia"
