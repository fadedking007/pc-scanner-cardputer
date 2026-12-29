#undef PC_COLOR
#include "gui/canvas.h"
#define PC_COLOR
#include "color.h"
#include <math.h>
#include <string.h>
#define S 1.875f

void px_mix(int x, int y, uint16_t rgb, int a);

static uint16_t blend(const uint8_t* a, const uint8_t* b, float t) {
    return RGB((int)(a[0] + (b[0] - a[0]) * t), (int)(a[1] + (b[1] - a[1]) * t), (int)(a[2] + (b[2] - a[2]) * t));
}

static uint16_t ramp(const uint8_t (*all)[3], int n, float v) {
    if(v <= 0) return blend(all[0], all[0], 0);
    if(v >= 1) return blend(all[n - 1], all[n - 1], 0);
    v *= n - 1;
    int i = v;
    return blend(all[i], all[i + 1], v - i);
}

uint16_t color_level(float v) {
    static const uint8_t all[][3] = {{52, 216, 145}, {140, 220, 95}, {252, 204, 50}, {255, 140, 45}, {250, 65, 72}};
    return ramp(all, 5, v);
}

uint16_t color_heat(int t, int hot, int critical) {
    static const uint8_t all[][3] = {{120, 170, 215}, {225, 225, 225}, {255, 215, 90}, {255, 150, 30}, {255, 60, 35}};
    float v = t < hot ? 0.5f * t / hot : 0.5f + 0.5f * (t - hot) / (critical > hot ? critical - hot : 1);
    return ramp(all, 5, v);
}

uint16_t color_fade(uint16_t c, float b) {
    return (uint16_t)((int)((c >> 11) * b) << 11 | (int)((c >> 5 & 63) * b) << 5 | (int)((c & 31) * b));
}

// Good to a thousandth of a turn, and a lot faster than the real thing
static float turn_of(float y, float x) {
    float ax = fabsf(x), ay = fabsf(y), m = ax > ay ? ay / ax : ax > 0 || ay > 0 ? ax / ay : 0, q = m * m;
    float t = m * (0.159155f + q * (-0.0530f + q * (0.0304f - q * 0.01158f)));
    if(ay > ax) t = 0.25f - t;
    if(x < 0) t = 0.5f - t;
    return y < 0 ? 1 - t : t;
}

// A round line with round ends, dot by dot: the color goes from green to red along it
static void arc(float x, float y, float r, float thick, float from, float to, uint16_t rgb, float full) {
    x = (x + 0.5f) * S;
    y = (y + 0.5f) * S;
    r *= S;
    float half = thick * S / 2, out = r + half + 1, in = r - half - 1, span = to - from;
    float ex[2] = {r * cosf(from * 6.2832f), r * cosf(to * 6.2832f)}, ey[2] = {r * sinf(from * 6.2832f), r * sinf(to * 6.2832f)};
    if(span < 0.012f) { // a mark on a dial
        px_line(x + ex[0], y + ey[0], x + ex[1], y + ey[1], half * 2, full ? color_level(0) : rgb);
        return;
    }
    uint16_t all[65];
    for(int i = 0; i <= 64; i++) all[i] = full ? color_level(i / 64.0f * span / full) : rgb;
    for(int py = fmaxf(0, floorf(y - out)); py < SCREEN_H && py <= y + out; py++) {
        float dy = py + 0.5f - y, wide = out * out - dy * dy, hole = in > 0 ? in * in - dy * dy : 0;
        if(wide <= 0) continue;
        wide = sqrtf(wide);
        hole = hole > 0 ? sqrtf(hole) : 0;
        for(int px = fmaxf(0, floorf(x - wide)); px < SCREEN_W && px <= x + wide; px++) {
            float dx = px + 0.5f - x;
            if(dx > -hole && dx < hole - 1) {
                px = (int)(x + hole - 0.5f);
                dx = px + 0.5f - x;
            }
            float a = half + 0.5f - fabsf(sqrtf(dx * dx + dy * dy) - r);
            if(a <= 0) continue;
            float t = turn_of(dy, dx) - from;
            t -= floorf(t);
            int k;
            if(t <= span)
                k = (int)(t / span * 64);
            else {
                int e = t < (1 + span) / 2;
                float qx = dx - ex[e], qy = dy - ey[e];
                a = half + 0.5f - sqrtf(qx * qx + qy * qy);
                k = e * 64;
            }
            if(a > 0) px_mix(px, py, all[k], a >= 1 ? 32 : (int)(a * 32));
        }
    }
}

void color_arc(Canvas* c, float x, float y, float r, float thick, float from, float to, uint16_t rgb) {
    (void)c;
    if(to > from) arc(x, y, r, thick, from, to, rgb, 0);
}

void color_level_arc(Canvas* c, float x, float y, float r, float thick, float from, float to, float full) {
    (void)c;
    if(to > from) arc(x, y, r, thick, from, to, 0, full);
}

void color_needle(Canvas* c, float x, float y, float r, float turn, uint16_t rgb) {
    (void)c;
    float a = turn * 6.2832f, ca = cosf(a), sa = sinf(a);
    x = (x + 0.5f) * S;
    y = (y + 0.5f) * S;
    r *= S;
    px_line(x - ca * 5, y - sa * 5, x + ca * r * 0.55f, y + sa * r * 0.55f, 4.2f, rgb);
    px_line(x + ca * r * 0.5f, y + sa * r * 0.5f, x + ca * r, y + sa * r, 2.4f, rgb);
}

// ---------- pictures, dot by dot ----------

#include "icons.h"

uint16_t canvas_color_now(void);
uint16_t color_shade(uint16_t c, float by);

// The same color a bit lighter (more than 0) or darker
uint16_t color_shade(uint16_t c, float by) {
    if(by < 0) return color_fade(c, 1 + by);
    int r = c >> 11, g = c >> 5 & 63, b = c & 31;
    return (uint16_t)((int)(r + (31 - r) * by) << 11 | (int)(g + (63 - g) * by) << 5 | (int)(b + (31 - b) * by));
}

// Lighter at the top and darker at the bottom, as if there's a lamp above it
static void picture(const Picture* k, int left, int top, bool mirror, uint16_t rgb, float light, float dark, int strong) {
    const uint8_t* d = picture_dots + k->at;
    for(int j = 0; j < k->h; j++, d += (k->w + 1) / 2) {
        uint16_t row = light || dark ? color_shade(rgb, light - (light + dark) * j / (k->h - 1)) : rgb;
        for(int i = 0; i < k->w; i++) {
            int a = d[i / 2] >> (i & 1) * 4 & 15;
            if(a) px_mix(left + (mirror ? k->w - 1 - i : i), top + j, row, a * strong / 15);
        }
    }
}

void color_glow(Canvas* c, Icon icon, float x, float y, uint16_t rgb) {
    (void)c;
    int left = (int)floorf(x * S + 0.5f), top = (int)floorf(y * S + 0.5f);
    for(int j = -2; j <= 2; j++)
        for(int i = -2; i <= 2; i++)
            if((i || j) && i * i + j * j < 7) picture(&icons[icon], left + i, top + j, false, rgb, 0, 0, 3);
    picture(&icons[icon], left, top, false, rgb, 0.4f, 0.12f, 32);
}

void color_warning(Canvas* c, float x, float y, uint16_t rgb, uint16_t inside) {
    (void)c;
    int left = (int)floorf(x * S + 0.5f), top = (int)floorf(y * S + 0.5f);
    picture(&icons[IconWarnFull], left, top, false, rgb, 0.35f, 0.2f, 32);
    picture(&icons[IconWarnIn], left, top, false, inside, 0, 0, 32);
}

void color_icon(Canvas* c, Icon icon, float x, float y, bool mirror) {
    (void)c;
    picture(&icons[icon], (int)floorf(x * S + 0.5f), (int)floorf(y * S + 0.5f), mirror, canvas_color_now(), 0.25f, 0.2f, 32);
}

void color_digit(Canvas* c, int x, int y, int w, int h, char ch) {
    (void)c;
    int best = 0, k = ch >= '0' && ch <= '9' ? ch - '0' : ch == 'R' ? 10 : ch == 'N' ? 11 : 12;
    for(int i = 0; i < 5; i++)
        if(digit_sizes[i][0] == w && digit_sizes[i][1] == h) best = i;
    picture(&digits[best][k], (int)floorf(x * S + 0.5f), (int)floorf(y * S + 0.5f), false, canvas_color_now(), 0.3f, 0.22f, 32);
}

void color_line(Canvas* c, float x1, float y1, float x2, float y2, float thick, uint16_t rgb) {
    (void)c;
    px_line((x1 + 0.5f) * S, (y1 + 0.5f) * S, (x2 + 0.5f) * S, (y2 + 0.5f) * S, thick * S, rgb);
}

void color_dot(Canvas* c, float x, float y, float r, uint16_t rgb) {
    (void)c;
    px_ring((x + 0.5f) * S, (y + 0.5f) * S, r * S, 0, rgb);
}

void color_box(Canvas* c, float x, float y, float w, float h, uint16_t rgb) {
    (void)c;
    int x1 = (int)floorf(x * S + 0.5f), y1 = (int)floorf(y * S + 0.5f);
    px_box(x1, y1, (int)floorf((x + w) * S + 0.5f) - x1, (int)floorf((y + h) * S + 0.5f) - y1, rgb);
}

// A round track that fills up
void color_meter(Canvas* c, float x, float y, float w, float h, float full, uint16_t rgb) {
    (void)c;
    float r = h * S / 2, left = x * S + r, right = (x + w) * S - r, mid = y * S + r;
    px_line(left, mid, right, mid, r * 2, theme.dim);
    if(full <= 0.004f) return;
    if(full > 1) full = 1;
    float end = left + (right - left) * full;
    px_line(left, mid, end, mid, r * 2, color_shade(rgb, -0.18f));
    px_line(left, mid - r * 0.22f, end, mid - r * 0.22f, r * 1.5f, rgb);
    px_line(left, mid - r * 0.45f, end, mid - r * 0.45f, r * 0.45f, color_shade(rgb, 0.4f)); // a shine
}

bool color_title(const char* s, float x, float y) {
    static const struct {
        const char* name;
        uint8_t icon;
    } all[] = {
        {"DASHBOARD", PicGauge}, {"DASH", PicGauge}, {"TEMPS", PicTemp}, {"SYSTEM", PicChip}, {"CPU %", PicGraph}, {"GPU %", PicGraph}, {"CPU TEMP", PicGraph},
        {"GPU TEMP", PicGraph}, {"GAME MODE", PicGame}, {"GAMING", PicGame}, {"CODES", PicCode}, {"THIS PC", PicPc}, {"SETTINGS", PicCog}, {"SCREEN", PicScreen},
        {"PC", PicPc}, {"BEAMNG", PicCar}, {"WARNINGS", IconWarn}, {"QUIT", PicPower}, {"UPDATE", PicDown}, {"PC SCANNER", PicPc}, {"MY CAR", PicCar},
        {"CAR CODES", PicEngine}, {"RACE TIMER", PicTimer}, {"G-FORCE", PicForce}, {"BRAKES", PicDisc}, {"KEYS", PicKeys}, {"SOUND PACKS", PicSound},
        {"COLORS", PicColors}, {"BATTERY", PicBattery}, {"PAIRING", PicBluetooth}};
    for(size_t i = 0; i < sizeof(all) / sizeof(all[0]); i++) {
        if(strcmp(all[i].name, s) != 0) continue;
        const Picture* k = &icons[all[i].icon];
        // On the bright bar of the Classic colors it's the same as the letters
        uint16_t rgb = theme.bar_text ? theme.accent : theme.bar_text;
        picture(k, (int)(x * S) + (17 - k->w) / 2 + 1, (int)(y * S + 0.5f) + (17 - k->h) / 2, false, rgb, 0.35f, 0.1f, 32);
        return true;
    }
    return false;
}
