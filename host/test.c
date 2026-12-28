// Host checks: rules, a soak with random and careful players, UI input paths, screenshots, audio.
#include "../main/ui.h"
#include "../main/audio.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static uint16_t bg[SCR_W * SCR_H], fb[SCR_W * SCR_H];
static void shot(const char *n) {
    ui_draw(fb); char p[64]; snprintf(p, 64, "out/%s.ppm", n); FILE *f = fopen(p, "wb");
    fprintf(f, "P6 %d %d 255\n", SCR_W, SCR_H);
    for (int i = 0; i < SCR_W * SCR_H; i++) { int c = fb[i]; uint8_t o[3] = {(c >> 11) * 255 / 31, (c >> 5 & 63) * 255 / 63, (c & 31) * 255 / 31}; fwrite(o, 1, 3, f); }
    fclose(f);
}
static int shape(const char *n) { for (int i = 0; i < SHAPE_COUNT; i++) if (!strcmp(SHAPES[i].name, n)) return i; abort(); }
static void rules(void) {
    game_t g = {0}; game_new(&g, 5);
    memset(g.cell, 0, sizeof g.cell);
    for (int i = 0; i < N; i++) { if (i != 4) g.cell[3][i] = 1; if (i != 3 && i != 2) g.cell[i][4] = 1; }
    g.cell[9][9] = 2; g.tray[0] = shape("pair down"); g.score = 0;
    for (int i = 0; i < SHAPE_COUNT; i++) assert(SHAPES[i].n >= 2);
    assert(!game_fits(&g, g.tray[0], 0, 2) && !game_fits(&g, shape("pair across"), 9, 0) && !game_fits(&g, 0, -1, 0));
    move_t m = game_place(&g, 0, 4, 2);
    assert(m.ok && m.rows == 1 && m.cols == 1 && m.points == 2 + 19 * 3 * 2 && g.score == 116);
    assert(game_empty(&g) == 99 && g.cell[9][9] == 2 && g.tray[0] == -1 && !m.refilled);
    assert(!game_place(&g, 0, 0, 0).ok);
    // A deliberately impossible board with one gap of two: filling it must end the game.
    for (int i = 0; i < 100; i++) g.cell[i / 10][i % 10] = (i / 10 + i) & 1;
    g.cell[0][1] = 0; g.tray[0] = shape("pair across"); g.tray[1] = g.tray[2] = shape("big square");
    assert(game_place(&g, 0, 0, 0).ok && g.over);
}
static int pick_move(const game_t *gp, int smart, int *os, int *ox, int *oy) {
    game_t g = *gp;
            int bs = -1, bx = 0, by = 0, bv = -(1 << 30), seen = 0;
            for (int s = 0; s < TRAY; s++) if (g.tray[s] >= 0) for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) if (game_fits(&g, g.tray[s], x, y)) {
                int v; seen++;
                if (smart) { game_t h = g; move_t m = game_place(&h, s, x, y); v = (m.rows + m.cols) * 40;
                    for (int j = 0; j < N; j++) for (int i = 0; i < N; i++) { v -= i && (!h.cell[j][i] != !h.cell[j][i-1]); v -= j && (!h.cell[j][i] != !h.cell[j-1][i]); }
                } else v = rand();
                if (v > bv) { bv = v; bs = s; bx = x; by = y; }
            }
            *os = bs; *ox = bx; *oy = by; return seen;
}
static void soak(int smart, int games) {
    long moves = 0; double pts = 0; int least = 1 << 30;
    for (int k = 0; k < games; k++) {
        game_t g = {0}; game_new(&g, k * 7919 + 1); int n = 0;
        while (!g.over && n < 5000) {
            int bs, bx, by; int seen = pick_move(&g, smart, &bs, &bx, &by);
            assert(seen); int e = game_empty(&g), c = SHAPES[g.tray[bs]].n; move_t m = game_place(&g, bs, bx, by); assert(m.ok); n++;
            int gone = 0; for (int i = 0; i < 100; i++) gone += !!m.gone[i / 10][i % 10];
            assert(game_empty(&g) == e - c + gone);
        }
        moves += n; pts += g.score; if (n < least) least = n;
    }
    printf("%s player: %d games, mean %ld moves (shortest %d), mean score %.0f\n", smart ? "careful" : "random ", games, moves / games, least, pts / games);
}
int main(void) {
    rules(); soak(0, 2000); soak(1, 60);
    FILE *f = fopen("main/voice.bin", "rb"); static uint8_t v[4 << 20]; assert(fread(v, 1, sizeof v, f)); fclose(f);
    audio_init(v); freopen("out/console.txt", "w", stdout);
    ui_save_t sv = {6, 1, 300}; ui_init(bg, 42, sv); game_t *g = ui_game();
    uint32_t t = 1000; ui_tick(t); shot("1_start");
    // Set up a nearly full row and column, then drag a piece from the rack to complete both.
    for (int i = 0; i < N; i++) { if (i != 6) g->cell[7][i] = 1 + i % 7; if (i != 7 && i != 6) g->cell[i][6] = 1 + (i * 3) % 7; }
    g->cell[2][1] = 3; g->cell[2][2] = 6; g->cell[9][0] = 7; g->score = 214;
    g->tray[0] = shape("tee pointing down"); g->tray[1] = shape("pair down"); g->tray[2] = shape("big corner, gap top left");
    ui_touch(true, 630, 300, t += 10); assert(ui_tick(t));
    int X = 24 + 6 * 44 + 22, Y = 20 + 7 * 44 + 56;
    for (int i = 1; i <= 20; i++) { ui_touch(true, 630 + (X - 630) * i / 20, 300 + (Y - 300) * i / 20, t += 16); ui_tick(t); }
    shot("2_drag"); ui_touch(false, 0, 0, t += 16);
    assert(g->score == 214 + 2 + 19 * 6 && g->tray[1] == -1 && !g->cell[7][0] && g->cell[2][1] == 3);
    ui_tick(t += 150); shot("3_clear");
    // Bottom-right corner must be reachable by dragging, despite the lift.
    g->tray[0] = shape("pair across"); ui_touch(true, 600, 190, t += 900); ui_touch(true, 420, 479, t += 20); ui_touch(false, 0, 0, t += 20);
    assert(g->cell[9][9]);
    // Buttons only: step through spots, place, next piece, bad drop leaves the board alone.
    int e = game_empty(g); ui_key(KEY_NEXT); ui_key(KEY_NEXT); ui_key(KEY_PREV); ui_key(KEY_PLACE); assert(game_empty(g) < e);
    assert(!g->over); ui_key(KEY_STATUS); ui_key(KEY_PIECE); ui_key(KEY_BOARD); e = game_empty(g); ui_key(KEY_PLACE); assert(game_empty(g) == e);
    // Tap twice to place.
    memset(g->cell, 0, 100); g->tray[0] = g->tray[1] = g->tray[2] = shape("small square");
    for (int i = 0; i < 2; i++) { ui_touch(true, 24 + 5 * 44 + 20, 20 + 5 * 44 + 20, t += 400); ui_touch(false, 0, 0, t += 60); }
    assert(game_empty(g) == 96 && g->cell[5][5]);
    // A whole game by dragging, from an empty tray to no room left.
    ui_key(KEY_NEW); int moves = 0;
    while (!g->over) {
        int k, x, y; assert(pick_move(g, 1, &k, &x, &y)); const shape_t *p = &SHAPES[g->tray[k]]; int before = g->score;
        ui_touch(true, 630, 140 + k * 112 + 50, t += 500);
        ui_touch(true, 24 + x * 44 + p->w * 22, 20 + y * 44 + p->h * 22 + 56, t += 200); ui_tick(t);
        if (moves == 45) shot("2b_midgame");
        ui_touch(false, 0, 0, t += 20); assert((int)g->score > before); moves++;
    }
    ui_tick(t += 1000); fprintf(stderr, "dragged a full game: %d moves, score %u\n", moves, (unsigned)g->score);
    shot("4_over"); assert(ui_take_save(&sv) && sv.best == g->best && sv.best > 300);
    ui_key(KEY_PLACE); assert(!g->over && g->score == 0);
    // Record: title, two aim steps, a placement.
    static int16_t pcm[22050 * 14 * 2]; int p = 0, n = 256;
    memset(pcm, 0, sizeof pcm); audio_hush(); static int16_t junk[2048 * 2]; audio_render(junk, 2048);
    ui_init(bg, 9, sv);
    for (; p + n <= 22050 * 14; p += n) {
        if (p / n == 430) ui_key(KEY_NEXT);
        if (p / n == 640) ui_key(KEY_NEXT);
        if (p / n == 850) ui_key(KEY_PLACE);
        audio_render(pcm + p * 2, n);
    }
    int pk = 0; for (int i = 0; i < p * 2; i++) if (abs(pcm[i]) > pk) pk = abs(pcm[i]);
    f = fopen("out/sound.raw", "wb"); fwrite(pcm, 4, p, f); fclose(f);
    fprintf(stderr, "UI paths passed, audio peak %d\n", pk); assert(pk > 3000 && pk < 32000);
}
