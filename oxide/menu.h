/* SPDX-License-Identifier: GPL-3.0-only */
/* HOME opens a list of tasks. SELECT moves within a page; only OCT+
 * executes an item. Destructive edits have their own confirmation. */
enum { DIRECT, WITH_GLO, WITH_HOME, CLEAR_ACTION, ERASE_ACTION, CLEAN_ACTION, LIGHTS_ACTION };
enum { HOLD_MS = 350 };
enum { CLOSED, TASKS, ITEMS };
static uint32_t menu_open, menu_task, menu_row, menu_confirm, home_tap, home_since, glo_since;
static const char *panel_hint;
static uint32_t hint_until;
static void popup(const char *s, uint32_t v, int has_v);

typedef struct {
    uint8_t layer, button;
    const char *title, *detail;
} action_t;

static const action_t tape_actions[] = {
    {WITH_GLO, BTN_PLAY, "Switch to tape B", "Or just tap GLO"},
    {CLEAN_ACTION, 0, "Clean sound", "No hiss, no wear"},
    {DIRECT, BTN_LFO, "Freeze tape", "Pause wear and REC"},
    {DIRECT, BTN_FX, "Play backwards", "Reverse this loop"},
    {DIRECT, BTN_PLAY, "Pause tape", "Keys still play"},
    {WITH_HOME, BTN_ARP, "Stop all", "Silence both tapes"}
};
static const action_t record_actions[] = {
    {DIRECT, BTN_REC, "Record keys", "Add notes to loop"},
    {DIRECT, BTN_SEQ, "Queue new tape", "Replace at loop end"},
    {ERASE_ACTION, 0, "Erase section", "Rub out as it plays"},
    {CLEAR_ACTION, 0, "Clear tape", "Start a blank take"},
    {DIRECT, BTN_SAVE, "Save settings", "Audio needs USB"}
};
static const action_t key_actions[] = {
    {DIRECT, BTN_SEL, "Change chord", "One key plays more"},
    {DIRECT, BTN_ENV, "Hold notes", "ENV: sustain keys"},
    {DIRECT, BTN_EDIT, "Lock phrase", "Repeat Auto phrase"},
    {DIRECT, BTN_ARP, "Turn on Auto", "Write the next loop"},
    {WITH_GLO, BTN_ARP, "Start Journey", "Replaces BOTH tapes"},
    {LIGHTS_ACTION, 0, "Key lights off", "Hide playing notes"}
};
static const action_t mix_actions[] = {
    {WITH_HOME, BTN_PLAY, "Mute tape", "Keep tape turning"},
    {WITH_HOME, BTN_SEQ, "Solo tape", "Hear only this tape"},
    {WITH_HOME, BTN_EDIT, "Next tape effect", "Change playback"},
    {WITH_HOME, BTN_SEL, "Plain playback", "Remove tape effect"},
    {WITH_GLO, BTN_LFO, "Hold reverb", "Sustain room sound"}
};
static const action_t copy_actions[] = {
    {WITH_HOME, BTN_FX, "Mirror tape", "Copy in reverse"},
    {WITH_GLO, BTN_REC, "Mix both: dry", "Merge before FX"},
    {WITH_HOME, BTN_REC, "Mix both: wet", "Merge with effects"}
};
#define COUNT(a) (sizeof (a) / sizeof (a)[0])
static const struct {
    const char *title, *detail;
    const action_t *items;
    uint32_t count;
} tasks[] = {
    {"Tape", "Switch, freeze, play", tape_actions, COUNT(tape_actions)},
    {"Record / erase", "New loop or clear", record_actions, COUNT(record_actions)},
    {"Studio knobs", "Edit sound & levels", 0, 0},
    {"Keys & Auto", "Chords and Journey", key_actions, COUNT(key_actions)},
    {"Mix & effects", "Mute, solo, reverb", mix_actions, COUNT(mix_actions)},
    {"Copy / combine", "Mirror or mix A+B", copy_actions, COUNT(copy_actions)}
};

static uint32_t all_clean(void) { return decks[0].stock == OX_CLEAN && decks[1].stock == OX_CLEAN; }

/* State-dependent labels describe what pressing OCT+ will do next. */
static action_t action_at(uint32_t row)
{
    if (menu_open == TASKS)
        return (action_t){DIRECT, 0, tasks[row].title, tasks[row].detail};
    action_t a = tasks[menu_task].items[row];
    if (a.layer == WITH_GLO) {
        switch (a.button) {
        case BTN_PLAY: if (focus) a.title = "Switch to tape A"; break;
        case BTN_LFO: if (MASTER.hold_room) { a.title = "Release reverb"; a.detail = "Let the room fade"; } break;
        case BTN_ARP:
            if (journey) { a.title = "Stop Journey"; a.detail = "Keep both loops"; }
            break;
        }
    } else if (a.layer == WITH_HOME) {
        if (a.button == BTN_PLAY && OX.mute) { a.title = "Unmute tape"; a.detail = "Hear this tape"; }
        if (a.button == BTN_SEQ && solo == focus + 1u) { a.title = "End solo"; a.detail = "Return to the mix"; }
    } else if (a.layer == DIRECT) {
        switch (a.button) {
        case BTN_LFO: if (OX.freeze) { a.title = "Resume wear"; a.detail = "Restore wear & REC"; } break;
        case BTN_FX: if (OX.reverse) { a.title = "Play forwards"; a.detail = "Normal direction"; } break;
        case BTN_REC: if (ox_recording(&OX)) { a.title = "Stop recording"; a.detail = "Play over the loop"; } break;
        case BTN_PLAY: if (!OX.motor) { a.title = "Resume tape"; a.detail = "Continue playback"; } break;
        case BTN_ARP:
            if (journey) { a.title = "Leave Journey"; a.detail = "End the sequence"; }
            else if (OX.autoplay) { a.title = "Turn off Auto"; a.detail = "Play the next loop"; }
            break;
        case BTN_SEQ:
            if (OX.seq_queued || (journey && OTHER.seq_queued)) {
                a.title = "Cancel new tape"; a.detail = journey ? "End Journey & keep" : "Keep current take";
            } else if (journey) a.detail = "End Journey & redo";
            break;
        case BTN_ENV: if (pedal_down) { a.title = "Release notes"; a.detail = "ENV: lift pedal"; } break;
        case BTN_EDIT: if (OX.lock) { a.title = "Unlock phrase"; a.detail = "Vary Auto phrase"; } break;
        }
    }
    if (a.layer == CLEAN_ACTION && all_clean()) { a.title = "Worn tape sound"; a.detail = "Hiss and wear back"; }
    if (a.layer == LIGHTS_ACTION && lights_off) { a.title = "Key lights on"; a.detail = "Show playing notes"; }
    return a;
}

/* CLEAN is a tape stock, so STUDIO and GLO + K1 can still set it per deck. The
 * menu sets both: an empty second tape must not leave its hiss behind. */
static void toggle_clean(void)
{
    static uint8_t worn[2];                     /* the stock to go back to; CLASSIC after a restart */
    uint32_t restore = all_clean();
    for (uint32_t d = 0; d < 2; d++) {
        if (restore) decks[d].stock = worn[d];
        else if (decks[d].stock != OX_CLEAN) {
            worn[d] = (uint8_t)decks[d].stock;
            decks[d].stock = OX_CLEAN;
        }
    }
    popup(restore ? "WORN TAPE" : "CLEAN SOUND", 0, 0);
}

/* An armed mix or copy names its destination, so changing tapes cancels it. */
static void switch_tape(uint32_t now)
{
    focus ^= 1u;
    arm_until = 0;
    popup(focus ? "TAPE B" : "TAPE A", 0, 0);
    panel_hint = focus ? "Keys and knobs now on B" : "Keys and knobs now on A";
    hint_until = now + 2400u;
}

static const char *button_hint(uint32_t id)
{
    switch (id) {
    case BTN_ENV: return pedal_down ? "ENV: hold released notes" : "ENV: release held notes";
    case BTN_LFO: return OX.freeze ? "LFO: pause tape wear" : "LFO: tape wears again";
    case BTN_FX: return OX.reverse ? "FX: loop plays backwards" : "FX: loop plays forwards";
    case BTN_SEL: return OX.chord ? "SCL: one key plays a chord" : "SCL: one note per key";
    case BTN_EDIT: return OX.lock ? "EDIT: repeat Auto phrase" : "EDIT: allow new variations";
    case BTN_ARP: return OX.autoplay ? "ARP: compose next loop" : "ARP: play next loop yourself";
    case BTN_REC: return ox_recording(&OX) ? "REC: add notes to tape" : "REC: play without recording";
    case BTN_PLAY: return OX.motor ? "PLAY: resume this tape" : "PLAY: keys still sound";
    case BTN_SAVE: return "SAVE: settings only, no audio";
    default: return 0;
    }
}

static const char *const studio_pages[] = {
    "Motor", "Oxide", "Score", "Mix", "Space", "Input", "Feel",
    "Levels", "Tape wear", "Loop & FX", "Journey"
};
/* The last pages expose the shifted encoders as ordinary labelled knobs.
 * Route them through the same range checks and popups as the shortcuts. */
enum { ROUTED_PAGE = 7 };
static const struct { uint8_t layer, encoder; const char *label, *hint; } routes[] = {
    {WITH_HOME, ENC_SELECT, "Volume", "Playback level of this tape"},
    {WITH_HOME, ENC_PRESETS, "Pan", "Place tape left or right"},
    {WITH_GLO, ENC_PRESETS, "Input", "Level of this instrument"},
    {WITH_HOME, ENC_KNOB4, "Fade", "Time to fade on mute or solo"},
    {WITH_GLO, ENC_KNOB1, "Stock", "Type of tape material"},
    {WITH_GLO, ENC_KNOB2, "Pattern", "Where damage appears"},
    {WITH_GLO, ENC_KNOB3, "Curve", "When the tape wears out"},
    {DIRECT, ENC_KNOB2, "Wear", "Damage on each pass"},
    {WITH_HOME, ENC_KNOB2, "Cut", "Repeat a short section"},
    {WITH_HOME, ENC_KNOB3, "Start", "Where the section begins"},
    {WITH_GLO, ENC_SELECT, "Echo", "Blend in stereo repeats"},
    {WITH_GLO, ENC_KNOB4, "Tail", "Reverb decay on both tapes"},
    {WITH_HOME, ENC_ALGORITHM, "Scene", "Choose before starting"},
    {WITH_HOME, ENC_KNOB1, "Stage", "Time per movement"},
    {WITH_GLO, ENC_ALGORITHM, "Key", "Root note for chords and Auto"},
    {DIRECT, ENC_ALGORITHM, "Scale", "Scale for chords and Auto"}
};
_Static_assert(COUNT(routes) == (COUNT(studio_pages) - ROUTED_PAGE) * 4, "four knobs per page");

static const char *turn_hint(uint32_t id)
{
    static const char *const tape[] = {
        "Length of the NEXT tape", "Scale for chords and Auto", "Minutes before the tape dies",
        "Damage on each pass", "Drive and digital grit", "Reverb on both tapes", "Sound for keys and next take"
    };
    static const char *const studio_hint[] = {
        "Slow the loop in semitones", "Slow pitch drift", "Fast pitch wobble", "Fine detune below pitch",
        "Old loop in the next take", "Copy in the other tape", "Faint echoes on the tape", "Break the loop into grains",
        "How Auto writes a phrase", "Notes in the next phrase", "Vary future Auto takes", "Raise notes in the scale",
        "Dip when other tape plays", "Left tape A / right tape B", "Choose background sound", "Background volume",
        "Octave in the reverb", "Blend into reverb", "Darker, more distant sound", "Resonate at two pitches",
        "Brightness of new notes", "Fade in new notes", "Length after key release", "Tune in cents",
        "Wavering earlier sound", "Soften and narrow stereo", "Temporary dips in volume", "Swells and fewer Auto notes"
    };
    if (studio && id >= ENC_KNOB1 && id <= ENC_KNOB4) {
        if (page >= ROUTED_PAGE)
            return routes[(page - ROUTED_PAGE) * 4u + id - ENC_KNOB1].hint;
        return studio_hint[page * 4u + id - ENC_KNOB1];
    }
    return id <= ENC_PRESETS ? tape[id] : 0;
}
