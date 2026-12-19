/* SPDX-License-Identifier: GPL-3.0-only */
/* OXIDE: the DSP core of a piano and a tape loop that wears out, for the M-VAVE FM-1.
 *
 * The idea (Disintegration Loops, Tim Hecker's ruined piano): a piano plays itself (or you play it), what is played
 * goes onto a short tape loop, and then the loop is played and re-recorded for as long as it lives. Every pass loses
 * some highs and some level, grows dropouts and clicks that stay on the tape, and the playback drifts in pitch.
 * When the tape is dead a new one is recorded over it. A pushed, crushed stage and a very long reverb sit after the
 * tape. You choose: AUTO (the piano composes) or MANUAL (only what you play is recorded), a tape you can stop and
 * start, record on or off, a sustain pedal.
 *
 * Rules of the chip: float32 only, never double; no libm; no 64-bit division;
 * no host calls. The steady-speed decimator uses a multiply. The same file builds on a computer (tests/). */
#ifndef OXIDE_DSP_H
#define OXIDE_DSP_H
#include <stdint.h>

#define OX_FS        44100u
#define OX_DEC       4u                         /* normal 11025 Hz, LP half that */
#define OX_TAPE_MAX  88200u                     /* per deck: 8 s normal or 16 s LP, companded */
#define OX_LOOP_MAX  160
#define OX_NV        5u                         /* pad (saw) voices */
#define OX_NPV       14u                        /* shared sample and wavetable voices */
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
/* Only normal AUTO renews itself at LIFE. The conductor can ask for one
 * scored lap, optionally banking or revisiting the opening phrase. */
enum { OX_MANUAL, OX_AUTO, OX_ONCE, OX_SEED, OX_REPRISE };
/* The first four IDs are also used by existing saved settings. */
enum { OX_SND_PIANO, OX_SND_BOTH, OX_SND_PAD, OX_SND_ORGAN,
       OX_SND_TINES, OX_SND_VIBES, OX_SND_HARP, OX_SND_BOX,
       OX_SND_STRINGS, OX_SND_CHOIR, OX_SND_REEDS, OX_SND_GLASS,
       OX_SND_CELLO, OX_SND_BOWL, OX_SND_FELT, OX_SND_BROKEN, OX_SOUNDS };
enum { OX_ORIGINAL, OX_SOLITUDE, OX_MEMORY, OX_CANON, OX_PROCESSION, OX_SUSPENSION,
       OX_STARS, OX_FLOOD, OX_FRACTURE, OX_STILLNESS, OX_DECEMBER, OX_RECALL, OX_DIALOGUE, OX_STYLES };
_Static_assert(OX_SOUNDS <= 16, "queued harmony has four preset bits");
enum { OX_CLASSIC, OX_FERRIC, OX_CHROME, OX_METAL, OX_CRINKLE, OX_STOCKS };
enum { OX_SCATTER, OX_MIST, OX_BLOOM, OX_SPLICE, OX_SHRED, OX_PATTERNS };
enum { OX_NATURAL, OX_STEADY, OX_EARLY, OX_LATE, OX_CURVES };
enum { OX_PLAIN, OX_BASINSKI, OX_HECKER, OX_ENO, OX_CATHEDRAL, OX_VHS,
       OX_WALKMAN, OX_ARCHIVE, OX_UNDERWATER, OX_CHARACTERS };

/* One input strip per instrument, shared by both decks. Zero is the original
 * patch, including unity gain. The two unused legacy IDs keep their slots. */
typedef struct { volatile int32_t cut, tone, attack, release, cents; } ox_input_t;
static ox_input_t ox_inputs[OX_SOUNDS];

typedef struct {
    float loss, dull, hiss, wobble, flake, crackle;
} ox_stock_t;
static const ox_stock_t OX_STOCK[OX_STOCKS] = {
    {1.00f, 1.00f, 1.00f, 1.00f, 1.00f, 1.00f},
    {1.15f, 1.75f, 1.65f, 1.18f, 1.25f, 0.75f},
    {0.88f, 0.62f, 0.55f, 0.70f, 0.90f, 1.20f},
    {0.65f, 0.35f, 0.32f, 0.40f, 0.62f, 0.40f},
    {1.25f, 1.32f, 2.00f, 2.20f, 1.75f, 2.10f}
};

typedef struct {                                /* a pad voice: two saws through a low-pass */
    float ph1, ph2, inc1, inc2;
    float env, att, rel, lp, gain;
    uint32_t hold;
    uint8_t stage, live, gate, key, led;
} ox_voice_t;

typedef struct {
    const float *body, *colour;
    uint32_t phase, step, phase2, step2;
    float blend, fade, decay;
} ox_tone_t;

typedef struct {                                /* one sample or two oscillators, with a common gate */
    const uint8_t *d;
    uint32_t len;
    float pos, rate, gain, lp, lpc, rel;
    float env, att;                             /* the attack ramp (a piano key is 1 at once) */
    float loop_s, loop_e;                       /* a sustained sample loops between these; loop_e 0: plays once */
    uint32_t hold;                              /* a composed note: frames of sustain, then it is damped; 0: none */
    uint8_t stage;                              /* 0 idle, 1 sounding, 2 damped (fading out) */
    uint8_t key, live, held, led, sound;
    float trim;
    float tail, pcm[65];                        /* PNO2 decay and one decoded block + guard */
    uint32_t cached;
    ox_tone_t tone;
} ox_pv_t;

typedef struct {
    uint32_t start, hold;
    float gain, att;
    uint8_t note, vel, sound;                   /* preset at composition time */
} ox_ev_t;

/* Eight onsets per phrase, timed in 256ths of a lap. No audio copies. */
typedef struct {
    uint8_t note[8], at[8], count, root, mode;
} ox_motif_t;

typedef struct {
    const uint8_t *d;
    uint32_t len, loop_s, loop_e;
    uint8_t root, decay;
} ox_zone_t;

typedef struct ox_deck_state {
    /* controls: the main loop writes, the audio interrupt reads */
    volatile int32_t life;                      /* minutes the tape lives, 1..60 */
    volatile int32_t loop10;                    /* length of next tape in tenths of a second */
    volatile uint32_t stock, pattern, curve;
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
    volatile uint32_t seq_queued;               /* SEQ toggles this until the wrap consumes it */
    volatile uint32_t autoplay;                 /* OX_MANUAL, OX_AUTO or a single scored lap */
    volatile uint32_t frozen_rec;               /* opt-in overdubs, independent of normal REC */
    volatile uint32_t rec_on;                   /* 1: what you play goes onto the tape */
    volatile uint32_t motor;                    /* 1: the tape runs */
    volatile uint32_t pedal;                    /* 1: sustain pedal down */

    /* what the screen reads */
    volatile uint32_t tape_steps;               /* tape samples written so far: the reels turn with it */
    volatile float spd;                         /* tape speed 0..1 (the motor spins up and down) */
    volatile float live_peak;                   /* what you are playing, loudest of the last block */
    volatile float input_peak, playback_peak;
    volatile uint32_t auto_due;                 /* LIFE expiry is independent of manual SEQ */
    volatile float f;                           /* wear 0..1 */

    /* Audio-owned, recomputed only when the room setting changes. */
    float rv_g[OX_NR], rv_damp, rv_wet, rv_dry, rv_in;
    int32_t room_setting, tail_setting;
    uint32_t diffuser_idx[6];
    volatile int32_t volume, pan;
    float gain_l, gain_r, quant_error;
    float monitor_l, monitor_r;
    volatile uint32_t character;
    uint32_t playing_character;
    float character_mix, colour_lp[2], dust;
    volatile int32_t pitch, wow, flutter, slip, ghost, bleed, print, dissolve;
    volatile int32_t style, density, mutation, tension, duck;
    volatile uint32_t mute, erase, hold_room, protected_tape;
    float speed_ratio, grain_mix, grain_pos[2], grain_step[2], erase_mix;
    uint32_t grain_clock, old_length, history_style, generation;
    uint8_t melody[12];
    const struct ox_deck_state *leader;
    const struct ox_deck_state *partner;
    ox_motif_t current, past[4], inspiration, refrain;
    uint32_t live_phrase, past_n, past_next;
    volatile int32_t nostalgia, remoteness, fragility, loneliness;
    float mood[4], mood_lp[2];
    float *send, *receive;
    uint32_t send_pos;
    float duck_env, balance, direct_mix;
    volatile int32_t shift, smear, distance, resonance, fragment, offset, fade_time;
    float fragment_pos, fragment_mix, last_span, far_lp[2];

    /* The audio interrupt writes the tape. During capture [w,N) is logically blank. */
    volatile uint8_t tape[OX_TAPE_MAX];
    volatile uint32_t N, w, pass, state, dec, imported;
    volatile uint32_t read_pos[3];              /* left, right, centred */

    /* A pitch mask every 256 tape samples (23 ms). Only the combined
     * display mask crosses from the audio interrupt to the panel. */
    uint32_t strikes[(OX_TAPE_MAX + 255u) / 256u];
    uint16_t pulse[OX_KEYS];
    volatile uint32_t key_lights;
    uint32_t age, life_frames;
    volatile uint32_t recorded;
    float tph, reverse_mix, player_gain;
    float lp1, dec_acc;
    uint32_t dec_n, last_freeze;
    float wear_a, wear_g;
    uint32_t drop_chance, click_chance;
    uint32_t drop_pos, drop_len;
    float drop_depth, drop_inv;
    float scar_scale, scar_width, scar_depth;
    uint32_t scar_seed, last_pattern;
    float head_lp[3], echo_mix;
    float wow_ph[4], drift, drift_t;
    uint32_t drift_n;
    float mod[8], mod_step[8];
    uint32_t mod_n, room_mod_n;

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
    uint32_t rv_idx[OX_NR];
    float rv_lp[OX_NR];
    float rv_ph[4];

    uint32_t rng;
} ox_t;

/* One stereo send and reverb tank. Deck A owns effect knobs and cursors. */
typedef struct {
    float rv_buf[18638], diffuser[2000], bus[256][2];
    float link[2][512];
    uint32_t stamp[256];
} ox_room_t;
static ox_room_t room __attribute__((section(".pool")));

/* Short auxiliary delays live outside the two tape reels. */
static float octave_delay[2048] __attribute__((section(".pool")));
static struct {
    float strings[2][512];
    uint32_t write, phase, pitch;
    float spacing[2];
} halo;

/* ------------------------------------------------------------------------------------------ helpers */
static inline uint32_t ox_recording(const ox_t *o)
{
    return o->freeze ? o->frozen_rec : o->rec_on;
}

/* Use the requested state directly. Two presses can arrive before a
 * single audio block, and cancelling must never queue a second reset. */
static uint32_t ox_seq(ox_t *o)
{
    uint32_t queued = !o->seq_queued;
    o->seq_queued = queued;
    return queued;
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
static float ox_pcm[256];                       /* tape: biased log code, including exact silence */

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

static void ox_length(ox_t *o)
{
    uint32_t length = (uint32_t)o->loop10;
    o->dec = length > 80u ? 2u * OX_DEC : OX_DEC;
    o->N = length * OX_FS / (10u * o->dec);
}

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
 * little accuracy. Tape adds a linear region near zero (see ox_pack). */
static inline uint8_t ox_enc(float x)
{
    union { float f; uint32_t u; } c;
    uint32_t s = 0, e, q;
    if (x < 0.0f) { x = -x; s = 0x80u; }
    if (x > 0.9990f) x = 0.9990f;
    if (x < 0.00390625f) return 0;
    c.f = x;
    c.u += 1u << 18;                            /* round the mantissa to 4 bits */
    e = (c.u >> 23) - 119u;                     /* 0 for 2^-8 */
    if (e > 7u) return (uint8_t)(0x7Fu | s);
    q = (e << 4) | ((c.u >> 19) & 15u);
    if (!q) return 0;
    return (uint8_t)(q | s);
}

/* Bias by one minimum exponent before quantizing for quieter tails. */
static inline uint8_t ox_pack(float x)
{
    uint8_t q = ox_enc(ox_absf(x) * 0.96f + 0.00390625f);
    return q && x < 0.0f ? (uint8_t)(q | 128u) : q;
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
        ox_pcm[q] = v ? (q & 128u ? -1.0f : 1.0f) * ((v - 0.00390625f) / 0.96f) : 0.0f;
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

static float ox_inc_of(uint32_t note)           /* phase step per frame */
{
    return ox_exp2(((float)note - 69.0f) * 0.083333333f) * 0.0099773243f;
}

#include "tones.h"

static int ox_available(const ox_t *o, uint32_t snd)
{
    /* Reserve the old IDs so restoring the pad later won't shift presets. */
    if (snd == OX_SND_BOTH || snd == OX_SND_PAD) return 0;
    if (snd == OX_SND_PIANO || snd == OX_SND_FELT || snd == OX_SND_BROKEN) return o->nz != 0;
    if (snd == OX_SND_ORGAN) return o->nzo != 0;
    return snd < OX_SOUNDS;
}

/* hold: frames of sustain for a composed note, zero for a live key. */
static void ox_pv_on(ox_t *o, uint32_t snd, uint32_t note, float vel, uint32_t trigger, uint32_t hold, float level)
{
    uint32_t live = trigger != OX_SCORE_KEY;
    uint32_t organ = snd == OX_SND_ORGAN;
    uint32_t i, pick = 0, zi = 0, best = 0xFFFFu, nz = organ ? o->nzo : o->nz;
    const ox_zone_t *zs = organ ? o->ozone : o->zone;
    float worst = -1.0f, ratio;
    ox_pv_t *v;
    if (!ox_available(o, snd)) return;
    for (i = 0; i < OX_NPV; i++) {              /* a free voice; else one that is already fading; else the furthest through */
        const ox_pv_t *p = &o->pv[i];
        if (!p->stage) { pick = i; worst = 1.0f; break; }
        if (!live && p->live && p->stage == 1) continue;
        float score = p->tone.body ? 1.0f - p->gain : p->pos / (float)p->len;
        if (p->stage == 2) score += 2.0f;
        if (score > worst) { worst = score; pick = i; }
    }
    if (worst < 0.0f) return;
    v = &o->pv[pick];
    const ox_input_t *input = &ox_inputs[snd];
    float tuning = ox_exp2((float)input->cents / 1200.0f);
    v->sound = (uint8_t)snd;
    v->trim = (float)(100 - input->cut) * 0.01f;
    v->hold = hold;
    v->key = (uint8_t)trigger;
    v->led = ox_strike(o, note, live);
    v->live = (uint8_t)live;
    v->held = 1;
    v->stage = 1;
    if (snd >= OX_SND_TINES && snd < OX_SND_FELT) {
        ox_tone_on(v, snd, note, vel, level, tuning);
        v->tone.blend *= 1.0f + 0.01f * (float)input->tone;
        goto envelope;
    }
    v->tone.body = 0;
    for (i = 0; i < nz; i++) {
        uint32_t d = note > zs[i].root ? note - zs[i].root : zs[i].root - note;
        if (d < best) { best = d; zi = i; }
    }
    ratio = ox_exp2(((float)note - (float)zs[zi].root) * 0.083333333f);
    v->d = zs[zi].d;
    v->len = zs[zi].len;
    v->loop_s = (float)zs[zi].loop_s;
    v->loop_e = (float)zs[zi].loop_e;
    v->pos = 0.0f;
    v->cached = 0xFFFFFFFFu;
    v->tail = zs[zi].decay ? 1.0f - 0.000001f * (float)zs[zi].decay : 0.0f;
    v->rate = (v->tail ? 0.5f : 0.25f) * ratio * tuning;
    if (organ) {                                /* organ: sustained, a short attack, a pipe-like release */
        v->gain = 0.30f + 0.75f * vel * vel;
        v->lpc = 0.45f + 0.55f * vel;
        v->env = 0.0f;
        v->att = 1.0f / (0.02f * (float)OX_FS);
        v->rel = 0.99985f;                      /* 0.15 s */
    } else {
        v->gain = 0.45f + 1.70f * vel * vel;
        v->lpc = 0.28f + 0.72f * vel;           /* soft keys are darker */
        if (snd == OX_SND_FELT) {
            v->lpc = 0.055f + 0.09f * vel;
            v->gain *= 0.82f;
        } else if (snd == OX_SND_BROKEN) {
            uint32_t pin = (note * 73u + 17u) % 31u;
            v->rate *= 0.979f + 0.0014f * (float)pin;
            v->gain *= pin < 6u ? 0.24f : 0.88f;
            v->lpc = pin & 1u ? 0.16f : 0.96f;
        }
        v->env = 1.0f;
        v->att = 1.0f;
        v->rel = 0.99955f;                      /* the damper: 0.3 s */
    }
    v->gain *= level;
    v->lp = 0.0f;
    /* Even a sparse custom bank must wrap with at most one subtraction. */
    if (v->loop_e && v->rate > v->loop_e - v->loop_s) v->rate = v->loop_e - v->loop_s;
    if (input->tone < 0) v->lpc *= 1.0f + 0.0097f * (float)input->tone;
    else v->lpc += (1.0f - v->lpc) * 0.01f * (float)input->tone;
envelope:
    if (input->attack) {
        float amount = (float)input->attack * 0.01f;
        v->env = 0.0f;
        v->att = 1.0f / (1.0f / v->att + amount * amount * (float)OX_FS);
    }
    if (input->release)
        v->rel = 1.0f - (1.0f - v->rel) * ox_exp2(-0.02f * (float)input->release);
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

#include "phrases.h"

static void ox_compose(ox_t *o)
{
    uint32_t L = o->N * o->dec, i, sc = (uint32_t)o->scale, root, n = 0, count;
    uint32_t snd = (uint32_t)o->voice, stream;
    o->ev_n = o->ev_next = 0;
    if (!o->autoplay) { o->mode = o->history_style = 0; return; }
    /* A score can be reprinted without repeating the wear, hiss or drift. */
    if (!o->score_seed || !o->lock) o->score_seed = ox_rand(o);
    stream = o->rng;
    o->rng = o->score_seed;
    if (sc < 1u || sc > 7u) sc = 1u + ox_below(o, 7u);
    root = 45u + ox_below(o, 8u);
    if (o->tonic) root = 43u + (o->tonic + 4u) % 12u;  /* selected key in G2..F#3 */
    if (o->style && (uint32_t)o->style == o->history_style && o->mode) {
        if (!o->tonic) root = o->root;
        if (!o->scale) sc = o->mode;
    }
    if (o->style == OX_CANON && o->leader && o->leader->ev_n && !o->lock) {
        root = o->leader->root;
        sc = o->leader->mode;
    }
    o->root = root;
    o->mode = sc;
    if (!ox_available(o, snd)) snd = o->nz ? OX_SND_PIANO : OX_SND_TINES;
    if (o->style) {
        if (o->style == OX_RECALL || o->style == OX_DIALOGUE) ox_answer(o, L, snd);
        else ox_phrase(o, L, snd);
        ox_leave_space(o);
        o->rng = stream;
        return;
    }
    o->history_style = 0;
    if (snd == OX_SND_BOTH || snd == OX_SND_PAD) {
        o->ev[n].start = L / 24u;
        o->ev[n].hold = L * 8u / 10u - L / 24u;
        o->ev[n].note = (uint8_t)root;
        o->ev[n].gain = 0.50f;
        o->ev[n].att = 1.0f / (1.6f * (float)OX_FS);
        o->ev[n].sound = OX_SND_PAD;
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
            o->ev[n].sound = OX_SND_PAD;
            n++;
        }
    } else if (snd == OX_SND_ORGAN || (snd >= OX_SND_STRINGS && snd <= OX_SND_CELLO)) {
        /* Sustained ranks enter separately over a low pedal tone. */
        static const uint8_t stack[] = {0, 4, 7, 9, 8, 12};
        count = 4u + ox_below(o, 3u);
        for (i = 0; i < count; i++) {
            ox_ev_t *e = &o->ev[n++];
            e->start = L / 24u + i * (L / 10u) + ox_below(o, L / 28u);
            e->hold = L * 87u / 100u - e->start - ox_below(o, L / 12u);
            e->note = (uint8_t)ox_degree(sc, snd == OX_SND_ORGAN ? root - 12u : root, stack[i]);
            e->vel = (uint8_t)(61u + ox_below(o, 30u));
            e->sound = (uint8_t)snd;
        }
    } else if (snd == OX_SND_HARP || snd == OX_SND_BOX) {
        /* Two broken chords with a missing step in the reply. */
        static const uint8_t run[] = {0, 4, 7, 9, 11, 7, 4};
        uint32_t shift = ox_below(o, 3u), rest = 8u + ox_below(o, 5u);
        for (i = 0; i < 14u; i++) {
            uint32_t degree = run[i % 7u] + (i >= 7u ? shift : 0u);
            if (i == rest) continue;
            ox_ev_t *e = &o->ev[n++];
            e->start = L / 24u + (i + i / 7u) * (L / 19u) + ox_below(o, L / 90u);
            e->hold = L * 94u / 100u - e->start;
            e->note = (uint8_t)ox_degree(sc, snd == OX_SND_BOX ? root + 12u : root, degree);
            e->vel = (uint8_t)(72u + ox_below(o, 32u) - (i >= 7u ? 9u : 0u));
            e->sound = (uint8_t)snd;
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
            e->sound = (uint8_t)(snd == OX_SND_BOTH ? OX_SND_PIANO : snd);
            if (!j || ox_below(o, 5u) == 0u) {
                ox_ev_t *bass = &o->ev[n++];
                bass->start = e->start + ox_below(o, OX_FS / 22u);
                bass->note = (uint8_t)(j ? e->note - 12u : root);
                bass->vel = (uint8_t)(vel - 21u);
                bass->hold = end - bass->start;
                bass->sound = e->sound;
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
    ox_leave_space(o);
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
    ox_make_waves();
    o->rng = seed ? seed : 0x2545F491u;
    o->life = 10; o->loop10 = 70; o->wear = 50; o->grit = 12; o->space = 58; o->scale = 0;
    o->echo = 100;
    o->echo_mix = 1.0f;
    o->volume = 100;
    o->speed_ratio = o->balance = 1.0f;
    o->density = 50; o->mutation = 25; o->tension = 20;
    o->pan = 0;
    o->gain_l = o->gain_r = o->monitor_l = o->monitor_r = 1.0f;
    o->voice = OX_SND_PIANO;
    o->freeze = 0; o->seq_queued = 0; o->autoplay = 1; o->rec_on = 1; o->motor = 1; o->pedal = 0;
    ox_length(o);
    o->stock = o->pattern = o->curve = o->imported = 0;
    o->scar_seed = o->rng;
    o->w = 0; o->tph = 0.0f; o->pass = 0;
    o->state = OX_CAPTURE;
    o->auto_due = 0;
    o->age = 0;
    o->spd = o->player_gain = 1.0f;
    o->life_frames = (uint32_t)o->life * 60u * OX_FS;
    for (i = 0; i < 4; i++) o->wow_ph[i] = ox_urand(o);
    for (i = 0; i < 4; i++) o->rv_ph[i] = ox_urand(o);
    ox_reverb_set(o);
}

/* The loader owns this deck until the last byte arrives. The other
 * deck and the shared reverb keep playing throughout the transfer. */
static void ox_import(ox_t *o, uint32_t samples, uint32_t dec)
{
    uint32_t i;
    for (i = 0; i < OX_NV; i++) o->v[i].stage = 0;
    for (i = 0; i < OX_NPV; i++) o->pv[i].stage = 0;
    for (i = 0; i < OX_KEYS; i++) o->pulse[i] = 0;
    for (i = 0; i < sizeof o->strikes / sizeof o->strikes[0]; i++) o->strikes[i] = 0;
    o->quant_error = 0.0f;
    for (i = 0; i < 3u; i++) { o->head_lp[i] = 0.0f; o->read_pos[i] = 0; }
    o->mode = o->ev_n = o->ev_next = o->key_lights = 0;
    o->old_length = o->history_style = o->grain_clock = 0;
    o->current.count = o->inspiration.count = o->refrain.count = 0;
    o->past_n = o->past_next = o->live_phrase = 0;
    o->mood_lp[0] = o->mood_lp[1] = 0.0f;
    o->grain_mix = o->erase_mix = 0.0f;
    o->erase = 0;
    o->fragment = 0;
    o->fragment_pos = o->fragment_mix = 0.0f;
    o->autoplay = o->rec_on = o->frozen_rec = o->freeze = o->reverse = 0;
    o->seq_queued = o->auto_due = o->age = o->w = o->dec_n = 0;
    o->drop_pos = o->drop_len = 0;
    o->scar_seed = o->rng;
    o->f = o->follow = o->lp1 = o->tph = o->dec_acc = o->live_peak = 0.0f;
    o->input_peak = o->playback_peak = o->colour_lp[0] = o->colour_lp[1] = o->dust = 0.0f;
    o->reverse_mix = o->echo_mix = 0.0f;
    o->echo = 0;
    o->motor = 1;
    o->spd = o->player_gain = 1.0f;
    o->recorded = o->imported = o->pass = samples ? 1u : 0u;
    o->state = samples ? OX_PLAY : OX_CAPTURE;
    if (samples) { o->N = samples; o->dec = dec; }
    else ox_length(o);
}

/* The same fraction of a lifetime should shed roughly the same amount of oxide
 * for a three-second loop as for an eight-second loop. Scale the loss and the
 * odds of a new scar by the fraction traversed in one pass. */
static void ox_wear_set(ox_t *o, float f, float wk)
{
    const ox_stock_t *s = &OX_STOCK[o->stock];
    uint32_t pattern = o->pattern;
    float step = ((float)(o->N * o->dec) / (float)o->life_frames) * wk;
    float damage = f * f;
    /* Each curve integrates to 1/3 over LIFE. Move the damage in time
     * without turning the timing control into another WEAR knob. */
    if (o->curve == OX_STEADY) damage = 1.0f / 3.0f;
    if (o->curve == OX_EARLY) damage = (1.0f - f) * (1.0f - f);
    if (o->curve == OX_LATE) damage *= damage * damage * (7.0f / 3.0f);
    if (pattern != o->last_pattern) {
        o->drop_pos = o->drop_len = 0;
        o->last_pattern = pattern;
    }
    float bed = pattern >= OX_BLOOM ? 0.32f : 1.0f;
    float clicks = pattern == OX_MIST ? 0.0f : pattern == OX_SHRED ? 1.4f : bed;
    o->wear_a = 1.0f / (1.0f + step * (2.0f + 28.0f * damage) * s->dull * bed);
    o->wear_g = ox_exp2(-step * (0.6f + 10.0f * damage) * s->loss * bed);
    o->drop_chance = (uint32_t)(step * (0.0002f + 0.019f * damage) * s->flake * 4294967296.0f);
    o->click_chance = (uint32_t)(step * (0.0001f + 0.004f * damage) * s->crackle * clicks * 4294967296.0f);
    o->scar_scale = (pattern == OX_SPLICE ? 1.0f : pattern == OX_BLOOM ? 8.0f : 32.0f) / (float)o->N;
    o->scar_width = 0.035f + 0.46f * f;
    o->scar_depth = step * s->flake * (3.0f + 55.0f * damage);
}

/* A splice peels away from the join. Bloom erodes the same eight weak
 * spots on each lap. Shred cuts short, uneven teeth on a rhythmic grid.
 * Position, not RNG timing, anchors the holes even across stop/freeze. */
static float ox_scar(const ox_t *o, uint32_t w)
{
    float pos = (float)w * o->scar_scale;
    uint32_t cell = (uint32_t)pos;
    float x = pos - (float)cell, width = o->scar_width, distance;
    if (o->pattern == OX_SPLICE) distance = x < 0.5f ? x : 1.0f - x;
    else {
        uint32_t h = (o->scar_seed ^ (cell * 2654435769u)) * 2246822519u;
        float u = (float)(h >> 24) * (1.0f / 256.0f);
        width *= 0.25f + 0.75f * u;
        if (o->pattern == OX_BLOOM) {
            distance = ox_absf(x - (0.35f + (float)(h & 255u) * (0.30f / 256.0f)));
            width *= 0.7f;
        } else distance = ox_absf(x - 0.5f);
    }
    if (distance >= width) return 1.0f;
    float cut = o->scar_depth * (1.0f - distance / width);
    if (o->pattern == OX_SHRED) cut *= 5.0f;
    return cut >= 1.0f ? 0.0f : 1.0f - cut;
}

static inline float ox_tape_read(const ox_t *o, uint32_t i)
{
    if (o->state == OX_CAPTURE && i >= o->w) return 0.0f;
    return ox_pcm[o->tape[i]];
}

static void ox_write(ox_t *o, uint32_t w, float in)
{
    float y = 0.0f;
    if (o->protected_tape) return;
    if (o->state == OX_CAPTURE && w < o->old_length && o->ghost) {
        y = 0.0075f * (float)o->ghost * ox_pcm[o->tape[w]];
        if (y != 0.0f) o->recorded = 1;
    }
    if (o->state == OX_PLAY && o->freeze && in == 0.0f) {
        o->lp1 = ox_pcm[o->tape[w]];
        o->quant_error = 0.0f;
        return;
    }
    if (o->state == OX_PLAY && o->recorded) {
        float x = ox_pcm[o->tape[w]];
        if (o->freeze) {
            y = o->lp1 = x;
        } else {
            o->lp1 += o->wear_a * (x - o->lp1);
            y = o->lp1 * o->wear_g;
            if (o->pattern >= OX_BLOOM) {
                y *= ox_scar(o, w);
            } else if (o->drop_pos < o->drop_len) {
                float u = (float)o->drop_pos++ * o->drop_inv;
                float tri = u < 0.5f ? 2.0f * u : 2.0f - 2.0f * u;
                y *= 1.0f - o->drop_depth * tri;
            } else if (o->pattern == OX_SCATTER && ox_rand(o) < o->drop_chance) {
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
    /* Feed rounding error forward so slow loss isn't rounded away on
     * every revolution. Never carry it through silence or a frozen pass. */
    if (in != 0.0f) {
        y += ox_sat(in);
        o->recorded = 1;
    }
    if (!o->freeze) {
        if (o->bleed && o->receive) {
            /* A bounded, lossy exchange rather than additive runaway feedback. */
            float amount = 0.0025f * (float)o->bleed;
            y += amount * (o->receive[o->send_pos ^ 256u] - y);
            if (ox_absf(y) > 0.0001f) o->recorded = 1;
        }
        if (o->erase || o->erase_mix > 0.0f) {
            o->erase_mix += 0.025f * ((float)o->erase - o->erase_mix);
            if (o->erase_mix < 0.0001f) o->erase_mix = 0.0f;
            y *= 1.0f - 0.94f * o->erase_mix;
        }
    }
    if (y != 0.0f) y += o->quant_error;
    if (y > 1.0f) y = 1.0f;
    if (y < -1.0f) y = -1.0f;
    uint8_t q = ox_pack(y);
    o->tape[w] = q;
    o->quant_error = y - ox_pcm[q];
}

/* A pending conductor change waits for BOTH transports. A manual SEQ
 * retains its usual single-deck behaviour, including on frozen loops. */
static inline uint32_t ox_replacing(const ox_t *o)
{
    if (!o->seq_queued && !o->auto_due) return 0;
    if (o->autoplay < OX_ONCE) return 1;
    return o->motor && !o->freeze && (!o->partner || (o->partner->motor && !o->partner->freeze));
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
    if (o->state == OX_CAPTURE && o->autoplay >= OX_ONCE) o->autoplay = OX_MANUAL;
    o->state = OX_PLAY;
    if (!o->protected_tape && ox_replacing(o)) {
        uint32_t k;
        if (o->autoplay == OX_SEED) o->refrain.count = 0;
        if (o->current.count) {
            o->past[o->past_next] = o->current;
            o->past_next = (o->past_next + 1u) & 3u;
            if (o->past_n < 4u) o->past_n++;
            o->current.count = 0;
        }
        o->live_phrase = 0;
        o->old_length = o->recorded ? o->N : 0u;
        o->grain_clock = 0;
        o->grain_mix = 0.0f;
        o->fragment_pos = o->fragment_mix = 0.0f;
        o->seq_queued = o->auto_due = o->pass = o->age = o->recorded = 0;
        o->state = OX_CAPTURE;
        o->strikes[0] = 0;
        ox_length(o);
        o->imported = 0;
        o->scar_seed = o->rng;
        o->f = o->lp1 = o->quant_error = 0.0f;
        o->drop_pos = o->drop_len = 0;
        for (k = 0; k < OX_NV; k++) if (!o->v[k].live) o->v[k].stage = 0;
        for (k = 0; k < OX_NPV; k++) if (!o->pv[k].live) o->pv[k].stage = 0;
        ox_compose(o);
    }
}

/* Four wow/flutter curves and four modulated delays. Ramp to the next
 * point over 32 frames to keep slow LFOs cheap and the read heads smooth. */
static void ox_modulate(ox_t *o, uint32_t first)
{
    static const float hz[8] = {0.37f, 0.61f, 6.3f, 0.83f, 0.11f, 0.17f, 0.23f, 0.29f};
    uint32_t j;
    for (j = first; j < first + 4u; j++) {
        float *phase = j < 4u ? &o->wow_ph[j] : &o->rv_ph[j - 4u];
        *phase += hz[j] * (32.0f / 44100.0f);
        if (*phase >= 1.0f) *phase -= 1.0f;
        o->mod_step[j] = (ox_sin(*phase) - o->mod[j]) * (1.0f / 32.0f);
    }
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
    if (h < 3u) o->read_pos[h] = a;
    x = ox_tape_read(o, a);
    return x + (pos - (float)a) * (ox_tape_read(o, b) - x);
}

/* Two 186 ms grains with complementary triangular windows. Reuse tape RAM,
 * not a second delay line. At each zero crossing choose a new fragment. */
static float ox_grains(ox_t *o, float wpos)
{
    uint32_t t = o->grain_clock;
    for (uint32_t j = 0; j < 2; j++) {
        if (!((t + j * 4096u) & 8191u) || !t) {
            float start = wpos + (float)o->N * ox_urand(o);
            if (start >= (float)o->N) start -= (float)o->N;
            o->grain_pos[j] = start;
            float step = ox_rand(o) & 1u ? 0.5f : 1.0f;
            o->grain_step[j] = (ox_rand(o) & 1u ? step : -step) / (float)o->dec;
        }
        o->grain_pos[j] += o->grain_step[j] * o->speed_ratio;
        if (o->grain_pos[j] < 0.0f) o->grain_pos[j] += (float)o->N;
        if (o->grain_pos[j] >= (float)o->N) o->grain_pos[j] -= (float)o->N;
    }
    float a = ox_head(o, o->grain_pos[0], 3), b = ox_head(o, o->grain_pos[1], 3);
    float w = ox_absf((float)(t & 8191u) / 4096.0f - 1.0f);
    o->grain_clock++;
    return a + w * (b - a);
}

static uint32_t ox_span(const ox_t *o)
{
    uint32_t span = (uint32_t)o->fragment * OX_FS / (8u * o->dec);
    return span > o->N ? o->N : span;
}

/* Listen through a short, movable window. The physical reels keep turning
 * underneath it, so releasing the splice rejoins the other tape in time. */
static float ox_fragment(ox_t *o, float span, float start)
{
    float p = o->fragment_pos;
    if (p >= span) p = 0.0f;
    float edge = p < span - p ? p : span - p;
    float pos = start + (o->reverse ? span - p : p);
    float sample = ox_head(o, pos, 3);
    o->fragment_pos = p + o->spd * o->speed_ratio / (float)o->dec;
    return edge < 32.0f ? sample * edge / 32.0f : sample;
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

static void ox_hq_mix(ox_pv_t *v, float *mix, uint32_t n, float delta)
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
            if (v->env < 1.0f && v->stage == 1) {
                v->env += v->att;
                if (v->env > 1.0f) v->env = 1.0f;
            }
            v->trim += delta;
            mix[i++] += lp * gain * v->env * v->trim;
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
        uint32_t start = (o->ev[o->ev_next].start + o->dec - 1u) / o->dec;
        if (start > o->w && start - o->w < until) until = start - o->w;
    }
    until = until * o->dec - (uint32_t)(o->tph * (float)o->dec);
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
        /* Follow the sounding instrument, never the current encoder selection.
         * Ramp level changes across this batch, independent of the decay. */
        float target = (float)(100 - ox_inputs[v->sound].cut) * 0.01f;
        float delta = (target - v->trim) / (float)n;
        if (v->tone.body) { ox_tone_mix(v, mix, n, delta); v->trim = target; continue; }
        if (v->tail) { ox_hq_mix(v, mix, n, delta); v->trim = target; continue; }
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
                v->trim += delta;
                mix[i] += lp * v->gain * v->trim;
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
                if (v->env < 1.0f && v->stage == 1) { v->env += v->att; if (v->env > 1.0f) v->env = 1.0f; }
                v->trim += delta;
                s = lp * v->gain * v->env * v->trim;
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
        v->trim = target;
    }
    return n;
}

/* The wet path gets three all-pass diffusers per side ahead of the
 * feedback network. Different, short prime delays smear discrete echoes
 * without blurring the dry hammer attack. */
static inline float ox_diffuse(ox_t *o, uint32_t j, uint32_t start, uint32_t len, float x)
{
    uint32_t i = o->diffuser_idx[j];
    float y = room.diffuser[start + i] - 0.64f * x;
    room.diffuser[start + i] = x + 0.64f * y;
    o->diffuser_idx[j] = ++i == len ? 0u : i;
    return y;
}

/* A second, playback-only head. Tap positions follow the original loop,
 * without moving the writer, changing LIFE or advancing the composer's RNG.
 * Fade through the untreated signal when changing personalities. */
static void ox_character(ox_t *o, float pos, float *l, float *r)
{
    uint32_t c = o->playing_character;
    float mix = o->character_mix;
    if (c != o->character) {
        if (mix > 0.0f) mix -= 1.0f / 1024.0f;
        if (!mix) {
            o->playing_character = o->character;
            o->colour_lp[0] = o->colour_lp[1] = o->dust = 0.0f;
        }
    } else if (mix < 1.0f) mix += 1.0f / 1024.0f;
    o->character_mix = mix;
    if (!mix) return;

    float a = *l, b = *r, lp = 1.0f;
    float n = (float)o->N, head = o->reverse ? -pos : pos;
    if (c == OX_BASINSKI) {
        float u = pos * (7.0f / n);
        float gap = ox_absf(u - (float)(uint32_t)u - 0.5f);
        float open = (gap - 0.024f - 0.32f * o->f) * 32.0f;
        if (open < 0.0f) open = 0.0f;
        if (open > 1.0f) open = 1.0f;
        a *= open; b *= open;
        lp = 0.24f - 0.19f * o->f;
    } else if (c == OX_HECKER) {
        float drive = 4.0f + 6.0f * o->f;
        a = ox_clip(drive * a) * 0.64f;
        b = ox_clip(drive * b) * 0.64f;
    } else if (c == OX_ENO || c == OX_CATHEDRAL) {
        float send = c == OX_ENO ? 0.32f : 0.65f;
        float x = ox_head(o, head + n * 0.177f + 7.0f * o->mod[0], 3);
        float y = ox_head(o, head + n * 0.624f + 9.0f * o->mod[3], 3);
        if (c == OX_CATHEDRAL) {
            x = 0.6f * x + 0.4f * ox_head(o, head + n * 0.787f, 3);
            y = 0.6f * y + 0.4f * ox_head(o, head + n * 0.342f, 3);
        }
        a += send * (x - a); b += send * (y - b);
        lp = c == OX_ENO ? 0.35f : 0.16f;
    } else if (c == OX_ARCHIVE) {
        /* Use the existing noise stream, independent of wear and note timing. */
        o->dust *= 0.84f;
        if ((o->rng & 8191u) < 3u) o->dust = (float)(int32_t)o->rng * 5.0e-11f;
        a += o->dust + 0.05f * o->noise_lp[0];
        b += o->dust + 0.05f * o->noise_lp[1];
        lp = 0.13f;
    } else {
        float wobble = c == OX_UNDERWATER ? 124.0f * o->mod[0] :
                       c == OX_VHS ? 45.0f * o->mod[1] + 8.0f * o->mod[2] :
                       8.0f * o->mod[0] + 2.8f * o->mod[2];
        float x = ox_head(o, head + 192.0f + wobble * (o->dec == OX_DEC ? 1.0f : 0.5f), 3);
        if (c == OX_WALKMAN) x = 0.76f * ox_sat(1.9f * x);
        if (c == OX_VHS && o->mod[3] > 0.9f) x *= 1.0f - 8.0f * (o->mod[3] - 0.9f);
        a = 0.15f * a + 0.85f * x;
        b = 0.15f * b + 0.85f * x;
        lp = c == OX_UNDERWATER ? 0.045f : c == OX_VHS ? 0.17f : 0.29f;
    }
    o->colour_lp[0] += lp * (a - o->colour_lp[0]);
    o->colour_lp[1] += lp * (b - o->colour_lp[1]);
    *l += mix * (o->colour_lp[0] - *l);
    *r += mix * (o->colour_lp[1] - *r);
}

/* Smooth the four playback controls on the modulation clock. All four
 * return to a true bypass; no new random draws or writes to the reel. */
static void ox_mood_set(ox_t *o)
{
    int32_t target[4] = {o->nostalgia, o->remoteness, o->fragility, o->loneliness};
    for (uint32_t j = 0; j < 4; j++) {
        float delta = 0.01f * (float)target[j] - o->mood[j];
        o->mood[j] += ox_absf(delta) < 0.0001f ? delta : 0.026f * delta;
    }
}

static void ox_mood(ox_t *o, float pos, float *l, float *r)
{
    float warm = o->mood[0], far = o->mood[1], fragile = o->mood[2], alone = o->mood[3];
    float a = *l, b = *r;
    if (warm) {
        float head = o->reverse ? -pos : pos;
        float echo = ox_head(o, head + 0.83f * (float)o->N + 23.0f * o->mod[0], 3);
        a += warm * 0.38f * (echo - a);
        b += warm * 0.38f * (echo - b);
    }
    float side = 0.42f * far * (a - b);
    float lp = (1.0f - 0.79f * warm) * (1.0f - 0.935f * far);
    o->mood_lp[0] += lp * (a - side - o->mood_lp[0]);
    o->mood_lp[1] += lp * (b + side - o->mood_lp[1]);
    float gain = 1.0f - 0.63f * far;
    if (fragile) {
        float dip = 3.8f * (o->mod[2] + 0.7f * o->drift + 0.25f * o->mod[1] - 0.8f);
        if (dip > 0.0f) gain *= 1.0f - fragile * (dip > 0.96f ? 0.96f : dip);
    }
    gain *= 1.0f - alone * (0.49f + 0.28f * o->mod[0] + 0.21f * o->mod[3]);
    *l = o->mood_lp[0] * gain;
    *r = o->mood_lp[1] * gain;
}

/* ------------------------------------------------------------------------------------------ render */
static void ox_deck(ox_t *o, uint32_t n, float gr)
{
    uint32_t i, k;
    float f, wk, wow_d, flut_d, offL, offR, tgt, peak = 0.0f;
    uint32_t mix_n = 0, mix_i = 0;
    float input_peak = 0.0f, playback_peak = 0.0f;
    float bus = o->mute ? 0.0f : o->balance, pan = (float)o->pan * 0.01f;
    float volume = (float)o->volume * 0.01f;
    float gl = bus * (pan > 0.0f ? 1.0f - pan : 1.0f);
    float gright = bus * (pan < 0.0f ? 1.0f + pan : 1.0f);

    float echo_target = 0.01f * (float)o->echo;
    float rate = ox_exp2(((float)o->pitch - 0.01f * (float)o->slip) / 12.0f);
    float grains = 0.01f * (float)o->dissolve;
    float span = (float)ox_span(o);
    if (span) o->last_span = span;
    float start = (float)o->N * ((float)o->offset * 0.01f);
    float slew = o->fade_time ? 0.0007f / (float)o->fade_time : 0.006f;
    uint32_t printing = o->protected_tape == 2u;
    uint32_t record = ox_recording(o);
    if (o->last_freeze != o->freeze) {
        o->last_freeze = o->freeze;
        o->dec_acc = 0.0f;
        o->dec_n = 0;
    }
    if (o->auto_due && (o->autoplay != OX_AUTO || o->freeze || o->age < (uint32_t)o->life * 60u * OX_FS)) o->auto_due = 0;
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
    const ox_stock_t *stock = &OX_STOCK[o->stock];
    float wobble = stock->wobble * (o->dec == OX_DEC ? 1.0f : 0.5f);
    wow_d = (1.5f + 22.0f * f * wk + 0.32f * (float)o->wow) * wobble;
    flut_d = (0.08f + 1.5f * f * wk + 0.026f * (float)o->flutter) * wobble;
    offL = (float)o->N * 0.043f;
    offR = (float)o->N * 0.397f;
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
            while (o->ev_next < o->ev_n && o->w * o->dec >= o->ev[o->ev_next].start) {
                ox_ev_t *e = &o->ev[o->ev_next++];
                if (!o->live_phrase) ox_remember(o, e->note, o->root, o->mode);
                if (e->sound != OX_SND_PAD) ox_pv_on(o, e->sound, e->note, (float)e->vel * (1.0f / 127.0f), OX_SCORE_KEY, e->hold, 1.0f);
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
            float input = (o->state == OX_CAPTURE ? gen : 0.0f) + (record ? live : 0.0f);
            if (ox_absf(input) > input_peak) input_peak = ox_absf(input);
            o->dec_acc += input;
            o->dec_n++;
        }
        if (!o->mod_n) {
            ox_modulate(o, 0);
            ox_mood_set(o);
            o->mod_n = 32u;
        }
        o->mod_n--;
        for (k = 0; k < 4u; k++) o->mod[k] += o->mod_step[k];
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
                /* Stay ahead of the writer even on the most warped stock. */
                float center = (o->stock == OX_CRINKLE ? 192.0f : 96.0f) + (left - offL);
                float mono = mix < 1.0f ? ox_head(o, center + wpos, 2) : 0.0f;
                if (mix > 0.0f) mono += mix * (ox_head(o, center - wpos, 2) - mono);
                o->head_lp[2] += 0.55f * (mono - o->head_lp[2]);
                float curve = 0.82f * e * (1.0f - e);
                mono = (1.0f - e + curve) * o->head_lp[2];
                hl = mono + (e + curve) * hl;
                hr = mono + (e + curve) * hr;
            }
        }
        if (o->print && o->state == OX_PLAY) {
            float pre = ox_head(o, o->reverse ? 0.927f * (float)o->N - wpos : wpos + 0.073f * (float)o->N, 3);
            hl += pre * (float)o->print * 0.002f;
            hr += pre * (float)o->print * 0.002f;
        }
        if ((grains || o->grain_mix) && o->state == OX_PLAY) {
            o->grain_mix += 0.001f * (grains - o->grain_mix);
            if (!grains && o->grain_mix < 0.0001f) o->grain_mix = 0.0f;
            float grain = ox_grains(o, wpos);
            hl += o->grain_mix * (grain - hl);
            hr += o->grain_mix * (grain - hr);
        }
        if ((o->character || o->character_mix) && o->state == OX_PLAY)
            ox_character(o, wpos, &hl, &hr);
        if ((span || o->fragment_mix) && o->state == OX_PLAY) {
            float section = ox_fragment(o, o->last_span, start);
            if (span && o->fragment_mix < 1.0f) o->fragment_mix += 1.0f / 512.0f;
            if (!span) o->fragment_mix -= 1.0f / 512.0f;
            hl += o->fragment_mix * (section - hl);
            hr += o->fragment_mix * (section - hr);
        }
        if (o->state == OX_PLAY && (o->mood[0] || o->mood[1] || o->mood[2] || o->mood[3]))
            ox_mood(o, wpos, &hl, &hr);
        /* Print in place: use the original sample immediately ahead of the
         * write head. Delayed taps here would read the just-printed mix. */
        if (printing || o->direct_mix) {
            if (printing && o->direct_mix < 1.0f) o->direct_mix += 1.0f / 2048.0f;
            if (!printing && o->direct_mix > 0.0f) o->direct_mix -= 1.0f / 2048.0f;
            float direct = ox_head(o, o->reverse ? -wpos : wpos, 3);
            hl += o->direct_mix * (direct - hl);
            hr += o->direct_mix * (direct - hr);
        }
        if (o->N - o->w <= 128u && ox_replacing(o)) {
            float fade = ((float)o->N - wpos) * (1.0f / 128.0f);
            hl *= fade; hr *= fade; gen *= fade;
        }
        /* Lay the first pass at concert pitch. Changing playback speed
         * affects the pitch and duration together, never monitor level. */
        if (o->state == OX_CAPTURE) o->speed_ratio = 1.0f;
        else if (o->speed_ratio != rate) {
            o->speed_ratio += (rate - o->speed_ratio) * 0.00045f;
            if (ox_absf(o->speed_ratio - rate) < 0.0001f) o->speed_ratio = rate;
        }
        if (printing) room.stamp[i] = OX_TAPE_MAX;
        o->tph += (o->dec == OX_DEC ? 0.25f : 0.125f) * o->spd * o->speed_ratio;
        if (o->tph >= 1.0f) {
            float inp = 0.0f;
            o->tph -= 1.0f;
            if (o->dec_n == OX_DEC) inp = o->dec_acc * 0.25f;
            else if (o->dec_n) inp = o->dec_acc / (float)o->dec_n;
            if (printing) room.stamp[i] = o->reverse && o->w ? o->N - o->w : o->w;
            if (o->state == OX_PLAY && !o->freeze && !o->protected_tape) {
                if (o->age < 60u * 60u * OX_FS) o->age += o->dec;
                if (o->age >= o->life_frames && o->autoplay == OX_AUTO && !o->auto_due) o->auto_due = 1;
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
        if (o->send) {
            float incoming = ox_absf(o->receive[o->send_pos ^ 256u]);
            o->duck_env += (incoming > o->duck_env ? 0.003f : 0.00008f) * (incoming - o->duck_env);
            o->send[o->send_pos] = ox_sat((0.5f * tapesum * volume + gen + live) * bus);
            o->send_pos = (o->send_pos + 1u) & 511u;
        }

        /* after the tape: the dry monitor of what is being played, the hiss of a worn machine */
        l = hl * 0.9f;
        r = hr * 0.9f;
        nz = ox_frand(o);
        o->noise_lp[0] += 0.35f * (nz - o->noise_lp[0]);
        o->noise_lp[1] += 0.35f * (ox_frand(o) - o->noise_lp[1]);
        o->follow += 0.002f * (ox_absf(tapesum) - o->follow);
        {
            float hiss = 0.0035f * (0.3f + 3.0f * f * wk) * o->spd * stock->hiss;
            l += hiss * o->noise_lp[0] + gr * (0.10f * o->follow * o->noise_lp[0]);
            r += hiss * o->noise_lp[1] + gr * (0.10f * o->follow * o->noise_lp[1]);
        }

        float duck = o->duck ? 1.0f / (1.0f + 0.1f * (float)o->duck * o->duck_env) : 1.0f;
        o->gain_l += slew * (gl * volume * duck - o->gain_l);
        o->gain_r += slew * (gright * volume * duck - o->gain_r);
        o->monitor_l += slew * (gl * duck - o->monitor_l);
        o->monitor_r += slew * (gright * duck - o->monitor_r);
        float monitor = gen * 0.45f + live * 0.8f;
        room.bus[i][0] += l * o->gain_l + monitor * o->monitor_l;
        room.bus[i][1] += r * o->gain_r + monitor * o->monitor_r;
        if (!(i & 3u)) {
            float a = ox_absf(hl * o->gain_l), b = ox_absf(hr * o->gain_r);
            if (a > playback_peak) playback_peak = a;
            if (b > playback_peak) playback_peak = b;
        }
    }
    o->live_peak = peak;
    o->input_peak = input_peak;
    o->playback_peak = playback_peak;
    ox_lights(o, n);
}

/* Two moving taps at opposite window phases pitch-shift just the wet send.
 * The shifter stays outside the feedback tank so ROOM HOLD remains lossless. */
static inline float ox_shift_tap(uint32_t phase)
{
    uint32_t at = (halo.write - 2u - (phase >> 1)) & 2047u;
    float a = octave_delay[at];
    return phase & 1u ? 0.5f * (a + octave_delay[(at - 1u) & 2047u]) : a;
}

static float ox_shift(float in, int32_t shift)
{
    octave_delay[halo.write & 2047u] = in;
    uint32_t t = halo.phase;
    float a = ox_shift_tap(t), b = ox_shift_tap(t ^ 1024u);
    float w = ox_absf((float)t / 1024.0f - 1.0f);
    halo.phase = (t + (shift > 0 ? 2046u : 1u)) & 2047u;
    return a + w * (b - a);
}

static float ox_strings(float in)
{
    float sum = 0.0f;
    for (uint32_t j = 0; j < 2; j++) {
        float delay = halo.spacing[j];
        uint32_t at = (halo.write - (uint32_t)delay) & 511u;
        float *s = halo.strings[j];
        float y = s[at] + (delay - (float)(uint32_t)delay) * (s[(at - 1u) & 511u] - s[at]);
        s[halo.write & 511u] = 0.96f * y + 0.04f * in;
        sum += y;
    }
    return sum;
}

static uint32_t ox_harmony(const ox_t *o);

static void ox_master(ox_t *o, int32_t *out, uint32_t n)
{
    static const uint16_t LEN[OX_NR] = {1103, 1367, 1693, 2081, 2477, 2909, 3253, 3691};
    static const uint16_t OFS[OX_NR] = {0, 1111, 2486, 4187, 6276, 8761, 11678, 14939};
    uint32_t i, k;
    float gr = (float)o->grit * 0.01f, gd = 1.0f + 7.0f * gr;
    float comp = 1.0f / (1.0f + 0.35f * (gd - 1.0f));
    float gm = gr * 2.0f;
    uint32_t hold_n = 1u + (uint32_t)(gr * 4.2f);
    if (gm > 1.0f) gm = 1.0f;
    if (o->room_setting != o->space || o->tail_setting != o->tail) ox_reverb_set(o);
    float wet = o->rv_wet, dry = o->rv_dry, damp = o->rv_damp, rvin = o->rv_in;
    float smear = 0.01f * (float)o->smear, far = 0.01f * (float)o->distance;
    dry *= (1.0f - smear) * (1.0f - 0.65f * far);
    wet += (1.85f - wet) * smear;
    float air = 0.035f + 0.965f * (1.0f - far) * (1.0f - far);
    int32_t shift = o->shift;
    float octave = ox_absf((float)shift) * 0.0075f;
    uint32_t root = 48u + ((ox_harmony(o) >> 6) & 15u);
    if (root != halo.pitch) {
        halo.pitch = root;
        halo.spacing[0] = 1.0f / ox_inc_of(root);
        halo.spacing[1] = 1.0f / ox_inc_of(root + 7u);
    }
    /* A lossless Householder scatter with fixed integer delays. Modulation,
     * interpolation and damping must all stop or the held chord fades. */
    uint32_t hold = o->hold_room;
    if (hold) { damp = 1.0f; rvin = 0.0f; }
    for (i = 0; i < n; i++) {
        float l = room.bus[i][0], r = room.bus[i][1];
        if (!o->room_mod_n) { ox_modulate(o, 4); o->room_mod_n = 32u; }
        o->room_mod_n--;
        for (k = 4; k < 8u; k++) o->mod[k] += o->mod_step[k];
        /* the Hecker stage: sample-rate crush, then a hard push */
        if (o->crush_n == 0u) {
            o->crush_hold[0] = l;
            o->crush_hold[1] = r;
        }
        if (++o->crush_n >= hold_n) o->crush_n = 0;
        if (hold_n > 1u) { l = o->crush_hold[0]; r = o->crush_hold[1]; }
        l = l * (1.0f - gm) + ox_clip(l * gd) * comp * gm;
        r = r * (1.0f - gm) + ox_clip(r * gd) * comp * gm;
        if (far) {
            o->far_lp[0] += air * (l - o->far_lp[0]);
            o->far_lp[1] += air * (r - o->far_lp[1]);
            l = o->far_lp[0]; r = o->far_lp[1];
        }
        if (o->resonance) {
            float ring = ox_strings(0.5f * (l + r)) * (float)o->resonance * 0.008f;
            l += ring; r += ring;
        } else {
            halo.strings[0][halo.write & 511u] = halo.strings[1][halo.write & 511u] = 0.0f;
        }

        /* the reverb: eight lines, a Householder mix, four drifting */
        {
            float d[OX_NR], sum = 0.0f, mid, side;
            float raised = shift ? ox_shift(0.5f * (l + r), shift) : 0.0f;
            if (!shift) octave_delay[halo.write & 2047u] = 0.0f;
            halo.write++;
            float sl = ox_diffuse(o, 0, 0, 113, l + octave * (raised - l));
            float sr = ox_diffuse(o, 3, 953, 149, r + octave * (raised - r));
            sl = ox_diffuse(o, 1, 113, 283, sl);
            sr = ox_diffuse(o, 4, 1102, 317, sr);
            sl = ox_diffuse(o, 2, 396, 557, sl) * rvin;
            sr = ox_diffuse(o, 5, 1419, 577, sr) * rvin;
            uint32_t j;
            for (j = 0; j < OX_NR; j++) {
                uint32_t len = LEN[j], idx = o->rv_idx[j];
                float v;
                if (j < 4u && !hold) {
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
                    v = room.rv_buf[OFS[j] + i0];
                    v += fr * (room.rv_buf[OFS[j] + i1] - v);
                } else {
                    int32_t p = (int32_t)idx - (int32_t)len;
                    if (p < 0) p += (int32_t)(len + 8u);
                    v = room.rv_buf[OFS[j] + (uint32_t)p];
                }
                o->rv_lp[j] += damp * (v - o->rv_lp[j]);
                d[j] = o->rv_lp[j];
                sum += d[j];
            }
            sum *= 0.25f;
            for (j = 0; j < OX_NR; j++) {
                float in_j = (j & 1u) ? sr : sl;
                float fb = (d[j] - sum) * (hold ? 1.0f : o->rv_g[j]);
                uint32_t idx = o->rv_idx[j];
                room.rv_buf[OFS[j] + idx] = in_j + fb;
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
}

static void ox_render(ox_t *o, int32_t *out, uint32_t n)
{
    while (n) {
        uint32_t size = n > 256u ? 256u : n;
        for (uint32_t i = 0; i < size; i++) room.bus[i][0] = room.bus[i][1] = 0.0f;
        ox_deck(o, size, (float)o->grit * 0.01f);
        ox_master(o, out, size);
        n -= size;
        out += size * 2u;
    }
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
    return (uint32_t)o->voice | (o->chord << 4) | (tonic << 6) | (mode << 10);
}

/* Snap down to the scale. An open chord moves the middle note up
 * an octave. Fold the whole shape at the MIDI ceiling. */
static uint32_t ox_chord_notes(uint32_t key, uint32_t harmony, uint32_t notes[4])
{
    uint32_t chord = (harmony >> 4) & 3u, tonic = (harmony >> 6) & 15u, mode = harmony >> 10;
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
    uint32_t i, snd = harmony & 15u, notes[4], n;
    if (vel > 127u) vel = 127u;
    if (key > 127u) return;
    if (!ox_available(o, snd)) snd = o->nz ? OX_SND_PIANO : OX_SND_TINES;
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
    if (o->motor && ox_recording(o) && !o->protected_tape) {
        /* A played line replaces the generated suggestion. Keep just the
         * fundamental of a chord, and start afresh on a later overdub lap. */
        if (!o->live_phrase || o->live_phrase != o->pass + 1u) o->current.count = 0;
        o->live_phrase = o->pass + 1u;
        ox_remember(o, notes[0], 43u + (((harmony >> 6) & 15u) + 5u) % 12u, harmony >> 10);
    }
    for (i = 0; i < n; i++) {
        float level = n == 1u ? 1.0f : (n == 4u ? 0.48f : 0.57f) * (i ? 0.87f : 1.0f);
        if (snd != OX_SND_PAD)
            ox_pv_on(o, snd, notes[i], (float)vel * (1.0f / 127.0f), key, 0, level);
        if (snd == OX_SND_BOTH || snd == OX_SND_PAD)
            ox_voice_on(o, notes[i], level * 0.0016f * (float)vel, 1.0f / (0.12f * (float)OX_FS), 0.99990f, 0, key);
    }
}

static void ox_note(ox_t *o, uint32_t key, uint32_t vel)
{
    ox_play_key(o, key, vel, ox_harmony(o));
}

#endif
