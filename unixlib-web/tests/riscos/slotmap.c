/* slotmap: malloc and mmap with __ul_mmap_in_slot. slotmap <MB in slot (0: off)> <threads> <seconds> <out> */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <pthread.h>
#include <stdatomic.h>
#include <time.h>
#include <sys/mman.h>
#include <swis.h>
const char *const __dynamic_da_name = "SlotMap Heap";
extern int __ul_mmap_in_slot(unsigned);
extern int pthread_attr_setmwc_np(pthread_attr_t *, int);
static atomic_int stop, bad, fails, ended; static atomic_ulong ops, inslot, outslot;
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec / 1e9; }
#define N 200
struct blk { uint32_t *p; size_t n; uint32_t mark; int map; };
static uint32_t rnd(uint32_t *s) { *s ^= *s << 13; *s ^= *s >> 17; *s ^= *s << 5; return *s; }
static void fill(struct blk *b) { for (size_t i = 0; i < b->n / 4; i += 13) b->p[i] = b->mark + i; }
static void check(struct blk *b, size_t n) { for (size_t i = 0; i < n / 4; i += 13) if (b->p[i] != b->mark + i) { bad++; return; } }
static void *work(void *a)
{
    uint32_t s = 12345 + 777 * (uint32_t)(uintptr_t)a; static __thread struct blk b[N]; memset(b, 0, sizeof b);
    while (!stop) {
        struct blk *x = &b[rnd(&s) % N]; ops++;
        if (x->p) {
            check(x, x->n);
            if (!x->map && (rnd(&s) & 3) == 0) {
                size_t m = 16 + rnd(&s) % (x->n * 2), k = m < x->n ? m : x->n; uint32_t *q = realloc(x->p, m);
                if (q) { x->p = q; check(x, k); x->n = m; x->mark = rnd(&s); fill(x); } else fails++;
                continue;
            }
            if (x->map) munmap(x->p, x->n); else free(x->p);
            x->p = 0; continue;
        }
        uint32_t k = rnd(&s) % 100; size_t n = k < 70 ? 16 + rnd(&s) % 4000 : k < 95 ? 4096 + rnd(&s) % 200000 : 200000 + rnd(&s) % 1500000;
        x->map = k >= 90; x->n = n; x->mark = rnd(&s);
        if (x->map) { x->p = mmap(0, n, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0); if (x->p == MAP_FAILED) x->p = 0; else for (size_t i = 0; i < n / 4; i += 257) if (x->p[i]) { bad++; break; } }
        else if (k & 1) { x->p = calloc(1, n); if (x->p) for (size_t i = 0; i < n / 4; i += 7) if (x->p[i]) { bad++; break; } }
        else x->p = malloc(n);
        if (!x->p) { fails++; continue; }
        if ((uintptr_t)x->p < 0x20000000) inslot++; else outslot++;
        fill(x);
    }
    for (int i = 0; i < N; i++) if (b[i].p) { check(&b[i], b[i].n); if (b[i].map) munmap(b[i].p, b[i].n); else free(b[i].p); }
    ended++; return 0;
}
int main(int argc, char **argv)
{
    unsigned mb = argc > 1 ? atoi(argv[1]) : 300; int nt = argc > 2 ? atoi(argv[2]) : 3; double secs = argc > 3 ? atof(argv[3]) : 20;
    FILE *f = fopen(argc > 4 ? argv[4] : "/<Wimp$ScrapDir>/SlotMap", "w"); setvbuf(f, 0, _IOLBF, 512);
    int task = 0, reason, block[64]; static const int msgs[] = { 0 };
    if (_swix(Wimp_Initialise, _INR(0, 3) | _OUT(1), 310, 0x4B534154, "SlotMap", msgs, &task)) return 1;
    fprintf(f, "slot asked %u MB: %d\n", mb, mb ? __ul_mmap_in_slot(mb) : 0);
    char *r = mmap(0, 1 << 20, PROT_NONE, MAP_PRIVATE | MAP_ANON, -1, 0), *w = mmap(0, 1 << 20, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
    fprintf(f, "reserved %p, writable %p\n", r, w);
    memset(w, 5, 1 << 20); mprotect(w + 8192, 4096, PROT_NONE); mprotect(w + 8192, 4096, PROT_READ | PROT_WRITE);
    int kept = w[8192] == 5; char *fx = mmap(w + 4096, 8192, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON | MAP_FIXED, -1, 0);
    char *g = mremap(w, 1 << 20, 3 << 20, MREMAP_MAYMOVE);
    fprintf(f, "protect keeps %d, fixed %d zero %d, remap %p %d %d\n", kept, fx == w + 4096, !w[4096] && !w[12287], g, g != MAP_FAILED && g[0] == 5, g != MAP_FAILED && !g[(3 << 20) - 1]);
    if (g != MAP_FAILED) munmap(g, 3 << 20);
    pthread_t t[8]; pthread_attr_t at; pthread_attr_init(&at); pthread_attr_setmwc_np(&at, 1);
    for (int i = 0; i < nt; i++) if (pthread_create(&t[i], &at, work, (void *)(uintptr_t)(i + 1))) fprintf(f, "no thread\n");
    double a = now(), worst = 0; unsigned polls = 0;
    while (now() - a < secs) { double c = now(); _swix(Wimp_Poll, _INR(0, 1) | _OUT(0), 0, block, &reason); double d = now() - c; if (d > worst) worst = d; polls++; }
    stop = 1; a = now(); while (ended < nt && now() - a < 20) _swix(Wimp_Poll, _INR(0, 1) | _OUT(0), 0, block, &reason);
    int cur = 0; _swix(Wimp_SlotSize, _INR(0, 1) | _OUT(0), -1, -1, &cur);
    fprintf(f, "ended %d of %d; ops %lu; blocks in the slot %lu, outside %lu; wrong %d, refused %d; slot %d K; %u polls, longest %.0f ms\n", (int)ended, nt, (unsigned long)ops, (unsigned long)inslot, (unsigned long)outslot, (int)bad, (int)fails, cur >> 10, polls, worst * 1000);
    unsigned long big = 0; while (big < 600) { char *p = mmap(0, 16 << 20, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0); if (p == MAP_FAILED) break; p[0] = 1; p[(16 << 20) - 1] = 1; big += 16; if (big % 128 == 0) fprintf(f, "%lu MB: %p\n", big, p); }
    fprintf(f, "16 MB blocks up to %lu MB\nend\n", big); fclose(f); _swix(Wimp_CloseDown, _INR(0, 1), task, 0x4B534154); return 0;
}
