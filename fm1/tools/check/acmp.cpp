// Each ACID preset through the plugin and through this one: level, peak, and the difference in each octave from 31 Hz up (dB).
// gcc -O2 -w -DPLAT_HOST -I$FM1_BASE/include -c acmp_fm1.c ../../app/zip_frames.c && g++ -std=c++17 -O2 -w -I../../../common acmp.cpp acmp_fm1.o zip_frames.o -lm -lpthread
#include "../../../plugins/acid/AcidEngine.hpp"
#include <cstdio>
#include <vector>
#include <complex>
extern "C" { void fm_go(int p,float*out,int n,const int*ev,int nev); int fm_np(void); const char*fm_nm(int);float fm_v(int p,int i);}
using namespace pump; using namespace pump::acid;
static std::vector<double> bands(const std::vector<float>&x){ // third... octave bands by DFT power averaged
  const int N=4096; std::vector<double> o(10,1e-14); for(size_t s=0;s+N<=x.size();s+=N/2){ std::vector<std::complex<double>> a(N); for(int i=0;i<N;i++)a[i]=x[s+i]*(0.5-0.5*cos(2*M_PI*i/N));
   for(int i=1,j=0;i<N;i++){int b=N>>1;for(;j&b;b>>=1)j^=b;j^=b;if(i<j)std::swap(a[i],a[j]);}
   for(int l=2;l<=N;l<<=1){auto w=std::polar(1.0,-2*M_PI/l);for(int i=0;i<N;i+=l){std::complex<double>q=1;for(int k=0;k<l/2;k++){auto u=a[i+k],v=a[i+k+l/2]*q;a[i+k]=u+v;a[i+k+l/2]=u-v;q*=w;}}}
   for(int k=2;k<N/2;k++){int b=(int)std::floor(std::log2(k*44100.0/N/31.25)*1.0);if(b>=0&&b<10)o[b]+=std::norm(a[k]);}} return o;}
int main(int c,char**v){ int n=44100*3; int ev[]={0,36,80, 11025,48,120, 13000,-36,0, 22050,-48,0, 24000,36,127, 40000,-36,0, 44100,39,90, 50000,46,90, 52000,-39,0, 66150,-46,0, 70000,60,120, 90000,-60,0};int ne=sizeof ev/12;
 std::vector<ParamSpec> ps(params().begin(),params().begin()+kSlope+1);
 for(int p=0;p<fm_np();p++){ std::vector<float>a(n),b(n),r(n); fm_go(p,a.data(),n,ev,ne);
  Engine e; e.prepare(44100,256); std::vector<float> val(kNumParams); for(int i=0;i<kNumParams;i++)val[i]=params()[i].def; for(int i=0;i<=kSlope;i++)val[i]=fm_v(p,i); val[kSeqMode]=0; {auto pv=[&](int i){return (double)val[i];};
        Settings s;
        s.model = (int)pv(kModel); s.tune = pv(kTune); s.wave = pv(kWave) * 0.01; s.cutoff = pv(kCutoff); s.res = pv(kRes) * 0.01;
        s.envMod = pv(kEnvMod) * 0.01; s.decay = pv(kDecay) * 0.001; s.accent = pv(kAccent) * 0.01; s.slide = pv(kSlide) * 0.001;
        s.drive = pv(kDrive) * 0.01; s.volumeDb = pv(kVolume);
        s.attack = pv(kAttack) * 0.001; s.sustain = pv(kSustain) * 0.01; s.release = pv(kRelease) * 0.001; s.pw = pv(kPw) * 0.01;
        s.sub = pv(kSub) * 0.01; s.noise = pv(kNoise) * 0.01; s.detune = pv(kDetune); s.osc2 = pv(kOsc2) * 0.01; s.keyTrack = pv(kKeyTrack) * 0.01;
        s.accentVel = (int)pv(kAccentVel); s.lfoShape = (int)pv(kLfoShape); s.lfoRate = pv(kLfoRate); s.lfoPitch = pv(kLfoPitch) * 0.01;
        s.lfoCutoff = pv(kLfoCutoff) * 0.01; s.lfoPw = pv(kLfoPw) * 0.01; s.bendRange = pv(kBendRange); s.slope = (int)pv(kSlope);
s.seqMode=0;e.setSettings(s);}
  for(int o=0;o<n;o+=256){std::vector<synth::Midi>m;for(int k=0;k<ne;k++)if(ev[3*k]>=o&&ev[3*k]<o+256){int q=ev[3*k+1];m.push_back({(uint32_t)0,(uint8_t)(q<0?0x80:0x90),(uint8_t)abs(q),(uint8_t)ev[3*k+2]});}int w=std::min(256,n-o);e.process(b.data()+o,r.data()+o,w,m.data(),(int)m.size());}
  auto A=bands(a),B=bands(b);double sa=0,sb=0;float pk=0;for(int i=0;i<n;i++){sa+=a[i]*a[i];sb+=b[i]*b[i];pk=std::max(pk,std::fabs(a[i]));}
  printf("%-16s rms %.3f/%.3f %+.1f dB pk %.2f |",fm_nm(p),sqrt(sa/n),sqrt(sb/n),10*log10(sa/sb),pk);for(int i=0;i<10;i++)printf(" %+.1f",10*log10(A[i]/B[i]));puts("");}
}
