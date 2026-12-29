// The gauge cluster in color: chrome rings, black faces and lit needles, dot by dot.
#include "pc.h"
#include "color.h"
#include "gui/canvas.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FACE RGB(10, 11, 14)
#define PALE RGB(236, 238, 242)
#define SOFT RGB(150, 155, 168)
#define FROM 2.3562f // lower left, three quarters of a circle in all
#define SPAN 4.7124f

// The small ones only go over the top, so that the needle never gets in front of the number
#define TOP_FROM 0.465f // in turns
#define TOP_SPAN 0.57f

static float ca, sa;
static void turn_to(float a) {
    ca = cosf(a);
    sa = sinf(a);
}

static void aim(float at) {
    turn_to(FROM + SPAN * at);
}

static void middle(float x, int y, Font f, const char* s, uint16_t rgb) {
    px_text((int)(x - px_width(f, s) / 2.0f + 0.5f), y, f, s, rgb);
}

// A ring of metal: bright at the top left, dark at the lower right
static void bezel(float x, float y, float r, float thick) {
    px_ring(x, y, r + thick, 0, RGB(4, 4, 6));
    px_ring(x, y, r, thick, RGB(110, 114, 124));
    for(int i = 0; i < 9; i++) {
        float light = 1 - fabsf(i - 4.0f) / 4.5f, a1 = (0.40f + i * 0.045f) * 6.2832f, a2 = a1 + 0.05f * 6.2832f;
        px_line(x + cosf(a1) * r, y + sinf(a1) * r, x + cosf(a2) * r, y + sinf(a2) * r, thick * 0.7f, color_shade(RGB(120, 124, 134), light * 0.75f));
        a1 += 3.1416f;
        a2 += 3.1416f;
        px_line(x + cosf(a1) * r, y + sinf(a1) * r, x + cosf(a2) * r, y + sinf(a2) * r, thick * 0.7f, color_shade(RGB(110, 114, 124), -light * 0.6f));
    }
    px_ring(x, y, r - thick / 2, 0, FACE);
}

static void tick(float x, float y, float r1, float r2, float thick, uint16_t rgb) {
    px_line(x + ca * r1, y + sa * r1, x + ca * r2, y + sa * r2, thick, rgb);
}

// A glowing pointer that gets thinner, with a cap in the middle
static void pointer(float x, float y, float r, float wide, uint16_t rgb) {
    const float tail = r * 0.18f;
    px_line(x - ca * tail + 1, y - sa * tail + 1.5f, x + ca * r * 0.9f + 1, y + sa * r * 0.9f + 1.5f, wide * 1.2f, RGB(0, 0, 0)); // its shadow
    px_line(x - ca * tail, y - sa * tail, x + ca * r * 0.55f, y + sa * r * 0.55f, wide, rgb);
    px_line(x + ca * r * 0.5f, y + sa * r * 0.5f, x + ca * r, y + sa * r, wide * 0.6f, rgb);
    px_line(x, y, x + ca * r * 0.85f, y + sa * r * 0.85f, wide * 0.3f, color_shade(rgb, 0.5f));
}

static void cap(float x, float y, float r) {
    px_ring(x, y, r, 0, RGB(70, 73, 82));
    px_ring(x, y, r * 0.72f, 0, RGB(26, 27, 32));
}

static void small(const Pc* p, int which, float x, float y, const char* name, bool metric, float* eased) {
    const float r = 26.5f, low = y; // the needle turns a dot above the middle, for more room below
    Dial g = cluster_dial(p, which, metric);
    const bool blink = g.bad && p->frame % 8 < 4;
    bezel(x, y, r, 3);
    y -= 1;
    // turns, for color_arc. In Flipper dots, where 0 is the middle of the first one.
    const float fx = x / 1.875f - 0.5f, fy = y / 1.875f - 0.5f, a = TOP_FROM, b = TOP_SPAN;
    const float r1 = g.low ? 0 : g.red, r2 = g.low ? g.red : 1;
    color_arc(NULL, fx, fy, (r - 5) / 1.875f, 1.3f, a, a + b, RGB(48, 51, 60));
    color_arc(NULL, fx, fy, (r - 5) / 1.875f, 1.3f, a + b * r1, a + b * r2, RED);
    if(g.zero > 0) color_arc(NULL, fx, fy, (r - 5) / 1.875f, 1.3f, a, a + b * g.zero, color_fade(LAMPBLUE, 0.55f)); // vacuum
    for(int i = 0; i <= 8; i++) {
        turn_to((TOP_FROM + TOP_SPAN * i / 8) * 6.2832f);
        tick(x, y, i % 2 ? r - 8 : r - 10, r - 4.5f, i % 2 ? 1 : 1.7f, i % 2 ? SOFT : PALE);
    }
    const uint16_t lit = g.bad ? RED : theme.accent;
    if(g.zero > 0) { // the mark for 0
        turn_to((TOP_FROM + TOP_SPAN * g.zero) * 6.2832f);
        tick(x, y, r - 11, r - 3.5f, 2.4f, AMBER);
    }
    if(g.v != NONE) {
        *eased += (g.full - *eased) * 0.3f;
        turn_to((TOP_FROM + TOP_SPAN * *eased) * 6.2832f);
        pointer(x, y, r - 8, 3, lit);
    }
    char s[16];
    if(g.v == NONE) snprintf(s, sizeof(s), g.never ? "N/A" : "--");
    else if(g.tenths) snprintf(s, sizeof(s), "%s%ld.%ld", g.v < 0 ? "-" : "", labs(g.v) / 10, labs(g.v) % 10);
    else snprintf(s, sizeof(s), "%ld", (long)g.v);
    if(g.v != NONE) cap(x, y, 3.2f);
    middle(x, low + 12, FontKeyboard, s, g.bad ? color_shade(RED, 0.25f) : PALE);
    px_text_fit(x, low + 21, 23, FontTiny, name, blink ? color_shade(RED, 0.2f) : SOFT);
}

// Between the dials there's room for four more numbers
static void corner(int x, bool low, const char* name, int32_t v, uint16_t rgb) {
    char s[12];
    snprintf(s, sizeof(s), "%ld", (long)v);
    middle(x, low ? 119 : 8, FontTiny, name, SOFT);
    px_text_fit(x, low ? 110 : 17, 25, FontTiny, s, rgb);
}

// A little half dial for the oil pressure, up to 100 psi
static void oil_pressure(const Pc* p, bool metric) {
    static float eased;
    const float x = 69, y = 109, r = 10, fx = x / 1.875f - 0.5f, fy = y / 1.875f - 0.5f;
    const int32_t kpa = p->drive.engine.v[EOil];
    const bool low = engine_oil_low(p);
    float want = kpa / 690.0f;
    eased += ((want > 1 ? 1 : want) - eased) * 0.3f;
    color_arc(NULL, fx, fy, r / 1.875f, 1.4f, 0.5f, 1, RGB(62, 66, 78));
    color_arc(NULL, fx, fy, r / 1.875f, 1.4f, 0.5f, 0.58f, RED);
    turn_to((0.5f + 0.5f * eased) * 6.2832f);
    px_line(x, y, x + ca * (r - 1), y + sa * (r - 1), 2, low ? RED : theme.accent);
    px_ring(x, y, 2.2f, 0, RGB(120, 124, 134));
    char s[20];
    if(metric) snprintf(s, sizeof(s), "OIL %ld.%ldbar", (long)(kpa + 5) / 100, (long)(kpa + 5) / 10 % 10);
    else snprintf(s, sizeof(s), "OIL %ld PSI", lroundf(kpa * 0.1450377f));
    px_text_fit(x, 119, 35, FontTiny, s, low ? (p->frame % 8 < 4 ? RED : color_shade(RED, 0.35f)) : PALE);
}

static void corners(const Pc* p, bool metric) {
    const int32_t* v = p->drive.engine.v;
    const bool cel = p->set[SetTemps] == 2;
    corner(67, false, "LOAD %", v[ELoad], PALE);
    if(v[EFlags] & 1) corner(173, false, cel ? "EXH C" : "EXH F", cel ? v[EExhaust] : v[EExhaust] * 9 / 5 + 32, color_heat(v[EExhaust], 600, 950));
    if(v[EFlags] & 1) oil_pressure(p, metric);
    corner(173, true, metric ? "Nm" : "LB-FT", metric ? v[ETorque] : v[ETorque] * 738 / 1000, PALE);
}

void gauges_draw(Canvas* c, const Pc* p) {
    static float eased[4], turned;
    const Drive* d = &p->drive;
    const bool metric = drive_metric(p);
    char s[24];
    px_box(0, 0, SCREEN_W, 120, theme.back);
    small(p, DialWater, 30, 30, "H2O", metric, &eased[0]);
    small(p, DialOil, 30, 89, "OIL", metric, &eased[1]);
    small(p, DialBoost, 210, 30, "BOOST", metric, &eased[2]);
    small(p, DialFuel, 210, 89, "FUEL", metric, &eased[3]);

    const float x = 120, y = 60, r = 57;
    bezel(x, y, r, 4);
    const int32_t top = drive_dial_top(d), red = drive_red_from(d);
    const float red_at = red >= top ? 1 : (float)red / top, fx = x / 1.875f - 0.5f, fy = y / 1.875f - 0.5f;
    float want = (float)d->v[DRpm] / top;
    turned += ((want > 1 ? 1 : want) - turned) * 0.55f;
    color_arc(c, fx, fy, (r - 5) / 1.875f, 1.9f, 0.375f, 0.375f + 0.75f * red_at, RGB(44, 47, 56));
    color_arc(c, fx, fy, (r - 5) / 1.875f, 1.9f, 0.375f, 0.375f + 0.75f * (turned < red_at ? turned : red_at), color_fade(theme.accent, 0.75f));
    if(red_at < 1) color_arc(c, fx, fy, (r - 5) / 1.875f, 1.9f, 0.375f + 0.75f * red_at, 1.125f, RED);
    const int marks = top / 1000, every = marks > 16 ? 5 : marks > 9 ? 2 : 1;
    for(int k = 0; k <= marks * 2; k++) {
        const bool big = !(k & 1);
        if(!big && marks > 12) continue;
        const bool hot = k * 500 >= red;
        aim((float)k / (marks * 2));
        tick(x, y, big ? r - 12 : r - 9, r - 4, big ? 2.2f : 1.2f, hot ? color_shade(RED, 0.2f) : big ? PALE : SOFT);
        if(!big || k / 2 % every) continue;
        snprintf(s, sizeof(s), "%d", k / 2);
        middle(x + ca * (r - 18.5f), (int)(y + sa * (r - 18.5f) + 5), FontKeyboard, s, hot ? color_shade(RED, 0.25f) : PALE);
    }
    aim(turned);
    // The pointer starts outside of the numbers in the middle
    const uint16_t lit = d->v[DRpm] >= red ? RED : theme.accent;
    px_line(x + ca * 29, y + sa * 29, x + ca * (r - 6), y + sa * (r - 6), 3.6f, RGB(0, 0, 0));
    px_line(x + ca * 29, y + sa * 29, x + ca * (r - 14), y + sa * (r - 14), 3.4f, lit);
    px_line(x + ca * (r - 16), y + sa * (r - 16), x + ca * (r - 5), y + sa * (r - 5), 2.2f, color_shade(lit, 0.3f));
    // The speed, in a dark disc
    px_ring(x, y, 28.5f, 0, RGB(18, 19, 24));
    px_ring(x, y, 28.5f, 1.2f, RGB(58, 61, 71));
    if(drive_flash(p)) {
        px_ring(x, y, 28.5f, 0, REDBACK);
        px_text_fit(x, (int)y + 6, 51, FontPrimary, "SHIFT", RGB(255, 255, 255));
    } else {
        snprintf(s, sizeof(s), "%ld", (long)drive_shown(p, d->v[DSpeed]));
        px_text_fit(x, (int)y + 7, 53, FontBigNumbers, s, RGB(255, 255, 255));
        middle(x, (int)y + 20, FontKeyboard, metric ? "km/h" : "mph", SOFT);
    }
    // Below it: the gear in a little window
    snprintf(s, sizeof(s), "%ld", (long)d->v[DGear] - 1);
    if(d->v[DGear] < 2) strcpy(s, d->v[DGear] ? "N" : "R");
    middle(x, 101, FontPrimary, s, d->v[DGear] == 0 ? RED : d->v[DGear] == 1 ? GREEN : theme.accent);
    if(engine_fresh(p)) {
        const int32_t hp = engine_power(p, metric);
        snprintf(s, sizeof(s), "%ld %s", (long)(hp < 0 ? 0 : hp), metric ? "kW" : "hp");
        px_text_fit(x, 110, 34, FontTiny, s, PALE);
        corners(p, metric);
    }
}
