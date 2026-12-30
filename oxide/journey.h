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
_Static_assert(sizeof scenes / sizeof scenes[0] == ENDLESS, "six Journey palettes before ENDLESS");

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
        if (o->stock != OX_CLEAN) o->stock = s->stock;   /* a player who chose CLEAN keeps it */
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

/* Endless changes one reel at a time. The listener gets a full interval
 * with both parts playing, even when a long incoming lap takes longer than
 * the clock setting. No automatic prints or simultaneous LIFE renewals. */
static const char *const endless_name[] = {
    "THEME", "ANSWER", "WANDER", "SUSPEND", "QUESTION", "MEMORY", "REFRAIN", "CODA"
};
static uint32_t endless_last, endless_left, palette;

static int endless_paused(void)
{
    return !MASTER.motor || !decks[1].motor || MASTER.freeze || decks[1].freeze;
}

static void endless_layer(void)
{
    static const uint8_t score[] = {
        OX_RECALL, OX_DIALOGUE, OX_ORIGINAL, OX_SUSPENSION,
        OX_DIALOGUE, OX_RECALL, OX_RECALL, OX_SOLITUDE
    };
    static const uint8_t voice[] = {0, 1, 2, 1, 0, 2, 0, 1};
    static const uint8_t length[] = {70, 70, 55, 80, 65, 50, 70, 75};
    static const uint8_t density[] = {100, 80, 65, 35, 60, 45, 100, 25};
    stage = (stage + 1u) & 7u;
    if (!stage) {
        /* Travel through the six instrument families, never repeating
         * the previous one. Leave the audio thread's two RNGs alone. */
        palette = chapter ? (palette + 1u + H->rand() % (ENDLESS - 1u)) % ENDLESS : 5u;
        chapter++;
    }
    const scene_t *s = &scenes[palette];
    ox_t *o = &decks[stage & 1u];
    uint32_t seed = !stage && chapter == 1u, home = seed || stage == 6u;
    uint32_t sound = s->voice[voice[stage]];
    if (stage == 6u) sound = chapter & 1u ? OX_SND_PIANO : OX_SND_FELT;
    o->voice = ox_available(o, sound) ? (int32_t)sound : OX_SND_TINES;
    o->style = stage == 2u ? s->score[0] : score[stage];
    o->loop10 = length[stage];
    o->density = density[stage];
    o->mutation = home ? 0 : 20 + (int32_t)(H->rand() % 36u);
    o->tension = home ? 0 : stage == 2u ? 35 : 10;
    /* A's refrain carries its original harmony. The middle of each
     * chapter borrows a new mode over a common root, then resolves. */
    o->tonic = home ? 0 : 1u + MASTER.root % 12u;
    o->scale = home ? 0 : stage == 1u || stage == 7u ? (int32_t)MASTER.mode : s->scale;
    o->life = 2 + interval / 2;
    if (o->stock != OX_CLEAN) o->stock = s->stock;
    o->pattern = s->pattern;
    o->wear = s->wear;
    o->ghost = stage == 2u || stage == 5u ? s->ghost / 2 : 0;
    o->dissolve = stage == 3u || stage == 5u ? s->cloud : 0;
    o->reverse = stage == 3u;
    o->pitch = stage == 3u ? -12 : 0;
    o->slip = stage & 1u ? 4 : 0;
    o->echo = stage & 1u ? 46 : 20;
    o->nostalgia = home ? 30 : stage == 5u ? 80 : 40;
    o->remoteness = stage & 1u ? 30 : 10;
    o->fragility = stage == 5u ? 50 : 0;
    o->loneliness = stage == 7u ? 60 : 0;
    o->lock = 0;
    endless_left = (uint32_t)interval * 10000u;
    /* Publish the cue last. Only the audio interrupt banks the theme,
     * starts the new score and retires it at the end of the first lap. */
    o->autoplay = seed ? OX_SEED : stage == 6u || !stage ? OX_REPRISE : OX_ONCE;
    __asm__ volatile("" ::: "memory");
    o->seq_queued = 1;
}

static void endless_tick(uint32_t now)
{
    uint32_t elapsed = now - endless_last;
    endless_last = now;
    if (endless_paused() || MASTER.seq_queued || decks[1].seq_queued ||
        MASTER.state != OX_PLAY || decks[1].state != OX_PLAY) return;
    if (elapsed < endless_left) endless_left -= elapsed;
    else endless_layer();
}

static void start_endless(uint32_t now)
{
    solo = crossfade = 0;
    MASTER.hold_room = 0;
    MASTER.grit = 10;
    MASTER.space = 64;
    MASTER.tail = 20;
    MASTER.shift = MASTER.smear = MASTER.distance = MASTER.resonance = 0;
    for (uint32_t d = 0; d < 2; d++) {
        ox_t *o = &decks[d];
        o->seq_queued = o->auto_due = 0;
        o->autoplay = o->state == OX_CAPTURE && o->autoplay ? OX_ONCE : OX_MANUAL;
        o->freeze = o->frozen_rec = o->mute = o->erase = o->rec_on = 0;
        o->motor = 1;
        o->volume = d ? 82 : 94;
        o->pan = d ? 20 : -16;
        o->bleed = o->print = o->fragment = o->duck = 0;
        o->character = OX_PLAIN;
        o->fade_time = 10;
    }
    stage = 7;
    endless_left = 0;
    endless_last = now;
    endless_tick(now);
}

static void start_journey(uint32_t now)
{
    journey = 1;
    studio = chapter = 0;
    if (profile == ENDLESS) start_endless(now);
    else opening(now);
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
    if (profile == ENDLESS) { endless_tick(now); return; }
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
