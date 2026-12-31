// Input handling, drawing and sound cues. Portable C.
#pragma once
#include "game.h"
#define SCR_W 800
#define SCR_H 480
typedef enum { KEY_PREV, KEY_NEXT, KEY_PLACE, KEY_PIECE, KEY_STATUS, KEY_VOICE, KEY_VOL_DOWN, KEY_VOL_UP, KEY_NEW, KEY_BOARD, KEY_MENU } ui_key_t;
typedef struct { uint8_t volume, voice; uint32_t best, arcade; uint8_t mode; } ui_save_t; // new fields go last, so older saves still load
void ui_init(uint16_t *background, uint32_t seed, ui_save_t saved);
void ui_touch(bool down, int x, int y, uint32_t ms);
void ui_key(ui_key_t k);
bool ui_tick(uint32_t ms);          // true when a redraw is needed
void ui_draw(uint16_t *fb);
bool ui_take_save(ui_save_t *out);  // true when settings or best score changed
game_t *ui_game(void);
