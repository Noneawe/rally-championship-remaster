/* freecam.c - see freecam.h. */
#include "freecam.h"

#include <math.h>
#include <string.h>

#define DEADZONE   0.20f    /* of full scale; the rest rescaled to 0..1     */
#define PITCH_OUT  0.35f    /* outside: full stick, radians                 */
#define PITCH_OUT_MIN (-0.15f)
#define PITCH_OUT_MAX 0.6f
#define PITCH_IN   0.5f     /* inside: either way                           */
#define TAU_GO     0.06f    /* seconds: following the stick                 */
#define TAU_HOME   0.12f    /* seconds: easing home (~0.5 s to settle)      */

void freecam_reset(freecam_state *s)
{
    s->yaw = s->pitch = 0.0f;
    s->inside = 0;
}

static float axis01(int v)
{
    float a = (float)v / (v < 0 ? 32768.0f : 32767.0f);
    float m = fabsf(a);
    if (m <= DEADZONE) return 0.0f;
    m = (m - DEADZONE) / (1.0f - DEADZONE);
    if (m > 1.0f) m = 1.0f;
    return a < 0 ? -m : m;
}

static float clampf(float v, float lo, float hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}

static float follow(float v, float target, float dt)
{
    float tau = target != 0.0f ? TAU_GO : TAU_HOME;
    if (dt <= 0.0f) return v;
    v += (target - v) * (1.0f - expf(-dt / tau));
    /* home is exactly zero: the game's own view again (no denormal tail) */
    if (target == 0.0f && fabsf(v) < 1e-4f) v = 0.0f;
    return v;
}

void freecam_step(freecam_state *s, const freecam_in *in, float dt)
{
    float ty = 0.0f, tp = 0.0f;
    float ymax = in->interior ? FREECAM_YAW_IN : FREECAM_YAW_OUT;

    if (in->present) {
        float sx = axis01(in->rx), sy = axis01(in->ry);
        if (in->look_back) {
            /* half a turn, on the side the view already leans to */
            ty = s->yaw < 0.0f ? -FREECAM_YAW_OUT : FREECAM_YAW_OUT;
        } else {
            ty = sx * ymax;
        }
        if (in->interior) tp = -sy * PITCH_IN;
        else tp = clampf(-sy * PITCH_OUT, PITCH_OUT_MIN, PITCH_OUT_MAX);
        if (in->look_back) tp = 0.0f;
    }
    s->yaw = follow(s->yaw, ty, dt);
    s->pitch = follow(s->pitch, tp, dt);
    /* The targets are inside the limits, so the state eases back into them
     * (looking back from inside is the one turn past the head's limit, and
     * letting go of it must not jump).  Only going inside - a cut of the
     * view anyway - puts the state within the head's limits at once. */
    if (in->interior && !s->inside) {
        s->yaw = clampf(s->yaw, -ymax, ymax);
        s->pitch = clampf(s->pitch, -PITCH_IN, PITCH_IN);
    }
    s->inside = in->interior != 0;
}

int freecam_head_turn(int interior, const float eye[3], const float target[3])
{
    double d = 0.0;
    int k;
    if (interior) return 1;
    for (k = 0; k < 3; k++) {
        double e = (double)eye[k] - (double)target[k];
        d += e * e;
    }
    return d > (double)FREECAM_ORBIT_MAX * (double)FREECAM_ORBIT_MAX;
}

/* ------------------------------------------------------------ the view */

static void rotate(const float k[3], float ang, const float v[3], float out[3])
{
    /* Rodrigues, k a unit axis */
    float c = cosf(ang), s = sinf(ang);
    float kv = k[0] * v[0] + k[1] * v[1] + k[2] * v[2];
    float x[3];
    x[0] = k[1] * v[2] - k[2] * v[1];
    x[1] = k[2] * v[0] - k[0] * v[2];
    x[2] = k[0] * v[1] - k[1] * v[0];
    out[0] = v[0] * c + x[0] * s + k[0] * kv * (1.0f - c);
    out[1] = v[1] * c + x[1] * s + k[1] * kv * (1.0f - c);
    out[2] = v[2] * c + x[2] * s + k[2] * kv * (1.0f - c);
}

static float dot(const float a[3], const float b[3])
{
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

static int unit(float v[3])
{
    float n = sqrtf(dot(v, v));
    if (n < 1e-6f) return 0;
    v[0] /= n; v[1] /= n; v[2] /= n;
    return 1;
}

/* the camera's axes in the world: column c of rot (cam = p . rot) */
static void col(const float rot[16], int c, float out[3])
{
    out[0] = rot[c]; out[1] = rot[4 + c]; out[2] = rot[8 + c];
}

/* Q's rows are the images of the world's basis: p . Q = Q(p) */
typedef struct { float k1[3]; float a1; float k2[3]; float a2; } turn;

static void turn_vec(const turn *q, const float v[3], float out[3])
{
    float t[3];
    rotate(q->k1, q->a1, v, t);
    rotate(q->k2, q->a2, t, out);
}

void freecam_apply(const freecam_state *s, int interior, const float target[3],
                   float eye[3], float rot[16])
{
    float right[3], up[3], fwd[3], probe[3], r2[3];
    float yaw = s->yaw, pitch = s->pitch;
    float q[3][3], nr[9];
    turn t;
    int r, c, k;

    if (yaw == 0.0f && pitch == 0.0f) return;
    col(rot, 0, right);
    col(rot, 1, up);
    col(rot, 2, fwd);

    /* the yaw: about the world's vertical outside (an orbit stays level
     * whatever the car's roll), about the camera's own up inside */
    if (interior) {
        memcpy(t.k1, up, sizeof up);
    } else {
        t.k1[0] = 0.0f; t.k1[1] = 1.0f; t.k1[2] = 0.0f;
    }
    if (!unit(t.k1)) return;
    /* + looks right: the forward turns towards the right */
    rotate(t.k1, 0.1f, fwd, probe);
    t.a1 = dot(probe, right) > dot(fwd, right) ? yaw : -yaw;

    /* the pitch: about the right axis as the yaw left it */
    rotate(t.k1, t.a1, right, r2);
    if (!interior) r2[1] = 0.0f;               /* level, for the orbit */
    if (!unit(r2)) { r2[0] = 1; r2[1] = 0; r2[2] = 0; }
    memcpy(t.k2, r2, sizeof r2);
    {
        float f2[3], p2[3];
        rotate(t.k1, t.a1, fwd, f2);
        rotate(t.k2, 0.1f, f2, p2);
        /* + looks up inside; outside + raises the eye, which looks down */
        if (interior) t.a2 = p2[1] > f2[1] ? pitch : -pitch;
        else          t.a2 = p2[1] < f2[1] ? pitch : -pitch;
    }

    for (r = 0; r < 3; r++) {
        float e[3] = { 0, 0, 0 };
        e[r] = 1.0f;
        turn_vec(&t, e, q[r]);
    }
    if (!interior) {
        float d[3], d2[3];
        for (k = 0; k < 3; k++) d[k] = eye[k] - target[k];
        turn_vec(&t, d, d2);
        for (k = 0; k < 3; k++) eye[k] = target[k] + d2[k];
    }
    /* rot' = Q^T . rot: the camera turned with the world's Q */
    for (r = 0; r < 3; r++)
        for (c = 0; c < 3; c++) {
            float v = 0.0f;
            for (k = 0; k < 3; k++) v += q[k][r] * rot[k * 4 + c];
            nr[r * 3 + c] = v;
        }
    for (r = 0; r < 3; r++)
        for (c = 0; c < 3; c++) rot[r * 4 + c] = nr[r * 3 + c];
}
