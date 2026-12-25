// g++ -std=c++17 -O2 -w -I<pump>/common -I<pump>/plugins ccmp.cpp dsp.o zip_frames.o pffft.o -lpthread; ./ccmp [takes] [preset] [wav name]
// pump's COIL beside the FM-1 one: level, tone (log-band spectrum), pitch, decay, for each preset and note
#include "coil/CoilEngine.hpp"
#include "dsp/FFT.hpp"
#include <cstdio>
#include <cstring>
extern "C" {
#include "../../app/dsp.h"
}
using namespace pump; using namespace pump::coil; typedef std::vector<float> V;
static const double sr=44100; static int tk=0;
static void ref(const float*p,int note,int off,V&L,V&R){ static Engine*e=nullptr; delete e; e=new Engine; Settings s; s.model=(int)p[kModel];s.tension=p[kTension];s.drip=p[kDrip];s.decay=p[kDecay];s.release=p[kRelease];s.harmonic=p[kHarmonic]*.01;s.spread=p[kSpread]*.01;s.wobble=p[kWobble]*.01;s.tone=p[kTone]*.01;s.excite=p[kExcite]*.01;s.tank=0;s.grit=p[kGrit];s.width=p[kWidth]*.01;s.octave=(int)p[kOctave];s.velocity=p[kVelocity]*.01;s.volumeDb=p[kVolume]-5;s.voices=8;
 e->setSettings(s); e->prepare(sr,256); { V z(256),y(256); for(int t=0;t<tk;t++){ synth::Midi m[2]={{0,0x90,(uint8_t)(20+t),1},{1,0xB0,120,0}}; e->process(nullptr,nullptr,z.data(),y.data(),256,m,2); } for(int i=0;i<700;i++)e->process(nullptr,nullptr,z.data(),y.data(),256,nullptr,0);} for(size_t i=0;i<L.size();i+=256){ synth::Midi m[2]; int n=0; if(i==0)m[n++]={0,0x90,(uint8_t)note,100}; if((int)i<=off&&off<(int)i+256)m[n++]={(uint32_t)(off-i),0x80,(uint8_t)note,0}; e->process(nullptr,nullptr,&L[i],&R[i],256,m,n);} }
static void ours(const float*p,int note,int off,V&L,V&R){ float v[MAXP]={}; for(int i=0;i<CO_NP;i++)v[i]=p[i]; v[CO_VOICES]=4; float a[256],b[256]; dsp_panic(); dsp_set(ENG_COIL,v,1); for(int i=0;i<30;i++)dsp_render(a,b,256); dsp_midi(0x90,note,100); for(size_t i=0;i<L.size();i+=32){ if((int)i==off/32*32)dsp_midi(0x80,note,0); dsp_render(&L[i],&R[i],32); } }
static double rms(const V&a,const V&b,int x,int n){ double s=0; for(int i=x;i<x+n;i++)s+=.5*(a[i]*a[i]+b[i]*b[i]); return 10*log10(s/n+1e-14); }
static void bands(const V&a,const V&b,int at,std::vector<double>&o){ const int N=16384; static RealFFT f(N); AlignedBuffer in(N),out(N); o.assign(24,0); for(int c=0;c<2;c++){ const V&x=c?b:a; for(int i=0;i<N;i++)in[i]=x[at+i]*(.5-.5*cos(kTwoPi*i/N)); f.forward(in.data(),out.data()); for(int k=2;k<N/2;k++){ int q=(int)floor(3*log2(k*sr/N/60)); if(q>=0&&q<24)o[q]+=(double)out[2*k]*out[2*k]+(double)out[2*k+1]*out[2*k+1]; } } for(auto&x:o)x=10*log10(x+1e-9); }
// the strongest partial near the note, by interpolated FFT (cents)
static double pitch(const V&a,const V&b,int at,double hz){ const int N=65536; static RealFFT f(N); AlignedBuffer in(N),out(N); for(int i=0;i<N;i++)in[i]=(a[at+i]+b[at+i])*(.5-.5*cos(kTwoPi*i/N)); f.forward(in.data(),out.data()); auto P=[&](int k){return .5*log((double)out[2*k]*out[2*k]+(double)out[2*k+1]*out[2*k+1]+1e-30);}; int bk=0;double bp=-99; for(int k=hz*.94*N/sr;k<hz*1.06*N/sr;k++)if(P(k)>bp){bp=P(k);bk=k;} double l=P(bk-1),r=P(bk+1),d=.5*(l-r)/(l-2*bp+r); return 1200*log2((bk+d)*sr/N/hz); }
static void wav(const char*n,const V&L,const V&R){ FILE*f=fopen(n,"wb"); if(!f){fprintf(stderr,"cannot write %s\n",n);exit(1);} int32_t N=L.size()*4; auto w=[&](int32_t v,int b){fwrite(&v,b,1,f);}; fwrite("RIFF",4,1,f);w(36+N,4);fwrite("WAVEfmt ",8,1,f);w(16,4);w(1,2);w(2,2);w(44100,4);w(176400,4);w(4,2);w(16,2);fwrite("data",4,1,f);w(N,4);for(size_t i=0;i<L.size();i++){w((int)(clampv(L[i],-1.f,1.f)*32767),2);w((int)(clampv(R[i],-1.f,1.f)*32767),2);}if(ferror(f)|fclose(f)){fprintf(stderr,"%s is not whole\n",n);exit(1);} }
struct M{ double lv[4]={},bd[2][24]={},pc=0; };
static void meas(const V&a,const V&b,double hz,int off,M&m){ int at[]={0,44100,97000,off+8820}; for(int i=0;i<4;i++)m.lv[i]+=pow(10,rms(a,b,at[i],8192)/10); int j=0; for(int t:{0,17640}){std::vector<double>A;bands(a,b,t,A);for(int k=0;k<24;k++)m.bd[j][k]+=pow(10,A[k]/10);j++;} m.pc+=pitch(a,b,8000,hz); }
static double tone(const M&A,const M&B,int j){ double mx=-99,s=0;int n=0; auto D=[](double x){return 10*log10(x+1e-14);}; for(double z:A.bd[j])mx=std::max(mx,D(z)); for(int k=0;k<24;k++)if(D(A.bd[j][k])>mx-40){double d=std::max(D(B.bd[j][k]),mx-55)-D(A.bd[j][k]);s+=d*d;n++;} return sqrt(s/n); }
int main(int c,char**v){ dsp_init(); const auto&pr=presets(); const auto&sp=params(); const int N=44100*4/256*256,off=44100*5/2,T=c>1&&atoi(v[1])?atoi(v[1]):4; double wl=0,wt=0,bl=0,bt=0;int cnt=0;
 printf("(pump against itself in brackets)\n%-20s note | level dB: attack 1s 2.2s rel | tone attack, 0.4 s | pitch ref/ours cents\n","");
 for(auto&q:pr){ float p[kNumParams]; for(int i=0;i<kNumParams;i++)p[i]=sp[i].def; for(auto&x:q.values)for(int i=0;i<kNumParams;i++)if(!strcmp(sp[i].symbol,x.symbol))p[i]=x.value; if(p[kModel]>3)continue; if(c>2&&!strstr(q.name,v[2]))continue;
  for(int note:{36,60,84}){ V a(N),b(N); M A,A2,B; double hz=synth::midiToHz(note+12*p[kOctave]);
   for(int t=0;t<T;t++){ tk=t; ref(p,note,off,a,b); meas(a,b,hz,off,A); tk=t+T; ref(p,note,off,a,b); meas(a,b,hz,off,A2); if(c>3&&!t)wav((std::string("/tmp/")+v[3]+std::to_string(note)+"_ref.wav").c_str(),a,b); ours(p,note,off,a,b); meas(a,b,hz,off,B); if(c>3&&!t)wav((std::string("/tmp/")+v[3]+std::to_string(note)+"_fm1.wav").c_str(),a,b); }
   printf("%-20s %3d |",q.name,note); for(int i=0;i<4;i++){double r=10*log10(A.lv[i]/T),o=10*log10(B.lv[i]/T),z=10*log10(A2.lv[i]/T); if(r>-75||o>-75)printf(" %+5.1f(%+4.1f)",o-r,z-r);else printf("            ");}
   for(int j=0;j<2;j++){ printf(" | %4.1f(%3.1f)",tone(A,B,j),tone(A,A2,j)); wt+=tone(A,B,j)/2; bt+=tone(A,A2,j)/2; } printf(" | %+6.1f %+6.1f\n",A.pc/T,B.pc/T); wl+=fabs(10*log10(B.lv[0]/A.lv[0])); bl+=fabs(10*log10(A2.lv[0]/A.lv[0])); cnt++;
   if(c>3)for(int j=0;j<2;j++){for(int k=0;k<24;k++)printf("%5.0f:%4.0f/%.0f ",60*pow(2,k/3.),10*log10(A.bd[j][k]/T+1e-14),10*log10(B.bd[j][k]/T+1e-14));puts("");} } }
 if(cnt)printf("mean: level %.2f dB (%.2f), tone %.2f dB (%.2f)\n",wl/cnt,bl/cnt,wt/cnt,bt/cnt); }
