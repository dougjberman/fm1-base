/* SPDX-License-Identifier: MPL-2.0 */
/* (dougjberman's fork) audio_ahead's drop rule (device/audio_lag.h) over a simulated timeline: halves due every T,
 * the interrupt entering at a half's start or as soon as the last render returns, each render's time given. A half
 * goes out stale (a crackle) when it is dropped, or when the renders fall so far behind that a half passes unserved.
 * Against upstream's rule (a drop at the second late render in a row): far fewer crackles on dense stretches (bursts
 * of renders 5-20 % over), none on a single render nearly two halves long (upstream dropped the next), the same none on a light load, and under a load that never
 * lets up, still a drop often enough that no half passes unserved and the main loop gets its time. */
#include <stdio.h>
#include <stdint.h>
#include "audio_lag.h"

#define T 100000u                                   /* a half, in ticks */
static int fails;
static void want(const char *what, int ok)
{
    printf("  %s %s\n", ok ? "ok  " : "FAIL", what);
    fails += !ok;
}

typedef struct { uint32_t stale, drops, missed, run_max; } Res;
static uint32_t rng = 1u;
static uint32_t rnd(uint32_t n) { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng % n; }

/* n renders, each time from f(i); upstream: the old rule */
static Res run(int n, uint32_t (*f)(int), int upstream)
{
    Res r = {0, 0, 0, 0};
    AheadLag a = {0, 0};
    uint64_t now = 0, due = 0;                      /* due: the start of the next half to serve */
    uint32_t behind = 0, run_len = 0;
    int i;
    for (i = 0; i < n; i++) {
        uint64_t t_in = now > due ? now : due, k = t_in / T, took;
        int late, drop;
        if (k > due / T) {                          /* halves passed with none served: out stale */
            r.missed += (uint32_t)(k - due / T);
            r.stale += (uint32_t)(k - due / T);
        }
        took = f(i);
        now = t_in + took;
        late = now >= (k + 1u) * T;
        run_len = late ? run_len + 1u : 0u;         /* renders back to back, the main loop waiting */
        if (run_len > r.run_max)
            r.run_max = run_len;
        if (upstream) {
            drop = late && ++behind >= 2u;
            if (drop || !late)
                behind = 0;
        } else
            drop = (int)ahead_lag(&a, (uint32_t)(now - t_in), T, late);
        if (drop) {
            r.drops++;
            r.stale++;
            run_len = 0;
            due = (k + 2u) * T;
        } else
            due = (k + 1u) * T;
    }
    return r;
}

static uint32_t light(int i) { (void)i; return 60000u + rnd(20000u); }
static uint32_t spike(int i) { return i % 200 == 100 ? 190000u : 60000u; }
static uint32_t dense(int i)                        /* bursts of 3-8 renders 5-20 % over, between them 40-70 % */
{
    static int left, gap;
    (void)i;
    if (left > 0) {
        left--;
        return 105000u + rnd(15000u);
    }
    if (gap > 0) {
        gap--;
        return 40000u + rnd(30000u);
    }
    left = 3 + (int)rnd(6u);
    gap = 4 + (int)rnd(12u);
    return 40000u + rnd(30000u);
}
static uint32_t heavy(int i) { (void)i; return 110000u; }
static uint32_t barely(int i) { (void)i; return 100500u; }

int main(void)
{
    Res a, b;
    puts("audio_lag: audio_ahead's drop rule over simulated render times");
    a = run(20000, light, 1);
    b = run(20000, light, 0);
    want("a light load (60-80 %): nothing stale, either rule", a.stale == 0 && b.stale == 0);
    a = run(20000, spike, 1);
    b = run(20000, spike, 0);
    printf("  a render 1.9 halves long every 200: upstream %u stale, this rule %u\n", a.stale, b.stale);
    want("a single render 1.9 halves long now and then: nothing stale (upstream drops the one after it)", b.stale == 0);
    rng = 7u;
    a = run(20000, dense, 1);
    rng = 7u;
    b = run(20000, dense, 0);
    printf("  dense bursts: upstream %u stale (%u dropped), this rule %u stale (%u dropped), %u passed unserved; "
           "at most %u renders back to back\n", a.stale, a.drops, b.stale, b.drops, b.missed, b.run_max);
    want("dense bursts (3-8 renders 5-20 % over): a fifth of upstream's crackles or fewer", b.stale * 5u <= a.stale);
    want("and no half passes unserved", b.missed == 0);
    a = run(2000, heavy, 1);
    b = run(2000, heavy, 0);
    printf("  10 %% over without end: upstream %u stale, this rule %u stale, %u unserved, at most %u back to back\n",
           a.stale, b.stale, b.missed, b.run_max);
    want("10 % over without end: drops (the load is too much), none unserved, the main loop every 8 at least",
         b.stale > 0 && b.missed == 0 && b.run_max <= AHEAD_MAX_BEHIND);
    b = run(2000, barely, 0);
    want("0.5 % over without end: a drop every 8, the main loop's time", b.run_max <= AHEAD_MAX_BEHIND && b.missed == 0);
    printf("audio_lag: %s\n", fails ? "FAILED" : "all ok");
    return fails != 0;
}
