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
 * Rules of the chip (fm1-dock docs/RULES.md): float32 only, never double; no libm; no 64-bit division;
 * no host calls. The steady-speed decimator uses a multiply. The same file builds on a computer (tests/). */
#ifndef OXIDE_DSP_H
#define OXIDE_DSP_H
#include <stdint.h>

#define OX_FS        44100u
#define OX_DEC       4u                         /* the tape runs at FS / 4 = 11025 Hz */
#define OX_TAPE_MAX  88200u                     /* 8 s of tape, signed Q15 */
#define OX_NV        5u                         /* pad (saw) voices */
#define OX_NPV       14u                        /* sample voices (piano and organ) */
#define OX_KEYS      27u                        /* FM-1 keys F3..G5 */
#define OX_NR        8u                         /* reverb lines */
#define OX_MAXEV     22u                        /* notes the composer lays on one pass */
#define OX_MAXZ      12u                        /* piano zones */
#define OX_PNO_MAGIC 0x314F4E50u                /* "PNO1": a piano bank (one-shot samples) */
#define OX_HQ_MAGIC  0x324F4E50u                /* "PNO2": 22.05 kHz differential blocks */
#define OX_SMP_MAGIC 0x32504D53u                /* "SMP2": a sustained bank (samples with a loop) */

enum { OX_SINGLE, OX_TRIAD, OX_SEVENTH, OX_OPEN };
#define OX_SCORE_KEY 128u                       /* all real trigger keys are 0..127 */
enum { OX_CAPTURE = 0, OX_PLAY = 1 };
enum { OX_SND_PIANO = 0, OX_SND_BOTH = 1, OX_SND_PAD = 2, OX_SND_ORGAN = 3 };

typedef struct {                                /* a pad voice: two saws through a low-pass */
    float ph1, ph2, inc1, inc2;
    float env, att, rel, lp, gain;
    uint32_t hold;
    uint8_t stage, live, gate, key, led;
} ox_voice_t;

typedef struct {                                /* a piano voice: one baked sample, played back at a pitch */
    const uint8_t *d;
    uint32_t len;
    float pos, rate, gain, lp, lpc, rel;
    float env, att;                             /* the attack ramp (a piano key is 1 at once) */
    float loop_s, loop_e;                       /* a sustained sample loops between these; loop_e 0: plays once */
    uint32_t hold;                              /* a composed note: frames of sustain, then it is damped; 0: none */
    uint8_t stage;                              /* 0 idle, 1 sounding, 2 damped (fading out) */
    uint8_t key, live, held, led;
    float tail, pcm[65];                        /* PNO2 decay and one decoded block + guard */
    uint32_t cached;
} ox_pv_t;

typedef struct {
    uint32_t start, hold;
    float gain, att;
    uint8_t note, vel, kind;                    /* kind 0 pad, 1 piano, 2 organ */
} ox_ev_t;

typedef struct {
    const uint8_t *d;
    uint32_t len, loop_s, loop_e;
    uint8_t root, decay;
} ox_zone_t;

typedef struct {
    /* controls: the main loop writes, the audio interrupt reads */
    volatile int32_t life;                      /* minutes the tape lives, 1..60 */
    volatile int32_t loop10;                    /* loop length in tenths of a second, 30..80 (from the next tape) */
    volatile int32_t wear;                      /* 0..100 */
    volatile int32_t grit;                      /* 0..100: the dirt */
    volatile int32_t echo;                      /* 0 one centred return, 100 original split heads */
    volatile int32_t tail;                      /* 0 follows ROOM, else nominal seconds to -60 dB */
    volatile int32_t space;                     /* 0..100: the room */
    volatile int32_t scale;                     /* 0 auto, 1..7 */
    volatile int32_t voice;                     /* OX_SND_* */
    volatile uint32_t chord;                    /* live voicing, OX_SINGLE by default */
    volatile uint32_t tonic;                    /* 0 follows tape, 1..12 = C..B */
    volatile uint32_t lock;                     /* EDIT repeats the score seed on new tapes */
    uint32_t score_seed;
    volatile uint32_t root, mode;               /* key of the current tape */
    volatile uint32_t reverse;                  /* reverse playback heads, forward record head */
    volatile uint32_t freeze;                   /* 1: the tape stops ageing */
    volatile uint32_t rebirth;                  /* set by the main loop: a new tape */
    volatile uint32_t autoplay;                 /* 1: the piano composes, a new tape at the end of the old one */
    volatile uint32_t frozen_rec;               /* opt-in overdubs, independent of normal REC */
    volatile uint32_t rec_on;                   /* 1: what you play goes onto the tape */
    volatile uint32_t motor;                    /* 1: the tape runs */
    volatile uint32_t pedal;                    /* 1: sustain pedal down */

    /* what the screen reads */
    volatile uint32_t tape_steps;               /* tape samples written so far: the reels turn with it */
    volatile float spd;                         /* tape speed 0..1 (the motor spins up and down) */
    volatile float live_peak;                   /* what you are playing, loudest of the last block */
    volatile uint32_t pend_view;                /* 1: a new tape is waiting for the loop point */
    volatile float f;                           /* wear 0..1 */

    /* Audio-owned, recomputed only when the room setting changes. */
    float rv_g[OX_NR], rv_damp, rv_wet, rv_dry, rv_in;
    int32_t room_setting, tail_setting;
    float diffuser[2000];
    uint32_t diffuser_idx[6];

    /* The audio interrupt writes the tape. During capture [w,N) is logically blank. */
    volatile int16_t tape[OX_TAPE_MAX];
    volatile uint32_t N, w, pass, state;
    volatile uint32_t read_pos[3];              /* left, right, centred */

    /* A pitch mask every 256 tape samples (23 ms). Only the combined
     * display mask crosses from the audio interrupt to the panel. */
    uint32_t strikes[(OX_TAPE_MAX + 255u) / 256u];
    uint16_t pulse[OX_KEYS];
    volatile uint32_t key_lights;
    uint32_t pending, age, life_frames, recorded;
    float tph, reverse_mix, player_gain;
    float lp1, dec_acc;
    uint32_t dec_n, last_freeze;
    float wear_a, wear_g;
    uint32_t drop_chance, click_chance;
    uint32_t drop_pos, drop_len;
    float drop_depth, drop_inv;
    float head_lp[3], echo_mix;
    float wow_ph[4], drift, drift_t;
    uint32_t drift_n;
    float mod[8], mod_step[8];
    uint32_t mod_n;

    /* the players */
    ox_ev_t ev[OX_MAXEV];
    uint32_t ev_n, ev_next;
    ox_voice_t v[OX_NV];
    ox_pv_t pv[OX_NPV];
    float mix[2][256];                         /* sample voices, AUTO and live */
    ox_zone_t zone[OX_MAXZ];                    /* the piano */
    uint32_t nz;
    ox_zone_t ozone[OX_MAXZ];                   /* the organ (a sustained bank) */
    uint32_t nzo;

    /* after the tape */
    float crush_hold[2];
    uint32_t crush_n;
    float noise_lp[2], follow;
    float rv_buf[18638];
    uint32_t rv_idx[OX_NR];
    float rv_lp[OX_NR];
    float rv_ph[4];

    uint32_t rng;
} ox_t;

/* ------------------------------------------------------------------------------------------ helpers */
static inline uint32_t ox_recording(const ox_t *o)
{
    return o->freeze ? o->frozen_rec : o->rec_on;
}

static void ox_freeze(ox_t *o, uint32_t on)
{
    if (on && !o->freeze) o->frozen_rec = 0;
    o->freeze = on;
}

static void ox_record(ox_t *o, uint32_t on)
{
    if (o->freeze) o->frozen_rec = on;
    else o->rec_on = on;
}

static float ox_dec[256];                       /* PNO1/SMP2 byte -> float */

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

/* ------------------------------------------------------------------------------------------ sample pack codec
 * One byte a sample: sign, 3 bits of exponent (48 dB), 4 of mantissa. Below -48 dB the tape is silent, and it costs a
 * little accuracy. The tape uses Q15 internally. ox_enc is used for compact host snapshots. */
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

/* PNO1 one-shot piano, PNO2 piano with a decaying loop, SMP2 organ.
 * The pack builder and the firmware validate offsets independently. */
static int ox_set_bank(ox_t *o, const uint8_t *b, uint32_t size)
{
    uint32_t n, i, magic, stride, table;
    ox_zone_t *z;
    if (!b || size < 8u) return 0;
    magic = ox_u32(b);
    if (magic != OX_PNO_MAGIC && magic != OX_SMP_MAGIC && magic != OX_HQ_MAGIC) return 0;
    stride = magic == OX_PNO_MAGIC ? 12u : 20u;
    n = ox_u32(b + 4);
    if (!n || n > OX_MAXZ) return 0;
    table = 8u + stride * n;
    if (table > size) return 0;
    /* Validate the whole bank before replacing any active zone. */
    for (i = 0; i < n; i++) {
        const uint8_t *e = b + 8u + stride * i;
        uint32_t len = ox_u32(e + 4), off = ox_u32(e + 8);
        if (e[0] > 127u || len > 0x90000u || len < 256u || off < table || off > size || len > size - off) return 0;
        if (magic == OX_HQ_MAGIC) {
            uint32_t loop = ox_u32(e + 12), decay = ox_u32(e + 16);
            if ((len | loop) & 63u || loop >= len || !decay || decay > 100u ||
                (len >> 6) * 67u > size - off) return 0;
        }
        if (magic == OX_SMP_MAGIC) {
            uint32_t ls = ox_u32(e + 12), le = ox_u32(e + 16);
            if (le > len || le < 64u || ls > le - 64u) return 0;
        }
    }
    z = magic == OX_SMP_MAGIC ? o->ozone : o->zone;
    for (i = 0; i < n; i++) {
        const uint8_t *e = b + 8u + stride * i;
        z[i].root = e[0];
        z[i].len = ox_u32(e + 4);
        z[i].decay = magic == OX_HQ_MAGIC ? (uint8_t)ox_u32(e + 16) : 0;
        z[i].loop_s = magic == OX_PNO_MAGIC ? 0u : ox_u32(e + 12);
        z[i].loop_e = magic == OX_SMP_MAGIC ? ox_u32(e + 16) : z[i].decay ? z[i].len : 0u;
        z[i].d = b + ox_u32(e + 8);
    }
    if (magic == OX_SMP_MAGIC) o->nzo = n; else o->nz = n;
    return 1;
}

/* Fold to the nearest visible octave without changing the played note. */
static uint8_t ox_strike(ox_t *o, uint32_t note, uint32_t live)
{
    while (note < 53u) note += 12u;
    while (note > 79u) note -= 12u;
    note -= 53u;
    o->pulse[note] = OX_FS / 4u;
    if (o->motor && (!live || ox_recording(o))) o->strikes[o->w >> 8] |= 1u << note;
    return (uint8_t)note;
}

static void ox_lights(ox_t *o, uint32_t frames)
{
    uint32_t i, mask = 0, echoes = 0;
    for (i = 0; i < OX_NPV; i++) {
        const ox_pv_t *v = &o->pv[i];
        if (v->stage == 1 && v->live && v->held) mask |= 1u << v->led;
    }
    for (i = 0; i < OX_NV; i++) {
        const ox_voice_t *v = &o->v[i];
        if (v->stage && v->stage != 3 && v->live && v->gate) mask |= 1u << v->led;
    }
    for (i = 0; i < 3u; i++) {
        uint32_t pos = o->read_pos[i];
        float level = i == 2u ? 1.0f - o->echo_mix : o->echo_mix;
        if (o->motor && (o->state != OX_CAPTURE || pos < o->w) &&
            level * ox_absf(o->head_lp[i]) > 0.002f)
            echoes |= o->strikes[pos >> 8];
    }
    for (i = 0; i < OX_KEYS; i++) {
        uint32_t pulse = o->pulse[i], bit = 1u << i;
        if ((echoes & bit) && pulse < OX_FS / 8u) pulse = OX_FS / 8u;
        if (pulse) {
            mask |= bit;
            o->pulse[i] = (uint16_t)(pulse > frames ? pulse - frames : 0u);
        }
    }
    o->key_lights = mask;
}

/* bank 0: the piano, 1: the organ. hold: frames of sustain for a composed note (0: a key, or a piano note that
 * simply rings out) */
static void ox_pv_on(ox_t *o, uint32_t bank, uint32_t note, float vel, uint32_t trigger, uint32_t hold, float level)
{
    uint32_t live = trigger != OX_SCORE_KEY;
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
        if (!live && o->pv[i].live && o->pv[i].stage == 1) continue;
        if (score > worst) { worst = score; pick = i; }
    }
    if (worst < 0.0f) return;
    v = &o->pv[pick];
    ratio = ox_exp2(((float)note - (float)zs[zi].root) * 0.083333333f);
    v->d = zs[zi].d;
    v->len = zs[zi].len;
    v->loop_s = (float)zs[zi].loop_s;
    v->loop_e = (float)zs[zi].loop_e;
    v->pos = 0.0f;
    v->cached = 0xFFFFFFFFu;
    v->tail = zs[zi].decay ? 1.0f - 0.000001f * (float)zs[zi].decay : 0.0f;
    v->rate = (v->tail ? 0.5f : 0.25f) * ratio;
    /* Even a sparse custom bank must wrap with at most one subtraction. */
    if (v->loop_e && v->rate > v->loop_e - v->loop_s) v->rate = v->loop_e - v->loop_s;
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
    v->gain *= level;
    v->lp = 0.0f;
    v->hold = hold;
    v->key = (uint8_t)trigger;
    v->led = ox_strike(o, note, live);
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
    {0, 3, 5, 7, 10, 0, 0, 0},                /* 5 minor pentatonic */
    {0, 2, 4, 6, 8, 10, 0, 0},                 /* 6 whole tone */
    {0, 2, 4, 5, 7, 9, 11, 0}};                 /* 7 major */

static float ox_inc_of(uint32_t note)           /* phase step per frame */
{
    return ox_exp2(((float)note - 69.0f) * 0.083333333f) * 0.0099773243f;
}

static void ox_voice_on(ox_t *o, uint32_t note, float gain, float att, float rel, uint32_t hold, uint32_t trigger)
{
    uint32_t live = trigger != OX_SCORE_KEY;
    uint32_t i, pick = 0;
    float best = 1.0e9f;
    ox_voice_t *v;
    for (i = 0; i < OX_NV; i++) {
        float score = o->v[i].stage == 0 ? -1.0f : o->v[i].env + (o->v[i].live ? 0.5f : 0.0f);
        if (!live && o->v[i].live && o->v[i].stage && o->v[i].stage != 3) continue;
        if (score < best) { best = score; pick = i; }
    }
    if (best == 1.0e9f) return;
    v = &o->v[pick];
    v->lp = 0.0f;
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
    v->key = (uint8_t)trigger;
    v->led = ox_strike(o, note, live);
    v->stage = 1;
}

/* Compose in scale degrees. The three- or four-note figure returns as a
 * quieter answer. A different last degree and the occasional low doubling
 * leave a recognizable contour as the top of the recording wears away. */
static uint32_t ox_degree(uint32_t mode, uint32_t root, uint32_t degree)
{
    uint32_t steps = mode == 5u ? 5u : mode == 6u ? 6u : 7u;
    while (degree >= steps) { degree -= steps; root += 12u; }
    return root + OX_SC[mode - 1u][degree];
}

static void ox_compose(ox_t *o)
{
    uint32_t L = o->N * OX_DEC, i, sc = (uint32_t)o->scale, root, n = 0, count;
    uint32_t snd = (uint32_t)o->voice, stream;
    o->ev_n = o->ev_next = 0;
    o->mode = 0;
    if (!o->autoplay) return;
    /* A score can be reprinted without repeating the wear, hiss or drift. */
    if (!o->score_seed || !o->lock) o->score_seed = ox_rand(o);
    stream = o->rng;
    o->rng = o->score_seed;
    if (sc < 1u || sc > 7u) sc = 1u + ox_below(o, 7u);
    root = 45u + ox_below(o, 8u);
    if (o->tonic) root = 43u + (o->tonic + 4u) % 12u;  /* selected key in G2..F#3 */
    o->root = root;
    o->mode = sc;
    if (snd == OX_SND_ORGAN ? !o->nzo : !o->nz) snd = OX_SND_PAD;
    if (snd == OX_SND_BOTH || snd == OX_SND_PAD) {
        o->ev[n].start = L / 24u;
        o->ev[n].hold = L * 8u / 10u - L / 24u;
        o->ev[n].note = (uint8_t)root;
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
            o->ev[n].note = (uint8_t)ox_degree(sc, root + 12u, ox_below(o, 9u));
            o->ev[n].gain = 0.30f + 0.12f * ox_urand(o);
            o->ev[n].att = 1.0f / ((0.35f + 1.1f * ox_urand(o)) * (float)OX_FS);
            o->ev[n].kind = 0;
            n++;
        }
    } else if (snd == OX_SND_ORGAN) {
        /* Let the pipes enter separately over a low pedal tone. */
        static const uint8_t stack[] = {0, 4, 7, 9, 8, 12};
        count = 4u + ox_below(o, 3u);
        for (i = 0; i < count; i++) {
            ox_ev_t *e = &o->ev[n++];
            e->start = L / 24u + i * (L / 10u) + ox_below(o, L / 28u);
            e->hold = L * 87u / 100u - e->start - ox_below(o, L / 12u);
            e->note = (uint8_t)ox_degree(sc, root - 12u, stack[i]);
            e->vel = (uint8_t)(61u + ox_below(o, 30u));
            e->kind = 2;
        }
    } else {
        static const uint8_t shape[][4] = {
            {0, 4, 3, 1}, {4, 2, 0, 1}, {0, 2, 5, 4}, {2, 1, 4, 0},
            {4, 0, 1, 2}, {0, 3, 4, 2}, {1, 4, 5, 3}, {2, 4, 1, 0}
        };
        static const uint8_t beat[] = {0, 3, 5, 8};
        uint32_t pattern = ox_below(o, 8u);
        uint32_t size = L < 5u * OX_FS ? 3u : 3u + ox_below(o, 2u);
        uint32_t change = ox_below(o, 3u), lift = ox_below(o, 3u);
        uint32_t end = L * 94u / 100u;
        for (i = 0; i < size * 2u; i++) {
            uint32_t reply = i >= size, j = reply ? i - size : i;
            uint32_t degree = shape[pattern][j];
            uint32_t start = L / 24u + reply * (L * 39u / 100u) + beat[j] * (L / 28u);
            uint32_t vel = 75u + ox_below(o, 24u) + (j ? 0u : 10u) - reply * 14u;
            ox_ev_t *e = &o->ev[n++];
            if (reply && j + 1u == size) degree = change;
            if (reply && j == 1u && !lift) degree += 3u;
            e->start = start + ox_below(o, OX_FS / 24u);
            e->note = (uint8_t)ox_degree(sc, root + 12u, degree);
            e->vel = (uint8_t)vel;
            e->hold = end - e->start;
            e->kind = 1;
            if (!j || ox_below(o, 5u) == 0u) {
                ox_ev_t *bass = &o->ev[n++];
                bass->start = e->start + ox_below(o, OX_FS / 22u);
                bass->note = (uint8_t)(j ? e->note - 12u : root);
                bass->vel = (uint8_t)(vel - 21u);
                bass->hold = end - bass->start;
                bass->kind = 1;
            }
        }
    }
    o->rng = stream;
    /* in time order, so the player only has to look at the next one */
    for (i = 1; i < n; i++) {
        ox_ev_t t = o->ev[i];
        uint32_t j = i;
        while (j > 0u && o->ev[j - 1u].start > t.start) { o->ev[j] = o->ev[j - 1u]; j--; }
        o->ev[j] = t;
    }
    o->ev_n = n;
}

static void ox_reverb_set(ox_t *o)              /* block boundary: the decay and the mix from ROOM */
{
    static const uint16_t LEN[OX_NR] = {1103, 1367, 1693, 2081, 2477, 2909, 3253, 3691};
    float sp = (float)o->space * 0.01f;
    float rt60 = o->tail ? (float)o->tail : 2.0f + 34.0f * sp * sp;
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
    for (i = 0; i < 5u; i++) y = 0.5f * (y + x / y);   /* sqrt */
    o->rv_in = 0.25f * y;
    o->rv_damp = 0.59f - 0.24f * sp;
    o->rv_wet = (2.35f - 0.50f * sp) * sp;
    o->rv_dry = 1.0f - 0.47f * sp;
    o->tail_setting = o->tail;
    o->room_setting = o->space;
}

static void ox_init(ox_t *o, uint32_t seed)
{
    uint32_t i;
    ox_tables();
    o->rng = seed ? seed : 0x2545F491u;
    o->life = 10; o->loop10 = 70; o->wear = 50; o->grit = 12; o->space = 58; o->scale = 0;
    o->echo = 100;
    o->echo_mix = 1.0f;
    o->voice = OX_SND_PIANO;
    o->freeze = 0; o->rebirth = 0; o->autoplay = 1; o->rec_on = 1; o->motor = 1; o->pedal = 0;
    o->N = (uint32_t)o->loop10 * OX_FS / (10u * OX_DEC);
    o->w = 0; o->tph = 0.0f; o->pass = 0;
    o->state = OX_CAPTURE;
    o->pending = 0;
    o->age = 0;
    o->spd = o->player_gain = 1.0f;
    o->life_frames = (uint32_t)o->life * 60u * OX_FS;
    for (i = 0; i < 4; i++) o->wow_ph[i] = ox_urand(o);
    for (i = 0; i < 4; i++) o->rv_ph[i] = ox_urand(o);
    ox_reverb_set(o);
}

/* The same fraction of a lifetime should shed roughly the same amount of oxide
 * for a three-second loop as for an eight-second loop. Scale the loss and the
 * odds of a new scar by the fraction traversed in one pass. */
static void ox_wear_set(ox_t *o, float f, float wk)
{
    float step = ((float)(o->N * OX_DEC) / (float)o->life_frames) * wk;
    o->wear_a = 1.0f / (1.0f + step * (2.0f + 28.0f * f * f));
    o->wear_g = ox_exp2(-step * (0.6f + 10.0f * f * f));
    o->drop_chance = (uint32_t)(step * (0.0002f + 0.019f * f * f) * 4294967296.0f);
    o->click_chance = (uint32_t)(step * (0.0001f + 0.004f * f * f) * 4294967296.0f);
}

static inline float ox_tape_read(const ox_t *o, uint32_t i)
{
    if (o->state == OX_CAPTURE && i >= o->w) return 0.0f;
    return (float)o->tape[i] * (1.0f / 32768.0f);
}

static void ox_write(ox_t *o, uint32_t w, float in)
{
    float y = 0.0f;
    if (o->state == OX_PLAY && o->freeze && in == 0.0f) {
        o->lp1 = (float)o->tape[w] * (1.0f / 32768.0f);
        return;
    }
    if (o->state == OX_PLAY && o->recorded) {
        float x = (float)o->tape[w] * (1.0f / 32768.0f);
        if (o->freeze) {
            y = o->lp1 = x;
        } else {
            o->lp1 += o->wear_a * (x - o->lp1);
            y = o->lp1 * o->wear_g;
            if (o->drop_pos < o->drop_len) {
                float u = (float)o->drop_pos++ * o->drop_inv;
                float tri = u < 0.5f ? 2.0f * u : 2.0f - 2.0f * u;
                y *= 1.0f - o->drop_depth * tri;
            } else if (ox_rand(o) < o->drop_chance) {
                o->drop_len = 200u + ox_below(o, 1800u);
                o->drop_inv = 1.0f / (float)o->drop_len;
                o->drop_pos = 0;
                o->drop_depth = 0.3f + 0.7f * ox_urand(o);
            }
            if (ox_rand(o) < o->click_chance) {
                float amp = 0.025f + 0.17f * ox_urand(o);
                y += ox_rand(o) & 1u ? amp : -amp;
            }
        }
    }
    /* Leave frozen samples bit-exact between overdubs. Round to nearest so
     * quiet tails on long lives don't lose one whole LSB every revolution. */
    if (in != 0.0f) {
        y += ox_sat(in);
        o->recorded = 1;
    }
    if (y > 0.99996f) y = 0.99996f;
    if (y < -1.0f) y = -1.0f;
    o->tape[w] = (int16_t)(y * 32768.0f + (y < 0.0f ? -0.5f : 0.5f));
}

static void ox_tape_step(ox_t *o, float in)
{
    uint32_t w = o->w;
    ox_write(o, w, in);
    o->tape_steps++;
    if (++w < o->N) {
        if (o->state == OX_CAPTURE && !(w & 255u)) o->strikes[w >> 8] = 0;
        o->w = w;
        return;
    }
    o->w = 0;
    o->pass++;
    o->state = OX_PLAY;
    if (o->pending) {
        uint32_t k;
        o->pending = o->pass = o->age = o->recorded = 0;
        o->state = OX_CAPTURE;
        o->strikes[0] = 0;
        o->N = (uint32_t)o->loop10 * OX_FS / (10u * OX_DEC);
        o->f = o->lp1 = 0.0f;
        o->drop_pos = o->drop_len = 0;
        for (k = 0; k < OX_NV; k++) if (!o->v[k].live) o->v[k].stage = 0;
        for (k = 0; k < OX_NPV; k++) if (!o->pv[k].live) o->pv[k].stage = 0;
        ox_compose(o);
    }
}

/* Four wow/flutter curves and four modulated delays. Ramp to the next
 * point over 32 frames to keep slow LFOs cheap and the read heads smooth. */
static void ox_modulate(ox_t *o)
{
    static const float hz[8] = {0.37f, 0.61f, 6.3f, 0.83f, 0.11f, 0.17f, 0.23f, 0.29f};
    uint32_t j;
    for (j = 0; j < 8u; j++) {
        float *phase = j < 4u ? &o->wow_ph[j] : &o->rv_ph[j - 4u];
        *phase += hz[j] * (32.0f / 44100.0f);
        if (*phase >= 1.0f) *phase -= 1.0f;
        o->mod_step[j] = (ox_sin(*phase) - o->mod[j]) * (1.0f / 32.0f);
    }
    o->mod_n = 32u;
}

static inline float ox_head(ox_t *o, float pos, uint32_t h)
{
    float n = (float)o->N;
    uint32_t a, b;
    float x;
    if (pos >= n) pos -= n;
    if (pos < 0.0f) pos += n;
    a = (uint32_t)pos;
    if (a >= o->N) { a = 0; pos = 0.0f; }
    b = a + 1u;
    if (b == o->N) b = 0;
    o->read_pos[h] = a;
    x = ox_tape_read(o, a);
    return x + (pos - (float)a) * (ox_tape_read(o, b) - x);
}

/* PNO2: 67 bytes per 64 frames. Byte loads are intentional, as most
 * anchors are unaligned. Use the next absolute anchor for interpolation,
 * including at the crossfaded loop seam. No dependency on previous blocks. */
static inline int32_t ox_anchor(const uint8_t *p)
{
    return (int16_t)((uint32_t)p[0] | (uint32_t)p[1] << 8);
}

static void ox_decode_block(ox_pv_t *v, uint32_t block)
{
    const uint8_t *p = v->d + block * 67u;
    int32_t y = ox_anchor(p) * 16;
    int32_t step = (int32_t)p[2] + (int32_t)p[3] * 256;
    uint32_t i, next = block + 1u;
    v->pcm[0] = (float)y * (1.0f / 524288.0f);
    for (i = 1; i < 64u; i++) {
        y += (int32_t)(int8_t)p[3u + i] * step;
        v->pcm[i] = (float)y * (1.0f / 524288.0f);
    }
    if (next * 64u >= v->len) next = (uint32_t)v->loop_s >> 6;
    v->pcm[64] = (float)ox_anchor(v->d + next * 67u) * (1.0f / 32768.0f);
    v->cached = block;
}

static void ox_hq_mix(ox_pv_t *v, float *mix, uint32_t n)
{
    float pos = v->pos, lp = v->lp, gain = v->gain;
    uint32_t i = 0;
    while (i < n) {
        uint32_t block, stop = n;
        float decay, limit;
        if (pos >= v->loop_e) pos -= v->loop_e - v->loop_s;
        block = (uint32_t)pos >> 6;
        if (v->cached != block) ox_decode_block(v, block);
        limit = (float)((block + 1u) << 6);
        if (v->hold && i + v->hold < stop) stop = i + v->hold;
        decay = v->stage == 2 ? v->rel : pos >= v->loop_s ? v->tail : 1.0f;
        uint32_t first = i;
        do {
            uint32_t ix = (uint32_t)pos, j = ix & 63u;
            float a = v->pcm[j];
            float s = a + (pos - (float)ix) * (v->pcm[j + 1u] - a);
            lp += v->lpc * (s - lp);
            mix[i++] += lp * gain;
            gain *= decay;
            pos += v->rate;
        } while (i < stop && pos < limit);
        if (v->hold) {
            v->hold -= i - first;
            if (!v->hold) v->stage = 2;
        }
        if (gain < 0.0005f) { v->stage = 0; break; }
    }
    v->pos = pos;
    v->lp = lp;
    v->gain = gain;
}

/* Render one sample voice at a time. At steady level the common path has
 * no branches for envelope, pedal, loop wrap or routing inside the loop.
 * Stop a batch before the next note or tape boundary. At less than full
 * speed the bound is conservative and the next batch checks again. */
static uint32_t ox_samples(ox_t *o, uint32_t frames)
{
    uint32_t n = frames > 256u ? 256u : frames;
    uint32_t i, k, until = o->N - o->w;
    if (o->state == OX_CAPTURE && o->motor && o->ev_next < o->ev_n) {
        uint32_t start = (o->ev[o->ev_next].start + OX_DEC - 1u) / OX_DEC;
        if (start > o->w && start - o->w < until) until = start - o->w;
    }
    until = until * OX_DEC - (uint32_t)(o->tph * (float)OX_DEC);
    if (o->spd > 0.0f && until < n) n = until;
    if (!o->motor && o->player_gain > 0.0f) {
        uint32_t remaining = (uint32_t)(o->player_gain * 512.0f);
        if (remaining < n) n = remaining;
    }
    if (!n) n = 1u;
    for (i = 0; i < n; i++) o->mix[0][i] = o->mix[1][i] = 0.0f;
    for (k = 0; k < OX_NPV; k++) {
        ox_pv_t *v = &o->pv[k];
        float *mix = o->mix[v->live];
        float pos, lp, end;
        if (!v->stage || (!v->live && o->player_gain == 0.0f)) continue;
        if (v->live && !v->held && !o->pedal) v->stage = 2;
        if (v->tail) { ox_hq_mix(v, mix, n); continue; }
        pos = v->pos;
        lp = v->lp;
        end = v->loop_e > 0.0f ? v->loop_e : (float)v->len;
        /* Bound accumulated float rounding by one ulp per step,
         * leaving room for the second interpolation sample. */
        if (v->stage == 1 && v->env == 1.0f && (!v->hold || v->hold > n) &&
            pos + (v->rate + 0.0625f) * (float)n + 2.0f < end) {
            for (i = 0; i < n; i++) {
                uint32_t ix = (uint32_t)pos;
                float a = ox_dec[v->d[ix]], b = ox_dec[v->d[ix + 1u]];
                float s = a + (pos - (float)ix) * (b - a);
                lp += v->lpc * (s - lp);
                mix[i] += lp * v->gain;
                pos += v->rate;
            }
            if (v->hold) v->hold -= n;
        } else {
            for (i = 0; i < n; i++) {
                uint32_t ix, ix2;
                float a, b, s;
                if (v->loop_e > 0.0f && pos >= end) pos -= end - v->loop_s;
                ix = (uint32_t)pos;
                ix2 = ix + 1u;
                if ((float)ix2 >= end) {
                    if (!v->loop_e) { v->stage = 0; break; }
                    ix2 = (uint32_t)v->loop_s;
                }
                a = ox_dec[v->d[ix]];
                b = ox_dec[v->d[ix2]];
                s = a + (pos - (float)ix) * (b - a);
                lp += v->lpc * (s - lp);
                if (v->env < 1.0f) { v->env += v->att; if (v->env > 1.0f) v->env = 1.0f; }
                s = lp * v->gain * v->env;
                pos += v->rate;
                if (v->hold && v->stage == 1u && --v->hold == 0u) v->stage = 2;
                if (v->stage == 2) {
                    v->gain *= v->rel;
                    if (v->gain < 0.0005f) { v->stage = 0; break; }
                }
                mix[i] += s;
            }
        }
        v->pos = pos;
        v->lp = lp;
    }
    return n;
}

/* The wet path gets three all-pass diffusers per side ahead of the
 * feedback network. Different, short prime delays smear discrete echoes
 * without blurring the dry hammer attack. */
static inline float ox_diffuse(ox_t *o, uint32_t j, uint32_t start, uint32_t len, float x)
{
    uint32_t i = o->diffuser_idx[j];
    float y = o->diffuser[start + i] - 0.64f * x;
    o->diffuser[start + i] = x + 0.64f * y;
    o->diffuser_idx[j] = ++i == len ? 0u : i;
    return y;
}

/* ------------------------------------------------------------------------------------------ render */
static void ox_render(ox_t *o, int32_t *out, uint32_t n)
{
    static const uint16_t LEN[OX_NR] = {1103, 1367, 1693, 2081, 2477, 2909, 3253, 3691};
    static const uint16_t OFS[OX_NR] = {0, 1111, 2486, 4187, 6276, 8761, 11678, 14939};   /* sum of len + 8 */
    uint32_t i, k;
    float f, wk, wow_d, flut_d, offL, offR, gr, comp, gd, gm, wet, dry, damp, rvin, tgt, peak = 0.0f;
    uint32_t hold_n, mix_n = 0, mix_i = 0;

    float echo_target = 0.01f * (float)o->echo;
    uint32_t record = ox_recording(o);
    if (o->last_freeze != o->freeze) {
        o->last_freeze = o->freeze;
        o->dec_acc = 0.0f;
        o->dec_n = 0;
    }
    if (o->room_setting != o->space || o->tail_setting != o->tail) ox_reverb_set(o);
    if (o->rebirth) { o->rebirth = 0; o->pending = 1; }
    if (o->pending == 2u && (!o->autoplay || o->freeze || o->age < (uint32_t)o->life * 60u * OX_FS)) o->pending = 0;
    if (!o->autoplay) {
        o->ev_next = o->ev_n;
        for (k = 0; k < OX_NV; k++)
            if (!o->v[k].live && o->v[k].stage) o->v[k].stage = 3;
        for (k = 0; k < OX_NPV; k++)
            if (!o->pv[k].live && o->pv[k].stage) o->pv[k].stage = 2;
    }
    o->life_frames = (uint32_t)o->life * 60u * OX_FS;
    f = o->state == OX_PLAY ? (float)o->age / (float)o->life_frames : 0.0f;
    if (f > 1.0f) f = 1.0f;
    o->f = f;
    wk = 0.4f + 0.012f * (float)o->wear;
    ox_wear_set(o, f, wk);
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
    for (i = 0; i < n; i++) {
        float gen = 0.0f, live = 0.0f, hl = 0.0f, hr = 0.0f, l, r, nz, tapesum, wpos;

        /* the tape motor: it spins up and down, and the pitch goes with it */
        if (o->spd != tgt) {
            o->spd += (tgt - o->spd) * 0.00008f;
            if (ox_absf(tgt - o->spd) < 0.0005f) {
                o->spd = tgt;
                if (!o->motor) { o->dec_acc = 0.0f; o->dec_n = 0; }
            }
        }
        wpos = (float)o->w + o->tph;

        /* Short transport fade for the dry composer. Pause its voices and
         * its event clock together once silent. Live keys always run. */
        if (o->motor && o->player_gain < 1.0f) o->player_gain += 1.0f / 512.0f;
        if (!o->motor && o->player_gain > 0.0f) o->player_gain -= 1.0f / 512.0f;
        if (o->state == OX_CAPTURE && o->motor && o->autoplay) {
            while (o->ev_next < o->ev_n && o->w * OX_DEC >= o->ev[o->ev_next].start) {
                ox_ev_t *e = &o->ev[o->ev_next++];
                if (e->kind) ox_pv_on(o, e->kind == 2u, e->note, (float)e->vel * (1.0f / 127.0f), OX_SCORE_KEY, e->hold, 1.0f);
                else ox_voice_on(o, e->note, e->gain, e->att, 0.99988f, e->hold, OX_SCORE_KEY);
            }
        }

        /* the pad voices: two saws through a low-pass that opens with the level */
        for (k = 0; k < OX_NV; k++) {
            ox_voice_t *v = &o->v[k];
            float s, c;
            if (!v->stage || (!v->live && o->player_gain == 0.0f)) continue;
            if (v->live) {
                if (!v->gate && !o->pedal) v->stage = 3;
            } else if (v->hold && --v->hold == 0u) v->stage = 3;
            if (v->stage == 1) { v->env += v->att; if (v->env >= 1.0f) { v->env = 1.0f; v->stage = 2; } }
            else if (v->stage == 3) {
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

        if (mix_i == mix_n) {
            mix_n = ox_samples(o, n - i);
            mix_i = 0;
        }
        gen += o->mix[0][mix_i];
        live += o->mix[1][mix_i++];
        gen *= o->player_gain;
        { float al = live < 0.0f ? -live : live; if (al > peak) peak = al; }

        /* the tape: what is played goes in (the composer always, you only with REC on) */
        /* Keep the monitor live while stopped. Don't accumulate a stopped
         * chord into the first tape sample when the motor starts again. */
        if (o->motor && o->spd >= 0.05f) {
            o->dec_acc += (o->state == OX_CAPTURE ? gen : 0.0f) + (record ? live : 0.0f);
            o->dec_n++;
        }
        if (!o->mod_n) ox_modulate(o);
        o->mod_n--;
        for (k = 0; k < 8u; k++) o->mod[k] += o->mod_step[k];
        if (!(o->drift_n++ & 1023u)) o->drift_t = ox_frand(o);
        o->drift += 0.0004f * (o->drift_t - o->drift);

        {
            float w1 = o->mod[0], w2 = o->mod[1], w3 = o->mod[3];
            float fl = o->mod[2] * flut_d;
            float left = offL + wow_d * (w1 + 0.6f * w2 + 0.5f * o->drift) + fl;
            float right = offR + wow_d * (w3 + 0.6f * w1 - 0.5f * o->drift) - fl;
            float mix = o->reverse_mix;
            /* Both directions are read only for the 46 ms crossfade. */
            if (o->reverse && mix < 1.0f) mix += 1.0f / 2048.0f;
            if (!o->reverse && mix > 0.0f) mix -= 1.0f / 2048.0f;
            o->reverse_mix = mix;
            /* Crossfade fixed taps instead of moving a head through the
             * recording, which would bend the pitch on an encoder turn. */
            float e = o->echo_mix;
            if (e < echo_target) {
                e += 1.0f / 2048.0f;
                if (e > echo_target) e = echo_target;
            } else if (e > echo_target) {
                e -= 1.0f / 2048.0f;
                if (e < echo_target) e = echo_target;
            }
            o->echo_mix = e;
            if (e > 0.0f) {
                if (mix < 1.0f) {
                    hl = ox_head(o, left + wpos, 0);
                    hr = ox_head(o, right + wpos, 1);
                }
                if (mix > 0.0f) {
                    hl += mix * (ox_head(o, left - wpos, 0) - hl);
                    hr += mix * (ox_head(o, right - wpos, 1) - hr);
                }
                o->head_lp[0] += 0.55f * (hl - o->head_lp[0]);
                o->head_lp[1] += 0.55f * (hr - o->head_lp[1]);
                hl = o->head_lp[0]; hr = o->head_lp[1];
            }
            if (e < 1.0f) {
                /* Stay just ahead of the writer, even at maximum wow.
                 * 64 samples = 5.8 ms, independent of the loop length. */
                float center = 64.0f + (left - offL);
                float mono = mix < 1.0f ? ox_head(o, center + wpos, 2) : 0.0f;
                if (mix > 0.0f) mono += mix * (ox_head(o, center - wpos, 2) - mono);
                o->head_lp[2] += 0.55f * (mono - o->head_lp[2]);
                float curve = 0.82f * e * (1.0f - e);
                mono = (1.0f - e + curve) * o->head_lp[2];
                hl = mono + (e + curve) * hl;
                hr = mono + (e + curve) * hr;
            }
        }
        if (o->pending && o->N - o->w <= 128u) {
            float fade = ((float)o->N - wpos) * (1.0f / 128.0f);
            hl *= fade; hr *= fade; gen *= fade;
        }
        o->tph += 0.25f * o->spd;
        if (o->tph >= 1.0f) {
            float inp = 0.0f;
            o->tph -= 1.0f;
            if (o->dec_n == OX_DEC) inp = o->dec_acc * 0.25f;
            else if (o->dec_n) inp = o->dec_acc / (float)o->dec_n;
            if (o->state == OX_PLAY && !o->freeze) {
                if (o->age < 60u * 60u * OX_FS) o->age += OX_DEC;
                if (o->age >= o->life_frames && o->autoplay && !o->pending) o->pending = 2;
            }
            ox_tape_step(o, inp);
            if (!o->w && o->state == OX_CAPTURE) {
                offL = (float)o->N * 0.043f;
                offR = (float)o->N * 0.397f;
                o->head_lp[0] = o->head_lp[1] = o->head_lp[2] = 0.0f;
            }
            o->dec_acc = 0.0f;
            o->dec_n = 0;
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
            float d[OX_NR], sum = 0.0f, mid, side;
            float sl = ox_diffuse(o, 0, 0, 113, l);
            float sr = ox_diffuse(o, 3, 953, 149, r);
            sl = ox_diffuse(o, 1, 113, 283, sl);
            sr = ox_diffuse(o, 4, 1102, 317, sr);
            sl = ox_diffuse(o, 2, 396, 557, sl) * rvin;
            sr = ox_diffuse(o, 5, 1419, 577, sr) * rvin;
            uint32_t j;
            for (j = 0; j < OX_NR; j++) {
                uint32_t len = LEN[j], idx = o->rv_idx[j];
                float v;
                if (j < 4u) {
                    float m = o->mod[4u + j] * 5.0f;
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
                float in_j = (j & 1u) ? sr : sl;
                float fb = (d[j] - sum) * o->rv_g[j];
                uint32_t idx = o->rv_idx[j];
                o->rv_buf[OFS[j] + idx] = in_j + fb;
                idx++;
                if (idx >= (uint32_t)LEN[j] + 8u) idx = 0;
                o->rv_idx[j] = idx;
            }
            /* Balance the two inputs in each tap group. Keep a little
             * more of the wash in the centre for a single speaker. */
            mid = (d[0] + d[1] - d[6] - d[7]) * 0.40f;
            side = (d[2] + d[5] - d[3] - d[4]) * 0.30f;
            l = l * dry + (mid + side) * wet;
            r = r * dry + (mid - side) * wet;
        }

        /* out: the last guard against the host's hard clip */
        {
            float pl = ox_clip(l * 0.8f) * 26000.0f, pr = ox_clip(r * 0.8f) * 26000.0f;
            out[2u * i] += (int32_t)pl;
            out[2u * i + 1u] += (int32_t)pr;
        }
    }
    o->pend_view = o->pending;
    o->live_peak = peak;
    ox_lights(o, n);
}

/* ------------------------------------------------------------------------------------------ keys */
/* Live chords follow the recorded key unless the player selects a key.
 * Pack the harmony with a queued note so a panel change before the next
 * interrupt cannot change a chord already struck. */
static uint32_t ox_harmony(const ox_t *o)
{
    uint32_t mode = o->mode, tonic = o->tonic;
    tonic = tonic ? tonic - 1u : mode ? o->root % 12u : 0u;
    mode = o->scale ? (uint32_t)o->scale : mode ? mode : 7u;
    return (uint32_t)o->voice | (o->chord << 2) | (tonic << 4) | (mode << 8);
}

/* Snap down to the scale. An open chord moves the middle note up
 * an octave. Fold the whole shape at the MIDI ceiling. */
static uint32_t ox_chord_notes(uint32_t key, uint32_t harmony, uint32_t notes[4])
{
    uint32_t chord = (harmony >> 2) & 3u, tonic = (harmony >> 4) & 15u, mode = harmony >> 8;
    uint32_t degree = 0, n, i;
    if (chord == OX_SINGLE) { notes[0] = key; return 1; }
    uint32_t base = key + 12u - (key + 12u - tonic) % 12u;
    while (ox_degree(mode, base, degree + 1u) <= key + 12u) degree++;
    n = chord == OX_SEVENTH ? 4u : 3u;
    for (i = 0; i < n; i++) notes[i] = ox_degree(mode, base, degree + 2u * i);
    if (chord == OX_OPEN) {
        uint32_t mid = notes[1];
        notes[1] = notes[2];
        notes[2] = mid + 12u;
    }
    if (notes[0] >= 12u) for (i = 0; i < n; i++) notes[i] -= 12u;
    while (notes[n - 1u] > 127u) for (i = 0; i < n; i++) notes[i] -= 12u;
    return n;
}

static void ox_play_key(ox_t *o, uint32_t key, uint32_t vel, uint32_t harmony)
{
    uint32_t i, snd = harmony & 3u, notes[4], n;
    if (vel > 127u) vel = 127u;
    if (key > 127u) return;
    if (snd == OX_SND_ORGAN ? !o->nzo : !o->nz) snd = OX_SND_PAD;
    /* Release by originating key, even when two chords share pitches or
     * the selected voicing, scale or instrument has since changed. */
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
    n = ox_chord_notes(key, harmony, notes);
    for (i = 0; i < n; i++) {
        float level = n == 1u ? 1.0f : (n == 4u ? 0.48f : 0.57f) * (i ? 0.87f : 1.0f);
        if (snd != OX_SND_PAD)
            ox_pv_on(o, snd == OX_SND_ORGAN, notes[i], (float)vel * (1.0f / 127.0f), key, 0, level);
        if (snd == OX_SND_BOTH || snd == OX_SND_PAD)
            ox_voice_on(o, notes[i], level * 0.0016f * (float)vel, 1.0f / (0.12f * (float)OX_FS), 0.99990f, 0, key);
    }
}

static void ox_note(ox_t *o, uint32_t key, uint32_t vel)
{
    ox_play_key(o, key, vel, ox_harmony(o));
}

#endif
