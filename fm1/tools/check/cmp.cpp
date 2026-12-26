#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <vector>
#include <complex>
#include <algorithm>
extern "C"{int psyn_new(int,double);float*psyn_stage();void psyn_free(int);void psyn_midi(int,int,int,int,int);void psyn_process(int,int);float*psyn_out(int);void psyn_tempo(int,double);
#include "../../app/dsp.h"
}
typedef std::vector<float> V;
static const int NB=170; // 256-blocks: ~1 s on 170
static void bands(const V&x,double*b){const int N=8192;for(int i=0;i<24;i++)b[i]=0;
 for(size_t o=0;o+N<=x.size();o+=N/2){std::vector<std::complex<double>>a(N);for(int i=0;i<N;i++)a[i]=x[o+i]*(0.5-0.5*cos(2*M_PI*i/N));
  for(int i=1,j=0;i<N;i++){int bit=N>>1;for(;j&bit;bit>>=1)j^=bit;j^=bit;if(i<j)std::swap(a[i],a[j]);}
  for(int l=2;l<=N;l<<=1){auto w=std::polar(1.0,-2*M_PI/l);for(int i=0;i<N;i+=l){std::complex<double>q=1;for(int k=0;k<l/2;k++){auto u=a[i+k],v=a[i+k+l/2]*q;a[i+k]=u+v;a[i+k+l/2]=u-v;q*=w;}}}
  for(int i=2;i<N/2;i++){double f=i*44100.0/N;int k=(int)(2.6*log2(f/30));if(k>=0&&k<24)b[k]+=std::norm(a[i]);}}}
int main(int c,char**v){
 int only=c>1?atoi(v[1]):-1,quiet=c>2;const int id[4]={3,15,12,19},np[4]={OR_NPRESET,MO_NPRESET,WO_NPRESET,ZI_NPRESET},nparam[4]={OR_NP,MO_NP,WO_NP,ZI_NP};const preset_t*pr[4]={OR_PRESET,MO_PRESET,WO_PRESET,ZI_PRESET};const char*en[4]={"ORBIT","MODAL","WOB","ZIP"};
 dsp_init();int chord[4]={48,55,60,63};
 for(int e=0;e<4;e++){ if(only>=0&&e!=only)continue;double worst=0,sum=0;
  for(int p=0;p<np[e];p++){float val[MAXP];for(int i=0;i<MAXP;i++)val[i]=i<nparam[e]?pr[e][p].v[i]:0;
   V A,B;int nn=e==2?1:3;
   for(int i=0;i<nparam[e];i++)psyn_stage()[i]=val[i];int h=psyn_new(id[e],44100);
   dsp_panic();float L[256],R[256];for(int k=0;k<4;k++)dsp_render(L,R,256);dsp_set(e,val,1);for(int k=0;k<3;k++)dsp_render(L,R,256);
   for(int b=0;b<NB*2;b++){for(int i=0;i<nn;i++){if(b==0){psyn_midi(h,0,0x90,chord[i],100);dsp_midi(0x90,chord[i],100);}if(b==NB*3/2){psyn_midi(h,0,0x80,chord[i],0);dsp_midi(0x80,chord[i],0);}}
     psyn_process(h,256);dsp_render(L,R,256);for(int i=0;i<256;i++){A.push_back(.5f*(psyn_out(0)[i]+psyn_out(1)[i]));B.push_back(.5f*(L[i]+R[i]));}}
   psyn_free(h);double ea=0,eb=0;bool bad=false;for(size_t i=0;i<A.size();i++){ea+=A[i]*A[i];eb+=B[i]*B[i];if(!std::isfinite(B[i]))bad=true;}
   double ba[24],bb[24],mx=0;bands(A,ba);bands(B,bb);for(double x:ba)mx=std::max(mx,x);double d=0;int n=0;for(int k=0;k<24;k++)if(ba[k]>mx*1e-4){d+=fabs(10*log10((bb[k]+1e-30)/ba[k]));n++;}
   double lev=10*log10((eb+1e-20)/(ea+1e-20));d/=n;if(getenv("BANDS")){for(int k=0;k<24;k++)printf("%5.1f",10*log10((bb[k]+1e-30)/(ba[k]+1e-30)));puts("");}sum+=d;worst=std::max(worst,d);
   if(!quiet)printf("%-6s %-22s plugin %6.1f dB  level diff %+5.1f  tone diff %4.1f dB %s\n",en[e],pr[e][p].name,10*log10(ea/A.size()+1e-20),lev,d,bad?"NAN":"");}
  printf("== %s mean tone diff %.2f worst %.2f\n",en[e],sum/np[e],worst);}
}
