/* portcfg_check - ctest -R portcfg: rally.cfg's defaults, clamping and
 * round trip. */
#include "portcfg.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int fails;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d: %s\n", \
                      __FILE__, __LINE__, #c); fails++; } } while (0)

static void write_cfg(const char *dir, const char *text)
{
    char p[512];
    FILE *f;
    snprintf(p, sizeof p, "%s/rally.cfg", dir);
    f = fopen(p, "w");
    fputs(text, f);
    fclose(f);
}

int main(void)
{
    char tmpl[] = "/tmp/portcfg.XXXXXX";
    char *dir = mkdtemp(tmpl);
    portcfg c, d;

    /* a missing file: the defaults */
    CHECK(portcfg_load(&c, dir) == -1);
    CHECK(c.hd_textures == 0 && c.pad_curve == 100);
    CHECK(c.rumble == 70);
    CHECK(c.view_radius == 0);           /* the extras are off: the original's picture */
    CHECK(c.far_blur == 0);
    CHECK(c.ssaa == 1);
    CHECK(c.msaa == 0);
    CHECK(c.fxaa == 0);
    CHECK(c.ssao == 0);
    CHECK(c.ssao_strength == 50);
    CHECK(c.free_camera == 1);           /* the right stick looks around */

    /* out of range: clamped; unknown keys ignored */
    write_cfg(dir, "view_radius=999\nssaa=0\nrumble=-5\nfar_blur=300\n"
                   "ssao_strength=101\nfxaa=7\nssao=0\nbogus=3\n");
    CHECK(portcfg_load(&c, dir) == 0);
    CHECK(c.view_radius == 224);
    CHECK(c.ssaa == 1);
    CHECK(c.rumble == 0);
    CHECK(c.far_blur == 100);
    CHECK(c.ssao_strength == 100);
    CHECK(c.fxaa == 1);
    CHECK(c.ssao == 0);
    write_cfg(dir, "view_radius=-3\nssaa=9\nmsaa=99\n");
    CHECK(portcfg_load(&c, dir) == 0);
    CHECK(c.view_radius == 0);           /* 0: the level's own radius */
    CHECK(c.ssaa == 3);
    CHECK(c.msaa == 8);
    write_cfg(dir, "free_camera=5\n");
    CHECK(portcfg_load(&c, dir) == 0);
    CHECK(c.free_camera == 1);
    write_cfg(dir, "free_camera=0\n");
    CHECK(portcfg_load(&c, dir) == 0);
    CHECK(c.free_camera == 0);
    write_cfg(dir, "msaa=-1\n");
    CHECK(portcfg_load(&c, dir) == 0);
    CHECK(c.msaa == 0);

    /* save then load gives the same values */
    portcfg_defaults(&c);
    c.rumble = 40; c.view_radius = 20; c.far_blur = 10; c.ssaa = 3;
    c.fxaa = 0; c.msaa = 2; c.ssao = 0; c.ssao_strength = 80; c.hd_textures = 1;
    c.free_camera = 0;
    CHECK(portcfg_save(&c, dir) == 0);
    CHECK(portcfg_load(&d, dir) == 0);
    CHECK(memcmp(&c, &d, sizeof c) == 0);

    {
        char p[512];
        snprintf(p, sizeof p, "%s/rally.cfg", dir);
        unlink(p);
        rmdir(dir);
    }
    if (fails) return 1;
    puts("portcfg_check: ok");
    return 0;
}
