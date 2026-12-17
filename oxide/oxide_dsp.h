/* SPDX-License-Identifier: GPL-3.0-only */
/* OXIDE: the DSP core of a piano and a tape loop that wears out, for the M-VAVE FM-1 (fm1-dock, as a solo firmware).
 *
 * The idea (Disintegration Loops, Tim Hecker's ruined piano): a piano plays itself (or you play it), what is played
 * goes onto a short tape loop, and then the loop is played and re-recorded for as long as it lives. Every pass loses
 * some highs and some level, grows dropouts and clicks that stay on the tape, and the playback drifts in pitch.
 * When the tape is dead a new one is recorded over it. A pushed, crushed stage and a very long reverb sit after the
 * tape. You choose: AUTO (the piano composes) or MANUAL (only what you play is recorded), a tape you can stop and
 * start, record on or off, a sustain pedal.
 *
 * Rules of the chip (fm1-dock docs/RULES.md): float32 only, never double; no libm; no 64-bit division; no division
 * in the per-frame loops; no host call in here. The same file builds on a computer (tests/). */
#ifndef OXIDE_DSP_H
#define OXIDE_DSP_H
#include <stdint.h>

#define OX_FS        44100u
#define OX_DEC       4u                         /* the tape runs at FS / 4 = 11025 Hz */
#define OX_TAPE_MAX  88200u                     /* 8 s of tape, one byte a sample */
#define OX_NV        5u                         /* pad (saw) voices */
#define OX_NPV       14u                        /* sample voices (piano and organ) */
#define OX_NR        8u                         /* reverb lines */
#define OX_MAXEV     22u                        /* notes the composer lays on one pass */
#define OX_MAXZ      12u                        /* piano zones */
#define OX_PNO_MAGIC 0x314F4E50u                /* "PNO1": a piano bank (one-shot samples) */
#define OX_SMP_MAGIC 0x32504D53u                /* "SMP2": a sustained bank (samples with a loop) */

enum { OX_CAPTURE = 0, OX_PLAY = 1 };
enum { OX_SND_PIANO = 0, OX_SND_BOTH = 1, OX_SND_PAD = 2, OX_SND_ORGAN = 3 };

typedef struct {                                /* a pad voice: two saws through a low-pass */
    float ph1, ph2, inc1, inc2;
    float env, att, rel, lp, gain;
    uint32_t hold;
    uint8_t stage, live, gate, key;
} ox_voice_t;

typedef struct {                                /* a piano voice: one baked sample, played back at a pitch */
    const uint8_t *d;
    uint32_t len;
    float pos, rate, gain, lp, lpc, rel;
    float env, att;                             /* the attack ramp (a piano key is 1 at once) */
    float loop_s, loop_e;                       /* a sustained sample loops between these; loop_e 0: plays once */
    uint32_t hold;                              /* a composed note: frames of sustain, then it is damped; 0: none */
    uint8_t stage;                              /* 0 idle, 1 sounding, 2 damped (fading out) */
    uint8_t key, live, held;
} ox_pv_t;

typedef struct {
    uint32_t start, hold;
    float gain, att;
    uint8_t note, vel, kind;                    /* kind 0 pad, 1 piano, 2 organ */
} ox_ev_t;

typedef struct {
    const uint8_t *d;
    uint32_t len, loop_s, loop_e;
    uint8_t root;
} ox_zone_t;

typedef struct {
    /* controls: the main loop writes, the audio interrupt reads */
    volatile int32_t life;                      /* minutes the tape lives, 1..60 */
    volatile int32_t loop10;                    /* loop length in tenths of a second, 30..80 (from the next tape) */
    volatile int32_t wear;                      /* 0..100 */
    volatile int32_t grit;                      /* 0..100: the dirt */
    volatile int32_t space;                     /* 0..100: the room */
    volatile int32_t scale;                     /* 0 auto, 1..7 */
    volatile int32_t voice;                     /* OX_SND_* */
    volatile uint32_t freeze;                   /* 1: the tape stops ageing */
    volatile uint32_t rebirth;                  /* set by the main loop: a new tape */
    volatile uint32_t autoplay;                 /* 1: the piano composes, a new tape at the end of the old one */
    volatile uint32_t rec_on;                   /* 1: what you play goes onto the tape */
    volatile uint32_t motor;                    /* 1: the tape runs */
    volatile uint32_t pedal;                    /* 1: sustain pedal down */

    /* what the screen reads */
    volatile uint32_t tape_steps;               /* tape samples written so far: the reels turn with it */
    volatile float spd;                         /* tape speed 0..1 (the motor spins up and down) */
    volatile float live_peak;                   /* what you are playing, loudest of the last block */
    volatile uint32_t pend_view;                /* 1: a new tape is waiting for the loop point */
    float f;                                    /* wear 0..1 */

    /* reverb coefficients (the main loop computes them, see ox_reverb_set) */
    volatile float rv_g[OX_NR];
    volatile float rv_damp;
    volatile float rv_wet, rv_dry, rv_in;

    /* the tape */
    uint8_t tape[OX_TAPE_MAX];
    uint32_t N, w, pass, state, pending;
    uint32_t age, life_frames;
    float tph;                                  /* position between tape samples, 0..1 */
    float lp1, dec_acc, dec_n;
    uint32_t drop_pos, drop_len;
    float drop_depth, drop_inv;
    float head_lp[2];
    float wow_ph[4], drift, drift_t;
    uint32_t drift_n;
    uint32_t pedal_prev;

    /* the players */
    ox_ev_t ev[OX_MAXEV];
    uint32_t ev_n, ev_next, cap_frames;
    ox_voice_t v[OX_NV];
    ox_pv_t pv[OX_NPV];
    ox_zone_t zone[OX_MAXZ];                    /* the piano */
    uint32_t nz;
    ox_zone_t ozone[OX_MAXZ];                   /* the organ (a sustained bank) */
    uint32_t nzo;

    /* after the tape */
    float crush_hold[2];
    uint32_t crush_n;
    float noise_lp[2], follow;
    float rv_buf[19200];
    uint32_t rv_idx[OX_NR];
    float rv_lp[OX_NR];
    float rv_ph[4];

    uint32_t rng;
} ox_t;

/* ------------------------------------------------------------------------------------------ helpers */
static float ox_dec[256];                       /* the tape's byte -> float table */

static inline uint32_t ox_rand(ox_t *o)
{
    uint32_t x = o->rng;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    o->rng = x;
    return x;
}
static inline float ox_frand(ox_t *o) { return (float)(int32_t)ox_rand(o) * (1.0f / 2147483648.0f); }   /* -1 .. 1 */
static inline float ox_urand(ox_t *o) { return (float)(ox_rand(o) >> 8) * (1.0f / 16777216.0f); }       /* 0 .. 1 */
static inline uint32_t ox_below(ox_t *o, uint32_t m) { return ((ox_rand(o) >> 16) * m) >> 16; }        /* 0 .. m-1 */
static inline float ox_absf(float x) { return x < 0.0f ? -x : x; }

/* 2^x for -100 < x < 100: a polynomial for the fraction, the exponent put in the bits */
static float ox_exp2(float x)
{
    union { float f; uint32_t u; } c;
    int32_t i = (int32_t)x;
    float f;
    if ((float)i > x) i--;
    f = x - (float)i;
    if (i < -100) i = -100;
    if (i > 100) i = 100;
    f = 1.0f + f * (0.69314718f + f * (0.24022651f + f * (0.05550411f + f * (0.00961813f + f * 0.00133336f))));
    c.u = (uint32_t)(i + 127) << 23;
    return f * c.f;
}

/* sin(2 pi p), p in 0..1 (a refined parabola, 0.1 %) */
static inline float ox_sin(float p)
{
    float x = p < 0.5f ? 2.0f * p : 2.0f * p - 2.0f;
    float y = 4.0f * x * (1.0f - ox_absf(x));
    return y + 0.225f * (y * ox_absf(y) - y);
}

static inline float ox_sat(float y)             /* a soft clip that stays below 1 and is 1:1 near 0 */
{
    if (y > 1.1547f) return 0.7698f;
    if (y < -1.1547f) return -0.7698f;
    return y * (1.0f - 0.25f * y * y);
}
static inline float ox_clip(float y)            /* the drive: smooth, reaches +-1 */
{
    if (y > 1.0f) return 1.0f;
    if (y < -1.0f) return -1.0f;
    return y * (1.5f - 0.5f * y * y);
}

/* ------------------------------------------------------------------------------------------ the tape's byte
 * One byte a sample: sign, 3 bits of exponent (48 dB), 4 of mantissa. Below -48 dB the tape is silent, and it costs a
 * little accuracy on every pass: the grit of a worn tape. The piano samples use it too. */
static inline uint8_t ox_enc(float x)
{
    union { float f; uint32_t u; } c;
    uint32_t s = 0, e, q;
    if (x < 0.0f) { x = -x; s = 0x80u; }
    if (x > 0.9990f) x = 0.9990f;
    if (x < 0.00390625f) return 0;
    c.f = x;
    c.u += 0x40000u;                            /* round the mantissa to 4 bits */
    e = (c.u >> 23) - 119u;                     /* 0 for 2^-8 */
    if (e > 7u) return (uint8_t)(0x7Fu | s);
    q = (e << 4) | ((c.u >> 19) & 15u);
    if (!q) return 0;
    return (uint8_t)(q | s);
}

static void ox_tables(void)
{
    uint32_t q;
    for (q = 0; q < 256u; q++) {
        uint32_t m = q & 15u, e = (q >> 4) & 7u, k;
        float v = 1.0f + (float)m * 0.0625f;
        for (k = 0; k < 8u - e; k++) v *= 0.5f;     /* 2^(e - 8) */
        if (!(q & 0x7Fu)) v = 0.0f;
        ox_dec[q] = (q & 0x80u) ? -v : v;
    }
}

/* ------------------------------------------------------------------------------------------ the piano */
static uint32_t ox_u32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

/* a baked bank (tools/make_piano.py "PNO1", tools/make_organ.py "SMP2"): found by the module in flash, or loaded by the
 * test harness. A piano bank plays its samples once; a sustained bank's samples loop between two points. */
static void ox_set_bank(ox_t *o, const uint8_t *b, uint32_t size)
{
    uint32_t n, i, magic, stride;
    ox_zone_t *z;
    if (!b || size < 16u) return;
    magic = ox_u32(b);
    if (magic != OX_PNO_MAGIC && magic != OX_SMP_MAGIC) return;
    stride = magic == OX_SMP_MAGIC ? 20u : 12u;
    n = ox_u32(b + 4);
    if (n < 1u || n > OX_MAXZ || 8u + stride * n > size) return;
    z = magic == OX_SMP_MAGIC ? o->ozone : o->zone;
    for (i = 0; i < n; i++) {
        const uint8_t *e = b + 8u + stride * i;
        uint32_t len = ox_u32(e + 4), off = ox_u32(e + 8), ls = 0, le = 0;
        if (magic == OX_SMP_MAGIC) { ls = ox_u32(e + 12); le = ox_u32(e + 16); if (le > len || ls + 64u > le) return; }
        if (len < 256u || off > size || len > size - off) return;
        z[i].root = e[0];
        z[i].len = len;
        z[i].loop_s = ls;
        z[i].loop_e = le;
        z[i].d = b + off;
    }
    if (magic == OX_SMP_MAGIC) o->nzo = n; else o->nz = n;
}

/* bank 0: the piano, 1: the organ. hold: frames of sustain for a composed note (0: a key, or a piano note that
 * simply rings out) */
static void ox_pv_on(ox_t *o, uint32_t bank, uint32_t note, float vel, uint32_t live, uint32_t hold)
{
    uint32_t i, pick = 0, zi = 0, best = 0xFFFFu, nz = bank ? o->nzo : o->nz;
    const ox_zone_t *zs = bank ? o->ozone : o->zone;
    float worst = -1.0f, ratio;
    ox_pv_t *v;
    if (!nz) return;
    for (i = 0; i < nz; i++) {
        uint32_t d = note > zs[i].root ? note - zs[i].root : zs[i].root - note;
        if (d < best) { best = d; zi = i; }
    }
    for (i = 0; i < OX_NPV; i++) {              /* a free voice; else one that is already fading; else the furthest through */
        float score = o->pv[i].stage == 0 ? 1.0e9f : o->pv[i].pos / (float)o->pv[i].len + (o->pv[i].stage == 2 ? 2.0f : 0.0f);
        if (score > worst) { worst = score; pick = i; }
    }
    v = &o->pv[pick];
    ratio = ox_exp2(((float)note - (float)zs[zi].root) * 0.083333333f);
    v->d = zs[zi].d;
    v->len = zs[zi].len;
    v->loop_s = (float)zs[zi].loop_s;
    v->loop_e = (float)zs[zi].loop_e;
    v->pos = 0.0f;
    v->rate = 0.25f * ratio;
    if (bank) {                                 /* organ: sustained, a short attack, a pipe-like release */
        v->gain = 0.30f + 0.75f * vel * vel;
        v->lpc = 0.45f + 0.55f * vel;
        v->env = 0.0f;
        v->att = 1.0f / (0.02f * (float)OX_FS);
        v->rel = 0.99985f;                      /* 0.15 s */
    } else {
        v->gain = 0.45f + 1.70f * vel * vel;
        v->lpc = 0.28f + 0.72f * vel;           /* soft keys are darker */
        v->env = 1.0f;
        v->att = 1.0f;
        v->rel = 0.99955f;                      /* the damper: 0.3 s */
    }
    v->lp = 0.0f;
    v->hold = hold;
    v->key = (uint8_t)note;
    v->live = (uint8_t)live;
    v->held = 1;
    v->stage = 1;
}

/* ------------------------------------------------------------------------------------------ the pad */
static const uint8_t OX_SC[7][8] = {
    {0, 2, 3, 5, 7, 9, 10, 0},                  /* 1 dorian */
    {0, 2, 3, 5, 7, 8, 10, 0},                  /* 2 minor */
    {0, 1, 3, 5, 7, 8, 10, 0},                  /* 3 phrygian */
    {0, 2, 4, 6, 7, 9, 11, 0},                  /* 4 lydian */
    {0, 3, 5, 7, 10, 12, 15, 0},                /* 5 minor pentatonic */
    {0, 2, 4, 6, 8, 10, 12, 0},                 /* 6 whole tone */
    {0, 2, 4, 5, 7, 9, 11, 0}};                 /* 7 major */

static float ox_inc_of(uint32_t note)           /* phase step per frame */
{
    return ox_exp2(((float)note - 69.0f) * 0.083333333f) * 0.0099773243f;
}

static void ox_voice_on(ox_t *o, uint32_t note, float gain, float att, float rel, uint32_t hold, uint32_t live)
{
    uint32_t i, pick = 0;
    float best = 1.0e9f;
    ox_voice_t *v;
    for (i = 0; i < OX_NV; i++) {
        float score = o->v[i].stage == 0 ? -1.0f : o->v[i].env + (o->v[i].live ? 0.5f : 0.0f);
        if (score < best) { best = score; pick = i; }
    }
    v = &o->v[pick];
    v->inc1 = ox_inc_of(note);
    v->inc2 = v->inc1 * 1.0041f;                /* about 7 cents */
    v->ph1 = ox_urand(o);
    v->ph2 = ox_urand(o);
    v->env = 0.0f;
    v->att = att;
    v->rel = rel;
    v->gain = gain;
    v->hold = hold;
    v->live = (uint8_t)live;
    v->gate = 1;
    v->key = (uint8_t)note;
    v->stage = 1;
}

/* ------------------------------------------------------------------------------------------ the composer
 * One pass of tape: a few piano notes (some as dyads, some doubled an octave down), and under them, if the sound
 * includes the pad, a drone. The piano rings on by itself, so notes are placed to be quiet before the loop point. */
static void ox_compose(ox_t *o)
{
    uint32_t L = o->N * OX_DEC, i, sc = (uint32_t)o->scale, root, n = 0, count;
    uint32_t snd = (uint32_t)o->voice;
    uint32_t first, last;
    if (sc < 1u || sc > 7u) sc = 1u + ox_below(o, 7u);
    root = 45u + ox_below(o, 8u);               /* A2 .. E3 */
    o->ev_n = 0;
    o->ev_next = 0;
    o->cap_frames = 0;
    if (!o->autoplay) return;
    if (snd == OX_SND_ORGAN ? !o->nzo : !o->nz) snd = OX_SND_PAD;
    if (snd == OX_SND_BOTH || snd == OX_SND_PAD) {
        o->ev[n].start = L / 24u;
        o->ev[n].hold = L * 8u / 10u - L / 24u;
        o->ev[n].note = (uint8_t)(root - 7u);
        o->ev[n].gain = 0.50f;
        o->ev[n].att = 1.0f / (1.6f * (float)OX_FS);
        o->ev[n].kind = 0;
        n++;
    }
    if (snd == OX_SND_PAD) {                    /* swells, as before */
        count = 4u + ox_below(o, 4u);
        for (i = 0; i < count && n < OX_MAXEV; i++) {
            uint32_t start = L / 12u + (uint32_t)(ox_urand(o) * (float)(L * 6u / 10u));
            uint32_t hold = (uint32_t)((1.0f + 2.4f * ox_urand(o)) * (float)OX_FS);
            uint32_t end = L * 86u / 100u;
            if (start + hold > end) hold = end > start ? end - start : 0u;
            if (hold < OX_FS / 4u) continue;
            o->ev[n].start = start;
            o->ev[n].hold = hold;
            o->ev[n].note = (uint8_t)(root + OX_SC[sc - 1u][ox_below(o, 7u)] + 12u * (1u + (ox_below(o, 3u) == 0u ? 1u : 0u)));
            o->ev[n].gain = 0.30f + 0.12f * ox_urand(o);
            o->ev[n].att = 1.0f / ((0.35f + 1.1f * ox_urand(o)) * (float)OX_FS);
            o->ev[n].kind = 0;
            n++;
        }
    } else if (snd == OX_SND_ORGAN) {           /* long stacked drones: a root, a fifth, an octave, now and then a second */
        static const int8_t STACK[4] = {0, 7, 12, 14};
        count = 2u + ox_below(o, 3u);
        for (i = 0; i < count && n + 4u < OX_MAXEV; i++) {
            uint32_t start = L / 24u + (uint32_t)(ox_urand(o) * (float)(L * 4u / 10u));
            uint32_t hold = (uint32_t)((3.0f + 3.0f * ox_urand(o)) * (float)OX_FS);
            uint32_t end = L * 88u / 100u, nk = 3u + ox_below(o, 2u), k;
            uint32_t base = 36u + OX_SC[sc - 1u][ox_below(o, 7u)] + 12u * ox_below(o, 2u);
            if (start + hold > end) hold = end > start ? end - start : 0u;
            if (hold < OX_FS) continue;
            for (k = 0; k < nk; k++) {
                uint32_t nn = base + (uint32_t)STACK[k];
                o->ev[n].start = start + k * (OX_FS / 30u);
                o->ev[n].hold = hold;
                o->ev[n].note = (uint8_t)(nn > 84u ? 84u : nn);
                o->ev[n].vel = (uint8_t)(70u + ox_below(o, 40u));
                o->ev[n].kind = 2;
                n++;
            }
        }
    } else {
        first = L / 20u;
        last = L * 92u / 100u > 3u * OX_FS ? L * 92u / 100u - 2u * OX_FS - OX_FS / 2u : L / 10u;
        if (last < first + OX_FS / 2u) last = first + OX_FS / 2u;
        count = 5u + ox_below(o, 5u);
        for (i = 0; i < count && n + 1u < OX_MAXEV; i++) {
            uint32_t start = first + (uint32_t)(ox_urand(o) * (float)(last - first));
            uint32_t note = root + OX_SC[sc - 1u][ox_below(o, 7u)] + 12u * ox_below(o, 3u);
            uint32_t vel = 55u + ox_below(o, 60u);
            o->ev[n].start = start;
            o->ev[n].note = (uint8_t)(note > 88u ? 88u : note);
            o->ev[n].vel = (uint8_t)vel;
            o->ev[n].kind = 1;
            n++;
            if (ox_below(o, 3u) == 0u && n < OX_MAXEV) {        /* a dyad, or the octave down: a little late */
                static const int8_t PAIR[4] = {-12, 7, 12, 5};
                int32_t nn = (int32_t)note + PAIR[ox_below(o, 4u)];
                o->ev[n].start = start + ox_below(o, OX_FS / 20u);
                o->ev[n].note = (uint8_t)(nn < 30 ? 30 : nn > 88 ? 88 : nn);
                o->ev[n].vel = (uint8_t)(vel > 20u ? vel - 15u : vel);
                o->ev[n].kind = 1;
                n++;
            }
        }
    }
    /* in time order, so the player only has to look at the next one */
    for (i = 1; i < n; i++) {
        ox_ev_t t = o->ev[i];
        uint32_t j = i;
        while (j > 0u && o->ev[j - 1u].start > t.start) { o->ev[j] = o->ev[j - 1u]; j--; }
        o->ev[j] = t;
    }
    o->ev_n = n;
}

static void ox_reverb_set(ox_t *o)              /* main loop: the decay and the mix from SPACE */
{
    static const uint16_t LEN[OX_NR] = {1103, 1367, 1693, 2081, 2477, 2909, 3253, 3691};
    float sp = (float)o->space * 0.01f;
    float rt60 = 2.0f + 28.0f * sp * sp;
    float k = -2.2599e-4f / rt60;
    float gm = 0.0f, x, y;
    uint32_t i;
    for (i = 0; i < OX_NR; i++) {
        o->rv_g[i] = ox_exp2(k * (float)LEN[i]);
        gm += o->rv_g[i];
    }
    gm *= 0.125f;
    x = (1.0f - gm * gm) * 3.7f;                /* 1 at RT60 = 2 s: a longer tail is fed less, so it does not pile up */
    if (x > 1.2f) x = 1.2f;
    y = 1.0f;
    for (i = 0; i < 5u; i++) y = 0.5f * (y + x / y);   /* sqrt, in the main loop */
    o->rv_in = 0.25f * y;
    o->rv_damp = 0.55f - 0.30f * sp;            /* longer tails get darker */
    o->rv_wet = 1.6f * sp;
    o->rv_dry = 1.0f - 0.45f * sp;
}

static void ox_init(ox_t *o, uint32_t seed)
{
    uint32_t i;
    ox_tables();
    o->rng = seed ? seed : 0x2545F491u;
    o->life = 10; o->loop10 = 70; o->wear = 50; o->grit = 25; o->space = 45; o->scale = 0;
    o->voice = OX_SND_PIANO;
    o->freeze = 0; o->rebirth = 0; o->autoplay = 1; o->rec_on = 1; o->motor = 1; o->pedal = 0;
    o->N = (uint32_t)o->loop10 * OX_FS / (10u * OX_DEC);
    o->w = 0; o->tph = 0.0f; o->pass = 0;
    o->state = OX_CAPTURE;
    o->pending = 0;
    o->age = 0;
    o->spd = 1.0f;
    o->life_frames = (uint32_t)o->life * 60u * OX_FS;
    for (i = 0; i < 4; i++) o->wow_ph[i] = ox_urand(o);
    for (i = 0; i < 4; i++) o->rv_ph[i] = ox_urand(o);
    ox_reverb_set(o);
    ox_compose(o);
}

/* ------------------------------------------------------------------------------------------ one tape step
 * (11025 times a second at full speed): what comes round on the tape is worn, what is played in is added, and it
 * is written */
static void ox_tape_step(ox_t *o, float in)
{
    float x = ox_dec[o->tape[o->w]];
    float y;
    if (o->state == OX_CAPTURE) {
        y = 0.0f;                               /* the erase head */
    } else {
        float f = o->f, wk = 0.4f + 0.012f * (float)o->wear;
        float a = 0.94f - 0.40f * f * wk;       /* a one-pole low-pass on every pass */
        float g = 1.0f - (0.0012f + 0.012f * wk * f * f + 0.003f * wk * f);
        uint32_t pd = (uint32_t)((0.00001f + 0.00026f * f * f * wk) * 4294967296.0f);
        uint32_t pc = (uint32_t)((0.000004f + 0.00006f * f * wk) * 4294967296.0f);
        o->lp1 += a * (x - o->lp1);
        y = o->lp1 * g;
        if (o->drop_pos < o->drop_len) {        /* a dropout: the oxide is gone for a while */
            float u = (float)o->drop_pos * o->drop_inv;
            float tri = u < 0.5f ? 2.0f * u : 2.0f - 2.0f * u;
            y *= 1.0f - o->drop_depth * tri;
            o->drop_pos++;
        } else if (ox_rand(o) < pd) {
            o->drop_len = 400u + ox_below(o, 2000u);
            o->drop_inv = 1.0f / (float)o->drop_len;
            o->drop_pos = 0;
            o->drop_depth = 0.3f + 0.7f * ox_urand(o);
        }
        if (ox_rand(o) < pc)                    /* a click written into the tape: it comes round again */
            y += (ox_rand(o) & 1u ? 1.0f : -1.0f) * (0.05f + 0.30f * ox_urand(o));
        y = ox_sat(y);
    }
    y += ox_sat(in);
    o->tape[o->w] = ox_enc(y);
    o->w++;
    o->tape_steps++;
    if (o->w >= o->N) {
        o->w = 0;
        o->pass++;
        if (o->state == OX_CAPTURE) {
            o->state = OX_PLAY;
            o->age = 0;
        }
    }
}

/* ------------------------------------------------------------------------------------------ render */
static void ox_render(ox_t *o, int32_t *out, uint32_t n)
{
    static const uint16_t LEN[OX_NR] = {1103, 1367, 1693, 2081, 2477, 2909, 3253, 3691};
    static const uint16_t OFS[OX_NR] = {0, 1111, 2486, 4187, 6276, 8761, 11678, 14939};   /* sum of len + 8 */
    uint32_t i, k;
    float f, wk, wow_d, flut_d, offL, offR, gr, comp, gd, gm, wet, dry, damp, rvin, tgt, peak = 0.0f;
    uint32_t hold_n, run;

    /* once a block: what the wear does */
    if (o->rebirth) { o->rebirth = 0; if (o->state == OX_PLAY) o->pending = 1; }
    o->pend_view = o->pending;
    o->life_frames = (uint32_t)o->life * 60u * OX_FS;
    f = o->state == OX_PLAY ? (float)o->age / (float)o->life_frames : 0.0f;
    if (f > 1.0f) f = 1.0f;
    o->f = f;
    wk = 0.4f + 0.012f * (float)o->wear;
    wow_d = 1.5f + 22.0f * f * wk;
    flut_d = 0.08f + 1.5f * f * wk;
    offL = (float)o->N * 0.043f;
    offR = (float)o->N * 0.397f;
    gr = (float)o->grit * 0.01f;
    gd = 1.0f + 7.0f * gr;                      /* the push */
    comp = 1.0f / (1.0f + 0.35f * (gd - 1.0f));
    gm = gr * 2.0f; if (gm > 1.0f) gm = 1.0f;
    hold_n = 1u + (uint32_t)(gr * 4.2f);
    wet = o->rv_wet; dry = o->rv_dry; damp = o->rv_damp; rvin = o->rv_in;
    tgt = o->motor ? 1.0f : 0.0f;
    run = (o->spd > 0.5f) ? 1u : 0u;
    if (o->state == OX_PLAY && !o->freeze && run) {
        o->age += n;
        if (o->age >= o->life_frames && o->autoplay) o->pending = 1;
    }
    if (o->pedal_prev && !o->pedal)             /* the pedal comes up: whatever keys are up stop ringing */
        for (k = 0; k < OX_NPV; k++)
            if (o->pv[k].stage == 1 && o->pv[k].live && !o->pv[k].held) o->pv[k].stage = 2;
    o->pedal_prev = o->pedal;

    for (i = 0; i < n; i++) {
        float gen = 0.0f, live = 0.0f, hl = 0.0f, hr = 0.0f, l, r, nz, tapesum, wpos;

        /* the tape motor: it spins up and down, and the pitch goes with it */
        o->spd += (tgt - o->spd) * 0.00008f;
        wpos = (float)o->w + o->tph;

        /* the composer */
        if (o->state == OX_CAPTURE) {
            while (o->ev_next < o->ev_n && o->cap_frames >= o->ev[o->ev_next].start) {
                ox_ev_t *e = &o->ev[o->ev_next++];
                if (e->kind == 2u) ox_pv_on(o, 1u, e->note, (float)e->vel * (1.0f / 127.0f), 0, e->hold);
                else if (e->kind) ox_pv_on(o, 0u, e->note, (float)e->vel * (1.0f / 127.0f), 0, 0);
                else ox_voice_on(o, e->note, e->gain, e->att, 0.99988f, e->hold, 0);
            }
            o->cap_frames++;
        }

        /* the pad voices: two saws through a low-pass that opens with the level */
        for (k = 0; k < OX_NV; k++) {
            ox_voice_t *v = &o->v[k];
            float s, c;
            if (!v->stage) continue;
            if (v->stage == 1) { v->env += v->att; if (v->env >= 1.0f) { v->env = 1.0f; v->stage = 2; } }
            else if (v->stage == 2) {
                if (v->live) { if (!v->gate) v->stage = 3; }
                else if (v->hold) v->hold--; else v->stage = 3;
            } else {
                v->env *= v->rel;
                if (v->env < 0.0004f) { v->stage = 0; v->env = 0.0f; continue; }
            }
            v->ph1 += v->inc1; if (v->ph1 >= 1.0f) v->ph1 -= 1.0f;
            v->ph2 += v->inc2; if (v->ph2 >= 1.0f) v->ph2 -= 1.0f;
            s = (v->ph1 + v->ph2) - 1.0f;       /* two saws, -1 .. 1 */
            c = 0.012f + 0.20f * v->env * v->env;
            v->lp += c * (s - v->lp);
            s = v->lp * v->env * v->gain;
            if (v->live) live += s; else gen += s;
        }

        /* the sample voices: the piano plays its sample once, the organ loops it */
        for (k = 0; k < OX_NPV; k++) {
            ox_pv_t *v = &o->pv[k];
            uint32_t ix, ix2;
            float fr, a, b, s;
            if (!v->stage) continue;
            if (v->loop_e > 0.0f && v->pos >= v->loop_e) v->pos -= v->loop_e - v->loop_s;
            ix = (uint32_t)v->pos;
            ix2 = ix + 1u;
            if (v->loop_e > 0.0f) { if ((float)ix2 >= v->loop_e) ix2 = (uint32_t)v->loop_s; }
            else if (ix2 >= v->len) { v->stage = 0; continue; }
            fr = v->pos - (float)ix;
            a = ox_dec[v->d[ix]];
            b = ox_dec[v->d[ix2]];
            s = a + fr * (b - a);
            v->lp += v->lpc * (s - v->lp);
            if (v->env < 1.0f) { v->env += v->att; if (v->env > 1.0f) v->env = 1.0f; }
            s = v->lp * v->gain * v->env;
            v->pos += v->rate;
            if (v->hold && v->stage == 1u) { if (--v->hold == 0u) v->stage = 2; }
            if (v->stage == 2) { v->gain *= v->rel; if (v->gain < 0.0005f) { v->stage = 0; continue; } }
            if (v->live) live += s; else gen += s;
        }
        { float al = live < 0.0f ? -live : live; if (al > peak) peak = al; }

        /* the tape: what is played goes in (the composer always, you only with REC on) */
        o->dec_acc += gen + (o->rec_on ? live : 0.0f);
        o->dec_n += 1.0f;
        o->wow_ph[0] += 0.37f / 44100.0f; if (o->wow_ph[0] >= 1.0f) o->wow_ph[0] -= 1.0f;
        o->wow_ph[1] += 0.61f / 44100.0f; if (o->wow_ph[1] >= 1.0f) o->wow_ph[1] -= 1.0f;
        o->wow_ph[2] += 6.3f / 44100.0f;  if (o->wow_ph[2] >= 1.0f) o->wow_ph[2] -= 1.0f;
        o->wow_ph[3] += 0.83f / 44100.0f; if (o->wow_ph[3] >= 1.0f) o->wow_ph[3] -= 1.0f;
        if (!(o->drift_n++ & 1023u)) o->drift_t = ox_frand(o);
        o->drift += 0.0004f * (o->drift_t - o->drift);

        {
            float w1 = ox_sin(o->wow_ph[0]), w2 = ox_sin(o->wow_ph[1]), w3 = ox_sin(o->wow_ph[3]);
            float fl = ox_sin(o->wow_ph[2]) * flut_d;
            float mod = wow_d * (w1 + 0.6f * w2) + o->drift * wow_d * 0.5f + fl;
            float mod2 = wow_d * (w3 + 0.6f * w1) - o->drift * wow_d * 0.5f - fl;
            float rp[2];
            uint32_t h;
            rp[0] = wpos + offL + mod;
            rp[1] = wpos + offR + mod2;
            for (h = 0; h < 2u; h++) {
                float p = rp[h], fr, a, b, s;
                uint32_t i0, i1;
                if (p >= (float)o->N) p -= (float)o->N;
                i0 = (uint32_t)p;
                fr = p - (float)i0;
                if (i0 >= o->N) i0 = 0;
                i1 = i0 + 1u; if (i1 >= o->N) i1 = 0;
                a = ox_dec[o->tape[i0]];
                b = ox_dec[o->tape[i1]];
                s = a + fr * (b - a);
                o->head_lp[h] += 0.55f * (s - o->head_lp[h]);
                if (h == 0) hl = o->head_lp[0]; else hr = o->head_lp[1];
            }
        }
        /* the tape moves 0.25 of a sample a frame at full speed */
        o->tph += 0.25f * o->spd;
        if (o->tph >= 1.0f) {
            float inp;
            o->tph -= 1.0f;
            if (o->pending && o->w == 0 && o->state == OX_PLAY) {
                o->pending = 0;
                o->N = (uint32_t)o->loop10 * OX_FS / (10u * OX_DEC);
                if (o->N > OX_TAPE_MAX) o->N = OX_TAPE_MAX;
                o->state = OX_CAPTURE;
                o->lp1 = 0.0f;
                o->drop_pos = o->drop_len = 0;
                ox_compose(o);
            }
            inp = o->dec_n > 0.5f ? o->dec_acc * (1.0f / o->dec_n) : 0.0f;
            ox_tape_step(o, inp);
            o->dec_acc = 0.0f;
            o->dec_n = 0.0f;
        }
        tapesum = (hl + hr) * o->spd;
        hl *= o->spd; hr *= o->spd;

        /* after the tape: the dry monitor of what is being played, the hiss of a worn machine */
        l = hl * 0.9f + gen * 0.45f + live * 0.8f;
        r = hr * 0.9f + gen * 0.45f + live * 0.8f;
        nz = ox_frand(o);
        o->noise_lp[0] += 0.35f * (nz - o->noise_lp[0]);
        o->noise_lp[1] += 0.35f * (ox_frand(o) - o->noise_lp[1]);
        o->follow += 0.002f * (ox_absf(tapesum) - o->follow);
        {
            float hiss = 0.0035f * (0.3f + 3.0f * f * wk) * o->spd;
            l += hiss * o->noise_lp[0] + gr * (0.10f * o->follow * o->noise_lp[0]);
            r += hiss * o->noise_lp[1] + gr * (0.10f * o->follow * o->noise_lp[1]);
        }

        /* the Hecker stage: sample-rate crush, then a hard push */
        if (o->crush_n == 0u) {
            o->crush_hold[0] = l;
            o->crush_hold[1] = r;
        }
        if (++o->crush_n >= hold_n) o->crush_n = 0;
        if (hold_n > 1u) { l = o->crush_hold[0]; r = o->crush_hold[1]; }
        l = l * (1.0f - gm) + ox_clip(l * gd) * comp * gm;
        r = r * (1.0f - gm) + ox_clip(r * gd) * comp * gm;

        /* the reverb: eight lines, a Householder mix, four drifting */
        {
            float d[OX_NR], sum = 0.0f, rl, rr;
            uint32_t j;
            for (j = 0; j < OX_NR; j++) {
                uint32_t len = LEN[j], idx = o->rv_idx[j];
                float v;
                if (j < 4u) {
                    float m = ox_sin(o->rv_ph[j]) * 5.0f;
                    float pos = (float)idx - (float)len + m;
                    uint32_t i0, i1;
                    float fr;
                    if (pos < 0.0f) pos += (float)(len + 8u);
                    if (pos >= (float)(len + 8u)) pos -= (float)(len + 8u);
                    i0 = (uint32_t)pos;
                    fr = pos - (float)i0;
                    i1 = i0 + 1u;
                    if (i0 >= len + 8u) i0 = 0;
                    if (i1 >= len + 8u) i1 = 0;
                    v = o->rv_buf[OFS[j] + i0];
                    v += fr * (o->rv_buf[OFS[j] + i1] - v);
                } else {
                    int32_t p = (int32_t)idx - (int32_t)len;
                    if (p < 0) p += (int32_t)(len + 8u);
                    v = o->rv_buf[OFS[j] + (uint32_t)p];
                }
                o->rv_lp[j] += damp * (v - o->rv_lp[j]);
                d[j] = o->rv_lp[j];
                sum += d[j];
            }
            sum *= 0.25f;
            for (j = 0; j < OX_NR; j++) {
                float in_j = (j & 1u) ? r : l;
                float fb = (d[j] - sum) * o->rv_g[j];
                uint32_t idx = o->rv_idx[j];
                o->rv_buf[OFS[j] + idx] = in_j * rvin + fb;
                idx++;
                if (idx >= (uint32_t)LEN[j] + 8u) idx = 0;
                o->rv_idx[j] = idx;
            }
            rl = (d[0] + d[2] + d[4] + d[6]) * 0.5f;
            rr = (d[1] + d[3] + d[5] + d[7]) * 0.5f;
            for (j = 0; j < 4u; j++) {
                static const float RATE[4] = {0.11f, 0.17f, 0.23f, 0.29f};
                o->rv_ph[j] += RATE[j] / 44100.0f;
                if (o->rv_ph[j] >= 1.0f) o->rv_ph[j] -= 1.0f;
            }
            l = l * dry + rl * wet;
            r = r * dry + rr * wet;
        }

        /* out: the last guard against the host's hard clip */
        {
            float pl = ox_clip(l * 0.8f) * 26000.0f, pr = ox_clip(r * 0.8f) * 26000.0f;
            out[2u * i] += (int32_t)pl;
            out[2u * i + 1u] += (int32_t)pr;
        }
    }
    o->live_peak = peak;
}

/* ------------------------------------------------------------------------------------------ keys */
/* a key (or MIDI): what you play, onto the tape as it is played (REC on) */
static void ox_note(ox_t *o, uint32_t key, uint32_t vel)
{
    uint32_t i, snd = (uint32_t)o->voice;
    if (key > 127u) return;
    if (snd == OX_SND_ORGAN ? !o->nzo : !o->nz) snd = OX_SND_PAD;
    if (!vel) {
        for (i = 0; i < OX_NV; i++)
            if (o->v[i].live && o->v[i].key == key && o->v[i].gate) o->v[i].gate = 0;
        for (i = 0; i < OX_NPV; i++)
            if (o->pv[i].live && o->pv[i].key == key && o->pv[i].stage == 1 && o->pv[i].held) {
                o->pv[i].held = 0;
                if (!o->pedal) o->pv[i].stage = 2;
            }
        return;
    }
    if (snd == OX_SND_ORGAN) ox_pv_on(o, 1u, key, (float)vel * (1.0f / 127.0f), 1, 0);
    else if (snd != OX_SND_PAD) ox_pv_on(o, 0u, key, (float)vel * (1.0f / 127.0f), 1, 0);
    if (snd == OX_SND_BOTH || snd == OX_SND_PAD) ox_voice_on(o, key, 0.0016f * (float)vel, 1.0f / (0.12f * (float)OX_FS), 0.99990f, 0, 1);
}

#endif
