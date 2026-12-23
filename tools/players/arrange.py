import json,glob,os,subprocess,sys,concurrent.futures as cf
import numpy as np, soundfile as sf
P='/tmp/claude-0/s/522525640103/scratchpad/pl/'; G=P+'../gs/'; RES='/home/user/musicbrew/resources'; O=P+'page/'; os.makedirs(O,exist_ok=True); os.makedirs(P+'ev',exist_ok=True)
takes=json.load(open(P+'takes.json')); NM='C C# D D# E F F# G G# A A# B'.split(); PC={n:i for i,n in enumerate(NM)}; PC.update(Db=1,Eb=3,Gb=6,Ab=8,Bb=10)
Q={'maj':(0,4,7),'min':(0,3,7),'7':(0,4,7,10),'min7':(0,3,7,10),'maj7':(0,4,7,11),'hdim7':(0,3,6,10)}
def chord(s): r,q=(s.split('/')[0].split(':')+['maj'])[:2]; return PC[r],Q.get(q,(0,4,7))
def pr(s):  # "Dm7 G7 Cmaj7"
    out=[]
    for c in s.split():
        r=c[:2] if len(c)>1 and c[1] in '#b' else c[:1]; q={'':'maj','m':'min','m7':'min7','7':'7','maj7':'maj7','m7b5':'hdim7'}[c[len(r):]]; out.append((PC[r],Q[q]))
    return out
STY={'Rock':(['A D F#m E','Em C G D','G F C G'],'rock'),'Funk':(['Em7 A7 Em7 A7','Dm7 G7 Dm7 G7','Cm7 Cm7 F7 G7'],'funk'),'Jazz':(['Dm7 G7 Cmaj7 A7','Gm7 C7 Fmaj7 D7','Cm7 F7 Bbmaj7 G7'],'jazz'),
     'BN':(['Dm7 G7 Cmaj7 Cmaj7','Am7 D7 Gmaj7 E7','Fmaj7 Dm7 Gm7 C7'],'bossa'),'SS':(['C Am F G','G D Em C','D A Bm G'],'ss')}
BASS={'Rock':['00','02','03'],'Funk':['00','02','04'],'Jazz':['01','02','05'],'BN':['01','03','05'],'SS':['00','01','04']}
KEYS={'Rock':['01','04','05'],'Funk':['00','01','04'],'Jazz':['00','03','05'],'BN':['02','03','04'],'SS':['02','03','05']}
DR={'Rock':('rock','big-rusty'),'Funk':('hh-8-04-001','swirly'),'Jazz':('swing','virtuosity'),'BN':('bossa','virtuosity'),'SS':('pop-7-09-010','swirly')}
rockg=[l.split() for l in open(RES+'/drummer/rock.txt') if l.startswith('groove ')]
def load(p,st):
    b=takes[p+'_'+st]; bpm=float(b.split('-')[1]); f=glob.glob(G+'jams/**/'+b+'.jams',recursive=True)[0]; j=json.load(open(f)); k=bpm/60; n=[];ch=None
    for a in j['annotations']:
        if a['namespace']=='note_midi': n+=[(d['time']*k,d['value'],d['duration']*k) for d in a['data']]
        if a['namespace']=='chord' and ch is None: ch=[(d['time']*k,chord(d['value'])) for d in a['data']]
    n.sort(); ev=[]
    for x in n:
        if ev and x[0]-ev[-1][0][0]<.05*k: ev[-1].append(x)
        else: ev.append([x])
    w,sr=sf.read(glob.glob(G+'wav/'+b+'*')[0]); w=np.diff(w,prepend=0)  # brighter: the attack, not the ring
    out=[]
    for e in ev:
        i=int(e[0][0]/k*sr); seg=w[i:i+int(.07*sr)]; pre=w[max(0,i-int(.03*sr)):i]
        lo=20*np.log10(np.sqrt(np.mean(seg**2))+1e-6) if len(seg) else -99
        out.append(dict(t=e[0][0],n=[(x[1],x[2],x[0]-e[0][0]) for x in e],db=lo))
    d=np.array([e['db'] for e in out]); a,z=np.percentile(d,10),np.percentile(d,95)
    for e in out: e['v']=float(np.clip((e['db']-a)/max(6,z-a),0,1.05))
    # the recording's constant lateness comes off, the player's own pushes and drags stay
    off=[(e['t']+.25)%1-.25 for e in out if abs((e['t']+.25)%1-.25)<.13]; m=float(np.median(off))
    for e in out: e['t']-=m
    def at(t):
        c=ch[0][1]
        for s,x in ch:
            if s<=t+1e-6: c=x
        return c
    bars=int(j['file_metadata']['duration']*k/4+.01); 
    for e in out:
        t=e['t']; c=at(max(0,t)); nx=at(t+.6); e['push']=False
        if nx!=c:
            f=lambda c:np.mean([(round(x[0])-c[0])%12 in c[1] for x in e['n']])
            if f(nx)>f(c): c=nx; e['push']=True
        e['c']=c; e['iv']=[(round(x[0])-c[0])%12 for x in e['n']]
    return bpm,bars,out
def window(ev,bars):  # the eight bars with the most life and no gaps
    best=None
    for s in range(0,bars-7):
        x=[e for e in ev if s*4-.3<=e['t']<s*4+31.7]; g=[len([e for e in x if s*4+4*b-.3<=e['t']<s*4+4*b+3.7]) for b in range(8)]
        sc=min(g)+.3*np.mean(g)-.5*np.std(g)
        if best is None or sc>best[0]: best=(sc,s)
    s=best[1]; r=[]
    for e in ev:
        if s*4-.12<=e['t']<s*4+31.7: r.append(dict(e,t=max(0,e['t']-s*4)))
    return r
def deg(iv,c):  # an interval the guitarist played, as the same step of the new chord
    q=c[1]; 
    if iv in(3,4): return q[1]
    if iv in(6,7,8): return q[2]
    if iv in(10,11): return q[3] if len(q)>3 else 12
    return {0:0,1:2,2:2,5:5,9:9}[iv]
def near(pc,ref,lo,hi):
    c=[n for n in range(lo,hi+1) if n%12==pc%12]; return min(c,key=lambda n:abs(n-ref))
def bass(ev,prog,st,seed):
    rng=np.random.default_rng(seed); out=[]; prev=36; C=lambda b:prog[min(7,max(0,int(b)))%4]
    gap={'Rock':.4,'Funk':.22,'Jazz':.9,'BN':.4,'SS':.45}[st]
    low=[dict(e,lo=min(range(len(e['n'])),key=lambda i:e['n'][i][0])) for e in ev]
    if st=='Jazz':  # walks in quarters on the guitarist's own time and loudness
        for b in range(8):
            c,nx=C(b),C(b+1) if b<7 else prog[0]; r=near(c[0],prev,28,43); up=r<36; s=1 if up else -1
            tones=[r,r+s*(c[1][1] if up else 12-c[1][2]),r+s*(c[1][2] if up else 12-c[1][1])]
            nr=near(nx[0],tones[2],28,43); app=nr+(1 if tones[2]>nr else -1)
            if app==tones[2]: app=nr-(1 if tones[2]>nr else -1)
            for q,n in enumerate(tones+[app]):
                t=b*4+q; e=min(ev,key=lambda e:abs(e['t']-t)); d=e['t']-t; d=d if abs(d)<.12 else 0.02
                out.append([t+d,.92,n,.55+.25*e['v']+(.06 if q%2 else 0)])
                if rng.random()<.12 and q==1: out.append([t+.66+d,.25,n,.4])
            prev=nr
        return out
    for b in range(8):
        c=C(b); r=near(c[0],prev if b else 34,28,41); prev=r; bar=[e for e in low if (int((e['t']+.3)//4)==b)]
        kept=[]; 
        for e in sorted(bar,key=lambda e:-(e['v']+.8*(e['n'][e['lo']][0]<52)+.7*(abs((e['t']+.5)%1-.5)<.15)+(1 if abs(e['t']-4*b)<.3 else 0))):
            isl=e['n'][e['lo']][0]<53
            if not isl and st in('BN','SS'): continue
            if not isl and st=='Funk' and e['v']<.5: continue
            if all(abs(e['t']-k['t'])>=gap for k in kept): kept.append(e)
            if len(kept)>={'Rock':8,'Funk':7,'BN':4,'SS':4}[st]: break
        kept.sort(key=lambda e:e['t'])
        if not kept or abs(kept[0]['t']-4*b)>.35: kept.insert(0,dict(t=4*b+.01,n=[(40,.8,0)],lo=0,v=.7,iv=[0]))
        for i,e in enumerate(kept):
            iv=e['iv'][e['lo']]; pos=e['t']-4*b; isl=e['n'][e['lo']][0]<53
            if i==0: n=r
            elif st=='Rock': n=r if (iv not in(7,) or pos<2) else r+7
            elif st=='BN': n=r+7 if 1.3<pos<3.4 and r+7<=48 else (r-5 if 1.3<pos<3.4 else r)
            elif st=='SS': n=r+deg(iv,c) if iv in(0,7,3,4) else (r+7 if 1.5<pos<3 else r)
            else: n=(r+12) if not isl else r+deg(iv,c)
            if n>50: n-=12
            last=i==len(kept)-1 and pos>=3.2 and st in('Rock','Funk','SS')
            if last and prog[(b+1)%4]!=c:
                nr=near(prog[(b+1)%4][0],r,28,41); n=nr+(-2 if nr>r else 2) if abs(nr-r)>2 else n
            nxt=kept[i+1]['t'] if i+1<len(kept) else 4*b+4
            L=(nxt-e['t'])*{'Rock':.95,'Funk':.55,'BN':.9,'SS':.97}[st]
            if st=='Funk': L=min(L,.7)
            out.append([e['t'],max(.12,min(L,3.5)),n,.5+.42*e['v']])
    return out
def voice(c,prev,k):  # closest hand shape to the one before
    pcs=[(c[0]+i)%12 for i in c[1]]; 
    if len(pcs)>3: pcs=pcs[1:]                      # the root is in the left hand
    best=None
    for r in range(3):
        o=pcs[r:]+pcs[:r]
        for base in range(53,68):
            if base%12!=o[0]: continue
            v=[base]
            for p in o[1:]: v.append(v[-1]+((p-v[-1])%12))
            if v[-1]>77: continue
            s=sum(abs(a-b) for a,b in zip(v,prev))
            if best is None or s<best[0]: best=(s,v)
    return best[1]
def keys(ev,prog,st,seed):
    out=[]; prev=[59,63,66]; pl=40; C=lambda b:prog[min(7,max(0,int(b)))%4]; vs=[]
    for b in range(8): prev=voice(C(b),prev,3); vs.append(prev)
    gap={'Rock':.7,'Funk':.23,'Jazz':.45,'BN':.4,'SS':.7}[st]
    def B(e): b=int((e['t']+.3)//4); return min(7,b)
    big=[e for e in ev if len(e['n'])>=(3 if st!='BN' else 2)]; kept=[]
    if st!='SS' or len(big)>len(ev)*.5:
        for e in sorted(big if len(big)>8 else ev,key=lambda e:-(e['v']+.6*(abs((e['t']+.5)%1-.5)<.15)+.8*(abs((e['t']+2)%4-2)<.25))):
            if all(abs(e['t']-k['t'])>=gap for k in kept): kept.append(e)
        cap={'Rock':4,'Funk':7,'Jazz':4,'BN':5,'SS':4}[st]; cnt=[0]*8; k2=[]
        for e in kept:
            if cnt[B(e)]<cap: cnt[B(e)]+=1; k2.append(e)
        kept=sorted(k2,key=lambda e:e['t'])
    # single notes between the chords follow the guitarist's line
    line=[e for e in ev if len(e['n'])<=2 and max(x[0] for x in e['n'])>=52 and all(abs(e['t']-k['t'])>=.2 for k in kept)] if st in('SS','Rock','Jazz') else []
    if st=='Rock' or st=='Jazz': line=[e for e in line if len(e['n'])==1 and e['v']>.4]
    if st=='SS' and kept and len(line)>=24: kept=[]
    if st=='SS' and not kept and len(line)<24:   # few single notes in this take: play its strums as chords
        for e in sorted(ev,key=lambda e:-(len(e['n'])*.2+e['v']+.8*(abs((e['t']+2)%4-2)<.25))):
            if all(abs(e['t']-k['t'])>=.7 for k in kept) and sum(B(k)==B(e) for k in kept)<4: kept.append(e)
        kept.sort(key=lambda e:e['t']); line=[e for e in line if all(abs(e['t']-k['t'])>=.2 for k in kept)]
    for i,e in enumerate(kept):
        b=B(e); v=vs[b]; nxt=kept[i+1]['t'] if i+1<len(kept) else 32; src=np.median([x[1] for x in e['n']]); d=nxt-e['t']
        push=e['push'] and b<7 and e['t']-4*b>3.2
        if push: v=vs[b+1]; b=b+1
        L=min(d*.96,3.8) if st in('Rock','SS') else min(d*.9,max(.15,src*(.6 if st=='Funk' else 1)))
        notes=v if (len(e['n'])>2 or st in('BN','Jazz')) else v[1:]
        for j,n in enumerate(notes): out.append([e['t']+min(.02,j*.005),L,n,(.36+.42*e['v'])*(1.06 if j==len(notes)-1 else .92)])
    ln=None
    for i,e in enumerate(line):
        b=B(e); c=C(b); k=int(np.argmax([x[0] for x in e['n']])); n=near(c[0]+deg(e['iv'][k],c),e['n'][k][0]+7,57,79)
        if n==ln and st!='SS': continue
        ln=n; L=min((line[i+1]['t'] if i+1<len(line) else 32)-e['t']+(.8 if st=='SS' else 0),4*b+4-e['t'],2); out.append([e['t'],max(.2,L),n,.34+.36*e['v']])
    # left hand
    for b in range(8):
        c=C(b); r=near(c[0],pl,33,47); pl=r; e=min(ev,key=lambda e:abs(e['t']-4*b)); d=e['t']-4*b if abs(e['t']-4*b)<.2 else .01; v=.42+.25*e['v']
        if st in('Rock','SS'): out+= [[4*b+d,1.95,r,v],[4*b+2+d,1.85,r+(7 if st=='SS' else 0),v*.86]]+([[4*b+d,3.8,r+12,v*.75]] if st=='Rock' else [])
        elif st=='BN': out+=[[4*b+d,1.4,r,v],[4*b+1.5+d,2.3,r+7,v*.85]]
        elif st=='Jazz': out+=[[4*b+d,2.6,r,v*.9],[4*b+d,2.6,r+(c[1][3] if len(c[1])>3 else 7),v*.8]]
        else: out+=[[4*b+d,.7,r,v]]+([[4*b+2.5+d,.3,r+12,v*.8]] if b%2 else [])
    # one finger per key: a note ends when it is struck again
    out.sort(); 
    for i,x in enumerate(out):
        for y in out[i+1:]:
            if y[2]==x[2] and y[0]<x[0]+x[1]: x[1]=max(.08,y[0]-x[0]-.02); break
    return out
SND={'bass':{'Rock':['bass']*3,'Funk':['bass','fm-slap','bass'],'Jazz':['upright-bass']*3,'BN':['upright-bass']*3,'SS':['bass','upright-bass','bass']},
     'keys':{'Rock':['piano','upright','piano'],'Funk':['epiano','epiano-wide','epiano'],'Jazz':['piano','epiano','upright'],'BN':['epiano','piano','epiano'],'SS':['felt','upright','piano']}}
def lin(x): return 10**(x/20)
def render(id,inst,ev,bpm,beats,dr,kit):
    f=P+'ev/'+id+'.txt'; open(f,'w').write(''.join('%.4f %.4f %d %.3f\n'%(max(0,t),l,n,min(1,max(.08,v))) for t,l,n,v in sorted(ev)))
    subprocess.run([P+'play',RES,inst,f,str(bpm),str(beats),P+'ev/'+id+'.f32',dr,kit],check=True)
    x=np.fromfile(P+'ev/'+id+'.f32',np.float32).reshape(-1,4); os.remove(P+'ev/'+id+'.f32'); m,d=x[:,:2],x[:,2:]
    rms=lambda a:np.sqrt(np.mean(a**2))+1e-9
    m=m*(lin(-20)/rms(m)); d=d*(lin(-23)/rms(d)) if rms(d)>1e-6 else d
    g=1.0; r=[]
    for s,y in (('',m*g),('_d',(m+d)*g)):
        y=y.copy(); n=int(.8*48000); y[-n:]*=np.linspace(1,0,n)[:,None]
        subprocess.run(['ffmpeg','-v','error','-y','-f','f32le','-ar','48000','-ac','2','-i','-','-af','alimiter=limit=0.9:attack=4:release=60:level=false','-b:a','128k','-map_metadata','-1',O+id+s+'.mp3'],input=y.astype(np.float32).tobytes(),check=True)
    return id,round(len(x)/48000,1),len(ev),round(g,2),round(20*np.log10(rms(m*g)),1)
if __name__=='__main__':
    jobs=[];items=[]
    for kind,T in(('bass',BASS),('keys',KEYS)):
        i=0
        for st in('Rock','Funk','Jazz','BN','SS'):
            for q,p in enumerate(T[st]):
                i+=1; id=('b' if kind=='bass' else 'k')+str(i); ps=STY[st][0][q]; bpm,bars,ev=load(p,st); ev=window(ev,bars); prog=pr(ps)
                notes=(bass if kind=='bass' else keys)(ev,prog,st,i); dr,kit=DR[st]
                if dr=='rock': dr=min(rockg,key=lambda g:abs(float(g[2])-bpm))[1]
                inst=SND[kind][st][q]; jobs.append((id,inst,notes,bpm,32,dr,kit)); items.append(dict(id=id,kind=kind,style=st,player=int(p)+1,sound=inst,bpm=int(bpm),chords=ps))
    with cf.ThreadPoolExecutor(4) as x:
        for r in x.map(lambda j:render(*j),jobs): print(*r,flush=True)
    json.dump(items,open(P+'items.json','w'))
