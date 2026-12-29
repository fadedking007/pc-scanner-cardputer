// Project Zomboid: how your character is doing. The game's mod writes that in a file, the PC program picks out what
// changed, and it comes in here as "z" lines. Everything on the screen is about you and nobody else.
#include "pc.h"
#include <stdio.h>
#include <string.h>

static const char* const views[Z_VIEWS] = {"SURVIVOR", "BODY", "DOING", "WEATHER", "MAP", "SKILLS", "CHECKLIST"};

bool zomb_live(const Pc* p) {
    return p->z.state >= ZLive;
}

// ---------- what the PC says ----------

// Reads numbers with commas in between. Returns how many there were.
static int numbers(const char** s, int32_t* v, int most) {
    int n = 0;
    while(n < most && pc_read_int(s, &v[n])) {
        n++;
        if(**s != ',') break;
        (*s)++;
    }
    return n;
}

static int hex(char k) {
    return k >= '0' && k <= '9' ? k - '0' : k >= 'a' && k <= 'f' ? k - 'a' + 10 : 0;
}

// Warns once when something gets bad, and again only after it was fine for a bit
static void watch(Pc* p) {
    Zomb* z = &p->z;
    static const uint8_t low[] = {0, 80, 60, 40, 20}, high[] = {0, 25, 40, 55, 70};
    const int32_t v[4] = {z->stat[ZsHealth], z->stat[ZsHunger], z->stat[ZsThirst],
                          z->stat[ZsFatigue] > 100 - z->stat[ZsEndurance] || z->stat[ZsEndurance] < 0 ? z->stat[ZsFatigue] : 100 - z->stat[ZsEndurance]};
    for(int i = 0; i < 4; i++) {
        const uint8_t pick = p->set[SetZHealth + i];
        const int limit = i ? high[pick] : low[pick];
        const bool on = pick && v[i] >= 0 && p->set[SetZAlert] && z->state != ZDead;
        const bool bad = on && (i ? v[i] >= limit : v[i] <= limit), fine = !on || (i ? v[i] < limit - 4 : v[i] > limit + 4);
        // For Smart Swap: once at the limit, and again each time it gets a lot worse
        const uint8_t worse = !pick || v[i] < 0 || (i ? v[i] < limit : v[i] > limit) ? 0 : 1 + (i ? v[i] - limit : limit - v[i]) / 15;
        if(worse > z->worse[i]) z->due |= 1 << (i ? SwapNeed : SwapHealth), z->worse[i] = worse;
        if(!worse && (!pick || (i ? v[i] < limit - 4 : v[i] > limit + 4))) z->worse[i] = 0;
        if(bad && !(z->alert >> i & 1)) {
            z->alert |= 1 << i;
            z->alert_frame = p->frame;
            if(p->set[SetZAlert] == 2) z->ping = true;
        }
        if(fine) z->alert &= ~(1 << i);
    }
}

// ---------- Smart Swap ----------
// Something happened: show the screen that's about it for a while, and then go back

#define SWAP_TIME 150 // 15 seconds
#define SWAP_WAIT 80 // not while someone is pressing buttons

static bool is_open(uint16_t hurt) { // bleeding with nothing on it
    return hurt & HurtBleeding && !(hurt & HurtBandage);
}

static void swap_reset(Zomb* z) {
    if(z->now) z->view = z->base, z->sheet = z->base_sheet;
    z->due = z->now = z->seen = 0;
    memset(z->worse, 0, sizeof(z->worse));
}

static void swap_hurt(Zomb* z, int part, uint16_t was, uint16_t is) {
    if(is_open(is) && (!is_open(was) || !(z->seen & 1))) {
        z->due |= 1 << SwapBleed;
        z->swap_part = part;
    } else if(z->seen & 1 && is & ~was & HurtWounds) {
        z->due |= 1 << SwapHurt;
        if(!(z->due >> SwapBleed & 1)) z->swap_part = part;
    }
}

static void swap_mood(Zomb* z, int i, uint8_t was, uint8_t is) {
    // From which step on. 0 is for moods that don't matter much or that have their own screen.
    static const uint8_t from[Z_MOODS] = {0, 0, 0, 3, 2, 3, 3, 0, 2, 2, 0, 3, 0, 0, 2, 2, 0, 2, 2, 0, 0, 0, 0, 0};
    if(z->seen & 2 && from[i] && is > was && is >= from[i]) z->due |= 1 << SwapMood;
}

void zomb_pick(Pc* p, uint8_t view) {
    Zomb* z = &p->z;
    z->view = z->base = view;
    z->pan = false;
    z->pan_x = z->pan_y = 0;
    z->now = 0;
    z->touch = p->frame ? p->frame : 1;
}

void zomb_swap(Pc* p) {
    Zomb* z = &p->z;
    if(!p->set[SetSwap] || !zomb_live(p) || z->state == ZDead) {
        if(z->now) z->view = z->base, z->sheet = z->base_sheet;
        z->due = z->now = 0;
        if(!p->set[SetSwap]) z->swapping = false;
        return;
    }
    if(!z->swapping) { // it starts on what you're doing
        z->swapping = true;
        z->view = z->base = ZvDoing;
        z->base_sheet = z->sheet;
    }
    if(z->state != ZLive) return;
    if(z->touch && p->frame - z->touch < SWAP_WAIT) return;
    z->touch = 0;
    bool open = false;
    for(int i = 0; i < Z_PARTS; i++) open |= is_open(z->hurt[i]);
    if(!open) z->due &= ~(1 << SwapBleed);
    if(z->now && p->frame - z->swap_frame >= SWAP_TIME && !(z->now == SwapBleed + 1 && open)) {
        z->now = 0;
        z->view = z->base;
        z->sheet = z->base_sheet;
    }
    int k = SwapBleed;
    while(k >= 0 && !(z->due >> k & 1)) k--;
    if(k < 0 || k + 1 < z->now) return; // nothing new, or it can wait
    if(!z->now) z->base_sheet = z->sheet;
    z->due &= ~(1 << k);
    z->now = k + 1;
    z->swap_frame = p->frame;
    z->pan = false;
    z->pan_x = z->pan_y = 0;
    z->view = k >= SwapHurt ? ZvBody : k == SwapSky ? ZvWeather : ZvHome;
    z->sheet = k == SwapMood ? 2 : 0;
    if(k >= SwapHurt) z->part = z->swap_part;
}

Led zomb_led(const Pc* p) {
    static const uint8_t color[] = {LedBlue, LedPurple, LedYellow, LedRed, LedRed, LedRed};
    const Zomb* z = &p->z;
    if(!z->now || !p->set[SetSwapLight] || z->state != ZLive || !p->live) return LedOff;
    const uint32_t age = p->frame - z->swap_frame;
    // Twice a second at first. After that only a short blink while you're still bleeding.
    if(age < 50) return age % 5 < 3 ? color[z->now - 1] : LedOff;
    return z->now == SwapBleed + 1 && age % 20 < 3 ? LedRed : LedOff;
}

void zomb_line(Pc* p, const char* s) {
    Zomb* z = &p->z;
    int32_t v[Z_TRIP];
    const char kind = *s++;
    if(*s++ != ',') return;
    if(kind == 'q') { // 0 closed, 1 no news from the mod, 2 playing, 3 paused, 4 dead
        if(numbers(&s, v, 1) != 1 || *s || v[0] < 0 || v[0] > ZDead) return;
        const uint8_t was = z->state;
        z->state = v[0];
        if(z->state < ZLive || z->state == ZDead) swap_reset(z);
        if(!z->state) {
            memset(z, 0, sizeof(*z));
            p->drive.map.roads[0].id = p->drive.map.roads[1].id = 0;
            if(p->page == PAGE_ZOMB) p->page = pc_page_shown(p, PAGE_GAME) ? PAGE_GAME : p->game.page_was;
        } else if(was < ZLive && z->state >= ZLive && !z->opened) {
            z->opened = true;
            if(p->set[SetZOpen]) pc_show_page(p, PAGE_ZOMB);
        }
    } else if(kind == 'g') { // the recap, once the game is closed
        if(numbers(&s, v, Z_TRIP) != Z_TRIP || *s || v[0] <= 0 || v[0] == p->zt.id) return;
        memset(&p->zt, 0, sizeof(p->zt));
        memcpy(&p->zt, v, sizeof(v));
    } else if(kind == 'u') { // and the skills that went up
        if(numbers(&s, v, 4) != 4 || v[0] != p->zt.id || v[1] < 0 || v[1] >= Z_UPS) return;
        pc_copy(p->zt.up[v[1]].name, s, sizeof(p->zt.up[0].name));
        p->zt.up[v[1]].from = v[2];
        p->zt.up[v[1]].to = v[3];
        if(v[1] >= p->zt.listed) p->zt.listed = v[1] + 1;
    } else if(!z->state) {
        return;
    } else if(kind == 's') {
        if(numbers(&s, v, ZsCount) != ZsCount || *s) return;
        for(int i = 0; i < ZsCount; i++) z->stat[i] = v[i];
        z->known = true;
        watch(p);
    } else if(kind == 'l') {
        if(numbers(&s, v, 4) != 4 || *s) return;
        z->hours = v[0];
        z->kills = v[1];
        z->clock = v[2] % 1440;
        z->session = v[3];
    } else if(kind == 'm') {
        for(int i = 0; i < Z_MOODS; i++) {
            const uint8_t was = z->mood[i];
            z->mood[i] = *s >= '0' && *s <= '4' ? *s++ - '0' : 0;
            swap_mood(z, i, was, z->mood[i]);
        }
        z->seen |= 2;
    } else if(kind == 'b') { // health, injuries and pain of each part, in 8 hex digits
        if(strlen(s) != Z_PARTS * 8) return;
        for(int i = 0; i < Z_PARTS; i++, s += 8) {
            z->health[i] = hex(s[0]) << 4 | hex(s[1]);
            const uint16_t was = z->hurt[i];
            z->hurt[i] = hex(s[2]) << 12 | hex(s[3]) << 8 | hex(s[4]) << 4 | hex(s[5]);
            z->pain[i] = hex(s[6]) << 4 | hex(s[7]);
            swap_hurt(z, i, was, z->hurt[i]);
        }
        z->seen |= 1;
        z->body = true;
    } else if(kind == 'a') {
        if(numbers(&s, v, 5) != 5) return;
        z->act = v[0] < 0 || v[0] > 8 ? 1 : v[0];
        z->done = v[1];
        z->left = v[2];
        z->left_when = p->drive.clock;
        z->page = v[3];
        z->pages = v[4];
        pc_copy(z->what, s, sizeof(z->what));
    } else if(kind == 'p') { // in meters, with north up
        if(numbers(&s, v, 7) != 7 || *s) return;
        z->x = v[0];
        z->y = v[1];
        z->way = v[2] % 360;
        z->floor = v[3];
        z->has_car = v[4];
        z->car_x = v[5];
        z->car_y = v[6];
        z->placed = true;
    } else if(kind == 'w') {
        if(numbers(&s, v, 6) != 6 || v[0] < 0 || v[0] > 9) return;
        const bool was = z->sky > 4 && z->sky != 7, rough = v[0] > 4 && v[0] != 7; // heavy rain or a storm
        if(z->seen & 4 && rough && !was) z->due |= 1 << SwapSky;
        z->seen |= 4;
        z->sky = v[0];
        z->air = v[1];
        z->wind = v[2];
        z->dawn = v[4];
        z->dusk = v[5];
    } else if(kind == 'e') {
        if(numbers(&s, v, 3) != 3 || *s || v[2] < 0 || v[2] > 9) return;
        z->wet_from = v[0];
        z->wet_to = v[1];
        z->wet_kind = v[2];
        z->planned = true;
    } else if(kind == 'd') {
        if(numbers(&s, v, 6) != 6 || *s || v[0] < 0 || v[0] > 4 || v[1] < 0 || v[1] > 9) return;
        z->day[v[0]].kind = v[1];
        z->day[v[0]].low = v[2];
        z->day[v[0]].high = v[3];
        z->day[v[0]].from = v[4];
        if(v[0] >= z->days) z->days = v[0] + 1;
    } else if(kind == 'n') {
        pc_copy(z->place, s, sizeof(z->place));
    } else if(kind == 'k') {
        if(numbers(&s, v, 4) != 4 || v[1] > Z_SKILLS || v[0] < 0 || v[0] >= v[1]) return;
        z->skills = v[1];
        z->level[v[0]] = v[2] > 10 ? 10 : v[2];
        z->xp[v[0]] = v[3] > 100 ? 100 : v[3];
        pc_copy(z->skill[v[0]], s, sizeof(z->skill[0]));
    } else if(kind == 'y') {
        if(numbers(&s, v, 4) != 4 || v[1] < 0 || v[1] > Z_NOTES || v[0] < 0 || (v[1] && v[0] >= v[1])) return;
        z->notes = v[1];
        if(!v[1]) return;
        z->note[v[0]].x = v[2];
        z->note[v[0]].y = v[3];
        pc_copy(z->note[v[0]].text, s, sizeof(z->note[0].text));
    } else if(kind == 'c') { // the checklist: its number, which row, how many, ticked or not
        if(numbers(&s, v, 4) != 4 || v[2] < 0 || v[2] > Z_LIST || v[1] < 0 || (v[2] && v[1] >= v[2])) return;
        if(z->list_id != v[0]) z->ticks = 0, z->ticked = false;
        z->list_id = v[0];
        z->items = v[2];
        if(!v[2]) return;
        if(!z->ticked) z->ticks = v[3] ? z->ticks | 1 << v[1] : z->ticks & ~(1 << v[1]);
        pc_copy(z->item[v[1]], s, sizeof(z->item[0]));
    }
}

// ---------- buttons ----------

// The next part of the body that's hurt, or just the next one if nothing is
static void next_part(Zomb* z) {
    bool any = false;
    for(int i = 0; i < Z_PARTS; i++)
        if(z->hurt[i]) any = true;
    do z->part = (z->part + 1) % Z_PARTS;
    while(any && !z->hurt[z->part]);
}

bool zomb_key(Pc* p, ZKey k, bool hold) {
    Zomb* z = &p->z;
    if(z->state == ZOff) return false;
    if(k <= ZOk) z->touch = p->frame ? p->frame : 1;
    if(z->view == ZvMap && z->pan) {
        const int step = zomb_zoom(z) * 16;
        if(k == ZUp) z->pan_y += step;
        if(k == ZDown) z->pan_y -= step;
        if(k == ZLeft) z->pan_x -= step;
        if(k == ZRight) z->pan_x += step;
        if(k == ZOk && !hold) z->zoom = (z->zoom + 1) % Z_ZOOMS;
        if(k == ZBack || (k == ZOk && hold)) z->pan = false, z->pan_x = z->pan_y = 0;
        if(z->pan_x > 400) z->pan_x = 400;
        if(z->pan_x < -400) z->pan_x = -400;
        if(z->pan_y > 400) z->pan_y = 400;
        if(z->pan_y < -400) z->pan_y = -400;
        return true;
    }
    if(k == ZUp || k == ZDown) {
        zomb_pick(p, (z->view + (k == ZDown ? 1 : Z_VIEWS - 1)) % Z_VIEWS);
        return true;
    }
    if(k != ZOk) return false;
    if(!zomb_live(p)) return true;
    if(z->view == ZvHome && !hold) z->sheet = (z->sheet + 1) % 3;
    if(z->view == ZvBody && !hold) next_part(z);
    if(z->view == ZvMap) {
        if(hold)
            z->pan = true;
        else
            z->zoom = (z->zoom + 1) % Z_ZOOMS;
    }
    if(z->view == ZvSkills && !hold && z->skills) z->first = z->first + 5 >= z->skills ? 0 : z->first + 5;
    if(z->view == ZvList && z->items) {
        if(z->row >= z->items) z->row = 0;
        if(hold) {
            z->ticks ^= 1 << z->row;
            z->ticked = true;
        } else
            z->row = (z->row + 1) % z->items;
    }
    return true;
}

// ---------- drawing ----------

// Good is 1 and bad is 0
static void meter(Canvas* c, int x, int y, int w, int h, int32_t v, float good) {
    (void)good;
#ifdef PC_COLOR
    color_meter(c, x, y + 0.5f, w, h - 1, v < 0 ? 0 : v / 100.0f, color_level(1 - good));
#else
    canvas_draw_frame(c, x, y, w, h);
    if(v > 0) canvas_draw_box(c, x + 1, y + 1, (v > 100 ? 100 : v) * (w - 2) / 100, h - 2);
#endif
}

static const char* percent(char* t, size_t n, int32_t v) {
    if(v < 0)
        snprintf(t, n, "N/A");
    else
        snprintf(t, n, "%ld%%", (long)v);
    return t;
}

// What needs doing, the most important thing first. NULL if all is well.
static const char* advice(const Zomb* z) {
    bool dirty = false, open = false, sick = false, glass = false;
    for(int i = 0; i < Z_PARTS; i++) {
        const uint16_t h = z->hurt[i];
        if(h & HurtBleeding && !(h & HurtBandage)) open = true;
        if(h & HurtDirty) dirty = true;
        if(h & HurtInfected) sick = true;
        if(h & (HurtGlass | HurtBullet)) glass = true;
    }
    return open ? "Stop the bleeding" : glass ? "Take it out of the wound" : dirty ? "Change your bandage" : sick ? "Disinfect the wound" :
           z->mood[MoodHeavy] > 1 ? "You carry too much" : z->mood[MoodWet] > 1 ? "Dry yourself off" : z->mood[MoodCold] ? "Get warm" :
           z->mood[MoodHot] ? "Cool down" : z->mood[MoodTired] > 1 ? "Get some sleep" : NULL;
}

static const char* alert_text(const Pc* p) {
    static const char* const words[] = {"LOW HEALTH", "HUNGRY", "THIRSTY", "EXHAUSTED"};
    if(p->z.now > SwapHurt) return p->z.now > SwapBleed ? "BLEEDING" : "HURT";
    for(int i = 0; i < 4; i++)
        if(p->z.alert >> i & 1) return words[i];
    return NULL;
}

static void home(Canvas* c, const Pc* p) {
    const Zomb* z = &p->z;
    char t[24];
    if(z->sheet == 0) {
        static const char* const names[] = {"Health", "Hunger", "Thirst", "Tired", "Stamina"};
        static const uint8_t from[] = {ZsHealth, ZsHunger, ZsThirst, ZsFatigue, ZsEndurance};
        const char* do_it = p->set[SetZRemind] ? advice(z) : NULL;
        for(int i = 0; i < 5; i++) {
            const int y = 13 + i * 10;
            if(i == 4 && do_it && p->frame % 60 < 30) { // takes turns with the last line
                ui_sign(c, 7, 53);
                canvas_draw_str(c, 15, y + 8, do_it);
                break;
            }
            const int32_t v = z->stat[from[i]];
            canvas_draw_str(c, 3, y + 8, names[i]);
            meter(c, 42, y + 1, 58, 7, v, v < 0 ? 0.5f : i == 0 || i == 4 ? v / 100.0f : 1 - v / 100.0f);
            ui_right(c, 126, y + 8, percent(t, sizeof(t), v));
        }
    } else if(z->sheet == 1) {
        static const char* const names[] = {"Pain", "Stress", "Panic", "Bored", "Sad", "Sick", "Wet", "Temp", "Load", "Days"};
        static const uint8_t from[] = {ZsPain, ZsStress, ZsPanic, ZsBored, ZsSad, ZsSick, ZsWet};
        for(int i = 0; i < 10; i++) {
            const int x = i / 5 * 65, y = 21 + i % 5 * 10;
            canvas_draw_str(c, x + 3, y, names[i]);
            if(i < 7)
                percent(t, sizeof(t), z->stat[from[i]]);
            else if(i == 7 && z->stat[ZsTemp] < 0)
                percent(t, sizeof(t), -1);
            else if(i == 7 && !p->set[SetZTemps])
                snprintf(t, sizeof(t), "%d.%d F", (z->stat[ZsTemp] * 9 / 5 + 320) / 10, (z->stat[ZsTemp] * 9 / 5 + 320) % 10);
            else if(i == 7)
                snprintf(t, sizeof(t), "%ld.%ld C", (long)z->stat[ZsTemp] / 10, (long)z->stat[ZsTemp] % 10);
            else if(i == 8)
                snprintf(t, sizeof(t), "%ld/%ld", (long)(z->stat[ZsLoad] + 5) / 10, (long)z->stat[ZsMost] / 10);
            else
                snprintf(t, sizeof(t), "%ld", (long)z->hours / 24);
            ui_right(c, x + 61, y, t);
        }
        canvas_draw_line(c, 64, 14, 64, 61);
    } else {
        static const char* const names[Z_MOODS] = {"Tired out", "Sleepy", "Hungry", "Panic", "Sick", "Bored", "Sad", "Bleeding", "Wet", "Cold (sick)", "Angry", "Stressed",
                                                   "Thirsty", "Injured", "In pain", "Heavy load", "Drunk", "Too hot", "Too cold", "Windchill", "Slowed", "Uneasy", "Bad smell", "Well fed"};
        int n = 0;
        for(int i = 0; i < Z_MOODS; i++) {
            if(!z->mood[i] || n >= 10) continue;
            const int x = n / 5 * 65, y = 13 + n % 5 * 10;
            for(int k = 0; k < 4; k++) { // how bad it is, in little steps
                INK(c, k >= z->mood[i] ? DIM : i == Z_MOODS - 1 ? GREEN : color_level(z->mood[i] / 4.0f));
                if(k < z->mood[i])
                    canvas_draw_box(c, x + 3 + k * 3, y + 6 - k * 2, 2, 2 + k * 2);
#ifndef PC_COLOR
                else
                    canvas_draw_dot(c, x + 3 + k * 3, y + 7);
#endif
                PLAIN(c);
            }
            ui_fit(c, x + 17, y + 8, 45, names[i]);
            n++;
        }
        if(!n) {
            canvas_set_font(c, FontPrimary);
            ui_mid(c, 64, 36, "No moodles");
            canvas_set_font(c, FontSecondary);
            ui_mid(c, 64, 49, "You feel fine");
        }
    }
}

// Left and right are the character's own, who faces you: his left hand is on the right side
static const uint8_t place[Z_PARTS][4] = {
    {32, 38, 4, 5}, {7, 38, 4, 5}, {31, 30, 4, 8}, {8, 30, 4, 8}, {30, 22, 4, 8}, {9, 22, 4, 8}, {14, 22, 15, 9}, {15, 31, 13, 6}, {17, 12, 9, 8},
    {19, 20, 5, 2}, {15, 37, 13, 4}, {22, 41, 6, 9}, {15, 41, 6, 9}, {22, 50, 5, 9}, {16, 50, 5, 9}, {22, 59, 7, 4}, {14, 59, 7, 4}};

static void body(Canvas* c, const Pc* p) {
    static const char* const names[Z_PARTS] = {"Left hand", "Right hand", "Left forearm", "Right forearm", "Left arm", "Right arm", "Chest", "Belly", "Head",
                                               "Neck", "Groin", "Left thigh", "Right thigh", "Left shin", "Right shin", "Left foot", "Right foot"};
    static const char* const hurts[] = {"Bleeding", "Scratched", "Cut", "Bitten", "Burned", "Fracture", "Deep wound", "Infected", "Bandaged", "Dirty bandage", "Splint", "Glass in it", "Bullet in it", "Stitched"};
    const Zomb* z = &p->z;
    char t[24];
    int count = 0;
    for(int i = 0; i < Z_PARTS; i++) {
        const uint8_t* r = place[i];
        const uint16_t wounds = z->hurt[i] & HurtWounds;
        const bool here = i == z->part;
        if(wounds) count++;
#ifdef PC_COLOR
        const uint16_t rgb = !z->hurt[i] && z->health[i] > 95 ? RGB(70, 160, 118) : !wounds ? AMBER : color_level(z->hurt[i] & HurtBleeding || z->health[i] < 50 ? 1 : 0.75f);
        INK(c, here && p->frame % 10 < 6 ? WHITE : color_fade(rgb, 0.35f));
        canvas_draw_rbox(c, r[0], r[1], r[2], r[3], i == 8 ? 3 : 1);
        color_box(c, r[0] + 0.7f, r[1] + 0.7f, r[2] - 1.4f, r[3] - 1.4f, rgb);
        PLAIN(c);
#else
        // Hurt is black, treated is half, and fine is only an edge. The picked one blinks.
        if(i == 8)
            canvas_draw_rframe(c, r[0], r[1], r[2], r[3], 2);
        else
            canvas_draw_frame(c, r[0], r[1], r[2], r[3]);
        const bool open = wounds && !(z->hurt[i] & (HurtBandage | HurtSplint) && !(z->hurt[i] & HurtDirty));
        for(int y = r[1] + 1; y < r[1] + r[3] - 1; y++)
            for(int x = r[0] + 1; x < r[0] + r[2] - 1; x++)
                if((open || (z->hurt[i] && (x + y) & 1)) != (here && p->frame % 10 < 5)) canvas_draw_dot(c, x, y);
#endif
    }
    const uint16_t h = z->hurt[z->part];
    canvas_set_font(c, FontPrimary);
    ui_fit(c, 43, 22, 84, names[z->part]);
    canvas_set_font(c, FontSecondary);
    if(z->pain[z->part] > 0)
        snprintf(t, sizeof(t), "%d%%, pain %d", z->health[z->part], z->pain[z->part]);
    else
        snprintf(t, sizeof(t), "%d%%", z->health[z->part]);
    canvas_draw_str(c, 43, 32, t);
    int n = 0, all = 0;
    for(int i = 0; i < 14; i++)
        if(h >> i & 1 && !(i == 8 && h & HurtDirty)) all++;
    // More than fits takes turns
    const int skip = all > 3 ? (int)(p->frame / 20 % ((all + 2) / 3)) * 3 : 0;
    for(int i = 0; i < 14; i++) {
        if(!(h >> i & 1) || (i == 8 && h & HurtDirty)) continue;
        if(n >= skip && n < skip + 3) {
            const int y = 42 + (n - skip) * 9;
            const bool help = i == 8 || i == 10 || i == 13;
            INK(c, help ? GREEN : i == 9 ? AMBER : RED);
            if(help)
                canvas_draw_line(c, 44, y - 3, 45, y - 2), canvas_draw_line(c, 46, y - 3, 48, y - 5);
            else
                canvas_draw_box(c, 45, y - 5, 3, 3);
            PLAIN(c);
            ui_fit(c, 51, y, 76, hurts[i]);
        }
        n++;
    }
    if(!all) canvas_draw_str(c, 43, 42, z->health[z->part] > 95 ? "Nothing wrong" : "Healing");
    if(!all && !count) {
        canvas_draw_str(c, 43, 51, "No injuries at all");
    }
}

static const char* long_time(char* t, size_t n, int32_t secs) {
    if(secs >= 3600)
        snprintf(t, n, "%ldh %ldm", (long)secs / 3600, (long)secs % 3600 / 60);
    else if(secs >= 60)
        snprintf(t, n, "%ldm %lds", (long)secs / 60, (long)secs % 60);
    else
        snprintf(t, n, "%lds", (long)secs);
    return t;
}

static void doing(Canvas* c, const Pc* p) {
    static const char* const names[] = {"", "Busy", "Reading", "Eating", "Crafting", "Healing", "Exercising", "Sleeping", "Resting"};
    const Zomb* z = &p->z;
    char t[40], u[16];
    canvas_set_font(c, FontPrimary);
    if(!z->act) {
        ui_mid(c, 64, 26, z->what);
    } else {
        canvas_draw_str(c, 3, 22, names[z->act]);
        canvas_set_font(c, FontSecondary);
        if(z->pages > 0) {
            snprintf(t, sizeof(t), "page %ld of %ld", (long)z->page, (long)z->pages);
            ui_right(c, 126, 22, t);
        }
        ui_fit(c, 3, 32, 122, z->act == 7 ? "Good night" : z->what);
        if(z->done >= 0) {
            meter(c, 3, 35, 92, 7, z->done / 10, 1);
            snprintf(t, sizeof(t), "%ld%%", (long)z->done / 10);
            ui_right(c, 126, 42, t);
            if(z->left >= 0) { // counts down until the PC knows better
                int32_t left = z->left - (z->state == ZLive ? (int32_t)((p->drive.clock - z->left_when) / 1000) : 0);
                snprintf(t, sizeof(t), "about %s left", long_time(u, sizeof(u), left < 0 ? 0 : left));
                canvas_draw_str(c, 3, 51, t);
            }
        }
    }
    canvas_set_font(c, FontSecondary);
    INK(c, GREY);
    snprintf(t, sizeof(t), "%d:%02d  %ld killed", z->clock / 60, z->clock % 60, (long)z->kills);
    canvas_draw_str(c, 3, 62, t);
    ui_right(c, 126, 62, long_time(u, sizeof(u), z->session / 60 * 60));
    PLAIN(c);
}

// The weather as a little picture, 16 by 14 dots, or 32 by 28 if big. The kinds are the mod's.
static void blob(Canvas* c, float x, float y, float r) {
#ifdef PC_COLOR
    color_dot(c, x, y, r, canvas_is_paper() ? WHITE : RGB(190, 200, 214));
#else
    canvas_draw_disc(c, x, y, r);
#endif
}

static void sky_icon(Canvas* c, int x, int y, int k, int kind, bool night, uint32_t frame) {
    if(kind <= 1) { // the sun, or the moon
        const int cx = x + (kind ? 6 : 8) * k, cy = y + (kind ? 6 : 7) * k;
#ifdef PC_COLOR
        color_dot(c, cx, cy, night ? 4.5f * k : 3.4f * k, night ? RGB(222, 226, 240) : RGB(255, 200, 40));
        if(night) color_dot(c, cx + 2.2f * k, cy - 1.2f * k, 3.9f * k, BLACK);
#else
        canvas_draw_disc(c, cx, cy, night ? 4 * k : 3 * k);
        if(night) {
            canvas_set_color(c, ColorWhite);
            canvas_draw_disc(c, cx + 2 * k, cy - k, 3 * k);
            canvas_set_color(c, ColorBlack);
        }
#endif
        for(int i = 0; i < 8 && !night; i++) {
            const float a = i * 0.7854f, si = pc_sine(a), co = pc_sine(a + 1.5708f), in = (kind ? 4 : 5) * k, out = (kind ? 5.4f : 6.6f) * k;
#ifdef PC_COLOR
            color_line(c, cx + in * co, cy + in * si, cx + out * co, cy + out * si, k, RGB(255, 200, 40));
#else
            canvas_draw_line(c, cx + in * co + 0.5f, cy + in * si + 0.5f, cx + out * co + 0.5f, cy + out * si + 0.5f);
#endif
        }
    }
    if(!kind) return;
    if(kind == 3) { // fog
        INK(c, GREY);
        for(int i = 0; i < 4; i++) canvas_draw_box(c, x + (i % 2 ? 3 : 0) * k, y + (2 + i * 3) * k, 13 * k, k);
        PLAIN(c);
        return;
    }
    // A cloud with a light edge, so that it stands out in front of the sun
    const float low = y + (kind >= 4 ? 7 : 9) * k;
#ifndef PC_COLOR
    canvas_set_color(c, ColorWhite);
    blob(c, x + 5 * k, low - k, 4 * k);
    blob(c, x + 9 * k, low - 3 * k, 4 * k);
    canvas_set_color(c, ColorBlack);
#endif
    blob(c, x + 4 * k, low - k, 2.5f * k);
    blob(c, x + 8 * k, low - 2.6f * k, 3.6f * k);
    blob(c, x + 12 * k, low - k, 2.5f * k);
#ifdef PC_COLOR
    INK(c, RGB(190, 200, 214));
#endif
    canvas_draw_box(c, x + 4 * k, low - k, 8 * k + 1, 2 * k + (k > 1));
    PLAIN(c);
    if(kind < 4) return;
    const bool snow = kind == 7 || kind == 8, bolt = kind == 6 || kind == 9;
    const int drops = kind == 4 || kind == 7 ? 3 : 4;
    for(int i = 0; i < drops; i++) {
        if(bolt && (i == 1 || i == 2)) continue;
        const int fall = (int)(frame / 2 + i * 2) % 3 * k, dx = x + (3 + i * (drops == 3 ? 4 : 3)) * k, dy = low + 2 * k + fall;
        INK(c, snow ? WHITE : LAMPBLUE);
        if(snow)
            canvas_draw_box(c, dx, dy, k, k);
        else
            canvas_draw_line(c, dx + k, dy, dx, dy + 2 * k);
        PLAIN(c);
    }
    if(bolt) {
        INK(c, AMBER);
        for(int i = 0; i < k + 1; i++) {
            canvas_draw_line(c, x + 9 * k + i, low + k, x + 7 * k + i, low + 4 * k);
            canvas_draw_line(c, x + 7 * k + i, low + 4 * k, x + 9 * k + i, low + 4 * k);
            canvas_draw_line(c, x + 9 * k + i, low + 4 * k, x + 7 * k + i, low + 6 * k);
        }
        PLAIN(c);
    }
}

static int warm(const Pc* p, int c10) { // whole degrees, in what the settings say
    return p->set[SetZTemps] ? (c10 + (c10 < 0 ? -5 : 5)) / 10 : (c10 * 9 / 5 + 320 + 5) / 10;
}

// Right-aligned, with a short minus so that there's room next to the picture
static void degrees(Canvas* c, int right, int y, int t) {
    char s[12];
    snprintf(s, sizeof(s), "%d", t < 0 ? -t : t);
    ui_right(c, right, y, s);
    if(t < 0) canvas_draw_box(c, right - canvas_string_width(c, s) - 3, y - 4, 2, 1);
}

static void weather(Canvas* c, const Pc* p) {
    static const char* const names[] = {"Sunny", "Some clouds", "Cloudy", "Foggy", "Rain", "Heavy rain", "Thunder", "Snow", "Blizzard", "Tropical"};
    const Zomb* z = &p->z;
    char t[32];
    if(!z->days) {
        ui_mid(c, 64, 38, "Looking at the sky...");
        return;
    }
    const bool night = z->dawn >= 0 && (z->clock < z->dawn || z->clock > z->dusk);
    sky_icon(c, 1, 12, 2, z->sky, night, p->frame);
    canvas_set_font(c, FontPrimary);
    snprintf(t, sizeof(t), "%d %s", warm(p, z->air), p->set[SetZTemps] ? "C" : "F");
    ui_right(c, 126, 21, t);
    ui_fit(c, 37, 21, 86 - canvas_string_width(c, t), night && !z->sky ? "Clear" : names[z->sky]);
    canvas_set_font(c, FontSecondary);
    snprintf(t, sizeof(t), p->set[SetSpeed] == 2 ? "Wind %d km/h" : "Wind %d mph", p->set[SetSpeed] == 2 ? z->wind : z->wind * 62 / 100);
    canvas_draw_str(c, 37, 30, t);
    // When it starts to rain, or when it's over
    const char* what = z->wet_kind == 7 || z->wet_kind == 8 ? "Snow" : z->wet_kind > 5 ? "Storm" : "Rain";
    t[0] = 0;
    if(z->sky >= 4 && (!z->planned || z->wet_from))
        snprintf(t, sizeof(t), "Coming down now");
    else if(z->planned && z->wet_from < 0)
        snprintf(t, sizeof(t), "Dry for 4 days");
    else if(z->planned && !z->wet_from)
        snprintf(t, sizeof(t), z->sky >= 4 ? "%s ends in %d h" : "%s on and off, %d h", what, z->wet_to);
    else if(z->planned && z->wet_from < 48)
        snprintf(t, sizeof(t), "%s in %d hour%s", what, z->wet_from, z->wet_from == 1 ? "" : "s");
    else if(z->planned)
        snprintf(t, sizeof(t), "%s in %d days", what, (z->wet_from + 12) / 24);
    ui_fit(c, 37, 39, 90, t);
    INK(c, GREY);
    canvas_draw_line(c, 0, 41, 127, 41);
    PLAIN(c);
    // The next four days
    for(int i = 1; i < 5 && i < z->days; i++) {
        const int x = (i - 1) * 32;
        sky_icon(c, x, 43, 1, z->day[i].kind, false, p->frame);
        degrees(c, x + 30, 50, warm(p, z->day[i].high * 10));
        INK(c, GREY);
        degrees(c, x + 30, 59, warm(p, z->day[i].low * 10));
        PLAIN(c);
        if(i > 1) canvas_draw_line(c, x - 1, 43, x - 1, 62);
    }
}

int zomb_zoom(const Zomb* z) { // meters in one dot, times 1
    static const uint8_t zooms[Z_ZOOMS] = {2, 4, 8, 1};
    return zooms[z->zoom];
}

static void map(Canvas* c, const Pc* p) {
    const Zomb* z = &p->z;
    const Roads* r = &p->drive.map.roads[p->drive.map.now];
    const float size = 1.0f / zomb_zoom(z);
    const int mx = z->x + z->pan_x, my = z->y + z->pan_y; // what's in the middle
    char t[32];
    if(!z->placed) {
        ui_mid(c, 64, 36, "Looking for you...");
        return;
    }
#ifdef PC_COLOR
    color_box(c, 0, 0, 128, 64, RGB(20, 27, 24));
#endif
#define MX(v) (64 + ((v) - mx) * size)
#define MY(v) (32 - ((v) - my) * size)
    for(int i = 0; r->id && i < r->count; i++) {
        float e[4];
        for(int k = 0; k < 4; k += 2) {
            e[k] = MX((r->x + r->road[i][k]) / 4.0f);
            e[k + 1] = MY((r->y + r->road[i][k + 1]) / 4.0f);
        }
        if(!map_cut(&e[0], &e[1], &e[2], &e[3])) continue;
#ifdef PC_COLOR
        const float wide = r->width[i] * size * 0.8f;
        color_line(c, e[0], e[1], e[2], e[3], wide < 0.9f ? 0.9f : wide > 5 ? 5 : wide, r->width[i] > 9 ? RGB(168, 160, 132) : RGB(112, 116, 112));
#else
        canvas_draw_line(c, e[0] + 0.5f, e[1] + 0.5f, e[2] + 0.5f, e[3] + 0.5f);
        if(r->width[i] * size >= 3 && e[0] < 126 && e[2] < 126 && e[1] < 62 && e[3] < 62) canvas_draw_line(c, e[0] + 1.5f, e[1] + 1.5f, e[2] + 1.5f, e[3] + 1.5f);
#endif
    }
    // Your own notes: a little flag, with the text next to it when it's close
    canvas_set_font(c, FontSecondary);
    for(int i = 0; i < z->notes; i++) {
        const int x = (int)MX(z->note[i].x), y = (int)MY(z->note[i].y);
        if(x < 3 || y < 16 || x > 122 || y > 50) continue;
        const int w = zomb_zoom(z) <= 2 && z->note[i].text[0] ? canvas_string_width(c, z->note[i].text) + 3 : 0;
        canvas_set_color(c, ColorWhite);
        canvas_draw_box(c, x - 2, y - 7, x + 7 + w > 128 ? 130 - x : 9 + w, 9);
        canvas_set_color(c, ColorBlack);
        INK(c, HOT);
        canvas_draw_line(c, x, y - 6, x, y);
        canvas_draw_box(c, x + 1, y - 6, 4, 3);
        PLAIN(c);
        if(w) ui_fit(c, x + 7, y + 1, 121 - x, z->note[i].text);
    }
    if(z->has_car) { // where you left it
        const int x = (int)MX(z->car_x), y = (int)MY(z->car_y);
        const int far = (z->car_x - z->x) * (z->car_x - z->x) + (z->car_y - z->y) * (z->car_y - z->y);
        if(far > 36 && x > 5 && x < 122 && y > 5 && y < 58) {
            canvas_set_color(c, ColorWhite);
            canvas_draw_box(c, x - 5, y - 4, 11, 9);
            canvas_set_color(c, ColorBlack);
            INK(c, SKYBLUE);
            canvas_draw_rbox(c, x - 4, y - 1, 9, 4, 1);
            canvas_draw_rframe(c, x - 2, y - 3, 5, 3, 1);
            PLAIN(c);
        }
    }
    // You: an arrow that points where you look
    const float a = z->way * 0.0174533f, si = pc_sine(a), co = pc_sine(a + 1.5708f), px = MX(z->x), py = MY(z->y);
    if(px > 7 && px < 120 && py > 7 && py < 57) {
        canvas_set_color(c, ColorWhite);
        canvas_draw_disc(c, px, py, 6);
        canvas_set_color(c, ColorBlack);
        INK(c, ORANGE);
        for(int i = -8; i <= 8; i++) { // all lines from the point to the back
            const float bx = i * 0.4f, by = -4 + (i < 0 ? -i : i) * 0.12f;
            canvas_draw_line(c, px + 5 * si + 0.5f, py - 5 * co + 0.5f, px + bx * co + by * si + 0.5f, py + bx * si - by * co + 0.5f);
        }
        PLAIN(c);
    }
#undef MX
#undef MY
    canvas_set_font(c, FontSecondary);
    // Where that is. The numbers are the game's own, so y goes down.
    snprintf(t, sizeof(t), "%ld, %ld", (long)mx, (long)-my);
    int w = canvas_string_width(c, t);
    canvas_set_color(c, ColorWhite);
    canvas_draw_box(c, 0, 53, w + 5, 11);
    canvas_set_color(c, ColorBlack);
    canvas_draw_str(c, 2, 62, t);
    const char* top = z->pan ? "Arrows move, back ends" : z->place[0] ? z->place : r->id ? "" : "Nothing found here yet";
    if(top[0] && !(z->state == ZLive && alert_text(p) && p->frame % 20 <= 9)) { // a warning needs that spot
        canvas_set_color(c, ColorWhite);
        w = canvas_string_width(c, top);
        canvas_draw_box(c, 0, 0, w + 5 > 128 ? 128 : w + 5, 11);
        canvas_set_color(c, ColorBlack);
        ui_fit(c, 2, 9, 124, top);
    }
    // How far that is
    const int wide = 50;
    canvas_set_color(c, ColorWhite);
    canvas_draw_box(c, 123 - wide, 51, wide + 5, 13);
    canvas_set_color(c, ColorBlack);
    canvas_draw_line(c, 125 - wide, 62, 125, 62);
    canvas_draw_line(c, 125 - wide, 60, 125 - wide, 62);
    canvas_draw_line(c, 125, 60, 125, 62);
    snprintf(t, sizeof(t), "%dm", wide * zomb_zoom(z));
    ui_mid(c, 125 - wide / 2, 60, t);
}

static void skills(Canvas* c, const Pc* p) {
    const Zomb* z = &p->z;
    char t[8];
    if(!z->skills) {
        ui_mid(c, 64, 38, "Waiting for your skills...");
        return;
    }
    for(int i = 0; i < 5 && z->first + i < z->skills; i++) {
        const int k = z->first + i, y = 13 + i * 10;
        ui_fit(c, 3, y + 8, 58, z->skill[k]);
        for(int n = 0; n < 10; n++) { // the ten levels
            INK(c, n < z->level[k] ? AMBER : DIM);
            if(n < z->level[k])
                canvas_draw_box(c, 62 + n * 3, y + 2, 2, 6);
            else if(n == z->level[k]) { // the next one fills up from the bottom
                canvas_draw_box(c, 62 + n * 3, y + 7, 2, 1);
                INK(c, GREEN);
                const int h = z->xp[k] * 6 / 100;
                if(h) canvas_draw_box(c, 62 + n * 3, y + 8 - h, 2, h);
            } else
                canvas_draw_box(c, 62 + n * 3, y + 7, 1, 1);
            PLAIN(c);
        }
        snprintf(t, sizeof(t), "%d", z->level[k]);
        ui_right(c, 103, y + 8, t);
        if(z->level[k] < 10) {
            snprintf(t, sizeof(t), "%d%%", z->xp[k]);
            INK(c, GREY);
            ui_right(c, 127, y + 8, z->xp[k] > 99 ? "99%" : t);
            PLAIN(c);
        }
    }
}

static void list(Canvas* c, const Pc* p) {
    const Zomb* z = &p->z;
    if(!z->items) {
        canvas_set_font(c, FontPrimary);
        ui_mid(c, 64, 30, "Your list is empty");
        canvas_set_font(c, FontSecondary);
        ui_mid(c, 64, 43, "On the PC, right-click the");
        ui_mid(c, 64, 53, "gauge: Zomboid checklist");
        return;
    }
    const int row = z->row < z->items ? z->row : 0;
    int top = row - 2;
    if(top > z->items - 5) top = z->items - 5;
    if(top < 0) top = 0;
    for(int i = 0; i < 5 && top + i < z->items; i++) {
        const int k = top + i, y = 13 + i * 10;
        if(k == row) {
            INK(c, SKYBLUE);
            canvas_draw_rbox(c, 0, y, 128, 10, 1);
            PLAIN(c);
            canvas_set_color(c, ColorWhite);
        }
        canvas_draw_frame(c, 3, y + 1, 8, 8);
        if(z->ticks >> k & 1) {
            canvas_draw_line(c, 5, y + 5, 6, y + 6);
            canvas_draw_line(c, 7, y + 5, 12, y);
        }
        ui_fit(c, 15, y + 8, 110, z->item[k]);
        canvas_set_color(c, ColorBlack);
    }
}

static const char* far(const Pc* p, char* t, size_t n, int32_t m) {
    const int32_t tenths = p->set[SetSpeed] == 2 ? m / 100 : (int32_t)((int64_t)m * 10000 / 1609344);
    snprintf(t, n, "%ld.%ld %s", (long)tenths / 10, (long)tenths % 10, p->set[SetSpeed] == 2 ? "km" : "mi");
    return t;
}

// The recap after the game closes: the fight, the rest of your day, and what you got better at
void zomb_trip_draw(Canvas* c, const Pc* p, uint8_t sheet) {
    const ZombTrip* z = &p->zt;
    char t[32];
    canvas_set_font(c, FontSecondary);
    if(sheet == 2) {
        snprintf(t, sizeof(t), "Level ups: %ld", (long)z->levels);
        canvas_draw_str(c, 1, 20, t);
        canvas_draw_line(c, 0, 22, 127, 22);
        for(int i = 0; i < z->listed; i++) {
            canvas_draw_str(c, 1, 32 + i * 10, z->up[i].name);
            snprintf(t, sizeof(t), "%d > %d", z->up[i].from, z->up[i].to);
            INK(c, GREEN);
            ui_right(c, 127, 32 + i * 10, t);
            PLAIN(c);
        }
        return;
    }
    static const char* const names[2][6] = {{"Damage", "Wounds", "Low HP", "Bandages", "Panics", "Deaths"}, {"Pages", "Meals", "Crafted", "Slept", "Level ups", ""}};
    const int32_t v[2][6] = {{z->damage, z->wounds, z->lowest, z->bandages, z->panics, z->deaths}, {z->pages, z->meals, z->crafted, z->slept, z->levels, 0}};
    if(sheet == 0) {
        canvas_draw_str(c, 1, 20, "Zombies killed");
        canvas_set_font(c, FontPrimary);
        snprintf(t, sizeof(t), "%ld%s", (long)z->kills, z->record ? " NEW!" : "");
        INK(c, GREEN);
        ui_right(c, 127, 20, t);
        PLAIN(c);
        canvas_set_font(c, FontSecondary);
        snprintf(t, sizeof(t), "Alive for %ldd %ldh", (long)z->hours / 24, (long)z->hours % 24);
        canvas_draw_str(c, 1, 30, t);
    } else {
        canvas_draw_str(c, 1, 20, "Walked");
        ui_right(c, 127, 20, far(p, t, sizeof(t), z->walked));
        canvas_draw_str(c, 1, 30, "Drove");
        ui_right(c, 127, 30, far(p, t, sizeof(t), z->drove));
    }
    canvas_draw_line(c, 0, 32, 127, 32);
    for(int i = 0; i < 6 && names[sheet][i][0]; i++) {
        const int x = i % 2 * 66, y = 42 + i / 2 * 10;
        canvas_draw_str(c, x + 1, y, names[sheet][i]);
        if(sheet && i == 3)
            snprintf(t, sizeof(t), "%ldh", (long)(v[1][i] + 30) / 60);
        else
            snprintf(t, sizeof(t), sheet || i % 2 || i > 3 ? "%ld" : v[0][i] > 999 ? "999+" : "%ld%%", (long)v[sheet][i]);
        ui_right(c, x + 61, y, t);
    }
}

void zomb_draw(Canvas* c, const Pc* p) {
    static void (*const draw[Z_VIEWS])(Canvas*, const Pc*) = {home, body, doing, weather, map, skills, list};
    const Zomb* z = &p->z;
    if(z->view == ZvMap && zomb_live(p)) {
        map(c, p);
        const char* bad = z->state == ZLive ? alert_text(p) : NULL;
        if(!bad || p->frame % 20 > 9) return;
        canvas_draw_box(c, 0, 0, 128, 11);
        canvas_set_color(c, ColorWhite);
        canvas_set_font(c, FontPrimary);
        ui_mid(c, 64, 9, bad);
        canvas_set_color(c, ColorBlack);
        return;
    }
    // A warning takes turns with the title
    const char* bad = z->state == ZLive ? alert_text(p) : NULL;
    ui_header(c, p, bad && p->frame % 20 < 10 ? bad : z->state == ZDead ? "YOU DIED" : z->state == ZPaused ? "PAUSED" : zomb_live(p) ? views[z->view] : "ZOMBOID");
    if(zomb_live(p) && (z->known || z->view == ZvList)) {
        draw[z->view](c, p);
        return;
    }
    canvas_set_font(c, FontPrimary);
    ui_mid(c, 64, 26, "Waiting for the game");
    canvas_set_font(c, FontSecondary);
    ui_mid(c, 64, 39, "Load a save with the mod");
    ui_mid(c, 64, 49, "\"PC Scanner\" turned on");
}
