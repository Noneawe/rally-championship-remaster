/* rumble.c - see rumble.h.
 *
 * Two motors: the left (lo) is the heavy, slow one - bumps, landings, hits;
 * the right (hi) the light, fast one - the road's grain, wheelspin.  Each
 * source is an envelope; the motors take the strongest.  All the constants
 * are a remaster's choices, tuned by feel (RALLY_RUMBLE_LOG), not the
 * original's: the original had no rumble. */
#include "rumble.h"

#include <math.h>
#include <string.h>

/* per 10 ms step: exp(-10 / tau) */
#define DECAY_BUMP    0.846f   /* tau  60 ms */
#define DECAY_IMPACT  0.880f   /* tau  80 ms */
#define DECAY_LAND    0.935f   /* tau 150 ms */
#define HI_FOLLOW     0.20f    /* the grain's smoothing toward its target */

#define SPEED_FULL    30.0f    /* m/s: the grain at full strength            */
#define BUMP_GAIN     4.0f     /* summed travel change -> lo                 */
#define IMPACT_FULL   10.0f    /* collision normal speed for a full kick     */
#define LAND_MIN_STEPS 20      /* 0.2 s in the air before a landing counts   */
#define SLIP_START    2.0f
#define SLIP_FULL     8.0f

static float finite0(float v)
{
    return isfinite(v) ? v : 0.0f;
}

static float clamp01(float v)
{
    v = finite0(v);
    return v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v;
}

static float maxf(float a, float b)
{
    return a > b ? a : b;
}

float rumble_surface_roughness(int cls)
{
    switch (cls) {
    case 1:                    return 0.05f;   /* tarmac                  */
    case 2: case 4: case 6: case 7: case 8: case 9: case 12:
                               return 0.45f;   /* gravel and loose roads  */
    case 3:                    return 0.30f;   /* mud                     */
    case 5: case 11:           return 0.35f;   /* grass, earth            */
    default:                   return 0.20f;
    }
}

void rumble_reset(rumble_state *s)
{
    memset(s, 0, sizeof *s);
}

void rumble_step(rumble_state *s, const rumble_in *in, float gain,
                 rumble_out *out)
{
    float speed = finite0(in->speed), sp, rough = 0.0f, bump = 0.0f;
    float slip, slip_f, hi_target;
    int k;

    gain = clamp01(gain);
    if (in->held || gain == 0.0f) {
        rumble_reset(s);
        out->lo = out->hi = out->lt = out->rt = 0.0f;
        return;
    }
    if (speed < 0.0f) speed = -speed;
    sp = clamp01(speed / SPEED_FULL);

    /* the road's grain: the four wheels' surfaces, by speed */
    for (k = 0; k < 4; k++) {
        rough += rumble_surface_roughness(in->cls[k]);
        bump += fabsf(finite0(in->susp[k]) - finite0(in->susp_prev[k]));
    }
    rough *= 0.25f;
    slip = fabsf(finite0(in->slip));
    slip_f = clamp01((slip - SLIP_START) / (SLIP_FULL - SLIP_START));
    hi_target = rough * sp + 0.25f * slip_f + 0.04f * clamp01(in->revs01);
    if (in->airborne_all) hi_target = 0.0f;
    s->hi_env = finite0(s->hi_env + (hi_target - s->hi_env) * HI_FOLLOW);

    /* bumps: the suspension's movement this step */
    s->lo_env = maxf(s->lo_env * DECAY_BUMP,
                     in->airborne_all ? 0.0f : clamp01(bump * BUMP_GAIN));

    /* hits */
    s->impact_env = maxf(s->impact_env * DECAY_IMPACT,
                         clamp01(finite0(in->impact) / IMPACT_FULL));

    /* landings: the longer the flight, the harder */
    s->land_env *= DECAY_LAND;
    if (in->airborne_all) {
        s->air_steps++;
    } else {
        if (s->air_steps >= LAND_MIN_STEPS)
            s->land_env = maxf(s->land_env,
                               clamp01(0.4f + 0.008f * (float)s->air_steps));
        s->air_steps = 0;
    }

    out->lo = clamp01(gain * maxf(maxf(s->lo_env, s->impact_env), s->land_env));
    out->hi = clamp01(gain * maxf(s->hi_env, 0.7f * s->impact_env));
    /* the triggers: wheelspin under the throttle, a locked brake */
    out->rt = in->throttle ? clamp01(gain * slip_f) : 0.0f;
    out->lt = (in->braking && !in->throttle) ? clamp01(gain * slip_f) : 0.0f;
}
