#include "board.h"
#include "driver/i2c_master.h"
#include "driver/i2s_std.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_codec_dev.h"
#include "esp_codec_dev_defaults.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_rgb.h"
#include "esp_lcd_touch_gt1151.h"
#include "esp_log.h"
#include "esp_timer.h"
#include <stdlib.h>
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
// Pins, timings and button voltages follow Espressif's esp-bsp for this board (Apache-2.0).
static const char *TAG = "board";
#define TRY(x) do { esp_err_t e_ = (x); if (e_ != ESP_OK) { ESP_LOGW(TAG, "%s: %s", #x, esp_err_to_name(e_)); return false; } } while (0)

static esp_lcd_panel_handle_t panel;
static uint16_t *fbs[2];
static int back = 1;
static SemaphoreHandle_t frame_done;
static i2c_master_bus_handle_t i2c;
static esp_lcd_touch_handle_t tp;
static adc_oneshot_unit_handle_t adc;
static adc_cali_handle_t cali;
static esp_codec_dev_handle_t spk;

// The LCD is fed CHUNK rows at a time from an interrupt. If one is missed the picture stays shifted, and on the
// S31 the driver does not recover. The last chunk is normally copied a fixed time before vsync, so watch that gap.
#define CHUNK 20
#define ROW_US 52
static volatile int64_t wrap_us;
static volatile int gap_us, vsyncs;
static int good_gap;
static bool on_vsync(esp_lcd_panel_handle_t p, const esp_lcd_rgb_panel_event_data_t *e, void *ctx) {
    gap_us = esp_timer_get_time() - wrap_us; vsyncs++; return false;
}
static bool on_frame(esp_lcd_panel_handle_t p, const esp_lcd_rgb_panel_event_data_t *e, void *ctx) {
    wrap_us = esp_timer_get_time();
    BaseType_t woke = pdFALSE; xSemaphoreGiveFromISR(frame_done, &woke); return woke;
}
bool board_display_init(void) {
    esp_lcd_rgb_panel_config_t c = {
        .clk_src = LCD_CLK_SRC_PLL160M, .dma_burst_size = 64, .data_width = 16, .in_color_format = LCD_COLOR_FMT_RGB565,
        .de_gpio_num = 43, .pclk_gpio_num = 40, .vsync_gpio_num = 45, .hsync_gpio_num = 44, .disp_gpio_num = 38,
        .data_gpio_nums = {8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 33, 34, 35, 36},
        .timings = {.pclk_hz = 18000000, .h_res = 800, .v_res = 480,
                    .hsync_pulse_width = 40, .hsync_back_porch = 40, .hsync_front_porch = 48,
                    .vsync_pulse_width = 23, .vsync_back_porch = 32, .vsync_front_porch = 13, .flags.pclk_active_neg = true},
        .num_fbs = 2, .bounce_buffer_size_px = 800 * CHUNK, .flags.fb_in_psram = 1,
    };
    frame_done = xSemaphoreCreateBinary();
    TRY(esp_lcd_new_rgb_panel(&c, &panel));
    esp_lcd_rgb_panel_event_callbacks_t cb = {.on_frame_buf_complete = on_frame, .on_vsync = on_vsync};
    TRY(esp_lcd_rgb_panel_register_event_callbacks(panel, &cb, NULL));
    TRY(esp_lcd_panel_reset(panel));
    TRY(esp_lcd_panel_init(panel));
    TRY(esp_lcd_rgb_panel_get_frame_buffer(panel, 2, (void **)&fbs[0], (void **)&fbs[1]));
    TRY(esp_lcd_panel_disp_on_off(panel, true));
    vTaskDelay(pdMS_TO_TICKS(120)); // nothing else is running yet, so this gap is a healthy one
    good_gap = gap_us;
    ESP_LOGI(TAG, "display ready, gap %d us", good_gap);
    return true;
}
void board_display_watch(void) {
    static int seen, bad;
    if (seen == vsyncs) return;
    seen = vsyncs;
    if (abs(gap_us - good_gap) < CHUNK * ROW_US / 2) { if (bad > 0) bad = 0; else if (bad < 0) bad++; return; }
    if (++bad < 3) return;
    ESP_LOGW(TAG, "display slipped (gap %d us, expected %d), restarting it", gap_us, good_gap);
    esp_lcd_panel_init(panel); // restarts the feed from the top row
    bad = -30; // about a second before it may restart again
}
uint16_t *board_back_buffer(void) { return fbs[back]; }
void board_show(void) {
    esp_lcd_panel_draw_bitmap(panel, 0, 0, 800, 480, fbs[back]);
    xSemaphoreTake(frame_done, 0);
    // In bounce-buffer mode the driver changes buffers at the next frame end, which frees the old one.
    xSemaphoreTake(frame_done, pdMS_TO_TICKS(100));
    back ^= 1;
}
static bool i2c_up(void) {
    if (i2c) return true;
    i2c_master_bus_config_t c = {.i2c_port = 1, .sda_io_num = 0, .scl_io_num = 1, .clk_source = I2C_CLK_SRC_DEFAULT, .flags.enable_internal_pullup = true};
    TRY(i2c_new_master_bus(&c, &i2c));
    return true;
}
static bool touch_up(void) {
    if (!i2c_up()) return false;
    esp_lcd_panel_io_handle_t io;
    const esp_lcd_panel_io_i2c_config_t ic = ESP_LCD_TOUCH_IO_I2C_GT1151_CONFIG();
    const esp_lcd_touch_config_t tc = {.x_max = 800, .y_max = 480, .rst_gpio_num = GPIO_NUM_NC, .int_gpio_num = GPIO_NUM_NC};
    TRY(esp_lcd_new_panel_io_i2c(i2c, &ic, &io));
    if (esp_lcd_touch_new_i2c_gt1151(io, &tc, &tp) != ESP_OK) { tp = NULL; return false; }
    return true;
}
static bool buttons_up(void) {
    adc_oneshot_unit_init_cfg_t u = {.unit_id = ADC_UNIT_1};
    adc_oneshot_chan_cfg_t ch = {.atten = ADC_ATTEN_DB_12, .bitwidth = ADC_BITWIDTH_DEFAULT};
    TRY(adc_oneshot_new_unit(&u, &adc));
    TRY(adc_oneshot_config_channel(adc, ADC_CHANNEL_0, &ch));
#if ADC_CALI_SCHEME_CURVE_FITTING_SUPPORTED
    adc_cali_curve_fitting_config_t k = {.unit_id = ADC_UNIT_1, .chan = ADC_CHANNEL_0, .atten = ADC_ATTEN_DB_12, .bitwidth = ADC_BITWIDTH_DEFAULT};
    if (adc_cali_create_scheme_curve_fitting(&k, &cali) != ESP_OK) cali = NULL;
#endif
    return true;
}
bool board_input_init(void) {
    bool t = touch_up(), b = buttons_up();
    ESP_LOGI(TAG, "touch %s, buttons %s", t ? "ready" : "not found", b ? "ready" : "not found");
    return t || b;
}
bool board_touch(int *x, int *y) {
    static bool down, wait_clear; static int lx, ly, id;
    if (!tp) return false;
    if (esp_lcd_touch_read_data(tp) == ESP_OK) { // anything else means no new report: keep the last state
        esp_lcd_touch_point_data_t d[CONFIG_ESP_LCD_TOUCH_MAX_POINTS]; uint8_t n = 0;
        if (esp_lcd_touch_get_data(tp, d, &n, CONFIG_ESP_LCD_TOUCH_MAX_POINTS) != ESP_OK) n = 0;
        if (!n) down = wait_clear = false;
        else if (!wait_clear) { // follow the first finger only, a second one must not move the piece
            int k = 0;
            if (down) while (k < n && d[k].track_id != id) k++;
            if (k < n) { down = true; id = d[k].track_id; lx = d[k].x; ly = d[k].y; }
            else { down = false; wait_clear = true; }
        }
    }
    *x = lx; *y = ly;
    return down;
}
button_id_t board_button(void) { // four buttons share one resistor ladder
    int raw, mv;
    if (!adc || adc_oneshot_read(adc, ADC_CHANNEL_0, &raw) != ESP_OK) return BTN_NONE;
    if (!cali || adc_cali_raw_to_voltage(cali, raw, &mv) != ESP_OK) mv = raw * 3300 / 4095;
    static const struct { int mv; button_id_t id; } b[] = {{344, BTN_SET}, {743, BTN_PLAY}, {1218, BTN_VOL_DOWN}, {1700, BTN_VOL_UP}};
    for (int i = 0; i < 4; i++) if (mv > b[i].mv - 100 && mv < b[i].mv + 100) return b[i].id;
    return BTN_NONE;
}
bool board_audio_init(int rate) {
    if (!i2c_up()) return false;
    i2s_chan_handle_t tx;
    i2s_chan_config_t cc = I2S_CHANNEL_DEFAULT_CONFIG(1, I2S_ROLE_MASTER);
    cc.auto_clear = true;
    TRY(i2s_new_channel(&cc, &tx, NULL));
    i2s_std_config_t sc = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(rate),
        .slot_cfg = I2S_STD_PHILIP_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO),
        .gpio_cfg = {.mclk = GPIO_NUM_NC, .bclk = 3, .ws = 4, .dout = 5, .din = GPIO_NUM_NC},
    };
    TRY(i2s_channel_init_std_mode(tx, &sc));
    TRY(i2s_channel_enable(tx));
    audio_codec_i2s_cfg_t ic = {.port = 1, .tx_handle = tx};
    audio_codec_i2c_cfg_t cfg = {.port = 1, .addr = ES8389_CODEC_DEFAULT_ADDR, .bus_handle = i2c};
    es8389_codec_cfg_t es = {
        .ctrl_if = audio_codec_new_i2c_ctrl(&cfg), .gpio_if = audio_codec_new_gpio(), .codec_mode = ESP_CODEC_DEV_WORK_MODE_DAC,
        .pa_pin = 7, .hw_gain = {.pa_voltage = 5.0, .codec_dac_voltage = 3.3},
    };
    if (!es.ctrl_if) return false;
    esp_codec_dev_cfg_t dc = {.dev_type = ESP_CODEC_DEV_TYPE_OUT, .codec_if = es8389_codec_new(&es), .data_if = audio_codec_new_i2s_data(&ic)};
    if (!dc.codec_if || !dc.data_if || !(spk = esp_codec_dev_new(&dc))) return false;
    esp_codec_dev_sample_info_t fs = {.bits_per_sample = 16, .channel = 2, .sample_rate = rate};
    if (esp_codec_dev_open(spk, &fs) != ESP_CODEC_DEV_OK) return false;
    esp_codec_dev_set_out_vol(spk, 80);
    return true;
}
void board_audio_write(int16_t *lr, int frames) { esp_codec_dev_write(spk, lr, frames * 4); }
