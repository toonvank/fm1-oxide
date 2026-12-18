/* SPDX-License-Identifier: GPL-3.0-only */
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
