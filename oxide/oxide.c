/* SPDX-License-Identifier: GPL-3.0-only */
/* OXIDE: a piano and a tape loop that wears out, as an fm1-dock module. The DSP is oxide_dsp.h.
 *
 *   PLAYS BY ITSELF   in AUTO a piano composes one pass of tape; the tape goes round and wears out; then a new tape.
 *   PLAY ALONG        what you play goes onto the tape (REC on); in MANUAL only what you play is recorded.
 *
 *   KNOB1 LIFE   KNOB2 WEAR   KNOB3 DIRT   KNOB4 ROOM     SELECT loop length    ALGORITHM scale    PRESETS piano / pad
 *   REC record on/off   PLAY tape start/stop   SEQ new tape   ARP auto play on/off   LFO freeze the wear
 *   ENV sustain pedal   SAVE keep the settings
 * The screen shows two reels that turn with the tape, the tape band with its holes going past the head, and the
 * whole tape drawn as a strip: the disintegration, as it is. */
#include "hb_module.h"
#include "oxide_dsp.h"

extern const hb_module_t hb_module;
static const hb_host_t *H;
static ox_t OX;

#define SET_MAGIC 0x4F584432u                   /* "OXD2" */
typedef struct { uint32_t magic; int32_t life, loop10, wear, grit, space, scale, voice; uint32_t autoplay, rec_on; } settings_t;

static volatile uint32_t cpu_peak;              /* the slowest block since the screen last looked, in timer ticks */

static const char *const SCALE_NAME[8] = {"AUTO", "DORIAN", "MINOR", "PHRYGIAN", "LYDIAN", "PENTA", "WHOLE", "MAJOR"};
static const char *const SOUND_NAME[4] = {"PIANO", "PIANO+PAD", "PAD", "ORGAN"};

static int32_t clampi(int32_t v, int32_t lo, int32_t hi) { return v < lo ? lo : v > hi ? hi : v; }

/* ------------------------------------------------------------------------------------------ the piano in flash */
#ifdef OX_HOST_TEST
extern const uint8_t *ox_test_bank, *ox_test_organ;
extern uint32_t ox_test_bank_len, ox_test_organ_len;
static void load_banks(ox_t *o)
{
    ox_set_bank(o, ox_test_bank, ox_test_bank_len);
    ox_set_bank(o, ox_test_organ, ox_test_organ_len);
}
#else
/* tools/make_piano.py's and tools/make_organ.py's packs sit in flash right after this module (the build's --pack, joined
 * by tools/join_packs.py, each on a 4 KiB page): look for their magics at the next pages */
static uint32_t bank_extent(const uint8_t *p, uint32_t stride)
{
    uint32_t n = ox_u32(p + 4), i, end = 0;
    if (n < 1u || n > OX_MAXZ) return 0;
    for (i = 0; i < n; i++) {
        uint32_t e = ox_u32(p + 8u + stride * i + 8u) + ox_u32(p + 8u + stride * i + 4u);
        if (e > end) end = e;
    }
    return end;
}
static void load_banks(ox_t *o)
{
    uint32_t a = ((uint32_t)(const void *)&hb_module + 0x1000u) & ~0xFFFu, step;
    for (step = 0; step < 140u; step++, a += 0x1000u) {
        const uint8_t *p = (const uint8_t *)a;
        uint32_t m = ox_u32(p);
        if (m == OX_PNO_MAGIC) ox_set_bank(o, p, bank_extent(p, 12u));
        else if (m == OX_SMP_MAGIC) ox_set_bank(o, p, bank_extent(p, 20u));
    }
}
#endif

/* ------------------------------------------------------------------------------------------ audio */
static void render(int32_t *out, uint32_t n)
{
    uint32_t t0 = H->ticks(), dt;
    ox_render(&OX, out, n);
    dt = H->ticks() - t0;
    if (dt > cpu_peak) cpu_peak = dt;
}

static void note(uint32_t ch, uint32_t key, uint32_t vel)
{
    (void)ch;
    ox_note(&OX, key, vel);
}

static void cc(uint32_t ch, uint32_t num, uint32_t val)
{
    uint32_t i;
    if (num == 64u) {                           /* a sustain pedal on a MIDI keyboard */
        OX.pedal = val >= 64u ? 1u : 0u;
        return;
    }
    if (num == 123u) {                          /* all notes off */
        for (i = 0; i < OX_NV; i++) if (OX.v[i].live) OX.v[i].gate = 0;
        for (i = 0; i < OX_NPV; i++) if (OX.pv[i].live && OX.pv[i].stage == 1) { OX.pv[i].held = 0; OX.pv[i].stage = 2; }
    }
    (void)ch;
}

/* ------------------------------------------------------------------------------------------ panel */
static char pop[20];
static uint32_t pop_until, pop_kind;            /* the big word that shows for a moment after a press or a turn */

static char *puts_(char *p, const char *s) { while (*s) *p++ = *s++; return p; }
static char *putu(char *p, uint32_t v)
{
    char t[10];
    uint32_t n = 0;
    do { t[n++] = (char)('0' + v % 10u); v /= 10u; } while (v && n < 10u);
    while (n) *p++ = t[--n];
    return p;
}

static void popup(const char *s, uint32_t v, int has_v)
{
    char *p = pop;
    p = puts_(p, s);
    if (has_v) { *p++ = ' '; p = putu(p, v); }
    *p = 0;
    pop_until = H->ms() + 1400u;
    pop_kind++;
}

static void save_settings(void)
{
    settings_t s;
    s.magic = SET_MAGIC;
    s.life = OX.life; s.loop10 = OX.loop10; s.wear = OX.wear; s.grit = OX.grit; s.space = OX.space; s.scale = OX.scale;
    s.voice = OX.voice; s.autoplay = OX.autoplay; s.rec_on = OX.rec_on;
    H->save(&s, sizeof s);
}

static void ui(uint32_t ev, int32_t arg)
{
    uint32_t kind = HB_EV_KIND(ev), id = HB_EV_ID(ev);
    if (kind == HB_EV_ENC) {
        switch (id) {
        case HB_ENC_KNOB1: OX.life = clampi(OX.life + arg, 1, 60); popup("LIFE", (uint32_t)OX.life, 1); break;
        case HB_ENC_KNOB2: OX.wear = clampi(OX.wear + 2 * arg, 0, 100); popup("WEAR", (uint32_t)OX.wear, 1); break;
        case HB_ENC_KNOB3: OX.grit = clampi(OX.grit + 2 * arg, 0, 100); popup("DIRT", (uint32_t)OX.grit, 1); break;
        case HB_ENC_KNOB4: OX.space = clampi(OX.space + 2 * arg, 0, 100); ox_reverb_set(&OX); popup("ROOM", (uint32_t)OX.space, 1); break;
        case HB_ENC_SELECT: OX.loop10 = clampi(OX.loop10 + 5 * arg, 30, 80); popup("LOOP", (uint32_t)OX.loop10 / 10u, 1); break;
        case HB_ENC_ALGORITHM: OX.scale = clampi(OX.scale + arg, 0, 7); popup(SCALE_NAME[OX.scale], 0, 0); break;
        case HB_ENC_PRESETS: OX.voice = clampi(OX.voice + arg, 0, 3); popup(SOUND_NAME[OX.voice], 0, 0); break;
        default: break;
        }
    } else if (kind == HB_EV_BTN_DOWN) {
        switch (id) {
        case HB_BTN_REC: OX.rec_on = OX.rec_on ? 0u : 1u; popup(OX.rec_on ? "REC ON" : "REC OFF", 0, 0); break;
        case HB_BTN_PLAY: OX.motor = OX.motor ? 0u : 1u; popup(OX.motor ? "TAPE GO" : "TAPE STOP", 0, 0); break;
        case HB_BTN_SEQ: OX.rebirth = 1; popup("NEW TAPE", 0, 0); break;
        case HB_BTN_ARP: OX.autoplay = OX.autoplay ? 0u : 1u; popup(OX.autoplay ? "AUTO ON" : "MANUAL", 0, 0); break;
        case HB_BTN_LFO: OX.freeze = OX.freeze ? 0u : 1u; popup(OX.freeze ? "WEAR FROZEN" : "WEAR GOES", 0, 0); break;
        case HB_BTN_ENV: OX.pedal = OX.pedal ? 0u : 1u; popup(OX.pedal ? "PEDAL DOWN" : "PEDAL UP", 0, 0); break;
        case HB_BTN_SAVE: save_settings(); popup("SAVED", 0, 0); break;
        default: break;
        }
    }
}

/* ------------------------------------------------------------------------------------------ screen */
static int same(const char *a, const char *b) { while (*a && *a == *b) { a++; b++; } return *a == *b; }
static void copy(char *d, const char *s, uint32_t n) { uint32_t k = 0; while (s[k] && k + 1u < n) { d[k] = s[k]; k++; } d[k] = 0; }

static uint8_t col_h[240];                      /* the tape drawn: a bar a column, 0..31 */
static uint32_t col_next, last_reels, last_strip, last_steps, last_pop_kind;
static float th_l, th_r;                        /* the reels' angles, in turns */
static char shown[7][28];
static uint32_t led_cache = 0xFFFFFFFFu;

static uint32_t isqrt(uint32_t n)
{
    uint32_t x = n, y;
    if (n < 2u) return n;
    y = (x + 1u) / 2u;
    while (y < x) { x = y; y = (x + n / x) / 2u; }
    return x;
}

static void line(uint32_t i, uint32_t y, const char *s, uint16_t colour)
{
    char b[28];
    copy(b, s, sizeof b);
    if (same(shown[i], b)) return;
    copy(shown[i], b, sizeof shown[i]);
    H->text(0, (int32_t)y, 240, 0, b, colour, 1);
}

static void scan_columns(uint32_t count)
{
    uint32_t c;
    for (c = 0; c < count; c++) {
        uint32_t a = col_next * OX.N / 240u, b = (col_next + 1u) * OX.N / 240u, i;
        float pk = 0.0f, q;
        if (b > OX.N) b = OX.N;
        for (i = a; i < b; i++) {
            float x = ox_dec[OX.tape[i]];
            if (x < 0.0f) x = -x;
            if (x > pk) pk = x;
        }
        if (pk > 1.0f) pk = 1.0f;
        q = 1.0f - pk;
        q = q * q; q = q * q;                   /* 1 - (1 - p)^4: small amplitudes still show */
        col_h[col_next] = (uint8_t)(31.0f * (1.0f - q));
        if (++col_next >= 240u) col_next = 0;
    }
}

static uint16_t tape_colour(float f, uint32_t bright)   /* amber when new, grey and dim when dead */
{
    uint32_t r = (uint32_t)(235.0f - 110.0f * f), g = (uint32_t)(150.0f - 40.0f * f), b = (uint32_t)(60.0f + 35.0f * f);
    r = r * bright / 255u; g = g * bright / 255u; b = b * bright / 255u;
    return HB_RGB(r, g, b);
}

/* a filled circle, a row at a time */
static void disc(int32_t cx, int32_t cy, int32_t r, uint16_t c)
{
    int32_t dy;
    for (dy = -r; dy <= r; dy++) {
        int32_t w = (int32_t)isqrt((uint32_t)(r * r - dy * dy));
        H->cv_rect(cx - w, cy + dy, 2 * w + 1, 1, c);
    }
}

static float cosf_(float p) { p += 0.25f; if (p >= 1.0f) p -= 1.0f; return ox_sin(p); }   /* p in turns, 0..1 */

/* one reel: a wound pack of tape (rings), a clear flange with a bright marker, a hub with three windows. They all turn
 * with the tape; the pack's size follows where the tape is */
static void reel(int32_t cx, int32_t cy, int32_t rp, float th, uint16_t tape)
{
    int32_t rr, k;
    uint16_t dark = HB_RGB(60, 40, 20);
    disc(cx, cy, 27, HB_RGB(105, 105, 114));        /* the flange: a ring */
    disc(cx, cy, 25, 0);
    disc(cx, cy, rp, tape);                         /* the pack */
    for (rr = rp - 3; rr > 10; rr -= 3) {           /* its turns of tape */
        disc(cx, cy, rr, dark);
        disc(cx, cy, rr - 1, tape);
    }
    disc(cx, cy, 8, HB_RGB(165, 165, 172));         /* the hub */
    for (k = 0; k < 3; k++) {                       /* three windows in it, turning */
        float p = th + (float)k * (1.0f / 3.0f);
        p -= (float)(int32_t)p;
        disc(cx + (int32_t)(4.5f * cosf_(p)), cy - (int32_t)(4.5f * ox_sin(p)), 2, HB_RGB(35, 35, 40));
    }
    {                                               /* a bright marker on the flange, so the turning shows even on a full pack */
        float p = th;
        p -= (float)(int32_t)p;
        disc(cx + (int32_t)(26.0f * cosf_(p)), cy - (int32_t)(26.0f * ox_sin(p)), 2, HB_RGB(245, 245, 250));
    }
}

static void tape_line(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint16_t c)   /* two pixels thick */
{
    H->cv_line(x0, y0, x1, y1, c);
    H->cv_line(x0, y0 + 1, x1, y1 + 1, c);
}

static void draw_reels(void)
{
    float p = OX.N ? (float)OX.w / (float)OX.N : 0.0f, c = cosf_(p);
    int32_t rl = (int32_t)(16.0f + 6.0f * c), rr = (int32_t)(16.0f - 6.0f * c), x;
    uint16_t col = tape_colour(OX.f, 255u);
    uint32_t steps = OX.tape_steps, ds = steps - last_steps, base;
    last_steps = steps;
    th_l += (float)ds * (0.001814f / (float)rl); th_l -= (float)(int32_t)th_l;
    th_r += (float)ds * (0.001814f / (float)rr); th_r -= (float)(int32_t)th_r;
    H->cv_begin(240, 60, 0);
    reel(50, 30, rl, th_l, col);
    reel(190, 30, rr, th_r, col);
    /* the tape: from the left pack up to a post, past the head, over a post, down to the right pack */
    tape_line(50 + rl * 7 / 10, 30 - rl * 7 / 10, 96, 13, col);
    tape_line(144, 13, 190 - rr * 7 / 10, 30 - rr * 7 / 10, col);
    base = OX.N ? OX.w * 240u / OX.N : 0u;
    for (x = 0; x < 48; x++) {                  /* what passes the head is the tape itself: its holes show as gaps */
        uint32_t h = col_h[(base + 240u - 60u + (uint32_t)x * 5u / 4u) % 240u];
        if (h > 1u) { H->cv_rect(96 + x, 13, 1, 2, tape_colour(OX.f, 150u + 3u * h)); }
    }
    disc(96, 13, 3, HB_RGB(135, 135, 144));     /* the posts */
    disc(144, 13, 3, HB_RGB(135, 135, 144));
    H->cv_rect(108, 19, 24, 13, HB_RGB(78, 80, 92));         /* the head */
    H->cv_rect(114, 16, 12, 3, HB_RGB(150, 150, 162));
    if (OX.rec_on) H->cv_rect(117, 23, 6, 5, OX.live_peak > 0.004f ? HB_RGB(255, 45, 45) : HB_RGB(125, 32, 32));
    if (!OX.motor) H->cv_rect(115, 40, 10, 10, HB_RGB(215, 60, 60));    /* stopped */
    H->cv_blit(0, 124);
}

static void draw_strip(void)                    /* the whole tape, as it is: the waveform, with the playhead */
{
    uint32_t x, head = OX.N ? OX.w * 240u / OX.N : 0u;
    uint16_t col = OX.state == OX_CAPTURE ? HB_RGB(255, 90, 70) : tape_colour(OX.f, 255u);
    H->cv_begin(240, 64, 0);
    for (x = 0; x < 240u; x++) {
        int32_t h = (int32_t)col_h[x];
        H->cv_rect((int32_t)x, 32 - h, 1, 2 * h + 1, col);
    }
    H->cv_rect((int32_t)head, 0, 1, 64, HB_RGB(255, 255, 255));
    H->cv_blit(0, 58);
}

static void draw(uint32_t full)
{
    char b[28], *p;
    uint32_t now = H->ms(), cpu, i, hot = OX.rec_on && OX.live_peak > 0.004f, leds;
    if (full) {
        H->fill(0, HB_TOP, 240, 240 - HB_TOP, 0);
        for (i = 0; i < 7u; i++) shown[i][0] = 1;
        last_reels = last_strip = 0;
        last_pop_kind = 0xFFFFFFFFu;
    }
    scan_columns(30);

    /* the header: the name, or the word for what you just did */
    if ((int32_t)(now - pop_until) < 0) {
        if (last_pop_kind != pop_kind) { last_pop_kind = pop_kind; H->fill(0, 26, 240, 32, 0); H->text(0, 26, 240, 1, pop, HB_RGB(255, 255, 255), 1); shown[5][0] = 1; shown[6][0] = 1; }
    } else if (last_pop_kind != 0u) {
        last_pop_kind = 0u;
        H->fill(0, 26, 240, 32, 0);
        H->text(0, 26, 112, 1, "OXIDE", HB_RGB(255, 170, 70), 0);
        shown[5][0] = 1; shown[6][0] = 1;
    }
    if (last_pop_kind == 0u) {
        p = b; p = puts_(p, OX.rec_on ? "REC " : "    "); p = puts_(p, OX.autoplay ? "AUTO" : "MANUAL"); *p = 0;
        if (!same(shown[5], b)) { copy(shown[5], b, sizeof shown[5]); H->text(112, 26, 128, 0, b, hot ? HB_RGB(255, 80, 80) : HB_RGB(180, 180, 180), 2); }
        cpu = cpu_peak / 1393u;                 /* 256 frames are 139 320 ticks of the 24 MHz counter */
        p = b; p = puts_(p, "CPU "); p = putu(p, cpu); p = puts_(p, "%"); *p = 0;
        if (!same(shown[6], b)) { copy(shown[6], b, sizeof shown[6]); H->text(112, 42, 128, 0, b, cpu > 80u ? HB_RGB(255, 80, 80) : HB_RGB(110, 110, 110), 2); }
    }
    cpu_peak = (now & 1023u) < 40u ? 0u : cpu_peak;

    if (now - last_strip > 250u || full) { last_strip = now; draw_strip(); }
    if (now - last_reels > 80u || full) { last_reels = now; draw_reels(); }

    /* the words under the pictures */
    p = b;
    if (!OX.motor) p = puts_(p, "TAPE STOPPED");
    else if (OX.pend_view) p = puts_(p, "NEW TAPE AT THE LOOP END");
    else if (OX.state == OX_CAPTURE) p = puts_(p, OX.autoplay ? "RECORDING A NEW TAPE" : "NEW TAPE: PLAY KEYS");
    else {
        p = puts_(p, "PASS "); p = putu(p, OX.pass);
        p = puts_(p, "  TAPE "); p = putu(p, 100u - (uint32_t)(OX.f * 100.0f)); p = puts_(p, "% LEFT");
    }
    *p = 0;
    line(0, 186, b, !OX.motor ? HB_RGB(230, 100, 100) : OX.state == OX_CAPTURE ? HB_RGB(255, 120, 100) : HB_RGB(240, 200, 120));

    p = b;
    p = puts_(p, "LIFE "); p = putu(p, (uint32_t)OX.life);
    p = puts_(p, "M  LOOP "); p = putu(p, (uint32_t)OX.loop10 / 10u); p = puts_(p, "."); p = putu(p, (uint32_t)OX.loop10 % 10u);
    p = puts_(p, "S  "); p = puts_(p, SOUND_NAME[OX.voice & 3]);
    *p = 0;
    line(1, 204, b, HB_RGB(190, 190, 190));

    p = b;
    p = puts_(p, "WEAR "); p = putu(p, (uint32_t)OX.wear);
    p = puts_(p, " DIRT "); p = putu(p, (uint32_t)OX.grit);
    p = puts_(p, " ROOM "); p = putu(p, (uint32_t)OX.space);
    *p = 0;
    line(2, 222, b, HB_RGB(190, 190, 190));

    /* the buttons that are on glow */
    leds = (hot ? 1u : OX.rec_on ? 2u : 0u) | (OX.motor ? 4u : 0u) | (OX.pedal ? 8u : 0u) | (OX.autoplay ? 16u : 0u) | (OX.freeze ? 32u : 0u);
    if (leds != led_cache) {
        led_cache = leds;
        H->led(HB_BTN_REC, hot ? 1u : OX.rec_on ? 2u : 0u);
        H->led(HB_BTN_PLAY, OX.motor ? 1u : 0u);
        H->led(HB_BTN_ENV, OX.pedal ? 1u : 0u);
        H->led(HB_BTN_ARP, OX.autoplay ? 1u : 0u);
        H->led(HB_BTN_LFO, OX.freeze ? 1u : 0u);
    }
}

/* ------------------------------------------------------------------------------------------ module */
static int init(const hb_host_t *h)
{
    settings_t s;
    H = h;
    ox_init(&OX, H->rand() | 1u);
    load_banks(&OX);
    if (H->load(&s, sizeof s) == 0 && s.magic == SET_MAGIC) {
        OX.life = clampi(s.life, 1, 60);
        OX.loop10 = clampi(s.loop10, 30, 80);
        OX.wear = clampi(s.wear, 0, 100);
        OX.grit = clampi(s.grit, 0, 100);
        OX.space = clampi(s.space, 0, 100);
        OX.scale = clampi(s.scale, 0, 7);
        OX.voice = clampi(s.voice, 0, 3);
        OX.autoplay = s.autoplay ? 1u : 0u;
        OX.rec_on = s.rec_on ? 1u : 0u;
        OX.N = (uint32_t)OX.loop10 * OX_FS / (10u * OX_DEC);
        ox_reverb_set(&OX);
    }
    ox_compose(&OX);
    H->log(OX.nz ? (OX.nzo ? "oxide: ready, piano and organ found" : "oxide: ready, piano found") : "oxide: ready, NO sample packs (pad only)");
    return 0;
}

static void release(void)
{
    uint32_t i;
    for (i = 0; i < OX_NV; i++) OX.v[i].stage = 0;
    for (i = 0; i < OX_NPV; i++) OX.pv[i].stage = 0;
}

static const hb_param_t PARAMS[] = {{"LIFE", 1, 60, 10}, {"WEAR", 0, 100, 50}, {"DIRT", 0, 100, 25}, {"ROOM", 0, 100, 45}};

HB_DESC = {HB_ABI, "OXIDE", init, release, note, cc, render, ui, draw, PARAMS, 4, 0, 0};
