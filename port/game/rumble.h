/* rumble.h - the pad's rumble from the player's car, one call per 10 ms
 * simulation step.  Pure: no SDL, no globals; rally.c fills rumble_in from
 * the car record and sends rumble_out to plat_pad_rumble. */
#ifndef RUMBLE_H
#define RUMBLE_H

typedef struct rumble_in {
    float speed;            /* m/s                                           */
    float susp[4], susp_prev[4];   /* suspension travel, this and last step */
    int   cls[4];           /* each wheel's surface class (spray.c's)        */
    float slip;             /* longitudinal slip, car->zspddif               */
    float impact;           /* car->collision_peak_normal_speed              */
    int   airborne_all;     /* all four wheels off the ground                */
    float revs01;           /* engine revs, 0..1                             */
    int   braking, throttle;/* the step's pedals, 0 / 1                      */
    int   held;             /* paused, RETIRE?, finished, replay, menus      */
} rumble_in;

typedef struct rumble_out { float lo, hi, lt, rt; } rumble_out;  /* 0..1 */

typedef struct rumble_state {
    float lo_env, hi_env, impact_env, land_env;
    int   air_steps;
} rumble_state;

void  rumble_reset(rumble_state *s);
/* gain 0..1 scales everything; held zeroes the output and the state */
void  rumble_step(rumble_state *s, const rumble_in *in, float gain,
                  rumble_out *out);
float rumble_surface_roughness(int cls);

#endif
