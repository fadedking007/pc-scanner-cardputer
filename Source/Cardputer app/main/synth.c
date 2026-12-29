#include "synth.h"
#include <math.h>
#include <stddef.h>
#include <string.h>

typedef enum { Bell, Gong, Soft, Chip, Beep, Relay, Thunk, Laser, Motor } Kind;

typedef struct {
    uint16_t at; // ms after the start
    int8_t note; // half steps up from the pack's own note
    uint16_t ms; // how long it rings
    uint8_t level; // 0 to 100
    int8_t kind; // or -1 for the pack's own instrument
} Hit;

typedef struct {
    float hz;
    int8_t kind;
    Hit start[7], alarm[7], shift[3];
} Pack;

const char* const sound_pack_names[SOUND_PACKS] = {"Classic", "Munich", "Wolfsburg", "Stuttgart", "Tokyo", "Detroit", "Arcade", "Space"};
const char* const sound_pack_says[SOUND_PACKS] = {"bright bells", "warm soft gongs", "clean, simple", "deep and calm", "cheerful", "old ding ding", "8 bit games", "lasers"};

#define END {0, 0, 0, 0, 0}
static const Pack packs[SOUND_PACKS] = {
    {784, Bell,
     {{0, -7, 300, 60, -1}, {90, -3, 300, 60, -1}, {180, 0, 300, 60, -1}, {270, 5, 900, 75, -1}, END},
     {{0, 2, 160, 80, -1}, {170, 2, 160, 80, -1}, {340, 2, 160, 80, -1}, {510, 7, 500, 85, -1}, END},
     {{0, 17, 60, 80, Beep}, END}},
    {587, Gong,
     {{0, 0, 1500, 75, -1}, {0, 7, 1300, 35, -1}, {420, 4, 1700, 70, -1}, {420, 11, 1500, 30, -1}, {900, 9, 2200, 65, -1}, END},
     {{0, 5, 900, 90, -1}, {0, 12, 700, 40, -1}, {480, 5, 900, 90, -1}, {960, 5, 1300, 90, -1}, {960, 12, 900, 40, -1}, END},
     {{0, 14, 130, 90, Soft}, {0, 26, 90, 40, Soft}, END}},
    {698, Soft,
     {{0, 0, 350, 75, -1}, {230, 7, 350, 75, -1}, {460, 5, 1100, 80, -1}, {460, 12, 900, 35, -1}, END},
     {{0, 7, 220, 90, -1}, {260, 7, 220, 90, -1}, {520, 7, 220, 90, -1}, {780, 7, 600, 90, -1}, END},
     {{0, 19, 90, 85, Beep}, END}},
    {494, Gong,
     {{0, 0, 2200, 80, -1}, {60, 5, 2000, 45, -1}, {120, 12, 1900, 45, -1}, {700, 7, 2600, 70, -1}, {760, 16, 2200, 35, -1}, END},
     {{0, 12, 1000, 90, -1}, {600, 8, 1000, 90, -1}, {1200, 12, 1500, 90, -1}, END},
     {{0, 19, 150, 85, Bell}, END}},
    {880, Bell,
     {{0, 0, 200, 60, Chip}, {80, 4, 200, 55, -1}, {160, 9, 200, 55, -1}, {240, 7, 200, 55, -1}, {330, 12, 900, 70, -1}, {330, 16, 700, 40, -1}, END},
     {{0, 7, 120, 80, Chip}, {130, 12, 120, 80, Chip}, {300, 7, 120, 80, Chip}, {430, 12, 120, 80, Chip}, {600, 12, 400, 80, -1}, END},
     {{0, 14, 45, 80, Chip}, {60, 19, 60, 80, Chip}, END}},
    {1047, Bell,
     {{0, 0, 700, 85, -1}, {380, 0, 700, 85, -1}, {760, 0, 700, 85, -1}, {1140, 0, 1400, 85, -1}, END},
     {{0, 0, 260, 90, -1}, {260, 0, 260, 90, -1}, {520, 0, 260, 90, -1}, {780, 0, 260, 90, -1}, {1040, 0, 260, 90, -1}, {1300, 0, 700, 90, -1}, END},
     {{0, -12, 130, 95, Beep}, END}},
    {523, Chip,
     {{0, 0, 80, 70, -1}, {80, 7, 80, 70, -1}, {160, 12, 80, 70, -1}, {240, 16, 80, 70, -1}, {320, 19, 80, 70, -1}, {400, 24, 350, 75, -1}, END},
     {{0, 12, 90, 80, -1}, {100, 6, 90, 80, -1}, {200, 12, 90, 80, -1}, {300, 6, 90, 80, -1}, {400, 12, 90, 80, -1}, {500, 6, 200, 80, -1}, END},
     {{0, 19, 40, 80, -1}, {45, 24, 60, 80, -1}, END}},
    {659, Laser,
     {{0, 24, 500, 60, -1}, {250, 12, 1600, 55, Gong}, {330, 19, 1500, 45, Gong}, {410, 26, 1400, 40, Gong}, END},
     {{0, 24, 220, 85, -1}, {240, 24, 220, 85, -1}, {480, 24, 400, 85, -1}, END},
     {{0, 31, 110, 85, -1}, END}},
};

// These are the same tune in every pack, played on its own instrument
static const Hit common[SoundCount][7] = {
    [SoundClick] = {{0, 12, 14, 30, Relay}, END},
    [SoundBack] = {{0, 5, 16, 30, Relay}, END},
    [SoundLeft] = {{0, 7, 260, 75, -1}, {140, 0, 600, 80, -1}, END},
    [SoundRight] = {{0, 0, 260, 75, -1}, {140, 7, 600, 80, -1}, END},
    [SoundTurn] = {{0, 4, 260, 75, -1}, {160, 4, 500, 75, -1}, END},
    [SoundThere] = {{0, 0, 300, 65, -1}, {130, 4, 300, 65, -1}, {260, 7, 300, 65, -1}, {390, 12, 1200, 80, -1}, {390, 16, 1000, 40, -1}, END},
    [SoundDone] = {{0, 5, 220, 65, -1}, {100, 12, 600, 75, -1}, END},
    [SoundLow] = {{0, 0, 350, 75, -1}, {220, -5, 800, 80, -1}, END},
    [SoundHot] = {{0, 9, 180, 90, -1}, {150, 9, 180, 90, -1}, {300, 14, 500, 95, -1}, END},
    [SoundTick] = {{0, 2, 22, 100, Relay}, {0, -4, 34, 60, Thunk}, {7, 9, 10, 40, Relay}, END},
    [SoundTock] = {{0, -4, 22, 80, Relay}, {0, -9, 34, 55, Thunk}, END},
    [SoundEngine] = {{0, 0, 1900, 95, Motor}, {60, 0, 40, 60, Relay}, END},
    [SoundLimit] = {{0, 7, 400, 80, -1}, {260, 7, 700, 80, -1}, END},
    [SoundPlug] = {{0, 0, 160, 60, -1}, {90, 7, 500, 70, -1}, END},
    [SoundUnplug] = {{0, 7, 160, 60, -1}, {90, 0, 400, 60, -1}, END},
    [SoundPair] = {{0, 0, 160, 60, -1}, {110, 5, 160, 60, -1}, {220, 9, 600, 70, -1}, END},
};

typedef struct {
    int wait, at, total; // in samples
    float step, a, b, level, low;
    int8_t kind;
    uint32_t noise;
} Voice;
#define VOICES 12
static Voice voice[VOICES];
static float wave[1025];

static inline float sine(float turn) { // 1 is all the way around
    turn = (turn - (int)turn) * 1024;
    int i = (int)turn;
    return wave[i] + (wave[i + 1] - wave[i]) * (turn - i);
}

void synth_play(uint8_t pack, Sound what) {
    if(!wave[256])
        for(int i = 0; i <= 1024; i++) wave[i] = sinf(i * 6.2831853f / 1024);
    if(pack >= SOUND_PACKS || what >= SoundCount) return;
    const Pack* p = &packs[pack];
    const Hit* h = what == SoundStart ? p->start : what == SoundAlarm ? p->alarm : what == SoundShift ? p->shift : common[what];
    const float base = what == SoundTick || what == SoundTock ? 700 : p->hz; // a relay sounds the same in every car
    for(; h->ms; h++) {
        Voice* v = &voice[0]; // a free one, or the one that's the closest to done
        for(int i = 0; i < VOICES; i++) {
            if(!voice[i].total) {
                v = &voice[i];
                break;
            }
            if(voice[i].total + voice[i].wait - voice[i].at < v->total + v->wait - v->at) v = &voice[i];
        }
        memset(v, 0, sizeof(*v));
        v->kind = h->kind < 0 ? p->kind : h->kind;
        v->wait = h->at * (SYNTH_RATE / 1000);
        v->total = h->ms * (SYNTH_RATE / 1000);
        v->step = base * powf(2, h->note / 12.0f) / SYNTH_RATE;
        v->level = h->level / 100.0f;
        v->noise = 12345 + h->note * 77 + h->at;
    }
}

static float hiss(Voice* v) {
    v->noise = v->noise * 1664525u + 1013904223u;
    return (int32_t)v->noise / 2147483648.0f;
}

static float sound_of(Voice* v) {
    float t = (float)v->at / v->total, left = 1 - t, a, k;
    float in = v->at < 72 ? v->at / 72.0f : 1;
    switch(v->kind) {
    case Bell: // one wave bending another, less and less
        v->a += v->step;
        v->b += v->step * 3.5f;
        k = left * left * left;
        return in * k * sine(v->a + 4 + 0.35f * k * sine(v->b));
    case Gong: // slow, with the odd high part of real metal that's gone first
        v->a += v->step;
        v->b += v->step * 2.756f;
        k = left * left;
        in = v->at < 240 ? v->at / 240.0f : 1;
        return in * (0.72f * k * sine(v->a) + 0.2f * k * k * sine(v->a * 2) + 0.22f * k * k * k * sine(v->b));
    case Soft: // like a flute
        v->a += v->step;
        in = v->at < 360 ? v->at / 360.0f : 1;
        k = left < 0.5f ? left * 2 : 1;
        return in * k * k * (0.75f * sine(v->a) + 0.18f * sine(v->a * 2) + 0.07f * sine(v->a * 3));
    case Chip: // a square, with soft edges
        v->a += v->step;
        a = sine(v->a) * 5;
        a = a > 1 ? 1 : a < -1 ? -1 : a;
        return in * (left > 0.3f ? 1 : left / 0.3f) * 0.5f * a;
    case Beep:
        v->a += v->step;
        return in * (left > 0.2f ? 1 : left * 5) * (0.8f * sine(v->a) + 0.25f * sine(v->a * 3));
    case Relay: // the little switch that makes a turn signal click
        v->a += v->step * 3.2f;
        v->low += (hiss(v) - v->low) * 0.5f;
        k = left * left * left * left;
        return k * (0.6f * v->low + 0.55f * sine(v->a));
    case Thunk:
        v->a += v->step * (0.5f + left * 0.7f);
        return in * left * left * sine(v->a);
    case Laser: // falls down fast
        v->a += v->step * (0.35f + 0.65f * left * left);
        v->b += 11.0f / SYNTH_RATE;
        return in * left * sine(v->a + 4 + 0.12f * sine(v->b));
    default: { // an engine that turns over, catches, revs up once and fades away
        float hz = t < 0.32f ? 26 + 8 * sine(t * 14) : t < 0.5f ? 40 + (t - 0.32f) * 700 : t < 0.62f ? 166 - (t - 0.5f) * 500 : 106 - (t - 0.62f) * 80;
        float power = t < 0.32f ? 0.35f + 0.25f * sine(t * 14) : 0.95f;
        v->a += hz / SYNTH_RATE;
        a = 0;
        for(int i = 1; i <= 7; i++) a += sine(v->a * i * 1.5f) * (i == 2 || i == 4 ? 1.0f : 0.55f) / (1 + i * 0.12f);
        v->low += (hiss(v) - v->low) * 0.25f;
        a = a * 0.42f + v->low * 0.5f * (0.4f + 0.6f * sine(v->a));
        a = a > 1 ? 1 : a < -1 ? -1 : a;
        return in * power * (t > 0.75f ? (1 - t) * 4 : 1) * a;
    }
    }
}

bool synth_render(int16_t* to, int count, float loud) {
    bool any = false;
    for(int n = 0; n < count; n++) {
        float sum = 0;
        for(int i = 0; i < VOICES; i++) {
            Voice* v = &voice[i];
            if(!v->total) continue;
            any = true;
            if(v->wait) {
                v->wait--;
                continue;
            }
            sum += sound_of(v) * v->level;
            if(++v->at >= v->total) v->total = 0;
        }
        sum *= loud;
        // Too loud gets rounded off instead of cut
        sum = sum > 1.5f ? 1 : sum < -1.5f ? -1 : sum - sum * sum * sum * 4 / 27;
        to[n] = (int16_t)(sum * 32000);
    }
    return any;
}
