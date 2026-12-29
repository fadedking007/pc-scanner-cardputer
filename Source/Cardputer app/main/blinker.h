// The turn signal's click. The PC's messages come at uneven times and sometimes not for a moment, so following
// them stutters. This keeps its own beat instead, and only uses the messages to learn the speed and stay in step.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define BLINK_LAG 45 // ms behind the car, so that it already knows if the light really came on

typedef struct {
    bool running, on; // on: lit right now, by our own beat
    bool was_lit, doubt; // doubt: it should have come on again, but hasn't yet
    float half; // ms that it's on, and the same for off
    uint32_t next; // when it changes
    uint32_t rose, line; // the last time it came on (0 if that's not sure) and the last message
} Blinker;

// Returns 1 for a tick, -1 for a tock, or 0. fresh means a message just came in, and lit is what it said.
int blinker_step(Blinker* b, uint32_t now, bool fresh, bool lit);
