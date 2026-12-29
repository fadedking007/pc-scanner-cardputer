// What happens to the car also happens to the screen: flames when it burns, a bang when it blows up, a small one when
// only the engine breaks, water that rises when it sinks, smoke, and whatever leaks out. The mod sends how bad it is, see updateFire in there.
#include "pc.h"
#include <string.h>

// Always the same number for the same question. 0 to 1.
float fx_dice(uint32_t seed, uint32_t n) {
    uint32_t h = (seed + 1) * 2654435761u ^ (n + 1) * 2246822519u;
    h ^= h >> 15;
    h *= 3266489917u;
    h ^= h >> 13;
    return (h & 0xFFFF) / 65536.0f;
}

float fx_wave(float a) {
    a -= (int)(a / 6.2832f) * 6.2832f;
    return pc_sine(a < 0 ? a + 6.2832f : a);
}

void fx_clear(Fx* f) {
    f->fire_goal = f->water_goal = f->smoke_goal = f->leaks = 0;
    f->fire = f->water = f->smoke = 0;
    memset(f->leak, 0, sizeof(f->leak));
    f->boom = f->pop = false;
}

// True if something new happened since the last message. The first one only says how many there were before.
static bool more(const Fx* f, int32_t was, int32_t now) {
    return f->known && now > was && now - was < 4;
}

// "f,fire,water,explosions,broken engines,smoke,leaks" from the PC. Fire, water and smoke are 0 to 100, the next two
// only count up, and the last one has a bit for each leak, and 8 for steam.
void fx_line(Pc* p, const char* s) {
    Fx* f = &p->drive.fx;
    int32_t v[6];
    for(int i = 0; i < 6; i++) {
        if(!pc_read_int(&s, &v[i]) || *s != (i == 5 ? 0 : ',') || v[i] < 0) return;
        s++;
    }
    const uint32_t now = p->drive.clock;
    f->heard = now;
    f->fire_goal = v[0] > 100 ? 100 : v[0];
    f->water_goal = v[1] > 100 ? 100 : v[1];
    f->smoke_goal = v[4] > 100 ? 100 : v[4];
    f->leaks = v[5] & 7;
    if(f->smoke_goal) f->steam = v[5] & 8;
    if(more(f, f->booms, v[2])) {
        f->boom = true;
        f->boom_at = now;
        f->pop = false;
    } else if(more(f, f->pops, v[3]) && !f->boom) {
        f->pop = true;
        f->pop_at = now;
    }
    f->known = true;
    f->booms = v[2];
    f->pops = v[3];
}

static float toward(float at, float goal, float step) {
    return at < goal ? (at + step > goal ? goal : at + step) : (at - step < goal ? goal : at - step);
}

void fx_tick(Pc* p, uint32_t gap) {
    Drive* d = &p->drive;
    Fx* f = &d->fx;
    if(d->state == DriveClosed) {
        fx_clear(f);
        f->known = false;
        return;
    }
    // If the mod goes quiet while driving, there's nobody left to put the fire out
    if(d->state == DriveOn && d->clock - f->heard > 4000) f->fire_goal = f->water_goal = f->smoke_goal = f->leaks = 0;
    if(gap > 200) gap = 200;
    f->fire = toward(f->fire, f->fire_goal / 100.0f, gap * 0.0009f);
    f->water = toward(f->water, f->water_goal / 100.0f, gap * 0.0007f);
    f->smoke = toward(f->smoke, f->smoke_goal / 100.0f, gap * 0.0006f);
    for(int i = 0; i < LEAKS; i++) f->leak[i] = toward(f->leak[i], f->leaks >> i & 1, gap * 0.0005f);
    if(f->boom && d->clock - f->boom_at >= BOOM_MS) f->boom = false;
    if(f->pop && d->clock - f->pop_at >= POP_MS) f->pop = false;
}

bool fx_busy(const Pc* p) {
    const Fx* f = &p->drive.fx;
    const bool oozing = f->smoke > 0 || f->leak[0] > 0 || f->leak[1] > 0 || f->leak[2] > 0;
    return p->page == PAGE_DRIVE && ((p->set[SetSmoke] && oozing) || (p->set[SetFire] && (f->fire > 0 || f->boom || f->pop)) || (p->set[SetWater] && f->water > 0));
}

bool fx_drop(const Fx* f, int leak, int n, uint32_t clock, float* x, float* y, float* r, float* trail) {
    if(f->leak[leak] <= n * 0.25f) return false;
    const uint32_t life = 2300 + (uint32_t)(fx_dice(leak * 9 + n, 1) * 1900), t = clock + n * 1213u + leak * 700u;
    const uint32_t turn = t / life * 32 + leak * 9 + n;
    const float at = (t % life) / (float)life;
    // It sticks a little, then lets go again. Oil is slow and thick.
    const float way = at + 0.045f * fx_wave(at * 25), big = leak == 1 ? 2.9f : 2.2f;
    *r = big * (0.7f + 0.5f * fx_dice(turn, 3)) * (0.5f + 0.5f * f->leak[leak]);
    *x = 5 + leak * 42 + n * 10 + fx_dice(turn, 4) * 7 + 0.8f * fx_wave(at * 9 + n);
    *y = -4 + way * way * (leak == 1 ? 78 : 84) + way * 4;
    *trail = 5 + way * 26;
    return true;
}

float fx_puff(const Fx* f, int n, uint32_t clock, float* x, float* y, float* r) {
    const uint32_t life = 2100 + (uint32_t)(fx_dice(n, 11) * 900), t = clock + n * 391u, turn = t / life * 32 + n;
    const float at = (t % life) / (float)life;
    *x = 46 + 36 * fx_dice(turn, 12) + at * 18 * (fx_dice(turn, 13) - 0.3f) + 3 * fx_wave(at * 5 + n);
    *y = 66 - at * (38 + 34 * f->smoke);
    *r = (3 + at * 12) * (0.6f + 0.4f * f->smoke);
    return 1 - at;
}

float fx_surface(const Fx* f, float x, uint32_t clock) {
    return 65 - f->water * 73 + 1.6f * fx_wave(x * 0.11f + clock * 0.0033f) + 1.1f * fx_wave(x * 0.23f - clock * 0.0047f + 9);
}

bool fx_bubble(const Fx* f, int n, uint32_t clock, float* x, float* y, float* r) {
    const uint32_t life = 1500 + (uint32_t)(fx_dice(n, 1) * 1700), t = clock + n * 977u;
    const float at = (t % life) / (float)life;
    const uint32_t turn = t / life * 16 + n;
    *r = 1 + fx_dice(turn, 3) * 3.4f;
    *x = 4 + fx_dice(turn, 4) * 120 + 2.5f * fx_wave(at * 14 + n);
    *y = 68 - at * 76;
    return *y > fx_surface(f, *x, clock) + *r + 1; // it's gone at the top
}

#ifndef PC_COLOR
// ---------- for a screen with only black: square pixels of two by two, like an old video game ----------

#define CELL 2
#define ACROSS 64
#define DOWN 32
#define BEAT 90 // everything moves in steps this long

typedef enum {
    CellNone,
    CellBlack,
    CellWhite,
} Cell;

static uint8_t cell[DOWN][ACROSS]; // a whole screen, put together before it's drawn

static int whole(float v) {
    return (int)(v + 1000) - 1000; // always down, also below 0
}

// Only the part that's on the screen
static void box(Canvas* c, int x, int y, int w, int h) {
    if(x < 0) w += x, x = 0;
    if(y < 0) h += y, y = 0;
    if(x + w > 128) w = 128 - x;
    if(y + h > 64) h = 64 - y;
    if(w > 0 && h > 0) canvas_draw_box(c, x, y, w, h);
}

// Cells next to each other go in one piece, which is a lot quicker
static void show(Canvas* c, Color color) {
    for(int y = 0; y < DOWN; y++)
        for(int x = 0; x < ACROSS;) {
            const uint8_t k = cell[y][x];
            int n = 1;
            while(x + n < ACROSS && cell[y][x + n] == k) n++;
            if(k) {
                canvas_set_color(c, k == CellWhite ? ColorWhite : color);
                canvas_draw_box(c, x * CELL, y * CELL, n * CELL, CELL);
            }
            x += n;
        }
    canvas_set_color(c, ColorBlack);
}

// Shades out of black and white: true if this cell is black when so much of it should be, 0 to 1
static bool shade(int x, int y, float dark) {
    static const uint8_t order[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
    return dark * 16 > order[y & 3][x & 3] + 0.5f;
}

// One tongue of flame, with a curved point. Places and sizes are in cells.
static void tongue(float x, float tall, float wide, float lean, float t, Cell k) {
    for(int high = 0; high < tall; high++) {
        const float up = high / tall, thin = 1 - up;
        // Round at the bottom, and hollow towards the tip
        const float half = wide * thin * (0.35f + 0.65f * thin) * (1 + 1.5f * up);
        const float middle = x + lean * up * up + 1.7f * up * fx_wave(t * 7 - up * 3.4f + x + 7);
        const int y = DOWN - 1 - high, from = whole(middle - half + 0.5f), to = whole(middle + half + 0.5f);
        if(y < 0) return;
        for(int i = from < 0 ? 0 : from; i <= to - (from < to) && i < ACROSS; i++) cell[y][i] = k;
    }
}

static void flames(Canvas* c, const Fx* f, uint32_t beat) {
    memset(cell, 0, sizeof(cell));
    const float t = beat % 7000 * (BEAT / 1000.0f), tall = 4 + 16 * f->fire;
    // First the tall ones in the back, then smaller ones in front of them
    for(int row = 0; row < 2; row++)
        for(int n = 0; n < 7 + row; n++) {
            const int id = row * 20 + n;
            const uint32_t life = 9 + id % 4, turn = (beat + id * 5) / life;
            const float at = ((beat + id * 5) % life + 0.5f) / life;
            // They shoot up, get longer, and drop back
            const float size = (row ? 0.42f : 0.72f) + (row ? 0.2f : 0.36f) * fx_dice(turn, id), high = tall * size * (0.62f + 0.38f * fx_wave(at * 3.1416f));
            const float x = row ? n * 9.1f : n * 9.6f + 3, wide = (row ? 3.6f : 4.6f) + 1.2f * f->fire, lean = 5 * (fx_dice(turn, id + 60) - 0.5f);
            tongue(x, high + 1, wide, lean, t, CellBlack);
            if(high > 5) tongue(x, high * 0.6f, wide - 2.1f, lean * 0.3f, t, CellWhite);
            // The tip comes loose and flies up
            if(!row && at > 0.6f && f->fire > 0.15f) {
                const int y = DOWN - 2 - (int)(tall * size + (at - 0.6f) * 16), px = (int)(x + lean);
                for(int i = 0; i < 3; i++)
                    if(y + i % 2 >= 0 && y + i % 2 < DOWN && px + i / 2 >= 0 && px + i / 2 < ACROSS && at < 0.95f) cell[y + i % 2][px + i / 2] = CellBlack;
            }
        }
    show(c, ColorBlack);
}

#define STEP 4 // the waves are twice as wide
#define WIDE 32

static void water(Canvas* c, const Fx* f, uint32_t beat) {
    const uint32_t clock = beat * BEAT;
    int top[WIDE];
    for(int x = 0; x < WIDE; x++) top[x] = whole(fx_surface(f, x * STEP + 2, clock) / 2) * 2;
    // Short stripes that drift, a bit like the water in a block game
    canvas_set_color(c, ColorXOR);
    for(int y = 1; y < 16; y++)
        for(int x = 0; x < WIDE; x++)
            if(y * STEP > top[x] + 3 && fx_dice((x + beat / 4 + y * 3) / 2 % 64, y) < 0.16f) canvas_draw_box(c, x * STEP, y * STEP, STEP, 1);
    for(int x = 0; x < WIDE; x++) {
        const int y = top[x], up = x && top[x - 1] < y ? y - top[x - 1] : 0;
        canvas_set_color(c, ColorWhite);
        box(c, x * STEP, y - 2, STEP, 2);
        canvas_set_color(c, ColorBlack);
        box(c, x * STEP, y, STEP, 2);
        if(up) box(c, x * STEP - 2, y - up, 2, up + 2);
        if(x && top[x - 1] > y) box(c, x * STEP, y, 2, top[x - 1] - y + 2);
    }
    for(int i = 0; i < 4 + (int)(f->water * 7); i++) {
        float x, y, r;
        if(!fx_bubble(f, i, clock, &x, &y, &r)) continue;
        const int size = r > 3.2f ? 8 : r > 1.8f ? 6 : 4, px = (int)(x / 2) * 2, py = whole(y / 2) * 2;
        canvas_set_color(c, ColorWhite);
        box(c, px, py, size, size);
        canvas_set_color(c, ColorBlack);
        // Square, without its corners
        box(c, px + 1, py, size - 2, 1);
        box(c, px + 1, py + size - 1, size - 2, 1);
        box(c, px, py + 1, 1, size - 2);
        box(c, px + size - 1, py + 1, 1, size - 2);
        if(size > 4) box(c, px + 2, py + 2, size > 6 ? 2 : 1, size > 6 ? 2 : 1);
    }
    canvas_set_color(c, ColorBlack);
}

// Blocky drops: oil is solid, coolant is hollow, and gas is small
static void leaks(Canvas* c, const Fx* f, uint32_t beat) {
    const uint32_t clock = beat * BEAT;
    for(int k = 0; k < LEAKS; k++) {
        if(f->leak[k] <= 0) continue;
        for(int n = 0; n < 4; n++) {
            float x, y, r, trail;
            if(!fx_drop(f, k, n, clock, &x, &y, &r, &trail)) continue;
            const int px = (int)(x / 2) * 2, py = whole(y / 2) * 2, w = k == 2 ? 4 : 6;
            canvas_set_color(c, ColorWhite);
            box(c, px - 1, py - 3, w + 2, w + 4);
            canvas_set_color(c, ColorBlack);
            for(int j = py - 6; j > py - trail; j -= k == 1 ? 2 : 4) box(c, px + w / 2 - 1, j, 2, 2); // what it leaves behind
            box(c, px + w / 2 - 1, py - 2, 2, 2);
            box(c, px, py, w, w);
            if(k == 1) continue;
            canvas_set_color(c, ColorWhite);
            box(c, px + 1, py + 1, w - 2, w - 2);
        }
        // It collects at the bottom, in steps
        for(int x = 0; x < (int)(10 * f->leak[k]); x++) {
            const int h = (x == 0 || x == (int)(10 * f->leak[k]) - 1 ? 2 : 4) + 2 * (fx_dice(beat / 5, x + k * 20) > 0.75f), px = 2 + k * 42 + x * STEP;
            canvas_set_color(c, k == 1 ? ColorBlack : ColorWhite);
            box(c, px, 64 - h, STEP, h);
            canvas_set_color(c, ColorBlack);
            box(c, px, 64 - h, STEP, 1);
            if(k == 2 && x % 2) box(c, px, 62, 2, 2);
        }
    }
    canvas_set_color(c, ColorBlack);
}

static void smoke(Canvas* c, const Fx* f, uint32_t beat) {
    const int count = 4 + (int)(f->smoke * 7);
    float px[12], py[12], pr[12], left[12];
    for(int n = 0; n < count; n++) {
        left[n] = fx_puff(f, n, beat * BEAT, &px[n], &py[n], &pr[n]);
        if(left[n] < 0.2f) pr[n] *= left[n] * 5; // the old ones shrink away
    }
    memset(cell, 0, sizeof(cell));
    for(int y = 0; y < DOWN; y++)
        for(int x = 0; x < ACROSS; x++) {
            float dark = 0;
            for(int n = 0; n < count; n++) {
                const float dx = x * CELL + 1 - px[n], dy = y * CELL + 1 - py[n], in = 1 - (dx * dx + dy * dy) / (pr[n] * pr[n] + 0.01f);
                if(in <= 0) continue;
                // Smoke is dark in the middle. Steam only has an edge.
                const float d = f->steam ? (in < 0.4f ? 0.55f : 0.1f) : (0.2f + in * 0.45f) * (0.45f + left[n] * 0.55f);
                if(d > dark) dark = d;
            }
            if(dark > 0 && shade(x, y, dark)) cell[y][x] = CellBlack;
        }
    show(c, ColorXOR);
}

static void blast(Canvas* c, uint32_t t, bool big) {
    t = t / 70 * 70;
    const float cx = 64, cy = big ? 33 : 42, size = big ? 27 : 11;
    const uint32_t end = big ? BOOM_MS - 200 : POP_MS - 100;
    const float at = t / (float)end, k = at > 0.28f ? 1 : 0.2f + 0.8f * (1 - (1 - at / 0.28f) * (1 - at / 0.28f));
    if(at < 1) {
        // Where the puffs of the cloud are. Later on they rise and get thinner.
        float px[9], py[9], pr[9];
        const float gone = at < 0.4f ? 0 : (at - 0.4f) / 0.6f;
        for(int i = 0; i < 9; i++) {
            const float a = i * 0.785f + fx_dice(i, 21) * 0.6f, far = i == 8 ? 0 : size * k * (0.75f + 0.5f * fx_dice(i, 22)) * (1 + 0.25f * gone);
            px[i] = cx + far * fx_wave(a + 1.5708f);
            py[i] = cy + far * 0.7f * fx_wave(a) - gone * size * 0.45f;
            pr[i] = size * (i == 8 ? 0.95f : 0.46f + 0.32f * fx_dice(i, 23)) * k * (1 - 0.35f * gone);
        }
        memset(cell, 0, sizeof(cell));
        for(int y = 0; y < DOWN; y++)
            for(int x = 0; x < ACROSS; x++) {
                // Four clouds inside of each other: the edge, bright, a mesh, and white-hot
                static const float sizes[] = {1, 1, 0.7f, 0.42f};
                int deep = 0;
                float best = 0;
                for(int n = 0; n < (gone > 0 ? 1 : 4) && deep == n; n++)
                    for(int i = 0; i < 9; i++) {
                        const float dx = x * CELL + 1 - cx - (px[i] - cx) * sizes[n], dy = y * CELL + 1 - cy - (py[i] - cy) * sizes[n];
                        const float r = pr[i] * sizes[n] - (n == 1 ? 2.8f : 0), left = r * r - dx * dx - dy * dy;
                        if(r <= 0 || left <= 0) continue;
                        deep = n + 1;
                        if(left > best * r * r) best = left / (r * r);
                        if(n || !gone) break;
                    }
                if(!deep) continue;
                if(gone > 0) { // only smoke
                    if(shade(x, y, (0.3f + best * 0.5f) * (1 - gone))) cell[y][x] = CellBlack;
                } else
                    cell[y][x] = deep == 1 || (deep == 3 && (x + y) & 1) ? CellBlack : CellWhite;
            }
        show(c, gone > 0 ? ColorXOR : ColorBlack);
    }
    // Pieces that fly away
    canvas_set_color(c, ColorXOR);
    const float s = t / 1000.0f;
    for(int i = 0; i < (big ? 16 : 8); i++) {
        const float a = i * 6.2832f / (big ? 16 : 8) + fx_dice(i, 31), v = (big ? 60 : 34) + 55 * fx_dice(i, 32);
        const int x = whole((cx + v * s * fx_wave(a + 1.5708f)) / 2) * 2, y = whole((cy + v * s * fx_wave(a) - 12 * s + 62 * s * s) / 2) * 2;
        box(c, x, y, big && i % 2 ? 4 : 2, big && i % 2 ? 4 : 2);
    }
    if(big && t < 100) canvas_draw_box(c, 0, 0, 128, 64); // one flash
    canvas_set_color(c, ColorBlack);
}

void fx_draw(Canvas* c, const Pc* p) {
    const Fx* f = &p->drive.fx;
    const uint32_t clock = p->drive.clock, beat = clock / BEAT;
    if(p->set[SetSmoke]) {
        leaks(c, f, beat);
        if(f->smoke > 0) smoke(c, f, beat);
    }
    if(p->set[SetWater] && f->water > 0) water(c, f, beat);
    if(!p->set[SetFire]) return;
    if(f->fire > 0) flames(c, f, beat);
    if(f->boom) blast(c, clock - f->boom_at, true);
    if(f->pop) blast(c, clock - f->pop_at, false);
}
#endif
