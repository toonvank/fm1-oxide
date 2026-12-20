/* SPDX-License-Identifier: GPL-3.0-only */
/* OXIDE's 240 px transport. All animation state belongs to the panel, not
 * the audio interrupt. Reel motion integrates tape travel, never frame count. */
#define VIEW_MS 40u
#define TRACK_BG OX_RGB(12, 14, 19)
#define ICE OX_RGB(108, 222, 230)
#define HOT OX_RGB(255, 104, 78)
#define ALL_TILES 0x3fffffffu

typedef struct {
    uint8_t peak[240], body[240];
    uint32_t n, steps, previous_tiles, style, span, start, capture;
    uint16_t ink, from, target;
    uint32_t blend;
    uint32_t reel_steps;
    float angle[2], radius[2], travel, direction;
} tape_view_t;

static tape_view_t view[2];
static uint32_t peaks[2], levels[2];
static float tape_peaks[2];

/* RGB565 interpolation, amount in 32nds. */
static uint16_t tint(uint16_t a, uint16_t b, uint32_t amount)
{
    uint32_t rb = ((a & 0xf81fu) * (32u - amount) + (b & 0xf81fu) * amount) >> 5;
    uint32_t g = ((a & 0x07e0u) * (32u - amount) + (b & 0x07e0u) * amount) >> 5;
    return (uint16_t)((rb & 0xf81fu) | (g & 0x07e0u));
}

/* Each bit covers eight columns. Redraw the swept tape, plus both old and
 * new playheads. Merge adjacent tiles into a single DMA transfer. */
static uint32_t tiles(int32_t first, int32_t last)
{
    uint32_t a = (uint32_t)clampi(first, 0, 239) / 8u;
    uint32_t b = (uint32_t)clampi(last, 0, 239) / 8u;
    return ((2u << b) - 1u) & (ALL_TILES << a);
}

static void envelope(tape_view_t *v, const ox_t *o, uint32_t mask, uint32_t end)
{
    for (uint32_t c = 0; c < 240u; c++) {
        if (!(mask & (1u << (c / 8u)))) continue;
        uint32_t a = c * v->n / 240u, b = (c + 1u) * v->n / 240u;
        uint32_t peak = 0, sum = 0;
        if (b > end) b = end;
        for (uint32_t i = a; i < b; i += 4u) {
            uint32_t x = (uint32_t)(ox_absf(ox_pcm[o->tape[i]]) * 32768.0f);
            if (x > peak) peak = x;
            sum += x;
        }
        uint32_t h = isqrt(peak >> 5), body = isqrt((sum / (v->n / 240u)) >> 3);
        v->peak[c] = (uint8_t)(h > 30u ? 30u : h);
        v->body[c] = (uint8_t)(body > v->peak[c] ? v->peak[c] : body);
    }
}

/* Positions in sixteenths of a pixel. Crossfade between columns instead of
 * snapping; the warm wake only illuminates the recorded waveform. */
static void track_window(const tape_view_t *v, uint32_t d, int32_t top, int32_t height,
                         int32_t first, int32_t end, const int32_t head[4], uint32_t wet)
{
    int32_t mid = height / 2;
    uint16_t ink = v->ink, dim = tint(TRACK_BG, ink, 15);
    uint16_t light = wet ? HOT : OX_RGB(253, 249, 226);
    H->cv_begin(end - first, height, TRACK_BG);
    for (int32_t c = first; c < end; c++) {
        int32_t x = c - first, h = v->peak[c] * height / 64, b = v->body[c] * height / 64;
        int32_t behind = head[0] - c * 16;
        if (wet && decks[d].reverse) behind = -behind;
        uint32_t glow = (uint32_t)behind < 128u ? (128u - (uint32_t)behind) / 8u : 0u;
        H->cv_rect(x, mid - h, 1, 2 * h + 1, tint(dim, light, glow / 2u));
        if (b) H->cv_rect(x, mid - b, 1, 2 * b + 1, tint(ink, light, glow));
        if (!(c % 15)) H->cv_rect(x, 0, 1, c % 60 ? 2 : 4, OX_RGB(124, 125, 136));
        if (v->span && ((uint32_t)c + 240u - v->start) % 240u < v->span)
            H->cv_rect(x, 1, 1, 3, OX_RGB(132, 240, 189));
    }
    for (int32_t j = 3; j >= 0; j--) {
        if (head[j] < 0) continue;
        int32_t x = (head[j] >> 4) - first, y = j == 2 ? height - 4 : 1;
        uint32_t frac = (uint32_t)head[j] & 15u;
        uint16_t colour = !j ? light : j == 3 ? OX_RGB(136, 238, 206) : OX_RGB(90, 195, 255);
        if (j) {
            H->cv_rect(x - 2, y, 5, 2, colour);
            H->cv_rect(x - 1, j == 2 ? y - 1 : y + 2, 3, 1, colour);
        }
        int32_t pad = j ? 4 : 0;
        if (height <= 2 * pad) continue;
        uint32_t lift = frac < 8u ? frac : 16u - frac;
        H->cv_rect(x, pad, 1, height - 2 * pad, tint(TRACK_BG, colour, 32u - 2u * frac + lift));
        if (frac) H->cv_rect(x + 1, pad, 1, height - 2 * pad, tint(TRACK_BG, colour, 2u * frac + lift));
    }
    if (height <= 40 && height >= 18 && first < 13) {
        H->cv_rect(1 - first, mid - 9, 12, 18, d == focus ? OX_RGB(240, 169, 80) : OX_RGB(103, 116, 128));
        H->cv_text(3 - first, mid - 8, 0, d ? "B" : "A", 0);
    }
    H->cv_blit(first, 58 + top);
}

static void draw_track(uint32_t d, int32_t top, int32_t height, uint32_t repaint)
{
    tape_view_t *v = &view[d];
    const ox_t *o = &decks[d];
    uint32_t n = o->N, w = o->w, steps = o->tape_steps;
    uint32_t wet = bounce == WET_LAP && d == destination;
    uint32_t capture = o->state == OX_CAPTURE;
    if (w >= n) w = 0;
    int32_t head[4] = {(int32_t)(w * 3840u / n), -1, -1, -1};
    if (wet && o->reverse && w) head[0] = (int32_t)((n - w) * 3840u / n);
    uint32_t span = ox_span(o) * 240u / n, start = (uint32_t)o->offset * 240u / 100u;
    if (d == focus && !wet) {
        if (o->fragment) {
            uint32_t p = (uint32_t)o->fragment_pos;
            uint32_t at = o->reverse ? ox_span(o) + n - p : p;
            head[3] = (int32_t)((start * 16u + at * 3840u / n) % 3840u);
        } else {
            for (uint32_t j = 0; j < 3u; j++) {
                if (j == 2u ? o->echo == 100 : !o->echo) continue;
                head[j + 1u] = (int32_t)((o->read_pos[j] % n) * 3840u / n);
            }
        }
    }
    uint32_t cursors = 0;
    for (uint32_t j = 0; j < 4; j++) if (head[j] >= 0) {
        int32_t x = head[j] >> 4;
        cursors |= tiles(x - (j ? 2 : 8), x + (j ? 2 : 8));
    }
    uint32_t changed = cursors | v->previous_tiles;
    /* A delayed frame (e.g. settings flush) may travel farther than the
     * two playhead windows cover. Rebuild the envelope in that case. */
    uint32_t reset = invalidate_view || n != v->n || capture != v->capture || steps - v->steps > n / 16u;
    v->n = n;
    v->capture = capture;
    v->steps = steps;
    v->previous_tiles = cursors;
    envelope(v, o, reset ? ALL_TILES : changed, capture ? w : n);
    uint16_t target = o->freeze ? ICE : capture ? HOT : tape_colour(o->f, 255u);
    if (d != focus) target = tint(TRACK_BG, target, 15);
    uint32_t style = (d == focus) | (wet << 1);
    if (v->target != target) {
        v->from = v->ink;
        v->target = target;
        v->blend = v->ink && !invalidate_view ? 0u : 32u;
    }
    if (v->blend < 32u) {
        v->blend += 8u;
        target = tint(v->from, v->target, v->blend);
    }
    if (reset || repaint || v->ink != target || style != v->style || v->span != span || v->start != start)
        changed = ALL_TILES;
    v->ink = target; v->style = style; v->span = span; v->start = start;
    for (int32_t x = 0; changed; ) {
        while (!(changed & 1u)) { changed >>= 1; x += 8; }
        int32_t first = x;
        while (changed & 1u) { changed >>= 1; x += 8; }
        track_window(v, d, top, height, first, x, head, wet);
    }
}

static void draw_strip(uint32_t full, int32_t height)
{
    /* A second take opens a lane; after a bounce the surviving lane grows
     * into the freed space. Slide the boundary, not the audio positions. */
    static int32_t boundary;
    int32_t target = OTHER.recorded ? height / 2 : focus ? 0 : height;
    int32_t old = boundary;
    if (full) boundary = target;
    else boundary += clampi(target - boundary, -8, 8);
    uint32_t repaint = full || boundary != old;
    if (boundary) draw_track(0, 0, boundary, repaint);
    else view[0].n = 0;
    if (boundary < height) draw_track(1, boundary, height - boundary, repaint);
    else view[1].n = 0;
    invalidate_view = 0;
}

static float turn(float p)
{
    p -= (float)(int32_t)p;
    return p < 0.0f ? p + 1.0f : p;
}

static int32_t nearest(float x) { return (int32_t)(x + (x < 0.0f ? -0.5f : 0.5f)); }

/* Rounded pixel circles. Cache row extents so drawing a reel is mostly
 * horizontal spans, even with multiple concentric windings. */
static uint8_t widths[29][29];
static void disc(int32_t cx, int32_t cy, int32_t r, uint16_t colour)
{
    for (int32_t y = -r; y <= r; y++) {
        int32_t w = widths[r][y < 0 ? -y : y];
        H->cv_rect(cx - w, cy + y, w * 2 + 1, 1, colour);
    }
}

static void rim(int32_t cx, int32_t cy, int32_t r, uint16_t colour)
{
    for (int32_t i = 0; i <= widths[r][i]; i++) {
        int32_t w = widths[r][i];
        for (int32_t sign = -1; sign <= 1; sign += 2) {
            H->cv_rect(cx - w, cy + i * sign, 1, 1, colour);
            H->cv_rect(cx + w, cy + i * sign, 1, 1, colour);
            H->cv_rect(cx + i * sign, cy - w, 1, 1, colour);
            H->cv_rect(cx + i * sign, cy + w, 1, 1, colour);
        }
    }
}

/* Fixed highlights on the metal lip; three rotating bridges over a
 * translucent flange. Inner windings stay put as the outer layer builds. */
static void reel(int32_t cx, float radius, float angle, uint16_t tape)
{
    int32_t r = (int32_t)radius;
    uint32_t fraction = (uint32_t)((radius - (float)r) * 32.0f);
    disc(cx, 30, 28, OX_RGB(77, 80, 90));
    disc(cx, 29, 27, OX_RGB(175, 179, 188));
    disc(cx, 30, 26, OX_RGB(48, 51, 60));
    disc(cx, 30, 25, OX_RGB(13, 15, 20));
    uint16_t winding = tint(0, tape, 27);
    disc(cx, 30, r, winding);
    for (int32_t i = 11; i < r; i += 3) rim(cx, 30, i, tint(0, tape, 9));
    rim(cx, 30, r, tint(tape, (r - 11) % 3 ? winding : tint(0, tape, 9), fraction));
    rim(cx, 30, r + 1, tint(OX_RGB(13, 15, 20), tape, fraction));
    /* The tape is visible through the flange, under the rotating bridges. */
    int32_t guide = cx < 100 ? 75 : 125, y = 30 - nearest(radius);
    H->cv_line(cx, y, guide, 12, tape);
    H->cv_line(cx, y + 1, guide, 13, tint(0, tape, 20));
    for (uint32_t k = 0; k < 3; k++) {
        float p = angle + (float)k / 3.0f;
        float x = ox_sin(turn(p + 0.25f)), sy = ox_sin(turn(p));
        uint16_t steel = tint(OX_RGB(67, 71, 83), OX_RGB(166, 172, 181), (uint32_t)(15.0f - 13.0f * sy));
        for (int32_t i = 8; i <= 24; i++) {
            int32_t a = cx + nearest(x * (float)i), b = 30 + nearest(sy * (float)i);
            int32_t w = i < 12 || i > 21 ? 2 : 1;
            H->cv_rect(a - w, b - w, w * 2 + 1, w * 2 + 1, steel);
        }
        int32_t a = cx + nearest(x * 23.0f), b = 30 + nearest(sy * 23.0f);
        disc(a, b, 1, k ? OX_RGB(43, 46, 55) : OX_RGB(255, 247, 215));
        if (!k) disc(cx + nearest(x * 27.0f), 30 + nearest(sy * 27.0f), 1, OX_RGB(255, 249, 227));
    }
    disc(cx, 30, 9, OX_RGB(41, 43, 49));
    disc(cx, 30, 8, OX_RGB(174, 178, 186));
    rim(cx, 30, 7, OX_RGB(120, 124, 134));
    for (uint32_t k = 0; k < 3; k++) {
        float p = angle + ((float)k + 0.5f) / 3.0f;
        disc(cx + nearest(4.5f * ox_sin(turn(p + 0.25f))), 30 + nearest(4.5f * ox_sin(turn(p))), 2, OX_RGB(32, 34, 41));
    }
    disc(cx, 30, 1, OX_RGB(250, 246, 232));
}

static void wind(tape_view_t *v, const ox_t *o, uint32_t elapsed)
{
    uint32_t steps = o->tape_steps;
    float distance = (float)(steps - v->reel_steps) * 0.0065f;
    v->reel_steps = steps;
    float direction = o->reverse ? -1.0f : 1.0f;
    float phase = (float)o->w / (float)o->N;
    float size = 6.0f * ox_sin(turn(phase + 0.25f));
    if (v->radius[0] == 0.0f) v->direction = direction;
    float ease = elapsed >= 110u ? 1.0f : (float)elapsed / 110.0f;
    v->direction += (direction - v->direction) * ease;
    distance *= v->direction;
    v->travel = turn(v->travel + distance / 48.0f);
    for (uint32_t i = 0; i < 2; i++) {
        v->radius[i] = 17.0f + (i ? -size : size);
        v->angle[i] = turn(v->angle[i] + distance * 0.159155f / v->radius[i]);
    }
}

static void meter(int32_t cx, uint32_t side, uint16_t ink)
{
    /* Blend linear and square-root scales. These are pre-MASTER samples:
     * the output guard in ox_master reaches full scale at 26000. */
    uint32_t peak = peaks[side] > 26000u ? 26000u : peaks[side];
    uint32_t level = (isqrt(peak * 10000u / 26000u) + peak / 260u) / 2u;
    peaks[side] = 0;
    levels[side] = level > levels[side] ? level : (levels[side] * 2u + level) / 3u;
    for (int32_t i = 0; i < 8; i++) {
        uint16_t bar = (uint32_t)i * 12u + 4u < levels[side] ? (i == 7 ? HOT : ink) : OX_RGB(43, 45, 50);
        H->cv_rect(cx + (side ? 10 + i * 4 : -12 - i * 4), 45, 3, 5, bar);
    }
}

static void draw_reels(uint32_t elapsed)
{
    for (uint32_t d = 0; d < 2; d++) wind(&view[d], &decks[d], elapsed);
    tape_view_t *v = &view[focus];
    uint16_t tape = OX.freeze ? ICE : tape_colour(OX.f, 255u);
    uint32_t wet = bounce == WET_LAP;
    uint16_t ink = wet ? HOT : tape;
    int32_t gap = nearest((1.0f - OX.spd) * 4.0f);
    int32_t travel = nearest(v->travel * 48.0f);
    /* Only the 200 px occupied by the mechanism cross the SPI bus. */
    H->cv_begin(200, 60, 0);
    for (uint32_t i = 0; i < 2; i++) reel(i ? 170 : 30, v->radius[i], v->angle[i], tape);
    /* Magnetic coating and the splice travel with the tape. A little slack
     * develops as the motor coasts down and the pressure pad lifts. */
    for (int32_t x = 0; x < 50; x++) {
        int32_t y = 12 + gap * x * (50 - x) / 625;
        uint32_t at = (uint32_t)(x + 48 - travel);
        uint32_t h = v->peak[(OX.w * 240u / OX.N + 265u - (uint32_t)x) % 240u];
        uint16_t c = tint(0, ink, 16u + (h >> 1));
        H->cv_rect(75 + x, y, 1, 2, at % 24u == 0 ? OX_RGB(252, 235, 192) : c);
    }
    for (int32_t x = 75; x <= 125; x += 50) {
        disc(x, 16, 4, OX_RGB(89, 95, 106));
        disc(x, 16, 3, OX_RGB(197, 200, 207));
        disc(x, 16, 1, OX_RGB(27, 29, 35));
        float p = v->travel * 2.0f;
        H->cv_rect(x + nearest(3.0f * ox_sin(turn(p + 0.25f))), 16 + nearest(3.0f * ox_sin(turn(p))), 1, 1, 0);
    }
    int32_t y = 15 + gap * 2;
    H->cv_rect(93, y, 14, 4, OX_RGB(173, 176, 184));
    H->cv_rect(87, y + 4, 26, 11, OX_RGB(70, 74, 85));
    H->cv_rect(89, y + 3, 22, 2, OX_RGB(138, 142, 152));
    H->cv_rect(92, y + 7, 16, 6, OX_RGB(22, 23, 28));
    if (wet) H->cv_rect(93, y + 8, 1 + (int32_t)(13u - 13u * remaining / decks[destination].N), 4, HOT);
    else if (OX.motor && (ox_recording(&OX) || (OX.autoplay && OX.state == OX_CAPTURE)))
        H->cv_rect(97, y + 8, 6, 4, OX.live_peak > 0.004f || OX.state == OX_CAPTURE ? HOT : OX_RGB(145, 39, 39));
    else H->cv_rect(97, y + 8, 6, 4, tint(0, ink, 18));
    meter(100, 0, ink);
    meter(100, 1, ink);
    if (!OX.motor) H->cv_rect(96, 43, 9, 9, HOT);
    else for (int32_t i = 0; i <= 9; i++) {
        int32_t h = (10 - i) / 2;
        H->cv_rect(100 + (OX.reverse ? 4 - i : i - 4), 47 - h, 1, 2 * h + 1, ink);
    }
    if (OX.lock) H->cv_text(62, 24, 0, "LCK", OX_RGB(255, 200, 125));
    if (OX.reverse) H->cv_text(115, 24, 0, "REV", ICE);
    H->cv_blit(20, 124);
}

static void draw_transport(uint32_t now, uint32_t full)
{
    static int32_t heights[2];
    static uint32_t deck;
    if (full) {
        for (uint32_t r = 1; r <= 28; r++)
            for (uint32_t y = 0; y <= r; y++)
                widths[r][y] = (uint8_t)isqrt(r * r + r / 2u - y * y);
        invalidate_view = 1;
    }
    if (full || deck != focus) {
        deck = focus;
        tape_peaks[0] = tape_peaks[1] = 0.0f;
        heights[0] = heights[1] = -1;
        H->text(0, 166, 20, 0, "IN", HOT, 1);
        H->text(220, 166, 20, 0, "TP", ICE, 1);
    }
    if (OX.input_peak > tape_peaks[0]) tape_peaks[0] = OX.input_peak;
    if (OX.playback_peak > tape_peaks[1]) tape_peaks[1] = OX.playback_peak;
    for (uint32_t i = 0; i < 2; i++) {
        uint32_t level = meter_peak[i];
        if (level > peaks[i]) peaks[i] = level;
    }
    /* Stagger transfers so the key scanner gets a turn between canvases. */
    if (full || (now - last_strip >= VIEW_MS && now - last_strip >= now - last_reels)) {
        draw_strip(full, 64);
        last_strip = now;
    } else if (now - last_reels >= VIEW_MS) {
        draw_reels(now - last_reels);
        /* Two narrow meters outside the reel canvas. Leave the stereo pair
         * between the reels for the combined signal after the room. */
        for (uint32_t i = 0; i < 2; i++) {
            int32_t x = i ? 227 : 7;
            int32_t h = (int32_t)isqrt((uint32_t)(1600.0f * (tape_peaks[i] > 1.0f ? 1.0f : tape_peaks[i])));
            tape_peaks[i] *= 0.58f;
            if (h == heights[i]) continue;
            if (h < 40) H->fill(x, 125, 6, 40 - h, OX_RGB(43, 45, 50));
            if (h) H->fill(x, 165 - h, 6, h, i ? ICE : HOT);
            heights[i] = h;
        }
        last_reels = now;
    }
}
