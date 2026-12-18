/* SPDX-License-Identifier: GPL-3.0-only */
/* FM-1 panel wiring, shared by the hardware scan and desktop simulations. */
#pragma once
enum { BTN_OCT_DOWN = 0, BTN_OCT_UP, BTN_FX, BTN_SEL, BTN_ENV, BTN_LFO, BTN_EDIT,
       BTN_GLO, BTN_HOME, BTN_SAVE, BTN_ARP, BTN_SEQ, BTN_PLAY, BTN_REC };
enum { ENC_SELECT = 0, ENC_ALGORITHM, ENC_KNOB1, ENC_KNOB2, ENC_KNOB3, ENC_KNOB4, ENC_PRESETS };
#define KEY_LED(k) (14u + (k))
