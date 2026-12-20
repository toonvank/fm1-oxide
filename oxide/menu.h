/* SPDX-License-Identifier: GPL-3.0-only */
/* A menu item names the same button and layer as its physical shortcut.
 * Browsing never sends panel events or changes the live tape. */
enum { DIRECT, WITH_GLO, WITH_HOME };
enum { HOLD_MS = 350 };
static uint32_t menu_open, menu_row, menu_confirm, home_tap, home_since, glo_since;
static const char *knob_hint;
static uint32_t hint_until;

typedef struct {
    uint8_t layer, button;
    const char *title, *detail, *shortcut;
} action_t;

static const action_t actions[] = {
    {DIRECT, BTN_LFO, "Freeze tape", "Pause wear and recording", "LFO"},
    {DIRECT, BTN_FX, "Play backwards", "Reverse this tape only", "FX"},
    {DIRECT, BTN_REC, "Record keys", "Add your playing to the loop", "REC"},
    {WITH_GLO, BTN_PLAY, "Switch to tape B", "Control B without stopping A", "GLO + PLAY"},
    {WITH_GLO, BTN_EDIT, "Open Studio", "Edit speed, sound and mix", "GLO + EDIT"},
    {DIRECT, BTN_PLAY, "Pause tape", "Live keys still sound", "PLAY"},
    {WITH_HOME, BTN_ARP, "Stop all", "Silence both tapes and tails", "HOME + ARP"},
    {DIRECT, BTN_ARP, "Turn on Auto", "Compose on the next tape", "ARP"},
    {DIRECT, BTN_SEQ, "Queue new tape", "Replace this loop at its end", "SEQ"},
    {DIRECT, BTN_SEL, "Change chord", "Play a chord with one key", "SCL"},
    {DIRECT, BTN_ENV, "Hold notes", "Sustain keys after release", "ENV"},
    {DIRECT, BTN_EDIT, "Lock phrase", "Repeat the Auto variation", "EDIT"},
    {WITH_HOME, BTN_EDIT, "Next tape effect", "Color playback, keep the take", "HOME + EDIT"},
    {WITH_HOME, BTN_SEL, "Plain playback", "Remove the tape effect", "HOME + SCL"},
    {WITH_HOME, BTN_PLAY, "Mute tape", "Keep this tape turning", "HOME + PLAY"},
    {WITH_HOME, BTN_SEQ, "Solo tape", "Hear only this tape", "HOME + SEQ"},
    {WITH_GLO, BTN_LFO, "Hold reverb", "Sustain the room sound", "GLO + LFO"},
    {DIRECT, BTN_SAVE, "Save settings", "Audio needs USB export", "SAVE"},
    {WITH_GLO, BTN_ARP, "Start Journey", "Replaces BOTH tapes", "GLO + ARP twice"},
    {WITH_HOME, BTN_ENV, "Clear tape", "Erase this tape and record", "HOME + ENV twice"},
    {WITH_HOME, BTN_FX, "Mirror tape", "Replace other tape in reverse", "HOME + FX twice"},
    {WITH_GLO, BTN_REC, "Mix both: dry", "Merge loops, free other tape", "GLO + REC twice"},
    {WITH_HOME, BTN_REC, "Mix both: wet", "Merge with effects, free one", "HOME + REC twice"}
};
#define ACTION_COUNT (sizeof actions / sizeof actions[0])

/* State-dependent labels describe what pressing EDIT will do next. */
static action_t action_at(uint32_t row)
{
    action_t a = actions[row];
    if (a.layer == WITH_GLO) {
        switch (a.button) {
        case BTN_PLAY: if (focus) { a.title = "Switch to tape A"; a.detail = "Control A without stopping B"; } break;
        case BTN_EDIT: if (studio) { a.title = "Leave Studio"; a.detail = "Restore the four tape knobs"; } break;
        case BTN_LFO: if (MASTER.hold_room) { a.title = "Release reverb"; a.detail = "Let the room fade away"; } break;
        case BTN_ARP:
            if (journey) { a.title = "Stop Journey"; a.detail = "Keep both loops playing"; a.shortcut = "GLO + ARP"; }
            break;
        }
    } else if (a.layer == WITH_HOME) {
        if (a.button == BTN_PLAY && OX.mute) { a.title = "Unmute tape"; a.detail = "Bring this tape back"; }
        if (a.button == BTN_SEQ && solo == focus + 1u) { a.title = "End solo"; a.detail = "Return to the mix"; }
    } else {
        switch (a.button) {
        case BTN_LFO: if (OX.freeze) { a.title = "Resume wear"; a.detail = "Age again, restore REC"; } break;
        case BTN_FX: if (OX.reverse) { a.title = "Play forwards"; a.detail = "Return to normal direction"; } break;
        case BTN_REC: if (ox_recording(&OX)) { a.title = "Stop recording"; a.detail = "Play over the loop freely"; } break;
        case BTN_PLAY: if (!OX.motor) { a.title = "Resume tape"; a.detail = "Continue where it stopped"; } break;
        case BTN_ARP:
            if (journey) { a.title = "Leave Journey"; a.detail = "End the automatic sequence"; }
            else if (OX.autoplay) { a.title = "Turn off Auto"; a.detail = "Play the next tape yourself"; }
            break;
        case BTN_SEQ:
            if (OX.seq_queued || (journey && OTHER.seq_queued)) {
                a.title = "Cancel new tape"; a.detail = journey ? "End Journey, keep the loops" : "Keep the current take";
            } else if (journey) a.detail = "End Journey, replace at wrap";
            break;
        case BTN_ENV: if (pedal_down) { a.title = "Release notes"; a.detail = "Lift the sustain pedal"; } break;
        case BTN_EDIT: if (OX.lock) { a.title = "Unlock phrase"; a.detail = "Allow Auto variations"; } break;
        }
    }
    return a;
}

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
    if (studio && id >= ENC_KNOB1 && id <= ENC_KNOB4)
        return studio_hint[page * 4u + id - ENC_KNOB1];
    return id <= ENC_PRESETS ? tape[id] : 0;
}
