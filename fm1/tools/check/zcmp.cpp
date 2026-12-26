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

int main(int c,char**v){int NN=48;dsp_init();double S1=0,S2=0;
 for(int p=0;p<ZI_NPRESET;p++){float val[MAXP];for(int i=0;i<MAXP;i++)val[i]=i<ZI_NP?ZI_PRESET[p].v[i]:0;
  val[ZI_ATTACK]=1;val[ZI_RELEASE]=5;
  for(int i=0;i<ZI_NP;i++)psyn_stage()[i]=val[i];int h=psyn_new(19,44100);float L[256],R[256];dsp_panic();dsp_set(3,val,1);for(int k=0;k<4;k++)dsp_render(L,R,256);
  double b[3][24]={{0}},e[3]={0};
  for(int n=0;n<NN;n++){V A,B;psyn_midi(h,0,0x90,48,100);dsp_midi(0x90,48,100);dsp_render(L,R,256);
   for(int k=0;k<34;k++){psyn_process(h,256);dsp_render(L,R,256);if(k<1)continue;for(int i=0;i<256;i++){A.push_back(psyn_out(0)[i]);B.push_back(L[i]);}}
   psyn_midi(h,0,0xB0,120,0);dsp_midi(0xB0,120,0);psyn_process(h,256);dsp_render(L,R,256);
   double x[24];int w=n&1;bands(A,x);for(int k=0;k<24;k++)b[w][k]+=x[k];for(float f:A)e[w]+=f*f;bands(B,x);for(int k=0;k<24;k++)b[2][k]+=x[k];for(float f:B)e[2]+=f*f;}
  psyn_free(h);double d1=0,d2=0,mx=0;int n=0;for(int k=0;k<24;k++)mx=std::max(mx,b[0][k]+b[1][k]);
  if(c>1){for(int k=0;k<24;k++)printf("%5.1f",10*log10(b[2][k]/(b[0][k]+b[1][k])));puts("");}
  for(int k=0;k<24;k++)if(b[0][k]+b[1][k]>mx*1e-4){d1+=fabs(10*log10(b[2][k]/(b[0][k]+b[1][k])));d2+=fabs(10*log10(b[1][k]/b[0][k]));n++;}
  S1+=d1/n;S2+=d2/n;printf("%-22s level %+5.1f  tone vs plugin %4.1f  plugin vs itself %4.1f\n",ZI_PRESET[p].name,10*log10(e[2]/(e[0]+e[1])),d1/n,d2/n);}
 printf("== mean %.2f itself %.2f\n",S1/ZI_NPRESET,S2/ZI_NPRESET);}
