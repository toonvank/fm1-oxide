/* SPDX-License-Identifier: GPL-3.0-only */
/* Host harness: runs oxide_dsp.h exactly as the FM-1 does (256-frame blocks), with scripted player actions, and
 * writes a WAV (and optionally a snapshot of the tape after every pass for the disintegration map).
 *   render OUT.wav SECONDS [life=10 wear=50 grit=12 space=58 tail=0 echo=100 scale=0 loop=70 seed=1 voice=0 auto=1
 *                           piano=out/piano.bin chord=0 tonic=0 snap=FILE.tape clip=FILE.oxt stock=0 pattern=0 curve=0
 *                           at=T:note:KEY:DUR[:VEL]  at=T:stop|go|rec0|rec1|pedal0|pedal1|new|auto0|auto1|freeze0|freeze1|reverse0|reverse1|lock0|lock1] */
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

static uint8_t *load_bank(const char *path, int organ)
{
    FILE *f;
    long size;
    uint8_t *data;
    if (!strcmp(path, "none")) return NULL;
    f = fopen(path, "rb");
    if (!f) { perror(path); exit(1); }
    if (fseek(f, 0, SEEK_END) || (size = ftell(f)) < 8 || size > 0x90000 || fseek(f, 0, SEEK_SET)) {
        fprintf(stderr, "bad size: %s\n", path);
        exit(1);
    }
    data = malloc((size_t)size);
    if (!data || fread(data, 1, (size_t)size, f) != (size_t)size ||
        !ox_set_bank(&OX, data, (uint32_t)size) || (organ ? !OX.nzo : !OX.nz)) {
        fprintf(stderr, "invalid bank: %s\n", path);
        exit(1);
    }
    fclose(f);
    return data;
}

static int load_clip(const char *path)
{
    FILE *f = fopen(path, "rb");
    uint8_t header[4], pcm[2];
    uint32_t n = 0;
    if (!f) { perror(path); return 0; }
    if (fread(header, 1, 4, f) != 4 || (memcmp(header, "OXT1", 4) && memcmp(header, "OXT2", 4))) goto bad;
    while (fread(pcm, 1, 2, f) == 2) {
        if (n == OX_TAPE_MAX) goto bad;
        OX.tape[n++] = ox_pack((float)ox_anchor(pcm) / 32768.0f);
    }
    if (ferror(f) || ftell(f) != 4 + 2 * (long)n || n < OX_FS / OX_DEC) goto bad;
    fclose(f);
    ox_import(&OX, n, header[3] == '1' ? OX_DEC : 2u * OX_DEC);
    return 1;
bad:
    fprintf(stderr, "invalid tape: %s\n", path);
    fclose(f);
    return 0;
}

int main(int argc, char **argv)
{
    uint32_t seed = 1, total, frames = 0, a, last_pass = 0;
    int32_t blk[512];
    const char *piano = getenv("PIANO"), *organ = "out/organ.bin", *snap = 0, *clip = 0;
    uint8_t *bank, *pipes;
    double seconds;
    if (!piano || !*piano) piano = "out/piano.bin";
    FILE *f, *sf = 0;
    if (argc < 3) { fprintf(stderr, "usage: render out.wav seconds [k=v ...]\n"); return 2; }
    for (a = 3; (int)a < argc; a++) {
        if (!strncmp(argv[a], "seed=", 5)) seed = (uint32_t)atoi(argv[a] + 5);
        if (!strncmp(argv[a], "piano=", 6)) piano = argv[a] + 6;
        if (!strncmp(argv[a], "organ=", 6)) organ = argv[a] + 6;
        if (!strncmp(argv[a], "snap=", 5)) snap = argv[a] + 5;
        if (!strncmp(argv[a], "clip=", 5)) clip = argv[a] + 5;
    }
    ox_init(&OX, seed);
    if (clip && !load_clip(clip)) return 2;
    bank = load_bank(piano, 0);
    pipes = load_bank(organ, 1);
    for (a = 3; (int)a < argc; a++) {
        const char *s = argv[a];
        double t, p1 = 0, p2 = 0, p3 = 100;
        char cmd[16];
        if (!strncmp(s, "life=", 5)) OX.life = atoi(s + 5);
        else if (!strncmp(s, "stock=", 6)) OX.stock = (uint32_t)atoi(s + 6);
        else if (!strncmp(s, "pattern=", 8)) OX.pattern = (uint32_t)atoi(s + 8);
        else if (!strncmp(s, "curve=", 6)) OX.curve = (uint32_t)atoi(s + 6);
        else if (!strncmp(s, "wear=", 5)) OX.wear = atoi(s + 5);
        else if (!strncmp(s, "grit=", 5)) OX.grit = atoi(s + 5);
        else if (!strncmp(s, "space=", 6)) OX.space = atoi(s + 6);
        else if (!strncmp(s, "echo=", 5)) OX.echo = atoi(s + 5);
        else if (!strncmp(s, "tail=", 5)) OX.tail = atoi(s + 5);
        else if (!strncmp(s, "scale=", 6)) OX.scale = atoi(s + 6);
        else if (!strncmp(s, "loop=", 5)) OX.loop10 = atoi(s + 5);
        else if (!strncmp(s, "voice=", 6)) OX.voice = atoi(s + 6);
        else if (!strncmp(s, "auto=", 5)) OX.autoplay = (uint32_t)atoi(s + 5);
        else if (!strncmp(s, "chord=", 6)) OX.chord = (uint32_t)atoi(s + 6);
        else if (!strncmp(s, "tonic=", 6)) OX.tonic = (uint32_t)atoi(s + 6);
        else if (!strncmp(s, "at=", 3)) {
            int n = sscanf(s + 3, "%lf:%15[a-z0-9]:%lf:%lf:%lf", &t, cmd, &p1, &p2, &p3);
            if (n >= 2) {
                if (!strcmp(cmd, "note") && n >= 4) {
                    if (!(p1 >= 0 && p1 <= 127 && p2 > 0 && p3 > 0 && p3 <= 127)) return 2;
                    add_act(t, "on", p1, p3, 0); add_act(t + p2, "off", p1, 0, 0); }
                else add_act(t, cmd, p1, p2, 0);
            }
        }
    }
    seconds = atof(argv[2]);
    if (!(seconds > 0 && seconds < 24000) || OX.loop10 < 30 || OX.loop10 > OX_LOOP_MAX ||
        OX.stock >= OX_STOCKS || OX.pattern >= OX_PATTERNS || OX.curve >= OX_CURVES ||
        OX.life < 1 || OX.life > 60 || OX.wear < 0 || OX.wear > 100 || OX.grit < 0 || OX.grit > 100 ||
        OX.echo < 0 || OX.echo > 100 || OX.space < 0 || OX.space > 100 || OX.tail < 0 || OX.tail > 40 || OX.chord > OX_OPEN || OX.tonic > 12u ||
        OX.voice < 0 || OX.voice >= OX_SOUNDS || OX.scale < 0 || OX.scale > 7 || OX.autoplay > 1u) {
        fprintf(stderr, "render: time or control out of range\n");
        return 2;
    }
    if (!clip) ox_length(&OX);
    OX.echo_mix = 0.01f * (float)OX.echo;
    ox_reverb_set(&OX);
    if (!clip) ox_compose(&OX);
    total = (uint32_t)(seconds * OX_FS);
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
            else if (!strcmp(x->cmd, "rec0")) ox_record(&OX, 0);
            else if (!strcmp(x->cmd, "rec1")) ox_record(&OX, 1);
            else if (!strcmp(x->cmd, "pedal0")) OX.pedal = 0;
            else if (!strcmp(x->cmd, "pedal1")) OX.pedal = 1;
            else if (!strcmp(x->cmd, "new")) ox_seq(&OX);
            else if (!strcmp(x->cmd, "auto0")) OX.autoplay = 0;
            else if (!strcmp(x->cmd, "auto1")) OX.autoplay = 1;
            else if (!strcmp(x->cmd, "reverse0")) OX.reverse = 0;
            else if (!strcmp(x->cmd, "reverse1")) OX.reverse = 1;
            else if (!strcmp(x->cmd, "freeze0")) ox_freeze(&OX, 0);
            else if (!strcmp(x->cmd, "lock0")) OX.lock = 0;
            else if (!strcmp(x->cmd, "freeze1")) ox_freeze(&OX, 1);
            else if (!strcmp(x->cmd, "lock1")) OX.lock = 1;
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
            for (uint32_t q = 0; q < OX.N; q++) fputc(ox_enc(ox_tape_read(&OX, q)), sf);
        }
        if (frames % (OX_FS * 30u) < 256u) {
            uint32_t z = 0, loud = 0, q;
            double sum = 0;
            for (q = 0; q < OX.N; q++) {
                float x = ox_tape_read(&OX, q);
                if (ox_absf(x) < 0.004f) z++;
                if (x > 0.12f || x < -0.12f) loud++;
                sum += (double)(x < 0 ? -x : x);
            }
            fprintf(stderr, "t=%4.0fs %s pass=%2u wear=%.2f  tape: silent %5.1f%%  >0.12 %5.2f%%  mean|x| %.4f\n",
                    (double)frames / OX_FS, OX.state ? "PLAY" : "CAPT", OX.pass, (double)OX.f,
                    100.0 * z / OX.N, 100.0 * loud / OX.N, sum / OX.N);
        }
    }
    free(bank); free(pipes);
    if (fclose(f)) return 1;
    if (sf && fclose(sf)) return 1;
    return 0;
}
