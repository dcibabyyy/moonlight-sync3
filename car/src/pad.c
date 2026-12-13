/* SPDX-License-Identifier: GPL-3.0-or-later
 * Gamepad reports. No USB here, so every line can be tested on a PC.
 * Layouts: Linux hid-playstation, hid-nintendo and xpad document the same bytes. */
#include "pad.h"

#include <string.h>

static int16_t le16(const uint8_t *p)
{
    return (int16_t)(uint16_t)(p[0] | p[1] << 8);
}

static int16_t stick8(int v)            /* 0..255, 128 in the middle */
{
    int s = (v - 128) * 257;

    return (int16_t)(v == 128 || v == 127 ? 0 : s > 32767 ? 32767 : s < -32768 ? -32768 : s);
}

static int16_t flip(int v)
{
    return (int16_t)(v <= -32768 ? 32767 : -v);
}

static uint32_t hat_buttons(unsigned hat)   /* 0 up, clockwise, 8 and more: none */
{
    static const uint8_t map[8] = {
        PAD_UP, PAD_UP | PAD_RIGHT, PAD_RIGHT, PAD_RIGHT | PAD_DOWN, PAD_DOWN,
        PAD_DOWN | PAD_LEFT, PAD_LEFT, PAD_LEFT | PAD_UP
    };
    return hat < 8 ? map[hat] : 0;
}

static uint32_t bits(unsigned value, const uint32_t *map, unsigned count)
{
    uint32_t out = 0;
    unsigned i;

    for (i = 0; i < count; i++)
        if (value >> i & 1)
            out |= map[i];
    return out;
}

const char *pad_kind_name(enum pad_kind kind)
{
    static const char *const name[] = {
        "none", "Xbox 360", "Xbox", "PlayStation 4", "PlayStation 5", "Switch Pro", "USB gamepad"
    };
    return (unsigned)kind < sizeof(name) / sizeof(name[0]) ? name[kind] : "?";
}

enum pad_kind pad_kind_of(unsigned vendor, unsigned product, unsigned dclass, unsigned subclass,
                          unsigned protocol)
{
    if (vendor == 0x05ac)               /* Apple: CarPlay's business */
        return PAD_NONE;
    if (dclass == 0xff && subclass == 0x5d && protocol == 0x01)
        return PAD_X360;
    if (dclass == 0xff && subclass == 0x47 && protocol == 0xd0)
        return PAD_XONE;
    if (dclass != 3)
        return PAD_NONE;
    if (vendor == 0x054c && (product == 0x05c4 || product == 0x09cc || product == 0x0ba0))
        return PAD_DS4;
    if (vendor == 0x054c && (product == 0x0ce6 || product == 0x0df2))
        return PAD_DS5;
    if (vendor == 0x057e && product == 0x2009)
        return PAD_SWITCH;
    if (subclass == 1)                  /* boot keyboard or mouse */
        return PAD_NONE;
    return PAD_HID;
}

/* ---- generic HID ---- */

int pad_hid_map(const uint8_t *d, size_t len, struct pad_hid *map)
{
    struct { uint16_t page; int32_t min, max; uint32_t size, count; uint8_t id; } g, stack[4];
    uint16_t bit[256];                  /* next free bit of each report */
    uint32_t usage[32], first = 0, last = 0;
    unsigned usages = 0, depth = 0, have_range = 0, gamepad = 0, level = 0, i;
    size_t at = 0;

    memset(map, 0, sizeof(*map));
    memset(&g, 0, sizeof(g));
    memset(stack, 0, sizeof(stack));
    memset(bit, 0, sizeof(bit));
    while (at < len) {
        unsigned tag = d[at] & 0xfc, n = d[at] & 3, k;
        uint32_t u = 0;
        int32_t s;

        if (d[at] == 0xfe) {            /* long item */
            at += at + 1 < len ? 3u + d[at + 1] : len;
            continue;
        }
        n = n == 3 ? 4 : n;
        if (at + 1 + n > len)
            break;
        for (k = 0; k < n; k++)
            u |= (uint32_t)d[at + 1 + k] << (8 * k);
        s = n == 1 ? (int8_t)u : n == 2 ? (int16_t)u : (int32_t)u;
        at += 1 + n;
        switch (tag) {
        case 0x04: g.page = (uint16_t)u; break;
        case 0x14: g.min = s; break;
        case 0x24: g.max = g.min >= 0 ? (int32_t)u : s; break;
        case 0x74: g.size = u; break;
        case 0x94: g.count = u; break;
        case 0x84: g.id = (uint8_t)u; map->ids = 1; break;
        case 0xa4:
            if (depth < 4)
                stack[depth++] = g;
            break;
        case 0xb4:
            if (depth > 0)
                g = stack[--depth];
            break;
        case 0x08:
            if (usages < 32)
                usage[usages++] = n == 4 ? u : (uint32_t)g.page << 16 | u;
            break;
        case 0x18: first = n == 4 ? u : (uint32_t)g.page << 16 | u; have_range = 1; break;
        case 0x28: last = n == 4 ? u : (uint32_t)g.page << 16 | u; break;
        case 0xa0:                      /* collection: joystick or gamepad */
            if (level++ == 0 && usages > 0 && (usage[0] == 0x10004 || usage[0] == 0x10005))
                gamepad = 1;
            usages = have_range = 0;
            break;
        case 0xc0:
            if (level > 0)
                level--;
            usages = have_range = 0;
            break;
        case 0x80:                      /* input */
            if (g.size > 32 || g.count > 512)
                return -1;
            for (i = 0; i < g.count; i++) {
                uint32_t what = have_range ? (first + i <= last ? first + i : 0)
                    : usages > 0 ? usage[i < usages ? i : usages - 1] : 0;
                struct pad_field *f = NULL;

                switch (what) {
                case 0x10030: f = &map->x; break;
                case 0x10031: f = &map->y; break;
                case 0x10032: f = &map->z; break;
                case 0x10033: f = &map->rx; break;
                case 0x10034: f = &map->ry; break;
                case 0x10035: f = &map->rz; break;
                case 0x10039: f = &map->hat; break;
                case 0x200c4: f = &map->gas; break;
                case 0x200c5: f = &map->brake; break;
                default:
                    if (what > 0x90000 && what <= 0x90014) {
                        f = &map->button[what - 0x90001];
                        if (what - 0x90000 > map->buttons && !(u & 1))
                            map->buttons = what - 0x90000;
                    }
                }
                if (f != NULL && !f->used && !(u & 1) && g.size > 0) {
                    f->used = 1;
                    f->report = g.id;
                    f->size = (uint8_t)g.size;
                    f->bit = bit[g.id];
                    f->min = g.min;
                    f->max = g.max;
                }
                if (bit[g.id] + g.size > 8 * 1024)
                    return -1;
                bit[g.id] = (uint16_t)(bit[g.id] + g.size);
            }
            usages = have_range = 0;
            break;
        case 0x90:
        case 0xb0:                      /* output, feature */
            usages = have_range = 0;
            break;
        default:
            break;
        }
    }
    return gamepad && map->x.used && map->y.used && map->buttons >= 4 ? 0 : -1;
}

static int field(const struct pad_field *f, unsigned id, const uint8_t *data, size_t len,
                 int32_t *out)
{
    uint32_t v = 0;
    unsigned i;

    if (!f->used || f->report != id || f->bit + f->size > 8 * len)
        return 0;
    for (i = 0; i < f->size; i++)
        if (data[(f->bit + i) / 8] >> ((f->bit + i) % 8) & 1)
            v |= 1u << i;
    if (f->min < 0 && f->size < 32 && (v >> (f->size - 1) & 1))
        v |= ~0u << f->size;
    *out = (int32_t)v;
    return 1;
}

static int16_t scale(const struct pad_field *f, int32_t v)
{
    int64_t span = (int64_t)f->max - f->min, s;

    if (span <= 0)
        return 0;
    s = ((int64_t)v - f->min) * 65535 / span - 32768;
    if (s > -400 && s < 400)            /* the middle of an even range is not exact */
        s = 0;
    return (int16_t)(s < -32768 ? -32768 : s > 32767 ? 32767 : s);
}

static uint8_t trigger(const struct pad_field *f, int32_t v)
{
    return (uint8_t)(((int)scale(f, v) + 32768) >> 8);
}

static int parse_hid(struct pad *p, const uint8_t *data, size_t len)
{
    /* Buttons 1..15 as Android numbers them, or as DirectInput pads do. */
    static const uint32_t android[] = {
        PAD_A, PAD_B, 0, PAD_X, PAD_Y, 0, PAD_LB, PAD_RB, 0, 0, PAD_SELECT, PAD_START, PAD_GUIDE,
        PAD_L3, PAD_R3
    };
    static const uint32_t direct[] = {
        PAD_X, PAD_A, PAD_B, PAD_Y, PAD_LB, PAD_RB, 0, 0, PAD_SELECT, PAD_START, PAD_L3, PAD_R3,
        PAD_GUIDE
    };
    const struct pad_hid *m = &p->hid;
    struct pad_state *s = &p->state;
    int is_android = m->buttons >= 15, hit = 0;
    const uint32_t *map = is_android ? android : direct;
    const struct pad_field *right_x = &m->z, *right_y = &m->rz, *lt = NULL, *rt = NULL;
    unsigned id = 0, i, count = is_android ? 15 : 13, lt_button = is_android ? 8 : 6;
    int32_t v;

    if (m->ids) {
        if (len < 1)
            return 0;
        id = data[0];
        data++;
        len--;
    }
    if (!m->rz.used && m->rx.used && m->ry.used) {
        right_x = &m->rx;
        right_y = &m->ry;
    } else if (m->rx.used && m->ry.used) {
        lt = &m->rx;
        rt = &m->ry;
    }
    if (m->brake.used && m->gas.used) {
        lt = &m->brake;
        rt = &m->gas;
    }
    if (m->button[0].used && m->button[0].report == id) {
        s->buttons &= PAD_UP | PAD_DOWN | PAD_LEFT | PAD_RIGHT;
        for (i = 0; i < count; i++)
            if (field(&m->button[i], id, data, len, &v) && v)
                s->buttons |= map[i];
        hit = 1;
        if (lt == NULL) {
            s->lt = field(&m->button[lt_button], id, data, len, &v) && v ? 255 : 0;
            s->rt = field(&m->button[lt_button + 1], id, data, len, &v) && v ? 255 : 0;
        }
    }
    if (field(&m->hat, id, data, len, &v)) {
        s->buttons &= ~(uint32_t)(PAD_UP | PAD_DOWN | PAD_LEFT | PAD_RIGHT);
        if (v >= m->hat.min && v <= m->hat.max)
            s->buttons |= hat_buttons((unsigned)(v - m->hat.min) * (m->hat.max - m->hat.min == 3 ? 2u : 1u));
        hit = 1;
    }
    if (field(&m->x, id, data, len, &v)) { s->lx = scale(&m->x, v); hit = 1; }
    if (field(&m->y, id, data, len, &v)) { s->ly = flip(scale(&m->y, v)); hit = 1; }
    if (field(right_x, id, data, len, &v)) { s->rx = scale(right_x, v); hit = 1; }
    if (field(right_y, id, data, len, &v)) { s->ry = flip(scale(right_y, v)); hit = 1; }
    if (lt != NULL && field(lt, id, data, len, &v)) { s->lt = trigger(lt, v); hit = 1; }
    if (rt != NULL && field(rt, id, data, len, &v)) { s->rt = trigger(rt, v); hit = 1; }
    return hit;
}

/* ---- the known ones ---- */

static void sony_faces(struct pad_state *s, uint8_t b5, uint8_t b6, uint8_t b7)
{
    static const uint32_t face[] = { PAD_X, PAD_A, PAD_B, PAD_Y };
    static const uint32_t more[] = { PAD_LB, PAD_RB, 0, 0, PAD_SELECT, PAD_START, PAD_L3, PAD_R3 };
    static const uint32_t last[] = { PAD_GUIDE, PAD_TOUCH, PAD_MISC };

    s->buttons = hat_buttons(b5 & 15) | bits(b5 >> 4, face, 4) | bits(b6, more, 8) |
                 bits(b7 & 7, last, 3);
}

static int16_t switch_stick(unsigned v)     /* 12 bits; about +-1400 around 2048 */
{
    int s = ((int)v - 2048) * 23;

    if (v > 1968 && v < 2128)
        s = 0;
    return (int16_t)(s > 32767 ? 32767 : s < -32768 ? -32768 : s);
}

int pad_parse(struct pad *p, const uint8_t *d, size_t len)
{
    struct pad_state *s = &p->state;

    switch (p->kind) {
    case PAD_X360: {
        static const uint32_t low[] = { PAD_UP, PAD_DOWN, PAD_LEFT, PAD_RIGHT, PAD_START,
                                        PAD_SELECT, PAD_L3, PAD_R3 };
        static const uint32_t high[] = { PAD_LB, PAD_RB, PAD_GUIDE, 0, PAD_A, PAD_B, PAD_X, PAD_Y };

        if (len < 14 || d[0] != 0x00 || d[1] < 14)
            return 0;
        s->buttons = bits(d[2], low, 8) | bits(d[3], high, 8);
        s->lt = d[4];
        s->rt = d[5];
        s->lx = le16(d + 6);
        s->ly = le16(d + 8);
        s->rx = le16(d + 10);
        s->ry = le16(d + 12);
        return 1;
    }
    case PAD_XONE: {
        static const uint32_t low[] = { 0, 0, PAD_START, PAD_SELECT, PAD_A, PAD_B, PAD_X, PAD_Y };
        static const uint32_t high[] = { PAD_UP, PAD_DOWN, PAD_LEFT, PAD_RIGHT, PAD_LB, PAD_RB,
                                         PAD_L3, PAD_R3 };

        if (len >= 5 && d[0] == 0x07) { /* the Xbox button has its own message */
            s->buttons = (s->buttons & ~(uint32_t)PAD_GUIDE) | (d[4] & 3 ? PAD_GUIDE : 0);
            return 1;
        }
        if (len < 18 || d[0] != 0x20)
            return 0;
        s->buttons = (s->buttons & PAD_GUIDE) | bits(d[4], low, 8) | bits(d[5], high, 8);
        s->lt = (uint8_t)((uint16_t)le16(d + 6) >= 1020 ? 255 : (uint16_t)le16(d + 6) >> 2);
        s->rt = (uint8_t)((uint16_t)le16(d + 8) >= 1020 ? 255 : (uint16_t)le16(d + 8) >> 2);
        s->lx = le16(d + 10);
        s->ly = le16(d + 12);
        s->rx = le16(d + 14);
        s->ry = le16(d + 16);
        return 1;
    }
    case PAD_DS4:
        if (len < 10 || d[0] != 0x01)
            return 0;
        sony_faces(s, d[5], d[6], d[7]);
        s->lt = d[8];
        s->rt = d[9];
        goto sony_sticks;
    case PAD_DS5:
        if (len < 11 || d[0] != 0x01)
            return 0;
        sony_faces(s, d[8], d[9], d[10]);
        s->lt = d[5];
        s->rt = d[6];
    sony_sticks:
        s->lx = stick8(d[1]);
        s->ly = flip(stick8(d[2]));
        s->rx = stick8(d[3]);
        s->ry = flip(stick8(d[4]));
        return 1;
    case PAD_SWITCH: {
        /* By place, not by letter: the bottom button is A on the PC. */
        static const uint32_t right[] = { PAD_X, PAD_Y, PAD_A, PAD_B, 0, 0, PAD_RB, 0 };
        static const uint32_t mid[] = { PAD_SELECT, PAD_START, PAD_R3, PAD_L3, PAD_GUIDE, PAD_MISC };
        static const uint32_t left[] = { PAD_DOWN, PAD_UP, PAD_RIGHT, PAD_LEFT, 0, 0, PAD_LB, 0 };

        if (len < 12 || d[0] != 0x30)
            return 0;
        s->buttons = bits(d[3], right, 8) | bits(d[4], mid, 6) | bits(d[5], left, 8);
        s->lt = d[5] & 0x80 ? 255 : 0;
        s->rt = d[3] & 0x80 ? 255 : 0;
        s->lx = switch_stick(d[6] | (d[7] & 15u) << 8);
        s->ly = switch_stick(d[7] >> 4 | (unsigned)d[8] << 4);
        s->rx = switch_stick(d[9] | (d[10] & 15u) << 8);
        s->ry = switch_stick(d[10] >> 4 | (unsigned)d[11] << 4);
        return 1;
    }
    case PAD_HID:
        return parse_hid(p, d, len);
    default:
        return 0;
    }
}

static size_t give(uint8_t out[64], const uint8_t *data, size_t n, size_t pad_to)
{
    memset(out, 0, 64);
    memcpy(out, data, n);
    return pad_to > n ? pad_to : n;
}

size_t pad_hello(struct pad *p, int step, int player, uint8_t out[64])
{
    if (p->kind == PAD_X360 && step == 0) {
        uint8_t led[3] = { 0x01, 0x03, (uint8_t)(6 + (player & 3)) };
        return give(out, led, sizeof(led), 0);
    }
    if (p->kind == PAD_XONE) {
        static const uint8_t power[] = { 0x05, 0x20, 0, 0x01, 0x00 };
        static const uint8_t led[] = { 0x0a, 0x20, 0, 0x03, 0x00, 0x01, 0x14 };
        static const uint8_t security[] = { 0x06, 0x20, 0, 0x02, 0x01, 0x00 };
        size_t n = step == 0 ? give(out, power, sizeof(power), 0)
            : step == 1 ? give(out, led, sizeof(led), 0)
            : step == 2 ? give(out, security, sizeof(security), 0) : 0;

        if (n > 0)
            out[2] = p->seq++;
        return n;
    }
    if (p->kind == PAD_SWITCH) {
        /* Handshake, faster serial link inside the pad, handshake, USB only,
         * then "send full reports". */
        static const uint8_t usb[4] = { 0x02, 0x03, 0x02, 0x04 };
        static const uint8_t full[] = { 0x01, 0, 0x00, 0x01, 0x40, 0x40, 0x00, 0x01, 0x40, 0x40,
                                        0x03, 0x30 };

        if (step < 4) {
            uint8_t cmd[2] = { 0x80, usb[step] };
            return give(out, cmd, 2, 64);
        }
        if (step == 4) {
            (void)give(out, full, sizeof(full), 64);
            out[1] = p->seq++ & 15;
            return 64;
        }
    }
    return 0;
}

size_t pad_rumble_packet(struct pad *p, uint16_t low, uint16_t high, uint8_t out[64])
{
    uint8_t strong = (uint8_t)(low >> 8), weak = (uint8_t)(high >> 8);

    memset(out, 0, 64);
    switch (p->kind) {
    case PAD_X360:
        out[1] = 0x08;
        out[3] = strong;
        out[4] = weak;
        return 8;
    case PAD_XONE:
        out[0] = 0x09;
        out[2] = p->seq++;
        out[3] = 0x09;
        out[5] = 0x0f;
        out[8] = strong >> 1;           /* 0..127 */
        out[9] = weak >> 1;
        out[10] = 0xff;
        out[12] = 0xff;
        return 13;
    case PAD_DS4:
        out[0] = 0x05;
        out[1] = 0x01;
        out[4] = weak;
        out[5] = strong;
        return 32;
    case PAD_DS5:
        out[0] = 0x02;
        out[1] = 0x03;
        out[3] = weak;
        out[4] = strong;
        return 63;
    default:
        return 0;
    }
}

size_t pad_reply(struct pad *p, const uint8_t *d, size_t len, uint8_t out[64])
{
    static const uint8_t ack[] = { 0x01, 0x20, 0, 0x09, 0x00, 0x07, 0x20, 0x02, 0, 0, 0, 0, 0 };

    if (p->kind != PAD_XONE || len < 4 || d[0] != 0x07 || d[1] != 0x30)
        return 0;
    (void)give(out, ack, sizeof(ack), 0);
    out[2] = d[2];
    return sizeof(ack);
}
