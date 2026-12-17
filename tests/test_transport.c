/* SPDX-License-Identifier: GPL-3.0-only */
/* Exercise the module boundary and exact tape contents without hardware. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#define OX_HOST_TEST
#define HB_DESC const hb_module_t hb_module
#include "../oxide/oxide.c"

const uint8_t *ox_test_bank, *ox_test_organ;
uint32_t ox_test_bank_len, ox_test_organ_len;
static uint8_t sample[256], organ[28 + 256] = {
    'S','M','P','2', 1,0,0,0, 60,0,0,0, 0,1,0,0, 28,0,0,0, 0,0,0,0, 0,1,0,0
};
static int16_t snapshot[OX_TAPE_MAX];
static int32_t block[512];
static settings_t saved;

static uint32_t clock_ms(void) { return 600u; }
static void save(const void *p, uint32_t n) { assert(n == sizeof saved); memcpy(&saved, p, n); }
static int load(void *p, uint32_t n) { assert(n == sizeof saved); memcpy(p, &saved, n); return 0; }
static void log_message(const char *s) { (void)s; }
static uint32_t panel_keys;
static void light(uint32_t id, uint32_t on)
{
    assert(id >= HB_LED_KEY(0) && id < HB_LED_KEY(OX_KEYS) && on == 1u);
    panel_keys |= 1u << (id - HB_LED_KEY(0));
}
static const hb_host_t host = {.led = light, .ms = clock_ms, .rand = clock_ms, .save = save, .load = load, .log = log_message};

static void reset(void)
{
    memset(&OX, 0, sizeof OX);
    write_idx = read_idx = overflow = pedal_down = 0;
    H = &host;
    lights_off = glo = panel_keys = 0;
    ox_init(&OX, 42u);
    OX.autoplay = 0;
    OX.loop10 = 30;
    OX.N = 3u * OX_FS / OX_DEC;
    OX.nz = 1;
    OX.zone[0] = (ox_zone_t){.root = 60, .len = sizeof sample, .d = sample};
    assert(ox_set_bank(&OX, organ, sizeof organ));
}

static void play(uint32_t frames)
{
    while (frames) {
        uint32_t n = frames > 256u ? 256u : frames;
        memset(block, 0, sizeof block);
        hb_module.render(block, n);
        for (uint32_t i = 0; i < 2u * n; i++) assert(block[i] >= -26000 && block[i] <= 26000);
        assert(OX.w < OX.N && OX.N <= OX_TAPE_MAX);
        frames -= n;
    }
}

static void press(uint32_t id) { hb_module.ui(HB_EV_BTN_DOWN | id, 0); }

static void transport(void)
{
    reset();
    for (uint32_t i = 0; i < OX.N; i++) OX.tape[i] = snapshot[i] = (int16_t)(i * 13u);
    OX.recorded = OX.state = 1;
    OX.wear = 100;
    OX.age = 100000;
    press(HB_BTN_LFO);
    play(6u * OX_FS);
    assert(OX.age == 100000 && OX.pass == 2u);
    for (uint32_t i = 0; i < OX.N; i++) assert(OX.tape[i] == snapshot[i]);
    puts("PASS  freeze preserves every sample and age over two passes");

    press(HB_BTN_FX);
    play(2048);
    uint32_t left = OX.read_pos[0], right = OX.read_pos[1];
    play(128);
    assert(OX.reverse_mix == 1.0f && OX.read_pos[0] < left && OX.read_pos[1] < right);
    press(HB_BTN_FX);
    play(2048);
    assert(OX.reverse_mix == 0.0f);
    puts("PASS  both playback heads reverse and crossfade back");

    OX.voice = OX_SND_PAD;
    hb_module.note(0, 60, 120);
    play(OX_FS / 2);
    assert(OX.age == 100000 && !ox_recording(&OX) && OX.live_peak > 0.001f);
    for (uint32_t i = 0; i < OX.N; i++) assert(OX.tape[i] == snapshot[i]);
    puts("PASS  LFO protects the frozen loop while live keys remain audible");
    press(HB_BTN_REC);
    play(OX_FS / 2);
    assert(OX.age == 100000);
    uint32_t changed = 0;
    for (uint32_t i = 0; i < OX.N; i++) if (OX.tape[i] != snapshot[i]) changed++;
    assert(changed > 1000);
    press(HB_BTN_REC);
    press(HB_BTN_LFO);
    play(128);
    assert(ox_recording(&OX) && OX.age > 100000);
    puts("PASS  frozen tape still accepts live overdubs");

    reset();
    OX.tape[60000] = 12345;
    OX.loop10 = 80;
    press(HB_BTN_SEQ);
    play(1);
    assert(OX.pend_view);
    play(3u * OX_FS - 1u);
    assert(OX.state == OX_CAPTURE && OX.pass == 0 && !OX.w && OX.N == OX_TAPE_MAX);
    assert(ox_tape_read(&OX, 60000) == 0.0f);
    play(8u * OX_FS);
    assert(OX.pass == 1 && OX.tape[60000] == 0);
    puts("PASS  SEQ during capture starts exactly on the wrap and hides old tape");

    reset();
    OX.autoplay = 1;
    ox_compose(&OX);
    press(HB_BTN_PLAY);
    play(4u * OX_FS);
    assert(OX.spd == 0.0f && !OX.ev_next && !OX.dec_n);
    uint32_t w = OX.w;
    OX.voice = OX_SND_PAD;
    hb_module.note(0, 65, 110);
    play(OX_FS);
    assert(OX.live_peak > 0.001f && OX.w == w && OX.dec_acc == 0.0f);
    press(HB_BTN_PLAY);
    play(OX_FS);
    assert(OX.ev_next && OX.w > w);
    puts("PASS  stopped transport pauses score, keeps keys live and resumes");

    press(HB_BTN_ARP);
    play(256);
    assert(!OX.autoplay && OX.ev_next == OX.ev_n);
    OX.state = OX_PLAY;
    OX.age = 60u * 60u * OX_FS;
    play(512);
    assert(!OX.pending && OX.age == 60u * 60u * OX_FS);
    puts("PASS  MANUAL cancels future score events and never auto-erases");

    reset();
    OX.autoplay = 1;
    OX.life = 1;
    OX.state = OX_PLAY;
    OX.age = 60u * OX_FS - 8u;
    OX.w = OX.N - 4u;
    play(8);
    assert(OX.pend_view);
    play(8);
    assert(!OX.pend_view && OX.ev_n && OX.state == OX_CAPTURE && !OX.age);
    puts("PASS  LIFE expiry in AUTO replaces tape at the next wrap");
}

static void playing(void)
{
    reset();
    OX.voice = OX_SND_BOTH;
    hb_module.note(0, 60, 112);
    hb_module.cc(0, 64, 127);
    hb_module.note(0, 60, 0);
    OX.voice = OX_SND_ORGAN;
    assert(!OX.pv[0].stage);
    play(20);
    assert(OX.pv[0].stage == 1 && !OX.pv[0].loop_e && OX.v[0].stage == 1);
    hb_module.cc(0, 64, 0);
    play(1);
    assert(OX.pv[0].stage == 2 && OX.v[0].stage == 3);
    puts("PASS  queued keys retain their preset and pedal releases both layers");

    reset();
    OX.voice = OX_SND_ORGAN;
    for (uint32_t k = 0; k < OX_NPV; k++) hb_module.note(0, 55u + k, 100);
    play(512);
    ox_pv_on(&OX, 1, 72, 0.9f, OX_SCORE_KEY, 2048, 1.0f);
    for (uint32_t k = 0; k < OX_NPV; k++) assert(OX.pv[k].live);
    hb_module.cc(0, 123, 0);
    play(1);
    assert(OX.pv[0].stage == 2);
    for (uint32_t k = 0; k < KEY_QUEUE + 2; k++) hb_module.note(0, k, 100);
    assert(overflow);
    play(OX_FS * 2u);
    for (uint32_t k = 0; k < OX_NPV; k++) assert(!OX.pv[k].stage);
    assert(!overflow && write_idx == read_idx);
    puts("PASS  held keys outrank AUTO and queue overflow cannot strand notes");

    reset();
    OX.autoplay = 1;
    for (int32_t voice = 0; voice < 4; voice++) {
        OX.voice = voice;
        for (int32_t sc = 0; sc < 8; sc++) {
            OX.scale = sc;
            for (int len = 30; len <= 80; len += 5) {
                OX.N = (uint32_t)len * OX_FS / (10u * OX_DEC);
                ox_compose(&OX);
                assert(OX.ev_n && OX.ev_n <= OX_MAXEV);
                assert(OX.mode >= 1u && OX.mode <= 7u);
                for (uint32_t i = 0; i < OX.ev_n; i++) {
                    ox_ev_t e = OX.ev[i];
                    assert(!i || e.start >= OX.ev[i - 1u].start);
                    assert(e.hold && e.start + e.hold < OX.N * OX_DEC);
                    uint32_t degree = (e.note + 24u - OX.root) % 12u;
                    assert(memchr(OX_SC[OX.mode - 1], (int)degree, 8));
                }
            }
        }
    }
    puts("PASS  AUTO respects the mode and note boundaries across 352 combinations");

    ox_ev_t score[OX_MAXEV];
    memcpy(score, OX.ev, sizeof score);
    uint32_t n = OX.ev_n;
    press(HB_BTN_EDIT);
    ox_rand(&OX);
    ox_compose(&OX);
    assert(OX.ev_n == n && !memcmp(score, OX.ev, n * sizeof score[0]));
    puts("PASS  phrase lock reproduces the score independently of tape noise");
}

static void harmony(void)
{
    uint32_t notes[4];
    reset();
    press(HB_BTN_SEL);
    assert(ox_chord_notes(60, ox_harmony(&OX), notes) == 3);
    assert(notes[0] == 60 && notes[1] == 64 && notes[2] == 67);
    OX.scale = 2;
    press(HB_BTN_SEL);
    assert(ox_chord_notes(61, ox_harmony(&OX), notes) == 4);
    assert(notes[0] == 60 && notes[1] == 63 && notes[2] == 67 && notes[3] == 70);
    press(HB_BTN_SEL);
    assert(ox_chord_notes(60, ox_harmony(&OX), notes) == 3 && notes[1] == 67 && notes[2] == 75);
    for (OX.scale = 1; OX.scale <= 7; OX.scale++) {
        for (OX.tonic = 1; OX.tonic <= 12; OX.tonic++) {
            for (OX.chord = 1; OX.chord <= 3; OX.chord++) {
                for (uint32_t key = 0; key < 128; key++) {
                    uint32_t n = ox_chord_notes(key, ox_harmony(&OX), notes);
                    for (uint32_t i = 0; i < n; i++) {
                        assert(notes[i] <= 127u && (!i || notes[i] > notes[i - 1]));
                        assert(memchr(OX_SC[OX.scale - 1], (int)((notes[i] + 13u - OX.tonic) % 12u), 8));
                    }
                }
            }
        }
    }
    puts("PASS  triads, sevenths and open chords across all modes, roots and MIDI keys");

    reset();
    OX.voice = OX_SND_ORGAN;
    press(HB_BTN_SEL);
    note(0, 60, 110);
    note(0, 64, 95);
    press(HB_BTN_SEL);
    play(256);
    OX.scale = 4;
    note(0, 60, 0);
    play(256);
    for (uint32_t i = 0; i < OX_NPV; i++) {
        assert(OX.pv[i].stage == (i < 3 ? 2 : i < 6 ? 1 : 0));
    }
    note(0, 64, 0);
    play(2 * OX_FS);
    for (uint32_t i = 0; i < OX_NPV; i++) assert(!OX.pv[i].stage);
    puts("PASS  overlapping chords release by trigger key through mode changes");
}

static void lights(void)
{
    const uint32_t triad = (1u << 7) | (1u << 11) | (1u << 14);  /* C4 E4 G4 */
    reset();
    OX.voice = OX_SND_PAD;
    press(HB_BTN_SEL);
    note(0, 60, 105);
    play(OX_FS / 2);
    draw_keys();
    assert(panel_keys == triad);
    panel_keys = 0;
    draw_keys();        /* dock clears physical key state on every scan */
    assert(panel_keys == triad);
    press(HB_BTN_GLO);
    hb_module.ui(HB_EV_BTN_UP | HB_BTN_GLO, 0);
    panel_keys = 0;
    draw_keys();
    assert(!panel_keys);
    note(0, 60, 0);
    play(256);
    assert(!OX.key_lights);
    puts("PASS  held chord pitches light every scan and GLO silences the overlay");

    assert(OX.strikes[0] == triad);
    play(4 * OX_FS / 3);  /* right head meets the recorded attack at 1.81 s */
    assert(OX.key_lights == triad);
    play(OX_FS / 2);
    assert(!OX.key_lights);
    press(HB_BTN_SEQ);
    play(OX_FS);
    assert(OX.state == OX_CAPTURE && !OX.strikes[0] && !OX.key_lights);
    puts("PASS  echoes follow recorded attacks and clear on a new tape");

    reset();
    OX.autoplay = 1;
    OX.ev[0] = (ox_ev_t){.note = 48, .kind = 1, .hold = 100, .vel = 80};
    OX.ev_n = 1;
    ox_record(&OX, 0);
    note(0, 127, 108);
    play(256);
    assert(OX.strikes[0] == (1u << 7));   /* AUTO records even with REC off */
    assert(OX.key_lights == ((1u << 7) | (1u << 26)));
    play(OX_FS / 2);
    assert(!OX.key_lights);
    puts("PASS  AUTO and MIDI pitches fold to visible keys, only recorded notes echo");

    reset();
    OX.state = OX_PLAY;
    OX.recorded = 1;
    OX.strikes[0] = triad;
    OX.reverse = 1;
    press(HB_BTN_LFO);
    for (uint32_t i = 0; i < 256; i++) OX.tape[i] = 8192;
    play(OX_FS / 7);
    assert(OX.key_lights == triad);
    play(OX_FS / 4);
    assert(!OX.key_lights);
    for (uint32_t i = 0; i < 256; i++) OX.tape[i] = 0;
    play(3u * OX_FS / 4u + OX_FS / 10u);
    assert(!OX.key_lights);
    puts("PASS  reversed frozen tape pulses on sound and ignores silent tape");
}

static void settings_and_banks(void)
{
    reset();
    hb_module.ui(HB_EV_ENC | HB_ENC_SELECT, 1);
    assert(!strcmp(pop, "NEXT 3.5S"));
    hb_module.ui(HB_EV_ENC | HB_ENC_PRESETS, 3);
    press(HB_BTN_SEL);
    press(HB_BTN_GLO);
    hb_module.ui(HB_EV_ENC | HB_ENC_ALGORITHM, 7);
    hb_module.ui(HB_EV_ENC | HB_ENC_KNOB4, 17);
    assert(!strcmp(pop, "TAIL 17S"));
    hb_module.ui(HB_EV_ENC | HB_ENC_SELECT, -20);
    assert(!strcmp(pop, "ECHO OFF") && !OX.echo);
    hb_module.ui(HB_EV_BTN_UP | HB_BTN_GLO, 0);
    assert(!lights_off && OX.space == 58 && OX.tail == 17);
    press(HB_BTN_GLO);
    hb_module.ui(HB_EV_BTN_UP | HB_BTN_GLO, 0);
    press(HB_BTN_SAVE);
    memset(&OX, 0, sizeof OX);
    assert(!hb_module.init(&host));
    assert(OX.chord == 1 && OX.tonic == 7u);
    assert(!OX.echo && OX.rec_on && lights_off && OX.tail == 17 && sizeof saved == 40u);
    puts("PASS  GLO turns leave lights alone and SAVE restores lights, chord, key and tail");
    assert(OX.loop10 == 35 && OX.voice == OX_SND_PAD && !OX.autoplay);
    puts("PASS  fractional loop display, saved length and missing-bank fallback");

    reset();
    saved.rec_echo = 1;
    saved.chord = saved.tonic = saved.options = 0;
    assert(!hb_module.init(&host));
    assert(OX.echo == 100 && !lights_off && !OX.tail && !OX.chord && !OX.tonic && OX.rec_on);
    puts("PASS  legacy 40-byte settings default to lit keys, single notes and automatic decay");

    uint8_t bad[sizeof organ];
    memcpy(bad, organ, sizeof bad);
    memset(bad + 20, 255, 4);
    assert(!ox_set_bank(&OX, bad, sizeof bad));
    assert(!ox_set_bank(&OX, organ, sizeof organ - 1));
    assert(OX.ozone[0].d == organ + 28);
    puts("PASS  truncated banks and invalid loop points leave the active bank intact");
}

int main(void)
{
    transport();
    playing();
    harmony();
    lights();
    settings_and_banks();
    return 0;
}
