// The BeamNG dashboard. The numbers come from the game's OutGauge feature, through the PC program.
#include "pc.h"
#include <stdio.h>
#include <string.h>

// Lights in the game's dashboard, one bit each
#define LIGHT_SHIFT 0x001
#define LIGHT_BEAM 0x002
#define LIGHT_BRAKE 0x004
#define LIGHT_TC 0x010
#define LIGHT_LEFT 0x020
#define LIGHT_RIGHT 0x040
#define LIGHT_OIL 0x100
#define LIGHT_BATTERY 0x200
#define LIGHT_ABS 0x400
// More lights, from the mod
#define LAMP_ENGINE 1
#define LAMP_FUEL 2
#define LAMP_TIRE 4

#define MPH60 2682 // cm a second
#define KMH100 2778
#define QUARTER 40234 // cm

void drive_reset(Drive* d) {
    d->top = d->revs = 0;
    d->run = RunNone;
    d->sprint = d->sprint_best = d->quarter = d->quarter_best = 0;
    d->steady = 0;
    d->g_max = d->g_hit = 0;
}

static bool metric(const Pc* p) {
    // OutGauge always says km/h, whatever the game is set to, so only the mod's answer counts
    return p->set[SetSpeed] == 2 || (p->set[SetSpeed] == 0 && p->drive.metric);
}

// cm a second to mph or km/h
static int32_t shown(const Pc* p, int32_t cms) {
    return metric(p) ? (cms * 36 + 500) / 1000 : (int32_t)(((int64_t)cms * 22369 / 1000 + 500) / 1000);
}

// Times a run from standing still: 0-60 mph (or 0-100 km/h) and the quarter mile
static void time_run(Pc* p, int32_t was_speed, uint32_t was_ms) {
    Drive* d = &p->drive;
    int32_t speed = d->v[DSpeed];
    uint32_t now = d->v[DTime], gap = now - was_ms;
    if(gap > 1000) { // paused, or the clock started again
        d->run = RunNone;
        return;
    }
    if(speed < 30) {
        d->run = RunReady;
        return;
    }
    if(d->run == RunNone) return;
    if(d->run == RunReady) {
        if(d->v[DGear] == 0) { // reversing doesn't count
            d->run = RunNone;
            return;
        }
        d->run = RunGoing;
        d->start = was_ms;
        d->far = 0;
        d->sprint = d->quarter = 0;
        d->run_km = metric(p);
    }
    int32_t goal = d->run_km ? KMH100 : MPH60;
    if(!d->sprint && speed >= goal && speed > was_speed) {
        // Works out the moment in between two readings
        d->sprint = was_ms + gap * (goal > was_speed ? goal - was_speed : 0) / (speed - was_speed) - d->start;
        if(!d->sprint) d->sprint = 1;
        if(!d->sprint_best || d->sprint < d->sprint_best) d->sprint_best = d->sprint;
    }
    // speed is in cm a second and gap in ms, so this counts in 1/2000 cm
    d->far += (uint64_t)(was_speed + speed) * gap;
    if(!d->quarter && d->far >= (uint64_t)QUARTER * 2000) {
        d->quarter = now - d->start;
        if(!d->quarter_best || d->quarter < d->quarter_best) d->quarter_best = d->quarter;
    }
}

// Works out the acceleration from the speed. Measured over at least 0.15 s, since the steps between
// two messages are too small to go by.
static void feel(Drive* d, bool first) {
    uint32_t now = d->v[DTime], gap = now - d->push_ms;
    if(!first && gap < 150) return;
    int32_t a = first || gap > 1000 ? 0 : (d->v[DSpeed] - d->push_speed) * 1000 / (int32_t)gap;
    // Hitting something or a reset isn't acceleration
    if(a > 4000 || a < 0) a = 0;
    // A long gap means the game was paused, so start over
    d->push = first || gap > 1000 ? 0 : (d->push + a) / 2;
    d->push_speed = d->v[DSpeed];
    d->push_ms = now;
}

int drive_pull(const Pc* p) {
    const Drive* d = &p->drive;
    // Only on the gas, so rolling down a hill doesn't count
    if(d->state != DriveOn || !p->set[SetShake] || d->v[DGas] < 40) return 0;
    return d->push >= 850 ? 3 : d->push >= 550 ? 2 : d->push >= 320 ? 1 : 0;
}

// Where the shake has the tachometer right now, from -size to size. The fast one changes sides every time, so
// that no move is wasted. How far it goes is random, or it would look like a machine.
static int shake(const Pc* p, int size, uint32_t which) {
    if(!size) return 0;
    if(p->set[SetShake] == SHAKE_SLOW) { // anywhere at all, and only when the game says something
        uint32_t r = (p->drive.count * 2 + which) * 2654435761u;
        return (int)((r >> 16) % (size * 2 + 1)) - size;
    }
    uint32_t n = (p->drive.shakes * 8 + which) * 2654435761u;
    int far = 1 + (int)((n >> 16) % size);
    // The directions don't all turn around together, so it doesn't only go along one diagonal
    uint32_t side = p->drive.shakes + (which ? p->drive.shakes / 3 : 0);
    return side & 1 ? far : -far;
}

static int32_t root(int32_t n) {
    int32_t r = 0;
    for(int32_t bit = 1 << 14; bit; bit >>= 1)
        if((r + bit) * (r + bit) <= n) r += bit;
    return r;
}

// "P,left,forward,up,crash" from the mod, in 1/100 g
void force_line(Pc* p, const char* s) {
    Drive* d = &p->drive;
    int32_t v[4];
    for(int i = 0; i < 4; i++) {
        if(!pc_read_int(&s, &v[i]) || *s != (i == 3 ? 0 : ',')) return;
        if(v[i] > 9999) v[i] = 9999;
        if(v[i] < -9999) v[i] = -9999;
        s++;
    }
    if(d->points == G_POINTS) {
        memmove(d->left, d->left + 1, sizeof(d->left) - sizeof(d->left[0]));
        memmove(d->ahead, d->ahead + 1, sizeof(d->ahead) - sizeof(d->ahead[0]));
        d->points--;
    }
    d->left[d->points] = v[0];
    d->ahead[d->points++] = v[1];
    d->g_up = v[2];
    d->forces = true;
    int32_t all = root(v[0] * v[0] + v[1] * v[1]);
    if(all > d->g_max) d->g_max = all;
    if(v[3] <= 0) return;
    if(v[3] > d->g_hit) d->g_hit = v[3];
    crack_hit(p, v[3]);
    // A light bump moves it 4 dots and a big crash 11. Smaller ones don't cut a big one short.
    uint8_t far = v[3] >= 1500 ? 11 : 3 + v[3] * 8 / 1500;
    if(!p->set[SetCrash]) return;
    uint32_t age = d->clock - d->jolt_ms;
    if(!drive_jolting(p) || far >= d->jolt * (JOLT_MS - age) / JOLT_MS) {
        d->jolt = far;
        d->jolt_ms = d->clock;
    }
}

bool drive_shakes(const Pc* p) {
    return p->page == PAGE_DRIVE && (p->drive.view < 2 || p->drive.view == VIEW_MAP);
}

bool drive_jolting(const Pc* p) {
    return p->drive.jolt && p->set[SetCrash] && p->drive.clock - p->drive.jolt_ms < JOLT_MS;
}

bool drive_swinging(const Pc* p) {
    const float *v = p->drive.push_v, still = 5;
    return p->set[SetLean] && drive_shakes(p) && (v[0] > still || v[0] < -still || v[1] > still || v[1] < -still);
}

// Gets close to most for very big ones, so that 1 g is easy to see and 5 g still fits
static float soft(float g, float half, float most) {
    return most * g / (half + (g < 0 ? -g : g));
}

// The dashboard hangs on springs. It goes where you'd be pushed: to the outside in a corner, up on the brakes,
// down on the gas. Landing pushes it down, and it floats up a bit in the air.
static void swing(Pc* p, uint32_t gap) {
    Drive* d = &p->drive;
    static const float levels[] = {0, 0.5f, 1, 1.7f};
    const float level = levels[p->set[SetLean] & 3];
    float want[2] = {0, 0};
    if(!p->set[SetLean] || gap > 1000) {
        memset(d->lean, 0, sizeof(d->lean));
        memset(d->push_v, 0, sizeof(d->push_v));
        return;
    }
    if(d->state == DriveOn && d->forces && d->points) {
        float up = d->g_up / 100.0f;
        want[0] = soft(d->left[d->points - 1] / 100.0f, 0.8f, 5.5f);
        want[1] = soft(d->ahead[d->points - 1] / 100.0f, 0.8f, 4.5f);
        // Every road is a bit bumpy, so small ones don't count
        if(up < -0.35f) want[1] -= soft(up + 0.35f, 1.5f, 10);
        if(up > 0.35f) want[1] -= soft(up - 0.35f, 0.8f, 4);
        want[0] *= level;
        want[1] *= level;
    }
    // Small steps, or the spring would get out of hand. It overshoots a little, and that's what feels heavy.
    for(uint32_t left = gap > 200 ? 200 : gap; left;) {
        uint32_t ms = left > 10 ? 10 : left;
        left -= ms;
        for(int i = 0; i < 2; i++) {
            d->push_v[i] += ((want[i] - d->lean[i]) * 266 - d->push_v[i] * 16) * ms / 1000;
            d->lean[i] += d->push_v[i] * ms / 1000;
            float low = (i ? -5 : -6) * level, high = (i ? 9 : 6) * level;
            if(d->lean[i] < low) d->lean[i] = low;
            if(d->lean[i] > high) d->lean[i] = high;
        }
    }
}

// The crash shake: slow, wide swings that die out. It only goes right and down from where things belong.
// The leaning goes both ways.
int drive_heave(const Pc* p, bool down) {
    float lean = p->set[SetLean] ? p->drive.lean[down] : 0;
    int at = (int)(lean < 0 ? lean - 0.5f : lean + 0.5f);
    if(!drive_jolting(p)) return at;
    uint32_t age = p->drive.clock - p->drive.jolt_ms;
    float left = 1.0f - (float)age / JOLT_MS;
    float size = p->drive.jolt * left * left * (down ? 1.0f : 0.6f);
    // 6 swings a second up and down and 4 from side to side, starting at the far end
    float turn = age * (down ? 6 : 4) * 6.2832f / 1000 + 1.5708f;
    return at + (int)(size * (1 + pc_sine(turn)) / 2 + 0.5f);
}

bool drive_line(Pc* p, const char* s) {
    Drive* d = &p->drive;
    int32_t v[DCount];
    for(int i = 0; i < DCount; i++) {
        if(!pc_read_int(&s, &v[i]) || *s != (i == DCount - 1 ? 0 : ',')) return false;
        s++;
    }
    static const struct {
        int32_t lo, hi;
    } range[DCount] = {
        {0, 99999999}, {0, 65535}, {0, 30}, {0, 99999}, {0, 30000}, {-200, 999}, {-99, 999},
        {0, 100}, {-99, 999}, {0, 65535}, {0, 100}, {0, 100}, {0, 100}};
    for(int i = 0; i < DCount; i++) {
        if(v[i] < range[i].lo) v[i] = range[i].lo;
        if(v[i] > range[i].hi) v[i] = range[i].hi;
    }
    int32_t was_speed = d->v[DSpeed];
    uint32_t was_ms = d->v[DTime];
    bool first = !d->count;
    memcpy(d->v, v, sizeof(v));
    d->count++;
    d->state = DriveOn;
    if(!first) time_run(p, was_speed, was_ms);
    feel(d, first);
    if(v[DSpeed] > d->top) d->top = v[DSpeed];
    // The game doesn't say where the red line is, so it's learned from the highest revs so far
    if(v[DRpm] > d->revs + 20) {
        d->revs = v[DRpm];
        d->steady = 0;
    } else if(d->steady < 255)
        d->steady++;
    return true;
}

bool drive_shift(const Pc* p) {
    const Drive* d = &p->drive;
    if(d->state != DriveOn || !p->set[SetShift]) return false;
    if(d->v[DLights] & LIGHT_SHIFT) return true;
    if(d->redline) return d->v[DRpm] * 100 >= d->redline * 92;
    return d->revs > 3000 && d->steady > 50 && d->v[DRpm] * 100 >= d->revs * 95;
}

// "I,lamps,codes,metric,redline,car" from the mod
void extra_line(Pc* p, const char* s) {
    Drive* d = &p->drive;
    int32_t v[4];
    for(int i = 0; i < 4; i++) {
        if(!pc_read_int(&s, &v[i]) || v[i] < 0 || *s != ',') return;
        s++;
    }
    d->lamps = v[0];
    d->codes = v[1];
    // After a reset or a repair, the same thing breaking again counts as new
    d->cleared &= v[1];
    d->metric = v[2];
    d->redline = v[3] < 1000 || v[3] > 25000 ? 0 : v[3];
    d->extra = true;
    char car[sizeof(d->car)];
    pc_copy(car, s, sizeof(car));
    if(strcmp(car, d->car) != 0) { // another car has another red line
        memcpy(d->car, car, sizeof(car));
        d->engine.boost = 0;
        d->revs = 0;
        d->steady = 0;
        d->run = RunNone;
        d->sprint = d->quarter = 0;
    }
}

int32_t drive_codes(const Pc* p) {
    const Drive* d = &p->drive;
    int32_t codes = d->codes;
    for(int i = 0; i < CAR_CODES; i++) {
        uint32_t until = d->cleared_until[i];
        if((d->cleared >> i & 1) && until > p->now && until - p->now <= CAR_SECS) codes &= ~(1L << i);
    }
    return codes;
}

uint8_t drive_list(const Pc* p, uint8_t ids[CAR_CODES], uint8_t* row) {
    int32_t codes = drive_codes(p);
    uint8_t n = 0;
    for(int i = 0; i < CAR_CODES; i++)
        if(codes >> i & 1) ids[n++] = i;
    // Goes by the code and not the row, so it stays put when others come and go
    *row = n ? n - 1 : 0;
    if(p->drive.code_sel == CAR_ALL) {
        if(n > 1) *row = n;
    } else {
        for(int i = n - 1; i >= 0; i--)
            if(ids[i] >= p->drive.code_sel) *row = i;
    }
    return n;
}

bool drive_scroll(Pc* p, int by, bool held) {
    uint8_t ids[CAR_CODES], row;
    if(p->drive.view != VIEW_CODES) return false;
    uint8_t n = drive_list(p, ids, &row);
    if(!n) return false;
    int to = row + by, rows = n + (n > 1);
    // Holding the button stops at the end instead of running on to the next view
    if(to < 0 || to >= rows) return held;
    p->drive.code_sel = to == n ? CAR_ALL : ids[to];
    return true;
}

void drive_turn(Pc* p, int by, bool held) {
    // What matters while driving comes first. The map is next to both tachometers, and it goes around, so
    // the codes are one press up from the start.
    static const uint8_t order[DRIVE_VIEWS] = {0, VIEW_MAP, 1, VIEW_BRAKES, 5, 4, 2, VIEW_CODES};
    if(drive_scroll(p, by, held)) return;
    int at = 0;
    while(at < DRIVE_VIEWS - 1 && order[at] != p->drive.view) at++;
    p->drive.view = order[(at + by + DRIVE_VIEWS) % DRIVE_VIEWS];
    // Coming from below, the list starts at its end, so the way back is one press too
    p->drive.code_sel = by < 0 ? CAR_ALL : 0;
}

void drive_clear(Pc* p) {
    uint8_t ids[CAR_CODES], row;
    uint8_t n = drive_list(p, ids, &row);
    if(!n) return;
    for(int i = 0; i < n; i++) {
        if(row != n && row != i) continue;
        p->drive.cleared |= 1L << ids[i];
        p->drive.cleared_until[ids[i]] = p->now + CAR_SECS;
    }
    p->cleared_frame = p->frame;
}

// "T,number,seconds,meters,top,resets,crashes,jump ms,cars,record" sums up the whole session, and
// "K,number,place,seconds,meters,top,resets,name" is one of the cars
void trip_line(Pc* p, char kind, const char* s) {
    Trip* t = &p->trip;
    int32_t v[9];
    int want = kind == 'T' ? 9 : 6;
    for(int i = 0; i < want; i++) {
        if(!pc_read_int(&s, &v[i]) || v[i] < 0 || *s != (kind == 'T' && i == want - 1 ? 0 : ',')) return;
        s++;
    }
    if(kind == 'T') {
        if(v[0] != t->id) t->listed = 0;
        t->id = v[0];
        t->secs = v[1];
        t->meters = v[2];
        t->top = v[3] > 99999 ? 99999 : v[3];
        t->resets = v[4];
        t->crashes = v[5];
        t->jump = v[6];
        t->cars = v[7];
        t->record = v[8];
        return;
    }
    if(v[0] != t->id || v[1] >= TRIP_CARS) return;
    TripCar* c = &t->car[v[1]];
    c->secs = v[2];
    c->meters = v[3];
    c->top = v[4] > 99999 ? 99999 : v[4];
    c->resets = v[5];
    pc_copy(c->name, s, sizeof(c->name));
    if(v[1] + 1 > t->listed) t->listed = v[1] + 1;
}

// The drive, then two cars at a time, then the PC. Other games only have the PC part.
uint8_t recap_sheets(const Pc* p) {
    if(p->zt.id && p->zt.id == p->game.id) return p->zt.listed ? 4 : 3;
    if(!p->trip.id || p->trip.id != p->game.id) return 1;
    return 2 + (p->trip.listed + 1) / 2;
}

// ---------- drawing ----------

static void right(Canvas* c, int x, int y, const char* s) {
    canvas_draw_str_aligned(c, x, y, AlignRight, AlignBottom, s);
}

static void mid(Canvas* c, int x, int y, const char* s) {
    canvas_draw_str_aligned(c, x, y, AlignCenter, AlignBottom, s);
}

// Big blocky letters: 0-9, R, N and -
static void big(Canvas* c, int x, int y, int w, int h, int t, char ch) {
#ifdef PC_COLOR
    color_digit(c, x, y, w, h, ch);
    return;
#endif
    static const uint8_t bars[10] = {0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F};
    uint8_t on = ch >= '0' && ch <= '9' ? bars[ch - '0'] : ch == 'R' ? 0x73 : ch == 'N' ? 0x36 : 0x40;
    int half = (h - t) / 2;
    if(on & 0x01) canvas_draw_box(c, x, y, w, t);
    if(on & 0x02) canvas_draw_box(c, x + w - t, y, t, half + t);
    if(on & 0x04) canvas_draw_box(c, x + w - t, y + half, t, h - half);
    if(on & 0x08) canvas_draw_box(c, x, y + h - t, w, t);
    if(on & 0x10) canvas_draw_box(c, x, y + half, t, h - half);
    if(on & 0x20) canvas_draw_box(c, x, y, t, half + t);
    if(on & 0x40) canvas_draw_box(c, x, y + half, w, t);
    for(int i = 0; i < t; i++) { // the slanted parts
        if(ch == 'R') line_draw(c, x + i + t, y + half + t, x + w - t + i, y + h - 1);
        if(ch == 'N') line_draw(c, x + i, y, x + w - t + i, y + h - 1);
    }
}

static char gear_name(int32_t gear) {
    return gear == 0 ? 'R' : gear == 1 ? 'N' : gear < 11 ? '0' + gear - 1 : '9';
}

// Where the red part of the dial starts, or far away if nobody knows yet
static int32_t red_from(const Drive* d) {
    return d->redline ? d->redline * 92 / 100 : d->revs > 3000 ? d->revs * 95 / 100 : 99999;
}

// The top of the dial, in whole thousands
static int32_t dial_top(const Drive* d) {
    int32_t high = d->revs > d->redline ? d->revs : d->redline;
    int32_t top = (high + 1099) / 1000 * 1000;
    return top < 6000 ? 6000 : top;
}

bool drive_metric(const Pc* p) {
    return metric(p);
}

int32_t drive_shown(const Pc* p, int32_t cms) {
    return shown(p, cms);
}

int32_t drive_dial_top(const Drive* d) {
    return dial_top(d);
}

int32_t drive_red_from(const Drive* d) {
    return red_from(d);
}

int drive_bpm(const Pc* p) {
    const Drive* d = &p->drive;
    int32_t from = red_from(d), end = d->redline ? d->redline : d->revs;
    if(d->v[DRpm] <= from || end <= from) return 150;
    int32_t bpm = 150 + (d->v[DRpm] - from) * 150 / (end - from);
    return bpm > 300 ? 300 : bpm;
}

bool drive_flash(const Pc* p) {
    return drive_shift(p) && p->drive.flash % 60000 < 30000;
}

#define MPH5 224 // cm a second
#define MPH20 894

int drive_sign_bpm(const Pc* p) {
    const Drive* d = &p->drive;
    if(d->state != DriveOn || !d->limit || !p->set[SetLimit]) return 0;
    int32_t over = d->v[DSpeed] - d->limit;
    if(over <= MPH5 || over >= MPH20) return 0;
    return 60 + (over - MPH5) * 240 / (MPH20 - MPH5);
}

bool drive_sign_dark(const Pc* p) {
    const Drive* d = &p->drive;
    return d->limit && d->v[DSpeed] > d->limit + MPH5 && d->sign < 30000;
}

void drive_tick(Pc* p, uint32_t now) {
    Drive* d = &p->drive;
    uint32_t gap = now - d->clock;
    d->clock = now;
    swing(p, gap);
    crack_tick(p);
    fx_tick(p, gap);
    // It always starts lit. Adding up the beats keeps it even while the speed changes.
    if(!drive_shift(p) || gap > 1000)
        d->flash = 0;
    else
        d->flash = (d->flash + gap * drive_bpm(p)) % 60000;
    int bpm = drive_sign_bpm(p);
    d->sign = !bpm || gap > 1000 ? 0 : (d->sign + gap * bpm) % 60000;
}

static void big_speed(Canvas* c, const Pc* p, int right_x, int y, int w, int h, int t) {
    char s[12];
    snprintf(s, sizeof(s), "%ld", (long)shown(p, p->drive.v[DSpeed]));
    int n = strlen(s);
    if(n > 3) n = 3;
    for(int i = 0; i < n; i++) big(c, right_x - (n - i) * (w + 4) + 4, y, w, h, t, s[i]);
}

// The shift light: a solid block that's hard to miss
static void shift_box(Canvas* c, int x, int y, int w, int h) {
    INK(c, REDBACK);
    PAPER(c, WHITE);
    canvas_draw_box(c, x, y, w, h);
    canvas_set_color(c, ColorWhite);
    canvas_set_font(c, FontPrimary);
    mid(c, x + w / 2, y + h / 2 + 4, "SHIFT!");
    canvas_set_color(c, ColorBlack);
    PLAIN(c);
}

static void gear_box(Canvas* c, const Pc* p, int x, int y, int w, int h) {
    if(drive_flash(p)) {
        INK(c, REDBACK);
        PAPER(c, WHITE);
        canvas_draw_rbox(c, x, y, w, h, 3);
        canvas_set_color(c, ColorWhite);
    } else {
#ifdef PC_COLOR
        INK(c, color_fade(DIM, 0.6f));
        canvas_draw_rbox(c, x, y, w, h, 3);
#endif
        INK(c, GREY);
        canvas_draw_rframe(c, x, y, w, h, 3);
        INK(c, p->drive.v[DGear] == 0 ? RED : p->drive.v[DGear] == 1 ? GREEN : ORANGE);
    }
    char name = gear_name(p->drive.v[DGear]);
#ifdef PC_COLOR
    big(c, x + 5, y + 5, w - 10, h - 10, 4, name);
#else
    // A 1 sits on the right side of its space, so it's moved to the middle
    big(c, x + 5 - (name == '1' ? (w - 14) / 2 : 0), y + 5, w - 10, h - 10, 4, name);
#endif
    canvas_set_color(c, ColorBlack);
    PLAIN(c);
}

static void turn_signal(Canvas* c, int x, int y, int way) {
#ifdef PC_COLOR
    for(int i = 0; i < 10; i++) color_box(c, x + 0.4f + way * i / 1.875f, y + 0.5f - i / 1.875f, 0.54f, i / 0.9375f + 0.2f, GREEN);
    return;
#endif
    INK(c, GREEN);
    for(int i = 0; i < 5; i++) line_draw(c, x + way * i, y - i, x + way * i, y + i);
    PLAIN(c);
}

// Little dashboard symbols. Each row is one line of dots, starting from the lowest bit.
typedef struct {
    uint8_t w;
    uint16_t row[9];
} Lamp;

static const Lamp icon_engine = {13, {0x00F8, 0x0020, 0x01FC, 0x1B05, 0x1E07, 0x1E05, 0x1B05, 0x01FC, 0x0000}};
static const Lamp icon_oil = {13, {0x0000, 0x00E0, 0x1040, 0x0BF9, 0x15FF, 0x0202, 0x1202, 0x03FE, 0x0000}};
static const Lamp icon_battery = {10, {0x0000, 0x0186, 0x03FF, 0x0281, 0x03CD, 0x0281, 0x0201, 0x03FF, 0x0000}};
static const Lamp icon_fuel = {8, {0x001F, 0x0051, 0x0091, 0x009F, 0x00DF, 0x005F, 0x005F, 0x005F, 0x007F}};
static const Lamp icon_tire = {9, {0x0082, 0x0111, 0x0111, 0x0111, 0x0111, 0x0101, 0x0111, 0x0082, 0x007C}};
static const Lamp icon_brake = {9, {0x007C, 0x0082, 0x0139, 0x0129, 0x0139, 0x0109, 0x0109, 0x0082, 0x007C}};
static const Lamp icon_beam = {11, {0x0000, 0x0000, 0x07DE, 0x0011, 0x07D1, 0x0011, 0x07DE, 0x0000, 0x0000}};

static void icon(Canvas* c, int x, int y, const Lamp* k) {
#ifdef PC_COLOR
    static const Lamp* const all[] = {&icon_engine, &icon_oil, &icon_battery, &icon_fuel, &icon_tire, &icon_brake, &icon_beam};
    for(int i = 0; i < 7; i++)
        if(all[i] == k) color_glow(c, IconEngine + i, x, y, i == 1 || i == 2 || i == 5 ? RED : i == 6 ? LAMPBLUE : AMBER);
    return;
#endif
    for(int j = 0; j < 9; j++)
        for(int i = 0; i < k->w; i++)
            if(k->row[j] >> i & 1) canvas_draw_dot(c, x + i, y + j);
}

static const Lamp icon_bluetooth = {5, {0x0004, 0x000C, 0x0015, 0x000E, 0x0004, 0x000E, 0x0015, 0x000C, 0x0004}};
static const Lamp icon_usb = {7, {0x0008, 0x001C, 0x0068, 0x006B, 0x002B, 0x001A, 0x000C, 0x0008, 0x001C}};

void link_draw(Canvas* c, const Pc* p, int x, int y) {
#ifdef PC_COLOR // the strip at the bottom has all of this
    return;
#endif
    // A little "!" takes turns with the icon, so a warning never covers the dashboard
    if(pc_tip(p) && p->frame % 8 < 4) {
        canvas_draw_box(c, x + 3, y + 1, 2, 5);
        canvas_draw_box(c, x + 3, y + 7, 2, 2);
        return;
    }
    if(p->wireless)
        icon(c, x + 1, y, &icon_bluetooth);
    else
        icon(c, x, y, &icon_usb);
}

int battery_draw(Canvas* c, const Pc* p, int x, int y) {
    if(p->battery == NONE) return 0;
    // A bar and not a number, so it can't be mixed up with the readings next to it
    int left = x - 15, top = y - 7;
    canvas_draw_frame(c, left, top, 14, 7);
    canvas_draw_box(c, left + 14, top + 2, 1, 3);
    int fill = (p->battery + 5) / 10;
    if(fill > 10) fill = 10;
    if(fill < 1) fill = 1;
    // Blinks when it's nearly empty
    INK(c, p->battery > 30 ? GREEN : p->battery > 10 ? AMBER : RED);
    if(p->battery > 10 || p->frame % 10 < 6) canvas_draw_box(c, left + 2, top + 2, fill, 3);
    PLAIN(c);
    return 15;
}

void limit_line(Pc* p, const char* s) {
    int32_t v;
    if(pc_read_int(&s, &v) && !*s && v >= 0 && v < 20000) p->drive.limit = v;
}

// What the sign says, or 0 for no sign. The game's numbers aren't round, but signs are.
static int32_t limit_shown(const Pc* p) {
    if(!p->set[SetLimit] || !p->drive.limit) return 0;
    return (shown(p, p->drive.limit) + 2) / 5 * 5;
}

// A little speed limit sign, 11 dots high. It flashes when going more than 5 mph over, and stays dark from 20.
// Returns how wide it is.
static int limit_draw(Canvas* c, const Pc* p, int x, int y, bool from_right) {
    int32_t limit = limit_shown(p);
    if(!limit) return 0;
    char s[8];
    snprintf(s, sizeof(s), "%ld", (long)limit);
    canvas_set_font(c, FontSecondary);
    int w = canvas_string_width(c, s) + 6;
    if(from_right) x -= w;
    canvas_set_color(c, ColorWhite);
#ifndef PC_COLOR
    canvas_draw_box(c, x, y, w, 11);
#endif
    canvas_set_color(c, ColorBlack);
    if(drive_sign_dark(p)) {
        INK(c, REDBACK);
        PAPER(c, WHITE);
        canvas_draw_rbox(c, x, y, w, 11, 2);
        canvas_set_color(c, ColorWhite);
    } else {
#ifdef PC_COLOR // like a real sign: black on white with a red edge
        INK(c, WHITE);
        canvas_draw_rbox(c, x, y, w, 11, 2);
        INK(c, RED);
        canvas_draw_rframe(c, x, y, w, 11, 2);
        INK(c, RGB(0, 0, 0));
#else
        canvas_draw_rframe(c, x, y, w, 11, 2);
#endif
    }
    canvas_draw_str(c, x + 3, y + 9, s);
    canvas_set_color(c, ColorBlack);
    PLAIN(c);
    return w;
}

// All the lights that are on, side by side
static void lamps(Canvas* c, const Pc* p, int x, int y) {
    const int from = x;
    const Drive* d = &p->drive;
    // Clearing the codes turns the engine light off too
    bool cleared = d->codes && !drive_codes(p);
    int32_t l = d->v[DLights];
    const struct {
        bool on;
        const Lamp* icon;
        const char* name;
    } all[] = {
        {(d->lamps & LAMP_ENGINE) && !cleared, &icon_engine, NULL},
        {l & LIGHT_OIL, &icon_oil, NULL},
        {l & LIGHT_BATTERY, &icon_battery, NULL},
        {(d->lamps & LAMP_FUEL) || d->v[DFuel] < 10, &icon_fuel, NULL},
        {d->lamps & LAMP_TIRE, &icon_tire, NULL},
        {l & LIGHT_BRAKE, &icon_brake, NULL},
        {l & LIGHT_BEAM, &icon_beam, NULL},
        {l & LIGHT_TC, NULL, "TC"},
        {l & LIGHT_ABS, NULL, "ABS"},
    };
    canvas_set_font(c, FontSecondary);
    for(size_t i = 0; i < sizeof(all) / sizeof(all[0]); i++) {
        if(!all[i].on) continue;
        int w = all[i].icon ? all[i].icon->w : canvas_string_width(c, all[i].name);
        if(x + w - from > (p->battery == NONE ? 113 : 97) - (limit_shown(p) ? 26 : 0)) return; // full
#ifdef PC_COLOR
        static const uint16_t hue[] = {AMBER, RED, RED, AMBER, AMBER, RED, LAMPBLUE, AMBER, AMBER};
        INK(c, hue[i]);
#endif
        if(all[i].icon) {
            icon(c, x, y, all[i].icon);
        } else {
            canvas_draw_str(c, x, y + 8, all[i].name);
        }
        PLAIN(c);
        x += w + 2;
    }
}

// What can't wait on the screens that are about something else: the next turn, or a brake that's too hot
static bool hint(Canvas* c, const Pc* p, int x, int y, int w) {
    bool hot = brake_alarm(p) && p->frame % 16 < 8; // takes turns with the turn
    if(!hot && nav_hint(c, p, metric(p), x, y, w)) return true;
    return brake_hint(c, p, x, y, w);
}

static void view_race(Canvas* c, const Pc* p) {
    const Drive* d = &p->drive;
    int ox = drive_heave(p, false), oy = drive_heave(p, true); // after a crash
#ifdef PC_COLOR // what's at the edges stays on the screen, and nothing runs into anything else
    ox = ox > 3 ? 3 : ox < -3 ? -3 : ox;
    oy = oy > 2 ? 2 : oy < -3 ? -3 : oy;
    const int rx = ox > 0 ? 0 : ox, by = oy > 0 ? 0 : oy, bar_x = 0;
#else
    const int rx = ox, by = oy, bar_x = ox;
#endif
    int32_t top = dial_top(d), w = d->v[DRpm] * 126 / top;
    int pull = drive_pull(p), y = 0;
    if(pull) { // the bar jumps up and down and its end trembles
        y = shake(p, 1, 0) + 1;
        if(pull == 1) y = y > 1;
        w += shake(p, pull, 1);
    }
    if(w > 126) w = 126;
#ifndef PC_COLOR
    y += oy;
#endif
#ifdef PC_COLOR // blocks that light up. The red part shows even before the revs get there.
    float red_x = red_from(d) >= top ? 128 : red_from(d) * 128.0f / top, lit = w * 128 / 126.0f;
    for(int i = 0; i < 40; i++) {
        float from = i * 3.2f, wide = lit - from > 2.65f ? 2.65f : lit - from;
        bool red = from + 1.6f > red_x;
        color_box(c, bar_x + from, y, 2.65f, 11, red ? RGB(84, 18, 26) : color_fade(DIM, 0.8f));
        if(wide <= 0) continue;
        uint16_t lit_up = red ? RED : color_level(0.75f * from / red_x);
        color_box(c, bar_x + from, y, wide, 11, lit_up);
        color_box(c, bar_x + from, y, wide, 2.2f, color_shade(lit_up, 0.45f));
        color_box(c, bar_x + from, y + 8.5f, wide, 2.5f, color_shade(lit_up, -0.3f));
    }
#else
    canvas_draw_frame(c, bar_x, y, 128, 11);
    for(int x = 0; x < w; x++) { // red line in solid, the rest in blocks
        if(x % 6 != 5 || x * top >= red_from(d) * 126) line_draw(c, bar_x + 1 + x, y + 1, bar_x + 1 + x, y + 9);
    }
#endif
    INK(c, GREY);
    for(int k = 1000; k < top; k += 1000) line_draw(c, bar_x + k * 126 / top, y + 11, bar_x + k * 126 / top, y + 13);
    PLAIN(c);
    gear_box(c, p, ox, 16 + oy, 28, 36);
    big_speed(c, p, 101 + ox, 17 + oy, 19, 34, 5);
    canvas_set_font(c, FontSecondary);
    INK(c, GREY);
    right(c, 128 + rx, 25 + oy, metric(p) ? "km/h" : "mph");
    char s[16];
    snprintf(s, sizeof(s), "%ld", (long)d->v[DRpm]);
    right(c, 128 + rx, 39 + oy, s);
    right(c, 128 + rx, 48 + oy, "rpm");
    PLAIN(c);
    if(drive_flash(p) || !hint(c, p, 8 + rx, 53 + by, 58)) lamps(c, p, 8 + rx, 55 + by);
    if(!drive_flash(p)) limit_draw(c, p, rx + (p->battery == NONE ? 122 : 103), 53 + by, true);
    if(drive_flash(p)) { // over the little lights, but only for a moment
        shift_box(c, 0, 53 + by, 128, 11);
        return;
    }
    if(d->v[DLights] & LIGHT_LEFT) turn_signal(c, 1 + (ox < 0 ? bar_x : ox), 59 + by, 1);
    if(d->v[DLights] & LIGHT_RIGHT) turn_signal(c, 126 + rx, 59 + by, -1);
}

static int rnd(float v) {
    return (int)(v < 0 ? v - 0.5f : v + 0.5f);
}

static void view_dial(Canvas* c, const Pc* p) {
    const Drive* d = &p->drive;
    int ox = drive_heave(p, false), oy = drive_heave(p, true); // after a crash
#ifdef PC_COLOR // there's something else below it
    oy = oy > 1 ? 1 : oy < -4 ? -4 : oy;
    ox = ox > 6 ? 6 : ox < -6 ? -6 : ox;
    const int rx = ox > 0 ? 0 : ox, ry = oy < 0 ? 0 : oy;
#else
    const int rx = ox, ry = oy;
#endif
    // The whole gauge shakes, and the needle a bit more
    int pull = drive_pull(p), size = (pull + 1) / 2;
    const int cx = 37 + ox + shake(p, size, 0), cy = 35 + oy + shake(p, size, 1), r = 33;
    const float from = 2.3562f, sweep = 4.7124f; // three quarters of a circle
    int32_t top = dial_top(d);
    int marks = top / 1000, every = marks > 9 ? 2 : 1;
    canvas_set_font(c, FontSecondary);
#ifdef PC_COLOR
    float red_at = red_from(d) >= top ? 1 : (float)red_from(d) / top, turns = (float)d->v[DRpm] / top;
    if(turns > 1) turns = 1;
    color_arc(c, cx, cy, r - 1, 3, 0.375f, 0.375f + 0.75f * red_at, DIM);
    color_arc(c, cx, cy, r - 1, 3, 0.375f + 0.75f * red_at, 1.125f, RGB(125, 28, 36));
    color_level_arc(c, cx, cy, r - 1, 3, 0.375f, 0.375f + 0.75f * turns, 0.75f * red_at * 1.15f);
    if(turns > red_at) color_arc(c, cx, cy, r - 1, 3, 0.375f + 0.75f * red_at, 0.375f + 0.75f * turns, RED);
    for(int i = 0; i < 0; i++) {
#else
    for(int i = 0; i <= 120; i++) {
#endif
        float a = from + sweep * i / 120, ca = pc_sine(a + 1.5708f), sa = pc_sine(a);
        canvas_draw_dot(c, cx + rnd(r * ca), cy + rnd(r * sa));
        if(i * top >= red_from(d) * 120)
            line_draw(c, cx + rnd(r * ca), cy + rnd(r * sa), cx + rnd((r - 3) * ca), cy + rnd((r - 3) * sa));
    }
    for(int k = 0; k <= marks; k++) {
        float a = from + sweep * k / marks, ca = pc_sine(a + 1.5708f), sa = pc_sine(a);
#ifdef PC_COLOR
        float turn = 0.375f + 0.75f * k / marks;
        color_arc(c, cx, cy, r - 3.5f, 2, turn - 0.0025f, turn + 0.0025f, WHITE);
        INK(c, k * 1000 >= red_from(d) ? RED : GREY);
#else
        line_draw(c, cx + rnd(r * ca), cy + rnd(r * sa), cx + rnd((r - 4) * ca), cy + rnd((r - 4) * sa));
#endif
        char s[8];
        snprintf(s, sizeof(s), "%d", k);
        if(k % every == 0) mid(c, cx + rnd((r - 9) * ca), cy + rnd((r - 9) * sa) + 4, s);
    }
    PLAIN(c);
    float at = (float)d->v[DRpm] / top + shake(p, pull, 5) * 0.006f;
    if(at < 0) at = 0;
    float a = from + sweep * (at > 1 ? 1 : at), ca = pc_sine(a + 1.5708f), sa = pc_sine(a);
    int tx = cx + rnd((r - 5) * ca), ty = cy + rnd((r - 5) * sa);
#ifdef PC_COLOR
    (void)tx;
    (void)ty;
    color_needle(c, cx, cy, r - 5, 0.375f + 0.75f * (at > 1 ? 1 : at), ORANGE);
#else
    line_draw(c, cx, cy, tx, ty);
    line_draw(c, cx + 1, cy, tx, ty);
    line_draw(c, cx, cy + 1, tx, ty);
#endif
    PLAIN(c);
#ifdef PC_COLOR
    color_dot(c, cx, cy, 4, DIM);
    color_dot(c, cx, cy, 3, RGB(215, 220, 230));
    color_dot(c, cx - 0.7f, cy - 0.8f, 1, WHITE);
#else
    canvas_draw_disc(c, cx, cy, 3);
#endif
    INK(c, GREY);
    mid(c, cx, 63 + oy, "x1000");
    PLAIN(c);
    big_speed(c, p, 127 + rx, 1 + ry, 13, 24, 4);
    if(!drive_shift(p) && !hint(c, p, 78 + rx, 26 + ry, 50))
        mid(c, 103 + rx, 35 + ry, metric(p) ? "km/h" : "mph");
    gear_box(c, p, 91 + rx, 38 + ry, 23, 26);
    limit_draw(c, p, 90 + rx, 40 + ry, true);
    if(drive_flash(p)) shift_box(c, 80 + rx, 26 + ry, 48, 11);
}

// The same light for the views with a title bar
static void shift_title(Canvas* c, const Pc* p) {
    if(!drive_flash(p)) return;
    canvas_set_color(c, ColorWhite);
    PAPER(c, REDBACK);
    canvas_draw_box(c, 84, 1, 43, 9);
    canvas_set_color(c, ColorBlack);
    INK(c, WHITE);
    canvas_set_font(c, FontPrimary);
    mid(c, 105, 9, "SHIFT!");
    PLAIN(c);
    canvas_set_font(c, FontSecondary);
}

static void title(Canvas* c, const Pc* p, const char* s) {
    canvas_draw_box(c, 0, 0, 128, 11);
    canvas_set_color(c, ColorWhite);
    canvas_set_font(c, FontPrimary);
    char t[24]; // long car names stop before the corner
    snprintf(t, sizeof(t), "%s", s);
    for(size_t n = strlen(t); n && canvas_string_width(c, t) > (p->battery == NONE ? 112 : 98); n--) t[n - 1] = 0;
    canvas_draw_str(c, 3, 9, t);
    canvas_set_color(c, ColorBlack);
    canvas_set_font(c, FontSecondary);
}

// Codes for what's broken. The order matches the BeamNG mod.
static void view_codes(Canvas* c, const Pc* p) {
    static const struct {
        const char* code;
        const char* text;
    } all[CAR_CODES] = {
        {"P0335", "Engine is dead"},   {"P0217", "Engine overheating"}, {"P0298", "Oil too hot"},
        {"P0128", "Radiator leak"},    {"P0521", "Oil leak"},           {"P0524", "Low on oil"},
        {"P0301", "Head gasket blown"}, {"P0302", "Piston rings bad"},  {"P0325", "Rod knock"},
        {"P0300", "Engine damaged"},   {"P0299", "Turbo or intake"},    {"P0420", "Exhaust broken"},
        {"P0101", "Water in engine"},  {"P0700", "Drivetrain broken"},  {"P0455", "Fuel tank leak"},
        {"C0750", "Flat tire"},        {"C0040", "Wheel fell off"},     {"C0110", "Brakes broken"},
    };
    const Drive* d = &p->drive;
    char s[32];
    title(c, p, p->drive.state == DriveOn ? "CAR CODES" : "CODES - PAUSED");
    uint8_t ids[CAR_CODES], row;
    uint8_t n = drive_list(p, ids, &row);
    if(n) {
        int rows = n + (n > 1), top = row > 3 ? row - 3 : 0;
        for(int i = top; i < rows && i < top + 4; i++) {
            int y = 12 + (i - top) * 10;
            if(i == row) {
                INK(c, SKYBLUE);
                canvas_draw_rbox(c, 0, y, 128, 10, 1);
                PLAIN(c);
                canvas_set_color(c, ColorWhite);
            }
            if(i == n) {
                snprintf(s, sizeof(s), "Clear all %u", n);
                mid(c, 64, y + 8, s);
            } else {
                INK(c, AMBER);
                canvas_draw_str(c, 2, y + 8, all[ids[i]].code);
                PLAIN(c);
                canvas_draw_str(c, 36, y + 8, all[ids[i]].text);
            }
            canvas_set_color(c, ColorBlack);
        }
        if(row < n) {
            snprintf(s, sizeof(s), "%u of %u", row + 1, n);
            canvas_draw_str(c, 1, 62, s);
        }
        // Says so for three seconds after clearing one
        bool done = p->cleared_frame && p->frame - p->cleared_frame < 30;
        right(c, 126, 62, done ? "Cleared!" : "Hold " KEY_OK " to clear");
        return;
    }
    canvas_set_font(c, FontPrimary);
    mid(c, 64, 32, !d->extra ? "Needs the BeamNG mod" : d->codes ? "Codes cleared" : "No codes");
    canvas_set_font(c, FontSecondary);
    if(d->codes) {
        mid(c, 64, 46, "They come back in 2 minutes");
        mid(c, 64, 56, "unless you fix your car");
        return;
    }
    mid(c, 64, 46, d->extra ? (d->lamps & LAMP_ENGINE ? "But the engine light is on" : "Your car is healthy") :
                              "PC Scanner Dash");
}

static const char* seconds(char* s, size_t n, uint32_t ms) {
    if(!ms || ms > 999000)
        snprintf(s, n, "--");
    else
        snprintf(s, n, "%lu.%02lus", (unsigned long)(ms / 1000), (unsigned long)(ms % 1000 / 10));
    return s;
}

static void view_best(Canvas* c, const Pc* p) {
    const Drive* d = &p->drive;
    char s[32];
    title(c, p, "RACE TIMER");
    right(c, 88, 21, "last");
    right(c, 127, 21, "best");
    canvas_draw_str(c, 1, 31, metric(p) ? "0-100" : "0-60 mph");
    right(c, 88, 31, seconds(s, sizeof(s), d->sprint));
    INK(c, GREEN);
    right(c, 127, 31, seconds(s, sizeof(s), d->sprint_best));
    PLAIN(c);
    canvas_draw_str(c, 1, 41, "1/4 mile");
    right(c, 88, 41, seconds(s, sizeof(s), d->quarter));
    INK(c, GREEN);
    right(c, 127, 41, seconds(s, sizeof(s), d->quarter_best));
    INK(c, DIM);
    canvas_draw_line(c, 0, 44, 127, 44);
    PLAIN(c);
    snprintf(s, sizeof(s), "Top %ld %s", (long)shown(p, d->top), metric(p) ? "km/h" : "mph");
    canvas_draw_str(c, 1, 53, s);
    if(d->run == RunGoing && !d->quarter) {
        uint32_t t = d->v[DTime] - d->start;
        char u[16];
        snprintf(s, sizeof(s), "GO! %s", seconds(u, sizeof(u), t));
    } else
        snprintf(s, sizeof(s), d->run == RunReady ? "Ready! Hit it" : "Stop the car to start");
    canvas_draw_str(c, 1, 62, s);
}

static const char* distance(const Pc* p, char* s, size_t n, int32_t meters) {
    long tenths = metric(p) ? meters / 100 : meters / 161;
    snprintf(s, n, "%ld.%ld%s", tenths / 10, tenths % 10, metric(p) ? "km" : "mi");
    return s;
}

static const char* minutes(char* s, size_t n, int32_t secs) {
    if(secs >= 3600)
        snprintf(s, n, "%ldh%ldm", (long)(secs / 3600), (long)(secs % 3600 / 60));
    else
        snprintf(s, n, "%ldm%lds", (long)(secs / 60), (long)(secs % 60));
    return s;
}

// The recap after BeamNG closes
void trip_draw(Canvas* c, const Pc* p, uint8_t sheet) {
    const Trip* t = &p->trip;
    const char* unit = metric(p) ? "km/h" : "mph";
    char s[48], a[20], b[20];
    canvas_set_font(c, FontSecondary);
    if(sheet == 0) {
        canvas_draw_str(c, 1, 20, "Top speed");
        canvas_set_font(c, FontPrimary);
        snprintf(s, sizeof(s), "%ld %s%s", (long)shown(p, t->top), unit, t->record ? " NEW!" : "");
        right(c, 127, 20, s);
        canvas_set_font(c, FontSecondary);
        snprintf(s, sizeof(s), "Drove %s in %s", distance(p, a, sizeof(a), t->meters), minutes(b, sizeof(b), t->secs));
        canvas_draw_str(c, 1, 30, s);
        snprintf(s, sizeof(s), "Cars %ld", (long)t->cars);
        canvas_draw_str(c, 1, 41, s);
        snprintf(s, sizeof(s), "Resets %ld", (long)t->resets);
        canvas_draw_str(c, 66, 41, s);
        snprintf(s, sizeof(s), "Crashes %ld", (long)t->crashes);
        canvas_draw_str(c, 1, 51, s);
        snprintf(s, sizeof(s), "Jump %s", seconds(a, sizeof(a), t->jump));
        canvas_draw_str(c, 66, 51, s);
        snprintf(s, sizeof(s), "%s %s", p->drive.run_km ? "0-100" : "0-60", seconds(a, sizeof(a), p->drive.sprint_best));
        canvas_draw_str(c, 1, 61, s);
        snprintf(s, sizeof(s), "1/4 mi %s", seconds(a, sizeof(a), p->drive.quarter_best));
        canvas_draw_str(c, 66, 61, s);
        return;
    }
    for(int i = 0; i < 2; i++) {
        int k = (sheet - 1) * 2 + i, y = 13 + i * 26;
#ifdef PC_COLOR
        y -= 1 - i;
#endif
        if(k >= t->listed) return;
        const TripCar* car = &t->car[k];
#ifdef PC_COLOR
        if(i) color_box(c, 0, y - 0.6f, 128, 0.55f, DIM);
#else
        if(i) canvas_draw_line(c, 0, y - 1, 127, y - 1);
#endif
        canvas_set_font(c, FontPrimary);
        snprintf(s, sizeof(s), "%s", car->name);
        for(size_t n = strlen(s); n && canvas_string_width(c, s) > 126; n--) s[n - 1] = 0;
        canvas_draw_str(c, 1, y + 8, s);
        canvas_set_font(c, FontSecondary);
        snprintf(s, sizeof(s), "%ld %s", (long)shown(p, car->top), unit);
        canvas_draw_str(c, 1, y + 16, s);
        right(c, 127, y + 16, distance(p, a, sizeof(a), car->meters));
        snprintf(s, sizeof(s), "%ld reset%s", (long)car->resets, car->resets == 1 ? "" : "s");
        canvas_draw_str(c, 1, y + 24, s);
        right(c, 127, y + 24, minutes(a, sizeof(a), car->secs));
    }
}

static const char* gees(char* s, size_t n, int32_t v) {
    snprintf(s, n, "%ld.%ldg", (long)(v / 100), (long)(v % 100 / 10));
    return s;
}

// On the left the direction, on the right the last six seconds. The dot goes the way you're pushed:
// down on the gas, up on the brakes, and to the outside in a corner.
static void view_force(Canvas* c, const Pc* p) {
    const Drive* d = &p->drive;
    const int cx = 28, cy = 38, r = 25, gx = 62, gy = 62, gw = 65, gh = 28;
    char s[32];
    title(c, p, "G-FORCE");
    if(!d->forces) {
        canvas_set_font(c, FontPrimary);
        mid(c, 64, 36, "Needs the BeamNG mod");
        canvas_set_font(c, FontSecondary);
        mid(c, 64, 48, "PC Scanner Dash");
        return;
    }
    int32_t all[G_POINTS], most = 0;
    for(int i = 0; i < d->points; i++) {
        all[i] = root(d->left[i] * d->left[i] + d->ahead[i] * d->ahead[i]);
        if(all[i] > most) most = all[i];
    }
    int32_t full = most <= 150 ? 150 : most <= 300 ? 300 : most <= 600 ? 600 : most <= 1200 ? 1200 : 10000;
    int32_t ring = full <= 300 ? 100 : full / 2;
    // the circle, with a dotted one inside
    INK(c, GREY);
    canvas_draw_circle(c, cx, cy, r);
    for(int i = 0; i < 24; i++) {
        float a = 6.2832f * i / 24, far = (float)r * ring / full;
        canvas_draw_dot(c, cx + rnd(far * pc_sine(a + 1.5708f)), cy + rnd(far * pc_sine(a)));
    }
    canvas_draw_line(c, cx - 2, cy, cx + 2, cy);
    canvas_draw_line(c, cx, cy - 2, cx, cy + 2);
    for(int i = d->points > 10 ? d->points - 10 : 0; i < d->points; i++) {
#ifdef PC_COLOR // a tail that fades away behind the dot
        bool last = i == d->points - 1;
        float fx = cx + (float)d->left[i] * r / full, fy = cy + (float)d->ahead[i] * r / full;
        color_dot(c, fx, fy, last ? 3.4f : 0.8f, last ? color_level((all[i] - 40) / 160.0f) : color_fade(ORANGE, 0.25f + 0.07f * (10 - d->points + i)));
        continue;
#endif
        int x = d->left[i] * r / full, y = d->ahead[i] * r / full;
        INK(c, i == d->points - 1 ? color_level((all[i] - 40) / 160.0f) : ORANGE);
        if(i == d->points - 1)
            canvas_draw_disc(c, cx + x, cy + y, 3);
        else
            canvas_draw_dot(c, cx + x, cy + y);
    }
    canvas_set_font(c, FontPrimary);
    INK(c, color_level((all[d->points - 1] - 40) / 160.0f));
    canvas_draw_str(c, gx, 22, gees(s, sizeof(s), all[d->points - 1]));
    PLAIN(c);
    canvas_set_font(c, FontSecondary);
    snprintf(s, sizeof(s), d->g_max < 10000 ? "max %ld.%ld" : "max %ld", (long)(d->g_max / 100), (long)(d->g_max % 100 / 10));
    canvas_draw_str(c, gx, 32, s);
    if(d->g_hit) { // the hardest crash
        snprintf(s, sizeof(s), "hit %ld", (long)(d->g_hit + 50) / 100);
        INK(c, RED);
        right(c, 127, 32, s);
    }
    INK(c, GREY);
    // the graph, with a dotted line at the inner circle
    canvas_draw_line(c, gx - 1, gy, gx + gw, gy);
    for(int x = gx; x < gx + gw; x += 3) canvas_draw_dot(c, x, gy - ring * gh / full);
    int from = gx + gw - G_POINTS + (G_POINTS - d->points);
    INK(c, SKYBLUE);
    for(int i = 1; i < d->points; i++)
#ifdef PC_COLOR
        color_line(c, from + i - 1, gy - (float)all[i - 1] * gh / full, from + i, gy - (float)all[i] * gh / full, 0.95f, SKYBLUE);
#else
        canvas_draw_line(c, from + i - 1, gy - all[i - 1] * gh / full, from + i, gy - all[i] * gh / full);
#endif
    PLAIN(c);
}

static void view_map(Canvas* c, const Pc* p) {
    int ox = drive_heave(p, false), oy = drive_heave(p, true); // after a crash
    map_draw(c, p);
#ifdef PC_COLOR // the map moves, and what's written on it doesn't
    ox = oy = 0;
#endif
    // The corners get a clean background, so the roads don't run through the text
    char s[8];
    snprintf(s, sizeof(s), "%ld", (long)shown(p, p->drive.v[DSpeed]));
    canvas_set_font(c, FontPrimary);
    int w = canvas_string_width(c, s);
    canvas_set_font(c, FontSecondary);
    const char* unit = metric(p) ? "km/h" : "mph";
    int all = w + 3 + canvas_string_width(c, unit);
    canvas_set_color(c, ColorWhite);
#ifdef PC_COLOR
    if(p->drive.map.placed) canvas_draw_rbox(c, ox - 2, 52 + oy, all + 5, 14, 2);
#else
    canvas_draw_box(c, ox, 52 + oy, all + 2, 12);
    canvas_draw_box(c, ox + (p->battery == NONE ? 118 : 101), oy, 27, 11);
#endif
    canvas_set_color(c, ColorBlack);
    canvas_draw_str(c, ox + w + 3, 62 + oy, unit);
    canvas_set_font(c, FontPrimary);
    canvas_draw_str(c, ox + 1, 62 + oy, s);
    limit_draw(c, p, ox + all + 5, (DEVICE[0] == 'C' ? 51 : 52) + oy, false);
    nav_draw(c, p, metric(p), ox, oy);
    canvas_set_font(c, FontSecondary);
    link_draw(c, p, 120 + ox, 1 + oy);
    battery_draw(c, p, 118 + ox, 9 + oy);
    if(p->set[SetPlace] && p->drive.map.placed) { // the game's own numbers, in meters
        char x[16], y[16];
        snprintf(x, sizeof(x), "X %ld", (long)p->drive.map.x / 4);
        snprintf(y, sizeof(y), "Y %ld", (long)p->drive.map.y / 4);
        int a = canvas_string_width(c, x), b = canvas_string_width(c, y), left = 126 + ox - (a > b ? a : b);
        // Above what's left of the trip
        if(nav_state(p) && nav_state(p) != NavArrived) oy -= 24;
        canvas_set_color(c, ColorWhite);
#ifdef PC_COLOR
        canvas_draw_rbox(c, left - 3, 44 + oy, 135 + ox - left, 22, 2);
#else
        canvas_draw_box(c, left - 2, 44 + oy, 130 + ox - left, 20);
#endif
        canvas_set_color(c, ColorBlack);
        canvas_draw_str(c, left, 53 + oy, x);
        canvas_draw_str(c, left, 62 + oy, y);
    }
    if(drive_flash(p)) shift_box(c, 44 + ox, (nav_state(p) ? 53 : 0) + drive_heave(p, true), 40, 11);
    else if(p->drive.map.placed) brake_hint(c, p, 37 + ox, (nav_state(p) ? 24 : 0) + drive_heave(p, true), 54);
}

#ifdef PC_COLOR
void gauges_draw(Canvas* c, const Pc* p); // in color, see gauges.c
#define CLUSTER gauges_draw
#else
#define CLUSTER cluster_draw
#endif

static void draw_all(Canvas* c, const Pc* p) {
    static void (*const views[DRIVE_VIEWS])(Canvas*, const Pc*) = {
        view_race, view_dial, CLUSTER, view_codes, view_best, view_force, view_map, brake_draw};
    const Drive* d = &p->drive;
    if(d->count && d->state != DriveClosed) {
        views[d->view](c, p);
        // The title bar has room in the corner, unless the shift light is on. The gauges have a gap.
        if(d->view == VIEW_MAP || d->view == VIEW_CLUSTER) {
            // has its own
        } else if(d->view > 1) {
            canvas_set_color(c, ColorWhite);
            if(!drive_shift(p)) {
                link_draw(c, p, 119, 1);
                battery_draw(c, p, 117, 9);
            }
            canvas_set_color(c, ColorBlack);
            if(!drive_shift(p)) hint(c, p, p->battery != NONE ? 50 : DEVICE[0] == 'C' ? 74 : 66, 0, 51);
            shift_title(c, p);
        } else {
            int ox = drive_heave(p, false), oy = drive_heave(p, true);
            link_draw(c, p, ox + (d->view ? 119 : 29), oy + (d->view ? 54 : 16));
            if(d->view || !drive_shift(p)) battery_draw(c, p, ox + (d->view ? 89 : 120), oy + (d->view ? 62 : 63));
        }
        // The codes say so in the title, since a break is a good time to read them
        if(d->state == DriveOn || d->view == VIEW_CODES) return;
        canvas_set_color(c, ColorWhite);
        canvas_draw_box(c, 34, 23, 60, 17);
        canvas_set_color(c, ColorBlack);
        INK(c, ORANGE);
        canvas_draw_rframe(c, 34, 23, 60, 17, 3);
        canvas_set_font(c, FontPrimary);
        mid(c, 64, 35, "PAUSED");
        PLAIN(c);
        return;
    }
    title(c, p, "BEAMNG");
    canvas_set_font(c, FontPrimary);
    if(d->state == DriveBusy) {
        mid(c, 64, 27, "Something's in the way");
        canvas_set_font(c, FontSecondary);
        mid(c, 64, 41, "Another dashboard program");
        mid(c, 64, 51, "is using port 4444");
    } else if(d->state == DriveQuiet) {
        mid(c, 64, 25, "Get in a car!");
        canvas_set_font(c, FontSecondary);
        mid(c, 64, 38, "Still nothing? Turn on");
        mid(c, 64, 48, "\"PC Scanner Dash\" in");
        mid(c, 64, 58, "BeamNG's Mods menu");
    } else {
        mid(c, 64, 28, "BeamNG isn't open");
        canvas_set_font(c, FontSecondary);
        mid(c, 64, 42, "Start driving and your");
        mid(c, 64, 52, "dashboard shows up here");
    }
}

void drive_draw(Canvas* c, const Pc* p) {
    draw_all(c, p);
    if(!p->drive.count || p->drive.state == DriveClosed) return;
    fx_draw(c, p);
    crack_draw(c, p); // on top of everything
}
