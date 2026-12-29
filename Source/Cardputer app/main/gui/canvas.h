// Stands in for the Flipper's drawing functions on a color screen. The app still thinks in the Flipper's 128 by 64
// dots. Here each one is 1.875 real dots, and everything is drawn smoothly at the real size.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct Canvas Canvas;
typedef enum { ColorWhite, ColorBlack, ColorXOR } Color; // paper and ink
typedef enum { FontPrimary, FontSecondary, FontKeyboard, FontBigNumbers, FontTiny } Font;
typedef enum { AlignLeft, AlignRight, AlignTop, AlignBottom, AlignCenter } Align;

#define SCREEN_W 240
#define SCREEN_H 135
#define RGB(r, g, b) ((uint16_t)(((r) & 0xF8) << 8 | ((g) & 0xFC) << 3 | (b) >> 3))

void canvas_clear(Canvas* c);
void canvas_set_color(Canvas* c, Color color);
void canvas_set_font(Canvas* c, Font font);
void canvas_draw_str(Canvas* c, int32_t x, int32_t y, const char* s);
void canvas_draw_str_aligned(Canvas* c, int32_t x, int32_t y, Align h, Align v, const char* s);
uint16_t canvas_string_width(Canvas* c, const char* s);
void canvas_draw_dot(Canvas* c, int32_t x, int32_t y);
void canvas_draw_box(Canvas* c, int32_t x, int32_t y, size_t w, size_t h);
void canvas_draw_frame(Canvas* c, int32_t x, int32_t y, size_t w, size_t h);
void canvas_draw_rbox(Canvas* c, int32_t x, int32_t y, size_t w, size_t h, size_t r);
void canvas_draw_rframe(Canvas* c, int32_t x, int32_t y, size_t w, size_t h, size_t r);
void canvas_draw_line(Canvas* c, int32_t x1, int32_t y1, int32_t x2, int32_t y2);
void canvas_draw_circle(Canvas* c, int32_t x, int32_t y, size_t r);
void canvas_draw_disc(Canvas* c, int32_t x, int32_t y, size_t r);

// Color. What ink and paper look like, until they're set again.
void canvas_ink(Canvas* c, uint16_t rgb);
void canvas_paper(Canvas* c, uint16_t rgb);
void canvas_plain(Canvas* c); // back to normal
// The colors of everything that isn't a warning
typedef struct {
    const char* name;
    uint16_t back, ink; // behind everything, and normal text
    uint16_t bar_top, bar_low, bar_line, bar_text; // the title
    uint16_t accent, select; // things that stand out, and the row that's picked
    uint16_t grey, dim; // quiet text and edges, and what's empty
} Theme;
#define THEMES 6
extern const Theme themes[THEMES];
extern Theme theme;
void theme_pick(int which);
void px_title(const char* s, const char* right); // a whole title bar

// Real dots
extern uint16_t screen[SCREEN_W * SCREEN_H]; // already in the order the display wants
void px_box(int x, int y, int w, int h, uint16_t rgb);
void px_line(float x1, float y1, float x2, float y2, float thick, uint16_t rgb);
void px_ring(float x, float y, float r, float thick, uint16_t rgb);
void px_text(int x, int y, Font font, const char* s, uint16_t rgb);
int px_width(Font font, const char* s);
void px_text_fit(int x, int y, int most, Font font, const char* s, uint16_t rgb); // around x, in narrower letters if it has to be
