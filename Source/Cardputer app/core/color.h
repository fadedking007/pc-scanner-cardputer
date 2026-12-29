// Colors, for versions of this app on a color screen. On the Flipper all of these are nothing at all.
#pragma once
#ifdef PC_COLOR
#define ORANGE theme.accent
#define HOT RGB(255, 145, 45)
#define RED RGB(250, 65, 72)
#define REDBACK RGB(196, 26, 38) // behind white letters
#define AMBER RGB(252, 196, 50)
#define GREEN RGB(52, 216, 145)
#define SKYBLUE theme.select
#define LAMPBLUE RGB(80, 165, 255)
#define GREY theme.grey
#define BLACK theme.back
#define BARTEXT theme.bar_text
#define DIM theme.dim
#define WHITE RGB(255, 255, 255)
#define SIGN RGB(0, 108, 68)
#define INK(c, rgb) canvas_ink(c, rgb)
#define PAPER(c, rgb) canvas_paper(c, rgb)
#define PLAIN(c) canvas_plain(c)
// 0 is green, 1 is red
uint16_t color_level(float v);
// How metal looks at this many C: grey, then yellow, orange, and red once it's critical
uint16_t color_heat(int c, int hot, int critical);
uint16_t color_fade(uint16_t rgb, float bright);
uint16_t color_shade(uint16_t rgb, float by); // lighter, or darker if it's less than 0
// A piece of a circle. The angles are in turns: 0 is on the right, 0.25 at the bottom.
void color_arc(Canvas* c, float x, float y, float r, float thick, float from, float to, uint16_t rgb);
void color_level_arc(Canvas* c, float x, float y, float r, float thick, float from, float to, float full);
void color_needle(Canvas* c, float x, float y, float r, float turn, uint16_t rgb);
// Things drawn dot by dot for the bigger screen. Places and sizes are still in Flipper dots, but can be in between.
typedef enum {
    IconEngine, IconOil, IconBattery, IconFuel, IconTire, IconBrake, IconBeam, IconWarn, IconFolder,
    IconSlight, IconTurn, IconSharp, IconAround, IconKeep, IconStop, IconGoal, IconCar,
    IconKeyOk, IconKeyBack, IconCarBody, IconCarGlass, IconCarLines, IconWarnFull, IconWarnIn,
    PicGauge, PicTemp, PicChip, PicGraph, PicGame, PicCode, PicPc, PicCog, PicPower, PicForce, PicTimer, PicCar, PicDown,
    PicKeys, PicSound, PicColors, PicBattery, PicBluetooth, PicScreen, PicDisc, PicEngine,
} Icon;
void color_icon(Canvas* c, Icon icon, float x, float y, bool mirror);
void color_glow(Canvas* c, Icon icon, float x, float y, uint16_t rgb); // lit up, like a real warning light
bool canvas_is_paper(void); // if it's drawing with the paper color
void color_warning(Canvas* c, float x, float y, uint16_t rgb, uint16_t inside);
void color_digit(Canvas* c, int x, int y, int w, int h, char ch);
void color_line(Canvas* c, float x1, float y1, float x2, float y2, float thick, uint16_t rgb);
void color_dot(Canvas* c, float x, float y, float r, uint16_t rgb);
void color_meter(Canvas* c, float x, float y, float w, float h, float full, uint16_t rgb);
void color_box(Canvas* c, float x, float y, float w, float h, uint16_t rgb);
void land_line(const char* s); // see land.h
#define DEVICE "Cardputer"
#define DEVICE_BT "\"PC Scan Card\" in Windows"
#define KEY_OK "Enter"
#define DEVICE_BATTERY "CARD BATTERY"
#else
#define INK(c, rgb)
#define PAPER(c, rgb)
#define PLAIN(c)
#define DEVICE "Flipper"
#define DEVICE_BT "\"PC Scan\" in Windows"
#define KEY_OK "OK"
#define DEVICE_BATTERY "FLIPPER BATTERY"
#endif
