/* plat_gl_post.inc - THE REMASTER'S post passes, included at the end of
 * plat_gl.c (they need its statics).  None of this is the original's.
 *
 * With any extra on (plat_gfx_extras) the frame is always drawn off-screen,
 * its depth a texture, so the passes can read the scene:
 *
 *   plat_gfx_post (between the 3D scene and the HUD):
 *     - SSAO: a half-size occlusion term from the depth, blurred, multiplied
 *       into the scene;
 *     - the far blur: a half-size blurred copy, mixed in by depth.
 *
 * The engine's depth is LINEAR: a vertex's window z is its view z over the
 * far distance (stage_depth_scale), so depth * depth_world is distance.
 *
 * Desktop GL only: a GLES2 build would need OES_depth_texture, and the
 * handhelds have no frame time to spare, so there plat_gfx_extras turns the
 * passes off and says so. */

#define GL_DEPTH_COMPONENT      0x1902
#define GL_UNSIGNED_INT         0x1405
#define GL_ONE                  1
#define GL_ZERO                 0
#define GL_DST_COLOR            0x0306

static int       g_x_ssaa = 1, g_x_msaa, g_x_fxaa, g_x_post; /* extras */
static plgl_uint g_fbo_dtex;                          /* depth as texture */
static int       g_post_ok = -1;                      /* built? -1 untried */
static int       g_post_div = 2;      /* the passes' size: the frame's / div */
static plgl_uint g_post_fbo[2], g_post_tex[2];        /* half size        */
static plgl_uint g_ao_fbo, g_ao_tex;                  /* half size        */
static int       g_post_w, g_post_h;                  /* the full frame's */
enum { PP_COPY, PP_BLUR, PP_FARMIX, PP_AO, PP_AOBLUR, PP_AOMUL, PP__COUNT };
static plgl_uint g_pp[PP__COUNT];

void plat_gfx_extras(int ssaa, int msaa, int fxaa, int post)
{
#ifdef PLAT_SDL2_GLES2
    if (ssaa > 1 || msaa > 1 || fxaa || post)
        plat_log("GFX: the remaster's extras are desktop GL only - off\n");
    ssaa = 1; msaa = 0; fxaa = 0; post = 0;
#endif
    g_x_ssaa = ssaa < 1 ? 1 : ssaa > 3 ? 3 : ssaa;
    g_x_msaa = msaa < 2 ? 0 : msaa > 8 ? 8 : msaa;
    g_x_fxaa = fxaa != 0;
    g_x_post = post != 0;
}

/* any extra wants the frame off-screen, even in a game-sized window */
static int extras_want_fbo(void)
{
    return g_x_ssaa > 1 || g_x_msaa > 1 || g_x_fxaa || g_x_post;
}

static const char *PP_VS =
"attribute vec2 a_bpos;\n"
"attribute vec2 a_buv;\n"
"varying vec2 v_buv;\n"
"void main() { v_buv = a_buv; gl_Position = vec4(a_bpos, 0.0, 1.0); }\n";

/* the fragment programs; u_src is unit 0, u_depth unit 1 */
static const char *PP_FS[PP__COUNT] = {
/* PP_COPY: a bilinear copy (the half-size downsample) */
"uniform sampler2D u_src;\n"
"varying vec2 v_buv;\n"
"void main() { gl_FragColor = texture2D(u_src, v_buv); }\n",
/* PP_BLUR: 9 taps along u_dir (one texel, scaled), gaussian weights */
"uniform sampler2D u_src;\n"
"uniform vec2 u_dir;\n"
"varying vec2 v_buv;\n"
"void main() {\n"
"    vec4 c = texture2D(u_src, v_buv) * 0.2270270270;\n"
"    c += texture2D(u_src, v_buv + u_dir * 1.3846153846) * 0.3162162162;\n"
"    c += texture2D(u_src, v_buv - u_dir * 1.3846153846) * 0.3162162162;\n"
"    c += texture2D(u_src, v_buv + u_dir * 3.2307692308) * 0.0702702703;\n"
"    c += texture2D(u_src, v_buv - u_dir * 3.2307692308) * 0.0702702703;\n"
"    gl_FragColor = c;\n"
"}\n",
/* PP_FARMIX: the blurred copy, its alpha from the depth */
"uniform sampler2D u_src;\n"
"uniform sampler2D u_depth;\n"
"uniform vec4 u_far;\n"          /* start, end, amount, - (window depth) */
"varying vec2 v_buv;\n"
"void main() {\n"
"    float d = texture2D(u_depth, v_buv).r;\n"
"    float t = clamp((d - u_far.x) / max(u_far.y - u_far.x, 1e-5), 0.0, 1.0);\n"
"    t = t * t * (3.0 - 2.0 * t) * u_far.z;\n"
"    gl_FragColor = vec4(texture2D(u_src, v_buv).rgb, t);\n"
"    if (u_far.w > 0.5) gl_FragColor = vec4(d, fract(d * 16.0), t, 1.0);\n"
"}\n",
/* PP_AO: the occlusion.  The pixel's view-space position from the
 * (linear) depth and the camera's focal length and centre, its normal from
 * the position's screen derivatives, then 12 points in the hemisphere about
 * that normal: each projected back to the screen, and occluded if the scene
 * there is nearer than the point (within the radius).  A depth-only test
 * darkens every slope seen at a grazing angle; the hemisphere does not. */
"uniform sampler2D u_depth;\n"
"uniform vec4 u_ao;\n"           /* radius (world), depth_world, fade (depth), - */
"uniform vec4 u_cam;\n"          /* focal, centre x, centre y (frame px), - */
"uniform vec2 u_size;\n"         /* the frame, pixels */
"varying vec2 v_buv;\n"
"vec3 pos(vec2 uv, float d) {\n"
"    float z = d * u_ao.y;\n"
"    vec2 px = vec2(uv.x * u_size.x, (1.0 - uv.y) * u_size.y);\n"
"    return vec3((px.x - u_cam.y) * z / u_cam.x, (u_cam.z - px.y) * z / u_cam.x, z);\n"
"}\n"
"vec2 proj(vec3 p) {\n"
"    vec2 px = vec2(p.x * u_cam.x / p.z + u_cam.y, u_cam.z - p.y * u_cam.x / p.z);\n"
"    return vec2(px.x / u_size.x, 1.0 - px.y / u_size.y);\n"
"}\n"
"void main() {\n"
"    float d = texture2D(u_depth, v_buv).r;\n"
"    if (d >= u_ao.z || d <= 0.0) { gl_FragColor = vec4(1.0); return; }\n"
"    vec3 P = pos(v_buv, d);\n"
"    vec3 N = normalize(cross(dFdx(P), dFdy(P)));\n"
"    if (dot(N, P) > 0.0) N = -N;\n"            /* toward the eye (at 0) */
"    float a = fract(sin(dot(gl_FragCoord.xy, vec2(12.9898, 78.233))) * 43758.5453) * 6.2831853;\n"
"    float occ = 0.0;\n"
"    for (int i = 0; i < 12; i++) {\n"
"        float fi = float(i) + 0.5;\n"
"        float cz = 1.0 - fi / 12.0 * 2.0;\n"   /* a spiral over the sphere */
"        float r = sqrt(max(0.0, 1.0 - cz * cz));\n"
"        float th = a + fi * 2.39996323;\n"
"        vec3 dir = vec3(cos(th) * r, sin(th) * r, cz);\n"
"        if (dot(dir, N) < 0.0) dir = -dir;\n"
"        float k = mix(0.15, 1.0, (fi / 12.0) * (fi / 12.0));\n"
"        vec3 S = P + dir * (u_ao.x * k);\n"
"        if (S.z <= 0.1) continue;\n"
"        vec2 uv = proj(S);\n"
"        float sz = texture2D(u_depth, uv).r * u_ao.y;\n"
"        float range = clamp(u_ao.x / max(abs(P.z - sz), 1e-4), 0.0, 1.0);\n"
"        occ += (sz < S.z - 0.03 * u_ao.x ? 1.0 : 0.0) * range;\n"
"    }\n"
"    float fade = 1.0 - smoothstep(u_ao.z * 0.6, u_ao.z, d);\n"
"    gl_FragColor = vec4(vec3(1.0 - occ / 12.0 * fade), 1.0);\n"
"}\n",
/* PP_AOBLUR: a depth-aware blur of the AO term (5 x 5, separable is not
 * needed at half size) */
"uniform sampler2D u_src;\n"
"uniform sampler2D u_depth;\n"
"uniform vec2 u_px;\n"           /* one texel of the AO texture */
"uniform vec4 u_ao;\n"
"varying vec2 v_buv;\n"
"void main() {\n"
"    float d0 = texture2D(u_depth, v_buv).r * u_ao.y;\n"
"    float s = 0.0, wsum = 0.0;\n"
"    for (int y = -2; y <= 2; y++)\n"
"        for (int x = -2; x <= 2; x++) {\n"
"            vec2 o = vec2(float(x), float(y)) * u_px;\n"
"            float d = texture2D(u_depth, v_buv + o).r * u_ao.y;\n"
"            float w = 1.0 / (1.0 + abs(d - d0) * 4.0 / u_ao.x);\n"
"            s += texture2D(u_src, v_buv + o).r * w;\n"
"            wsum += w;\n"
"        }\n"
"    gl_FragColor = vec4(vec3(s / wsum), 1.0);\n"
"}\n",
/* PP_AOMUL: the scene times the AO term, by strength (DST_COLOR, ZERO) */
"uniform sampler2D u_src;\n"
"uniform vec4 u_far;\n"          /* -, -, strength, - */
"varying vec2 v_buv;\n"
"void main() {\n"
"    float ao = texture2D(u_src, v_buv).r;\n"
"    gl_FragColor = vec4(vec3(mix(1.0, ao, u_far.z)), 1.0);\n"
"}\n",
};

static plgl_uint pp_link(int k)
{
    plgl_uint vs, fs, p;
    plgl_int ok = GL_FALSE;
    vs = compile(GL_VERTEX_SHADER, PP_VS, "post vertex");
    fs = vs ? compile(GL_FRAGMENT_SHADER, PP_FS[k], "post fragment") : 0;
    if (!fs) { if (vs) gl.DeleteShader(vs); return 0; }
    p = gl.CreateProgram();
    gl.AttachShader(p, vs);
    gl.AttachShader(p, fs);
    gl.BindAttribLocation(p, ATTR_POS, "a_bpos");
    gl.BindAttribLocation(p, ATTR_UV,  "a_buv");
    gl.LinkProgram(p);
    gl.DeleteShader(vs);
    gl.DeleteShader(fs);
    gl.GetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[1024];
        log[0] = '\0';
        gl.GetProgramInfoLog(p, (plgl_sizei)sizeof log, NULL, log);
        plat_log("GFX: SHADER FAILED (post %d link): %s\n", k, log);
        return 0;
    }
    gl.UseProgram(p);
    gl.Uniform1i(gl.GetUniformLocation(p, "u_src"), 0);
    gl.Uniform1i(gl.GetUniformLocation(p, "u_depth"), 1);
    return p;
}

static plgl_uint pp_target(plgl_uint *tex, int w, int h)
{
    plgl_uint fbo;
    gl.GenTextures(1, tex);
    gl.BindTexture(GL_TEXTURE_2D, *tex);
    gl.TexImage2D(GL_TEXTURE_2D, 0, (plgl_int)GL_RGBA, w, h, 0, GL_RGBA,
                  GL_UNSIGNED_BYTE, NULL);
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, (plgl_int)GL_LINEAR);
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, (plgl_int)GL_LINEAR);
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, (plgl_int)GL_CLAMP_TO_EDGE);
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, (plgl_int)GL_CLAMP_TO_EDGE);
    glf.GenFramebuffers(1, &fbo);
    glf.BindFramebuffer(GL_FRAMEBUFFER, fbo);
    glf.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                             GL_TEXTURE_2D, *tex, 0);
    return fbo;
}

/* the targets go with the frame (a new game size builds them again); the
 * programs stay */
static void post_free(void)
{
    int k;
    if (g_post_ok != 1 || !glf.DeleteFramebuffers) { g_post_ok = -1; return; }
    for (k = 0; k < 2; k++) {
        glf.DeleteFramebuffers(1, &g_post_fbo[k]);
        gl.DeleteTextures(1, &g_post_tex[k]);
    }
    glf.DeleteFramebuffers(1, &g_ao_fbo);
    gl.DeleteTextures(1, &g_ao_tex);
    g_post_ok = -1;
}

/* the passes' targets and programs, once, at the frame's size */
static int post_build(void)
{
    int k, hw, hh;
    /* half size, but no wider than about 1920: at 8K inside (4K x ssaa 2)
     * a half-size occlusion was 8 Mpx of 12 samples and halved the frame
     * rate in the forests; it is blurred anyway */
    g_post_div = 2;
    while (g_post_w / g_post_div > 2000) g_post_div++;
    hw = g_post_w / g_post_div;
    hh = g_post_h / g_post_div;
    if (!g_fbo_dtex || hw < 1 || hh < 1) return 0;
    for (k = 0; k < PP__COUNT; k++)
        if (!g_pp[k] && !(g_pp[k] = pp_link(k))) return 0;
    for (k = 0; k < 2; k++) g_post_fbo[k] = pp_target(&g_post_tex[k], hw, hh);
    g_ao_fbo = pp_target(&g_ao_tex, hw, hh);
    glf.BindFramebuffer(GL_FRAMEBUFFER, g_fbo);
    gl.UseProgram(g_progs[g_cur]);
    gl.BindTexture(GL_TEXTURE_2D, (g_bound_tex && g_bound_tex < PLAT_GL_MAX_TEX)
                                  ? g_tex_name[g_bound_tex] : 0);
    plat_log("GFX: post passes ready (%dx%d, passes at %dx%d)\n",
             g_post_w, g_post_h, hw, hh);
    return 1;
}

/* one full-screen quad into the bound target */
static void pp_quad(void)
{
    gl.DrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}

static void pp_use(int k, plgl_uint src, plgl_uint depth)
{
    gl.UseProgram(g_pp[k]);
    gl.ActiveTexture(GL_TEXTURE1);
    gl.BindTexture(GL_TEXTURE_2D, depth);
    gl.ActiveTexture(GL_TEXTURE0);
    gl.BindTexture(GL_TEXTURE_2D, src);
}

static void pp_blur(int hw, int hh, int passes)
{
    int i;
    plgl_int u = gl.GetUniformLocation(g_pp[PP_BLUR], "u_dir");
    for (i = 0; i < passes; i++) {
        glf.BindFramebuffer(GL_FRAMEBUFFER, g_post_fbo[1]);
        pp_use(PP_BLUR, g_post_tex[0], 0);
        gl.Uniform2f(u, 1.0f / (float)hw, 0.0f);
        pp_quad();
        glf.BindFramebuffer(GL_FRAMEBUFFER, g_post_fbo[0]);
        pp_use(PP_BLUR, g_post_tex[1], 0);
        gl.Uniform2f(u, 0.0f, 1.0f / (float)hh);
        pp_quad();
    }
}

void plat_gfx_post(const plat_post *p)
{
    int i, hw, hh;
    int do_ao, do_far;
    if (!p || !g_ready || !g_fbo_on || !g_x_post) return;
    do_ao  = p->ssao > 0.0f;
    do_far = p->far_blur > 0.0f && p->far_end > p->far_start;
    if (!do_ao && !do_far) return;
    if (g_post_ok < 0) g_post_ok = post_build();
    if (!g_post_ok) return;
    ms_resolve();        /* the passes read a plain frame and its depth */
    hw = g_post_w / g_post_div; hh = g_post_h / g_post_div;

    /* the game's state, put back below (present_begin's pattern) */
    env_off();
    for (i = 0; i < 4; i++) {
        g_saved_cap[i] = (plgl_boolean)g_cap_on[i];
        cap_set(g_caps[i], 0);
    }
    gl.DepthMask(0);
    gl.BindBuffer(GL_ARRAY_BUFFER, g_blit_vbo);
    glf.DisableVertexAttribArray(ATTR_DIFFUSE);
    glf.DisableVertexAttribArray(ATTR_SPECULAR);
    gl.VertexAttribPointer(ATTR_POS, 2, GL_FLOAT, GL_FALSE,
                           (plgl_sizei)(4 * sizeof(plgl_float)), (const void *)0);
    gl.VertexAttribPointer(ATTR_UV, 2, GL_FLOAT, GL_FALSE,
                           (plgl_sizei)(4 * sizeof(plgl_float)),
                           (const void *)(2 * sizeof(plgl_float)));
    /* the depth is read below: no longer the frame's attachment meanwhile */
    glf.BindFramebuffer(GL_FRAMEBUFFER, g_fbo);
    glf.FramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT,
                             GL_TEXTURE_2D, 0, 0);

    if (do_ao) {
        plgl_uint pr;
        gl.Viewport(0, 0, hw, hh);
        glf.BindFramebuffer(GL_FRAMEBUFFER, g_post_fbo[1]);
        pp_use(PP_AO, 0, g_fbo_dtex);
        pr = g_pp[PP_AO];
        gl.Uniform4f(gl.GetUniformLocation(pr, "u_ao"), p->ssao_radius,
                     p->depth_world, p->ssao_fade, 0.0f);
        {   /* the camera is in the game's pixels; the frame may be larger */
            int gw = 0, gh = 0;
            float k;
            plat_video_get_mode(&gw, &gh, NULL);
            k = gw > 0 ? (float)g_post_w / (float)gw : 1.0f;
            gl.Uniform4f(gl.GetUniformLocation(pr, "u_cam"), p->proj_px * k,
                         p->centre_x * k, p->centre_y * k, 0.0f);
            gl.Uniform2f(gl.GetUniformLocation(pr, "u_size"),
                         (float)g_post_w, (float)g_post_h);
        }
        pp_quad();
        glf.BindFramebuffer(GL_FRAMEBUFFER, g_ao_fbo);
        pp_use(PP_AOBLUR, g_post_tex[1], g_fbo_dtex);
        pr = g_pp[PP_AOBLUR];
        gl.Uniform2f(gl.GetUniformLocation(pr, "u_px"),
                     1.0f / (float)hw, 1.0f / (float)hh);
        gl.Uniform4f(gl.GetUniformLocation(pr, "u_ao"), p->ssao_radius,
                     p->depth_world, p->ssao_fade, 0.0f);
        pp_quad();
        /* the scene times the term */
        glf.BindFramebuffer(GL_FRAMEBUFFER, g_fbo);
        gl.Viewport(0, 0, g_post_w, g_post_h);
        cap_set(GL_BLEND, 1);
        gl.BlendFunc(GL_DST_COLOR, GL_ZERO);
        pp_use(PP_AOMUL, g_ao_tex, 0);
        gl.Uniform4f(gl.GetUniformLocation(g_pp[PP_AOMUL], "u_far"),
                     0.0f, 0.0f, p->ssao, 0.0f);
        pp_quad();
        cap_set(GL_BLEND, 0);
    }

    if (do_far) {
        gl.Viewport(0, 0, hw, hh);
        glf.BindFramebuffer(GL_FRAMEBUFFER, g_post_fbo[0]);
        pp_use(PP_COPY, g_fbo_tex, 0);
        pp_quad();
        pp_blur(hw, hh, 2);
        glf.BindFramebuffer(GL_FRAMEBUFFER, g_fbo);
        gl.Viewport(0, 0, g_post_w, g_post_h);
        cap_set(GL_BLEND, 1);
        gl.BlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        pp_use(PP_FARMIX, g_post_tex[0], g_fbo_dtex);
        gl.Uniform4f(gl.GetUniformLocation(g_pp[PP_FARMIX], "u_far"),
                     p->far_start, p->far_end, p->far_blur,
                     getenv("RALLY_POST_SHOWDEPTH") ? 1.0f : 0.0f);
        pp_quad();
        cap_set(GL_BLEND, 0);
    }

    /* back as it was */
    glf.BindFramebuffer(GL_FRAMEBUFFER, g_fbo);
    glf.FramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT,
                             GL_TEXTURE_2D, g_fbo_dtex, 0);
    gl.Viewport(0, 0, g_post_w, g_post_h);
    gl.ActiveTexture(GL_TEXTURE1);
    gl.BindTexture(GL_TEXTURE_2D, g_u1_name);   /* the env draws' cache */
    gl.ActiveTexture(GL_TEXTURE0);
    for (i = 0; i < 4; i++) cap_set(g_caps[i], g_saved_cap[i] ? 1 : 0);
    gl.DepthMask((plgl_boolean)(rs_get(PLAT_RS_ZWRITE, 1) ? 1 : 0));
    gl.BlendFunc(gl_blend(rs_get(PLAT_RS_SRCBLEND, PLAT_BLEND_SRCALPHA)),
                 gl_blend(rs_get(PLAT_RS_DSTBLEND, PLAT_BLEND_INVSRCALPHA)));
    gl.UseProgram(g_progs[g_cur]);
    gl.BindTexture(GL_TEXTURE_2D, (g_bound_tex && g_bound_tex < PLAT_GL_MAX_TEX)
                                  ? g_tex_name[g_bound_tex] : 0);
    gl.BindBuffer(GL_ARRAY_BUFFER, g_vbo);
    gl.EnableVertexAttribArray(ATTR_DIFFUSE);
    gl.EnableVertexAttribArray(ATTR_SPECULAR);
}
