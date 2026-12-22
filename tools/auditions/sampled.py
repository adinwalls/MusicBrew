import numpy as np,subprocess,re,sys
from concurrent.futures import ProcessPoolExecutor
SR=48000; N={'c':0,'d':2,'e':4,'f':5,'g':7,'a':9,'b':11}
def note(t):
    m=re.search(r'(?:^|_)([A-Ga-g])([#b]?)(-?\d)(?=_|\.|$)',t);
    return N[m[1].lower()]+{'#':1,'b':-1,'':0}[m[2]]+12*(int(m[3])+1)
def load(f):
    r=subprocess.run(['ffmpeg','-v','error','-i',f,'-t','14','-f','f32le','-ac','2','-ar',str(SR),'-'],capture_output=True,stdin=subprocess.DEVNULL).stdout
    return np.frombuffer(r,np.float32).reshape(-1,2).astype(float)
def trim(x):
    e=np.abs(x).max(1); k=np.argmax(e>e.max()*.02); return x[max(0,k-60):]
def score(S,f,h=6):   # energy at the harmonics
    s=0
    for i in range(1,h+1):
        b=f*i/(SR/65536*1.0);
        if b<len(S)-3: s+=S[int(b)-1:int(b)+3].max()/i**.5
    return s
def f0(x):
    y=x.mean(1)[3000:3000+48000]; y=y*np.hanning(len(y)); a=np.fft.irfft(np.abs(np.fft.rfft(y,1<<17))**2)[:SR//25]; a/=a[0]
    lo=SR//2500; k=lo+np.argmax(a[lo:]); m=a[k]
    for q in range(lo+1,k):
        if a[q]>.9*m and a[q]>a[q-1] and a[q]>=a[q+1]: k=q;break
    d=(a[k-1]-a[k+1])/(2*(a[k-1]-2*a[k]+a[k+1])+1e-12); return SR/(k+d)
def bank(files,layer,lo=0,hi=127,octv=None,fine=True):
    B=[]
    for f in files:
        b=f.split('/')[-1]; B.append([note(b.rsplit('.',1)[0]),layer(b),f])
    B=[b for b in B if b[1]is not None and lo<=b[0]<=hi+24]
    with_x=[(n,l,trim(load(f))) for n,l,f in B]
    d=[]
    for n,l,x in with_x:
        try: d.append(69+12*np.log2(f0(x)/440)-n)
        except Exception: d.append(0)
    d=[0 if not np.isfinite(q) else q for q in d]; o=12*round(np.median([q for q in d if q!=0] or [0])/12) if octv is None else octv
    out=[]; bad=0
    for (n,l,x),q in zip(with_x,d):
        c=q-o if q!=0 else 0
        if abs(c)>.8: c-=12*round(c/12)
        if abs(c)>.6: bad+=1; c=0
        out.append((n+o+(c if fine else 0),l,x))
    print('   octave',o,'samples',len(out),'range',round(min(a[0] for a in out)),round(max(a[0] for a in out)),'cents',np.round(100*np.array([a[0]-round(a[0]) for a in out])[:8]).astype(int),'unsure',bad,'length %.1f s'%np.median([len(a[2])/SR for a in out]),flush=True)
    return out
def play(B,ev,bpm,beats,rel=.15,att=0,layers=None,vel=1.0,detune=0,pan=0,shift=0,mono=False,curve=1.2):
    T=60/bpm; L=int((beats*T+3)*SR); o=np.zeros((L,2)); ls=sorted({b[1] for b in B})
    for i,(t,d,n,v) in enumerate(ev):
        n=n+shift; q=ls[min(len(ls)-1,int(v*vel*len(ls)*.999))] if layers is None else layers
        c=[b for b in B if b[1]==q] or B; s=min(c,key=lambda b:abs(b[0]-n)); x=s[2]; r=2**((n-s[0]+detune/100)/12)
        dur=int((d*T)*SR); need=dur+int(rel*6*SR);
        if mono and i+1<len(ev): dur=min(dur,int((ev[i+1][0]-t)*T*SR)); need=dur+int(rel*6*SR)
        have=int(len(x)/r);
        p=np.arange(min(need,have)-1)*r
        y=np.stack([np.interp(p,np.arange(len(x)),x[:,c]) for c in(0,1)],1)
        if need>have and att>0:       # sustained: crossfade loop of the middle
            a,b=int(have*.35),int(have*.8); f=int(.18*SR); seg=y[a:b]; y=y[:b]
            w=np.sqrt(np.linspace(0,1,f))[:,None]
            while len(y)<need: y=np.concatenate([y[:-f],y[-f:]*w[::-1]+seg[:f]*w,seg[f:]])
            y=y[:need]
        k=np.arange(len(y)); e=np.where(k<dur,1,np.exp(-(k-dur)/(rel*SR)));
        if att>0: e=e*np.minimum(1,k/(att*SR))
        e=e*np.minimum(1,(len(y)-k)/400)
        pk=np.sqrt((x[2000:26000]**2).mean())+1e-9
        y=y*e[:,None]*v**curve/pk*.1; a=int(t*T*SR)+int((i*7919%13)*.0006*SR); y=y[:L-a]
        y=y*np.array([min(1,1-pan),min(1,1+pan)]); o[a:a+len(y)]+=y
    return o
def h(i): return .05*np.sin(i*2.399)
def P(w):
    if w=='k':
        c=[(45,60,64,67,71),(41,60,64,67,69),(48,59,62,64,67),(43,57,60,62,67)]; e=[]
        for b in range(4):
            t=b*4; e.append((t,3.6,c[b][0],.62)); e.append((t+2.5,1.2,c[b][0]+12,.45))
            e+=[(t+.015*k,1.7,c[b][k],.55+.04*k) for k in range(1,5)]+[(t+2.5+.012*k,.4,c[b][k],.42) for k in range(1,5)]
            e+=[(t+3,.45,c[b][4]+12,.62),(t+3.5,.6,c[b][3]+12,.5)]
        return e,82,16
    if w=='g':
        c=[(45,57,60,64,71),(41,57,60,64,67),(48,55,64,67,72),(43,55,59,64,69)]; e=[]; s=[1,2,3,4,3,2,3,1]
        for i in range(32): b=i//8; e.append((i*.5,.9 if i%8<7 else .5,c[b][s[i%8]]+(12 if i%8==3 else 0),.72 if i%4==0 else .5+h(i)))
        e+=[(b*4,3.8,c[b][0],.65) for b in range(4)]; return sorted(e),84,16
    if w=='p':
        c=[(45,52,57,60,64,71),(41,48,57,60,64,69),(48,55,59,64,67,74),(43,50,59,62,67,71)]
        return [(b*4,3.9,n,.7) for b in range(4) for n in c[b]],76,16
    if w=='z':
        c=[(45,57,60,64),(41,57,60,65),(48,55,60,64),(43,55,59,62)]; e=[]; s=[0,.75,1.5,2,2.5,3,3.5]
        for b in range(4): e+=[(b*4+t,.5,n+(12 if k%3==1 and n>50 else 0),(.85 if k%2==0 else .6)) for k,t in enumerate(s) for n in(c[b] if k in(0,3) else c[b][1:])]
        return e,104,16
    if w=='s':
        c=[(45,57,60,64,69),(41,57,60,65,69),(48,55,60,64,67),(43,55,59,62,67)]; e=[]
        for b in range(4): e+=[(b*4+t,d,n,v) for t,d,v in((0,1.4,.9),(1.5,.4,.7),(2,1.7,.85)) for n in c[b]]
        return e,96,16
    if w=='a':
        c=[(57,60,64,71),(53,57,60,64),(48,55,59,64),(55,59,62,69)]; s=[0,1,2,3,2,1,3,2]
        return [(i*.5,.45,c[i//8][s[i%8]]+(12 if i%8 in(3,6) else 0),.85 if i%4==0 else .6+h(i)) for i in range(32)],100,16
    if w=='b': return [(a,b,n,v) for a,b,n,v in((0,1.4,33,.9),(1.5,.45,40,.6),(2,.9,45,.75),(3,.45,43,.65),(3.5,.45,40,.6),(4,1.4,29,.9),(5.5,.45,36,.6),(6,.9,41,.75),(7,.45,40,.65),(7.5,.45,38,.6),(8,1.4,36,.9),(9.5,.45,43,.6),(10,.9,48,.75),(11,.9,47,.65),(12,1.4,43,.9),(13.5,.45,38,.6),(14,.9,31,.8),(15,.45,35,.65),(15.5,.45,32,.6))],92,16
    return [(a,b,n,v) for a,b,n,v in((0,1.45,64,.7),(1.5,.5,67,.65),(2,1.95,69,.8),(4,1,72,.8),(5,.5,71,.6),(5.5,.5,67,.6),(6,1.95,64,.7),(8,1.45,67,.75),(9.5,.5,69,.65),(10,1,71,.75),(11,1,74,.8),(12,3.3,71,.75))],80,16
R=lambda d,s:[d+'/'+l.strip() for l in open(d+'.want') if s in l]
def num(p): return lambda b:(int(re.search(p,b)[1]) if re.search(p,b) else None)
def const(b): return 1
def rr(b): return 'rr' not in b.lower() or 'rr1' in b.lower()
def go(id):
    print(id,flush=True); mix=lambda *a:sum(a)
    vs='vsco'; vc='vcsl'
    if id in('e1','e2','e3'):
        B=bank(R('rhodes','mono'),num(r'_(\d)\.flac')); e,b,n=P('k'); o=play(B,e,b,n,rel=.12)
        if id=='e2': t=np.arange(len(o))/SR; w=.32*np.sin(2*np.pi*4.6*t); o=o*np.stack([1+w,1-w],1)
        if id=='e3': k=np.arange(len(o)); t=k/SR; q=k+110*np.sin(2*np.pi*.55*t)+9*np.sin(2*np.pi*6.1*t); o=np.stack([np.interp(q,k,o[:,c]) for c in(0,1)],1); S=np.fft.rfft(o,axis=0); f=np.fft.rfftfreq(len(o),1/SR); S*=(1/np.sqrt(1+(f/3600)**6)*(f/(f+110)))[:,None]; o=np.fft.irfft(S,len(o),axis=0)
    elif id in('g1','g5'): B=bank(R(vc,'Steinway B'),num(r'vl(\d)')); e,b,n=P('g'); o=play(B,e,b,n,rel=.14)
    elif id in('g2','g3'):
        B=bank(R(vc,'Knight'),num(r'vl(\d)')); e,b,n=P('g'); o=play(B,e,b,n,rel=.12 if id=='g2' else .2,layers=None if id=='g2' else 1)
        if id=='g3': S=np.fft.rfft(o,axis=0); f=np.fft.rfftfreq(len(o),1/SR); S*=(1/np.sqrt(1+(f/1500)**2.6))[:,None]; o=np.fft.irfft(S,len(o),axis=0)
    elif id in('g4',): B=bank(R(vc,'FM Piano'),num(r'vl(\d)')); e,b,n=P('k'); o=mix(play(B,e,b,n,rel=.2,detune=-4,pan=-.4),play(B,e,b,n,rel=.2,detune=4,pan=.4))
    elif id=='g6':
        B=bank(R(vc,'FM Piano'),num(r'vl(\d)')); b,n=72,16; c=[(33,45,52,55,59,60),(29,41,48,52,55,57),(36,43,52,55,59,62),(31,43,50,53,57,59)]
        e=[(q*4+.03*k,4.0,m,.62-.03*k) for q in range(4) for k,m in enumerate(c[q])]
        o=mix(play(B,e,b,n,rel=.7,detune=-4,pan=-.4),play(B,e,b,n,rel=.7,detune=4,pan=.4))
    elif id in('o1','o2'):
        B=bank(R(vs,'Violin Section/susVib'),num(r'_v(\d)')); V=bank(R(vs,'Viola'),num(r'_v(\d)')); C=bank(R(vs,'Cello Section/susvib'),num(r'_v(\d)')); e,b,n=P('s' if id=='o1' else 'p'); a,r=(.03,.16) if id=='o1' else (.3,.5)
        o=mix(play(C,[x for x in e if x[2]<54],b,n,r,a,pan=.35),play(V,[x for x in e if 54<=x[2]<62],b,n,r,a,pan=.15),play(B,[x for x in e if x[2]>=62],b,n,r,a,pan=-.35),.6*play(B,[x for x in e if x[2]>=64],b,n,r,a,shift=12,pan=-.2,detune=5))
    elif id=='o3': B=bank([f for f in R(vs,'Violin Section/Pizz')if rr(f)],num(r'_v(\d)')); C=bank([f for f in R(vs,'pizzT')if rr(f)],num(r'_v(\d)')); e,b,n=P('z'); o=mix(play(C,[x for x in e if x[2]<58],b,n,.5,pan=.3),play(B,[x for x in e if x[2]>=58],b,n,.5,pan=-.3))
    elif id=='o4':
        T=bank(R(vs,'Trumpet/sus'),num(r'_v(\d)')); H=bank(R(vs,'Horn/sus'),num(r'_v(\d)')); Q=bank(R(vs,'Trombone/sus'),num(r'_v(\d)')); e,b,n=P('s'); o=mix(play(Q,[x for x in e if x[2]<54],b,n,.1,.012,pan=.3),play(H,[x for x in e if 54<=x[2]<62],b,n,.12,.012,pan=-.3),play(T,[x for x in e if x[2]>=62],b,n,.1,.012,pan=.1))
    elif id=='o5': H=bank(R(vs,'Horn/sus'),num(r'_v(\d)')); e,b,n=P('p'); o=play(H,[x for x in e if x[2]<68],b,n,.35,.12,vel=.6)
    elif id=='o6': B=bank(R(vs,'Strings/Harp'),const); e,b,n=P('a'); o=play(B,e,b,n,1.2)
    elif id=='o7': B=bank([f for f in R(vs,'Organ/Quiet')+R(vc,'Pipe Organ') if 'Man3Quiet_' in f and re.search(r'_[A-G]#?\d_',f)],const); e,b,n=P('p'); o=play(B,e,b,n,.25,.03)
    elif id=='m1':
        B=bank([f for f in R(vc,'Vibraphone')],num(r'_v(\d)')); e,b,n=P('a'); o=play(B,e,b,n,1.0); t=np.arange(len(o))/SR; w=.22*np.sin(2*np.pi*5*t); o=o*np.stack([1+w,1-w],1)
    elif id=='m2': B=bank(R(vc,'Marimba'),lambda b:{'soft':1,'med':2,'loud':3}.get(re.search(r'soft|med|loud',b)[0])); e,b,n=P('a'); o=play(B,e,b,n,.8,shift=-12 if 0 else 0)
    elif id=='m3': B=bank(R(vc,'Kalimba'),const); e,b,n=P('a'); o=play(B,e,b,n,.9)
    elif id=='m4': B=bank(R(vc,'Glockenspiel'),lambda b:{'soft':1,'medium':2,'loud':3}[re.search(r'soft|medium|loud',b)[0]]); e,b,n=P('a'); o=play(B,e,b,n,1.2,shift=12)
    elif id=='m5': B=bank(R(vc,'Wine Glasses'),const); e,b,n=P('p'); o=play(B,[x for x in e if x[2]>56],b,n,.8,.5,shift=12)
    elif id=='t1': B=bank([f for f in R('emily','notes')if rr(f)],lambda b:{'p':1,'mp':2,'mf':3,'f':4}[b.split('_')[1]]); e,b,n=P('g'); o=play(B,e,b,n,.2)
    elif id=='t2': B=bank([f for f in R('bgg','staccato')if rr(f)],const); e,b,n=P('a'); o=play(B,[(i*.25,.2,x[2],x[3]*(1 if i%4 in(0,3) else .7)) for i in range(64) for x in[e[i//2]]],b,n,.1,shift=0)
    elif id=='t3': B=bank([f for f in R('bgg','twang')if rr(f)],lambda b:{'p':1,'mp':2,'mf':3,'f':4}[b.split('_')[2]]); e,b,n=P('g'); o=play(B,e,b,n,.2)
    elif id=='t4': B=bank([f for f in R('meat','pizz')if rr(f) and 'perc' not in f],num(r'vl(\d)')); e,b,n=P('b'); o=play(B,e,b,n,.09,mono=True)
    elif id=='w1': B=bank([f for f in R(vc,'Saxophone')if 'var1' in f or 1],num(r'var(\d)')); e,b,n=P('l'); o=play(B,e,b,n,.12,.015,layers=1,mono=True,shift=-12)
    elif id=='w2': B=bank([f for f in R(vs,'LDFlute')if f.endswith('_1.wav')],const); e,b,n=P('l'); o=play(B,e,b,n,.14,.02,mono=True,shift=12)
    s=.2/np.sqrt((o**2).mean()); print('   ',id,'nan',np.isnan(o).any()); o=o*s; np.nan_to_num(o).astype(np.float32).tofile('dry/%s.f32'%id)
if __name__=='__main__':
    ids=sys.argv[1:] or 'e1 e2 e3 g1 g2 g3 g4 o1 o2 o3 o4 o5 o6 o7 m1 m2 m3 m4 m5 t1 t2 t3 t4 w1 w2'.split()
    with ProcessPoolExecutor(4) as p:
        for i,r in zip(ids,[p.submit(go,i) for i in ids]):
            try: r.result()
            except Exception as x: print('PROBLEM',i,repr(x))
