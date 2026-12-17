/* SPDX-License-Identifier: GPL-3.0-only */
/* OXIDE: a piano and a tape loop that wears out, as an fm1-dock module. The DSP is oxide_dsp.h.
 *
 *   PLAYS BY ITSELF   in AUTO a piano composes one pass of tape; the tape goes round and wears out; then a new tape.
 *   PLAY ALONG        what you play goes onto the tape (REC on); in MANUAL only what you play is recorded.
 *
 *   KNOB1 LIFE   KNOB2 WEAR   KNOB3 DIRT   KNOB4 ROOM     SELECT loop length    ALGORITHM scale    PRESETS piano / pad
 *   REC record on/off   PLAY tape start/stop   SEQ new tape   ARP auto play on/off   LFO freeze the wear
 *   SCL chord voicing   GLO key lights   GLO + ALGORITHM tonic   GLO + ROOM tail   GLO + SELECT echo
 *   EDIT lock phrase   FX reverse playback   ENV sustain pedal   SAVE keep the settings
 * The screen shows two reels that turn with the tape, the tape band with its holes going past the head, and the
 * whole tape drawn as a strip: the disintegration, as it is. */
#include "hb_module.h"
#include "oxide_dsp.h"

extern const hb_module_t hb_module;
static const hb_host_t *H;
static ox_t OX;

#define SET_MAGIC 0x4F584432u                   /* "OXD2" */
/* Preserve the 40-byte record. Older builds wrote REC as 0 or 1 in
 * the last little-endian word, so the new options default to zero. */
typedef struct {
    uint32_t magic;
    int32_t life, loop10, wear, grit, space, scale, voice;
    uint32_t autoplay;
    uint8_t rec_echo;                           /* bit 0 REC, bits 1..7 amount below full ECHO */
    uint8_t chord, tonic, options;               /* bits 0..5 tail, 7 lights off */
} settings_t;

/* The dock delivers key, CC and button events on the main loop. Only the
 * interrupt may touch voice slots, including the ones shared with AUTO.
 * Single producer, single consumer on the same core. Publish data before
 * the write index. On overflow release all live keys at the next block. */
#define KEY_QUEUE 64u
enum { KEY_PEDAL = 128, KEY_PANIC };
static volatile uint32_t events[KEY_QUEUE], write_idx, read_idx, overflow;
static volatile uint32_t pedal_down;

static void enqueue(uint32_t key, uint32_t value)
{
    uint32_t w = write_idx;
    if (w - read_idx == KEY_QUEUE) { overflow = 1; return; }
    events[w % KEY_QUEUE] = key | (value << 8) | (ox_harmony(&OX) << 16);
    write_idx = w + 1u;
}

static void panic(void)
{
    uint32_t i;
    for (i = 0; i < OX_NV; i++) if (OX.v[i].live && OX.v[i].stage) OX.v[i].stage = 3;
    for (i = 0; i < OX_NPV; i++) if (OX.pv[i].live && OX.pv[i].stage) OX.pv[i].stage = 2;
}

static void drain_events(void)
{
    if (overflow) {
        read_idx = write_idx;
        overflow = 0;
        OX.pedal = pedal_down;
        panic();
    }
    while (read_idx != write_idx) {
        uint32_t e = events[read_idx % KEY_QUEUE], key = e & 255u, v = (e >> 8) & 255u;
        read_idx++;
        if (key == KEY_PANIC) panic();
        else if (key == KEY_PEDAL) OX.pedal = v;
        else ox_play_key(&OX, key, v, e >> 16);
    }
}

static const char *const SCALE_NAME[8] = {"AUTO", "DORIAN", "MINOR", "PHRYGIAN", "LYDIAN", "PENTA", "WHOLE", "MAJOR"};
static const char *const NOTE_NAME[12] = {"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
static const char *const CHORD_NAME[] = {"SINGLE", "TRIAD", "SEVENTH", "OPEN"};
static uint32_t glo, lights_off;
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
/* fm1-dock places --pack on the first page after this module. _hb_rt_load
 * is the end of our image (no .ram_text). Sizes come from the build, never
 * from a sample offset. No scan into old or unrelated flash pages. */
#include "pack_layout.h"
extern const uint8_t _hb_rt_load[];
static void load_banks(ox_t *o)
{
    uint32_t addr = ((uint32_t)_hb_rt_load + 4095u) & ~4095u;
    const uint8_t *p = (const uint8_t *)addr;
    ox_set_bank(o, p, OX_PIANO_BYTES);
#if OX_ORGAN_BYTES
    ox_set_bank(o, p + OX_ORGAN_OFFSET, OX_ORGAN_BYTES);
#endif
}
#endif

/* ------------------------------------------------------------------------------------------ audio */
static void render(int32_t *out, uint32_t n)
{
    drain_events();
    ox_render(&OX, out, n);
}

static void note(uint32_t ch, uint32_t key, uint32_t vel)
{
    (void)ch;
    if (key < 128u && vel < 128u) enqueue(key, vel);
}

static void set_pedal(uint32_t down)
{
    pedal_down = down;
    enqueue(KEY_PEDAL, down);
}

static void cc(uint32_t ch, uint32_t num, uint32_t val)
{
    (void)ch;
    if (num == 64u) set_pedal(val >= 64u);
    if (num == 123u || num == 120u) enqueue(KEY_PANIC, 0);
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

static char *seconds(char *p, uint32_t tenths)
{
    p = putu(p, tenths / 10u);
    *p++ = '.';
    *p++ = (char)('0' + tenths % 10u);
    *p++ = 'S';
    return p;
}

static void save_settings(void)
{
    settings_t s;
    s.magic = SET_MAGIC;
    s.life = OX.life; s.loop10 = OX.loop10; s.wear = OX.wear; s.grit = OX.grit; s.space = OX.space; s.scale = OX.scale;
    s.voice = OX.voice; s.autoplay = OX.autoplay;
    s.rec_echo = (uint8_t)(OX.rec_on | ((100u - (uint32_t)OX.echo) << 1));
    s.chord = (uint8_t)OX.chord; s.tonic = (uint8_t)OX.tonic;
    s.options = (uint8_t)((lights_off << 7) | (uint32_t)OX.tail);
    H->save(&s, sizeof s);
}

static void ui(uint32_t ev, int32_t arg)
{
    uint32_t kind = HB_EV_KIND(ev), id = HB_EV_ID(ev);
    if (kind == HB_EV_BTN_UP && id == HB_BTN_GLO) {
        if (glo == 1u) {
            lights_off ^= 1u;
            popup(lights_off ? "KEY LIGHTS OFF" : "KEY LIGHTS ON", 0, 0);
        }
        glo = 0;
    }
    if (kind == HB_EV_ENC) {
        if (glo) glo = 2;  /* a turn consumes the tap */
        arg = clampi(arg, -100, 100);
        switch (id) {
        case HB_ENC_KNOB1: OX.life = clampi(OX.life + arg, 1, 60); popup("LIFE", (uint32_t)OX.life, 1); break;
        case HB_ENC_KNOB2: OX.wear = clampi(OX.wear + 2 * arg, 0, 100); popup("WEAR", (uint32_t)OX.wear, 1); break;
        case HB_ENC_KNOB3: OX.grit = clampi(OX.grit + 2 * arg, 0, 100); popup("DIRT", (uint32_t)OX.grit, 1); break;
        case HB_ENC_KNOB4:
            if (glo) {
                OX.tail = clampi(OX.tail + arg, 0, 40);
                if (OX.tail) {
                    popup("TAIL ", 0, 0);
                    *puts_(putu(pop + 5, (uint32_t)OX.tail), "S") = 0;
                } else popup("TAIL AUTO", 0, 0);
            } else {
                OX.space = clampi(OX.space + 2 * arg, 0, 100);
                popup("ROOM", (uint32_t)OX.space, 1);
            }
            break;
        case HB_ENC_SELECT:
            if (glo) {
                OX.echo = clampi(OX.echo + 5 * arg, 0, 100);
                if (OX.echo) popup("ECHO", (uint32_t)OX.echo, 1);
                else popup("ECHO OFF", 0, 0);
                break;
            }
            OX.loop10 = clampi(OX.loop10 + 5 * arg, 30, 80);
            popup("NEXT ", 0, 0);
            *seconds(pop + 5, (uint32_t)OX.loop10) = 0;
            break;
        case HB_ENC_ALGORITHM:
            if (glo) {
                OX.tonic = (uint32_t)clampi((int32_t)OX.tonic + arg, 0, 12);
                popup("KEY ", 0, 0);
                *puts_(pop + 4, OX.tonic ? NOTE_NAME[OX.tonic - 1u] : "AUTO") = 0;
            } else {
                OX.scale = clampi(OX.scale + arg, 0, 7);
                popup(SCALE_NAME[OX.scale], 0, 0);
            }
            break;
        case HB_ENC_PRESETS: OX.voice = clampi(OX.voice + arg, 0, OX.nzo ? 3 : 2); popup(SOUND_NAME[OX.voice], 0, 0); break;
        default: break;
        }
    } else if (kind == HB_EV_BTN_DOWN) {
        switch (id) {
        case HB_BTN_SEL: OX.chord = (OX.chord + 1u) % 4u; popup(CHORD_NAME[OX.chord], 0, 0); break;
        case HB_BTN_GLO: glo = 1; popup("KEY TAIL ECHO", 0, 0); break;
        case HB_BTN_REC: ox_record(&OX, !ox_recording(&OX)); popup(ox_recording(&OX) ? "REC ON" : "REC OFF", 0, 0); break;
        case HB_BTN_PLAY: OX.motor = OX.motor ? 0u : 1u; popup(OX.motor ? "TAPE GO" : "TAPE STOP", 0, 0); break;
        case HB_BTN_SEQ: OX.rebirth = 1; popup("NEW TAPE", 0, 0); break;
        case HB_BTN_ARP: OX.autoplay = OX.autoplay ? 0u : 1u; popup(OX.autoplay ? "AUTO ON" : "MANUAL", 0, 0); break;
        case HB_BTN_LFO:
            ox_freeze(&OX, !OX.freeze);
            popup(OX.freeze ? "FROZEN REC OFF" : ox_recording(&OX) ? "THAWED REC ON" : "THAWED REC OFF", 0, 0);
            break;
        case HB_BTN_EDIT: OX.lock ^= 1u; popup(OX.lock ? "PHRASE LOCK" : "PHRASE FREE", 0, 0); break;
        case HB_BTN_FX: OX.reverse ^= 1u; popup(OX.reverse ? "REVERSE" : "FORWARD", 0, 0); break;
        case HB_BTN_ENV: set_pedal(!pedal_down); popup(pedal_down ? "PEDAL DOWN" : "PEDAL UP", 0, 0); break;
        case HB_BTN_SAVE: save_settings(); popup("SAVED", 0, 0); break;
        default: break;
        }
    }
}

/* ------------------------------------------------------------------------------------------ screen */
static int same(const char *a, const char *b) { while (*a && *a == *b) { a++; b++; } return *a == *b; }
static void copy(char *d, const char *s, uint32_t n) { uint32_t k = 0; while (s[k] && k + 1u < n) { d[k] = s[k]; k++; } d[k] = 0; }

static uint8_t col_h[240];                      /* the tape drawn: a bar a column, 0..31 */
static uint32_t last_reels, last_strip, last_steps, last_pop_kind, last_hot;
static float th_l, th_r;                        /* the reels' angles, in turns */
static char shown[7][40];
static uint16_t shown_colour[7];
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
    char b[40];
    copy(b, s, sizeof b);
    if (same(shown[i], b) && shown_colour[i] == colour) return;
    shown_colour[i] = colour;
    copy(shown[i], b, sizeof shown[i]);
    H->text(0, (int32_t)y, 240, 0, b, colour, 1);
}

/* Sample the envelope at 1/4 density when drawing the strip. Keep the
 * peaks and the body separate so loud attacks do not fill the display. */
static uint8_t col_body[240];
static void scan_columns(void)
{
    uint32_t c, n = OX.N, end = OX.state == OX_CAPTURE ? OX.w : n;
    uint32_t width = n / 240u;
    for (c = 0; c < 240u; c++) {
        uint32_t a = c * n / 240u, b = (c + 1u) * n / 240u, i;
        uint32_t peak = 0, sum = 0;
        if (b > end) b = end;
        for (i = a; i < b; i += 4u) {
            int32_t sample = OX.tape[i];
            uint32_t x = (uint32_t)(sample < 0 ? -sample : sample);
            if (x > peak) peak = x;
            sum += x;
        }
        col_h[c] = (uint8_t)isqrt(peak >> 5);
        if (col_h[c] > 30u) col_h[c] = 30u;
        col_body[c] = (uint8_t)isqrt((sum / width) >> 3);
        if (col_body[c] > col_h[c]) col_body[c] = col_h[c];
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
    if (ox_recording(&OX) && OX.motor) H->cv_rect(117, 23, 6, 5, OX.live_peak > 0.004f ? HB_RGB(255, 45, 45) : HB_RGB(125, 32, 32));
    if (!OX.motor) H->cv_rect(115, 40, 10, 10, HB_RGB(215, 60, 60));    /* stopped */
    if (OX.motor) {
        int32_t dx = OX.reverse ? -6 : 6;
        uint16_t ink = OX.freeze ? HB_RGB(102, 222, 230) : col;
        H->cv_line(120 - dx, 40, 120 + dx, 45, ink);
        H->cv_line(120 - dx, 50, 120 + dx, 45, ink);
        H->cv_line(120 - dx, 40, 120 - dx, 50, ink);
    }
    if (OX.lock) H->cv_text(78, 36, 0, "LCK", HB_RGB(255, 200, 125));
    if (OX.reverse) H->cv_text(137, 36, 0, "REV", HB_RGB(108, 216, 224));
    H->cv_blit(0, 124);
}

static void draw_strip(void)
{
    uint32_t x, n = OX.N, head = OX.w * 240u / n;
    uint16_t col = OX.freeze ? HB_RGB(108, 216, 224) :
                   OX.state == OX_CAPTURE ? HB_RGB(255, 104, 78) : tape_colour(OX.f, 255u);
    uint16_t dim = (col >> 1) & 0x7BEFu;
    scan_columns();
    H->cv_begin(240, 64, HB_RGB(12, 14, 19));
    for (x = 0; x < 240u; x++) {
        int32_t h = (int32_t)col_h[x], body = (int32_t)col_body[x];
        H->cv_rect((int32_t)x, 32 - h, 1, 2 * h + 1, dim);
        if (body) H->cv_rect((int32_t)x, 32 - body, 1, 2 * body + 1, col);
    }
    for (x = 0; x < 240u; x += 15u)
        H->cv_rect((int32_t)x, 0, 1, x % 60u ? 2 : 5, HB_RGB(124, 125, 136));
    for (x = 0; x < 3u; x++) {
        if (x == 2u ? OX.echo == 100 : !OX.echo) continue;
        int32_t pos = clampi((int32_t)(OX.read_pos[x] * 240u / n), 0, 239);
        uint16_t blue = x == 2u ? HB_RGB(136, 238, 206) : HB_RGB(85, 191, 255);
        H->cv_rect(pos, 5, 1, 54, blue);
        H->cv_rect(clampi(pos - 2, 0, 235), x == 2u ? 30 : x ? 60 : 1, 5, 3, blue);
    }
    H->cv_rect(clampi((int32_t)head, 0, 239), 0, 1, 64, HB_RGB(255, 255, 255));
    H->cv_blit(0, 58);
}

/* In normal note mode the dock refreshes physical keys before every
 * draw. Overlay the sounding pitches each time, never clear held keys. */
static void draw_keys(void)
{
    uint32_t mask = lights_off ? 0u : OX.key_lights;
    for (uint32_t k = 0; mask; k++, mask >>= 1)
        if (mask & 1u) H->led(HB_LED_KEY(k), 1u);
}

static void draw(uint32_t full)
{
    char b[40], *p;
    uint32_t now = H->ms(), i, hot, leds;
    uint32_t loop = (OX.N * 10u * OX_DEC + OX_FS / 2u) / OX_FS;
    uint16_t soft = HB_RGB(183, 188, 198), amber = HB_RGB(255, 182, 90);
    uint16_t ice = HB_RGB(108, 216, 224), red = HB_RGB(255, 104, 78);
    draw_keys();
    if (OX.live_peak > 0.004f) last_hot = now;
    hot = OX.motor && ox_recording(&OX) && now - last_hot < 90u && last_hot;
    if (full) {
        H->fill(0, HB_TOP, 240, 240 - HB_TOP, 0);
        for (i = 0; i < 7u; i++) shown[i][0] = 1;
        last_pop_kind = led_cache = 0xFFFFFFFFu;
    }
    /* The dock already shows OXIDE and CPU on the top line. */
    if (pop_kind && (int32_t)(now - pop_until) < 0) {
        if (last_pop_kind != pop_kind) {
            last_pop_kind = pop_kind;
            H->text(0, 26, 240, 1, pop, HB_RGB(255, 255, 255), 1);
        }
    } else {
        const char *name = SOUND_NAME[OX.voice & 3];
        uint16_t mode_col = hot ? red : soft;
        if (last_pop_kind) {
            last_pop_kind = 0;
            shown[4][0] = shown[5][0] = shown[6][0] = 1;
        }
        if (!same(shown[4], name)) {
            copy(shown[4], name, sizeof shown[4]);
            H->text(0, 26, 144, 1, name, amber, 0);
        }
        p = puts_(b, ox_recording(&OX) ? "REC " : "");
        *puts_(p, OX.autoplay ? "AUTO" : "MANUAL") = 0;
        if (!same(shown[5], b) || shown_colour[5] != mode_col) {
            copy(shown[5], b, sizeof shown[5]);
            shown_colour[5] = mode_col;
            H->text(144, 26, 96, 0, b, mode_col, 1);
        }
        if (OX.mode || OX.chord) {
            uint32_t harmony = OX.chord ? ox_harmony(&OX) : (OX.mode << 8) | ((OX.root % 12u) << 4);
            p = puts_(b, NOTE_NAME[(harmony >> 4) & 15u]);
            *p++ = ' ';
            *puts_(p, SCALE_NAME[harmony >> 8]) = 0;
        } else copy(b, OX.pedal ? "SUSTAIN" : "LIVE", sizeof b);
        if (!same(shown[6], b)) {
            copy(shown[6], b, sizeof shown[6]);
            H->text(144, 42, 96, 0, b, ice, 1);
        }
    }

    if (now - last_strip >= 120u || full) { last_strip = now; draw_strip(); }
    if (now - last_reels >= 100u || full) { last_reels = now; draw_reels(); }

    p = b;
    if (!OX.motor) p = puts_(p, "STOPPED");
    else if (OX.pend_view || OX.rebirth) p = puts_(p, "NEW TAPE AT LOOP END");
    else if (OX.state == OX_CAPTURE && OX.freeze) p = puts_(p, "FREEZE ON FIRST WRAP");
    else if (OX.state == OX_CAPTURE) p = puts_(p, OX.autoplay ? "RECORDING NEW TAPE" : ox_recording(&OX) ? "PLAY TO RECORD" : "MONITOR ONLY");
    else {
        p = puts_(p, OX.freeze ? "FROZEN  " : "PASS ");
        if (!OX.freeze) { p = putu(p, OX.pass); p = puts_(p, "  "); }
        p = putu(p, 100u - (uint32_t)(OX.f * 100.0f));
        p = puts_(p, "% LEFT");
    }
    if (OX.chord && p - b <= 21) p = puts_(puts_(p, "  "), CHORD_NAME[OX.chord]);
    *p = 0;
    line(0, 186, b, !OX.motor ? red : OX.freeze ? ice : amber);
    p = putu(puts_(b, "LIFE "), (uint32_t)OX.life);
    p = seconds(puts_(p, "M  LOOP "), loop);
    if ((uint32_t)OX.loop10 != loop) p = seconds(puts_(p, " > "), (uint32_t)OX.loop10);
    else if (OX.tail) p = puts_(putu(puts_(p, " TAIL "), (uint32_t)OX.tail), "S");
    *p = 0;
    line(1, 204, b, soft);
    p = putu(puts_(b, "WEAR "), (uint32_t)OX.wear);
    p = putu(puts_(p, " DIRT "), (uint32_t)OX.grit);
    p = putu(puts_(p, " ROOM "), (uint32_t)OX.space);
    *p = 0;
    line(2, 222, b, soft);

    /* the buttons that are on glow */
    leds = (hot ? 1u : ox_recording(&OX) ? 2u : 0u) | (OX.motor ? 4u : 0u) | (pedal_down ? 8u : 0u) | (OX.autoplay ? 16u : 0u) | (OX.freeze ? 32u : 0u) | (OX.reverse ? 64u : 0u) | (OX.lock ? 128u : 0u) | (OX.chord ? 256u : 0u) | (lights_off << 9);
    if (leds != led_cache) {
        led_cache = leds;
        H->led(HB_BTN_REC, hot ? 1u : ox_recording(&OX) ? 2u : 0u);
        H->led(HB_BTN_PLAY, OX.motor ? 1u : 0u);
        H->led(HB_BTN_SEL, OX.chord ? 1u : 0u);
        H->led(HB_BTN_GLO, lights_off ? 0u : 2u);
        H->led(HB_BTN_EDIT, OX.lock ? 1u : 0u);
        H->led(HB_BTN_FX, OX.reverse ? 1u : 0u);
        H->led(HB_BTN_ENV, pedal_down ? 1u : 0u);
        H->led(HB_BTN_ARP, OX.autoplay ? 1u : 0u);
        H->led(HB_BTN_LFO, OX.freeze ? 1u : 0u);
    }
}

/* ------------------------------------------------------------------------------------------ module */
static int init(const hb_host_t *h)
{
    settings_t s;
    H = h;
    glo = lights_off = 0;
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
        OX.rec_on = s.rec_echo & 1u;
        OX.echo = clampi(100 - (s.rec_echo >> 1), 0, 100);
        OX.echo_mix = 0.01f * (float)OX.echo;
        OX.chord = s.chord <= OX_OPEN ? s.chord : OX_SINGLE;
        OX.tonic = s.tonic <= 12u ? s.tonic : 0u;
        OX.tail = (s.options & 63) <= 40 ? s.options & 63 : 0;
        lights_off = s.options >> 7;
        OX.N = (uint32_t)OX.loop10 * OX_FS / (10u * OX_DEC);
        ox_reverb_set(&OX);
    }
    if (OX.voice == OX_SND_ORGAN && !OX.nzo) OX.voice = OX_SND_PIANO;
    if (!OX.nz && OX.voice != OX_SND_ORGAN) OX.voice = OX_SND_PAD;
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

static const hb_param_t PARAMS[] = {{"LIFE", 1, 60, 10}, {"WEAR", 0, 100, 50}, {"DIRT", 0, 100, 12}, {"ROOM", 0, 100, 58}};

HB_DESC = {HB_ABI, "OXIDE", init, release, note, cc, render, ui, draw, PARAMS, 4, 0, 0};
