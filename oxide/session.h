/* SPDX-License-Identifier: GPL-3.0-only */
/* OXS1: little-endian settings + transport, then the native one-byte tape
 * codes for A and B. No DSP pointers or delay buffers cross the wire. */
typedef struct {
    uint32_t samples, position, age, scars, score;
    uint8_t flags, mode, root, recorded;
} reel_t;
typedef struct {
    uint32_t magic;
    dual_settings_t settings;
    reel_t reel[2];
    uint8_t selected, solo, reserved[2];
} session_t;
_Static_assert(sizeof(dual_settings_t) == 208 && sizeof(session_t) == 264, "OXS1 layout");
#define SESSION_MAGIC 0x3153584fu
static session_t session;
static uint32_t committed_token;

static void end_session(void)
{
    if (session_mode == SINGLE_TAPE) OX.protected_tape = 0;
    else for (uint32_t d = 0; d < 2; d++) {
        ox_t *o = &decks[d];
        /* No spare reel RAM: never play a mixture of old and partial data.
         * Leave the unvisited deck alone if an upload is interrupted. */
        if (session_mode == SESSION_WRITE && export_at > (d ? session.reel[0].samples : 0u)) {
            ox_import(o, 0, OX_DEC);
            o->bleed = 0;
            o->rec_on = 1;
            invalidate_view = 1;
        }
        o->protected_tape = 0;
    }
    export_token = 0;
    __asm__ volatile("" ::: "memory");
    session_mode = SINGLE_TAPE;
}

static int valid_session(void)
{
    if (session.magic != SESSION_MAGIC || session.settings.a.magic != SET_MAGIC ||
        session.settings.b.magic != SET_MAGIC || session.selected > 1 || session.solo > 2) return 0;
    for (uint32_t d = 0; d < 2; d++) {
        const reel_t *r = &session.reel[d];
        if (r->samples < OX_FS / OX_DEC || r->samples > OX_TAPE_MAX ||
            r->position >= r->samples || r->recorded > 1 || r->mode > 7 || r->root > 127) return 0;
    }
    return 1;
}

static void commit_session(void)
{
    /* Render stays silent until both decks, the shared mix and the heads agree. */
    stop_all();
    for (uint32_t d = 0; d < 2; d++) {
        const reel_t *r = &session.reel[d];
        ox_t *o = &decks[d];
        ox_import(o, r->samples, (r->flags & 1u) ? 2 * OX_DEC : OX_DEC);
        o->reverse = (r->flags >> 1) & 1u;
        o->reverse_mix = (float)o->reverse;
        o->freeze = (r->flags >> 2) & 1u;
        o->motor = (r->flags >> 3) & 1u;
        o->mute = (r->flags >> 4) & 1u;
        o->lock = (r->flags >> 5) & 1u;
        o->frozen_rec = (r->flags >> 6) & 1u;
        o->imported = r->flags >> 7;
        o->recorded = r->recorded;
        o->spd = o->player_gain = (float)o->motor;
        o->w = r->position;
        o->age = r->age;
        o->scar_seed = r->scars;
        o->score_seed = r->score;
        o->root = r->root;
        o->mode = r->mode;
        o->character_mix = 0.0f;
        o->monitor_l = o->monitor_r = 0.0f;
        o->send_pos = 0;
    }
    apply_settings(&session.settings, 1, 1, 0);
    for (uint32_t d = 0; d < 2; d++) {
        ox_t *o = &decks[d];
        o->speed_ratio = ox_exp2(((float)o->pitch - 0.01f * (float)o->slip) / 12.0f);
        o->direct_mix = o->duck_env = 0.0f;
    }
    focus = session.selected;
    solo = session.solo;
    invalidate_view = 1;
    committed_token = export_token;
    export_at = 0; /* complete, nothing to discard */
    end_session();
    popup("SESSION LOADED", 0, 0);
}

/* M + nonce reads the live mixer without locking either deck. V + key + signed
 * value is absolute, so replaying a lost ACK never toggles a control twice. */
static int mixer(const uint8_t *p, uint32_t n, uint8_t *reply, uint32_t *len)
{
    if (export_token || loading || journey || bounce) return 8;
    /* A trailing version byte opts in to the longer reply. Older phone
     * builds expect exactly 40 bytes including the nonce. */
    if (p[0] == 'M' && (n == 5u || (n == 6u && p[5] == 2u))) {
        __builtin_memcpy(reply, p + 1, 4);
        uint8_t *m = reply + 4;
        for (uint32_t d = 0; d < 2; d++) {
            ox_t *o = &decks[d];
            uint8_t *v = m + d * 8;
            v[0] = (uint8_t)o->volume; v[1] = (uint8_t)o->pan;
            v[2] = (uint8_t)o->mute; v[3] = (uint8_t)o->wear;
            v[4] = (uint8_t)o->echo; v[5] = (uint8_t)o->character;
            v[6] = (uint8_t)o->voice; v[7] = (uint8_t)o->motor;
            if (n == 6u) {
                for (uint32_t j = 0; j < 4; j++)
                    m[36 + d * 5 + j] = (uint8_t)*control(o, 24 + j).value;
                m[40 + d * 5] = (uint8_t)o->style;
            }
        }
        m[16] = (uint8_t)crossfade; m[17] = (uint8_t)MASTER.grit;
        m[18] = (uint8_t)MASTER.space; m[19] = (uint8_t)solo;
        for (uint32_t i = 0; i < OX_SOUNDS; i++) m[20 + i] = (uint8_t)(100 - ox_inputs[i].cut);
        *len = n == 6u ? 50u : 40u;
        return 0;
    }
    if (p[0] != 'V' || n != 3u) return 1;
    uint32_t key = p[1];
    int32_t v = (int8_t)p[2];
    if (v > 100 || v < ((key == 1 || key == 9 || key == 16) ? -100 : 0)) return 3;
    if (key < 16) {
        ox_t *o = &decks[key / 8];
        switch (key % 8) {
        case 0: o->volume = v; break;
        case 1: o->pan = v; break;
        case 2: if (v > 1) return 3; o->mute = (uint32_t)v; break;
        case 3: o->wear = v; break;
        case 4: o->echo = v; break;
        case 5: if (v >= OX_CHARACTERS) return 3; o->character = (uint32_t)v; break;
        case 6: if (v >= OX_SOUNDS || !ox_available(o, (uint32_t)v)) return 3; o->voice = v; break;
        case 7: if (v > 1) return 3; o->motor = (uint32_t)v; break;
        }
    } else if (key == 16) crossfade = v;
    else if (key == 17) MASTER.grit = v;
    else if (key == 18) MASTER.space = v;
    else if (key == 19 && v <= 2) {
        solo = (uint32_t)v;
        if (solo) decks[solo - 1].mute = 0;
    } else if (key >= 20 && key < 20 + OX_SOUNDS) ox_inputs[key - 20].cut = 100 - v;
    else if (key >= 36 && key < 46) {
        uint32_t i = (key - 36) % 5;
        control_t c = control(&decks[(key - 36) / 5], i == 4 ? 8 : 24 + i);
        if (v > c.max || v % c.step) return 3;
        *c.value = v;
    } else return 3;
    return 0;
}

static int session_data(const uint8_t *p, uint32_t n, uint8_t *reply, uint32_t *len)
{
    if (n < 5 || loading || journey || bounce) return 8;
    uint32_t token = ox_u32(p + 1);
    if (!token || (export_token && (token != export_token || !session_mode))) return 8;
    if ((p[0] == 'S' && n == 5) || (p[0] == 'U' && n == 5 + sizeof session)) {
        uint32_t mode = p[0] == 'S' ? SESSION_READ : SESSION_WRITE;
        if (export_token && session_mode != mode) return 8;
        if (!export_token) {
            for (uint32_t d = 0; d < 2; d++)
                if (decks[d].seq_queued || decks[d].auto_due) return 9;
            if (mode == SESSION_WRITE) {
                __builtin_memcpy(&session, p + 5, sizeof session);
                if (!valid_session()) return 3;
            } else {
                if (decks[0].state != OX_PLAY || decks[1].state != OX_PLAY) return 9;
                decks[0].protected_tape = decks[1].protected_tape = 1;
                if (decks[0].state != OX_PLAY || decks[1].state != OX_PLAY ||
                    decks[0].auto_due || decks[1].auto_due) {
                    decks[0].protected_tape = decks[1].protected_tape = 0;
                    return 9;
                }
                session.magic = SESSION_MAGIC;
                session.settings = snapshot_settings();
                session.selected = (uint8_t)focus;
                session.solo = (uint8_t)solo;
                session.reserved[0] = session.reserved[1] = 0;
                for (uint32_t d = 0; d < 2; d++) {
                    ox_t *o = &decks[d];
                    reel_t *r = &session.reel[d];
                    r->samples = o->N; r->position = o->w;
                    r->age = o->age; r->scars = o->scar_seed; r->score = o->score_seed;
                    r->flags = (uint8_t)((o->dec != OX_DEC) | (o->reverse << 1) | (o->freeze << 2) |
                        (o->motor << 3) | (o->mute << 4) | (o->lock << 5) | (o->frozen_rec << 6) | (o->imported << 7));
                    r->mode = (uint8_t)o->mode; r->root = (uint8_t)o->root; r->recorded = (uint8_t)o->recorded;
                }
            }
            session_mode = mode;
            committed_token = export_at = arm_until = glo = usb_hint = menu_open = menu_confirm = home_tap = 0;
            export_token = token;
            clip_size = session.reel[0].samples + session.reel[1].samples;
        }
        export_until = H->ms() + 4000u;
        if (mode == SESSION_READ) {
            __builtin_memcpy(reply, p + 1, 4);
            __builtin_memcpy(reply + 4, &session, sizeof session);
            *len = 4 + sizeof session;
        }
        return 0;
    }
    if (p[0] == 'C' && n == 5) {
        if (!export_token && token == committed_token) return 0;
        if (session_mode != SESSION_WRITE || export_at != clip_size) return 6;
        commit_session();
        return 0;
    }
    if (!session_mode || n < 9) return 8;
    uint32_t at = ox_u32(p + 5);
    if (at >= clip_size || (at & 255u) || at > export_at) return 5;
    uint32_t count = clip_size - at > 256 ? 256 : clip_size - at;
    if (session_mode == SESSION_READ) {
        if (p[0] != 'F' || n != 9) return 1;
        __builtin_memcpy(reply, p + 1, 8);
        *len = count + 8;
    } else if (p[0] != 'W' || n != 9 + count) return 1;
    export_until = H->ms() + 4000u;
    uint32_t split = session.reel[0].samples;
    for (uint32_t i = 0; i < count; i++) {
        uint32_t pos = at + i;
        volatile uint8_t *code = pos < split ? &decks[0].tape[pos] : &decks[1].tape[pos - split];
        if (session_mode == SESSION_READ) reply[8 + i] = *code;
        else if (at == export_at) *code = p[9 + i];
    }
    if (at == export_at) export_at += count;
    return 0;
}
