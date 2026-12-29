// The mini map for BeamNG. The mod sends the roads near the car once, and after that only where the
// car is. Turning and moving everything happens here, so it stays smooth over Bluetooth.
#include "pc.h"
#include <string.h>
#ifdef PC_COLOR
#include "land.h"
#endif

// Two letters make a number from 0 to 4095
static int pair(const char* s) {
    return (s[0] - 48) * 64 + s[1] - 48;
}

// "Y,id,part,parts,x,y,roads" with x and y in meters and 9 letters for each road
void road_line(Pc* p, const char* s) {
    Map* m = &p->drive.map;
    int32_t v[5];
    for(int i = 0; i < 5; i++) {
        if(!pc_read_int(&s, &v[i]) || *s != ',') return;
        s++;
    }
    size_t len = strlen(s);
    int id = v[0], part = v[1], parts = v[2], n = len / 9;
    if(id < 1 || id > 99 || parts < 1 || parts > MAP_ROADS / MAP_PART || part < 1 || part > parts) return;
    if(len % 9 || n > MAP_PART || (part < parts && n != MAP_PART)) return;
    if(v[3] > 999999 || v[3] < -999999 || v[4] > 999999 || v[4] < -999999) return;
    for(size_t i = 0; i < len; i++)
        if(s[i] < 48 || s[i] > 111) return;
    const Roads* now = &m->roads[m->now];
    Roads* next = &m->roads[!m->now];
    int32_t x = v[3] * 4, y = v[4] * 4;
    if(now->id == id && now->x == x && now->y == y) return; // have it already
    if(next->id != id || next->x != x || next->y != y || next->parts != parts) {
        next->id = id;
        next->x = x;
        next->y = y;
        next->parts = parts;
        next->got = 0;
    }
    for(int i = 0; i < n; i++, s += 9) {
        int at = (part - 1) * MAP_PART + i;
        for(int k = 0; k < 4; k++) next->road[at][k] = pair(s + k * 2) - 2048;
        next->width[at] = s[8] - 48;
    }
    if(part == parts) next->count = (parts - 1) * MAP_PART + n;
    next->got |= 1 << (part - 1);
    if(next->got == (1 << parts) - 1) {
        m->now = !m->now;
        m->roads[!m->now].id = 0;
        m->roads[!m->now].got = 0;
    }
}

// "O,x,y,way"
void place_line(Pc* p, const char* s) {
    Map* m = &p->drive.map;
    int32_t v[3];
    for(int i = 0; i < 3; i++) {
        if(!pc_read_int(&s, &v[i]) || *s != (i == 2 ? 0 : ',')) return;
        s++;
    }
    m->x = v[0];
    m->y = v[1];
    m->way = v[2] % 3600;
    m->when = p->drive.clock;
    m->placed = true;
    // Zooms out when going faster: 1.6 meters in a dot when parked, 4.5 at 200 mph
    float want = 1.6f + (p->drive.v[DSpeed] > 9000 ? 9000 : p->drive.v[DSpeed]) * 2.9f / 9000;
    // Close to a turn it zooms back in, so the turn is always on the screen but never tiny
    if(nav_state(p) && nav_state(p) != NavLost && p->drive.nav.turn && nav_near(p) < 160) {
        float close = nav_near(p) / 32.0f;
        if(close < 1.3f) close = 1.3f;
        if(close < want) want = close;
    }
    if(m->zoom < 1) m->zoom = want;
    m->zoom += (want - m->zoom) * 0.08f;
}

// Cuts off whatever is outside of the screen. Returns false if nothing is left.
bool map_cut(float* x1, float* y1, float* x2, float* y2) {
    float from = 0, to = 1, dx = *x2 - *x1, dy = *y2 - *y1;
    const float start[2] = {*x1, *y1}, step[2] = {dx, dy}, end[2] = {127, 63};
    for(int i = 0; i < 2; i++) {
        if(step[i] > -0.001f && step[i] < 0.001f) {
            if(start[i] < 0 || start[i] > end[i]) return false;
            continue;
        }
        float a = -start[i] / step[i], b = (end[i] - start[i]) / step[i];
        if(a > b) {
            float t = a;
            a = b;
            b = t;
        }
        if(a > from) from = a;
        if(b < to) to = b;
    }
    if(from > to) return false;
    *x2 = *x1 + dx * to;
    *y2 = *y1 + dy * to;
    *x1 += dx * from;
    *y1 += dy * from;
    return true;
}

void line_draw(Canvas* c, int x1, int y1, int x2, int y2) {
    float e[4] = {x1, y1, x2, y2};
    if(map_cut(&e[0], &e[1], &e[2], &e[3])) canvas_draw_line(c, e[0] + 0.5f, e[1] + 0.5f, e[2] + 0.5f, e[3] + 0.5f);
}

// The route is a thick line that starts at the car
static void route(Canvas* c, const Pc* p, float x, float y, float si, float co, int cx, int cy, float size) {
    const Nav* n = &p->drive.nav;
    const Route* r = &n->line;
    if(!nav_state(p) || !r->id || r->id != n->id || r->count < 2) return;
    // where the car is on it
    float best = 1e12f, bx = 0, by = 0;
    int from = 0;
    x -= r->x;
    y -= r->y;
    for(int i = 0; i + 1 < r->count; i++) {
        float ax = r->at[i][0], ay = r->at[i][1], dx = r->at[i + 1][0] - ax, dy = r->at[i + 1][1] - ay;
        float len = dx * dx + dy * dy, t = len > 0 ? ((x - ax) * dx + (y - ay) * dy) / len : 0;
        if(t < 0) t = 0;
        if(t > 1) t = 1;
        float ex = ax + t * dx - x, ey = ay + t * dy - y, far = ex * ex + ey * ey;
        // The route is sent from a bit behind the car, so the first good place is the right one
        if(far < best * 0.8f - 16) {
            best = far;
            from = i;
            bx = ex;
            by = ey;
        }
    }
    INK(c, SKYBLUE);
#ifdef PC_COLOR
    const MapLook* look = map_look();
    float bx0 = cx + (bx * co - by * si) * size, by0 = cy - (bx * si + by * co) * size;
    for(int lap = 0; lap < 2; lap++) { // the edge first, then the line itself
        float lx = bx0, ly = by0;
        for(int i = from + 1; i < r->count; i++) {
            float dx = r->at[i][0] - x, dy = r->at[i][1] - y;
            float zx = cx + (dx * co - dy * si) * size, zy = cy - (dx * si + dy * co) * size;
            float e[4] = {lx, ly, zx, zy};
            if(map_cut(&e[0], &e[1], &e[2], &e[3])) color_line(c, e[0], e[1], e[2], e[3], lap ? 3.4f : 5.0f, lap ? look->route : look->route_edge);
            lx = zx;
            ly = zy;
        }
    }
    INK(c, look->route);
#endif
    float ax = cx + (bx * co - by * si) * size, ay = cy - (bx * si + by * co) * size;
    if(n->state == NavLost) { // a dotted line back to it
        float dx = ax - cx, dy = ay - cy, a = dx < 0 ? -dx : dx, b = dy < 0 ? -dy : dy;
        int steps = (a > b ? a : b) / 4;
        for(int i = 2; i < steps && i < 40; i++) {
            float px = cx + dx * i / steps, py = cy + dy * i / steps;
            if(px >= 0 && py >= 0 && px < 127 && py < 63) canvas_draw_box(c, px, py, 2, 2);
        }
    }
    for(int i = from + 1; i < r->count; i++) {
        float dx = r->at[i][0] - x, dy = r->at[i][1] - y;
        float zx = cx + (dx * co - dy * si) * size, zy = cy - (dx * si + dy * co) * size;
#ifdef PC_COLOR
        ax = zx;
        ay = zy;
        continue;
#endif
        bool tall = (zx - ax) * (zx - ax) < (zy - ay) * (zy - ay);
        for(int k = -2; k <= 2; k++) {
            float e[4] = {ax + (tall ? k : 0), ay + (tall ? 0 : k), zx + (tall ? k : 0), zy + (tall ? 0 : k)};
            if(map_cut(&e[0], &e[1], &e[2], &e[3])) canvas_draw_line(c, e[0] + 0.5f, e[1] + 0.5f, e[2] + 0.5f, e[3] + 0.5f);
        }
        // Rounds the corners off
        if(zx >= 2 && zy >= 2 && zx < 126 && zy < 62) canvas_draw_disc(c, zx + 0.5f, zy + 0.5f, 2);
        ax = zx;
        ay = zy;
    }
    PLAIN(c);
    // A flag at the end, if the end is on here
    const int16_t* z = r->at[r->count - 1];
    bool all = z[0] > -2040 && z[0] < 2040 && z[1] > -2040 && z[1] < 2040;
    if(all && ax >= 3 && ay >= 14 && ax < 118 && ay < 62) {
        canvas_set_color(c, ColorWhite);
#ifdef PC_COLOR
        canvas_draw_rbox(c, ax - 2, ay - 12, 14, 14, 3);
#else
        canvas_draw_box(c, ax - 2, ay - 12, 14, 14);
#endif
        canvas_set_color(c, ColorBlack);
        nav_sign(c, TurnGoal, ax, ay - 10);
    }
}

static void text(Canvas* c, int y, const char* s) {
    canvas_draw_str_aligned(c, 64, y, AlignCenter, AlignBottom, s);
}

void map_draw(Canvas* c, const Pc* p) {
    const Map* m = &p->drive.map;
    const Roads* r = &m->roads[m->now];
    if(!m->placed || !r->id) {
        canvas_set_font(c, FontPrimary);
        text(c, 32, "Loading the map...");
        canvas_set_font(c, FontSecondary);
        if(!nav_state(p)) text(c, 45, "Needs the BeamNG mod");
        return;
    }
    // A crash shakes all of it
    const int ox = drive_heave(p, false), oy = drive_heave(p, true);
    const int cx = 64 + ox, cy = 44 + oy; // the car: a bit low, to see more of what's ahead
    float a = m->way * 6.2832f / 3600, si = pc_sine(a), co = pc_sine(a + 1.5708f);
    // The game's messages have some time in between, so the car is moved along until the next one
    uint32_t age = p->drive.clock - m->when;
    if(p->drive.state != DriveOn) age = 0;
    if(age > 250) age = 250;
    float gone = p->drive.v[DSpeed] / 25.0f * age / 1000;
    if(p->drive.v[DGear] == 0) gone = -gone;
    float px = m->x - r->x + gone * si, py = m->y - r->y + gone * co;
    float size = 1 / (m->zoom * 4);
#ifdef PC_COLOR // the ground, and then every road twice: first what's around it, so that crossings stay open
    land_draw(px + r->x, py + r->y, si, co, cx, cy, size);
    const MapLook* look = map_look();
    for(int lap = 0; lap < 3; lap++)
        for(int kind = 0; kind < 3; kind++) // big ones on top
            for(int i = 0; i < r->count; i++) {
                const int w = r->width[i], is = w > 11 ? 2 : w > 6 ? 1 : 0;
                if(is != kind || (lap == 2 && (is < 2 || !look->line || nav_state(p)))) continue;
                float e[4];
                for(int k = 0; k < 4; k += 2) {
                    float dx = r->road[i][k] - px, dy = r->road[i][k + 1] - py;
                    e[k] = cx + (dx * co - dy * si) * size;
                    e[k + 1] = cy - (dx * si + dy * co) * size;
                }
                if(!map_cut(&e[0], &e[1], &e[2], &e[3])) continue;
                float broad = w / m->zoom * 0.62f;
                broad = broad < 1.15f + is * 0.35f ? 1.15f + is * 0.35f : broad > 5 ? 5 : broad;
                if(lap == 0) broad += look->casing / 10.0f;
                if(lap == 2) broad = broad > 2.4f ? 0.45f : 0;
                if(broad > 0) color_line(c, e[0], e[1], e[2], e[3], broad, lap == 0 ? look->edge : lap == 1 ? look->road[is] : look->line);
            }
    for(int i = 0; i < 0; i++) {
#else
    for(int i = 0; i < r->count; i++) {
#endif
        float e[4];
        for(int k = 0; k < 4; k += 2) {
            float dx = r->road[i][k] - px, dy = r->road[i][k + 1] - py;
            e[k] = cx + (dx * co - dy * si) * size;
            e[k + 1] = cy - (dx * si + dy * co) * size;
        }
        float dx = e[2] - e[0], dy = e[3] - e[1];
        if(!map_cut(&e[0], &e[1], &e[2], &e[3])) continue;
#ifdef PC_COLOR
        float broad = r->width[i] / m->zoom * (nav_state(p) ? 0.35f : 0.55f);
        color_line(c, e[0], e[1], e[2], e[3], broad < 0.8f ? 0.8f : broad > 3.6f ? 3.6f : broad,
                   r->width[i] > 11 ? GREY : r->width[i] > 6 ? color_fade(GREY, 0.75f) : color_fade(GREY, 0.55f));
        continue;
#endif
        int x1 = e[0] + 0.5f, y1 = e[1] + 0.5f, x2 = e[2] + 0.5f, y2 = e[3] + 0.5f;
        INK(c, r->width[i] > 11 ? RGB(150, 146, 155) : r->width[i] > 6 ? RGB(118, 115, 124) : RGB(86, 84, 92));
        canvas_draw_line(c, x1, y1, x2, y2);
        // Wider roads get wider lines
        float wide = r->width[i] / m->zoom;
        // With a route, the other roads stay thin so that it stands out
        int more = nav_state(p) ? 0 : wide >= 4.5f ? 2 : wide >= 2.5f ? 1 : 0;
        bool tall = dx * dx < dy * dy;
        for(int k = 1; k <= more; k++) {
            int by = k == 1 ? 1 : -1;
            int ox = tall ? by : 0, oy = tall ? 0 : by;
            if(x1 + ox < 0 || x2 + ox < 0 || y1 + oy < 0 || y2 + oy < 0) continue;
            canvas_draw_line(c, x1 + ox, y1 + oy, x2 + ox, y2 + oy);
        }
    }
    PLAIN(c);
    if(!r->count) {
        canvas_set_font(c, FontSecondary);
#ifdef PC_COLOR
        canvas_set_color(c, ColorWhite);
        canvas_draw_rbox(c, 14, 14, 100, 13, 3);
        canvas_set_color(c, ColorBlack);
#endif
        text(c, 24, "No roads around here");
    }
    route(c, p, px + r->x, py + r->y, si, co, cx, cy, size);
#ifdef PC_COLOR
    color_dot(c, cx + 0.4f, cy + 1, 7.4f, color_fade(look->car_ring, 0.35f)); // its shadow
    color_dot(c, cx, cy + 0.4f, 7.1f, look->car_ring);
    INK(c, look->car);
    color_icon(c, IconCar, cx - 4.5f, cy - 5.6f, false);
    PLAIN(c);
    if(nav_state(p)) return;
    color_dot(c, 9 + ox, 9 + oy, 8.6f, DIM);
    color_arc(c, 9 + ox, 9 + oy, 8.6f, 0.8f, 0, 1, GREY);
    color_line(c, 9 + ox, 9 + oy, 9 + ox + 5.5f * si, 9 + oy + 5.5f * co, 1.6f, WHITE);
    color_line(c, 9 + ox, 9 + oy, 9 + ox - 5.5f * si, 9 + oy - 5.5f * co, 1.9f, RED);
    return;
#endif
    // the car, with a light edge around it
    canvas_set_color(c, ColorWhite);
    canvas_draw_disc(c, cx, cy + 1, 6);
    canvas_set_color(c, ColorBlack);
    INK(c, ORANGE);
    for(int i = 0; i < 9; i++) {
        int half = i / 2;
        line_draw(c, cx - half, cy - 4 + i, cx + half, cy - 4 + i);
    }
    canvas_set_color(c, ColorWhite);
    line_draw(c, cx - 1, cy + 4, cx + 1, cy + 4);
    canvas_draw_dot(c, cx, cy + 3);
    PLAIN(c);
    // which way is north. The next turn needs that corner more.
    if(nav_state(p)) return;
    canvas_draw_disc(c, 9 + ox, 9 + oy, 9);
    canvas_set_color(c, ColorBlack);
    canvas_draw_circle(c, 9 + ox, 9 + oy, 8);
    canvas_set_font(c, FontSecondary);
    int nx = 9 + ox - (int)(5 * si + (si < 0 ? -0.5f : 0.5f)), ny = 9 + oy - (int)(5 * co + (co < 0 ? -0.5f : 0.5f));
    INK(c, RED);
    line_draw(c, 9 + ox, 9 + oy, nx, ny);
    canvas_draw_disc(c, nx, ny, 1);
    PLAIN(c);
}
