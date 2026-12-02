/* SPDX-License-Identifier: MPL-2.0 */
/* (dougjberman's fork) audio_ahead's drop rule (main_fm1.c, FM1B_AUDIO_AHEAD), on its own so tests/audio_lag_test.c
 * can run it over simulated render times.
 *
 * A block ahead, a render running past its half leaves the next half pending: the next render starts at once, as late
 * as the last one overran, and the block it commits is still in time while the lateness adds up to less than a half
 * (the block a half ahead is the room). Upstream dropped a half at the second late render in a row, whatever the
 * lateness: a dense stretch of a loop, renders 5-20 % over, dropped every other one there, each a crackle, with most
 * of a half of room unused. Here the lateness is added up (the render's time less a half, from the interrupt's entry,
 * which is at the half's start when on time) and a half is dropped only when it nears a whole half (15/16: the commit's
 * own time and the interrupt's latency to spare), or after AHEAD_MAX_BEHIND late renders in a row whatever it is, so
 * the main loop still gets its time (the reason for upstream's rule: without one it starved). A drop gives a half
 * back. */
#ifndef AUDIO_LAG_H
#define AUDIO_LAG_H
#include <stdint.h>

#define AHEAD_MAX_BEHIND 8u                         /* late renders in a row before a drop, at most (~46 ms) */

typedef struct {
    uint32_t lag;                                   /* how late the next render starts, in ticks */
    uint32_t behind;                                /* late renders in a row */
} AheadLag;

/* after a render: took its ticks from the interrupt's entry, half a half's ticks, late a half is pending already;
 * 1: drop that half (acknowledge it unserved) */
static inline uint32_t ahead_lag(AheadLag *a, uint32_t took, uint32_t half, int late)
{
    if (!late) {                                    /* done before the next half: on time again */
        a->lag = 0;
        a->behind = 0;
        return 0;
    }
    a->lag = a->lag + took > half ? a->lag + took - half : 0u;
    if (a->lag > half - half / 16u || ++a->behind >= AHEAD_MAX_BEHIND) {
        a->lag = a->lag > half ? a->lag - half : 0u;
        a->behind = 0;
        return 1;
    }
    return 0;
}
#endif
