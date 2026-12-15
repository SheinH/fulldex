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
extern int SDL_SetError(const char *fmt, ...);
extern char *SDL_GetBasePath(void);
extern void SDL_free(void *mem);

static int mode;   // 0 not chosen yet, 1 iOS's OpenGL ES (FullDex's SDL), 2 ANGLE
static void *(*egl_proc)(const char *);
static EGLDisplay (*egl_platform_display)(EGLenum, void *, const EGLint *);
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
static int interval = 1;
static int current;   // (the context is current)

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
    return f ? f(attr, value) : -1;   // (ANGLE's are fixed below: OpenGL ES 3.0, RGBA8, depth 24, stencil 8)
}

SDL_GLContext SDL_GL_CreateContext(SDL_Window *window)
{
    if (choose() == 1) {
        static SDL_GLContext (*f)(SDL_Window *);
        if (!f) f = (SDL_GLContext (*)(SDL_Window *))sdl("SDL_GL_CreateContext");
        return f ? f(window) : NULL;
    }
    if (!dpy) {
        const EGLint pa[] = { EGL_PLATFORM_ANGLE_TYPE_ANGLE, EGL_PLATFORM_ANGLE_TYPE_METAL_ANGLE, EGL_NONE };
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
        return f ? f(window, context) : -1;
    }
    (void)window;
    const int ok = context ? egl_make_current(dpy, surf, surf, (EGLContext)context) : egl_make_current(dpy, NULL, NULL, NULL);
    current = context && ok;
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

void *SDL_GL_GetProcAddress(const char *proc)
{
    if (choose() == 1) {
        static void *(*f)(const char *);
        if (!f) f = (void *(*)(const char *))sdl("SDL_GL_GetProcAddress");
        return f ? f(proc) : NULL;
    }
    return egl_proc(proc);
}

void SDL_GL_SwapWindow(SDL_Window *window)
{
    if (choose() == 1) {
        static void (*f)(SDL_Window *);
        if (!f) f = (void (*)(SDL_Window *))sdl("SDL_GL_SwapWindow");
        if (f) f(window);
        return;
    }
    egl_swap(dpy, surf);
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
