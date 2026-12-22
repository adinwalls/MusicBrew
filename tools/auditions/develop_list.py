from develop import *
# id: name, words, [(sampled sound, how much, transpose, lowest, highest note)], processing, bus "drive lowcut low high chorus hz comp space mix echo echomix"
D={
'n1':('Warm analog bass 2','Small amp and speaker blended in, worn tape',[],lambda x:tape(cab(x,.4),.45),'.1 30 1 2 0 .5 .5 0 9 0 0'),
'b2':('FM punch','A real double bass pluck on the front of each note, through a small amp',[('upright-bass',.4,0,0,127)],lambda x:tape(cab(x,.35),.3),'.1 32 1 2 0 .5 .5 0 8 0 0'),
'b3':('808 slide','Its overtones driven through a speaker, so it also speaks on a phone; the sub stays clean',[],lambda x:tape(cab(x,.45,6,3200,150),.3),'.1 26 0 1 0 .5 .4 0 5 0 0'),
'b4':('Fold growl','Slow phaser, then an amp',[],lambda x:cab(phaser(x,.18,300,2600,.8),.5),'.1 32 1 1 0 .5 .5 0 9 0 0'),
'b5':('Picked string','A real double bass underneath, wooden body, small amp',[('upright-bass',.55,0,0,127)],lambda x:cab(body(x,.3,5),.35),'.1 36 1.5 2 0 .5 .6 1 9 0 0'),
'b6':('Reese','Slow phaser and a filter that breathes; the bottom stays in the middle, the top goes wide',[],lambda x:wide(cab(phaser(move(x,1100,3.5,.11),.09,200,1800,.7),.4),1.7,170),'.1 30 1 1 0 .5 .5 0 9 0 0'),
'b7':('Solid FM','Double bass pluck, amp, tape',[('upright-bass',.4,0,0,127)],lambda x:tape(cab(x,.4),.5),'.1 32 1 2 0 .5 .6 0 8 0 0'),
'b8':('Sequence bass','A filter that opens and closes over the pattern, tape',[],lambda x:tape(cab(move(x,900,6,.06,-1.5),.3),.4),'.1 34 0 2 0 .5 .5 0 9 2 16'),
'y6':('FM slap bass','Double bass pluck and a wooden body',[('upright-bass',.35,0,0,127)],lambda x:cab(body(x,.22,8),.3),'.1 36 1 2 0 .5 .6 1 9 0 0'),
'k1':('FM keys','A real electric piano underneath, phaser, stereo sway, tape',[('epiano',.75,0,0,127)],lambda x:wide(tape(rot(phaser(x,.22,300,2400,.55),.8,.18,5),.35),.8,200),'.1 50 1.5 2 0 .5 .4 7 20 0 0'),
'k3':('Poly keys','Felt piano underneath, string-machine ensemble, tape',[('felt',.6,0,0,127)],lambda x:tape(ens(x,.5),.55),'.1 60 1.5 2 0 .5 .5 13 20 0 0'),
'k4':('Super pluck','A real harp on every note',[('harp',.7,0,0,127)],lambda x:body(x,.2,3),'.05 90 1 2 0 .5 .3 6 22 3 24'),
'k5':('Glass pluck','Real thumb piano on every note, rubbed glass haze behind',[('kalimba',.6,0,0,127),('wine-glasses',.3,-12,0,127)],lambda x:tape(x,.2),'.05 90 1 2 0 .5 .3 13 26 3 26'),
'y4':('FM electric piano','A real electric piano underneath, slow phaser, stereo tremolo, a touch of amp',[('epiano',.75,0,0,127)],lambda x:rot(cab(phaser(x,.2,350,2600,.5),.18),4.4,.16,5),'.1 50 1.5 2 0 .5 .5 7 22 0 0'),
'y7':('FM brass','Real horns inside the sound, tape',[('horns',.7,0,0,127)],lambda x:tape(breath(x,.05),.4),'.15 70 1.5 2 .2 .4 .5 4 24 0 0'),
'y9':('Home keyboard organ','Real pipes underneath, out of its own little speaker, slowly turning',[('chapel-organ',.7,0,0,127)],lambda x:wide(tape(rot(cab(x,.35,3,5200),.8,.2,6),.5),.6,200),'.1 60 2 1 0 .5 .5 1 20 0 0'),
'y1':('Big brass pad','Horn grains inside, a filter that breathes, tape',[('horn-cloud',.8,0,0,127)],lambda x:wide(tape(move(x,2200,3.2,.07),.4),1.25),'.1 40 1.5 2 0 .5 .4 14 34 0 0'),
'y3':('Ensemble strings','A real string section inside, slow phaser, tape',[('strings',.75,0,0,127)],lambda x:tape(phaser(x,.12,250,3000,.6),.45),'.1 60 1.5 1 0 .5 .4 13 30 0 0'),
'y8':('FM glass pad','Flute, violas and wine glasses in tiny pieces, a filter that breathes',[('breath-glass',.8,0,0,127)],lambda x:wide(move(breath(x,.05),3000,3,.08),1.3),'.1 55 2 1 .2 .3 .4 14 36 0 0'),
'n3':('Wave pad 2','Bowed metal and air, a filter that breathes, tape',[('bowed-metal',.7,0,0,127)],lambda x:wide(tape(move(breath(x,.06),2400,3,.07),.4),1.3),'.1 45 1.5 2 0 .5 .4 14 36 0 0'),
'n5':('Vintage strings 2','A real string section inside, tape',[('strings',.5,0,0,127),('string-cloud',.5,0,0,127)],lambda x:wide(tape(move(x,3500,2.5,.09),.55),1.2),'.15 60 1.5 2 0 .5 .4 13 32 0 0'),
'p2':('Tone organ','Real pipes underneath, slowly turning speaker, amp',[('chapel-organ',.8,0,0,127)],lambda x:wide(rot(cab(x,.25),.75,.24,7),.65,200),'.15 45 1.5 1 0 .5 .4 13 26 0 0'),
'p3':('Haze pad','Soft piano and violas in tiny pieces, air, tape',[('felt-cloud',.8,0,0,127)],lambda x:wide(tape(move(breath(x,.08),2200,3,.08),.7),1.3),'.1 45 1.5 2 .2 .3 .4 21 36 0 0'),
'p4':('Super pad','Violins and cellos in tiny pieces, slow phaser, a filter that breathes',[('string-cloud',.8,0,0,127)],lambda x:wide(phaser(move(x,2600,3,.07),.07,300,3500,.5),1.3),'.1 50 1.5 2 0 .5 .4 14 34 0 0'),
'q1':('Strum plate, classic','A real harp under the plate, wooden body',[('harp',.7,0,0,127)],lambda x:tape(body(x,.18,4),.25),'.05 120 1 2 .25 .5 .3 13 26 0 0'),
'q3':('Strum plate, worn tape','A soft bell and harp under it, much older tape',[('harp',.5,0,0,127),('vibraphone',.35,0,0,127)],lambda x:tape(cab(x,.25,3,5000),1.0),'.15 110 1.5 2 .2 .4 .4 1 22 3 18'),
'z1':('Chords and strum','Real pipes behind the chords, a real harp on the strum',[],lambda x:tape(x,.35),'.05 90 1.5 2 .2 .5 .3 13 26 0 0'),
'l1':('Glide lead','Through a small amp, with tape and air',[],lambda x:tape(cab(breath(x,.05),.5,5),.35),'.1 100 .5 2 .2 .4 .5 7 22 3 22'),
'l2':('Soft lead','A real flute inside, breath, tape',[('flute',.7,0,0,127)],lambda x:tape(breath(x,.08),.4),'.1 110 1 2 .2 .3 .5 13 28 4 20'),
}
BPM=lambda i:float(open('ev/%s.bpm'%i).read())
def layer(i,snd,shift=0):
    e=[l.split() for l in open('ev/%s.txt'%i)]; f='lay/%s_%s'%(i,snd); open(f+'.txt','w').write('\n'.join('%s %s %d %s'%(a,b,int(c)+shift,v) for a,b,c,v in e))
    subprocess.run(['../samp/level',R,snd,f+'.txt',str(BPM(i)),f+'.f32'],check=True,stdout=subprocess.DEVNULL); return L(f+'.f32')
def go(i):
    n,d,lay,fx,bus=D[i]
    if i=='z1':
        a,b=L('dry/q1.f32'),L('dry/c1.f32'); x=lev(a)+lev(b,.55); x=x+lev(fit(layer('q1','harp'),len(x)),.6)+lev(fit(layer('c1','chapel-organ'),len(x)),.45)
    else:
        x=lev(L('dry/%s.f32'%i))
        for s,g,sh,_,_ in lay: x=x+lev(fit(layer(i,s,sh),len(x)),g)
    y=lev(fx(x),2); assert np.isfinite(y).all(); y.astype(np.float32).tofile('dry2/%s.f32'%i); return i,abs(y).max()
if __name__=='__main__':
    ids=sys.argv[1:] or list(D)
    with ProcessPoolExecutor(4) as p:
        for r in p.map(go,ids): print(*r[:1],'%.1f'%r[1],end='; ')
    open('bus.txt','w').write(''.join('%s %s %s\n'%(i,D[i][4],BPM('q1' if i=='z1' else i)) for i in ids))
