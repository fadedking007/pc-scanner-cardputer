#include "gui/canvas.h"
#include "font.h"
#include <math.h>
#include <string.h>

#define S 1.875f
#define PLAIN_INK theme.ink
#define PLAIN_PAPER theme.back

const Theme themes[THEMES] = {
    {"Midnight", RGB(8, 12, 24), RGB(230, 237, 250), RGB(30, 42, 72), RGB(18, 26, 48), RGB(56, 189, 248), RGB(240, 246, 255), RGB(56, 189, 248), RGB(56, 189, 248), RGB(165, 180, 210), RGB(38, 50, 78)},
    {"Ember", RGB(16, 12, 12), RGB(245, 236, 228), RGB(58, 38, 28), RGB(36, 24, 20), RGB(255, 138, 50), RGB(255, 240, 226), RGB(255, 138, 50), RGB(255, 170, 90), RGB(200, 180, 166), RGB(66, 50, 44)},
    {"Sport", RGB(8, 8, 10), RGB(244, 244, 246), RGB(40, 40, 46), RGB(24, 24, 28), RGB(235, 40, 55), RGB(255, 255, 255), RGB(255, 80, 85), RGB(225, 226, 232), RGB(180, 180, 190), RGB(52, 52, 60)},
    {"Neon", RGB(14, 6, 28), RGB(240, 230, 255), RGB(70, 24, 100), RGB(38, 14, 66), RGB(255, 60, 190), RGB(255, 236, 252), RGB(255, 80, 200), RGB(60, 225, 235), RGB(196, 172, 230), RGB(62, 38, 92)},
    {"Mint", RGB(6, 18, 18), RGB(228, 245, 240), RGB(18, 58, 54), RGB(12, 36, 36), RGB(60, 225, 175), RGB(232, 255, 248), RGB(60, 225, 175), RGB(110, 235, 200), RGB(160, 195, 188), RGB(30, 62, 60)},
    {"Classic", RGB(0, 0, 0), RGB(238, 232, 224), RGB(255, 148, 38), RGB(235, 108, 18), RGB(235, 108, 18), RGB(0, 0, 0), RGB(255, 140, 30), RGB(60, 170, 255), RGB(172, 168, 178), RGB(62, 60, 68)},
};
Theme theme;

uint16_t screen[SCREEN_W * SCREEN_H];
static uint16_t ink, paper;
static bool on_bar; // writing on the title
static bool on_paper, flip; // drawing with the paper color, or turning colors around
static Font face;

static inline uint16_t swap(uint16_t v) {
    return v << 8 | v >> 8;
}

static inline uint16_t now(void) {
    return !on_paper ? ink : on_bar && paper == PLAIN_PAPER ? theme.bar_text : paper;
}

// Mixes a color into a dot. a is 0 to 32.
void px_mix(int x, int y, uint16_t rgb, int a);
uint16_t color_shade(uint16_t c, float by);
bool color_title(const char* s, float x, float y);
static inline void mix(int x, int y, uint16_t rgb, int a) {
    if((unsigned)x >= SCREEN_W || (unsigned)y >= SCREEN_H || a <= 0) return;
    uint16_t* at = &screen[y * SCREEN_W + x];
    if(a >= 32) {
        *at = swap(rgb);
        return;
    }
    uint32_t b = swap(*at), f = rgb;
    b = (b | b << 16) & 0x07E0F81F;
    f = (f | f << 16) & 0x07E0F81F;
    b = (b + ((f - b) * a >> 5)) & 0x07E0F81F;
    *at = swap(b | b >> 16);
}

void px_mix(int x, int y, uint16_t rgb, int a) {
    mix(x, y, rgb, a);
}

static inline int at(int v) {
    return (int)floorf(v * S + 0.5f);
}

void px_box(int x, int y, int w, int h, uint16_t rgb) {
    int x2 = x + w, y2 = y + h;
    if(x < 0) x = 0;
    if(y < 0) y = 0;
    if(x2 > SCREEN_W) x2 = SCREEN_W;
    if(y2 > SCREEN_H) y2 = SCREEN_H;
    uint16_t v = swap(rgb);
    for(; y < y2; y++)
        for(int i = x; i < x2; i++) screen[y * SCREEN_W + i] = v;
}

void theme_pick(int which) {
    theme = themes[which >= 0 && which < THEMES ? which : 0];
    ink = PLAIN_INK;
    paper = PLAIN_PAPER;
}

static uint16_t between(uint16_t a, uint16_t b, int k, int n) {
    return RGB(((a >> 11) * (n - k) + (b >> 11) * k) * 8 / n, ((a >> 5 & 63) * (n - k) + (b >> 5 & 63) * k) * 4 / n, ((a & 31) * (n - k) + (b & 31) * k) * 8 / n);
}

static void bar(void) {
    for(int j = 0; j < 19; j++) px_box(0, j, SCREEN_W, 1, between(theme.bar_top, theme.bar_low, j, 19));
    px_box(0, 19, SCREEN_W, 2, theme.bar_line);
}

void px_line(float x1, float y1, float x2, float y2, float thick, uint16_t rgb) {
    float dx = x2 - x1, dy = y2 - y1, len = dx * dx + dy * dy, half = thick / 2;
    float far = (half + 0.5f) * (half + 0.5f), near = half > 0.5f ? (half - 0.5f) * (half - 0.5f) : -1, over = len > 0 ? 1 / len : 0;
    float x0 = fminf(x1, x2) - half - 1, x9 = fmaxf(x1, x2) + half + 1;
    int top = fmaxf(0, floorf(fminf(y1, y2) - half - 1)), end = fminf(SCREEN_H - 1, ceilf(fmaxf(y1, y2) + half + 1));
    for(int y = top; y <= end; y++) {
        // Only the part of this row near the line
        float a = x0, b = x9, py = y + 0.5f;
        if(dy > 1 || dy < -1) {
            float reach = (half + 1) * sqrtf(len) / fabsf(dy), mid = x1 + (py - y1) * dx / dy;
            a = fmaxf(a, mid - reach - 1);
            b = fminf(b, mid + reach + 1);
        }
        int from = fmaxf(0, floorf(a)), to = fminf(SCREEN_W - 1, ceilf(b));
        for(int x = from; x <= to; x++) {
            float px = x + 0.5f - x1, qy = py - y1, t = (px * dx + qy * dy) * over;
            t = t < 0 ? 0 : t > 1 ? 1 : t;
            float ex = px - t * dx, ey = qy - t * dy, e = ex * ex + ey * ey;
            if(e < far) mix(x, y, rgb, e <= near ? 32 : (int)((half + 0.5f - sqrtf(e)) * 32));
        }
    }
}

void px_ring(float cx, float cy, float r, float thick, uint16_t rgb) {
    // thick 0 fills it
    float out = r + (thick ? thick / 2 : 0), in = thick ? r - thick / 2 : -9;
    for(int y = fmaxf(0, floorf(cy - out - 1)); y <= cy + out + 1 && y < SCREEN_H; y++) {
        float dy = y + 0.5f - cy, wide = (out + 1) * (out + 1) - dy * dy;
        if(wide <= 0) continue;
        wide = sqrtf(wide);
        float hole = in > 2 ? (in - 1.5f) * (in - 1.5f) - dy * dy : 0; // nothing to do in the middle
        hole = hole > 0 ? sqrtf(hole) : 0;
        for(int x = fmaxf(0, floorf(cx - wide)); x <= cx + wide && x < SCREEN_W; x++) {
            float dx = x + 0.5f - cx;
            if(dx > -hole && dx < hole - 1) {
                x = (int)(cx + hole - 0.5f);
                dx = x + 0.5f - cx;
            }
            float d = sqrtf(dx * dx + dy * dy), a = out + 0.5f - d, b = d - in + 0.5f;
            if(b < a) a = b;
            if(a > 0) mix(x, y, rgb, a >= 1 ? 32 : (int)(a * 32));
        }
    }
}

static int which(Font f) {
    return f == FontPrimary ? 0 : f == FontBigNumbers ? 2 : f == FontKeyboard ? 3 : f == FontTiny ? 4 : 1;
}

static int letter(char ch) {
    return (ch < 32 || ch > 126 ? '?' : ch) - 32;
}

static float wide(const Glyph* all, const char* s) {
    int w = 0;
    for(; *s; s++) w += all[letter(*s)].adv;
    return w / 8.0f;
}

int px_width(Font f, const char* s) {
    return (int)(wide(fonts[which(f)][0], s) + 0.5f);
}

#ifdef CHECK_TEXT // only for the tests: finds text on top of other text, or off the screen
#include <stdio.h>
static struct { float x1, x2; int y1, y2; char s[40]; } seen[80];
static int seen_count;
char check_log[4000], ink_log[8000];
static void check(float x1, int y, float w, const char* s, float tight) {
    int up = face == FontBigNumbers ? 26 : face == FontPrimary ? 14 : 12;
    float x2 = x1 + w;
    char t[200] = "";
    if(!*s || (*s == ' ' && !s[1])) return;
    if(x1 < 0 || x2 > SCREEN_W + 0.5f || y - up < 0 || y > 120) snprintf(t, sizeof(t), "OFF '%s' x %.0f to %.0f, y %d", s, x1, x2, y);
    if(tight < 0.97f) snprintf(t, sizeof(t), "TIGHT %.2f '%s'", tight, s);
    for(int i = 0; i < seen_count; i++)
        if(x1 < seen[i].x2 - 0.5f && x2 > seen[i].x1 + 0.5f && y - up < seen[i].y2 && y > seen[i].y1) snprintf(t, sizeof(t), "OVER '%s' and '%s'", seen[i].s, s);
    if(*t && !strstr(check_log, t) && strlen(check_log) < 3700) strcat(strcat(check_log, t), "\n");
    if(seen_count < 80) {
        seen[seen_count].x1 = x1; seen[seen_count].x2 = x2; seen[seen_count].y1 = y - up; seen[seen_count].y2 = y;
        snprintf(seen[seen_count++].s, 40, "%s", s);
    }
}
static float bright(uint16_t v) {
    float r = (v >> 11) / 31.0f, g = (v >> 5 & 63) / 63.0f, b = (v & 31) / 31.0f;
    return 0.2126f * r * r + 0.7152f * g * g + 0.0722f * b * b;
}
static void check_contrast(float px, int y, float w, const char* s, uint16_t rgb) {
    float worst = 99; // against what's behind it, before it's written
    for(int i = 0; i < 9; i++) {
        int x = (int)(px + w * (i + 0.5f) / 9), yy = y - 6;
        if(x < 0 || x >= SCREEN_W || yy < 0 || yy >= SCREEN_H) continue;
        float a = bright(rgb), b = bright(swap(screen[yy * SCREEN_W + x])), k = a > b ? (a + 0.05f) / (b + 0.05f) : (b + 0.05f) / (a + 0.05f);
        if(k < worst) worst = k;
    }
    char t[120];
    if(worst < 4.5f && *s != ' ') {
        snprintf(t, sizeof(t), "LOW %.1f '%s'", worst, s);
        if(!strstr(check_log, t) && strlen(check_log) < 3700) strcat(strcat(check_log, t), "\n");
    }
}
static void check_box(int x, int y, int w, int h) { // whatever is under a box is gone
    for(int i = 0; i < seen_count; i++)
        if(seen[i].x1 >= x - 3 && seen[i].x2 <= x + w + 3 && seen[i].y1 >= y - 4 && seen[i].y2 <= y + h + 4) seen[i] = seen[--seen_count], i--;
}
#endif

static void write(float px, int y, const Glyph* all, const char* s, uint16_t rgb, float tight) {
#ifdef CHECK_TEXT
    check_contrast(px, y, wide(all, s) * tight, s, rgb);
#endif
#ifdef CHECK_TEXT // exactly where the ink goes
    extern char ink_log[];
    float at_x = px; int ink[4] = {999, 999, -1, -1};
    for(const char* t = s; *t; t++) {
        const Glyph* g = &all[letter(*t)];
        int l = (int)floorf(at_x + 0.5f) + g->x, u = y + g->y;
        if(g->w) { if(l < ink[0]) ink[0] = l; if(u < ink[1]) ink[1] = u; if(l + g->w > ink[2]) ink[2] = l + g->w; if(u + g->h > ink[3]) ink[3] = u + g->h; }
        at_x += g->adv / 8.0f * tight;
    }
    if(strlen(ink_log) < 7000) sprintf(ink_log + strlen(ink_log), "%d %d %d %d %s\n", ink[0], ink[1], ink[2], ink[3], s);
#endif
    for(; *s; s++) {
        const Glyph* g = &all[letter(*s)];
        const uint8_t* d = font_dots + g->at;
        int left = (int)floorf(px + 0.5f) + g->x;
        for(int j = 0; j < g->h; j++, d += (g->w + 1) / 2)
            for(int i = 0; i < g->w; i++) {
                int a = d[i / 2] >> (i & 1) * 4 & 15;
                if(a) mix(left + i, y + g->y + j, rgb, a * 32 / 15);
            }
        px += g->adv / 8.0f * tight;
    }
}

void px_text(int x, int y, Font f, const char* s, uint16_t rgb) {
    write(x, y, fonts[which(f)][0], s, rgb, 1);
}

void px_text_fit(int x, int y, int most, Font f, const char* s, uint16_t rgb) {
    int v = 0;
    while(v < 2 && wide(fonts[which(f)][v], s) > most) v++;
    const float w = wide(fonts[which(f)][v], s), tight = w <= most ? 1 : w * 0.84f > most ? 0.84f : most / w; // and closer together
    write(x - w * tight / 2 + 0.5f, y, fonts[which(f)][v], s, rgb, tight);
}

void canvas_plain(Canvas* c) {
    (void)c;
    ink = PLAIN_INK;
    paper = PLAIN_PAPER;
}

void canvas_ink(Canvas* c, uint16_t rgb) {
    (void)c;
    ink = rgb;
}

void canvas_paper(Canvas* c, uint16_t rgb) {
    (void)c;
    paper = rgb;
}

void canvas_clear(Canvas* c) {
    canvas_plain(c);
    px_box(0, 0, SCREEN_W, SCREEN_H, theme.back);
#ifdef CHECK_TEXT
    seen_count = 0;
#endif
}

void canvas_set_color(Canvas* c, Color color) {
    (void)c;
    on_paper = color == ColorWhite;
    if(!on_paper) on_bar = false;
    flip = color == ColorXOR;
}

void canvas_set_font(Canvas* c, Font f) {
    (void)c;
    face = f;
}

// The same sum as the Flipper's, so that things end up in the same places
uint16_t canvas_string_width(Canvas* c, const char* s) {
    (void)c;
    const Room* all = rooms[which(face)];
    int w = 0;
    for(; *s; s++) w += (s[1] ? all[letter(*s)].adv : all[letter(*s)].one) + (*s == '1' && face != FontBigNumbers); // the Flipper's 1 is very thin
    return w;
}

// The widest letters that fit where the Flipper's text would be. side is 0 for the left, 1 middle, 2 right.
static void fit(int32_t x, int32_t y, const char* s, int side) {
    float room = canvas_string_width(NULL, s) * S + 2, have = 0;
    const Glyph* all = fonts[which(face)][0];
    for(int i = 0; i < 3; i++) {
        all = fonts[which(face)][i];
        have = wide(all, s);
        if(have <= room) break;
    }
    float tight = have > room ? room / have : 1, left = x * S;
    have *= tight;
    left -= side == 2 ? have : side == 1 ? have / 2 : 0;
    if(left + have > SCREEN_W - 2 && left + have < SCREEN_W + 8) left = SCREEN_W - 2 - have;
#ifdef CHECK_TEXT
    check(left, at(y), have, s, tight);
#endif
    write(left, at(y), all, s, now(), tight);
}

void canvas_draw_str(Canvas* c, int32_t x, int32_t y, const char* s) {
    (void)c;
    // A picture in front of the title, if there's one for it
    if(on_bar && on_paper && x == 3 && y == 9 && face == FontPrimary && color_title(s, 2, 0.7f)) x = 14;
    fit(x, y, s, 0);
}

void canvas_draw_str_aligned(Canvas* c, int32_t x, int32_t y, Align h, Align v, const char* s) {
    (void)v;
    (void)c;
    fit(x, y, s, h == AlignRight ? 2 : h == AlignCenter ? 1 : 0);
}

void canvas_draw_box(Canvas* c, int32_t x, int32_t y, size_t w, size_t h) {
    (void)c;
    if(flip) { // only ever the whole screen
        for(int y = 0; y < 120; y++)
            for(int x = 0; x < SCREEN_W; x++) { // red, and stronger towards the edges
                int edge = x < SCREEN_W - 1 - x ? x : SCREEN_W - 1 - x;
                if(y < edge) edge = y;
                if(119 - y < edge) edge = 119 - y;
                mix(x, y, RGB(255, 40, 50), edge > 14 ? 5 : 26 - edge * 3 / 2);
            }
        return;
    }
#ifdef CHECK_TEXT
    check_box(at(x), at(y), at(w), at(h));
#endif
    // The title bar gets its own color, unless someone picked one
    if(!on_paper && ink == PLAIN_INK && !x && !y && w == 128 && h == 11) {
        bar();
        on_bar = true;
        return;
    }
    px_box(at(x), at(y), at(x + (int)w) - at(x), at(y + (int)h) - at(y), now());
}

void canvas_draw_dot(Canvas* c, int32_t x, int32_t y) {
    canvas_draw_box(c, x, y, 1, 1);
}

void canvas_draw_frame(Canvas* c, int32_t x, int32_t y, size_t w, size_t h) {
    if(!w || !h) return;
    canvas_draw_box(c, x, y, w, 1);
    canvas_draw_box(c, x, y + (int)h - 1, w, 1);
    canvas_draw_box(c, x, y, 1, h);
    canvas_draw_box(c, x + (int)w - 1, y, 1, h);
}

// A box with round corners, or only its edge
static void rounded(int x, int y, int w, int h, float r, float edge) {
    int x1 = at(x), y1 = at(y), x2 = at(x + w), y2 = at(y + h);
    uint16_t rgb = now(), base = rgb;
    r *= S;
    for(int j = y1 < 0 ? 0 : y1; j < y2 && j < SCREEN_H; j++) {
        if(!edge) rgb = color_shade(base, 0.16f - 0.32f * (j - y1) / (y2 - y1)); // lighter at the top
        float dy = j + 0.5f < y1 + r ? y1 + r - j - 0.5f : j + 0.5f > y2 - r ? j + 0.5f - y2 + r : 0;
        bool side = edge && dy == 0 && j >= y1 + edge && j < y2 - edge;
        for(int i = x1 < 0 ? 0 : x1; i < x2 && i < SCREEN_W; i++) {
            if(side && i >= x1 + 3 && i < x2 - 3) {
                i = x2 - 4;
                continue;
            }
            float dx = i + 0.5f < x1 + r ? x1 + r - i - 0.5f : i + 0.5f > x2 - r ? i + 0.5f - x2 + r : 0;
            float d; // how far inside of the edge
            if(dx > 0 && dy > 0)
                d = r - sqrtf(dx * dx + dy * dy);
            else
                d = r - (dx > dy ? dx : dy);
            if(dx == 0 && dy == 0) d = r + fminf(fminf(i + 0.5f - x1 - r, x2 - r - i - 0.5f), fminf(j + 0.5f - y1 - r, y2 - r - j - 0.5f));
            float a = d + 0.5f;
            if(edge && edge - d + 0.5f < a) a = edge - d + 0.5f;
            if(a > 0) mix(i, j, rgb, a >= 1 ? 32 : (int)(a * 32));
        }
    }
}

void canvas_draw_rbox(Canvas* c, int32_t x, int32_t y, size_t w, size_t h, size_t r) {
    (void)c;
#ifdef CHECK_TEXT
    check_box(at(x), at(y), at(w), at(h));
#endif
    rounded(x, y, w, h, r + 0.5f, 0);
}

void canvas_draw_rframe(Canvas* c, int32_t x, int32_t y, size_t w, size_t h, size_t r) {
    (void)c;
    rounded(x, y, w, h, r + 0.5f, 1.8f);
}

void canvas_draw_line(Canvas* c, int32_t x1, int32_t y1, int32_t x2, int32_t y2) {
    if(x1 == x2 || y1 == y2) { // straight ones stay sharp
        int x = x1 < x2 ? x1 : x2, y = y1 < y2 ? y1 : y2;
        canvas_draw_box(c, x, y, (x1 < x2 ? x2 - x1 : x1 - x2) + 1, (y1 < y2 ? y2 - y1 : y1 - y2) + 1);
        return;
    }
    px_line((x1 + 0.5f) * S, (y1 + 0.5f) * S, (x2 + 0.5f) * S, (y2 + 0.5f) * S, 1.7f, now());
}

void canvas_draw_circle(Canvas* c, int32_t x, int32_t y, size_t r) {
    (void)c;
    px_ring((x + 0.5f) * S, (y + 0.5f) * S, r * S, 1.7f, now());
}

void canvas_draw_disc(Canvas* c, int32_t x, int32_t y, size_t r) {
    (void)c;
    px_ring((x + 0.5f) * S, (y + 0.5f) * S, (r + 0.45f) * S, 0, now());
}

uint16_t canvas_color_now(void) {
    return now();
}

void px_title(const char* s, const char* right) {
    bar();
    px_text(color_title(s, 2, 0.7f) ? 26 : 6, 16, FontPrimary, s, theme.bar_text);
    if(right) px_text(234 - px_width(FontSecondary, right), 16, FontSecondary, right, theme.bar_text);
}

bool canvas_is_paper(void) {
    return on_paper;
}
