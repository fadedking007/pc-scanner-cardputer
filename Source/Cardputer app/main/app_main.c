// PC Scanner for the M5Stack Cardputer Adv. Everything on the screen comes from the same code as the Flipper app.
// This part connects it to the Cardputer.
#include "board.h"
#include "blinker.h"
#include "land.h"
#include "power.h"
#include "synth.h"
#include "gui/canvas.h"
#include "pc.h"
#include <esp_app_desc.h>
#include <esp_heap_caps.h>
#include <esp_ota_ops.h>
#include <esp_random.h>
#include <esp_system.h>
#include <esp_timer.h>
#include <esp_rom_md5.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <nvs.h>
#include <nvs_flash.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define API 900 // tells the PC program that this is a Cardputer and not a Flipper
#define FRAME_MS 100
#define LOST_MS 6000
#define LINE_MAX 240
#define BUILD 25 // goes up when only this version changes, so that its installer knows

// The same words as on the Flipper, for the shared key handling
typedef enum { InputKeyUp, InputKeyDown, InputKeyRight, InputKeyLeft, InputKeyOk, InputKeyBack } InputKey;
typedef enum { InputTypePress, InputTypeRelease, InputTypeShort, InputTypeLong, InputTypeRepeat } InputType;
typedef struct {
    InputKey key;
    InputType type;
} InputEvent;
#define furi_hal_random_get esp_random
#include "keys.inc"

typedef struct {
    char line[LINE_MAX];
    size_t len;
    bool overlong;
} Link;

static Pc pc;
static nvs_handle_t store;
static uint8_t light = 80; // %
static uint32_t frames, draw_us, send_us;

static uint32_t ms(void) {
    return esp_timer_get_time() / 1000;
}

// ---------- updates: into the half of the memory that isn't running ----------

static esp_ota_handle_t ota;
static const esp_partition_t* spare;
static md5_context_t sum;
static bool writing;

bool update_io_begin(void* io) {
    (void)io;
    spare = esp_ota_get_next_update_partition(NULL);
    writing = spare && esp_ota_begin(spare, OTA_WITH_SEQUENTIAL_WRITES, &ota) == ESP_OK;
    esp_rom_md5_init(&sum);
    return writing;
}

bool update_io_write(void* io, const uint8_t* data, size_t n) {
    (void)io;
    esp_rom_md5_update(&sum, data, n);
    return writing && esp_ota_write(ota, data, n) == ESP_OK;
}

void update_io_cancel(void* io) {
    (void)io;
    if(writing) esp_ota_abort(ota);
    writing = false;
}

bool update_finish(const uint8_t* md5) {
    uint8_t have[16];
    esp_rom_md5_final(have, &sum);
    if(!writing) return false;
    writing = false;
    // The second check is Espressif's own, which also makes sure it's for this chip
    if(memcmp(have, md5, 16) != 0) {
        esp_ota_abort(ota);
        return false;
    }
    return esp_ota_end(ota) == ESP_OK && esp_ota_set_boot_partition(spare) == ESP_OK;
}

// ---------- sounds ----------


// ---------- the strip at the bottom that the Flipper doesn't have ----------

#define LIGHT_LEFT 0x020 // the same as in drive.c
#define LIGHT_RIGHT 0x040
static Power power;
static Blinker blinker;
static int blink_ways; // left, right or both

static void strip(const Pc* p) {
    const int y = 120, h = SCREEN_H - 120;
    px_box(0, y, SCREEN_W, h, color_fade(theme.dim, 0.45f));
    px_box(0, y, SCREEN_W, 1, theme.dim);
    uint16_t grey = theme.grey, dark = color_fade(theme.grey, 0.6f);
    char s[40];
    bool lit = p->live;
    px_ring(8.5f, y + 8.5f, 3, 0, lit ? GREEN : dark);
    px_text(15, y + 12, FontKeyboard, !lit ? "No PC" : p->wireless ? "Bluetooth" : "USB", grey);
    const bool tip = pc_tip(p) != NULL;
    if(tip && p->frame % 16 < 10) color_warning(NULL, 41, 63.3f, AMBER, RGB(0, 0, 0)); // something's wrong with the PC
    // Which screen this is: a dot for each one
    if(p->page == PAGE_DRIVE && p->drive.count && p->live) {
        static const uint8_t order[DRIVE_VIEWS] = {0, VIEW_MAP, 1, VIEW_BRAKES, 5, 4, 2, VIEW_CODES};
        for(int i = 0; i < DRIVE_VIEWS; i++) {
            bool here = order[i] == p->drive.view;
            px_ring(93.5f + i * 9, y + 8, here ? 3.2f : 1.8f, 0, here ? ORANGE : dark);
        }
    } else if(p->page == PAGE_ZOMB && p->live) {
        for(int i = 0; i < Z_VIEWS; i++) px_ring(98 + i * 9, y + 8, i == p->z.view ? 3.2f : 1.8f, 0, i == p->z.view ? ORANGE : dark);
    } else {
        const char* tip = "H = keys";
        px_text(120 - px_width(FontKeyboard, tip) / 2, y + 12, FontKeyboard, tip, grey);
    }
    power_icon(&power, SCREEN_W - 4, y + 3);
    if(!sound_volume) { // a crossed out speaker
        const int x = 178;
        px_box(x - 17, y + 6, 3, 5, grey);
        px_line(x - 13, y + 8.5f, x - 9, y + 4.5f, 1.6f, grey);
        px_line(x - 13, y + 8.5f, x - 9, y + 12.5f, 1.6f, grey);
        px_line(x - 9, y + 4, x - 9, y + 13, 1.6f, grey);
        px_line(x - 18, y + 13, x - 6, y + 3, 1.8f, RED);
    }
    (void)s;
}

static uint8_t help_page;

// A picture of a key. Returns where the next thing goes.
static int draw_key(int x, int y, const char* name) {
    int w = px_width(FontSecondary, name) + 10;
    if(w < 20) w = 20;
    px_line(x + 9, y, x + w - 9, y, 19, theme.grey);
    px_line(x + 9, y - 0.8f, x + w - 9, y - 0.8f, 15, theme.dim);
    px_text(x + (w - px_width(FontSecondary, name) + 1) / 2, y + 6, FontSecondary, name, ORANGE);
    return x + w + 4;
}

static void draw_help(void) {
    static const struct {
        const char* keys[4];
        const char* what;
    } all[2][5] = {
        {{{";", ".", ",", "/"}, "arrows"}, {{"Enter"}, "OK, hold to clear"}, {{"esc", "Del"}, "back"}, {{"1", "8"}, "go to a screen"}, {{"B", "P"}, "BeamNG or PC"}},
        {{{"S", "M"}, "sounds, mute"}, {{"C", "V"}, "colors, map"}, {{"L"}, "laptop battery"}, {{"0"}, "this battery"}, {{"-", "=", "[", "]"}, "volume, light"}}};
    px_box(0, 0, SCREEN_W, SCREEN_H, theme.back);
    px_title("KEYS", help_page ? "2 of 2" : "1 of 2,  H for more");
    for(int i = 0; i < 5; i++) {
        int x = 4, y = 34 + i * 22;
        for(int k = 0; k < 4 && all[help_page][i].keys[k]; k++) {
            x = draw_key(x, y, all[help_page][i].keys[k]);
            if(!help_page && i == 3 && !k) { // from 1 to 8
                px_text(x, y + 6, FontSecondary, "to", theme.ink);
                x += 20;
            }
        }
        px_text(help_page ? 70 : 106, y + 6, FontSecondary, all[help_page][i].what, theme.ink);
    }
}

// ---------- the pages that only this one has ----------

typedef enum { OverNone, OverHelp, OverBattery, OverSounds, OverColors } Over;
static Over over;
static bool ticks = true; // clicks along with the turn signal
static bool extras; // the sounds nobody really needs: keys, shifting, speeding and the engine

static void draw_sounds(void) {
    px_box(0, 0, SCREEN_W, SCREEN_H, theme.back);
    const uint16_t white = theme.ink, grey = theme.grey;
    char more[16];
    int top = sound_pack < 4 ? 0 : SOUND_PACKS - 4;
    for(int i = 0; i < 4; i++) {
        int k = top + i, y = 35 + i * 22;
        bool on = k == sound_pack;
        if(on) px_line(12, y, 227, y, 21, SKYBLUE);
        px_text(12, y + 6, FontPrimary, sound_pack_names[k], on ? theme.back : white);
        px_text(228 - px_width(FontSecondary, sound_pack_says[k]), y + 6, FontSecondary, sound_pack_says[k], on ? theme.back : grey);
    }
    snprintf(more, sizeof(more), "%d of %d", sound_pack + 1, SOUND_PACKS);
    px_title("SOUND PACKS", more);
    char s[40];
    snprintf(s, sizeof(s), "T  blinker %s", ticks ? "on" : "off");
    px_text(6, 129, FontKeyboard, s, ORANGE);
    snprintf(s, sizeof(s), "X  extras %s", extras ? "on" : "off");
    px_text(96, 129, FontKeyboard, s, ORANGE);
    px_text(234 - px_width(FontKeyboard, "E  play"), 129, FontKeyboard, "E  play", ORANGE);
}

static uint8_t theme_now;

static void draw_colors(void) {
    char more[16];
    px_box(0, 0, SCREEN_W, SCREEN_H, theme.back);
    snprintf(more, sizeof(more), "%d of %d", theme_now + 1, THEMES);
    px_title("COLORS", more);
    for(int i = 0; i < THEMES; i++) {
        const Theme* t = &themes[i];
        int x = 6 + i % 2 * 117, y = 27 + i / 2 * 36;
        bool on = i == theme_now;
        if(on) px_box(x - 3, y - 3, 117, 35, theme.accent);
        if(on) px_box(x - 1, y - 1, 113, 31, theme.back);
        px_box(x, y, 111, 29, t->back);
        px_box(x, y, 111, 3, t->bar_line);
        px_text(x + 7, y + 21, FontSecondary, t->name, t->ink);
        px_ring(x + 89, y + 16, 5, 0, t->accent);
        px_ring(x + 101, y + 16, 5, 0, t->select);
    }
}

static void draw_code(uint32_t code) {
    char s[12];
    px_box(0, 0, SCREEN_W, SCREEN_H, theme.back);
    px_title("PAIRING", "Bluetooth");
    const char* t = "Type this on your PC:";
    px_text(120 - px_width(FontSecondary, t) / 2, 48, FontSecondary, t, theme.ink);
    snprintf(s, sizeof(s), "%06lu", (unsigned long)code);
    px_text(120 - px_width(FontBigNumbers, s) / 2, 92, FontBigNumbers, s, SKYBLUE);
}

static const char* note;
static uint32_t note_until;
static void draw_note(void) {
    int w = px_width(FontPrimary, note) + 24;
    px_box(120 - w / 2, 46, w, 30, ORANGE);
    px_box(120 - w / 2 + 2, 48, w - 4, 26, theme.back);
    px_text(132 - w / 2, 67, FontPrimary, note, theme.ink);
}

static void draw(void) {
    theme.back = pc.set[SetDark] ? 0 : themes[theme_now].back;
    int64_t a = esp_timer_get_time();
    uint32_t code = ble_code();
    if(code)
        draw_code(code);
    else if(over == OverHelp)
        draw_help();
    else if(over == OverBattery)
        power_draw(&power);
    else if(over == OverSounds)
        draw_sounds();
    else if(over == OverColors)
        draw_colors();
    else {
        // The strip at the bottom has the battery, so the pages can use all of their room
        int8_t battery = pc.battery;
        if(!pc.low_show) pc.battery = NONE;
        int32_t lights = pc.drive.v[DLights];
        if(blinker.running) pc.drive.v[DLights] = (lights & ~(LIGHT_LEFT | LIGHT_RIGHT)) | (blinker.on ? blink_ways : 0);
        pc_draw(NULL, &pc);
        pc.drive.v[DLights] = lights;
        pc.battery = battery;
        strip(&pc);
    }
    if(note && ms() < note_until) draw_note();
    int64_t b = esp_timer_get_time();
    lcd_show();
    draw_us = b - a;
    send_us = esp_timer_get_time() - b;
    frames++;
}

// ---------- keys ----------

static void say(const char* s) {
    static char text[24];
    snprintf(text, sizeof(text), "%s", s);
    note = text;
    note_until = ms() + 1200;
}

static void keep(const char* name, uint8_t v) {
    nvs_set_u8(store, name, v);
    nvs_commit(store);
}

// The keys that the Flipper doesn't have. Returns false for the ones it does.
static bool extra_key(int k) {
    Pc* p = &pc;
    char s[24];
    if(over == OverSounds && (k == ';' || k == '.' || k == 'e' || k == 't' || k == 'x')) {
        if(k == 't') {
            ticks = !ticks;
            keep("ticks", ticks);
            sound_play(SoundTick);
        } else if(k == 'x') {
            extras = !extras;
            keep("extras", extras);
            sound_play(extras ? SoundDone : SoundBack);
        } else if(k == 'e') { // the next one from this pack
            static const uint8_t demo[] = {SoundThere, SoundLeft, SoundRight, SoundAlarm, SoundHot, SoundShift, SoundEngine, SoundLimit, SoundDone};
            static uint8_t at;
            sound_play(demo[at++ % sizeof(demo)]);
        } else {
            sound_pack = (sound_pack + (k == '.' ? 1 : SOUND_PACKS - 1)) % SOUND_PACKS;
            keep("pack", sound_pack);
            sound_play(SoundStart);
        }
        return true;
    }
    if(over == OverColors && (k == ';' || k == '.' || k == ',' || k == '/')) {
        int by = k == ';' ? THEMES - 2 : k == '.' ? 2 : k == ',' ? THEMES - 1 : 1;
        theme_now = (theme_now + by) % THEMES;
        theme_pick(theme_now);
        keep("theme", theme_now);
        return true;
    }
    Over was_over = over;
    if(k != 'm' && k != '-' && k != '=' && k != '[' && k != ']') over = OverNone;
    if(k == 'h' || k == '0' || k == 's' || k == 'c') {
        Over to = k == 'h' ? OverHelp : k == '0' ? OverBattery : k == 'c' ? OverColors : OverSounds;
        over = was_over == to ? OverNone : to;
        if(k == 'h') { // two pages, then it closes
            help_page = was_over == OverHelp && !help_page;
            if(help_page) over = OverHelp;
        }
        if(extras) sound_play(SoundClick);
    } else if(was_over && over == OverNone) {
        if(extras) sound_play(SoundBack);
    } else if(k == 'm' || k == '-' || k == '=') {
        static uint8_t was = 6;
        if(k == 'm') {
            if(sound_volume) was = sound_volume;
            sound_volume = sound_volume ? 0 : was;
        } else if(k == '-' && sound_volume)
            sound_volume--;
        else if(k == '=' && sound_volume < 10)
            sound_volume++;
        snprintf(s, sizeof(s), sound_volume ? "Volume %d" : "Sound off", sound_volume);
        say(s);
        sound_play(SoundDone);
        keep("volume", sound_volume);
    } else if(k == 'v') {
        map_style = (map_style + 1) % MAP_STYLES;
        keep("map", map_style);
        say(map_style_name(map_style));
        if(p->live && p->drive.count && pc_page_shown(p, PAGE_DRIVE)) {
            p->page = PAGE_DRIVE;
            p->drive.view = VIEW_MAP;
        }
    } else if(k == '[' || k == ']') {
        light = k == '[' ? (light > 20 ? light - 20 : 5) : (light < 20 ? 20 : light < 100 ? light + 20 : 100);
        snprintf(s, sizeof(s), "Light %d%%", light);
        say(s);
        keep("light", light);
    } else if(p->live && k >= '1' && k <= '8' && p->update.state == UpdateOff && p->job == JobIdle && !p->saver) {
        static const uint8_t order[DRIVE_VIEWS] = {0, VIEW_MAP, 1, VIEW_BRAKES, 5, 4, 2, VIEW_CODES};
        static const uint8_t pages[] = {0, 1, 2, PAGE_GRAPH, PAGE_CODES, 7, PAGE_SETTINGS, PAGE_SETTINGS};
        if(p->page == PAGE_ZOMB) {
            if(k - '1' < Z_VIEWS) zomb_pick(p, k - '1');
        } else if(p->page == PAGE_DRIVE) {
            p->drive.view = order[k - '1'];
            p->drive.code_sel = 0;
        } else if(pc_page_shown(p, pages[k - '1']))
            p->page = pages[k - '1'];
        p->folder = 0;
        p->touched = p->frame;
    } else if(p->live && (k == 'b' || k == 'p' || k == 'z' || k == 'l')) {
        uint8_t to = k == 'b' ? PAGE_DRIVE : k == 'z' ? PAGE_ZOMB : k == 'l' ? PAGE_LAPTOP : 0;
        if(pc_page_shown(p, to))
            p->page = to;
        else
            say(k == 'l' ? "No laptop battery" : k == 'z' ? "Zomboid isn't open" : "BeamNG isn't open");
    } else
        return false;
    return true;
}

static int input_of(int k) {
    switch(k) {
    case ';': return InputKeyUp;
    case '.': return InputKeyDown;
    case ',': return InputKeyLeft;
    case '/': return InputKeyRight;
    case '\r':
    case ' ': return InputKeyOk;
    case '`':
    case '\b': return InputKeyBack;
    default: return -1;
    }
}

// ---------- the line from the PC ----------

static bool take(Link* k, size_t (*read)(uint8_t*, size_t), Pc* p, bool usb, bool* any);

// Lines starting with ~ are for testing, and only work over the cable
static void test_line(const char* s) {
    char t[220];
    if(!strcmp(s, "~shot")) {
        // The picture: how many times, then the color, both in hex
        cable_write("SHOT ", 5);
        char out[260];
        size_t n = 0;
        for(size_t i = 0; i < SCREEN_W * SCREEN_H;) {
            size_t k = 1;
            while(k < 255 && i + k < SCREEN_W * SCREEN_H && screen[i + k] == screen[i]) k++;
            n += snprintf(out + n, sizeof(out) - n, "%02x%04x", (unsigned)k, screen[i]);
            i += k;
            if(n > 240) {
                cable_write(out, n);
                n = 0;
            }
        }
        cable_write(out, n);
        cable_write(" END\n", 5);
    } else if(!strncmp(s, "~key ", 5) && s[5]) {
        int k = s[5] == 'E' ? '\r' : s[5] == 'X' ? '\b' : s[5];
        key_push(k);
        if(s[6] != '+') key_push(k | KEY_RELEASED);
    } else if(!strncmp(s, "~up ", 4)) {
        key_push((s[4] == 'E' ? '\r' : s[4]) | KEY_RELEASED);
    } else if(!strcmp(s, "~info")) {
        int n = snprintf(
            t, sizeof(t), "INFO version %s, free %u, lowest %u, biggest %u, frames %lu, draw %lu us, send %lu us, battery %d mV %d%% state %d %d mA %d min, pack %d, bt %d, good %lu bad %lu, up %lu s, reset %d\n",
            APP_VERSION, (unsigned)esp_get_free_heap_size(), (unsigned)esp_get_minimum_free_heap_size(),
            (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL), (unsigned long)frames, (unsigned long)draw_us, (unsigned long)send_us, battery_mv(), power.shown, power.state, (int)power.ma, power.minutes, sound_pack,
            ble_connected(), (unsigned long)pc.valid, (unsigned long)pc.bad, (unsigned long)(ms() / 1000), esp_reset_reason());
        cable_write(t, n);
    } else if(!strcmp(s, "~beep")) {
        sound_play(SoundThere);
    }
}

static bool take(Link* k, size_t (*read)(uint8_t*, size_t), Pc* p, bool usb, bool* any) {
    uint8_t buf[256];
    size_t n;
    bool reading = false;
    int lines = 0;
    while(lines < 40 && (n = read(buf, sizeof(buf))) > 0) {
        for(size_t i = 0; i < n; i++) {
            if(buf[i] == '\n' || buf[i] == '\r') {
                k->line[k->len] = 0;
                if(k->len && !k->overlong) {
                    lines++;
                    if(usb && k->line[0] == '~')
                        test_line(k->line);
                    else {
                        *any = true;
                        if(k->line[0] == 't' && k->line[1] == ',') {
                            // The time. The Flipper has its own clock, but this doesn't.
                            char* star = strrchr(k->line, '*');
                            if(star) *star = 0;
                            unsigned long t = strtoul(k->line + 2, NULL, 10);
                            if(t > 1700000000UL) p->now = t;
                        } else
                            reading |= pc_parse(p, k->line);
                    }
                }
                k->len = 0;
                k->overlong = false;
            } else if(k->len + 1 < sizeof(k->line)) {
                k->line[k->len++] = buf[i];
            } else
                k->overlong = true;
        }
    }
    return reading;
}

static void ease(float* needle, int32_t target) {
    *needle += ((target < 0 ? 0 : target) - *needle) * 0.35f;
}

void app_main(void) {
    esp_err_t e = nvs_flash_init();
    if(e == ESP_ERR_NVS_NO_FREE_PAGES || e == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        nvs_flash_erase();
        nvs_flash_init();
    }
    nvs_open("pcscanner", NVS_READWRITE, &store);
    board_start();
    esp_ota_mark_app_valid_cancel_rollback();
    Pc* p = &pc;
    pc_init(p);
    p->h12 = true;
    p->now = 1767225600;
    // There's a speaker here, so turns and hot brakes make a sound unless that's switched off
    p->set[SetTurns] = p->set[SetBrakes] = 2;
    uint8_t saved[SetCount];
    size_t n = sizeof(saved);
    memcpy(saved, p->set, n);
    if(nvs_get_blob(store, "set1", saved, &n) == ESP_OK && n >= 31 && pc_settings_ok(saved)) memcpy(p->set, saved, n); // an older version had fewer
    memcpy(saved, p->set, sizeof(saved));
    uint8_t v;
    if(nvs_get_u8(store, "volume", &v) == ESP_OK && v <= 10) sound_volume = v;
    if(nvs_get_u8(store, "light", &v) == ESP_OK && v <= 100) light = v;
    if(nvs_get_u8(store, "pack", &v) == ESP_OK && v < SOUND_PACKS) sound_pack = v;
    if(nvs_get_u8(store, "map", &v) == ESP_OK && v < MAP_STYLES) map_style = v;
    if(nvs_get_u8(store, "theme", &v) == ESP_OK && v < THEMES) theme_now = v;
    theme_pick(theme_now);
    if(nvs_get_u8(store, "extras", &v) == ESP_OK) extras = v;
    if(nvs_get_u8(store, "ticks", &v) == ESP_OK) ticks = v;
    PowerKept kept;
    n = sizeof(kept);
    power_init(&power, nvs_get_blob(store, "power", &kept, &n) == ESP_OK && n == sizeof(kept) ? &kept : NULL);
    ble_start();
    sound_play(SoundStart);

    static Link usb, ble;
    uint32_t last_step = 0, last_good = 0, last_drive = 0, last_battery = 0, last_shake = 0, last_save = 0, last_second = 0, last_draw = 0;
    uint32_t last_engine = (uint32_t)-60001;
    uint32_t down_at = 0, repeat_at = 0, used = ms(), update_tick = 0, update_got = 0, warned = 0, wires = 0;
    int down = -1, lit_now = -1;
    UpdateState update_was = UpdateOff;
    uint8_t buzzes = 0;
    bool long_sent = false, was_flash = false;
    while(true) {
        bool smooth = drive_pull(p) || drive_swinging(p) || drive_jolting(p) || drive_shift(p);
        int wait = p->update.state == UpdateReceiving ? 5 : smooth ? 8 : p->drive.state == DriveOn ? 10 : p->saver ? 30 : 25;
        int k = key_get(wait);
        uint32_t now = ms();
        bool step = now - last_step >= FRAME_MS - 5;
        if(step) last_step = now;
        if(now - last_second >= 1000) {
            last_second += now - last_second >= 3000 ? now - last_second : 1000;
            p->now++;
        }
        drive_tick(p, now);
        saver_tick(p);

        // ---- keys: press, then a short or a long one, and repeats like on the Flipper
        bool key = false;
        if(k) {
            bool up = k & KEY_RELEASED;
            int letter = k & 0xFF, in = input_of(letter);
            used = now;
            key = true;
            if(in < 0 || over) {
                if(!up && !saver_key(p, true, false)) extra_key(letter);
                if(up) saver_key(p, false, true);
            } else if(!up) {
                InputEvent ev = {in, InputTypePress};
                handle_key(p, &ev);
                down = in;
                down_at = repeat_at = now;
                long_sent = false;
                if(extras) sound_play(SoundClick);
            } else if(in == down) {
                InputEvent ev = {in, InputTypeShort};
                if(!long_sent) handle_key(p, &ev);
                ev.type = InputTypeRelease;
                handle_key(p, &ev);
                down = -1;
            }
        }
        if(down >= 0 && now - down_at > 400) {
            InputEvent ev = {down, long_sent ? InputTypeRepeat : InputTypeLong};
            if(!long_sent || now - repeat_at > 130) {
                handle_key(p, &ev);
                long_sent = true;
                repeat_at = now;
                key = true;
            }
        }

        // ---- the PC
        uint32_t drives = p->drive.count;
        bool usb_any = false, ble_any = false;
        bool a = take(&usb, cable_read, p, true, &usb_any), b = take(&ble, air_read, p, false, &ble_any);
        bool reading = a || b;
        if(usb_any) wires = now;
        if(reading) p->wireless = !a;
        bool drove = p->drive.count != drives;
        if(drove) last_drive = now;
        if(p->drive.state == DriveOn && now - last_drive > 1500) p->drive.state = DriveQuiet;
        if(reading || (drove && p->live)) last_good = now;
        if(reading) pc_check(p);
        if(p->live && now - last_good > LOST_MS) p->live = false;
        if(!p->live) p->booting = false;
        p->leave = false; // the PC program asks the Flipper to let go of its port. Here nothing's in the way.

        // ---- battery
        if(!last_battery || now - last_battery >= 500) {
            PowerState was = power.state;
            power_step(&power, last_battery ? now - last_battery : 500, battery_mv(), cable_plugged(), 85 + lit_now * 0.5f + (ble_connected() ? 20 : 8));
            last_battery = now ? now : 1;
            bool in = power.state >= PowerCharging, was_in = was >= PowerCharging;
            if(was != PowerNone && in != was_in) sound_play(in ? SoundPlug : SoundUnplug);
            pc_battery(p, power.state == PowerNone ? -1 : power.shown, in);
            static uint32_t kept_at;
            if(power.state != PowerNone && (now - kept_at > 300000 || power_empty(&power))) {
                kept_at = now;
                nvs_set_blob(store, "power", &power.kept, sizeof(power.kept));
                nvs_commit(store);
            }
            if(power_empty(&power)) { // going on would hurt the battery
                note = "Battery empty";
                note_until = now + 5000;
                draw();
                sound_play(SoundLow);
                vTaskDelay(pdMS_TO_TICKS(3000));
                board_off();
            }
        }

        // ---- an update from the PC
        Update* u = &p->update;
        if(u->state != update_was || u->got != update_got) {
            update_was = u->state;
            update_got = u->got;
            update_tick = now;
        }
        if(u->state != UpdateOff) last_good = now;
        if(u->state == UpdateReceiving && now - update_tick > 15000) {
            update_io_cancel(p->io);
            u->state = UpdateFailed;
        }
        if(u->state == UpdateFailed && now - update_tick > 4000) u->state = UpdateOff;

        // ---- everything that moves
        if(step) {
            ease(&p->needle[0], p->booting ? 0 : p->sweep ? 100 : p->v[VCpu]);
            ease(&p->needle[1], p->booting ? 0 : p->sweep ? 100 : p->v[VGpu]);
            if(p->needle[0] > 97 && p->needle[1] > 97) p->sweep = false;
            p->frame++;
            pc_offer(p);
            pc_boot_tick(p);
        }
        if(p->job == JobSending && p->frame - p->job_frame > 80) {
            p->job = JobFailed;
            p->job_frame = p->frame;
        }
        if((p->job == JobDone || p->job == JobFailed) && p->frame - p->job_frame > 50) p->job = JobIdle;
        if(!p->live && p->job != JobIdle && p->job != JobDone) p->job = JobIdle;
        if(p->set[SetFlip] && p->live && p->page <= PAGE_GRAPH && p->frame - p->touched > p->set[SetFlip] * 50u) {
            p->page = (p->page + 1) % (PAGE_GRAPH + 1);
            p->touched = p->frame;
        }
        bool shook = now - last_shake >= 16 && drive_shakes(p) &&
                     (drive_jolting(p) || drive_swinging(p) || (p->drive.view < 2 && p->set[SetShake] == SHAKE_FAST && drive_pull(p)));
        bool burning = now - last_draw >= 33 && fx_busy(p);
        if(shook) {
            last_shake = now;
            p->drive.shakes++;
        }

        // ---- sound and light
        pc_warn_age(p);
        bool warning = p->live && p->warn;
        if(p->warn_frame != warned) {
            warned = p->warn_frame;
            buzzes = 0;
        }
        if(warning && buzzes < 2 && p->frame - p->warn_frame >= buzzes * 14u) {
            buzzes++;
            if(p->set[SetBuzz]) sound_play(SoundAlarm);
        }
        bool flash = p->live && drive_flash(p);
        if(flash != was_flash) {
            was_flash = flash;
            if(flash && extras) sound_play(SoundShift);
            key = true;
        }
        if(p->drive.nav.ping) {
            p->drive.nav.ping = false;
            Turn t = p->drive.nav.turn;
            bool left = (t >= TurnSlightLeft && t <= TurnSharpLeft) || t == TurnKeepLeft, right = (t >= TurnSlightRight && t <= TurnSharpRight) || t == TurnKeepRight;
            sound_play(p->drive.nav.state == NavArrived ? SoundThere : left ? SoundLeft : right ? SoundRight : SoundTurn);
        }
        if(p->z.ping) {
            p->z.ping = false;
            sound_play(SoundLow);
        }
        if(p->drive.brakes.ping) {
            p->drive.brakes.ping = false;
            sound_play(SoundHot);
        }
        // ---- the car's own sounds
        static bool drove_before;
        static uint32_t limit_at, code_was;
        static int over_was;
        bool on = p->drive.state == DriveOn && p->live;
        int ways = p->drive.v[DLights] & (LIGHT_LEFT | LIGHT_RIGHT);
        if(ways) blink_ways = ways;
        int click = blinker_step(&blinker, now, drove, on && ways);
        if(click && ticks) sound_play(click > 0 ? SoundTick : SoundTock);
        if(click) key = true; // the arrow on the screen goes along with it
        if(on && !drove_before && now - last_engine > 60000) {
            last_engine = now;
            if(extras) sound_play(SoundEngine);
        }
        drove_before = on;
        int too_fast = drive_sign_bpm(p);
        if(too_fast && !over_was && now - limit_at > 15000) {
            limit_at = now;
            if(extras) sound_play(SoundLimit);
        }
        over_was = too_fast;
        uint32_t code_now = ble_code();
        if(code_now && !code_was) sound_play(SoundPair);
        code_was = code_now;
        if(p->game.ping) sound_play(SoundDone);
        if(p->low_ping) sound_play(SoundLow);
        p->game.ping = p->low_ping = false;
        bool red = (warning && p->set[SetRed]) || flash;
        static int led_was = -1;
        static const uint8_t leds[][3] = {{0, 0, 0}, {90, 0, 0}, {80, 50, 0}, {60, 0, 70}, {0, 0, 80}}; // in the order of Led
        zomb_swap(p);
        int led = red ? LedRed : ble_code() ? LedBlue : zomb_led(p);
        if(led != led_was) led_set(leds[led][0], leds[led][1], leds[led][2]);
        led_was = led;

        // ---- backlight: the setting picks how, [ and ] pick how much
        bool busy = p->drive.state == DriveOn || warning || ble_code() || u->state != UpdateOff;
        int want = saver_dark(p) ? 0 : p->set[SetLight] == 1 ? light / 4 + 2 : p->set[SetLight] == 2 && !busy && now - used > 60000 ? 0 : light;
        if(power.state == PowerUsing && power.shown <= 12 && want > 35) want = 35; // makes the last bit last longer
        if(want != lit_now) lcd_light(lit_now = want);

        // ---- answers
        char say_what[80];
        const char* map = pc_wants(p);
        int len;
        uint8_t sum8 = 0;
        if(u->state == UpdateReceiving || u->state == UpdateChecking) {
            len = snprintf(say_what, sizeof(say_what), "U,%lu", (unsigned long)u->got);
            for(int i = 0; i < len; i++) sum8 ^= (uint8_t)say_what[i];
            len += snprintf(say_what + len, sizeof(say_what) - len, "*%02X PCSCAN3\r\n", sum8);
        } else if(u->state == UpdateDone || u->state == UpdateFailed) {
            len = snprintf(say_what, sizeof(say_what), "V,%d PCSCAN3\r\n", u->state == UpdateDone);
        } else if(p->job == JobSending) {
            len = snprintf(say_what, sizeof(say_what), "DO,%d,%u", p->fix, p->job_id);
            for(int i = 0; i < len; i++) sum8 ^= (uint8_t)say_what[i];
            len += snprintf(say_what + len, sizeof(say_what) - len, "*%02X PCSCAN3\r\n", sum8);
        } else
            len = snprintf(say_what, sizeof(say_what), "PCSCAN3 %d " APP_VERSION "%s%s%s b%d\r\n", API, map, p->host[0] ? "" : " new", *map == ' ' && map[1] == 'm' && !land_known() ? " land0" : "", BUILD);
        ble_say(say_what, len);
        if(usb_any) cable_write(say_what, len);

        if(step || key || drove || shook || burning || p->saver || (note && now < note_until + 50) || now - last_draw > 200) {
            last_draw = now;
            if(want || step) draw();
        }

        // ---- the end of an update
        if(u->state == UpdateChecking) {
            bool ok = update_finish(u->md5);
            u->state = ok ? UpdateDone : UpdateFailed;
            sound_play(ok ? SoundDone : SoundLow);
        }
        if(u->state == UpdateDone && now - update_tick > 2500) esp_restart();

        if(now - last_save > 2000 && memcmp(saved, p->set, sizeof(saved)) != 0) {
            last_save = now;
            memcpy(saved, p->set, sizeof(saved));
            nvs_set_blob(store, "set1", saved, sizeof(saved));
            nvs_commit(store);
        }
        (void)wires;
    }
}
