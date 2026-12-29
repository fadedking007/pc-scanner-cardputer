#include "power.h"
#include "gui/canvas.h"
#ifndef PC_COLOR
#define PC_COLOR
#endif
#include "color.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#define CAPACITY 1750.0f // mAh
#define OHMS 0.16f // of the battery and what's around it
#define CHARGE_MA 450.0f

// A resting lithium battery, every 5 percent
static const uint16_t rest[21] = {3270, 3610, 3690, 3710, 3730, 3750, 3770, 3790, 3800, 3820, 3840,
                                  3850, 3870, 3910, 3950, 3980, 4020, 4080, 4110, 4150, 4190};

static float percent_at(float mv) {
    if(mv <= rest[0]) return 0;
    for(int i = 1; i < 21; i++)
        if(mv < rest[i]) return (i - 1 + (mv - rest[i - 1]) / (rest[i] - rest[i - 1])) * 5;
    return 100;
}

void power_init(Power* w, const PowerKept* kept) {
    memset(w, 0, sizeof(*w));
    w->kept.percent = -1;
    w->kept.scale = 1;
    w->kept.low_mv = 9999;
    if(kept) w->kept = *kept;
    if(!(w->kept.scale > 0.4f && w->kept.scale < 2.5f)) w->kept.scale = 1;
    if(!(w->kept.used >= 0 && w->kept.used < 9999)) w->kept.used = 0;
    w->minutes = -1;
}

static void enter(Power* w, PowerState s) {
    if(w->state == s) return;
    w->state = s;
    w->in_state = w->flat = w->empty = 0;
    w->since_mv = w->mv;
    w->run_ms = w->run_guess = 0;
    w->run_from = w->percent;
}

void power_step(Power* w, uint32_t ms, int mv, bool usb, float load_ma) {
    if(mv < 2000) { // no battery, or it's switched off
        w->state = PowerNone;
        w->started = false;
        return;
    }
    float hours = ms / 3600000.0f;
    if(!w->started) {
        w->started = true;
        w->mv = w->slow = mv;
        w->state = PowerNone;
        enter(w, usb ? PowerCharging : PowerUsing);
        float rested = usb ? mv - CHARGE_MA * OHMS : mv + load_ma * OHMS;
        w->percent = percent_at(rested);
        // It doesn't change much while it's off, so what it knew before is better if it's about right
        float was = w->kept.percent;
        if(was >= 0 && was <= 100 && fabsf(was - w->percent) < 15) w->percent = was;
        w->shown = (int)(w->percent + 0.5f);
        w->run_from = w->percent;
    }
    // Plugging something in moves the voltage at once, and a battery by itself never does that
    float jump = mv - w->slow;
    if(!usb && !w->wall && w->state == PowerUsing && w->in_state > 15000 && jump > 45 && w->mv - w->slow > 40) {
        w->wall = true;
        w->before = w->slow;
    }
    if(w->wall && (usb || w->mv - w->slow < -40 || (w->in_state < 120000 && w->mv < w->before + 20))) w->wall = false;
    w->mv += (mv - w->mv) * fminf(1, ms / 4000.0f);
    w->slow += (mv - w->slow) * fminf(1, ms / 60000.0f);
    w->in_state += ms;
    bool in = usb || w->wall;
    if(!in)
        enter(w, PowerUsing);
    else if(w->state == PowerUsing)
        enter(w, PowerCharging);

    if(in) {
        // It gets full power until about 4.15 V, and then less and less
        float push = w->mv < 4150 ? 1 : fmaxf(0.08f, 1 - (w->mv - 4150) / 55);
        w->ma = w->state == PowerCharging ? CHARGE_MA * push : 0;
        if(w->state == PowerCharging) {
            float gain = w->ma * hours / CAPACITY;
            w->percent += gain * 100;
            w->kept.used += gain;
            float seen = percent_at(w->mv - w->ma * OHMS);
            w->percent += (seen - w->percent) * fminf(1, ms / 600000.0f);
            if(w->percent > 99) w->percent = 99;
            w->flat = w->mv > 4120 && fabsf(w->mv - w->slow) < 5 ? w->flat + ms : 0;
            if(w->flat > 15 * 60000) enter(w, PowerFull);
            // Half an hour without going up at all: the switch on the side is off, or the cable gives too little
            if(w->in_state > 30 * 60000 && w->mv < 4100) {
                if(w->mv < w->since_mv + 3)
                    enter(w, PowerStuck);
                else {
                    w->in_state = 0;
                    w->since_mv = w->mv;
                }
            }
        } else if(w->state == PowerFull)
            w->percent = 100;
        else if(w->mv > w->since_mv + 8)
            enter(w, PowerCharging);
        w->minutes = w->state == PowerCharging ? (int)((100 - w->percent) / 100 * CAPACITY / fmaxf(w->ma, 120) * 60) : -1;
        w->empty = 0;
    } else {
        w->ma = load_ma * w->kept.scale;
        w->percent -= w->ma * hours / CAPACITY * 100;
        float seen = percent_at(w->mv + w->ma * OHMS);
        w->percent += (seen - w->percent) * fminf(1, ms / 240000.0f);
        if(w->percent < 0) w->percent = 0;
        // Every 8 percent, see how good the guess was
        w->run_ms += ms;
        w->run_guess += load_ma * hours;
        if(w->in_state < 10 * 60000) { // settling down
            w->run_ms = w->run_guess = 0;
            w->run_from = w->percent;
        } else if(w->run_from - w->percent > 8) {
            float took = (w->run_from - w->percent) / 100 * CAPACITY, by = took / w->run_guess;
            if(by > 0.4f && by < 2.5f) w->kept.scale += (by - w->kept.scale) * 0.4f;
            w->run_ms = w->run_guess = 0;
            w->run_from = w->percent;
        }
        w->minutes = (int)(w->percent / 100 * CAPACITY / fmaxf(w->ma, 10) * 60);
        w->empty = w->mv < 3270 ? w->empty + ms : 0;
    }
    // The number on the screen only goes the way that makes sense
    int now = (int)(w->percent + 0.5f);
    if(in ? now > w->shown : now < w->shown) w->shown = now;
    if(abs(now - w->shown) > 6) w->shown = now; // way off, after a restart for example
    w->kept.percent = w->percent;
    if(w->mv < w->kept.low_mv) w->kept.low_mv = (uint16_t)w->mv;
    if(w->mv > w->kept.high_mv) w->kept.high_mv = (uint16_t)w->mv;
    w->history_ms += ms;
    if(!w->points || w->history_ms >= 120000) {
        w->history_ms = 0;
        if(w->points == POWER_POINTS) memmove(w->history, w->history + 1, --w->points);
        w->history[w->points++] = w->shown;
    }
}

bool power_empty(const Power* w) {
    return w->state == PowerUsing && w->empty > 20000;
}

// ---------- drawing ----------

static uint16_t hue(const Power* w) {
    return w->state == PowerNone ? GREY : w->state == PowerStuck ? AMBER : w->shown > 30 ? GREEN : w->shown > 12 ? AMBER : RED;
}

static void bolt(float x, float y, float s, uint16_t rgb) {
    px_line(x + 2.5f * s, y - 7 * s, x - 2.5f * s, y + 0.8f * s, 2.4f * s, rgb);
    px_line(x - 2.5f * s, y + 0.8f * s, x + 2.5f * s, y - 0.8f * s, 2.0f * s, rgb);
    px_line(x + 2.5f * s, y - 0.8f * s, x - 2.5f * s, y + 7 * s, 2.4f * s, rgb);
}

static void cell(int x, int y, int w, int h, float full, uint16_t rgb, uint16_t back) {
    uint16_t edge = theme.grey;
    px_box(x, y, w, h, edge);
    px_box(x + 1 + (h > 20), y + 1 + (h > 20), w - 2 - 2 * (h > 20), h - 2 - 2 * (h > 20), back);
    px_box(x + w, y + h / 3, h > 20 ? 5 : 2, h - h / 3 * 2, edge);
    int m = h > 20 ? 5 : 2, fill = (int)((w - 2 * m) * full + 0.5f);
    if(fill < 1) fill = 1;
    for(int j = 0; j < h - 2 * m; j++) px_box(x + m, y + m + j, fill, 1, color_shade(rgb, 0.3f - 0.5f * j / (h - 2 * m))); // round, like a real one
}

void power_icon(const Power* w, int x, int y) {
    char s[8];
    bool in = w->state == PowerCharging || w->state == PowerFull;
    cell(x - 24, y, 22, 10, w->shown / 100.0f, hue(w), theme.back);
    if(in) bolt(x - 13, y + 5, 0.8f, WHITE);
    snprintf(s, sizeof(s), w->state == PowerNone ? "--" : "%d%%", w->shown);
    px_text(x - 28 - px_width(FontKeyboard, s), y + 9, FontKeyboard, s, theme.ink);
}

static void row(int y, const char* name, const char* value, uint16_t rgb) {
    px_text(122, y, FontSecondary, name, theme.grey);
    px_text(236 - px_width(FontSecondary, value), y, FontSecondary, value, rgb);
}

void power_draw(const Power* w) {
    static const char* const says[] = {"NO BATTERY", "ON BATTERY", "CHARGING", "FULL", "NOT CHARGING"};
    char s[32];
    px_box(0, 0, SCREEN_W, SCREEN_H, theme.back);
    px_title("BATTERY", says[w->state]);
    // the big one
    uint16_t rgb = hue(w);
    bool known = w->state != PowerNone;
    cell(6, 28, 98, 46, known ? w->shown / 100.0f : 0, color_fade(rgb, 0.75f), theme.back);
    snprintf(s, sizeof(s), known ? "%d" : "--", w->shown);
    int wide = px_width(FontBigNumbers, s) + (known ? 16 : 0), x = 55 - wide / 2;
    px_text(x + 1, 65, FontBigNumbers, s, RGB(0, 0, 0));
    px_text(x, 64, FontBigNumbers, s, WHITE);
    if(known) px_text(x + wide - 14, 64, FontPrimary, "%", WHITE);
    // the numbers
    uint16_t white = theme.ink;
    if(known)
        snprintf(s, sizeof(s), "%d.%02d V", (int)w->mv / 1000, (int)w->mv % 1000 / 10);
    else
        snprintf(s, sizeof(s), "--");
    row(40, "Volts", s, white);
    snprintf(s, sizeof(s), w->state == PowerCharging ? "~%d mA" : w->state == PowerUsing ? "~%d mA" : "--", (int)(w->ma / 5 + 0.5f) * 5);
    row(61, w->state == PowerCharging ? "Gets" : "Uses", s, w->state == PowerCharging ? GREEN : white);
    if(w->minutes < 0)
        snprintf(s, sizeof(s), "--");
    else if(w->minutes >= 60)
        snprintf(s, sizeof(s), "~%dh%02dm", w->minutes / 60, w->minutes % 60 / 5 * 5);
    else
        snprintf(s, sizeof(s), "~%dm", w->minutes);
    row(82, w->state == PowerCharging ? "Full" : "Left", s, w->state == PowerUsing && w->minutes < 45 ? RED : white);
    // up to 3 hours, on the left
    const int gx = 6, gy = 128, gw = 104, gh = 40;
    px_box(gx, gy - gh, gw, gh, color_fade(theme.dim, 0.5f));
    for(int i = 0; i <= 2; i++) px_box(gx, gy - i * (gh - 1) / 2 - (i > 0 ? 0 : 1), gw, 1, theme.dim);
    for(int i = 0; i < w->points; i++) {
        int a = gx + gw - (w->points - i) * gw / POWER_POINTS, b = gx + gw - (w->points - i - 1) * gw / POWER_POINTS, up = w->history[i] * (gh - 2) / 100 + 1;
        px_box(a, gy - up, b - a, up, color_fade(rgb, 0.35f));
        px_box(a, gy - up - 1, b - a, 2, rgb);
    }
    if(w->state == PowerStuck) {
        px_text(122, 101, FontSecondary, "Slide the side", AMBER);
        px_text(122, 115, FontSecondary, "switch to ON", AMBER);
        px_text(122, 129, FontSecondary, "so it charges", AMBER);
        return;
    }
    snprintf(s, sizeof(s), "%.1f", w->kept.used);
    row(103, "Charges", s, white);
    if(w->kept.low_mv < 9000) {
        snprintf(s, sizeof(s), "%d.%02d V", w->kept.low_mv / 1000, w->kept.low_mv % 1000 / 10);
        row(124, "Lowest", s, w->kept.low_mv < 3400 ? AMBER : white);
    }
}
