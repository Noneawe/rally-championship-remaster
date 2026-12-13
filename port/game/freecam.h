/* freecam.h - the remaster's free camera: the right stick looks around.
 * Outside the car it orbits the camera round the car, inside it turns the
 * driver's head; RSTICK held looks back; let go, the view eases home.
 * Pure: no SDL, no globals.  RENDER SIDE ONLY - the simulation's camera,
 * the replays and the regress captures never see it (camview.c applies it
 * to the main view alone). */
#ifndef FREECAM_H
#define FREECAM_H

typedef struct freecam_state {
    float yaw;              /* radians, + looks right                        */
    float pitch;            /* radians, + looks / rises up                   */
    int   inside;           /* the last step's view was an interior one      */
} freecam_state;

typedef struct freecam_in {
    int present;            /* 0: no pad - the view eases home               */
    int rx, ry;             /* the right stick, plat_pad's: +y DOWN          */
    int look_back;          /* RSTICK held                                   */
    int interior;           /* views 2 and 3: the head turn's limits         */
} freecam_in;

#define FREECAM_YAW_OUT   3.14159265f   /* outside: half a turn either way  */
#define FREECAM_YAW_IN    2.0944f       /* inside: 120 degrees              */

void freecam_reset(freecam_state *s);
/* one rendered frame, dt seconds */
void freecam_step(freecam_state *s, const freecam_in *in, float dt);
/* The view `rot` (world -> camera, camview.c's row-vector layout:
 * cam = (p - eye) . rot, element [r*4+c]) and `eye` turned by the state:
 * outside about `target` (the car), inside about the eye. */
/* 1: turn about the eye (inside, or a camera farther than
 * FREECAM_ORBIT_MAX from the car - a trackside one), 0: orbit the car.
 * eye / target in world units, 16.16 metres. */
#define FREECAM_ORBIT_MAX (25.0f * 65536.0f)
int  freecam_head_turn(int interior, const float eye[3], const float target[3]);
void freecam_apply(const freecam_state *s, int interior, const float target[3],
                   float eye[3], float rot[16]);

#endif
