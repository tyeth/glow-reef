#include "audio.h"
#include "board.h"
#include "driver/uart.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs_flash.h"
#include "ui.h"

extern const uint8_t voice_bin[] asm("_binary_voice_bin_start");
static const char *TAG = "glowreef";
static uint32_t ms(void) { return esp_timer_get_time() / 1000; }

static void audio_task(void *arg) {
    static int16_t buf[256 * 2];
    for (;;) { audio_render(buf, 256); board_audio_write(buf, 256); }
}
// Tap: VOL-/VOL+ step through fitting places, PLAY places, SET next piece.
// Hold: VOL-/VOL+ volume, PLAY voice on or off, SET hear the score and piece.
static void poll_buttons(uint32_t t) {
    static const ui_key_t tap[] = {KEY_PIECE, KEY_PLACE, KEY_PREV, KEY_NEXT}, hold[] = {KEY_STATUS, KEY_VOICE, KEY_VOL_DOWN, KEY_VOL_UP};
    static button_id_t raw = BTN_NONE, cur = BTN_NONE; static uint32_t since, pressed; static bool held;
    button_id_t b = board_button();
    if (b != raw) { raw = b; since = t; }
    if (t - since >= 25 && raw != cur) {
        if (cur != BTN_NONE && !held) ui_key(tap[cur]);
        cur = raw; pressed = t; held = false;
    }
    if (cur != BTN_NONE && t - pressed > (held ? 450 : 650)) {
        if (!held || cur >= BTN_VOL_DOWN) ui_key(hold[cur]);
        held = true; pressed = t;
    }
}
static void poll_serial(void) {
    uint8_t c;
    while (uart_read_bytes(UART_NUM_0, &c, 1, 0) == 1) switch (c) {
        case 'a': ui_key(KEY_PREV); break;
        case 'd': ui_key(KEY_NEXT); break;
        case ' ': case '\r': ui_key(KEY_PLACE); break;
        case 'p': case '\t': ui_key(KEY_PIECE); break;
        case 's': ui_key(KEY_STATUS); break;
        case 'b': ui_key(KEY_BOARD); break;
        case 'v': ui_key(KEY_VOICE); break;
        case '-': ui_key(KEY_VOL_DOWN); break;
        case '+': case '=': ui_key(KEY_VOL_UP); break;
        case 'm': ui_key(KEY_MENU); break;
        case 'N': ui_key(KEY_NEW); break;
        case '?': printf("a/d previous/next place, space place, p next piece, s status, b board, v voice, -/+ volume, N new game, m menu\n"); break;
    }
}
void app_main(void) {
    if (nvs_flash_init() != ESP_OK) { nvs_flash_erase(); nvs_flash_init(); }
    nvs_handle_t nvs = 0;
    ui_save_t save = {.volume = 6, .voice = 1, .best = 0};
    if (nvs_open("glowreef", NVS_READWRITE, &nvs) == ESP_OK) { size_t n = sizeof save; nvs_get_blob(nvs, "save", &save, &n); }
    uart_driver_install(UART_NUM_0, 256, 0, 0, NULL, 0);

    bool screen = board_display_init();
    uint16_t *bg = heap_caps_malloc(SCR_W * SCR_H * 2, MALLOC_CAP_SPIRAM);
    if (!bg) { ESP_LOGW(TAG, "PSRAM not found, cannot start"); return; }
    board_input_init();
    audio_init(voice_bin);
    ui_init(bg, esp_random(), save);
    if (board_audio_init(AUDIO_RATE)) xTaskCreatePinnedToCore(audio_task, "audio", 4096, NULL, 10, NULL, 1);
    else ESP_LOGW(TAG, "speaker not found, playing silently");
    if (!screen) ESP_LOGW(TAG, "screen not found, buttons and voice still work");
    printf("Glow Reef ready. Press ? for keys.\n");

    int frames = 0; int64_t draw_us = 0; bool was_down = false;
    for (;;) {
        uint32_t t = ms(); int x = 0, y = 0;
        bool down = board_touch(&x, &y);
        if (screen) board_display_watch();
        ui_touch(down, x, y, t);
        poll_buttons(t);
        poll_serial();
        bool drew = ui_tick(t) && screen;
        if (drew) {
            int64_t a = esp_timer_get_time();
            ui_draw(board_back_buffer());
            draw_us += esp_timer_get_time() - a; frames++;
            board_show();
        }
        if (!down && was_down && frames > 5) printf("Drawing: %d frames, %d us each\n", frames, (int)(draw_us / frames));
        if (!down) { frames = 0; draw_us = 0; }
        was_down = down;
        if (ui_take_save(&save) && nvs) { nvs_set_blob(nvs, "save", &save, sizeof save); nvs_commit(nvs); }
        vTaskDelay(pdMS_TO_TICKS(drew ? 1 : 8)); // board_show already waited for the screen
    }
}
