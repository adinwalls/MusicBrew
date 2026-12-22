# splits the bus of ../pro/pro.cpp into a tool that processes dry stereo clips
s=open('/tmp/claude-0/s/522525640103/scratchpad/pro/pro.cpp').read()
a=s.index('static void render(const Pat& p'); b=s.index('  // level into the bus first')
c=s.index('#include "patches.inc"')
s=s[:a]+'static void bus(const Pat& p,double bpm,std::vector<double>& L,std::vector<double>& R){ const size_t N=L.size();\n'+s[b:c]+r'''
int main(int n,char**v){ // id drive lowcut low high chorus hz comp space mix echo echomix bpm
 std::string line; std::vector<std::thread> t; char id[64]; Pat p{}; double bpm;
 while(scanf("%63s %f %f %f %f %f %f %f %d %f %d %f %lf",id,&p.drive,&p.lowcut,&p.low,&p.high,&p.chorus,&p.chorusHz,&p.comp,&p.space,&p.spaceMix,&p.echo,&p.echoMix,&bpm)==13){ p.id=strdup(id);
  t.emplace_back([p,bpm]{ std::vector<double>L,R; FILE*f=fopen((std::string(getenv("DRY"))+"/"+p.id+".f32").c_str(),"rb"); float x[2]; while(fread(x,4,2,f)==2){L.push_back(x[0]);R.push_back(x[1]);} fclose(f); bus(p,bpm,L,R); }); if(t.size()==3){for(auto&q:t)q.join();t.clear();} }
 for(auto&q:t)q.join(); }
'''
s=s.replace('#include <cstdio>','#include <cstdio>\n#include <cstring>')
open('/tmp/claude-0/s/522525640103/scratchpad/samp/bus.cpp','w').write(s)
