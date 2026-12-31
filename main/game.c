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
    {1, 1, 1, 1, 2, {{0,0}}, "single block", 23},
};
const int SHAPE_COUNT = sizeof(SHAPES) / sizeof(SHAPES[0]);

const char *const POW_NAMES[POW_COUNT] = {"", "puffer", "torpedo", "jellyfish", "flying fish", "crab"};

static uint32_t rnd(game_t *g) {
    uint32_t x = g->rng ? g->rng : 0x9E3779B9u;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    return g->rng = x;
}
#ifndef RAMP_C
#define RAMP_C 40
#define RAMP_A 25
#endif
static int pick(game_t *g) {
    // Pieces of four or more blocks slowly become more common, single blocks stay rare.
    int lv = g->moves / (g->mode == MODE_ARCADE ? RAMP_A : RAMP_C), total = 0, w[sizeof(SHAPES) / sizeof(SHAPES[0])];
    if (lv > 12) lv = 12;
    for (int i = 0; i < SHAPE_COUNT; i++) total += w[i] = SHAPES[i].weight * (SHAPES[i].n > 3 ? 4 + lv : 4);
    int r = rnd(g) % total;
    for (int i = 0;; i++) if ((r -= w[i]) < 0) return i;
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
// Fill one tray slot. If nothing in the tray fits, try again: often early on, less as the game goes on.
static void deal(game_t *g, int slot, bool lucky) {
    int tries = 8 - g->moves / 40; if (tries < 1) tries = 1;
    for (int t = 0; t < tries; t++) { g->tray[slot] = pick(g); if (any_move(g)) break; }
    bool p = g->mode == MODE_ARCADE && (lucky || rnd(g) % 100 < 20);
    g->pow[slot] = p ? 1 + rnd(g) % (POW_COUNT - 1) : 0;
    g->at[slot] = rnd(g) % SHAPES[g->tray[slot]].n;
}
uint8_t game_block(const game_t *g, int slot, int k) {
    return SHAPES[g->tray[slot]].colour | (g->pow[slot] && g->at[slot] == k ? g->pow[slot] << 4 : 0);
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
    uint32_t best = g->best; uint8_t mode = g->mode;
    memset(g, 0, sizeof *g);
    g->best = best; g->mode = mode; g->rng = seed ? seed : 1;
    for (int i = 0; i < 8; i++) rnd(g);
    scatter(g);
    if (g->mode == MODE_ARCADE) for (int k = 0; k < 2;) { // two creatures are already waiting on the reef
        uint8_t *c = &g->cell[rnd(g) % N][rnd(g) % N];
        if (*c && !POWER(*c)) { *c |= (1 + rnd(g) % (POW_COUNT - 1)) << 4; k++; }
    }
    for (int t = 0; t < 50; t++) { for (int i = 0; i < TRAY; i++) deal(g, i, false); if (all_fit(g)) break; }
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
// ---------- creatures ----------
typedef struct { game_t *g; move_t *m; struct { uint8_t p; int8_t x, y; int t; } q[N * N]; int n; } blast_t;
static bool pop(blast_t *b, int x, int y, int t) { // destroy one block; a creature inside joins the queue
    if (x < 0 || y < 0 || x >= N || y >= N || !b->g->cell[y][x]) return false;
    uint8_t c = b->g->cell[y][x];
    b->g->cell[y][x] = 0; b->m->gone[y][x] = c; b->m->when[y][x] = t;
    if (t > b->m->end) b->m->end = t;
    if (POWER(c)) { int i = b->n++; b->q[i].p = POWER(c); b->q[i].x = x; b->q[i].y = y; b->q[i].t = t + 120; }
    return true;
}
static void fx(blast_t *b, int kind, int x0, int y0, int x1, int y1, int t, int dur) {
    if (t + dur > b->m->end) b->m->end = t + dur;
    if (b->m->nfx < FX_MAX) b->m->fx[b->m->nfx++] = (fx_t){kind, x0, y0, x1, y1, t, dur};
}
static bool random_block(game_t *g, int *x, int *y) {
    int n = N * N - game_empty(g); if (!n) return false;
    n = rnd(g) % n;
    for (int i = 0; i < N * N; i++) if (g->cell[i / N][i % N] && !n--) { *x = i % N; *y = i / N; return true; }
    return false;
}
static int unleash(blast_t *b, int p, int x, int y, int t) {
    static const int8_t D[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
    game_t *g = b->g; int hit = 0;
    if (p == POW_PUFFER) { // swells up and bursts
        fx(b, p, x, y, x, y, t, 420);
        for (int dy = -2; dy <= 2; dy++) for (int dx = -2; dx <= 2; dx++) if (dx * dx + dy * dy <= 5) hit += pop(b, x + dx, y + dy, t + 60 * (dx * dx + dy * dy > 2) + 60);
    } else if (p == POW_TORPEDO) { // four torpedoes, one along each arm of the row and column
        fx(b, p, x, y, x, y, t, 45 * N);
        for (int d = 1; d < N; d++) for (int k = 0; k < 4; k++) hit += pop(b, x + D[k][0] * d, y + D[k][1] * d, t + 45 * d);
    } else if (p == POW_JELLY) { // stings every block of the commonest colour
        int n[16] = {0}, best = 0, i = 0;
        for (int k = 0; k < N * N; k++) n[KIND(g->cell[k / N][k % N])]++;
        for (int k = 1; k < 16; k++) if (n[k] > n[best] || !best) best = k;
        for (int k = 0; k < N * N; k++) if (g->cell[k / N][k % N] && KIND(g->cell[k / N][k % N]) == best) {
            fx(b, p, x, y, k % N, k / N, t + i * 22, 240); hit += pop(b, k % N, k / N, t + i * 22 + 120); i++;
        }
    } else if (p == POW_FISH) { // four fish leap out and crash into random blocks
        for (int i = 0, tx, ty; i < 4 && random_block(g, &tx, &ty); i++) {
            int at = t + i * 130 + 520;
            fx(b, p, x, y, tx, ty, at - 520, 520); hit += pop(b, tx, ty, at);
            for (int k = 0; k < 4; k++) if (rnd(g) & 1) hit += pop(b, tx + D[k][0], ty + D[k][1], at + 50);
        }
    } else { // the crab scuttles off, eating whatever it walks over
        for (int i = 0; i < 14; i++, t += 95) {
            int k = rnd(g) & 3, nx, ny;
            for (int j = 0; j < 4; j++) { int q = (k + j) & 3, a = x + D[q][0], c = y + D[q][1]; if (a >= 0 && c >= 0 && a < N && c < N && g->cell[c][a]) { k = q; break; } }
            nx = x + D[k][0]; ny = y + D[k][1];
            if (nx < 0 || ny < 0 || nx >= N || ny >= N) { nx = x - D[k][0]; ny = y - D[k][1]; }
            fx(b, p, x, y, nx, ny, t, 95); hit += pop(b, nx, ny, t + 95); x = nx; y = ny;
        }
    }
    return hit;
}
move_t game_place(game_t *g, int slot, int x, int y) {
    move_t m = {0};
    if (g->over || slot < 0 || slot >= TRAY || g->tray[slot] < 0 || !game_fits(g, g->tray[slot], x, y)) return m;
    const shape_t *p = &SHAPES[g->tray[slot]];
    bool row[N], col[N]; blast_t b = {.g = g, .m = &m};
    m.ok = true;
    game_preview(g, g->tray[slot], x, y, row, col);
    for (int i = 0; i < p->n; i++) g->cell[y + p->c[i][1]][x + p->c[i][0]] = game_block(g, slot, i);
    int eaten = 0;
    for (int r = 0; r < N; r++) {
        m.rows += row[r]; m.cols += col[r];
        for (int c = 0; c < N; c++) if (row[r] || col[c]) eaten += pop(&b, c, r, 0);
    }
    for (int i = 0; i < b.n; i++) { m.chain++; m.fired[b.q[i].p]++; m.blown += unleash(&b, b.q[i].p, b.q[i].x, b.q[i].y, b.q[i].t); }
    // One point a block laid, three a block cleared, multiplied by lines cleared together.
    // Blocks destroyed by creatures score five, multiplied by how many creatures went off.
    m.points = p->n + eaten * 3 * (m.rows + m.cols) + m.blown * 5 * m.chain;
    g->score += m.points;
    if (g->score > g->best) g->best = g->score;
    if (g->moves < 60000) g->moves++;
    deal(g, slot, m.rows + m.cols > 1);
    g->over = !any_move(g);
    return m;
}
int game_empty(const game_t *g) {
    int n = 0;
    for (int i = 0; i < N * N; i++) n += !g->cell[i / N][i % N];
    return n;
}
