CC ?= gcc
CFLAGS ?= -std=gnu11 -O2 -Wall -Wextra
SRC = src/main.c src/app.c src/plot.c src/presets.c src/console.c src/expr.c src/numeric.c \
      src/gfx.c src/font_data.c src/typeset.c src/ui.c src/sidebar.c src/modal.c

ifeq ($(OS),Windows_NT)
  TARGET = equatia.exe
  PLATFORM = src/platform_win32.c
  LDLIBS = -lgdi32 -luser32 -lm -mwindows
else
  TARGET = equatia
  PLATFORM = src/platform_x11.c
  LDLIBS = -lX11 -lm
endif

all: $(TARGET)

$(TARGET): $(SRC) $(PLATFORM) $(wildcard src/*.h)
	$(CC) $(CFLAGS) -o $@ $(SRC) $(PLATFORM) $(LDLIBS)

test: tests/test_expr tests/test_numeric
	./tests/test_expr
	./tests/test_numeric

tests/test_expr: tests/test_expr.c src/expr.c src/expr.h
	$(CC) $(CFLAGS) -o $@ tests/test_expr.c src/expr.c -lm

tests/test_numeric: tests/test_numeric.c src/numeric.c src/expr.c src/numeric.h
	$(CC) $(CFLAGS) -o $@ tests/test_numeric.c src/numeric.c src/expr.c -lm

fontgen:
	$(CC) -O2 -o tools/fontgen tools/fontgen.c $$(pkg-config --cflags --libs freetype2) -lm

shots: $(TARGET)
	./$(TARGET) --fresh --shot docs/overview.png --size 1500x900 --preset 5

clean:
	rm -f equatia equatia.exe tests/test_expr tests/test_numeric tools/fontgen

.PHONY: all test fontgen shots clean
