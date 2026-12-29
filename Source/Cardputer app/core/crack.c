// The screen cracks when the car gets hurt: one web of cracks for every hard hit, and more of them the more
// damage the car has. A reset makes it like new.
#include "pc.h"
#include <string.h>

#define GROW_MS 260 // how long a crack takes to spread
#define SAME_MS 450 // hits this close together are the same crash
#define STEP 8.0f // dots between two bends
#define BENDS 10

// Always the same number for the same question, so a crack stays put while it grows. 0 to 1.
static float dice(uint32_t seed, uint32_t n) {
    uint32_t h = (seed + 1) * 2654435761u ^ (n + 1) * 2246822519u;
    h ^= h >> 15;
    h *= 3266489917u;
    h ^= h >> 13;
    return (h & 0xFFFF) / 65536.0f;
}

static float wave(float a) {
    while(a < 0) a += 6.2832f;
    while(a >= 6.2832f) a -= 6.2832f;
    return pc_sine(a);
}

// How much of the glass this much damage breaks, in hundredths of a crack
static int32_t wanted(int32_t damage) {
    static const struct {
        int32_t damage, cracks;
    } at[] = {{0, 0}, {200, 0}, {600, 18}, {3000, 55}, {10000, 130}, {25000, 220}, {60000, 340}, {120000, 460}};
    const int n = sizeof(at) / sizeof(at[0]);
    for(int i = 1; i < n; i++)
        if(damage < at[i].damage)
            return at[i - 1].cracks + (at[i].cracks - at[i - 1].cracks) * (damage - at[i - 1].damage) / (at[i].damage - at[i - 1].damage);
    return at[n - 1].cracks;
}

static int32_t total(const Glass* g) {
    int32_t n = 0;
    for(int i = 0; i < g->count; i++) n += g->crack[i].size;
    return n;
}

static float shown(const Crack* k, uint32_t clock) {
    uint32_t age = clock - k->when;
    if(age >= GROW_MS) return k->size / 100.0f;
    return (k->from + (float)(k->size - k->from) * age / GROW_MS) / 100;
}

static void grow(Drive* d, Crack* k, int32_t size) {
    if(size > 100) size = 100;
    if(size <= k->size) return;
    k->from = (uint8_t)(shown(k, d->clock) * 100);
    k->size = size;
    k->when = d->clock;
    d->glass.changed = true;
}

static void add(Drive* d, int32_t size) {
    Glass* g = &d->glass;
    if(size < 10) size = 10;
    if(g->count == CRACKS) { // no room for more, so the smallest one gets bigger
        Crack* least = &g->crack[0];
        for(int i = 1; i < CRACKS; i++)
            if(g->crack[i].size < least->size) least = &g->crack[i];
        grow(d, least, least->size + size / 2);
        return;
    }
    Crack* k = &g->crack[g->count];
    k->seed = ++g->made * 7919u + d->count * 31u + d->clock;
    // Somewhere the glass is still whole: the best out of a few places
    int32_t best = -1;
    for(int t = 0; t < 5; t++) {
        int32_t x = 6 + (int32_t)(dice(k->seed, 900 + t) * 116), y = 5 + (int32_t)(dice(k->seed, 950 + t) * 54), near = 99999;
        for(int i = 0; i < g->count; i++) {
            int32_t dx = x - g->crack[i].x, dy = (y - g->crack[i].y) * 2, far = dx * dx + dy * dy;
            if(far < near) near = far;
        }
        if(near <= best) continue;
        best = near;
        k->x = x;
        k->y = y;
    }
    g->count++;
    k->size = k->from = 0;
    grow(d, k, size);
}

static void heal(Glass* g) {
    if(g->count) g->changed = true;
    g->count = 0;
}

// "w,damage,life" from the PC. The second number changes with every reset and every other car.
void crack_line(Pc* p, const char* s) {
    Drive* d = &p->drive;
    Glass* g = &d->glass;
    int32_t damage, life;
    if(!pc_read_int(&s, &damage) || *s++ != ',' || !pc_read_int(&s, &life) || *s || damage < 0) return;
    // Being repaired without a reset counts too
    if(g->known && life != g->life) fx_clear(&d->fx);
    if(!g->known || life != g->life || damage < g->damage * 9 / 10) heal(g);
    g->known = true;
    g->life = life;
    g->damage = damage;
    for(int i = 0; i < CRACKS; i++) {
        int32_t more = wanted(damage) * CRACK_SHARE / 100 - total(g);
        if(more < 12) break;
        Crack* last = g->count ? &g->crack[g->count - 1] : NULL;
        if(last && d->clock - last->when < SAME_MS && last->size + more <= 95)
            grow(d, last, last->size + more);
        else
            add(d, more > 85 ? 85 : more);
    }
}

// A crash, in 1/100 g
void crack_hit(Pc* p, int32_t force) {
    Drive* d = &p->drive;
    Glass* g = &d->glass;
    // Without the damage nobody would say when it's over
    if(!g->known || force < 200) return;
    int32_t size = force * 100 / (force + 1400); // 5 g is a quarter, 14 g is half, and 60 g nearly all of it
    Crack* last = g->count ? &g->crack[g->count - 1] : NULL;
    if(last && d->clock - last->when < SAME_MS) {
        grow(d, last, size);
        return;
    }
    // Landing hard over and over shouldn't break the screen if the car is fine
    if(total(g) + size > wanted(g->damage) * CRACK_SHARE / 100 + 60) return;
    add(d, size);
}

void crack_walk(const Glass* g, uint32_t clock, CrackLine line, void* to) {
    for(int i = 0; i < g->count; i++) {
        const Crack* k = &g->crack[i];
        const float size = shown(k, clock), reach = 5 + 66 * size;
        const int rays = CRACK_RAYS + k->seed % 3;
        const int seen = 3 + (int)(size * 1.5f * (rays - 3));
        const float turn = dice(k->seed, 0) * 6.2832f;
        float at[9][BENDS + 1][2];
        uint8_t bends[9];
        for(int r = 0; r < rays; r++) {
            bends[r] = 0;
            at[r][0][0] = k->x;
            at[r][0][1] = k->y;
            if(r * (rays % 5 ? 5 : 3) % rays >= seen) continue; // the smaller ones have fewer
            const float way = turn + 6.2832f * (r + 0.5f * dice(k->seed, 10 + r)) / rays;
            const float far = reach * (0.5f + 0.5f * dice(k->seed, 20 + r));
            float x = k->x, y = k->y, gone = 0;
            for(int b = 0; b < BENDS && gone < far; b++) {
                uint32_t n = 100 + r * 40 + b;
                float a = way + (dice(k->seed, n) - 0.5f) * (b ? 0.6f : 0.15f), step = far - gone < STEP ? far - gone : STEP;
                float nx = x + step * wave(a + 1.5708f), ny = y + step * wave(a);
                line(to, x, y, nx, ny, size * (1 - gone / far));
                // Some split in two, at a sharp angle like glass does
                if(b && size > 0.2f && dice(k->seed, n + 500) < CRACK_SPLIT) {
                    float side = a + (dice(k->seed, n + 1000) < 0.5f ? -0.6f : 0.6f), long_ = (far - gone) * 0.45f;
                    float mx = nx + long_ / 2 * wave(side + 1.5708f), my = ny + long_ / 2 * wave(side);
                    side += (dice(k->seed, n + 1500) - 0.5f) * 0.4f;
                    line(to, nx, ny, mx, my, size * 0.3f);
                    line(to, mx, my, mx + long_ / 2 * wave(side + 1.5708f), my + long_ / 2 * wave(side), 0);
                }
                x = nx;
                y = ny;
                gone += STEP;
                bends[r] = b + 1;
                at[r][b + 1][0] = x;
                at[r][b + 1][1] = y;
            }
        }
        // The rings of the web, from one long crack to the next
        static const uint8_t rings[] = {1, 2, 3, 5};
        for(int n = 0; n < CRACK_RINGS; n++) {
            if(size < 0.22f + n * 0.17f) break;
            for(int r = 0; r < rays; r++) {
                int o = (r + 1) % rays, b = rings[n];
                if(bends[r] <= b || bends[o] <= b || dice(k->seed, 2000 + n * 10 + r) > 0.8f - n * 0.12f) continue;
                line(to, at[r][b][0], at[r][b][1], at[o][b][0], at[o][b][1], size * (0.5f - n * 0.12f));
            }
        }
    }
}

// ---------- for a screen with only black ----------

static void dot(uint8_t* dots, int x, int y) {
    // Two by two, to match the other effects
    if(x >= 0 && y >= 0 && x < 128 && y < 64)
        for(int i = 0; i < 2; i++) dots[(y / 2 * 2 + i) * 16 + x / 8] |= 3 << x % 8 / 2 * 2;
}

static void dot_line(void* to, float x1, float y1, float x2, float y2, float deep) {
    (void)deep; // everything is just as wide
    float dx = x2 - x1, dy = y2 - y1, ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy;
    int n = 1 + (int)(ax > ay ? ax : ay);
    for(int i = 0; i <= n; i++) {
        float x = x1 + dx * i / n, y = y1 + dy * i / n;
        int px = (int)(x + 100.5f) - 100, py = (int)(y + 100.5f) - 100;
        dot(to, px, py);
    }
}

void crack_tick(Pc* p) {
    Drive* d = &p->drive;
    Glass* g = &d->glass;
    if(d->state == DriveClosed) heal(g);
    bool growing = false;
    for(int i = 0; i < g->count; i++)
        if(d->clock - g->crack[i].when < GROW_MS + 60) growing = true;
    if(!g->changed && !(growing && d->clock - g->drawn >= 35)) return;
    g->changed = false;
    g->drawn = d->clock;
    g->version++;
#ifndef PC_COLOR
    memset(g->dots, 0, sizeof(g->dots));
    crack_walk(g, d->clock, dot_line, g->dots);
#endif
}

#ifndef PC_COLOR
void crack_draw(Canvas* c, const Pc* p) {
    const Glass* g = &p->drive.glass;
    if(!g->count || !p->set[SetCracks]) return;
    canvas_set_color(c, ColorXOR); // so it can be seen on the black parts too
    for(int i = 0; i < 1024; i++)
        if(g->dots[i])
            for(int b = 0; b < 8; b++)
                if(g->dots[i] >> b & 1) canvas_draw_dot(c, i % 16 * 8 + b, i / 16);
    canvas_set_color(c, ColorBlack);
}
#endif
