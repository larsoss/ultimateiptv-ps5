// The app as a title of its own: what the start-up code of a payload brings along and a title does not have.
#include <pthread.h>
#include <errno.h>
#include <stddef.h>
void* dlopen(const char* f, int m) { (void)f; (void)m; return NULL; }
void* dlsym(void* h, const char* n) { (void)h; (void)n; return NULL; }
int dlclose(void* h) { (void)h; return 0; }
char* dlerror(void) { return (char*)"not available"; }
int dladdr(const void* a, void* i) { (void)a; (void)i; return 0; }
int kernel_mprotect(int pid, unsigned long a, unsigned long n, int p) { (void)pid; (void)a; (void)n; (void)p; errno = EPERM; return -1; }

// Modules the console does not load for a title: without these the first call goes to address 0. No USB keyboard, no text box of the console
// (the app has a keyboard of its own on the screen).
int sceKeyboardInit(void) { return 0; }
int sceKeyboardOpen(int u, int t, int i, const void* p) { (void)u; (void)t; (void)i; (void)p; return -1; }
int sceKeyboardClose(int h) { (void)h; return 0; }
int sceKeyboardReadState(int h, void* d) { (void)h; (void)d; return -1; }
int sceImeDialogInit(const void* p, void* e) { (void)p; (void)e; return -1; }
int sceImeDialogGetStatus(void) { return 0; }
int sceImeDialogGetResult(void* r) { (void)r; return -1; }
int sceImeDialogTerm(void) { return 0; }

// A crash writes where it happened, as distances from the start of the program: crash.txt next to the settings.
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/ucontext.h>
#include <unistd.h>
#include <ucontext.h>
extern char __image_base[];
extern char __eh_frame_hdr_start[];
int sceKernelSendNotificationRequest(int, const void*, size_t, int);
static void tell(const char* s) {                                             // a message on the screen of the console
    static struct { char head[45]; char text[3075]; } m; memset(&m, 0, sizeof m); strncpy(m.text, s, sizeof m.text - 1); sceKernelSendNotificationRequest(0, &m, sizeof m, 0);
}
static void note(const char* s, size_t n) {
    static const char* AT[] = { "/data/ultimateiptv/crash.txt", "/download0/crash.txt" };
    for (int i = 0; i < 2; i++) { int f = open(AT[i], O_WRONLY | O_CREAT | O_APPEND, 0666); if (f >= 0) { write(f, s, n); close(f); return; } }
}
int sceSystemServiceLoadExec(const char*, const char**);
static void leave(void) { sceSystemServiceLoadExec("exit", NULL); for (;;) sleep(1); }
static void on_crash(int sig, siginfo_t* info, void* c) {
    unsigned long base = (unsigned long)__image_base, end = (unsigned long)__eh_frame_hdr_start, ip = 0, *sp = NULL, *w = (unsigned long*)c; char b[1500];
    for (int i = 0; i < 24 && !sp; i++) if (w[i + 21] == 0x43 && (w[i + 24] == 0x3b || w[i + 24] == 0x3f || w[i + 24] == 0x4b)) { ip = w[i + 20]; sp = (unsigned long*)w[i + 23]; }      // the registers, by the code segment
    int n = snprintf(b, sizeof b, "signal %d at %lx, ip %lx (+%lx)\n", sig, (unsigned long)info->si_addr, ip, ip - base);
    if (!sp) { for (int i = 0; i < 40; i++) n += snprintf(b + n, sizeof b - (size_t)n, "%lx ", w[i]); note(b, (size_t)n); tell(b); leave(); }
    for (int i = 0, k = 0; i < 400 && k < 16 && n < 1400; i++) if (sp[i] >= base && sp[i] < end) { n += snprintf(b + n, sizeof b - (size_t)n, "+%lx ", sp[i] - base); k++; }
    b[n++] = '\n'; b[n] = 0; note(b, (size_t)n); tell(b); leave();
}
static void early(void) {
    static char stack[65536]; stack_t s; memset(&s, 0, sizeof s); s.ss_sp = stack; s.ss_size = sizeof stack; sigaltstack(&s, NULL);
    struct sigaction a; memset(&a, 0, sizeof a); a.sa_sigaction = on_crash; a.sa_flags = SA_SIGINFO | SA_ONSTACK; int l[] = { SIGSEGV, SIGBUS, SIGILL, SIGABRT, SIGFPE }; for (int i = 0; i < 5; i++) sigaction(l[i], &a, NULL);
    note("start\n", 6);
}
__attribute__((section(".preinit_array"), used)) static void (*const early_at)(void) = early;

// Sockets of a title do not become non-blocking with fcntl; the console has an option of its own for it.
#include <stdarg.h>
#include <sys/socket.h>
extern int __real_fcntl(int f, int what, ...);
int __wrap_fcntl(int f, int what, ...) {
    va_list l; va_start(l, what); long v = va_arg(l, long); va_end(l);
    int r = __real_fcntl(f, what, v);
    if (what == F_SETFL) { int on = (v & O_NONBLOCK) != 0; if (setsockopt(f, SOL_SOCKET, 0x1200, &on, sizeof on) == 0) return 0; }      // SO_NBIO
    if (r < 0 && what == F_SETFD) return 0;                                  // a title never starts another program
    return r;
}
// The standard stack of a thread in a title is far too small for loading a playlist.
extern int __real_pthread_create(pthread_t* t, const pthread_attr_t* a, void* (*f)(void*), void* arg);
int __wrap_pthread_create(pthread_t* t, const pthread_attr_t* a, void* (*f)(void*), void* arg) {
    if (a) { pthread_attr_setstacksize((pthread_attr_t*)a, 1 << 20); return __real_pthread_create(t, a, f, arg); }
    pthread_attr_t own; if (pthread_attr_init(&own)) return __real_pthread_create(t, a, f, arg);
    pthread_attr_setstacksize(&own, 2 << 20); int r = __real_pthread_create(t, &own, f, arg); pthread_attr_destroy(&own); return r;
}
// A number that belongs to the console, for the licence: the address of its network card. The number of the console itself is closed to a
// title. An address that is made up (all the same, or not from a maker of network cards) is not good enough: others could have it too.
extern int sceNetGetMacAddress(void* a, int f);
int native_console(unsigned char* to) {
    int (*volatile mac)(void*, int) = sceNetGetMacAddress; unsigned char a[16]; memset(a, 0, sizeof a);
    if (!mac || mac(a, 0) || (a[0] & 3) || !(a[0] | a[1] | a[2]) || !(a[3] | a[4] | a[5])) return 0;
    memset(to, 0, 16); memcpy(to, a, 6); return 1;
}
void native_note(const char* s) { note(s, strlen(s)); }
void native_stop(const char* s) { note(s, strlen(s)); tell(s); leave(); }
void native_tell(const char* s) { tell(s); }
