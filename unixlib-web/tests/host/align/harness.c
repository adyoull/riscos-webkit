#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "align.h"
#include "tests.h"
static unsigned char buf[8192] __attribute__((aligned(64)));
static void init(void){ for (int i=0;i<(int)sizeof buf;i++) buf[i]=(unsigned char)(i*37+11); }
int main(void){
  int fails=0, n=sizeof T/sizeof T[0];
  for (int t=0;t<n;t++){
    unsigned base[14], nat[14], emu[17];
    for (int k=0;k<13;k++) base[k]=0x11111111u*(k+1);
    base[0]=(unsigned)(uintptr_t)buf+0x401; base[8]=(unsigned)(uintptr_t)buf+0x803;
    base[1]=0xCAFEBABE; base[9]=0x8BADF00D; base[2]=6; base[4]=0x0c; base[3]=0x55;
    unsigned flags = strstr(T[t].name,"teq") ? 0x40000000u : 0;
    base[13]=flags;
    init(); memcpy(nat,base,sizeof nat); T[t].f(nat);
    unsigned char m1[sizeof buf]; memcpy(m1,buf,sizeof buf);
    init(); memcpy(emu,base,13*4); emu[13]=0xdead; emu[14]=0xbeef;
    unsigned pc=(unsigned)(uintptr_t)T[t].i & ~1u;
    emu[15]=pc; emu[16]=(T[t].thumb?0x30:0x10)|flags;
    int r=__ul_align_fix(emu,1);
    int bad = r!=1 || memcmp(nat,emu,13*4) || memcmp(m1,buf,sizeof buf);
    unsigned exp_len = T[t].thumb ? ((((*(unsigned short*)pc)>>11)>=0x1d)?4:2) : 4;
    if (r==1 && emu[15]!=pc+exp_len) bad=1;
    if (bad){ fails++; printf("FAIL %-32s r=%d", T[t].name, r);
      for(int k=0;k<13;k++) if(nat[k]!=emu[k]) printf(" r%d nat %08x emu %08x",k,nat[k],emu[k]);
      if (memcmp(m1,buf,sizeof buf)) printf(" memory differs");
      printf("\n"); }
  }
  /* aligned: must decline */
  { unsigned e[17]={0}; e[0]=(unsigned)(uintptr_t)buf+0x3fe; e[15]=(unsigned)(uintptr_t)T[0].i; e[16]=0x10;
    if (__ul_align_fix(e,1)!=0){ printf("FAIL aligned not declined\n"); fails++; } }
  __ul_align_report();
  printf("%d tests, %d failed\n", n, fails); return fails!=0;
}
