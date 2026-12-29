// The battery. There's no gauge chip in the Cardputer Adv, only its voltage, so everything else is worked out from that.
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef enum { PowerNone, PowerUsing, PowerCharging, PowerFull, PowerStuck } PowerState;

typedef struct { // what's remembered while it's off
    float percent; // the last charge
    float used; // how much has been charged in all, in full batteries
    float scale; // how much more or less it really takes than the guess
    uint16_t low_mv, high_mv; // the most it's ever been at
} PowerKept;

#define POWER_POINTS 90
typedef struct {
    PowerKept kept;
    PowerState state;
    float mv; // smoothed
    float ma; // going out, or in while charging. A guess that gets better.
    float percent;
    int shown; // what the screen says. It never goes the wrong way.
    int minutes; // until empty or full, or -1
    bool wall; // on a charger that isn't a computer
    float before; // the voltage when that was plugged in
    float slow; // a slower average, to tell which way it's going
    float since_mv; // at the start of this charge, to see if it helps
    uint32_t in_state; // ms
    uint32_t flat; // ms that it's been full and not going up
    uint32_t empty; // ms below what's safe
    float run_from, run_ms, run_guess; // to compare the guess with what really happened
    uint8_t history[POWER_POINTS]; // percent, one every 2 minutes
    int points;
    uint32_t history_ms;
    bool started;
} Power;

void power_init(Power* w, const PowerKept* kept);
// Every now and then: the time since the last one, the voltage, if there's a computer on the cable, and what the
// screen and so on should be using
void power_step(Power* w, uint32_t ms, int mv, bool usb, float load_ma);
bool power_empty(const Power* w); // time to switch off, before it hurts the battery
void power_draw(const Power* w);
void power_icon(const Power* w, int x, int y); // the little one, ending at x
