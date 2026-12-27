// Memory for the app as a title. The heap a title gets from the console is far too small for a large playlist, so this takes blocks of
// direct memory and hands them out with dlmalloc (Doug Lea, public domain).
#include <errno.h>
#include <pthread.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
int sceKernelAllocateMainDirectMemory(size_t, size_t, int, int64_t*);
int sceKernelMapDirectMemory(void**, size_t, int, int, int64_t, size_t);
int sceKernelReleaseDirectMemory(int64_t, size_t);
size_t sceKernelGetDirectMemorySize(void);
static struct { char* at; size_t n; int64_t phys; } block[512];
static pthread_mutex_t block_lock = PTHREAD_MUTEX_INITIALIZER;
size_t native_heap; int native_heap_kind = -1;
static void* take(size_t n) {
    static const int KIND[] = { 11, 12, 0 }; n = (n + 0xFFFF) & ~(size_t)0xFFFF; void* got = MAP_FAILED;          // cached memory
    pthread_mutex_lock(&block_lock); int s = 0; while (s < 512 && block[s].at) s++;
    if (s < 512) {
        for (int k = 0; k < 3 && got == MAP_FAILED; k++) {
            int64_t phys = 0; void* at = NULL; if (native_heap_kind >= 0 && KIND[k] != native_heap_kind) continue;
            if (sceKernelAllocateMainDirectMemory(n, 0x10000, KIND[k], &phys)) continue;
            if (sceKernelMapDirectMemory(&at, n, PROT_READ | PROT_WRITE, 0, phys, 0x10000)) { sceKernelReleaseDirectMemory(phys, n); continue; }
            block[s].at = at; block[s].n = n; block[s].phys = phys; native_heap_kind = KIND[k]; got = at; }
        if (got == MAP_FAILED) { got = mmap(NULL, n, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); if (got != MAP_FAILED) { block[s].at = got; block[s].n = n; block[s].phys = -1; } }
        if (got != MAP_FAILED) native_heap += n; }
    pthread_mutex_unlock(&block_lock); return got;
}
static int give(void* p, size_t n) {
    int r = -1; pthread_mutex_lock(&block_lock);
    for (int s = 0; s < 512; s++) if (block[s].at == p && block[s].n == n) { r = block[s].phys >= 0 ? sceKernelReleaseDirectMemory(block[s].phys, n) : munmap(p, n); if (!r) { block[s].at = NULL; native_heap -= n; } break; }
    pthread_mutex_unlock(&block_lock); return r;
}
#define HAVE_MORECORE 0
#define HAVE_MMAP 1
#define HAVE_MREMAP 0
#define MMAP_CLEARS 0
#define MMAP(n) take(n)
#define DIRECT_MMAP(n) take(n)
#define MUNMAP(p, n) give(p, n)
#define USE_LOCKS 1
#define DEFAULT_GRANULARITY ((size_t)16 << 20)
#define DEFAULT_MMAP_THRESHOLD ((size_t)96 << 20)
#define malloc_getpagesize ((size_t)65536)
#define NO_MALLINFO 1
#define NO_MALLOC_STATS 1
#define LACKS_TIME_H 1
#define MALLOC_ALIGNMENT ((size_t)32)      // what the compiler expects of `new` on this console
#define USE_DL_PREFIX 1
#include "third_party/dlmalloc.c"
void* malloc(size_t n) { return dlmalloc(n); }
void free(void* p) { dlfree(p); }
void* calloc(size_t a, size_t b) { return dlcalloc(a, b); }
void* realloc(void* p, size_t n) { return dlrealloc(p, n); }
int posix_memalign(void** p, size_t a, size_t n) { return dlposix_memalign(p, a, n); }
void* memalign(size_t a, size_t n) { return dlmemalign(a, n); }
void* aligned_alloc(size_t a, size_t n) { return dlmemalign(a, n); }
size_t malloc_usable_size(void* p) { return dlmalloc_usable_size(p); }
// These give memory that the caller frees: they have to use the same heap.
char* strdup(const char* s) { size_t n = strlen(s) + 1; char* p = malloc(n); return p ? memcpy(p, s, n) : NULL; }
char* strndup(const char* s, size_t m) { size_t n = strnlen(s, m); char* p = malloc(n + 1); if (p) { memcpy(p, s, n); p[n] = 0; } return p; }
int vasprintf(char** out, const char* f, va_list l) { va_list c; va_copy(c, l); int n = vsnprintf(NULL, 0, f, c); va_end(c); *out = n < 0 ? NULL : malloc((size_t)n + 1); return *out ? vsnprintf(*out, (size_t)n + 1, f, l) : -1; }
int asprintf(char** out, const char* f, ...) { va_list l; va_start(l, f); int n = vasprintf(out, f, l); va_end(l); return n; }
