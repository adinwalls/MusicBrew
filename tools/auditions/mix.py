import numpy as np,shutil
SR=48000; rng=np.random.default_rng(4)
L=lambda i:np.fromfile('out/%s.f32'%i,np.float32).reshape(-1,2).astype(float)
def box(n,bpm,kind):          # a little preset rhythm box, made from scratch
    o=np.zeros(n); q=60/bpm*SR
    def add(t,x): a=int(t*q); x=x[:max(0,n-a)]; o[a:a+len(x)]+=x
    t=np.arange(SR//3)/SR; k=np.sin(2*np.pi*(52*t+26*.03*(1-np.exp(-t/.03))))*np.exp(-t/.09)*.9
    nz=rng.standard_normal(len(t)); hp=lambda x:np.diff(x,prepend=0)
    h=hp(hp(nz))*np.exp(-t/.018)*.10; s=(hp(nz)*.28*np.exp(-t/.06)+.35*np.sin(2*np.pi*190*t)*np.exp(-t/.05)); c=sum(np.sin(2*np.pi*f*t) for f in(2480,))*np.exp(-t/.02)*.25
    for b in range(4):
        z=b*4
        if kind=='waltzless':
            for x in(0,1.5,2.5): add(z+x,k)
            for x in(1,3): add(z+x,s)
            for x in np.arange(0,4,.5): add(z+x,h*(1 if x%1 else .6))
        else:
            for x in(0,2.75): add(z+x,k)
            for x in(1.5,3): add(z+x,c)
            for x in np.arange(0,4,.25): add(z+x,h*(.9 if x%1==.5 else .45))
            add(z+2,s*.6)
    y=np.fft.rfft(o); f=np.fft.rfftfreq(n,1/SR); y*=1/np.sqrt(1+(f/7500)**4); return np.repeat(np.fft.irfft(y,n)[:,None],2,1)
def lev(x,g): return x*g*.1/np.sqrt((x**2).mean())
def save(i,o): o.astype(np.float32).tofile('clips/%s.f32'%i)
for i in 'y1 y2 y3 y4 y5 y6 y7 y8 y9 yA q1 q2 q3 n1 n2 n3 n5 n6'.split(): shutil.copy('out/%s.f32'%i,'clips/')
for i,st,ch,g,kind in(('z1','q1','c1',.55,None),('z2','x1','c1',.5,'waltzless'),('z3','x2','c2',.7,'soft')):
    a,b=L(st),L(ch); o=lev(a,1)+lev(b,g)
    if kind: o+=lev(L('r1'),.6)+lev(box(len(o),84,kind),.42 if kind=='waltzless' else .3)
    save(i,o)
