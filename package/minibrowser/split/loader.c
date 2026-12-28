/* Strada's split-image loader.

   Strada is one program run as three Wimp tasks. Loaded the usual way,
   each task has the whole program (100 MB) in its application slot, and
   every Wimp task switch maps a slot out and another in; on RISC OS on
   Linux the task then takes a page fault on every page of its slot that
   it touches. So the program is linked with its code (and read-only
   data) apart from its data (build/link-split.sh, tools/mksplit.py), and
   this loader puts

     the code   once, in a dynamic area that all three tasks use, which
                stays where it is when the task changes;
     the data   in each task's slot, at the address it was linked for.

   A dynamic area's address can't be chosen, so the first task adjusts
   the code for where it landed (always a multiple of 64K from where it
   was linked), and every task adjusts the addresses of code that its
   data holds. The files' formats are in tools/mksplit.py.

   The area is "Strada code " and the build's number. It begins with a
   page of its own:
     +0  "STRC"   +4  the build's number   +8  1 once the code is ready
     +12 where the code is                 +16 tasks using it
     +20 the area's number                 +24 the code's size
   A task adds itself at +16 here. It takes itself off, and the last one
   removes the area, as it exits: riscos-unixlib-web (W23) leaves through
   the routine at &8004 (head.s). A task that dies without exiting stays
   counted, and the area stays (and is used again by the next start);
   from 0.0.0.130 the first task of the next start finds none of the
   program's tasks running and takes such counts as stale.

   Freestanding C: no library. Copyright (c) 2026 Andrew Youll. MIT licence.  */

typedef unsigned int u32;
typedef unsigned short u16;
typedef unsigned char u8;

extern u32 os_getenv (void);
extern int os_open (const char *name);
extern void os_close (int handle);
extern u32 os_extent (int handle);
extern const void *os_read (int handle, void *to, u32 bytes, u32 offset);
extern const void *os_dynamic_area (u32 regs[9]);
extern const void *os_enumerate_tasks (u32 regs[3]);
extern void os_synchronise (void *start, void *end);
extern u32 os_task (void);
extern void os_error (const void *block) __attribute__ ((noreturn));
extern u32 gott_base, got_address;

#define CODE_MAGIC 0x43525453	/* "STRC" */
#define DATA_MAGIC 0x44525453	/* "STRD" */
#define HEADER_PAGE 4096

struct area
{
  u32 magic, build, ready, code, users, number, size;
  u32 last_start;		/* OS_ReadMonotonicTime of the last task's start (0.0.0.143) */
};

static struct { u32 number; char text[124]; } error;

/* Files open while loading, closed by fail (otherwise the Data or Code
   file stayed open after an error, and couldn't be replaced) */
static int open_data, open_code;

static void
fail (const char *text, const void *os)
{
  int i = 0;

  if (open_data)
    os_close (open_data), open_data = 0;
  if (open_code)
    os_close (open_code), open_code = 0;

  if (os)
    os_error (os);
  error.number = 0;
  while (text[i] && i < 122)
    {
      error.text[i] = text[i];
      i++;
    }
  error.text[i] = 0;
  os_error (&error);
}

/* The next distance in a list (unsigned LEB128).  */
static inline u32
next (const u8 **list)
{
  const u8 *p = *list;
  u32 v = 0, shift = 0, c;

  do
    {
      c = *p++;
      v |= (c & 0x7f) << shift;
      shift += 7;
    }
  while (c & 0x80);
  *list = p;
  return v;
}

/* Words may be at any address (the exception tables' are), and RISC OS
   can be set to fault unaligned ones: a byte at a time.  */
static const u8 *
adjust_words (const u8 *list, u32 count, u8 *base, u32 delta)
{
  u8 *p = base;

  while (count--)
    {
      u32 w;

      p += next (&list);
      /* Most places are word aligned: one load and store (an unaligned
         word is done a byte at a time, for strict alignment) */
      if (((u32) p & 3) == 0)
	{
	  *(u32 *) p += delta;
	  continue;
	}
      w = p[0] | (p[1] << 8) | (p[2] << 16) | ((u32) p[3] << 24);
      w += delta;
      p[0] = w;
      p[1] = w >> 8;
      p[2] = w >> 16;
      p[3] = w >> 24;
    }
  return list;
}

static const u8 *
adjust_arm_movt (const u8 *list, u32 count, u8 *base, u32 high)
{
  u8 *p = base;

  while (count--)
    {
      u32 *at, w, v;

      p += next (&list);
      at = (u32 *) p;
      w = *at;
      v = ((((w >> 4) & 0xf000) | (w & 0xfff)) + high) & 0xffff;
      *at = (w & 0xfff0f000) | ((v & 0xf000) << 4) | (v & 0xfff);
    }
  return list;
}

static const u8 *
adjust_thumb_movt (const u8 *list, u32 count, u8 *base, u32 high)
{
  u8 *p = base;

  while (count--)
    {
      u16 *at;
      u32 h1, h2, v;

      p += next (&list);
      at = (u16 *) p;
      h1 = at[0];
      h2 = at[1];
      v = ((h1 & 0xf) << 12) | (((h1 >> 10) & 1) << 11) | (((h2 >> 12) & 7) << 8) | (h2 & 0xff);
      v = (v + high) & 0xffff;
      at[0] = (h1 & 0xfbf0) | (v >> 12) | (((v >> 11) & 1) << 10);
      at[1] = (h2 & 0x8f00) | (((v >> 8) & 7) << 12) | (v & 0xff);
    }
  return list;
}

static int
same (const char *a, const char *b)
{
  while (*a && *a == *b)
    a++, b++;
  /* a dynamic area's name ends at any control character */
  return *a == 0 && (u8) *b < 32;
}

static int
same_start (const char *start, const char *b)
{
  while (*start && *start == *b)
    start++, b++;
  return *start == 0;
}

static void remove_area (u32 number);
#ifdef LOADER_TRACE
static void ltrace (const char *what, u32 a, u32 b);
#else
#define ltrace(w, a, b) ((void) (a), (void) (b))
#endif
static struct area *the_area;	/* the one this task is using */

/* 2026 (0.0.0.130): whether any of Strada's tasks is running, from the
   Task Manager's list. A task that ends without leaving through
   split_exit (stopped from outside, or faulting on its way out) stays
   counted, and the area then stayed until the machine restarted (138 MB
   found on the Pi after a quit, 3 Dec). This task isn't in the list yet
   (it hasn't called Wimp_Initialise), so with none of the program's
   tasks there every count is stale. If the list can't be read, assume
   one is running.  */
static int
strada_running_but (u32 self)
{
  u32 r[3], buf[64];

  r[0] = 0;
  do
    {
      u32 *p;

      r[1] = (u32) buf;
      r[2] = sizeof buf;
      if (os_enumerate_tasks (r))
	return 1;
      for (p = buf; p + 4 <= (u32 *) r[1]; p += 4)
	{
	  const char *name = (const char *) p[1];

	  if (p[0] != self
	      && (same ("Strada", name) || same ("WebKit network", name)
		  || same ("WebKit web content", name)))
	    return 1;
	}
    }
  while ((int) r[0] >= 0);
  return 0;
}

/* 2026 (0.0.0.442): Starter is there ("Strada links"): it waits for the last
   of the program's tasks to go and then removes the shared areas.  */
static int
starter_running (void)
{
  u32 r[3], buf[64];

  r[0] = 0;
  do
    {
      u32 *p;

      r[1] = (u32) buf;
      r[2] = sizeof buf;
      if (os_enumerate_tasks (r))
	return 0;
      for (p = buf; p + 4 <= (u32 *) r[1]; p += 4)
	if (same ("Strada links", (const char *) p[1]))
	  return 1;
    }
  while ((int) r[0] >= 0);
  return 0;
}

static int
strada_running (void)
{
  return strada_running_but ((u32) -1);
}

extern u32 os_monotonic (void);
static int stale_checked, stale;	/* asked once */

/* 2026 (0.0.0.143): the Task Manager hears of a new task only when it next
   polls (PRM: TaskManager_TaskNameFromHandle), so a task the browser has
   just started may not see the browser in its list: the count was reset
   by one of the browser's own children (users one short; seen 4-5 Dec).
   Counts are stale only if none of Strada's tasks is listed and no task
   has started in the last minute.  */
static int none_running_checked, none_running;	/* asked once */
static int counts_were_reset;	/* this start set its area's count to 0 */

static int
counts_stale (const struct area *a)
{
  if (!none_running_checked)
    none_running_checked = 1, none_running = !strada_running ();
  stale_checked = 1;
  stale = none_running
    && (a->ready != 1 || os_monotonic () - a->last_start > 6000);
  return stale;
}

#ifdef PRIVATE_CODE
/* 2026 (0.0.0.137, a test build): each task makes a code area of its own
   ("Strada code <build> p<time>") and never shares it, to see whether
   Strada's close lock needs the shared area.  */
extern u32 os_monotonic (void);
static char area_name[] = "Strada code 00000000 p00000000";
#else
static char area_name[] = "Strada code 00000000";
#endif

/* The code's area for this build, if there is one.  */
static struct area *
find_area (u32 build)
{
  u32 r[9], number = (u32) -1;
  int i;

  for (i = 0; i < 8; i++)
    area_name[12 + i] = "0123456789ABCDEF"[(build >> (28 - 4 * i)) & 15];
#ifdef PRIVATE_CODE
  {
    u32 t = os_monotonic ();

    for (i = 0; i < 8; i++)
      area_name[22 + i] = "0123456789ABCDEF"[(t >> (28 - 4 * i)) & 15];
  }
#endif
  for (;;)
    {
      r[0] = 3;			/* the next area's number */
      r[1] = number;
      if (os_dynamic_area (r) || r[1] == (u32) -1)
	return 0;
      number = r[1];
      r[0] = 2;			/* about it: r2 size, r3 base, r8 name */
      r[1] = number;
      if (os_dynamic_area (r))
	continue;
      if (same (area_name, (const char *) r[8]) && r[2] >= HEADER_PAGE)
	{
	  struct area *a = (struct area *) r[3];

	  if (a->magic == CODE_MAGIC && a->build == build && a->number == number)
	    {
	      if (a->users && counts_stale (a))
		a->users = 0, counts_were_reset = 1;	/* tasks that died without exiting */
	      return a;
	    }
	}
      else if (same_start ("Strada code ", (const char *) r[8]) && r[2] >= HEADER_PAGE)
	{
	  /* Another build's, left behind (its tasks died without
	     exiting): removed if no one is using it.  */
	  struct area *a = (struct area *) r[3];

	  if (a->magic == CODE_MAGIC && a->number == number
	      && (a->users == 0 || counts_stale (a)))
	    {
	      remove_area (number);
	      number = (u32) -1;	/* start again: the list has changed */
	    }
	}
    }
}

static void
remove_area (u32 number)
{
  u32 r[9];

  r[0] = 1;
  r[1] = number;
  os_dynamic_area (r);
}

/* 2026 (0.0.0.345): creates a dynamic area (r as OS_DynamicArea 0's).  RISC
   OS 5's boot sequence (DALimit) sets a limit of 128 MB on the areas that
   give their maximum size, and Strada's code comes to 125 MB.  Where the
   limit in force is less than this area needs, it is lifted for this one
   call and put back, so nothing else sees it change (no other task runs
   between).  A kernel without reason code 8 has no such limit.  */
static const void *
create_area (u32 r[9])
{
  u32 c[9], was = 0;		/* (set word by word: there's no memset here) */
  const void *e;
  int lifted = 0;

  c[0] = 8, c[1] = 0, c[2] = 0, c[3] = 0;	/* 0: read only */
  if (!os_dynamic_area (c) && c[2] != 0 && c[2] < r[5])
    {
      was = c[2];
      c[0] = 8, c[1] = 0, c[2] = (u32) -1, c[3] = 0;
      lifted = !os_dynamic_area (c);
    }
  e = os_dynamic_area (r);
  if (lifted)
    {
      c[0] = 8, c[1] = 0, c[2] = was, c[3] = 0;
      os_dynamic_area (c);
    }
  return e;
}

/* Loads the program; returns where to enter it.  */
u32
loader_main (void)
{
  u32 himem = os_getenv ();
  u32 dh[10], ch[9];
  const void *e;
  int data, code;
  u32 build, linked, load, size, memory, entry, got, places;
  u32 lists, delta;
  u8 *spare;
  struct area *area;

  /* This task's data */
  data = os_open ("<Strada$Dir>.Data");
  if (!data)
    fail ("Strada can't open its Data file", 0);
  open_data = data;
  if ((e = os_read (data, dh, sizeof dh, 0)) != 0)
    fail (0, e);
  if (dh[0] != DATA_MAGIC || dh[1] != 1)
    fail ("Strada's Data file isn't one this loader knows", 0);
  build = dh[2], linked = dh[3], load = dh[4], size = dh[5], memory = dh[6];
  entry = dh[7], got = dh[8], places = dh[9];
  lists = os_extent (data) - sizeof dh - size;
  spare = (u8 *) ((load + memory + 3) & ~3u);
  if (load < 0x18000 || (u32) spare + lists + 65536 > himem)
    fail ("Strada's WimpSlot is too small for its data", 0);
  if ((e = os_read (data, (void *) load, size, sizeof dh)) != 0
      || (e = os_read (data, spare, lists, sizeof dh + size)) != 0)
    fail (0, e);
  open_data = 0;
  os_close (data);
  {
    u32 *z = (u32 *) (load + size), *end = (u32 *) (load + memory);

    while (z < end)
      *z++ = 0;
  }

  /* The code: there already, read by Starter, or loaded now.
     area->ready: 1 ready; 2 read by Starter (0.0.0.188: a few MB at each
     of its null events, so the desktop kept working) and still to be
     adjusted; 3 being adjusted; 0 being read (by this loader). */
  area = find_area (build);
  if (area && area->ready != 1 && area->ready != 2)
    {
      /* A task died while loading or adjusting it. With no one using it,
         start again. */
      if (area->users)
	fail ("Strada's code is still being loaded by another of its tasks", 0);
      /* Starter is reading it (it sets +28 at each step; 0.0.0.188): a
         second start while the first is still loading */
      if (area->ready == 0 && os_monotonic () - area->last_start < 500)
	fail ("Strada is already starting", 0);
      remove_area (area->number);
      area = 0;
    }
  if (area && area->ready == 2
      && (area->size == 0 || area->code < (u32) area + HEADER_PAGE))
    {
      remove_area (area->number);
      area = 0;
    }
  if (!area || area->ready == 2)
    {
      u32 r[9], total, code_lists, high;
      const u8 *list;
      u8 *at;
      int read_here = !area;

      code = os_open ("<Strada$Dir>.Code");
      if (!code)
	fail ("Strada can't open its Code file", 0);
      open_code = code;
      if ((e = os_read (code, ch, sizeof ch, 0)) != 0)
	fail (0, e);
      if (ch[0] != CODE_MAGIC || ch[1] != 1 || ch[2] != build || ch[3] != linked)
	fail ("Strada's Code and Data files aren't from the same build", 0);
      if (!read_here && (area->size != ch[4]
			 || (area->code & 0xffff) != (linked & 0xffff)))
	{
	  open_code = 0;
	  os_close (code);
	  remove_area (area->number);
	  fail ("Strada's code area doesn't match its Code file", 0);
	}
      code_lists = os_extent (code) - sizeof ch - ch[4];
      /* the lists go above the data's (which are still needed) */
      list = spare + ((lists + 3) & ~3u);
      if ((u32) list + code_lists + 65536 > himem)
	fail ("Strada's WimpSlot is too small to load its code", 0);
      if (read_here)
	{
	  total = (HEADER_PAGE + 0x10000 + ch[4] + 0xfff) & ~0xfffu;
#ifdef TEST_AREA_EXTRA		/* a test: an area over the limit */
	  total += TEST_AREA_EXTRA;
#endif
	  r[0] = 0;			/* create */
	  r[1] = (u32) -1;
	  r[2] = total;
	  r[3] = (u32) -1;
	  r[4] = 0x80;		/* can't be dragged in the Task Manager */
	  r[5] = total;
	  r[6] = 0;
	  r[7] = 0;
	  r[8] = (u32) area_name;
#ifdef TEST_AREA_EXTRA		/* the limit as DALimit sets it, for this one call */
	  u32 k[9], before;

	  k[0] = 8, k[1] = 0, k[2] = 0x8000000, k[3] = 0;
	  if (os_dynamic_area (k))
	    fail ("test: the limit couldn't be set", 0);
	  before = k[2];
	  e = create_area (r);
	  k[0] = 8, k[1] = 0, k[2] = before, k[3] = 0;
	  if (os_dynamic_area (k) || k[2] != 0x8000000)
	    fail ("test: the limit wasn't put back", 0);
	  if (e != 0)
#else
	  if ((e = create_area (r)) != 0)
#endif
	    {
	      open_code = 0;
	      os_close (code);
	      fail (0, e);
	    }
	  area = (struct area *) r[3];
	  area->magic = CODE_MAGIC;
	  area->build = build;
	  area->ready = 0;
	  area->users = 0;
	  area->number = r[1];
	  area->size = ch[4];
	  /* a multiple of 64K from where it was linked */
	  area->code = ((r[3] + HEADER_PAGE + 0xffff) & ~0xffffu) + (linked & 0xffff);
	}
      at = (u8 *) area->code;
      if ((read_here && (e = os_read (code, at, ch[4], sizeof ch)) != 0)
	  || (e = os_read (code, (void *) list, code_lists, sizeof ch + ch[4])) != 0)
	{
	  open_code = 0;
	  os_close (code);
	  remove_area (area->number);
	  fail (0, e);
	}
      open_code = 0;
      os_close (code);
      ltrace ("loader: code read (area, by Starter)", (u32) area, !read_here);
      area->ready = 3;
      delta = area->code - linked;
      high = delta >> 16;
      list = adjust_words (list, ch[5], at, delta);
      list = adjust_arm_movt (list, ch[6], at, high);
      list = adjust_thumb_movt (list, ch[7], at, high);
      list = adjust_words (list, ch[8], at, -delta);
      os_synchronise (at, at + ch[4] - 4);
      area->ready = 1;
    }
  delta = area->code - linked;
  adjust_words (spare, places, (u8 *) load, delta);
  area->users++;
  area->last_start = os_monotonic ();
  the_area = area;
  ltrace ("loader: start (area, users; counts reset)", (u32) area,
	  area->users | (counts_were_reset ? 0x10000u : 0)
	  | (none_running ? 0x20000u : 0));

  got_address = got;
  gott_base = (u32) &got_address;
  return entry + delta;
}

/* The program is exiting (head.s, split_exit): one task fewer, and the
   last one removes the code.  */
#ifdef LOADER_TRACE
/* 2026 (0.0.0.140, a test build): lines in UnixLib's exit trace file
   (UnixLib$MWCTrace) from the loader, after UnixLib's last one ("to
   SharedUnixLibrary"), to see whether Strada's close lock is in the
   loader, in SharedUnixLibrary's exit routine, or after it.  */
extern int os_trace_open (const char *name);
extern void os_trace_write (int handle, const char *text, u32 bytes);
extern u32 os_read_var (const char *var, char *to, u32 size);

static void
ltrace (const char *what, u32 a, u32 b)
{
  char name[200], line[112];
  u32 len, id, v[2] = { a, b };
  int n = 0, h, k, i;

  len = os_read_var ("UnixLib$MWCTrace", name, sizeof name - 1);
  if (len == 0 || len >= sizeof name)
    return;
  name[len] = 0;
  id = os_task ();
  line[n++] = 't';
  for (i = 0; i < 4; i++)
    line[n++] = "0123456789ABCDEF"[(id >> (12 - 4 * i)) & 15];
  line[n++] = ' ';
  while (*what && n < 66)
    line[n++] = *what++;
  for (k = 0; k < 2; k++)
    {
      line[n++] = ' ';
      for (i = 0; i < 8; i++)
	line[n++] = "0123456789ABCDEF"[(v[k] >> (28 - 4 * i)) & 15];
    }
  line[n++] = '\n';
  h = os_trace_open (name);
  if (h)
    {
      os_trace_write (h, line, n);
      os_close (h);
    }
}
#endif

void
loader_exit (u32 sul_exit)
{
  struct area *area = the_area;

  ltrace ("loader: exit (area, users)", (u32) area, area ? area->users : 0);
  the_area = 0;
  if (area && area->magic == CODE_MAGIC && area->users && --area->users == 0
      && !starter_running () && !strada_running_but (os_task ()))
    {
      /* (0.0.0.442) only with no Starter to do it.  A task that is ending
	 can be ending because it went wrong, and can be stopped again in the
	 middle of this SWI: RISC OS (5.31) writes the area's new size first
	 and moves the pages after, so the second removal then finds an area
	 of no size and drops it with all its pages.  On the ARMX6 on 27 Dec
	 a page task crashed as Strada was quit and 125 MB, this area's size,
	 were lost, still listed where nothing was mapped; the next program
	 to ask for one of those pages stopped the kernel in a page move, and
	 MWC's workers with it (ReelHWAccel's finding, 28 Dec).  */
      ltrace ("loader: last task, removing the code area", area->number, 0);
      remove_area (area->number);
      ltrace ("loader: code area removed", 0, 0);
    }
  ltrace ("loader: to SharedUnixLibrary's exit routine", sul_exit, 0);
}
