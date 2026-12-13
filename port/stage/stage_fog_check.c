/* stage_fog_check - ctest -R stage_fog: the fog ramp, and the remaster's
 * stretch of it over a farther draw radius. */
#include "stage.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d: %s\n", \
                      __FILE__, __LINE__, #c); fails++; } } while (0)

static ld_file ld;

/* a LOCALDAT whose preset 0 has a near/far step of n (both ends equal, so
 * the noise blend cancels), a base and no flat term */
static void make_ld(int32_t n, int32_t base)
{
    memset(&ld, 0, sizeof ld);
    ld.word[0x1fd0 / 4] = 0;
    ld.word[0x2010 / 4] = (uint32_t)n;
    ld.word[0x2024 / 4] = (uint32_t)n;
    ld.word[0x1ffc / 4] = (uint32_t)base;
    ld.word[LD_FOGCOLOR_OFF / 4] = 0x40;
}

/* the original's ramp, written out: step << 8 a slot, >> 16, + base */
static int orig_ramp(int32_t n, int32_t base, int i)
{
    int32_t x = (int32_t)((((int64_t)(n << 8)) * (i + 1)) >> 16) + base;
    return x < 0 ? 0 : x > 255 ? 255 : x;
}

int main(void)
{
    static stage_fog f, g;
    int i, worst = 0;

    /* the original's radius: the original's ramp, slot for slot */
    make_ld(3, 10);
    stage_fog_build(&f, &ld, 1, 11, 11, 0, 0);
    CHECK(f.len == 11 * 256);
    for (i = 0; i < f.len; i++)
        if (f.ramp[i] != orig_ramp(3, 10, i)) { CHECK(f.ramp[i] == orig_ramp(3, 10, i)); break; }

    /* twice the radius: the ramp is twice as long and reaches at 2d what
     * the original reached at d */
    stage_fog_build(&g, &ld, 1, 22, 11, 0, 0);
    CHECK(g.len == 22 * 256);
    for (i = 0; i < f.len; i++) {
        int d = abs((int)g.ramp[2 * i + 1] - (int)f.ramp[i]);
        if (d > worst) worst = d;
    }
    CHECK(worst <= 1);
    CHECK(g.ramp[g.len - 1] >= f.ramp[f.len - 1] - 1);

    /* radius 48 fits the store */
    stage_fog_build(&g, &ld, 1, STAGE_RADIUS_MAX, 11, 0, 0);
    CHECK(g.len == STAGE_RADIUS_MAX * 256);

    if (fails) return 1;
    puts("stage_fog_check: ok");
    return 0;
}
