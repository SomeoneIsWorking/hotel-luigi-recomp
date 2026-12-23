/* scarescraper_timer = off (#188): what game_shim_eh.c h_tt_update does after the ScareScraper floor manager's update.
 * before: the time left as the update started (a whole second), *t: as it ended, dt: the update's step. Only the
 * countdown, max(t - dt, 0), is given back, so a clock picked up (more time) or a new floor (another start value) stays
 * as the game set it. What was given back goes on to the floor's elapsed seconds, a whole second at a time, as the
 * game counts them. Included by game_shim_eh.c; tests/ss_timer_test.c. */
#ifndef SS_TIMER_H
#define SS_TIMER_H
#include <math.h>
#include <stdint.h>

static inline void ss_timer_hold(float *t, float before, float dt, float *carry, uint32_t *elapsed) {
    float used = before - *t;
    if (!(used > 0.0f && used <= dt + 1e-3f)) return;
    *t = before;
    /* a step of a second or more (a long hitch) took the whole seconds down already, and the game counted them itself;
     * it puts them back on its next update ("more time"), so only the part under a second is left for here */
    for (*carry += used - floorf(used); *carry >= 1.0f; *carry -= 1.0f)
        if (elapsed) ++*elapsed;
}
#endif
