/* SPDX-License-Identifier: GPL-3.0-or-later
 * Gamepads: what each kind sends over USB, turned into one layout. */
#ifndef ML_PAD_H
#define ML_PAD_H

#include <stddef.h>
#include <stdint.h>

/* The button values are Moonlight's (Limelight.h), so they go out unchanged. */
enum {
    PAD_UP = 0x0001, PAD_DOWN = 0x0002, PAD_LEFT = 0x0004, PAD_RIGHT = 0x0008,
    PAD_START = 0x0010, PAD_SELECT = 0x0020, PAD_L3 = 0x0040, PAD_R3 = 0x0080,
    PAD_LB = 0x0100, PAD_RB = 0x0200, PAD_GUIDE = 0x0400,
    PAD_A = 0x1000, PAD_B = 0x2000, PAD_X = 0x4000, PAD_Y = 0x8000,
    PAD_TOUCH = 0x100000, PAD_MISC = 0x200000,
    PAD_LEAVE = PAD_START | PAD_SELECT | PAD_LB | PAD_RB    /* held together: end the stream */
};

enum pad_kind { PAD_NONE, PAD_X360, PAD_XONE, PAD_DS4, PAD_DS5, PAD_SWITCH, PAD_HID };

struct pad_state {                      /* sticks: right and up are positive */
    uint32_t buttons;
    uint8_t lt, rt;
    int16_t lx, ly, rx, ry;
};

struct pad_field { uint8_t report, size, used; uint16_t bit; int32_t min, max; };
struct pad_hid {                        /* where a generic pad keeps its controls */
    int ids;                            /* reports start with a number */
    unsigned buttons;
    struct pad_field button[20], hat, x, y, z, rz, rx, ry, gas, brake;
};

struct pad {
    enum pad_kind kind;
    struct pad_hid hid;
    struct pad_state state;
    uint8_t seq;
};

/* PAD_NONE: not ours. PAD_HID: perhaps, its report descriptor will tell. */
enum pad_kind pad_kind_of(unsigned vendor, unsigned product, unsigned dclass, unsigned subclass,
                          unsigned protocol);
int pad_hid_map(const uint8_t *desc, size_t len, struct pad_hid *map);   /* 0: it is a gamepad */
int pad_parse(struct pad *p, const uint8_t *data, size_t len);           /* 1: state is new */
/* What to send first (step 0, 1, ...) and to rumble. 0: nothing (more). */
size_t pad_hello(struct pad *p, int step, int player, uint8_t out[64]);
size_t pad_rumble_packet(struct pad *p, uint16_t low, uint16_t high, uint8_t out[64]);
/* An Xbox One pad wants its Guide message acknowledged. */
size_t pad_reply(struct pad *p, const uint8_t *data, size_t len, uint8_t out[64]);
const char *pad_kind_name(enum pad_kind kind);

/* ---- pad_usb.c ---- */
enum { MAX_PADS = 4 };
struct buf;
void pads_run(int on);                  /* listen to USB, or give everything back */
int pads_mask(void);
void pads_json(struct buf *out);        /* live state, for the test page */
void pads_announce(void);               /* calls pads_changed() for each pad present */
void pads_rumble(int slot, uint16_t low, uint16_t high);
/* Given by stream.c; called from USB threads. arrived: 1 new, 0 change, -1 gone. */
void pads_changed(int slot, int mask, int arrived, enum pad_kind kind,
                  const struct pad_state *state);

#endif
