#include "pc.h"
#include <stdio.h>
#include <string.h>

void pc_init(Pc* p) {
    memset(p, 0, sizeof(*p));
    for(int i = 0; i < VCount; i++) p->v[i] = p->peak[i] = NONE;
    p->battery = p->gpu_temp = p->gpu_use = NONE;
    pc_defaults(p);
}

void pc_reset_peaks(Pc* p) {
    memcpy(p->peak, p->v, sizeof(p->peak));
}

void pc_copy(char* to, const char* from, size_t size) {
    size_t n = 0;
    for(; *from && n + 1 < size; from++)
        if(*from >= 32 && *from < 127) to[n++] = *from;
    to[n] = 0;
}

bool pc_read_int(const char** s, int32_t* out) {
    const char* c = *s;
    bool neg = *c == '-';
    if(neg) c++;
    if(*c < '0' || *c > '9') return false;
    int32_t n = 0;
    while(*c >= '0' && *c <= '9') {
        if(n > 99999999) return false;
        n = n * 10 + (*c++ - '0');
    }
    *out = neg ? -n : n;
    *s = c;
    return true;
}

static int hex(char c) {
    return c >= '0' && c <= '9' ? c - '0' : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}

// Opens a page by itself, unless that's switched off or something more important is going on
void pc_show_page(Pc* p, uint8_t page) {
    if(!p->set[SetGame] || p->job != JobIdle || p->page == PAGE_SETTINGS || p->page == page) return;
    if(p->page != PAGE_GAME && p->page != PAGE_DRIVE && p->page != PAGE_ZOMB) p->game.page_was = p->page;
    p->page = page;
}

// Goes back to whatever was open before the game
void game_leave(Pc* p) {
    p->game.recap = false;
    p->page = p->game.page_was;
}

// "M,seconds,name" while a game runs, or "M,-1," when none is.
// "R,number,minutes,cpu temp,gpu temp,cpu,gpu,watts,name" once it ends.
static void game_line(Pc* p, char kind, const char* s) {
    Game* g = &p->game;
    int32_t v[7];
    int want = kind == 'M' ? 1 : 7;
    for(int i = 0; i < want; i++) {
        if(!pc_read_int(&s, &v[i]) || *s != ',') return;
        s++;
    }
    if(kind == 'M') {
        bool was = g->on;
        g->on = v[0] >= 0;
        g->secs = v[0];
        if(g->on) pc_copy(g->name, s, sizeof(g->name));
        if(g->on && !was) {
            g->recap = false;
            drive_reset(&p->drive);
            pc_show_page(p, PAGE_GAME);
        }
        if(!g->on && !g->recap && (p->page == PAGE_GAME || (was && (p->page == PAGE_DRIVE || p->page == PAGE_ZOMB)))) game_leave(p);
        return;
    }
    if(v[0] == g->id) return; // each one is sent a few times
    g->id = v[0];
    g->mins = v[1];
    g->cpu_temp = v[2];
    g->gpu_temp = v[3];
    g->cpu = v[4];
    g->gpu = v[5];
    g->watts = v[6];
    pc_copy(g->last, s, sizeof(g->last));
    g->recap = true;
    g->sheet = 0;
    g->on = false;
    g->ping = p->set[SetGame];
    pc_show_page(p, PAGE_GAME);
}

bool pc_parse(Pc* p, char* line) {
    // Lines look like "S,12,55,...*7F". The number after * is every other byte XORed together.
    char* star = strrchr(line, '*');
    if(!star || star == line || strlen(star) != 3) {
        p->bad++;
        return false;
    }
    uint8_t sum = 0;
    for(const char* c = line; c < star; c++) sum ^= (uint8_t)*c;
    int hi = hex(star[1]), lo = hex(star[2]);
    if(hi < 0 || lo < 0 || sum != hi * 16 + lo || line[1] != ',') {
        p->bad++;
        return false;
    }
    *star = 0;
    p->valid++;
    const char* s = line + 2;
    switch(line[0]) {
    case 'H':
        pc_copy(p->host, s, sizeof(p->host));
        return false;
    case 'C':
        pc_copy(p->cpu, s, sizeof(p->cpu));
        return false;
    case 'G':
        pc_copy(p->gpu, s, sizeof(p->gpu));
        return false;
    case 'g': { // what the graphics card did last, in case it was asleep already when the app was opened
        int32_t temp, use;
        if(!pc_read_int(&s, &temp) || *s++ != ',' || !pc_read_int(&s, &use) || *s) return false;
        if(p->gpu_temp == NONE && temp > 0 && temp <= 125) p->gpu_temp = temp;
        if(p->gpu_use == NONE && use > 0 && use <= 100) p->gpu_use = use;
        return false;
    }
    case 'Q': // how it gets its temperatures
        pc_copy(p->temps, s, sizeof(p->temps));
        return false;
    case 'A': { // the PC did what was asked
        int32_t id;
        if(pc_read_int(&s, &id) && !*s && p->job == JobSending && id == p->job_id) {
            p->job = JobDone;
            p->job_frame = p->frame;
        }
        return false;
    }
    case 'D':
        if(drive_line(p, s) && !p->driving) {
            p->driving = true;
            pc_show_page(p, PAGE_DRIVE);
        }
        return false;
    case 'N': // 0 BeamNG isn't open, 1 it's not sending, 2 the port is taken
        if(s[0] >= '0' && s[0] <= '2' && !s[1]) {
            p->drive.state = s[0] - '0';
            if(p->drive.state == DriveClosed) {
                p->driving = false;
                p->drive.count = 0;
                memset(&p->drive.brakes, 0, sizeof(p->drive.brakes));
                memset(&p->drive.engine, 0, sizeof(p->drive.engine));
                memset(&p->drive.nav, 0, sizeof(p->drive.nav));
                p->drive.extra = false;
                p->drive.lamps = p->drive.codes = p->drive.redline = 0;
                if(p->page == PAGE_DRIVE)
                    p->page = pc_page_shown(p, PAGE_GAME) ? PAGE_GAME : p->game.page_was;
            }
        }
        return false;
#ifdef PC_COLOR
    case 'l':
        land_line(s);
        return false;
#endif
    case 'Y':
        road_line(p, s);
        return false;
    case 'V': { // seconds since the mouse or keyboard was used
        int32_t idle;
        if(pc_read_int(&s, &idle) && !*s && idle >= 0 && idle < 1000000) {
            p->idle = idle;
            p->idle_when = p->drive.clock;
            p->idle_known = true;
        }
        return false;
    }
    case 'b':
        brake_line(p, s);
        return false;
    case 'e':
        engine_line(p, s);
        return false;
    case 'n':
        nav_line(p, s);
        return false;
    case 'r':
        route_line(p, s);
        return false;
    case 'J':
        limit_line(p, s);
        return false;
    case 'O':
        place_line(p, s);
        return false;
    case 'P':
        force_line(p, s);
        return false;
    case 'I':
        extra_line(p, s);
        return false;
    case 'w':
        crack_line(p, s);
        return false;
    case 'f':
        fx_line(p, s);
        return false;
    case 'o': { // the laptop's battery
        int32_t b[11];
        for(int i = 0; i < 11; i++) {
            if(!pc_read_int(&s, &b[i])) return false;
            if(b[i] < -100 || b[i] > 32000) b[i] = -1;
            if(!i && b[0] <= 0) break;
            if(*s == ',') s++;
        }
        Laptop* l = &p->laptop;
        if(b[0] <= 0 || b[0] > LapWeak || b[1] < 0 || b[1] > 100) {
            l->state = LapNone;
            if(p->page == PAGE_LAPTOP) p->page = 0;
            return false;
        }
        l->state = b[0];
        l->percent = b[1];
        l->watts = b[2];
        l->left = b[3];
        l->now = b[4];
        l->full = b[5];
        l->design = b[6];
        l->volts = b[7];
        l->cycles = b[8];
        l->mins = b[9] < 0 ? 0 : b[9];
        l->change = b[10];
        return false;
    }
    case 'z':
        zomb_line(p, s);
        return false;
    case 'T':
    case 'K':
        trip_line(p, line[0], s);
        return false;
    case 'L': // a new version of PC Scanner is ready
        if(strlen(s) >= sizeof(p->offer) || strspn(s, "0123456789.") != strlen(s) || !*s) return false;
        pc_copy(p->offer, s, sizeof(p->offer));
        p->offered = true;
        return false;
    case 'M':
    case 'R':
        game_line(p, line[0], s);
        return false;
    case 'Z':
    case 'B':
        air_line(p, line[0], s);
        return false;
    case 'U':
    case 'W':
    case 'F':
    case 'E':
        update_line(p, line[0], s);
        return false;
    case 'X':
        if(s[0] == '1' && !s[1]) p->leave = true;
        return false;
    case 'S':
        break;
    default:
        return false;
    }
    int32_t v[VCount];
    for(int i = 0; i < VCount; i++) {
        if(!pc_read_int(&s, &v[i]) || *s != (i == VCount - 1 ? 0 : ',')) {
            p->bad++;
            return false;
        }
        s++;
        if(v[i] < 0) v[i] = NONE;
    }
    static const uint8_t percents[] = {VCpu, VGpu, VRam, VDiskBusy, VDiskFull, VFan, VBattery};
    for(size_t i = 0; i < sizeof(percents); i++)
        if(v[percents[i]] > 100) v[percents[i]] = 100;
    if(v[VCpuTemp] > 125) v[VCpuTemp] = NONE; // sensor nonsense
    if(v[VGpuTemp] > 125) v[VGpuTemp] = NONE;
    memcpy(p->v, v, sizeof(v));
    if(v[VGpuTemp] > 0) p->gpu_temp = v[VGpuTemp];
    if(v[VGpu] > 0) p->gpu_use = v[VGpu];
    for(int i = 0; i < VCount; i++)
        if(v[i] > p->peak[i]) p->peak[i] = v[i];

    if(p->hist_n == HIST) {
        for(int k = 0; k < 4; k++) memmove(p->hist[k], p->hist[k] + 1, HIST - 1);
        p->hist_n--;
    }
    p->hist[0][p->hist_n] = v[VCpu];
    p->hist[1][p->hist_n] = v[VGpu];
    p->hist[2][p->hist_n] = v[VCpuTemp];
    p->hist[3][p->hist_n] = v[VGpuTemp];
    p->hist_n++;
    p->lines++;
    if(!p->live && p->set[SetBoot]) {
        p->booting = true;
        p->boot_frame = p->frame;
        p->boot_wait = 0;
    }
    p->live = true;
    return true;
}

static const uint8_t set_default[SetCount] = {0, 0, 0, 0, 0, 1, 1, 1, 1, 3, 3, 3, 3, 1, 1, 0, 1, 2, 1, 1, 1, 0, 1, 1, 1, 1, 0, 2, 1, 1, 2, 1, 1, 1, 1, 1, 2, 3, 2, 2, 3, 1, 1, 1, 0};
static const uint8_t set_choices[SetCount] = {3, 2, 3, 3, 2, 2, 2, 2, 2, 6, 6, 5, 5, 2, 2, 3, 2, 4, 2, 3, 2, 2, 2, SAVERS + 1, 4, 3, 2, 6, 6, 3, 4, 2, 2, 2, 2, 2, 3, 5, 5, 5, 5, 2, 2, 2, 2};

void pc_defaults(Pc* p) {
    memcpy(p->set, set_default, sizeof(p->set));
}

bool pc_settings_ok(const uint8_t* set) {
    for(int i = 0; i < SetCount; i++)
        if(set[i] >= set_choices[i]) return false;
    return true;
}

static void warn_reset(Pc* p) {
    memset(p->over, 0, sizeof(p->over));
    memset(p->under, 0, sizeof(p->under));
    p->latched = p->warn = 0;
    p->testing = false;
}

static const uint8_t folder_rows[FOLDERS][17] = {
    {SetLight, SetDark, SetFlip, SetBoot, SetSaver, SetSaverAfter, SetShow, SetNone},
    {SetTemps, SetReturn, SetGame, SetNone},
    {SetSpeed, SetLimit, SetTurns, SetRoute, SetShift, SetShake, SetLean, SetCrash, SetCracks, SetFire, SetWater, SetSmoke, SetPlace, SetBrakes, SetBrakeHot, SetBrakeCritical, SetNone},
    {SetZOpen, SetSwap, SetSwapLight, SetZTemps, SetZAlert, SetZHealth, SetZHunger, SetZThirst, SetZTired, SetZRemind, SetNone},
    {SetLow, SetWarn, SetBuzz, SetFlash, SetMessage, SetRed, SetCpuTemp, SetGpuTemp, SetCpuUse, SetGpuUse, SetTest, SetNone},
};

uint8_t pc_rows(uint8_t folder) {
    if(!folder || folder > FOLDERS) return FOLDERS;
    uint8_t n = 0;
    while(folder_rows[folder - 1][n] != SetNone) n++;
    return n;
}

Setting pc_row(uint8_t folder, uint8_t row) {
    return folder && folder <= FOLDERS && row < pc_rows(folder) ? folder_rows[folder - 1][row] : SetNone;
}

void pc_open(Pc* p) {
    if(!p->folder) {
        p->folder = 1 + p->set_sel % FOLDERS;
        p->set_sel = 0;
        return;
    }
    Setting s = pc_row(p->folder, p->set_sel);
    if(s == SetTest) {
        pc_warn_test(p);
    } else if(s == SetShow) {
        saver_start(p);
        p->saver_kept = true;
    } else if(s < SetCount)
        pc_next(p, s);
}

bool pc_close(Pc* p) {
    if(p->page != PAGE_SETTINGS || !p->folder) return false;
    p->set_sel = p->folder - 1;
    p->folder = 0;
    return true;
}

void pc_laptop_key(Pc* p) {
    p->laptop.sheet = !p->laptop.sheet;
}

bool pc_page_shown(const Pc* p, uint8_t page) {
    if(page == PAGE_GAME) return p->game.on || p->game.recap;
    if(page == PAGE_ZOMB) return p->z.state != ZOff;
    if(page == PAGE_LAPTOP) return p->laptop.state != LapNone;
    return page != PAGE_DRIVE || p->drive.state != DriveClosed;
}

void pc_battery(Pc* p, int percent, bool plugged) {
    if(plugged || percent < 0 || percent > 100) {
        p->battery = NONE;
        p->low_step = 0;
        p->low_show = false;
        return;
    }
    p->battery = percent;
    if(percent > 12) p->low_step = 0; // a little above 10, so it can't go back and forth
    uint8_t step = percent <= 5 ? 2 : percent <= 10 ? 1 : 0;
    if(step <= p->low_step) return;
    p->low_step = step;
    if(!p->set[SetLow]) return;
    p->low_show = p->low_ping = true;
    p->low_frame = p->frame;
}

// Never in the middle of a game, a warning or anything else
void pc_offer(Pc* p) {
    if(!p->offered || !p->live || p->booting || p->warn || p->job != JobIdle || pc_playing(p) ||
       p->update.state != UpdateOff)
        return;
    p->offered = false;
    p->fix = FixUpdate;
    p->job = JobConfirm;
}

const uint8_t pc_order[PAGES] = {0, 1, 2, PAGE_LAPTOP, PAGE_GRAPH, PAGE_GAME, PAGE_DRIVE, PAGE_ZOMB, PAGE_CODES, 7, PAGE_SETTINGS, PAGE_QUIT};

const char* pc_wants(const Pc* p) {
    static char say[24];
    const Zomb* z = &p->z;
    const bool drive = p->page == PAGE_DRIVE, map = (drive && p->drive.view == VIEW_MAP) || (p->page == PAGE_ZOMB && z->view == ZvMap);
    // The PC only sends the map while someone is looking at it
    int n = snprintf(say, sizeof(say), "%s", drive && p->drive.view == VIEW_BRAKES ? " brk" : drive && p->drive.view == VIEW_CLUSTER ? " eng" :
                     !map ? "" : p->drive.map.roads[p->drive.map.now].id ? " map1" : " map0");
    if(z->ticked) snprintf(say + n, sizeof(say) - n, " ck%u.%x", z->list_id, z->ticks); // the checklist, to save it
    return say;
}

void pc_turn(Pc* p, int way) {
    uint8_t from = p->page, at = 0;
    while(pc_order[at] != from && at < PAGES - 1) at++;
    do at = (at + PAGES + way) % PAGES;
    while(!pc_page_shown(p, pc_order[at]));
    p->page = pc_order[at];
    if(from == PAGE_GAME) p->game.recap = false; // seen it
    if(from == PAGE_SETTINGS) p->folder = p->set_sel = 0;
}

void pc_boot_tick(Pc* p) {
    if(!p->live) p->booting = false;
    if(!p->booting) return;
    if(!p->host[0] && p->boot_wait < 50) { // readings can come first, right after the app was opened again
        p->boot_wait++;
        p->boot_frame = p->frame;
    }
    if(p->frame - p->boot_frame >= BOOT_FRAMES(p)) pc_boot_end(p);
}

void pc_boot_end(Pc* p) {
    p->booting = false;
    p->sweep = true;
    p->touched = p->frame;
}

void pc_next(Pc* p, Setting s) {
    p->set[s] = (p->set[s] + 1) % set_choices[s];
    if(s == SetWarn || (s >= SetCpuTemp && s <= SetGpuUse)) warn_reset(p);
}

int pc_limit(const Pc* p, Warn w) {
    static const uint8_t limits[WarnCount][6] = {
        {0, 80, 85, 90, 95, 100},
        {0, 75, 80, 85, 90, 95},
        {0, 80, 90, 95, 100, 0},
        {0, 80, 90, 95, 100, 0},
    };
    return limits[w][p->set[SetCpuTemp + w]];
}

void pc_check(Pc* p) {
    if(p->testing) return;
    if(!p->set[SetWarn]) {
        warn_reset(p);
        return;
    }
    static const uint8_t source[WarnCount] = {VCpuTemp, VGpuTemp, VCpu, VGpu};
    for(int w = 0; w < WarnCount; w++) {
        int limit = pc_limit(p, w);
        int32_t v = p->v[source[w]];
        bool temp = w <= WarnGpuTemp;
        uint8_t bit = 1 << w;
        // One odd reading isn't a problem: heat has to last 3 readings, and heavy use 10
        if(limit && v >= limit) {
            p->under[w] = 0;
            if(p->over[w] < 100) p->over[w]++;
        } else {
            p->over[w] = 0;
        }
        // It has to drop well below the limit for a while before it can warn again
        if(!limit || v < limit - 5) {
            if(p->under[w] < 100) p->under[w]++;
        }
        if(p->under[w] >= 10) {
            p->latched &= ~bit;
            p->warn &= ~bit;
        }
        if(p->over[w] >= (temp ? 3 : 10) && !(p->latched & bit)) {
            p->latched |= bit;
            p->warn |= bit;
            p->warn_frame = p->frame;
        }
    }
}

void pc_warn_test(Pc* p) {
    p->testing = true;
    p->warn = 1 << WarnCpuTemp;
    p->warn_frame = p->frame;
}

// About one and a half flashes a second for six seconds. Kept slow on purpose, since fast
// flashing can trigger seizures.
bool pc_flashing(const Pc* p) {
    uint32_t age = p->frame - p->warn_frame;
    return p->warn && p->set[SetFlash] && !pc_playing(p) && age < 60 && age % 6 < 3;
}

bool pc_playing(const Pc* p) {
    return p->live && (p->game.on || p->game.recap || p->drive.state == DriveOn);
}

const char* pc_tip(const Pc* p) {
    static const char* const names[WarnCount] = {"CPU HOT", "GPU HOT", "CPU BUSY", "GPU BUSY"};
    if(!pc_playing(p)) return NULL;
    if(p->low_show) return "LOW BATT";
    if(!p->set[SetMessage] && !p->set[SetFlash]) return NULL;
    for(int w = 0; w < WarnCount; w++)
        if(p->warn >> w & 1) return names[w];
    return NULL;
}

void pc_warn_age(Pc* p) {
    // Six seconds. While playing that's all it gets, so it can't fill the screen after the game either.
    if((p->testing || pc_playing(p)) && p->warn && p->frame - p->warn_frame > 60) {
        p->testing = false;
        p->warn = 0;
    }
    if(p->low_show && p->frame - p->low_frame > 80) p->low_show = false;
}

const char* pc_fix_text(Fix fix) {
    static const char* const text[] = {
        "Nothing to do",
        "Restart the PC",
        "Open Storage settings",
        "Open Task Manager",
        "Open Power settings",
        "Open Battery settings",
        "Stop the PC program",
        "Get the new version",
    };
    return text[fix];
}

static bool is_quiet(const Pc* p, uint8_t id) {
    uint32_t until = p->quiet[id];
    // Far in the future means the clock was changed, so don't trust it
    return until > p->now && until - p->now <= 8 * 86400;
}

void pc_clear(Pc* p, const Code* code) {
    static const uint32_t secs[] = {3600, 4 * 3600, 86400, 7 * 86400};
    uint32_t t = secs[p->set[SetReturn]];
    if(code->bad && t > SERIOUS_SECS) t = SERIOUS_SECS;
    p->quiet[code->id] = p->now + t;
    p->cleared_frame = p->frame;
}

void pc_unclear(Pc* p) {
    memset(p->quiet, 0, sizeof(p->quiet));
}

static uint8_t list_codes(const Pc* p, Code* out, uint8_t max, bool cleared) {
    const int32_t* v = p->v;
    const struct {
        bool on;
        Code code;
    } all[CODES] = {
        {v[VCpuTemp] >= 95, {"P0217", "CPU overheating", true, FixPower, 0}},
        {v[VCpuTemp] >= 85 && v[VCpuTemp] < 95, {"P0218", "CPU running hot", false, FixPower, 0}},
        {v[VGpuTemp] >= 90, {"P0317", "GPU overheating", true, FixTasks, 0}},
        {v[VGpuTemp] >= 82 && v[VGpuTemp] < 90, {"P0318", "GPU running hot", false, FixTasks, 0}},
        {v[VCpu] >= 95, {"P0101", "CPU maxed out", false, FixTasks, 0}},
        {v[VRam] >= 95, {"P0402", "Memory full", true, FixTasks, 0}},
        {v[VRam] >= 85 && v[VRam] < 95, {"P0401", "Memory getting full", false, FixTasks, 0}},
        {v[VVramTotal] > 0 && v[VVramUsed] * 100 >= v[VVramTotal] * 95,
         {"P0403", "GPU memory full", false, FixTasks, 0}},
        {v[VDiskFull] >= 95, {"P0502", "Drive C almost full", true, FixStorage, 0}},
        {v[VDiskFull] >= 88 && v[VDiskFull] < 95, {"P0501", "Drive C filling up", false, FixStorage, 0}},
        {v[VDiskBusy] >= 95, {"P0503", "Disk maxed out", false, FixTasks, 0}},
        {v[VUptime] >= 14 * 1440, {"P0601", "Restart is overdue", false, FixRestart, 0}},
        {v[VBattery] >= 0 && v[VBattery] <= 15, {"P0701", "Laptop battery low", true, FixBattery, 0}},
    };
    uint8_t n = 0;
    for(uint8_t i = 0; i < CODES && n < max; i++) {
        if(!all[i].on || is_quiet(p, i) != cleared) continue;
        out[n] = all[i].code;
        out[n++].id = i;
    }
    return n;
}

uint8_t pc_codes(const Pc* p, Code* out, uint8_t max) {
    return list_codes(p, out, max, false);
}

uint8_t pc_cleared(const Pc* p) {
    Code codes[CODES];
    return list_codes(p, codes, CODES, true);
}
