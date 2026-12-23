# one take per guitarist and style: steady tempo, plenty of low notes near the bar line
import json,glob,os,collections
D='/tmp/claude-0/s/522525640103/scratchpad/gs/jams'; W={'Rock':(85,150),'Funk':(95,120),'Jazz':(105,155),'BN':(115,150),'SS':(65,110)}
best={}
for f in sorted(glob.glob(D+'/**/*_comp.jams',recursive=True)):
    b=os.path.basename(f)[:-5]; p,r=b.split('_')[:2]; st=''.join(c for c in r.split('-')[0] if not c.isdigit()); bpm=float(r.split('-')[1])
    j=json.load(open(f)); n=[(d['time']*bpm/60,d['value']) for a in j['annotations'] if a['namespace']=='note_midi' for d in a['data']]
    bars=int(j['file_metadata']['duration']*bpm/240+.01); one=sum(any(abs(t-4*k)<.3 and v<53 for t,v in n) for k in range(bars))/bars
    s=one+(0 if W[st][0]<=bpm<=W[st][1] else -1)+(.1 if '1-' not in r[:6] else 0); k=(p,st)
    if k not in best or s>best[k][0]: best[k]=(round(s,2),b)
json.dump({'_'.join(k):v[1] for k,v in best.items()},open('/tmp/claude-0/s/522525640103/scratchpad/pl/takes.json','w'),indent=0); print(best)
