/* SPDX-License-Identifier: GPL-3.0-only */
/* CPU estimate without an FM-1 or the emulator: times any hb_module's render() per 256-frame block on this computer,
 * in a worst case (notes held, knobs up), so two modules built the same way can be compared. A module measured on
 * the FM-1 (PROPHET: 53 % of a block at its worst, fm1-dock README) turns the ratio into a rough % for OXIDE.
 *   bench SECONDS NOTES [KNOB_CLICKS]    (tests/cpu_estimate.sh builds and runs it for both) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "hb_module.h"
extern const hb_module_t hb_module;
#ifdef BENCH_OXIDE
const uint8_t *ox_test_bank, *ox_test_organ;
uint32_t ox_test_bank_len, ox_test_organ_len;
#endif

static uint32_t fake_ms;
static uint32_t ticks_(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (uint32_t)((uint64_t)t.tv_sec * 24000000u + (uint64_t)t.tv_nsec * 24u / 1000u); }
static uint32_t ms_(void) { return fake_ms; }
static void log_(const char *s) { (void)s; }
static void logu_(const char *s, uint32_t v) { (void)s; (void)v; }
static void fill_(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c) { (void)x; (void)y; (void)w; (void)h; (void)c; }
static void text_(int32_t x, int32_t y, int32_t w, uint32_t big, const char *s, uint16_t fg, uint32_t ce) { (void)x; (void)y; (void)w; (void)big; (void)s; (void)fg; (void)ce; }
static void cvb_(int32_t w, int32_t h, uint16_t bg) { (void)w; (void)h; (void)bg; }
static void cvr_(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c) { (void)x; (void)y; (void)w; (void)h; (void)c; }
static void cvl_(int32_t a, int32_t b, int32_t c, int32_t d, uint16_t e) { (void)a; (void)b; (void)c; (void)d; (void)e; }
static void cvp_(int32_t x, int32_t y, uint16_t c) { (void)x; (void)y; (void)c; }
static void cvt_(int32_t x, int32_t y, uint32_t big, const char *s, uint16_t fg) { (void)x; (void)y; (void)big; (void)s; (void)fg; }
static void cvbl_(int32_t x, int32_t y) { (void)x; (void)y; }
static void led_(uint32_t id, uint32_t on) { (void)id; (void)on; }
static uint32_t rand_(void) { static uint32_t s = 12345; s = s * 1664525u + 1013904223u; return s >> 4; }
static int load_(void *p, uint32_t n) { (void)p; (void)n; return -1; }
static void save_(const void *p, uint32_t n) { (void)p; (void)n; }
static void msend_(uint32_t a, uint32_t b, uint32_t c) { (void)a; (void)b; (void)c; }
static uint32_t master_(void) { return 4096; }
static int32_t textw_(uint32_t big, const char *s) { return (int32_t)(strlen(s) * (big ? 12u : 8u)); }
static int bload_(void *p, uint32_t n) { (void)p; (void)n; return -1; }
static int bsave_(const void *p, uint32_t n) { (void)p; (void)n; return 0; }
static int bloadn_(uint32_t i, void *p, uint32_t n) { (void)i; (void)p; (void)n; return -1; }
static int bsaven_(uint32_t i, const void *p, uint32_t n) { (void)i; (void)p; (void)n; return 0; }
/* the second core: its job runs here, at once, on this one. The time of a block is then ALL the work, where on the
 * FM-1 a module that splits its voices over the two cores spends about half of it on core 0 */
static double c1_ns;
static double now_ns(void);
static int c1run_(void (*fn)(uint32_t), uint32_t arg) { double t0 = now_ns(); fn(arg); c1_ns += now_ns() - t0; return 1; }
static int c1wait_(void) { return 0; }
static void blit_(int32_t x, int32_t y, int32_t w, int32_t hh, const uint16_t *px) { (void)x; (void)y; (void)w; (void)hh; (void)px; }
static uint32_t sense_(void) { return 0; }

static double now_ns(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec * 1e9 + (double)t.tv_nsec; }
static int cmpd(const void *a, const void *b) { double x = *(const double *)a, y = *(const double *)b; return (x > y) - (x < y); }

int main(int argc, char **argv)
{
    static hb_host_t h;
    static int32_t blk[512];
    double secs = argc > 1 ? atof(argv[1]) : 30.0;
    int notes = argc > 2 ? atoi(argv[2]) : 8, clicks = argc > 3 ? atoi(argv[3]) : 0, i;
    uint32_t nb = (uint32_t)(secs * 44100.0 / 256.0), b, warm = 200u;
    double *t = malloc(sizeof(double) * nb), sum = 0.0, sq = 0.0;
    static const uint32_t chord[] = { 48, 55, 60, 64, 67, 71, 72, 76, 79, 83, 84, 88 };
#ifdef BENCH_OXIDE
    FILE *pf = fopen(getenv("PIANO") ? getenv("PIANO") : "out/piano.bin", "rb");
    if (pf) {
        long n; uint8_t *buf;
        fseek(pf, 0, SEEK_END); n = ftell(pf); fseek(pf, 0, SEEK_SET);
        buf = malloc((size_t)n);
        if (fread(buf, 1, (size_t)n, pf) == (size_t)n) { ox_test_bank = buf; ox_test_bank_len = (uint32_t)n; }
        fclose(pf);
    }
#endif
    h.abi = HB_ABI; h.size = sizeof h;
    h.ms = ms_; h.ticks = ticks_; h.log = log_; h.log_u32 = logu_; h.fill = fill_; h.text = text_;
    h.cv_begin = cvb_; h.cv_rect = cvr_; h.cv_line = cvl_; h.cv_pixel = cvp_; h.cv_text = cvt_; h.cv_blit = cvbl_;
    h.led = led_; h.rand = rand_; h.load = load_; h.save = save_; h.midi_send = msend_; h.master = master_;
    h.text_w = textw_; h.bank_load = bload_; h.bank_save = bsave_; h.bank_load_n = bloadn_; h.bank_save_n = bsaven_;
    h.c1_run = c1run_; h.c1_wait = c1wait_; h.blit = blit_; h.sense_keys = sense_;
    if (!t || hb_module.abi != HB_ABI || hb_module.init(&h)) { fprintf(stderr, "init failed\n"); return 1; }
    if (clicks)                                         /* knobs up: for OXIDE the wear, dirt and room stages */
        for (i = 0; i < 4; i++) hb_module.ui(HB_EV_ENC | (uint32_t)(HB_ENC_KNOB1 + i), i == 0 ? -clicks : clicks);
    if (getenv("BENCH_PLAY")) {                         /* a module that waits for PLAY (Niagara's drones) */
        hb_module.ui(HB_EV_BTN_DOWN | HB_BTN_PLAY, 0);
        hb_module.ui(HB_EV_BTN_UP | HB_BTN_PLAY, 0);
    }
    for (b = 0; b < nb; b++) {
        double t0;
        fake_ms = (uint32_t)((uint64_t)b * 256u * 1000u / 44100u);
        if (b % 344u == 10u)                            /* every 2 s: the chord again, all keys at once */
            for (i = 0; i < notes && i < 12; i++) hb_module.note(0, chord[i], 100);
        if (b % 344u == 300u)
            for (i = 0; i < notes && i < 12; i++) hb_module.note(0, chord[i], 0);
        memset(blk, 0, sizeof blk);
        t0 = now_ns();
        hb_module.render(blk, 256);
        t[b] = now_ns() - t0;
        if (b >= warm) for (i = 0; i < 512; i++) sq += (double)blk[i] * (double)blk[i];
        if (hb_module.draw && (b & 7u) == 0u) hb_module.draw(0);
    }
    {
        double all = 0.0;
        for (b = 0; b < nb; b++) all += t[b];
        for (b = warm; b < nb; b++) sum += t[b];
        qsort(t + warm, nb - warm, sizeof(double), cmpd);
        printf("%s: %u blocks, mean %.1f us, p99 %.1f us, max %.1f us per 256-frame block, core-1 jobs %.0f %%, level %.0f dBFS\n",
               hb_module.name, nb - warm, sum / (nb - warm) / 1000.0, t[warm + (nb - warm) * 99u / 100u] / 1000.0,
               t[nb - 1] / 1000.0, 100.0 * c1_ns / (all + 1e-9),
               10.0 * __builtin_log10(sq / ((double)(nb - warm) * 512.0) / (32768.0 * 32768.0) + 1e-20));
    }
    return 0;
}
