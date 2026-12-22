import numpy as np,subprocess,sys
from concurrent.futures import ProcessPoolExecutor
SR=48000; R='/home/user/musicbrew/resources/instruments'
def L(f): return np.nan_to_num(np.fromfile(f,np.float32).reshape(-1,2).astype(float))
def lev(o,g=1): return o*g*.1/(np.sqrt((o**2).mean())+1e-12)
def fit(o,n): return o[:n] if len(o)>=n else np.pad(o,((0,n-len(o)),(0,0)))
def filt(o,H):   # H(f) complex or real
    n=len(o)+SR//2; q=np.fft.rfftfreq(n,1/SR); return np.fft.irfft(np.fft.rfft(o,n,axis=0)*H(q)[:,None],n,axis=0)[:len(o)]
def lp(o,f,k=2): return filt(o,lambda q:1/np.sqrt(1+(q/f)**(2*k)))
def hp(o,f,k=2): return filt(o,lambda q:1/np.sqrt(1+(f/np.maximum(q,1e-3))**(2*k)))
def move(o,f,m,rate=.08,ph=-1.2,k=1):    # a filter that breathes
    w=(.5+.5*np.sin(2*np.pi*rate*np.arange(len(o))/SR+ph))[:,None]; return lp(o,f,k)*(1-w)+lp(o,f*m,k)*w
def phaser(o,rate=.25,lo=250,hi=2200,amt=.8,K=14):   # six-stage; both sides sweep a little apart
    t=np.arange(len(o))/SR; c=np.geomspace(lo,hi,K); out=np.zeros_like(o)
    pos=[(K-1)*(.5+.5*np.sin(2*np.pi*rate*t+p)) for p in(0,.7)]
    for i,f in enumerate(c):
        y=filt(o,lambda q:((1-1j*q/f)/(1+1j*q/f))**3)
        for s in(0,1): out[:,s]+=y[:,s]*np.maximum(0,1-np.abs(pos[s]-i))
    return (o+amt*out)/(1+amt*.5)
def cab(o,mix=.3,drive=4,top=4500,low=95):     # through a small amp and speaker, blended in; the low end stays clean and central
    m=lev(hp(o,low),1.0); y=np.tanh(m*drive*2.5+.15)-np.tanh(.15); y=filt(y,lambda q:(1+.9*np.exp(-((q-130)/60)**2)+1.0*np.exp(-((q-2400)/900)**2))/np.sqrt(1+(q/top)**8)/np.sqrt(1+(low/np.maximum(q,.01))**4)); return lev(o,1-mix*.5)+lev(y,mix)
def body(o,mix=.3,seed=1,lo=140,hi=3800):      # a wooden box round it: a handful of short ringing resonances, different left and right
    g=np.random.default_rng(seed); n=int(.16*SR); t=np.arange(n)/SR; h=np.zeros((n,2))
    for i in range(22):
        f=lo*(hi/lo)**g.random(); d=.008+.035*(lo/f)**.5; 
        for s in(0,1): h[:,s]+=np.sin(2*np.pi*f*(1+.004*s)*t+g.uniform(0,6))*np.exp(-t/d)*g.uniform(.3,1)
    m=len(o)+n; y=np.fft.irfft(np.fft.rfft(o,m,axis=0)*np.fft.rfft(h,m,axis=0),m,axis=0)[:len(o)]; return lev(o,1)+lev(y,mix)
def delayread(o,d): k=np.arange(len(o)); return np.interp(k-d,k,o,left=0)
def tape(o,a=.5,seed=1):       # wow, flutter, head bump, soft saturation, rolled-off top, a breath of hiss under the notes
    g=np.random.default_rng(seed); t=np.arange(len(o))/SR; r=np.interp(t,np.arange(0,t[-1]+1,.35),g.standard_normal(len(np.arange(0,t[-1]+1,.35))))
    d=400+a*(95*np.sin(2*np.pi*.55*t)+45*r+5.5*np.sin(2*np.pi*6.3*t)); y=np.stack([delayread(o[:,s],d+6*s*a) for s in(0,1)],1)
    y=lev(y,1); y=np.tanh(y*(1+1.6*a)*2.2+.08)/2.2/(1+.9*a); y=filt(y,lambda q:(1+.35*a*np.exp(-((q-85)/45)**2))/np.sqrt(1+(q/(15000-8500*min(1,a)))**4)*(q>12))
    e=np.sqrt(lp((y**2).mean(1)[:,None]*np.ones(2),4,1).clip(0)); n=hp(lp(g.standard_normal(o.shape),7000,1),900,1); return y+n*e*.012*a
def rot(o,hz=.9,d=.3,cents=22):
    t=np.arange(len(o))/SR; w=2*np.pi*hz*t; dep=cents/1731*SR/(2*np.pi*hz); dep=min(dep,60)
    return np.stack([delayread(o[:,s],70+dep*np.sin(w+np.pi*s))*(1+d*np.sin(w+np.pi*s+1.2)) for s in(0,1)],1)
def ens(o,mix=.6):    # three wandering delays, as in the old string machines
    t=np.arange(len(o))/SR; m=o.mean(1); y=np.zeros_like(o)
    for i in range(3):
        d=(6+1.8*np.sin(2*np.pi*(.6*t+i/3))+.28*np.sin(2*np.pi*(6*t+i/3)))*.001*SR; z=delayread(m,d); y[:,0]+=z*(1,.6,.15)[i]; y[:,1]+=z*(.15,.6,1)[i]
    return o*(1-mix)+lev(y,1)*mix*np.sqrt((o**2).mean())/.1
def breath(o,a=.1,lo=900,hi=6000,seed=3):   # air that follows the playing
    g=np.random.default_rng(seed); n=lp(hp(g.standard_normal(o.shape),lo,1),hi,1); e=np.sqrt(lp((o**2).mean(1)[:,None]*np.ones(2),12,1).clip(0)); return o+lev(n*e,a*np.sqrt((o**2).mean())/.1)
def wide(o,w=1.3,below=160):    # the bottom in the middle, the rest a little wider
    lo=lp(o,below); hi=o-lo; m=hi.mean(1,keepdims=True); s=hi-m; return lo.mean(1,keepdims=True)*np.ones(2)+m+s*w
def swell(o,ms): return o
