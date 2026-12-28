// ESP32-S31-Korvo-1 V1.1 with the 4.3" 800x480 LCD subboard.
#pragma once
#include <stdbool.h>
#include <stdint.h>
typedef enum { BTN_NONE = -1, BTN_SET, BTN_PLAY, BTN_VOL_DOWN, BTN_VOL_UP } button_id_t;
bool board_display_init(void);
uint16_t *board_back_buffer(void);
void board_show(void);                  // swap buffers, wait until the old one is free
void board_display_watch(void);         // call often: restarts the LCD feed if the picture has slipped
bool board_input_init(void);            // touch and buttons
bool board_touch(int *x, int *y);
button_id_t board_button(void);
bool board_audio_init(int rate);
void board_audio_write(int16_t *lr, int frames); // blocks at the sample rate
