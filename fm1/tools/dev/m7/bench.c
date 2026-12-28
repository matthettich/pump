/* Every preset's work a block of 256 on a Cortex-M7, for run.sh. qemu counts instructions, not cycles: one a nanosecond of its
 * own time (-icount shift=0), 40 a tick of the board's 25 MHz SysTick */
#include "../../../app/dsp.c"
#include "../../check/cores.h"
#include <stdio.h>
#include <string.h>
#include <stdint.h>
extern uint32_t _sd,_ed,_ld,_sb,_eb; int main(void); extern void initialise_monitor_handles(void); void exit(int);
void Boot(void){uint32_t*s=&_ld,*d=&_sd;while(d<&_ed)*d++=*s++;for(d=&_sb;d<&_eb;)*d++=0;initialise_monitor_handles();main();exit(0);}
__attribute__((naked)) void Reset(void){__asm volatile("movw r0,#0xED88\n movt r0,#0xE000\n ldr r1,[r0]\n orr r1,r1,#0xF00000\n str r1,[r0]\n dsb\n isb\n b Boot");}
void Fault(void){printf("FAULT\n");exit(1);}
__attribute__((section(".v"),used)) const void*const vec[16]={(void*)0x20400000,Reset,Fault,Fault,Fault,Fault,Fault};
#define ST_CTRL (*(volatile uint32_t*)0xE000E010)
#define ST_LOAD (*(volatile uint32_t*)0xE000E014)
#define ST_VAL (*(volatile uint32_t*)0xE000E018)
static const preset_t *const T[NENG]={OR_PRESET,MO_PRESET,WO_PRESET,ZI_PRESET,CO_PRESET,AC_PRESET,OL_PRESET,GS_PRESET};
static const int N[NENG]={OR_NPRESET,MO_NPRESET,WO_NPRESET,ZI_NPRESET,CO_NPRESET,AC_NPRESET,OL_NPRESET,GS_NPRESET};
static const char*const EN[NENG]={"ORBIT","MODAL","WOB","ZIP","COIL","ACID","OPL","GLOSS"};
static float x[512];
static uint32_t avg,most;
static void meas(int n){int i;uint32_t tot=0;most=0;for(i=0;i<n;i++){uint32_t a=ST_VAL,b;dsp_render(x,x+256,256);b=ST_VAL;a=(a-b)&0xFFFFFF;tot+=a;if(a>most)most=a;}avg=tot/n;}
int main(void){int e,p,v,i;ST_LOAD=0xFFFFFF;ST_VAL=0;ST_CTRL=5;
 {uint32_t a=ST_VAL,b;for(i=0;i<100000;i++)__asm volatile("nop\nnop\nnop\nnop\nnop\nnop\nnop\nnop");b=ST_VAL;printf("cal %lu ticks for 800000 nops and the loop\n",(unsigned long)((a-b)&0xFFFFFF));}
 dsp_init();meas(20);printf("idle,0,-,0,%lu,%lu\n",(unsigned long)avg,(unsigned long)most);
 for(e=0;e<NENG;e++)for(p=0;p<N[e];p++){dsp_set(e,T[e][p].v,1);for(i=0;i<12;i++)dsp_render(x,x+256,256);
  v=e==ENG_WOB||e==ENG_ACID?1:4;for(i=0;i<v;i++)dsp_key(48+4*i,110);meas(60);
  printf("%s,%d,%s,%d,%lu,%lu\n",EN[e],p,T[e][p].name,(int)dsp_view.voices,(unsigned long)avg,(unsigned long)most);
  dsp_panic();for(i=0;i<4;i++)dsp_render(x,x+256,256);}
 return 0;}
void _fini(void){} void _init(void){}
