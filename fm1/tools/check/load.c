#include <stdio.h>
#include <stdlib.h>
#include "../../app/dsp.h"
int main(int c,char**v){int e=atoi(v[1]),p=atoi(v[2]),nn=atoi(v[3]),nb=atoi(v[4]),i,b;float L[256],R[256];int ch[6]={48,55,60,63,67,70};
const preset_t*t=e==0?OR_PRESET:e==1?MO_PRESET:e==2?WO_PRESET:ZI_PRESET;dsp_init();dsp_set(e,t[p].v,1);dsp_render(L,R,256);for(i=0;i<nn;i++)dsp_midi(0x90,ch[i],100);for(b=0;b<nb;b++)dsp_render(L,R,256);printf("%s v%d\n",t[p].name,dsp_view.voices);return 0;}
