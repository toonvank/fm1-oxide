/* SPDX-License-Identifier: GPL-3.0-only */
/* OXIDE's two-layer instruments. Build a cycle per register at boot, so a
 * ten-note chord costs two interpolated reads per note, not a bank of sines.
 * The second layer can be a short strike or a second, slightly offset rank. */
#ifndef OXIDE_TONES_H
#define OXIDE_TONES_H

typedef struct {
    float attack, decay, release;                /* seconds; decay/release are time constants, 0 decay = hold */
    float ratio, offset_hz, fade;                /* colour pitch and extra decay */
    int8_t body[16], colour[16];                 /* signed harmonic weights */
} ox_patch_t;

static const ox_patch_t ox_patch[OX_SND_FELT - OX_SND_TINES] = {
    /* Electric piano: rounded pickup tone under a brief, hard tine. */
    {0.003f, 1.65f, 0.095f, 5.94f, 0.0f, 0.145f,
     {95, 29, -11, 6, 3}, {52, -13, 6}},
    /* Vibraphone: a close beating pair and a fourth harmonic. */
    {0.004f, 2.45f, 0.19f, 1.0f, 4.3f, 0.0f,
     {94, 2, 0, 22, 0, 0, 0, 3}, {29, 0, 0, 9}},
    /* Harp: pluck near the fifth node; upper partials fall away first. */
    {0.002f, 1.18f, 0.28f, 1.002f, 0.0f, 0.19f,
     {83, 47, 21, 8, 0, -4}, {0, 9, 17, 26, 0, -23, -25, -14, -5, 0, 7, 9, 5}},
    /* Music box: short steel tongue with an inharmonic tick. */
    {0.001f, 0.67f, 0.31f, 6.27f, 0.0f, 0.066f,
     {94, -4, 12, 0, 6}, {80, -28, 12}},
    /* Strings: two bows, slightly apart, with a bright bridge resonance. */
    {0.36f, 0.0f, 0.32f, 1.0046f, 0.0f, 0.0f,
     {60, -35, 29, 18, -13, 11, 9, -9, 7, 10, -8, 6, 5, -4, 3, 2},
     {45, 28, -22, 17, 11, -9, 7, 8, -8, 6, 5, -6, 4, 3, -2}},
    /* Choir: two vowel shapes, voiced per register below. */
    {0.62f, 0.0f, 0.41f, 0.997f, -0.18f, 0.0f,
     {62}, {44}},
    /* Reeds: hollow odd harmonics, two ranks with a slow beat. */
    {0.075f, 0.0f, 0.12f, 1.0015f, 0.72f, 0.0f,
     {74, 4, -43, 2, 23, 3, -12, 1, 8, 0, -5, 0, 3}, {32, 0, 22, 2, -15, 0, 8}},
    /* Rubbed glass: slowly emerging rim and a non-harmonic upper mode. */
    {0.94f, 0.0f, 0.49f, 2.706f, 0.0f, 0.0f,
     {85, 2, -3}, {29, 6, -2}},
    /* Cello: a dark bow an octave below the key, brighter bridge rank. */
    {0.21f, 0.0f, 0.33f, 2.003f, -0.22f, 0.0f,
     {69, 51, -38, 21, -19, 18, 9, -6, 8, 2, -4}, {24, -23, 12, 8, -5, 3}},
    /* Bowl: long bronze ring and an inharmonic rim strike. */
    {0.014f, 3.8f, 1.14f, 2.714f, 0.62f, 1.4f,
     {86, 2, 1, 0, 6}, {51, -12, 4}}
};

#define OX_CYCLE 128u
typedef float ox_registers[7][2][OX_CYCLE + 1u];
static ox_registers ox_waves[OX_SND_CELLO - OX_SND_TINES];
static ox_registers ox_extra[2] __attribute__((section(".pool")));

static float *ox_table(uint32_t patch, uint32_t band, uint32_t colour)
{
    uint32_t split = OX_SND_CELLO - OX_SND_TINES;
    return patch < split ? ox_waves[patch][band][colour] : ox_extra[patch - split][band][colour];
}

static float ox_formant(float hz, float centre, float width)
{
    float d = (hz - centre) / width;
    return 1.0f / (1.0f + d * d);
}

static void ox_make_waves(void)
{
    static const uint8_t top[] = {59, 71, 83, 95, 107, 119, 127};
    float sine[OX_CYCLE];
    uint32_t i, b, j, k, h;
    for (i = 0; i < OX_CYCLE; i++) sine[i] = ox_sin((float)i / (float)OX_CYCLE);
    for (j = 0; j < OX_SND_FELT - OX_SND_TINES; j++) {
        const ox_patch_t *p = &ox_patch[j];
        for (b = 0; b < 7; b++) for (k = 0; k < 2; k++) {
            float *wave = ox_table(j, b, k);
            float hz = ox_inc_of(top[b]) * (float)OX_FS;
            if (k) hz = hz * p->ratio + p->offset_hz;
            for (i = 0; i < OX_CYCLE; i++) wave[i] = 0.0f;
            for (h = 1; h <= 16 && hz * (float)h < 19000.0f; h++) {
                float weight = (float)(k ? p->colour : p->body)[h - 1u];
                if (j == OX_SND_CHOIR - OX_SND_TINES && h > 1u) {
                    float f = hz * 0.7071f * (float)h;
                    weight = (k ? 32.0f : 45.0f) * (ox_formant(f, k ? 440.0f : 710.0f, 110.0f)
                             + 0.62f * ox_formant(f, k ? 870.0f : 1190.0f, 140.0f)
                             + 0.23f * ox_formant(f, 2650.0f, 230.0f));
                }
                if (weight == 0.0f) continue;
                for (i = 0; i < OX_CYCLE; i++)
                    wave[i] += weight * (1.0f / 256.0f) * sine[(i * h) & (OX_CYCLE - 1u)];
            }
            wave[OX_CYCLE] = wave[0];
        }
    }
}

static float ox_fall(float seconds)
{
    return seconds > 0.0f ? 1.0f - 1.0f / (seconds * (float)OX_FS) : 1.0f;
}

static void ox_tone_on(ox_pv_t *v, uint32_t snd, uint32_t note, float vel, float level, float tuning)
{
    uint32_t j = snd - OX_SND_TINES, band = note < 60u ? 0u : (note - 48u) / 12u;
    const ox_patch_t *p = &ox_patch[j];
    ox_tone_t *t = &v->tone;
    float inc = ox_inc_of(note) * tuning;
    if (snd == OX_SND_CELLO) inc *= 0.5f;
    float inc2 = inc * p->ratio + p->offset_hz / (float)OX_FS;
    t->body = ox_table(j, band, 0);
    t->colour = ox_table(j, band, 1);
    t->phase = t->phase2 = 0;
    /* A colour above Nyquist has an empty table. Keep the integer
     * conversion in range even at MIDI note 127. */
    t->step = (uint32_t)(inc * 4294967296.0f);
    t->step2 = inc2 < 0.5f ? (uint32_t)(inc2 * 4294967296.0f) : 0u;
    t->blend = p->fade ? vel * vel : 0.65f + 0.35f * vel;
    t->fade = ox_fall(p->fade);
    t->decay = ox_fall(p->decay);
    v->gain = level * (0.18f + 0.80f * vel * vel);
    v->env = 0.0f;
    v->att = 1.0f / (p->attack * (float)OX_FS);
    v->rel = ox_fall(p->release);
}

static inline float ox_wave(const float *wave, uint32_t phase)
{
    uint32_t i = phase >> 25;
    float f = (float)(phase & 0x1FFFFFFu) * (1.0f / 33554432.0f);
    return wave[i] + f * (wave[i + 1u] - wave[i]);
}

static void ox_tone_mix(ox_pv_t *v, float *mix, uint32_t n, float delta)
{
    ox_tone_t *t = &v->tone;
    uint32_t i, a = t->phase, b = t->phase2;
    float gain = v->gain, env = v->env, blend = t->blend;
    for (i = 0; i < n; i++) {
        if (env < 1.0f && v->stage == 1) {
            env += v->att;
            if (env > 1.0f) env = 1.0f;
        }
        v->trim += delta;
        mix[i] += gain * env * v->trim * (ox_wave(t->body, a) + blend * ox_wave(t->colour, b));
        a += t->step;
        b += t->step2;
        blend *= t->fade;
        gain *= v->stage == 2 ? v->rel : t->decay;
        if (v->hold && --v->hold == 0u) v->stage = 2;
        if (gain < 0.0005f) { v->stage = 0; break; }
    }
    t->phase = a;
    t->phase2 = b;
    t->blend = blend < 0.00001f ? 0.0f : blend;
    v->env = env;
    v->gain = gain;
}

#endif
