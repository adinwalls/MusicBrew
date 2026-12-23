// play <resources> <instrument> <events> <bpm> <beats> <out.f32> [groove id | bossa | swing] [kit] : melodic part, then drums, 4 channels
#include "Instrument.hpp"
#include "DrumKit.hpp"
#include "Drummer.hpp"
#include <cstdio>
#include <fstream>
#include <cmath>
using namespace musicbrew;
int main(int c, char** a){ if(c<9) return 1; const double sr=48000, beat=60/std::atof(a[4])*sr, beats=std::atof(a[5]); std::string e, res=a[1];
 auto inst=Instrument::load(res+"/instruments/"+a[2],sr,e); if(!inst){fprintf(stderr,"%s\n",e.c_str());return 1;}
 struct Ev{int64_t at,len;int note;float v;}; std::vector<Ev> ev; std::ifstream in(a[3]); double b,l,v;int k; while(in>>b>>l>>k>>v) ev.push_back({(int64_t)(std::max(0.,b)*beat),(int64_t)(l*beat),k,(float)v});
 const int n=256, N=(int)((beats*beat+2.5*sr)/n)*n; std::vector<float> m(2*N),d(2*N); auto sh=std::make_shared<InstrumentShared>(); float L[n],R[n];
 for(int q=0;q<N;q+=n){ std::fill(L,L+n,0.f);std::fill(R,R+n,0.f); for(auto&x:ev) if(x.at>=q&&x.at<q+n) sh->noteOn(*inst,x.note,x.v,(int)(x.at-q),x.len,false);
  sh->render(*inst,L,R,n,sr); sh->finish.process(inst->finish,inst->id,L,R,n,sr); for(int i=0;i<n;i++){m[2*(q+i)]=L[i];m[2*(q+i)+1]=R[i];} }
 std::string g=a[7]; if(g!="none"){ auto kit=DrumKit::load(res+"/kits/"+a[8],sr,e); if(!kit){fprintf(stderr,"%s\n",e.c_str());return 1;}
  std::vector<DrumHit> h; const int bars=(int)(beats/4);
  if(g=="bossa"||g=="swing"){ for(int r=0;r<bars;r++) { double o=r*4; auto put=[&](double t,int p,float vel){h.push_back({o+t,(uint8_t)p,vel});};
    if(g=="bossa"){ for(int i=0;i<8;i++) put(i*.5,HatClosed,i%2?.28f:.4f); for(double t:{0.,1.5,2.,3.5}) put(t,Kick,t==0||t==2?.5f:.32f); if(r%2==0) for(double t:{0.,1.5,3.}) put(t,Sidestick,.45f); else for(double t:{1.,2.5}) put(t,Sidestick,.45f); }
    else { for(double t:{0.,1.,1.667,2.,3.,3.667}) put(t,Ride,t==1||t==3?.55f:.4f); put(1,HatPedal,.4f); put(3,HatPedal,.4f); for(int i=0;i<4;i++) put(i,Kick,.18f); if(r%2) put(3.667,Snare,.2f);} } }
  else if(g.rfind("file:",0)==0){ std::ifstream f(g.substr(5)); double t,vel; std::string p; while(f>>t>>p>>vel){int i=pieceFromName(p); if(i>=0) h.push_back({t,(uint8_t)i,(float)vel});} }
  else { auto lib=DrummerLibrary::loadAll({res+"/drummer/rock.txt",res+"/drummer/hiphop.txt",res+"/drummer/pop.txt"},e); int gi=-1; for(size_t i=0;i<lib->grooves.size();i++) if(lib->grooves[i].id==g) gi=(int)i; if(gi<0){fprintf(stderr,"no groove %s\n",g.c_str());return 1;} h=lib->perform(gi,.55,.35,bars)->hits; }
  std::vector<int64_t> open; int rr=0; for(auto&x:h){ auto&p=kit->pieces[x.piece]; if(p.layers.empty()) continue; int li=std::min((int)p.layers.size()-1,(int)(x.velocity*p.layers.size())); auto&cl=p.layers[li][rr++%p.layers[li].size()]; int64_t at=(int64_t)(x.beat*beat-p.lead*sr); double gain=p.gain*(.35+.65*x.velocity); float gl=gain*std::sqrt((1-p.pan)/2)*1.4,gr=gain*std::sqrt((1+p.pan)/2)*1.4;
    int64_t stop=N; if(x.piece==HatOpen) for(auto&y:h) if(y.beat>x.beat+.05&&(y.piece==HatClosed||y.piece==HatPedal||y.piece==HatHard)) stop=std::min(stop,(int64_t)(y.beat*beat));
    for(long i=0;i<cl->frames();i++){ int64_t t=at+i; if(t<0) continue; if(t>=N) break; float f=t<stop?1.f:std::max(0.f,1-(t-stop)/1440.f); if(f<=0) break; d[2*t]+=cl->left[i]*gl*f; d[2*t+1]+=cl->left[i]*gr*f; } } }
 FILE*f=fopen(a[6],"wb"); for(int i=0;i<N;i++){float x[4]={m[2*i],m[2*i+1],d[2*i],d[2*i+1]};fwrite(x,4,4,f);} fclose(f); }
