#include <stdio.h>
#include <stdint.h>
#include "align.h"
extern char t_t_0_i[];
static unsigned char b[64];
static unsigned itbits(unsigned it){ return ((it&3)<<25)|((it&0xfc)<<8); }
static unsigned getit(unsigned c){ return ((c>>25)&3)|((c>>8)&0xfc); }
int main(void){ int f=0; unsigned r[17];
 #define SET(it) do{ for(int k=0;k<17;k++) r[k]=0; r[0]=(unsigned)(uintptr_t)b+1; r[15]=(unsigned)(uintptr_t)t_t_0_i&~1u; r[16]=0x30|0x40000000|itbits(it);}while(0)
 SET(0x04); if(__ul_align_fix(r,0)!=0){puts("FAIL decline");f++;}
 SET(0x04); if(__ul_align_fix(r,1)!=1||getit(r[16])!=0x08){printf("FAIL adv %x\n",getit(r[16]));f++;}
 SET(0x08); if(__ul_align_fix(r,0)!=1||getit(r[16])!=0){printf("FAIL last %x\n",getit(r[16]));f++;}
 printf("it tests failed %d\n",f); return f; }
