#include "blinker.h"

int blinker_step(Blinker* b, uint32_t now, bool fresh, bool lit) {
    if(b->half < 200 || b->half > 700) b->half = 400;
    int say = 0;
    if(fresh) {
        uint32_t wait = now - b->line;
        b->line = now;
        if(lit != b->was_lit) {
            b->was_lit = lit;
            if(!b->running && lit) { // someone just used it
                b->running = b->on = true;
                b->doubt = false;
                b->next = now + (uint32_t)b->half + BLINK_LAG;
                b->rose = wait < 60 ? now : 0;
                return 1;
            }
            // After a wait nobody knows when it really changed, so only the others count
            if(b->running && wait < 60) {
                if(lit) {
                    // From one time coming on to the next is exactly one blink
                    float took = now - b->rose;
                    if(b->rose && took > b->half * 1.4f && took < b->half * 2.7f) b->half += (took / 2 - b->half) * 0.35f;
                    b->rose = now;
                }
                // Nudge our beat towards the car's: the change that's coming up, or the one that just was
                int32_t off = (int32_t)(now + BLINK_LAG - b->next);
                if(b->on == lit) off += (int32_t)b->half;
                if(!lit && b->on && off < -110) { // switched off in the middle of a blink
                    b->on = false;
                    b->next = now + (uint32_t)b->half;
                    return -1;
                }
                if(off > -200 && off < 200) b->next += off / 3;
            } else if(lit)
                b->rose = 0;
        }
    }
    if(b->running && (int32_t)(now - b->next) >= 0) {
        bool stale = now - b->line > 50;
        if(now - b->line > 1500) { // the PC or the game is gone
            b->running = b->on = false;
            return 0;
        }
        if(!b->on && (!stale || b->doubt) && !b->was_lit) { // it should be lit by now, so it's a bit slower than we thought, or switched off
            b->doubt = true;
            if(now - b->next > 170) b->running = b->doubt = false;
            return 0;
        }
        b->doubt = false;
        b->on = !b->on;
        if(now - b->next > 25) b->next = now;
        b->next += (uint32_t)b->half;
        if((int32_t)(now - b->next) >= 0) b->next = now + (uint32_t)b->half;
        say = b->on ? 1 : -1;
    }
    return say;
}
