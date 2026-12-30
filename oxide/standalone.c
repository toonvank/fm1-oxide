/* SPDX-License-Identifier: GPL-3.0-only */
/* OXIDE directly on Dinghy's FM-1 platform. Panel sensing, DIN input and
 * the persistent record layout adapted from Joakim Eriksson's FM-1 code. */
#include <stdint.h>
#define APP_SYSEX tape_sysex
#if BOARD_SMK37
#define SETTINGS_AT 0xAD000u                    /* SMK-37 safe VM sector (0x9D000..0xBAFFF) */
#else
#define APP_EARLY_INIT din_init
#define APP_T5_POLL din_poll
#define FM1_INPUT_ANALOG(c,r,v,d) analog_read(c,r,v,d)
#define FM1_INPUT_DRIVE(c,r) analog_drive(c,r)
#define FM1_GLOW_NS 6000u
#define SETTINGS_AT 0x95000u
#define OTA_KEEP_ADDONS 1
static void analog_read(uint32_t c, uint32_t r, uint32_t v, uint32_t d);
static int analog_drive(uint32_t c, uint32_t r);
static void din_poll(void);
#endif
#include "platform.c"
#if !BOARD_SMK37
#include "fm1_uart.h"
#include "sense.c"
#endif
#include "oxide.c"

/* Use the updater's conservative whole-app overlap check. This player
 * never inspects or manages add-on space itself. */
static int ota_chip_key(uint32_t *key) { (void)key; return -1; }
static uint32_t crc32(const uint8_t *p, uint32_t n) { return ota_crc32(0, p, n); }

static volatile uint32_t ready;
static void app_audio(int32_t *out, uint32_t n)
{
    if (ready) oxide_render(out, n);
}

/* Keep the settings area compatible with installed OXIDE versions.
 * Only OXIDE's record and the octave change; keep the other records. */
typedef struct { uint32_t key, len; uint8_t bytes[240]; } record_t;
static struct {
    uint32_t magic, len, crc, selection;
    int32_t octave;
    uint32_t spare[3];
    record_t first[8];
    uint32_t ext_magic, ext_crc;
    record_t extra[8];
} store;
_Static_assert(sizeof store <= 4096u, "settings must fit one sector");
#define FIRST_BYTES __builtin_offsetof(__typeof__(store), ext_magic)
static record_t *record;
static uint32_t changed, dirty;

static void load_store(void)
{
    uint32_t id = crc32((const uint8_t *)"OXIDE", 5);
    if (!flash_ok || st_read(SETTINGS_AT, &store, sizeof store)) return;
    if (store.magic != 0x53425248u || store.len != FIRST_BYTES ||
        store.crc != crc32((const uint8_t *)&store + 12, FIRST_BYTES - 12u)) {
        memset(&store, 0, sizeof store);
        store.magic = 0x53425248u;
        store.len = FIRST_BYTES;
    }
    if (store.ext_magic != 0x58425248u || store.ext_crc != crc32((const uint8_t *)store.extra, sizeof store.extra))
        memset(store.extra, 0, sizeof store.extra);
    if (store.octave < -2 || store.octave > 2) store.octave = 0;
    for (uint32_t i = 0; i < 16; i++) {
        record_t *r = i < 8 ? &store.first[i] : &store.extra[i - 8];
        if (r->key == id) { record = r; break; }
        if (!record && !r->key) record = r;
    }
    if (record) record->key = id;
}

static int load_record(void *p, uint32_t n)
{
    if (!record || record->len != n || n > sizeof record->bytes) return -1;
    memcpy(p, record->bytes, n);
    return 0;
}

static void save_record(const void *p, uint32_t n)
{
    if (!record || n > sizeof record->bytes) { popup("SAVE FAILED", 0, 0); return; }
    if (record->len == n && !memcmp(p, record->bytes, n)) return;
    memcpy(record->bytes, p, n);
    record->len = n;
    dirty = 1;
    changed = fm1_ms;
}

static void flush_store(void)
{
    uint32_t took;
    const uint8_t *p = (const uint8_t *)&store;
    dirty = 0;
    store.crc = crc32(p + 12, FIRST_BYTES - 12u);
    store.ext_magic = 0x58425248u;
    store.ext_crc = crc32((const uint8_t *)store.extra, sizeof store.extra);
    if (!record || fl_erase4k(SETTINGS_AT, &took) ||
        fl_write(SETTINGS_AT + 12u, p + 12, sizeof store - 12u) || fl_write(SETTINGS_AT, p, 12u))
        popup("SAVE FAILED", 0, 0);
}

/* OXIDE SysEx: 7D 'O' 'X' sequence, packed payload and CRC32. One
 * acknowledged frame at a time. Never forward a tape to the updater. */
static int tape_sysex(const uint8_t *p, uint32_t n)
{
    static uint8_t payload[OX_DATA_MAX + 4];
    if (n < 4 || p[0] != 0x7d || p[1] != 'O' || p[2] != 'X') return 0;
    uint8_t reply[] = {0xf0, 0x7d, 'O', 'X', p[3], 7, 0xf7};
    uint32_t len = ota_unpack7(p + 4, n - 4, payload, sizeof payload);
    if (len >= 5 && len <= sizeof payload && crc32(payload, len - 4) == ota_rd32(payload + len - 4)) {
        if (len == 5 && payload[0] == '?') reply[5] = 0;
        else if (payload[0] == 'R' || payload[0] == 'X' || payload[0] == 'M' || payload[0] == 'V' ||
                 payload[0] == 'S' || payload[0] == 'F' || payload[0] == 'U' || payload[0] == 'W' || payload[0] == 'C') {
            static uint8_t data[16 + 256 + 4], wire[330];
            uint32_t size = 0;
            if (payload[0] == 'R' || payload[0] == 'X')
                reply[5] = (uint8_t)read_tape(payload, len - 4u, data, &size);
            else if (payload[0] == 'M' || payload[0] == 'V')
                reply[5] = (uint8_t)mixer(payload, len - 4u, data, &size);
            else reply[5] = (uint8_t)session_data(payload, len - 4u, data, &size);
            if (size) {
                uint32_t crc = crc32(data, size);
                memcpy(data + size, &crc, 4);
                memcpy(wire, reply, 6);
                uint32_t end = 6u + ota_pack7(data, size + 4u, wire + 6);
                wire[end++] = 0xf7;
                if (usb.config) ota_wire_send(wire, end);
                return 1;
            }
        }
        else reply[5] = (uint8_t)oxide_data(payload, len - 4);
    }
    if (usb.config) ota_wire_send(reply, sizeof reply);
    return 1;
}

static void midi_event(uint8_t st, uint8_t a, uint8_t b)
{
    switch (st & 0xf0u) {
    case 0x80: oxide_note(a, 0); break;
    case 0x90: oxide_note(a, b); break;
    case 0xb0: oxide_cc(a, b); break;
    }
}

#if BOARD_SMK37
static void read_din(void) {}
/* Logical FM-1 BTN_OCT_DOWN..BTN_REC (0..13) -> SMK-37 physical button (0..17) */
static const uint8_t SMK_BTN[14] = {4, 5, 14, 8, 9, 7, 13, 10, 12, 11, 6, 15, 16, 17};
/* Logical FM-1 ENC_SELECT..ENC_PRESETS (0..6) -> SMK-37 physical encoder (1..7; 0 = master volume) */
static const uint8_t SMK_ENC[7] = {1, 2, 4, 5, 6, 7, 3};
static void led(uint32_t id, uint32_t on)
{
    /* no dim level here: GLO is lit on tape B only */
    if (id < 14u) fm1_led_key(SMK_BTN[id], id == BTN_GLO ? on == 1u : on != 0);
}
static uint8_t held[37];
static void key_event(uint32_t k, uint32_t velocity)
{
    if (k >= 37u || !!held[k] == !!velocity) return;
    if (velocity) held[k] = (uint8_t)(48 + 12 * store.octave + (int32_t)k);
    oxide_note(held[k], velocity);
    midi_send(velocity ? 0x90 : 0x80, held[k], velocity);
    if (!velocity) held[k] = 0;
}
#else
/* MIDI jack. Latch DMA in TIMER5; parse messages on the main loop. */
static volatile uint8_t din_bytes[512] __attribute__((aligned(16)));
static void din_init(void)
{
    for (uint32_t i = 0; i < sizeof din_bytes; i++) din_bytes[i] = 0xff;
    fm1_uart1_midi_init(din_bytes, sizeof din_bytes);
}
static void din_poll(void) { fm1_uart1_rx_take(); }

static void read_din(void)
{
    static uint32_t pos, size;
    static uint8_t status, msg[2];
    for (uint32_t i = 0; i < sizeof din_bytes; i++) {
        uint8_t b = din_bytes[pos];
        uint32_t next = (pos + 1u) % sizeof din_bytes;
        if (b == 0xff && din_bytes[next] == 0xff) break;
        din_bytes[pos] = 0xff;
        pos = next;
        if (b >= 0xf8) continue;
        if (b & 0x80) {
            status = b < 0xf0 ? b : 0;
            size = 0;
        } else if (status) {
            msg[size++] = b;
            if (size == ((status & 0xe0) == 0xc0 ? 1u : 2u)) {
                midi_event(status, msg[0], msg[1]);
                size = 0;
            }
        }
    }
}

static void analog_read(uint32_t c, uint32_t r, uint32_t v, uint32_t d)
{
    int id = FM1_KEYMAP[r][c];
    if (id >= 14) sense_sample((uint32_t)id - 14u, v, fm1_ticks(), (int)d);
}
static int analog_drive(uint32_t c, uint32_t r)
{
    int id = FM1_KEYMAP[r][c];
    return id >= 14 && sense_want_drive((uint32_t)id - 14u);
}
static void led(uint32_t id, uint32_t on)
{
    fm1_led_key(id, on == 1);
    if (id >= 14) return;
    for (uint32_t col = 0; col < FM1_NCOL; col++)
        for (uint32_t row = 1; row < 5; row++)
            if (FM1_KEYMAP[row][col] == (int8_t)id) {
                if (on == 2) fm1_led_dim[col] |= (uint8_t)(1u << row);
                else fm1_led_dim[col] &= (uint8_t)~(1u << row);
            }
}

static uint8_t held[27];
static void key_event(uint32_t k, uint32_t velocity)
{
    if (!!held[k] == !!velocity) return;
    if (velocity) held[k] = (uint8_t)(53 + 12 * store.octave + (int32_t)k);
    oxide_note(held[k], velocity);
    midi_send(velocity ? 0x90 : 0x80, held[k], velocity);
    if (!velocity) held[k] = 0;
}
#endif

static uint32_t now_ms(void) { return fm1_ms; }
static char boot_log[80];
static void log_message(const char *s) { copy(boot_log, s, sizeof boot_log); }
static void fill(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c) { lcd_fill(x, y, w, h, c); }
static void canvas(int32_t w, int32_t h, uint16_t bg) { cv_begin(w, h, bg); }
static void blit(int32_t x, int32_t y) { cv_blit(x, y); }
static void text(int32_t x, int32_t y, int32_t w, uint32_t size, const char *s, uint16_t fg, uint32_t center)
{
    if (size != OX_MEDIUM) {
        draw_text_box(x, y, w, size == OX_LARGE ? &FONT_L : &FONT_S, s, fg, center);
        return;
    }
    /* Scale the existing 8x16 bitmap by 3/2. Give every stroke two
     * pixels of weight, including lines falling between output pixels. */
    int32_t pen = center ? (w - text_w(&FONT_S, s) * 3 / 2) / 2 : 0;
    cv_begin(w, 24, 0);
    for (; *s; s++, pen += 12) {
        const uint8_t *bits = FONT_S.data + FONT_S.off[glyph(&FONT_S, (uint8_t)*s)];
        for (int32_t j = 0; j < 16; j++) {
            uint32_t row = ((uint32_t)bits[2*j] << 8) | bits[2*j + 1];
            for (int32_t i = 0; i < 8; i++)
                if (row & (0x2000u >> i)) cv_rect(pen + i*3/2, j*3/2, 2, 2, fg);
        }
    }
    cv_blit(x, y);
    lcd_sync();
}
static void canvas_text(int32_t x, int32_t y, uint32_t big, const char *s, uint16_t c)
{
    cv_text(x, y, big ? &FONT_L : &FONT_S, s, c);
}
static const oxide_io_t hardware = {
    .ms = now_ms, .rand = rng, .log = log_message, .load = load_record, .save = save_record,
    .fill = fill, .text = text, .cv_begin = canvas, .cv_rect = cv_rect, .cv_line = cv_line,
    .cv_text = canvas_text, .cv_blit = blit, .led = led
};

static void app_main(void)
{
    uint32_t sensed = 0, previous = 0, full = 1;
    int32_t shown_octave = 99;
    uint32_t shown_deck = 2, shown_mode = 0;
    load_store();
#if BOARD_SMK37
    /* Read calibration through the raw flash driver, before scanning keys
     * with the factory curves. No assumption about the XIP window. */
    uint8_t trim[0x22C];
    if (flash_ok && !st_read(SMK_TRIM_FLASH, trim, sizeof trim))
        smk_trim_load(trim);
    (void)sensed;
#else
    /* Permanent label light beneath the active and armed LED layers.
     * Include both octave buttons, but leave all 27 note keys to GLO. */
    for (uint32_t c = 0; c < FM1_NCOL; c++)
        for (uint32_t r = 1; r <= 4; r++) {
            int id = FM1_KEYMAP[r][c];
            if (id >= BTN_OCT_DOWN && id <= BTN_REC) fm1_led_bg[c] |= (uint8_t)(1u << r);
            if (r >= 3 && id >= 14) sensed |= 1u << (id - 14);
        }
    fm1_led_bg_ns = 2000u;
    sn_cfg.drive = 2;
    sense_init(sensed);
    sense_cal_reset();
    fm1_an.drive = sn_cfg.drive;
    fm1_an.con = FM1_ADC_CON(7, 2);
#endif
    rng_state ^= fm1_ticks();
    oxide_init(&hardware);
    RING_PUBLISH();
    ready = 1;
    for (;;) {
        uint8_t st, a, b;
        uint32_t rel;
#if !BOARD_SMK37
        sense_ev_t ev;
#endif
        platform_poll();
        while (midi_get(&st, &a, &b)) midi_event(st, a, b);
        read_din();
        uint32_t keys = fm1_in.notes;
#if BOARD_SMK37
        uint32_t edges = keys ^ previous;
        previous = keys;
        for (uint32_t k = 0; k < 27u; k++) {
            if (edges >> k & 1u) {
                uint32_t key = k + SMK_KEY_F3;
                uint32_t v = fm1_in.key_vel[key];
                key_event(key, (keys >> k & 1u) ? (v ? v : 100u) : 0u);
            }
        }
        {
            int32_t ev;
            while ((ev = smk_extkey_take()) >= 0)
                key_event((uint32_t)ev >> 8, (uint32_t)ev & 0x7Fu);
        }
        uint32_t raw_rel = 0, raw_btn = fm1_input_edges(&raw_rel);
        uint32_t buttons = 0;
        rel = 0;
        for (uint32_t k = 0; k < 14u; k++) {
            if (raw_btn & (1u << SMK_BTN[k])) buttons |= 1u << k;
            if (raw_rel & (1u << SMK_BTN[k])) rel |= 1u << k;
        }
#else
        uint32_t edges = (keys ^ previous) & ~sensed;
        previous = keys;
        for (uint32_t k = 0; k < 27; k++) {
            if (edges >> k & 1u) key_event(k, keys >> k & 1u ? 100 : 0);
            fm1_led_key(KEY_LED(k), keys >> k & 1u);
        }
        while (sense_take(&ev)) {
            if (ev.key >= 27 || !(sensed >> ev.key & 1u)) continue;
            if (ev.type == EV_ON) key_event(ev.key, ev.vel ? ev.vel : 1);
            if (ev.type == EV_OFF) key_event(ev.key, 0);
        }
        uint32_t buttons = fm1_input_edges(&rel);
#endif
        /* Dispatch the whole pair using the mode at the start of this scan.
         * A menu press must never transpose the keys or dirty settings. */
        uint32_t navigating = menu_open || menu_confirm;
        if (!navigating) {
            if (buttons & (1u << BTN_OCT_DOWN) && store.octave > -2) store.octave--;
            if (buttons & (1u << BTN_OCT_UP) && store.octave < 2) store.octave++;
        }
        for (uint32_t k = BTN_OCT_DOWN; k <= BTN_REC; k++) {
            if ((k >= BTN_FX || navigating) && (buttons >> k & 1u)) oxide_ui(OX_BTN_DOWN | k, 0);
            if (rel >> k & 1u) oxide_ui(OX_BTN_UP | k, 0);
        }
        uint32_t mode = menu_open || menu_confirm ? 2u : studio ? 1u : 0u;
        if (shown_octave != store.octave || shown_deck != focus || shown_mode != mode) {
            char label[] = "A  HOME:menu  OCT+0";
            if (!full && shown_octave != store.octave) { dirty = 1; changed = fm1_ms; }
            shown_deck = focus;
            shown_mode = mode;
            label[0] = focus ? 'B' : 'A';
            shown_octave = store.octave;
            if (mode) memcpy(label + 8, "exit", 4);
            label[sizeof label - 3] = store.octave < 0 ? '-' : '+';
            label[sizeof label - 2] = (char)('0' + (store.octave < 0 ? -store.octave : store.octave));
            if (mode == 2) copy(label, focus ? "TAPE B    HOME:exit" : "TAPE A    HOME:exit", sizeof label);
            text(0, 0, 240, OX_MEDIUM, label, RGB(255, 182, 90), 1);
            led(BTN_HOME, mode != 0);
            led(BTN_OCT_DOWN, mode == 2 || store.octave < 0);
            led(BTN_OCT_UP, mode == 2 || store.octave > 0);
        }
        for (uint32_t k = ENC_SELECT; k <= ENC_PRESETS; k++) {
#if BOARD_SMK37
            int32_t clicks = fm1_enc_take(SMK_ENC[k]);
#else
            int32_t clicks = fm1_enc_take(k);
#endif
            if (clicks) oxide_ui(OX_TURN | k, clicks);
        }
        oxide_draw(full);
        full = 0;
        if (dirty && !keys && !loading && fm1_ms - changed > 2000u) flush_store();
    }
}
