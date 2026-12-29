// Fire, explosions and water on the color screen. See fx.c for when they show up.
#include "gui/canvas.h"
#include "color.h"
#include "pc.h"
#include <math.h>
#include <string.h>

#define W 240
#define H 120
#define S 1.875f

void px_mix(int x, int y, uint16_t rgb, int a);

// ---------- fire ----------
// Smooth noise that streams up, cut off higher where there's a tongue of flame. Worked out for every other dot.
#define FW 121
#define FH 61
static uint8_t heat[FH][FW];
static uint8_t rough[64][64];

static float noise(float x, float y) {
    const int i = (int)floorf(x), j = (int)floorf(y);
    float u = x - i, v = y - j;
    u *= u * (3 - 2 * u);
    v *= v * (3 - 2 * v);
    const uint8_t *a = rough[j & 63], *b = rough[(j + 1) & 63];
    const float top = a[i & 63] + (a[(i + 1) & 63] - a[i & 63]) * u, low = b[i & 63] + (b[(i + 1) & 63] - b[i & 63]) * u;
    return (top + (low - top) * v) / 255;
}

static uint16_t flame(int v) {
    static const uint8_t at[6][3] = {{120, 14, 4}, {206, 40, 6}, {248, 98, 10}, {255, 148, 20}, {255, 182, 38}, {255, 214, 92}};
    const int i = v / 52 > 4 ? 4 : v / 52, k = v - i * 52 > 52 ? 52 : v - i * 52;
#define PART(n) (at[i][n] + (at[i + 1][n] - at[i][n]) * k / 52)
    return RGB(PART(0), PART(1), PART(2));
}

static void fire_draw(const Fx* f, uint32_t clock) {
    static bool ready;
    static uint16_t colors[256];
    if(!ready) {
        for(int y = 0; y < 64; y++)
            for(int x = 0; x < 64; x++) rough[y][x] = (uint8_t)(fx_dice(y, x) * 255);
        for(int i = 0; i < 256; i++) colors[i] = flame(i);
        ready = true;
    }
    const float t = (clock % 1000000) / 1000.0f, tall = 7 + 50 * f->fire;
    for(int x = 0; x < FW; x++) {
        const float reach = tall * (0.45f + 0.95f * noise(x * 0.11f + 5, t * 1.5f) * (0.6f + 0.8f * noise(x * 0.045f, t * 0.8f + 20)));
        for(int y = 0; y < FH; y++) {
            const float high = FH - 1 - y, up = high / reach;
            if(up > 1.5f) {
                heat[y][x] = 0;
                continue;
            }
            const float side = x + up * 3.5f * sinf(high * 0.16f - t * 6 + x * 0.05f);
            const float n = 0.62f * noise(side * 0.15f, high * 0.075f - t * 3.4f) + 0.38f * noise(side * 0.33f + 9, high * 0.17f - t * 5.6f);
            const float v = (1.12f - up) * 0.95f + (n - 0.5f) * 1.5f * (0.35f + up);
            heat[y][x] = v <= 0 ? 0 : v >= 1 ? 255 : (uint8_t)(v * 255);
        }
    }
    for(int y = 0; y < H; y++)
        for(int x = 0; x < W; x++) {
            const uint8_t *a = &heat[y / 2][x / 2], *b = y & 1 ? a + FW : a;
            const int hot = x & 1 ? (a[0] + a[1] + b[0] + b[1]) / 4 : (a[0] + b[0]) / 2;
            if(hot < 40) continue;
            const int k = (hot - 40) / 2; // a quick edge, but see-through enough to read what's behind it
            px_mix(x, y, colors[hot], k > 21 ? 21 : k);
        }
}

// ---------- water ----------

static void water_draw(const Fx* f, uint32_t clock) {
    for(int x = 0; x < W; x++) {
        const float top = fx_surface(f, x / S, clock) * S;
        for(int y = (int)floorf(top); y < H; y++) {
            if(y < 0) y = 0;
            const float deep = y - top;
            if(deep < 0) {
                px_mix(x, y, RGB(205, 242, 255), (int)((1 + deep) * 26)); // so the edge is smooth
            } else if(deep < 2) {
                px_mix(x, y, RGB(205, 242, 255), 26 - (int)(deep * 5));
            } else {
                const float k = deep > 130 ? 1 : deep / 130;
                const int light = (x + y / 2 + (int)(clock / 45)) % 74 < 9 ? 22 : 0; // sunlight from above
                px_mix(x, y, RGB((int)(34 - 24 * k) + light, (int)(150 - 90 * k) + light, (int)(232 - 92 * k)), 12 + (int)(7 * k));
            }
        }
    }
    for(int i = 0; i < 6 + (int)(f->water * 12); i++) {
        float x, y, r;
        if(!fx_bubble(f, i, clock, &x, &y, &r)) continue;
        x *= S, y *= S, r = r * S * 0.85f + 0.6f;
        for(int j = (int)(y - r - 1); j <= y + r + 1; j++)
            for(int k = (int)(x - r - 1); k <= x + r + 1; k++) {
                if(j < 0 || j >= H) continue;
                const float dx = k + 0.5f - x, dy = j + 0.5f - y, far = sqrtf(dx * dx + dy * dy), edge = 1.2f - fabsf(far - r);
                if(edge > 0) px_mix(k, j, RGB(214, 244, 255), (int)((edge > 1 ? 1 : edge) * 24));
                else if(far < r) px_mix(k, j, RGB(150, 215, 255), 5);
                const float gx = dx + r * 0.4f, gy = dy + r * 0.4f; // the shiny spot
                if(gx * gx + gy * gy < r * r * 0.07f) px_mix(k, j, RGB(255, 255, 255), 26);
            }
    }
}

// ---------- explosions ----------

// A soft ball. Hard is how sharp its edge is.
static void ball(float x, float y, float r, uint16_t rgb, float a, float hard) {
    if(r < 1 || a <= 0.03f) return;
    int top = (int)(y - r), low = (int)(y + r + 1), left = (int)(x - r), right = (int)(x + r + 1);
    if(top < 0) top = 0;
    if(left < 0) left = 0;
    if(low > H - 1) low = H - 1;
    if(right > W - 1) right = W - 1;
    const float per = 1 / (r * r);
    for(int j = top; j <= low; j++)
        for(int i = left; i <= right; i++) {
            const float dx = i + 0.5f - x, dy = j + 0.5f - y, k = (1 - (dx * dx + dy * dy) * per) * hard;
            if(k > 0) px_mix(i, j, rgb, (int)((k > 1 ? 1 : k) * a * 32));
        }
}

static void blast(uint32_t t, bool big) {
    const float cx = 120, cy = big ? 62 : 80, size = big ? 56 : 20, s = t / 1000.0f;
    const uint32_t end = big ? BOOM_MS : POP_MS;
    const float at = t / (float)end, k = at < 0.3f ? 1 - (1 - at / 0.3f) * (1 - at / 0.3f) : 1;
    static const struct {
        uint16_t rgb;
        float size, until; // how big, and when it's burned up
    } layer[] = {{RGB(44, 38, 40), 1.12f, 1}, {RGB(206, 48, 12), 0.98f, 0.66f}, {RGB(255, 132, 22), 0.78f, 0.52f}, {RGB(255, 222, 96), 0.54f, 0.4f}, {RGB(255, 253, 228), 0.32f, 0.28f}};
    for(int n = 0; n < 5; n++) {
        const float gone = at / layer[n].until;
        if(gone >= 1) continue;
        const float a = gone < 0.5f ? 1 : (1 - gone) * 2;
        for(int i = 0; i < 8; i++) {
            const float w = i * 0.898f + fx_dice(i, 21) * 0.7f, far = i == 7 ? 0 : size * k * (0.62f + 0.45f * fx_dice(i, 22));
            const float r = size * layer[n].size * (i == 7 ? 0.95f : 0.5f + 0.32f * fx_dice(i, 23)) * k * (n ? 1 - 0.3f * gone : 1 + 0.25f * at);
            ball(cx + far * cosf(w), cy + far * 0.72f * sinf(w) - at * at * size * 0.7f, r, layer[n].rgb, a * (n ? 1 : 0.8f), n ? 2.2f : 1.5f);
        }
    }
    // Glowing pieces with a tail
    const int pieces = big ? 26 : 14;
    for(int i = 0; i < pieces; i++) {
        const float w = i * 6.2832f / pieces + fx_dice(i, 31), v = (big ? 105 : 62) + 110 * fx_dice(i, 32), cold = s * (0.8f + 0.7f * fx_dice(i, 33));
        if(cold >= 1) continue;
        for(int n = 0; n < 4; n++) {
            const float q = s - n * 0.022f;
            if(q <= 0) break;
            ball(cx + v * q * cosf(w), cy + v * q * sinf(w) - 25 * q + 125 * q * q, (big ? 3.4f : 2.5f) - n * 0.5f, cold < 0.45f ? RGB(255, 226, 120) : RGB(255, 128, 30), (1 - cold) * (1 - n * 0.22f), 2.5f);
        }
    }
    if(big && t < 190) { // one flash
        const int a = (int)((1 - t / 190.0f) * 30);
        for(int y = 0; y < H; y++)
            for(int x = 0; x < W; x++) px_mix(x, y, RGB(255, 246, 214), a);
    }
}

// ---------- smoke and leaks ----------

static void smoke_draw(const Fx* f, uint32_t clock) {
    const int count = 6 + (int)(f->smoke * 9);
    for(int n = 0; n < count; n++) {
        float x, y, r;
        const float left = fx_puff(f, n, clock, &x, &y, &r), k = left > 0.85f ? (1 - left) / 0.15f : left / 0.85f;
        const uint16_t rgb = f->steam ? RGB(222, 232, 238) : n % 3 ? RGB(104, 104, 112) : RGB(142, 142, 150);
        ball(x * S, y * S, r * S * 1.35f, rgb, k * (f->steam ? 0.42f : 0.55f), 1.3f);
    }
}

static void leak_draw(const Fx* f, uint32_t clock) {
    // Coolant is green, oil is brown and gas is yellow
    static const uint16_t body[LEAKS] = {RGB(44, 206, 112), RGB(74, 44, 18), RGB(226, 182, 52)}, edge[LEAKS] = {RGB(16, 120, 66), RGB(150, 98, 44), RGB(150, 104, 14)};
    for(int k = 0; k < LEAKS; k++) {
        if(f->leak[k] <= 0) continue;
        // It collects at the bottom
        const int left = (int)((k * 42 + 2) * S), wide = (int)(39 * S * f->leak[k]);
        for(int x = 0; x < wide; x++) {
            const float in = x < wide / 2 ? x / 9.0f : (wide - 1 - x) / 9.0f, bend = in > 1 ? 1 : 1 - (1 - in) * (1 - in);
            const float h = f->leak[k] * bend * (7.5f + 1.3f * fx_wave(x * 0.13f + clock * 0.0021f + k * 2));
            for(int y = H - 1; y > H - 2 - h; y--) {
                const float at = y - (H - h);
                px_mix(left + x, y, at < 1.6f ? edge[k] : body[k], at < 0 ? (int)((1 + at) * 26) : 27);
            }
        }
        for(int n = 0; n < 4; n++) {
            float x, y, r, trail;
            if(!fx_drop(f, k, n, clock, &x, &y, &r, &trail)) continue;
            x *= S, y *= S, r *= S, trail *= S;
            for(int j = (int)(y - trail) < 0 ? 0 : (int)(y - trail); j < y && j < H; j++) {
                const float at = 1 - (y - j) / trail, half = r * (0.25f + 0.45f * at * at);
                for(int i = (int)(x - half - 1); i <= x + half + 1; i++) {
                    const float a = half + 0.5f - fabsf(i + 0.5f - x);
                    if(a > 0) px_mix(i, j, body[k], (int)((a > 1 ? 1 : a) * (6 + 20 * at)));
                }
            }
            for(int j = (int)(y - r * 1.5f - 1); j <= y + r + 1; j++)
                for(int i = (int)(x - r - 1); i <= x + r + 1; i++) {
                    const float dx = i + 0.5f - x, dy = (j + 0.5f - y) * (j < y ? 0.68f : 1), a = r + 0.5f - sqrtf(dx * dx + dy * dy);
                    if(a <= 0) continue;
                    px_mix(i, j, a < 1.6f ? edge[k] : body[k], (int)((a > 1 ? 1 : a) * 30));
                    const float gx = dx + r * 0.35f, gy = dy + r * 0.3f;
                    if(gx * gx + gy * gy < r * r * 0.09f) px_mix(i, j, RGB(255, 255, 255), 22);
                }
        }
    }
}

void fx_draw(Canvas* c, const Pc* p) {
    (void)c;
    const Fx* f = &p->drive.fx;
    const uint32_t clock = p->drive.clock;
    if(p->set[SetSmoke]) {
        leak_draw(f, clock);
        if(f->smoke > 0) smoke_draw(f, clock);
    }
    if(p->set[SetWater] && f->water > 0) water_draw(f, clock);
    if(!p->set[SetFire]) return;
    if(f->fire > 0) fire_draw(f, clock);
    if(f->boom) blast(clock - f->boom_at, true);
    if(f->pop) blast(clock - f->pop_at, false);
}
