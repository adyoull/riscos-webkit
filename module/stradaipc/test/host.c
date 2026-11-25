/* Host test for stradaipc.c: the SWIs it calls are faked here. Built
 * -no-pie so the module's statics sit below 4 GB (registers are 32 bits). */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>

typedef struct { uint32_t number; char text[60]; } error_t;
const error_t *sipc_swi(int, uint32_t *);
int sipc_vsync_due(void);
void sipc_vsync_callback(void);
const error_t *sipc_init(uint32_t *);
const error_t *sipc_final(void);
void sipc_service(int, int, int);
const error_t *sipc_command(const char *, int);

static int task = 0x1000, displays, last_shown = -1, memory_ok = 1, byte14, claims;
static int fail;
static uint32_t app_max = 0x1FFF8000;
#define CHECK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); fail++; } } while (0)

int sipc_swi_call(int swi, uint32_t *r)
{
    switch (swi) {
    case 0x400F2: r[0] = task; return 0;
    case 0x38: return 1; /* (name buffer on the stack: above 4 GB here) */
    case 0x39: r[0] = 0x59CC3; return 0;
    case 0x59CC3: displays++; last_shown = (int)r[1]; return 0;
    case 0x68: r[1] = memory_ok == 2 ? 0xCC00 : memory_ok ? 3 : 1; return 0;
    case 0x5C: r[0] = 0x8000; r[1] = 0x1000000; r[2] = app_max; return 0;
    case 0x06: if (r[0] == 14) byte14++; if (r[0] == 13) byte14--; return 0;
    case 0x1F: claims++; return 0;
    case 0x20: claims--; return 0;
    case 0x5F: return 0;
    case 0x02: fputs((char *)(uintptr_t)r[0], stdout); return 0;
    case 0x03: putchar('\n'); return 0;
    }
    printf("unexpected SWI &%X\n", swi);
    return 1;
}
void *sipc_event_addr(void) { return (void *)0x100; }
void *sipc_callback_addr(void) { return (void *)0x200; }

static uint32_t planes[3 * 6];

static uint32_t S(int n, uint32_t *r) { const error_t *e = sipc_swi(n, r); return e ? e->number : 0; }
static void vsync(void) { if (sipc_vsync_due()) sipc_vsync_callback(); }

int main(void)
{
    for (int i = 0; i < 18; i++) planes[i] = 0x40000000 + i * 0x1000;
    CHECK(!sipc_init(0));
    CHECK(claims == 1 && byte14 == 1);

    uint32_t r[10] = { 7, 0, 3, 3, 640, 360, (uint32_t)(uintptr_t)planes };
    CHECK(!S(0, r) && r[0] == 1);
    uint32_t f[10] = { 7, 0 };
    CHECK(!S(1, f) && f[0] == 1 && f[1] == 640 && f[2] == 360);
    uint32_t nf[10] = { 8, 0 };
    CHECK(!S(1, nf) && nf[0] == 0);

    /* hidden: no buffer */
    uint32_t b[10] = { 1 };
    CHECK(!S(3, b) && b[0] == (uint32_t)-2);

    /* shown with buffer 0 on screen (by the browser) */
    uint32_t st[10] = { 1, 1, 0 };
    CHECK(!S(2, st));
    task = 0x2000; /* the web task from here */
    uint32_t b1[10] = { 1 };
    CHECK(!S(3, b1));
    /* 1 and 2 were set RETIRING by the show; none free until a vsync */
    CHECK(b1[0] == (uint32_t)-1);
    vsync();
    uint32_t b2[10] = { 1 };
    CHECK(!S(3, b2) && b2[0] == 1 && b2[1] == planes[6]);
    uint32_t q[10] = { 1, b2[0] };
    /* a vsync since the browser showed buffer 0: shown at once */
    CHECK(!S(4, q) && q[0] == 1 && displays == 1 && last_shown == 1);
    uint32_t b3[10] = { 1 };
    CHECK(!S(3, b3) && b3[0] == 2);
    uint32_t q3[10] = { 1, 2 };
    CHECK(!S(4, q3) && q3[0] == 1);
    CHECK(displays == 1); /* one flip a vsync: waits */
    uint32_t b4[10] = { 1 };
    CHECK(!S(3, b4) && b4[0] == (uint32_t)-1); /* 0 retiring, 1 shown, 2 waiting */
    vsync();
    CHECK(displays == 2 && last_shown == 2);
    uint32_t b5[10] = { 1 };
    CHECK(!S(3, b5) && b5[0] == 0); /* 0 off screen a vsync now; 1 retiring */
    uint32_t q5[10] = { 1, 0 };
    S(4, q5);
    CHECK(displays == 2);
    vsync();
    CHECK(displays == 3 && last_shown == 0);
    /* queueing a buffer not taken: refused */
    uint32_t bad[10] = { 1, 0 };
    CHECK(S(4, bad) == 0x81A403);
    /* a writer that dies mid-frame: its buffer comes back */
    vsync();
    uint32_t d1[10] = { 1 }; S(3, d1);
    CHECK(d1[0] != (uint32_t)-1);
    sipc_service(0x53, 0x2000, 0);
    uint32_t d2[10] = { 1 }; S(3, d2);
    CHECK(d2[0] == d1[0]);
    uint32_t qd[10] = { 1, d2[0] }; S(4, qd);
    CHECK(displays == 4);

    /* hide: queue drops */
    uint32_t hd[10] = { 1, 0, 0 }; S(2, hd);
    uint32_t hb[10] = { 1 }; S(3, hb);
    CHECK(hb[0] == (uint32_t)-2);

    /* writer can't reach the planes: channel off */
    uint32_t st2[10] = { 1, 1, (uint32_t)-1 }; S(2, st2);
    vsync();
    task = 0x3000; memory_ok = 0;
    uint32_t mb[10] = { 1 }; S(3, mb);
    CHECK(mb[0] == (uint32_t)-2);
    uint32_t mf[10] = { 7, 0 }; S(1, mf);
    CHECK(mf[0] == 0);
    /* the owner still can */
    task = 0x1000;
    uint32_t ob[10] = { 1 }; S(3, ob);
    CHECK(ob[0] < 3);
    uint32_t oq[10] = { 1, ob[0] }; S(4, oq);
    memory_ok = 1;

    /* RISC OS on Linux: unknown to the kernel, above application space */
    memory_ok = 2;
    uint32_t r3[10] = { 11, 0, 5, 2, 64, 64, (uint32_t)(uintptr_t)planes };
    CHECK(!S(0, r3));
    uint32_t s3[10] = { r3[0], 1, (uint32_t)-1 }; S(2, s3);
    task = 0x2000;
    uint32_t g3[10] = { r3[0] }; S(3, g3);
    CHECK(g3[0] == 0);
    uint32_t q3b[10] = { r3[0], 0 }; S(4, q3b);
    /* ...but inside it: not reachable */
    app_max = 0x7FFF8000;
    uint32_t r4[10] = { 12, 0, 6, 2, 64, 64, (uint32_t)(uintptr_t)planes };
    task = 0x1000;
    CHECK(!S(0, r4));
    uint32_t s4[10] = { r4[0], 1, (uint32_t)-1 }; S(2, s4);
    task = 0x3000;
    uint32_t g4[10] = { r4[0] }; S(3, g4);
    CHECK(g4[0] == (uint32_t)-2);
    uint32_t u3[10] = { r3[0] }; S(5, u3);
    uint32_t u4[10] = { r4[0] }; S(5, u4);
    memory_ok = 1; app_max = 0x1FFF8000; task = 0x1000;

    /* a second channel shown with nothing on screen: a buffer at once,
       shown at once (the browser's own copy path) */
    uint32_t r2[10] = { 9, 0, 4, 2, 320, 240, (uint32_t)(uintptr_t)planes };
    CHECK(!S(0, r2) && r2[0] == 2);
    uint32_t s2[10] = { 2, 1, (uint32_t)-1 }; S(2, s2);
    uint32_t g2[10] = { 2 }; S(3, g2);
    CHECK(g2[0] == 0);
    int before = displays;
    uint32_t q2[10] = { 2, 0 }; S(4, q2);
    CHECK(displays == before + 1);
    uint32_t u2[10] = { 2 }; CHECK(!S(5, u2));

    /* poll words */
    task = 0x2000;
    uint32_t p[10] = { 0, 0 };
    CHECK(!S(6, p) && p[1] == 0);
    volatile uint32_t *word = (volatile uint32_t *)(uintptr_t)p[0];
    uint32_t w[10] = { 0x2000 };
    CHECK(!S(7, w) && w[0] == 1 && *word == 1);
    uint32_t pc[10] = { 0, 1 };
    S(6, pc);
    CHECK(pc[1] == 1 && *word == 0);
    uint32_t wn[10] = { 0x9999 };
    CHECK(!S(7, wn) && wn[0] == 0);

    /* *StradaIPC prints from stack buffers: tried on RISC OS */

    /* the browser task closes: its channel goes; the web task's word too */
    sipc_service(0x53, 0x1000, 0);
    uint32_t ff[10] = { 7, 0 }; S(1, ff);
    CHECK(ff[0] == 0);
    sipc_service(0x53, 0x2000, 0);
    uint32_t in[10] = { 0 }; S(8, in);
    CHECK(in[0] == 0 && in[1] == 0);

    CHECK(!sipc_final());
    CHECK(claims == 0 && byte14 == 0);
    printf(fail ? "%d FAILED\n" : "all passed\n", fail);
    return fail != 0;
}
