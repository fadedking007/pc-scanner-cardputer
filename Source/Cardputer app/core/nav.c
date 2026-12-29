// Navigation for BeamNG. The route is the one on the game's own map. The mod works out the turns, and
// this shows them. Between two messages the distance keeps counting down by itself.
#include "pc.h"
#include <stdio.h>
#include <string.h>

// Two letters make a number from 0 to 4095
static int pair(const char* s) {
    return (s[0] - 48) * 64 + s[1] - 48;
}

static bool numbers(const char** s, int32_t* v, int n, bool more) {
    for(int i = 0; i < n; i++) {
        if(!pc_read_int(s, &v[i]) || **s != (i == n - 1 && !more ? 0 : ',')) return false;
        (*s)++;
    }
    return true;
}

// "n,route,state,turn,meters,turn after it,meters in between,meters left,% done,seconds left,stops left"
void nav_line(Pc* p, const char* s) {
    Nav* n = &p->drive.nav;
    int32_t v[10];
    if(!numbers(&s, v, 10, false)) return;
    for(int i = 0; i < 10; i++)
        if(v[i] < 0 || v[i] > 9999999) return;
    if(v[0] > 99 || v[1] > NavArrived || v[2] >= TurnCount || v[4] >= TurnCount) return;
    uint8_t was = n->state;
    n->id = v[0];
    n->state = v[1];
    n->turn = v[2];
    n->near = v[3];
    n->then = v[4];
    n->gap = v[5];
    n->left = v[6];
    n->done = v[7] > 100 ? 100 : v[7];
    n->secs = v[8];
    n->stops = v[9] > 99 ? 99 : v[9];
    n->when = p->drive.clock;
    if(!n->state) {
        n->line.id = 0;
        n->told = 0;
        return;
    }
    // A new trip opens the map by itself, but only once and only from the other dashboard screens
    if((was == NavOff || was == NavArrived) && n->state != NavArrived && p->set[SetRoute] && p->page == PAGE_DRIVE)
        p->drive.view = VIEW_MAP;
    bool tell = false;
    if(n->state == NavArrived) {
        tell = was != NavArrived && was != NavOff;
    } else if(nav_soon(p) && n->turn != TurnGoal) {
        // Each turn only once. What's left of the trip after it says which one it is.
        int32_t after = n->left - n->near + 1;
        tell = !n->told || after < n->told - 25 || after > n->told + 25;
        if(tell) n->told = after;
    }
    if(tell && p->set[SetTurns] == TURNS_BUZZ) n->ping = true;
}

// "r,route,part,parts,x,y,points" with x and y in meters and 4 letters for each point
void route_line(Pc* p, const char* s) {
    Route *r = &p->drive.nav.line, *b = &p->drive.nav.next;
    int32_t v[5];
    if(!numbers(&s, v, 5, true)) return;
    size_t len = strlen(s);
    int n = len / 4, part = v[1], parts = v[2];
    if(v[0] < 1 || v[0] > 99 || parts < 1 || parts > ROUTE_POINTS / ROUTE_PART || part < 1 || part > parts) return;
    if(len % 4 || !n || n > ROUTE_PART || (part < parts && n != ROUTE_PART)) return;
    if(v[3] > 999999 || v[3] < -999999 || v[4] > 999999 || v[4] < -999999) return;
    for(size_t i = 0; i < len; i++)
        if(s[i] < 48 || s[i] > 111) return;
    int32_t x = v[3] * 4, y = v[4] * 4;
    if(b->id != v[0] || b->x != x || b->y != y || b->parts != parts) {
        b->id = v[0];
        b->x = x;
        b->y = y;
        b->parts = parts;
        b->got = 0;
    }
    for(int i = 0; i < n; i++, s += 4)
        for(int k = 0; k < 2; k++) b->at[(part - 1) * ROUTE_PART + i][k] = pair(s + k * 2) - 2048;
    if(part == parts) b->count = (parts - 1) * ROUTE_PART + n;
    b->got |= 1 << (part - 1);
    if(b->got == (1 << parts) - 1) {
        *r = *b;
        b->id = 0;
    }
}

NavState nav_state(const Pc* p) {
    const Drive* d = &p->drive;
    // Nothing for a while means the mod stopped, unless the whole game is paused
    if(d->state == DriveClosed || (d->state == DriveOn && d->clock - d->nav.when > 5000)) return NavOff;
    return d->nav.state;
}

// How far it has gone since the last message, in meters
static int32_t since(const Pc* p) {
    const Drive* d = &p->drive;
    uint32_t age = d->clock - d->nav.when;
    if(d->state != DriveOn || d->nav.state == NavLost) return 0;
    return d->v[DSpeed] / 10 * (int32_t)(age > 1000 ? 1000 : age) / 10000;
}

int32_t nav_near(const Pc* p) {
    int32_t m = p->drive.nav.near - since(p);
    return m < 0 ? 0 : m;
}

bool nav_soon(const Pc* p) {
    NavState s = nav_state(p);
    if(s != NavOn && s != NavNew) return s != NavOff;
    // 8 seconds ahead, and at least 80 meters
    int32_t ahead = p->drive.v[DSpeed] * 8 / 100;
    return nav_near(p) < (ahead < 80 ? 80 : ahead);
}

// ---------- drawing ----------

// Little signs, 11 by 11. The ones to the right are the same, the other way around.
static const uint16_t sign_slight[11] = {0x03E, 0x01E, 0x01E, 0x03E, 0x072, 0x0E0, 0x0C0, 0x0C0, 0x0C0, 0x0C0, 0x0C0};
static const uint16_t sign_turn[11] = {0x010, 0x018, 0x01C, 0x1FE, 0x3FE, 0x39C, 0x318, 0x310, 0x300, 0x300, 0x300};
static const uint16_t sign_sharp[11] = {0x180, 0x1C0, 0x1E0, 0x1B0, 0x19A, 0x18E, 0x18E, 0x19E, 0x180, 0x180, 0x180};
static const uint16_t sign_around[11] = {0x0F8, 0x1FC, 0x38E, 0x306, 0x306, 0x306, 0x31F, 0x30E, 0x304, 0x300, 0x300};
static const uint16_t sign_keep[11] = {0x00F, 0x007, 0x20F, 0x11D, 0x0B8, 0x070, 0x060, 0x060, 0x060, 0x060, 0x060};
static const uint16_t sign_stop[11] = {0x070, 0x0F8, 0x1DC, 0x18C, 0x1DC, 0x0F8, 0x0F8, 0x070, 0x070, 0x020, 0x020};
static const uint16_t sign_goal[11] = {0x003, 0x0CF, 0x333, 0x333, 0x0CF, 0x0CF, 0x333, 0x303, 0x003, 0x003, 0x003};

void nav_sign(Canvas* c, Turn turn, int x, int y) {
    static const uint16_t* const all[TurnCount] = {
        NULL, sign_slight, sign_turn, sign_sharp, sign_slight, sign_turn, sign_sharp,
        sign_around, sign_stop, sign_goal, sign_keep, NULL, NULL, sign_keep};
    const uint16_t* s = turn < TurnCount ? all[turn] : NULL;
    if(!s) return;
    bool flip = (turn >= TurnSlightRight && turn <= TurnSharpRight) || turn == TurnKeepRight;
#ifdef PC_COLOR
    static const uint8_t icons[TurnCount] = {
        0, IconSlight, IconTurn, IconSharp, IconSlight, IconTurn, IconSharp, IconAround, IconStop, IconGoal, IconKeep, 0, 0, IconKeep};
    color_icon(c, icons[turn], x, y, flip);
    return;
#endif
    for(int j = 0; j < 11; j++)
        for(int i = 0; i < 11; i++)
            if(s[j] >> i & 1) canvas_draw_dot(c, x + (flip ? 10 - i : i), y + j);
}

const char* nav_name(Turn turn) {
    static const char* const names[TurnCount] = {
        "", "Slight left", "Turn left", "Sharp left", "Slight right", "Turn right", "Sharp right",
        "Turn around", "Your stop", "Destination", "Keep left", "", "", "Keep right"};
    return turn < TurnCount ? names[turn] : "";
}

const char* nav_far(bool metric, char* s, size_t n, int32_t meters) {
    if(metric) {
        if(meters < 995)
            snprintf(s, n, "%ld m", (long)(meters < 95 ? (meters + 5) / 10 * 10 : (meters + 25) / 50 * 50));
        else
            snprintf(s, n, "%ld.%ld km", (long)(meters + 50) / 1000, (long)(meters + 50) % 1000 / 100);
        return s;
    }
    long feet = (long)meters * 328 / 100;
    if(feet < 1000) {
        snprintf(s, n, "%ld ft", feet < 100 ? (feet + 5) / 10 * 10 : (feet + 25) / 50 * 50);
    } else {
        long tenths = (meters * 10L + 805) / 1609;
        snprintf(s, n, "%ld.%ld mi", tenths / 10, tenths % 10);
    }
    return s;
}

static const char* eta(char* s, size_t n, int32_t secs) {
    long m = (secs + 30) / 60;
    if(m >= 60)
        snprintf(s, n, "%ldh%ldm", m / 60, m % 60);
    else
        snprintf(s, n, m ? "%ld min" : "<1 min", m);
    return s;
}

// On the map: the next turn at the top left, and what's left of the trip at the bottom right
void nav_draw(Canvas* c, const Pc* p, bool metric, int ox, int oy) {
    const Nav* n = &p->drive.nav;
    NavState state = nav_state(p);
    if(!state) return;
    char s[24], t[24];
    canvas_set_color(c, ColorBlack);
    if(state == NavArrived) {
        INK(c, SIGN);
        PAPER(c, WHITE);
        canvas_draw_rbox(c, 14 + ox, oy, 88, 15, 3);
        canvas_set_color(c, ColorWhite);
        nav_sign(c, TurnGoal, 19 + ox, 2 + oy);
        canvas_set_font(c, FontPrimary);
        canvas_draw_str(c, 35 + ox, 11 + oy, "You're here!");
        canvas_set_color(c, ColorBlack);
        PLAIN(c);
        return;
    }
    const char *top, *below;
    Turn turn = n->turn;
    if(state == NavLost) {
        top = "Off route";
        below = "Finding a way...";
        turn = TurnNone;
    } else {
        top = turn == TurnAround ? "Turn around" : nav_far(metric, s, sizeof(s), nav_near(p));
        below = turn == TurnAround ? "Wrong way" : state == NavNew ? "New route!" : nav_name(turn);
    }
    int left = turn ? 17 : 4;
    canvas_set_font(c, FontPrimary);
    int w = canvas_string_width(c, top);
    // The one right after it, if there isn't much time in between
    bool then = turn && turn != TurnAround && n->then && n->gap < 200 && state == NavOn;
    if(then) w += 16;
    canvas_set_font(c, FontSecondary);
    int w2 = canvas_string_width(c, below);
    if(w2 > w) w = w2;
    canvas_set_color(c, ColorWhite);
#ifndef PC_COLOR
    canvas_draw_box(c, ox, oy, left + w + 5, 23);
#endif
    canvas_set_color(c, ColorBlack);
    INK(c, state == NavLost || turn == TurnAround ? REDBACK : SIGN);
    PAPER(c, WHITE);
    // Blinks once the turn is there
    bool now = state != NavLost && turn != TurnAround && nav_near(p) < 25 && p->frame % 4 >= 2;
    if(now) {
#ifdef PC_COLOR // or the map would show through
        INK(c, BLACK);
        canvas_draw_rbox(c, ox, oy, left + w + 4, 22, 3);
        INK(c, GREEN);
#endif
        canvas_draw_rframe(c, ox, oy, left + w + 4, 22, 3);
    }
    else
        canvas_draw_rbox(c, ox, oy, left + w + 4, 22, 3);
    canvas_set_color(c, now ? ColorBlack : ColorWhite);
    INK(c, GREEN);
    nav_sign(c, turn, 3 + ox, 5 + oy);
    canvas_draw_str(c, left + ox, 19 + oy, below);
    if(then) nav_sign(c, n->then, left + w - 11 + ox, 1 + oy);
    canvas_set_font(c, FontPrimary);
    canvas_draw_str(c, left + ox, 10 + oy, top);
    PLAIN(c);
    // The trip: a bar that fills up, the distance and the time
    int32_t rest = n->left - since(p);
    nav_far(metric, s, sizeof(s), rest < 0 ? 0 : rest);
    eta(t, sizeof(t), n->secs);
    canvas_set_font(c, FontSecondary);
    int a = canvas_string_width(c, s), b = canvas_string_width(c, t), wide = a > b ? a : b;
    if(wide < 30) wide = 30;
    int x = 126 - wide + ox;
    canvas_set_color(c, ColorWhite);
#ifdef PC_COLOR
    canvas_draw_rbox(c, x - 4, 39 + oy, 137 - x + ox, 28, 3);
#else
    canvas_draw_box(c, x - 3, 40 + oy, 131 - x + ox, 24);
#endif
    canvas_set_color(c, ColorBlack);
#ifdef PC_COLOR
    color_meter(c, x, 41.5f + oy, wide, 3.5f, n->done / 100.0f, SKYBLUE);
#else
    canvas_draw_frame(c, x, 42 + oy, wide, 4);
    canvas_draw_box(c, x, 43 + oy, 1 + n->done * (wide - 1) / 100, 2);
#endif
    PLAIN(c);
    canvas_draw_str(c, 126 + ox - a, 54 + oy, s);
    canvas_draw_str(c, 126 + ox - b, 62 + oy, t);
}

// On the other dashboard screens: a little box when a turn is coming up. Returns false if there's nothing to say.
bool nav_hint(Canvas* c, const Pc* p, bool metric, int x, int y, int w) {
    NavState state = nav_state(p);
    if(!p->set[SetTurns] || !state || !nav_soon(p)) return false;
    const Nav* n = &p->drive.nav;
    char s[24];
    Turn turn = state == NavLost ? TurnNone : state == NavArrived ? TurnGoal : (Turn)n->turn;
    const char* say = state == NavLost ? "Off route" : state == NavArrived ? "Arrived" : turn == TurnAround ? "Turn!" :
                                                                             nav_far(metric, s, sizeof(s), nav_near(p));
    canvas_set_color(c, ColorBlack);
    INK(c, state == NavLost || turn == TurnAround ? REDBACK : SIGN);
    PAPER(c, WHITE);
    canvas_draw_box(c, x, y, w, 11);
    canvas_set_color(c, ColorWhite);
    canvas_set_font(c, FontSecondary);
    int all = canvas_string_width(c, say) + (turn ? 13 : 0), at = x + (w - all) / 2;
    if(turn) nav_sign(c, turn, at, y);
    canvas_draw_str(c, at + (turn ? 13 : 0), y + 9, say);
    canvas_set_color(c, ColorBlack);
    PLAIN(c);
    return true;
}
