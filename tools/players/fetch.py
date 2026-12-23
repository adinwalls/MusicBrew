import zipfile,io,urllib.request,sys,concurrent.futures as cf,os,threading
U='https://zenodo.org/api/records/3371780/files/audio_mono-pickup_mix.zip/content'; D='/tmp/claude-0/s/522525640103/scratchpad/gs/wav'
os.makedirs(D,exist_ok=True)
def rng(a,b):
    for t in range(6):
        try: return urllib.request.urlopen(urllib.request.Request(U,headers={'Range':f'bytes={a}-{b}'}),timeout=60).read()
        except Exception as e:
            err=e; import time; time.sleep(3*(t+1))
    raise err
r=urllib.request.urlopen(urllib.request.Request(U,headers={'Range':'bytes=0-0'})); size=int(r.headers['Content-Range'].split('/')[1])
tail=rng(size-200000,size-1)
class F(io.RawIOBase):
    def __init__(s): s.p=0
    def seekable(s): return True
    def readable(s): return True
    def tell(s): return s.p
    def seek(s,o,w=0): s.p=o if w==0 else (s.p+o if w==1 else size+o); return s.p
    def read(s,n=-1):
        if n<0: n=size-s.p
        a=s.p; s.p+=n
        return tail[a-(size-200000):a-(size-200000)+n] if a>=size-200000 else rng(a,a+n-1)
z=zipfile.ZipFile(F()); L=[i for i in z.infolist() if '_comp_' in i.filename]
print(size,len(L),L[0].filename,sum(i.compress_size for i in L)//1000000,flush=True)
import zlib,struct
def one(i):
    out=D+'/'+os.path.basename(i.filename)
    if os.path.exists(out): return
    b=rng(i.header_offset,i.header_offset+30+600+i.compress_size); n,e=struct.unpack('<HH',b[26:30]); d=b[30+n+e:30+n+e+i.compress_size]
    if i.compress_type==8: d=zlib.decompress(d,-15)
    assert len(d)==i.file_size; open(out,'wb').write(d)
want=set(__import__('json').load(open('/tmp/claude-0/s/522525640103/scratchpad/pl/takes.json')).values()); L=[i for i in L if any(w in i.filename for w in want)]; print(len(L),flush=True)
with cf.ThreadPoolExecutor(6) as x: list(x.map(one,L))
print('done')
