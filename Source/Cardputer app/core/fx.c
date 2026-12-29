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
// ---------- for a screen with only black: big square pixels, like an old video game ----------

#define CELL 4
#define ACROSS 32
#define DOWN 16
#define BEAT 110 // everything moves in steps this long

typedef enum {
    CellNone,
    CellSolid,
    CellMesh, // half of it
    CellWhite,
} Cell;

static uint8_t cell[DOWN][ACROSS]; // a whole screen, put together before it's drawn

static int whole(float v) {
    return (int)(v + 1000) - 1000; // always down, also below 0
}

static void put(int x, int y, Cell k) {
    if(x >= 0 && y >= 0 && x < ACROSS && y < DOWN) cell[y][x] = k;
}

// Only the part that's on the screen
static void box(Canvas* c, int x, int y, int w, int h) {
    if(x < 0) w += x, x = 0;
    if(y < 0) h += y, y = 0;
    if(x + w > 128) w = 128 - x;
    if(y + h > 64) h = 64 - y;
    if(w > 0 && h > 0) canvas_draw_box(c, x, y, w, h);
}

static void show(Canvas* c, Color color) {
    for(int y = 0; y < DOWN; y++)
        for(int x = 0; x < ACROSS; x++) {
            const uint8_t k = cell[y][x];
            if(!k) continue;
            const int px = x * CELL, py = y * CELL;
            canvas_set_color(c, k == CellWhite ? ColorWhite : color);
            if(k == CellMesh) {
                if(color == ColorBlack) {
                    canvas_set_color(c, ColorWhite);
                    canvas_draw_box(c, px, py, CELL, CELL);
                    canvas_set_color(c, color);
                }
                canvas_draw_box(c, px, py, 2, 2);
                canvas_draw_box(c, px + 2, py + 2, 2, 2);
            } else
                canvas_draw_box(c, px, py, CELL, CELL);
        }
    canvas_set_color(c, ColorBlack);
}

// The outline of what's in the cells, two dots thick, or only a mesh
static void cloud(Canvas* c, bool mesh) {
    canvas_set_color(c, ColorXOR);
    for(int y = 0; y < DOWN; y++)
        for(int x = 0; x < ACROSS; x++) {
            if(!cell[y][x]) continue;
            const int px = x * CELL, py = y * CELL;
            const bool up = !y || cell[y - 1][x], low = y == DOWN - 1 || cell[y + 1][x], left = !x || cell[y][x - 1], right = x == ACROSS - 1 || cell[y][x + 1];
            for(int n = 0; n < 4; n++) {
                const bool edge = !(n < 2 ? up : low) || !(n & 1 ? right : left);
                if(mesh ? n == 0 || n == 3 : edge) canvas_draw_box(c, px + n % 2 * 2, py + n / 2 * 2, 2, 2);
            }
        }
    canvas_set_color(c, ColorBlack);
}

// Drawn by hand: # is solid and + is a mesh. The middle is so hot that you can look through it.
static const char* const flame_art[3][15] = {
    {"....#......",
     "....##.....",
     "....###....",
     "...####....",
     "...##+##...",
     "#..#+++#..#",
     "##.#+++##.#",
     "##.#+.++#.#",
     "#+##+..+###",
     "#+#++..++##",
     "#+++....++#",
     "##+......+#",
     "##+......+#",
     "#++......+#",
     ".#++....++#"},
    {"......#....",
     ".....##....",
     "....###..#.",
     "...###...##",
     "...#+##..##",
     ".#.#+++#.+#",
     ".###+++####",
     "##+#+.++#+#",
     "#++#+..+#+#",
     "#+++...+++#",
     "#++.....++#",
     "#+.......+#",
     "##+......+#",
     "##+......+#",
     ".#++....++#"},
    {"...#.......",
     "..##......#",
     "..###.....#",
     "..#+##...##",
     ".##++##..##",
     ".#+++++#.#.",
     "##+.+++###.",
     "#++..++##+#",
     "#+....++++#",
     "#+.....+++#",
     "#+......++#",
     "#+.......+#",
     "#++......+#",
     ".#+......+#",
     ".#++....++#"},
};

static void flames(Canvas* c, const Fx* f, uint32_t beat) {
    // Small ones only stick out their tips. A big fire has fewer, but bigger ones.
    const bool big = f->fire > 0.5f;
    const int dot = big ? 3 : 2, wide = 11 * dot, count = big ? 4 : 6;
    const float rows = big ? 10 + (f->fire - 0.5f) * 10 : 3.5f + f->fire * 23;
    for(int n = 0; n < count; n++) {
        static const uint8_t order[] = {0, 1, 2, 1};
        const uint32_t step = beat + n * 3;
        const char* const* art = flame_art[order[step & 3]];
        int seen = (int)(rows * (0.72f + 0.28f * fx_dice(step / 6, n)) + (step >> 1 & 1) + 0.5f);
        if(seen > 15) seen = 15;
        const int left = n * wide - 2;
        for(int y = 0; y < seen; y++)
            for(int x = 0; x < 11; x++) {
                const char k = art[y][n & 1 ? 10 - x : x];
                if(k == '.') continue;
                canvas_set_color(c, k == '#' || (x + y) & 1 ? ColorBlack : ColorWhite);
                box(c, left + x * dot, 64 - (seen - y) * dot, dot, dot);
            }
    }
    // Loose bits above it
    canvas_set_color(c, ColorXOR);
    for(int i = 0; i < 2 + (int)(f->fire * 5); i++) {
        const uint32_t t = beat + i * 5, life = 7 + i % 3;
        const int x = (int)(fx_dice(t / life, i + 40) * 62) * 2 + (int)(t % life / 2 % 2) * 2;
        box(c, x, 62 - (int)(rows * dot) - (int)(t % life) * 2 + 6, dot, dot);
    }
    canvas_set_color(c, ColorBlack);
}

static void water(Canvas* c, const Fx* f, uint32_t beat) {
    const uint32_t clock = beat * BEAT;
    int top[ACROSS];
    for(int x = 0; x < ACROSS; x++) top[x] = whole(fx_surface(f, x * CELL + 2, clock) / 2) * 2;
    // Short stripes that drift, a bit like the water in a block game
    canvas_set_color(c, ColorXOR);
    for(int y = 1; y < DOWN; y++)
        for(int x = 0; x < ACROSS; x++)
            if(y * CELL > top[x] + 3 && fx_dice((x + beat / 4 + y * 3) / 2 % 64, y) < 0.16f) canvas_draw_box(c, x * CELL, y * CELL, CELL, 1);
    for(int x = 0; x < ACROSS; x++) {
        const int y = top[x], up = x && top[x - 1] < y ? y - top[x - 1] : 0;
        canvas_set_color(c, ColorWhite);
        box(c, x * CELL, y - 2, CELL, 2);
        canvas_set_color(c, ColorBlack);
        box(c, x * CELL, y, CELL, 2);
        if(up) box(c, x * CELL - 2, y - up, 2, up + 2);
        if(x && top[x - 1] > y) box(c, x * CELL, y, 2, top[x - 1] - y + 2);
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
            const int h = (x == 0 || x == (int)(10 * f->leak[k]) - 1 ? 2 : 4) + 2 * (fx_dice(beat / 5, x + k * 20) > 0.75f), px = 2 + k * 42 + x * CELL;
            canvas_set_color(c, k == 1 ? ColorBlack : ColorWhite);
            box(c, px, 64 - h, CELL, h);
            canvas_set_color(c, ColorBlack);
            box(c, px, 64 - h, CELL, 1);
            if(k == 2 && x % 2) box(c, px, 62, 2, 2);
        }
    }
    canvas_set_color(c, ColorBlack);
}

static void smoke(Canvas* c, const Fx* f, uint32_t beat) {
    memset(cell, 0, sizeof(cell));
    for(int n = 0; n < 4 + (int)(f->smoke * 6); n++) {
        float x, y, r;
        const float left = fx_puff(f, n, beat * BEAT, &x, &y, &r);
        int size = 2 + (int)(r * 0.22f);
        if(left < 0.25f) size = left < 0.12f ? 1 : 2; // the old ones shrink away
        const int cx = (int)(x / CELL) - size / 2, cy = whole(y / CELL) - size / 2;
        for(int j = 0; j < size; j++)
            for(int i = 0; i < size; i++) {
                const bool corner = (!i || i == size - 1) && (!j || j == size - 1);
                if(!corner || size < 4) put(cx + i, cy + j, CellSolid);
            }
    }
    cloud(c, !f->steam);
}

// How deep a spot is inside of the cloud of an explosion, or below 0 if it's outside
static float inside(float x, float y, float cx, float cy, float size, float k) {
    float best = -99;
    for(int i = 0; i < 9; i++) {
        const float a = i * 0.785f + fx_dice(i, 21) * 0.6f, far = i == 8 ? 0 : size * k * (0.75f + 0.55f * fx_dice(i, 22));
        const float r = size * (i == 8 ? 0.95f : 0.45f + 0.35f * fx_dice(i, 23)) * k;
        float dx = x - cx - far * fx_wave(a + 1.5708f), dy = y - cy - far * 0.75f * fx_wave(a);
        if(dx < 0) dx = -dx;
        if(dy < 0) dy = -dy;
        // Close enough to the real distance
        const float deep = r - (dx > dy ? dx + dy * 0.4f : dy + dx * 0.4f);
        if(deep > best) best = deep;
    }
    return best;
}

static void blast(Canvas* c, uint32_t t, bool big) {
    t = t / 80 * 80;
    const float cx = 64, cy = big ? 32 : 42, size = big ? 30 : 13;
    const uint32_t end = big ? BOOM_MS - 200 : POP_MS - 100;
    const float at = t / (float)end, k = at > 0.3f ? 1 : 0.25f + 0.75f * at / 0.3f;
    if(at < 1) {
        memset(cell, 0, sizeof(cell));
        const float gone = at < 0.45f ? 0 : (at - 0.45f) / 0.55f; // then it falls apart, block by block
        for(int y = 0; y < DOWN; y++)
            for(int x = 0; x < ACROSS; x++) {
                const float deep = inside(x * CELL + 2, y * CELL + 2, cx, cy, size, k);
                if(deep < 0 || fx_dice(y * 40 + x, 5) < gone) continue;
                const int ring = (int)(deep / (big ? 4.5f : 3.2f));
                // Rings that move outward while it's hot, and only smoke after that
                put(x, y, at > 0.45f ? CellMesh : ring == 0 ? CellSolid : (ring + (int)(t / 160)) % 3 ? CellWhite : CellMesh);
            }
        show(c, at > 0.45f ? ColorXOR : ColorBlack);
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
