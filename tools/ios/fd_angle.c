// fd_angle.c -- FullDex for iPhone: the native DS games' OpenGL ES through ANGLE (OpenGL ES on Metal) when iOS's own
// OpenGL ES can't make a context (a virtual iPhone has none; Apple may drop it). Linked into the game's framework:
// these SDL_GL_* are the ones libntr's code calls, in place of FullDex's SDL's. When iOS's OpenGL ES 3.0 works (and
// FULLDEX_GLES is not "angle") every call goes to FullDex's SDL as before; otherwise to ANGLE's EGL, drawing into
// the window's Metal layer (SDL_Metal_CreateView). ANGLE (libEGL.framework, libGLESv2.framework) is loaded from the
// app's Frameworks folder when needed, so a FullDex without it still links and plays as it did.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// (dlfcn.h's, which FullDex's iOS kit has no header for: Darwin's values)
extern void *dlopen(const char *path, int mode);
extern void *dlsym(void *handle, const char *symbol);
#define RTLD_NOW 0x2
#define RTLD_GLOBAL 0x8
#define RTLD_DEFAULT ((void *)-2)

typedef struct SDL_Window SDL_Window;
typedef void *SDL_GLContext;
typedef void *SDL_MetalView;
typedef int SDL_GLattr;

// EGL 1.5 and ANGLE's platform extension (Khronos's egl.h, eglext.h; ANGLE's eglext_angle.h)
typedef void *EGLDisplay, *EGLConfig, *EGLSurface, *EGLContext;
typedef int EGLint;
typedef long EGLAttrib;   // (intptr_t: eglGetPlatformDisplay's list is EGLAttrib, not EGLint)
typedef unsigned int EGLBoolean, EGLenum;
#define EGL_NONE 0x3038
#define EGL_RED_SIZE 0x3024
#define EGL_GREEN_SIZE 0x3023
#define EGL_BLUE_SIZE 0x3022
#define EGL_ALPHA_SIZE 0x3021
#define EGL_DEPTH_SIZE 0x3025
#define EGL_STENCIL_SIZE 0x3026
#define EGL_SURFACE_TYPE 0x3033
#define EGL_WINDOW_BIT 0x0004
#define EGL_RENDERABLE_TYPE 0x3040
#define EGL_OPENGL_ES3_BIT 0x0040
#define EGL_CONTEXT_MAJOR_VERSION 0x3098
#define EGL_CONTEXT_MINOR_VERSION 0x30FB
#define EGL_OPENGL_ES_API 0x30A0
#define EGL_PLATFORM_ANGLE_ANGLE 0x3202
#define EGL_PLATFORM_ANGLE_TYPE_ANGLE 0x3203
#define EGL_PLATFORM_ANGLE_TYPE_METAL_ANGLE 0x3489

// FullDex's SDL (the app's program): the ones these stand in for, and the Metal view
extern SDL_MetalView SDL_Metal_CreateView(SDL_Window *window);
extern void *SDL_Metal_GetLayer(SDL_MetalView view);
extern void SDL_Metal_GetDrawableSize(SDL_Window *window, int *w, int *h);
void SDL_GL_GetDrawableSize(SDL_Window *window, int *w, int *h);
extern int SDL_SetError(const char *fmt, ...);
extern char *SDL_GetBasePath(void);
static void *thread_id(void)   // (pthread_self, found at run time: the kit's link stub has no entry for it)
{
    static void *(*f)(void);
    if (!f) f = (void *(*)(void))dlsym(RTLD_DEFAULT, "pthread_self");
    return f ? f() : NULL;
}
extern void SDL_free(void *mem);

static int mode;   // 0 not chosen yet, 1 iOS's OpenGL ES (FullDex's SDL), 2 ANGLE
static void *(*egl_proc)(const char *);
static EGLDisplay (*egl_platform_display)(EGLenum, void *, const EGLAttrib *);
static EGLBoolean (*egl_initialize)(EGLDisplay, EGLint *, EGLint *);
static EGLBoolean (*egl_choose_config)(EGLDisplay, const EGLint *, EGLConfig *, EGLint, EGLint *);
static EGLSurface (*egl_window_surface)(EGLDisplay, EGLConfig, void *, const EGLint *);
static EGLContext (*egl_create_context)(EGLDisplay, EGLConfig, EGLContext, const EGLint *);
static EGLBoolean (*egl_make_current)(EGLDisplay, EGLSurface, EGLSurface, EGLContext);
static EGLBoolean (*egl_swap)(EGLDisplay, EGLSurface);
static EGLBoolean (*egl_interval)(EGLDisplay, EGLint);
static EGLBoolean (*egl_bind_api)(EGLenum);
static EGLBoolean (*egl_destroy_context)(EGLDisplay, EGLContext);
static EGLint (*egl_error)(void);

static EGLDisplay dpy;
static EGLConfig cfg;
static EGLSurface surf;
static EGLContext ctx;
static SDL_Window *surf_window;
static SDL_Window *gl_window;   // (iOS's own OpenGL ES: the window the game draws to)
static int interval = 1;
static int current;   // (the context is current)

static void take_glad_shader_source(void);
static void note_sdl_fbo(void);
static void watch_app(void);
static void note(const char *what, const char *text)
{
    fprintf(stderr, "[gles] %s%s%s\n", what, text ? ": " : "", text ? text : "");
    FILE *f = fopen("fdgl.txt", "a");
    if (f) { fprintf(f, "gles %s%s%s\n", what, text ? ": " : "", text ? text : ""); fclose(f); }
}

// FullDex's SDL's own function of that name (the app's program, not this framework)
static void *sdl(const char *name)
{
    static void *prog;
    if (!prog) prog = dlopen(NULL, RTLD_NOW);
    void *p = dlsym(prog, name);
    if (!p) note("no SDL function", name);
    return p;
}

static int eagl_es3(void)
{
    // ([[EAGLContext alloc] initWithAPI:kEAGLRenderingAPIOpenGLES3], through the Objective-C runtime found at run time)
    void *(*get_class)(const char *) = (void *(*)(const char *))dlsym(RTLD_DEFAULT, "objc_getClass");
    void *(*sel)(const char *) = (void *(*)(const char *))dlsym(RTLD_DEFAULT, "sel_registerName");
    void *send = dlsym(RTLD_DEFAULT, "objc_msgSend");
    if (!get_class || !sel || !send) return 0;
    void *cls = get_class("EAGLContext");
    if (!cls) return 0;
    void *o = ((void *(*)(void *, void *))send)(cls, sel("alloc"));
    if (o) o = ((void *(*)(void *, void *, unsigned long))send)(o, sel("initWithAPI:"), 3ul);
    if (!o) return 0;
    ((void (*)(void *, void *))send)(o, sel("release"));
    return 1;
}

static int angle_load(void)
{
    // (the app's Frameworks folder, beside this game's framework: SDL_GetBasePath() is the app's folder)
    char *base = SDL_GetBasePath();
    if (!base) { note("no app folder", NULL); return 0; }
    char gles[2048], egl[2048];
    snprintf(gles, sizeof gles, "%sFrameworks/libGLESv2.framework/libGLESv2", base);
    snprintf(egl, sizeof egl, "%sFrameworks/libEGL.framework/libEGL", base);
    SDL_free(base);
    if (!dlopen(gles, RTLD_NOW | RTLD_GLOBAL)) { note("no ANGLE (libGLESv2)", gles); return 0; }
    void *e = dlopen(egl, RTLD_NOW | RTLD_GLOBAL);
    if (!e) { note("no ANGLE (libEGL)", egl); return 0; }
#define L(v, n) if (!(*(void **)&v = dlsym(e, n))) { note("ANGLE lacks", n); return 0; }
    L(egl_proc, "eglGetProcAddress"); L(egl_platform_display, "eglGetPlatformDisplay"); L(egl_initialize, "eglInitialize");
    L(egl_choose_config, "eglChooseConfig"); L(egl_window_surface, "eglCreateWindowSurface");
    L(egl_create_context, "eglCreateContext"); L(egl_make_current, "eglMakeCurrent"); L(egl_swap, "eglSwapBuffers");
    L(egl_interval, "eglSwapInterval"); L(egl_bind_api, "eglBindAPI"); L(egl_destroy_context, "eglDestroyContext");
    L(egl_error, "eglGetError");
#undef L
    return 1;
}

static int choose(void)
{
    if (mode) return mode;
    // (FULLDEX_GLES: "angle" or "eagl" to choose; otherwise iOS's own when it can make an OpenGL ES 3.0 context)
    const char *want = getenv("FULLDEX_GLES");
    if (want && !strcmp(want, "eagl")) mode = 1;
    else if (want && !strcmp(want, "angle")) mode = angle_load() ? 2 : 1;
    else mode = eagl_es3() ? 1 : angle_load() ? 2 : 1;
    note(mode == 2 ? "OpenGL ES through ANGLE (Metal)" : "iOS's own OpenGL ES", NULL);
    return mode;
}

int SDL_GL_SetAttribute(SDL_GLattr attr, int value)
{
    static int (*f)(SDL_GLattr, int);
    if (!f) f = (int (*)(SDL_GLattr, int))sdl("SDL_GL_SetAttribute");
#ifdef FD_ANGLE_QA
    { char line[64]; snprintf(line, sizeof line, "SDL_GL_SetAttribute %d = %d", (int)attr, value); note(line, NULL); }
#endif
    return f ? f(attr, value) : -1;   // (ANGLE's are fixed below: OpenGL ES 3.0, RGBA8, depth 24, stencil 8)
}

SDL_GLContext SDL_GL_CreateContext(SDL_Window *window)
{
    if (choose() == 1) {
        static SDL_GLContext (*f)(SDL_Window *);
        if (!f) f = (SDL_GLContext (*)(SDL_Window *))sdl("SDL_GL_CreateContext");
        SDL_GLContext c = f ? f(window) : NULL;
        if (c) { note_sdl_fbo(); watch_app(); }
        return c;
    }
    if (!dpy) {
        const EGLAttrib pa[] = { EGL_PLATFORM_ANGLE_TYPE_ANGLE, EGL_PLATFORM_ANGLE_TYPE_METAL_ANGLE, EGL_NONE };
        dpy = egl_platform_display(EGL_PLATFORM_ANGLE_ANGLE, NULL, pa);
        EGLint maj = 0, min = 0;
        if (!dpy || !egl_initialize(dpy, &maj, &min)) { note("eglInitialize failed", NULL); SDL_SetError("ANGLE: no display (0x%x)", egl_error()); return NULL; }
        egl_bind_api(EGL_OPENGL_ES_API);
        const EGLint ca[] = { EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8, EGL_DEPTH_SIZE, 24,
                              EGL_STENCIL_SIZE, 8, EGL_SURFACE_TYPE, EGL_WINDOW_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT, EGL_NONE };
        EGLint n = 0;
        if (!egl_choose_config(dpy, ca, &cfg, 1, &n) || n < 1) { note("no EGL config", NULL); SDL_SetError("ANGLE: no config (0x%x)", egl_error()); return NULL; }
    }
    if (!surf || surf_window != window) {
        SDL_MetalView view = SDL_Metal_CreateView(window);
        void *layer = view ? SDL_Metal_GetLayer(view) : NULL;
        if (!layer) { note("no Metal layer for the window", NULL); SDL_SetError("ANGLE: no Metal layer"); return NULL; }
        {   // (where the Metal view went: frame, superview, window, hidden; the layer's drawable size)
            void *(*sel)(const char *) = (void *(*)(const char *))dlsym(RTLD_DEFAULT, "sel_registerName");
            void *send = dlsym(RTLD_DEFAULT, "objc_msgSend");
            typedef struct { double x, y, w, h; } rect;
            typedef struct { double w, h; } size;
            if (sel && send) {
                rect fr = ((rect (*)(void *, void *))send)(view, sel("frame"));
                void *sup = ((void *(*)(void *, void *))send)(view, sel("superview"));
                void *win = ((void *(*)(void *, void *))send)(view, sel("window"));
                int hid = (int)((signed char (*)(void *, void *))send)(view, sel("isHidden"));
                size ds = ((size (*)(void *, void *))send)(layer, sel("drawableSize"));
                double sc = ((double (*)(void *, void *))send)(layer, sel("contentsScale"));
                void *subs = sup ? ((void *(*)(void *, void *))send)(sup, sel("subviews")) : NULL;
                unsigned long nsub = subs ? ((unsigned long (*)(void *, void *))send)(subs, sel("count")) : 0;
                void *last = nsub ? ((void *(*)(void *, void *, unsigned long))send)(subs, sel("objectAtIndex:"), nsub - 1) : NULL;
                char line[320];
                snprintf(line, sizeof line, "metal view %p frame %.0f,%.0f %.0fx%.0f super %p window %p hidden %d drawable %.0fx%.0f scale %.1f; super has %lu subviews, top %p%s",
                         view, fr.x, fr.y, fr.w, fr.h, sup, win, hid, ds.w, ds.h, sc, nsub, last, last == view ? " (ours)" : "");
                note(line, NULL);
            }
        }
        surf = egl_window_surface(dpy, cfg, layer, NULL);
        if (!surf) { note("eglCreateWindowSurface failed", NULL); SDL_SetError("ANGLE: no surface (0x%x)", egl_error()); return NULL; }
        surf_window = window;
    }
    const EGLint xa[] = { EGL_CONTEXT_MAJOR_VERSION, 3, EGL_CONTEXT_MINOR_VERSION, 0, EGL_NONE };
    EGLContext c = egl_create_context(dpy, cfg, NULL, xa);
    if (!c) { note("eglCreateContext failed", NULL); SDL_SetError("ANGLE: no context (0x%x)", egl_error()); return NULL; }
    ctx = c;
    egl_make_current(dpy, surf, surf, ctx);
    current = 1;
    egl_interval(dpy, interval);
    note("context made", NULL);
    return (SDL_GLContext)c;
}

int SDL_GL_MakeCurrent(SDL_Window *window, SDL_GLContext context)
{
    if (choose() == 1) {
        static int (*f)(SDL_Window *, SDL_GLContext);
        if (!f) f = (int (*)(SDL_Window *, SDL_GLContext))sdl("SDL_GL_MakeCurrent");
        take_glad_shader_source();
        const int r = f ? f(window, context) : -1;
        if (r == 0 && context) { if (window) gl_window = window; note_sdl_fbo(); }
        return r;
    }
    (void)window;
    const int ok = context ? egl_make_current(dpy, surf, surf, (EGLContext)context) : egl_make_current(dpy, NULL, NULL, NULL);
    current = context && ok;
#ifdef FD_ANGLE_QA
    { char line[96]; snprintf(line, sizeof line, "make current %p on thread %p: %s", context, thread_id(), ok ? "ok" : "failed"); note(line, NULL); }
#endif
    return ok ? 0 : -1;
}

SDL_GLContext SDL_GL_GetCurrentContext(void)
{
    if (choose() == 1) {
        static SDL_GLContext (*f)(void);
        if (!f) f = (SDL_GLContext (*)(void))sdl("SDL_GL_GetCurrentContext");
        return f ? f() : NULL;
    }
    return current ? (SDL_GLContext)ctx : NULL;
}

void SDL_GL_DeleteContext(SDL_GLContext context)
{
    if (choose() == 1) {
        static void (*f)(SDL_GLContext);
        if (!f) f = (void (*)(SDL_GLContext))sdl("SDL_GL_DeleteContext");
        if (f) f(context);
        return;
    }
    if (context) { egl_make_current(dpy, NULL, NULL, NULL); egl_destroy_context(dpy, (EGLContext)context); }
    if (context == ctx) { ctx = NULL; current = 0; }
}

// (FullDex's single-screen layouts, fdx-scenes, take their #version line from libntr's desktop shaders, which libntr
// itself turns into OpenGL ES 3.00 when it compiles them; theirs it doesn't. Every shader given to OpenGL ES with a
// desktop #version line gets OpenGL ES 3.00's here, with the precisions, as libntr's own get.)
typedef void (*shader_source_fn)(unsigned int, int, const char *const *, const int *);
static shader_source_fn real_shader_source;
// (Apple's OpenGL ES on Metal, "OpenGL ES 3.0 Metal", takes no "smooth" qualifier: a syntax error, every libntr
// shader lost. Smooth is the default interpolation, so the word goes, before in and out.)
static void drop_smooth(char *s)
{
    for (char *p = strstr(s, "smooth"); p; p = strstr(p, "smooth")) {
        const int word = (p == s || !(p[-1] == '_' || (p[-1] >= 'a' && p[-1] <= 'z') || (p[-1] >= 'A' && p[-1] <= 'Z') || (p[-1] >= '0' && p[-1] <= '9')));
        char *q = p + 6;
        while (*q == ' ' || *q == '\t') q++;
        if (word && (p[6] == ' ' || p[6] == '\t') && (!strncmp(q, "in ", 3) || !strncmp(q, "out ", 4) || !strncmp(q, "centroid", 8))) memmove(p, q, strlen(q) + 1);
        else p += 6;
    }
}
static void fd_shader_source(unsigned int shader, int count, const char *const *strs, const int *lens)
{
    size_t total = 0;
    for (int i = 0; i < count; i++) total += lens && lens[i] >= 0 ? (size_t)lens[i] : strlen(strs[i]);
    static const char head[] = "#version 300 es\nprecision highp float;\nprecision highp int;\nprecision highp sampler2D;\n";
    char *src = (char *)malloc(total + sizeof head + 1);
    if (!src) { real_shader_source(shader, count, strs, lens); return; }
    size_t at = 0;
    for (int i = 0; i < count; i++) {
        size_t n = lens && lens[i] >= 0 ? (size_t)lens[i] : strlen(strs[i]);
        memcpy(src + at, strs[i], n); at += n;
    }
    src[at] = 0;
#ifdef FD_SHADER_DUMP
    { FILE *f = fopen("fdshaders.txt", "a"); if (f) { fprintf(f, "==== shader %u (%d strings)\n%s\n", shader, count, src); fclose(f); } }
#endif
    // (a desktop #version line: OpenGL ES 3.00's instead, with the precisions, as libntr's own shaders get)
    char *v = strstr(src, "#version");
    int es = 0;
    if (v) for (char *c = v; *c && *c != '\n'; c++) if (c[0] == ' ' && c[1] == 'e' && c[2] == 's') es = 1;
    if (v && !es) {
        char *eol = strchr(v, '\n');
        const char *rest = eol ? eol + 1 : "";
        const size_t rn = strlen(rest);
        memmove(src + sizeof head - 1, rest, rn + 1);
        memcpy(src, head, sizeof head - 1);
    }
    drop_smooth(src);
    const char *one = src;
    real_shader_source(shader, 1, &one, NULL);
    free(src);
}

// (iOS's own OpenGL ES has no framebuffer 0: SDL draws into a framebuffer of its own, shown at the swap. libntr and
// fdx-scenes bind 0 for the screen, as on Android and with ANGLE, so 0 is SDL's framebuffer here.)
typedef void (*bind_fb_fn)(unsigned int, unsigned int);
static bind_fb_fn real_bind_fb;
static unsigned int sdl_fbo;
static void fd_bind_framebuffer(unsigned int target, unsigned int fb)
{
    real_bind_fb(target, fb == 0 && choose() == 1 ? sdl_fbo : fb);
}
static void note_sdl_fbo(void)
{
    static void (*get_iv)(unsigned int, int *);
    if (!get_iv) {
        static void *(*f)(const char *);
        if (!f) f = (void *(*)(const char *))sdl("SDL_GL_GetProcAddress");
        if (f) get_iv = (void (*)(unsigned int, int *))f("glGetIntegerv");
    }
    int fb = 0;
    if (get_iv) get_iv(0x8CA6 /* GL_FRAMEBUFFER_BINDING */, &fb);
    if (fb > 0 && (unsigned int)fb != sdl_fbo) {
        sdl_fbo = (unsigned int)fb;
        char line[64]; snprintf(line, sizeof line, "SDL's framebuffer %u stands for 0", sdl_fbo); note(line, NULL);
    }
}
// (The virtual iPhone only. iOS's OpenGL ES makes a blit into the window's framebuffer as a draw with Metal's viewport
// transform switched off, which the vphone's GPU emulator cannot do: the wide layouts' picture, blitted there, never
// showed. There such a blit of colour is made as a draw of the source framebuffer's texture instead. A real iPhone keeps
// glBlitFramebuffer.)
typedef void (*blit_fn)(int, int, int, int, int, int, int, int, unsigned int, unsigned int);
static blit_fn real_blit;
extern blit_fn glad_glBlitFramebuffer __attribute__((weak));
static int on_vm(void)
{
#ifndef FD_VM_BLIT
    return 0;   // (the rebuilt vphone draws these blits itself: off unless built with FD_VM_BLIT, for an older vphone)
#endif
    static int vm = -1;
    if (vm < 0) {
        const char *(*gs)(unsigned int) = (const char *(*)(unsigned int))((void *(*)(const char *))sdl("SDL_GL_GetProcAddress"))("glGetString");
        const char *r = gs ? gs(0x1F01 /* GL_RENDERER */) : 0;
        vm = r && strstr(r, "Paravirtual") ? 1 : 0;
        if (vm) note("virtual GPU: blits into the window drawn", r);
    }
    return vm;
}
static int blit_by_draw(int a, int b, int c, int d, int e, int f, int g, int h)
{
#define G(t, n) static __typeof__(t) n; if (!n) n = (t)gp(#n)
    void *(*gp)(const char *) = (void *(*)(const char *))sdl("SDL_GL_GetProcAddress");
    if (!gp) return 0;
    G(void (*)(unsigned int, int *), glGetIntegerv);
    G(void (*)(unsigned int, unsigned char *), glGetBooleanv);
    G(void (*)(unsigned int, unsigned int, unsigned int, int *), glGetFramebufferAttachmentParameteriv);
    G(unsigned int (*)(unsigned int), glCreateShader);
    G(void (*)(unsigned int, int, const char *const *, const int *), glShaderSource);
    G(void (*)(unsigned int), glCompileShader);
    G(unsigned int (*)(void), glCreateProgram);
    G(void (*)(unsigned int, unsigned int), glAttachShader);
    G(void (*)(unsigned int), glLinkProgram);
    G(void (*)(unsigned int, unsigned int, int *), glGetProgramiv);
    G(int (*)(unsigned int, const char *), glGetUniformLocation);
    G(void (*)(unsigned int), glUseProgram);
    G(void (*)(int, int), glUniform1i);
    G(void (*)(int, float, float, float, float), glUniform4f);
    G(void (*)(int, unsigned int *), glGenVertexArrays);
    G(void (*)(unsigned int), glBindVertexArray);
    G(void (*)(unsigned int), glActiveTexture);
    G(void (*)(unsigned int, unsigned int), glBindTexture);
    G(void (*)(unsigned int, unsigned int), glBindSampler);
    G(void (*)(int, int, int, int), glViewport);
    G(void (*)(unsigned int), glEnable);
    G(void (*)(unsigned int), glDisable);
    G(void (*)(unsigned char, unsigned char, unsigned char, unsigned char), glColorMask);
    G(void (*)(unsigned int, int, int), glDrawArrays);
#undef G
    int type = 0, tex = 0;
    glGetFramebufferAttachmentParameteriv(0x8CA8 /* READ */, 0x8CE0 /* COLOR0 */, 0x8CD0 /* OBJECT_TYPE */, &type);
    if (type != 0x1702 /* GL_TEXTURE */) return 0;
    glGetFramebufferAttachmentParameteriv(0x8CA8, 0x8CE0, 0x8CD1 /* OBJECT_NAME */, &tex);
    static unsigned int prog, vao; static int u_tex, u_map;
    if (!prog) {
        static const char *vs = "#version 300 es\nvoid main() { vec2 p = vec2(float(gl_VertexID & 1), float(gl_VertexID >> 1)) * 2.0 - 1.0; gl_Position = vec4(p, 0.0, 1.0); }\n";
        static const char *fs = "#version 300 es\nprecision highp float;\nuniform highp sampler2D t;\nuniform vec4 m;\nout vec4 o;\n"
                                "void main() { o = texelFetch(t, ivec2(floor(gl_FragCoord.xy * m.xy + m.zw)), 0); }\n";
        unsigned int v = glCreateShader(0x8B31), fr = glCreateShader(0x8B30);
        glShaderSource(v, 1, &vs, 0); glCompileShader(v); glShaderSource(fr, 1, &fs, 0); glCompileShader(fr);
        prog = glCreateProgram(); glAttachShader(prog, v); glAttachShader(prog, fr); glLinkProgram(prog);
        int ok = 0; glGetProgramiv(prog, 0x8B82 /* LINK_STATUS */, &ok);
        if (!ok) { note("blit program did not link", NULL); prog = (unsigned int)-1; return 0; }
        u_tex = glGetUniformLocation(prog, "t"); u_map = glGetUniformLocation(prog, "m");
        glGenVertexArrays(1, &vao);
    }
    if (prog == (unsigned int)-1 || g == e || h == f) return 0;
    int was_prog = 0, was_vao = 0, was_unit = 0, was_tex = 0, was_sampler = 0, vp[4], en[5];
    unsigned char mask[4];
    static const unsigned int caps[5] = { 0x0C11, 0x0BE2, 0x0B71, 0x0B90, 0x0B44 };   // (scissor, blend, depth, stencil, cull)
    glGetIntegerv(0x8B8D, &was_prog); glGetIntegerv(0x85B5, &was_vao); glGetIntegerv(0x84E0, &was_unit);
    glActiveTexture(0x84C0); glGetIntegerv(0x8069, &was_tex); glGetIntegerv(0x8919, &was_sampler);
    glGetIntegerv(0x0BA2, vp); glGetBooleanv(0x0C23, mask);
    for (int k = 0; k < 5; k++) { unsigned char on = 0; glGetBooleanv(caps[k], &on); en[k] = on; glDisable(caps[k]); }
    const float sx = (float)(c - a) / (float)(g - e), sy = (float)(d - b) / (float)(h - f);
    glUseProgram(prog); glBindVertexArray(vao); glBindTexture(0x0DE1, (unsigned int)tex); glBindSampler(0, 0);
    glUniform1i(u_tex, 0); glUniform4f(u_map, sx, -sy, (float)a - (float)e * sx, (float)d + (float)f * sy);   // (rows read bottom up there: the picture came out upside down)
    glColorMask(1, 1, 1, 1);
    const int x0 = e < g ? e : g, y0 = f < h ? f : h;
    glViewport(x0, y0, e < g ? g - e : e - g, f < h ? h - f : f - h);
    glDrawArrays(0x0005 /* TRIANGLE_STRIP */, 0, 4);
    glViewport(vp[0], vp[1], vp[2], vp[3]); glColorMask(mask[0], mask[1], mask[2], mask[3]);
    for (int k = 0; k < 5; k++) if (en[k]) glEnable(caps[k]);
    glBindSampler(0, (unsigned int)was_sampler); glBindTexture(0x0DE1, (unsigned int)was_tex); glActiveTexture((unsigned int)was_unit);
    glBindVertexArray((unsigned int)was_vao); glUseProgram((unsigned int)was_prog);
    return 1;
}
// (the draw framebuffer's colour is a renderbuffer: the window's, which iOS's GLES fills by that draw)
static int window_target(void)
{
    static void (*q)(unsigned int, unsigned int, unsigned int, int *);
    if (!q) q = (void (*)(unsigned int, unsigned int, unsigned int, int *))((void *(*)(const char *))sdl("SDL_GL_GetProcAddress"))("glGetFramebufferAttachmentParameteriv");
    int type = 0; if (q) q(0x8CA9 /* DRAW */, 0x8CE0, 0x8CD0, &type);
    return type == 0x8D41 /* GL_RENDERBUFFER */;
}
static void fd_blit(int a, int b, int c, int d, int e, int f, int g, int h, unsigned int m, unsigned int fl)
{
    if (m == 0x4000 /* colour alone */ && on_vm()) {
        static void (*giv)(unsigned int, int *);
        if (!giv) giv = (void (*)(unsigned int, int *))((void *(*)(const char *))sdl("SDL_GL_GetProcAddress"))("glGetIntegerv");
        int df = -1; giv(0x8CA6 /* DRAW_FRAMEBUFFER_BINDING */, &df);
        if (df > 0 && window_target() && blit_by_draw(a, b, c, d, e, f, g, h)) return;
    }
    real_blit(a, b, c, d, e, f, g, h, m, fl);
}
static void *wrap_proc(const char *proc, void *p)
{
    if (p && !strcmp(proc, "glShaderSource")) {
        if (p != (void *)fd_shader_source) real_shader_source = (shader_source_fn)p;
#ifdef FD_SHADER_DUMP
        note("glShaderSource asked for", NULL);
#endif
        return (void *)fd_shader_source;
    }
    if (p && choose() == 1 && !strcmp(proc, "glBlitFramebuffer")) {
        if (p != (void *)fd_blit) real_blit = (blit_fn)p;
        return (void *)fd_blit;
    }
    if (p && choose() == 1 && (!strcmp(proc, "glBindFramebuffer") || !strcmp(proc, "glBindFramebufferOES"))) {
        if (p != (void *)fd_bind_framebuffer) real_bind_fb = (bind_fb_fn)p;
        return (void *)fd_bind_framebuffer;
    }
    return p;
}
// (libntr's glad keeps glShaderSource in this variable; where its loader went round SDL_GL_GetProcAddress, it is
// pointed here too. Weak: Black and White's programs have no libntr.)
extern shader_source_fn glad_glShaderSource __attribute__((weak));
extern bind_fb_fn glad_glBindFramebuffer __attribute__((weak));
static void take_glad_shader_source(void)
{
    if (choose() == 1 && &glad_glBlitFramebuffer && glad_glBlitFramebuffer && glad_glBlitFramebuffer != fd_blit) { real_blit = glad_glBlitFramebuffer; glad_glBlitFramebuffer = fd_blit; }
    if (choose() == 1 && &glad_glBindFramebuffer && glad_glBindFramebuffer && glad_glBindFramebuffer != fd_bind_framebuffer) {
        real_bind_fb = glad_glBindFramebuffer;
        glad_glBindFramebuffer = fd_bind_framebuffer;
    }
    if (!&glad_glShaderSource || !glad_glShaderSource || glad_glShaderSource == fd_shader_source) return;
    real_shader_source = glad_glShaderSource;
    glad_glShaderSource = fd_shader_source;
#ifdef FD_SHADER_DUMP
    note("glad's glShaderSource taken", NULL);
#endif
}

void *SDL_GL_GetProcAddress(const char *proc)
{
    if (choose() == 1) {
        static void *(*f)(const char *);
        if (!f) f = (void *(*)(const char *))sdl("SDL_GL_GetProcAddress");
        return f ? wrap_proc(proc, f(proc)) : NULL;
    }
    return wrap_proc(proc, egl_proc(proc));
}

// (SDL's iPhone swap presents the renderbuffer bound at the time, taking it to be the window's colour one; libntr binds
// renderbuffers of its own, and the present then failed (GL_INVALID_OPERATION), every frame black. The window's colour
// renderbuffer is bound for the swap and the game's binding put back after it.)
struct fd_wm { unsigned char v[3]; int sub; union { struct { void *w; unsigned int fb, cb, rfb; } uikit; unsigned char d[64]; } i; };
// (Leaving the app: Android's SDL holds the game while it is away. On iOS the game ran on in the background, drawing
// with OpenGL ES (which iOS does not allow: on a phone that ends the app) and laying the pause menu out on a window of no
// size, which stopped it at once (ImGui: font size 0). Now, when the app is about to leave the foreground, the game's
// main loop is held in its frame wait and its render thread at its next swap, after glFinish, until the app is back.)
static volatile int bg_paused, bg_parked;
static void fd_sleep_ms(int ms)
{
    static int (*us)(unsigned int);
    if (!us) us = (int (*)(unsigned int))dlsym(RTLD_DEFAULT, "usleep");
    if (us) us((unsigned int)ms * 1000u);
}
static int app_watch(void *data, void *event)
{
    (void)data;
    const unsigned int type = *(const unsigned int *)event;
    if (type == 0x103 /* SDL_APP_WILLENTERBACKGROUND */ && !bg_paused) {
        bg_paused = 1;
        for (int i = 0; i < 100 && !bg_parked; i++) fd_sleep_ms(3);   // (a frame being drawn reaches its swap)
        note("app leaving the foreground: game held", bg_parked ? "render thread parked" : "render thread idle");
    } else if (type == 0x106 /* SDL_APP_DIDENTERFOREGROUND */ && bg_paused) {
        bg_paused = 0;
        note("app back: game goes on", NULL);
    }
    return 1;
}
static void watch_app(void)
{
    static int done;
    if (done) return;
    void (*add)(int (*)(void *, void *), void *) = (void (*)(int (*)(void *, void *), void *))sdl("SDL_AddEventWatch");
    if (add) { add(app_watch, NULL); done = 1; }
}
// (the window is never reported minimised to the game: Dear ImGui then lays out a window of no size)
unsigned int SDL_GetWindowFlags(SDL_Window *window)
{
    static unsigned int (*f)(SDL_Window *);
    if (!f) f = (unsigned int (*)(SDL_Window *))sdl("SDL_GetWindowFlags");
    return f ? f(window) & ~0x40u /* SDL_WINDOW_MINIMIZED */ : 0;
}
// (libsim's game loop runs on the main thread and, once a frame, waits there for its render thread. While it waits the main
// run loop never turns, so iOS never finishes putting the game's window up (the turn to landscape included) and touches never
// come in: the screen stayed black. On the main thread the wait now lets the run loop turn between short waits.)
typedef struct SDL_semaphore SDL_sem;
int SDL_SemWait(SDL_sem *sem)
{
    static int (*wait_timeout)(SDL_sem *, unsigned int);
    static int (*is_main)(void);
    static int (*run)(const void *, double, unsigned char);
    static const void **mode;
    if (!wait_timeout) {
        is_main = (int (*)(void))dlsym(RTLD_DEFAULT, "pthread_main_np");
        run = (int (*)(const void *, double, unsigned char))dlsym(RTLD_DEFAULT, "CFRunLoopRunInMode");
        mode = (const void **)dlsym(RTLD_DEFAULT, "kCFRunLoopDefaultMode");
        wait_timeout = (int (*)(SDL_sem *, unsigned int))sdl("SDL_SemWaitTimeout");
    }
    if (!wait_timeout) return -1;
    if (!(is_main && is_main() && run && mode)) return wait_timeout(sem, ~0u);
    for (;;) {
        const int r = wait_timeout(sem, 2);
        if (r != 1 /* SDL_MUTEX_TIMEDOUT */) {
            while (bg_paused) run(*mode, 0.01, 1);   // (away: held here, the run loop turning, till the app is back)
            return r;
        }
        run(*mode, 0, 1);
    }
}
static void eagl_swap(SDL_Window *window, void (*swap)(SDL_Window *))
{
    static int (*wm)(SDL_Window *, struct fd_wm *);
    static void (*bindrb)(unsigned int, unsigned int);
    static void (*get_iv)(unsigned int, int *);
    if (!get_iv) {
        wm = (int (*)(SDL_Window *, struct fd_wm *))sdl("SDL_GetWindowWMInfo");
        void *(*gp)(const char *) = (void *(*)(const char *))sdl("SDL_GL_GetProcAddress");
        if (gp) { bindrb = (void (*)(unsigned int, unsigned int))gp("glBindRenderbuffer"); get_iv = (void (*)(unsigned int, int *))gp("glGetIntegerv"); }
    }
    struct fd_wm info;
    memset(&info, 0, sizeof info); info.v[0] = 2; info.v[1] = 32; info.v[2] = 10;   // (SDL_VERSION: 2.32.10)
    int was = 0;
    const int have = wm && bindrb && get_iv && wm(window, &info) && info.i.uikit.cb;
    if (have) { get_iv(0x8CA7 /* GL_RENDERBUFFER_BINDING */, &was); bindrb(0x8D41 /* GL_RENDERBUFFER */, info.i.uikit.cb); }
    swap(window);
    if (have && (unsigned int)was != info.i.uikit.cb) bindrb(0x8D41, (unsigned int)was);
}
void SDL_GL_SwapWindow(SDL_Window *window)
{
    if (choose() == 1) {
        if (bg_paused) {
            static int (*is_main)(void);
            if (!is_main) is_main = (int (*)(void))dlsym(RTLD_DEFAULT, "pthread_main_np");
            if (is_main && !is_main()) {
                static void (*finish)(void);
                if (!finish) finish = (void (*)(void))((void *(*)(const char *))sdl("SDL_GL_GetProcAddress"))("glFinish");
                if (finish) finish();
                bg_parked = 1;
                while (bg_paused) fd_sleep_ms(10);
                bg_parked = 0;
            }
        }
        static void (*f)(SDL_Window *);
        if (!f) f = (void (*)(SDL_Window *))sdl("SDL_GL_SwapWindow");
        take_glad_shader_source();
        if (f) eagl_swap(window, f);
        // (presented from the game's own thread, which has no run loop: Core Animation's changes there are committed by
        // hand, or the screen never shows the frame)
        static int (*is_main)(void);
        static void *flush_cls, *flush_sel, *send;
        if (!send) {
            is_main = (int (*)(void))dlsym(RTLD_DEFAULT, "pthread_main_np");
            void *(*get_class)(const char *) = (void *(*)(const char *))dlsym(RTLD_DEFAULT, "objc_getClass");
            void *(*sel)(const char *) = (void *(*)(const char *))dlsym(RTLD_DEFAULT, "sel_registerName");
            send = dlsym(RTLD_DEFAULT, "objc_msgSend");
            if (get_class && sel) { flush_cls = get_class("CATransaction"); flush_sel = sel("flush"); }
        }
        if (is_main && !is_main() && send && flush_cls) ((void (*)(void *, void *))send)(flush_cls, flush_sel);
        return;
    }
    // (QA diagnostics, FULLDEX_GLES_DEBUG or the first frames: what is presented)
    static unsigned long swaps;
    static void (*get_iv)(unsigned int, int *);
    static unsigned int (*fb_status)(unsigned int);
    static unsigned int (*gl_err)(void);
    static void (*clear_col)(float, float, float, float);
    static void (*clear)(unsigned int);
    static void (*bind_fb)(unsigned int, unsigned int);
    if (!get_iv) {
        get_iv = (void (*)(unsigned int, int *))egl_proc("glGetIntegerv");
        fb_status = (unsigned int (*)(unsigned int))egl_proc("glCheckFramebufferStatus");
        gl_err = (unsigned int (*)(void))egl_proc("glGetError");
        clear_col = (void (*)(float, float, float, float))egl_proc("glClearColor");
        clear = (void (*)(unsigned int))egl_proc("glClear");
        bind_fb = (void (*)(unsigned int, unsigned int))egl_proc("glBindFramebuffer");
    }
    swaps++;
#ifdef FD_ANGLE_QA
    if (swaps <= 3 || swaps % 600 == 0) {
        int fb = -1, vp[4] = { 0 }; int w = 0, h = 0;
        if (get_iv) { get_iv(0x8CA6 /* GL_FRAMEBUFFER_BINDING */, &fb); get_iv(0x0BA2 /* GL_VIEWPORT */, vp); }
        SDL_Metal_GetDrawableSize(window, &w, &h);
        char line[256];
        snprintf(line, sizeof line, "swap %lu: thread %p fb %d status 0x%x err 0x%x viewport %d,%d %dx%d drawable %dx%d egl 0x%x",
                 swaps, thread_id(), fb, fb_status ? fb_status(0x8D40) : 0, gl_err ? gl_err() : 0, vp[0], vp[1], vp[2], vp[3], w, h, egl_error());
        note(line, NULL);
    }
    if (swaps <= 1800 && bind_fb && clear_col && clear) {   // (QA builds only: magenta for the first 30 s)
        bind_fb(0x8D40, 0); clear_col(1.f, 0.f, 1.f, 1.f); clear(0x4000);
    }
#endif
    if (!egl_swap(dpy, surf) && swaps <= 3) note("eglSwapBuffers failed", NULL);
}

int SDL_GL_SetSwapInterval(int iv)
{
    if (choose() == 1) {
        static int (*f)(int);
        if (!f) f = (int (*)(int))sdl("SDL_GL_SetSwapInterval");
        return f ? f(iv) : -1;
    }
    interval = iv < 0 ? 1 : iv;
    if (dpy && current) egl_interval(dpy, interval);
    return 0;
}

int SDL_GL_GetSwapInterval(void)
{
    if (choose() == 1) {
        static int (*f)(void);
        if (!f) f = (int (*)(void))sdl("SDL_GL_GetSwapInterval");
        return f ? f() : 0;
    }
    return interval;
}

#ifdef FD_ANGLE_QA
static void size_log(const char *what, int w, int h)
{
    static int n; if (n++ < 12) { char line[96]; snprintf(line, sizeof line, "%s: %dx%d", what, w, h); note(line, NULL); }
}
#else
static void size_log(const char *what, int w, int h) { (void)what; (void)w; (void)h; }
#endif
// (libsim lays the game out by SDL_GetWindowSize, as on Android, where the window's size is its pixels. On an iPhone it is
// in points, a half or a third of the pixels drawn to: the game filled only a corner of the screen. In the game the
// window's size is its pixels, as on Android, and the mouse's places with it; the pause menu and buttons (Dear ImGui)
// then see a scale of 1, as on Android.)
static void real_window_size(SDL_Window *window, int *w, int *h)
{
    static void (*f)(SDL_Window *, int *, int *);
    if (!f) f = (void (*)(SDL_Window *, int *, int *))sdl("SDL_GetWindowSize");
    if (f) f(window, w, h);
}
static void window_pixels(SDL_Window *window, int *w, int *h)
{
    int pw = 0, ph = 0;
    SDL_GL_GetDrawableSize(window, &pw, &ph);
    if (pw > 0 && ph > 0) { if (w) *w = pw; if (h) *h = ph; }
    else real_window_size(window, w, h);
}
void SDL_GetWindowSize(SDL_Window *window, int *w, int *h)
{
    window_pixels(window, w, h);
    size_log("SDL_GetWindowSize", w ? *w : -1, h ? *h : -1);
}
void SDL_GetWindowSizeInPixels(SDL_Window *window, int *w, int *h)
{
    window_pixels(window, w, h);
    size_log("SDL_GetWindowSizeInPixels", w ? *w : -1, h ? *h : -1);
}
// pixels to the point for the window the game draws to
static double window_scale(SDL_Window *window)
{
    int w = 0, h = 0, pw = 0, ph = 0;
    real_window_size(window, &w, &h);
    SDL_GL_GetDrawableSize(window, &pw, &ph);
    return w > 0 && pw > 0 ? (double)pw / w : 1;
}
typedef union SDL_Event SDL_Event;
int SDL_PollEvent(SDL_Event *event)
{
    static int (*f)(SDL_Event *);
    if (!f) f = (int (*)(SDL_Event *))sdl("SDL_PollEvent");
    const int r = f ? f(event) : 0;
    if (r && event && gl_window) {
        unsigned char *e = (unsigned char *)event;
        const unsigned int type = *(unsigned int *)e;
#ifdef FD_TOUCH_LOG
        if ((type >= 0x401 && type <= 0x402) || (type >= 0x700 && type <= 0x701)) {
            char b[160];
            if (type < 0x700) snprintf(b, sizeof b, "type %x x %d y %d k %.2f", type, *(int *)(e + 20), *(int *)(e + 24), window_scale(gl_window));
            else snprintf(b, sizeof b, "type %x x %.3f y %.3f", type, *(float *)(e + 24), *(float *)(e + 28));
            note("touch", b);
        }
#endif
        if (type >= 0x400 && type <= 0x402) {   // (mouse motion, button down and up: x and y at 20 and 24, motion's xrel and yrel at 28 and 32)
            const double k = window_scale(gl_window);
            if (k != 1) {
                int *v = (int *)(e + 20);
                v[0] = (int)(v[0] * k); v[1] = (int)(v[1] * k);
                if (type == 0x400) { v[2] = (int)(v[2] * k); v[3] = (int)(v[3] * k); }
            }
        }
    }
    return r;
}
void SDL_GL_GetDrawableSize(SDL_Window *window, int *w, int *h)
{
    if (choose() == 1) {
        static void (*f)(SDL_Window *, int *, int *);
        if (!f) f = (void (*)(SDL_Window *, int *, int *))sdl("SDL_GL_GetDrawableSize");
        if (f) f(window, w, h);
        return;
    }
    SDL_Metal_GetDrawableSize(window, w, h);
}
