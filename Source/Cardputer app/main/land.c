#include "land.h"
#include "gui/canvas.h"
#include "color.h"
#include <math.h>
#include <string.h>

#define SIDE 43 // points on a side, 24 meters apart
#define STEP 24
#define FINE 3 // painted dots for each of those
#define TEX ((SIDE - 1) * FINE)
#define S 1.875f
#ifdef TEST_CLIMATE
int force_climate;
#define FORCE force_climate ? force_climate :
#else
#define FORCE
#endif

typedef struct {
    uint8_t id, parts, climate;
    uint32_t got;
    int32_t gx, gy, base, step; // base in 1/10 meters and step in 1/100
    uint8_t high[SIDE][SIDE], what[SIDE][SIDE];
} Land;

static Land lands[2];
static uint8_t now_at;
static uint16_t tex[TEX * TEX]; // what the ground looks like from above
static uint8_t tall[TEX * TEX], woods[TEX * TEX]; // for the lines and the trees
static uint8_t grain[64 * 64];
static int painted = -1; // which land and style is in there
uint8_t map_style = 1;

typedef struct {
    uint16_t low, high, steep; // open ground
    uint16_t wood, shallow, deep;
    float shade; // how strong the hills look
    uint8_t grain; // how rough it looks, 0 to 31
    uint8_t lines; // meters between the lines of the same height, or 0
    uint16_t line;
    uint16_t tree; // little trees, or 0
    uint8_t grid; // a square grid: 0 none, 1 thin
    MapLook look;
} Style;

static const Style styles[MAP_STYLES] = {
    // Follows the color theme, see paint()
    {0, 0, 0, 0, 0, 0, 0.55f, 0, 0, 0, 0, 0, {"Theme", {0, 0, 0}, 0, 0, 0, 0, 0, 0, 12}},
    {RGB(92, 112, 58), RGB(140, 138, 88), RGB(128, 118, 100), RGB(42, 68, 36), RGB(52, 110, 118), RGB(16, 48, 80), 1.0f, 13, 0, 0, RGB(34, 58, 28), 0,
     {"Satellite", {RGB(156, 150, 136), RGB(122, 122, 124), RGB(98, 99, 104)}, RGB(66, 66, 58), RGB(70, 170, 255), RGB(255, 255, 255), RGB(255, 255, 255), RGB(30, 110, 235), RGB(240, 210, 110), 10}},
    {RGB(248, 243, 232), RGB(240, 234, 220), RGB(228, 221, 208), RGB(198, 226, 184), RGB(158, 212, 244), RGB(128, 190, 236), 0.35f, 0, 0, 0, 0, 0,
     {"Daylight", {RGB(255, 255, 255), RGB(255, 255, 255), RGB(255, 216, 110)}, RGB(205, 198, 186), RGB(0, 122, 255), RGB(255, 255, 255), RGB(0, 122, 255), RGB(255, 255, 255), 0, 13}},
    {RGB(233, 236, 238), RGB(226, 230, 231), RGB(212, 216, 218), RGB(186, 224, 196), RGB(150, 214, 230), RGB(126, 200, 222), 0.3f, 0, 0, 0, 0, 0,
     {"Streets", {RGB(255, 255, 255), RGB(178, 190, 204), RGB(130, 148, 170)}, RGB(196, 202, 210), RGB(66, 100, 245), RGB(20, 50, 170), RGB(66, 133, 244), RGB(255, 255, 255), 0, 11}},
    {RGB(62, 66, 62), RGB(84, 88, 82), RGB(50, 52, 50), RGB(48, 60, 46), RGB(66, 88, 104), RGB(46, 66, 82), 0.75f, 4, 0, 0, 0, 0,
     {"Crime City", {RGB(170, 172, 170), RGB(205, 207, 205), RGB(240, 241, 238)}, RGB(18, 19, 18), RGB(172, 90, 235), RGB(44, 16, 66), RGB(255, 255, 255), RGB(24, 24, 24), 0, 13}},
    {RGB(244, 236, 214), RGB(236, 222, 190), RGB(224, 206, 172), RGB(200, 220, 170), RGB(170, 210, 232), RGB(130, 182, 220), 0.4f, 0, 10, RGB(178, 120, 70), RGB(110, 150, 86), 0,
     {"Hiking", {RGB(120, 96, 78), RGB(255, 255, 255), RGB(238, 120, 80)}, RGB(90, 70, 58), RGB(215, 35, 110), RGB(255, 255, 255), RGB(200, 30, 50), RGB(255, 255, 255), 0, 9}},
    {RGB(22, 8, 44), RGB(66, 18, 92), RGB(38, 10, 66), RGB(12, 40, 62), RGB(12, 60, 110), RGB(8, 24, 72), 0.9f, 0, 12, RGB(190, 40, 170), 0, 1,
     {"Neon", {RGB(40, 150, 200), RGB(50, 220, 240), RGB(255, 80, 200)}, RGB(14, 6, 34), RGB(255, 240, 90), RGB(140, 90, 0), RGB(255, 240, 90), RGB(255, 60, 190), 0, 12}},
    {RGB(3, 18, 8), RGB(10, 52, 22), RGB(6, 32, 14), RGB(5, 38, 14), RGB(2, 10, 14), RGB(0, 5, 9), 0.6f, 0, 15, RGB(22, 96, 44), 0, 1,
     {"Radar", {RGB(28, 130, 58), RGB(46, 180, 84), RGB(90, 240, 130)}, RGB(2, 14, 6), RGB(240, 255, 120), RGB(90, 100, 10), RGB(170, 255, 190), RGB(40, 170, 80), 0, 9}},
    {RGB(222, 192, 140), RGB(202, 164, 110), RGB(176, 136, 86), RGB(180, 164, 100), RGB(150, 164, 138), RGB(116, 138, 122), 0.8f, 9, 20, RGB(140, 96, 54), RGB(92, 90, 48), 0,
     {"Treasure", {RGB(120, 78, 42), RGB(104, 64, 34), RGB(84, 48, 26)}, RGB(206, 172, 118), RGB(190, 30, 30), RGB(236, 210, 164), RGB(150, 24, 24), RGB(240, 218, 176), 0, 6}},
    {RGB(16, 58, 128), RGB(26, 78, 156), RGB(20, 66, 140), RGB(18, 74, 134), RGB(10, 40, 98), RGB(8, 32, 84), 0.35f, 0, 10, RGB(74, 126, 200), 0, 1,
     {"Blueprint", {RGB(140, 180, 235), RGB(190, 215, 250), RGB(255, 255, 255)}, RGB(14, 50, 114), RGB(255, 214, 70), RGB(96, 76, 0), RGB(255, 255, 255), RGB(255, 214, 70), 0, 9}},
};

const char* map_style_name(int style) {
    return styles[style].look.name;
}

static Style style_now;

const MapLook* map_look(void) {
    return &style_now.look;
}

bool land_known(void) {
    return lands[now_at].id;
}

static uint16_t blend(uint16_t a, uint16_t b, float t) {
    int k = t <= 0 ? 0 : t >= 1 ? 32 : (int)(t * 32);
    uint32_t x = (a | (uint32_t)a << 16) & 0x07E0F81F, y = (b | (uint32_t)b << 16) & 0x07E0F81F;
    x = (x + ((y - x) * k >> 5)) & 0x07E0F81F;
    return x | x >> 16;
}

static uint32_t mess(uint32_t x, uint32_t y) { // the same numbers for the same place every time
    uint32_t h = x * 374761393u + y * 668265263u;
    h = (h ^ h >> 13) * 1274126177u;
    return h ^ h >> 16;
}

static void style_pick(void) {
    style_now = styles[map_style < MAP_STYLES ? map_style : 0];
    Style* s = &style_now;
    if(!map_style) { // made from the theme's colors
        s->low = blend(theme.back, theme.dim, 0.35f);
        s->high = blend(theme.back, theme.dim, 1);
        s->steep = blend(theme.back, theme.dim, 0.6f);
        s->wood = blend(s->low, RGB(30, 110, 80), 0.35f);
        s->shallow = blend(theme.back, RGB(40, 110, 170), 0.6f);
        s->deep = blend(theme.back, RGB(20, 70, 130), 0.5f);
        s->look.road[0] = color_fade(theme.grey, 0.7f);
        s->look.road[1] = theme.grey;
        s->look.road[2] = theme.ink;
        s->look.edge = theme.back;
        s->look.route = theme.accent;
        s->look.route_edge = theme.ink;
        s->look.car = theme.accent;
        s->look.car_ring = theme.ink;
    }
    const uint8_t climate = FORCE lands[now_at].id ? lands[now_at].climate : 0;
    if(map_style == 1) { // from the sky, every part of the world looks different
        static const uint16_t open[5][4] = {
            {RGB(196, 140, 96), RGB(214, 164, 118), RGB(164, 104, 70), RGB(118, 116, 72)}, // desert
            {RGB(86, 120, 52), RGB(120, 142, 66), RGB(122, 112, 86), RGB(30, 74, 34)}, // tropical
            {RGB(150, 146, 86), RGB(182, 168, 112), RGB(160, 146, 118), RGB(70, 88, 44)}, // dry and warm
            {RGB(126, 128, 118), RGB(146, 146, 136), RGB(118, 118, 114), RGB(62, 84, 52)}, // concrete
            {RGB(222, 228, 234), RGB(240, 244, 248), RGB(156, 158, 162), RGB(66, 88, 78)}, // snow
        };
        if(climate >= 1 && climate <= 5) {
            const uint16_t* o = open[climate - 1];
            s->low = o[0];
            s->high = o[1];
            s->steep = o[2];
            s->wood = o[3];
            s->tree = color_fade(o[3], 0.8f);
        }
        if(climate == 2) s->shallow = RGB(64, 172, 176);
    }
}

// How much each of the three nearest points counts, for smooth hills without any corners
static void weights(float t, float w[3]) {
    w[0] = 0.5f * (1 - t) * (1 - t);
    w[2] = 0.5f * t * t;
    w[1] = 1 - w[0] - w[2];
}

static int beside(int k, int by) {
    k += by;
    return k < 0 ? 0 : k > SIDE - 1 ? SIDE - 1 : k;
}

static void paint(void) {
    static float line[3][TEX + 2]; // three rows of heights
    const Land* l = &lands[now_at];
    const Style* s = &style_now;
    if(!l->id) {
        for(int i = 0; i < TEX * TEX; i++) tex[i] = s->low;
        memset(tall, 0, sizeof(tall));
        memset(woods, 0, sizeof(woods));
        return;
    }
    int most = 0;
    for(int y = 0; y < SIDE; y++)
        for(int x = 0; x < SIDE; x++)
            if(l->high[y][x] > most) most = l->high[y][x];
    const float up = l->step / 100.0f; // meters
    static float wx[TEX + 2][3], wets[2][TEX + 2], greens[2][TEX + 2];
    static uint8_t at[TEX + 2];
    for(int i = 0; i < TEX + 2; i++) {
        float p = (i - 0.5f) / FINE;
        int k = (int)floorf(p + 0.5f);
        weights(p + 0.5f - k, wx[i]);
        at[i] = k < 0 ? 0 : k > SIDE - 1 ? SIDE - 1 : k;
    }
    for(int j = 0; j < TEX + 2; j++) {
        float* to = line[j % 3];
        const uint8_t* r[3] = {l->high[beside(at[j], -1)], l->high[at[j]], l->high[beside(at[j], 1)]};
        const uint8_t* c[3] = {l->what[beside(at[j], -1)], l->what[at[j]], l->what[beside(at[j], 1)]};
        float *next_wet = wets[j & 1], *next_green = greens[j & 1];
        const float *wet = wets[!(j & 1)], *green = greens[!(j & 1)]; // the row that's painted now
        for(int i = 0; i < TEX + 2; i++) {
            const int k[3] = {beside(at[i], -1), at[i], beside(at[i], 1)};
            float h = 0, a = 0, g = 0;
            for(int y = 0; y < 3; y++)
                for(int x = 0; x < 3; x++) {
                    float w = wx[j][y] * wx[i][x];
                    uint8_t t = c[y][k[x]];
                    h += w * r[y][k[x]];
                    if(t == 3) a += w;
                    if(t == 1) g += w * 0.55f;
                    if(t == 2) g += w;
                }
            to[i] = h;
            next_wet[i] = a;
            next_green[i] = g;
        }
        if(j < 2) continue;
        // The row in the middle, now that the ones next to it are known.
        const float *a = line[(j - 2) % 3], *b = line[(j - 1) % 3], *z = line[j % 3];
        for(int i = 1; i <= TEX; i++) {
            const int spot = (j - 2) * TEX + i - 1;
            const float dx = (b[i + 1] - b[i - 1]) * up * FINE / (2 * STEP), dy = (z[i] - a[i]) * up * FINE / (2 * STEP);
            const float level = most ? b[i] / most : 0, slope = sqrtf(dx * dx + dy * dy);
            const float rough = (mess(l->gx * FINE + i, l->gy * FINE + j - 1) & 255) / 255.0f - 0.5f, bits = s->grain ? rough : rough * 0.12f;
            // Light from the upper left, like on every map
            float light = (dx - dy) * 1.6f * s->shade;
            light = light > 0.5f ? 0.5f : light < -0.55f ? -0.55f : light;
            uint16_t col = blend(s->low, s->high, level * (0.4f + up * most / 160.0f) + bits * 0.1f);
            col = blend(col, s->steep, (slope - 0.3f) * 2.2f);
            float wood = green[i] + (s->grain ? rough : rough * 0.4f) * 0.35f;
            col = blend(col, s->wood, (wood - 0.3f) * 3.5f);
            col = color_shade(col, light);
            if(wet[i] > 0.45f) col = blend(s->shallow, s->deep, (wet[i] - 0.5f) * 2.2f);
            else if(wet[i] > 0.3f && s->grain) col = blend(col, RGB(222, 204, 160), 0.6f); // a beach
            tex[spot] = col;
            // In quarters of the space between two lines, so that they can be drawn sharp
            float m = l->base / 10.0f + b[i] * up;
            tall[spot] = s->lines && wet[i] < 0.45f ? (uint8_t)(fmodf(m / s->lines + 1000, 4) * 63.9f) : 0;
            woods[spot] = wet[i] > 0.4f || slope > 0.9f ? 0 : wood <= 0 ? 0 : wood >= 1 ? 255 : (uint8_t)(wood * 255);
        }
    }
}

static int pair_of(char a, int k) {
    return k ? (a - 48) & 7 : (a - 48) >> 3;
}

void land_line(const char* s) {
    int32_t v[8];
    for(int i = 0; i < 8; i++) {
        if(!pc_read_int(&s, &v[i]) || *s != ',') return;
        s++;
    }
    const int half = (SIDE + 1) / 2, row_len = SIDE + half, parts = (SIDE + 1) / 2;
    size_t len = strlen(s);
    int part = v[1], rows = part == parts ? 1 : 2;
    if(v[0] < 1 || v[0] > 99 || part < 1 || part > parts || v[2] != parts || len != (size_t)rows * row_len || v[6] < 1 || v[7] < 0 || v[7] > 9) return;
    for(size_t i = 0; i < len; i++)
        if(s[i] < 48 || s[i] > 111) return;
    const Land* now = &lands[now_at];
    Land* l = &lands[!now_at];
    if(now->id == v[0] && now->gx == v[3] && now->gy == v[4]) return; // have it already
    if(l->id != v[0] || l->gx != v[3] || l->gy != v[4] || l->base != v[5]) {
        memset(l, 0, sizeof(*l));
        l->id = v[0];
        l->gx = v[3];
        l->gy = v[4];
        l->base = v[5];
    }
    l->step = v[6];
    l->climate = v[7];
    for(int r = 0; r < rows; r++, s += row_len) {
        int y = (part - 1) * 2 + r;
        for(int i = 0; i < SIDE; i++) {
            l->high[y][i] = s[i] - 48;
            l->what[y][i] = pair_of(s[SIDE + i / 2], i & 1);
        }
    }
    l->got |= 1u << (part - 1);
    if(l->got == (1u << parts) - 1) {
        now_at = !now_at;
        lands[!now_at].id = 0;
        painted = -1;
    }
}

static void trees(const Land* l, float x, float y, float si, float co, float cx, float cy, float size);

void land_draw(float x, float y, float si, float co, float cx, float cy, float size) {
    static uint16_t back_was, accent_was;
    const Land* l = &lands[now_at];
    int want = map_style * 256 + (l->id ? l->id : 0);
    if(want != painted || back_was != theme.back || accent_was != theme.accent) {
        painted = want;
        back_was = theme.back;
        accent_was = theme.accent;
        style_pick();
        paint();
        if(!grain[1])
            for(int i = 0; i < 64 * 64; i++) grain[i] = ((mess(i & 63, i >> 6) & 31) + (mess((i & 63) >> 1, 99 + (i >> 7)) & 31)) / 2 + 1;
    }
    const Style* s = &style_now;
    // One real dot to the right and down, in painted dots of 8 meters, times 65536
    const float dot = 1 / (S * size), k = 65536.0f / (4.0f * STEP / FINE);
    const float mx = x - (l->id ? l->gx * STEP * 4 : 0), my = y - (l->id ? l->gy * STEP * 4 : 0);
    const float left = (0.5f - (cx + 0.5f) * S) * dot, top = ((cy + 0.5f) * S - 0.5f) * dot;
    const int32_t ax = (int32_t)(co * dot * k), ay = (int32_t)(-si * dot * k), bx = (int32_t)(-si * dot * k), by = (int32_t)(-co * dot * k);
    int32_t rx = (int32_t)((mx + left * co + top * si) * k) - 32768, ry = (int32_t)((my - left * si + top * co) * k) - 32768;
    // The grain goes by the real place, so that it stays put when new land comes in
    const uint32_t ox = (uint32_t)(l->id ? l->gx * FINE * 8 : 0), oy = (uint32_t)(l->id ? l->gy * FINE * 8 : 0);
    const uint16_t line = s->line, grid = s->grid ? blend(s->low, s->look.road[1], 0.22f) : 0;
    static uint8_t above[SCREEN_W];
    for(int j = 0; j < 120; j++, rx += bx, ry += by) {
        int32_t u = rx, v = ry;
        uint16_t* to = &screen[j * SCREEN_W];
        int before = -1;
        for(int i = 0; i < SCREEN_W; i++, u += ax, v += ay) {
            int tx = u >> 16, ty = v >> 16, fx = u >> 11 & 31, fy = v >> 11 & 31;
            uint32_t c;
            if((unsigned)tx < TEX - 1 && (unsigned)ty < TEX - 1) {
                const uint16_t* t = &tex[ty * TEX + tx];
                uint32_t p = (t[0] | (uint32_t)t[0] << 16) & 0x07E0F81F, q = (t[1] | (uint32_t)t[1] << 16) & 0x07E0F81F;
                uint32_t r = (t[TEX] | (uint32_t)t[TEX] << 16) & 0x07E0F81F, w = (t[TEX + 1] | (uint32_t)t[TEX + 1] << 16) & 0x07E0F81F;
                p = (p + ((q - p) * fx >> 5)) & 0x07E0F81F;
                r = (r + ((w - r) * fx >> 5)) & 0x07E0F81F;
                c = (p + ((r - p) * fy >> 5)) & 0x07E0F81F;
            } else {
                int gx = tx < 0 ? 0 : tx > TEX - 1 ? TEX - 1 : tx, gy = ty < 0 ? 0 : ty > TEX - 1 ? TEX - 1 : ty;
                uint16_t t = tex[gy * TEX + gx];
                c = (t | (uint32_t)t << 16) & 0x07E0F81F;
            }
            if(s->grain) { // 1 dot of it is a meter
                int g = grain[(((v >> 13) + oy) & 63) << 6 | (((u >> 13) + ox) & 63)] - 17;
                uint32_t to_c = g > 0 ? 0x07E0F81F : 0;
                c = (c + ((to_c - c) * ((g > 0 ? g : -g) * s->grain >> 6) >> 5)) & 0x07E0F81F;
            }
            if(s->lines) {
                int level = 0;
                if((unsigned)tx < TEX - 1 && (unsigned)ty < TEX - 1) {
                    const uint8_t* t = &tall[ty * TEX + tx];
                    int p = t[0], q = t[1], r = t[TEX], w = t[TEX + 1];
                    // It starts over after 4 lines
                    if(q - p > 128) q -= 256; else if(p - q > 128) q += 256;
                    if(r - p > 128) r -= 256; else if(p - r > 128) r += 256;
                    if(w - p > 128) w -= 256; else if(p - w > 128) w += 256;
                    p = p * 32 + (q - p) * fx;
                    r = r * 32 + (w - r) * fx;
                    level = ((p * 32 + (r - p) * fy) >> 16 & 3) + 1;
                }
                if((before > 0 && level && level != before) || (j && level && above[i] && above[i] != level)) c = (c + ((((line | (uint32_t)line << 16) & 0x07E0F81F) - c) * 20 >> 5)) & 0x07E0F81F;
                before = above[i] = level;
            }
            if(grid && (((u >> 13) + ox) % 96 < 3 || ((v >> 13) + oy) % 96 < 3)) c = (grid | (uint32_t)grid << 16) & 0x07E0F81F;
            uint16_t done = c | c >> 16;
            to[i] = done << 8 | done >> 8;
        }
    }
    if(l->id && s->tree && size > 0.075f) trees(l, x, y, si, co, cx, cy, size);
}

// Single trees with a shadow, always at the same spots
static void trees(const Land* l, float x, float y, float si, float co, float cx, float cy, float size) {
    const float gap = 44, reach = 82 / size; // 11 meters
    const int x1 = (int)floorf((x - reach) / gap), x2 = (int)((x + reach) / gap), y1 = (int)floorf((y - reach) / gap), y2 = (int)((y + reach) / gap);
    const uint16_t dark = color_fade(style_now.tree, 0.55f), light = color_shade(style_now.tree, 0.22f);
    for(int j = y1; j <= y2; j++)
        for(int i = x1; i <= x2; i++) {
            uint32_t h = mess(i, j);
            float px = (i + (h & 255) / 255.0f) * gap, py = (j + (h >> 8 & 255) / 255.0f) * gap;
            int tx = (int)((px / 4 - l->gx * STEP) * FINE / STEP), ty = (int)((py / 4 - l->gy * STEP) * FINE / STEP);
            if((unsigned)tx >= TEX || (unsigned)ty >= TEX || woods[ty * TEX + tx] < 60 + (h >> 16 & 127)) continue;
            float dx = px - x, dy = py - y;
            float sx = (cx + (dx * co - dy * si) * size + 0.5f) * S, sy = (cy - (dx * si + dy * co) * size + 0.5f) * S;
            if(sx < -4 || sy < -4 || sx > SCREEN_W + 4 || sy > 124) continue;
            float r = (9 + (h >> 24 & 7)) * size * S;
            if(r < 1.1f) r = 1.1f;
            px_ring(sx + r * 0.4f, sy + r * 0.45f, r, 0, dark);
            px_ring(sx, sy, r, 0, style_now.tree);
            if(r > 1.6f) px_ring(sx - r * 0.3f, sy - r * 0.3f, r * 0.45f, 0, light);
        }
}
