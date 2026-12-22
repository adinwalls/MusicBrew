// Prototype of a finished SynthBrew: layers -> filter with its own envelope -> drive -> chorus -> compression -> echo and reverb.
#include "engine/SynthBrew.cpp"
#include "engine/TrackEffects.hpp"
#include <cstdio>
#include <thread>
#include <map>
#include <array>
#include <string>
using namespace musicbrew;
static const double SR = 48000;
enum { SAW = 100, SQR, SIN, TRI, SUPER, NOISE };      // our own sources, besides the engines
struct Lay { int src; float semis, cents, pan, gain, k[3]; };
struct Pat {
  const char* id; std::vector<Lay> lay; bool mono; float glide;
  float a, d, s, r;                       // loudness
  float cut, track, env, fd, fs, fa, res; // filter: Hz at C3, key follow, octaves of envelope, decay s, sustain, attack s, resonance
  float lfoHz, lfoOct, vib;               // slow filter movement; vibrato in cents
  float drive, lowcut, low, high;         // saturation, Hz, dB shelves at 120 Hz and 6 kHz
  float chorus, chorusHz;                 // amount, speed
  float comp; int space; float spaceMix; int echo; float echoMix;     // compression, SpaceBrew
  char phrase; int oct; };
static inline double blep(double t, double dt){ if(t<dt){t/=dt;return t+t-t*t-1;} if(t>1-dt){t=(t-1)/dt;return t*t+t+t+1;} return 0; }
struct Lp { double s[4]={};                          // four-pole ladder, zero-delay, with a soft knee inside
  double go(double x,double g,double k){ const double G=g/(1+g); const double S=(((s[0]*G+s[1])*G+s[2])*G+s[3])/(1+g);
    double u=(x-k*S)/(1+k*G*G*G*G); u=std::tanh(u*0.9)/0.9; for(double&z:s){const double v=(u-z)*G,y=v+z;z=y+v;u=y;} return u; } };
struct Vo { const Pat* p; std::vector<std::unique_ptr<SynthVoice>> eng; std::vector<double> ph; double hz=110,to=110,amp=0,fe=0,vel=.8,age=0,lfo=0; bool gate=false,on=false,rise=false,frise=false; Lp f[2]; uint32_t rnd=1,born=0; int note=-1; double nl=0;
  void init(const Pat& q,int seed){ p=&q; ph.resize(q.lay.size()*7); for(size_t i=0;i<ph.size();++i) ph[i]=std::fmod(0.37*(i+1)*(seed+1),1.0); rnd=seed*77+5; lfo=seed*.17;
    for(auto&l:q.lay){ eng.emplace_back(); if(l.src<100){ Recipe rc; bool f=false; for(auto&r:kRecipes) if((int)r.kind==l.src&&!f){rc=r;f=true;} rc.transpose=0; rc.colour=1;  rc.gain=std::fabs(rc.gain); if(rc.attack>0||q.a>.05){} eng.back().reset(new SynthVoice); eng.back()->init(rc,SR,l.k);} } }
  void press(int n,double v,bool legato){ note=n; to=440*std::pow(2,(n-69)/12.0); if(p->glide<=0||!on) hz=to; vel=v; gate=true; if(!legato){rise=true;frise=true;age=0; if(!on){amp=0;fe=0;}} on=true;
    for(size_t i=0;i<eng.size();++i) if(eng[i]&&!legato) eng[i]->press(n+(int)p->lay[i].semis,(float)v,n,p->lay[i].k); }
  void off(){ gate=false; for(auto&e:eng) if(e) e->gate=false; }
  void render(double* L,double* R){ if(!on) return; const double T=1/SR; float eb[8][12]={};
    for(size_t i=0;i<eng.size();++i) if(eng[i]) eng[i]->render(eb[i],p->lay[i].k);
    for(int n=0;n<12;++n){
      if(p->glide>0) hz+=(to-hz)*(1-std::exp(-T/p->glide));
      if(rise){ amp+=T/std::max(.0015f,p->a); if(amp>=1){amp=1;rise=false;} } else if(gate) amp=p->s+(amp-p->s)*std::exp(-T/p->d); else amp*=std::exp(-T/p->r);
      if(!gate&&rise){rise=false;}
      if(frise){ fe+=T/std::max(.001f,p->fa); if(fe>=1){fe=1;frise=false;} } else fe=p->fs+(fe-p->fs)*std::exp(-T/p->fd);
      age+=T; lfo+=T*p->lfoHz; const double lf=std::sin(2*M_PI*lfo), vb=p->vib*std::min(1.0,std::max(0.0,(age-.25)*2))*std::sin(2*M_PI*5.3*age);
      double l=0,r=0;
      for(size_t i=0;i<p->lay.size();++i){ const Lay& y=p->lay[i]; double x=0,xl=0,xr=0; bool st=false; const double f=hz*std::pow(2,(y.semis+(y.cents+vb)/100)/12),dt=f*T; double*q=&ph[i*7];
        if(y.src==SAW){ q[0]+=dt; q[0]-=std::floor(q[0]); x=2*q[0]-1-blep(q[0],dt); }
        else if(y.src==SQR){ q[0]+=dt; q[0]-=std::floor(q[0]); const double w=y.k[0]; double t=q[0]-w; if(t<0)t+=1; x=(q[0]<w?1:-1)+blep(q[0],dt)-blep(t,dt)-(2*w-1); }
        else if(y.src==TRI){ q[0]+=dt; q[0]-=std::floor(q[0]); x=4*std::fabs(q[0]-.5)-1; }
        else if(y.src==SIN){ q[0]+=dt; q[0]-=std::floor(q[0]); x=std::sin(2*M_PI*q[0]); }
        else if(y.src==SUPER){ st=true; static const double c[7]={-1,-.62,-.24,0,.21,.58,1}; for(int u=0;u<7;++u){ const double d=dt*std::pow(2,c[u]*y.k[0]/1200); q[u]+=d; q[u]-=std::floor(q[u]); const double z=(2*q[u]-1-blep(q[u],d))*.38; const double pn=((u*3)%7-3)/3.0*y.k[1]; xl+=z*std::sqrt(.5*(1-pn)); xr+=z*std::sqrt(.5*(1+pn)); } }
        else if(y.src==NOISE){ rnd=rnd*1664525u+1013904223u; x=(int32_t)rnd/2147483648.0; if(y.k[0]>0) x*=std::exp(-age/y.k[0]); }
        else x=eb[i][n]*2.2/std::max(.05,.3+.7*vel);
        if(!st){ xl=x*std::sqrt(.5*(1-y.pan)); xr=x*std::sqrt(.5*(1+y.pan)); }
        l+=xl*y.gain; r+=xr*y.gain; }
      const double oct=p->track*std::log2(hz/130.8)+p->env*fe*(.55+.45*vel)+p->lfoOct*lf; const double fc=std::min(19000.0,std::max(25.0,p->cut*std::pow(2,oct))); const double g=std::tan(M_PI*fc/SR),k=p->res*3.8;
      l=f[0].go(l,g,k)*(1+.5*k); r=f[1].go(r,g,k)*(1+.5*k);
      const double a=amp*amp*(3-2*amp)*(.35+.65*vel); L[n]+=l*a; R[n]+=r*a; }
    if(!gate&&amp<1e-4) on=false; } };
struct Bi{ double b0=1,b1=0,b2=0,a1=0,a2=0,z1=0,z2=0; double go(double x){double y=b0*x+z1;z1=b1*x-a1*y+z2;z2=b2*x-a2*y;return y;}
  void shelf(bool hi,double f,double dB){ double A=std::pow(10,dB/40),w=2*M_PI*f/SR,c=std::cos(w),s=std::sin(w)/2*std::sqrt(2.0),q=2*std::sqrt(A)*s,h=hi?-1:1; double a0=(A+1)+h*(A-1)*c+q; b0=A*((A+1)-h*(A-1)*c+q)/a0;b1=h*2*A*((A-1)-h*(A+1)*c)/a0;b2=A*((A+1)-h*(A-1)*c-q)/a0;a1=-h*2*((A-1)+h*(A+1)*c)/a0;a2=((A+1)+h*(A-1)*c-q)/a0; }
  void hp(double f){ double w=2*M_PI*f/SR,c=std::cos(w),al=std::sin(w)/1.414,a0=1+al; b0=(1+c)/2/a0;b1=-(1+c)/a0;b2=b0;a1=-2*c/a0;a2=(1-al)/a0; }
  void lp(double f){ double w=2*M_PI*f/SR,c=std::cos(w),al=std::sin(w)/1.414,a0=1+al; b0=(1-c)/2/a0;b1=(1-c)/a0;b2=b0;a1=-2*c/a0;a2=(1-al)/a0; } };
static double lncosh(double x){ x=std::fabs(x); return x+std::log1p(std::exp(-2*x))-std::log(2.0); }
struct Ad{ double x1=0; double go(double x){ double d=x-x1,y=std::fabs(d)<1e-5?std::tanh(.5*(x+x1)):(lncosh(x)-lncosh(x1))/d; x1=x; return y; } };
struct Ev{ double b,l; int n; double v; };
static void render(const Pat& p,const std::vector<Ev>& ev,double bpm,double beats){
  std::vector<std::unique_ptr<Vo>> v; for(int i=0;i<(p.mono?1:10);++i){v.emplace_back(new Vo);v.back()->init(p,i);} const size_t N=(size_t)((beats*60/bpm+2.5)*SR)/12*12; std::vector<double>L(N),R(N); struct H{double t;int n;}; std::vector<H> offs; size_t e=0; uint32_t c=0;
  for(size_t i=0;i<N;i+=12){ const double b=i/SR*bpm/60; for(size_t h=0;h<offs.size();) if(b>=offs[h].t){ for(auto&o:v) if(o->note==offs[h].n&&o->gate) o->off(); offs.erase(offs.begin()+h);} else ++h;
    while(e<ev.size()&&b>=ev[e].b){ Vo*u=v[0].get(); if(!p.mono){u=nullptr; for(auto&o:v) if(!o->on){u=o.get();break;} if(!u){u=v[0].get(); for(auto&o:v) if(o->born<u->born)u=o.get();}} const int n=ev[e].n+12*p.oct; const bool leg=p.mono&&p.glide>0&&u->gate; u->born=++c; u->press(n,ev[e].v,leg); if(p.mono)offs.clear(); offs.push_back({ev[e].b+ev[e].l,n}); ++e; }
    for(auto&o:v)o->render(&L[i],&R[i]); }
  // level into the bus first, so drive and compression meet every sound alike
  double sq=0; for(size_t i=0;i<N;++i) sq+=.5*(L[i]*L[i]+R[i]*R[i]); double g=.2/std::max(1e-9,std::sqrt(sq/N));
  Bi hp[2],ls[2],hs[2],xl[2],xh[2]; for(int s=0;s<2;++s){hp[s].hp(p.lowcut);ls[s].shelf(false,120,p.low);hs[s].shelf(true,6000,p.high);xl[s].lp(180);xh[s].hp(180);} Ad ad[2]; Bi dc[2]; dc[0].hp(18);dc[1].hp(18);
  std::vector<double> dl[2]; dl[0].assign(4096,0);dl[1].assign(4096,0); size_t w=0; double cp=0,envc=0; std::vector<float> l(N),r(N);
  for(size_t i=0;i<N;++i){ double x[2]={L[i]*g,R[i]*g}; const double dr=1+5*p.drive;
    for(int s=0;s<2;++s){ x[s]=ls[s].go(hp[s].go(x[s])); if(p.drive>0){ const double y=ad[s].go(x[s]*dr+.22*p.drive)/std::pow(dr,.75); x[s]=dc[s].go((1-p.drive*.8)*x[s]+p.drive*.8*y*1.4); } x[s]=hs[s].go(x[s]); }
    if(p.chorus>0){ const double mid=.5*(xl[0].go(x[0])+xl[1].go(x[1])); double h[2]={xh[0].go(x[0]),xh[1].go(x[1])}; dl[0][w&4095]=h[0]; dl[1][w&4095]=h[1]; cp+=p.chorusHz/SR; double o[2]={0,0};
      for(int t=0;t<3;++t) for(int s=0;s<2;++s){ const double q=2*M_PI*(cp*(1+.13*t)+t/3.0+s*.25); const double d=(7+3.5*t+2.2*std::sin(q))*.001*SR; const size_t di=(size_t)d; const double fr=d-di; const auto&z=dl[s^(t&1)]; o[s]+=z[(w-di)&4095]*(1-fr)+z[(w-di-1)&4095]*fr; }
      ++w; for(int s=0;s<2;++s) x[s]=mid+h[s]*(1-.35*p.chorus)+o[s]*.42*p.chorus; }
    if(p.comp>0){ const double pk=std::max(std::fabs(x[0]),std::fabs(x[1])); envc+=(pk-envc)*(pk>envc?1-std::exp(-1/(.008*SR)):1-std::exp(-1/(.12*SR))); const double over=20*std::log10(std::max(1e-6,envc)/.16); const double gr=over>0?-over*.72*p.comp:0; const double m=std::pow(10,(gr+4*p.comp)/20); x[0]*=m;x[1]*=m; }
    l[i]=(float)x[0]; r[i]=(float)x[1]; }
  if(p.space>=0||p.echo>0){ SpaceInsert sp(SR); sp.setTempo(bpm); sp.setParam(SpaceInsert::pPreset,(float)std::max(0,p.space)); sp.setParam(SpaceInsert::pMix,p.space>=0?p.spaceMix:0); sp.setParam(SpaceInsert::pEchoOn,p.echo>0?1:0); if(p.echo>0){sp.setParam(SpaceInsert::pSync,(float)p.echo);sp.setParam(SpaceInsert::pRepeats,35);sp.setParam(SpaceInsert::pEcho,p.echoMix);sp.setParam(SpaceInsert::pPingPong,1);}
    for(size_t i=0;i+256<=N;i+=256) sp.process(&l[i],&r[i],256); }
  std::vector<float> o(2*N); for(size_t i=0;i<N;++i){o[2*i]=l[i];o[2*i+1]=r[i];} FILE*f=fopen((std::string(getenv("OUT"))+"/"+p.id+".f32").c_str(),"wb"); fwrite(o.data(),4,o.size(),f); fclose(f); }
#include "patches.inc"
static std::vector<Pat> opened(){ auto P=patches(); const std::map<std::string,std::array<float,3>> m={ // filter x, envelope +octaves, extra high dB
 {"b1",{2.6f,.6f,2}},{"b2",{2.6f,.4f,3}},{"b3",{2.4f,.5f,3}},{"b4",{1.7f,0,3}},{"b5",{2.2f,.3f,4}},{"b6",{3.2f,.8f,3}},{"b7",{4,.7f,4}},{"b8",{2.4f,.4f,3}},
 {"k1",{3,.6f,3}},{"k2",{3,.3f,2}},{"k3",{3,.5f,3}},{"k4",{2.6f,.4f,2}},{"k5",{2.6f,.3f,2}},{"p1",{3.2f,.4f,4}},{"p2",{3,.3f,4}},{"p3",{4,.6f,5}},{"p4",{3.4f,.4f,3}},{"p5",{3.4f,.3f,3}},{"l1",{2.4f,.3f,2}},{"l2",{3,.4f,4}} };
 for(auto&p:P){ auto&q=m.at(p.id); p.cut*=q[0]; p.env+=q[1]; p.high+=q[2]; } return P; }
int main(){ std::vector<std::thread> t; auto P=opened(); std::atomic<size_t> nx{0}; for(int k=0;k<3;++k) t.emplace_back([&]{ for(size_t i;(i=nx++)<P.size();){ double bpm,beats; auto ev=phrase(P[i].phrase,bpm,beats); render(P[i],ev,bpm,beats);} }); for(auto&x:t)x.join(); }
