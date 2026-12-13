/* rumble_check - ctest -R rumble: the rumble model's behaviour. */
#include "rumble.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d: %s\n", \
                      __FILE__, __LINE__, #c); fails++; } } while (0)

static rumble_in base(float speed, int cls)
{
    rumble_in in;
    int k;
    memset(&in, 0, sizeof in);
    in.speed = speed;
    for (k = 0; k < 4; k++) in.cls[k] = cls;
    return in;
}

/* the output after n steady steps */
static rumble_out run(rumble_state *s, const rumble_in *in, int n, float gain)
{
    rumble_out o;
    memset(&o, 0, sizeof o);
    while (n-- > 0) rumble_step(s, in, gain, &o);
    return o;
}

static int in01(rumble_out o)
{
    return o.lo >= 0 && o.lo <= 1 && o.hi >= 0 && o.hi <= 1 &&
           o.lt >= 0 && o.lt <= 1 && o.rt >= 0 && o.rt <= 1;
}

int main(void)
{
    rumble_state s;
    rumble_in in;
    rumble_out o, tar, grav;
    int i;

    /* (a) standing on tarmac: next to nothing */
    rumble_reset(&s); in = base(0, 1);
    o = run(&s, &in, 100, 1);
    CHECK(o.lo < 0.02f && o.hi < 0.02f && o.lt < 0.02f && o.rt < 0.02f);

    /* (b) gravel at 25 m/s buzzes, three times tarmac's at the same speed */
    rumble_reset(&s); in = base(25, 2); grav = run(&s, &in, 100, 1);
    rumble_reset(&s); in = base(25, 1); tar = run(&s, &in, 100, 1);
    CHECK(grav.hi > 0.25f);
    CHECK(grav.hi > 3 * tar.hi);

    /* (c) a hard hit: a strong kick that dies away within 30 steps */
    rumble_reset(&s); in = base(20, 1);
    run(&s, &in, 50, 1);
    in.impact = 15;
    rumble_step(&s, &in, 1, &o);
    CHECK(o.lo > 0.8f);
    in.impact = 0;
    o = run(&s, &in, 30, 1);
    CHECK(o.lo < 0.1f);

    /* (d) landing after half a second in the air */
    rumble_reset(&s); in = base(20, 2); in.airborne_all = 1;
    run(&s, &in, 50, 1);
    in.airborne_all = 0;
    rumble_step(&s, &in, 1, &o);
    CHECK(o.lo > 0.6f);

    /* (e) held: silence, at once */
    rumble_reset(&s); in = base(25, 2); in.impact = 15;
    run(&s, &in, 5, 1);
    in.held = 1;
    rumble_step(&s, &in, 1, &o);
    CHECK(o.lo == 0 && o.hi == 0 && o.lt == 0 && o.rt == 0);

    /* (f) gain 0: silence */
    rumble_reset(&s); in = base(25, 2); in.impact = 15;
    o = run(&s, &in, 5, 0);
    CHECK(o.lo == 0 && o.hi == 0 && o.lt == 0 && o.rt == 0);

    /* (g) extremes and NaN stay in 0..1, NaN reads as 0 */
    rumble_reset(&s); in = base(1e9f, 99); in.impact = 1e9f; in.slip = -1e9f;
    in.revs01 = 50; in.braking = in.throttle = 1;
    for (i = 0; i < 4; i++) { in.susp[i] = 1e6f; in.susp_prev[i] = -1e6f; }
    o = run(&s, &in, 10, 1);
    CHECK(in01(o));
    rumble_reset(&s); in = base(NAN, 2); in.impact = NAN; in.slip = NAN;
    in.susp[0] = NAN;
    o = run(&s, &in, 10, 1);
    CHECK(in01(o));
    CHECK(o.lo == 0 && o.hi == 0);

    /* (h) wheelspin under throttle reaches the right trigger, a locked brake
     * the left */
    rumble_reset(&s); in = base(10, 2); in.slip = 8; in.throttle = 1;
    o = run(&s, &in, 20, 1);
    CHECK(o.rt > 0.3f && o.lt == 0);
    rumble_reset(&s); in = base(10, 2); in.slip = -8; in.braking = 1;
    o = run(&s, &in, 20, 1);
    CHECK(o.lt > 0.3f && o.rt == 0);

    if (fails) return 1;
    puts("rumble_check: ok");
    return 0;
}
