s=open('../pro/pro.cpp').read()
def r(a,b):
    global s
    assert s.count(a)==1,(s.count(a),a[:70]); s=s.replace(a,b)
r('SUPER, NOISE }','SUPER, NOISE, FMX }')
r('gain, k[3]; };','gain, k[3]; float ad=0, is=0; };')
r('char phrase; int oct; };','char phrase; int oct; float drift=0, hp=0, ens=0, tape=0, tremHz=0, trem=0, scoop=0, crush=0; };')
r('double l=0,r=0;\n','const double dft=p->drift*(std::sin(2*M_PI*(.31*clk+born*.37))+.6*std::sin(2*M_PI*(.83*clk+born*.71)))-p->scoop*std::exp(-age/.05); clk+=T; double l=0,r=0;\n')
r('int note=-1; double nl=0;','int note=-1; double nl=0, clk=0, hz1[2]={};')
r('(y.cents+vb)/100','(y.cents+vb+dft)/100')
r('const double w=y.k[0]; double t','const double w=y.k[0]+y.k[1]*std::sin(2*M_PI*(y.k[2]*clk+born*.29)); double t')
r('else if(y.src==NOISE)','else if(y.src==FMX){ q[0]+=dt; q[0]-=std::floor(q[0]); q[1]+=dt*y.k[0]; q[1]-=std::floor(q[1]); const double e=y.k[2]>0?std::exp(-age/y.k[2]):fe; const double ix=y.k[1]*(y.is+(1-y.is)*e)*(.35+.65*vel)*std::min(1.0,std::pow(262/std::max(262.0,hz),.5)); x=std::sin(2*M_PI*q[0]+ix*std::sin(2*M_PI*q[1])); if(y.ad>0) x*=std::exp(-age/(y.ad*std::pow(262/std::max(60.0,hz),.35))); }\n        else if(y.src==NOISE)')
r('const double a=amp*amp','if(p->hp>0){ const double c=1-std::exp(-2*M_PI*p->hp/SR); hz1[0]+=c*(l-hz1[0]); l-=hz1[0]; hz1[1]+=c*(r-hz1[1]); r-=hz1[1]; } const double a=amp*amp')
r('    if(p.comp>0){','''    if(p.ens>0){ static thread_local std::vector<double> z; if(i==0) z.assign(4096,0); const double m=.5*(x[0]+x[1]); z[i&4095]=m; const double t=i/SR; double o[2]={0,0};
      for(int q=0;q<3;++q){ const double d=(6+1.9*std::sin(2*M_PI*(.62*t+q/3.0))+.28*std::sin(2*M_PI*(6.1*t+q/3.0)))*.001*SR; const size_t di=(size_t)d; const double fr=d-di; const double y=i>di+1?z[(i-di)&4095]*(1-fr)+z[(i-di-1)&4095]*fr:0; o[0]+=y*(q==0?1:q==1?.6:.15); o[1]+=y*(q==0?.15:q==1?.6:1); }
      for(int s=0;s<2;++s) x[s]=(1-p.ens)*x[s]+p.ens*o[s]*.75; }
    if(p.trem>0){ const double w=p.trem*std::sin(2*M_PI*p.tremHz*i/SR); x[0]*=1+w; x[1]*=1-w; }
    if(p.crush>0){ static thread_local double hd[2]; static thread_local int cn; if(i==0){hd[0]=hd[1]=0;cn=0;} if(cn--<=0){ cn=(int)p.crush-1; for(int s=0;s<2;++s) hd[s]=std::round(x[s]*600)/600; } x[0]=hd[0]; x[1]=hd[1]; }
    if(p.tape>0){ static thread_local std::vector<double> z[2]; static thread_local double lp[2]; if(i==0){for(int s=0;s<2;++s){z[s].assign(4096,0);lp[s]=0;}} const double t=i/SR; const double d=(9+p.tape*(1.6*std::sin(2*M_PI*.47*t)+.7*std::sin(2*M_PI*.83*t+1)+.07*std::sin(2*M_PI*7.3*t)))*.001*SR; const size_t di=(size_t)d; const double fr=d-di;
      for(int s=0;s<2;++s){ z[s][i&4095]=x[s]; const double y=i>di+1?z[s][(i-di)&4095]*(1-fr)+z[s][(i-di-1)&4095]*fr:0; lp[s]+=(1-std::exp(-2*M_PI*(12000-7000*p.tape)/SR))*(std::tanh(1.4*y)/1.3-lp[s]); x[s]=lp[s]; } }
    if(p.comp>0){''')
r('#include "patches.inc"','#include "patches.inc"\n#include "vin.inc"')
s=s.replace('auto P=opened();','auto P=vintage();').replace('phrase(P[i].phrase,bpm,beats)','vphrase(P[i].phrase,bpm,beats)')
r('int main(){','int main(){ if(getenv("NOTES")){ auto P=vintage(); for(auto&p:P) if(std::string(p.id)=="n3"||std::string(p.id)=="y1") for(int n=36;n<=92;n+=4){ const std::string id=std::string(p.id)+"_"+std::to_string(n); Pat q=p; q.id=id.c_str(); q.space=-1; q.echo=0; q.oct=0; render(q,{{0.0,8.0,n,.75}},60,8); } return 0; }')
open('vin.cpp','w').write(s)
