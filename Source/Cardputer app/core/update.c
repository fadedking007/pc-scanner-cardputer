// Takes in a new version of this app from the PC, a piece at a time.
#include "pc.h"
#include <stdlib.h>
#include <string.h>
#include "parts.h"

static int digit64(char c) {
    if(c >= 'A' && c <= 'Z') return c - 'A';
    if(c >= 'a' && c <= 'z') return c - 'a' + 26;
    if(c >= '0' && c <= '9') return c - '0' + 52;
    return c == '+' ? 62 : c == '/' ? 63 : -1;
}

static int digit16(char c) {
    return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
}

// Returns how many bytes came out, or -1 if the text is wrong or doesn't fit
int update_decode(const char* s, uint8_t* out, int max) {
    int n = 0, bits = 0, pad = 0;
    uint32_t v = 0;
    size_t len = strlen(s);
    if(!len || len % 4) return -1;
    for(; *s; s++) {
        if(*s == '=') {
            if(++pad > 2) return -1;
            continue;
        }
        int d = digit64(*s);
        if(d < 0 || pad) return -1;
        v = v << 6 | d;
        bits += 6;
        if(bits >= 8) {
            bits -= 8;
            if(n == max) return -1;
            out[n++] = v >> bits & 255;
        }
    }
    return n;
}

PartKind part_kind(const Part* part) {
    if(!part->size) return PartDone;
    for(size_t i = 0; i < sizeof(own_parts) / sizeof(own_parts[0]); i++) {
        if(strcmp(own_parts[i].name, part->name) != 0) continue;
        return own_parts[i].sum == part->sum && own_parts[i].size == part->size ? PartSame : PartChanged;
    }
    return PartNew;
}

// "U,place,total,name,size,sum" comes before the update and is one of the files in it
static void part_line(Update* u, const char* s) {
    int32_t at, total, size, sum;
    if(!pc_read_int(&s, &at) || *s++ != ',' || !pc_read_int(&s, &total) || *s++ != ',') return;
    const char* comma = strchr(s, ',');
    if(!comma || comma == s || comma - s >= (int)sizeof(u->part[0].name)) return;
    const char* rest = comma + 1;
    if(!pc_read_int(&rest, &size) || *rest++ != ',' || !pc_read_int(&rest, &sum) || *rest) return;
    if(total < 1 || total > PARTS || at < 0 || at >= total || size < 0 || sum < 0 || sum > 65535) return;
    if(!at || total != u->parts) {
        u->parts = total;
        u->have = 0;
    }
    Part* part = &u->part[at];
    memset(part->name, 0, sizeof(part->name));
    memcpy(part->name, s, comma - s);
    part->size = size;
    part->sum = sum;
    u->have |= 1UL << at;
}

#ifdef PC_COLOR
#define UPDATE_MOST 3000000
#else
#define UPDATE_MOST 300000
#endif

// "W,size,md5" starts, "F,position,data" is a piece, "E,1" ends
void update_line(Pc* p, char kind, const char* s) {
    Update* u = &p->update;
    if(kind == 'U') {
        if(u->state == UpdateOff) part_line(u, s);
    } else if(kind == 'W') {
        char* end;
        unsigned long size = strtoul(s, &end, 10);
        if(u->state == UpdateReceiving) update_io_cancel(p->io);
        u->state = UpdateOff;
        if(size < 1024 || size > UPDATE_MOST || *end != ',' || strlen(++end) != 32) return;
        for(int i = 0; i < 16; i++) {
            int a = digit16(end[i * 2]), b = digit16(end[i * 2 + 1]);
            if(a < 0 || b < 0) return;
            u->md5[i] = a * 16 + b;
        }
        if(!update_io_begin(p->io)) return;
        u->size = size;
        u->got = 0;
        u->state = UpdateReceiving;
        p->job = JobIdle;
    } else if(kind == 'F' && u->state == UpdateReceiving) {
        char* end;
        uint8_t data[150];
        unsigned long at = strtoul(s, &end, 10);
        // Pieces that were sent twice or arrive too early are skipped. The PC looks at how far
        // this got, and sends again from there.
        if(*end != ',' || at != u->got) return;
        int n = update_decode(end + 1, data, sizeof(data));
        if(n <= 0 || u->got + n > u->size) return;
        if(!update_io_write(p->io, data, n)) {
            update_io_cancel(p->io);
            u->state = UpdateFailed;
            return;
        }
        u->got += n;
    } else if(kind == 'E' && u->state == UpdateReceiving && u->got == u->size) {
        u->state = UpdateChecking;
    }
}
