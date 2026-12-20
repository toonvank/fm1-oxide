/* SPDX-License-Identifier: GPL-3.0-only */
#pragma once
#include <stdint.h>
#include "../firmware/controls.h"

/* The hardware and the desktop screen recorder supply the same I/O. */
enum { OX_SMALL, OX_LARGE, OX_MEDIUM }; /* 8x16, 16x32, 12x24 */
typedef struct {
    uint32_t (*ms)(void);
    uint32_t (*rand)(void);
    void (*log)(const char *);
    int (*load)(void *, uint32_t);
    void (*save)(const void *, uint32_t);
    void (*led)(uint32_t id, uint32_t brightness);
    void (*fill)(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t color);
    void (*text)(int32_t x, int32_t y, int32_t w, uint32_t size, const char *, uint16_t color, uint32_t center);
    void (*cv_begin)(int32_t w, int32_t h, uint16_t background);
    void (*cv_rect)(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t color);
    void (*cv_line)(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint16_t color);
    void (*cv_text)(int32_t x, int32_t y, uint32_t big, const char *, uint16_t color);
    void (*cv_blit)(int32_t x, int32_t y);
} oxide_io_t;

enum { OX_BTN_DOWN = 0x100, OX_BTN_UP = 0x200, OX_TURN = 0x300 };
enum { OX_FILE_BEGIN = 'B', OX_FILE_DATA = 'D', OX_FILE_END = 'E', OX_DATA_MAX = 512 };

void oxide_init(const oxide_io_t *io);
void oxide_ui(uint32_t event, int32_t clicks);
void oxide_note(uint32_t key, uint32_t velocity);
void oxide_cc(uint32_t controller, uint32_t value);
void oxide_render(int32_t *out, uint32_t frames);
void oxide_draw(uint32_t full);
int oxide_data(const uint8_t *payload, uint32_t size);
