#include "audio.h"
#include "voice_ids.h"
#include <math.h>
#include <stdatomic.h>
#define NV 12
#define RING 128
enum { C_NOTE, C_SAY, C_HUSH };
typedef struct { int type, id, len, delay; float hz, l, r; } cmd_t;
static cmd_t ring[RING];
static atomic_uint head, tail;
static atomic_int voice_on = 1, volume = 6;
static const uint8_t *blob;
static int16_t mulaw[256];
static float sine[257];
static struct { float ph, inc, l, r; int len, pos, delay; } v[NV];
static int q[RING], qh, qt, cur = -1; static uint32_t cpos; static int gap;

void audio_init(const uint8_t *b) {
    blob = b;
    for (int i = 0; i < 256; i++) {
        float u = (i - 128) / 127.f;
        mulaw[i] = (int16_t)(copysignf((powf(256, fabsf(u)) - 1) / 255, u) * 13000);
    }
    for (int i = 0; i < 257; i++) sine[i] = sinf(i * 6.2831853f / 256);
}
static void push(cmd_t c) {
    unsigned h = atomic_load_explicit(&head, memory_order_relaxed);
    if (h - atomic_load_explicit(&tail, memory_order_acquire) >= RING) return;
    ring[h % RING] = c;
    atomic_store_explicit(&head, h + 1, memory_order_release);
}
void audio_note(float hz, float pan, int ms, float vol, int delay_ms) {
    float a = (pan + 1) * 0.785398f;
    push((cmd_t){.type = C_NOTE, .hz = hz, .l = cosf(a) * vol * 11000, .r = sinf(a) * vol * 11000,
                 .len = ms * AUDIO_RATE / 1000, .delay = delay_ms * AUDIO_RATE / 1000});
}
void audio_say(int id) { if (atomic_load(&voice_on)) push((cmd_t){.type = C_SAY, .id = id}); }
void audio_hush(void) { push((cmd_t){.type = C_HUSH}); }
void audio_set_voice(int on) { atomic_store(&voice_on, on); }
void audio_set_volume(int x) { atomic_store(&volume, x); }

void audio_render(int16_t *out, int frames) {
    unsigned t = atomic_load_explicit(&tail, memory_order_relaxed);
    while (t != atomic_load_explicit(&head, memory_order_acquire)) {
        cmd_t c = ring[t % RING];
        atomic_store_explicit(&tail, ++t, memory_order_release);
        if (c.type == C_HUSH) { qh = qt; cur = -1; gap = 0; }
        else if (c.type == C_SAY) { if (qt - qh < RING) q[qt++ % RING] = c.id; }
        else for (int i = 0; i < NV; i++) if (v[i].pos >= v[i].len) {
            v[i].ph = 0; v[i].inc = c.hz * 256 / AUDIO_RATE; v[i].l = c.l; v[i].r = c.r;
            v[i].len = c.len; v[i].pos = 0; v[i].delay = c.delay; break;
        }
    }
    float vol = atomic_load(&volume) / 10.f; vol *= vol;
    for (int f = 0; f < frames; f++) {
        float l = 0, r = 0;
        if (cur < 0 && gap <= 0 && qh != qt) { cur = q[qh++ % RING]; cpos = 0; }
        if (gap > 0) gap--;
        if (cur >= 0) {
            l = r = mulaw[blob[VOICE_INDEX[cur][0] + cpos]];
            if (++cpos >= VOICE_INDEX[cur][1]) { cur = -1; gap = AUDIO_RATE / 25; }
        }
        for (int i = 0; i < NV; i++) {
            if (v[i].pos >= v[i].len) continue;
            if (v[i].delay > 0) { v[i].delay--; continue; }
            float left = 1 - (float)v[i].pos / v[i].len, e = left * left;
            if (v[i].pos < 90) e *= v[i].pos / 90.f;
            // Sine with a little octave above it: a soft wooden chime.
            int a = (int)v[i].ph & 255, b = (int)(v[i].ph * 2) & 255;
            float s = (sine[a] + 0.25f * sine[b] * left) * e;
            l += s * v[i].l; r += s * v[i].r;
            v[i].ph += v[i].inc; if (v[i].ph >= 256) v[i].ph -= 256;
            v[i].pos++;
        }
        l *= vol * 1.6f; r *= vol * 1.6f;
        out[2 * f] = l > 32000 ? 32000 : l < -32000 ? -32000 : (int16_t)l;
        out[2 * f + 1] = r > 32000 ? 32000 : r < -32000 ? -32000 : (int16_t)r;
    }
}
