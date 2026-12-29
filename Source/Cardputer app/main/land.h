// The ground under the map: real hills, water and trees from the game, painted in one of several styles.
#pragma once
#include "pc.h"

#define MAP_STYLES 10
typedef struct {
    const char* name;
    uint16_t road[3], edge; // small, middle and big roads, and what's around them
    uint16_t route, route_edge;
    uint16_t car, car_ring;
    uint16_t line; // down the middle of a big road, or 0
    uint8_t casing; // how much wider the edge is, in 1/10 dots
} MapLook;

extern uint8_t map_style;
const char* map_style_name(int style);
const MapLook* map_look(void);
void land_line(const char* s); // "l,..." from the mod
bool land_known(void);
// Fills the screen behind the roads. x, y in 1/4 meters, size in Flipper dots for each of those.
void land_draw(float x, float y, float si, float co, float cx, float cy, float size);
