/*
 * fdx_ntr_state.c -- FullDex's save states for libntr's games (Platinum, HeartGold, SoulSilver), played natively
 * (an iPhone's game bundle; an Android's later). Part of the kit (libfdstate.a), linked into each game.
 *
 * A state is the game's memory as the DS has it and as the game's code keeps it: the DS's own (main RAM, VRAM,
 * OAM, palettes, the registers: libsim's sim_vars.c), the variables of the game's code and of the SDK's
 * libraries, and the game's own heap (below). It is taken where the game waits for the next frame (SIM_Render,
 * the game's thread parked; every other thread of the game's stopped while its memory is copied). What belongs to
 * the host (the renderer, the menu, the sound output, the threads) is not in it.
 *
 * The regions are the program's own, listed when it was linked: fdstate.ranges (data) and fdstate.text (the code
 * whose allocations are the game's), beside the game's bundle, written by the builder from the link map
 * (ntr_state_ranges.py). Addresses there are the map's; the bundle's slide is added here.
 *
 * The game's heap: the port's code allocates host memory of its own (malloc: the resources it unpacks to the
 * host's layout, its tables of them, the GX commands in flight) and the game's memory points at it. What the
 * game's code and the SDK's libraries allocate (the caller's address in fdstate.text) comes from a heap of this
 * file's, a region of the state: its bookkeeping is inside it. Everyone else's (libsim, SDL, the C library's) stays
 * the system's. malloc, calloc, realloc and free are defined here for the whole bundle (hidden: the bundle's own
 * calls reach them, nobody else's).
 *
 * The game's open files (libfs's pcFilePtr: a window of the ROM, or a file of its own) are kept by what they were
 * opened as and where they had got to; on LOAD each is opened again where it is gone and the memory's references
 * to the old one changed to the new.
 *
 * The host's objects the game's memory names (libos's threads' SDL threads; SDL's semaphores and mutexes behind
 * libos's message queues and mutexes; the ARM7's semaphores): in another run they are other objects. Words naming
 * them (found when the state is made) keep what they are now; libos's queues and mutexes (noted when made, by
 * address) get this run's, made if this run has none yet. In another run the bundle is elsewhere (ASLR): every word
 * naming the bundle's memory moves with it.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <pthread.h>
#if !defined(__APPLE__)
#error "fdx_ntr_state.c: an iPhone's (Apple's systems) for now"
#endif
#if defined(__APPLE__)
#include <dlfcn.h>
#include <malloc/malloc.h>
#include <mach/mach.h>
#include <mach-o/dyld.h>
#include <mach-o/loader.h>
#endif

/* SDL2 (FullDex for iPhone's own, in the app): the few functions used, declared here (the kit has its headers only
   where libntr's flags name them) */
typedef uint64_t Uint64;
typedef struct SDL_Thread SDL_Thread;
typedef struct SDL_semaphore SDL_sem;
typedef struct SDL_mutex SDL_mutex;
extern Uint64 SDL_GetPerformanceCounter(void);
extern Uint64 SDL_GetPerformanceFrequency(void);
extern void SDL_Delay(uint32_t ms);
extern SDL_sem *SDL_CreateSemaphore(uint32_t value);
extern SDL_mutex *SDL_CreateMutex(void);

#define HID __attribute__((visibility("hidden")))
#define EXP __attribute__((visibility("default"), used))

static int s_debug = -1;
static int dbg(void) { if (s_debug < 0) s_debug = getenv("FDX_STATE_DEBUG") != NULL; return s_debug; }
#define LOG(...) fprintf(stderr, "[fdx-state] " __VA_ARGS__)

/* ---- the system's allocator and files -------------------------------------------------------------------- */
#if defined(__APPLE__)
static void *sys_malloc(size_t n) { return malloc_zone_malloc(malloc_default_zone(), n); }
static void *sys_calloc(size_t a, size_t b) { return malloc_zone_calloc(malloc_default_zone(), a, b); }
static void sys_free(void *p)
{
    if (!p) return;
    malloc_zone_t *z = malloc_zone_from_ptr(p);
    if (z) malloc_zone_free(z, p);
    else LOG("free of %p that no allocator has\n", p);
}
static void *sys_realloc(void *p, size_t n)
{
    if (!p) return sys_malloc(n);
    malloc_zone_t *z = malloc_zone_from_ptr(p);
    return z ? malloc_zone_realloc(z, p, n) : NULL;
}
typedef FILE *(*FopenFn)(const char *, const char *);
typedef int (*FcloseFn)(FILE *);
static FILE *sys_fopen(const char *p, const char *m) { static FopenFn f; if (!f) f = (FopenFn)dlsym(RTLD_DEFAULT, "fopen"); return f(p, m); }
static int sys_fclose(FILE *x) { static FcloseFn f; if (!f) f = (FcloseFn)dlsym(RTLD_DEFAULT, "fclose"); return f(x); }
#endif

/* the host's allocations of the kit's own code (libfs's ROM index and windows: fs_file.c's FULLDEX_STATES) */
EXP void *fd_host_malloc(size_t n) { return sys_malloc(n); }
EXP void *fd_host_calloc(size_t a, size_t b) { return sys_calloc(a, b); }
EXP void *fd_host_realloc(void *p, size_t n) { return sys_realloc(p, n); }
EXP void fd_host_free(void *p) { sys_free(p); }
EXP char *fd_host_strdup(const char *s) { size_t n = strlen(s) + 1; char *d = (char *)sys_malloc(n); if (d) memcpy(d, s, n); return d; }

/* a small lock that allocates nothing */
typedef volatile int Spin;
static void spin_lock(Spin *l) { while (__atomic_test_and_set(l, __ATOMIC_ACQUIRE)) ; }
static void spin_unlock(Spin *l) { __atomic_clear(l, __ATOMIC_RELEASE); }
static Spin s_filesLock, s_syncLock, s_threadsLock;

/* words at any 4 bytes: the game's own heap (NNS's, in the DS's memory) aligns its blocks to 4, so a 64-bit
   pointer in a block of it can sit 4 past a multiple of 8 */
static inline uintptr_t rd(uintptr_t a) { uintptr_t v; memcpy(&v, (const void *)a, sizeof v); return v; }
static inline void wr(uintptr_t a, uintptr_t v) { memcpy((void *)a, &v, sizeof v); }

/* ---- the bundle ------------------------------------------------------------------------------------------- */
static uintptr_t s_slide, s_imgLo, s_imgHi;   /* the map's addresses + s_slide; the bundle's extent */
static char s_dir[1024];                      /* the bundle's folder (fdstate.ranges beside it) */
EXP int fdx_ntr_state_anchor;
static void image_find(void)
{
    if (s_imgHi) return;
#if defined(__APPLE__)
    Dl_info di;
    if (!dladdr(&fdx_ntr_state_anchor, &di)) return;
    const struct mach_header_64 *h = (const struct mach_header_64 *)di.dli_fbase;
    const struct load_command *lc = (const struct load_command *)(h + 1);
    uintptr_t lo = (uintptr_t)-1, hi = 0, text = 0;
    for (uint32_t i = 0; i < h->ncmds; i++, lc = (const struct load_command *)((const char *)lc + lc->cmdsize)) {
        if (lc->cmd != LC_SEGMENT_64) continue;
        const struct segment_command_64 *sg = (const struct segment_command_64 *)lc;
        if (!strcmp(sg->segname, "__PAGEZERO") || !strcmp(sg->segname, "__LINKEDIT")) continue;
        if (!strcmp(sg->segname, "__TEXT")) text = sg->vmaddr;
        if (sg->vmaddr < lo) lo = sg->vmaddr;
        if (sg->vmaddr + sg->vmsize > hi) hi = sg->vmaddr + sg->vmsize;
    }
    s_slide = (uintptr_t)h - text;
    s_imgLo = lo + s_slide; s_imgHi = hi + s_slide;
    snprintf(s_dir, sizeof s_dir, "%s", di.dli_fname);
    char *e = strrchr(s_dir, '/'); if (e) *e = 0; else s_dir[0] = 0;
#endif
}
static FILE *beside(const char *name, const char *mode)
{
    image_find();
    char p[1100]; snprintf(p, sizeof p, "%s%s%s", s_dir, s_dir[0] ? "/" : "", name);
    return sys_fopen(p, mode);
}

/* ---- the game's heap --------------------------------------------------------------------------------------- */
#define FD_ARENA ((size_t)256 << 20)
static unsigned char s_arena[FD_ARENA] __attribute__((aligned(64)));
enum { FD_BINS = 96, FD_SMALL = 1024 };
typedef struct { size_t top, used, peak; void *bins[FD_BINS]; } ArenaHead;
typedef struct { size_t cap, tag; } Block;
#define TAG_USED ((size_t)0xFD5A11C0u)
#define TAG_FREE ((size_t)0xFD5AF4EEu)
#define AH ((ArenaHead *)s_arena)
static Spin s_arenaLock;
static int in_arena(const void *p) { return (const unsigned char *)p >= s_arena && (const unsigned char *)p < s_arena + FD_ARENA; }
static int bin_of(size_t n, size_t *cap)
{
    if (n == 0) n = 1;
    if (n <= FD_SMALL) { *cap = (n + 15) & ~(size_t)15; return (int)(*cap / 16) - 1; }
    int k = 11; while (((size_t)1 << k) < n) k++;
    *cap = (size_t)1 << k;
    return 64 + (k - 11);
}
static void *arena_alloc(size_t n)
{
    size_t cap;
    const int b = bin_of(n, &cap);
    if (b >= FD_BINS) return NULL;
    spin_lock(&s_arenaLock);
    if (!AH->top) AH->top = (sizeof(ArenaHead) + 63) & ~(size_t)63;
    Block *k = (Block *)AH->bins[b];
    if (k) AH->bins[b] = *(void **)(k + 1);
    else if (AH->top + sizeof(Block) + cap <= FD_ARENA) { k = (Block *)(s_arena + AH->top); AH->top += sizeof(Block) + cap; k->cap = cap; }
    if (k) { k->tag = TAG_USED; AH->used += k->cap; if (AH->used > AH->peak) AH->peak = AH->used; }
    spin_unlock(&s_arenaLock);
    return k ? (void *)(k + 1) : NULL;
}
static void arena_free(void *p)
{
    Block *k = (Block *)p - 1;
    spin_lock(&s_arenaLock);
    if (k->tag == TAG_USED) {
        size_t cap; const int b = bin_of(k->cap, &cap);
        k->tag = TAG_FREE; AH->used -= k->cap;
        *(void **)p = AH->bins[b]; AH->bins[b] = k;
        spin_unlock(&s_arenaLock);
        return;
    }
    spin_unlock(&s_arenaLock);
    LOG("heap: free of %p that is not in use\n", p);
}

/* the game's code (fdstate.text): sorted spans */
typedef struct { uintptr_t lo, hi; } Span;
static Span *s_text;
static int s_textCount = -1;   /* -1: not read yet */
static Spin s_textLock;
static void text_load(void)
{
    spin_lock(&s_textLock);
    if (s_textCount < 0) {
        int n = 0, cap = 0;
        Span *t = NULL;
        FILE *f = beside("fdstate.text", "r");
        unsigned long long a, z;
        while (f && fscanf(f, "%llx %llx%*[^\n]", &a, &z) == 2) {
            if (n == cap) { cap = cap ? cap * 2 : 4096; t = (Span *)sys_realloc(t, cap * sizeof *t); }
            t[n].lo = (uintptr_t)a + s_slide; t[n].hi = (uintptr_t)(a + z) + s_slide; n++;
        }
        if (f) sys_fclose(f);
        s_text = t;
        __atomic_store_n(&s_textCount, n, __ATOMIC_RELEASE);
        if (!n) LOG("no fdstate.text: the game's allocations are the system's (no states)\n");
    }
    spin_unlock(&s_textLock);
}
static int games_code(uintptr_t at)
{
    int n = __atomic_load_n(&s_textCount, __ATOMIC_ACQUIRE);
    if (n < 0) { text_load(); n = s_textCount; }
    int lo = 0, hi = n - 1;
    while (lo <= hi) {
        const int m = (lo + hi) / 2;
        if (at < s_text[m].lo) hi = m - 1; else if (at >= s_text[m].hi) lo = m + 1; else return 1;
    }
    return 0;
}
static size_t block_size(void *p) { return ((Block *)p - 1)->cap; }

#if defined(__APPLE__)
HID void *malloc(size_t n)
{
    if (games_code((uintptr_t)__builtin_return_address(0))) { void *p = arena_alloc(n); if (p) return p; }
    return sys_malloc(n);
}
HID void *calloc(size_t a, size_t b)
{
    if (games_code((uintptr_t)__builtin_return_address(0))) { void *p = arena_alloc(a * b); if (p) { memset(p, 0, a * b); return p; } }
    return sys_calloc(a, b);
}
HID void *realloc(void *p, size_t n)
{
    if (p && in_arena(p)) {
        if (n <= block_size(p)) return p;
        void *q = arena_alloc(n);
        if (!q) q = sys_malloc(n);
        if (q) { memcpy(q, p, block_size(p)); arena_free(p); }
        return q;
    }
    if (!p && games_code((uintptr_t)__builtin_return_address(0))) { void *q = arena_alloc(n); if (q) return q; }
    return sys_realloc(p, n);
}
HID void free(void *p)
{
    if (!p) return;
    if (in_arena(p)) arena_free(p); else sys_free(p);
}
#endif

/* ---- the game's files ---------------------------------------------------------------------------------- */
enum { K_PLAIN = 1, K_ROM = 2 };
typedef struct {
    FILE *f;
    int kind;
    char path[512], mode[8];   /* K_PLAIN: the file; K_ROM: the ROM's file (libfs's FD_RomOpen) */
    unsigned gen;
} FdFile;
#define FD_FILES 512
static FdFile s_files[FD_FILES];
static unsigned s_gen;
static FdFile *file_slot(FILE *f, int add)
{
    for (int i = 0; i < FD_FILES; i++) if (s_files[i].f == f) return &s_files[i];
    if (!add) return NULL;
    for (int i = 0; i < FD_FILES; i++) if (!s_files[i].f) return &s_files[i];
    return NULL;
}
static FILE *noted(FILE *f, int kind, const char *p, const char *m)
{
    if (!f) return f;
    spin_lock(&s_filesLock);
    FdFile *s = file_slot(f, 1);
    if (s) {
        memset(s, 0, sizeof *s);
        s->f = f; s->kind = kind; s->gen = ++s_gen;
        snprintf(s->path, sizeof s->path, "%s", p);
        snprintf(s->mode, sizeof s->mode, "%s", m);
    }
    spin_unlock(&s_filesLock);
    return f;
}
#if defined(__APPLE__)
HID FILE *fopen(const char *p, const char *m) { return noted(sys_fopen(p, m), K_PLAIN, p, m); }
HID int fclose(FILE *f)
{
    spin_lock(&s_filesLock);
    FdFile *s = file_slot(f, 0);
    const unsigned gen = s ? s->gen : 0;
    spin_unlock(&s_filesLock);
    const int r = sys_fclose(f);
    spin_lock(&s_filesLock);
    s = file_slot(f, 0);
    if (s && s->gen == gen) memset(s, 0, sizeof *s);
    spin_unlock(&s_filesLock);
    return r;
}
#endif
/* libfs (fs_file.c, FULLDEX_STATES): a window of the ROM opened, and opened again */
EXP void FD_StateNoteRom(FILE *f, const char *path) { noted(f, K_ROM, path, "rb"); }
extern FILE *FD_RomOpenAgain(const char *path);

/* ---- the game's threads: stopped while its memory is copied ------------------------------------------------
 * The program's SDL threads (libos's, the ARM7's, the renderer's: SDL_CreateThread, here for the whole bundle)
 * note themselves. The game's own thread (the program's main one) is parked at the frame's end meanwhile. */
static pthread_t s_threads[256];
static int s_threadCount;
typedef struct { int (*fn)(void *); void *data; } Tramp;
static int tramp(void *a)
{
    const Tramp t = *(Tramp *)a; sys_free(a);
    spin_lock(&s_threadsLock); if (s_threadCount < 256) s_threads[s_threadCount++] = pthread_self(); spin_unlock(&s_threadsLock);
    const int r = t.fn(t.data);
    spin_lock(&s_threadsLock);
    for (int i = 0; i < s_threadCount; i++) if (pthread_equal(s_threads[i], pthread_self())) { s_threads[i] = s_threads[--s_threadCount]; break; }
    spin_unlock(&s_threadsLock);
    return r;
}
#if defined(__APPLE__)
typedef SDL_Thread *(*CreateFn)(int (*)(void *), const char *, void *);
HID SDL_Thread *SDL_CreateThread(int (*fn)(void *), const char *name, void *data)
{
    static CreateFn real;
    if (!real) real = (CreateFn)dlsym(RTLD_DEFAULT, "SDL_CreateThread");
    Tramp *t = (Tramp *)sys_malloc(sizeof *t);
    t->fn = fn; t->data = data;
    return real(tramp, name, t);
}
static int others_stop(thread_act_t *stopped, int max)
{
    int n = 0;
    spin_lock(&s_threadsLock);
    for (int i = 0; i < s_threadCount && n < max; i++) {
        if (pthread_equal(s_threads[i], pthread_self())) continue;
        const thread_act_t t = pthread_mach_thread_np(s_threads[i]);
        if (t && thread_suspend(t) == KERN_SUCCESS) {
            /* (stopped where it is: its registers saved, as a debugger's) */
            mach_msg_type_number_t c = ARM_THREAD_STATE64_COUNT; arm_thread_state64_t st;
            thread_get_state(t, ARM_THREAD_STATE64, (thread_state_t)&st, &c);
            stopped[n++] = t;
        }
    }
    spin_unlock(&s_threadsLock);
    return n;
}
static void others_go(const thread_act_t *stopped, int n) { for (int i = 0; i < n; i++) thread_resume(stopped[i]); }
#endif

/* ---- libos's message queues and mutexes: their SDL objects -------------------------------------------------
 * OSMessageQueue's semaphore after 2 thread queues, msgArray and 3 s32 (56); OSMutex's sdlMutex after its thread
 * queue, thread, count and links (48). Noted by os_message.c / os_mutex.c (FULLDEX_STATES) when made. */
#define MQ_SEM 56
#define MX_SDL 48
typedef struct { uintptr_t at; void *obj; } SyncObj;
static SyncObj s_queues[1024], s_mutexes[1024];
static int s_queueCount, s_mutexCount;
static void sync_note(SyncObj *t, int *n, uintptr_t at, void *obj)
{
    spin_lock(&s_syncLock);
    int i = 0;
    while (i < *n && t[i].at != at) i++;
    if (i == *n && *n < 1024) (*n)++;
    if (i < 1024) { t[i].at = at; t[i].obj = obj; }
    spin_unlock(&s_syncLock);
}
static void *sync_find(SyncObj *t, int n, uintptr_t at)
{
    void *o = NULL;
    spin_lock(&s_syncLock);
    for (int i = 0; i < n; i++) if (t[i].at == at) { o = t[i].obj; break; }
    spin_unlock(&s_syncLock);
    return o;
}
EXP void FD_StateNoteQueue(void *mq) { sync_note(s_queues, &s_queueCount, (uintptr_t)mq, (void *)rd((uintptr_t)mq + MQ_SEM)); }
EXP void FD_StateNoteMutex(void *m) { sync_note(s_mutexes, &s_mutexCount, (uintptr_t)m, (void *)rd((uintptr_t)m + MX_SDL)); }

/* ---- the regions ------------------------------------------------------------------------------------------ */
typedef struct { uintptr_t at; size_t size; } Region;
static Region *s_regions;
static int s_regionCount;
static size_t s_total;
static uint64_t s_buildId;
static int regions_load(void)
{
    if (s_regions) return s_regionCount > 0;
    image_find();
    FILE *f = beside("fdstate.ranges", "r");
    int cap = 256;
    s_regions = (Region *)sys_calloc(cap, sizeof(Region));
    if (!f) { LOG("no fdstate.ranges beside the game: no states\n"); return 0; }
    uint64_t h = 1469598103934665603ull;
    unsigned long long a, n;
    while (fscanf(f, "%llx %llx%*[^\n]", &a, &n) == 2) {
        if (s_regionCount == cap) { cap *= 2; s_regions = (Region *)sys_realloc(s_regions, cap * sizeof(Region)); }
        s_regions[s_regionCount].at = (uintptr_t)a + s_slide;
        s_regions[s_regionCount].size = (size_t)n;
        s_total += (size_t)n;
        s_regionCount++;
        const uint64_t v[2] = { a, n };
        for (int i = 0; i < 16; i++) { h ^= ((const unsigned char *)v)[i]; h *= 1099511628211ull; }
    }
    sys_fclose(f);
    s_buildId = h ^ FD_ARENA;
    LOG("%d regions, %zu KiB\n", s_regionCount, s_total >> 10);
    return s_regionCount > 0;
}
static int regions_hold(uintptr_t v)
{
    for (int r = 0; r < s_regionCount; r++)
        for (uintptr_t p = (s_regions[r].at + 3) & ~(uintptr_t)3; p + 8 <= s_regions[r].at + s_regions[r].size; p += 4) if (rd(p) == v) return 1;
    for (uintptr_t p = (uintptr_t)s_arena; p + 8 <= (uintptr_t)s_arena + AH->top; p += 4) if (rd(p) == v) return 1;
    return 0;
}
static int regions_swap(uintptr_t from, uintptr_t to)
{
    int n = 0;
    for (int r = 0; r < s_regionCount; r++)
        for (uintptr_t p = (s_regions[r].at + 3) & ~(uintptr_t)3; p + 8 <= s_regions[r].at + s_regions[r].size; p += 4) if (rd(p) == from) { wr(p, to); n++; }
    for (uintptr_t p = (uintptr_t)s_arena; p + 8 <= (uintptr_t)s_arena + AH->top; p += 4) if (rd(p) == from) { wr(p, to); n++; }
    return n;
}

/* the host's memory: mapped, and not the bundle's */
static int is_host(uintptr_t v)
{
    if (v < 0x100000000ull || v >= 0x8000000000ull || (v & 7) || (v >= s_imgLo && v < s_imgHi)) return 0;
#if defined(__APPLE__)
    if (malloc_zone_from_ptr((void *)v)) return 1;
    vm_address_t a = v; vm_size_t sz = 0; vm_region_basic_info_data_64_t info; mach_msg_type_number_t c = VM_REGION_BASIC_INFO_COUNT_64; mach_port_t obj;
    if (vm_region_64(mach_task_self(), &a, &sz, VM_REGION_BASIC_INFO_64, (vm_region_info_t)&info, &c, &obj) != KERN_SUCCESS) return 0;
    return a <= v && v < a + sz;
#else
    return 0;
#endif
}

/* ---- a state ------------------------------------------------------------------------------------------------ */
typedef struct { FdFile file; long pos; } KeptFile;
typedef struct {
    unsigned char *mem;                          /* the regions, one after another */
    unsigned char *heap; size_t heapSize, heapCap;
    uint32_t *host; int hostCount, hostCap;      /* offsets (regions, then the heap after s_total) of host words */
    uintptr_t queues[1024], mutexes[1024]; int queueCount, mutexCount;
    KeptFile files[FD_FILES]; int fileCount;
    uint64_t session;
    uintptr_t imgLo, imgHi, arena;               /* where the bundle was */
    int ok;
} State;
static uint64_t s_session;
static uint64_t session(void)
{
    if (!s_session) s_session = ((uint64_t)SDL_GetPerformanceCounter() << 16) ^ (uint64_t)(uintptr_t)&s_session ^ 0x9E3779B97F4A7C15ull;
    return s_session;
}
static int is_kept_file(const State *st, uintptr_t v)
{
    for (int i = 0; i < st->fileCount; i++) if ((uintptr_t)st->files[i].file.f == v) return 1;
    return 0;
}
static void host_note(State *st, uint32_t off)
{
    if (st->hostCount == st->hostCap) { st->hostCap = st->hostCap ? st->hostCap * 2 : 256; st->host = (uint32_t *)sys_realloc(st->host, st->hostCap * sizeof *st->host); }
    st->host[st->hostCount++] = off;
}
static uintptr_t addr_of(uint32_t off)   /* a state's offset, in this run's memory */
{
    if (off >= s_total) return (uintptr_t)s_arena + (off - s_total);
    size_t at = 0;
    for (int r = 0; r < s_regionCount; r++) {
        if (off < at + s_regions[r].size) return s_regions[r].at + (off - at);
        at += s_regions[r].size;
    }
    return 0;
}
static unsigned char *in_state(const State *st, uintptr_t a)   /* this run's address, in a state's buffers */
{
    if (a >= (uintptr_t)s_arena && a + 8 <= (uintptr_t)s_arena + st->heapSize) return st->heap + (a - (uintptr_t)s_arena);
    size_t at = 0;
    for (int r = 0; r < s_regionCount; r++) {
        if (a >= s_regions[r].at && a + 8 <= s_regions[r].at + s_regions[r].size) return st->mem + at + (a - s_regions[r].at);
        at += s_regions[r].size;
    }
    return NULL;
}
static unsigned char *off_in_state(const State *st, uint32_t off) { return off < s_total ? st->mem + off : st->heap + (off - s_total); }

/* the game's own thread at the frame's end (sim_main.cpp's SIM_Render, FULLDEX_STATES), so a state can be taken
   from the menu (the renderer's thread) */
EXP volatile int g_fdGameParked;
static int game_parked(void)
{
    for (int i = 0; i < 2000; i++) { if (g_fdGameParked) return 1; SDL_Delay(1); }
    LOG("the game did not reach the frame's end\n");
    return 0;
}

static int state_save(State *st)
{
    if (!regions_load()) return -1;
    const Uint64 t0 = SDL_GetPerformanceCounter();
    if (!st->mem) st->mem = (unsigned char *)sys_malloc(s_total);
    if (st->heapCap < AH->top + (1 << 20)) { sys_free(st->heap); st->heapCap = AH->top + (16 << 20); st->heap = (unsigned char *)sys_malloc(st->heapCap); }
    if (!st->mem || !st->heap) return -1;
    st->fileCount = 0;
    spin_lock(&s_filesLock);
    FdFile files[FD_FILES]; memcpy(files, s_files, sizeof files);
    spin_unlock(&s_filesLock);
    for (int i = 0; i < FD_FILES; i++) {
        if (!files[i].f || !regions_hold((uintptr_t)files[i].f)) continue;   /* (the game's: its memory names it) */
        KeptFile *k = &st->files[st->fileCount++];
        k->file = files[i];
        k->pos = ftell(files[i].f);
    }
    spin_lock(&s_syncLock);
    st->queueCount = s_queueCount; st->mutexCount = s_mutexCount;
    for (int i = 0; i < s_queueCount; i++) st->queues[i] = s_queues[i].at;
    for (int i = 0; i < s_mutexCount; i++) st->mutexes[i] = s_mutexes[i].at;
    spin_unlock(&s_syncLock);
    /* the copy: nobody allocates from the game's heap meanwhile, nobody else runs */
    thread_act_t stopped[256];
    spin_lock(&s_arenaLock);
    const int n = others_stop(stopped, 256);
    size_t at = 0;
    for (int r = 0; r < s_regionCount; r++) { memcpy(st->mem + at, (void *)s_regions[r].at, s_regions[r].size); at += s_regions[r].size; }
    st->heapSize = AH->top <= st->heapCap ? AH->top : st->heapCap;
    memcpy(st->heap, s_arena, st->heapSize);
    others_go(stopped, n);
    spin_unlock(&s_arenaLock);
    st->hostCount = 0;
    for (size_t o = 0; o + 8 <= s_total; o += 4) {
        const uintptr_t v = rd((uintptr_t)st->mem + o);
        if (is_host(v) && !is_kept_file(st, v)) host_note(st, (uint32_t)o);
    }
    for (size_t o = 0; o + 8 <= st->heapSize; o += 4) {
        const uintptr_t v = rd((uintptr_t)st->heap + o);
        if (is_host(v) && !is_kept_file(st, v)) host_note(st, (uint32_t)(s_total + o));
    }
    st->session = session();
    st->imgLo = s_imgLo; st->imgHi = s_imgHi; st->arena = (uintptr_t)s_arena;
    st->ok = 1;
    LOG("saved: %zu KiB + heap %zu KiB, %d files, %d host words, %d queues, %d mutexes, %d threads stopped, %.1f ms\n",
        s_total >> 10, st->heapSize >> 10, st->fileCount, st->hostCount, st->queueCount, st->mutexCount, n,
        (double)(SDL_GetPerformanceCounter() - t0) * 1000.0 / SDL_GetPerformanceFrequency());
    return 0;
}

static FILE *reopen(const KeptFile *k)
{
    if (k->file.kind == K_PLAIN) return fopen(k->file.path, k->file.mode);
    if (k->file.kind == K_ROM) return FD_RomOpenAgain(k->file.path);
    return NULL;
}

/* another run's state: the bundle (and so its heap) elsewhere. Every word naming where it was names where it is. */
static int relocate(State *st)
{
    const intptr_t d = (intptr_t)(s_imgLo - st->imgLo);
    if (!d) return 0;
    int moved = 0;
    unsigned char *bufs[2] = { st->mem, st->heap };
    const size_t sizes[2] = { s_total, st->heapSize };
    for (int b = 0; b < 2; b++)
        for (size_t o = 0; o + 8 <= sizes[b]; ) {
            const uintptr_t v = rd((uintptr_t)bufs[b] + o);
            if (v >= st->imgLo && v < st->imgHi) { wr((uintptr_t)bufs[b] + o, v + d); moved++; o += 8; } else o += 4;
        }
    for (int i = 0; i < st->queueCount; i++) st->queues[i] += d;
    for (int i = 0; i < st->mutexCount; i++) st->mutexes[i] += d;
    st->imgLo += d; st->imgHi += d; st->arena += d;
    return moved;
}

static int state_load(State *st)
{
    if (!st->ok || !regions_load()) return -1;
    const Uint64 t0 = SDL_GetPerformanceCounter();
    FILE *now[FD_FILES];
    int nowCount = 0;
    spin_lock(&s_filesLock);
    FdFile files[FD_FILES]; memcpy(files, s_files, sizeof files);
    spin_unlock(&s_filesLock);
    for (int i = 0; i < FD_FILES; i++) if (files[i].f && regions_hold((uintptr_t)files[i].f)) now[nowCount++] = files[i].f;
    const int sameRun = st->session == session();
    const int moved = sameRun ? 0 : relocate(st);
    /* the state made right for this run in its own buffers first (other threads read the memory until the copy) */
    for (int i = 0; i < st->hostCount; i++) {
        if (st->host[i] >= s_total) continue;   /* (the heap's blocks of then: in another run nobody's) */
        const uintptr_t cur = rd(addr_of(st->host[i]));
        unsigned char *b = off_in_state(st, st->host[i]);
        if (dbg()) LOG("host word %#x: was %lx, now %lx\n", st->host[i], (unsigned long)rd((uintptr_t)b), (unsigned long)cur);
        if (sameRun || is_host(cur)) wr((uintptr_t)b, cur);   /* (else data that looked like one: kept) */
    }
    int made = 0;
    for (int i = 0; i < st->queueCount; i++) {
        void *o = sync_find(s_queues, s_queueCount, st->queues[i]);
        if (!o) { o = SDL_CreateSemaphore(0); sync_note(s_queues, &s_queueCount, st->queues[i], o); made++; }
        unsigned char *b = in_state(st, st->queues[i] + MQ_SEM);
        if (b) wr((uintptr_t)b, (uintptr_t)o);
    }
    for (int i = 0; i < st->mutexCount; i++) {
        void *o = sync_find(s_mutexes, s_mutexCount, st->mutexes[i]);
        if (!o) { o = SDL_CreateMutex(); sync_note(s_mutexes, &s_mutexCount, st->mutexes[i], o); made++; }
        unsigned char *b = in_state(st, st->mutexes[i] + MX_SDL);
        if (b) wr((uintptr_t)b, (uintptr_t)o);
    }
    thread_act_t stopped[256];
    spin_lock(&s_arenaLock);
    const int n = others_stop(stopped, 256);
    size_t at = 0;
    for (int r = 0; r < s_regionCount; r++) { memcpy((void *)s_regions[r].at, st->mem + at, s_regions[r].size); at += s_regions[r].size; }
    memcpy(s_arena, st->heap, st->heapSize);
    others_go(stopped, n);
    spin_unlock(&s_arenaLock);
    int kept = 0, opened = 0, lost = 0, closed = 0;
    for (int i = 0; i < st->fileCount; i++) {
        const KeptFile *k = &st->files[i];
        FILE *f = k->file.f;
        spin_lock(&s_filesLock);
        FdFile *s = file_slot(f, 0);
        const int same = sameRun && s && s->kind == k->file.kind && !strcmp(s->path, k->file.path);
        spin_unlock(&s_filesLock);
        if (same) {
            fseek(f, k->pos, SEEK_SET);
            kept++;
            for (int j = 0; j < nowCount; j++) if (now[j] == f) now[j] = NULL;
            continue;
        }
        FILE *g = reopen(k);
        if (!g) { lost++; continue; }
        fseek(g, k->pos, SEEK_SET);
        regions_swap((uintptr_t)f, (uintptr_t)g);
        opened++;
    }
    for (int j = 0; j < nowCount; j++)
        if (now[j] && !regions_hold((uintptr_t)now[j])) {
            spin_lock(&s_filesLock);
            const int known = file_slot(now[j], 0) != NULL;
            spin_unlock(&s_filesLock);
            if (known) { fclose(now[j]); closed++; }
        }
    LOG("loaded (%s run, %d words moved): files %d kept, %d opened again, %d lost, %d closed; %d queues/mutexes made; %.1f ms\n",
        sameRun ? "same" : "another", moved, kept, opened, lost, closed, made,
        (double)(SDL_GetPerformanceCounter() - t0) * 1000.0 / SDL_GetPerformanceFrequency());
    return lost ? -1 : 0;
}

/* ---- a state as bytes: what FullDex's menu keeps (slots, the auto state) -------------------------------------
 * "FDXNTR03", then the head, then the state's parts; the memory's runs of zeros left out (most of it). */
typedef struct {
    char magic[8];
    uint64_t build, session, total, heapSize, imgLo, imgHi, arena;
    uint32_t hostCount, fileCount, queueCount, mutexCount;
} StateHead;
typedef struct { unsigned char *p; size_t n, cap; int bad; } Out;
static void put(Out *o, const void *d, size_t n)
{
    if (o->bad) return;
    if (o->n + n > o->cap) {
        size_t c = o->cap ? o->cap : (8 << 20); while (c < o->n + n) c *= 2;
        unsigned char *q = (unsigned char *)sys_realloc(o->p, c);
        if (!q) { o->bad = 1; return; }
        o->p = q; o->cap = c;
    }
    memcpy(o->p + o->n, d, n); o->n += n;
}
/* runs: u32 zeros, u32 bytes, the bytes */
static void put_packed(Out *o, const unsigned char *d, size_t n)
{
    size_t i = 0;
    while (i < n) {
        size_t z = i; while (z < n && !d[z]) z++;
        size_t e = z, run = 0;
        while (e < n) { if (d[e]) run = 0; else if (++run == 32) { e -= 31; break; } e++; }
        if (e > n) e = n;
        const uint32_t h[2] = { (uint32_t)(z - i), (uint32_t)(e - z) };
        put(o, h, sizeof h); put(o, d + z, e - z);
        i = e;
    }
}
static int get_packed(const unsigned char **q, const unsigned char *end, unsigned char *d, size_t n)
{
    size_t i = 0;
    while (i < n) {
        uint32_t h[2];
        if (*q + sizeof h > end) return -1;
        memcpy(h, *q, sizeof h); *q += sizeof h;
        if (i + h[0] + h[1] > n || *q + h[1] > end) return -1;
        memset(d + i, 0, h[0]); i += h[0];
        memcpy(d + i, *q, h[1]); *q += h[1]; i += h[1];
    }
    return 0;
}
static int state_bytes(const State *st, unsigned char **p, size_t *n)
{
    Out o = { 0 };
    StateHead h = { "FDXNTR03", s_buildId, st->session, s_total, st->heapSize, st->imgLo, st->imgHi, st->arena,
                    (uint32_t)st->hostCount, (uint32_t)st->fileCount, (uint32_t)st->queueCount, (uint32_t)st->mutexCount };
    put(&o, &h, sizeof h);
    put_packed(&o, st->mem, s_total);
    put_packed(&o, st->heap, st->heapSize);
    put(&o, st->host, st->hostCount * sizeof *st->host);
    put(&o, st->files, st->fileCount * sizeof *st->files);
    put(&o, st->queues, st->queueCount * sizeof *st->queues);
    put(&o, st->mutexes, st->mutexCount * sizeof *st->mutexes);
    if (o.bad) { sys_free(o.p); return -1; }
    *p = o.p; *n = o.n;
    return 0;
}
static int state_from_bytes(State *st, const unsigned char *p, size_t n)
{
    if (!regions_load()) return -1;
    const unsigned char *q = p, *end = p + n;
    StateHead h;
    if (n < sizeof h) return -1;
    memcpy(&h, q, sizeof h); q += sizeof h;
    if (memcmp(h.magic, "FDXNTR03", 8)) { LOG("not a state of a libntr game\n"); return -1; }
    if (h.build != s_buildId || h.total != s_total || h.heapSize > FD_ARENA || h.fileCount > FD_FILES || h.queueCount > 1024 || h.mutexCount > 1024) {
        LOG("a state of another build of the game: not loaded\n"); return -1;
    }
    if (!st->mem) st->mem = (unsigned char *)sys_malloc(s_total);
    if (st->heapCap < h.heapSize) { sys_free(st->heap); st->heapCap = h.heapSize + (16 << 20); st->heap = (unsigned char *)sys_malloc(st->heapCap); }
    if ((int)h.hostCount > st->hostCap) { st->hostCap = (int)h.hostCount; st->host = (uint32_t *)sys_realloc(st->host, st->hostCap * sizeof *st->host); }
    if (!st->mem || !st->heap || (h.hostCount && !st->host)) return -1;
    if (get_packed(&q, end, st->mem, s_total) || get_packed(&q, end, st->heap, h.heapSize)) return -1;
    const size_t rest = h.hostCount * sizeof *st->host + h.fileCount * sizeof *st->files + (h.queueCount + h.mutexCount) * sizeof(uintptr_t);
    if ((size_t)(end - q) < rest) return -1;
    memcpy(st->host, q, h.hostCount * sizeof *st->host); q += h.hostCount * sizeof *st->host;
    memcpy(st->files, q, h.fileCount * sizeof *st->files); q += h.fileCount * sizeof *st->files;
    memcpy(st->queues, q, h.queueCount * sizeof(uintptr_t)); q += h.queueCount * sizeof(uintptr_t);
    memcpy(st->mutexes, q, h.mutexCount * sizeof(uintptr_t));
    st->heapSize = h.heapSize; st->hostCount = (int)h.hostCount; st->fileCount = (int)h.fileCount;
    st->queueCount = (int)h.queueCount; st->mutexCount = (int)h.mutexCount; st->session = h.session;
    st->imgLo = h.imgLo; st->imgHi = h.imgHi; st->arena = h.arena; st->ok = 1;
    return 0;
}

/* ---- for FullDex's menu (the app's: fdx_native.cpp's Capture and put, through FdxMenuPlatform) ------------- */
static State s_state;
static Spin s_stateLock;
/* the game now, as bytes (the caller frees them with free(): the system's) */
EXP int fdx_ntr_state_copy(unsigned char **p, size_t *n)
{
    if (!game_parked()) return -1;
    spin_lock(&s_stateLock);
    int r = state_save(&s_state);
    if (!r) r = state_bytes(&s_state, p, n);
    spin_unlock(&s_stateLock);
    if (!r) LOG("as bytes: %zu KiB\n", *n >> 10);
    return r;
}
EXP int fdx_ntr_state_put(const unsigned char *p, size_t n)
{
    if (!game_parked()) return -1;
    spin_lock(&s_stateLock);
    int r = state_from_bytes(&s_state, p, n);
    if (!r) r = state_load(&s_state);
    spin_unlock(&s_stateLock);
    return r;
}

/* ---- the frame's end, on the game's thread (sim_main.cpp's SIM_Render): the test hooks ----------------------
 * FDX_STATE_TEST="save:N,load:M,savefile:N,loadfile:M" (frames; files: FDX_STATE_FILE) */
static unsigned s_frame;
EXP void FD_StateFrame(void)
{
    static int at[64], what[64], n = -1;
    s_frame++;
    if (n < 0) {
        n = 0;
        const char *t = getenv("FDX_STATE_TEST");
        while (t && *t && n < 64) {
            if (!strncmp(t, "save:", 5)) { what[n] = 1; at[n++] = atoi(t + 5); }
            else if (!strncmp(t, "load:", 5)) { what[n] = 2; at[n++] = atoi(t + 5); }
            else if (!strncmp(t, "savefile:", 9)) { what[n] = 3; at[n++] = atoi(t + 9); }
            else if (!strncmp(t, "loadfile:", 9)) { what[n] = 4; at[n++] = atoi(t + 9); }
            t = strchr(t, ','); if (t) t++;
        }
    }
    for (int i = 0; i < n; i++) {
        if ((int)s_frame != at[i]) continue;
        const char *sf = getenv("FDX_STATE_FILE") ? getenv("FDX_STATE_FILE") : "fdstate-test.bin";
        spin_lock(&s_stateLock);
        if (what[i] == 1) state_save(&s_state);
        else if (what[i] == 2) state_load(&s_state);
        else if (what[i] == 3) {
            unsigned char *p; size_t len;
            if (!state_save(&s_state) && !state_bytes(&s_state, &p, &len)) {
                FILE *f = sys_fopen(sf, "wb");
                if (f) { fwrite(p, 1, len, f); sys_fclose(f); LOG("wrote %s (%zu KiB)\n", sf, len >> 10); }
                sys_free(p);
            }
        } else {
            FILE *f = sys_fopen(sf, "rb");
            if (f) {
                fseek(f, 0, SEEK_END); const long len = ftell(f); fseek(f, 0, SEEK_SET);
                unsigned char *p = (unsigned char *)sys_malloc((size_t)len);
                if (p && fread(p, 1, (size_t)len, f) == (size_t)len && !state_from_bytes(&s_state, p, (size_t)len)) state_load(&s_state);
                else LOG("could not load %s\n", sf);
                sys_free(p); sys_fclose(f);
            } else LOG("no %s\n", sf);
        }
        spin_unlock(&s_stateLock);
    }
}
