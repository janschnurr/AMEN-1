/* SPDX-License-Identifier: GPL-3.0-only */
/* AMEN-1: the FM-1's headphone jack switch, PB5: low with a plug in, high with nothing plugged (it
 * bounces ~150 ms on a plug). Read only, as the boot leaves the pin: fm1-dev wiki, docs/Pinout.md,
 * "The headphone jack" (measured on an FM-1). */
#pragma once
#include "fm1_gpio.h"

#ifndef FM1_INLINE
#define FM1_INLINE static inline __attribute__((always_inline))
#endif

FM1_INLINE int fm1_jack_plugged(void) { return !(FM1_PR(FM1_PB, FM1_IN) & (1u << 5)); }
