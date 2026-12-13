/* freecam_check - ctest -R freecam: the free camera's behaviour. */
#include "freecam.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static int fails;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d: %s\n", \
                      __FILE__, __LINE__, #c); fails++; } } while (0)

static const float DT = 1.0f / 60.0f;

static void run(freecam_state *s, const freecam_in *in, float secs)
{
    int n = (int)(secs / DT + 0.5f);
    while (n-- > 0) freecam_step(s, in, DT);
}

static freecam_in stick(int rx, int ry)
{
    freecam_in in;
    memset(&in, 0, sizeof in);
    in.present = 1; in.rx = rx; in.ry = ry;
    return in;
}

static void ident(float m[16])
{
    memset(m, 0, 16 * sizeof *m);
    m[0] = m[5] = m[10] = m[15] = 1.0f;
}

/* row-vector product: out = v . m (3x3 part) */
static void xf(const float m[16], const float v[3], float out[3])
{
    int c;
    for (c = 0; c < 3; c++)
        out[c] = v[0] * m[c] + v[1] * m[4 + c] + v[2] * m[8 + c];
}

/* a camera rotation as the game builds one: yaw about y, then pitch about x */
static void game_rot(float m[16], float yaw, float pitch)
{
    float y[16], x[16];
    int r, c, k;
    ident(y); ident(x);
    y[0] = cosf(yaw); y[2] = -sinf(yaw); y[8] = sinf(yaw); y[10] = cosf(yaw);
    x[5] = cosf(pitch); x[6] = sinf(pitch); x[9] = -sinf(pitch); x[10] = cosf(pitch);
    ident(m);
    for (r = 0; r < 3; r++)
        for (c = 0; c < 3; c++) {
            float s = 0;
            for (k = 0; k < 3; k++) s += y[r * 4 + k] * x[k * 4 + c];
            m[r * 4 + c] = s;
        }
}

static int near(float a, float b, float t) { return fabsf(a - b) <= t; }

int main(void)
{
    freecam_state s;
    freecam_in in;
    float rot[16], rot0[16], eye[3], eye0[3], t[3] = { 100, 20, -50 };
    float a[3], b[3], d0, d1;
    int i;

    /* zero_is_identity */
    freecam_reset(&s);
    game_rot(rot, 0.5f, 0.2f); memcpy(rot0, rot, sizeof rot);
    eye[0] = 90; eye[1] = 25; eye[2] = -60; memcpy(eye0, eye, sizeof eye);
    freecam_apply(&s, 0, t, eye, rot);
    for (i = 0; i < 16; i++) CHECK(near(rot[i], rot0[i], 1e-5f));
    for (i = 0; i < 3; i++) CHECK(near(eye[i], eye0[i], 1e-5f));

    /* deadzone: a drifting stick moves nothing */
    freecam_reset(&s); in = stick(3000, -3000); run(&s, &in, 1.0f);
    CHECK(fabsf(s.yaw) < 1e-4f && fabsf(s.pitch) < 1e-4f);

    /* full_right_external */
    freecam_reset(&s); in = stick(32767, 0); run(&s, &in, 1.0f);
    CHECK(near(s.yaw, (float)M_PI, 0.02f));

    /* full_right_interior */
    freecam_reset(&s); in = stick(32767, 0); in.interior = 1; run(&s, &in, 1.0f);
    CHECK(near(s.yaw, 2.0944f, 0.02f));

    /* full left is the mirror */
    freecam_reset(&s); in = stick(-32768, 0); run(&s, &in, 1.0f);
    CHECK(near(s.yaw, -(float)M_PI, 0.02f));

    /* return_on_release */
    freecam_reset(&s); s.yaw = (float)M_PI; in = stick(0, 0); run(&s, &in, 0.6f);
    CHECK(fabsf(s.yaw) < 0.05f);

    /* look_back */
    freecam_reset(&s); in = stick(0, 0); in.look_back = 1; run(&s, &in, 0.5f);
    CHECK(near(fabsf(s.yaw), (float)M_PI, 0.05f));

    /* interior_clamp, both ways */
    freecam_reset(&s); s.yaw = 3.0f; in = stick(0, 0); in.interior = 1;
    freecam_step(&s, &in, DT);
    CHECK(s.yaw <= 2.0944f + 1e-4f);
    freecam_reset(&s); s.yaw = -3.0f; freecam_step(&s, &in, DT);
    CHECK(s.yaw >= -2.0944f - 1e-4f);

    /* look back released inside: eases, no jump to the head's limit */
    freecam_reset(&s); in = stick(0, 0); in.interior = 1; in.look_back = 1;
    run(&s, &in, 0.5f);
    in.look_back = 0;
    { float prev = s.yaw, worst = 0; int n;
      for (n = 0; n < 60; n++) {
          freecam_step(&s, &in, DT);
          if (fabsf(s.yaw - prev) > worst) worst = fabsf(s.yaw - prev);
          prev = s.yaw;
      }
      CHECK(worst < 0.45f);   /* the ease alone: 0.41; the old clamp: 1.05 */
      CHECK(fabsf(s.yaw) < 0.05f); }

    /* outside at half a turn, then the view goes inside: within the head's
     * limit at once (the view itself cuts there) */
    freecam_reset(&s); in = stick(32767, 0); run(&s, &in, 1.0f);
    in.interior = 1; freecam_step(&s, &in, DT);
    CHECK(fabsf(s.yaw) <= 2.0944f + 1e-4f);

    /* the ease home settles to exactly zero (the game's own path again) */
    freecam_reset(&s); s.yaw = 1.0f; s.pitch = 0.3f; in = stick(0, 0);
    run(&s, &in, 3.0f);
    CHECK(s.yaw == 0.0f && s.pitch == 0.0f);

    /* a far camera (trackside, a replay's) turns about its eye: no orbit */
    CHECK(freecam_head_turn(0, eye0, t) == 0);
    { float far[3] = { t[0] + 80.0f * 65536.0f, t[1], t[2] };
      float tt[3] = { t[0] * 65536.0f, t[1], t[2] };
      far[0] = tt[0] + 80.0f * 65536.0f;
      CHECK(freecam_head_turn(0, far, tt) == 1);
      far[0] = tt[0] + 6.0f * 65536.0f;
      CHECK(freecam_head_turn(0, far, tt) == 0);
      CHECK(freecam_head_turn(1, far, tt) == 1); }

    /* stick up looks up, outside within its limits */
    freecam_reset(&s); in = stick(0, -32768); run(&s, &in, 1.0f);
    CHECK(s.pitch > 0.3f && s.pitch <= 0.6f + 1e-4f);
    freecam_reset(&s); in = stick(0, 32767); run(&s, &in, 1.0f);
    CHECK(s.pitch < 0 && s.pitch >= -0.15f - 1e-4f);

    /* no_pad: eases home */
    freecam_reset(&s); s.yaw = 1.0f; memset(&in, 0, sizeof in);
    run(&s, &in, 0.6f);
    CHECK(fabsf(s.yaw) < 0.05f);

    /* orbit_keeps_target: the car stays where it was on the screen */
    game_rot(rot, 0.52f, 0.17f); memcpy(rot0, rot, sizeof rot);
    eye[0] = t[0] - 6; eye[1] = t[1] + 2; eye[2] = t[2] - 1;
    memcpy(eye0, eye, sizeof eye);
    s.yaw = 1.2f; s.pitch = 0.3f;
    freecam_apply(&s, 0, t, eye, rot);
    for (i = 0; i < 3; i++) { a[i] = t[i] - eye0[i]; b[i] = t[i] - eye[i]; }
    { float ca[3], cb[3];
      xf(rot0, a, ca); xf(rot, b, cb);
      for (i = 0; i < 3; i++) CHECK(near(ca[i], cb[i], 1e-3f)); }
    CHECK(!near(eye[0], eye0[0], 0.5f) || !near(eye[2], eye0[2], 0.5f));

    /* orbit_half_turn */
    ident(rot); eye[0] = t[0]; eye[1] = t[1] + 2; eye[2] = t[2] - 6;
    memcpy(eye0, eye, sizeof eye);
    s.yaw = (float)M_PI; s.pitch = 0;
    freecam_apply(&s, 0, t, eye, rot);
    CHECK(near(eye[0] - t[0], -(eye0[0] - t[0]), 1e-3f));
    CHECK(near(eye[2] - t[2], -(eye0[2] - t[2]), 1e-3f));
    CHECK(near(eye[1], eye0[1], 1e-3f));

    /* orbit_pitch_up: rises, same distance */
    ident(rot); memcpy(eye, eye0, sizeof eye);
    s.yaw = 0; s.pitch = 0.4f;
    freecam_apply(&s, 0, t, eye, rot);
    CHECK(eye[1] > eye0[1] + 0.5f);
    d0 = d1 = 0;
    for (i = 0; i < 3; i++) {
        d0 += (eye0[i] - t[i]) * (eye0[i] - t[i]);
        d1 += (eye[i] - t[i]) * (eye[i] - t[i]);
    }
    CHECK(near(sqrtf(d0), sqrtf(d1), 1e-3f));

    /* orbit to the right: the view turns right - what was on the camera's
     * right comes towards the middle */
    ident(rot); memcpy(eye, eye0, sizeof eye);
    s.yaw = 0.5f; s.pitch = 0;
    freecam_apply(&s, 0, t, eye, rot);
    { float r[3] = { 1, 0, 0 }, c[3]; xf(rot, r, c); CHECK(c[2] > 0.3f); }

    /* interior_head_turn */
    ident(rot); memcpy(eye, eye0, sizeof eye);
    s.yaw = (float)M_PI / 2; s.pitch = 0;
    freecam_apply(&s, 1, t, eye, rot);
    for (i = 0; i < 3; i++) CHECK(near(eye[i], eye0[i], 1e-5f));
    { float r[3] = { 1, 0, 0 }, c[3]; xf(rot, r, c); CHECK(c[2] > 0.99f); }

    /* interior look up: what was above comes towards the middle */
    ident(rot); s.yaw = 0; s.pitch = 0.4f;
    freecam_apply(&s, 1, t, eye, rot);
    { float u[3] = { 0, 1, 0 }, c[3]; xf(rot, u, c); CHECK(c[2] > 0.3f); }

    if (fails) return 1;
    puts("freecam_check: ok");
    return 0;
}
