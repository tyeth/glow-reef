// Glow Reef - rules. Portable C, no hardware dependencies.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#define N 10
#define TRAY 3
#define MAX_CELLS 9
typedef struct { uint8_t n, w, h, colour, weight; int8_t c[MAX_CELLS][2]; const char *name; uint8_t voice; } shape_t;
extern const shape_t SHAPES[];
extern const int SHAPE_COUNT;
typedef struct {
    uint8_t cell[N][N];      // 0 empty, else block kind 1..7
    int8_t tray[TRAY];       // shape index, -1 when used
    uint32_t score, best, rng;
    bool over;
} game_t;
typedef struct { bool ok; int rows, cols, points; bool refilled; uint8_t gone[N][N]; } move_t;
void game_new(game_t *g, uint32_t seed);
bool game_fits(const game_t *g, int shape, int x, int y);
int  game_spots(const game_t *g, int shape);
// Rows and columns that would clear; returns the count.
int  game_preview(const game_t *g, int shape, int x, int y, bool row[N], bool col[N]);
move_t game_place(game_t *g, int slot, int x, int y);
int  game_empty(const game_t *g);
