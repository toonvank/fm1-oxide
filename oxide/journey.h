/* SPDX-License-Identifier: GPL-3.0-only */
/* The conductor runs on the panel thread. The audio thread owns every
 * wrap, every new score, and the sample clock for each wet print. */
typedef struct {
    uint8_t voice[3], score[3], scale, stock, pattern, wear, dirt, space, ghost, cloud;
} scene_t;

static const scene_t scenes[] = {
    {{OX_SND_PIANO, OX_SND_CHOIR, OX_SND_CELLO}, {OX_MEMORY, OX_STILLNESS, OX_SOLITUDE},
     2, OX_FERRIC, OX_BLOOM, 74, 12, 57, 48, 12},
    {{OX_SND_STRINGS, OX_SND_ORGAN, OX_SND_BROKEN}, {OX_FLOOD, OX_SUSPENSION, OX_FRACTURE},
     3, OX_CRINKLE, OX_SHRED, 65, 61, 78, 64, 48},
    {{OX_SND_TINES, OX_SND_VIBES, OX_SND_HARP}, {OX_STARS, OX_CANON, OX_SOLITUDE},
     5, OX_CHROME, OX_MIST, 22, 4, 51, 26, 18},
    {{OX_SND_ORGAN, OX_SND_CHOIR, OX_SND_BOWL}, {OX_PROCESSION, OX_SUSPENSION, OX_STILLNESS},
     1, OX_METAL, OX_MIST, 31, 8, 84, 36, 16},
    {{OX_SND_BROKEN, OX_SND_GLASS, OX_SND_BOX}, {OX_FRACTURE, OX_SOLITUDE, OX_MEMORY},
     3, OX_CRINKLE, OX_SPLICE, 83, 27, 62, 70, 55},
    {{OX_SND_FELT, OX_SND_STRINGS, OX_SND_CELLO}, {OX_DECEMBER, OX_STILLNESS, OX_SOLITUDE},
     2, OX_FERRIC, OX_MIST, 39, 6, 66, 42, 24}
};

static const char *const movement[] = {
    "OPENING", "ANSWER", "DRIFT", "PRINT I", "RETURN", "FALL", "PRINT II", "AFTERGLOW"
};

static void conduct(uint32_t now, uint32_t next)
{
    stage = next;
    deadline = now + (uint32_t)interval * 10000u;
}

static void score_layer(uint32_t layer)
{
    const scene_t *s = &scenes[profile];
    ox_t *o = &decks[layer != 0];
    o->style = s->score[layer];
    o->voice = ox_available(o, s->voice[layer]) ? s->voice[layer] : OX_SND_TINES;
    o->autoplay = 1;
    o->reverse = layer == 1u && profile != 2;
    o->pitch = 0;
    o->slip = layer ? 4 : 0;
    o->volume = layer ? 68 : 91;
    o->echo = layer ? 48 : 25;
    o->pan = layer ? 18 : -10;
    o->dissolve = layer ? s->cloud / 2 : 0;
    o->seq_queued = 1;
}

static void opening(uint32_t now)
{
    const scene_t *s = &scenes[profile];
    uint32_t key = chapter ? (MASTER.tonic + 6u) % 12u + 1u : ox_below(&MASTER, 12u) + 1u;
    MASTER.grit = s->dirt;
    MASTER.space = s->space;
    MASTER.tail = 24;
    MASTER.hold_room = 0;
    MASTER.shift = profile == 1 ? -40 : profile == 3 ? 32 : 0;
    MASTER.smear = profile == 1 ? 35 : 0;
    MASTER.distance = profile == 4 ? 40 : 0;
    MASTER.resonance = profile == 2 ? 18 : 0;
    solo = 0;
    crossfade = 0;
    for (uint32_t d = 0; d < 2; d++) {
        ox_t *o = &decks[d];
        o->autoplay = o->lock = o->freeze = o->mute = o->erase = o->rec_on = 0;
        o->motor = 1;
        o->tonic = key;
        o->scale = s->scale;
        o->loop10 = d ? 50 : 70;
        o->life = clampi(interval + 1, 2, 60);
        o->wear = s->wear;
        o->pattern = s->pattern;
        o->stock = s->stock;
        o->ghost = d ? 0 : s->ghost;
        o->bleed = o->print = o->duck = 0;
        o->wow = 14; o->flutter = 8;
        o->density = 50; o->tension = 12; o->mutation = 35;
        o->pitch = o->slip = 0;
        o->fragment = o->fade_time = 0;
    }
    decks[1].seq_queued = 1;
    score_layer(0);
    chapter++;
    conduct(now, 0);
}

static void start_journey(uint32_t now)
{
    journey = 1;
    studio = chapter = 0;
    opening(now);
    popup(SCENE_NAME[profile], 0, 0);
}

static void stop_journey(void)
{
    journey = 0;
    for (uint32_t d = 0; d < 2; d++) {
        decks[d].seq_queued = 0;
        if (decks[d].state == OX_PLAY) decks[d].autoplay = 0;
    }
    popup("JOURNEY OFF", 0, 0);
}

static void next_layer(uint32_t now)
{
    if (stage == 3) {
        score_layer(2);
        conduct(now, 4);
    } else {
        MASTER.dissolve = scenes[profile].cloud;
        conduct(now, 7);
    }
}

static void journey_tick(uint32_t now)
{
    ox_t *b = &decks[1];
    if ((int32_t)(now - deadline) < 0 || MASTER.seq_queued || b->seq_queued ||
        MASTER.state != OX_PLAY || b->state != OX_PLAY || !MASTER.motor || !b->motor ||
        MASTER.freeze || b->freeze) return;
    if (stage == 0) {
        score_layer(1);
        conduct(now, 1);
    } else if (stage == 1 || stage == 4) {
        b->pitch = stage == 1 ? -12 : -7;
        b->dissolve = scenes[profile].cloud;
        b->bleed = 12;
        conduct(now, stage + 1u);
    } else if (stage == 2 || stage == 5) {
        if (!MASTER.recorded || !b->recorded || !MASTER.volume || !b->volume ||
            solo || MASTER.mute || b->mute || crossfade == 100 || crossfade == -100) return;
        conduct(now, stage + 1u);
        start_wet(0);
    } else if (stage == 7) opening(now);
}
