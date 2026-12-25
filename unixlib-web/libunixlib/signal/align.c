/* Unaligned loads and stores, done a byte at a time after the fault.

   2026 (web58, Strada on the i.MX6): RISC OS on the ARMX6 runs with
   alignment faults on (SCTLR.A set), where the Pi's RISC OS lets ARMv7
   do unaligned word and halfword accesses.  WebKit and the libraries
   under it were written for ARMv7 Linux, where the kernel lets them too,
   so the odd one (a 16-bit store at an odd address in WebKit's content
   blocker compiler) ended the program there.

   This does such an access the slow way and carries on after it, for a
   thread on core 0 (from the error handler: __ul_exception_from_error)
   and for one on another core (MWC's fault entry: __ul_mwc_worker_fault).
   It only takes an access whose address is not a multiple of its size:
   any other fault goes on to the signal as before.  Where unaligned
   accesses are allowed (the Pi) nothing ever comes here.

   Handled: LDR, STR, LDRH, STRH, LDRSH and their unprivileged forms, in
   ARM and Thumb code, every addressing mode.  Not: LDRD, STRD, LDM, STM,
   LDREX and the like, VLDR, VSTR, VLDM and VSTM, which need word
   alignment on every ARMv7 (the Pi too, so they aren't seen), nor the
   NEON element loads and stores (VLD1 etc.): see __ul_align_fix.

   Each place (the instruction's address) is counted; __ul_align_report
   lists them, at exit and after a fatal signal, so they can be fixed in
   the source.

   Copyright (c) 2026 Andrew Youll.  */

#include <stdio.h>
#include <stdint.h>
#include <string.h>


#include "align.h"

#define SITES 512		/* a power of two */

static struct
{
  unsigned int pc;
  unsigned int count;
  /* (web63) the first fix's instruction (ARM word, or Thumb hw1 << 16 |
     hw2), address, size and direction, to name the code in the report */
  unsigned int insn;
  unsigned int addr;
  unsigned char size;
  unsigned char load;
  /* (web64) the code round it: 16 bytes before the instruction, 16 from it */
  unsigned char code[32];
} sites[SITES];

static unsigned int fixed_total;
static unsigned int sites_lost;		/* places past a full table */
static unsigned int declined;		/* faults at unaligned addresses
					   left alone (IT block, ...)  */
static unsigned int declined_pc;

/* Count one fix at PC.  Safe from any core at once (atomics only).  */
static void
note (unsigned int pc, unsigned int insn, unsigned int addr,
      unsigned int size, int load)
{
  __atomic_add_fetch (&fixed_total, 1, __ATOMIC_RELAXED);
  unsigned int h = ((pc >> 1) * 2654435761u) >> 23;
  for (int i = 0; i < 32; i++)
    {
      unsigned int k = (h + i) & (SITES - 1);
      unsigned int p = __atomic_load_n (&sites[k].pc, __ATOMIC_ACQUIRE);
      if (p == 0)
	{
	  unsigned int z = 0;
	  if (__atomic_compare_exchange_n (&sites[k].pc, &z, pc, 0,
					   __ATOMIC_ACQ_REL,
					   __ATOMIC_ACQUIRE))
	    {
	      p = pc;
	      sites[k].insn = insn;
	      sites[k].addr = addr;
	      sites[k].size = size;
	      sites[k].load = load;
	      memcpy (sites[k].code, (const void *) ((pc & ~1u) - 16), 32);
	    }
	  else
	    p = z;
	}
      if (p == pc)
	{
	  __atomic_add_fetch (&sites[k].count, 1, __ATOMIC_RELAXED);
	  return;
	}
    }
  __atomic_add_fetch (&sites_lost, 1, __ATOMIC_RELAXED);
}

void
__ul_align_report (void)
{
  unsigned int total = __atomic_load_n (&fixed_total, __ATOMIC_RELAXED);
  unsigned int dec = __atomic_load_n (&declined, __ATOMIC_RELAXED);
  if (total == 0 && dec == 0)
    return;
  int n = 0;
  for (int k = 0; k < SITES; k++)
    if (sites[k].pc)
      n++;
  fprintf (stderr, "\nUnixLib: %u unaligned accesses done a byte at a "
	   "time, at %d places%s (the program's own addresses, most first):\n",
	   total, n, sites_lost ? " and more" : "");
  /* Most first, at most 64: a selection each time round (n is small).  */
  static unsigned char shown[SITES];
  memset (shown, 0, sizeof (shown));
  for (int line = 0; line < 64 && line < n; line++)
    {
      int best = -1;
      for (int k = 0; k < SITES; k++)
	if (sites[k].pc && !shown[k]
	    && (best < 0 || sites[k].count > sites[best].count))
	  best = k;
      if (best < 0)
	break;
      shown[best] = 1;
      fprintf (stderr, "  &%08X %u  %s%u at &%08X, instruction &%08X\n",
	       sites[best].pc, sites[best].count,
	       sites[best].load ? "load" : "store", sites[best].size * 8,
	       sites[best].addr, sites[best].insn);
      if (line < 16)
	{
	  fputs ("    code", stderr);
	  for (int b = 0; b < 32; b++)
	    fprintf (stderr, "%s%02X", b == 16 ? " | " : " ", sites[best].code[b]);
	  fputc ('\n', stderr);
	}
    }
  if (dec)
    fprintf (stderr, "UnixLib: %u unaligned accesses not done (the last at "
	     "&%08X)\n", dec, declined_pc);
  fputc ('\n', stderr);
}

/* The value of register N as an operand: the pc reads 8 (ARM) or 4
   (Thumb) ahead.  */
static inline unsigned int
reg (const unsigned int *r, unsigned int n, int thumb)
{
  return n == 15 ? r[15] + (thumb ? 4 : 8) : r[n];
}

static unsigned int
shift_imm (unsigned int v, unsigned int type, unsigned int sh,
	   unsigned int cpsr)
{
  switch (type)
    {
    case 0:
      return v << sh;
    case 1:
      return sh ? v >> sh : 0;
    case 2:
      return sh ? (unsigned int) ((int) v >> sh)
		: (unsigned int) ((int) v >> 31);
    default:
      return sh ? (v >> sh) | (v << (32 - sh))
		: ((cpsr & 0x20000000u) << 2) | (v >> 1);	/* RRX */
    }
}

/* Bytes, so that nothing here can fault for alignment itself.  A fault
   for any other reason (a page not there) is an ordinary one, nested.  */
static unsigned int
load (unsigned int addr, int size, int sign)
{
  const volatile unsigned char *p = (const volatile unsigned char *) addr;
  unsigned int v = p[0] | (p[1] << 8);
  if (size == 4)
    v |= (p[2] << 16) | ((unsigned int) p[3] << 24);
  else if (sign)
    v = (unsigned int) (int) (short) v;
  return v;
}

static void
store (unsigned int addr, int size, unsigned int v)
{
  volatile unsigned char *p = (volatile unsigned char *) addr;
  p[0] = v;
  p[1] = v >> 8;
  if (size == 4)
    {
      p[2] = v >> 16;
      p[3] = v >> 24;
    }
}

/* A decoded access.  */
struct acc
{
  int ok;
  int size;			/* 2 or 4 */
  int load, sign;
  unsigned int rt, rn;
  unsigned int addr;		/* the address accessed */
  int wback;
  unsigned int new_rn;
  unsigned int ilen;		/* the instruction's length */
};

static void
decode_arm (const unsigned int *r, unsigned int insn, struct acc *a)
{
  unsigned int rn = (insn >> 16) & 15, rt = (insn >> 12) & 15;
  int p = (insn >> 24) & 1, u = (insn >> 23) & 1, w = (insn >> 21) & 1;
  int l = (insn >> 20) & 1;
  unsigned int base = reg (r, rn, 0), off;
  a->ilen = 4;
  if ((insn >> 28) == 15)
    return;
  if (((insn >> 26) & 3) == 1)
    {
      /* LDR/STR (word; B, bit 22, is a byte access: never unaligned).  */
      if (insn & (1u << 22))
	return;
      if (insn & (1u << 25))
	{
	  if (insn & 0x10)
	    return;		/* media instructions */
	  off = shift_imm (reg (r, insn & 15, 0), (insn >> 5) & 3,
			   (insn >> 7) & 31, r[16]);
	}
      else
	off = insn & 0xfff;
      a->size = 4;
      a->sign = 0;
    }
  else if (((insn >> 25) & 7) == 0 && (insn & 0x90) == 0x90
	   && (insn & 0x60) != 0)
    {
      unsigned int sh = (insn >> 5) & 3;
      /* 01 LDRH/STRH; 10 LDRSB (L) / LDRD; 11 LDRSH (L) / STRD.  */
      if (sh == 1)
	a->sign = 0;
      else if (sh == 3 && l)
	a->sign = 1;
      else
	return;
      a->size = 2;
      off = (insn & (1u << 22)) ? ((insn >> 4) & 0xf0) | (insn & 15)
				: reg (r, insn & 15, 0);
    }
  else
    return;
  unsigned int offaddr = u ? base + off : base - off;
  a->addr = p ? offaddr : base;
  a->wback = !p || w;
  a->new_rn = offaddr;
  a->load = l;
  a->rt = rt;
  a->rn = rn;
  a->ok = 1;
}

static void
decode_thumb (const unsigned int *r, unsigned int hw1, unsigned int hw2,
	      struct acc *a)
{
  if ((hw1 >> 11) >= 0x1d)
    {
      /* 32-bit.  Load/store single: 1111 100S U sz L Rn.  */
      a->ilen = 4;
      if ((hw1 & 0xfe00) != 0xf800)
	return;
      unsigned int size = (hw1 >> 5) & 3, s = (hw1 >> 8) & 1;
      unsigned int l = (hw1 >> 4) & 1, rn = hw1 & 15, rt = hw2 >> 12;
      if (size == 0 || size == 3 || (size == 2 && s) || (s && !l))
	return;
      a->size = size == 1 ? 2 : 4;
      a->sign = s;
      a->load = l;
      a->rt = rt;
      a->rn = rn;
      if (rt == 15)
	return;		/* PLD and the like, or a load to the pc */
      if (rn == 15)
	{
	  if (!l)
	    return;
	  unsigned int base = (r[15] + 4) & ~3u, imm = hw2 & 0xfff;
	  a->addr = (hw1 & 0x80) ? base + imm : base - imm;
	  a->wback = 0;
	}
      else if (hw1 & 0x80)
	{
	  a->addr = r[rn] + (hw2 & 0xfff);
	  a->wback = 0;
	}
      else if (hw2 & 0x800)
	{
	  unsigned int imm = hw2 & 0xff;
	  int p = (hw2 >> 10) & 1, u = (hw2 >> 9) & 1, w = (hw2 >> 8) & 1;
	  if (!p && !w)
	    return;
	  unsigned int offaddr = u ? r[rn] + imm : r[rn] - imm;
	  a->addr = p ? offaddr : r[rn];
	  a->wback = w;
	  a->new_rn = offaddr;
	}
      else if ((hw2 & 0xfc0) == 0)
	{
	  unsigned int rm = hw2 & 15;
	  if (rm == 13 || rm == 15)
	    return;
	  a->addr = r[rn] + (r[rm] << ((hw2 >> 4) & 3));
	  a->wback = 0;
	}
      else
	return;
      a->ok = 1;
      return;
    }
  /* 16-bit.  */
  a->ilen = 2;
  a->wback = 0;
  a->sign = 0;
  unsigned int rt = hw1 & 7, rn = (hw1 >> 3) & 7;
  switch (hw1 >> 12)
    {
    case 5:			/* 0101 opB Rm Rn Rt */
      {
	unsigned int rm = (hw1 >> 6) & 7;
	switch ((hw1 >> 9) & 7)
	  {
	  case 0: a->size = 4; a->load = 0; break;		/* STR */
	  case 1: a->size = 2; a->load = 0; break;		/* STRH */
	  case 4: a->size = 4; a->load = 1; break;		/* LDR */
	  case 5: a->size = 2; a->load = 1; break;		/* LDRH */
	  case 7: a->size = 2; a->load = 1; a->sign = 1; break; /* LDRSH */
	  default: return;					/* bytes */
	  }
	a->addr = r[rn] + r[rm];
	break;
      }
    case 6:			/* 0110 L imm5 Rn Rt: STR/LDR */
      a->size = 4;
      a->load = (hw1 >> 11) & 1;
      a->addr = r[rn] + ((hw1 >> 6) & 31) * 4;
      break;
    case 8:			/* 1000 L imm5 Rn Rt: STRH/LDRH */
      a->size = 2;
      a->load = (hw1 >> 11) & 1;
      a->addr = r[rn] + ((hw1 >> 6) & 31) * 2;
      break;
    case 9:			/* 1001 L Rt imm8: SP-relative */
      a->size = 4;
      a->load = (hw1 >> 11) & 1;
      rt = (hw1 >> 8) & 7;
      rn = 13;
      a->addr = r[13] + (hw1 & 0xff) * 4;
      break;
    default:
      return;
    }
  a->rt = rt;
  a->rn = rn;
  a->ok = 1;
}

/* The IT state after one instruction (ARM ARM ITAdvance).  */
static unsigned int
it_advance (unsigned int cpsr)
{
  unsigned int it = ((cpsr >> 25) & 3) | ((cpsr >> 8) & 0xfc);
  if ((it & 7) == 0)
    it = 0;
  else
    it = (it & 0xe0) | ((it << 1) & 0x1f);
  return (cpsr & ~0x0600fc00u) | ((it & 3) << 25) | ((it & 0xfc) << 8);
}

int
__ul_align_fix (unsigned int *r, int it_restorable)
{
  unsigned int pc = r[15], cpsr = r[16];
  int thumb = (cpsr & 0x20) != 0;
  struct acc a;
  memset (&a, 0, sizeof (a));
  /* A data abort: the instruction itself was fetched, so it can be read
     (the caller makes sure of that for other faults).  */
  unsigned int insn;
  if (thumb)
    {
      const unsigned short *h = (const unsigned short *) pc;
      unsigned int hw1 = h[0], hw2 = (hw1 >> 11) >= 0x1d ? h[1] : 0;
      insn = hw1 << 16 | hw2;
      decode_thumb (r, hw1, hw2, &a);
    }
  else
    {
      insn = *(const unsigned int *) pc;
      decode_arm (r, insn, &a);
    }
  if (!a.ok || (a.addr & (a.size - 1)) == 0)
    return 0;			/* not ours: some other fault */
  unsigned int next = thumb ? it_advance (cpsr) : cpsr;
  if (thumb && !it_restorable && (next & 0x0600fc00u))
    {
      /* More of an IT block to come, and the way back can't set the IT
	 bits (core 0's): those would run unconditionally.  Left to the
	 signal; GCC's -mrestrict-it never makes these.  */
      __atomic_add_fetch (&declined, 1, __ATOMIC_RELAXED);
      declined_pc = pc;
      return 0;
    }
  if (a.load && a.wback && a.rt == a.rn)
    return 0;			/* UNPREDICTABLE */
  if (a.load)
    {
      unsigned int v = load (a.addr, a.size, a.sign);
      if (a.wback)
	r[a.rn] = a.new_rn;
      r[a.rt] = v;
    }
  else
    {
      store (a.addr, a.size, reg (r, a.rt, thumb));
      if (a.wback)
	r[a.rn] = a.new_rn;
    }
  r[15] = pc + a.ilen;
  r[16] = next;
  note (pc, insn, a.addr, a.size, a.load);
  return 1;
}
