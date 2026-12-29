// Cracked glass on the color screen: thin bright lines with a shadow next to them. See crack.c for where they go.
#include "gui/canvas.h"
#include "color.h"
#include "pc.h"
#include <math.h>
#include <string.h>

#define W 240
#define H 120
#define S 1.875f

void px_mix(int x, int y, uint16_t rgb, int a);

// How bright each dot is, 0 to 32. Only drawn again when something changes.
static uint8_t lit[W * H];

static void scratch(void* to, float x1, float y1, float x2, float y2, float deep) {
    (void)to;
    x1 = (x1 + 0.5f) * S, y1 = (y1 + 0.5f) * S, x2 = (x2 + 0.5f) * S, y2 = (y2 + 0.5f) * S;
    const float half = 0.45f + deep * 0.75f, bright = 17 + deep * 20;
    const float dx = x2 - x1, dy = y2 - y1, len = dx * dx + dy * dy;
    int left = (int)floorf(fminf(x1, x2) - half - 1), right = (int)ceilf(fmaxf(x1, x2) + half + 1);
    int top = (int)floorf(fminf(y1, y2) - half - 1), low = (int)ceilf(fmaxf(y1, y2) + half + 1);
    if(left < 0) left = 0;
    if(top < 0) top = 0;
    if(right > W - 1) right = W - 1;
    if(low > H - 1) low = H - 1;
    for(int y = top; y <= low; y++)
        for(int x = left; x <= right; x++) {
            float px = x + 0.5f - x1, py = y + 0.5f - y1, t = len > 0 ? (px * dx + py * dy) / len : 0;
            t = t < 0 ? 0 : t > 1 ? 1 : t;
            float ex = px - t * dx, ey = py - t * dy, a = half + 0.5f - sqrtf(ex * ex + ey * ey);
            if(a <= 0) continue;
            int v = (int)((a > 1 ? 1 : a) * (bright > 32 ? 32 : bright));
            if(v > lit[y * W + x]) lit[y * W + x] = v;
        }
}

void crack_draw(Canvas* c, const Pc* p) {
    (void)c;
    static uint32_t version;
    static bool any;
    const Glass* g = &p->drive.glass;
    if(!g->count || !p->set[SetCracks]) return;
    if(!any || version != g->version) {
        memset(lit, 0, sizeof(lit));
        crack_walk(g, p->drive.clock, scratch, NULL);
        version = g->version;
        any = true;
    }
    for(int y = 0; y < H; y++)
        for(int x = 0; x < W; x++) {
            int v = lit[y * W + x], dark = x && y ? lit[(y - 1) * W + x - 1] : 0;
            if(dark > v) px_mix(x, y, RGB(0, 0, 0), dark * 3 / 4);
            if(v) px_mix(x, y, RGB(226, 238, 255), v);
        }
}
