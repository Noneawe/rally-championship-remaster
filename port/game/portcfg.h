/* The port's own settings: a remaster's, never the original's.
 * They live in rally.cfg beside var\ (the --user-dir, else the working
 * directory), one "key=value" a line, and are never written into the
 * original's save formats (var\*.dat). */
#ifndef PORTCFG_H
#define PORTCFG_H

typedef struct portcfg {
    int hd_textures;            /* HD TEXTURES: 0 (default) or 1             */
    int pad_curve;              /* steering curve, % exponent, 100 linear */
    /* the remaster's extras (2026-12): 0 turns each one off */
    int rumble;                 /* pad rumble strength, 0..100 %             */
    int view_radius;            /* draw radius in cells, 0 = the level's, ..48 */
    int far_blur;               /* blur beyond the original's radius, 0..100 */
    int ssaa;                   /* supersampling factor, 1..3                */
    int msaa;                   /* multisampling, 0/1 off, 2..8 samples      */
    int fxaa;                   /* FXAA on the output, 0 / 1                 */
    int ssao;                   /* ambient occlusion, 0 / 1                  */
    int ssao_strength;          /* its strength, 0..100                      */
    int free_camera;            /* right stick looks around, 0 / 1 (freecam.h) */
} portcfg;

#define PORTCFG_RADIUS_MAX 224

void portcfg_defaults(portcfg *c);
/* Unknown keys and a missing file leave the defaults; 0 read, -1 none. */
int  portcfg_load(portcfg *c, const char *dir);
int  portcfg_save(const portcfg *c, const char *dir);

#endif
