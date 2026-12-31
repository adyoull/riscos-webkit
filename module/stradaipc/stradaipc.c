/* Copyright (C) 2026 Andrew Youll. BSD-2-Clause: see LICENSE. */
/*
 * StradaIPC: a module for Strada's three Wimp tasks (browser, web content,
 * network).
 *
 * Video. The browser task makes a VideoOverlay overlay for a playing video
 * (Strada's RISCOSVideoOverlay.cpp), maps its buffers once, and registers
 * them here under the page's surface number. The web task's decode thread
 * finds the channel by the same number, asks for a free buffer, decodes the
 * picture straight into it, and queues it. The module shows it
 * (VideoOverlay_DisplayBuffer) at once if nothing was shown since the last
 * vsync, else from a callback after the next vsync event: at most one new
 * buffer a vsync, and a buffer taken off screen isn't handed out again
 * until a vsync has passed (the Pi's overlays tear otherwise). So a frame
 * needs neither the browser task's turn nor a second copy. The browser task
 * still places the overlay, watches for windows in front, and tells the
 * module when it is shown or hidden.
 *
 * Waking. Each task can have a poll word here (in the RMA, where the Wimp
 * reads it); another task sets it with StradaIPC_Wake when it has sent that
 * task something, so the task's Wimp_Poll returns at once.
 *
 * SWIs (chunk &5B100, allocated by ROOL; find them by name):
 *   OverlayRegister   R0,R1 key (low, high), R2 VideoOverlay ID, R3 buffers
 *                     (1-3), R4 width, R5 height, R6 -> the buffers' plane
 *                     arrays (6 words each: address, stride for Y, Cb, Cr,
 *                     as MapBuffer gives them; kept mapped by the caller)
 *                     -> R0 channel (1-8)
 *   OverlayFind       R0,R1 key -> R0 channel, 0 if none; R1 width, R2 height
 *   OverlayState      R0 channel, R1 0 hidden / 1 shown, R2 the buffer on
 *                     screen now (shown by the caller), -1 none
 *   OverlayBuffer     R0 channel -> R0 buffer, R1-R6 Y address, stride,
 *                     Cb address, stride, Cr address, stride; or R0 -1:
 *                     none free now (skip the frame), -2: hidden, or the
 *                     buffers can't be reached from this task (send the
 *                     frame the old way)
 *   OverlayQueue      R0 channel, R1 buffer (from OverlayBuffer) -> R0 1
 *                     queued, 0 dropped (hidden)
 *   OverlayUnregister R0 channel
 *   PollWord          R0 task handle (0: the caller), R1 0 give its address,
 *                     1 clear it -> R0 the word's address, R1 its value
 *                     before
 *   Wake              R0 task handle -> R0 1 if it has a poll word
 *   Info              -> R0 channels in use, R1 poll words in use, R2 vsync
 *                     events seen
 *
 * Copyright (c) 2026 Andrew Youll. BSD-2-Clause, as WebKit.
 */
#include <stdint.h>
#include <stddef.h>

typedef struct {
    uint32_t number;
    char text[60];
} error_t;

#define HIDDEN __attribute__((visibility("hidden")))

/* header.s (or the host test's stand-in) */
HIDDEN int sipc_swi_call(int swi, uint32_t *r);
HIDDEN void *sipc_event_addr(void);
HIDDEN void *sipc_callback_addr(void);

/* The entries header.s calls */
HIDDEN const error_t *sipc_swi(int number, uint32_t *r);
HIDDEN int sipc_vsync_due(void);
HIDDEN void sipc_vsync_callback(void);
HIDDEN const error_t *sipc_init(uint32_t *private_word);
HIDDEN const error_t *sipc_final(void);
HIDDEN void sipc_service(int service_number, int task, int r0);
HIDDEN const error_t *sipc_command(const char *tail, int count);

/* GCC may call these itself (array set-up). */
HIDDEN void *memset(void *d, int c, size_t n)
{
    unsigned char *p = d;
    while (n--)
        *p++ = (unsigned char)c;
    return d;
}
HIDDEN void *memcpy(void *d, const void *s, size_t n)
{
    unsigned char *p = d;
    const unsigned char *q = s;
    while (n--)
        *p++ = *q++;
    return d;
}

enum {
    OS_WriteC = 0x00, OS_Write0 = 0x02, OS_NewLine = 0x03, OS_Byte = 0x06,
    OS_Claim = 0x1F, OS_Release = 0x20, OS_SWINumberToString = 0x38,
    OS_SWINumberFromString = 0x39, OS_ReadDynamicArea = 0x5C, OS_RemoveCallBack = 0x5F, OS_Memory = 0x68,
    Wimp_ReadSysInfo = 0x400F2,
};
#define EventV 0x10
#define SWI_BASE 0x5B100
#define MAX_CHANNELS 8
#define MAX_BUFFERS 3
#define MAX_TASKS 16

enum { B_FREE, B_WRITING, B_PENDING, B_SHOWN, B_RETIRING };

typedef struct {
    int state;
    uint32_t off_at; /* B_RETIRING: the vsync count when it went off screen */
    uint32_t planes[6];
} buffer_t;

typedef struct {
    int used;
    uint32_t key_low, key_high;
    int owner; /* the registering task */
    int id; /* VideoOverlay's */
    int count, width, height;
    int shown;
    int pending, showing;
    uint32_t last_flip; /* the vsync count at the last DisplayBuffer */
    int flipped; /* a DisplayBuffer has been done at all */
    int checked_task; /* the task whose access to the planes was checked */
    int writer; /* the task that last took a buffer */
    uint32_t refused_flags, refused_address, refused_task; /* OS_Memory 24's answer when it was turned off */
    int disabled;
    buffer_t buffers[MAX_BUFFERS];
    uint32_t queued, flips, replaced, refused, hidden_drops;
} channel_t;

typedef struct {
    int task;
    volatile uint32_t word;
} pollword_t;

static struct {
    int display_swi; /* VideoOverlay_DisplayBuffer */
    int claimed, event_enabled;
    volatile int any_pending, callback_asked;
    volatile uint32_t vsync_events;
    channel_t channels[MAX_CHANNELS];
    pollword_t words[MAX_TASKS];
} g;

static const error_t err_chunk = { 0x824300, "StradaIPC: its SWI chunk (&5B100) belongs to another module" };
static const error_t err_channel = { 0x824301, "StradaIPC: no such video channel" };
static const error_t err_full = { 0x824302, "StradaIPC: no room for another video channel or poll word" };
static const error_t err_args = { 0x824303, "StradaIPC: bad parameters" };
static const error_t err_noovl = { 0x824304, "StradaIPC: the VideoOverlay module isn't loaded" };
static const error_t err_unknown = { 0x1E6, "StradaIPC: unknown SWI" };

static void zero(void *p, size_t n)
{
    volatile uint8_t *b = p;
    while (n--)
        *b++ = 0;
}

static int swi(int number, uint32_t *r)
{
    return sipc_swi_call(number, r);
}

static int current_task(void)
{
    uint32_t r[10] = { 5 };
    if (swi(Wimp_ReadSysInfo, r))
        return 0;
    return (int)r[0];
}

/* The vsync clock: vsync events counted by the EventV handler (exact, and
 * 32 bits, unlike OS_Byte 176). */
static uint32_t vsync_count(void)
{
    return g.vsync_events;
}

static channel_t *channel(uint32_t handle)
{
    if (handle < 1 || handle > MAX_CHANNELS || !g.channels[handle - 1].used)
        return 0;
    return &g.channels[handle - 1];
}

static void update_any_pending(void)
{
    int any = 0;
    for (int i = 0; i < MAX_CHANNELS; i++)
        if (g.channels[i].used && g.channels[i].pending >= 0)
            any = 1;
    g.any_pending = any;
}

#ifdef SIPC_TEST
void sipc_test_waits(void); /* test/host.c */
#endif

/* Buffers taken off screen become free once a vsync has passed; a queued
 * buffer is shown if nothing has been shown since the last vsync. */
static void service(channel_t *c, uint32_t now)
{
    for (int i = 0; i < c->count; i++)
        if (c->buffers[i].state == B_RETIRING && c->buffers[i].off_at != now)
            c->buffers[i].state = B_FREE;
    if (c->pending < 0 || !c->shown)
        return;
    if (c->flipped && c->last_flip == now) {
#ifdef SIPC_TEST
        sipc_test_waits();
#endif
        return; /* one new buffer a vsync */
    }
    uint32_t r[10] = { (uint32_t)c->id, (uint32_t)c->pending };
    if (swi(g.display_swi, r)) {
        /* the overlay has gone (a mode change): the browser task finds
           out for itself and makes a new one */
        c->buffers[c->pending].state = B_FREE;
        c->pending = -1;
        c->shown = 0;
        return;
    }
    if (c->showing >= 0) {
        c->buffers[c->showing].state = B_RETIRING;
        c->buffers[c->showing].off_at = now;
    }
    c->buffers[c->pending].state = B_SHOWN;
    c->showing = c->pending;
    c->pending = -1;
    c->last_flip = now;
    c->flipped = 1;
    c->flips++;
}

/* Off screen: a waiting frame is dropped, and the one shown is free after
 * the next vsync. */
static void hide(channel_t *c)
{
    uint32_t now = vsync_count();
    c->shown = 0;
    if (c->pending >= 0) {
        c->buffers[c->pending].state = B_FREE;
        c->pending = -1;
    }
    if (c->showing >= 0) {
        c->buffers[c->showing].state = B_RETIRING;
        c->buffers[c->showing].off_at = now;
        c->showing = -1;
    }
}

static void clear_channel(channel_t *c)
{
    zero(c, sizeof *c);
    c->pending = c->showing = -1;
}

/* Above every task's application space (the largest it can be): the same
 * memory in every task. */
static int above_application_space(uint32_t address)
{
    uint32_t r[10] = { (uint32_t)-1 }; /* R0 -1: application space */
    if (swi(OS_ReadDynamicArea, r))
        return 0;
    /* R0 base, R1 size, R2 the largest it can be */
    return address >= r[0] + r[2];
}

/* Every plane of every buffer readable and writable from the calling
 * task (OS_Memory 24): the web task writes into memory the browser task
 * mapped. Or, as on RISC OS on Linux, where the overlay's buffers are
 * mapped by Linux, not in RISC OS's page tables: the kernel knows nothing
 * of the range (no access bits at all, not even privileged), and it is
 * above application space (so the same in every task; the browser task
 * writes it). If not, the channel is turned off and the web task carries
 * on as before (frames through the browser task). */
static int planes_reachable(channel_t *c)
{
    int task = current_task();
    if (task && c->checked_task == task) /* 0: the Wimp couldn't say, so checked each time */
        return 1;
    for (int b = 0; b < c->count; b++) {
        for (int p = 0; p < 3; p++) {
            uint32_t rows = p ? ((uint32_t)c->height + 1) / 2 : (uint32_t)c->height;
            uint32_t start = c->buffers[b].planes[p * 2];
            uint32_t end = start + rows * c->buffers[b].planes[p * 2 + 1];
            uint32_t r[10] = { 24, start, end };
            /* R1 bit 0: all readable in user mode; bit 1: all writable */
            int e = swi(OS_Memory, r);
            if (!e && (r[1] & 0xFF) == 0 && above_application_space(start))
                continue; /* mapped outside the kernel's tables */
            if (e || (r[1] & 3) != 3) {
                c->refused_flags = e ? 0xFFFFFFFF : r[1];
                c->refused_address = start;
                c->refused_task = (uint32_t)task;
                return 0;
            }
        }
    }
    c->checked_task = task;
    return 1;
}

static int find_display_swi(void)
{
    if (g.display_swi)
        return 1;
    static const char name[] = "VideoOverlay_DisplayBuffer";
    uint32_t r[10] = { 0, (uint32_t)(uintptr_t)name }; /* R1 -> the name */
    if (swi(OS_SWINumberFromString, r))
        return 0;
    g.display_swi = (int)(r[0] & ~0x20000u);
    return 1;
}

static pollword_t *poll_word(int task, int make)
{
    if (!task)
        return 0; /* an unused slot's task: not anybody's word */
    pollword_t *spare = 0;
    for (int i = 0; i < MAX_TASKS; i++) {
        if (g.words[i].task == task)
            return &g.words[i];
        if (!g.words[i].task && !spare)
            spare = &g.words[i];
    }
    if (!make || !spare)
        return 0;
    spare->task = task;
    spare->word = 0;
    return spare;
}

const error_t *sipc_swi(int number, uint32_t *r)
{
    channel_t *c;
    switch (number) {
    case 0: { /* OverlayRegister */
        if (!find_display_swi())
            return &err_noovl;
        if (r[3] < 1 || r[3] > MAX_BUFFERS || (int)r[4] < 2 || (int)r[5] < 2 || !r[6])
            return &err_args;
        c = 0;
        for (int i = 0; i < MAX_CHANNELS; i++) {
            channel_t *o = &g.channels[i];
            if (o->used && o->key_low == r[0] && o->key_high == r[1])
                c = o; /* the same page again: replaced */
        }
        for (int i = 0; !c && i < MAX_CHANNELS; i++)
            if (!g.channels[i].used)
                c = &g.channels[i];
        if (!c)
            return &err_full;
        clear_channel(c);
        c->used = 1;
        c->key_low = r[0];
        c->key_high = r[1];
        c->owner = current_task();
        c->id = (int)r[2];
        c->count = (int)r[3];
        c->width = (int)r[4];
        c->height = (int)r[5];
        const uint32_t *planes = (const uint32_t *)(uintptr_t)r[6];
        for (int b = 0; b < c->count; b++)
            for (int i = 0; i < 6; i++)
                c->buffers[b].planes[i] = planes[b * 6 + i];
        r[0] = (uint32_t)(c - g.channels) + 1;
        update_any_pending();
        return 0;
    }
    case 1: /* OverlayFind */
        for (int i = 0; i < MAX_CHANNELS; i++) {
            c = &g.channels[i];
            if (c->used && !c->disabled && c->key_low == r[0] && c->key_high == r[1]) {
                r[0] = (uint32_t)i + 1;
                r[1] = (uint32_t)c->width;
                r[2] = (uint32_t)c->height;
                return 0;
            }
        }
        r[0] = 0;
        return 0;
    case 2: { /* OverlayState */
        if (!(c = channel(r[0])))
            return &err_channel;
        if (!r[1])
            hide(c);
        else {
            uint32_t now = vsync_count();
            int current = (int)r[2];
            if (current < -1 || current >= c->count)
                return &err_args;
            c->shown = 1;
            /* the caller showed `current` itself: every other buffer it
               may have shown is off screen only after the next vsync */
            for (int i = 0; current >= 0 && i < c->count; i++) {
                if (i == current)
                    c->buffers[i].state = B_SHOWN;
                else if (c->buffers[i].state == B_SHOWN || c->buffers[i].state == B_FREE) {
                    c->buffers[i].state = B_RETIRING;
                    c->buffers[i].off_at = now;
                }
            }
            if (current >= 0) {
                if (c->pending == current)
                    c->pending = -1;
                c->showing = current;
                c->last_flip = now;
                c->flipped = 1;
            }
        }
        update_any_pending();
        return 0;
    }
    case 3: { /* OverlayBuffer */
        if (!(c = channel(r[0])))
            return &err_channel;
        r[0] = (uint32_t)-2;
        if (!c->shown)
            return 0;
        /* the owner mapped them; another task must be able to reach them */
        if (current_task() != c->owner && (c->disabled || !planes_reachable(c))) {
            c->disabled = 1;
            return 0;
        }
        r[0] = (uint32_t)-1;
        uint32_t now = vsync_count();
        service(c, now);
        for (int i = 0; i < c->count; i++) {
            if (c->buffers[i].state == B_FREE) {
                c->buffers[i].state = B_WRITING;
                c->writer = current_task();
                r[0] = (uint32_t)i;
                for (int p = 0; p < 6; p++)
                    r[1 + p] = c->buffers[i].planes[p];
                return 0;
            }
        }
        c->refused++;
        return 0;
    }
    case 4: { /* OverlayQueue */
        if (!(c = channel(r[0])) || r[1] >= (uint32_t)c->count)
            return c ? &err_args : &err_channel;
        int b = (int)r[1];
        if (c->buffers[b].state != B_WRITING)
            return &err_args;
        if (!c->shown) {
            c->buffers[b].state = B_FREE;
            c->hidden_drops++;
            r[0] = 0;
            return 0;
        }
        if (c->pending >= 0) {
            c->buffers[c->pending].state = B_FREE; /* never shown: free at once */
            c->replaced++;
        }
        c->buffers[b].state = B_PENDING;
        c->pending = b;
        c->queued++;
        /* before the clock is read: a vsync from here on asks for the
           callback, if this frame turns out to have to wait. (Set after,
           a vsync in between was missed, and the frame a vsync late.) */
        g.any_pending = 1;
        service(c, vsync_count());
        update_any_pending();
        r[0] = 1;
        return 0;
    }
    case 5: /* OverlayUnregister */
        if (!(c = channel(r[0])))
            return &err_channel;
        clear_channel(c);
        update_any_pending();
        return 0;
    case 6: { /* PollWord */
        int task = r[0] ? (int)r[0] : current_task();
        if (!task)
            return &err_args;
        pollword_t *w = poll_word(task, 1);
        if (!w)
            return &err_full;
        uint32_t clear = r[1];
        r[1] = w->word;
        if (clear == 1)
            w->word = 0;
        r[0] = (uint32_t)(uintptr_t)&w->word;
        return 0;
    }
    case 7: { /* Wake */
        pollword_t *w = poll_word((int)r[0], 0);
        if (w)
            w->word = 1;
        r[0] = w ? 1 : 0;
        return 0;
    }
    case 8: { /* Info */
        uint32_t channels = 0, words = 0;
        for (int i = 0; i < MAX_CHANNELS; i++)
            channels += g.channels[i].used ? 1 : 0;
        for (int i = 0; i < MAX_TASKS; i++)
            words += g.words[i].task ? 1 : 0;
        r[0] = channels;
        r[1] = words;
        r[2] = g.vsync_events;
        return 0;
    }
    }
    return &err_unknown;
}

/* ---- the vsync event and its callback ---- */

/* EventV, event 4, interrupts off (IRQ or SVC mode): count the vsync, and
 * ask for one callback if a frame is waiting. No SWIs here. */
int sipc_vsync_due(void)
{
    g.vsync_events++;
    if (!g.any_pending || g.callback_asked)
        return 0;
    g.callback_asked = 1;
    return 1;
}

/* The callback: SVC mode, interrupts on. Shows each waiting frame. A frame
 * still waiting asks again at the next vsync. */
void sipc_vsync_callback(void)
{
    g.callback_asked = 0;
    uint32_t now = vsync_count();
    for (int i = 0; i < MAX_CHANNELS; i++)
        if (g.channels[i].used)
            service(&g.channels[i], now);
    update_any_pending();
}

/* ---- start and stop ---- */

static int prefix(const char *s, const char *p)
{
    while (*p)
        if (*s++ != *p++)
            return 0;
    return 1;
}

const error_t *sipc_init(uint32_t *private_word)
{
    (void)private_word;
    zero(&g, sizeof g);
    for (int i = 0; i < MAX_CHANNELS; i++)
        clear_channel(&g.channels[i]);
    /* another module with the chunk: its name comes back, not ours,
       "User" or a number */
    char name[64];
    uint32_t r[10] = { SWI_BASE, (uint32_t)(uintptr_t)name, sizeof name };
    if (!swi(OS_SWINumberToString, r) && !prefix(name, "StradaIPC_") && !prefix(name, "User")
        && !prefix(name, "&") && !prefix(name, "XUser"))
        return &err_chunk;
    uint32_t c[10] = { EventV, (uint32_t)(uintptr_t)sipc_event_addr(), 0 };
    int e = swi(OS_Claim, c);
    if (e)
        return (const error_t *)(uintptr_t)e;
    g.claimed = 1;
    uint32_t b[10] = { 14, 4 }; /* enable the vsync event */
    if (!swi(OS_Byte, b))
        g.event_enabled = 1;
    find_display_swi(); /* may be loaded later: tried again at register */
    return 0;
}

const error_t *sipc_final(void)
{
    if (g.event_enabled) {
        uint32_t b[10] = { 13, 4 };
        swi(OS_Byte, b);
        g.event_enabled = 0;
    }
    if (g.claimed) {
        uint32_t c[10] = { EventV, (uint32_t)(uintptr_t)sipc_event_addr(), 0 };
        swi(OS_Release, c);
        g.claimed = 0;
    }
    if (g.callback_asked) {
        uint32_t c[10] = { (uint32_t)(uintptr_t)sipc_callback_addr(), 0 };
        swi(OS_RemoveCallBack, c);
        g.callback_asked = 0;
    }
    g.any_pending = 0;
    return 0;
}

/* ---- services ---- */

void sipc_service(int service_number, int task, int r0)
{
    if (service_number == 0x53) { /* Service_WimpCloseDown */
        if (r0 != 0)
            return; /* a task's other half going (not the task) */
        if (!task)
            task = current_task();
        for (int i = 0; i < MAX_CHANNELS; i++) {
            channel_t *c = &g.channels[i];
            if (!c->used)
                continue;
            if (c->owner == task) {
                clear_channel(c);
                continue;
            }
            if (c->writer == task) {
                for (int b = 0; b < c->count; b++)
                    if (c->buffers[b].state == B_WRITING)
                        c->buffers[b].state = B_FREE;
                c->writer = 0;
                c->checked_task = 0;
            }
        }
        for (int i = 0; i < MAX_TASKS; i++)
            if (g.words[i].task == task)
                zero(&g.words[i], sizeof g.words[i]);
    } else if (service_number == 0x46) { /* Service_ModeChange */
        for (int i = 0; i < MAX_CHANNELS; i++)
            if (g.channels[i].used)
                hide(&g.channels[i]);
    }
    update_any_pending();
}

/* ---- *StradaIPC ---- */

static void out(const char *s)
{
    uint32_t r[10] = { (uint32_t)(uintptr_t)s };
    swi(OS_Write0, r);
}

static void out_num(uint32_t v)
{
    char t[12];
    int n = 0;
    do {
        t[n++] = (char)('0' + v % 10);
        v /= 10;
    } while (v);
    char s[12];
    for (int i = 0; i < n; i++)
        s[i] = t[n - 1 - i];
    s[n] = 0;
    out(s);
}

static void out_hex(uint32_t v)
{
    char s[10];
    s[0] = '&';
    for (int i = 0; i < 8; i++) {
        int d = (v >> (28 - 4 * i)) & 15;
        s[1 + i] = (char)(d < 10 ? '0' + d : 'A' + d - 10);
    }
    s[9] = 0;
    out(s);
}

static void nl(void)
{
    uint32_t r[10] = { 0 };
    swi(OS_NewLine, r);
}

const error_t *sipc_command(const char *tail, int count)
{
    (void)tail;
    (void)count;
    out("StradaIPC: ");
    out_num(g.vsync_events);
    out(" vsyncs");
    if (!g.display_swi)
        out(" (no VideoOverlay yet)");
    nl();
    for (int i = 0; i < MAX_CHANNELS; i++) {
        channel_t *c = &g.channels[i];
        if (!c->used)
            continue;
        out(" channel ");
        out_num((uint32_t)i + 1);
        out(": overlay ");
        out_num((uint32_t)c->id);
        out(", ");
        out_num((uint32_t)c->width);
        out("x");
        out_num((uint32_t)c->height);
        out(" x");
        out_num((uint32_t)c->count);
        out(c->shown ? ", shown" : ", hidden");
        if (c->disabled) {
            out(", OFF: task ");
            out_hex(c->refused_task);
            out(" can't reach ");
            out_hex(c->refused_address);
            out(" (OS_Memory 24 flags ");
            out_hex(c->refused_flags);
            out(")");
        }
        out(", task ");
        out_hex((uint32_t)c->owner);
        nl();
        out("   buffers at");
        for (int b = 0; b < c->count; b++) {
            out(" ");
            out_hex(c->buffers[b].planes[0]);
        }
        out(", Y stride ");
        out_num(c->buffers[0].planes[1]);
        nl();
        out("   queued ");
        out_num(c->queued);
        out(", shown ");
        out_num(c->flips);
        out(", replaced before shown ");
        out_num(c->replaced);
        out(", no buffer free ");
        out_num(c->refused);
        out(", dropped while hidden ");
        out_num(c->hidden_drops);
        nl();
    }
    for (int i = 0; i < MAX_TASKS; i++) {
        if (!g.words[i].task)
            continue;
        out(" poll word for task ");
        out_hex((uint32_t)g.words[i].task);
        out(g.words[i].word ? ": set" : ": clear");
        nl();
    }
    return 0;
}
