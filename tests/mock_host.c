/* SPDX-License-Identifier: GPL-3.0-only */
/* Runs oxide.c with simulated hardware and a scripted player,
 * and records every screen call to a log (tests/make_screen_video.py replays it into frames and a video).
 *   mock LOG.txt SECONDS [life_minutes]  */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "oxide.h"
const uint8_t *ox_test_bank, *ox_test_organ;
uint32_t ox_test_bank_len, ox_test_organ_len;

static FILE *lg;
static uint32_t fake_ms;
static uint32_t ms_(void) { return fake_ms; }
static void log_(const char *s) { fprintf(stderr, "[log] %s\n", s); }
static void fill_(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c) { fprintf(lg, "F %d %d %d %d %u\n", x, y, w, h, c); }
static void text_(int32_t x, int32_t y, int32_t w, uint32_t big, const char *s, uint16_t fg, uint32_t ce) { fprintf(lg, "T %d %d %d %u %u %u %s\n", x, y, w, big, fg, ce, s); }
static void cvb_(int32_t w, int32_t h, uint16_t bg) { fprintf(lg, "CB %d %d %u\n", w, h, bg); }
static void cvr_(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c) { fprintf(lg, "CR %d %d %d %d %u\n", x, y, w, h, c); }
static void cvl_(int32_t a, int32_t b, int32_t c, int32_t d, uint16_t e) { fprintf(lg, "CL %d %d %d %d %u\n", a, b, c, d, e); }
static void cvt_(int32_t x, int32_t y, uint32_t big, const char *s, uint16_t fg) { fprintf(lg, "CT %d %d %u %u %s\n", x, y, big, fg, s); }
static void cvbl_(int32_t x, int32_t y) { fprintf(lg, "BL %d %d\n", x, y); }
static void led_(uint32_t id, uint32_t on) { (void)id; (void)on; }
static uint32_t rand_(void) { static uint32_t s = 12345; s = s * 1664525u + 1013904223u; return s >> 4; }
static int load_(void *p, uint32_t n) { (void)p; (void)n; return -1; }
static void save_(const void *p, uint32_t n) { (void)p; (void)n; }

typedef struct { double t; int kind; uint32_t a; int32_t b; const char *label; } step_t;   /* kind 0 ui event, 1 note on, 2 note off */
int main(int argc, char **argv)
{
    static const oxide_io_t h = {
        .ms = ms_, .log = log_, .fill = fill_, .text = text_, .cv_begin = cvb_, .cv_rect = cvr_,
        .cv_line = cvl_, .cv_text = cvt_, .cv_blit = cvbl_, .led = led_, .rand = rand_, .load = load_, .save = save_
    };
    static int32_t blk[512];
    uint32_t frames = 0, total, next_snap = 0;
    double secs = argc > 2 ? atof(argv[2]) : 60.0;
    int life = argc > 3 ? atoi(argv[3]) : 1;
    FILE *pf = fopen(getenv("PIANO") ? getenv("PIANO") : "out/piano.bin", "rb");
    FILE *of = fopen("out/organ.bin", "rb");
    size_t k = 0;
    static const step_t script[] = {
        {1.5, 1, 60, 100, "you play C"}, {2.4, 2, 60, 0, 0}, {2.6, 1, 64, 90, "you play E"}, {3.4, 2, 64, 0, 0}, {3.6, 1, 67, 110, "you play G"}, {4.6, 2, 67, 0, 0},
        {8.0, 0, OX_BTN_DOWN | BTN_REC, 0, "REC pressed: your playing is no longer recorded"}, {10.0, 0, OX_BTN_DOWN | BTN_REC, 0, "REC pressed again: recording on"},
        {13.0, 0, OX_TURN | ENC_KNOB2, 6, "KNOB2: more WEAR"}, {14.5, 0, OX_TURN | ENC_KNOB3, 4, "KNOB3: more DIRT"},
        {18.0, 0, OX_BTN_DOWN | BTN_PLAY, 0, "PLAY: the tape stops"}, {21.0, 0, OX_BTN_DOWN | BTN_PLAY, 0, "PLAY: the tape runs again"},
        {25.0, 0, OX_BTN_DOWN | BTN_ENV, 0, "ENV: sustain pedal down"}, {26.0, 1, 55, 100, "you play G (the pedal holds it)"}, {26.4, 2, 55, 0, 0}, {30.0, 0, OX_BTN_DOWN | BTN_ENV, 0, "ENV: pedal up"},
        {31.0, 0, OX_BTN_DOWN | BTN_LFO, 0, "LFO: freeze this stage of the loop"},
        {32.0, 0, OX_BTN_DOWN | BTN_SEL, 0, "SCL: triads"},
        {33.0, 1, 60, 110, "one key plays a triad"}, {33.8, 2, 60, 0, 0},
        {34.0, 0, OX_TURN | ENC_PRESETS, 1, "PRESETS: ORGAN"}, {37.0, 0, OX_TURN | ENC_PRESETS, -1, "PRESETS: back to the piano"},
    };
    if (pf) {
        uint8_t *buf;
        long n;
        fseek(pf, 0, SEEK_END); n = ftell(pf); fseek(pf, 0, SEEK_SET);
        buf = malloc((size_t)n);
        if (fread(buf, 1, (size_t)n, pf) == (size_t)n) { ox_test_bank = buf; ox_test_bank_len = (uint32_t)n; }
        fclose(pf);
    }
    if (of) {
        uint8_t *buf; long n;
        fseek(of, 0, SEEK_END); n = ftell(of); fseek(of, 0, SEEK_SET);
        buf = malloc((size_t)n);
        if (fread(buf, 1, (size_t)n, of) == (size_t)n) { ox_test_organ = buf; ox_test_organ_len = (uint32_t)n; }
        fclose(of);
    }
    lg = fopen(argc > 1 ? argv[1] : "out/screen_log.txt", "w");
    if (!lg) return 1;
    oxide_init(&h);
    oxide_ui(OX_TURN | ENC_KNOB1, life - 10);   /* a short tape life, so the whole wearing fits the video */
    total = (uint32_t)(secs * 44100.0);
    oxide_draw(1);
    while (frames < total) {
        double t = (double)frames / 44100.0;
        memset(blk, 0, sizeof blk);
        fake_ms = (uint32_t)((uint64_t)frames * 1000u / 44100u);
        while (k < sizeof script / sizeof script[0] && t >= script[k].t) {
            const step_t *s = &script[k++];
            if (s->label) fprintf(lg, "EVT %s\n", s->label);
            if (s->kind == 0) oxide_ui(s->a, s->b);
            else if (s->kind == 1) oxide_note(s->a, (uint32_t)s->b);
            else oxide_note(s->a, 0);
        }
        oxide_render(blk, 256);
        oxide_draw(0);
        frames += 256;
        if (frames >= next_snap) { fprintf(lg, "SNAP %.3f\n", (double)frames / 44100.0); next_snap += 44100u / 25u; }
    }
    fclose(lg);
    free((void *)ox_test_bank); free((void *)ox_test_organ);
    return 0;
}
