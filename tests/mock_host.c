/* SPDX-License-Identifier: GPL-3.0-only */
/* Runs oxide.c through its hb_module descriptor against a mock hb_host_t, as the dock would, with a scripted player,
 * and records every screen call to a log (tests/make_screen_video.py replays it into frames and a video).
 *   mock LOG.txt SECONDS [life_minutes]  */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "hb_module.h"
extern const hb_module_t hb_module;
const uint8_t *ox_test_bank, *ox_test_organ;
uint32_t ox_test_bank_len, ox_test_organ_len;

static FILE *lg;
static uint32_t fake_ms;
static uint32_t ticks_(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (uint32_t)((uint64_t)t.tv_sec * 24000000u + (uint64_t)t.tv_nsec * 24u / 1000u); }
static uint32_t ms_(void) { return fake_ms; }
static void log_(const char *s) { fprintf(stderr, "[log] %s\n", s); }
static void logu_(const char *s, uint32_t v) { fprintf(stderr, "[log] %s %x\n", s, v); }
static void fill_(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c) { fprintf(lg, "F %d %d %d %d %u\n", x, y, w, h, c); }
static void text_(int32_t x, int32_t y, int32_t w, uint32_t big, const char *s, uint16_t fg, uint32_t ce) { fprintf(lg, "T %d %d %d %u %u %u %s\n", x, y, w, big, fg, ce, s); }
static void cvb_(int32_t w, int32_t h, uint16_t bg) { fprintf(lg, "CB %d %d %u\n", w, h, bg); }
static void cvr_(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c) { fprintf(lg, "CR %d %d %d %d %u\n", x, y, w, h, c); }
static void cvl_(int32_t a, int32_t b, int32_t c, int32_t d, uint16_t e) { fprintf(lg, "CL %d %d %d %d %u\n", a, b, c, d, e); }
static void cvp_(int32_t x, int32_t y, uint16_t c) { fprintf(lg, "CP %d %d %u\n", x, y, c); }
static void cvt_(int32_t x, int32_t y, uint32_t big, const char *s, uint16_t fg) { fprintf(lg, "CT %d %d %u %u %s\n", x, y, big, fg, s); }
static void cvbl_(int32_t x, int32_t y) { fprintf(lg, "BL %d %d\n", x, y); }
static void led_(uint32_t id, uint32_t on) { (void)id; (void)on; }
static uint32_t rand_(void) { static uint32_t s = 12345; s = s * 1664525u + 1013904223u; return s >> 4; }
static int load_(void *p, uint32_t n) { (void)p; (void)n; return -1; }
static void save_(const void *p, uint32_t n) { (void)p; (void)n; }
static void msend_(uint32_t a, uint32_t b, uint32_t c) { (void)a; (void)b; (void)c; }
static uint32_t master_(void) { return 4096; }

typedef struct { double t; int kind; uint32_t a; int32_t b; const char *label; } step_t;   /* kind 0 ui event, 1 note on, 2 note off */
int main(int argc, char **argv)
{
    static hb_host_t h;
    static int32_t blk[512];
    uint32_t frames = 0, total, next_snap = 0;
    double secs = argc > 2 ? atof(argv[2]) : 60.0;
    int life = argc > 3 ? atoi(argv[3]) : 1;
    FILE *pf = fopen(getenv("PIANO") ? getenv("PIANO") : "out/piano.bin", "rb");
    FILE *of = fopen("out/organ.bin", "rb");
    size_t k = 0;
    static const step_t script[] = {
        {1.5, 1, 60, 100, "you play C"}, {2.4, 2, 60, 0, 0}, {2.6, 1, 64, 90, "you play E"}, {3.4, 2, 64, 0, 0}, {3.6, 1, 67, 110, "you play G"}, {4.6, 2, 67, 0, 0},
        {8.0, 0, HB_EV_BTN_DOWN | HB_BTN_REC, 0, "REC pressed: your playing is no longer recorded"}, {10.0, 0, HB_EV_BTN_DOWN | HB_BTN_REC, 0, "REC pressed again: recording on"},
        {13.0, 0, HB_EV_ENC | HB_ENC_KNOB2, 6, "KNOB2: more WEAR"}, {14.5, 0, HB_EV_ENC | HB_ENC_KNOB3, 4, "KNOB3: more DIRT"},
        {18.0, 0, HB_EV_BTN_DOWN | HB_BTN_PLAY, 0, "PLAY: the tape stops"}, {21.0, 0, HB_EV_BTN_DOWN | HB_BTN_PLAY, 0, "PLAY: the tape runs again"},
        {25.0, 0, HB_EV_BTN_DOWN | HB_BTN_ENV, 0, "ENV: sustain pedal down"}, {26.0, 1, 55, 100, "you play G (the pedal holds it)"}, {26.4, 2, 55, 0, 0}, {30.0, 0, HB_EV_BTN_DOWN | HB_BTN_ENV, 0, "ENV: pedal up"},
        {31.0, 0, HB_EV_BTN_DOWN | HB_BTN_LFO, 0, "LFO: freeze this stage of the loop"},
        {32.0, 0, HB_EV_BTN_DOWN | HB_BTN_SEL, 0, "SCL: triads"},
        {33.0, 1, 60, 110, "one key plays a triad"}, {33.8, 2, 60, 0, 0},
        {34.0, 0, HB_EV_ENC | HB_ENC_PRESETS, 3, "PRESETS: ORGAN"}, {37.0, 0, HB_EV_ENC | HB_ENC_PRESETS, -3, "PRESETS: back to the piano"},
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
    h.abi = HB_ABI; h.size = sizeof h;
    h.ms = ms_; h.ticks = ticks_; h.log = log_; h.log_u32 = logu_; h.fill = fill_; h.text = text_;
    h.cv_begin = cvb_; h.cv_rect = cvr_; h.cv_line = cvl_; h.cv_pixel = cvp_; h.cv_text = cvt_; h.cv_blit = cvbl_;
    h.led = led_; h.rand = rand_; h.load = load_; h.save = save_; h.midi_send = msend_; h.master = master_;
    if (hb_module.abi != HB_ABI) { fprintf(stderr, "bad abi\n"); return 1; }
    lg = fopen(argc > 1 ? argv[1] : "out/screen_log.txt", "w");
    if (!lg) return 1;
    if (hb_module.init(&h)) { fprintf(stderr, "init failed\n"); return 1; }
    hb_module.ui(HB_EV_ENC | HB_ENC_KNOB1, life - 10);   /* a short tape life, so the whole wearing fits the video */
    total = (uint32_t)(secs * 44100.0);
    hb_module.draw(1);
    while (frames < total) {
        double t = (double)frames / 44100.0;
        memset(blk, 0, sizeof blk);
        fake_ms = (uint32_t)((uint64_t)frames * 1000u / 44100u);
        while (k < sizeof script / sizeof script[0] && t >= script[k].t) {
            const step_t *s = &script[k++];
            if (s->label) fprintf(lg, "EVT %s\n", s->label);
            if (s->kind == 0) hb_module.ui(s->a, s->b);
            else if (s->kind == 1) hb_module.note(0, s->a, (uint32_t)s->b);
            else hb_module.note(0, s->a, 0);
        }
        hb_module.render(blk, 256);
        hb_module.draw(0);
        frames += 256;
        if (frames >= next_snap) { fprintf(lg, "SNAP %.3f\n", (double)frames / 44100.0); next_snap = frames + 3675u; }
    }
    hb_module.release();
    fclose(lg);
    free((void *)ox_test_bank); free((void *)ox_test_organ);
    return 0;
}
