import sys; sys.argv=sys.argv
from samp import *
VC='vcsl'; VS='vsco'
OR=lambda k:R(VC,'Pipe Organ/'+k)
C1=[(45,52,57,60,64,71),(41,48,57,60,64,69),(48,55,59,64,67,74),(43,50,59,62,67,71)]
C2=[(45,57,64,69,72),(41,57,60,65,72),(38,57,62,65,69),(40,56,59,64,71)]
ORG=([(b*4,3.9,n,.7) for b in range(4) for n in C1[b]]+[(b*4+3,.95,C1[b][4]+(3 if b==1 else 2 if b!=2 else 0),.6) for b in range(4)],76,16)
PAD=([(b*4+.02*k,3.95,n,.75) for b in range(4) for k,n in enumerate(C2[b])],66,16)
def cloud(B,ev,bpm,beats,size=.22,overlap=7,spread=.8,detune=7,octave=.12,rel=1.4,att=1.0,seed=1,fr=(.12,.6),shift=0,layer=None):
    """Granular: each held note is a stream of short overlapping pieces of the recording, scattered in time, place and pitch."""
    g=np.random.default_rng(seed); T=60/bpm; L=int((beats*T+4)*SR); o=np.zeros((L,2)); ls=sorted({b[1] for b in B}); q=layer or ls[len(ls)//2]
    for t,d,n,v in ev:
        n=n+shift; c=[b for b in B if b[1]==q] or B; s=min(c,key=lambda b:abs(b[0]-n)); x=s[2].mean(1); lev=.1/(np.sqrt((x[2000:26000]**2).mean())+1e-9)
        dur=d*T; tot=dur+rel*2.2; m=int(tot/size*overlap)
        for i in range(m):
            at=(i+g.uniform(-.5,.5))*size/overlap; sz=size*g.uniform(.7,1.5); oc=12 if g.random()<octave else 0
            r=2**((n-s[0]+oc+g.normal(0,detune)/100)/12); N_=int(sz*SR); st=g.uniform(*fr)*len(x)
            p=st+np.arange(N_)*r
            if p[-1]>=len(x)-2: p=p-(p[-1]-len(x)+3)
            if p[0]<0: continue
            y=np.interp(p,np.arange(len(x)),x)*np.hanning(N_); e=(1-np.exp(-max(0,at)/att*3)) if at<dur else np.exp(-(at-dur)/rel*1.6)*(1-np.exp(-dur/att*3))
            pan=g.uniform(-spread,spread); y=y*e*lev*v*(.55 if oc else 1)/np.sqrt(overlap/2); a=int((t*T+max(0,at))*SR); y=y[:L-a]
            o[a:a+len(y),0]+=y*np.sqrt(.5*(1-pan)); o[a:a+len(y),1]+=y*np.sqrt(.5*(1+pan))
    return o
def lp(o,f,k=2,move=0,rate=.09):
    def one(f):
        z=np.fft.rfft(o,axis=0); q=np.fft.rfftfreq(len(o),1/SR); return np.fft.irfft(z*(1/np.sqrt(1+(q/f)**(2*k)))[:,None],len(o),axis=0)
    if not move: return one(f)
    w=(.5+.5*np.sin(2*np.pi*rate*np.arange(len(o))/SR-1.2))[:,None]; return one(f)*(1-w)+one(f*move)*w
def lev(o,g=1): return o*g*.1/np.sqrt((o**2).mean())
def mixl(*a):
    L=max(map(len,a)); o=np.zeros((L,2))
    for x in a: o[:len(x)]+=x
    return o
def sub(ev,b,n,g=.3):
    e=[(t,d,min(m for a,_,m,_ in ev if int(a)//4==int(t)//4),v) for t,d,_,v in ev[:0]]; lows={}
    for t,d,m,v in ev: k=int(t)//4; lows[k]=min(lows.get(k,999),m)
    T=60/b; L=int((n*T+4)*SR); o=np.zeros((L,2));
    for k,m in lows.items():
        N_=int(3.95*T*SR); t=np.arange(N_+SR)/SR; e=np.minimum(1,t/.5)*np.where(t<N_/SR,1,np.exp(-(t-N_/SR)*4)); f=440*2**((m-69)/12); y=(np.sin(2*np.pi*f*t)+.15*np.sin(4*np.pi*f*t))*e; a=int(k*4*T*SR); y=y[:L-a]; o[a:a+len(y)]+=y[:,None]
    return lev(o,g)
def wob(o,t=1):
    k=np.arange(len(o)); s=k/SR; q=k+110*t*np.sin(2*np.pi*.55*s)+7*t*np.sin(2*np.pi*6.1*s); return np.stack([np.interp(q,k,o[:,c]) for c in(0,1)],1)
def rot(o,hz=.9,d=.35):
    t=np.arange(len(o))/SR; k=np.arange(len(o)); a=[np.interp(k+26*np.sin(2*np.pi*hz*t+p),k,o[:,c]) for c,p in((0,0),(1,np.pi))]; w=d*np.sin(2*np.pi*hz*t); return np.stack([a[0]*(1+w),a[1]*(1-w)],1)
one=lambda b:1
def synth(f): return np.fromfile('../vin/out/%s.f32'%f,np.float32).reshape(-1,2).astype(float)
def go(id):
    e,b,n=ORG if id[0]=='a' else PAD; P2=lambda B,**k:play(B,e,b,n,rel=k.pop('rel',.3),att=k.pop('att',.03),**k)
    quiet=lambda:bank([f for f in OR('Quiet') if 'Man3' in f],one); loud=lambda:bank([f for f in OR('Loud') if 'Man3' in f],one); ren=lambda k:bank(R(VC,'Renaissance Organ/'+k),one); vln=lambda:bank(R(VS,'Violin Section/susVib'),num(r'_v(\d)')); vla=lambda:bank(R(VS,'Viola'),num(r'_v(\d)')); vc=lambda:bank(R(VS,'Cello Section/susvib'),num(r'_v(\d)')); hrn=lambda:bank(R(VS,'Horn/sus'),num(r'_v(\d)')); gl=lambda:bank(R(VC,'Wine Glasses/Sustains'),one); ep=lambda:bank(R('rhodes','mono'),num(r'_(\d)\.flac'))
    if id=='a1': o=P2(loud())
    elif id=='a2':
        low=[(t,d,m,v) for t,d,m,v in e if m<50]; o=mixl(P2(quiet()),1.0*play(bank(OR('Quiet Pedal'),one),low,b,n,rel=.4,att=.05))
    elif id=='a3': o=P2(ren("8'"))
    elif id=='a4': o=mixl(P2(ren("8'")),.55*P2(ren("4'")))
    elif id=='a5': o=P2(ren('Full'))
    elif id=='a6': o=lp(wob(P2(quiet())),2600,2)
    elif id=='a7': o=rot(mixl(P2(quiet()),.35*P2(ren("4'"))),5.6,.22)
    elif id=='a8': B=bank(R(VC,'Super64/Sustains/Normal'),one); o=lp(mixl(P2(B,detune=-6,pan=-.4),P2(B,detune=6,pan=.4)),2200,1)
    elif id=='a9':
        X=[bank(R(VC,'Baroque %s Recorder/SusVib'%k),one) for k in('Bass','Tenor','Alto')]; o=mixl(play(X[0],[x for x in e if x[2]<58],b,n,.25,.03,pan=.3),play(X[1],[x for x in e if 58<=x[2]<66],b,n,.25,.03,pan=-.3),play(X[2],[x for x in e if x[2]>=66],b,n,.25,.03))
    elif id=='aA': o=mixl(lev(P2(quiet()),1),lev(play(vln(),[x for x in e if x[2]>=57],b,n,.6,.5,pan=-.3),.5),lev(play(vc(),[x for x in e if x[2]<57],b,n,.6,.5,pan=.3),.4))
    elif id=='aB': o=mixl(lev(P2(quiet(),att=.25,rel=.8),1),lev(play(gl(),[x for x in e if x[2]>=57],b,n,1.0,.6,shift=12),.35))
    elif id=='b1': o=mixl(lev(cloud(vln(),[x for x in e if x[2]>=56],b,n,.28,seed=2),1),lev(cloud(vc(),[x for x in e if x[2]<62],b,n,.35,octave=.05,seed=3),.8),sub(e,b,n,.3)); o=lp(o,2200,1,2.2)
    elif id=='b2': o=mixl(lev(cloud(quiet(),e,b,n,.4,8,detune=9,octave=.2,seed=4),1),lev(P2(quiet(),att=.9,rel=1),.45),sub(e,b,n,.3)); o=lp(o,2000,1,2)
    elif id=='b3': o=mixl(lev(cloud(gl(),[x for x in e if x[2]>56],b,n,.3,shift=12,octave=.05,seed=5),.5),lev(cloud(bank([f for f in R(VS,'LDFlute')],one),[x for x in e if x[2]>56],b,n,.18,seed=6),.8),lev(cloud(vla(),e,b,n,.35,octave=0,seed=7),.8),sub(e,b,n,.35)); o=lp(o,2600,1,1.8)
    elif id=='b4': o=mixl(lev(cloud(ep(),e,b,n,.16,6,octave=.18,detune=6,seed=8,fr=(.02,.3)),1),lev(P2(ep(),att=.3,rel=.8),.35),sub(e,b,n,.35)); o=lp(o,1900,1,2)
    elif id=='b5': o=mixl(lev(cloud(vln(),[x for x in e if x[2]>=56],b,n,.35,octave=0,seed=9),.9),lev(cloud(vc(),[x for x in e if x[2]<62],b,n,.35,octave=0,seed=10),.8),lev(cloud(bank(R(VS,'Strings/Harp'),one),e,b,n,.09,2.2,spread=1,octave=.4,seed=11,fr=(.0,.03),shift=12),.4),sub(e,b,n,.3)); o=lp(o,3000,1,1.6)
    elif id=='b6': B=bank(R(VC,'Vibraphone/Bowed'),one); o=mixl(lev(cloud(B,e,b,n,.45,7,octave=.1,detune=5,seed=12),1),sub(e,b,n,.4)); o=lp(o,3000,1,1.8)
    elif id=='b7': B=bank([f for f in R(VC,'Knight') if 'vl1' in f],one); o=mixl(lev(cloud(B,e,b,n,.25,7,octave=.15,seed=13,fr=(.01,.12)),1),lev(cloud(vla(),e,b,n,.4,octave=0,seed=14),.5),sub(e,b,n,.3)); o=lp(o,1500,1,2)
    elif id=='b8': o=mixl(lev(cloud(hrn(),[x for x in e if x[2]<71],b,n,.4,8,octave=.0,detune=8,seed=15),1),lev(cloud(quiet(),e,b,n,.3,octave=.15,seed=16),.5),sub(e,b,n,.3)); o=lp(o,1700,1,2)
    elif id=='b9': o=mixl(lev(synth('n3'),1),lev(cloud(vln(),[x for x in e if x[2]>=56],b,n,.25,octave=.2,seed=17),.6),lev(cloud(vc(),[x for x in e if x[2]<62],b,n,.35,octave=0,seed=18),.5))
    elif id=='bA': o=mixl(lev(synth('y1'),1),lev(lp(cloud(quiet(),e,b,n,.35,octave=.2,seed=19),3000,1),.6))
    elif id=='bB': o=wob(lp(mixl(lev(cloud(vla(),e,b,n,.4,octave=.05,seed=20),.8),lev(cloud(quiet(),e,b,n,.4,octave=.1,seed=21),.8),lev(P2(ep(),att=.2,rel=1),.5),sub(e,b,n,.45)),1500,1,1.8),1.2)
    o=lev(o,2); print(id,'nan',np.isnan(o).any(),flush=True); np.nan_to_num(o).astype(np.float32).tofile('dry7/%s.f32'%id)
if __name__=='__main__':
    ids=sys.argv[1:] or 'a1 a2 a3 a4 a5 a6 a7 a8 a9 aA aB b1 b2 b3 b4 b5 b6 b7 b8 b9 bA bB'.split()
    with ProcessPoolExecutor(4) as p:
        for i,r in [(i,p.submit(go,i)) for i in ids]:
            try: r.result()
            except Exception as x: print('PROBLEM',i,repr(x))
