/* the port's settings file.  See portcfg.h. */
#include "portcfg.h"

#include <stdio.h>
#include <stdlib.h>
#include <stddef.h>
#include <string.h>

static void cfg_path(char *out, size_t n, const char *dir)
{
    snprintf(out, n, "%s%srally.cfg", dir ? dir : "",
             dir && *dir && !strchr("/\\", dir[strlen(dir) - 1]) ? "/" : "");
}

void portcfg_defaults(portcfg *c)
{
    c->hd_textures = 0;
    c->pad_curve = 100;
    c->rumble = 70;
    /* the picture's extras are off until rally.cfg asks: the original's
     * look, and the cost of each one the player's choice */
    c->view_radius = 0;
    c->far_blur = 0;
    c->ssaa = 1;
    c->msaa = 0;
    c->fxaa = 0;
    c->ssao = 0;
    c->ssao_strength = 50;
    c->free_camera = 1;
}

static int clampi(int v, int lo, int hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}

static const struct { const char *key; size_t off; int lo, hi; } extras[] = {
    { "rumble",        offsetof(portcfg, rumble),        0, 100 },
    { "view_radius",   offsetof(portcfg, view_radius),   0, PORTCFG_RADIUS_MAX },
    { "far_blur",      offsetof(portcfg, far_blur),      0, 100 },
    { "ssaa",          offsetof(portcfg, ssaa),          1, 3 },
    { "msaa",          offsetof(portcfg, msaa),          0, 8 },
    { "fxaa",          offsetof(portcfg, fxaa),          0, 1 },
    { "ssao",          offsetof(portcfg, ssao),          0, 1 },
    { "ssao_strength", offsetof(portcfg, ssao_strength), 0, 100 },
    { "free_camera",   offsetof(portcfg, free_camera),   0, 1 },
};
#define N_EXTRAS (sizeof extras / sizeof extras[0])

int portcfg_load(portcfg *c, const char *dir)
{
    char path[1100], line[256];
    FILE *f;
    portcfg_defaults(c);
    cfg_path(path, sizeof path, dir);
    if (!(f = fopen(path, "r"))) return -1;
    while (fgets(line, sizeof line, f)) {
        char *eq = strchr(line, '=');
        if (line[0] == '#' || !eq) continue;
        *eq = 0;
        if (strcmp(line, "hd_textures") == 0) c->hd_textures = atoi(eq + 1) != 0;
        if (strcmp(line, "pad_curve") == 0) c->pad_curve = atoi(eq + 1);
        {
            size_t i;
            for (i = 0; i < N_EXTRAS; i++)
                if (strcmp(line, extras[i].key) == 0) {
                    int v = atoi(eq + 1);
                    /* the 0/1 switches: any non-zero is on */
                    if (extras[i].hi == 1) v = v != 0;
                    *(int *)((char *)c + extras[i].off) =
                        clampi(v, extras[i].lo, extras[i].hi);
                }
        }
    }
    fclose(f);
    return 0;
}

int portcfg_save(const portcfg *c, const char *dir)
{
    char path[1100];
    FILE *f;
    cfg_path(path, sizeof path, dir);
    if (!(f = fopen(path, "w"))) return -1;
    fprintf(f, "# rally: the port's own settings (not the original's)\n");
    fprintf(f, "hd_textures=%d\n", c->hd_textures);
    fprintf(f, "pad_curve=%d\n", c->pad_curve);
    {
        size_t i;
        for (i = 0; i < N_EXTRAS; i++)
            fprintf(f, "%s=%d\n", extras[i].key,
                    *(const int *)((const char *)c + extras[i].off));
    }
    return fclose(f) == 0 ? 0 : -1;
}
