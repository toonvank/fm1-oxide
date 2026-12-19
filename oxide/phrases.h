/* SPDX-License-Identifier: GPL-3.0-only */
static void ox_remember(ox_t *o, uint32_t note, uint32_t root, uint32_t mode)
{
    ox_motif_t *m = &o->current;
    uint32_t at = o->w * 256u / o->N;
    if (m->count == 8u || (m->count && at <= m->at[m->count - 1u])) return;
    if (!m->count) {
        m->root = (uint8_t)root;
        m->mode = mode >= 1u && mode <= 7u ? (uint8_t)mode : 7u;
    }
    m->at[m->count] = (uint8_t)at;
    m->note[m->count++] = (uint8_t)note;
}

/* Preserve the opening and the original clock; remove entrances rather
 * than speeding up the remaining notes. No extra random draws. */
static void ox_leave_space(ox_t *o)
{
    if (!o->loneliness || o->ev_n < 2u) return;
    uint32_t n = o->ev_n, keep = n - (n - 1u) * (uint32_t)o->loneliness / 100u;
    for (uint32_t i = 1; i < keep; i++) o->ev[i] = o->ev[i * n / keep];
    o->ev_n = keep;
}

/* RECALL reaches past the latest take when possible. DIALOGUE listens in
 * both directions. When both reels turn over together the first deck has
 * already composed but hasn't struck a note yet, so use its pending score. */
static void ox_listen(ox_t *o, uint32_t dialogue)
{
    ox_motif_t *m = &o->inspiration;
    const ox_t *p = o->partner;
    if (!dialogue && o->autoplay == OX_REPRISE && o->refrain.count) *m = o->refrain;
    else if (dialogue && p && p->current.count) *m = p->current;
    else if (dialogue && p && p->autoplay && p->ev_n && p->mode) {
        m->root = (uint8_t)p->root;
        m->mode = (uint8_t)p->mode;
        m->count = 0;
        for (uint32_t i = 0; i < p->ev_n && m->count < 8u; i++) {
            uint32_t at = p->ev[i].start * 256u / (p->N * p->dec);
            if (m->count && at <= m->at[m->count - 1u]) continue;
            m->at[m->count] = (uint8_t)at;
            m->note[m->count++] = p->ev[i].note;
        }
    } else if (!dialogue && o->past_n) {
        uint32_t back = o->past_n == 1u || o->autoplay == OX_SEED ? 1u : 2u + ox_below(o, o->past_n - 1u);
        *m = o->past[(o->past_next - back) & 3u];
    } else {
        /* A quiet question to start an empty pair. */
        *m = (ox_motif_t){{60, 67, 63, 62}, {0, 64, 96, 176}, 4, 48, 2};
    }
}

static void ox_answer(ox_t *o, uint32_t length, uint32_t sound)
{
    uint32_t style = (uint32_t)o->style, dialogue = style == OX_DIALOGUE;
    if (!o->lock || o->history_style != style || !o->inspiration.count || o->autoplay >= OX_SEED)
        ox_listen(o, dialogue);
    if (o->autoplay == OX_SEED) o->refrain = o->inspiration;
    o->history_style = style;
    o->rng = o->score_seed;
    const ox_motif_t *m = &o->inspiration;
    if (!o->tonic) o->root = m->root;
    if (!o->scale) o->mode = m->mode;
    uint32_t count = 2u + (uint32_t)o->density * 6u / 100u;
    if (count > m->count) count = m->count;
    uint32_t first = ox_below(o, m->count - count + 1u);
    uint32_t extent = m->at[first + count - 1u] - m->at[first];
    uint32_t start = length / 24u, span = length * (dialogue ? 36u : 78u) / 100u;
    if (dialogue && o->leader) start += length / 2u;
    for (uint32_t i = 0; i < count; i++) {
        uint32_t note = m->note[first + i], degree = 0;
        while (note < m->root) note += 12u;
        while (note > m->root + 36u) note -= 12u;
        while (ox_degree(m->mode, m->root, degree + 1u) <= note) degree++;
        uint32_t original = degree, cadence = dialogue && i && i + 1u == count;
        if (cadence) {
            /* A leaves the cadence hanging, B settles on the tonic. */
            degree = o->leader ? (o->mode == 5u ? 5u : o->mode == 6u ? 6u : 7u) : 4u;
        } else if (i) {
            if (ox_below(o, 100u) < (uint32_t)o->mutation)
                degree = degree && (ox_rand(o) & 1u) ? degree - 1u : degree + 1u;
            if (ox_below(o, 100u) < (uint32_t)o->tension) degree++;
        }
        ox_ev_t *e = &o->ev[o->ev_n++];
        e->start = start + span * (m->at[first + i] - m->at[first]) / (extent + 1u);
        e->hold = span / (count + 1u);
        if (e->hold > length / 10u) e->hold = length / 10u;
        /* Don't quantize a player's chromatic passing tones unless the
         * scale, degree or cadence actually changes. */
        e->note = (uint8_t)(!cadence && original == degree && m->mode == o->mode ?
            o->root + note - m->root : ox_degree(o->mode, o->root, degree));
        e->vel = (uint8_t)(52u + ox_below(o, 24u));
        e->sound = (uint8_t)sound;
    }
}

/* Keep a phrase as scale degrees, not pitches. It survives a change of key,
 * instrument or tape length. No score allocation on the audio thread. */
static void ox_phrase(ox_t *o, uint32_t length, uint32_t sound)
{
    static const uint8_t theme[OX_STYLES][12] = {
        [OX_SOLITUDE]   = {0, 7, 4, 9, 3, 5, 2, 4, 8, 2, 5, 7},
        [OX_MEMORY]     = {7, 9, 8, 4, 7, 5, 3, 2, 7, 9, 8, 4},
        [OX_CANON]      = {0, 4, 2, 7, 5, 4, 2, 1, 0, 4, 2, 7},
        [OX_PROCESSION] = {0, 4, 7, 3, 5, 9, 2, 4, 8, 0, 4, 7},
        [OX_SUSPENSION] = {0, 4, 8, 3, 7, 10, 4, 8, 12, 3, 7, 8},
        [OX_STARS]      = {0, 12, 16, 9, 14, 11, 17, 7, 13, 9, 16, 12},
        [OX_FLOOD]      = {0, 4, 7, 2, 9, 5, 8, 11, 10, 3, 12, 14},
        [OX_FRACTURE]   = {7, 9, 4, 7, 9, 4, 7, 9, 4, 7, 9, 4},
        [OX_STILLNESS]  = {0, 4, 7, 9, 11, 14, 16, 18, 19, 20, 21, 22},
        [OX_DECEMBER]   = {0, 9, 11, 8, 4, 7, 5, 2, 0, 9, 8, 4}
    };
    uint32_t style = (uint32_t)o->style, density = (uint32_t)o->density;
    uint32_t count = 3u + density * 9u / 100u;
    if (style == OX_SOLITUDE) count = 1u + density / 25u;
    if (style == OX_STILLNESS) count = 2u + density / 25u;
    if (style == OX_PROCESSION || style == OX_SUSPENSION) count = 3u * (1u + density / 33u);
    if (style != o->history_style) {
        o->history_style = style;
        o->generation = 0;
        for (uint32_t i = 0; i < 12; i++) o->melody[i] = theme[style][i];
    } else if (!o->lock && o->mutation) {
        o->generation++;
        uint32_t changes = style == OX_STILLNESS ? 1u : 1u + (uint32_t)o->mutation / 35u;
        for (uint32_t j = 0; j < changes; j++) {
            uint32_t i = 1u + ox_below(o, count - 1u);
            int32_t d = o->melody[i] + (ox_rand(o) & 1u ? 1 : -1);
            o->melody[i] = d < 0 || d > 18 ? theme[style][i] : (uint8_t)d;
        }
    }
    if (style == OX_CANON && o->leader && o->leader->ev_n && !o->lock) {
        for (uint32_t i = 0; i < 12; i++) {
            uint32_t note = o->leader->ev[i % o->leader->ev_n].note, d = 0;
            while (note < o->root) note += 12u;
            while (d < 32u && ox_degree(o->mode, o->root, d + 1u) <= note) d++;
            o->melody[i] = (uint8_t)d;
        }
    }
    o->rng = o->score_seed;
    uint32_t step = length * 78u / (100u * count);
    uint32_t forgotten = style == OX_MEMORY ? o->generation % count : 0u;
    for (uint32_t i = 0; i < count - forgotten; i++) {
        uint32_t at = length / 24u + i * step;
        uint32_t end = length * 94u / 100u;
        uint32_t degree = o->melody[i];
        if (style == OX_CANON) at += length / 10u;
        if (style == OX_PROCESSION || style == OX_SUSPENSION) {
            at -= (i % 3u) * step * 9u / 10u;
            end = length / 24u + (i / 3u + 1u) * step * 3u;
        }
        if (style == OX_STILLNESS) at = length / 32u + i * length / 40u;
        if (style == OX_FLOOD) at = length / 32u + (2u * count - i) * i * step / count;
        if (style == OX_FRACTURE) end = at + step / (2u + i / 3u);
        if (style == OX_SOLITUDE) end = at + step / 2u;
        if (style == OX_DECEMBER && i % 4u) at += step / 3u;
        if (style == OX_STARS && i) at += ox_below(o, step / 2u);
        if (i && ox_below(o, 100u) < (uint32_t)o->tension) degree++;
        ox_ev_t *e = &o->ev[o->ev_n++];
        e->start = at;
        e->hold = end - at;
        e->note = (uint8_t)ox_degree(o->mode, o->root, degree);
        e->vel = (uint8_t)((style == OX_DECEMBER ? 55u : 64u) + ox_below(o, 24u));
        e->sound = (uint8_t)sound;
    }
}
