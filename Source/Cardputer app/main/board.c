#include "board.h"
#include "synth.h"
#include "gui/canvas.h"
#include <driver/gpio.h>
#include <driver/i2c_master.h>
#include <driver/i2s_std.h>
#include <driver/ledc.h>
#include <driver/rmt_tx.h>
#include <driver/spi_master.h>
#include <driver/usb_serial_jtag.h>
#include <esp_adc/adc_cali.h>
#include <esp_adc/adc_cali_scheme.h>
#include <esp_adc/adc_oneshot.h>
#include <esp_check.h>
#include <esp_timer.h>
#include <esp_sleep.h>
#include <hal/usb_serial_jtag_ll.h>
#include <esp_rom_sys.h>
#include <esp_system.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>
#include <math.h>
#include <string.h>

// ---------- screen ----------
// An ST7789 with 240 by 135 dots. The numbers are the same as in M5Stack's own library (M5GFX, MIT).

static spi_device_handle_t lcd;
#define LCD_DC 34

static void lcd_send(const uint8_t* data, size_t n, int dc) {
    if(!n) return;
    gpio_set_level(LCD_DC, dc);
    spi_transaction_t t = {.length = n * 8, .tx_buffer = data};
    spi_device_polling_transmit(lcd, &t);
}

static void lcd_cmd(uint8_t cmd, const uint8_t* data, size_t n) {
    static DMA_ATTR uint8_t b[16];
    b[0] = cmd;
    lcd_send(b, 1, 0);
    memcpy(b, data, n);
    lcd_send(b, n, 1);
}
#define CMD(c, ...) lcd_cmd(c, (const uint8_t[]){__VA_ARGS__}, sizeof((const uint8_t[]){__VA_ARGS__}))

static void lcd_start(void) {
    gpio_config_t out = {.pin_bit_mask = 1ULL << LCD_DC | 1ULL << 33, .mode = GPIO_MODE_OUTPUT};
    gpio_config(&out);
    spi_bus_config_t bus = {.sclk_io_num = 36, .mosi_io_num = 35, .miso_io_num = -1, .quadwp_io_num = -1, .quadhd_io_num = -1, .max_transfer_sz = 32768};
    ESP_ERROR_CHECK(spi_bus_initialize(SPI3_HOST, &bus, SPI_DMA_CH_AUTO));
    spi_device_interface_config_t dev = {.clock_speed_hz = 40000000, .mode = 0, .spics_io_num = 37, .queue_size = 1, .flags = SPI_DEVICE_HALFDUPLEX | SPI_DEVICE_3WIRE};
    ESP_ERROR_CHECK(spi_bus_add_device(SPI3_HOST, &dev, &lcd));
    gpio_set_level(33, 0);
    vTaskDelay(pdMS_TO_TICKS(10));
    gpio_set_level(33, 1);
    vTaskDelay(pdMS_TO_TICKS(120));
    lcd_cmd(0x11, NULL, 0); // wake up
    vTaskDelay(pdMS_TO_TICKS(120));
    CMD(0xB7, 0x35);
    CMD(0xBB, 0x28);
    CMD(0xC0, 0x0C);
    CMD(0xC2, 0x01, 0xFF);
    CMD(0xC3, 0x10);
    CMD(0xC4, 0x20);
    CMD(0xD0, 0xA4, 0xA1);
    CMD(0xB0, 0x00, 0xC0);
    CMD(0xE0, 0xD0, 0x00, 0x02, 0x07, 0x0A, 0x28, 0x32, 0x44, 0x42, 0x06, 0x0E, 0x12, 0x14, 0x17);
    CMD(0xE1, 0xD0, 0x00, 0x02, 0x07, 0x0A, 0x28, 0x31, 0x54, 0x47, 0x0E, 0x1C, 0x17, 0x1B, 0x1E);
    CMD(0x3A, 0x55); // 16 bits for each dot
    CMD(0x36, 0x68); // sideways, and blue before red
    lcd_cmd(0x21, NULL, 0);
    lcd_cmd(0x13, NULL, 0);
    CMD(0x2A, 0, 40, (40 + SCREEN_W - 1) >> 8, (40 + SCREEN_W - 1) & 255);
    CMD(0x2B, 0, 53, 0, 53 + SCREEN_H - 1);
    memset(screen, 0, sizeof(screen));
    lcd_show();
    lcd_cmd(0x29, NULL, 0);
    ledc_timer_config_t timer = {.speed_mode = LEDC_LOW_SPEED_MODE, .duty_resolution = LEDC_TIMER_10_BIT, .timer_num = LEDC_TIMER_0, .freq_hz = 1000, .clk_cfg = LEDC_AUTO_CLK};
    ledc_timer_config(&timer);
    ledc_channel_config_t ch = {.gpio_num = 38, .speed_mode = LEDC_LOW_SPEED_MODE, .channel = LEDC_CHANNEL_0, .timer_sel = LEDC_TIMER_0};
    ledc_channel_config(&ch);
}

void lcd_show(void) {
    lcd_cmd(0x2C, NULL, 0);
    const uint8_t* at = (const uint8_t*)screen;
    for(size_t left = sizeof(screen); left;) {
        size_t n = left > 32640 ? 32640 : left;
        lcd_send(at, n, 1);
        at += n;
        left -= n;
    }
}

void lcd_light(int percent) {
    // It only starts to glow at about 6%
    int duty = percent <= 0 ? 0 : 60 + percent * 963 / 100;
    ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, duty);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0);
}

// ---------- keys ----------
// A TCA8418 looks after the keyboard and keeps a list of what was pressed.

static i2c_master_bus_handle_t i2c;
static i2c_master_dev_handle_t keys, codec;
static QueueHandle_t key_queue;

static esp_err_t reg_set(i2c_master_dev_handle_t d, uint8_t reg, uint8_t v) {
    return i2c_master_transmit(d, (uint8_t[]){reg, v}, 2, 50);
}

static int reg_get(i2c_master_dev_handle_t d, uint8_t reg) {
    uint8_t v;
    return i2c_master_transmit_receive(d, &reg, 1, &v, 1, 50) == ESP_OK ? v : -1;
}

static const char layout[4][15] = {
    "`1234567890-=\b",
    "\tqwertyuiop[]\\",
    "\1\2asdfghjkl;'\r",
    "\3\4\5zxcvbnm,./ ",
};

static void key_task(void* arg) {
    (void)arg;
    while(true) {
        vTaskDelay(pdMS_TO_TICKS(10));
        if(gpio_get_level(11)) continue; // low while there's something in the list
        for(int i = 0; i < 12; i++) {
            int e = reg_get(keys, 0x04);
            if(e <= 0) break;
            int row = ((e & 0x7F) - 1) / 10, col = ((e & 0x7F) - 1) % 10;
            if(row > 6 || col > 7) continue;
            int key = (uint8_t)layout[col % 4][row * 2 + (col > 3)] | (e & 0x80 ? 0 : KEY_RELEASED);
            xQueueSend(key_queue, &key, 0);
        }
        reg_set(keys, 0x02, 0x1F);
    }
}

int key_get(int ms) {
    int key;
    return xQueueReceive(key_queue, &key, pdMS_TO_TICKS(ms)) ? key : 0;
}

void key_push(int key) {
    xQueueSend(key_queue, &key, 0);
}

static void keys_start(void) {
    key_queue = xQueueCreate(16, sizeof(int));
    gpio_config_t in = {.pin_bit_mask = 1ULL << 11, .mode = GPIO_MODE_INPUT, .pull_up_en = 1};
    gpio_config(&in);
    static const uint8_t setup[][2] = {
        {0x23, 0}, {0x24, 0}, {0x25, 0}, {0x20, 0xFF}, {0x21, 0xFF}, {0x22, 0xFF}, {0x26, 0}, {0x27, 0}, {0x28, 0},
        {0x1A, 0xFF}, {0x1B, 0xFF}, {0x1C, 0xFF}, {0x1D, 0x7F}, {0x1E, 0xFF}};
    for(size_t i = 0; i < sizeof(setup) / 2; i++) reg_set(keys, setup[i][0], setup[i][1]);
    while(reg_get(keys, 0x04) > 0) {}
    for(int r = 0x11; r < 0x14; r++) reg_get(keys, r);
    reg_set(keys, 0x02, 0x1F);
    reg_set(keys, 0x01, 0x01); // say so when a key is pressed
    xTaskCreatePinnedToCore(key_task, "keys", 3072, NULL, 6, NULL, 0);
}

// ---------- sound ----------

#define RATE SYNTH_RATE
static i2s_chan_handle_t i2s;
static QueueHandle_t tunes;
volatile uint8_t sound_volume = 6, sound_pack;

static void sound_task(void* arg) {
    (void)arg;
    static int16_t one[240], b[240 * 2];
    uint8_t what[2];
    bool on = false;
    int quiet = 0;
    while(true) {
        // New ones start right away, over the ones that are still ringing
        while(xQueueReceive(tunes, what, on ? 0 : portMAX_DELAY)) {
            if(!on) i2s_channel_enable(i2s);
            on = true;
            quiet = 0;
            synth_play(what[0], what[1]);
        }
        bool any = synth_render(one, 240, sound_volume * sound_volume / 80.0f);
        for(int i = 0; i < 240; i++) b[i * 2] = b[i * 2 + 1] = one[i];
        size_t done;
        i2s_channel_write(i2s, b, sizeof(b), &done, 200);
        quiet = any ? 0 : quiet + 1;
        if(quiet > 40) {
            i2s_channel_disable(i2s);
            on = false;
        }
    }
}

void sound_play(uint8_t what) {
    uint8_t w[2] = {sound_pack, what};
    if(tunes && sound_volume) xQueueSend(tunes, w, 0);
}

static void sound_start(void) {
    i2s_chan_config_t chan = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_1, I2S_ROLE_MASTER);
    chan.auto_clear = true;
    if(i2s_new_channel(&chan, &i2s, NULL) != ESP_OK) return;
    i2s_std_config_t std = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(RATE),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO),
        .gpio_cfg = {.mclk = -1, .bclk = 41, .ws = 43, .dout = 42, .din = -1},
    };
    if(i2s_channel_init_std_mode(i2s, &std) != ESP_OK) return;
    // The ES8311 makes its own clock from the bit clock. Same settings as M5Stack's library (M5Unified, MIT).
    static const uint8_t setup[][2] = {{0x00, 0x80}, {0x01, 0xB5}, {0x02, 0x18}, {0x0D, 0x01}, {0x12, 0x00}, {0x13, 0x10}, {0x32, 0xBF}, {0x37, 0x08}};
    for(size_t i = 0; i < sizeof(setup) / 2; i++)
        if(reg_set(codec, setup[i][0], setup[i][1]) != ESP_OK) return;
    tunes = xQueueCreate(6, 2);
    xTaskCreatePinnedToCore(sound_task, "sound", 4096, NULL, 7, NULL, 0);
}

// ---------- battery ----------

static adc_oneshot_unit_handle_t adc;
static adc_cali_handle_t cali;

static void battery_start(void) {
    adc_oneshot_unit_init_cfg_t unit = {.unit_id = ADC_UNIT_1};
    if(adc_oneshot_new_unit(&unit, &adc) != ESP_OK) return;
    adc_oneshot_chan_cfg_t ch = {.atten = ADC_ATTEN_DB_12, .bitwidth = ADC_BITWIDTH_12};
    adc_oneshot_config_channel(adc, ADC_CHANNEL_9, &ch);
    adc_cali_curve_fitting_config_t fit = {.unit_id = ADC_UNIT_1, .chan = ADC_CHANNEL_9, .atten = ADC_ATTEN_DB_12, .bitwidth = ADC_BITWIDTH_12};
    adc_cali_create_scheme_curve_fitting(&fit, &cali);
}

int battery_mv(void) {
    int sum = 0, mv, n = 0;
    for(int i = 0; adc && i < 16; i++)
        if(adc_oneshot_get_calibrated_result(adc, cali, ADC_CHANNEL_9, &mv) == ESP_OK) {
            sum += mv;
            n++;
        }
    return n ? sum * 2 / n : 0;
}

// ---------- the little light ----------

static rmt_channel_handle_t rmt;
static rmt_encoder_handle_t bytes;

static void led_start(void) {
    rmt_tx_channel_config_t ch = {.gpio_num = 21, .clk_src = RMT_CLK_SRC_DEFAULT, .resolution_hz = 10000000, .mem_block_symbols = 48, .trans_queue_depth = 2};
    if(rmt_new_tx_channel(&ch, &rmt) != ESP_OK) return;
    rmt_bytes_encoder_config_t enc = {
        .bit0 = {.level0 = 1, .duration0 = 3, .level1 = 0, .duration1 = 9},
        .bit1 = {.level0 = 1, .duration0 = 9, .level1 = 0, .duration1 = 3},
        .flags.msb_first = 1};
    rmt_new_bytes_encoder(&enc, &bytes);
    rmt_enable(rmt);
}

void led_set(uint8_t r, uint8_t g, uint8_t b) {
    static uint8_t dots[3];
    if(!rmt || !bytes) return;
    rmt_tx_wait_all_done(rmt, 10);
    dots[0] = g;
    dots[1] = r;
    dots[2] = b;
    rmt_transmit_config_t t = {0};
    rmt_transmit(rmt, bytes, dots, 3, &t);
}

// ---------- USB ----------

bool cable_plugged(void) {
    return usb_serial_jtag_is_connected();
}

size_t cable_read(uint8_t* to, size_t max) {
    int n = usb_serial_jtag_read_bytes(to, max, 0);
    return n > 0 && n <= (int)max ? n : 0;
}

// Straight to the chip: the driver's own way out sometimes stops when both sides talk at once
static bool cable_ready(int wait_ms) {
    int64_t end = esp_timer_get_time() + wait_ms * 1000;
    while(!usb_serial_jtag_ll_txfifo_writable()) {
        if(esp_timer_get_time() > end) return false;
        if(wait_ms > 5) taskYIELD();
    }
    return true;
}

void cable_write(const char* s, size_t n) {
    static bool deaf; // nobody took the last one, so don't wait for them again
    if(!cable_ready(deaf ? 0 : 40)) {
        deaf = true;
        return;
    }
    deaf = false;
    size_t sent = 0;
    while(n) {
        if(!cable_ready(40)) {
            deaf = true;
            return;
        }
        sent = usb_serial_jtag_ll_write_txfifo((const uint8_t*)s, n > 64 ? 64 : n);
        usb_serial_jtag_ll_txfifo_flush();
        s += sent;
        n -= sent;
    }
    // A full packet only counts as finished after a short one
    if(sent == 64 && cable_ready(40)) usb_serial_jtag_ll_txfifo_flush();
}

void board_off(void) {
    lcd_light(0);
    lcd_cmd(0x28, NULL, 0); // screen off
    lcd_cmd(0x10, NULL, 0); // and asleep
    vTaskDelay(pdMS_TO_TICKS(150));
    // The button on the side turns it back on
    esp_sleep_enable_ext0_wakeup(GPIO_NUM_0, 0);
    esp_deep_sleep_start();
}

void board_start(void) {
    lcd_start();
    i2c_master_bus_config_t bus = {.i2c_port = 1, .sda_io_num = 8, .scl_io_num = 9, .clk_source = I2C_CLK_SRC_DEFAULT, .glitch_ignore_cnt = 7, .flags.enable_internal_pullup = 1};
    ESP_ERROR_CHECK(i2c_new_master_bus(&bus, &i2c));
    i2c_device_config_t dev = {.dev_addr_length = I2C_ADDR_BIT_LEN_7, .device_address = 0x34, .scl_speed_hz = 400000};
    i2c_master_bus_add_device(i2c, &dev, &keys);
    dev.device_address = 0x18;
    i2c_master_bus_add_device(i2c, &dev, &codec);
    keys_start();
    sound_start();
    battery_start();
    led_start();
    usb_serial_jtag_driver_config_t usb = {.tx_buffer_size = 2048, .rx_buffer_size = 16384};
    esp_err_t e = usb_serial_jtag_driver_install(&usb);
    if(e != ESP_OK) esp_rom_printf("usb driver: %s, free %d\n", esp_err_to_name(e), (int)esp_get_free_heap_size());
}
