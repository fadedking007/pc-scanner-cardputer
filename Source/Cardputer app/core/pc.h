#pragma once
#include <gui/canvas.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "color.h"

#define APP_VERSION "8.6"
// How long the start-up screen stays, in tenths of a second, about. A bit longer with the line about temperatures.
#define BOOT_FRAMES(p) ((p)->temps[0] ? 44 : 38)
#define PAGES 12
#define PAGE_GRAPH 3
#define PAGE_GAME 4
#define PAGE_DRIVE 5
#define VIEW_CLUSTER 2
#define VIEW_CODES 3 // on the drive page
#define VIEW_MAP 6
#define MAP_PART 16 // roads in one message
#define MAP_ROADS (12 * MAP_PART)
#define CAR_CODES 18
#define G_POINTS 60 // 6 seconds
#define JOLT_MS 1100
#define CAR_ALL 99
#define PAGE_CODES 6
#define PAGE_SETTINGS 8
#define PAGE_QUIT 9
#define PAGE_LAPTOP 11 // comes after the one for the system, and only on laptops
#define PAGE_ZOMB 10 // comes after the one for BeamNG, see pc_order
#define VIEW_BRAKES 7
#define DRIVE_VIEWS 8
#define TRIP_CARS 6
#define HIST 104
#define CODES 13
#define SERIOUS_SECS 3600 // a serious code never stays away longer than this
#define CAR_SECS 120
#define NONE (-1) // the PC couldn't read this one

// Order of the numbers in an "S" line. Must match the PC programs.
typedef enum {
    VCpu, // %
    VCpuTemp, // C
    VGpu, // %
    VGpuTemp, // C
    VRam, // %
    VRamUsed, // GB x10
    VRamTotal, // GB x10
    VDiskBusy, // %
    VDiskFull, // %, system drive
    VNetDown, // KB/s
    VNetUp, // KB/s
    VCpuMhz,
    VGpuWatts,
    VVramUsed, // GB x10
    VVramTotal, // GB x10
    VFan, // GPU fan %
    VUptime, // minutes
    VBattery, // %
    VProcs,
    VCount,
} Value;

// Things the PC can be asked to do. The PC only knows these, and picks what each one means.
typedef enum {
    FixNone,
    FixRestart,
    FixStorage,
    FixTasks,
    FixPower,
    FixBattery,
    FixStop, // not a repair: closes the program on the PC
    FixUpdate, // installs the new version the PC found
} Fix;

typedef enum {
    JobIdle,
    JobConfirm, // asking the person
    JobSending, // waiting for the PC to say yes
    JobDone,
    JobFailed,
} Job;

typedef enum {
    SetLight,
    SetDark,
    SetTemps,
    SetFlip,
    SetWarn, // the switch for all warnings
    SetBuzz,
    SetFlash,
    SetMessage,
    SetRed,
    SetCpuTemp,
    SetGpuTemp,
    SetCpuUse,
    SetGpuUse,
    // New ones go at the end, so that settings saved by older versions still load
    SetBoot,
    SetGame, // show games and BeamNG by themselves
    SetSpeed,
    SetShift,
    SetReturn, // how long a cleared code stays away
    SetLow, // warn when the Flipper's own battery is low
    SetShake, // shake the tachometer under hard acceleration, see SHAKE_FAST
    SetCrash, // shake the dashboard after a crash
    SetPlace, // show the coordinates on the mini map
    SetLimit, // show the speed limit
    SetSaver, // which screen saver, or 0 for none
    SetSaverAfter,
    SetTurns, // say when a turn is coming up on the other dashboard screens, see TURNS_BUZZ
    SetRoute, // open the map when a route is set
    SetBrakeHot, // from how many C a brake is hot
    SetBrakeCritical,
    SetBrakes, // say when one is critical on the other dashboard screens, 2 also buzzes
    SetLean, // the dashboard leans with the g-forces, and bumps and landings move it: 1 low, 2 med, 3 high
    SetCracks, // the screen cracks when the car gets damaged
    SetFire, // it burns and blows up along with the car
    SetWater, // and fills with water
    SetSmoke, // smoke, and what leaks out of it
    SetZOpen, // open the page for Project Zomboid by itself
    SetZAlert, // warn when the character isn't doing well, 2 also buzzes
    SetZHealth, // from where on. These four are in the order of the warnings in zomb.c.
    SetZHunger,
    SetZThirst,
    SetZTired,
    SetZRemind, // small tips, like a bandage that has to be changed
    SetSwap, // Smart Swap: goes to the screen that matters most right now, see zomb_swap
    SetSwapLight, // and flashes the light
    SetZTemps, // F, or C if it's 1. Only for Project Zomboid.
    SetCount,
    SetTest = SetCount, // a button at the end of the list, not a setting
    SetShow, // also a button: the screen saver right now
    SetRows,
    SetNone, // no such row
} Setting;

typedef enum {
    WarnCpuTemp,
    WarnGpuTemp,
    WarnCpuUse,
    WarnGpuUse,
    WarnCount,
} Warn;

typedef enum {
    UpdateOff,
    UpdateReceiving,
    UpdateChecking,
    UpdateDone,
    UpdateFailed,
} UpdateState;

#ifdef PC_COLOR
#define PARTS 31 // 28 files and 3 things on the PC. More than 31 needs more than one number for "have".
#else
#define PARTS 24
#endif

typedef struct {
    char name[20];
    uint32_t size; // 0 for something on the PC
    uint16_t sum;
} Part;

typedef struct {
    UpdateState state;
    uint32_t size, got;
    uint8_t md5[16];
    Part part[PARTS]; // what's in the new version
    uint8_t parts;
    uint32_t have; // which ones the PC has told about, one bit each
} Update;

// How a file in the new version compares to what's running now
typedef enum {
    PartDone, // not in this app: the PC has already done it
    PartSame,
    PartChanged,
    PartNew,
} PartKind;

// Order of the numbers in a "D" line, from BeamNG
typedef enum {
    DTime, // ms
    DFlags,
    DGear, // 0 reverse, 1 neutral, 2 first
    DSpeed, // cm a second
    DRpm,
    DTurbo, // bar x100
    DWater, // C
    DFuel, // %
    DOil, // C
    DLights,
    DGas, // %
    DBrake, // %
    DClutch, // %
    DCount,
} DriveValue;

typedef enum {
    DriveClosed, // BeamNG isn't open
    DriveQuiet, // open, but not sending anything
    DriveBusy, // another program has the port
    DriveOn,
} DriveState;

typedef enum {
    RunNone,
    RunReady, // standing still
    RunGoing,
} Run;

// The roads around one spot. Everything is in 1/4 meters.
typedef struct {
    uint8_t id; // 0 if there's nothing here
    uint8_t parts;
    uint16_t got; // which parts are in, one bit each
    int32_t x, y; // the spot
    uint16_t count;
    int16_t road[MAP_ROADS][4]; // from x, y to x, y
    uint8_t width[MAP_ROADS]; // meters
} Roads;

typedef struct {
    Roads roads[2]; // one to look at, and one that's being filled
    uint8_t now;
    bool placed; // the game says where the car is
    int32_t x, y, way; // way is in 1/10 degrees from north
    uint32_t when;
    float zoom; // meters in one dot
} Map;

// What to do at a turn. Must match the BeamNG mod.
typedef enum {
    TurnNone,
    TurnSlightLeft,
    TurnLeft,
    TurnSharpLeft,
    TurnSlightRight,
    TurnRight,
    TurnSharpRight,
    TurnAround,
    TurnStop, // a stop on the way
    TurnGoal,
    TurnKeepLeft,
    TurnKeepRight = 13,
    TurnCount,
} Turn;

typedef enum {
    NavOff, // no route
    NavOn,
    NavLost, // off the route
    NavNew, // the game just found a new way
    NavArrived,
} NavState;

#define TURNS_BUZZ 2
#define ROUTE_PART 36 // points in one message
#define ROUTE_POINTS (3 * ROUTE_PART)

// The part of the route near the car, in 1/4 meters from x, y
typedef struct {
    uint8_t id, parts, got; // id is 0 if there's nothing here
    uint8_t count;
    int32_t x, y;
    int16_t at[ROUTE_POINTS][2];
} Route;

typedef struct {
    uint8_t id, state, turn, then, done, stops;
    int32_t near, gap, left, secs; // meters to the turn, from there to the next, and to the end
    int32_t told; // which turn it already buzzed for
    bool ping; // buzz once
    uint32_t when;
    Route line, next; // the one to show, and one that's being filled
} Nav;

typedef enum {
    HeatNormal,
    HeatHot,
    HeatCritical,
} Heat;

#define BRAKES 4 // front left, front right, rear left, rear right
#define BRAKE_NONE (-300) // no brake there
#define BRAKE_OFF (-301) // the wheel came off

typedef struct {
    bool known; // the mod has said something
    int16_t c[BRAKES];
    uint8_t guess; // which ones are estimated, one bit each
    uint8_t heat[BRAKES];
    bool ping; // buzz once
    uint32_t when;
} Brakes;

// How the engine is doing. Must match the BeamNG mod.
typedef enum {
    EFlags, // 1 has oil in it, 2 a turbo or supercharger
    EOil,
    EExhaust,
    EPower,
    ETorque,
    ELoad,
    EBoost,
    ECount,
} EngineValue;

typedef struct {
    bool known;
    int32_t v[ECount];
    int32_t boost; // the most so far, for the end of the dial
    uint32_t when;
} Engine;

typedef enum {
    DialWater,
    DialOil,
    DialBoost,
    DialFuel,
} DialKind;

// A small dial: how far the needle is, and where the red part starts (or ends, if low is bad)
typedef struct {
    int32_t v;
    float full, red;
    float zero; // where 0 is, if it can go below that
    bool low, bad, tenths;
    bool never; // this car doesn't have that
} Dial;

#define CRACKS 7
#define CRACK_SHARE 78 // how much of the damage shows, in %
#define CRACK_RAYS 7 // the fewest lines from one spot
#define CRACK_REACH 67 // how far the biggest one goes, in dots
#define CRACK_SPLIT 0.22f // how often one splits in two
#define CRACK_RINGS 4

typedef struct {
    uint8_t x, y;
    uint8_t size, from; // 0 to 100, and what it was before it last grew
    uint32_t seed, when;
} Crack;

typedef struct {
    bool known; // the PC says how damaged the car is
    bool changed;
    uint8_t count;
    int32_t damage, life; // life changes with every reset
    Crack crack[CRACKS];
    uint32_t made, drawn, version;
#ifndef PC_COLOR
    uint8_t dots[1024]; // all of them, ready to draw
#endif
} Glass;

#define BOOM_MS 2300 // the whole car
#define POP_MS 1300 // only the engine
#define LEAKS 3 // coolant, oil and gas

typedef struct {
    bool known; // the PC has said something about it
    bool boom, pop; // going on right now
    bool steam; // white smoke
    uint8_t fire_goal, water_goal, smoke_goal; // 0 to 100, from the car
    uint8_t leaks; // one bit for each of LEAKS
    float fire, water, smoke, leak[3]; // what's on the screen, 0 to 1
    int32_t booms, pops; // how many there were
    uint32_t heard, boom_at, pop_at;
} Fx;

typedef struct {
    int32_t v[DCount];
    uint32_t count;
    DriveState state;
    uint8_t view;
    int32_t top, revs; // highest so far
    uint8_t steady; // readings since the revs last went higher than ever
    Run run;
    bool run_km;
    uint32_t start;
    uint64_t far;
    uint32_t sprint, sprint_best, quarter, quarter_best; // ms
    // These come from the BeamNG mod, so they may be missing
    bool extra, metric;
    int32_t lamps, codes;
    int32_t redline; // 0 if the game didn't say
    int32_t cleared; // codes that were cleared, one bit each
    uint32_t cleared_until[CAR_CODES]; // when each one comes back
    uint8_t code_sel; // the selected one, or CAR_ALL for "Clear all"
    char car[24];
    int32_t push; // acceleration in cm/s2, smoothed
    int32_t push_speed;
    uint32_t push_ms;
    // g-forces in 1/100 g: to the left, forward and up
    bool forces;
    int16_t left[G_POINTS], ahead[G_POINTS]; // the last few seconds, oldest first
    uint8_t points;
    int32_t g_up, g_max, g_hit;
    Map map;
    Nav nav;
    Brakes brakes;
    Engine engine;
    Glass glass;
    Fx fx;
    int32_t limit; // of this road in cm a second, or 0
    uint32_t sign; // the same as flash, for the speed limit sign
    uint32_t flash; // how far into a beat the shift light is, 60000 is a whole one
    uint32_t clock, jolt_ms; // now, and when the last crash was
    uint8_t jolt; // how far it moves the dashboard, 0 for not at all
    float lean[2], push_v[2]; // how far it leans to the right and down in dots, and how fast that changes
    uint32_t shakes; // moves the shake on, faster than the game sends anything
} Drive;

typedef struct {
    char name[24];
    int32_t secs, meters, top, resets;
} TripCar;

// What happened in BeamNG, for the recap
typedef struct {
    int32_t id, secs, meters, top, resets, crashes, jump, cars, record;
    uint8_t listed;
    TripCar car[TRIP_CARS];
} Trip;

typedef struct {
    bool on; // a game is running
    bool recap; // the last one just ended
    int32_t secs;
    char name[22];
    int32_t id, mins, cpu_temp, gpu_temp, cpu, gpu, watts;
    char last[22];
    uint8_t page_was;
    uint8_t sheet; // which part of the recap is showing
    bool ping; // buzz once
} Game;

#define AIR_PIECE 196

// ---------- Project Zomboid, see zomb.c ----------
#define Z_PARTS 17
#define Z_MOODS 24
#define Z_SKILLS 40
#define Z_NOTES 10
#define Z_LIST 10
#define Z_ZOOMS 4

typedef enum { ZOff, ZWaiting, ZLive, ZPaused, ZDead } ZState;
typedef enum { ZvHome, ZvBody, ZvDoing, ZvWeather, ZvMap, ZvSkills, ZvList, Z_VIEWS } ZView;
// The laptop's battery, in the order of the "o" line. -1 is unknown.
typedef enum { LapNone, LapCharging, LapOut, LapFull, LapHolding, LapWeak } LapState; // plugged in but not charging, or not enough
typedef struct {
    uint8_t state;
    int8_t percent;
    int16_t watts, left; // tenths of a watt, minutes until it's full or empty
    int16_t now, full, design, volts, cycles; // tenths of a Wh and of a volt
    int16_t mins, change; // since the charger went in or out, and how many % that was
    uint8_t sheet;
} Laptop;

// What happened in the game, for the recap. In the order of the "z,g" line.
#define Z_UPS 4
typedef struct {
    int32_t id, kills, record, hours, damage, lowest, wounds, bandages, panics, deaths, walked, drove, pages, meals, crafted, slept, levels;
    uint8_t listed;
    struct {
        char name[16];
        uint8_t from, to;
    } up[Z_UPS];
} ZombTrip;
#define Z_TRIP 17

// Smart Swap, the most important one last
typedef enum { SwapSky, SwapMood, SwapNeed, SwapHealth, SwapHurt, SwapBleed } SwapKind;
typedef enum { LedOff, LedRed, LedYellow, LedPurple, LedBlue } Led;
typedef enum { ZUp, ZDown, ZLeft, ZRight, ZOk, ZBack } ZKey;
// In the order of the mod's STAT line. 0 to 100, or -1 if the game didn't say.
typedef enum { ZsHealth, ZsHunger, ZsThirst, ZsFatigue, ZsEndurance, ZsPain, ZsStress, ZsPanic, ZsBored, ZsSad, ZsSick, ZsWet, ZsTemp, ZsLoad, ZsMost, ZsCount } ZStat;
// The ones that get a tip, in the order of the mod's MOOD line
enum { MoodTired = 1, MoodWet = 8, MoodHeavy = 15, MoodHot = 17, MoodCold = 18 };
enum { HurtBleeding = 1, HurtInfected = 128, HurtBandage = 256, HurtDirty = 512, HurtSplint = 1024, HurtGlass = 2048, HurtBullet = 4096, HurtWounds = 0x18FF };

typedef struct {
    uint8_t state, view;
    bool known, body, placed, has_car, opened, pan, ping, ticked;
    uint8_t sheet, part, zoom, first, row; // what's picked on each screen
    int16_t stat[ZsCount];
    int32_t hours, kills, session;
    uint16_t clock; // minutes after midnight
    uint8_t mood[Z_MOODS];
    uint8_t health[Z_PARTS], pain[Z_PARTS];
    uint16_t hurt[Z_PARTS];
    uint8_t act;
    int16_t done; // 1/1000
    int32_t left, page, pages;
    uint32_t left_when;
    char what[32];
    int32_t x, y, car_x, car_y; // meters, north is up
    int16_t way, floor, pan_x, pan_y;
    char place[30];
    uint8_t skills, level[Z_SKILLS], xp[Z_SKILLS];
    char skill[Z_SKILLS][16];
    uint8_t notes;
    struct {
        int32_t x, y;
        char text[16];
    } note[Z_NOTES];
    uint8_t items, list_id;
    uint16_t ticks; // one bit for each thing on the checklist
    char item[Z_LIST][24];
    uint8_t alert; // one bit for each
    uint8_t sky, days; // the weather now, and how many days are known
    int16_t air, wind, dawn, dusk;
    bool planned;
    int16_t wet_from, wet_to; // in how many hours it rains, 0 if it does already, and -1 for not at all
    uint8_t wet_kind;
    struct {
        int8_t kind, low, high, from;
    } day[5];
    uint32_t alert_frame;
    // Smart Swap
    bool swapping;
    uint8_t due, now; // what happened, one bit for each SwapKind, and the one on the screen plus 1
    uint8_t swap_part, base, base_sheet; // where it goes back to
    uint8_t seen; // 1 the body, 2 the moods, 4 the sky: the first news isn't a change
    uint8_t worse[4]; // how far past its limit each one was
    uint32_t swap_frame, touch; // when it began, and when a button was used
} Zomb;

typedef struct {
    uint8_t snap[1024]; // the picture being sent
    uint8_t pack[1040];
    size_t size;
    uint8_t turn;
    bool has;
} Air;

typedef struct {
    bool air_ask, air_fresh;
    uint8_t air_token, air_piece;
    uint8_t remote; // a button pressed on the PC
    Drive drive;
    Zomb z;
    Game game;
    Trip trip;
    ZombTrip zt;
    Laptop laptop;
    Update update;
    int8_t battery; // % left in the Flipper, or NONE while it's plugged in
    uint8_t low_step; // 1 once warned at 10%, 2 at 5%
    bool low_show, low_ping;
    uint32_t low_frame;
    char offer[10]; // the new version
    bool offered; // ask about it as soon as nothing else is going on
    void* io; // the open file, for the functions below
    int32_t v[VCount];
    int32_t peak[VCount];
    char host[22], cpu[30], gpu[30];
    bool leave; // the PC needs the USB port, so close the app
    bool live; // numbers are arriving
    bool driving; // BeamNG has sent something since it was opened
    bool wireless; // the last reading came over Bluetooth
    uint32_t lines, bad, valid;
    int8_t hist[4][HIST]; // cpu, gpu, cpu temp, gpu temp
    uint8_t hist_n;
    uint8_t page, series, sel;
    Job job;
    Fix fix;
    uint16_t job_id;
    uint32_t job_frame;
    uint32_t frame;
    uint32_t now; // the clock, in seconds
    uint32_t quiet[CODES]; // when each cleared code may come back
    uint32_t cleared_frame; // when one was last cleared, for the message
    float needle[2];
    uint8_t set[SetCount]; // which choice is picked for each setting
    uint8_t set_sel;
    bool saver; // the screen saver is on
    bool eat; // the button that ended it is still held down, and does nothing else
    bool h12; // 1 to 12 on the clock
    uint32_t used, saver_from; // when a button was last pressed, and when the saver came on
    bool saver_kept; // started by hand, so using the PC doesn't end it
    bool idle_known;
    uint32_t idle, idle_when; // seconds since someone used the PC, and when it said so
    uint8_t folder; // the open one on the settings page, or 0 for the list of folders
    uint32_t touched; // frame of the last button press
    // Warnings
    uint8_t over[WarnCount], under[WarnCount]; // readings in a row past the limit, or safe
    uint8_t latched; // already warned about, one bit each
    uint8_t warn; // being shown now, one bit each
    uint32_t warn_frame;
    bool testing;
    // Start-up screen
    bool booting, sweep;
    uint32_t boot_frame;
    uint8_t boot_wait; // how long it has waited for the names, in frames
    int32_t gpu_temp, gpu_use; // the last ones before the graphics card fell asleep, or NONE
    char temps[24]; // how the PC gets its temperatures, "-" if it can't, or empty if it never said
} Pc;

typedef struct {
    const char* code;
    const char* text;
    bool bad;
    Fix fix;
    uint8_t id;
} Code;

void pc_init(Pc* p);
void pc_reset_peaks(Pc* p);
// Takes one line from the PC, without the line ending. Returns true if it was a good reading.
bool pc_parse(Pc* p, char* line);
const char* pc_fix_text(Fix fix);
PartKind part_kind(const Part* part);
void update_line(Pc* p, char kind, const char* s);
bool pc_read_int(const char** s, int32_t* out);
size_t air_pack(const uint8_t* in, size_t n, uint8_t* out);
void air_line(Pc* p, char kind, const char* s);
size_t air_reply(Air* a, const Pc* p, const uint8_t* screen, uint8_t turn, uint8_t* out);
int update_decode(const char* s, uint8_t* out, int max);
// These do the saving. They live in pc_scanner.c.
bool update_io_begin(void* io);
bool update_io_write(void* io, const uint8_t* data, size_t n);
void update_io_cancel(void* io);
void pc_defaults(Pc* p);
bool pc_settings_ok(const uint8_t* set);
// Which setting is on a row of the Settings page
#define FOLDERS 5
// How many rows a folder has. Folder 0 is the list of folders.
uint8_t pc_rows(uint8_t folder);
Setting pc_row(uint8_t folder, uint8_t row);
// The OK button: opens a folder or changes a setting
void pc_open(Pc* p);
// The back button. Returns false if there's no folder to leave.
bool pc_close(Pc* p);

// The screen saver. Call saver_tick all the time, and saver_key for every button. It returns true if
// the button was only for waking up.
#define SAVERS 5
void saver_start(Pc* p);
void saver_tick(Pc* p);
bool saver_key(Pc* p, bool press, bool release);
// True once it's time to switch the backlight off
bool saver_dark(const Pc* p);
void saver_draw(Canvas* c, const Pc* p);
void pc_boot_end(Pc* p);
// Once a frame: keeps the start-up screen going, and holds it until the PC said what it is
void pc_boot_tick(Pc* p);
// Moves a setting to its next choice
void pc_next(Pc* p, Setting s);
// The limit as a number, or 0 if that warning is off
int pc_limit(const Pc* p, Warn w);
// Call once for each new reading
void pc_check(Pc* p);
void pc_warn_test(Pc* p);
bool pc_flashing(const Pc* p);
// True from the start of a game until its recap is closed. Nothing may cover the screen then.
bool pc_playing(const Pc* p);
// A few letters for the title bar instead of a full warning while playing, or NULL
const char* pc_tip(const Pc* p);
// Lets old warnings go. Call it every frame.
void pc_warn_age(Pc* p);
uint8_t pc_codes(const Pc* p, Code* out, uint8_t max);
// Hides a code for a while, like clearing it with a scanner. It's back later if it isn't fixed.
void pc_clear(Pc* p, const Code* code);
void pc_unclear(Pc* p);
// How many codes would be showing if they hadn't been cleared
uint8_t pc_cleared(const Pc* p);
int32_t drive_codes(const Pc* p);
// Lists the codes that are showing. Returns how many, and which row is selected: the one after the
// last code is "Clear all".
uint8_t drive_list(const Pc* p, uint8_t ids[CAR_CODES], uint8_t* row);
// Moves up or down the list. Returns false if there's nowhere to go, so the button can change views.
bool drive_scroll(Pc* p, int by, bool held);
// Clears the selected code, or all of them
void drive_clear(Pc* p);
// Up or down on the dashboard: moves through the codes first, then to another screen
void drive_turn(Pc* p, int by, bool held);
void pc_draw(Canvas* c, const Pc* p);
float pc_sine(float a);
void drive_reset(Drive* d);
bool drive_line(Pc* p, const char* s);
bool drive_shift(const Pc* p);
// Fast is 1, because that's what "On" was before there were two
#define SHAKE_FAST 1
#define SHAKE_SLOW 2
// How hard the car is pulling: 0 (not much) to 3 (very)
int drive_pull(const Pc* p);
// Beats a minute for the shift light: 150 where it comes on, 300 at the limiter
int drive_bpm(const Pc* p);
// True while the shift light is lit. It flashes, so that's half the time that drive_shift is true.
bool drive_flash(const Pc* p);
// Beats a minute for the speed limit sign: 60 from 5 mph over, up to 300 at 20 mph over. After that
// it's 0 again, because flashing all the time is only distracting: the sign just stays dark.
int drive_sign_bpm(const Pc* p);
bool drive_sign_dark(const Pc* p);
// Tells the dashboard what time it is, in ms
void drive_tick(Pc* p, uint32_t now);
void force_line(Pc* p, const char* s);
void road_line(Pc* p, const char* s);
void place_line(Pc* p, const char* s);
void limit_line(Pc* p, const char* s);
void map_draw(Canvas* c, const Pc* p);
void brake_line(Pc* p, const char* s);
void engine_line(Pc* p, const char* s);
bool engine_fresh(const Pc* p);
int32_t engine_power(const Pc* p, bool metric);
bool engine_oil_low(const Pc* p);
Dial cluster_dial(const Pc* p, int which, bool metric);
void cluster_draw(Canvas* c, const Pc* p);
bool drive_metric(const Pc* p);
int32_t drive_shown(const Pc* p, int32_t cms);
int32_t drive_dial_top(const Drive* d);
int32_t drive_red_from(const Drive* d);
int brake_limit(const Pc* p, Heat heat);
// True while any brake is critical
bool brake_alarm(const Pc* p);
void brake_draw(Canvas* c, const Pc* p);
bool brake_hint(Canvas* c, const Pc* p, int x, int y, int w);
void nav_line(Pc* p, const char* s);
void route_line(Pc* p, const char* s);
NavState nav_state(const Pc* p);
// Meters to the next turn right now
int32_t nav_near(const Pc* p);
// True when there's something to say: a turn is close, or it's off the route
bool nav_soon(const Pc* p);
void nav_sign(Canvas* c, Turn turn, int x, int y);
const char* nav_name(Turn turn);
const char* nav_far(bool metric, char* s, size_t n, int32_t meters);
void nav_draw(Canvas* c, const Pc* p, bool metric, int ox, int oy);
bool nav_hint(Canvas* c, const Pc* p, bool metric, int x, int y, int w);
// True for a second after a crash
bool drive_jolting(const Pc* p);
// True while the dashboard is swinging because of the g-forces
bool drive_swinging(const Pc* p);
// Like canvas_draw_line, but it may start or end off the screen
void line_draw(Canvas* c, int x1, int y1, int x2, int y2);
// How far the crash shake and the leaning move things right now, to the right or down. Can be below zero.
int drive_heave(const Pc* p, bool down);
// True on the screens that shake
bool drive_shakes(const Pc* p);
// A USB or Bluetooth symbol, 7 dots wide and 9 high
void link_draw(Canvas* c, const Pc* p, int x, int y);
void drive_draw(Canvas* c, const Pc* p);
void crack_line(Pc* p, const char* s);
void crack_hit(Pc* p, int32_t force);
void crack_tick(Pc* p);
// Gives every piece of every crack to a function. The last number is how deep it is, 0 to 1.
typedef void (*CrackLine)(void* to, float x1, float y1, float x2, float y2, float deep);
void crack_walk(const Glass* g, uint32_t clock, CrackLine line, void* to);
void crack_draw(Canvas* c, const Pc* p);
void fx_line(Pc* p, const char* s);
void fx_tick(Pc* p, uint32_t gap);
void fx_clear(Fx* f);
// True while something moves
bool fx_busy(const Pc* p);
void fx_draw(Canvas* c, const Pc* p);
float fx_dice(uint32_t seed, uint32_t n);
float fx_wave(float a);
// How far down the water starts, and where a bubble is. False if it's not there right now.
// A drop that runs down the glass: where it is, and how long its trail is
bool fx_drop(const Fx* f, int leak, int n, uint32_t clock, float* x, float* y, float* r, float* trail);
// A puff of smoke, and how much of it is left. 1 is a new one.
float fx_puff(const Fx* f, int n, uint32_t clock, float* x, float* y, float* r);
float fx_surface(const Fx* f, float x, uint32_t clock);
bool fx_bubble(const Fx* f, int n, uint32_t clock, float* x, float* y, float* r);
void game_leave(Pc* p);
// Moves to the next page, or the one before. The game page only exists during a game and for the
// recap after it, and the BeamNG page only while BeamNG is open.
void pc_turn(Pc* p, int way);
void pc_offer(Pc* p);
// Opens a page by itself, unless someone is busy with something else
void pc_show_page(Pc* p, uint8_t page);
// The pages in the order of the arrow buttons
extern const uint8_t pc_order[PAGES];
// What the PC should send for the open screen, to put in the answer
const char* pc_wants(const Pc* p);
void zomb_line(Pc* p, const char* s);
bool zomb_live(const Pc* p);
void zomb_swap(Pc* p); // call it often
void zomb_pick(Pc* p, uint8_t view); // someone picked this screen
Led zomb_led(const Pc* p); // which color the light should be right now
bool zomb_key(Pc* p, ZKey k, bool hold); // returns true if it did something
int zomb_zoom(const Zomb* z);
void zomb_draw(Canvas* c, const Pc* p);
// Cuts a line off at the edges of the screen. Returns false if nothing is left.
bool map_cut(float* x1, float* y1, float* x2, float* y2);
// From ui.c
void pc_laptop_key(Pc* p); // the other half of the page
void ui_header(Canvas* c, const Pc* p, const char* title);
void ui_right(Canvas* c, int x, int y, const char* s);
void ui_mid(Canvas* c, int x, int y, const char* s);
void ui_fit(Canvas* c, int x, int y, int width, const char* s);
void ui_sign(Canvas* c, int x, int y);
// Call now and then with how full the Flipper is
void pc_battery(Pc* p, int percent, bool plugged);
// Draws a battery bar if the Flipper isn't plugged in, ending at x. Returns how wide it is.
int battery_draw(Canvas* c, const Pc* p, int x, int y);
bool pc_page_shown(const Pc* p, uint8_t page);
uint8_t recap_sheets(const Pc* p);
void trip_draw(Canvas* c, const Pc* p, uint8_t sheet);
void zomb_trip_draw(Canvas* c, const Pc* p, uint8_t sheet);
void extra_line(Pc* p, const char* s);
void trip_line(Pc* p, char kind, const char* s);
void pc_copy(char* to, const char* from, size_t size);
