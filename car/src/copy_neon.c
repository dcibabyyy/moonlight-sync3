/* SPDX-License-Identifier: GPL-3.0-or-later
 * One picture row out of the decoder's uncached memory, 64 bytes at a time.
 * Only this file is built with NEON; video.c asks the kernel first. */
#include "app.h"

#if defined(__ARM_NEON__) || defined(__ARM_NEON)
#include <arm_neon.h>
#endif
#include <string.h>

void copy_row_neon(uint8_t *to, const uint8_t *from, int n)
{
#if defined(__ARM_NEON__) || defined(__ARM_NEON)
    for (; n >= 64; n -= 64, to += 64, from += 64) {
        uint8x16_t a = vld1q_u8(from), b = vld1q_u8(from + 16);
        uint8x16_t c = vld1q_u8(from + 32), d = vld1q_u8(from + 48);

        vst1q_u8(to, a);
        vst1q_u8(to + 16, b);
        vst1q_u8(to + 32, c);
        vst1q_u8(to + 48, d);
    }
#endif
    if (n > 0)
        memcpy(to, from, (size_t)n);
}
