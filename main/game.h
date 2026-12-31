// Glow Reef - rules. Portable C, no hardware dependencies.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#define N 10
#define TRAY 3
#define MAX_CELLS 9
#define FX_MAX 72
enum { MODE_CLASSIC, MODE_ARCADE };
// Arcade creatures. They ride inside pieces and go off when their block is cleared or blown up.
enum { POW_NONE, POW_PUFFER, POW_TORPEDO, POW_JELLY, POW_FISH, POW_CRAB, POW_COUNT };
extern const char *const POW_NAMES[POW_COUNT];
#define KIND(c) ((c) & 15)   // a cell holds the block kind, plus a creature in the high bits
#define POWER(c) ((c) >> 4)
typedef struct { uint8_t n, w, h, colour, weight; int8_t c[MAX_CELLS][2]; const char *name; uint8_t voice; } shape_t;
extern const shape_t SHAPES[];
extern const int SHAPE_COUNT;
typedef struct {
    uint8_t cell[N][N];      // 0 empty, else block kind 1..7 and maybe a creature
    int8_t tray[TRAY];       // shape index
    uint8_t pow[TRAY], at[TRAY]; // creature carried by each piece, and which of its blocks holds it
    uint8_t mode; uint16_t moves;
    uint32_t score, best, rng;
    bool over;
} game_t;
typedef struct { uint8_t kind; int8_t x0, y0, x1, y1; uint16_t t, dur; } fx_t; // one creature movement, times in ms
typedef struct {
    bool ok; int rows, cols, points;
    int chain, blown;                         // creatures set off, blocks they destroyed
    uint8_t gone[N][N]; uint16_t when[N][N];  // what vanished, and when
    fx_t fx[FX_MAX]; int nfx, end;
    uint8_t fired[POW_COUNT];
} move_t;
void game_new(game_t *g, uint32_t seed); // keeps g->mode and g->best
uint8_t game_block(const game_t *g, int slot, int k); // cell value of a waiting piece's k-th block
bool game_fits(const game_t *g, int shape, int x, int y);
int  game_spots(const game_t *g, int shape);
// Rows and columns that would clear; returns the count.
int  game_preview(const game_t *g, int shape, int x, int y, bool row[N], bool col[N]);
move_t game_place(game_t *g, int slot, int x, int y);
int  game_empty(const game_t *g);
