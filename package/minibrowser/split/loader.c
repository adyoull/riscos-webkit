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
   counted, and the area stays (and is used again by the next start).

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
extern void os_synchronise (void *start, void *end);
extern void os_error (const void *block) __attribute__ ((noreturn));
extern u32 gott_base, got_address;

#define CODE_MAGIC 0x43525453	/* "STRC" */
#define DATA_MAGIC 0x44525453	/* "STRD" */
#define HEADER_PAGE 4096

struct area
{
  u32 magic, build, ready, code, users, number, size;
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
static struct area *the_area;	/* the one this task is using */

static char area_name[] = "Strada code 00000000";

/* The code's area for this build, if there is one.  */
static struct area *
find_area (u32 build)
{
  u32 r[9], number = (u32) -1;
  int i;

  for (i = 0; i < 8; i++)
    area_name[12 + i] = "0123456789ABCDEF"[(build >> (28 - 4 * i)) & 15];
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
	    return a;
	}
      else if (same_start ("Strada code ", (const char *) r[8]) && r[2] >= HEADER_PAGE)
	{
	  /* Another build's, left behind (its tasks died without
	     exiting): removed if no one is using it.  */
	  struct area *a = (struct area *) r[3];

	  if (a->magic == CODE_MAGIC && a->number == number && a->users == 0)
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
  data = os_open ("<MiniBrowser$Dir>.Data");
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

  /* The code: there already, or loaded now */
  area = find_area (build);
  if (area && !area->ready)
    {
      /* A task died while loading it. With no one using it, start again. */
      if (area->users)
	fail ("Strada's code is still being loaded by another of its tasks", 0);
      remove_area (area->number);
      area = 0;
    }
  if (!area)
    {
      u32 r[9], total, code_lists, high;
      const u8 *list;
      u8 *at;

      code = os_open ("<MiniBrowser$Dir>.Code");
      if (!code)
	fail ("Strada can't open its Code file", 0);
      open_code = code;
      if ((e = os_read (code, ch, sizeof ch, 0)) != 0)
	fail (0, e);
      if (ch[0] != CODE_MAGIC || ch[1] != 1 || ch[2] != build || ch[3] != linked)
	fail ("Strada's Code and Data files aren't from the same build", 0);
      code_lists = os_extent (code) - sizeof ch - ch[4];
      /* the lists go above the data's (which are still needed) */
      list = spare + ((lists + 3) & ~3u);
      if ((u32) list + code_lists + 65536 > himem)
	fail ("Strada's WimpSlot is too small to load its code", 0);
      total = (HEADER_PAGE + 0x10000 + ch[4] + 0xfff) & ~0xfffu;
      r[0] = 0;			/* create */
      r[1] = (u32) -1;
      r[2] = total;
      r[3] = (u32) -1;
      r[4] = 0x80;		/* can't be dragged in the Task Manager */
      r[5] = total;
      r[6] = 0;
      r[7] = 0;
      r[8] = (u32) area_name;
      if ((e = os_dynamic_area (r)) != 0)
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
      at = (u8 *) area->code;
      if ((e = os_read (code, at, ch[4], sizeof ch)) != 0
	  || (e = os_read (code, (void *) list, code_lists, sizeof ch + ch[4])) != 0)
	{
	  open_code = 0;
	  os_close (code);
	  remove_area (area->number);
	  fail (0, e);
	}
      open_code = 0;
      os_close (code);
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
  the_area = area;

  got_address = got;
  gott_base = (u32) &got_address;
  return entry + delta;
}

/* The program is exiting (head.s, split_exit): one task fewer, and the
   last one removes the code.  */
void
loader_exit (void)
{
  struct area *area = the_area;

  the_area = 0;
  if (area && area->magic == CODE_MAGIC && area->users && --area->users == 0)
    remove_area (area->number);
}
