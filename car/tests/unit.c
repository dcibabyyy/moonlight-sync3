/* SPDX-License-Identifier: GPL-3.0-or-later
 * Everything that takes bytes from outside: gamepad reports, HID descriptors,
 * the PC's XML, multicast DNS. */
#include "app.h"
#include "pad.h"

#include <PlatformCrypto.h>
#include <rs.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef __QNXNTO__
const char *data_dir = "/dev/shmem", *run_dir = "/dev/shmem";
#else
const char *data_dir = "/tmp", *run_dir = "/tmp";
#endif
static int failed;
#ifndef ROUNDS
#define ROUNDS 200000
#endif
#define IS(a, b) do { long long x_ = (long long)(a), y_ = (long long)(b); if (x_ != y_) { failed++; \
    printf("%s:%d: %s = %lld, expected %lld\n", __FILE__, __LINE__, #a, x_, y_); } } while (0)
#define TEXT(a, b) do { if (strcmp(a, b) != 0) { failed++; \
    printf("%s:%d: %s = \"%s\", expected \"%s\"\n", __FILE__, __LINE__, #a, a, b); } } while (0)

/* Button values that go straight to the PC. */
#include <Limelight.h>
typedef char same_buttons[PAD_A == A_FLAG && PAD_B == B_FLAG && PAD_X == X_FLAG && PAD_Y == Y_FLAG &&
    PAD_UP == UP_FLAG && PAD_DOWN == DOWN_FLAG && PAD_LEFT == LEFT_FLAG && PAD_RIGHT == RIGHT_FLAG &&
    PAD_LB == LB_FLAG && PAD_RB == RB_FLAG && PAD_START == PLAY_FLAG && PAD_SELECT == BACK_FLAG &&
    PAD_L3 == LS_CLK_FLAG && PAD_R3 == RS_CLK_FLAG && PAD_GUIDE == SPECIAL_FLAG &&
    PAD_TOUCH == TOUCHPAD_FLAG && PAD_MISC == MISC_FLAG ? 1 : -1];

/* A DirectInput pad: 13 buttons, hat, X Y Z Rz in 8 bits (Logitech style). */
static const uint8_t direct[] = {
    0x05, 0x01, 0x09, 0x05, 0xa1, 0x01, 0x15, 0x00, 0x26, 0xff, 0x00, 0x35, 0x00, 0x46, 0xff, 0x00,
    0x09, 0x30, 0x09, 0x31, 0x09, 0x32, 0x09, 0x35, 0x75, 0x08, 0x95, 0x04, 0x81, 0x02,
    0x25, 0x07, 0x46, 0x3b, 0x01, 0x75, 0x04, 0x95, 0x01, 0x65, 0x14, 0x09, 0x39, 0x81, 0x42,
    0x65, 0x00, 0x25, 0x01, 0x45, 0x01, 0x05, 0x09, 0x19, 0x01, 0x29, 0x0d, 0x75, 0x01, 0x95, 0x0d,
    0x81, 0x02, 0x95, 0x07, 0x81, 0x01, 0xc0
};
/* An Android-style pad: report 3, 16-bit sticks, gas and brake, hat from 1, 15 buttons. */
static const uint8_t android[] = {
    0x05, 0x01, 0x09, 0x05, 0xa1, 0x01, 0x85, 0x03, 0x15, 0x00, 0x27, 0xff, 0xff, 0x00, 0x00,
    0x75, 0x10, 0x95, 0x04, 0x09, 0x30, 0x09, 0x31, 0x09, 0x32, 0x09, 0x35, 0x81, 0x02,
    0x05, 0x02, 0x26, 0xff, 0x03, 0x75, 0x0a, 0x95, 0x01, 0x09, 0xc5, 0x81, 0x02,
    0x75, 0x06, 0x81, 0x03, 0x75, 0x0a, 0x09, 0xc4, 0x81, 0x02, 0x75, 0x06, 0x81, 0x03,
    0x05, 0x01, 0x09, 0x39, 0x15, 0x01, 0x25, 0x08, 0x75, 0x04, 0x81, 0x42, 0x81, 0x03,
    0x05, 0x09, 0x19, 0x01, 0x29, 0x0f, 0x15, 0x00, 0x25, 0x01, 0x75, 0x01, 0x95, 0x0f, 0x81, 0x02,
    0x95, 0x01, 0x81, 0x03, 0xc0
};
static const uint8_t mouse[] = {
    0x05, 0x01, 0x09, 0x02, 0xa1, 0x01, 0x05, 0x09, 0x19, 0x01, 0x29, 0x05, 0x15, 0x00, 0x25, 0x01,
    0x95, 0x05, 0x75, 0x01, 0x81, 0x02, 0x95, 0x01, 0x75, 0x03, 0x81, 0x01, 0x05, 0x01, 0x09, 0x30,
    0x09, 0x31, 0x15, 0x81, 0x25, 0x7f, 0x75, 0x08, 0x95, 0x02, 0x81, 0x06, 0xc0
};

static void pads(void)
{
    struct pad p;
    uint8_t out[64];

    IS(pad_kind_of(0x045e, 0x028e, 0xff, 0x5d, 1), PAD_X360);
    IS(pad_kind_of(0x045e, 0x0b12, 0xff, 0x47, 0xd0), PAD_XONE);
    IS(pad_kind_of(0x054c, 0x09cc, 3, 0, 0), PAD_DS4);
    IS(pad_kind_of(0x054c, 0x09cc, 1, 1, 0), PAD_NONE);    /* its sound card is not a pad */
    IS(pad_kind_of(0x054c, 0x0ce6, 3, 0, 0), PAD_DS5);
    IS(pad_kind_of(0x057e, 0x2009, 3, 0, 0), PAD_SWITCH);
    IS(pad_kind_of(0x05ac, 0x12a8, 3, 0, 0), PAD_NONE);    /* the iPhone stays CarPlay's */
    IS(pad_kind_of(0x0781, 0x5581, 8, 6, 0x50), PAD_NONE); /* a USB drive */
    IS(pad_kind_of(0x046d, 0xc31c, 3, 1, 1), PAD_NONE);    /* a keyboard */

    {
        const uint8_t r[20] = { 0, 20, 0x11, 0x17, 10, 255, 0xff, 0x7f, 0x00, 0x80, 1, 0, 0xfe, 0xff };

        memset(&p, 0, sizeof(p));
        p.kind = PAD_X360;
        IS(pad_parse(&p, r, 20), 1);
        IS(p.state.buttons, PAD_UP | PAD_START | PAD_LB | PAD_RB | PAD_GUIDE | PAD_A);
        IS(p.state.lt, 10); IS(p.state.rt, 255);
        IS(p.state.lx, 32767); IS(p.state.ly, -32768); IS(p.state.rx, 1); IS(p.state.ry, -2);
        IS(pad_parse(&p, r, 13), 0);
        IS(pad_parse(&p, (const uint8_t *)"\1\3\2", 3), 0);
        IS(pad_rumble_packet(&p, 0xff00, 0x8000, out), 8);
        IS(out[3], 0xff); IS(out[4], 0x80);
        IS(pad_hello(&p, 0, 1, out), 3); IS(out[2], 7);
        IS(pad_hello(&p, 1, 1, out), 0);
    }
    {
        const uint8_t r[18] = { 0x20, 0, 5, 14, 0x14, 0x21, 0xff, 3, 0, 0, 0, 0x80, 0xff, 0x7f, 0, 0, 0, 0 };
        const uint8_t guide[6] = { 0x07, 0x30, 9, 2, 1, 0x5b };

        memset(&p, 0, sizeof(p));
        p.kind = PAD_XONE;
        IS(pad_parse(&p, r, 18), 1);
        IS(p.state.buttons, PAD_START | PAD_A | PAD_UP | PAD_RB);
        IS(p.state.lt, 255); IS(p.state.rt, 0); IS(p.state.lx, -32768); IS(p.state.ly, 32767);
        IS(pad_parse(&p, guide, 6), 1);
        IS(p.state.buttons & PAD_GUIDE, PAD_GUIDE);
        IS(pad_reply(&p, guide, 6, out), 13);
        IS(out[0], 1); IS(out[2], 9);
        IS(pad_parse(&p, r, 18), 1);
        IS(p.state.buttons & PAD_GUIDE, PAD_GUIDE);        /* until its own message says up */
        IS(pad_hello(&p, 0, 0, out), 5); IS(out[0], 5);
    }
    {
        uint8_t r[64] = { 1, 0, 255, 128, 127, 0x21, 0x12, 1, 7, 200 };

        memset(&p, 0, sizeof(p));
        p.kind = PAD_DS4;
        IS(pad_parse(&p, r, 64), 1);
        IS(p.state.buttons, PAD_UP | PAD_RIGHT | PAD_A | PAD_RB | PAD_SELECT | PAD_GUIDE);
        IS(p.state.lx, -32768); IS(p.state.ly, -32639); IS(p.state.rx, 0); IS(p.state.ry, 0);
        IS(p.state.lt, 7); IS(p.state.rt, 200);
        r[5] = 8;                                          /* hat at rest */
        IS(pad_parse(&p, r, 64), 1);
        IS(p.state.buttons & 15, 0);
        IS(pad_rumble_packet(&p, 0x1200, 0x3400, out), 32); IS(out[4], 0x34); IS(out[5], 0x12);
    }
    {
        uint8_t r[64] = { 1, 128, 0, 255, 128, 9, 8, 0, 0x48, 0x20, 2 };

        memset(&p, 0, sizeof(p));
        p.kind = PAD_DS5;
        IS(pad_parse(&p, r, 64), 1);
        IS(p.state.buttons, PAD_B | PAD_START | PAD_TOUCH);
        IS(p.state.lx, 0); IS(p.state.ly, 32767); IS(p.state.rx, 32639); IS(p.state.lt, 9); IS(p.state.rt, 8);
    }
    {
        /* centre is 0x800: bytes 00 08 80 */
        uint8_t r[64] = { 0x30, 0, 0x91, 0x84, 0x02, 0x42, 0x00, 0x08, 0x80, 0xff, 0x0f, 0x00 };

        memset(&p, 0, sizeof(p));
        p.kind = PAD_SWITCH;
        IS(pad_parse(&p, r, 64), 1);
        IS(p.state.buttons, PAD_A | PAD_START | PAD_UP | PAD_LB);
        IS(p.state.rt, 255); IS(p.state.lt, 0);
        IS(p.state.lx, 0); IS(p.state.ly, 0); IS(p.state.rx, 32767); IS(p.state.ry, -32768);
        IS(pad_hello(&p, 0, 0, out), 64); IS(out[0], 0x80); IS(out[1], 2);
        IS(pad_hello(&p, 4, 0, out), 64); IS(out[10], 3); IS(out[11], 0x30);
        IS(pad_hello(&p, 5, 0, out), 0);
    }
    memset(&p, 0, sizeof(p));
    p.kind = PAD_HID;
    IS(pad_hid_map(mouse, sizeof(mouse), &p.hid), -1);
    IS(pad_hid_map(direct, sizeof(direct), &p.hid), 0);
    IS(p.hid.buttons, 13);
    {
        const uint8_t r[7] = { 0xff, 0x00, 0x80, 0x80, 0x24, 0x98, 0x01 };

        /* hat 4 = down; then bits from 36: 0x2 -> button 2 (A); 0x98: 8, 9(?), see below */
        IS(pad_parse(&p, r, 7), 1);
        IS(p.state.lx, 32767); IS(p.state.ly, 32767); IS(p.state.rx, 0); IS(p.state.ry, 0);
        IS(p.state.buttons & PAD_DOWN, PAD_DOWN);
        IS(p.state.buttons & PAD_A, PAD_A);
        IS(p.state.rt, 255); IS(p.state.lt, 0);
        IS(p.state.buttons, PAD_DOWN | PAD_A | PAD_SELECT | PAD_R3 | PAD_GUIDE);
    }
    memset(&p, 0, sizeof(p));
    p.kind = PAD_HID;
    IS(pad_hid_map(android, sizeof(android), &p.hid), 0);
    IS(p.hid.buttons, 15); IS(p.hid.ids, 1);
    {
        uint8_t r[16] = { 3, 0, 0x80, 0, 0x80, 0xff, 0xff, 0, 0x80, 0xff, 3, 0, 0, 1, 0x09, 0x58 };

        IS(pad_parse(&p, r, 16), 1);
        IS(p.state.lx, 0); IS(p.state.rx, 32767); IS(p.state.lt, 255); IS(p.state.rt, 0);
        IS(p.state.buttons, PAD_UP | PAD_A | PAD_X | PAD_START | PAD_GUIDE | PAD_R3);
        r[0] = 4;                                          /* another report: not ours */
        IS(pad_parse(&p, r, 16), 0);
        r[0] = 3;
        IS(pad_parse(&p, r, 4), 1);                        /* cut short: what is there, no more */
    }
    {   /* Broken descriptors and reports must not read or write outside. */
        unsigned seed = 1, i, k;

        for (i = 0; i < ROUNDS; i++) {
            uint8_t d[96], *r;
            size_t n = sizeof(android) < 96 ? sizeof(android) : 96, len;

            memcpy(d, android, n);
            for (k = 0; k < 6; k++)
                d[rand_r(&seed) % n] = (uint8_t)rand_r(&seed);
            memset(&p, 0, sizeof(p));
            p.kind = i % 5 == 0 ? (enum pad_kind)(1 + rand_r(&seed) % 5) : PAD_HID;
            if (p.kind == PAD_HID && pad_hid_map(d, n, &p.hid) != 0)
                continue;
            len = (size_t)(rand_r(&seed) % 65);
            r = malloc(len + 1);
            for (k = 0; k < len; k++)
                r[k] = (uint8_t)rand_r(&seed);
            r = realloc(r, len > 0 ? len : 1);
            (void)pad_parse(&p, r, len);
            (void)pad_reply(&p, r, len, out);
            free(r);
        }
    }
}

static void xml(void)
{
    char t[16], tiny[4];

    xml_text("<root><a>1 &amp; 2 &lt;</a><b></b></root>", "a", t, sizeof(t));
    TEXT(t, "1 & 2 <");
    xml_text("<root><b></b></root>", "b", t, sizeof(t));
    TEXT(t, "");
    xml_text("<a>no end", "a", t, sizeof(t));
    TEXT(t, "");
    xml_text(NULL, "a", t, sizeof(t));
    TEXT(t, "");
    xml_text("<a>ab\xc3\xa9</a>", "a", tiny, sizeof(tiny));   /* never half a letter */
    TEXT(tiny, "ab");
    xml_text("<a>a\xc3\xa9</a>", "a", tiny, sizeof(tiny));
    TEXT(tiny, "a\xc3\xa9");
}

static void dns(void)
{
    static const uint8_t good[] = {
        0, 0, 0x84, 0, 0, 0, 0, 1, 0, 0, 0, 2,
        9, '_', 'n', 'v', 's', 't', 'r', 'e', 'a', 'm', 4, '_', 't', 'c', 'p', 5, 'l', 'o', 'c', 'a', 'l', 0,
        0, 12, 0, 1, 0, 0, 0, 10, 0, 7, 4, 'D', 'e', 's', 'k', 0xc0, 12,
        0xc0, 44, 0, 33, 0, 1, 0, 0, 0, 10, 0, 10, 0, 0, 0, 0, 0xbb, 0x76, 1, 'h', 0, 0,
        0xc0, 44, 0, 1, 0, 1, 0, 0, 0, 10, 0, 4, 192, 168, 1, 9
    };
    char at[64], name[64];
    uint8_t b[sizeof(good)];
    unsigned seed = 7, i;

    IS(dns_answer(good, sizeof(good), "10.0.0.2", at, sizeof(at), name, sizeof(name)), 0);
    TEXT(at, "10.0.0.2:47990");
    TEXT(name, "Desk");
    IS(dns_answer(good, 30, "10.0.0.2", at, sizeof(at), name, sizeof(name)), -1);
    for (i = 0; i < ROUNDS; i++) {
        size_t n = (size_t)(rand_r(&seed) % sizeof(good)) + 1;
        uint8_t *p = malloc(n);

        memcpy(b, good, sizeof(good));
        b[rand_r(&seed) % sizeof(good)] = (uint8_t)rand_r(&seed);
        b[rand_r(&seed) % sizeof(good)] = (uint8_t)rand_r(&seed);
        memcpy(p, b, n);
        (void)dns_answer(p, n, "10.0.0.2", at, sizeof(at), name, sizeof(name));
        free(p);
    }
}

static void crypto(void)
{
    static const uint8_t key[16] = { 0x2b, 0x7e, 0x15, 0x16, 0x28, 0xae, 0xd2, 0xa6, 0xab, 0xf7, 0x15, 0x88, 0x09, 0xcf, 0x4f, 0x3c };
    static const uint8_t plain[16] = { 0x6b, 0xc1, 0xbe, 0xe2, 0x2e, 0x40, 0x9f, 0x96, 0xe9, 0x3d, 0x7e, 0x11, 0x73, 0x93, 0x17, 0x2a };
    uint8_t out[32], back[16], *sig = NULL;
    size_t n = 0;
    char err[128];
    PPLT_CERT c;
    PPLT_PRIVATE_KEY k;

    IS(PltEncryptAesEcb(key, 16, plain, 16, out, &n), 1);          /* NIST SP 800-38A */
    IS(n, 16); IS(out[0], 0x3a); IS(out[15], 0x97);
    IS(PltDecryptAesEcb(key, 16, out, 16, back, &n), 1);
    IS(memcmp(back, plain, 16), 0);
    IS(PltEncryptAesEcb(key, 16, plain, 15, out, &n), 0);
    IS(PltHashData(HASH_ALGORITHM_SHA1, (const uint8_t *)"abc", 3, out, &n), 1);
    IS(n, 20); IS(out[0], 0xa9); IS(out[19], 0x9d);
    IS(PltHashData(HASH_ALGORITHM_SHA256, (const uint8_t *)"abc", 3, out, &n), 1);
    IS(n, 32); IS(out[0], 0xba); IS(out[31], 0xad);
    for (n = 0; net_init(err, sizeof(err)) != 0 && n < 20; n++)
        sleep_ms(1000);
    IS(identity_load(err, sizeof(err)), 0);
    if (client_cert_pem == NULL)
        return;
    c = PltParsePemCertificate(client_cert_pem, strlen(client_cert_pem));
    k = PltParsePemPrivateKey(client_key_pem, strlen(client_key_pem));
    IS(c != NULL && k != NULL, 1);
    IS(PltSignData(k, plain, 16, &sig, &n), 1);
    IS(n, 256);
    IS(PltVerifySignature(c, plain, 16, sig, n), 1);
    IS(PltVerifySignature(c, key, 16, sig, n), 0);
    sig[9] ^= 1;
    IS(PltVerifySignature(c, plain, 16, sig, n), 0);
    free(sig);
    IS(PltGetCertSignature(c, &sig, &n), 1);
    IS(n, 256);
    free(sig);
    PltFreeCertificate(c);
    PltFreePrivateKey(k);
    IS(PltParsePemCertificate("nonsense", 8) == NULL, 1);
    IS(PltParsePemPrivateKey("", 0) == NULL, 1);
}

void copy_row_neon(uint8_t *to, const uint8_t *from, int n);

static void copy(void)
{
    uint8_t from[900], to[900];
    int n, i;

    for (i = 0; i < 900; i++)
        from[i] = (uint8_t)(i * 7 + i / 256);
    for (n = 0; n <= 800; n += 1 + n / 9) {
        memset(to, 0xee, sizeof(to));
        copy_row_neon(to + 3, from + 5, n);
        IS(memcmp(to + 3, from + 5, (size_t)n), 0);
        IS(to[2], 0xee);
        IS(to[3 + n], 0xee);
    }
}

/* Lost packets are rebuilt: 20 data and 5 parity packets of 1024 bytes. */
static void repair(void)
{
    enum { DATA = 20, PARITY = 5, ALL = DATA + PARITY, SIZE = 1024 };
    static const int lost[PARITY] = { 0, 7, 8, 19, 22 };
    reed_solomon *rs;
    uint8_t *packet[ALL], marks[ALL] = { 0 }, want[DATA][SIZE];
    int i, k;

    reed_solomon_init();
    rs = reed_solomon_new(DATA, PARITY);
    IS(rs != NULL, 1);
    for (i = 0; i < ALL; i++) {
        packet[i] = reed_solomon_aligned_alloc((size_t)reed_solomon_padded_size(SIZE));
        for (k = 0; k < SIZE; k++)
            packet[i][k] = (uint8_t)(i * 31 + k * k);
        if (i < DATA)
            memcpy(want[i], packet[i], SIZE);
    }
    IS(reed_solomon_encode(rs, packet, ALL, SIZE), 0);
    for (i = 0; i < PARITY; i++) {
        memset(packet[lost[i]], 0, SIZE);
        marks[lost[i]] = 1;
    }
    IS(reed_solomon_decode(rs, packet, marks, ALL, SIZE), 0);
    for (i = 0; i < DATA; i++)
        IS(memcmp(packet[i], want[i], SIZE), 0);
    for (i = 0; i < ALL; i++)
        reed_solomon_free(packet[i]);
    reed_solomon_release(rs);
}

static void json(void)
{
    struct buf b = { 0 };

    IS(buf_json(&b, "a\"b\\c\n\x01\xc3\xa9"), 0);
    TEXT(b.data, "\"a\\\"b\\\\c\\u000a\\u0001\xc3\xa9\"");
    buf_free(&b);
}

void pads_changed(int slot, int mask, int arrived, enum pad_kind kind, const struct pad_state *s)
{
    (void)slot; (void)mask; (void)arrived; (void)kind; (void)s;
}

int main(void)
{
    pads();
    xml();
    dns();
    json();
    copy();
    repair();
    crypto();
    printf(failed ? "unit: %d FAILED\n" : "unit: ok\n", failed);
    return failed != 0;
}
