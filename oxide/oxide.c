/* SPDX-License-Identifier: GPL-3.0-only */
/* OXIDE: a piano and a tape loop that wears out. The DSP is oxide_dsp.h.
 *
 *   PLAYS BY ITSELF   in AUTO a piano composes one pass of tape; the tape goes round and wears out; then a new tape.
 *   PLAY ALONG        what you play goes onto the tape (REC on); in MANUAL only what you play is recorded.
 *
 *   KNOB1 LIFE   KNOB2 WEAR   KNOB3 DIRT   KNOB4 ROOM     SELECT loop length    ALGORITHM scale    PRESETS sound
 *   REC record on/off   PLAY tape start/stop   SEQ queue/cancel new tape   ARP auto play on/off   LFO freeze the wear
 *   SCL chord voicing   GLO key lights   GLO + ALGORITHM tonic   GLO + ROOM tail   GLO + SELECT echo
 *   GLO + LIFE stock   GLO + WEAR pattern   GLO + DIRT wear curve   GLO + PRESETS input level
 *   EDIT lock phrase   FX reverse playback   ENV sustain pedal   SAVE keep the settings
 * The screen shows two reels that turn with the tape, the tape band with its holes going past the head, and the
 * whole tape drawn as a strip: the disintegration, as it is. */
#include "oxide.h"
#include "oxide_dsp.h"

static const oxide_io_t *H;
#ifdef OX_HOST_TEST
static ox_t decks[2];
#else
static ox_t decks[2] __attribute__((section(".pool")));
#endif
static uint32_t focus;
static uint32_t studio, page;
static volatile int32_t crossfade, texture, ambience;
static volatile uint32_t solo;                  /* 0 = both, 1 = A, 2 = B */
static int32_t profile, interval;
#define OX (decks[focus])
#define OTHER (decks[focus ^ 1u])
#define MASTER (decks[0])
#define OX_TOP 24
#define OX_RGB(r,g,b) ((uint16_t)((((r) & 0xF8u) << 8) | (((g) & 0xFCu) << 3) | ((b) >> 3)))

#define SET_MAGIC 0x4F584432u                   /* "OXD2" */
/* Keep the old 40-byte layout for each deck. Older builds wrote REC as 0 or 1 in
 * the last little-endian word, so the new options default to zero. */
typedef struct {
    uint32_t magic;
    int32_t life, loop10, wear, grit, space, scale, voice;
    uint8_t autoplay, stock, pattern, curve;      /* old autoplay was a little-endian 0 or 1 */
    uint8_t rec_echo;                           /* bit 0 REC, bits 1..7 amount below full ECHO */
    uint8_t chord, tonic, options;               /* bits 0..5 tail, 7 lights off */
} settings_t;
typedef struct {
    settings_t a, b;
    uint8_t level[2];
    int8_t pan[2];
    int8_t controls[2][13];
    int8_t crossfade, texture, ambience, profile, interval;
    int8_t space_fx[4], fade[2];
    uint8_t mood_tag, warmth[2];                /* v1.2 trailing alignment */
    int8_t input[OX_SOUNDS][5];                 /* cut, tone, attack, release, cents */
    uint8_t character[2];
    uint8_t fragility[2];                       /* former tail padding */
} dual_settings_t;
#define MOOD_TAG 0xD7u
#define DUAL_BYTES __builtin_offsetof(dual_settings_t, controls)
#define V12_BYTES __builtin_offsetof(dual_settings_t, input)
_Static_assert(DUAL_BYTES == 84 && V12_BYTES == 124 && sizeof(dual_settings_t) <= 240, "settings layout");

/* The main loop delivers key, CC and button events. Only the
 * interrupt may touch voice slots, including the ones shared with AUTO.
 * Single producer, single consumer on the same core. Publish data before
 * the write index. On overflow release all live keys at the next block. */
#define KEY_QUEUE 64u
enum { KEY_PEDAL = 128, KEY_PANIC, KEY_SKIP };
static volatile uint32_t events[KEY_QUEUE], write_idx, read_idx, overflow;
static volatile uint32_t pedal_down;

static void enqueue(uint32_t key, uint32_t value)
{
    uint32_t w = write_idx;
    if (w - read_idx == KEY_QUEUE) { overflow = 1; return; }
    events[w % KEY_QUEUE] = key | (value << 8) | (ox_harmony(&OX) << 16) | (focus << 31);
    write_idx = w + 1u;
}

static void panic(ox_t *o)
{
    uint32_t i;
    for (i = 0; i < OX_NV; i++) if (o->v[i].live && o->v[i].stage) o->v[i].stage = 3;
    for (i = 0; i < OX_NPV; i++) if (o->pv[i].live && o->pv[i].stage) o->pv[i].stage = 2;
}

static void drain_events(void)
{
    if (overflow) {
        read_idx = write_idx;
        overflow = 0;
        decks[0].pedal = decks[1].pedal = pedal_down;
        panic(&decks[0]); panic(&decks[1]);
    }
    while (read_idx != write_idx) {
        uint32_t e = events[read_idx % KEY_QUEUE], key = e & 255u, v = (e >> 8) & 255u;
        read_idx++;
        if (key == KEY_SKIP) continue;
        if (key == KEY_PANIC) { panic(&decks[0]); panic(&decks[1]); }
        else if (key == KEY_PEDAL) decks[0].pedal = decks[1].pedal = v;
        else if (v) ox_play_key(&decks[e >> 31], key, v, (e >> 16) & 0x7fffu);
        else {
            /* The player can switch decks while a key is still down. */
            ox_play_key(&decks[0], key, 0, 0);
            ox_play_key(&decks[1], key, 0, 0);
        }
    }
}

static const char *const SCALE_NAME[8] = {"AUTO", "DORIAN", "MINOR", "PHRYGIAN", "LYDIAN", "PENTA", "WHOLE", "MAJOR"};
static const char *const NOTE_NAME[12] = {"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
static const char *const CHORD_NAME[] = {"SINGLE", "TRIAD", "SEVENTH", "OPEN"};
static const char *const STOCK_NAME[] = {"CLASSIC", "FERRIC", "CHROME", "METAL", "CRINKLE"};
static const char *const PATTERN_NAME[] = {"SCATTER", "MIST", "BLOOM", "SPLICE", "SHRED"};
static const char *const CURVE_NAME[] = {"NATURAL", "STEADY", "EARLY", "LATE"};
static uint32_t glo, lights_off, usb_hint;
static const char *const SOUND_NAME[OX_SOUNDS] = {
    "PIANO", "PIANO", "PIANO", "ORGAN", "TINES", "VIBES", "HARP", "MUSIC BOX",
    "STRINGS", "CHOIR", "REEDS", "GLASS", "CELLO", "BOWL", "FELT", "BROKEN"
};
static const char *const STYLE_NAME[OX_STYLES] = {
    "ORIGINAL", "SOLITUDE", "MEMORY", "CANON", "PROCESSION", "SUSPENSION",
    "STARS", "FLOOD", "FRACTURE", "STILLNESS", "DECEMBER", "RECALL", "DIALOGUE"
};
enum { ENDLESS = 6 };
static const char *const SCENE_NAME[] = {"BASINSKI", "HECKER", "ENO", "CATHEDRAL", "ABANDONED", "WINTER", "ENDLESS"};
static const char *const CHARACTER_NAME[OX_CHARACTERS] = {
    "PLAIN", "BASINSKI", "HECKER", "ENO", "CATHEDRAL", "VHS", "WALKMAN", "ARCHIVE", "UNDERWATER"
};
static const char *const TEXTURE_NAME[] = {"RAIN", "WIND", "VINYL", "HUM", "HISS", "FIRE"};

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
/* The build supplies the exact bank boundaries. */
#include "pack_layout.h"
extern const uint8_t _samples[];
static void load_banks(ox_t *o)
{
    ox_set_bank(o, _samples, OX_PIANO_BYTES);
#if OX_ORGAN_BYTES
    ox_set_bank(o, _samples + OX_ORGAN_OFFSET, OX_ORGAN_BYTES);
#endif
}
#endif

/* ------------------------------------------------------------------------------------------ audio */
static volatile uint32_t loading;                /* main loop owns the selected tape during USB */
static uint32_t clip_size, clip_at, clip_dec;
static uint32_t export_token, export_until, export_at;
enum { SINGLE_TAPE, SESSION_READ, SESSION_WRITE };
static volatile uint32_t session_mode;
static void end_session(void);
enum { RUNNING, FADE_OUT, PRINTING, WET_LAP, WET_DONE };
enum { DRY, WET, MIRROR, JOURNEY, CLEAR_TAPE, ERASE_SECTION };
static volatile uint32_t bounce;
static volatile uint32_t resetting, stop_after_print;
static uint32_t arm_until, armed, destination;
static uint32_t journey, stage, deadline, chapter;
static volatile uint32_t remaining;
static uint32_t settle, accumulated;
static float wet_sum;
static float send_gain = 1.0f;
/* One block's peak per side; the panel does all ballistics and drawing. */
static volatile uint32_t meter_peak[2];
static uint32_t invalidate_view;                 /* also after in-place edits of the same length */

/* Collapse the stereo return only after DIRT and ROOM. Advance the print head
 * on the destination's actual motor clock, even in LP or reverse. */
static void capture_return(const int32_t *out, uint32_t n)
{
    ox_t *dst = &decks[destination];
    for (uint32_t i = 0; i < n; i++) {
        if (settle) { settle--; continue; }
        wet_sum += (float)(out[2u * i] + out[2u * i + 1u]) / 65536.0f;
        accumulated++;
        if (room.stamp[i] == OX_TAPE_MAX) continue;
        uint32_t edge = dst->N - remaining;
        if (edge >= remaining) edge = remaining - 1u;
        float sample = wet_sum / (float)accumulated;
        if (edge < 48u) sample *= (float)edge / 48.0f;
        dst->tape[room.stamp[i]] = ox_pack(sample);
        wet_sum = 0.0f;
        accumulated = 0;
        if (!--remaining) { bounce = WET_DONE; break; }
    }
}

/* Sparse impulses, low air and surface noise. Keep the
 * RNG independent of both composers, so changing the weather costs no notes. */
static void background(uint32_t n)
{
    static uint32_t seed = 0x38694dfu;
    static float air, low, pulse, phase, slow, gain;
    if (!n) { gain = 0.0f; return; }
    float target = (float)ambience * 0.00055f;
    if (!target && gain < 0.000001f) return;
    for (uint32_t i = 0; i < n; i++) {
        seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5;
        float x = (float)(int32_t)seed * (1.0f / 2147483648.0f);
        air += 0.13f * (x - air);
        low += 0.012f * (air - low);
        slow += 0.000015f;
        if (slow >= 1.0f) slow -= 1.0f;
        phase += 50.0f / (float)OX_FS;
        if (phase >= 1.0f) phase -= 1.0f;
        pulse *= texture == 0 ? 0.984f : 0.86f;
        if ((seed & 65535u) < (texture == 0 ? 140u : texture == 5 ? 46u : 7u)) pulse = x;
        float y = air * 0.5f + pulse * 0.7f;
        if (texture == 1) y = low * (1.5f + ox_sin(slow));
        if (texture == 2) y = 0.14f * air + pulse;
        if (texture == 3) y = 0.25f * ox_sin(phase) + 0.035f * x;
        if (texture == 4) y = 0.22f * x;
        if (texture == 5) y = low + pulse;
        gain += 0.0005f * (target - gain);
        room.bus[i][0] += y * gain;
        room.bus[i][1] += (y + 0.04f * x) * gain;
    }
}

void oxide_render(int32_t *out, uint32_t n)
{
    if (resetting || session_mode == SESSION_WRITE) return; /* platform supplies silence */
    if (bounce != PRINTING) drain_events();
    while (n) {
        uint32_t size = n > 256u ? 256u : n;
        float grit = (float)MASTER.grit * 0.01f;
        for (uint32_t i = 0; i < size; i++) room.bus[i][0] = room.bus[i][1] = 0.0f;
        if (bounce != PRINTING && bounce != WET_DONE) {
            for (uint32_t d = 0; d < 2; d++) {
                if (loading && focus == d) {
                    for (uint32_t i = 0; i < size; i++) {
                        room.link[d][decks[d].send_pos] = 0.0f;
                        decks[d].send_pos = (decks[d].send_pos + 1u) & 511u;
                    }
                    continue;
                }
                int32_t fade = d ? -crossfade : crossfade;
                decks[d].balance = solo && solo != d + 1u ? 0.0f : fade > 0 ? 1.0f - (float)fade * 0.01f : 1.0f;
                ox_deck(&decks[d], size, grit);
            }
            background(size);
            if (bounce == FADE_OUT || send_gain < 1.0f) {
                for (uint32_t i = 0; i < size; i++) {
                    if (bounce == FADE_OUT && send_gain > 0.0f) send_gain -= 1.0f / 512.0f;
                    if (bounce != FADE_OUT && send_gain < 1.0f) send_gain += 1.0f / 512.0f;
                    room.bus[i][0] *= send_gain;
                    room.bus[i][1] *= send_gain;
                }
                if (bounce == FADE_OUT && !send_gain) bounce = PRINTING;
            }
        }
        ox_master(&MASTER, out, size);
        if (bounce == WET_LAP) capture_return(out, size);
        if (stop_after_print)
            for (uint32_t i = 0; i < size * 2u; i++) out[i] = 0;
        uint32_t left = 0, right = 0;
        for (uint32_t i = 0; i < size; i += 4u) {
            int32_t l = out[2u * i], r = out[2u * i + 1u];
            uint32_t a = l < 0 ? 0u - (uint32_t)l : (uint32_t)l;
            uint32_t b = r < 0 ? 0u - (uint32_t)r : (uint32_t)r;
            if (a > left) left = a;
            if (b > right) right = b;
        }
        meter_peak[0] = left;
        meter_peak[1] = right;
        n -= size;
        out += size * 2u;
    }
}

void oxide_note(uint32_t key, uint32_t vel)
{
    if (key < 128u && vel < 128u && (!vel || (!loading && !bounce && session_mode != SESSION_WRITE))) enqueue(key, vel);
}

static void set_pedal(uint32_t down)
{
    pedal_down = down;
    enqueue(KEY_PEDAL, down);
}

void oxide_cc(uint32_t num, uint32_t val)
{
    if (num == 64u) set_pedal(val >= 64u);
    if (num == 123u || num == 120u) enqueue(KEY_PANIC, 0);
}

/* ------------------------------------------------------------------------------------------ panel */
static char pop[24];
static uint32_t pop_until, pop_kind;            /* the big word that shows for a moment after a press or a turn */
#include "menu.h"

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

/* OXT1/OXT2 identify mono little-endian
 * signed PCM at normal / LP speed. Only the focused tape is replaced.
 * The transport CRC-checks each frame and may retry after a lost reply. */
static void finish_clip(uint32_t samples)
{
    ox_import(&OX, samples, clip_dec);
    invalidate_view = 1;
    OX.pedal = pedal_down;
    loading = 0;
    popup(samples ? "CLIP LOADED" : "BLANK TAPE", 0, 0);
}

/* R + client token + PCM byte offset. Keep playing a read-only lap until
 * X + token, or until a disconnected client has been quiet for 4 seconds.
 * The response echoes the token and offset, even when MIDI seq wraps. */
static int read_tape(const uint8_t *p, uint32_t n, uint8_t *reply, uint32_t *len)
{
    if (n != 5u && n != 9u) return 1;
    uint32_t token = ox_u32(p + 1);
    if (!token || (export_token && export_token != token)) return 8;
    if (p[0] == 'X' && n == 5u) {
        if (export_token) end_session();
        return 0;
    }
    if (p[0] != 'R' || n != 9u || loading || bounce || journey || session_mode) return 8;
    uint32_t offset = ox_u32(p + 5);
    if (!export_token) {
        if (offset || !OX.recorded || OX.state != OX_PLAY || OX.seq_queued || OX.auto_due) return 9;
        OX.protected_tape = 1;
        if (OX.state != OX_PLAY) { OX.protected_tape = 0; return 9; }
        export_token = token;
        arm_until = glo = usb_hint = menu_open = menu_confirm = home_tap = 0;
    }
    uint32_t size = OX.N * 2u;
    if ((offset & 1u) || offset >= size) return 5;
    export_until = H->ms() + 4000u;
    export_at = offset;
    for (uint32_t i = 0; i < 8; i++) reply[i] = p[i + 1u];
    for (uint32_t i = 0; i < 4; i++) reply[8 + i] = (uint8_t)(size >> (8u * i));
    reply[12] = 'O'; reply[13] = 'X'; reply[14] = 'T'; reply[15] = OX.dec == OX_DEC ? '1' : '2';
    uint32_t bytes = size - offset > 256u ? 256u : size - offset;
    for (uint32_t i = 0; i < bytes; i += 2u) {
        int32_t x = (int32_t)(ox_pcm[OX.tape[(offset + i) >> 1]] * 32768.0f);
        uint32_t sample = (uint32_t)clampi(x, -32768, 32767);
        reply[16 + i] = (uint8_t)sample;
        reply[17 + i] = (uint8_t)(sample >> 8);
    }
    *len = 16u + bytes;
    return 0;
}

int oxide_data(const uint8_t *p, uint32_t n)
{
    if (bounce || export_token || journey || !n || n > OX_DATA_MAX) return 1;
    if (p[0] == OX_FILE_BEGIN && (n == 9u || n == 10u)) {
        uint32_t size = ox_u32(p + 1), format = ox_u32(p + 5);
        if (format != 0x3154584fu && format != 0x3254584fu) return 2;
        if ((size & 1u) || size < 2u * (OX_FS / OX_DEC) || size > 2u * OX_TAPE_MAX) return 3;
        /* Optional destination is part of the CRC-protected BEGIN. Reject a
         * change mid-transfer; the previous deck may already be half written. */
        if (n == 10u) {
            if (p[9] != 'A' && p[9] != 'B') return 1;
            uint32_t d = p[9] == 'B';
            if (loading && focus != d) return 8;
            focus = d;
        }
        arm_until = glo = usb_hint = menu_open = menu_confirm = home_tap = 0;
        clip_size = size;
        clip_dec = format == 0x3154584fu ? OX_DEC : 2u * OX_DEC;
        clip_at = 0;
        loading = 1;
        return 0;
    }
    /* A lost final acknowledgement must not restart an already playing loop. */
    if (!loading) return p[0] == OX_FILE_END && n == 1u && OX.imported ? 0 : 4;
    if (p[0] == OX_FILE_DATA && n > 5u) {
        uint32_t at = ox_u32(p + 1), len = n - 5u, i;
        if (((at | len) & 1u) || at > clip_at || len > clip_size - at) return 5;
        if (at < clip_at) return at + len <= clip_at ? 0 : 5;
        for (i = 0; i < len; i += 2u)
            OX.tape[(at + i) >> 1] = ox_pack((float)ox_anchor(p + 5u + i) / 32768.0f);
        clip_at += len;
        return 0;
    }
    if (p[0] == OX_FILE_END && n == 1u && clip_at == clip_size) {
        finish_clip(clip_size / 2u);
        return 0;
    }
    return 6;
}

static char *seconds(char *p, uint32_t tenths)
{
    p = putu(p, tenths / 10u);
    *p++ = '.';
    *p++ = (char)('0' + tenths % 10u);
    *p++ = 'S';
    return p;
}

static settings_t deck_settings(const ox_t *o)
{
    settings_t s;
    s.magic = SET_MAGIC;
    s.life = o->life; s.loop10 = o->loop10; s.wear = o->wear; s.grit = MASTER.grit; s.space = MASTER.space; s.scale = o->scale;
    s.voice = o->voice; s.autoplay = o->autoplay == OX_AUTO;
    s.stock = o->stock; s.pattern = o->pattern; s.curve = o->curve;
    s.rec_echo = (uint8_t)(o->rec_on | ((100u - (uint32_t)o->echo) << 1));
    s.chord = (uint8_t)o->chord; s.tonic = (uint8_t)o->tonic;
    s.options = (uint8_t)((lights_off << 7) | (uint32_t)MASTER.tail);
    return s;
}

/* Both SAVE and the editor use the same ranges. */
typedef struct {
    const char *label;
    volatile int32_t *value;
    int32_t min, max, step;
    const char *const *names;
} control_t;

static control_t input_control(uint32_t sound, uint32_t i)
{
    ox_input_t *v = &ox_inputs[sound];
    const control_t controls[] = {
        {"TONE", &v->tone, -100, 100, 5}, {"ATTACK", &v->attack, 0, 100, 5},
        {"RELEASE", &v->release, -100, 100, 5}, {"CENTS", &v->cents, -50, 50, 1}
    };
    return controls[i];
}

static control_t control(ox_t *o, uint32_t i)
{
    if (i >= 24u) {
        const control_t mood[] = {
            {"NOSTALGIA", &o->nostalgia, 0, 100, 10}, {"DISTANCE", &o->remoteness, 0, 100, 10},
            {"FRAGILITY", &o->fragility, 0, 100, 10}, {"LONELINESS", &o->loneliness, 0, 100, 10}
        };
        return mood[i - 24u];
    }
    if (i >= 20u) return input_control((uint32_t)o->voice, i - 20u);
    const control_t controls[] = {
        {"PITCH", &o->pitch, -24, 0, 1}, {"WOW", &o->wow, 0, 100, 2},
        {"FLUTTER", &o->flutter, 0, 100, 2}, {"SLIP", &o->slip, 0, 100, 1},
        {"GHOST", &o->ghost, 0, 100, 5}, {"BLEED", &o->bleed, 0, 100, 5},
        {"PRINT", &o->print, 0, 100, 5}, {"DISSOLVE", &o->dissolve, 0, 100, 5},
        {"SCORE", &o->style, 0, OX_STYLES - 1, 1, STYLE_NAME}, {"DENSITY", &o->density, 0, 100, 5},
        {"MUTATE", &o->mutation, 0, 100, 5}, {"TENSION", &o->tension, 0, 100, 5},
        {"DUCK", &o->duck, 0, 100, 5}, {"A/B", &crossfade, -100, 100, 5},
        {"BED", &texture, 0, 5, 1, TEXTURE_NAME}, {"AIR", &ambience, 0, 100, 5},
        {"SHIFT", &MASTER.shift, -100, 100, 5}, {"SMEAR", &MASTER.smear, 0, 100, 5},
        {"FAR", &MASTER.distance, 0, 100, 5}, {"RING", &MASTER.resonance, 0, 100, 5}
    };
    return controls[i];
}

static char *value_text(char *p, control_t c)
{
    int32_t v = *c.value;
    if (c.names) return puts_(p, c.names[v]);
    if (v < 0) { *p++ = '-'; v = -v; }
    return putu(p, (uint32_t)v);
}

static dual_settings_t snapshot_settings(void)
{
    dual_settings_t s = {.a = {.magic = 0}};
    s.a = deck_settings(&decks[0]);
    s.b = deck_settings(&decks[1]);
    /* Two 0..10 values per byte, preserving the OXS1 settings offsets. */
    s.mood_tag = MOOD_TAG;
    for (uint32_t d = 0; d < 2; d++) {
        s.warmth[d] = (uint8_t)(decks[d].nostalgia / 10 | (decks[d].remoteness / 10 << 4));
        s.fragility[d] = (uint8_t)(decks[d].fragility / 10 | (decks[d].loneliness / 10 << 4));
        s.level[d] = (uint8_t)decks[d].volume;
        s.pan[d] = (int8_t)decks[d].pan;
        s.fade[d] = (int8_t)decks[d].fade_time;
        s.character[d] = (uint8_t)decks[d].character;
        for (uint32_t i = 0; i < 13; i++) s.controls[d][i] = (int8_t)*control(&decks[d], i).value;
    }
    s.crossfade = (int8_t)crossfade; s.texture = (int8_t)texture; s.ambience = (int8_t)ambience;
    s.profile = (int8_t)profile; s.interval = (int8_t)interval;
    for (uint32_t i = 0; i < 4; i++) s.space_fx[i] = (int8_t)*control(&MASTER, i + 16u).value;
    for (uint32_t j = 0; j < OX_SOUNDS; j++) {
        s.input[j][0] = (int8_t)ox_inputs[j].cut;
        for (uint32_t i = 0; i < 4; i++) s.input[j][i + 1u] = (int8_t)*input_control(j, i).value;
    }
    return s;
}

static void save_settings(void)
{
    dual_settings_t s = snapshot_settings();
    H->save(&s, sizeof s);
}

/* Print the two dry tracks in place. The interrupt has faded out both
 * sends and is only running the room. Walk exactly one destination lap,
 * starting at the current heads. Fixed point preserves relative motor speed. */
static void print_tape(ox_t *dst, ox_t *src)
{
    uint32_t n = dst->N, m = src->N;
    uint32_t at = dst->reverse && dst->w ? n - dst->w : dst->w;
    uint32_t pos = (src->reverse && src->w ? m - src->w : src->w) << 12;
    uint32_t step = (uint32_t)(4096.0f * (float)dst->dec * src->speed_ratio /
                               ((float)src->dec * dst->speed_ratio) + 0.5f);
    uint32_t splice = (n * step) % (m << 12);
    float a = (float)dst->volume * 0.01f * dst->balance, b = (float)src->volume * 0.01f * src->balance;
    for (uint32_t i = 0; i < n; i++) {
        uint32_t j = pos >> 12;
        float s = ox_pcm[src->tape[j]];
        s += (float)(pos & 4095u) / 4096.0f * (ox_pcm[src->tape[j + 1u == m ? 0u : j + 1u]] - s);
        if (step >= 8192u) {
            uint32_t next = src->reverse ? (j ? j - 1u : m - 1u) : (j + 1u == m ? 0u : j + 1u);
            s = 0.5f * (s + ox_pcm[src->tape[next]]);
        }
        /* When periods don't divide evenly, feather only the cut track. */
        uint32_t edge = i < n - 1u - i ? i : n - 1u - i;
        if (splice && edge < 64u) s *= (float)edge / 64.0f;
        float y = a * ox_pcm[dst->tape[at]] + b * s;
        if (ox_absf(y) > 0.8f) {
            float peak = 0.8f + 0.2f * ox_clip((ox_absf(y) - 0.8f) * 3.0f);
            y = y < 0.0f ? -peak : peak;
        }
        dst->tape[at] = ox_pack(y);
        dst->strikes[at >> 8] |= src->strikes[j >> 8];
        at = dst->reverse ? (at ? at - 1u : n - 1u) : (at + 1u == n ? 0u : at + 1u);
        if (src->reverse) pos = (pos < step ? pos + (m << 12) : pos) - step;
        else { pos += step; if (pos >= (m << 12)) pos -= m << 12; }
    }
}

static void release_mix(ox_t *dst, ox_t *src)
{
    dst->protected_tape = src->protected_tape = 0;
    crossfade = 0;
    dst->volume = 100;
    dst->gain_l = dst->gain_r = 0.0f;
    dst->autoplay = dst->rec_on = dst->frozen_rec = dst->imported = 0;
    dst->age = dst->auto_due = dst->dec_n = 0;
    dst->pass = 1;
    dst->drop_len = dst->drop_pos = 0;
    dst->f = dst->quant_error = dst->dec_acc = dst->lp1 = 0.0f;
    for (uint32_t i = 0; i < 3; i++) dst->head_lp[i] = 0.0f;
    for (uint32_t i = 0; i < OX_NPV; i++) dst->pv[i].stage = 0;
    dst->ev_next = dst->ev_n = 0;
    ox_import(src, 0, OX_DEC);
    src->bleed = src->pitch = src->slip = 0;
    src->speed_ratio = 1.0f;
    src->rec_on = 1;
    src->echo = 100;
    src->echo_mix = 1.0f;
}

static void start_wet(uint32_t d)
{
    destination = d;
    ox_t *dst = &decks[d], *src = &decks[d ^ 1u];
    dst->autoplay = src->autoplay = 0;
    dst->protected_tape = 2;
    src->protected_tape = 1;
    settle = 2048u;
    remaining = dst->N;
    accumulated = 0;
    wet_sum = 0.0f;
    bounce = WET_LAP;
    popup("WET BOUNCE", 0, 0);
}

#include "journey.h"

/* The panel and the audio interrupt share one core. Keep the large delay
 * clears off the interrupt stack and out of its buffer deadline. */
static void stop_all(void)
{
    journey = arm_until = 0;
    if (bounce) {
        stop_after_print = 1;
        popup("FINISHING MUTED", 0, 0);
        return;
    }
    resetting = 1;
    __asm__ volatile("" ::: "memory");
    read_idx = write_idx;
    overflow = pedal_down = MASTER.hold_room = ambience = 0;
    background(0);
    for (uint32_t d = 0; d < 2; d++) {
        ox_t *o = &decks[d];
        o->motor = o->autoplay = o->seq_queued = o->auto_due = o->pedal = o->erase = 0;
        o->spd = o->player_gain = o->erase_mix = o->dec_acc = o->follow = 0.0f;
        o->dec_n = o->key_lights = o->ev_next = o->ev_n = 0;
        o->live_peak = o->input_peak = o->playback_peak = 0.0f;
        for (uint32_t i = 0; i < OX_NPV; i++) o->pv[i].stage = 0;
        for (uint32_t i = 0; i < OX_NV; i++) o->v[i].stage = 0;
        for (uint32_t i = 0; i < OX_KEYS; i++) o->pulse[i] = 0;
        MASTER.crush_hold[d] = MASTER.far_lp[d] = 0.0f;
        meter_peak[d] = 0;
    }
    for (uint32_t i = 0; i < OX_NR; i++) MASTER.rv_lp[i] = 0.0f;
    __builtin_memset(&room, 0, sizeof room);
    __builtin_memset(&halo, 0, sizeof halo);
    __builtin_memset(octave_delay, 0, sizeof octave_delay);
    stop_after_print = 0;
    __asm__ volatile("" ::: "memory");
    resetting = 0;
    popup("ALL STOPPED", 0, 0);
}

static void request_clear(void)
{
    uint32_t now = H->ms();
    if (journey) { popup("STOP JOURNEY", 0, 0); return; }
    if (!arm_until || armed != CLEAR_TAPE || (int32_t)(arm_until - now) <= 0) {
        armed = CLEAR_TAPE;
        arm_until = now + 4000u;
        popup(focus ? "CLEAR B?" : "CLEAR A?", 0, 0);
        pop_until = arm_until;
        return;
    }
    arm_until = 0;
    /* As during import, only this deck leaves the render loop. Cancel its
     * queued strikes but keep note-offs, pedal and the other deck running.
     * The interrupt may consume these slots, but only the panel reuses them. */
    loading = 1;
    __asm__ volatile("" ::: "memory");
    for (uint32_t i = read_idx; i != write_idx; i++) {
        uint32_t e = events[i % KEY_QUEUE];
        if ((e >> 31) == focus && (e & 255u) < 128u && (e & 0xff00u))
            events[i % KEY_QUEUE] = KEY_SKIP;
    }
    ox_import(&OX, 0, OX_DEC);
    OX.bleed = 0;
    OX.rec_on = 1;
    OX.pedal = pedal_down;
    invalidate_view = 1;
    __asm__ volatile("" ::: "memory");
    loading = 0;
    popup(focus ? "B READY" : "A READY", 0, 0);
}

static void request_bounce(uint32_t action)
{
    uint32_t now = H->ms();
    uint32_t mix = action == DRY || action == WET;
    if (action == JOURNEY && journey) { stop_journey(); return; }
    if (action != JOURNEY && (!OX.recorded || (mix && !OTHER.recorded))) popup(mix ? "NEED TWO TAPES" : "EMPTY TAPE", 0, 0);
    else if (action != JOURNEY && (OX.state != OX_PLAY || (mix && OTHER.state != OX_PLAY))) popup("WAIT FOR WRAP", 0, 0);
    else if (action != JOURNEY && (OX.seq_queued || OTHER.seq_queued || OX.auto_due || OTHER.auto_due)) popup("NEW TAPE PENDING", 0, 0);
    else if (mix && (solo || !OX.volume || !OTHER.volume || OX.mute || OTHER.mute || crossfade == 100 || crossfade == -100)) popup("RAISE BOTH LEVELS", 0, 0);
    else if (action == WET && (!OX.motor || !OTHER.motor)) popup("START BOTH TAPES", 0, 0);
    else if (arm_until && armed == action && (int32_t)(arm_until - now) > 0) {
        arm_until = 0;
        if (action == JOURNEY) { start_journey(now); return; }
        journey = 0;
        if (action == WET) { start_wet(focus); return; }
        /* Don't let LIFE replace either recording during the send fade. */
        if (action == DRY) OX.autoplay = OTHER.autoplay = 0;
        OX.protected_tape = OTHER.protected_tape = 1;
        bounce = FADE_OUT;
        popup(action == MIRROR ? "COPYING" : "BOUNCING", 0, 0);
    } else {
        armed = action;
        arm_until = now + 4000u;
        if (action == JOURNEY) popup(SCENE_NAME[profile], 0, 0);
        else if (action == MIRROR) popup(focus ? "COPY B TO A?" : "COPY A TO B?", 0, 0);
        else if (action == WET) popup(focus ? "WET MIX TO B?" : "WET MIX TO A?", 0, 0);
        else popup(focus ? "A+B TO B?" : "A+B TO A?", 0, 0);
        pop_until = arm_until;
        return;
    }
    arm_until = 0;
}

static void finish_bounce(void)
{
    invalidate_view = 1;
    if (bounce == PRINTING && armed == MIRROR) {
        ox_import(&OTHER, OX.N, OX.dec);
        for (uint32_t i = 0; i < OX.N; i++) OTHER.tape[i] = OX.tape[i];
        for (uint32_t i = 0; i < (OX.N + 255u) / 256u; i++) OTHER.strikes[i] = OX.strikes[i];
        OTHER.w = OX.w;
        OTHER.imported = 0;
        OTHER.reverse = !OX.reverse;
        OTHER.reverse_mix = (float)OTHER.reverse;
        OX.protected_tape = OTHER.protected_tape = 0;
        bounce = RUNNING;
        popup("MIRRORED", 0, 0);
        return;
    }
    uint32_t wet = bounce == WET_DONE;
    uint32_t d = wet ? destination : focus;
    ox_t *dst = &decks[d], *src = &decks[d ^ 1u];
    if (!wet) print_tape(dst, src);
    else {
        dst->echo = dst->print = dst->dissolve = dst->fragment = 0;
        dst->fragment_mix = 0.0f;
        dst->echo_mix = dst->grain_mix = 0.0f;
        for (uint32_t i = 0; i < (dst->N + 255u) / 256u; i++) dst->strikes[i] = 0;
    }
    release_mix(dst, src);
    if (journey) next_layer(H->ms());
    bounce = RUNNING;
    popup(d ? "B MIX  A FREE" : "A MIX  B FREE", 0, 0);
}

void oxide_ui(uint32_t ev, int32_t arg)
{
    uint32_t kind = ev & ~0xffu, id = ev & 0xffu;
    uint32_t now = H->ms();
    if (kind == OX_BTN_UP && (id == BTN_LFO || id == BTN_HOME || id == BTN_OCT_UP))
        decks[0].erase = decks[1].erase = 0;
    if (kind == OX_TURN || kind == OX_BTN_DOWN) {
        home_tap = 0;
        panel_hint = 0;
    }
    if (usb_hint && kind == OX_BTN_DOWN && id == BTN_ARP) { stop_all(); return; }
    if (bounce || export_token) {
        if (session_mode && kind == OX_BTN_DOWN && id == BTN_SEQ) {
            end_session();
            popup("USB CANCELLED", 0, 0);
        }
        if (kind == OX_BTN_UP && id == BTN_GLO) glo = 0;
        if (id == BTN_HOME) usb_hint = kind == OX_BTN_DOWN;
        return;
    }
    if (menu_confirm && (!arm_until || (int32_t)(arm_until - now) <= 0))
        menu_confirm = arm_until = 0;
    if (menu_confirm && (kind == OX_BTN_DOWN || kind == OX_TURN)) {
        menu_confirm = 0;
        if (kind == OX_BTN_DOWN && id == BTN_OCT_UP) {
            if (armed == CLEAR_TAPE) request_clear();
            else if (armed == ERASE_SECTION) {
                arm_until = 0;
                OX.erase = !OX.freeze;
                popup(OX.freeze ? "THAW FIRST" : "ERASING", 0, 0);
            } else request_bounce(armed);
            return;
        }
        arm_until = 0;
        popup("CANCELLED", 0, 0);
        if (id == BTN_HOME) { usb_hint = 1; return; }
        if (kind == OX_TURN || id == BTN_OCT_DOWN) return;
    }
    if (kind == OX_TURN || (kind == OX_BTN_DOWN && id != BTN_GLO && id != BTN_HOME &&
        !(glo && (id == BTN_REC || id == BTN_ARP)) &&
        !(usb_hint && (id == BTN_REC || id == BTN_FX)))) arm_until = 0;
    if (id == BTN_HOME && (kind == OX_BTN_DOWN || kind == OX_BTN_UP)) {
        usb_hint = kind == OX_BTN_DOWN;
        if (usb_hint) {
            home_since = now;
            home_tap = !loading && !glo && !arm_until;
            if (!arm_until) pop_until = now;
            if (menu_open) menu_open = home_tap = 0;
        } else if (home_tap && !loading && now - home_since < HOLD_MS) {
            if (studio) studio = 0;
            else {
                menu_open = TASKS;
                menu_task = menu_row = 0;
            }
        }
        if (!usb_hint) home_tap = 0;
        return;
    }
    if (loading) {
        glo = 0;
        if (kind == OX_BTN_DOWN && id == BTN_SEQ) finish_clip(0);
        return;
    }
    if (kind == OX_BTN_UP && id == BTN_GLO) {
        if (glo == 1u && now - glo_since < HOLD_MS) {
            lights_off ^= 1u;
            popup(lights_off ? "KEY LIGHTS OFF" : "KEY LIGHTS ON", 0, 0);
        }
        glo = 0;
    }
    if (kind == OX_TURN) {
        if (glo) glo = 2;  /* a turn consumes the tap */
        arg = clampi(arg, -100, 100);
        if (menu_open) {
            uint32_t count = menu_open == TASKS ? COUNT(tasks) : tasks[menu_task].count;
            if (id == ENC_SELECT)
                menu_row = (uint32_t)clampi((int32_t)menu_row + arg, 0, (int32_t)count - 1);
            return;
        }
        uint32_t home = usb_hint, shift = glo;
        if (!shift && !home && !(studio && id == ENC_SELECT)) {
            panel_hint = turn_hint(id);
            hint_until = now + 2400u;
        }
        if (studio && !shift && !home) {
            if (id == ENC_SELECT) {
                page = (uint32_t)clampi((int32_t)page + arg, 0, COUNT(studio_pages) - 1);
                pop_until = now;
                return;
            }
            if (id >= ENC_KNOB1 && id <= ENC_KNOB4) {
                uint32_t i = page * 4u + id - ENC_KNOB1;
                if (page < ROUTED_PAGE) {
                    control_t c = control(&OX, i);
                    *c.value = clampi(*c.value + c.step * arg, c.min, c.max);
                    popup(c.label, 0, 0);
                    *value_text(puts_(puts_(pop, c.label), " "), c) = 0;
                    return;
                }
                i -= ROUTED_PAGE * 4u;
                id = routes[i].encoder;
                home = routes[i].layer == WITH_HOME;
                shift = routes[i].layer == WITH_GLO;
            }
        }
        if (home && id == ENC_ALGORITHM) {
            if (journey) { popup("STOP JOURNEY", 0, 0); return; }
            profile = clampi(profile + arg, 0, ENDLESS);
            popup(SCENE_NAME[profile], 0, 0);
            return;
        }
        if (home && id == ENC_KNOB1) {
            interval = clampi(interval + arg, 1, 60);
            popup("STAGE SEC", (uint32_t)interval * 10u, 1);
            return;
        }
        if (home && id == ENC_KNOB2) {
            int32_t limit = (int32_t)((OX.N * OX.dec * 8u + OX_FS - 1u) / OX_FS);
            OX.fragment = clampi(OX.fragment + arg, 0, limit);
            if (OX.fragment) popup("CUT MS", (uint32_t)OX.fragment * 125u, 1);
            else popup("FULL TAPE", 0, 0);
            return;
        }
        if (home && id == ENC_KNOB3) {
            OX.offset = clampi(OX.offset + arg, 0, 99);
            popup("START %", (uint32_t)OX.offset, 1);
            return;
        }
        if (home && id == ENC_KNOB4) {
            OX.fade_time = clampi(OX.fade_time + arg, 0, 100);
            popup("FADE ", 0, 0);
            *seconds(pop + 5, (uint32_t)OX.fade_time) = 0;
            return;
        }
        if (home && id == ENC_SELECT) {
            OX.volume = clampi(OX.volume + 5 * arg, 0, 100);
            popup(focus ? "B LEVEL" : "A LEVEL", (uint32_t)OX.volume, 1);
            return;
        }
        if (home && id == ENC_PRESETS) {
            OX.pan = clampi(OX.pan + 5 * arg, -100, 100);
            popup(OX.pan < 0 ? "PAN L" : OX.pan ? "PAN R" : "CENTER", (uint32_t)(OX.pan < 0 ? -OX.pan : OX.pan), OX.pan != 0);
            return;
        }
        if (shift && id == ENC_PRESETS) {
            ox_input_t *v = &ox_inputs[OX.voice];
            v->cut = clampi(v->cut - 5 * arg, 0, 100);
            popup(SOUND_NAME[OX.voice], (uint32_t)(100 - v->cut), 1);
            return;
        }
        if (shift && id == ENC_KNOB1) {
            OX.stock = (uint32_t)clampi((int32_t)OX.stock + arg, 0, OX_STOCKS - 1);
            popup(STOCK_NAME[OX.stock], 0, 0);
            return;
        }
        if (shift && id == ENC_KNOB2) {
            OX.pattern = (uint32_t)clampi((int32_t)OX.pattern + arg, 0, OX_PATTERNS - 1);
            popup(PATTERN_NAME[OX.pattern], 0, 0);
            return;
        }
        if (shift && id == ENC_KNOB3) {
            OX.curve = (uint32_t)clampi((int32_t)OX.curve + arg, 0, OX_CURVES - 1);
            popup(CURVE_NAME[OX.curve], 0, 0);
            return;
        }
        switch (id) {
        case ENC_KNOB1: OX.life = clampi(OX.life + arg, 1, 60); popup("MINUTES", (uint32_t)OX.life, 1); break;
        case ENC_KNOB2: OX.wear = clampi(OX.wear + 2 * arg, 0, 100); popup("WEAR", (uint32_t)OX.wear, 1); break;
        case ENC_KNOB3: MASTER.grit = clampi(MASTER.grit + 2 * arg, 0, 100); popup("DIRT", (uint32_t)MASTER.grit, 1); break;
        case ENC_KNOB4:
            if (shift) {
                MASTER.tail = clampi(MASTER.tail + arg, 0, 40);
                if (MASTER.tail) {
                    popup("TAIL ", 0, 0);
                    *puts_(putu(pop + 5, (uint32_t)MASTER.tail), "S") = 0;
                } else popup("TAIL AUTO", 0, 0);
            } else {
                MASTER.space = clampi(MASTER.space + 2 * arg, 0, 100);
                popup("ROOM", (uint32_t)MASTER.space, 1);
            }
            break;
        case ENC_SELECT:
            if (shift) {
                OX.echo = clampi(OX.echo + 5 * arg, 0, 100);
                if (OX.echo) popup("ECHO", (uint32_t)OX.echo, 1);
                else popup("ECHO OFF", 0, 0);
                break;
            }
            OX.loop10 = clampi(OX.loop10 + 5 * arg, 30, OX_LOOP_MAX);
            popup(OX.loop10 > 80 ? "NEXT LP " : "NEXT ", 0, 0);
            *seconds(pop + (OX.loop10 > 80 ? 8 : 5), (uint32_t)OX.loop10) = 0;
            break;
        case ENC_ALGORITHM:
            if (shift) {
                OX.tonic = (uint32_t)clampi((int32_t)OX.tonic + arg, 0, 12);
                popup("KEY ", 0, 0);
                *puts_(pop + 4, OX.tonic ? NOTE_NAME[OX.tonic - 1u] : "AUTO") = 0;
            } else {
                OX.scale = clampi(OX.scale + arg, 0, 7);
                popup(SCALE_NAME[OX.scale], 0, 0);
            }
            break;
        case ENC_PRESETS: {
            int32_t step = arg < 0 ? -1 : 1, next = OX.voice, selected = next;
            while (arg) {
                next += step;
                if (next < 0 || next >= OX_SOUNDS) break;
                if (!ox_available(&OX, (uint32_t)next)) continue;
                selected = next;
                arg -= step;
            }
            OX.voice = selected;
            int32_t cut = ox_inputs[selected].cut;
            popup(SOUND_NAME[selected], (uint32_t)(100 - cut), cut != 0);
            break;
        }
        default: break;
        }
    } else if (kind == OX_BTN_DOWN) {
        uint32_t home = usb_hint, shift = glo, chosen = menu_open && id == BTN_OCT_UP;
        if (menu_open && id == BTN_OCT_DOWN) {
            menu_open = menu_open == ITEMS ? TASKS : CLOSED;
            menu_row = menu_task;
            return;
        }
        if (chosen && menu_open == TASKS) {
            menu_task = menu_row;
            menu_row = 0;
            if (tasks[menu_task].count) menu_open = ITEMS;
            else {
                menu_open = CLOSED;
                studio = 1;
                page = 0;
            }
            return;
        }
        menu_open = CLOSED;
        if (chosen) {
            const action_t *a = &tasks[menu_task].items[menu_row];
            if (a->layer == CLEAR_ACTION) {
                request_clear();
                menu_confirm = arm_until != 0;
                return;
            }
            if (a->layer == ERASE_ACTION) {
                if (OX.freeze) { popup("THAW FIRST", 0, 0); return; }
                armed = ERASE_SECTION;
                menu_confirm = 1;
                popup(focus ? "ERASE ON B?" : "ERASE ON A?", 0, 0);
                pop_until = arm_until = now + 4000u;
                return;
            }
            id = a->button;
            home = a->layer == WITH_HOME;
            shift = a->layer == WITH_GLO;
        }
        if (glo) glo = 2;
        if (home && id == BTN_ARP) { stop_all(); return; }
        int pending = -1;
        if (home && id == BTN_REC) pending = WET;
        else if (home && id == BTN_FX) pending = MIRROR;
        else if (shift && id == BTN_ARP) pending = JOURNEY;
        else if (shift && id == BTN_REC) pending = DRY;
        if (pending >= 0) {
            request_bounce((uint32_t)pending);
            menu_confirm = chosen && arm_until;
            return;
        }
        if (home && (id == BTN_EDIT || id == BTN_SEL)) {
            OX.character = id == BTN_SEL ? OX_PLAIN : (OX.character + 1u) % OX_CHARACTERS;
            popup(CHARACTER_NAME[OX.character], 0, 0);
            return;
        }
        if (home && id == BTN_SEQ) {
            solo = solo == focus + 1u ? 0u : focus + 1u;
            if (solo) OX.mute = 0;
            popup(!solo ? "BOTH TAPES" : focus ? "SOLO B" : "SOLO A", 0, 0);
            return;
        }
        if (home && id == BTN_PLAY) {
            OX.mute ^= 1u;
            popup(OX.mute ? "MUTED" : "UNMUTED", 0, 0);
            return;
        }
        if (home && id == BTN_LFO) {
            if (!OX.freeze) OX.erase = 1;
            popup(OX.freeze ? "THAW FIRST" : "ERASING", 0, 0);
            return;
        }
        if (shift && id == BTN_EDIT) {
            studio ^= 1u;
            popup(studio ? "STUDIO" : "TAPE", 0, 0);
            return;
        }
        if (shift && id == BTN_LFO) {
            MASTER.hold_room ^= 1u;
            popup(MASTER.hold_room ? "ROOM HELD" : "ROOM LIVE", 0, 0);
            return;
        }
        if (shift && id == BTN_PLAY) {
            focus ^= 1u;
            popup(focus ? "TAPE B" : "TAPE A", 0, 0);
            return;
        }
        if (journey && (id == BTN_ARP || id == BTN_SEQ)) {
            uint32_t cancel = id == BTN_SEQ && (OX.seq_queued || OTHER.seq_queued);
            stop_journey();
            /* Don't immediately re-arm the replacement we just cancelled. */
            if (cancel) { popup("SEQ CANCELLED", 0, 0); return; }
            if (id == BTN_ARP && profile == ENDLESS) return;
        }
        switch (id) {
        case BTN_SEL: OX.chord = (OX.chord + 1u) % 4u; popup(CHORD_NAME[OX.chord], 0, 0); break;
        case BTN_GLO: glo = 1; glo_since = now; if (!arm_until) pop_until = now; break;
        case BTN_REC: ox_record(&OX, !ox_recording(&OX)); popup(ox_recording(&OX) ? "REC ON" : "REC OFF", 0, 0); break;
        case BTN_PLAY: OX.motor = OX.motor ? 0u : 1u; popup(OX.motor ? "TAPE GO" : "TAPE STOP", 0, 0); break;
        case BTN_SEQ: popup(ox_seq(&OX) ? "NEW TAPE" : "SEQ CANCELLED", 0, 0); break;
        case BTN_ARP: OX.autoplay = OX.autoplay ? 0u : 1u; popup(OX.autoplay ? "AUTO ON" : "MANUAL", 0, 0); break;
        case BTN_LFO:
            ox_freeze(&OX, !OX.freeze);
            popup(OX.freeze ? "FROZEN REC OFF" : ox_recording(&OX) ? "THAWED REC ON" : "THAWED REC OFF", 0, 0);
            break;
        case BTN_EDIT: OX.lock ^= 1u; popup(OX.lock ? "PHRASE LOCK" : "PHRASE FREE", 0, 0); break;
        case BTN_FX: OX.reverse ^= 1u; popup(OX.reverse ? "REVERSE" : "FORWARD", 0, 0); break;
        case BTN_ENV: set_pedal(!pedal_down); popup(pedal_down ? "PEDAL DOWN" : "PEDAL UP", 0, 0); break;
        case BTN_SAVE: popup("SETTINGS SAVED", 0, 0); save_settings(); break;
        default: break;
        }
        panel_hint = button_hint(id);
        hint_until = now + 2400u;
    }
}

/* ------------------------------------------------------------------------------------------ screen */
static int same(const char *a, const char *b) { while (*a && *a == *b) { a++; b++; } return *a == *b; }
static void copy(char *d, const char *s, uint32_t n) { uint32_t k = 0; while (s[k] && k + 1u < n) { d[k] = s[k]; k++; } d[k] = 0; }

static uint32_t last_reels, last_strip, last_pop_kind, last_hot;
static char shown[14][40];
static uint16_t shown_colour[14];
static uint32_t led_cache = 0xFFFFFFFFu;

static uint32_t isqrt(uint32_t n)
{
    uint32_t x = n, y;
    if (n < 2u) return n;
    y = (x + 1u) / 2u;
    while (y < x) { x = y; y = (x + n / x) / 2u; }
    return x;
}

static void row_text(uint32_t i, uint32_t y, const char *s, uint16_t colour, uint32_t size, uint32_t center)
{
    char b[40];
    copy(b, s, sizeof b);
    if (same(shown[i], b) && shown_colour[i] == colour) return;
    shown_colour[i] = colour;
    copy(shown[i], b, sizeof shown[i]);
    H->text(0, (int32_t)y, 240, size, b, colour, center);
}

static void line(uint32_t i, uint32_t y, const char *s, uint16_t colour)
{
    row_text(i, y, s, colour, OX_SMALL, 1);
}

static uint16_t tape_colour(float f, uint32_t bright)   /* amber when new, grey and dim when dead */
{
    uint32_t r = (uint32_t)(235.0f - 110.0f * f), g = (uint32_t)(150.0f - 40.0f * f), b = (uint32_t)(60.0f + 35.0f * f);
    r = r * bright / 255u; g = g * bright / 255u; b = b * bright / 255u;
    return OX_RGB(r, g, b);
}

#include "tape_view.h"

/* The platform refreshes physical keys before every
 * draw. Overlay the sounding pitches each time, never clear held keys. */
static void draw_keys(void)
{
    uint32_t mask = lights_off ? 0u : OX.key_lights | OTHER.key_lights;
    for (uint32_t k = 0; mask; k++, mask >>= 1)
        if (mask & 1u) H->led(KEY_LED(k), 1u);
}

static void draw_info(uint32_t queued);
static void draw_leds(uint32_t queued, uint32_t hot);

static void draw_menu(void)
{
    uint16_t amber = OX_RGB(255, 182, 90), soft = OX_RGB(201, 206, 215);
    uint32_t count = menu_open == TASKS ? COUNT(tasks) : tasks[menu_task].count;
    row_text(0, 24, menu_open == TASKS ? "Turn SELECT" : tasks[menu_task].title, ICE, OX_MEDIUM, 1);
    for (uint32_t i = 0; i < COUNT(tasks); i++) {
        char b[40] = "";
        if (i < count)
            *puts_(puts_(b, i == menu_row ? "> " : "  "), action_at(i).title) = 0;
        row_text(i + 1, 48 + 24*i, b, i == menu_row ? amber : soft, OX_MEDIUM, 0);
    }
    row_text(7, 192, action_at(menu_row).detail, ICE, OX_MEDIUM, 1);
    row_text(8, 216, menu_open == TASKS ? "OCT- back  OCT+ open" : "OCT- back  OCT+ OK", amber, OX_MEDIUM, 1);
}

static void draw_confirmation(uint32_t now)
{
    char b[40];
    const char *detail = armed == CLEAR_TAPE ? (focus ? "A stays intact" : "B stays intact") :
        armed == ERASE_SECTION ? "Release to stop" :
        armed == JOURNEY ? "Replaces both tapes" :
        armed == MIRROR ? (focus ? "Overwrites A" : "Overwrites B") :
        focus ? "Keep B, clear A" : "Keep A, clear B";
    row_text(0, 52, pop, HOT, OX_LARGE, 1);
    row_text(1, 88, detail, 0xffff, OX_MEDIUM, 1);
    row_text(2, 134, armed == ERASE_SECTION ? "Hold OCT+ to erase" : "OCT+ confirm", HOT, OX_MEDIUM, 1);
    row_text(3, 160, "OCT- cancel", ICE, OX_MEDIUM, 1);
    *puts_(putu(puts_(b, "Cancels in "), (arm_until - now + 999u) / 1000u), "s") = 0;
    row_text(4, 208, b, OX_RGB(183, 188, 198), OX_MEDIUM, 1);
}

static char *route_value(char *p, uint32_t i)
{
    switch (i) {
    case 0: return putu(p, OX.volume);
    case 1:
        if (!OX.pan) return puts_(p, "Center");
        return putu(puts_(p, OX.pan < 0 ? "L" : "R"), OX.pan < 0 ? -OX.pan : OX.pan);
    case 2: return putu(p, 100 - ox_inputs[OX.voice].cut);
    case 3: return seconds(p, OX.fade_time);
    case 4: return puts_(p, STOCK_NAME[OX.stock]);
    case 5: return puts_(p, PATTERN_NAME[OX.pattern]);
    case 6: return puts_(p, CURVE_NAME[OX.curve]);
    case 7: return putu(p, OX.wear);
    case 8: return OX.fragment ? puts_(putu(p, OX.fragment * 125u), "ms") : puts_(p, "Full");
    case 9: return puts_(putu(p, OX.offset), "%");
    case 10: return putu(p, OX.echo);
    case 11: return MASTER.tail ? puts_(putu(p, MASTER.tail), "s") : puts_(p, "Auto");
    case 12: return puts_(p, SCENE_NAME[profile]);
    case 13: return puts_(putu(p, interval * 10u), "s");
    case 14: return puts_(p, OX.tonic ? NOTE_NAME[OX.tonic - 1u] : "AUTO");
    default: return puts_(p, SCALE_NAME[OX.scale]);
    }
}

static void draw_studio(uint32_t now, uint32_t full, uint32_t queued)
{
    uint16_t amber = OX_RGB(255, 182, 90), soft = OX_RGB(183, 188, 198);
    char b[40], *p;
    if (full || now - last_strip >= VIEW_MS) {
        draw_strip(full, 36);
        last_strip = now;
    }
    p = putu(puts_(putu(b, page + 1u), "/"), COUNT(studio_pages));
    p = puts_(puts_(p, " "), studio_pages[page]);
    if (page == 5) p = puts_(puts_(p, " "), SOUND_NAME[OX.voice]);
    *p = 0;
    row_text(7, 94, b, amber, OX_MEDIUM, 1);
    for (uint32_t k = 0; k < 4; k++) {
        char value[16], *end;
        uint32_t i = page * 4u + k;
        p = puts_(putu(puts_(b, "K"), k + 1u), " ");
        if (page < ROUTED_PAGE) {
            control_t c = control(&OX, i);
            p = puts_(p, c.label);
            end = value_text(value, c);
        } else {
            i -= ROUTED_PAGE * 4u;
            p = puts_(p, routes[i].label);
            end = route_value(value, i);
        }
        *end = 0;
        while (p - b + (end - value) < 20) *p++ = ' ';
        *puts_(p, value) = 0;
        row_text(8 + k, 118 + 24*k, b, k % 2 ? soft : ICE, OX_MEDIUM, 0);
    }
    line(12, 219, queued ? "New tape at end / SEQ cancel" :
         panel_hint ? panel_hint : "SELECT page   K1-K4 adjust", queued ? HOT : amber);
}

void oxide_draw(uint32_t full)
{
    char b[40], *p;
    uint32_t now = H->ms(), i, hot, queued;
    uint16_t soft = OX_RGB(183, 188, 198), amber = OX_RGB(255, 182, 90);
    uint16_t ice = OX_RGB(108, 216, 224), red = OX_RGB(255, 104, 78);
    if (bounce == PRINTING || bounce == WET_DONE) {
        finish_bounce();
        if (stop_after_print) stop_all();
    }
    if (export_token && (int32_t)(now - export_until) >= 0) {
        end_session();
        popup("USB TIMEOUT", 0, 0);
    }
    if (journey && !bounce && !loading && !arm_until) journey_tick(now);
    if (arm_until && (int32_t)(arm_until - now) <= 0) arm_until = menu_confirm = 0;
    if (panel_hint && (int32_t)(hint_until - now) <= 0) panel_hint = 0;
    if (loading || bounce || export_token) menu_open = home_tap = 0;
    static uint32_t previous_focus, previous_help;
    enum { TAPE_VIEW, HOME_VIEW, GLO_VIEW, MENU_VIEW, STUDIO_VIEW, CONFIRM_VIEW };
    uint32_t help = TAPE_VIEW;
    if (menu_confirm) help = CONFIRM_VIEW;
    else if (!loading && !arm_until && !bounce && !export_token) {
        if (menu_open) help = MENU_VIEW;
        else if (usb_hint && now - home_since >= HOLD_MS) help = HOME_VIEW;
        else if (glo && now - glo_since >= HOLD_MS) help = GLO_VIEW;
        else if (studio) help = STUDIO_VIEW;
    }
    if (previous_help != help) {
        previous_help = help;
        full = 1;
    }
    if (previous_focus != focus) {
        previous_focus = focus;
        last_strip = last_reels = now - 150u;
        last_hot = 0;
    }
    draw_keys();
    if (OX.live_peak > 0.004f) last_hot = now;
    hot = OX.motor && ox_recording(&OX) && now - last_hot < 90u && last_hot;
    if (full) {
        /* HOME's nine opaque rows already cover every pixel. Avoid a
         * second full-screen SPI transfer and a black flash on entry. */
        if (help != MENU_VIEW) H->fill(0, OX_TOP, 240, 240 - OX_TOP, 0);
        for (i = 0; i < 14u; i++) shown[i][0] = 1;
        last_pop_kind = led_cache = 0xFFFFFFFFu;
    }
    if (help == MENU_VIEW || help == CONFIRM_VIEW) {
        if (help == MENU_VIEW) draw_menu();
        else draw_confirmation(now);
        draw_leds(OX.seq_queued, hot);
        return;
    }
    /* The platform draws the top line. */
    if (pop_kind && (int32_t)(now - pop_until) < 0) {
        if (last_pop_kind != pop_kind) {
            last_pop_kind = pop_kind;
            uint32_t len = 0;
            while (pop[len]) len++;
            if (len > 15) {
                H->fill(0, 26, 240, 32, 0);
                H->text(0, 30, 240, OX_MEDIUM, pop, 0xffff, 1);
            } else H->text(0, 26, 240, OX_LARGE, pop, 0xffff, 1);
        }
    } else {
        const char *name = SOUND_NAME[OX.voice];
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
        *puts_(p, OX.autoplay || (journey && profile == ENDLESS) ? "AUTO" : "MANUAL") = 0;
        if (!same(shown[5], b) || shown_colour[5] != mode_col) {
            copy(shown[5], b, sizeof shown[5]);
            shown_colour[5] = mode_col;
            H->text(144, 26, 96, 0, b, mode_col, 1);
        }
        if (OX.mode || OX.chord) {
            uint32_t harmony = OX.chord ? ox_harmony(&OX) : (OX.mode << 10) | ((OX.root % 12u) << 6);
            p = puts_(b, NOTE_NAME[(harmony >> 6) & 15u]);
            *p++ = ' ';
            *puts_(p, SCALE_NAME[harmony >> 10]) = 0;
        } else copy(b, OX.pedal ? "SUSTAIN" : "LIVE", sizeof b);
        if (!same(shown[6], b)) {
            copy(shown[6], b, sizeof shown[6]);
            H->text(144, 42, 96, 0, b, ice, 1);
        }
    }

    queued = OX.seq_queued;
    if (help == STUDIO_VIEW) {
        draw_studio(now, full, queued);
    } else if (help == HOME_VIEW) {
        line(7, 59, focus ? "HOLD HOME   /   USB TO B" : "HOLD HOME   /   USB TO A", ice);
        line(8, 77, "SELECT: LEVEL   PRESETS: PAN", soft);
        line(9, 95, "PLAY: MUTE      SEQ: SOLO", soft);
        *puts_(puts_(b, "EDIT: CYCLE  /  "), CHARACTER_NAME[OX.character]) = 0;
        line(10, 113, b, amber);
        line(11, 131, "SCL: PLAIN  HOLD LFO: ERASE", soft);
        line(12, 149, "REC X2: WET MIX   FX X2: COPY", soft);
        p = puts_(puts_(b, "ALGO: "), SCENE_NAME[profile]);
        *puts_(putu(puts_(p, "  K1: "), (uint32_t)interval * 10u), "S") = 0;
        line(13, 167, b, soft);
        line(0, 186, "K2: CUT  K3: START  K4: FADE", ice);
        line(1, 204, "ENV: SUSTAIN PEDAL", ice);
        line(2, 222, "ARP: STOP ALL", red);
    } else if (help == GLO_VIEW) {
        line(7, 59, "HOLD GLO   /   SHORTCUTS", ice);
        line(8, 77, focus ? "PLAY: SWITCH TO TAPE A" : "PLAY: SWITCH TO TAPE B", amber);
        line(9, 95, studio ? "EDIT: LEAVE STUDIO" : "EDIT: OPEN STUDIO", amber);
        line(10, 113, MASTER.hold_room ? "LFO: RELEASE REVERB" : "LFO: HOLD REVERB", soft);
        line(11, 131, "PRESETS: INPUT   SELECT: ECHO", soft);
        line(12, 149, "ALGO: KEY   K4: REVERB TAIL", soft);
        line(13, 167, "K1 STOCK  K2 PATTERN  K3 RATE", ice);
        p = puts_(puts_(b, STOCK_NAME[OX.stock]), "  ");
        p = puts_(puts_(p, PATTERN_NAME[OX.pattern]), "  ");
        *puts_(p, CURVE_NAME[OX.curve]) = 0;
        line(0, 186, b, soft);
        line(1, 204, journey ? "ARP: STOP JOURNEY" : "ARP TWICE: START JOURNEY", red);
        line(2, 222, "REC TWICE: MIX BOTH TAPES", red);
    } else {
        if (!loading) draw_transport(now, full);
        draw_info(queued);
    }
    draw_leds(queued, hot);
}

static void draw_info(uint32_t queued)
{
    char b[40], *p = b;
    uint32_t loop = (OX.N * 10u * OX.dec + OX_FS / 2u) / OX_FS;
    uint16_t soft = OX_RGB(183, 188, 198), amber = OX_RGB(255, 182, 90);
    uint16_t ice = OX_RGB(108, 216, 224), red = OX_RGB(255, 104, 78);
    if (bounce == WET_LAP) {
        row_text(0, 184, destination ? "PRINTING A+B TO B" : "PRINTING A+B TO A", red, OX_MEDIUM, 1);
        *puts_(putu(b, 100u - remaining * 100u / decks[destination].N), "%  DIRT + ROOM") = 0;
        line(1, 208, b, amber);
        line(2, 224, "ONE WET LAP", soft);
        return;
    }
    if (arm_until && armed <= JOURNEY) {
        const char *const confirm[] = {"GLO + REC AGAIN TO BOUNCE", "HOME + REC AGAIN TO PRINT",
                                       "HOME + FX AGAIN TO COPY", "GLO + ARP AGAIN TO START"};
        row_text(0, 184, armed == JOURNEY ? "REPLACES BOTH TAPES" :
             armed == MIRROR ? (focus ? "OVERWRITE A" : "OVERWRITE B") :
             focus ? "KEEP B, CLEAR A" : "KEEP A, CLEAR B", red, OX_MEDIUM, 1);
        line(1, 208, confirm[armed], amber);
        line(2, 224, "WAIT 4S TO CANCEL", soft);
        return;
    }
    if (export_token) {
        if (session_mode) {
            *puts_(putu(puts_(b, session_mode == SESSION_READ ? "A+B SAVE " : "A+B LOAD "),
                         export_at * 100u / clip_size), "%") = 0;
            row_text(0, 184, b, amber, OX_MEDIUM, 1);
            line(1, 208, session_mode == SESSION_READ ? "WEAR PAUSED" : "RESTORING TAPES", ice);
            line(2, 224, "SEQ TO CANCEL", soft);
            return;
        }
        *puts_(putu(puts_(b, "USB SAVE "), export_at * 50u / OX.N), "%") = 0;
        row_text(0, 184, b, amber, OX_MEDIUM, 1);
        line(1, 208, focus ? "READING TAPE B" : "READING TAPE A", ice);
        line(2, 224, "WEAR PAUSED", soft);
        return;
    }
    if (loading) {
        p = putu(puts_(p, focus ? "USB TO B " : "USB TO A "), clip_at * 100u / clip_size);
        p = puts_(p, "%");
    }
    else if (OX.erase) p = puts_(p, "ERASING");
    else if (queued) p = puts_(p, OX.motor ? "NEW TAPE AT END" : "PAUSED: NEW TAPE");
    else if (!OX.motor) p = puts_(p, "STOPPED");
    else if (OX.auto_due) p = puts_(p, "AUTO: NEW TAPE NEXT");
    else if (OX.state == OX_CAPTURE && OX.freeze) p = puts_(p, "FREEZE ON FIRST WRAP");
    else if (OX.state == OX_CAPTURE) p = puts_(p, OX.autoplay ? "RECORDING NEW TAPE" : ox_recording(&OX) ? "PLAY TO RECORD" : "MONITOR ONLY");
    else {
        p = puts_(p, OX.freeze ? "FROZEN  " : OX.imported ? "CLIP " : "PASS ");
        if (!OX.freeze) { p = putu(p, OX.pass); p = puts_(p, " "); }
        p = putu(p, 100u - (uint32_t)(OX.f * 100.0f));
        p = puts_(p, "% LEFT");
    }
    *p = 0;
    row_text(0, 184, b, !OX.motor || OX.erase ? red : OX.freeze ? ice : amber, OX_MEDIUM, 1);
    p = putu(puts_(b, "LIFE "), (uint32_t)OX.life);
    p = seconds(puts_(p, OX.dec == OX_DEC ? "MIN LOOP " : "MIN LP "), loop);
    if ((uint32_t)OX.loop10 != loop) p = seconds(puts_(p, " > "), (uint32_t)OX.loop10);
    else if (MASTER.tail) p = puts_(putu(puts_(p, " TAIL "), (uint32_t)MASTER.tail), "S");
    *p = 0;
    line(1, 208, loading ? "SEQ: abort USB load" : queued ? "SEQ: cancel new tape" : panel_hint ? panel_hint : b,
         loading || queued || panel_hint ? ice : soft);
    if (glo) {
        p = puts_(b, STOCK_NAME[OX.stock]);
        p = puts_(puts_(p, "  "), PATTERN_NAME[OX.pattern]);
        p = puts_(puts_(p, "  "), CURVE_NAME[OX.curve]);
    } else if (journey && profile == ENDLESS) {
        p = putu(puts_(b, "ENDLESS "), chapter);
        if (endless_paused()) p = puts_(p, "  PAUSED");
        else if (!chapter) p = puts_(p, "  FIRST LAP");
        else {
            p = puts_(p, stage & 1u ? " B " : " A ");
            p = puts_(p, endless_name[stage]);
            if (decks[stage & 1u].seq_queued) p = puts_(p, " NEXT");
            else if (decks[stage & 1u].state == OX_PLAY)
                p = puts_(putu(puts_(p, " "), (endless_left + 999u) / 1000u), "S");
        }
    } else if (journey) {
        p = puts_(puts_(b, SCENE_NAME[profile]), "  ");
        p = puts_(p, movement[stage]);
        p = putu(puts_(p, "  "), chapter);
    } else {
        p = puts_(b, focus ? "B " : "A ");
        if (solo) p = puts_(p, solo == 1 ? "SOLO A" : "SOLO B");
        else if (OX.mute) p = puts_(p, "MUTE");
        else p = putu(puts_(p, "VOL "), (uint32_t)OX.volume);
        if (OX.character) p = puts_(puts_(p, " "), CHARACTER_NAME[OX.character]);
        else if (MASTER.hold_room) p = puts_(p, " HOLD");
        else if (OX.pitch) p = putu(puts_(p, " ST -"), (uint32_t)-OX.pitch);
        else if (OX.chord) p = puts_(puts_(p, " "), CHORD_NAME[OX.chord]);
        else p = putu(puts_(p, " WEAR "), (uint32_t)OX.wear);
        p = puts_(p, focus ? "  A:" : "  B:");
        p = puts_(p, OTHER.mute ? "MUTE" : !OTHER.motor ? "STOP" : !OTHER.recorded ? "EMPTY" : OTHER.freeze ? "HOLD" : "PLAY");
    }
    *p = 0;
    line(2, 224, b, soft);
}

static void draw_leds(uint32_t queued, uint32_t hot)
{
    uint32_t leds;
    uint32_t automatic = OX.autoplay || (journey && profile == ENDLESS);
    if (journey && profile == ENDLESS) queued |= OTHER.seq_queued;
    leds = (hot ? 1u : ox_recording(&OX) ? 2u : 0u) | (OX.motor ? 4u : 0u) | (pedal_down ? 8u : 0u) | (automatic ? 16u : 0u) | (OX.freeze ? 32u : 0u) | (OX.reverse ? 64u : 0u) | (OX.lock ? 128u : 0u) | (OX.chord ? 256u : 0u) | (lights_off << 9) | (queued << 10);
    if (leds != led_cache) {
        led_cache = leds;
        H->led(BTN_REC, hot ? 1u : ox_recording(&OX) ? 2u : 0u);
        H->led(BTN_SEQ, queued);
        H->led(BTN_PLAY, OX.motor ? 1u : 0u);
        H->led(BTN_SEL, OX.chord ? 1u : 0u);
        H->led(BTN_GLO, lights_off ? 0u : 2u);
        H->led(BTN_EDIT, OX.lock ? 1u : 0u);
        H->led(BTN_FX, OX.reverse ? 1u : 0u);
        H->led(BTN_ENV, pedal_down ? 1u : 0u);
        H->led(BTN_ARP, automatic);
        H->led(BTN_LFO, OX.freeze ? 1u : 0u);
    }
}

/* ------------------------------------------------------------------------------------------ startup */
static void restore_settings(settings_t s, int startup)
{
    if (s.magic == SET_MAGIC) {
        OX.life = clampi(s.life, 1, 60);
        OX.loop10 = clampi(s.loop10, 30, OX_LOOP_MAX);
        OX.stock = s.stock < OX_STOCKS ? s.stock : 0;
        OX.pattern = s.pattern < OX_PATTERNS ? s.pattern : 0;
        OX.curve = s.curve < OX_CURVES ? s.curve : 0;
        OX.wear = clampi(s.wear, 0, 100);
        OX.grit = clampi(s.grit, 0, 100);
        OX.space = clampi(s.space, 0, 100);
        OX.scale = clampi(s.scale, 0, 7);
        OX.voice = s.voice >= 0 && s.voice < OX_SOUNDS ? s.voice : OX_SND_PIANO;
        OX.autoplay = s.autoplay ? 1u : 0u;
        OX.rec_on = s.rec_echo & 1u;
        OX.echo = clampi(100 - (s.rec_echo >> 1), 0, 100);
        OX.echo_mix = 0.01f * (float)OX.echo;
        OX.chord = s.chord <= OX_OPEN ? s.chord : OX_SINGLE;
        OX.tonic = s.tonic <= 12u ? s.tonic : 0u;
        OX.tail = (s.options & 63) <= 40 ? s.options & 63 : 0;
        if (!focus) lights_off = s.options >> 7;
        if (startup) ox_length(&OX);
        ox_reverb_set(&OX);
    }
}

static void apply_settings(const dual_settings_t *s, int dual, int current, int startup)
{
    crossfade = clampi(s->crossfade, -100, 100);
    texture = clampi(s->texture, 0, 5);
    ambience = clampi(s->ambience, 0, 100);
    profile = clampi(s->profile, 0, ENDLESS);
    interval = current ? clampi(s->interval, 1, 60) : 6;
    for (uint32_t j = 0; j < OX_SOUNDS; j++) {
        ox_inputs[j].cut = clampi(s->input[j][0], 0, 100);
        for (uint32_t i = 0; i < 4; i++) {
            control_t c = input_control(j, i);
            *c.value = clampi(s->input[j][i + 1u], c.min, c.max);
        }
    }
    for (focus = 0; focus < 2; focus++) {
        if (startup) {
            ox_init(&OX, (H->rand() ^ (focus * 0x9e3779b9u)) | 1u);
            load_banks(&OX);
            OX.send = room.link[focus];
            OX.receive = room.link[focus ^ 1u];
            OX.leader = focus ? &MASTER : 0;
            OX.partner = &OTHER;
        }
        if (startup && focus) {
            OX.autoplay = 0;
            OX.voice = OX_SND_CHOIR;
            OX.loop10 = 50;
            ox_length(&OX);
            OX.tonic = MASTER.mode ? 1u + MASTER.root % 12u : MASTER.tonic;
            OX.scale = MASTER.mode ? (int32_t)MASTER.mode : MASTER.scale;
        }
        restore_settings(focus ? s->b : s->a, startup);
        if (dual) {
            OX.volume = clampi(s->level[focus], 0, 100);
            OX.pan = clampi(s->pan[focus], -100, 100);
            OX.gain_l = OX.gain_r = 0.0f;
        }
        if (current) for (uint32_t i = 0; i < 13; i++) {
            control_t c = control(&OX, i);
            *c.value = clampi(s->controls[focus][i], c.min, c.max);
        }
        OX.fade_time = clampi(s->fade[focus], 0, 100);
        OX.character = s->character[focus] < OX_CHARACTERS ? s->character[focus] : OX_PLAIN;
        uint32_t warm = s->mood_tag == MOOD_TAG ? s->warmth[focus] : 0;
        uint32_t fragile = s->mood_tag == MOOD_TAG ? s->fragility[focus] : 0;
        OX.nostalgia = clampi(10 * (warm & 15), 0, 100);
        OX.remoteness = clampi(10 * (warm >> 4), 0, 100);
        OX.fragility = clampi(10 * (fragile & 15), 0, 100);
        OX.loneliness = clampi(10 * (fragile >> 4), 0, 100);
        if (!focus) for (uint32_t i = 0; i < 4; i++) {
            control_t c = control(&OX, i + 16u);
            *c.value = clampi(s->space_fx[i], c.min, c.max);
        }
        if (!ox_available(&OX, (uint32_t)OX.voice)) OX.voice = OX.nz ? OX_SND_PIANO : OX_SND_TINES;
        if (startup) ox_compose(&OX);
    }
    focus = 0;
}

#include "session.h"

void oxide_init(const oxide_io_t *h)
{
    dual_settings_t s = {.a = {.magic = 0}};
    H = h;
    glo = lights_off = usb_hint = loading = bounce = arm_until = 0;
    menu_open = menu_task = menu_row = menu_confirm = home_tap = 0;
    panel_hint = 0;
    send_gain = 1.0f;
    session_mode = committed_token = 0;
    journey = studio = page = export_token = solo = resetting = stop_after_print = 0;
    int current = H->load(&s, sizeof s) == 0;
    if (!current) {
        current = H->load(&s, V12_BYTES) == 0;
        s.mood_tag = 0; /* v1.2 stored alignment padding here */
    }
    int dual = current || H->load(&s, DUAL_BYTES) == 0;
    if (!dual) H->load(&s.a, sizeof s.a);
    apply_settings(&s, dual, current, 1);
    H->log(OX.nz ? (OX.nzo ? "oxide: ready, piano and organ found" : "oxide: ready, piano found") : "oxide: ready, piano missing");
}
