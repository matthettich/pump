/* the FM-1's half of acmp.cpp */
#include "../../app/dsp.c"
#include "cores.h"
int fm_np(void){return AC_NPRESET;} const char*fm_nm(int p){return AC_PRESET[p].name;} float fm_v(int p,int i){return AC_PRESET[p].v[i];}
void fm_go(int p,float*o,int n,const int*ev,int ne){float A[256],B[256];dsp_init();dsp_set(ENG_ACID,AC_PRESET[p].v,1);dsp_render(A,B,256);
 for(int i=0;i+256<=n;i+=256){for(int k=0;k<ne;k++)if(ev[3*k]>=i&&ev[3*k]<i+256){int q=ev[3*k+1];dsp_midi(q<0?0x80:0x90,q<0?-q:q,ev[3*k+2]);}dsp_render(A,B,256);for(int j=0;j<256;j++)o[i+j]=A[j];}}
