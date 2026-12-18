/* SPDX-License-Identifier: GPL-3.0-only */
/* Wall time per audio block on this computer, for comparing OXIDE builds. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "oxide.h"

const uint8_t *ox_test_bank, *ox_test_organ;
uint32_t ox_test_bank_len, ox_test_organ_len;
static uint32_t fixed(void) { return 12345; }
static void report(const char *s) { fprintf(stderr, "%s\n", s); }
static int defaults(void *p, uint32_t n) { (void)p; (void)n; return -1; }

static double now_us(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1e6 + t.tv_nsec / 1e3;
}

static int compare(const void *a, const void *b)
{
    double x = *(const double *)a, y = *(const double *)b;
    return (x > y) - (x < y);
}

int main(int argc, char **argv)
{
    static const oxide_io_t io = {.ms = fixed, .rand = fixed, .log = report, .load = defaults};
    static const uint32_t chord[] = {48, 55, 60, 64, 67, 71, 72, 76};
    enum { WARM = 200, BLOCKS = 30 * 44100 / 256 };
    static double times[BLOCKS - WARM];
    static int32_t block[512];
    static uint8_t piano[1024 * 1024];
    double total = 0;
    if (argc != 4) return 1;
    FILE *f = fopen(argv[1], "rb");
    if (!f) { perror(argv[1]); return 1; }
    ox_test_bank = piano;
    ox_test_bank_len = (uint32_t)fread(piano, 1, sizeof piano, f);
    fclose(f);
    oxide_init(&io);
    if (atoi(argv[3]))
        for (int i = ENC_KNOB1; i <= ENC_KNOB4; i++) oxide_ui(OX_TURN | i, i == ENC_KNOB1 ? -100 : 100);
    for (int b = 0; b < BLOCKS; b++) {
        if (atoi(argv[2]) && (b % 344 == 10 || b % 344 == 300))
            for (size_t i = 0; i < sizeof chord / sizeof *chord; i++)
                oxide_note(chord[i], b % 344 == 10 ? 100 : 0);
        memset(block, 0, sizeof block);
        double start = now_us();
        oxide_render(block, 256);
        if (b >= WARM) total += times[b - WARM] = now_us() - start;
    }
    int n = BLOCKS - WARM;
    qsort(times, n, sizeof *times, compare);
    printf("mean %.1f us, p99 %.1f us, max %.1f us\n", total / n, times[n * 99 / 100], times[n - 1]);
    return 0;
}
