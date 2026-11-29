/* somlink: shared libraries for a static program, through SOManager.
   See somlink.h. Written from SOManager's SWI interface (GCCSDK's
   soloader/module2); no code from ld-riscos.

   Copyright (c) 2026 Andrew Youll. BSD-2-Clause.  */
#include "somlink.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <kernel.h>
#include <swis.h>

/* SOManager's SWIs (chunk &58580), X forms.  */
#define XSOM_Alloc		0x78580
#define XSOM_Free		0x78581
#define XSOM_RegisterObject	0x78583
#define XSOM_DeregisterClient	0x78584
#define XSOM_QueryObject	0x78586
#define XSOM_HandleFromName	0x7858A
#define XSOM_ResolveSymlinks	0x7858B
#define XSOM_GenerateRuntimeArray 0x7858C
#define XSOM_ELFFile		0x7858E

#define SOM_REGISTER_CLIENT	1
#define SOM_REGISTER_LIBRARY	2
#define SOM_QUERY_GLOBAL	0
#define SOM_QUERY_CLIENT	1
#define ELFFILE_OPEN		0
#define ELFFILE_LOAD		1
#define ELFFILE_CLOSE		2
#define ELFFILE_ALLOC		3
#define ELFFILE_PUBLIC_INFO	6

/* SOManager's object information block (som_objinfo).  */
typedef struct objinfo
{
  char *text_segment;		/* where the library is, its ELF header first */
  unsigned text_size;
  char *library_data_segment;	/* its R/W segment, after the text */
  char *library_init_segment;	/* the copy each client's is made from */
  char *client_data_segment;	/* this client's copy */
  unsigned data_size;
  unsigned got_offset;
  unsigned bss_offset;
  unsigned bss_size;
  unsigned dyn_offset;
  unsigned dyn_size;
  const char *name;
  struct
  {
    unsigned type:4;
    unsigned is_armeabihf:1;
    unsigned data_seg_8byte_aligned:1;
  } flags;
} objinfo;

/* ELF, as much as is needed.  */
typedef struct { unsigned char e_ident[16]; uint16_t e_type, e_machine;
  uint32_t e_version, e_entry, e_phoff, e_shoff, e_flags;
  uint16_t e_ehsize, e_phentsize, e_phnum, e_shentsize, e_shnum, e_shstrndx;
} Ehdr;
typedef struct { uint32_t p_type, p_offset, p_vaddr, p_paddr, p_filesz,
  p_memsz, p_flags, p_align; } Phdr;
typedef struct { int32_t d_tag; uint32_t d_val; } Dyn;
typedef struct { uint32_t st_name, st_value, st_size; unsigned char st_info,
  st_other; uint16_t st_shndx; } Sym;
typedef struct { uint32_t r_offset, r_info; } Rel;

enum { DT_NULL = 0, DT_PLTRELSZ = 2, DT_HASH = 4, DT_STRTAB = 5,
  DT_SYMTAB = 6, DT_INIT = 12, DT_REL = 17, DT_RELSZ = 18, DT_JMPREL = 23,
  DT_INIT_ARRAY = 25, DT_INIT_ARRAYSZ = 27 };
enum { R_ARM_ABS32 = 2, R_ARM_GLOB_DAT = 21, R_ARM_JUMP_SLOT = 22,
  R_ARM_RELATIVE = 23 };
#define PT_LOAD 1
#define PF_W 2
#define STB_WEAK 2

typedef struct lib
{
  objinfo info;
  unsigned handle;
  uint32_t data_vaddr, data_end;	/* the R/W segment's link addresses */
  const Sym *symtab;
  const char *strtab;
  const uint32_t *hash;		/* nbucket, nchain, buckets, chains */
  uint32_t rel, relsz, jmprel, pltrelsz, init, init_array, init_arraysz;
  char *data_block;		/* malloc'd; data starts here or +4 */
} lib;

#define MAX_LIBS 8
static lib libs[MAX_LIBS];
static int nlibs_loaded;
static int registered;
static const somlink_export *exp_tab;
static size_t exp_count;

/* A GOT for the program itself: SOManager's client entry wants one (it
   uses the word at +3; the libraries' PLTs never reach it, as everything
   is bound at load).  */
static unsigned client_got[5];

/* &8038's table of GOTs as it was, and the program's own GOT (entry 0).  */
static uint32_t old_gott, prog_got;

/* SOManager's runtime array puts this program's dummy GOT at entry 0. Our
   own table instead: entry 0 the program's real GOT (when it has one), and
   at each library's index (SOManager keeps it in word 1 of the library's
   public GOT) this task's copy of that library's GOT.  */
#define GOTT_MAX 1024		/* the PIC instruction's 12-bit offset / 4 */
static uint32_t gott_table[GOTT_MAX];

static void fail (char *err, size_t len, const char *what, const char *name,
		  const _kernel_oserror *e);

static int
set_gott_table (char *err, size_t errlen)
{
  const uint32_t *som = *(const uint32_t **) 0x8038;
  gott_table[0] = prog_got ? prog_got : (som ? som[0] : 0);
  for (int i = 0; i < nlibs_loaded; i++)
    {
      const lib *l = &libs[i];
      uint32_t index = ((const uint32_t *) (l->info.library_data_segment
					    + l->info.got_offset))[1];
      if (index == 0 || index >= GOTT_MAX)
	{
	  fail (err, errlen, "SOManager gave a library index out of range:",
		l->info.name, NULL);
	  return -1;
	}
      gott_table[index] = (uint32_t) l->info.client_data_segment
			  + l->info.got_offset;
    }
  *(uint32_t *) 0x8038 = (uint32_t) gott_table;
  return 0;
}

static void
fail (char *err, size_t len, const char *what, const char *name,
      const _kernel_oserror *e)
{
  snprintf (err, len, "%s%s%s%s%s", what, name ? " " : "", name ? name : "",
	    e ? ": " : "", e ? e->errmess : "");
}

/* A link address of library L, as an address in this task: in its R/W
   segment, this task's copy; elsewhere, the shared text.  */
static uint32_t
addr_in_task (const lib *l, uint32_t vaddr)
{
  if (vaddr >= l->data_vaddr && vaddr < l->data_end)
    return (uint32_t) l->info.client_data_segment + (vaddr - l->data_vaddr);
  return (uint32_t) l->info.text_segment + vaddr;
}

/* Read-only parts of the library (symbols, strings, relocations) are read
   from the shared copy; a link address in the R/W segment (the dynamic
   section and the relocations' targets) from the public R/W copy.  */
static const void *
shared_addr (const lib *l, uint32_t vaddr)
{
  if (vaddr >= l->data_vaddr && vaddr < l->data_end)
    return l->info.library_init_segment + (vaddr - l->data_vaddr);
  return l->info.text_segment + vaddr;
}

static uint32_t
elf_hash (const char *name)
{
  uint32_t h = 0, g;
  while (*name)
    {
      h = (h << 4) + (unsigned char) *name++;
      if ((g = h & 0xf0000000u) != 0)
	h ^= g >> 24;
      h &= ~g;
    }
  return h;
}

/* A defined symbol of library L, as an address in this task, or 0.  */
static uint32_t
lib_lookup (const lib *l, const char *name, uint32_t hash)
{
  if (!l->hash)
    return 0;
  uint32_t nbucket = l->hash[0];
  const uint32_t *bucket = l->hash + 2, *chain = bucket + nbucket;
  for (uint32_t i = bucket[hash % nbucket]; i != 0; i = chain[i])
    {
      const Sym *s = &l->symtab[i];
      if (s->st_shndx != 0 && s->st_value != 0
	  && strcmp (l->strtab + s->st_name, name) == 0)
	return addr_in_task (l, s->st_value);
    }
  return 0;
}

static uint32_t
resolve (const char *name)
{
  /* The program first (a weak name it doesn't have is NULL there: then the
     libraries).  */
  for (size_t i = 0; i < exp_count; i++)
    if (exp_tab[i].addr && strcmp (exp_tab[i].name, name) == 0)
      return (uint32_t) exp_tab[i].addr;
  uint32_t h = elf_hash (name);
  for (int i = 0; i < nlibs_loaded; i++)
    {
      uint32_t a = lib_lookup (&libs[i], name, h);
      if (a)
	return a;
    }
  return 0;
}

static int
relocate (lib *l, uint32_t relv, uint32_t size, char *err, size_t errlen)
{
  const Rel *r = shared_addr (l, relv);
  for (uint32_t n = size / sizeof (Rel); n--; r++)
    {
      unsigned type = r->r_info & 0xff, symi = r->r_info >> 8;
      if (r->r_offset < l->data_vaddr || r->r_offset + 4 > l->data_end)
	{
	  snprintf (err, errlen, "%s: a relocation outside its data (&%x)",
		    l->info.name, (unsigned) r->r_offset);
	  return -1;
	}
      uint32_t *p = (uint32_t *) addr_in_task (l, r->r_offset);
      /* REL: the addend is in place, in the public copy too.  */
      uint32_t addend = *(const uint32_t *) shared_addr (l, r->r_offset);
      uint32_t s = 0;
      if (type != R_ARM_RELATIVE && symi)
	{
	  const Sym *sym = &l->symtab[symi];
	  const char *name = l->strtab + sym->st_name;
	  s = resolve (name);
	  if (!s && (sym->st_info >> 4) != STB_WEAK)
	    {
	      snprintf (err, errlen, "%s needs %s, which nothing has",
			l->info.name, name);
	      return -1;
	    }
	}
      switch (type)
	{
	case R_ARM_RELATIVE:
	  *p = addr_in_task (l, addend);
	  break;
	case R_ARM_ABS32:
	  *p = s + addend;
	  break;
	case R_ARM_GLOB_DAT:
	case R_ARM_JUMP_SLOT:
	  *p = s;
	  break;
	default:
	  snprintf (err, errlen, "%s: relocation type %u not known",
		    l->info.name, type);
	  return -1;
	}
    }
  return 0;
}

/* Find or load one library, and register this task's copy of it.  */
static int
open_lib (lib *l, const char *name, char *err, size_t errlen)
{
  _kernel_oserror *e;
  char *real = NULL;
  memset (l, 0, sizeof (*l));

  if (_swix (XSOM_ResolveSymlinks, _IN (0) | _OUT (0), name, &real) || !real)
    real = NULL;
  const char *key = real ? real : name;

  if (_swix (XSOM_HandleFromName, _IN (0) | _OUT (0), key, &l->handle))
    l->handle = 0;
  if (l->handle)
    e = _swix (XSOM_QueryObject, _INR (0, 2), l->handle, &l->info,
	       SOM_QUERY_GLOBAL);
  else
    {
      unsigned f = 0;
      e = _swix (XSOM_ELFFile, _INR (0, 1) | _OUT (0), ELFFILE_OPEN, key, &f);
      if (!e)
	e = _swix (XSOM_ELFFile, _INR (0, 1), ELFFILE_ALLOC, f);
      if (!e)
	e = _swix (XSOM_ELFFile, _INR (0, 1), ELFFILE_LOAD, f);
      if (!e)
	e = _swix (XSOM_ELFFile, _INR (0, 2), ELFFILE_PUBLIC_INFO, f,
		   &l->info);
      if (f)
	_swix (XSOM_ELFFile, _INR (0, 1), ELFFILE_CLOSE, f);
      l->handle = (unsigned) l->info.text_segment;
    }
  if (e)
    {
      fail (err, errlen, "can't load", key, e);
      return -1;
    }

  /* The R/W segment's link addresses, from the program headers.  */
  const Ehdr *eh = (const Ehdr *) l->info.text_segment;
  const Phdr *ph = (const Phdr *) (l->info.text_segment + eh->e_phoff);
  for (int i = 0; i < eh->e_phnum; i++)
    if (ph[i].p_type == PT_LOAD && (ph[i].p_flags & PF_W))
      {
	l->data_vaddr = ph[i].p_vaddr;
	l->data_end = ph[i].p_vaddr + ph[i].p_memsz;
      }
  if (!l->data_vaddr)
    {
      fail (err, errlen, "no R/W segment in", key, NULL);
      return -1;
    }

  /* This task's copy of the R/W segment: the same alignment mod 8 as in
     the file, for doubleword accesses.  */
  l->data_block = malloc (l->info.data_size + 8);
  if (!l->data_block)
    {
      fail (err, errlen, "no memory for", key, NULL);
      return -1;
    }
  char *d = l->data_block;
  if (((uintptr_t) d & 7) != (l->data_vaddr & 7))
    d += 4;
  l->info.client_data_segment = d;
  l->info.name = key;
  e = _swix (XSOM_RegisterObject, _INR (0, 2), SOM_REGISTER_LIBRARY,
	     l->handle, &l->info);
  if (e)
    {
      fail (err, errlen, "can't register", key, e);
      return -1;
    }
  /* SOManager has copied the data in and cleared the bss.  */

  const Dyn *dyn = (const Dyn *) (l->info.library_init_segment
				  + l->info.dyn_offset);
  for (; dyn->d_tag != DT_NULL; dyn++)
    switch (dyn->d_tag)
      {
      case DT_HASH: l->hash = shared_addr (l, dyn->d_val); break;
      case DT_STRTAB: l->strtab = shared_addr (l, dyn->d_val); break;
      case DT_SYMTAB: l->symtab = shared_addr (l, dyn->d_val); break;
      case DT_REL: l->rel = dyn->d_val; break;
      case DT_RELSZ: l->relsz = dyn->d_val; break;
      case DT_JMPREL: l->jmprel = dyn->d_val; break;
      case DT_PLTRELSZ: l->pltrelsz = dyn->d_val; break;
      case DT_INIT: l->init = dyn->d_val; break;
      case DT_INIT_ARRAY: l->init_array = dyn->d_val; break;
      case DT_INIT_ARRAYSZ: l->init_arraysz = dyn->d_val; break;
      }
  if (!l->hash || !l->strtab || !l->symtab)
    {
      fail (err, errlen, "no symbol table in", key, NULL);
      return -1;
    }
  return 0;
}

int
somlink_load (const char *const *names, int n,
	      const somlink_export *exports, size_t nexports,
	      char *err, size_t errlen)
{
  _kernel_oserror *e;
  if (n > MAX_LIBS)
    {
      fail (err, errlen, "too many libraries", NULL, NULL);
      return -1;
    }
  exp_tab = exports;
  exp_count = nexports;

  /* The program, as SOManager's client. Its runtime workspace is at
     &8034 in this task's application space. A program with -fPIC code of
     its own (Strada's split image) already has a table of GOTs at &8038,
     its own GOT first: that entry is kept (see set_gott_table).  */
  old_gott = *(uint32_t *) 0x8038;
  prog_got = old_gott ? *(uint32_t *) old_gott : 0;
  static objinfo client;
  memset (&client, 0, sizeof (client));
  client.text_segment = (char *) 0x8000;
  client.library_data_segment = client.library_init_segment
    = client.client_data_segment = (char *) client_got;
  client.data_size = sizeof (client_got);
  client.name = "somlink client";
  client.flags.is_armeabihf = 1;
  e = _swix (XSOM_RegisterObject, _INR (0, 2), SOM_REGISTER_CLIENT,
	     (unsigned) 0x8000, &client);
  if (e)
    {
      fail (err, errlen, "SOManager won't register this program", NULL, e);
      return -1;
    }
  registered = 1;

  for (int i = 0; i < n; i++)
    {
      if (open_lib (&libs[i], names[i], err, errlen))
	goto bad;
      nlibs_loaded = i + 1;
    }
  if ((e = _swix (XSOM_GenerateRuntimeArray, 0)) != NULL)
    {
      fail (err, errlen, "SOM_GenerateRuntimeArray", NULL, e);
      goto bad;
    }
  if (set_gott_table (err, errlen))
    goto bad;
  for (int i = 0; i < n; i++)
    {
      lib *l = &libs[i];
      if ((l->rel && relocate (l, l->rel, l->relsz, err, errlen))
	  || (l->jmprel && relocate (l, l->jmprel, l->pltrelsz, err, errlen)))
	goto bad;
    }
  /* Initialisers: the libraries named last first (they come before what
     uses them), DT_INIT then DT_INIT_ARRAY.  */
  for (int i = n - 1; i >= 0; i--)
    {
      lib *l = &libs[i];
      if (l->init)
	((void (*) (void)) addr_in_task (l, l->init)) ();
      const uint32_t *arr = (const uint32_t *) addr_in_task (l, l->init_array);
      for (uint32_t k = 0; l->init_array && k < l->init_arraysz / 4; k++)
	if (arr[k] && arr[k] != 0xffffffffu)
	  ((void (*) (void)) arr[k]) ();
    }
  return 0;

bad:
  somlink_exit ();
  return -1;
}

void *
somlink_sym (const char *name)
{
  uint32_t h = elf_hash (name);
  for (int i = 0; i < nlibs_loaded; i++)
    {
      uint32_t a = lib_lookup (&libs[i], name, h);
      if (a)
	return (void *) a;
    }
  return NULL;
}

void
somlink_exit (void)
{
  if (registered)
    {
      registered = 0;
      _swix (XSOM_DeregisterClient, 0);
      /* The program's own -fPIC code may still run on the way out: its
	 entry stays where it was.  */
      if (old_gott)
	*(uint32_t *) 0x8038 = old_gott;
    }
}

/* The generated stubs (somlink-stubs.S): a slot for each library function
   the program calls, and its name.  */
extern void *somlink_slots[] __attribute__ ((weak));
extern const char *const somlink_slot_names[] __attribute__ ((weak));
extern const unsigned somlink_nslots __attribute__ ((weak));

/* A stub's slot before the libraries are bound, or for a function they
   don't have.  */
void
somlink_unbound (void)
{
  static const _kernel_oserror e = { 0, "A !MesaLibs function was called"
				     " before the libraries were loaded" };
  _swix (OS_GenerateError, _IN (0), &e);
}

int
somlink_bind_stubs (char *err, size_t errlen)
{
  if (!&somlink_nslots)
    return 0;
  for (unsigned i = 0; i < somlink_nslots; i++)
    {
      void *a = somlink_sym (somlink_slot_names[i]);
      if (!a)
	{
	  snprintf (err, errlen, "!MesaLibs has no %s", somlink_slot_names[i]);
	  return -1;
	}
      somlink_slots[i] = a;
    }
  return 0;
}
