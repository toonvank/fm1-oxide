/* SPDX-License-Identifier: GPL-3.0-only */
/* Exercise OXIDE's controls and exact tape contents without hardware. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#define OX_HOST_TEST
#include "../oxide/oxide.c"

const uint8_t *ox_test_bank, *ox_test_organ;
uint32_t ox_test_bank_len, ox_test_organ_len;
static uint8_t sample[256], organ[28 + 256] = {
    'S','M','P','2', 1,0,0,0, 60,0,0,0, 0,1,0,0, 28,0,0,0, 0,0,0,0, 0,1,0,0
};
static uint8_t snapshot[OX_TAPE_MAX];
static int32_t block[512];
static dual_settings_t saved;
static uint32_t saved_size;

static uint32_t test_ms = 600u;
static uint32_t clock_ms(void) { return test_ms; }
static void save(const void *p, uint32_t n) { assert(n == sizeof saved); memcpy(&saved, p, n); saved_size = n; }
static int load(void *p, uint32_t n) { if (n != saved_size) return -1; memcpy(p, &saved, n); return 0; }
static void log_message(const char *s) { (void)s; }
static uint32_t panel_keys;
static void light(uint32_t id, uint32_t on)
{
    assert(id >= KEY_LED(0) && id < KEY_LED(OX_KEYS) && on == 1u);
    panel_keys |= 1u << (id - KEY_LED(0));
}
static const oxide_io_t host = {.led = light, .ms = clock_ms, .rand = clock_ms, .save = save, .load = load, .log = log_message};

static void reset(void)
{
    test_ms = 600u;
    menu_open = home_tap = menu_confirm = 0;
    focus = bounce = loading = arm_until = 0;
    journey = studio = page = export_token = usb_hint = solo = session_mode = committed_token = 0;
    resetting = stop_after_print = 0;
    memset(ox_inputs, 0, sizeof ox_inputs);
    crossfade = texture = ambience = profile = 0;
    interval = 6;
    send_gain = 1.0f;
    memset(decks, 0, sizeof decks);
    memset(&room, 0, sizeof room);
    ox_init(&OTHER, 123u);
    OTHER.autoplay = 0;
    OTHER.loop10 = 50;
    ox_length(&OTHER);
    write_idx = read_idx = overflow = pedal_down = 0;
    H = &host;
    lights_off = glo = panel_keys = 0;
    ox_init(&OX, 42u);
    for (uint32_t d = 0; d < 2; d++) {
        decks[d].send = room.link[d];
        decks[d].receive = room.link[d ^ 1u];
        decks[d].partner = &decks[d ^ 1u];
    }
    OTHER.leader = &OX;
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
        oxide_render(block, n);
        for (uint32_t i = 0; i < 2u * n; i++) assert(block[i] >= -26000 && block[i] <= 26000);
        assert(OX.w < OX.N && OX.N <= OX_TAPE_MAX);
        frames -= n;
    }
}

static void choose(const char *task, const char *label);
static void press(uint32_t id) { oxide_ui(OX_BTN_DOWN | id, 0); }

static void combo(uint32_t id)
{
    press(BTN_GLO);
    press(id);
    oxide_ui(OX_BTN_UP | id, 0);
    oxide_ui(OX_BTN_UP | BTN_GLO, 0);
}

static void dual_tape(void)
{
    reset();
    OX.voice = OX_SND_HARP;
    oxide_note(60, 110);
    combo(BTN_PLAY);
    assert(focus == 1 && !lights_off && OX.motor && OTHER.motor);
    OX.voice = OX_SND_CHOIR;
    play(256);
    assert(OTHER.recorded && !OX.recorded);
    oxide_note(60, 0);
    oxide_note(65, 110);
    play(OX_FS);
    assert(OX.recorded && !OTHER.pv[0].held);
    oxide_note(65, 0);
    combo(BTN_REC);
    assert(!bounce && !arm_until && !strcmp(pop, "WAIT FOR WRAP"));
    play(5u * OX_FS - 256u);
    assert(OX.pass == 1 && OTHER.pass == 2 && OX.w == OX_FS / 4 && !OTHER.w);
    press(BTN_LFO);
    uint32_t frozen_age = OX.age, other_age = OTHER.age;
    play(OX_FS);
    assert(OX.age == frozen_age && OTHER.age == other_age + OX_FS);
    press(BTN_HOME);
    oxide_ui(OX_TURN | ENC_SELECT, -7);
    oxide_ui(OX_TURN | ENC_PRESETS, 8);
    oxide_ui(OX_BTN_UP | BTN_HOME, 0);
    assert(OX.volume == 65 && OX.pan == 40 && OTHER.volume == 100 && !OTHER.pan);
    press(BTN_SAVE);
    combo(BTN_REC);
    assert(arm_until && !bounce);
    combo(BTN_PLAY);
    assert(!arm_until && !focus && !bounce);
    combo(BTN_REC);
    combo(BTN_REC);
    assert(bounce == FADE_OUT);
    play(512);
    assert(bounce == PRINTING);
    finish_bounce();
    assert(!bounce && OX.recorded && !OX.autoplay && !OX.rec_on && OX.N == 3 * OX_FS / 4);
    assert(!OTHER.recorded && !OTHER.autoplay && OTHER.rec_on && !OTHER.w);
    assert(ox_tape_read(&OTHER, 50) == 0.0f);
    combo(BTN_PLAY);
    oxide_note(72, 100);
    play(OX_FS);
    assert(OX.recorded && OTHER.recorded && send_gain == 1.0f);
    memset(decks, 0, sizeof decks);
    oxide_init(&host);
    assert(!focus && OX.voice == OX_SND_HARP && OTHER.voice == OX_SND_CHOIR);
    assert(OTHER.pan == 40 && OTHER.volume == 65 && !OX.pan && OX.volume == 100);
    puts("PASS  independent A/B clocks, note routing, freeze and settings; bounce frees a recordable deck");

    for (uint32_t rev = 0; rev < 4; rev++) {
        for (uint32_t lp = 0; lp < 4; lp++) {
            reset();
            OX.state = OTHER.state = OX_PLAY;
            OX.recorded = OTHER.recorded = 1;
            OX.reverse = rev & 1u;
            OTHER.reverse = rev >> 1;
            OX.dec = lp & 1u ? 8u : 4u;
            OTHER.dec = lp & 2u ? 8u : 4u;
            OX.N = 8192; OTHER.N = 2048;
            OX.w = 7000; OTHER.w = 1800;
            for (uint32_t i = 0; i < OX.N; i++) OX.tape[i] = ox_pack(0.125f);
            for (uint32_t i = 0; i < OTHER.N; i++) OTHER.tape[i] = ox_pack(i < 1024 ? 0.25f : -0.25f);
            OX.volume = 80;
            OTHER.volume = 60;
            uint32_t src_dec = OTHER.dec;
            print_tape(&OX, &OTHER);
            for (uint32_t i = 0; i < OX.N; i += 29u) {
                uint32_t dest = (7000 + i) % 8192, src = (1800 + i * OX.dec / src_dec) % 2048;
                if (OX.reverse) dest = (8192 - dest) % 8192;
                if (rev & 2u) src = (2048 - src) % 2048;
                if ((src & 1023u) < 2 || (src & 1023u) > 1021) continue;
                float wanted = src < 1024 ? 0.25f : -0.05f;
                assert(ox_absf(ox_tape_read(&OX, dest) - wanted) < 0.012f);
            }
        }
    }
    puts("PASS  bounce preserves both levels, phase and pitch for all LP and reverse combinations");
}

static void clips(void)
{
    uint8_t begin[9] = {'B', 0, 0, 0, 0, 'O', 'X', 'T', '2'};
    uint8_t packet[261] = {'D'}, end = 'E';
    uint32_t size = 2u * OX_TAPE_MAX;
    reset();
    assert(oxide_data(begin, sizeof begin) && !loading);
    memcpy(begin + 1, &size, 4);
    begin[5] = 'X';
    assert(oxide_data(begin, sizeof begin) && !loading);
    begin[5] = 'O';
    OX.autoplay = OX.freeze = OX.seq_queued = 1;
    OX.strikes[1] = 123;
    OTHER.state = OX_PLAY;
    OTHER.freeze = OTHER.recorded = 1;
    OTHER.tape[0] = ox_pack(0.3f);
    assert(!oxide_data(begin, sizeof begin));
    packet[2] = 1;
    assert(oxide_data(packet, sizeof packet));  /* gap */
    assert(oxide_data(&end, 1));
    assert(loading);
    for (uint32_t at = 0; at < size; at += 256) {
        uint32_t bytes = size - at > 256 ? 256 : size - at;
        memcpy(packet + 1, &at, 4);
        for (uint32_t i = 0; i < bytes; i += 2) {
            uint32_t sample_at = (at + i) / 2;
            int16_t pcm = (int16_t)(sample_at * 13);
            snapshot[sample_at] = ox_pack((float)pcm / 32768.0f);
            memcpy(packet + 5 + i, &pcm, 2);
        }
        assert(!oxide_data(packet, bytes + 5));
        if (!at) assert(!oxide_data(packet, bytes + 5));  /* lost ACK */
        play(256);
        assert(OX.w == 0 && OTHER.tape_steps > 0);
    }
    assert(!oxide_data(&end, 1));
    assert(!loading && OX.imported && OX.recorded && OX.N == OX_TAPE_MAX && OX.dec == 8);
    assert(!OX.autoplay && !OX.freeze && !OX.seq_queued && !OX.rec_on && !OX.echo);
    assert(!OX.strikes[1] && OTHER.tape[0] == ox_pack(0.3f) && !OX.age);
    press(BTN_LFO);
    play(16 * OX_FS);
    assert(OX.pass == 2 && !OX.w && !OX.age);
    for (uint32_t i = 0; i < OX.N; i++) assert(OX.tape[i] == snapshot[i]);
    press(BTN_LFO);
    play(2 * OX_FS);
    assert(OX.age == 2 * OX_FS && memcmp((const void *)OX.tape, snapshot, 11025));
    press(BTN_SEQ);
    play(14 * OX_FS);
    assert(!OX.imported && OX.dec == 4 && OX.state == OX_CAPTURE && !OX.w);
    puts("PASS  ordered, retryable USB import; 16 s LP freeze, wear and return to normal speed");

    assert(!oxide_data(begin, sizeof begin));
    press(BTN_SEQ);
    assert(!loading && !OX.recorded && !OX.imported && oxide_data(&end, 1));
    assert(ox_tape_read(&OX, 300) == 0.0f);
    puts("PASS  aborted upload cannot play stale or partial data");

    uint8_t target[10];
    memcpy(target, begin, sizeof begin);
    target[9] = 'C';
    assert(oxide_data(target, sizeof target) && !loading && !focus);
    target[9] = 'B';
    assert(!oxide_data(target, sizeof target) && loading && focus);
    target[9] = 'A';
    assert(oxide_data(target, sizeof target) && loading && focus);
    press(BTN_SEQ);
    assert(!loading && !oxide_data(target, sizeof target) && !focus);
    press(BTN_SEQ);
    puts("PASS  explicit USB destination rejects invalid decks and cannot change mid-transfer");
}

static void deterioration(void)
{
    reset();
    press(BTN_GLO);
    oxide_ui(OX_TURN | ENC_KNOB1, 1);
    oxide_ui(OX_TURN | ENC_KNOB2, 3);
    oxide_ui(OX_TURN | ENC_KNOB3, 3);
    oxide_ui(OX_BTN_UP | BTN_GLO, 0);
    oxide_ui(OX_TURN | ENC_SELECT, 50);
    press(BTN_SAVE);
    reset();
    oxide_init(&host);
    assert(OX.stock == OX_FERRIC && OX.pattern == OX_SPLICE && OX.curve == OX_LATE);
    assert(!lights_off && OX.dec == 8 && OX.N == OX_TAPE_MAX);
    assert(OX.life == 10 && OX.wear == 50 && OX.grit == 12);
    puts("PASS  GLO selects stock, pattern and timing independently; SAVE restores them with LP");

    reset();
    OX.pattern = OX_SPLICE;
    OX.state = OX_PLAY;
    OX.recorded = 1;
    OX.life = 1;
    OX.age = 36 * OX_FS;
    for (uint32_t i = 0; i < OX.N; i++) OX.tape[i] = ox_pack(0.30f);
    play(3 * OX_FS);
    assert(ox_tape_read(&OX, 20) < 0.015f && ox_tape_read(&OX, OX.N - 20) < 0.015f && ox_tape_read(&OX, OX.N / 2) > 0.24f);
    OX.pattern = OX_MIST;
    play(3 * OX_FS);
    assert(!OX.click_chance && !OX.drop_len && ox_tape_read(&OX, 20) < 0.015f);
    puts("PASS  SPLICE eats both sides of the join, MIST cannot restore lost samples");

    for (uint32_t s = 0; s < OX_STOCKS; s++) {
        OX.stock = s;
        for (uint32_t p = 0; p < OX_PATTERNS; p++) {
            OX.pattern = p;
            for (uint32_t c = 0; c < OX_CURVES; c++) {
                OX.curve = c;
                OX.wear = 100;
                OX.age = 60 * OX_FS;
                play(1024);
                if (s == OX_CLEAN) assert(OX.wear_a == 1.0f && OX.wear_g == 1.0f && !OX.drop_chance && !OX.click_chance);
                else assert(OX.wear_a > 0 && OX.wear_a < 1 && OX.wear_g > 0 && OX.wear_g < 1);
            }
        }
    }
    puts("PASS  bounded playback across all 120 stock/pattern/curve combinations");
}

static void transport(void)
{
    reset();
    for (uint32_t i = 0; i < OX.N; i++) OX.tape[i] = snapshot[i] = (uint8_t)(i * 13u);
    OX.recorded = OX.state = 1;
    OX.wear = 100;
    OX.age = 100000;
    press(BTN_LFO);
    play(6u * OX_FS);
    assert(OX.age == 100000 && OX.pass == 2u);
    for (uint32_t i = 0; i < OX.N; i++) assert(OX.tape[i] == snapshot[i]);
    puts("PASS  freeze preserves every sample and age over two passes");

    press(BTN_FX);
    play(2048);
    uint32_t left = OX.read_pos[0], right = OX.read_pos[1];
    play(128);
    assert(OX.reverse_mix == 1.0f && OX.read_pos[0] < left && OX.read_pos[1] < right);
    press(BTN_FX);
    play(2048);
    assert(OX.reverse_mix == 0.0f);
    puts("PASS  both playback heads reverse and crossfade back");

    OX.voice = OX_SND_REEDS;
    oxide_note(60, 120);
    play(OX_FS / 2);
    assert(OX.age == 100000 && !ox_recording(&OX) && OX.live_peak > 0.001f);
    for (uint32_t i = 0; i < OX.N; i++) assert(OX.tape[i] == snapshot[i]);
    puts("PASS  LFO protects the frozen loop while live keys remain audible");
    press(BTN_REC);
    play(OX_FS / 2);
    assert(OX.age == 100000);
    uint32_t changed = 0;
    for (uint32_t i = 0; i < OX.N; i++) if (OX.tape[i] != snapshot[i]) changed++;
    assert(changed > 1000);
    press(BTN_REC);
    press(BTN_LFO);
    play(128);
    assert(ox_recording(&OX) && OX.age > 100000);
    puts("PASS  frozen tape still accepts live overdubs");

    reset();
    press(BTN_SEQ);
    press(BTN_SEQ);
    assert(!OX.seq_queued && !strcmp(pop, "SEQ CANCELLED"));
    play(3u * OX_FS);
    assert(OX.pass == 1 && OX.state == OX_PLAY);
    puts("PASS  two SEQ presses before one audio block cancel during capture");

    press(BTN_LFO);
    OX.age = 123456;
    OX.loop10 = 80;
    OX.recorded = 1;
    OX.tape[0] = 129;
    OX.strikes[0] = 4;
    press(BTN_SEQ);
    play(3u * OX_FS - 1u);
    assert(OX.seq_queued);
    press(BTN_SEQ);
    play(256);
    assert(!OX.seq_queued && OX.pass == 2 && OX.freeze && OX.age == 123456);
    assert(OX.N == 3u * OX_FS / OX_DEC && OX.tape[0] == 129 && OX.strikes[0] == 4);
    puts("PASS  cancelling one frame before wrap keeps tape, lights, age and current length");

    press(BTN_PLAY);
    press(BTN_SEQ);
    play(3u * OX_FS);
    assert(OX.seq_queued && !OX.spd);
    press(BTN_SEQ);
    press(BTN_PLAY);
    play(4u * OX_FS);
    assert(!OX.seq_queued && OX.pass == 3 && OX.tape[0] == 129);
    puts("PASS  cancelling while stopped survives restart");

    reset();
    OX.tape[60000] = 123;
    OX.loop10 = 80;
    press(BTN_SEQ);
    play(1);
    assert(OX.seq_queued);
    play(3u * OX_FS - 1u);
    assert(OX.state == OX_CAPTURE && OX.pass == 0 && !OX.w && OX.N == OX_TAPE_MAX);
    assert(ox_tape_read(&OX, 60000) == 0.0f);
    play(8u * OX_FS);
    assert(OX.pass == 1 && OX.tape[60000] == 0);
    puts("PASS  SEQ during capture starts exactly on the wrap and hides old tape");

    reset();
    OX.autoplay = 1;
    ox_compose(&OX);
    press(BTN_PLAY);
    play(4u * OX_FS);
    assert(OX.spd == 0.0f && !OX.ev_next && !OX.dec_n);
    uint32_t w = OX.w;
    OX.voice = OX_SND_REEDS;
    oxide_note(65, 110);
    play(OX_FS);
    assert(OX.live_peak > 0.001f && OX.w == w && OX.dec_acc == 0.0f);
    press(BTN_PLAY);
    play(OX_FS);
    assert(OX.ev_next && OX.w > w);
    puts("PASS  stopped transport pauses score, keeps keys live and resumes");

    press(BTN_ARP);
    play(256);
    assert(!OX.autoplay && OX.ev_next == OX.ev_n);
    OX.state = OX_PLAY;
    OX.age = 60u * 60u * OX_FS;
    play(512);
    assert(!OX.auto_due && OX.age == 60u * 60u * OX_FS);
    puts("PASS  MANUAL cancels future score events and never auto-erases");

    reset();
    OX.autoplay = 1;
    OX.life = 1;
    OX.state = OX_PLAY;
    OX.age = 60u * OX_FS - 8u;
    OX.w = OX.N - 4u;
    play(8);
    assert(OX.auto_due);
    press(BTN_SEQ);
    play(4);
    press(BTN_SEQ);
    assert(!OX.seq_queued && OX.auto_due);
    play(4);
    assert(!OX.auto_due && OX.ev_n && OX.state == OX_CAPTURE && !OX.age);
    puts("PASS  LIFE expiry in AUTO replaces tape at the next wrap");
}

static void playing(void)
{
    reset();
    OX.voice = OX_SND_TINES;
    oxide_note(60, 112);
    oxide_cc(64, 127);
    oxide_note(60, 0);
    OX.voice = OX_SND_ORGAN;
    assert(!OX.pv[0].stage);
    play(20);
    assert(OX.pv[0].stage == 1 && OX.pv[0].tone.body);
    oxide_cc(64, 0);
    play(1);
    assert(OX.pv[0].stage == 2);
    puts("PASS  queued keys retain their preset and pedal releases it");

    reset();
    OX.voice = OX_SND_ORGAN;
    for (uint32_t k = 0; k < OX_NPV; k++) oxide_note(55u + k, 100);
    play(512);
    ox_pv_on(&OX, OX_SND_ORGAN, 72, 0.9f, OX_SCORE_KEY, 2048, 1.0f);
    for (uint32_t k = 0; k < OX_NPV; k++) assert(OX.pv[k].live);
    oxide_cc(123, 0);
    play(1);
    assert(OX.pv[0].stage == 2);
    for (uint32_t k = 0; k < KEY_QUEUE + 2; k++) oxide_note(k, 100);
    assert(overflow);
    play(OX_FS * 2u);
    for (uint32_t k = 0; k < OX_NPV; k++) assert(!OX.pv[k].stage);
    assert(!overflow && write_idx == read_idx);
    puts("PASS  held keys outrank AUTO and queue overflow cannot strand notes");

    reset();
    OX.autoplay = 1;
    for (int32_t voice = 0; voice < OX_SOUNDS; voice++) {
        OX.voice = voice;
        for (int32_t sc = 0; sc < 8; sc++) {
            OX.scale = sc;
            for (int len = 30; len <= OX_LOOP_MAX; len += 5) {
                OX.loop10 = len;
                ox_length(&OX);
                ox_compose(&OX);
                assert(OX.ev_n && OX.ev_n <= OX_MAXEV);
                assert(OX.mode >= 1u && OX.mode <= 7u);
                for (uint32_t i = 0; i < OX.ev_n; i++) {
                    ox_ev_t e = OX.ev[i];
                    assert(!i || e.start >= OX.ev[i - 1u].start);
                    assert(e.hold && e.start + e.hold < OX.N * OX.dec);
                    uint32_t degree = (e.note + 24u - OX.root) % 12u;
                    assert(memchr(OX_SC[OX.mode - 1], (int)degree, 8));
                }
            }
        }
    }
    puts("PASS  AUTO respects the mode and note boundaries across all presets and lengths");

    ox_ev_t score[OX_MAXEV];
    memcpy(score, OX.ev, sizeof score);
    uint32_t n = OX.ev_n;
    press(BTN_EDIT);
    ox_rand(&OX);
    ox_compose(&OX);
    assert(OX.ev_n == n && !memcmp(score, OX.ev, n * sizeof score[0]));
    puts("PASS  phrase lock reproduces the score independently of tape noise");
}

static void instruments(void)
{
    reset();
    OX.nzo = 0;
    oxide_ui(OX_TURN | ENC_PRESETS, 1);
    assert(OX.voice == OX_SND_TINES && !strcmp(pop, "TINES"));
    oxide_ui(OX_TURN | ENC_PRESETS, -1);
    assert(OX.voice == OX_SND_PIANO);
    oxide_ui(OX_TURN | ENC_PRESETS, 100);
    assert(OX.voice == OX_SND_BROKEN && !strcmp(pop, "BROKEN"));
    oxide_ui(OX_TURN | ENC_PRESETS, -2);
    press(BTN_SAVE);
    memset(&OX, 0, sizeof OX);
    oxide_init(&host);
    assert(OX.voice == OX_SND_BOWL && !OX.nz && !OX.nzo);
    puts("PASS  PRESETS skips missing banks in both directions; saved BOWL works without samples");

    reset();
    OX.voice = OX_SND_CHOIR;
    OX.chord = OX_SEVENTH;
    OX.tonic = 1;
    OX.scale = 2;
    oxide_note(61, 110);
    OX.voice = OX_SND_PIANO;
    OX.chord = OX_SINGLE;
    play(OX_FS / 2);
    assert(OX.live_peak > 0.01f);
    assert(OX.key_lights == ((1u << 7) | (1u << 10) | (1u << 14) | (1u << 17)));
    oxide_cc(64, 127);
    oxide_note(61, 0);
    play(256);
    for (int i = 0; i < 4; i++) assert(OX.pv[i].stage == 1 && OX.pv[i].tone.body);
    oxide_cc(64, 0);
    play(4 * OX_FS);
    for (int i = 0; i < 4; i++) assert(!OX.pv[i].stage);
    oxide_note(60, 110);
    play(1);
    assert(OX.pv[0].stage && !OX.pv[0].tone.body && OX.pv[0].d == sample);
    puts("PASS  queued choir seventh retains its sound and key; pedal releases it and piano reuses the voice");
}

static void harmony(void)
{
    uint32_t notes[4];
    reset();
    press(BTN_SEL);
    assert(ox_chord_notes(60, ox_harmony(&OX), notes) == 3);
    assert(notes[0] == 60 && notes[1] == 64 && notes[2] == 67);
    OX.scale = 2;
    press(BTN_SEL);
    assert(ox_chord_notes(61, ox_harmony(&OX), notes) == 4);
    assert(notes[0] == 60 && notes[1] == 63 && notes[2] == 67 && notes[3] == 70);
    press(BTN_SEL);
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
    press(BTN_SEL);
    oxide_note(60, 110);
    oxide_note(64, 95);
    press(BTN_SEL);
    play(256);
    OX.scale = 4;
    oxide_note(60, 0);
    play(256);
    for (uint32_t i = 0; i < OX_NPV; i++) {
        assert(OX.pv[i].stage == (i < 3 ? 2 : i < 6 ? 1 : 0));
    }
    oxide_note(64, 0);
    play(2 * OX_FS);
    for (uint32_t i = 0; i < OX_NPV; i++) assert(!OX.pv[i].stage);
    puts("PASS  overlapping chords release by trigger key through mode changes");
}

static void lights(void)
{
    const uint32_t triad = (1u << 7) | (1u << 11) | (1u << 14);  /* C4 E4 G4 */
    reset();
    OX.voice = OX_SND_REEDS;
    press(BTN_SEL);
    oxide_note(60, 105);
    play(OX_FS / 2);
    draw_keys();
    assert(panel_keys == triad);
    panel_keys = 0;
    draw_keys();        /* physical key state is refreshed on every scan */
    assert(panel_keys == triad);
    choose("Keys & Auto", "Key lights off");
    panel_keys = 0;
    draw_keys();
    assert(!panel_keys);
    oxide_note(60, 0);
    play(256);
    assert(!OX.key_lights);
    puts("PASS  held chord pitches light every scan and the menu silences the overlay");

    assert(OX.strikes[0] == triad);
    play(4 * OX_FS / 3);  /* right head meets the recorded attack at 1.81 s */
    assert(OX.key_lights == triad);
    play(OX_FS / 2);
    assert(!OX.key_lights);
    press(BTN_SEQ);
    play(OX_FS);
    assert(OX.state == OX_CAPTURE && !OX.strikes[0] && !OX.key_lights);
    puts("PASS  echoes follow recorded attacks and clear on a new tape");

    reset();
    OX.autoplay = 1;
    OX.ev[0] = (ox_ev_t){.note = 48, .sound = OX_SND_PIANO, .hold = 100, .vel = 80};
    OX.ev_n = 1;
    ox_record(&OX, 0);
    oxide_note(127, 108);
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
    press(BTN_LFO);
    for (uint32_t i = 0; i < 256; i++) OX.tape[i] = ox_pack(0.25f);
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
    oxide_ui(OX_TURN | ENC_SELECT, 1);
    assert(!strcmp(pop, "NEXT 3.5S"));
    oxide_ui(OX_TURN | ENC_PRESETS, 1);
    press(BTN_SEL);
    press(BTN_GLO);
    oxide_ui(OX_TURN | ENC_ALGORITHM, 7);
    oxide_ui(OX_TURN | ENC_KNOB4, 17);
    assert(!strcmp(pop, "TAIL 17S"));
    oxide_ui(OX_TURN | ENC_SELECT, -20);
    assert(!strcmp(pop, "ECHO OFF") && !OX.echo);
    oxide_ui(OX_BTN_UP | BTN_GLO, 0);
    assert(!lights_off && !focus && OX.space == 58 && OX.tail == 17);
    choose("Keys & Auto", "Key lights off");
    press(BTN_SAVE);
    memset(&OX, 0, sizeof OX);
    oxide_init(&host);
    assert(OX.chord == 1 && OX.tonic == 7u);
    assert(!OX.echo && OX.rec_on && lights_off && OX.tail == 17 && sizeof saved.a == 40u);
    puts("PASS  GLO turns leave the tape alone and SAVE restores lights, chord, key and tail");
    assert(OX.loop10 == 35 && OX.voice == OX_SND_TINES && !OX.autoplay);
    puts("PASS  fractional loop display, saved length and missing-bank fallback");

    reset();
    saved_size = sizeof saved.a;
    saved.a.voice = OX_SND_PAD;
    saved.a.rec_echo = 1;
    saved.a.chord = saved.a.tonic = saved.a.options = 0;
    oxide_init(&host);
    assert(OX.voice == OX_SND_PIANO && OX.echo == 100 && !lights_off && !OX.tail && !OX.chord && !OX.tonic && OX.rec_on);
    puts("PASS  legacy 40-byte settings default to lit keys, single notes and automatic decay");

    uint8_t bad[sizeof organ];
    memcpy(bad, organ, sizeof bad);
    memset(bad + 20, 255, 4);
    assert(!ox_set_bank(&OX, bad, sizeof bad));
    assert(!ox_set_bank(&OX, organ, sizeof organ - 1));
    assert(OX.ozone[0].d == organ + 28);
    puts("PASS  truncated banks and invalid loop points leave the active bank intact");
}

static void home_combo(uint32_t id)
{
    press(BTN_HOME);
    press(id);
    oxide_ui(OX_BTN_UP | id, 0);
    oxide_ui(OX_BTN_UP | BTN_HOME, 0);
}

static void tap(uint32_t id)
{
    press(id);
    oxide_ui(OX_BTN_UP | id, 0);
}

static void select_item(const char *label)
{
    uint32_t count = menu_open == TASKS ? COUNT(tasks) : tasks[menu_task].count;
    for (uint32_t i = 0; i < count; i++) {
        if (!strcmp(action_at(menu_row).title, label)) {
            tap(BTN_OCT_UP);
            return;
        }
        oxide_ui(OX_TURN | ENC_SELECT, 1);
    }
    fprintf(stderr, "Missing menu item: %s\n", label);
    assert(0);
}

static void choose(const char *task, const char *label)
{
    tap(BTN_HOME);
    assert(menu_open == TASKS);
    select_item(task);
    assert(menu_open == ITEMS);
    select_item(label);
    assert(!menu_open && !glo && !usb_hint);
}

static void input_level(int32_t clicks)
{
    press(BTN_GLO);
    oxide_ui(OX_TURN | ENC_PRESETS, clicks);
    oxide_ui(OX_BTN_UP | BTN_GLO, 0);
}

static void inputs(void)
{
    /* Compare the actual recorded waveforms, not just encoder values. */
    float energy[2] = {0};
    for (uint32_t quiet = 0; quiet < 2; quiet++) {
        reset();
        OX.voice = OX_SND_TINES;
        if (quiet) input_level(-15);
        OX.volume = 0;
        play(2048);
        oxide_note(60, 75);
        play(4096);
        assert(OX.input_peak > 0.001f && !OX.playback_peak && OX.recorded);
        assert(OX.gain_l < 0.001f && OX.monitor_l == 1.0f);
        for (uint32_t i = 512; i < OX.w; i++) {
            float s = ox_tape_read(&OX, i);
            energy[quiet] += s * s;
        }
    }
    assert(energy[1] > 0.055f * energy[0] && energy[1] < 0.08f * energy[0]);
    oxide_ui(OX_TURN | ENC_PRESETS, 1);
    input_level(-20);
    oxide_note(64, 100);
    play(512);
    assert(OX.pv[0].trim == 0.25f && OX.pv[1].trim == 0.0f);
    input_level(10);
    play(512);
    assert(OX.pv[0].trim == 0.25f && OX.pv[1].trim == 0.5f && !lights_off);
    puts("PASS  quarter-level overdub, independent held instruments and tape-only playback fader");

    combo(BTN_EDIT);
    oxide_ui(OX_TURN | ENC_SELECT, 5);
    oxide_ui(OX_TURN | ENC_KNOB1, -8);
    oxide_ui(OX_TURN | ENC_KNOB2, 12);
    oxide_ui(OX_TURN | ENC_KNOB3, 9);
    oxide_ui(OX_TURN | ENC_KNOB4, -25);
    oxide_note(64, 110);
    play(256);
    assert(OX.pv[2].tone.step < OX.pv[1].tone.step && OX.pv[2].tone.blend < OX.pv[1].tone.blend);
    assert(OX.pv[2].att < OX.pv[1].att && OX.pv[2].rel > OX.pv[1].rel);
    OX.pitch = -7;
    home_combo(BTN_EDIT);
    press(BTN_SAVE);
    reset();
    oxide_init(&host);
    assert(OX.voice == OX_SND_VIBES && OX.character == OX_BASINSKI && !OTHER.character);
    assert(ox_inputs[OX_SND_TINES].cut == 75 && ox_inputs[OX.voice].cut == 50);
    assert(ox_inputs[OX.voice].cents == -25 && ox_inputs[OX.voice].attack == 60);
    saved_size = V12_BYTES;
    reset();
    oxide_init(&host);
    assert(OX.pitch == -7 && !OX.volume && OX.voice == OX_SND_VIBES && !OX.character);
    assert(!ox_inputs[OX.voice].cut && !ox_inputs[OX.voice].cents);
    puts("PASS  patch edits affect new notes, SAVE restores both strips, v1.2 keeps neutral input");
}

static void tape_management(void)
{
    reset();
    OX.state = OTHER.state = OX_PLAY;
    OX.recorded = OTHER.recorded = OX.freeze = OTHER.freeze = 1;
    OX.age = 120u * OX_FS;
    for (uint32_t i = 0; i < OX.N; i++)
        snapshot[i] = OX.tape[i] = ox_pack(0.31f * ox_sin((float)(i % 40) / 40.0f));
    OTHER.tape[0] = ox_pack(0.4f);
    play(1024);
    assert(OX.playback_peak > 0.1f && !OX.input_peak);
    for (uint32_t c = 1; c < OX_CHARACTERS; c++) {
        home_combo(BTN_EDIT);
        play(4096);
        assert(OX.playing_character == c && OX.character_mix == 1.0f && !OTHER.character);
        assert(OX.playback_peak > 0.001f && OX.age == 120u * OX_FS);
    }
    home_combo(BTN_SEL);
    play(2048);
    assert(!OX.character && !OX.character_mix && !OX.chord && !OX.lock);
    assert(!memcmp((const void *)OX.tape, snapshot, OX.N) && OX.w == (1024 + 8 * 4096 + 2048) / 4);
    puts("PASS  all eight personalities and bypass preserve frozen samples, age and running head");

    home_combo(BTN_ENV);
    assert(pedal_down && !arm_until && OX.recorded);
    home_combo(BTN_ENV);
    assert(!pedal_down && !arm_until && OX.recorded);
    choose("Record / erase", "Clear tape");
    assert(arm_until && OX.recorded);
    combo(BTN_PLAY);
    assert(!arm_until && focus);
    choose("Record / erase", "Clear tape");
    assert(arm_until && OX.recorded);
    OX.bleed = OX.ghost = 100;
    oxide_note(64, 120);
    tap(BTN_OCT_UP);
    uint32_t head = OTHER.w;
    play(4096);
    assert(!arm_until && !OX.recorded && !OX.autoplay && OX.rec_on && !OX.bleed);
    assert(!ox_tape_read(&OX, 0) && OTHER.w > head && !memcmp((const void *)OTHER.tape, snapshot, OTHER.N));
    puts("PASS  switching decks cancels clear; confirmed clear leaves the other recording playing");

    ambience = 80;
    OX.voice = OX_SND_STRINGS;
    oxide_note(60, 110);
    press(BTN_ENV);
    play(OX_FS);
    combo(BTN_LFO);
    journey = OX.seq_queued = OTHER.seq_queued = 1;
    head = OTHER.w;
    home_combo(BTN_ARP);
    play(4096);
    for (uint32_t i = 0; i < 512; i++) assert(!block[i]);
    assert(!journey && !MASTER.hold_room && !ambience && !pedal_down && !OX.motor && !OTHER.motor);
    assert(!OX.seq_queued && !OTHER.seq_queued && OTHER.w == head && OX.recorded && OTHER.recorded);
    press(BTN_PLAY);
    play(OX_FS);
    assert(OX.motor && !OTHER.motor && OTHER.w == head);
    puts("PASS  stop all silences both decks, sustained keys, Journey, AIR and held room without clearing");
}

static void studio_controls(void)
{
    reset();
    combo(BTN_EDIT);
    oxide_ui(OX_TURN | ENC_KNOB1, -12);
    oxide_ui(OX_TURN | ENC_KNOB2, 20);
    oxide_ui(OX_TURN | ENC_SELECT, 1);
    oxide_ui(OX_TURN | ENC_KNOB1, 10);
    oxide_ui(OX_TURN | ENC_KNOB4, 8);
    oxide_ui(OX_TURN | ENC_SELECT, 1);
    oxide_ui(OX_TURN | ENC_KNOB1, OX_MEMORY);
    assert(!OX.lock && OX.pitch == -12 && OX.wow == 40 && OX.style == OX_MEMORY);
    press(BTN_SAVE);
    reset();
    oxide_init(&host);
    assert(OX.pitch == -12 && OX.ghost == 50 && OX.dissolve == 40 && !OTHER.pitch);
    OX.state = OX_PLAY;
    OX.freeze = 1;
    play(OX_FS);
    uint32_t steps = OX.tape_steps;
    play(2 * OX_FS);
    assert(OX.tape_steps - steps == OX_FS / 4u && OX.speed_ratio == 0.5f);
    OX.pitch = -24;
    play(OX_FS);
    steps = OX.tape_steps;
    play(4 * OX_FS);
    assert(OX.tape_steps - steps == OX_FS / 4u && OX.speed_ratio == 0.25f);
    saved_size = DUAL_BYTES;
    saved.level[1] = 45;
    reset();
    oxide_init(&host);
    assert(OTHER.volume == 45 && !OX.pitch && OX.density == 50);
    puts("PASS  studio controls, saved motor settings, half and quarter speed and 84-byte migration");

    reset();
    OX.state = OX_PLAY; OX.recorded = 1; OX.ghost = 60;
    OX.w = OX.N - 1u;
    OX.tape[0] = ox_pack(0.5f);
    OX.tape[OX.N + 1u] = ox_pack(0.9f);
    OX.loop10 = 60;
    press(BTN_SEQ);
    play(8);
    assert(OX.state == OX_CAPTURE && OX.recorded && ox_tape_read(&OX, 0) > 0.2f);
    play(3 * OX_FS + 8);
    assert(ox_tape_read(&OX, 3 * OX_FS / 4u + 1u) == 0.0f);
    puts("PASS  GHOST keeps a trace across SEQ without exposing stale samples on a longer loop");

    reset();
    OX.state = OX_PLAY; OX.freeze = OX.recorded = 1;
    for (uint32_t i = 0; i < OX.N; i++) OX.tape[i] = ox_pack(0.30f);
    OTHER.bleed = 100;
    play(4096);
    assert(OTHER.recorded && ox_tape_read(&OTHER, 500) > 0.04f);
    OTHER.freeze = OTHER.state = 1;
    uint8_t before = OTHER.tape[OTHER.w];
    play(32);
    assert(OTHER.tape[OTHER.w - 8u] == before);
    press(BTN_LFO);
    press(BTN_HOME);
    press(BTN_LFO);
    play(4096);
    oxide_ui(OX_BTN_UP | BTN_LFO, 0);
    oxide_ui(OX_BTN_UP | BTN_HOME, 0);
    assert(!OX.erase && ox_tape_read(&OX, OX.w - 2u) < 0.03f);
    puts("PASS  BLEED transfers sound into the other tape, respects freeze and releases the eraser");
}

static void phrases(void)
{
    reset();
    OX.autoplay = 1;
    for (int32_t style = 1; style < OX_STYLES; style++) {
        OX.style = style;
        for (int32_t density = 0; density <= 100; density += 5) {
            OX.density = density;
            OX.mutation = 100;
            OX.tension = density;
            ox_compose(&OX);
            assert(OX.ev_n && OX.ev_n <= OX_MAXEV);
            for (uint32_t i = 0; i < OX.ev_n; i++) {
                ox_ev_t e = OX.ev[i];
                assert(!i || e.start >= OX.ev[i - 1u].start);
                assert(e.hold && e.start + e.hold < OX.N * OX.dec && e.note < 128);
            }
            ox_ev_t score[OX_MAXEV];
            memcpy(score, OX.ev, sizeof score);
            OX.lock = 1;
            ox_compose(&OX);
            assert(!memcmp(score, OX.ev, OX.ev_n * sizeof score[0]));
            OX.lock = 0;
        }
    }
    OX.style = OX_MEMORY;
    ox_compose(&OX);
    uint32_t count = OX.ev_n;
    ox_compose(&OX);
    assert(OX.ev_n == count - 1);
    OTHER.style = OX_CANON;
    OTHER.autoplay = 1;
    OTHER.tension = 0;
    ox_compose(&OTHER);
    assert(OTHER.mode == OX.mode && OTHER.root == OX.root);
    for (uint32_t i = 0; i < OTHER.ev_n; i++) assert(OTHER.ev[i].note == OX.ev[i].note);
    puts("PASS  twelve scores at every density, phrase lock, gradual forgetting and harmonic canon");
}

static void musical_memory(void)
{
    reset();
    OX.voice = OX_SND_HARP;
    OX.rec_on = 0;
    ox_note(&OX, 70, 90);
    assert(!OX.current.count);
    OX.rec_on = 1;
    ox_note(&OX, 60, 98);
    play(OX_FS / 4u);
    ox_note(&OX, 64, 87);
    play(OX_FS / 2u);
    ox_note(&OX, 67, 82);
    press(BTN_SEQ);
    press(BTN_SEQ);
    play(3u * OX_FS - 3u * OX_FS / 4u);
    assert(OX.current.count == 3 && !OX.past_n && OX.state == OX_PLAY);
    press(BTN_SEQ);
    play(3u * OX_FS);
    assert(OX.past_n == 1 && !OX.current.count);
    ox_note(&OX, 72, 90);
    OX.style = OX_RECALL;
    OX.voice = OX_SND_VIBES;
    OX.tension = OX.mutation = 0;
    OX.tonic = 3; /* D major */
    OX.loop10 = 160;
    press(BTN_ARP);
    press(BTN_SEQ);
    play(3u * OX_FS);
    assert(OX.past_n == 2 && OX.ev_n == 3 && OX.dec == 8u);
    assert(OX.ev[0].note == 62 && OX.ev[1].note == 66 && OX.ev[2].note == 69);
    assert(OX.ev[0].sound == OX_SND_VIBES);
    assert(OX.ev[1].start - OX.ev[0].start < OX.ev[2].start - OX.ev[1].start);
    assert(OX.ev[2].start > 12u * OX_FS && OX.ev[2].start + OX.ev[2].hold < 16u * OX_FS);
    puts("PASS  RECALL skips unrecorded keys, survives SEQ cancellation and revoices an older rhythm on LP");

    OTHER.style = OX_DIALOGUE;
    OTHER.autoplay = 1;
    OTHER.tension = OTHER.mutation = 0;
    ox_compose(&OTHER);
    assert(OTHER.ev_n == 3 && OTHER.ev[0].note == 62 && OTHER.ev[2].note == 62);
    assert(OTHER.ev[0].start > OTHER.N * OTHER.dec / 2u);
    OTHER.lock = 1;
    ox_note(&OX, 74, 90);
    ox_compose(&OTHER);
    assert(OTHER.ev_n == 3 && OTHER.ev[0].note == 62);
    OTHER.lock = 0;
    ox_compose(&OTHER);
    assert(OTHER.ev_n == 1 && OTHER.ev[0].note == 74);
    ox_note(&OTHER, 65, 90);
    OX.style = OX_DIALOGUE;
    OX.tonic = 0;
    ox_compose(&OX);
    assert(OX.ev_n == 1 && OX.ev[0].note == 65 && OX.ev[0].start < OX.N * OX.dec / 2u);
    ox_import(&OX, 0, OX_DEC);
    assert(!OX.past_n && !OX.current.count && !OX.inspiration.count);
    puts("PASS  DIALOGUE answers planned and played notes in both directions, EDIT keeps its source, clear forgets");
}

static void emotions(void)
{
    reset();
    combo(BTN_EDIT);
    oxide_ui(OX_TURN | ENC_SELECT, 6);
    for (uint32_t i = 0; i < 4; i++) oxide_ui(OX_TURN | (ENC_KNOB1 + i), 7 + (int32_t)i);
    assert(OX.nostalgia == 70 && OX.remoteness == 80 && OX.fragility == 90 && OX.loneliness == 100);
    assert(!OTHER.nostalgia && !OTHER.loneliness);
    press(BTN_SAVE);
    reset();
    oxide_init(&host);
    assert(OX.nostalgia == 70 && OX.remoteness == 80 && OX.fragility == 90 && OX.loneliness == 100);
    OX.autoplay = 1;
    OX.style = OX_DECEMBER;
    ox_compose(&OX);
    assert(OX.ev_n == 1);
    OX.state = OX.recorded = OX.freeze = 1;
    for (uint32_t i = 0; i < OX.N; i++)
        snapshot[i] = OX.tape[i] = ox_pack(0.39f * ox_sin((float)(i % 40) / 40.0f));
    play(OX_FS);
    assert(OX.playback_peak < 0.21f && OX.playback_peak > 0.0f);
    OX.nostalgia = OX.remoteness = OX.fragility = OX.loneliness = 0;
    play(OX_FS);
    for (uint32_t i = 0; i < 4; i++) assert(OX.mood[i] == 0.0f);
    assert(OX.playback_peak > 0.3f && !OX.age && OX.w == OX_FS / 2u);
    assert(!memcmp((const void *)OX.tape, snapshot, OX.N));
    saved_size = V12_BYTES;
    reset();
    oxide_init(&host);
    assert(!OX.nostalgia && !OX.remoteness && !OX.fragility && !OX.loneliness);
    puts("PASS  FEEL saves per deck, leaves room in AUTO, fades to bypass and protects frozen tape and legacy settings");
}

static void printing(void)
{
    reset();
    OX.state = OX.recorded = OX.freeze = 1;
    for (uint32_t i = 0; i < OX.N; i++)
        OX.tape[i] = ox_pack(0.31f * ox_sin((float)(i % 40) / 40.0f));
    home_combo(BTN_FX);
    home_combo(BTN_FX);
    play(512);
    finish_bounce();
    assert(OTHER.reverse && OTHER.N == OX.N && !memcmp((void *)OX.tape, (void *)OTHER.tape, OX.N));
    combo(BTN_PLAY);
    OX.pitch = -12;
    OX.dec = 8;
    play(OX_FS);
    home_combo(BTN_REC);
    assert(!bounce && arm_until && armed == WET);
    home_combo(BTN_REC);
    assert(bounce == WET_LAP);
    play(2048 + 12 * OX_FS - 16);
    assert(bounce == WET_LAP && remaining == 1);
    play(16);
    assert(bounce == WET_DONE && !remaining);
    finish_bounce();
    assert(!bounce && OX.recorded && !OTHER.recorded && OTHER.rec_on && !OX.echo);
    uint32_t changed = 0;
    for (uint32_t i = 0; i < OX.N; i++) {
        if (ox_absf(ox_tape_read(&OX, i)) > 0.01f) changed++;
    }
    assert(changed > OX.N / 2);
    puts("PASS  mirror, then one exact wet lap in reverse at half speed on LP; reusable source");
    combo(BTN_LFO);
    assert(MASTER.hold_room);
    OX.motor = OTHER.motor = 0;
    play(3 * OX_FS);
    float energy = 0.0f, after = 0.0f;
    for (uint32_t i = 0; i < 18638; i++) energy += room.rv_buf[i] * room.rv_buf[i];
    play(6 * OX_FS);
    for (uint32_t i = 0; i < 18638; i++) after += room.rv_buf[i] * room.rv_buf[i];
    assert(energy > 0.001f && after > 0.97f * energy && after < 1.03f * energy);
    puts("PASS  held reverb preserves tank energy independently of both stopped tapes");
}

static void long_form(void)
{
    reset();
    assert(!journey);
    interval = 1;
    profile = 2;
    combo(BTN_ARP);
    assert(!journey && arm_until);
    combo(BTN_ARP);
    assert(journey && !stage);
    uint32_t prints = 0;
    for (uint32_t second = 1; second <= 100 && chapter < 2; second++) {
        play(OX_FS);
        if (bounce == WET_DONE) { finish_bounce(); prints++; }
        if (!bounce) journey_tick(clock_ms() + second * 1000u);
    }
    assert(prints == 2 && chapter == 2);
    combo(BTN_ARP);
    assert(!journey && !OX.seq_queued && !OTHER.seq_queued);
    puts("PASS  autonomous chapter performs two wet prints, starts again and stops on command");
}

static void endless(void)
{
    reset();
    press(BTN_HOME);
    oxide_ui(OX_TURN | ENC_ALGORITHM, 10);
    oxide_ui(OX_TURN | ENC_KNOB1, -6);
    oxide_ui(OX_BTN_UP | BTN_HOME, 0);
    assert(profile == ENDLESS && interval == 1);
    OX.voice = OX_SND_HARP;
    ox_note(&OX, 60, 90);
    play(OX_FS / 2);
    ox_note(&OX, 63, 90);
    play(OX_FS);
    ox_note(&OX, 67, 90);
    play(7u * OX_FS / 2u);
    combo(BTN_ARP);
    assert(!journey && arm_until && !OX.seq_queued);
    combo(BTN_ARP);
    assert(journey && OX.seq_queued && !OTHER.seq_queued && OX.autoplay == OX_SEED);
    press(BTN_SAVE);
    assert(saved.profile == ENDLESS && !saved.a.autoplay && !saved.b.autoplay);
    combo(BTN_PLAY);
    press(BTN_LFO);
    OTHER.life = 1;
    OTHER.age = 60u * OX_FS;
    play(4u * OX_FS);
    assert(OTHER.seq_queued && OTHER.state == OX_PLAY && !OTHER.auto_due && !OTHER.past_n);
    press(BTN_SEQ);
    assert(!journey && !OTHER.seq_queued && !OX.seq_queued && !OTHER.autoplay);
    play(3u * OX_FS);
    assert(!OTHER.past_n && OTHER.current.count == 3);
    puts("PASS  ENDLESS confirmation, frozen partner blocks a queued wrap and SEQ cancels from either deck");

    combo(BTN_PLAY);
    combo(BTN_ARP);
    combo(BTN_ARP);
    uint32_t now = 0xfffff000u, changes = 0, returns = 0, last = 7, previous = palette;
    endless_last = now; /* run across the 32-bit uptime wrap */
    for (uint32_t t = 0; t < 2500 && chapter < 3; t++) {
        play(OX_FS / 5u);
        now += 200u;
        journey_tick(now);
        assert(!bounce && journey && !OX.auto_due && !OTHER.auto_due);
        assert(OX.state == OX_PLAY || OTHER.state == OX_PLAY);
        assert(!OX.seq_queued || !OTHER.seq_queued);
        if (stage != last) {
            assert(stage == ((last + 1u) & 7u) && decks[stage & 1u].seq_queued);
            if (!stage && changes) assert(palette != previous);
            previous = palette;
            last = stage;
            changes++;
        }
        if (stage == 0 && chapter == 1 && OX.state == OX_PLAY && !OX.seq_queued && !OX.autoplay &&
            endless_left > 9500u) {
            uint32_t left = endless_left;
            press(BTN_PLAY);
            now += 80000u;
            journey_tick(now);
            assert(left == endless_left);
            press(BTN_PLAY);
        }
        if (stage == 6 && OX.state == OX_CAPTURE && returns < chapter) {
            assert(OX.ev_n == 3 && OX.ev[0].note == 60 && OX.ev[1].note == 63 && OX.ev[2].note == 67);
            assert(OX.ev[2].start - OX.ev[1].start > OX.ev[1].start - OX.ev[0].start);
            assert(chapter == 1 || OX.past_n == 4);
            returns++;
        }
    }
    assert(chapter == 3 && changes == 17 && returns == 2);
    puts("PASS  ENDLESS alternates reels across clock rollover; two refrains retain live chromatic notes beyond four takes");
    for (uint32_t i = 0; OX.seq_queued && i < 10; i++) play(OX_FS);
    assert(OX.state == OX_CAPTURE);
    combo(BTN_ARP);
    play(8u * OX_FS);
    assert(!journey && !OX.autoplay && !OTHER.autoplay && OX.state == OX_PLAY && OX.current.count);
    reset();
    oxide_init(&host);
    assert(profile == ENDLESS && !journey && !OX.autoplay && !OTHER.autoplay);
    combo(BTN_ARP);
    combo(BTN_ARP);
    press(BTN_ARP);
    assert(!journey && !OX.autoplay && !OTHER.autoplay);
    combo(BTN_ARP);
    combo(BTN_ARP);
    home_combo(BTN_ARP);
    assert(!journey && !OX.motor && !OTHER.motor && !OX.seq_queued && !OTHER.seq_queued);
    puts("PASS  ENDLESS stop finishes the current take, SAVE never auto-starts, HOME + ARP still silences both decks");
}

static void performance(void)
{
    reset();
    OX.state = OX.recorded = OX.freeze = 1;
    for (uint32_t i = 0; i < OX.N; i++) OX.tape[i] = ox_pack(i < OX.N / 2u ? 0.3f : -0.3f);
    press(BTN_HOME);
    oxide_ui(OX_TURN | ENC_KNOB2, 1);
    oxide_ui(OX_TURN | ENC_KNOB3, 70);
    oxide_ui(OX_BTN_UP | BTN_HOME, 0);
    play(OX_FS);
    assert(OX.fragment_mix == 1.0f && OX.w == OX_FS / 4u);
    for (uint32_t i = 0; i < 256; i++) assert(room.bus[i][0] < 0.01f);
    home_combo(BTN_SEQ);
    play(4096);
    assert(solo == 1 && OTHER.gain_l < 0.001f && OTHER.w > 0);
    home_combo(BTN_SEQ);
    assert(!solo && !OX.seq_queued);
    for (uint32_t i = 0; i < OX.N; i++)
        assert(OX.tape[i] == ox_pack(i < OX.N / 2u ? 0.3f : -0.3f));
    puts("PASS  splice isolates a fragment without moving the reels or damaging a frozen take; solo keeps time");
    for (int32_t shift = -100; shift <= 100; shift += 200) {
        uint32_t crossings = 0;
        float prev = 0;
        for (uint32_t i = 0; i < 18432u; i++) {
            float y = ox_shift(ox_sin((float)(i % 128u) / 128.0f), shift);
            halo.write++;
            if (i >= 2048u && y > 0.0f && prev <= 0.0f) crossings++;
            prev = y;
        }
        assert(crossings == (shift > 0 ? 256u : 64u));
    }
    puts("PASS  shimmer and abyss transpose the room send one octave in either direction");
}

static void sessions(void)
{
    reset();
    uint8_t cmd[5 + sizeof(session_t)] = {'S', 1, 2, 3, 4};
    uint8_t reply[272], data[265] = {'F', 1, 2, 3, 4};
    uint8_t edit[] = {'V', 9, (uint8_t)-37};
    uint32_t len = 0;
    assert(session_data(cmd, 5, reply, &len) == 9 && !export_token);
    ox_import(&MASTER, 11025, OX_DEC);
    ox_import(&OTHER, 11026, 2 * OX_DEC);
    MASTER.w = 452;
    MASTER.reverse = 1;
    MASTER.pitch = -12;
    OTHER.freeze = 1;
    OTHER.character = OX_VHS;
    OTHER.age = 20000;
    ox_inputs[OX_SND_CHOIR].cut = 64;
    for (uint32_t i = 0; i < 22051; i++) {
        snapshot[i] = (uint8_t)(i * 13);
        if (i < 11025) MASTER.tape[i] = snapshot[i];
        else OTHER.tape[i - 11025] = snapshot[i];
    }
    assert(!mixer(edit, sizeof edit, reply, &len) && OTHER.pan == -37);
    uint8_t query[] = {'M', 1, 2, 3, 4, 2};
    assert(!mixer(query, 5, reply, &len) && len == 40);
    edit[1] = 42; edit[2] = 71;
    assert(mixer(edit, 3, reply, &len) == 3 && !OTHER.remoteness);
    edit[2] = 70;
    assert(!mixer(edit, 3, reply, &len) && OTHER.remoteness == 70);
    edit[1] = 40; edit[2] = OX_RECALL;
    assert(!mixer(edit, 3, reply, &len) && MASTER.style == OX_RECALL);
    assert(!mixer(query, 6, reply, &len) && len == 50 && reply[46] == 70 && reply[44] == OX_RECALL);
    edit[1] = 13;
    edit[2] = 99;
    assert(mixer(edit, sizeof edit, reply, &len) && OTHER.character == OX_VHS);
    edit[2] = 2;
    OTHER.seq_queued = 1;
    assert(session_data(cmd, 5, reply, &len) == 9 && OTHER.seq_queued);
    OTHER.seq_queued = 0;
    assert(!session_data(cmd, 5, reply, &len) && len == 268);
    memcpy(cmd + 5, reply + 4, sizeof session);
    assert(MASTER.protected_tape && OTHER.protected_tape);
    assert(mixer(edit, sizeof edit, reply, &len) == 8);
    play(4096);
    assert(MASTER.w != 452);
    for (uint32_t at = 0; at < 22051; at += 256) {
        memcpy(data + 5, &at, 4);
        assert(!session_data(data, 9, reply, &len));
        assert(len == 8 + (22051 - at > 256 ? 256 : 22051 - at));
        assert(!memcmp(reply + 8, snapshot + at, len - 8));
    }
    cmd[0] = 'X';
    assert(!read_tape(cmd, 5, reply, &len) && !export_token);
    assert(!MASTER.protected_tape && !OTHER.protected_tape);
    puts("PASS  two-deck snapshot protects moving reels, rejects queued replacements and blocks concurrent mixer edits");

    cmd[0] = 'U';
    cmd[5] ^= 1;
    assert(session_data(cmd, sizeof cmd, reply, &len) && !export_token);
    cmd[5] ^= 1;
    assert(!session_data(cmd, sizeof cmd, reply, &len));
    data[0] = 'W';
    assert(session_data(data, sizeof data, reply, &len)); /* gap */
    memset(data + 5, 0, 4);
    data[1] = 9;
    assert(session_data(data, sizeof data, reply, &len)); /* wrong token */
    data[1] = 1;
    assert(!session_data(data, sizeof data, reply, &len));
    cmd[0] = 'C';
    assert(session_data(cmd, 5, reply, &len) && session_mode == SESSION_WRITE);
    oxide_ui(OX_BTN_DOWN | BTN_SEQ, 0);
    assert(!session_mode && !export_token && !MASTER.recorded && OTHER.recorded);
    for (uint32_t i = 0; i < OTHER.N; i++) assert(OTHER.tape[i] == snapshot[i + 11025]);
    puts("PASS  invalid, out-of-order and cancelled session uploads never play partial data or clear untouched B");

    cmd[0] = 'U';
    assert(!session_data(cmd, sizeof cmd, reply, &len));
    OTHER.character = 0;
    OTHER.remoteness = MASTER.style = 0;
    OTHER.pan = 0;
    ox_inputs[OX_SND_CHOIR].cut = 0;
    for (uint32_t at = 0; at < 22051; at += 256) {
        uint32_t count = 22051 - at > 256 ? 256 : 22051 - at;
        memcpy(data + 5, &at, 4);
        memcpy(data + 9, snapshot + at, count);
        assert(!session_data(data, count + 9, reply, &len));
        assert(!session_data(data, count + 9, reply, &len));
    }
    cmd[0] = 'C';
    assert(!session_data(cmd, 5, reply, &len) && !session_mode);
    assert(!session_data(cmd, 5, reply, &len)); /* lost final acknowledgement */
    assert(MASTER.w == 452 && MASTER.reverse && MASTER.pitch == -12 && MASTER.speed_ratio == 0.5f);
    assert(OTHER.freeze && OTHER.age == 20000 && OTHER.character == OX_VHS && OTHER.pan == -37);
    assert(OTHER.remoteness == 70 && MASTER.style == OX_RECALL);
    assert(ox_inputs[OX_SND_CHOIR].cut == 64 && OTHER.dec == 2 * OX_DEC);
    for (uint32_t i = 0; i < MASTER.N; i++) assert(MASTER.tape[i] == snapshot[i]);
    for (uint32_t i = 0; i < OTHER.N; i++) assert(OTHER.tape[i] == snapshot[i + 11025]);
    play(8192);
    puts("PASS  session restores both tapes byte-for-byte, transport, speed, wear, personality, pan and shared inputs");
}

/* The loudest sample of the next frames, and optionally the biggest step between two. */
static int32_t loudest(uint32_t frames, int32_t *step)
{
    int32_t peak = 0, last = 0, jump = 0;
    for (uint32_t at = 0; at < frames; at += 256u) {
        memset(block, 0, sizeof block);
        oxide_render(block, 256);
        for (uint32_t i = 0; i < 256u; i++) {
            int32_t x = block[2u * i], d = x - last;
            if (x < 0 ? -x > peak : x > peak) peak = x < 0 ? -x : x;
            if ((at || i) && (d < 0 ? -d > jump : d > jump)) jump = d < 0 ? -d : d;
            last = x;
        }
    }
    if (step) *step = jump;
    return peak;
}

static void clean_sound(void)
{
    reset();
    OX.space = 0;
    OX.grit = 30;
    OX.state = OTHER.state = OX_PLAY;
    play(OX_FS);
    assert(!loudest(OX_FS, 0));                 /* two blank tapes: nothing, not even with DIRT up */
    OX.recorded = OTHER.recorded = 1;           /* recorded silence is where the hiss lives */
    play(OX_FS / 4);
    int32_t hiss = loudest(OX_FS, 0);
    assert(hiss > 10);
    choose("Tape", "Clean sound");
    assert(!strcmp(pop, "CLEAN SOUND") && OX.stock == OX_CLEAN && OTHER.stock == OX_CLEAN);
    play(OX_FS);
    assert(!loudest(OX_FS, 0));
    printf("PASS  CLEAN silences both tapes (was %d of 32767); blank tapes never hiss\n", (int)hiss);

    for (uint32_t i = 0; i < OX.N; i++)
        snapshot[i] = OX.tape[i] = ox_pack(0.31f * ox_sin((float)(i % 40) / 40.0f));
    OX.wear = 100;
    OX.life = 1;
    OX.age = 59u * OX_FS;
    ox_record(&OX, 1);
    play(OX.N * OX.dec * 3u);
    for (uint32_t i = 0; i < OX.N; i++) assert(OX.tape[i] == snapshot[i]);
    OX.voice = OX_SND_HARP;                     /* the host's piano sample is silent */
    oxide_note(60, 120);
    play(OX_FS / 4);
    oxide_note(60, 0);
    uint32_t changed = 0;
    play(OX.N * OX.dec);
    for (uint32_t i = 0; i < OX.N; i++) changed += OX.tape[i] != snapshot[i];
    assert(changed && changed < OX.N);          /* overdubs land; the rest of the loop is untouched */
    puts("PASS  a CLEAN loop survives three worn-out laps byte for byte and still takes overdubs");

    press(BTN_SAVE);
    reset();
    oxide_init(&host);
    assert(OX.stock == OX_CLEAN && OTHER.stock == OX_CLEAN);
    choose("Tape", "Worn tape sound");
    assert(OX.stock == OX_CLASSIC && OTHER.stock == OX_CLASSIC);
    OX.stock = OX_FERRIC;
    choose("Tape", "Clean sound");
    choose("Tape", "Worn tape sound");
    assert(OX.stock == OX_FERRIC && OTHER.stock == OX_CLASSIC);
    puts("PASS  SAVE keeps CLEAN; turning it off brings each tape's own stock back");
}

static void quick_switch(void)
{
    reset();
    OX.state = OTHER.state = OX_PLAY;
    tap(BTN_GLO);
    assert(focus == 1 && !strcmp(pop, "TAPE B") && !lights_off && !glo && OX.motor && OTHER.motor);
    tap(BTN_GLO);
    assert(focus == 0 && !strcmp(pop, "TAPE A"));
    combo(BTN_PLAY);                            /* the old shortcut, and only one switch for it */
    assert(focus == 1);
    combo(BTN_PLAY);
    press(BTN_GLO);
    oxide_ui(OX_TURN | ENC_KNOB1, 1);
    oxide_ui(OX_BTN_UP | BTN_GLO, 0);
    assert(focus == 0 && OX.stock == OX_FERRIC);
    oxide_note(60, 110);
    play(256);
    tap(BTN_GLO);
    oxide_note(60, 0);
    play(OX_FS * 2u);
    for (uint32_t i = 0; i < OX_NPV; i++) assert(!decks[0].pv[i].stage && !decks[1].pv[i].stage);
    tap(BTN_GLO);
    OX.recorded = OTHER.recorded = 1;
    combo(BTN_REC);
    assert(arm_until && armed == DRY);
    tap(BTN_GLO);
    assert(focus == 1 && !arm_until);
    combo(BTN_REC);
    assert(arm_until && !bounce);               /* asks again, naming the new destination */
    puts("PASS  tapping GLO switches tapes, never strands a held key and cancels an armed mix");
}

static uint32_t sounding(void)
{
    uint32_t n = 0;
    for (uint32_t d = 0; d < 2; d++)
        for (uint32_t i = 0; i < OX_NPV; i++) n += decks[d].pv[i].stage != 0;
    return n;
}

static void voice_budget(void)
{
    reset();
    OX.space = OTHER.space = 0;
    OX.voice = OTHER.voice = OX_SND_STRINGS;
    OX.chord = OTHER.chord = 2;                 /* sevenths: four voices a key */
    ox_record(&OX, 0);
    ox_record(&OTHER, 0);
    press(BTN_ENV);
    for (uint32_t k = 0; k < 4; k++) {
        oxide_note(53 + 3 * k, 100);
        play(2048);
        oxide_note(53 + 3 * k, 0);
        play(2048);
        assert(sounding() <= OX_POLYPHONY);
    }
    tap(BTN_GLO);
    oxide_note(60, 100);
    play(256);
    uint32_t fresh = 0;
    for (uint32_t i = 0; i < OX_NPV; i++) fresh += OX.pv[i].stage == 1 && OX.pv[i].held;
    assert(fresh == 4 && sounding() == OX_POLYPHONY); /* the whole new chord speaks; A gives up its oldest tails */
    for (uint32_t k = 1; k < 5; k++) {
        oxide_note(60 + 2 * k, 100);
        play(512);
        assert(sounding() <= OX_POLYPHONY);
    }
    puts("PASS  both tapes share one voice budget and a new chord never steals from itself");

    /* Taking a sounding voice must not click. One loud low note among silent
     * ones, taken at eight points of its cycle; compare with its own slope. */
    int32_t natural = 0, stolen = 0;
    for (uint32_t phase = 0; phase < 8; phase++) {
        int32_t step;
        reset();
        OX.space = OX.grit = 0;
        OX.voice = OX_SND_CHOIR;
        ox_record(&OX, 0);
        for (uint32_t k = 0; k < OX_NPV; k++) {
            oxide_note(36 + k, 100);
            play(16);
            if (k) OX.pv[k].gain = 0.002f;      /* at zero the slot would be freed */
        }
        play(OX_FS + 85u * phase);
        loudest(2048, &step);
        if (step > natural) natural = step;
        int32_t before = block[2u * 255u];
        ox_inputs[OX_SND_CHOIR].attack = 100;   /* the thief itself fades in unheard */
        oxide_note(76, 1);
        memset(block, 0, sizeof block);
        oxide_render(block, 256);
        for (uint32_t i = 0; i < 256u; before = block[2u * i++]) {
            step = block[2u * i] - before;
            if (step < 0) step = -step;
            if (step > stolen) stolen = step;
        }
        assert(OX.pv[0].key == 76);
    }
    printf("      largest step: stolen %d, the note itself %d\n", (int)stolen, (int)natural);
    assert(stolen < 3 * natural);
    puts("PASS  a stolen voice fades instead of clicking");
}

static void navigation(void)
{
    reset();
    int32_t length = OX.loop10;
    tap(BTN_HOME);
    oxide_ui(OX_TURN | ENC_SELECT, 100);
    play(4096);
    assert(menu_open && menu_row == COUNT(tasks) - 1 && OX.w && OX.loop10 == length);
    tap(BTN_OCT_UP);
    int32_t wear = OX.wear;
    oxide_ui(OX_TURN | ENC_KNOB2, 10);
    assert(menu_open == ITEMS && OX.wear == wear);
    tap(BTN_OCT_DOWN);
    assert(menu_open == TASKS && menu_row == COUNT(tasks) - 1);
    tap(BTN_HOME);
    assert(!menu_open && !OX.freeze && !OX.lock);
    tap(BTN_HOME);
    select_item("Record / erase");
    oxide_ui(OX_TURN | ENC_SELECT, 3);
    tap(BTN_EDIT);
    assert(!menu_open && !arm_until && OX.lock);
    tap(BTN_EDIT);
    press(BTN_HOME);
    test_ms += 600;
    oxide_ui(OX_BTN_UP | BTN_HOME, 0);
    press(BTN_GLO);
    test_ms += 600;
    oxide_ui(OX_BTN_UP | BTN_GLO, 0);
    assert(!lights_off && !focus && !menu_open);     /* holding GLO to read the list switches nothing */
    home_combo(BTN_PLAY);
    assert(OX.mute && !menu_open);
    choose("Mix & effects", "Unmute tape");
    choose("Tape", "Freeze tape");
    assert(!OX.mute && OX.freeze && !ox_recording(&OX) && !OX.lock);
    choose("Record / erase", "Record keys");
    assert(ox_recording(&OX));
    choose("Tape", "Resume wear");
    choose("Tape", "Switch to tape B");
    assert(focus && !OTHER.freeze && !lights_off && !OTHER.lock);
    tap(BTN_HOME);
    select_item("Studio knobs");
    oxide_ui(OX_TURN | ENC_SELECT, 6);
    oxide_ui(OX_TURN | ENC_KNOB4, 3);
    assert(studio && page == 6 && OX.loneliness == 30 && OTHER.loneliness == 0);
    oxide_ui(OX_TURN | ENC_SELECT, 1);
    oxide_ui(OX_TURN | ENC_KNOB1, -3);
    oxide_ui(OX_TURN | ENC_KNOB2, -2);
    oxide_ui(OX_TURN | ENC_KNOB3, -9);
    assert(OX.volume == 85 && OX.pan == -10 && ox_inputs[OX.voice].cut == 45);
    oxide_ui(OX_TURN | ENC_SELECT, 1);
    oxide_ui(OX_TURN | ENC_KNOB1, 2);
    assert(OX.stock == 2 && !OTHER.stock);
    oxide_ui(OX_TURN | ENC_SELECT, 1);
    oxide_ui(OX_TURN | ENC_KNOB1, 4);
    oxide_ui(OX_TURN | ENC_KNOB4, 22);
    assert(OX.fragment == 4 && MASTER.tail == 22);
    oxide_ui(OX_TURN | ENC_SELECT, 100);
    oxide_ui(OX_TURN | ENC_KNOB1, 6);
    oxide_ui(OX_TURN | ENC_KNOB2, -4);
    assert(profile == ENDLESS && interval == 2 && !journey && !glo && !usb_hint);
    tap(BTN_HOME);
    assert(!studio && !OX.lock && OX.loop10 == 50 && OTHER.loop10 == length);
    choose("Record / erase", "Queue new tape");
    assert(OX.seq_queued);
    tap(BTN_SEQ);
    assert(!OX.seq_queued);
    puts("PASS  HOME browsing keeps playing; taps, holds, shortcuts, Studio and SEQ stay distinct");

    OX.recorded = OTHER.recorded = 1;
    choose("Record / erase", "Clear tape");
    tap(BTN_ENV);
    assert(!menu_confirm && !arm_until && pedal_down && OX.recorded);
    choose("Record / erase", "Clear tape");
    oxide_ui(OX_TURN | ENC_SELECT, 3);
    assert(!menu_confirm && !arm_until && OX.recorded && OX.loop10 == 50);
    choose("Record / erase", "Clear tape");
    tap(BTN_OCT_DOWN);
    assert(!menu_confirm && !arm_until && OX.recorded);
    choose("Record / erase", "Clear tape");
    assert(menu_confirm && OX.recorded);
    tap(BTN_HOME);
    assert(!menu_confirm && !arm_until && !menu_open && OX.recorded);
    choose("Keys & Auto", "Start Journey");
    assert(menu_confirm && !journey);
    test_ms += 4100;
    tap(BTN_OCT_UP);
    assert(!journey && !menu_confirm && !arm_until);
    choose("Record / erase", "Erase section");
    assert(menu_confirm && !OX.erase);
    press(BTN_OCT_UP);
    assert(OX.erase && !OTHER.erase);
    oxide_ui(OX_BTN_UP | BTN_OCT_UP, 0);
    assert(!OX.erase);
    choose("Record / erase", "Clear tape");
    tap(BTN_OCT_UP);
    assert(!OX.recorded && OTHER.recorded && !menu_confirm && !arm_until && OX.rec_on);
    choose("Tape", "Stop all");
    assert(!OX.motor && !OTHER.motor && !menu_open);
    puts("PASS  menu confirms before erasing, cancels and times out; stop all keeps the other take");
}

int main(void)
{
    clips();
    deterioration();
    transport();
    playing();
    instruments();
    harmony();
    lights();
    clean_sound();
    quick_switch();
    voice_budget();
    settings_and_banks();
    dual_tape();
    studio_controls();
    phrases();
    musical_memory();
    emotions();
    printing();
    long_form();
    endless();
    performance();
    inputs();
    tape_management();
    sessions();
    navigation();
    return 0;
}
