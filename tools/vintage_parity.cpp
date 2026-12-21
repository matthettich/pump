// pump VINTAGE against the original: compares Core with the renders of tools/vintage-ref.mjs (in /tmp/vintage-ref).
//   g++ -O2 -std=c++17 -Icommon -Iplugins/vintage tools/vintage_parity.cpp -o /tmp/vintage_parity && /tmp/vintage_parity
#include "VintageEngine.hpp"
#include <cstdio>
#include <vector>
#include <string>
#include <algorithm>
using namespace pump::vintage;
static std::vector<float> rd(const std::string& p){ FILE* f=fopen(p.c_str(),"rb"); std::vector<float> v; if(!f) return v; fseek(f,0,SEEK_END); long n=ftell(f); fseek(f,0,SEEK_SET); v.resize(n/4); if(fread(v.data(),4,v.size(),f)!=v.size()) v.clear(); fclose(f); return v; }
int main(){ std::string d="/tmp/vintage-ref/"; auto in=rd(d+"input.f32"); int NS=in.size()/2; FILE* c=fopen((d+"cases.txt").c_str(),"r");
  int n,model,block; double drive,filter,rate,noise,mix,sr; long bad=0,tot=0; double worst=0;
  while(fscanf(c,"%d %d %lf %lf %lf %lf %lf %lf %d",&n,&model,&drive,&filter,&rate,&noise,&mix,&sr,&block)==9){
    auto ref=rd(d+"ref_"+std::to_string(n)+".f32"); Core core; core.prepare(sr); CoreParams p; p.model=model;p.drive=drive;p.filter=filter;p.rate=rate;p.noise=noise;p.mix=mix;
    std::vector<float> L(block),R(block); long b=0; double w=0;
    for(int i=0;i<NS;i+=block){ int k=std::min(block,NS-i); for(int j=0;j<k;j++){L[j]=in[(i+j)*2];R[j]=in[(i+j)*2+1];} core.process(L.data(),R.data(),k,p);
      for(int j=0;j<k;j++){ double a=std::fabs(L[j]-ref[(i+j)*2]), e=std::fabs(R[j]-ref[(i+j)*2+1]); if(a>0)b++; if(e>0)b++; w=std::max(w,std::max(a,e)); } }
    printf("case %2d model %d sr %.0f block %4d: %ld differ, max %.3g\n",n,model,sr,block,b,w); bad+=b; tot+=NS*2; worst=std::max(worst,w); }
  printf("TOTAL %ld of %ld differ, worst %.3g\n",bad,tot,worst); return worst>1e-6; }
