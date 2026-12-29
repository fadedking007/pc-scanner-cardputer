// Shows this app's screen on the PC over Bluetooth. The PC asks for one piece at a time.
#include "pc.h"
#include <string.h>

// Squeezes repeats: a byte under 128 means "that many plus one follow as they are", and over 128
// means "repeat the next byte 257 minus that many times"
size_t air_pack(const uint8_t* in, size_t n, uint8_t* out) {
    size_t o = 0, i = 0;
    while(i < n) {
        size_t run = 1;
        while(i + run < n && run < 128 && in[i + run] == in[i]) run++;
        if(run >= 3) {
            out[o++] = 257 - run;
            out[o++] = in[i];
            i += run;
            continue;
        }
        size_t start = i;
        while(i < n && i - start < 128) {
            if(i + 2 < n && in[i] == in[i + 1] && in[i] == in[i + 2]) break;
            i++;
        }
        out[o++] = i - start - 1;
        memcpy(out + o, in + start, i - start);
        o += i - start;
    }
    return o;
}

// "Z,token,piece,fresh" asks for a piece of the screen, "B,key,long" presses a button
void air_line(Pc* p, char kind, const char* s) {
    int32_t v[3] = {0};
    int want = kind == 'Z' ? 3 : 2;
    for(int i = 0; i < want; i++) {
        if(!pc_read_int(&s, &v[i]) || v[i] < 0 || v[i] > 255) return;
        if(*s != (i == want - 1 ? 0 : ',')) return;
        s++;
    }
    if(kind == 'Z') {
        p->air_token = v[0];
        p->air_piece = v[1];
        p->air_fresh = v[2];
        p->air_ask = true;
    } else if(v[0] < 6) {
        p->remote = 1 + v[0] + (v[1] ? 8 : 0);
    }
}

// Writes token, piece number, how many pieces there are, size, then the piece itself.
// If nothing on the screen has changed, there are no pieces.
size_t air_reply(Air* a, const Pc* p, const uint8_t* screen, uint8_t turn, uint8_t* out) {
    if(p->air_piece == 0) {
        if(!p->air_fresh && a->has && memcmp(a->snap, screen, 1024) == 0) {
            a->size = 0;
        } else {
            memcpy(a->snap, screen, 1024);
            a->has = true;
            a->turn = turn & 3;
            a->size = air_pack(a->snap, 1024, a->pack);
        }
    }
    size_t pieces = (a->size + AIR_PIECE - 1) / AIR_PIECE, at = p->air_piece * AIR_PIECE;
    size_t n = at >= a->size ? 0 : a->size - at < AIR_PIECE ? a->size - at : AIR_PIECE;
    out[0] = p->air_token;
    out[1] = p->air_piece;
    out[2] = pieces | a->turn << 4;
    out[3] = n;
    memcpy(out + 4, a->pack + at, n);
    return n + 4;
}
