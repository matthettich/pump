/* A sum of every preset's samples and of what the screen reads, dry and with effects, a line each: compare two versions' output.
 * gcc -O2 -w -DPLAT_HOST -I$FM1_BASE/include same.c ../../app/zip_frames.c -lm */
#include "../../app/dsp.c"
#include "cores.h"
#include <stdio.h>
#include <string.h>
#include <stddef.h>
static uint64_t H; static void h(const void*p,int n){const unsigned char*b=p;while(n--)H=(H^*b++)*1099511628211ull;}
int main(){static const preset_t*const T[NENG]={OR_PRESET,MO_PRESET,WO_PRESET,ZI_PRESET,CO_PRESET,AC_PRESET,OL_PRESET,GS_PRESET};static const int N[NENG]={OR_NPRESET,MO_NPRESET,WO_NPRESET,ZI_NPRESET,CO_NPRESET,AC_NPRESET,OL_NPRESET,GS_NPRESET};
int e,p,b,i,w;static float x[512];dsp_init();for(e=0;e<NENG;e++)for(p=0;p<N[e];p++){H=14695981039346656037ull;for(w=0;w<2;w++){dsp_set(e,T[e][p].v,1);if(w){dsp_fx[FX_MIX]=40;dsp_fx[FX_VERB]=40;dsp_fx[FX_FLANGE]=30;}else dsp_fx[FX_MIX]=dsp_fx[FX_VERB]=dsp_fx[FX_FLANGE]=0;
for(b=0;b<260;b++){static const int K[6]={36,48,55,60,67,91};if(b%60==8)for(i=0;i<(w?3:6);i++)dsp_midi(0x90,K[i],100-9*i);if(b%60==40)for(i=0;i<6;i++)dsp_midi(0x80,K[i],0);dsp_render(x,x+256,256);h(x,sizeof x);h((void*)&dsp_view,offsetof(dsp_view_t,oset)+sizeof dsp_view.oset);}}printf("%d.%d %016llx\n",e,p,(unsigned long long)H);}return 0;}
