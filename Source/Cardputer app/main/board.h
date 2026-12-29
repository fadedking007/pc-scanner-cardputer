// The Cardputer Adv's own parts: screen, keys, speaker, battery, light, USB and Bluetooth
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

void board_start(void);
void lcd_show(void); // sends the whole picture
void lcd_light(int percent);
int battery_mv(void);

// Keys: the letter on it, or one of these. Released ones have KEY_UP added.
#define KEY_ENTER 13
#define KEY_BACK 8
#define KEY_TAB 9
#define KEY_RELEASED 0x100
int key_get(int ms); // 0 if there was none
void key_push(int key); // as if it was pressed

void sound_play(uint8_t what); // one of synth.h's sounds
extern volatile uint8_t sound_volume, sound_pack; // 0 to 10, and which kind

void led_set(uint8_t r, uint8_t g, uint8_t b);

bool cable_plugged(void);
size_t cable_read(uint8_t* to, size_t max);
void board_off(void);
void cable_write(const char* s, size_t n);

void ble_start(void);
size_t air_read(uint8_t* to, size_t max);
void ble_say(const char* s, size_t n); // what the PC reads
bool ble_connected(void);
uint32_t ble_code(void); // the pairing code to show, or 0

bool update_finish(const uint8_t* md5);
