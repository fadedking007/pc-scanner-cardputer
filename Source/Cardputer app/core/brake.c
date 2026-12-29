// The brake temperatures for BeamNG, in C. They come from the game itself. A few cars don't have them, and then
// the mod works out an estimate, which gets a ~ in front.
#include "pc.h"
#include <stdio.h>
#include <string.h>

int brake_limit(const Pc* p, Heat heat) {
    static const int16_t hot[] = {200, 250, 300, 350, 400, 450}, critical[] = {500, 600, 700, 800, 900, 1000};
    return heat == HeatHot ? hot[p->set[SetBrakeHot] % 6] : critical[p->set[SetBrakeCritical] % 6];
}

// "b,front left,front right,rear left,rear right,estimated"
void brake_line(Pc* p, const char* s) {
    Brakes* b = &p->drive.brakes;
    int32_t v[BRAKES + 1];
    for(int i = 0; i <= BRAKES; i++) {
        if(!pc_read_int(&s, &v[i]) || *s != (i == BRAKES ? 0 : ',')) return;
        s++;
    }
    for(int i = 0; i < BRAKES; i++)
        if(v[i] != BRAKE_NONE && v[i] != BRAKE_OFF && (v[i] < -99 || v[i] > 2000)) return;
    if(v[BRAKES] < 0 || v[BRAKES] > 15) return;
    bool was = brake_alarm(p);
    for(int i = 0; i < BRAKES; i++) {
        // Has to cool down 15 more to go back, or it would flicker right at the limit
        int hot = brake_limit(p, HeatHot) - (b->heat[i] >= HeatHot ? 15 : 0);
        int critical = brake_limit(p, HeatCritical) - (b->heat[i] == HeatCritical ? 15 : 0);
        b->c[i] = v[i];
        b->heat[i] = v[i] >= critical ? HeatCritical : v[i] >= hot ? HeatHot : HeatNormal;
    }
    b->guess = v[BRAKES];
    b->known = true;
    b->when = p->drive.clock;
    if(brake_alarm(p) && !was && p->set[SetBrakes] == 2) b->ping = true;
}

static bool old(const Pc* p) {
    // Nothing new for a while, and not because the game is paused
    return p->drive.state == DriveOn && p->drive.clock - p->drive.brakes.when > 6000;
}

bool brake_alarm(const Pc* p) {
    const Brakes* b = &p->drive.brakes;
    if(!b->known || p->drive.state != DriveOn || old(p)) return false;
    for(int i = 0; i < BRAKES; i++)
        if(b->heat[i] == HeatCritical) return true;
    return false;
}

static void mid(Canvas* c, int x, int y, const char* s) {
    canvas_draw_str_aligned(c, x, y, AlignCenter, AlignBottom, s);
}

// A little "!" in a triangle, 9 dots wide and 8 high. hole is the color of the "!".
static void warning(Canvas* c, int x, int y, Color ink, Color hole) {
#ifdef PC_COLOR
    canvas_set_color(c, ink);
    color_warning(c, x, y, ink == ColorWhite ? WHITE : HOT, ink == ColorWhite ? RGB(200, 20, 25) : RGB(0, 0, 0));
    return;
#endif
    canvas_set_color(c, ink);
    for(int i = 0; i < 8; i++) line_draw(c, x + 4 - (i + 1) / 2, y + i, x + 4 + (i + 1) / 2, y + i);
    canvas_set_color(c, hole);
    line_draw(c, x + 4, y + 2, x + 4, y + 4);
    canvas_draw_dot(c, x + 4, y + 6);
    canvas_set_color(c, ink);
}

static void corner(Canvas* c, const Pc* p, int i, bool gone) {
    static const char* const names[BRAKES] = {"FL", "FR", "RL", "RR"};
    static const char* const heats[] = {"NORMAL", "HOT", "CRITICAL"};
    const Brakes* b = &p->drive.brakes;
    const int x = i % 2 * 65, y = 12 + i / 2 * 26, w = 63, h = 25;
    bool number = !gone && b->c[i] > -100;
    Heat heat = number ? (Heat)b->heat[i] : HeatNormal;
    bool inverted = heat == HeatCritical;
    canvas_set_color(c, ColorBlack);
    INK(c, inverted ? RGB(200, 20, 25) : heat == HeatHot ? HOT : DIM);
#ifdef PC_COLOR // a hint of the color inside too
    if(!inverted) {
        INK(c, heat == HeatHot ? RGB(46, 23, 8) : color_fade(DIM, 0.55f));
        canvas_draw_rbox(c, x, y, w, h, 3);
        INK(c, heat == HeatHot ? HOT : DIM);
    }
#endif
    if(inverted) {
        canvas_draw_rbox(c, x, y, w, h, 3);
    } else {
        canvas_draw_rframe(c, x, y, w, h, 3);
        if(heat == HeatHot) canvas_draw_rframe(c, x + 1, y + 1, w - 2, h - 2, 2);
    }
    PLAIN(c);
    PAPER(c, inverted ? WHITE : BLACK);
    Color ink = inverted ? ColorWhite : ColorBlack, paper = inverted ? ColorBlack : ColorWhite;
    canvas_set_color(c, ink);
    canvas_set_font(c, FontPrimary);
    canvas_draw_str(c, x + 4, y + 11, names[i]);
#ifdef PC_COLOR
    INK(c, inverted ? RGB(200, 20, 25) : HOT);
    if(heat != HeatNormal) warning(c, x + 4, y + 14, ink, paper);
    PLAIN(c);
    PAPER(c, inverted ? WHITE : BLACK);
    if(number && !inverted) INK(c, color_heat(b->c[i], brake_limit(p, HeatHot), brake_limit(p, HeatCritical)));
    canvas_set_color(c, ink);
#else
    if(heat != HeatNormal) warning(c, x + 4, y + 14, ink, paper);
#endif
    char s[12];
    if(number) {
        snprintf(s, sizeof(s), "%d", b->c[i]);
        // Big numbers, with room for four of them and "C"
        canvas_set_font(c, FontSecondary);
        canvas_draw_str(c, x + 55, y + 13, "C");
#ifdef PC_COLOR
        color_arc(c, x + 53, y + 5.5f, 1.2f, 0.7f, 0, 1, inverted ? WHITE : color_heat(b->c[i], brake_limit(p, HeatHot), brake_limit(p, HeatCritical)));
#else
        canvas_draw_frame(c, x + 52, y + 5, 3, 3);
#endif
        canvas_set_font(c, FontPrimary);
        int wide = 0;
        for(const char* k = s; *k; k++) wide += *k == '1' ? 5 : 8;
        int at = x + 51 - wide;
        for(const char* k = s; *k; k++) {
#ifdef PC_COLOR
            color_digit(c, at - (*k == '1'), y + 3, 7, 11, *k);
            at += *k == '1' ? 5 : 8;
            continue;
#endif
            // Drawn by hand, 7 by 11 with thick lines. The big font of the Flipper is too wide for this.
            static const uint8_t bars[10] = {0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F};
            const int t = y + 3;
            if(*k == '1') {
                canvas_draw_box(c, at + 1, t, 2, 11);
                at += 5;
                continue;
            }
            uint8_t on = *k == '-' ? 0x40 : bars[*k - '0'];
            if(on & 0x01) canvas_draw_box(c, at, t, 7, 2);
            if(on & 0x02) canvas_draw_box(c, at + 5, t, 2, 6);
            if(on & 0x04) canvas_draw_box(c, at + 5, t + 5, 2, 6);
            if(on & 0x08) canvas_draw_box(c, at, t + 9, 7, 2);
            if(on & 0x10) canvas_draw_box(c, at, t + 5, 2, 6);
            if(on & 0x20) canvas_draw_box(c, at, t, 2, 6);
            if(on & 0x40) canvas_draw_box(c, at, t + 5, 7, 1);
            at += 8;
        }
        if(b->guess >> i & 1) { // estimated: a ~ in front
            int e = x + 51 - wide - 7;
            if(e < x + 16) e = x + 16;
            canvas_draw_line(c, e, y + 9, e + 1, y + 8);
            canvas_draw_line(c, e + 2, y + 8, e + 3, y + 9);
            canvas_draw_line(c, e + 4, y + 9, e + 5, y + 8);
        }
    } else {
        canvas_draw_str(c, x + 32, y + 13, "--");
    }
    canvas_set_font(c, FontSecondary);
    const char* say = number ? heats[heat] : gone ? "NO DATA" : b->c[i] == BRAKE_OFF ? "WHEEL OFF" : "NO BRAKE";
    canvas_draw_str_aligned(c, x + 59, y + 22, AlignRight, AlignBottom, say);
    canvas_set_color(c, ColorBlack);
    PLAIN(c);
}

void brake_draw(Canvas* c, const Pc* p) {
    const Brakes* b = &p->drive.brakes;
    canvas_draw_box(c, 0, 0, 128, 11);
    canvas_set_color(c, ColorWhite);
    canvas_set_font(c, FontPrimary);
    canvas_draw_str(c, 3, 9, "BRAKES");
    bool any = false;
    for(int i = 0; i < BRAKES; i++) any |= b->c[i] != BRAKE_NONE;
    canvas_set_font(c, FontSecondary);
    if(b->known && b->guess && !(p->set[SetTurns] && nav_state(p) && nav_soon(p))) canvas_draw_str(c, DEVICE[0] == 'C' ? 60 : 48, 9, "~ estimated");
    canvas_set_color(c, ColorBlack);
    if(b->known && any) {
        for(int i = 0; i < BRAKES; i++) corner(c, p, i, old(p));
        return;
    }
    canvas_set_font(c, FontPrimary);
    mid(c, 64, 34, b->known ? "No brakes here" : "Waiting for the brakes");
    canvas_set_font(c, FontSecondary);
    mid(c, 64, 46, b->known ? "This vehicle doesn't have any" : "Needs the newest mod");
    if(!b->known) mid(c, 64, 56, "Restart BeamNG to load it");
}

bool brake_hint(Canvas* c, const Pc* p, int x, int y, int w) {
    if(!p->set[SetBrakes] || p->drive.view == VIEW_BRAKES || !brake_alarm(p)) return false;
    const Brakes* b = &p->drive.brakes;
    static const char* const names[BRAKES] = {"FL", "FR", "RL", "RR"};
    int worst = 0;
    for(int i = 1; i < BRAKES; i++)
        if(b->c[i] > b->c[worst]) worst = i;
    char s[20];
    snprintf(s, sizeof(s), "%s %s%d", names[worst], b->guess >> worst & 1 ? "~" : "", b->c[worst]);
    canvas_set_color(c, ColorBlack);
    INK(c, REDBACK);
    PAPER(c, WHITE);
    canvas_draw_box(c, x, y, w, 11);
    canvas_set_font(c, FontSecondary);
    int all = canvas_string_width(c, s) + 11, at = x + (w - all) / 2;
    warning(c, at, y + 1, ColorWhite, ColorBlack);
    canvas_draw_str(c, at + 11, y + 9, s);
    canvas_set_color(c, ColorBlack);
    PLAIN(c);
    return true;
}
