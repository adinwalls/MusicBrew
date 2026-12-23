import mido,json,importlib.util,concurrent.futures as cf,sys
s=importlib.util.spec_from_file_location('a','/tmp/claude-0/s/522525640103/scratchpad/pl/arrange.py');A=importlib.util.module_from_spec(s);s.loader.exec_module(A)
GM={35:'kick',36:'kick',38:'snare',40:'snare',37:'sidestick',39:'snare',42:'hat_closed',44:'hat_pedal',46:'hat_open',41:'tom_lo',43:'tom_lo',45:'tom_mid',47:'tom_mid',48:'tom_hi',50:'tom_hi',49:'crash',57:'crash2',55:'crash2',52:'crash2',51:'ride',59:'ride',53:'ride_bell'}
D=A.G+'x/CC0-midis/midis/'
def read(f,tr,a,b,sh=0):
    m=mido.MidiFile(D+f);T=m.ticks_per_beat;out=[]
    for i in tr:
        t=0;on={}
        for x in m.tracks[i]:
            t+=x.time/T
            if x.type=='note_on' and x.velocity: on[x.note]=(t,x.velocity)
            elif x.type in('note_off','note_on') and x.note in on:
                s,v=on.pop(x.note)
                if a-.05<=s<b-.05: out.append([s-a,min(t,b)-s,x.note+sh,.25+.65*v/127])
    return out
def drums(f,a,b,id):
    m=mido.MidiFile(D+f);T=m.ticks_per_beat;o=[]
    for tr in m.tracks:
        t=0
        for x in tr:
            t+=x.time/T
            if x.type=='note_on' and x.velocity and x.channel==9 and a-.05<=t<b-.05 and x.note in GM: o.append('%.3f %s %.2f'%(max(0,t-a),GM[x.note],x.velocity/127))
    p=A.P+'ev/'+id+'.dr'; open(p,'w').write('\n'.join(o)); return 'file:'+p,len(o)
L=[('b16','sitar-jam.mid',[4],64,140,'bass',-12,'Sitar jam'),('b17','3 off.mid',[6],64,160,'bass',-12,'3 off'),('b18','android-observation-room.mid',[5],32,123,'bass',-12,'Android observation room'),('b19','maybe.mid',[3],64,155,'upright-bass',-12,'Maybe'),
   ('k16','maybe.mid',[1,2],64,155,'piano',0,'Maybe'),('k17','movin-on.mid',[1,2],96,140,'piano',0,"Movin' on"),('k18','arena-rock.mid',[1],168,140,'piano',0,'Arena rock')]
it=[]
def go(l):
    id,f,tr,a,bpm,inst,sh,n=l; e=read(f,tr,a,a+32,sh); d,c=drums(f,a,a+32,id); return A.render(id,inst,e,bpm,32,d if c else 'none','swirly'),c
with cf.ThreadPoolExecutor(3) as x:
    for l,r in zip(L,x.map(go,L)): print(l[-1],r); it.append(dict(id=l[0],kind='bass' if l[0][0]=='b' else 'keys',style='PD',piece=l[-1],sound=l[5],bpm=l[4]))
json.dump(it,open(A.P+'items_pd.json','w'))
