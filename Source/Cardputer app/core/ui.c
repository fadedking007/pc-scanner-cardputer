#include "pc.h"
#include <stdio.h>
#include <string.h>

#define PI_F 3.14159265f

float pc_sine(float a) {
    while(a > PI_F) a -= 2 * PI_F;
    while(a < -PI_F) a += 2 * PI_F;
    float y = 1.27323954f * a - 0.40528473f * a * (a < 0 ? -a : a);
    return 0.225f * (y * (y < 0 ? -y : y) - y) + y;
}

static int rnd(float v) {
    return (int)(v < 0 ? v - 0.5f : v + 0.5f);
}

static void right(Canvas* c, int x, int y, const char* s) {
    canvas_draw_str_aligned(c, x, y, AlignRight, AlignBottom, s);
}

static void mid(Canvas* c, int x, int y, const char* s) {
    canvas_draw_str_aligned(c, x, y, AlignCenter, AlignBottom, s);
}

// Whole number with a unit, or dashes if the PC can't read it
static const char* num(char* t, size_t n, int32_t v, const char* unit) {
    if(v == NONE)
        snprintf(t, n, "--");
    else
        snprintf(t, n, "%ld%s", (long)v, unit);
    return t;
}

static const char* tenths(char* t, size_t n, int32_t v) {
    if(v == NONE)
        snprintf(t, n, "--");
    else if(v >= 1000)
        snprintf(t, n, "%ld", (long)(v / 10));
    else
        snprintf(t, n, "%ld.%ld", (long)(v / 10), (long)(v % 10));
    return t;
}

static const char* speed(char* t, size_t n, int32_t kb) {
    if(kb == NONE)
        snprintf(t, n, "--");
    else if(kb < 1000)
        snprintf(t, n, "%ldK", (long)kb);
    else
        snprintf(t, n, "%ld.%ldM", (long)(kb / 1000), (long)(kb % 1000 / 100));
    return t;
}

// Pictures of the Flipper's own buttons, with the middle at x, y
static void ok_icon(Canvas* c, int x, int y) {
#ifdef PC_COLOR // or of the keys on a keyboard
    bool was = canvas_is_paper();
    canvas_set_color(c, ColorBlack);
    INK(c, DIM);
    canvas_draw_rbox(c, x - 7, y - 4, 11, 8, 2);
    INK(c, WHITE);
    color_icon(c, IconKeyOk, x - 7, y - 3.7f, false);
    PLAIN(c);
    canvas_set_color(c, was ? ColorWhite : ColorBlack);
    return;
#endif
    canvas_draw_circle(c, x, y, 4);
    canvas_draw_disc(c, x, y, 2);
}

static void back_icon(Canvas* c, int x, int y) {
#ifdef PC_COLOR
    bool was = canvas_is_paper();
    canvas_set_color(c, ColorBlack);
    INK(c, DIM);
    canvas_draw_rbox(c, x < 8 ? 0 : x - 8, y - 4, 13, 8, 2);
    INK(c, WHITE);
    color_icon(c, IconKeyBack, x < 8 ? 0 : x - 8, y - 3.7f, false);
    PLAIN(c);
    canvas_set_color(c, was ? ColorWhite : ColorBlack);
    return;
#endif
    for(int i = 0; i < 4; i++)
        canvas_draw_line(c, x - 5 + i, y - 1 - i, x - 5 + i, y - 1 + i);
    canvas_draw_line(c, x - 2, y - 1, x + 3, y - 1);
    canvas_draw_line(c, x + 4, y, x + 4, y + 2);
    canvas_draw_line(c, x, y + 3, x + 3, y + 3);
}

// Button picture and a word, ending at the right edge
static void ok_hint(Canvas* c, int y, const char* s) {
    right(c, 126, y, s);
    ok_icon(c, 126 - canvas_string_width(c, s) - 7, y - 4);
}

// Warning triangle in the title bar
static void sign(Canvas* c, int x) {
#ifdef PC_COLOR
    color_warning(c, x == 79 ? 82.3f : x - 4, 1, AMBER, RGB(0, 0, 0));
    return;
#endif
    canvas_draw_line(c, x, 2, x - 4, 8);
    canvas_draw_line(c, x, 2, x + 4, 8);
    canvas_draw_line(c, x - 4, 8, x + 4, 8);
    canvas_draw_line(c, x, 4, x, 5);
    canvas_draw_dot(c, x, 7);
}

static int fahr(int32_t temp) {
    return temp * 9 / 5 + 32;
}

// A temperature in the units picked in Settings
static const char* degrees(const Pc* p, char* t, size_t n, int32_t v) {
    if(v == NONE)
        snprintf(t, n, "--");
    else if(p->set[SetTemps] == 0)
        snprintf(t, n, "%dF / %ldC", fahr(v), (long)v);
    else if(p->set[SetTemps] == 1)
        snprintf(t, n, "%dF", fahr(v));
    else
        snprintf(t, n, "%ldC", (long)v);
    return t;
}

static bool any_bad(const Pc* p, uint8_t* count) {
    Code codes[8];
    *count = pc_codes(p, codes, 8);
    for(int i = 0; i < *count; i++)
        if(codes[i].bad) return true;
    return false;
}

void ui_right(Canvas* c, int x, int y, const char* s) {
    right(c, x, y, s);
}

void ui_mid(Canvas* c, int x, int y, const char* s) {
    mid(c, x, y, s);
}

static void header(Canvas* c, const Pc* p, const char* title) {
    // The battery needs some room
    bool cell = p->battery != NONE;
    canvas_draw_box(c, 0, 0, 128, 11);
    canvas_set_color(c, ColorWhite);
    canvas_set_font(c, FontPrimary);
    // While playing, a warning is only a few letters up here
    const char* tip = pc_tip(p);
    canvas_draw_str(c, 3, 9, tip ? tip : title);
    // The page dots. With the warning light on, only the ones around this page if there's no room for all of them.
    uint8_t n;
    const bool bad = any_bad(p, &n);
    int shown = 0, here = 0, all = 0;
    for(int i = PAGES - 1; i >= 0; i--) {
        if(!pc_page_shown(p, pc_order[i])) continue;
        if(pc_order[i] == p->page) here = all;
        all++;
    }
    const int room = !n ? PAGES : cell ? 6 : 10;
    int skip = here - room / 2;
    if(skip > all - room) skip = all - room;
    if(skip < 0) skip = 0;
    for(int i = PAGES - 1; i >= 0; i--) {
        if(!pc_page_shown(p, pc_order[i])) continue;
        const int dot = shown++ - skip;
        if(dot < 0 || dot >= room) continue;
        int x = (cell ? 98 : 114) - 3 * dot;
#ifdef PC_COLOR
        color_dot(c, x + (cell ? 1 : 8), 5, pc_order[i] == p->page ? 1.5f : 0.7f, pc_order[i] == p->page ? BARTEXT : color_fade(BARTEXT, 0.6f));
#else
        if(pc_order[i] == p->page)
            canvas_draw_box(c, x, 4, 3, 3);
        else
            canvas_draw_dot(c, x + 1, 5);
#endif
    }
    link_draw(c, p, 120, 1);
    battery_draw(c, p, 118, 9);
    // "check engine" light
    if(n && (!bad || p->frame % 8 < 5)) {
        sign(c, cell ? 75 : 79);
    }
    canvas_set_color(c, ColorBlack);
    canvas_set_font(c, FontSecondary);
}

static void bar(Canvas* c, int x, int y, int w, int h, int32_t v, int32_t peak) {
#ifdef PC_COLOR
    color_meter(c, x, y + 0.5f, w, h - 1, v / 100.0f, color_level((v - 30) / 70.0f));
    if(peak > 0) color_box(c, x + 1 + (peak > 100 ? 100 : peak) * (w - 3) / 100.0f, y - 0.5f, 1, h + 1, WHITE);
    return;
#endif
    INK(c, GREY);
    canvas_draw_frame(c, x, y, w, h);
    INK(c, color_level((v - 30) / 70.0f));
    if(v > 0) canvas_draw_box(c, x + 1, y + 1, v * (w - 2) / 100, h - 2);
    PLAIN(c);
    if(peak > 0) {
        int px = x + (peak >= 100 ? w - 2 : 1 + peak * (w - 2) / 100);
        canvas_draw_line(c, px, y - 1, px, y + h);
    }
}

// Laptop graphics cards switch off when nothing needs them, and then there's no real temperature
static const char* no_temp(const Pc* p, bool gpu) {
    const int32_t* v = p->v;
    return gpu && v[VGpu] == 0 && v[VGpuWatts] >= 0 && v[VGpuWatts] < 5 ? "asleep" : "no temp";
}

static bool gpu_asleep(const Pc* p) {
    return p->v[VGpuTemp] == NONE && no_temp(p, true)[0] == 'a';
}

// "last 115F 23%" for a sleeping graphics card, shorter if there's less room. Nothing if it was never awake.
static const char* gpu_last(Canvas* c, const Pc* p, char* t, size_t n, bool cel, int width) {
    char temp[12] = "", use[12] = "";
    if(p->gpu_temp != NONE) snprintf(temp, sizeof(temp), "%ld%c", (long)(cel ? p->gpu_temp : fahr(p->gpu_temp)), cel ? 'C' : 'F');
    if(p->gpu_use != NONE) snprintf(use, sizeof(use), "%s%ld%%", *temp ? " " : "", (long)p->gpu_use);
    if(!*temp && !*use) return "";
    snprintf(t, n, "last %s%s", temp, use);
    if((int)canvas_string_width(c, t) > width) snprintf(t, n, "%s%s", temp, use);
    return t;
}

// Little Zs that float up, one after the other
static void snore(Canvas* c, const Pc* p, int x, int y) {
    int n = p->frame / 6 % 4;
    INK(c, SKYBLUE);
    canvas_set_font(c, FontSecondary);
    if(n > 0) canvas_draw_str(c, x, y, "z");
    if(n > 1) canvas_draw_str(c, x + 6, y - 4, "z");
    canvas_set_font(c, FontPrimary);
    if(n > 2) canvas_draw_str(c, x + 12, y - 8, "Z");
    PLAIN(c);
}

static void gauge(Canvas* c, const Pc* p, int cx, const char* name, float needle, int32_t use, int32_t temp, int limit) {
    char t[40];
    const int cy = 41, r = 26;
#ifdef PC_COLOR
    color_arc(c, cx, cy, r - 1, 3.2f, 0.5f, 1.0f, DIM);
    if(use != NONE) color_level_arc(c, cx, cy, r - 1, 3.2f, 0.5f, 0.5f + needle / 200, 0.5f);
    for(int i = 0; i <= 10; i++) color_arc(c, cx, cy, r - 4.5f, i % 5 ? 0.7f : 1.6f, 0.4985f + i / 20.0f, 0.5015f + i / 20.0f, GREY);
    if(use != NONE) color_needle(c, cx, cy, r - 6, 0.5f + needle / 200, WHITE);
    color_dot(c, cx, cy, 3.6f, color_fade(ORANGE, 0.55f));
    color_dot(c, cx, cy, 3, ORANGE);
    color_dot(c, cx - 0.7f, cy - 0.8f, 1.1f, WHITE);
    PLAIN(c);
    for(int i = 0; i < 0; i++) {
#else
    for(int i = 0; i <= 80; i++) {
#endif
        float a = PI_F * (1 + i / 80.0f), ca = pc_sine(a + PI_F / 2), sa = pc_sine(a);
        canvas_draw_dot(c, cx + rnd(r * ca), cy + rnd(r * sa));
        if(i >= 68) { // red line
            canvas_draw_dot(c, cx + rnd((r - 1) * ca), cy + rnd((r - 1) * sa));
            canvas_draw_dot(c, cx + rnd((r - 2) * ca), cy + rnd((r - 2) * sa));
        }
        if(i % 8 == 0) {
            int len = i % 40 == 0 ? 5 : 3;
            canvas_draw_line(
                c, cx + rnd(r * ca), cy + rnd(r * sa), cx + rnd((r - len) * ca), cy + rnd((r - len) * sa));
        }
    }
#ifndef PC_COLOR
    if(use != NONE) {
        float a = PI_F * (1 + needle / 100);
        int tx = cx + rnd((r - 6) * pc_sine(a + PI_F / 2)), ty = cy + rnd((r - 6) * pc_sine(a));
        canvas_draw_line(c, cx, cy, tx, ty);
        canvas_draw_line(c, cx - 1, cy, tx, ty);
        canvas_draw_line(c, cx, cy - 1, tx, ty);
    }
    canvas_draw_disc(c, cx, cy, 2);
#endif
    canvas_set_font(c, FontPrimary);
    canvas_draw_str(c, cx - 28, 53, name);
    const bool asleep = name[0] == 'G' && gpu_asleep(p);
    if(asleep) {
        canvas_set_font(c, FontSecondary);
        right(c, cx + 29, 53, "asleep");
        mid(c, cx, 63, gpu_last(c, p, t, sizeof(t), true, 60));
        snore(c, p, cx - 8, cy - 5);
        return;
    }
    INK(c, color_level((use - 40) / 60.0f));
    right(c, cx + 29, 53, num(t, sizeof(t), use, "%"));
    canvas_set_font(c, FontSecondary);
    INK(c, temp == NONE ? GREY : color_level((temp - 45) / 50.0f));
    if(temp == NONE)
        mid(c, cx, 62, no_temp(p, name[0] == 'G'));
    else {
        // Always in C, next to the limit picked in Settings
        if(limit)
            snprintf(t, sizeof(t), "%ldC/%dC", (long)temp, limit);
        else
            snprintf(t, sizeof(t), "%ldC", (long)temp);
        mid(c, cx, 63, t);
    }
    PLAIN(c);
}

static void page_dash(Canvas* c, const Pc* p) {
    header(c, p, p->battery == NONE ? "DASHBOARD" : "DASH");
    gauge(c, p, 31, "CPU", p->needle[0], p->v[VCpu], p->v[VCpuTemp], pc_limit(p, WarnCpuTemp));
    gauge(c, p, 96, "GPU", p->needle[1], p->v[VGpu], p->v[VGpuTemp], pc_limit(p, WarnGpuTemp));
    INK(c, DIM);
    canvas_draw_line(c, 63, 14, 63, 62);
    PLAIN(c);
}

static void thermo(Canvas* c, const Pc* p, int y, const char* name, int32_t v, int32_t peak) {
    char t[40];
    canvas_set_font(c, FontPrimary);
    canvas_draw_str(c, 2, y + 11, name);
    canvas_set_font(c, FontBigNumbers);
    if(v == NONE) {
        canvas_set_font(c, FontSecondary);
        if(name[0] != 'G' || !gpu_asleep(p)) {
            canvas_draw_str(c, 28, y + 11, "This PC doesn't share it");
            return;
        }
        // What it was, if that's known
        char temp[24] = "", use[12] = "";
        if(p->gpu_temp != NONE && p->set[SetTemps] == 0)
            snprintf(temp, sizeof(temp), "%dF/%ldC", fahr(p->gpu_temp), (long)p->gpu_temp);
        else if(p->gpu_temp != NONE)
            degrees(p, temp, sizeof(temp), p->gpu_temp);
        if(p->gpu_use != NONE) snprintf(use, sizeof(use), "%s%ld%%", *temp ? " at " : "", (long)p->gpu_use);
        const bool any = *temp || *use;
        canvas_draw_str(c, 28, y + (any ? 8 : 11), "Asleep, nothing to cool");
        if(any) {
            snprintf(t, sizeof(t), "Last %s%s", temp, use);
            if(canvas_string_width(c, t) > 99 && *temp) snprintf(t, sizeof(t), "Last %s, %s", temp, use + 4); // without " at "
            canvas_draw_str(c, 28, y + 20, t);
        }
        return;
    }
    bool cel = p->set[SetTemps] == 2;
    snprintf(t, sizeof(t), "%ld", cel ? (long)v : (long)fahr(v));
    INK(c, color_level((v - 45) / 50.0f));
    canvas_draw_str(c, 27, y + 15, t);
    int x = 29 + canvas_string_width(c, t);
    canvas_set_font(c, FontPrimary);
    canvas_draw_str(c, x, y + 7, cel ? "C" : "F");
    PLAIN(c);
    canvas_set_font(c, FontSecondary);
    if(p->set[SetTemps] == 0) {
        snprintf(t, sizeof(t), "%ldC", (long)v);
        right(c, 126, y + 7, t);
    }
    snprintf(t, sizeof(t), cel ? "max %ldC" : "max %ldF", cel ? (long)peak : (long)fahr(peak));
#ifdef PC_COLOR
    y--;
#endif
    right(c, 126, y + 16, t);
#ifdef PC_COLOR
    y++;
#endif
    // tube from 20 to 100 C
    INK(c, GREY);
    canvas_draw_rframe(c, 7, y + 17, 119, 6, 2);
    INK(c, color_level(0));
    canvas_draw_disc(c, 5, y + 20, 3);
    int w = (v - 20) * 116 / 80;
    if(w > 116) w = 116;
#ifdef PC_COLOR
    for(int i = 0; i < w; i++) {
        INK(c, color_level((i * 80 / 116 - 25) / 50.0f));
        canvas_draw_box(c, 8 + i, y + 18, 1, 4);
    }
    PLAIN(c);
#else
    if(w > 0) canvas_draw_box(c, 8, y + 19, w, 2);
#endif
}

static void page_temps(Canvas* c, const Pc* p) {
    header(c, p, "TEMPS");
    thermo(c, p, 12, "CPU", p->v[VCpuTemp], p->peak[VCpuTemp]);
    thermo(c, p, 39, "GPU", p->v[VGpuTemp], p->peak[VGpuTemp]);
}

static void page_system(Canvas* c, const Pc* p) {
    char t[64], a[28], b[28];
    header(c, p, "SYSTEM");
    canvas_draw_str(c, 1, 21, "RAM");
    bar(c, 24, 14, 50, 7, p->v[VRam], p->peak[VRam]);
    snprintf(
        t,
        sizeof(t),
        "%s/%sGB",
        tenths(a, sizeof(a), p->v[VRamUsed]),
        tenths(b, sizeof(b), p->v[VRamTotal]));
    right(c, 128, 21, t);
    canvas_draw_str(c, 1, 31, "Disk");
    bar(c, 24, 24, 50, 7, p->v[VDiskBusy], p->peak[VDiskBusy]);
    snprintf(t, sizeof(t), "%s busy", num(a, sizeof(a), p->v[VDiskBusy], "%"));
    right(c, 128, 31, t);
    canvas_draw_str(c, 1, 41, "Used");
    bar(c, 24, 34, 50, 7, p->v[VDiskFull], NONE);
    snprintf(t, sizeof(t), "%s of C:", num(a, sizeof(a), p->v[VDiskFull], "%"));
    right(c, 128, 41, t);
    INK(c, DIM);
    canvas_draw_line(c, 0, 44, 127, 44);
    INK(c, SKYBLUE);
    snprintf(t, sizeof(t), "Down %s", speed(a, sizeof(a), p->v[VNetDown]));
    canvas_draw_str(c, 1, 53, t);
    INK(c, GREEN);
    snprintf(t, sizeof(t), "Up %s", speed(a, sizeof(a), p->v[VNetUp]));
    canvas_draw_str(c, 1, 62, t);
    PLAIN(c);
    if(p->v[VCpuMhz] != NONE) {
        snprintf(
            t, sizeof(t), "CPU %ld.%ldGHz", (long)(p->v[VCpuMhz] / 1000), (long)(p->v[VCpuMhz] % 1000 / 100));
        right(c, 128, 53, t);
    }
    if(p->v[VGpuWatts] != NONE) {
        snprintf(t, sizeof(t), "GPU %ldW", (long)p->v[VGpuWatts]);
        right(c, 128, 62, t);
    } else if(p->v[VBattery] != NONE) {
        snprintf(t, sizeof(t), "Battery %ld%%", (long)p->v[VBattery]);
        right(c, 128, 62, t);
    }
}

// "1h 5m", or "12 min" when it's less than an hour
static const char* minutes(char* t, size_t n, int32_t m) {
    if(m < 60)
        snprintf(t, n, "%ld min", (long)m);
    else
        snprintf(t, n, "%ldh %ldm", (long)m / 60, (long)m % 60);
    return t;
}

// The laptop's battery. It's only there if the PC has one.
static void page_laptop(Canvas* c, const Pc* p) {
    const Laptop* l = &p->laptop;
    char t[40], a[16];
    header(c, p, "LAPTOP");
    if(!pc_tip(p)) {
#ifdef PC_COLOR
        INK(c, BARTEXT);
#else
        canvas_set_color(c, ColorWhite);
#endif
        canvas_draw_str(c, 48, 9, l->sheet ? "2/2" : "1/2");
        canvas_set_color(c, ColorBlack);
        PLAIN(c);
    }
    const bool plugged = l->state != LapOut;
    if(!l->sheet) {
        // A big battery that fills up while it charges
        INK(c, l->percent <= 10 ? RED : l->percent <= 25 ? AMBER : GREEN);
        int full = 50 * l->percent / 100, fill = full;
        if(l->state == LapCharging) fill += (int)(p->frame / 2 % 8) * (50 - full) / 7;
        if(full) canvas_draw_box(c, 5, 18, full, 16);
        for(int x = full; x < fill; x += 2) canvas_draw_line(c, 5 + x, 18, 5 + x, 33);
        PLAIN(c);
        canvas_draw_rframe(c, 2, 15, 56, 22, 3);
        canvas_draw_box(c, 58, 21, 3, 10);
        canvas_set_font(c, FontBigNumbers);
        snprintf(t, sizeof(t), "%d", l->percent);
        const int w = canvas_string_width(c, t);
        canvas_draw_str(c, 70, 33, t);
        canvas_set_font(c, FontPrimary);
        canvas_draw_str(c, 72 + w, 33, "%");
        if(l->state == LapFull)
            snprintf(t, sizeof(t), "Fully charged");
        else if(l->state == LapHolding)
            snprintf(t, sizeof(t), "Not charging");
        else if(l->left < 0)
            snprintf(t, sizeof(t), "Working out the time...");
        else
            snprintf(t, sizeof(t), l->state == LapCharging ? "Full in about %s" : "About %s left", minutes(a, sizeof(a), l->left));
        ui_mid(c, 64, 49, t);
        canvas_set_font(c, FontSecondary);
        static const char* const names[] = {"", "Charging", "On battery", "Plugged in", "Plugged in", "Weak charger"};
        INK(c, l->state == LapWeak ? AMBER : GREY);
        t[0] = 0;
        if(l->watts > 0) snprintf(t, sizeof(t), "%d.%d W", l->watts / 10, l->watts % 10);
        ui_right(c, 127, 61, t);
        const int room = 124 - canvas_string_width(c, t);
        snprintf(t, sizeof(t), "%s %s", names[l->state], minutes(a, sizeof(a), l->mins));
        ui_fit(c, 1, 61, room, t);
        PLAIN(c);
        return;
    }
    int y = 20;
#define ROW(ok, name, ...) \
    if((ok) && y <= 60) { \
        canvas_draw_str(c, 1, y, name); \
        snprintf(t, sizeof(t), __VA_ARGS__); \
        ui_right(c, 127, y, t); \
        y += 10; \
    }
    ROW(l->design > 0 && l->full > 0, "Health", "%ld%%", l->full >= l->design ? 100L : l->full * 100L / l->design)
    ROW(l->full > 0, "Holds", l->design > 0 ? "%d.%d of %d.%d Wh" : "%d.%d Wh", l->full / 10, l->full % 10, l->design / 10, l->design % 10)
    ROW(l->now >= 0, "In it now", "%d.%d Wh", l->now / 10, l->now % 10)
    ROW(true, plugged ? "Plugged in" : "Unplugged", "%s%d%% in %s", l->change > 0 ? "+" : "", l->change, minutes(a, sizeof(a), l->mins))
    ROW(l->cycles > 0, "Charge cycles", "%d", l->cycles)
    ROW(l->volts > 0, "Voltage", "%d.%d V", l->volts / 10, l->volts % 10)
#undef ROW
}

static void page_graph(Canvas* c, const Pc* p) {
    static const char* const names[] = {"CPU %", "GPU %", "CPU TEMP", "GPU TEMP"};
    char t[40];
    header(c, p, names[p->series]);
    const int8_t* h = p->hist[p->series];
    const int gx = 23, gy = 14, gh = 48;
    bool temp = p->series >= 2, cel = p->set[SetTemps] == 2;
    int lo = temp ? 20 : 0, hi = 100;
    INK(c, GREY);
    canvas_draw_line(c, gx - 1, gy, gx - 1, gy + gh);
    canvas_draw_line(c, gx - 1, gy + gh, 127, gy + gh);
    for(int x = gx + 1; x < 128; x += 4) {
        canvas_draw_dot(c, x, gy);
        canvas_draw_dot(c, x, gy + gh / 2);
    }
    int last = -1, now = NONE;
    for(int i = 0; i < p->hist_n; i++) {
        if(h[i] < 0) {
            last = -1;
            continue;
        }
        int v = h[i] < lo ? lo : h[i] > hi ? hi : h[i];
        int y = gy + gh - 1 - (v - lo) * (gh - 1) / (hi - lo);
#ifdef PC_COLOR
        uint16_t hue = color_level(temp ? (v - 45) / 50.0f : (v - 20) / 80.0f);
        INK(c, color_fade(hue, 0.35f));
        canvas_draw_box(c, gx + i, y + 1, 1, gy + gh - y - 1);
        INK(c, hue);
        canvas_draw_box(c, gx + i, last >= 0 && last < y ? last : y, 1, 1 + (last > y ? last - y : last >= 0 ? y - last : 0));
#else
        if(last >= 0) canvas_draw_line(c, gx + i - 1, last, gx + i, y);
        for(int q = y + 2; q < gy + gh; q++)
            if((q + i) % 3 == 0) canvas_draw_dot(c, gx + i, q);
#endif
        last = y;
        now = h[i];
    }
    INK(c, WHITE);
    if(last >= 0 && p->frame % 8 < 5) canvas_draw_disc(c, gx + p->hist_n - 1, last, 2);
    INK(c, GREY);
    canvas_draw_str(c, 1, 21, temp && !cel ? "212" : "100");
    canvas_draw_str(c, 1, 62, !temp ? "0" : cel ? "20" : "68");
    PLAIN(c);
    canvas_set_font(c, FontPrimary);
    canvas_draw_str(c, 1, 42, num(t, sizeof(t), now == NONE || !temp || cel ? now : fahr(now), ""));
}

// Shortens text until it fits
static void fit(Canvas* c, int x, int y, int width, const char* s) {
    char t[32];
    snprintf(t, sizeof(t), "%s", s);
    for(size_t n = strlen(t); n && canvas_string_width(c, t) > width; n--) t[n - 1] = 0;
    canvas_draw_str(c, x, y, t);
}

void ui_fit(Canvas* c, int x, int y, int width, const char* s) {
    if(canvas_string_width(c, s) <= width) {
        canvas_draw_str(c, x, y, s);
        return;
    }
    // Too long, so it ends with two dots
    char t[40];
    snprintf(t, sizeof(t), "%s", s);
    size_t n = strlen(t);
    if(n > sizeof(t) - 3) n = sizeof(t) - 3;
    do {
        while(n > 1 && t[n - 1] == ' ') n--;
        memcpy(t + n, "..", 3);
    } while(canvas_string_width(c, t) > width && --n > 1);
    canvas_draw_str(c, x, y, t);
}

void ui_sign(Canvas* c, int x, int y) {
#ifdef PC_COLOR
    color_warning(c, x - 4, y, AMBER, RGB(0, 0, 0));
    return;
#endif
    canvas_draw_line(c, x, y, x - 4, y + 6);
    canvas_draw_line(c, x, y, x + 4, y + 6);
    canvas_draw_line(c, x - 4, y + 6, x + 4, y + 6);
    canvas_draw_line(c, x, y + 2, x, y + 4);
}

void ui_header(Canvas* c, const Pc* p, const char* title) {
    header(c, p, title);
}

static const char* played(char* t, size_t n, int32_t mins) {
    if(mins >= 60)
        snprintf(t, n, "%ldh %ldm", (long)(mins / 60), (long)(mins % 60));
    else
        snprintf(t, n, "%ldm", (long)mins);
    return t;
}

static void game_side(Canvas* c, const Pc* p, int x, const char* name, int32_t temp, int32_t use) {
    char t[24];
    bool cel = p->set[SetTemps] == 2;
    canvas_draw_str(c, x, 31, name);
    if(name[0] == 'G' && gpu_asleep(p)) {
        right(c, x + 61, 31, "asleep");
        const char* last = gpu_last(c, p, t, sizeof(t), cel, 61);
        canvas_draw_str(c, x, 41, *last ? last : "0%");
        bar(c, x, 44, 61, 7, use, NONE);
        return;
    }
    canvas_draw_str(c, x, 41, num(t, sizeof(t), use, "%"));
    if(temp == NONE)
        right(c, x + 60, 38, no_temp(p, name[0] == 'G'));
    else {
        num(t, sizeof(t), cel ? temp : fahr(temp), "");
        canvas_set_font(c, FontBigNumbers);
        int w = canvas_string_width(c, t);
        INK(c, color_level((temp - 45) / 50.0f));
        canvas_draw_str(c, x + 54 - w, 40, t);
        canvas_set_font(c, FontPrimary);
        canvas_draw_str(c, x + 55, 32, cel ? "C" : "F");
        PLAIN(c);
    }
    canvas_set_font(c, FontSecondary);
    bar(c, x, 44, 61, 7, use, NONE);
}

static void page_game(Canvas* c, const Pc* p) {
    const Game* g = &p->game;
    char t[40], a[24], b[24];
    uint8_t sheets = recap_sheets(p), sheet = g->sheet < sheets ? g->sheet : 0;
    bool more = !g->on && g->recap && sheets > 1;
    header(c, p, g->on || !g->recap ? (p->battery == NONE ? "GAME MODE" : "GAMING") : "GG!");
    if(more) {
        if(!pc_tip(p)) {
            // "1/3" in the title, and arrows to show there's more
            canvas_set_color(c, ColorWhite);
            snprintf(t, sizeof(t), "%d/%d", sheet + 1, sheets);
#ifdef PC_COLOR
            canvas_set_color(c, ColorBlack);
            INK(c, BARTEXT);
#endif
            canvas_draw_str(c, 26, 9, t);
            PLAIN(c);
#ifdef PC_COLOR
            for(int i = 0; i < 6; i++) {
                float up = i / 1.875f;
                if(sheet) color_box(c, 48 - up, 3 + up, 2 * up + 0.6f, 0.55f, BARTEXT);
                if(sheet + 1 < sheets) color_box(c, 57 - up, 7 - up, 2 * up + 0.6f, 0.55f, BARTEXT);
            }
#else
            for(int i = 0; i < 3; i++) {
                if(sheet) canvas_draw_line(c, 50 - i, 3 + i, 50 + i, 3 + i);
                if(sheet + 1 < sheets) canvas_draw_line(c, 58 - i, 7 - i, 58 + i, 7 - i);
            }
#endif
            canvas_set_color(c, ColorBlack);
        }
        if(sheet + 1 < sheets) { // the last one is about the PC
            (p->zt.id == g->id ? zomb_trip_draw : trip_draw)(c, p, sheet);
            return;
        }
    }
    if(g->on) {
        played(t, sizeof(t), g->secs / 60);
        right(c, 128, 20, t);
        fit(c, 1, 20, 122 - canvas_string_width(c, t), g->name);
        game_side(c, p, 1, "CPU", p->v[VCpuTemp], p->v[VCpu]);
        game_side(c, p, 66, "GPU", p->v[VGpuTemp], p->v[VGpu]);
        canvas_set_font(c, FontSecondary);
        snprintf(t, sizeof(t), "RAM %s", num(a, sizeof(a), p->v[VRam], "%"));
        canvas_draw_str(c, 1, 62, t);
        if(p->v[VVramTotal] > 0) {
            snprintf(t, sizeof(t), "VRAM %ld%%", (long)p->v[VVramUsed] * 100 / (long)p->v[VVramTotal]);
            mid(c, 72, 62, t);
        }
        if(p->v[VGpuWatts] != NONE) right(c, 127, 62, num(t, sizeof(t), p->v[VGpuWatts], "W"));
    } else {
        canvas_set_font(c, FontPrimary);
        fit(c, 1, 22, 126, g->last);
        canvas_set_font(c, FontSecondary);
        snprintf(t, sizeof(t), "You played for %s", played(a, sizeof(a), g->mins));
        canvas_draw_str(c, 1, 32, t);
        bool cel = p->set[SetTemps] == 2;
        const char* unit = cel ? "C" : "F";
        right(c, 86, 42, "CPU");
        right(c, 118, 42, "GPU");
        canvas_draw_str(c, 1, 51, "Hottest");
        right(c, 88, 51, num(a, sizeof(a), g->cpu_temp < 0 || cel ? g->cpu_temp : fahr(g->cpu_temp), unit));
        right(c, 120, 51, num(b, sizeof(b), g->gpu_temp < 0 || cel ? g->gpu_temp : fahr(g->gpu_temp), unit));
        canvas_draw_str(c, 1, 61, "Average");
        right(c, 88, 61, num(a, sizeof(a), g->cpu, "%"));
        right(c, 120, 61, num(b, sizeof(b), g->gpu, "%"));
    }
}

static void page_codes(Canvas* c, const Pc* p) {
    Code codes[CODES];
    char t[40];
    uint8_t n = pc_codes(p, codes, CODES);
    header(c, p, "CODES");
    if(!n) {
        INK(c, GREEN);
        canvas_draw_circle(c, 64, 29, 12);
        canvas_draw_circle(c, 64, 29, 11);
#ifdef PC_COLOR
        color_line(c, 58.5f, 29.5f, 62.5f, 33.5f, 1.8f, GREEN);
        color_line(c, 62.5f, 33.5f, 70, 25, 1.8f, GREEN);
#else
        for(int k = 0; k < 3; k++) {
            canvas_draw_line(c, 58, 28 + k, 62, 32 + k);
            canvas_draw_line(c, 62, 32 + k, 70, 23 + k);
        }
#endif
        canvas_set_font(c, FontPrimary);
        PLAIN(c);
        uint8_t cleared = pc_cleared(p);
        mid(c, 64, 53, cleared ? "All cleared" : "No codes found");
        canvas_set_font(c, FontSecondary);
        if(cleared) {
            snprintf(t, sizeof(t), "Hold " KEY_OK " to bring back %u", cleared);
            mid(c, 64, 62, t);
        } else
            mid(c, 64, 62, "Your PC looks healthy");
        return;
    }
    int sel = p->sel < n ? p->sel : n - 1;
    int top = sel > 3 ? sel - 3 : 0;
    for(int i = 0; i < 4 && top + i < n; i++) {
        int y = 13 + i * 10;
        const Code* k = &codes[top + i];
        bool on = top + i == sel;
        if(on) canvas_draw_rbox(c, 0, y, 128, 10, 1);
        if(on) canvas_set_color(c, ColorWhite);
#ifdef PC_COLOR
        canvas_set_color(c, ColorBlack);
        INK(c, k->bad ? RED : AMBER);
        canvas_draw_rbox(c, 1, y + 1, 31, 8, 1);
        PLAIN(c);
        canvas_set_color(c, ColorWhite);
        if(0) {
#else
        if(k->bad) {
#endif
            canvas_draw_rbox(c, 1, y + 1, 31, 8, 1);
            canvas_set_color(c, on ? ColorBlack : ColorWhite);
        } else {
#ifndef PC_COLOR
            canvas_draw_rframe(c, 1, y + 1, 31, 8, 1);
#endif
        }
        mid(c, 16, y + 9, k->code);
        canvas_set_color(c, on ? ColorWhite : ColorBlack);
        canvas_draw_str(c, 35, y + 8, k->text);
        canvas_set_color(c, ColorBlack);
    }
    snprintf(t, sizeof(t), "%d of %u", sel + 1, n);
    canvas_draw_str(c, 1, 62, t);
    // Says so for three seconds after clearing one
    if(p->cleared_frame && p->frame - p->cleared_frame < 30)
        mid(c, 64, 62, "Cleared!");
    else
        mid(c, 64, 62, "Hold: clear");
    ok_hint(c, 62, "fix");
}

static void job_box(Canvas* c, const Pc* p) {
    canvas_set_color(c, ColorWhite);
    canvas_draw_box(c, 4, 13, 120, 48);
#ifdef PC_COLOR // the bigger letters would stick out from under it
    canvas_draw_box(c, 0, 11, 128, 53);
#endif
    canvas_set_color(c, ColorBlack);
    INK(c, ORANGE);
    canvas_draw_rframe(c, 4, 13, 120, 48, 3);
    canvas_draw_rframe(c, 5, 14, 118, 46, 2);
    PLAIN(c);
    canvas_set_font(c, FontPrimary);
    static const char* const titles[] = {"", "Fix this?", "Asking the PC...", "Done!", "No answer"};
    bool restart = p->fix == FixRestart, stop = p->fix == FixStop, update = p->fix == FixUpdate;
    mid(c, 64, 27, update && p->job == JobConfirm ? "Update ready!" : titles[p->job]);
    canvas_set_font(c, FontSecondary);
    switch(p->job) {
    case JobConfirm:
        if(update) {
            char t[32];
            snprintf(t, sizeof(t), "Install version %s?", p->offer);
            mid(c, 64, 38, t);
        } else
            mid(c, 64, 38, pc_fix_text(p->fix));
        if(restart) mid(c, 64, 47, "Save your work first!");
        if(restart) canvas_draw_str(c, 14, 57, "Hold");
        ok_icon(c, 40, 53);
        canvas_draw_str(c, 47, 57, "yes");
        back_icon(c, 84, 53);
        canvas_draw_str(c, 92, 57, "no");
        break;
    case JobSending:
        mid(c, 64, 40, pc_fix_text(p->fix));
        for(int i = 0; i < 3; i++)
            if((int)(p->frame / 3 % 4) > i) canvas_draw_disc(c, 56 + i * 8, 50, 2);
        break;
    case JobDone:
        mid(c, 64, 40, restart ? "Your PC is restarting" :
                      stop    ? "The PC program stopped" :
                      update  ? "Updating, one moment" :
                                "Look at your PC screen");
        break;
    default:
        mid(c, 64, 39, "Update PC Scanner on the");
        mid(c, 64, 48, "PC, or try again");
        break;
    }
}

static void page_info(Canvas* c, const Pc* p) {
    char t[64];
    header(c, p, "THIS PC");
    canvas_set_font(c, FontPrimary);
    canvas_draw_str(c, 1, 21, p->host[0] ? p->host : "Unknown PC");
    canvas_set_font(c, FontSecondary);
    right(c, 128, 21, p->wireless ? "BT" : "USB");
    canvas_draw_str(c, 1, 31, p->cpu[0] ? p->cpu : "CPU: unknown");
    canvas_draw_str(c, 1, 40, p->gpu[0] ? p->gpu : "GPU: unknown");
    long up = p->v[VUptime];
    if(up >= 0) {
        if(up >= 1440)
            snprintf(t, sizeof(t), "On for %ldd %ldh", up / 1440, up % 1440 / 60);
        else
            snprintf(t, sizeof(t), "On for %ldh %ldm", up / 60, up % 60);
        canvas_draw_str(c, 1, 49, t);
    }
    if(p->v[VProcs] != NONE) {
        snprintf(t, sizeof(t), "%ld apps", (long)p->v[VProcs]);
        right(c, 128, 49, t);
    }
    canvas_draw_line(c, 0, 52, 127, 52);
    char a[24], b[24];
    snprintf(
        t,
        sizeof(t),
        "Peak %s / %s",
        num(a, sizeof(a), p->peak[VCpu], "%"),
        num(b, sizeof(b), p->peak[VGpu], "%"));
    canvas_draw_str(c, 1, 62, t);
    ok_hint(c, 63, "reset");
}

static const char* set_value(const Pc* p, int s, char* t, size_t n) {
    static const char* const light[] = {"Always on", "Dim", "Auto off"};
    static const char* const temps[] = {"F and C", "F", "C"};
    static const char* const flip[] = {"Off", "5 sec", "10 sec"};
    static const char* const back[] = {"In 1 hour", "In 4 hours", "In a day", "In a week"};
    static const char* const speeds[] = {"Like the game", "mph", "km/h"};
    static const char* const savers[] = {"Off", "Car", "Badge", "Clock", "Stars", "Night road"};
    static const char* const after[] = {"5 min", "10 min", "20 min", "30 min"};
    if(s == SetTest) return "Try it";
    if(s == SetShow) return "Go";
    uint8_t v = p->set[s];
    if(s == SetLight) return light[v];
    if(s == SetTemps) return temps[v];
    if(s == SetZTemps) return temps[v + 1];
    if(s == SetFlip) return flip[v];
    if(s == SetSpeed) return speeds[v];
    if(s == SetReturn) return back[v];
    if(s == SetSaver) return savers[v];
    if(s == SetSaverAfter) return after[v];
    if(s == SetBrakeHot || s == SetBrakeCritical) {
        snprintf(t, n, "%d C", brake_limit(p, s == SetBrakeHot ? HeatHot : HeatCritical));
        return t;
    }
    if(s >= SetZHealth && s <= SetZTired) { // the same numbers as in zomb.c
        static const uint8_t low[] = {0, 80, 60, 40, 20}, high[] = {0, 25, 40, 55, 70};
        if(!v) return "Off";
        snprintf(t, n, "%d%%", s == SetZHealth ? low[v] : high[v]);
        return t;
    }
    if(s == SetTurns || s == SetBrakes || s == SetZAlert) return v == TURNS_BUZZ ? "On + buzz" : v ? "On" : "Off";
    if(s == SetLean) return v == 3 ? "High" : v == 2 ? "Med" : v ? "Low" : "Off";
    if(s == SetShake) return v == SHAKE_FAST ? "Fast" : v == SHAKE_SLOW ? "Slow" : "Off";
    if(s < SetCpuTemp || s >= SetBoot) return v ? "On" : "Off";
    int limit = pc_limit(p, s - SetCpuTemp);
    if(!limit) return "Off";
    if(s <= SetGpuTemp) return degrees(p, t, n, limit);
    snprintf(t, n, "%d%%", limit);
    return t;
}

static void folder_icon(Canvas* c, int x, int y) {
#ifdef PC_COLOR
    (void)x;
    return;
#endif
    canvas_draw_line(c, x + 1, y, x + 3, y);
    canvas_draw_frame(c, x, y + 1, 10, 7);
}

static void page_settings(Canvas* c, const Pc* p) {
    // By setting, in the order of the list in pc.h
    static const char* const names[SetRows] = {
        "Backlight",
#ifdef PC_COLOR
        "Black background",
#else
        "Dark screen",
#endif
         "Temps in", "Auto-flip", "Warnings", "- Buzz", "- Flash", "- Message",
        "- Red light", "- CPU temp", "- GPU temp", "- CPU use", "- GPU use", "Boot screen", "Game mode", "Speed in", "Shift light", "Codes return", "Low battery", "Tach shake", "Crash shake", "Coordinates", "Speed limit", "Screen saver", "Starts after", "Turn alerts", "Route opens map", "Brakes hot at", "Brakes critical", "Brake alerts", "Lean and bumps", "Cracked screen", "Fire on screen", "Water on screen", "Smoke and leaks", "Opens by itself", "Alerts", "- Health below", "- Hunger from", "- Thirst from", "- Tired from", "Tips", "Smart Swap", "- Flash light", "Temps in", "Test warning", "Show it now"};
    static const char* const folders[FOLDERS] = {"Screen", "PC and games", "BeamNG", "Zomboid", "PC warnings"};
    static const char* const titles[FOLDERS + 1] = {"SETTINGS", "SCREEN", "PC", "BEAMNG", "ZOMBOID", "WARNINGS"};
    char t[40];
    uint8_t folder = p->folder <= FOLDERS ? p->folder : 0, rows = pc_rows(folder);
    int sel = p->set_sel < rows ? p->set_sel : rows - 1;
    header(c, p, titles[folder]);
    int top = sel < 2 ? 0 : sel - 2;
    if(top > rows - 5) top = rows - 5;
    if(top < 0) top = 0;
    int wide = rows > 5 ? 124 : 128; // room for the scroll bar
    for(int i = 0; i < 5 && top + i < rows; i++) {
        int row = top + i, y = 13 + i * 10;
        if(row == sel) {
            INK(c, SKYBLUE);
            canvas_draw_rbox(c, 0, y, wide, 10, 1);
            PLAIN(c);
            canvas_set_color(c, ColorWhite);
        }
        if(folder) {
            Setting s = pc_row(folder, row);
            const char* v = set_value(p, s, t, sizeof(t));
            if(row == sel) ok_icon(c, wide - 11 - canvas_string_width(c, v), y + 5);
            canvas_draw_str(c, 3, y + 8, names[s]);
            right(c, wide - 3, y + 8, v);
        } else {
            folder_icon(c, 3, y + 1);
#ifdef PC_COLOR // each one has its own picture and color
            static const uint8_t pics[FOLDERS] = {PicScreen, PicGame, PicCar, PicForce, IconWarn};
            static const uint16_t hues[FOLDERS] = {LAMPBLUE, RGB(190, 130, 255), HOT, GREEN, AMBER};
            canvas_set_color(c, ColorBlack);
            INK(c, row == sel ? BLACK : hues[row]);
            color_icon(c, pics[row], 3.5f, y + (row == 2 ? 0.8f : 0.3f), false);
            PLAIN(c);
            if(row == sel) canvas_set_color(c, ColorWhite);
#endif
            canvas_draw_str(c, 17, y + 8, folders[row]);
#ifdef PC_COLOR
            color_line(c, 119.5f, y + 1.8f, 122, y + 4.5f, 1, row == sel ? BLACK : GREY);
            color_line(c, 122, y + 4.5f, 119.5f, y + 7.2f, 1, row == sel ? BLACK : GREY);
#else
            for(int k = 0; k < 3; k++) canvas_draw_line(c, 120 + k, y + 2 + k, 120 + k, y + 7 - k);
#endif
        }
        canvas_set_color(c, ColorBlack);
    }
    if(rows > 5) {
        for(int y = 13; y < 63; y += 2) canvas_draw_dot(c, 126, y);
        canvas_draw_box(c, 125, 13 + sel * 42 / (rows - 1), 3, 8);
    } else if(folder && rows < 5) {
        back_icon(c, 86, 58);
        canvas_draw_str(c, 94, 62, "folders");
    }
}

static const char* after(const char* s, const char* brand) {
    size_t n = strlen(brand);
    return strncmp(s, brand, n) == 0 ? s + n : s;
}

static void page_boot(Canvas* c, const Pc* p) {
    static const char* const names[] = {"Link", "PC", "CPU", "GPU", "Temp", "RAM"};
    int age = p->frame - p->boot_frame;
    const int rows = p->temps[0] ? 6 : 5, step = p->temps[0] ? 8 : 9; // an older PC program doesn't say
    char ram[24], t[16];
    snprintf(ram, sizeof(ram), "%s GB", tenths(t, sizeof(t), p->v[VRamTotal]));
    const char* const values[] = {
        p->wireless ? "Bluetooth" : "USB cable",
        p->host,
        after(p->cpu, "Intel Core "),
        after(p->gpu, "NVIDIA "),
        p->temps[0] == '-' ? "" : p->temps,
        p->v[VRamTotal] == NONE ? "" : ram,
    };
    canvas_draw_box(c, 0, 0, 128, 11);
    canvas_set_color(c, ColorWhite);
    canvas_set_font(c, FontPrimary);
    canvas_draw_str(c, 3, 9, "PC SCANNER");
    canvas_set_font(c, FontSecondary);
    right(c, 125, 9, age >= rows * 6 ? "READY" : "v" APP_VERSION);
    canvas_set_color(c, ColorBlack);
    // One line every 0.6 seconds, ticked off a moment after it appears
    for(int i = 0; i < rows && age >= i * 6; i++) {
        int y = (rows == 6 ? 19 : 20) + i * step, k = rows == 5 && i == 4 ? 5 : i;
        bool known = values[k][0];
        canvas_draw_str(c, 1, y, names[k]);
        fit(c, rows == 6 ? 28 : 26, y, rows == 6 ? 88 : 86, known ? values[k] : "not found");
        if(age < i * 6 + 3)
            right(c, 127, y, age % 2 ? "." : "..");
        else if(known) {
            INK(c, GREEN);
#ifdef PC_COLOR
            color_line(c, 118.5f, y - 3.2f, 121, y - 0.8f, 1.1f, GREEN);
            color_line(c, 121, y - 0.8f, 125.5f, y - 6, 1.1f, GREEN);
            PLAIN(c);
            continue;
#endif
            canvas_draw_line(c, 119, y - 4, 121, y - 2);
            canvas_draw_line(c, 121, y - 2, 126, y - 7);
            canvas_draw_line(c, 119, y - 3, 121, y - 1);
            canvas_draw_line(c, 121, y - 1, 126, y - 6);
            PLAIN(c);
        } else
            right(c, 127, y, "--");
    }
    int w = age > rows * 6 ? 126 : age * 126 / (rows * 6);
    canvas_draw_frame(c, 0, rows == 6 ? 61 : 59, 128, rows == 6 ? 3 : 5);
    INK(c, ORANGE);
    if(w > 0) canvas_draw_box(c, 1, rows == 6 ? 62 : 60, w, rows == 6 ? 1 : 3);
    PLAIN(c);
}

static void page_warn(Canvas* c, const Pc* p) {
    static const char* const names[WarnCount] = {
        "CPU TOO HOT", "GPU TOO HOT", "CPU MAXED OUT", "GPU MAXED OUT"};
    static const uint8_t source[WarnCount] = {VCpuTemp, VGpuTemp, VCpu, VGpu};
    char t[40];
    INK(c, REDBACK);
    PAPER(c, WHITE);
    canvas_draw_box(c, 0, 0, 128, 11);
    canvas_set_color(c, ColorWhite);
    canvas_set_font(c, FontPrimary);
    mid(c, 64, 9, p->testing ? "TEST WARNING" : "WARNING!");
    sign(c, 8);
    sign(c, 119);
    canvas_set_color(c, ColorBlack);
    PLAIN(c);
    int n = 0;
    for(int w = 0; w < WarnCount; w++) n += p->warn >> w & 1;
    bool cel = p->set[SetTemps] == 2;
    int y = 23;
    for(int w = 0; w < WarnCount; w++) {
        if(!(p->warn >> w & 1)) continue;
        int32_t v = p->v[source[w]];
        const char* unit = w > WarnGpuTemp ? "%" : cel ? "C" : "F";
        if(v != NONE && w <= WarnGpuTemp && !cel) v = fahr(v);
        if(n > 1) {
            canvas_draw_str(c, 2, y, names[w]);
            right(c, 126, y, num(t, sizeof(t), v, unit));
            y += 10;
            continue;
        }
        mid(c, 64, 25, names[w]);
        if(v == NONE) continue;
        num(t, sizeof(t), v, "");
        canvas_set_font(c, FontBigNumbers);
        int width = canvas_string_width(c, t);
        INK(c, RED);
        canvas_draw_str(c, 60 - width / 2, 47, t);
        canvas_set_font(c, FontPrimary);
        canvas_draw_str(c, 62 + width - width / 2, 47, unit);
        PLAIN(c);
    }
    canvas_set_font(c, FontSecondary);
    ok_hint(c, 62, "got it");
}

static void page_quit(Canvas* c, const Pc* p) {
    header(c, p, "QUIT");
    canvas_draw_rframe(c, 0, 14, 128, 24, 3);
    ok_icon(c, 12, 26);
    canvas_draw_rframe(c, 0, 40, 128, 24, 3);
    back_icon(c, 12, 52);
    canvas_set_font(c, FontPrimary);
#ifdef PC_COLOR // there's nothing to go back to on this one
    canvas_draw_str(c, 22, 25, "Stop the PC program");
    canvas_draw_str(c, 22, 51, "Go back");
    canvas_set_font(c, FontSecondary);
    canvas_draw_str(c, 22, 35, "This waits until it's back");
    canvas_draw_str(c, 22, 61, "Keep everything running");
#else
    canvas_draw_str(c, 24, 25, "Quit both");
    canvas_draw_str(c, 24, 51, "Quit just this app");
    canvas_set_font(c, FontSecondary);
    canvas_draw_str(c, 24, 35, DEVICE " and PC program");
    canvas_draw_str(c, 24, 61, "PC keeps running");
#endif
}

static void page_update_plain(Canvas* c, const Pc* p) {
    static const char* const titles[] = {"", "Getting the new version", "Checking it...", "Done! Restarting...", "That didn't work"};
    const Update* u = &p->update;
    char t[16];
    canvas_draw_box(c, 0, 0, 128, 11);
    canvas_set_color(c, ColorWhite);
    canvas_set_font(c, FontPrimary);
    canvas_draw_str(c, 3, 9, "UPDATE");
    canvas_set_color(c, ColorBlack);
    canvas_set_font(c, FontSecondary);
    mid(c, 64, 22, titles[u->state]);
    if(u->state == UpdateFailed) {
        mid(c, 64, 36, "Nothing was changed");
        return;
    }
    int percent = u->size ? u->got * 100 / u->size : 0;
    canvas_draw_rframe(c, 8, 28, 112, 12, 3);
    int w = percent * 108 / 100;
    INK(c, GREEN);
    if(w > 0) canvas_draw_box(c, 10, 30, w, 8);
    PLAIN(c);
    canvas_set_font(c, FontPrimary);
    snprintf(t, sizeof(t), "%d%%", percent);
    mid(c, 64, 52, t);
    if(u->state == UpdateReceiving) {
        canvas_set_font(c, FontSecondary);
        back_icon(c, 7, 59);
        canvas_draw_str(c, 17, 63, "cancel");
    }
}

// Like an installer on a PC: the files go by with what happens to them
static void page_update(Canvas* c, const Pc* p) {
    static const char* const what[] = {"done", "same", "updated", "new"};
    const Update* u = &p->update;
    // An older PC program doesn't send the list
    if(u->state == UpdateFailed || !u->parts || u->have != (1UL << u->parts) - 1) {
        page_update_plain(c, p);
        return;
    }
    char t[32];
    uint32_t total = 0, before = 0, got = 0;
    for(int i = 0; i < u->parts; i++) total += u->part[i].size;
    if(u->size) got = (uint64_t)u->got * total / u->size;
    bool all = u->state != UpdateReceiving;
    int now = u->parts; // the file it's at
    for(int i = 0; !all && i < u->parts; i++) {
        if(got < before + u->part[i].size) {
            now = i;
            break;
        }
        before += u->part[i].size;
    }
    // After the files come the last steps, which really happen in this order
    static const char* const steps[] = {"Checking the copy", "Keeping the old one", "Putting in the new one"};
    int rows = u->parts + 3, at = u->state == UpdateDone ? rows : now;
    canvas_draw_box(c, 0, 0, 128, 11);
    canvas_set_color(c, ColorWhite);
    canvas_set_font(c, FontPrimary);
    canvas_draw_str(c, 3, 9, u->state == UpdateDone ? "ALL DONE!" : "INSTALLING");
    snprintf(t, sizeof(t), "%d%%", u->size ? (int)(u->got * 100 / u->size) : 0);
    right(c, 125, 9, t);
    canvas_set_color(c, ColorBlack);
    canvas_set_font(c, FontSecondary);
    int top = at > 3 ? at - 3 : 0;
    if(top > rows - 4) top = rows - 4;
    for(int i = 0; i < 4 && top + i <= at && top + i < rows; i++) {
        int row = top + i, y = 21 + i * 9;
        const char* name = row < u->parts ? u->part[row].name : steps[row - u->parts];
        if(row < at) { // a check mark
            INK(c, GREEN);
#ifdef PC_COLOR
            color_line(c, 1.5f, y - 2.8f, 3.5f, y - 0.8f, 1, GREEN);
            color_line(c, 3.5f, y - 0.8f, 7.5f, y - 5.3f, 1, GREEN);
#else
            canvas_draw_line(c, 1, y - 3, 3, y - 1);
            canvas_draw_line(c, 3, y - 1, 7, y - 5);
#endif
            PLAIN(c);
        } else if(p->frame % 6 < 4) { // an arrow at the one it's working on
            for(int k = 0; k < 3; k++) canvas_draw_line(c, 2 + k, y - 5 + k, 2 + k, y - 1 - k);
        }
        canvas_draw_str(c, 11, y, name);
        if(row >= u->parts) continue;
        if(row < at) {
            right(c, 127, y, what[part_kind(&u->part[row])]);
        } else {
            snprintf(t, sizeof(t), "%d%%", (int)((got - before) * 100 / u->part[row].size));
            right(c, 127, y, t);
        }
    }
    canvas_draw_frame(c, 0, 50, 128, 5);
    INK(c, GREEN);
    canvas_draw_box(c, 1, 51, u->size ? u->got * 126 / u->size : 0, 3);
    PLAIN(c);
    if(u->state == UpdateReceiving) {
        back_icon(c, 4, 59);
        canvas_draw_str(c, 15, 63, "cancel");
    }
    if(u->state == UpdateDone)
        mid(c, 64, 62, "Restarting...");
    else {
        snprintf(t, sizeof(t), "%lu of %lu KB", (unsigned long)(u->got / 1024), (unsigned long)(u->size / 1024));
        right(c, 127, 63, t);
    }
}

static void page_wait(Canvas* c, const Pc* p) {
    canvas_draw_box(c, 0, 0, 128, 11);
    canvas_set_color(c, ColorWhite);
    canvas_set_font(c, FontPrimary);
    canvas_draw_str(c, 3, 9, "PC SCANNER");
    battery_draw(c, p, 126, 9);
    canvas_set_color(c, ColorBlack);
    // plug sliding into a port
    int s = p->frame % 24;
    int x = s < 12 ? s : 12;
    canvas_draw_line(c, 0, 22, 24 + x, 22);
    canvas_draw_line(c, 0, 23, 24 + x, 23);
    INK(c, ORANGE);
    canvas_draw_rbox(c, 24 + x, 17, 22, 11, 2);
    PLAIN(c);
#ifdef PC_COLOR
    INK(c, RGB(185, 190, 202));
    canvas_draw_rbox(c, 46 + x, 19, 9, 7, 1);
    PLAIN(c);
#else
    canvas_draw_frame(c, 46 + x, 19, 9, 7);
#endif
#ifdef PC_COLOR // the Cardputer itself
    INK(c, RGB(222, 224, 230));
    canvas_draw_rbox(c, 68, 12, 36, 21, 3);
    INK(c, RGB(20, 24, 36));
    canvas_draw_rbox(c, 74, 14, 24, 9, 1);
    for(int j = 0; j < 3; j++)
        for(int i = 0; i < 9; i++) color_box(c, 72.5f + i * 3.2f, 24.6f + j * 2.5f, 2.3f, 1.6f, j == 2 && i == 8 ? HOT : RGB(110, 116, 130));
    PLAIN(c);
#else
    canvas_draw_rframe(c, 68, 14, 34, 17, 2);
    canvas_draw_frame(c, 68, 18, 5, 9);
#endif
    if(s >= 14)
        for(int i = 0; i < 3; i++)
            if(s >= 14 + i * 3) {
                INK(c, GREEN);
#ifdef PC_COLOR
                color_dot(c, 80 + i * 6, 18, 1.8f, GREEN);
#else
                canvas_draw_disc(c, 82 + i * 7, 22, 2);
#endif
                PLAIN(c);
            }
    canvas_set_font(c, FontPrimary);
    mid(c, 64, 43, p->lines ? "Lost the PC..." : "Waiting for PC...");
    canvas_set_font(c, FontSecondary);
    if(p->frame / 40 % 2) {
        mid(c, 64, 53, "Bluetooth: pair with");
        mid(c, 64, 62, DEVICE_BT);
    } else {
        mid(c, 64, 53, "Run PC Scanner on the PC.");
        mid(c, 64, 62, "Use USB or Bluetooth");
    }
}

static void page_low(Canvas* c, const Pc* p) {
    char t[16];
    canvas_draw_box(c, 0, 0, 128, 11);
    canvas_set_color(c, ColorWhite);
    canvas_set_font(c, FontPrimary);
    mid(c, 64, 9, DEVICE_BATTERY);
    canvas_set_color(c, ColorBlack);
    // a nearly empty battery
    canvas_draw_rframe(c, 14, 19, 44, 22, 3);
    canvas_draw_rframe(c, 15, 20, 42, 20, 2);
    canvas_draw_box(c, 58, 25, 4, 10);
    INK(c, RED);
    if(p->frame % 10 < 7) canvas_draw_box(c, 18, 23, p->battery > 5 ? 5 : 3, 14);
    PLAIN(c);
    snprintf(t, sizeof(t), "%d", p->battery);
    canvas_set_font(c, FontBigNumbers);
    canvas_draw_str(c, 72, 38, t);
    int w = canvas_string_width(c, t);
    canvas_set_font(c, FontPrimary);
    canvas_draw_str(c, 74 + w, 38, "%");
    canvas_set_font(c, FontSecondary);
    canvas_draw_str(c, 2, 53, p->battery > 5 ? "Plug it in soon" : "Plug it in now!");
    ok_hint(c, 62, "got it");
}

void pc_draw(Canvas* c, const Pc* p) {
    static void (*const pages[PAGES])(Canvas*, const Pc*) = {
        page_dash, page_temps, page_system, page_graph, page_game, drive_draw, page_codes, page_info, page_settings, page_quit, zomb_draw, page_laptop};
    canvas_clear(c);
    canvas_set_color(c, ColorBlack);
    if(p->update.state != UpdateOff)
        page_update(c, p);
    else if(p->saver)
        saver_draw(c, p);
    else if(p->low_show && !pc_playing(p))
        page_low(c, p);
    else if(!p->live)
        page_wait(c, p);
    else if(p->booting)
        page_boot(c, p);
    else if(p->warn && p->set[SetMessage] && p->job == JobIdle && !pc_playing(p))
        page_warn(c, p);
    else {
        pages[p->page](c, p);
        if(p->job != JobIdle) job_box(c, p);
    }
#ifdef PC_COLOR // it glows red here. SetDark makes what's behind everything black.
    if(p->live && pc_flashing(p)) {
#else
    if((p->set[SetDark] != 0) != (p->live && pc_flashing(p))) {
#endif
        canvas_set_color(c, ColorXOR);
        canvas_draw_box(c, 0, 0, 128, 64);
        canvas_set_color(c, ColorBlack);
    }
}
