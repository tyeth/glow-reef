#include "ui.h"
#include "audio.h"
#include "font_data.h"
#include "voice_ids.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#define CELL 44
#define BX 24
#define BY 20
#define PX 492
#define PW 288
#define SLOT_Y(i) (140 + (i) * 112)
#define SLOT_H 104
#define SMALL 20
#define GAP 16        // the carried piece's lower edge sits this far above the finger
#define LIFT_MS 30    // contact must be gone this long to count as lifted
#define REST_MS 120   // a touch this soon after a placement is the same finger, ignored until it lifts
#define DIM 60        // pieces that fit nowhere
#define FADE 460
#define RGB(r, g, b) ((uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3)))
#define INK RGB(214, 246, 232)
#define SOFT RGB(122, 176, 168)
#define CORAL RGB(255, 138, 96)
#define PANEL RGB(8, 40, 46)

typedef struct { uint16_t c; uint8_t a; } px_t;
static px_t big[8][CELL * CELL], little[8][SMALL * SMALL];
static uint16_t *bg;
static game_t g;
static int sel, cx = -1, cy = -1;          // chosen piece and the spot it is aimed at
static bool drag, touching, on_board, dirty = true, save_due, had_best;
static int tx, ty, sx, sy; static uint32_t t0, now, spot_ms, fade_ms, note_ms;
static bool spot_spoken = true, fading;
static int hx = -1, hy = -1;
static bool lifting, resting, guard; static uint32_t up_ms, guard_ms;
static move_t last;
static ui_save_t set;

game_t *ui_game(void) { return &g; }

// ---------- artwork ----------
static float len2(float x, float y) { return sqrtf(x * x + y * y); }
// Sea shape per kind, as a signed distance on a -1..1 square.
static float outline(int k, float x, float y) {
    float r = len2(x, y), a = atan2f(y, x);
    switch (k) {
    case 1: return r - (0.80f + 0.08f * cosf(8 * a));             // anemone
    case 2: { float q = fmodf(a + 6.2832f, 1.0472f) - 0.5236f; return r * cosf(q) - 0.76f; } // turtle shell
    case 3: return r - 0.84f;                                     // bubble
    case 4: { float X = fabsf(x); return fmaxf(len2(X + 0.42f, y) - 1.12f, fabsf(y) - 0.86f); } // seed pod
    case 5: return r - (0.70f + 0.17f * cosf(5 * a + 1.5708f));   // starfish
    case 6: return fmaxf(r - 0.86f, 0.44f - len2(x - 0.40f, y + 0.30f)); // crescent shell
    default: return fmaxf(r - 0.84f, 0.26f - r);                  // urchin ring
    }
}
static const uint8_t GLOW[8][3] = {{0}, {255, 112, 170}, {120, 232, 110}, {70, 214, 240}, {255, 122, 84}, {255, 204, 74}, {190, 140, 255}, {120, 250, 206}};
static void sample(int k, float x, float y, float *o) {
    x /= 0.84f; y /= 0.84f; // leave room in the cell for the halo
    float d = outline(k, x, y), r = len2(x, y), a = atan2f(y, x), lit;
    if (d > 0) { // halo, gone by the cell edge
        float edge = fmaxf(fabsf(x), fabsf(y)) * 0.84f, f = fminf(fmaxf((1 - edge) * 5, 0), 1);
        for (int i = 0; i < 3; i++) o[i] = GLOW[k][i];
        o[3] = 0.75f * expf(-d * 5) * f; return;
    }
    lit = fminf(0.62f + 0.36f * expf(d * 5) + 0.12f * (1 - r), 1); // bright rim, soft heart
    bool m = false;
    if (k == 1) for (int i = 0; i < 6; i++) m |= len2(x - 0.42f * cosf(i * 1.047f), y - 0.42f * sinf(i * 1.047f)) < 0.10f;
    if (k == 2) m = fabsf(r - 0.36f) < 0.06f || (r > 0.36f && d < -0.1f && fabsf(sinf(3 * a)) * r < 0.09f);
    if (k == 3) m = len2(x + 0.30f, y + 0.32f) < 0.15f || len2(x - 0.26f, y - 0.30f) < 0.09f;
    if (k == 4) m = fabsf(y) < 0.56f && fabsf(x) < 0.05f + 0.13f * fabsf(cosf(y * 7));
    if (k == 5) m = r < 0.15f || (r < 0.56f && cosf(5 * a + 1.5708f) > 0.93f);
    if (k == 6) m = d < -0.12f && fabsf(sinf(3.5f * atan2f(y + 0.30f, x - 0.40f))) < 0.24f;
    if (k == 7) m = d < -0.12f && fabsf(sinf(4 * a)) < 0.26f;
    for (int i = 0; i < 3; i++) { float c = GLOW[k][i] * lit; o[i] = m ? 0.25f * GLOW[k][i] + 190 : c; }
    o[3] = 1;
}
static void bake(px_t *s, int k, int n) {
    for (int y = 0; y < n; y++) for (int x = 0; x < n; x++) {
        float t[4] = {0};
        for (int j = 0; j < 16; j++) {
            float o[4], u = (x + (j % 4 + .5f) / 4) * 2 / n - 1, v = (y + (j / 4 + .5f) / 4) * 2 / n - 1;
            sample(k, u, v, o);
            for (int i = 0; i < 3; i++) t[i] += o[i] * o[3];
            t[3] += o[3];
        }
        px_t *p = &s[y * n + x];
        p->a = t[3] * 255 / 16;
        if (t[3] > 0) p->c = RGB((int)(t[0] / t[3]), (int)(t[1] / t[3]), (int)(t[2] / t[3]));
    }
}
static inline uint16_t mix(uint16_t d, uint16_t s, unsigned a) { // a 0..255
    a = (a + 4) >> 3;
    uint32_t D = (d | (uint32_t)d << 16) & 0x07E0F81F, S = (s | (uint32_t)s << 16) & 0x07E0F81F;
    D = (D + (((S - D) * a) >> 5)) & 0x07E0F81F;
    return D | D >> 16;
}
static void dab(uint16_t *fb, int x, int y, uint16_t c, unsigned a) {
    if (a && x >= 0 && y >= 0 && x < SCR_W && y < SCR_H) fb[y * SCR_W + x] = mix(fb[y * SCR_W + x], c, a);
}
static void sprite(uint16_t *fb, const px_t *s, int n, int x, int y, unsigned alpha) {
    for (int j = 0; j < n; j++) for (int i = 0; i < n; i++, s++) if (s->a) dab(fb, x + i, y + j, s->c, s->a * alpha / 255);
}
static void rrect(uint16_t *fb, int x, int y, int w, int h, float r, uint16_t c, unsigned alpha) {
    for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) {
        if ((i >= r && i < w - r) || (j >= r && j < h - r)) { dab(fb, x + i, y + j, c, alpha); continue; } // only corners need maths
        float dx = fmaxf(fmaxf(r - i - .5f, i + .5f - (w - r)), 0), dy = fmaxf(fmaxf(r - j - .5f, j + .5f - (h - r)), 0);
        float e = (dx > 0 && dy > 0) ? r - len2(dx, dy) + .5f : 1;
        dab(fb, x + i, y + j, c, (unsigned)(fminf(fmaxf(e, 0), 1) * alpha));
    }
}
static int text_w(const font_t *f, const char *s) {
    int w = 0; for (; *s; s++) { const char *p = strchr(FONT_CHARS, *s); if (p) w += f->g[p - FONT_CHARS].adv; } return w;
}
static void text(uint16_t *fb, const font_t *f, int x, int y, const char *s, uint16_t c) {
    for (; *s; s++) {
        const char *p = strchr(FONT_CHARS, *s); if (!p) continue;
        const glyph_t *q = &f->g[p - FONT_CHARS];
        for (int j = 0; j < q->h; j++) for (int i = 0; i < q->w; i++) dab(fb, x + q->x + i, y + q->y + j, c, f->px[q->off + j * q->w + i]);
        x += q->adv;
    }
}
static void draw_background(void) {
    // Deep water: faint light from above, drifting plankton, kelp along the bottom.
    static const uint8_t bayer[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
    for (int y = 0; y < SCR_H; y++) for (int x = 0; x < SCR_W; x++) {
        float depth = 1 - (float)y / SCR_H, ray = 0.5f + 0.5f * sinf((x + y * 0.45f) * 0.021f), n = bayer[(y & 3) * 4 + (x & 3)] / 16.f;
        float l = depth * (0.55f + 0.45f * ray);
        for (int i = 0; i < 4; i++) { // kelp blades
            float cx0 = 478 + i * 104 + 9 * sinf(y * 0.04f + i * 2);
            if (y > 300 - i % 2 * 90 && fabsf(x - cx0) < 6 * (1 - 0.5f * depth)) l += 0.35f;
        }
        bg[y * SCR_W + x] = RGB((int)(2 + 6 * l + n * 7), (int)(14 + 40 * l + n * 3), (int)(20 + 38 * l + n * 7));
    }
    uint32_t z = 7;
    for (int i = 0; i < 90; i++) {
        z = z * 1664525u + 1013904223u; int x = (z >> 8) % SCR_W, y = (z >> 18) % SCR_H;
        dab(bg, x, y, RGB(150, 240, 210), 190); dab(bg, x + 1, y, RGB(150, 240, 210), 90); dab(bg, x, y + 1, RGB(150, 240, 210), 90);
    }
    rrect(bg, BX - 12, BY - 12, CELL * N + 24, CELL * N + 24, 26, RGB(24, 92, 92), 255);
    rrect(bg, BX - 9, BY - 9, CELL * N + 18, CELL * N + 18, 23, RGB(3, 18, 24), 255);
    for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) {
        rrect(bg, BX + x * CELL + 13, BY + y * CELL + 13, CELL - 26, CELL - 26, 9, RGB(12, 50, 56), 255);
        rrect(bg, BX + x * CELL + 16, BY + y * CELL + 16, CELL - 32, CELL - 32, 6, RGB(4, 24, 30), 255);
    }
    rrect(bg, PX, 6, PW, 124, 26, PANEL, 225);
    for (int i = 0; i < TRAY; i++) rrect(bg, PX, SLOT_Y(i), PW, SLOT_H, 26, PANEL, 225);
}

// ---------- speech ----------
static void say_num(uint32_t n) {
    if (n >= 1000) { say_num(n / 1000); audio_say(VO_THOUSAND); n %= 1000; if (!n) return; if (n < 100) audio_say(VO_AND); }
    if (n >= 100) { audio_say(VO_N0 + n / 100); audio_say(VO_HUNDRED); n %= 100; if (!n) return; audio_say(VO_AND); }
    if (n >= 20) { audio_say(VO_T2 + n / 10 - 2); n %= 10; if (!n) return; }
    audio_say(VO_N0 + n);
}
static void tone(int x, int y, float vol) { // higher rows sound higher, columns pan left to right
    static const float hz[N] = {1047, 880, 784, 659, 587, 523, 440, 392, 330, 294};
    audio_note(hz[y], (x - 4.5f) / 4.5f, 120, vol, 0);
}
static void say_piece(void) {
    int s = g.tray[sel], n = game_spots(&g, s);
    audio_say(VO_PIECE1 + sel); audio_say(VO_SHAPE0 + SHAPES[s].voice);
    if (n) { audio_say(VO_FITS); say_num(n); audio_say(n == 1 ? VO_PLACE : VO_PLACES); } else audio_say(VO_NOFIT);
    printf("Piece %d: %s, fits in %d places\n", sel + 1, SHAPES[s].name, n);
}
static int lines_at(int x, int y) { bool r[N], c[N]; return game_preview(&g, g.tray[sel], x, y, r, c); }
static void say_spot(void) {
    int n = lines_at(cx, cy);
    audio_say(VO_ROW); say_num(cy + 1); audio_say(VO_COLUMN); say_num(cx + 1);
    if (n) { audio_say(VO_CLEARS); say_num(n); audio_say(n == 1 ? VO_LINE : VO_LINES); }
    printf("Aim: row %d, column %d%s\n", cy + 1, cx + 1, n ? ", clears a line" : "");
}
static void aim(int x, int y, bool speak_now) {
    if (x == cx && y == cy) return;
    cx = x; cy = y; dirty = true; spot_ms = now; spot_spoken = x < 0;
    if (x < 0) return;
    if (!drag || now - note_ms > 60) { tone(x, y, .6f); note_ms = now; }
    if (lines_at(x, y)) audio_note(1568, 0, 260, .4f, 90);
    if (speak_now) { audio_hush(); say_spot(); spot_spoken = true; }
}
static void choose(int i, bool speak) {
    sel = i; cx = cy = -1; dirty = true;
    if (speak) { audio_hush(); say_piece(); }
}
static void next_piece(bool speak) {
    for (int k = 1; k <= TRAY; k++) { int i = (sel + k) % TRAY; if (g.tray[i] >= 0) { choose(i, speak); return; } }
}
static void next_placeable(void) { // prefer a piece that can go somewhere
    for (int k = 1; k <= TRAY; k++) { int i = (sel + k) % TRAY; if (g.tray[i] >= 0 && game_spots(&g, g.tray[i])) { choose(i, false); return; } }
    next_piece(false);
}
static void new_game(void) {
    game_new(&g, g.rng ^ (now * 2654435761u)); had_best = g.best > 0; fading = false; sel = 0;
    audio_hush(); audio_say(VO_NEWGAME); choose(0, false); say_piece();
    printf("New game\n");
}
static void status(void) {
    audio_hush();
    audio_say(VO_SCORE); say_num(g.score); audio_say(VO_BEST); say_num(g.best);
    audio_say(VO_EMPTY); say_num(game_empty(&g)); audio_say(VO_PLACES);
    printf("Score %u, best %u, %d empty\n", (unsigned)g.score, (unsigned)g.best, game_empty(&g));
    if (g.over) { audio_say(VO_OVER); audio_say(VO_AGAIN); } else say_piece();
}
static void cannot(void) {
    audio_note(196, 0, 160, .7f, 0); audio_note(165, 0, 200, .7f, 110);
    audio_hush(); audio_say(VO_CANT); printf("Does not fit there\n"); dirty = true;
}
static void place(void) {
    if (cx < 0) { cannot(); return; }
    uint32_t old = set.best; int x = cx, y = cy;
    move_t m = game_place(&g, sel, cx, cy);
    if (!m.ok) { cannot(); return; }
    guard = true; guard_ms = now; last = m; fading = m.rows + m.cols > 0; fade_ms = now; cx = cy = -1; dirty = true;
    audio_hush();
    audio_note(262, (x - 4.5f) / 4.5f, 140, .9f, 0);
    int n = m.rows + m.cols;
    if (n) {
        static const float up[8] = {523, 659, 784, 988, 1175, 1319, 1568, 1760};
        for (int i = 0; i < 3 + n && i < 8; i++) audio_note(up[i], (i & 1) ? .5f : -.5f, 340, .55f, 80 + i * 75);
        audio_say(VO_CLEARED); say_num(n); audio_say(n == 1 ? VO_LINE : VO_LINES);
    }
    printf("Placed at row %d, column %d. +%d, score %u%s\n", y + 1, x + 1, m.points, (unsigned)g.score, n ? ", cleared lines" : "");
    if (g.best != old) { set.best = g.best; if (g.over) save_due = true; }
    if (g.over) {
        for (int i = 0; i < 4; i++) audio_note(523 - i * 90, 0, 400, .6f, 300 + i * 170);
        audio_say(VO_OVER);
        if (had_best && g.score == g.best) audio_say(VO_NEWBEST);
        audio_say(VO_SCORE); say_num(g.score); audio_say(VO_AGAIN);
        printf("No room left. Final score %u\n", (unsigned)g.score);
        save_due = true;
        return;
    }
    if (m.refilled) { audio_say(VO_NEWTRAY); sel = TRAY - 1; }
    next_placeable(); say_piece();
}
static void step(int d) {
    int s = g.tray[sel], i = cx < 0 ? (d > 0 ? -1 : 0) : cy * N + cx;
    for (int k = 0; k < N * N; k++) {
        i = (i + d + N * N) % (N * N);
        if (game_fits(&g, s, i % N, i / N)) { if (i == cy * N + cx && cx >= 0) say_spot(); else aim(i % N, i / N, true); return; }
    }
    audio_hush(); audio_say(VO_NOFIT); audio_note(165, 0, 200, .7f, 0);
}
static void print_board(void) {
    for (int y = 0; y < N; y++) { printf("Row %2d: ", y + 1); for (int x = 0; x < N; x++) putchar(g.cell[y][x] ? '#' : '.'); putchar('\n'); }
}
void ui_key(ui_key_t k) {
    dirty = true;
    switch (k) {
    case KEY_VOL_DOWN: case KEY_VOL_UP:
        if (k == KEY_VOL_UP ? set.volume < 10 : set.volume > 1) set.volume += k == KEY_VOL_UP ? 1 : -1;
        audio_set_volume(set.volume); save_due = true;
        audio_hush(); audio_say(VO_VOLUME); say_num(set.volume); audio_note(659, 0, 150, .6f, 0); return;
    case KEY_VOICE:
        set.voice = !set.voice; save_due = true; audio_hush(); audio_set_voice(1);
        audio_say(set.voice ? VO_VON : VO_VOFF); audio_set_voice(set.voice); return;
    case KEY_STATUS: status(); return;
    case KEY_BOARD: print_board(); return;
    case KEY_NEW: if (touching) { touching = drag = lifting = false; resting = true; hx = hy = -1; } new_game(); return;
    default: break;
    }
    if (touching) { touching = drag = lifting = false; resting = true; hx = hy = -1; } // a button takes over from the finger
    if (g.over) { if (k == KEY_PLACE) new_game(); else status(); return; }
    if (k == KEY_PIECE) next_piece(true);
    else if (k == KEY_PLACE) place();
    else step(k == KEY_NEXT ? 1 : -1);
}

// ---------- touch ----------
static void drag_origin(int *x, int *y) { // top-left pixel of the carried piece, resting just above the finger
    const shape_t *p = &SHAPES[g.tray[sel]];
    *x = tx - p->w * CELL / 2; *y = ty - GAP - p->h * CELL;
}
static void drag_aim(void) { // nearest fitting spot within about 0.8 of a cell
    int ox, oy, bx = -1, by = -1; float best = CELL * .8f;
    drag_origin(&ox, &oy);
    for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) if (game_fits(&g, g.tray[sel], x, y)) {
        float d = len2(BX + x * CELL - ox, BY + y * CELL - oy);
        if (d < best) { best = d; bx = x; by = y; }
    }
    aim(bx, by, false);
}
static bool covers(int x, int y, int px, int py) {
    const shape_t *p = &SHAPES[g.tray[sel]];
    for (int i = 0; i < p->n; i++) if (px + p->c[i][0] == x && py + p->c[i][1] == y) return true;
    return false;
}
static void tap_cell(int x, int y) { // first tap aims, a second tap on the outline places
    if (cx >= 0 && covers(x, y, cx, cy)) { place(); return; }
    int s = g.tray[sel];
    if (game_fits(&g, s, x, y)) { aim(x, y, true); return; }
    for (int i = 0; i < SHAPES[s].n; i++) {
        int px = x - SHAPES[s].c[i][0], py = y - SHAPES[s].c[i][1];
        if (game_fits(&g, s, px, py)) { aim(px, py, true); return; }
    }
    cannot();
}
void ui_touch(bool down, int x, int y, uint32_t ms) {
    now = ms;
    if (down) {
        lifting = false;
        if (!touching && guard && ms - guard_ms < REST_MS) resting = true;
        guard = false;
        if (resting) return;
        bool moved = x != tx || y != ty; tx = x; ty = y;
        bool board = x >= BX && x < BX + N * CELL && y >= BY && y < BY + N * CELL;
        if (!touching) {
            touching = true; sx = x; sy = y; t0 = ms; on_board = board; hx = hy = -1; drag = false;
            if (!g.over && x >= PX) for (int i = 0; i < TRAY; i++)
                if (y >= SLOT_Y(i) && y < SLOT_Y(i) + SLOT_H && g.tray[i] >= 0) { choose(i, true); on_board = false; drag = game_spots(&g, g.tray[i]) > 0; }
        }
        if (g.over) return;
        if (drag) { if (moved) { dirty = true; if (len2(x - sx, y - sy) > 10) drag_aim(); } }
        else if (on_board && board) { // feel around the tray by ear
            int nx = (x - BX) / CELL, ny = (y - BY) / CELL;
            if (nx != hx || ny != hy) {
                hx = nx; hy = ny; spot_ms = ms; spot_spoken = false;
                tone(nx, ny, .5f); if (g.cell[ny][nx]) audio_note(147, (nx - 4.5f) / 4.5f, 70, .6f, 0);
            }
        }
    } else if (touching || resting) {
        if (!lifting) { lifting = true; up_ms = ms; return; }
        if (ms - up_ms < LIFT_MS) return;
        lifting = false;
        if (resting) { resting = false; return; }
        bool tap = up_ms - t0 < 350 && len2(tx - sx, ty - sy) < 14, was = drag;
        touching = false; drag = false; dirty = true;
        if (g.over) { if (tap && ms - fade_ms > 900) new_game(); return; }
        if (was) { if (cx >= 0) place(); else if (len2(tx - sx, ty - sy) > 60) cannot(); }
        else if (on_board && tap && hx >= 0) tap_cell(hx, hy);
        hx = hy = -1;
    }
}
bool ui_tick(uint32_t ms) {
    now = ms;
    if (touching && !spot_spoken && ms - spot_ms > 380) {
        spot_spoken = true;
        if (drag && cx >= 0) { audio_hush(); say_spot(); }
        else if (hx >= 0) { audio_hush(); audio_say(VO_ROW); say_num(hy + 1); audio_say(VO_COLUMN); say_num(hx + 1); audio_say(g.cell[hy][hx] ? VO_TAKEN : VO_EMPTY); }
    }
    if (fading) { dirty = true; if (ms - fade_ms > FADE) fading = false; }
    bool d = dirty; dirty = false; return d;
}
void ui_draw(uint16_t *fb) {
    memcpy(fb, bg, SCR_W * SCR_H * 2);
    char s[32];
    if (cx >= 0 && !g.over) { // lines that would clear glow warm, then the outline
        bool r[N], c[N]; game_preview(&g, g.tray[sel], cx, cy, r, c);
        for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) {
            if (r[y] || c[x]) rrect(fb, BX + x * CELL + 1, BY + y * CELL + 1, CELL - 2, CELL - 2, 14, RGB(22, 128, 118), 220);
            if (covers(x, y, cx, cy)) rrect(fb, BX + x * CELL + 2, BY + y * CELL + 2, CELL - 4, CELL - 4, 14, INK, 110);
        }
    }
    for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) {
        int X = BX + x * CELL, Y = BY + y * CELL;
        if (g.cell[y][x]) sprite(fb, big[g.cell[y][x]], CELL, X, Y, 255);
        else if (fading && last.gone[y][x]) {
            int a = 255 - (int)((now - fade_ms) * 340 / FADE) + (x + y) * 5;
            if (a > 0) sprite(fb, big[last.gone[y][x]], CELL, X, Y, a > 255 ? 255 : a);
        } else if (cx >= 0 && !g.over && covers(x, y, cx, cy)) sprite(fb, big[SHAPES[g.tray[sel]].colour], CELL, X, Y, 190);
    }
    text(fb, &FONT_M, PX + 18, 14, "Glow Reef", INK);
    snprintf(s, sizeof s, "%u", (unsigned)g.score); text(fb, &FONT_L, PX + 18, 56, s, CORAL);
    snprintf(s, sizeof s, "%u", (unsigned)g.best);
    text(fb, &FONT_S, PX + PW - 18 - text_w(&FONT_S, "Best"), 58, "Best", SOFT);
    text(fb, &FONT_M, PX + PW - 18 - text_w(&FONT_M, s), 82, s, INK);
    for (int i = 0; i < TRAY; i++) {
        if (g.tray[i] < 0) continue;
        const shape_t *p = &SHAPES[g.tray[i]];
        bool fits = game_spots(&g, g.tray[i]) > 0;
        if (i == sel && fits && !g.over) { rrect(fb, PX, SLOT_Y(i), PW, SLOT_H, 26, CORAL, 255); rrect(fb, PX + 3, SLOT_Y(i) + 3, PW - 6, SLOT_H - 6, 23, RGB(8, 50, 56), 255); }
        if (drag && i == sel) continue;
        for (int k = 0; k < p->n; k++) sprite(fb, little[p->colour], SMALL, PX + (PW - p->w * SMALL) / 2 + p->c[k][0] * SMALL, SLOT_Y(i) + (SLOT_H - p->h * SMALL) / 2 + p->c[k][1] * SMALL, fits ? 255 : DIM);
    }
    if (drag) {
        int ox, oy; drag_origin(&ox, &oy); const shape_t *p = &SHAPES[g.tray[sel]];
        for (int k = 0; k < p->n; k++) sprite(fb, big[p->colour], CELL, ox + p->c[k][0] * CELL, oy + p->c[k][1] * CELL, 240);
    }
    if (g.over) {
        const char *a = "The reef is full!", *b = "Tap to start again";
        int m = BX + N * CELL / 2;
        rrect(fb, m - 180, 178, 360, 124, 28, CORAL, 255); rrect(fb, m - 175, 183, 350, 114, 24, PANEL, 255);
        text(fb, &FONT_M, m - text_w(&FONT_M, a) / 2, 200, a, INK);
        text(fb, &FONT_S, m - text_w(&FONT_S, b) / 2, 250, b, SOFT);
    }
}
bool ui_take_save(ui_save_t *o) { if (!save_due) return false; save_due = false; *o = set; return true; }
void ui_init(uint16_t *background, uint32_t seed, ui_save_t saved) {
    bg = background; set = saved; if (set.volume < 1 || set.volume > 10) set.volume = 6;
    audio_set_volume(set.volume); audio_set_voice(set.voice);
    for (int k = 1; k < 8; k++) { bake(big[k], k, CELL); bake(little[k], k, SMALL); }
    draw_background();
    g.best = saved.best; had_best = g.best > 0; game_new(&g, seed); sel = 0;
    audio_say(VO_TITLE); say_piece();
}
