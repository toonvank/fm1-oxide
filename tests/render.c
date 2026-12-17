/* SPDX-License-Identifier: GPL-3.0-only */
/* Host harness: runs oxide_dsp.h exactly as the module does (256-frame blocks), with scripted player actions, and
 * writes a WAV (and optionally a snapshot of the tape after every pass for the disintegration map).
 *   render OUT.wav SECONDS [life=10 wear=50 grit=25 space=45 scale=0 loop=70 seed=1 voice=0 auto=1
 *                           piano=out/piano.bin snap=FILE.tape
 *                           at=T:note:KEY:DUR[:VEL]  at=T:stop|go|rec0|rec1|pedal0|pedal1|new|auto0|auto1|freeze0|freeze1] */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "oxide_dsp.h"

static ox_t OX;
typedef struct { double t; char cmd[12]; double a, b, c; int done; } act_t;
static act_t acts[256];
static int nacts;

static void put32(FILE *f, uint32_t v) { fputc(v & 255, f); fputc(v >> 8 & 255, f); fputc(v >> 16 & 255, f); fputc(v >> 24, f); }
static void put16(FILE *f, uint32_t v) { fputc(v & 255, f); fputc(v >> 8 & 255, f); }

static void add_act(double t, const char *cmd, double a, double b, double c)
{
    if (nacts < 256) { acts[nacts].t = t; strncpy(acts[nacts].cmd, cmd, 11); acts[nacts].a = a; acts[nacts].b = b; acts[nacts].c = c; acts[nacts].done = 0; nacts++; }
}

int main(int argc, char **argv)
{
    uint32_t seed = 1, total, frames = 0, a, last_pass = 0;
    int32_t blk[512];
    const char *piano = "out/piano.bin", *organ = "out/organ.bin", *snap = 0;
    uint8_t *bank = 0;
    long banklen = 0;
    FILE *f, *sf = 0;
    if (argc < 3) { fprintf(stderr, "usage: render out.wav seconds [k=v ...]\n"); return 2; }
    for (a = 3; (int)a < argc; a++) {
        if (!strncmp(argv[a], "seed=", 5)) seed = (uint32_t)atoi(argv[a] + 5);
        if (!strncmp(argv[a], "piano=", 6)) piano = argv[a] + 6;
        if (!strncmp(argv[a], "organ=", 6)) organ = argv[a] + 6;
        if (!strncmp(argv[a], "snap=", 5)) snap = argv[a] + 5;
    }
    if (strcmp(piano, "none")) {
        FILE *pf = fopen(piano, "rb");
        if (pf) { fseek(pf, 0, SEEK_END); banklen = ftell(pf); fseek(pf, 0, SEEK_SET); bank = malloc((size_t)banklen); if (fread(bank, 1, (size_t)banklen, pf) != (size_t)banklen) return 1; fclose(pf); }
    }
    memset(&OX, 0, sizeof OX);
    ox_init(&OX, seed);
    ox_set_bank(&OX, bank, (uint32_t)banklen);
    if (strcmp(organ, "none")) {
        FILE *of = fopen(organ, "rb");
        if (of) { long n; uint8_t *ob; fseek(of, 0, SEEK_END); n = ftell(of); fseek(of, 0, SEEK_SET); ob = malloc((size_t)n); if (fread(ob, 1, (size_t)n, of) == (size_t)n) ox_set_bank(&OX, ob, (uint32_t)n); fclose(of); }
    }
    for (a = 3; (int)a < argc; a++) {
        const char *s = argv[a];
        double t, p1 = 0, p2 = 0, p3 = 100;
        char cmd[16];
        if (!strncmp(s, "life=", 5)) OX.life = atoi(s + 5);
        else if (!strncmp(s, "wear=", 5)) OX.wear = atoi(s + 5);
        else if (!strncmp(s, "grit=", 5)) OX.grit = atoi(s + 5);
        else if (!strncmp(s, "space=", 6)) OX.space = atoi(s + 6);
        else if (!strncmp(s, "scale=", 6)) OX.scale = atoi(s + 6);
        else if (!strncmp(s, "loop=", 5)) OX.loop10 = atoi(s + 5);
        else if (!strncmp(s, "voice=", 6)) OX.voice = atoi(s + 6);
        else if (!strncmp(s, "auto=", 5)) OX.autoplay = (uint32_t)atoi(s + 5);
        else if (!strncmp(s, "at=", 3)) {
            int n = sscanf(s + 3, "%lf:%15[a-z0-9]:%lf:%lf:%lf", &t, cmd, &p1, &p2, &p3);
            if (n >= 2) {
                if (!strcmp(cmd, "note") && n >= 4) { add_act(t, "on", p1, p3, 0); add_act(t + p2, "off", p1, 0, 0); }
                else add_act(t, cmd, p1, p2, 0);
            }
        }
    }
    OX.N = (uint32_t)OX.loop10 * OX_FS / (10u * OX_DEC);
    ox_reverb_set(&OX);
    ox_compose(&OX);
    total = (uint32_t)(atof(argv[2]) * OX_FS);
    f = fopen(argv[1], "wb");
    if (!f) { perror(argv[1]); return 1; }
    if (snap) { sf = fopen(snap, "wb"); if (sf) { fwrite("OXTP", 1, 4, sf); } }
    fwrite("RIFF", 1, 4, f); put32(f, 36 + total * 4); fwrite("WAVEfmt ", 1, 8, f);
    put32(f, 16); put16(f, 1); put16(f, 2); put32(f, OX_FS); put32(f, OX_FS * 4); put16(f, 4); put16(f, 16);
    fwrite("data", 1, 4, f); put32(f, total * 4);
    while (frames < total) {
        uint32_t n = total - frames > 256u ? 256u : total - frames, i;
        double t = (double)frames / OX_FS;
        int k;
        memset(blk, 0, sizeof blk);
        for (k = 0; k < nacts; k++) {
            act_t *x = &acts[k];
            if (x->done || t < x->t) continue;
            x->done = 1;
            if (!strcmp(x->cmd, "on")) ox_note(&OX, (uint32_t)x->a, (uint32_t)x->b);
            else if (!strcmp(x->cmd, "off")) ox_note(&OX, (uint32_t)x->a, 0);
            else if (!strcmp(x->cmd, "stop")) OX.motor = 0;
            else if (!strcmp(x->cmd, "go")) OX.motor = 1;
            else if (!strcmp(x->cmd, "rec0")) OX.rec_on = 0;
            else if (!strcmp(x->cmd, "rec1")) OX.rec_on = 1;
            else if (!strcmp(x->cmd, "pedal0")) OX.pedal = 0;
            else if (!strcmp(x->cmd, "pedal1")) OX.pedal = 1;
            else if (!strcmp(x->cmd, "new")) OX.rebirth = 1;
            else if (!strcmp(x->cmd, "auto0")) OX.autoplay = 0;
            else if (!strcmp(x->cmd, "auto1")) OX.autoplay = 1;
            else if (!strcmp(x->cmd, "freeze0")) OX.freeze = 0;
            else if (!strcmp(x->cmd, "freeze1")) OX.freeze = 1;
        }
        ox_render(&OX, blk, n);
        for (i = 0; i < n * 2; i++) {
            int32_t v = blk[i];
            if (v > 32767) v = 32767;
            if (v < -32768) v = -32768;
            put16(f, (uint32_t)v & 0xFFFFu);
        }
        frames += n;
        if (sf && OX.pass != last_pass) {
            uint32_t hdr[4];
            last_pass = OX.pass;
            hdr[0] = OX.pass; hdr[1] = OX.N; hdr[2] = frames; hdr[3] = OX.state;
            fwrite(hdr, 4, 4, sf);
            fwrite(OX.tape, 1, OX.N, sf);
        }
        if (frames % (OX_FS * 30u) < 256u) {
            uint32_t z = 0, loud = 0, q;
            double sum = 0;
            for (q = 0; q < OX.N; q++) {
                float x = ox_dec[OX.tape[q]];
                if (!(OX.tape[q] & 0x7Fu)) z++;
                if (x > 0.12f || x < -0.12f) loud++;
                sum += (double)(x < 0 ? -x : x);
            }
            fprintf(stderr, "t=%4.0fs %s pass=%2u wear=%.2f  tape: silent %5.1f%%  >0.12 %5.2f%%  mean|x| %.4f\n",
                    (double)frames / OX_FS, OX.state ? "PLAY" : "CAPT", OX.pass, (double)OX.f,
                    100.0 * z / OX.N, 100.0 * loud / OX.N, sum / OX.N);
        }
    }
    fclose(f);
    if (sf) fclose(sf);
    return 0;
}
