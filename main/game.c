#include "game.h"
#include <string.h>

const shape_t SHAPES[] = {
    {2, 2, 1, 2, 4, {{0,0}, {1,0}}, "pair across", 0},
    {2, 1, 2, 2, 4, {{0,0}, {0,1}}, "pair down", 1},
    {3, 3, 1, 3, 4, {{0,0}, {1,0}, {2,0}}, "three across", 2},
    {3, 1, 3, 3, 4, {{0,0}, {0,1}, {0,2}}, "three down", 3},
    {4, 4, 1, 4, 3, {{0,0}, {1,0}, {2,0}, {3,0}}, "four across", 4},
    {4, 1, 4, 4, 3, {{0,0}, {0,1}, {0,2}, {0,3}}, "four down", 5},
    {5, 5, 1, 5, 2, {{0,0}, {1,0}, {2,0}, {3,0}, {4,0}}, "five across", 6},
    {5, 1, 5, 5, 2, {{0,0}, {0,1}, {0,2}, {0,3}, {0,4}}, "five down", 7},
    {4, 2, 2, 6, 5, {{0,0}, {1,0}, {0,1}, {1,1}}, "small square", 8},
    {9, 3, 3, 7, 2, {{0,0}, {1,0}, {2,0}, {0,1}, {1,1}, {2,1}, {0,2}, {1,2}, {2,2}}, "big square", 9},
    {3, 2, 2, 2, 2, {{0,0}, {0,1}, {1,1}}, "small corner, gap top right", 10},
    {3, 2, 2, 2, 2, {{1,0}, {0,1}, {1,1}}, "small corner, gap top left", 11},
    {3, 2, 2, 2, 2, {{0,0}, {1,0}, {0,1}}, "small corner, gap bottom right", 12},
    {3, 2, 2, 2, 2, {{0,0}, {1,0}, {1,1}}, "small corner, gap bottom left", 13},
    {5, 3, 3, 7, 1, {{0,0}, {0,1}, {0,2}, {1,2}, {2,2}}, "big corner, gap top right", 14},
    {5, 3, 3, 7, 1, {{2,0}, {2,1}, {0,2}, {1,2}, {2,2}}, "big corner, gap top left", 15},
    {5, 3, 3, 7, 1, {{0,0}, {1,0}, {2,0}, {0,1}, {0,2}}, "big corner, gap bottom right", 16},
    {5, 3, 3, 7, 1, {{0,0}, {1,0}, {2,0}, {2,1}, {2,2}}, "big corner, gap bottom left", 17},
    {4, 3, 2, 5, 1, {{0,0}, {1,0}, {2,0}, {1,1}}, "tee pointing down", 18},
    {4, 3, 2, 5, 1, {{1,0}, {0,1}, {1,1}, {2,1}}, "tee pointing up", 19},
    {4, 3, 2, 4, 1, {{1,0}, {2,0}, {0,1}, {1,1}}, "step up", 20},
    {4, 3, 2, 4, 1, {{0,0}, {1,0}, {1,1}, {2,1}}, "step down", 21},
    {5, 3, 3, 1, 1, {{1,0}, {0,1}, {1,1}, {2,1}, {1,2}}, "plus", 22},
};
const int SHAPE_COUNT = sizeof(SHAPES) / sizeof(SHAPES[0]);

static uint32_t rnd(game_t *g) {
    uint32_t x = g->rng ? g->rng : 0x9E3779B9u;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    return g->rng = x;
}
static int pick(game_t *g) {
    int total = 0;
    for (int i = 0; i < SHAPE_COUNT; i++) total += SHAPES[i].weight;
    int r = rnd(g) % total;
    for (int i = 0;; i++) if ((r -= SHAPES[i].weight) < 0) return i;
}
bool game_fits(const game_t *g, int s, int x, int y) {
    const shape_t *p = &SHAPES[s];
    if (x < 0 || y < 0 || x + p->w > N || y + p->h > N) return false;
    for (int i = 0; i < p->n; i++) if (g->cell[y + p->c[i][1]][x + p->c[i][0]]) return false;
    return true;
}
int game_spots(const game_t *g, int s) {
    int n = 0;
    for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) n += game_fits(g, s, x, y);
    return n;
}
static bool any_move(const game_t *g) {
    for (int i = 0; i < TRAY; i++) if (g->tray[i] >= 0 && game_spots(g, g->tray[i])) return true;
    return false;
}
// Deal three. Redeal a few times if none of them fits, so a fresh tray is rarely a dead end.
static void deal(game_t *g) {
    for (int t = 0; t < 20; t++) {
        for (int i = 0; i < TRAY; i++) g->tray[i] = pick(g);
        if (any_move(g)) return;
    }
}
// Start with some blocks down, about a fifth of the reef and no finished lines.
static void scatter(game_t *g) {
    bool r[N], c[N];
    for (int t = 0, laid = 0; t < 200 && laid < 20; t++) {
        int s = pick(g), x = rnd(g) % N, y = rnd(g) % N; const shape_t *p = &SHAPES[s];
        if (p->n > 5 || !game_fits(g, s, x, y) || game_preview(g, s, x, y, r, c)) continue;
        for (int i = 0; i < p->n; i++) g->cell[y + p->c[i][1]][x + p->c[i][0]] = p->colour;
        laid += p->n;
    }
}
static bool all_fit(const game_t *g) {
    for (int i = 0; i < TRAY; i++) if (!game_spots(g, g->tray[i])) return false;
    return true;
}
void game_new(game_t *g, uint32_t seed) {
    uint32_t best = g->best;
    memset(g, 0, sizeof *g);
    g->best = best; g->rng = seed ? seed : 1;
    for (int i = 0; i < 8; i++) rnd(g);
    scatter(g);
    for (int t = 0; t < 50; t++) { deal(g); if (all_fit(g)) break; }
}
int game_preview(const game_t *g, int s, int x, int y, bool row[N], bool col[N]) {
    uint8_t c[N][N]; int n = 0;
    memcpy(c, g->cell, sizeof c);
    for (int i = 0; i < SHAPES[s].n; i++) c[y + SHAPES[s].c[i][1]][x + SHAPES[s].c[i][0]] = 1;
    for (int a = 0; a < N; a++) {
        row[a] = col[a] = true;
        for (int b = 0; b < N; b++) { row[a] &= c[a][b] != 0; col[a] &= c[b][a] != 0; }
        n += row[a] + col[a];
    }
    return n;
}
move_t game_place(game_t *g, int slot, int x, int y) {
    move_t m = {0};
    if (g->over || slot < 0 || slot >= TRAY || g->tray[slot] < 0 || !game_fits(g, g->tray[slot], x, y)) return m;
    const shape_t *p = &SHAPES[g->tray[slot]];
    bool row[N], col[N];
    m.ok = true;
    game_preview(g, g->tray[slot], x, y, row, col);
    for (int i = 0; i < p->n; i++) g->cell[y + p->c[i][1]][x + p->c[i][0]] = p->colour;
    int eaten = 0;
    for (int r = 0; r < N; r++) {
        m.rows += row[r]; m.cols += col[r];
        for (int c = 0; c < N; c++) if (row[r] || col[c]) { m.gone[r][c] = g->cell[r][c]; g->cell[r][c] = 0; eaten++; }
    }
    // One point a block laid, three a block cleared, multiplied by lines cleared together.
    m.points = p->n + eaten * 3 * (m.rows + m.cols);
    g->score += m.points;
    if (g->score > g->best) g->best = g->score;
    g->tray[slot] = -1;
    m.refilled = true;
    for (int i = 0; i < TRAY; i++) if (g->tray[i] >= 0) m.refilled = false;
    if (m.refilled) deal(g);
    g->over = !any_move(g);
    return m;
}
int game_empty(const game_t *g) {
    int n = 0;
    for (int i = 0; i < N * N; i++) n += !g->cell[i / N][i % N];
    return n;
}
