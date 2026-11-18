import sys,os,json,subprocess,numpy as np
sys.path.insert(0,os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','drummer'))
from groove import generate
from render import render, save_wav, SR
S=sys.argv[1];OUT=S+'/staging/audio/stems'
GROUPS={'kick':{36},'snare':{38,40,37},'hihat':{42,22,46,26,44},'toms':{48,50,45,47,43,58},'cymbals':{49,57,55,52,51,59,53}}
L=[.1,.5,.9];full={};parts={}
for d in ['drummer1','drummer7','drummer3']:
    for li in range(3):
        for ci in range(3):
            ev,bpm,_,_=generate(S+'/gmd/groove',d,'rock',L[li],L[ci],4,110,seed=1,fills=True)
            name=f'{d}_l{li}_c{ci}'
            f=render(ev,bpm,S+'/kit/brd',tail=2.0,normalize=False);full[name]=f;parts[name]={}
            for g,notes in GROUPS.items():
                sub=[e for e in ev if e[1] in notes]
                if not sub: continue
                spb=60.0/bpm;tl=max(0.1,len(f)/SR-max(q for q,_,_ in sub)*spb)
                x=render(sub,bpm,S+'/kit/brd',tail=tl,normalize=False)
                y=np.zeros_like(f);n=min(len(x),len(f));y[:n]=x[:n];parts[name][g]=y
            print(name,sorted(parts[name]),flush=True)
peak=max(np.abs(a).max() for a in full.values());gain=0.95/peak
index={}
for name,ps in parts.items():
    index[name]=sorted(ps)
    for g,y in ps.items():
        raw=(np.clip(y*gain,-1,1)*32767).astype('<i2').tobytes()
        subprocess.run(['ffmpeg','-v','error','-y','-f','s16le','-ar',str(SR),'-ac','2','-i','-','-b:a','112k',f'{OUT}/{name}_{g}.mp3'],input=raw,check=True)
    # sanity: stems sum to the full mix
    s=sum(ps.values());err=float(np.abs(s-full[name]).max()/ (np.abs(full[name]).max()+1e-9))
    index[name+'#err']=round(err,4)
json.dump(index,open(OUT+'/stems.json','w'),indent=0)
print('done gain',gain)
