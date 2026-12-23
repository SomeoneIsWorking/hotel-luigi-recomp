/* Unit tests for games/lm3/runtime/ss_timer.h (scarescraper_timer = off, #188).
 *   clang -O2 -Wall -I games/lm3/runtime tests/ss_timer_test.c -o /tmp/ss_timer_test && /tmp/ss_timer_test */
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include "ss_timer.h"

/* the game's countdown in the floor manager's update (main+0x6a73a4..0x6a73c4) */
static float countdown(float t, float dt) { return t > 0.0f ? fmaxf(t - dt, 0.0f) : t; }

int main(void) {
    const float dt = 1.0f / 60.0f;
    float t = 300.0f, carry = 0.0f;
    uint32_t elapsed = 0;

    /* 10 minutes at 60 fps: the clock stands at 300, the elapsed seconds count on as the game's would */
    for (int i = 0; i < 600 * 60; i++) {
        float before = t;
        t = countdown(t, dt);
        ss_timer_hold(&t, before, dt, &carry, &elapsed);
        assert(t == 300.0f);
    }
    assert(elapsed >= 599 && elapsed <= 600);

    /* a clock picked up during the update (+30 s): kept */
    float up = 330.0f;
    ss_timer_hold(&up, 300.0f, dt, &carry, &elapsed);
    assert(up == 330.0f);

    /* a new floor's start value (300 -> 120): not taken for a countdown, elapsed untouched */
    uint32_t e0 = elapsed;
    float next = 120.0f;
    ss_timer_hold(&next, 300.0f, dt, &carry, &elapsed);
    assert(next == 120.0f && elapsed == e0);

    /* a type without a clock (0 stays 0) and no rules component (elapsed NULL) */
    float zero = 0.0f;
    ss_timer_hold(&zero, 0.0f, dt, &carry, &elapsed);
    assert(zero == 0.0f);
    float last = 0.5f;
    ss_timer_hold(&last, 1.0f, dt, &carry, NULL);      /* more than dt went: not the countdown */
    assert(last == 0.5f);
    float s = 10.0f - dt;
    ss_timer_hold(&s, 10.0f, dt, &carry, NULL);
    assert(s == 10.0f);

    /* a 1.5 s hitch: the game took 300 -> 299 and counted that second; only the half second is left for here */
    float h = 300.0f, hc = 0.0f;
    uint32_t he = 0;
    h = countdown(h, 1.5f);
    ss_timer_hold(&h, 300.0f, 1.5f, &hc, &he);
    assert(h == 300.0f && he == 0 && hc == 0.5f);
    float h2 = countdown(300.0f, 0.5f);
    ss_timer_hold(&h2, 300.0f, 0.5f, &hc, &he);
    assert(he == 1);

    puts("ss_timer_test: ok");
    return 0;
}
