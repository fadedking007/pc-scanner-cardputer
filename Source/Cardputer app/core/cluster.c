#include "pc.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// The gauge cluster: a big dial for the revs with the speed in it, and four small ones around it.

// "e,flags,oil pressure in kPa,exhaust in C,power in 1/10 kW,torque in Nm,load in %,boost in kPa" from the mod
void engine_line(Pc* p, const char* s) {
    Engine* e = &p->drive.engine;
    int32_t v[ECount];
    for(int i = 0; i < ECount; i++) {
        if(!pc_read_int(&s, &v[i]) || *s != (i == ECount - 1 ? 0 : ',') || v[i] > 999999 || v[i] < -999999) return;
        s++;
    }
    memcpy(e->v, v, sizeof(v));
    if(v[EBoost] > e->boost) e->boost = v[EBoost];
    e->when = p->drive.clock;
    e->known = true;
}

bool engine_fresh(const Pc* p) {
    return p->drive.engine.known && p->drive.clock - p->drive.engine.when < 3000;
}

// Hardly any oil pressure while the engine runs
bool engine_oil_low(const Pc* p) {
    const int32_t* v = p->drive.engine.v;
    return engine_fresh(p) && (v[EFlags] & 1) && v[EOil] < 80 && p->drive.v[DRpm] > 500;
}

// What each small dial shows. v is NONE if nobody knows.
Dial cluster_dial(const Pc* p, int which, bool metric) {
    const Drive* d = &p->drive;
    const bool cel = p->set[SetTemps] == 2;
    Dial g = {.v = NONE};
    if(which == DialWater || which == DialOil) {
        int32_t c = d->v[which == DialWater ? DWater : DOil], from = 40, to = which == DialWater ? 130 : 160, red = which == DialWater ? 112 : 135;
        g.full = (float)(c - from) / (to - from);
        g.red = (float)(red - from) / (to - from);
        g.bad = c >= red || (which == DialOil && engine_oil_low(p));
        g.v = cel ? c : c * 9 / 5 + 32;
    } else if(which == DialBoost) {
        const Engine* e = &d->engine;
        g.red = 1;
        if(!engine_fresh(p)) return g;
        g.never = !(e->v[EFlags] & 2);
        if(g.never) return g;
        const int32_t kpa = e->v[EBoost];
        const float top = e->boost > 414 ? 830 : e->boost > 207 ? 414 : 207, low = 41; // from -6 up to 30, 60 or 120 psi
        g.full = (kpa + low) / (top + low);
        g.zero = low / (top + low);
        const int32_t tenths = lroundf(metric ? kpa / 10.0f : kpa * 1.450377f); // 1/10 bar or psi
        g.tenths = metric || (tenths > -100 && tenths < 100);
        g.v = g.tenths ? tenths : (tenths + (tenths < 0 ? -5 : 5)) / 10;
    } else {
        g.low = true;
        g.red = 0.12f;
        g.full = d->v[DFuel] / 100.0f;
        g.bad = d->v[DFuel] < 12;
        g.v = d->v[DFuel];
    }
    g.full = g.full < 0 ? 0 : g.full > 1 ? 1 : g.full;
    return g;
}

int32_t engine_power(const Pc* p, bool metric) { // hp, or kW
    int32_t kw10 = p->drive.engine.v[EPower];
    return metric ? kw10 / 10 : kw10 * 1341 / 10000;
}

#ifndef PC_COLOR
// ---- for the Flipper's screen ----

// Letters of 3 by 5 dots, and a drop, a row in every 3 bits
static void tiny(Canvas* c, int x, int y, const char* s) {
    static const char names[] = "*0123456789-./ABCEFGHIKLMNOPRSTUW";
    static const uint16_t dots[] = {022777, 075557, 026227, 071747, 071717, 055711, 074717, 074757, 071111, 075757, 075717, 000700, 000002, 011244, 075755, 065656, 074447,
                                    074647, 074644, 074557, 055755, 072227, 055655, 044447, 057755, 065555, 075557, 075744, 065655, 074717, 072222, 055557, 055775};
    int w = strlen(s) * 4 - 1;
    x -= w / 2;
    for(; *s; s++, x += 4) {
        const char* at = strchr(names, *s);
        if(!at) continue;
        uint16_t d = dots[at - names];
        for(int i = 0; i < 15; i++)
            if(d >> (14 - i) & 1) canvas_draw_dot(c, x + i % 3, y + i / 3);
    }
}

static void clear_box(Canvas* c, int x, int y, int w, int h) {
    canvas_set_color(c, ColorWhite);
    canvas_draw_box(c, x, y, w, h);
    canvas_set_color(c, ColorBlack);
}

// at goes from 0 to 1, over a bit more than half a circle
static void spot(float at, float from, float span, int cx, int cy, float r, int* x, int* y) {
    float a = from + span * at;
    *x = cx + lroundf(cosf(a) * r);
    *y = cy + lroundf(sinf(a) * r);
}

static void mark(Canvas* c, float at, float from, float span, int cx, int cy, float r1, float r2) {
    int x1, y1, x2, y2;
    spot(at, from, span, cx, cy, r1, &x1, &y1);
    spot(at, from, span, cx, cy, r2, &x2, &y2);
    canvas_draw_line(c, x1, y1, x2, y2);
}

// Everything between two radii, without holes
static void band(Canvas* c, float at1, float at2, float from, float span, int cx, int cy, float r1, float r2) {
    const int far = (int)r2 + 1;
    for(int y = -far; y <= far; y++)
        for(int x = -far; x <= far; x++) {
            float d = x * x + y * y;
            if(d < r1 * r1 || d > r2 * r2) continue;
            float a = atan2f(y, x) - from;
            if(a < 0) a += 6.2832f;
            if(a >= at1 * span && a <= at2 * span) canvas_draw_dot(c, cx + x, cy + y);
        }
}

#define SMALL_FROM 3.0f // over the top from left to right, so that the needle stays away from the words
#define SMALL_SPAN 3.42f

static void small_dial(Canvas* c, const Pc* p, int which, int cx, int cy, const char* name, bool metric, float* eased) {
    Dial g = cluster_dial(p, which, metric);
    canvas_draw_circle(c, cx, cy, 15);
    for(int i = 0; i <= 4; i++) mark(c, i / 4.0f, SMALL_FROM, SMALL_SPAN, cx, cy, i % 2 ? 13 : 12, 14);
    if(g.zero > 0) mark(c, g.zero, SMALL_FROM, SMALL_SPAN, cx, cy, 10, 14);
    if(g.red < 1) band(c, g.low ? 0 : g.red, g.low ? g.red : 1, SMALL_FROM, SMALL_SPAN, cx, cy, 12.6f, 15); // red
    if(g.v != NONE) {
        *eased += (g.full - *eased) * 0.35f;
        int x, y;
        spot(*eased, SMALL_FROM, SMALL_SPAN, cx, cy - 1, 11, &x, &y);
        for(int k = -1; k <= 1; k++) canvas_draw_line(c, cx + k, cy - 1, x, y);
        canvas_draw_box(c, cx - 1, cy - 2, 3, 3);
    }
    if(g.bad && p->frame % 8 < 4) return; // the words blink
    char s[28];
    if(g.v == NONE) snprintf(s, sizeof(s), g.never ? "N/A" : "--");
    else if(g.tenths) snprintf(s, sizeof(s), "%s%ld.%ld", g.v < 0 ? "-" : "", labs(g.v) / 10, labs(g.v) % 10);
    else snprintf(s, sizeof(s), "%ld", (long)g.v);
    tiny(c, cx, cy + 2, name);
    tiny(c, cx, cy + 8, s);
}

void cluster_draw(Canvas* c, const Pc* p) {
    static float eased[4], turned;
    const Drive* d = &p->drive;
    const bool metric = drive_metric(p);
    const int cx = 64, cy = 32;
    const float from = 2.3562f, span = 4.7124f; // three quarters of a circle
    char s[28];
    small_dial(c, p, DialWater, 15, 15, "H2O", metric, &eased[0]);
    small_dial(c, p, DialOil, 15, 48, "OIL", metric, &eased[1]);
    small_dial(c, p, DialBoost, 112, 15, "BOOST", metric, &eased[2]);
    small_dial(c, p, DialFuel, 112, 48, "FUEL", metric, &eased[3]);
    // The revs
    int32_t top = drive_dial_top(d), red = drive_red_from(d);
    canvas_draw_circle(c, cx, cy, 31);
    for(int k = 0; k <= top; k += top > 12000 ? 1000 : 500) mark(c, (float)k / top, from, span, cx, cy, k % (top > 12000 ? 5000 : 1000) ? 28 : 26, 30);
    if(red < top) band(c, (float)red / top, 1, from, span, cx, cy, 28.4f, 31);
    float want = (float)d->v[DRpm] / top;
    turned += ((want > 1 ? 1 : want) - turned) * 0.6f;
    // A pointer that stays clear of the numbers in the middle
    float a = from + span * turned, ca = cosf(a), sa = sinf(a);
    for(int k = -2; k <= 2; k++) {
        float off = k * 0.75f;
        canvas_draw_line(c, cx + lroundf(ca * 21 - sa * off), cy + lroundf(sa * 21 + ca * off), cx + lroundf(ca * 27), cy + lroundf(sa * 27));
    }
    canvas_set_font(c, FontBigNumbers);
    snprintf(s, sizeof(s), "%ld", (long)drive_shown(p, d->v[DSpeed]));
    int w = canvas_string_width(c, s);
    clear_box(c, cx - w / 2 - 1, cy - 15, w + 2, 17);
    canvas_draw_str_aligned(c, cx, cy + 1, AlignCenter, AlignBottom, s);
    tiny(c, cx, cy + 4, metric ? "KMH" : "MPH");
    if(engine_fresh(p) && (d->engine.v[EFlags] & 1) && !(engine_oil_low(p) && p->frame % 8 < 4)) { // oil pressure, up to 100 psi, with a little drop
        int32_t kpa = d->engine.v[EOil], full = kpa * 8 / 690;
        canvas_draw_frame(c, 31, 53, 10, 4);
        canvas_draw_box(c, 32, 54, full > 8 ? 8 : full, 2);
        if(metric) snprintf(s, sizeof(s), "*%ld.%ld", (long)(kpa + 5) / 100, (long)(kpa + 5) / 10 % 10);
        else snprintf(s, sizeof(s), "*%ld", lroundf(kpa * 0.1450377f));
        tiny(c, 36, 59, s);
    }
    // The gear, and the power next to it once there's some
    if(drive_flash(p)) {
        canvas_draw_box(c, cx - 17, 43, 35, 11);
        canvas_set_color(c, ColorWhite);
        canvas_set_font(c, FontPrimary);
        canvas_draw_str_aligned(c, cx + 1, 52, AlignCenter, AlignBottom, "SHIFT");
        canvas_set_color(c, ColorBlack);
        return;
    }
    if(engine_fresh(p)) {
        int32_t hp = engine_power(p, metric);
        snprintf(s, sizeof(s), "%ld%s", (long)(hp < 0 ? 0 : hp), metric ? "KW" : "HP");
        tiny(c, cx, 54, s);
    }
    canvas_set_font(c, FontPrimary);
    snprintf(s, sizeof(s), "%c", d->v[DGear] == 0 ? 'R' : d->v[DGear] == 1 ? 'N' : (char)('0' + (d->v[DGear] - 1) % 10));
    if(d->v[DGear] > 10) snprintf(s, sizeof(s), "%ld", (long)d->v[DGear] - 1);
    canvas_draw_str_aligned(c, cx, 51, AlignCenter, AlignBottom, s);
}
#endif
