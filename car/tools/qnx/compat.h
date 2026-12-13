/* SPDX-License-Identifier: GPL-3.0-or-later
 * Force-included in the car build: what newer sources expect and QNX 6.5 lacks. */
#ifndef ML_QNX_COMPAT_H
#define ML_QNX_COMPAT_H
/* GCC 8.5 for QNX does not define the types its own <stdatomic.h> wants. */
#if !defined(__ASSEMBLER__) && !defined(__INT_LEAST8_TYPE__)
#define __INT_LEAST8_TYPE__ signed char
#define __UINT_LEAST8_TYPE__ unsigned char
#define __INT_LEAST16_TYPE__ short
#define __UINT_LEAST16_TYPE__ unsigned short
#define __INT_LEAST32_TYPE__ int
#define __UINT_LEAST32_TYPE__ unsigned int
#define __INT_LEAST64_TYPE__ long long
#define __UINT_LEAST64_TYPE__ unsigned long long
#define __INT_FAST8_TYPE__ int
#define __UINT_FAST8_TYPE__ unsigned int
#define __INT_FAST16_TYPE__ int
#define __UINT_FAST16_TYPE__ unsigned int
#define __INT_FAST32_TYPE__ int
#define __UINT_FAST32_TYPE__ unsigned int
#define __INT_FAST64_TYPE__ long long
#define __UINT_FAST64_TYPE__ unsigned long long
#endif
#ifndef __ASSEMBLER__
#include <stddef.h>
#include <netdb.h>
#ifndef AI_ADDRCONFIG
#define AI_ADDRCONFIG 0
#endif
#endif
#endif
