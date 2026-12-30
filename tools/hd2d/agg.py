# Reads the pictures in the game's HEROES2.AGG and HEROES2X.AGG. They stay where they are: nothing of them is kept. HEROES2_DATA: the folder of these files.
import struct,os
from PIL import Image
def load(p):
    d=open(p,'rb').read(); n=struct.unpack('<H',d[:2])[0]
    out={}
    for i in range(n):
        h,o,s=struct.unpack('<III',d[2+12*i:14+12*i]); out[d[len(d)-15*n+15*i:len(d)-15*n+15*i+15].split(b'\0')[0].decode('latin1').upper()]=d[o:o+s]
    return out
AGG={}
def agg():
    if not AGG:
        for f in ('HEROES2.AGG','HEROES2X.AGG'): AGG.update(load(os.path.join(os.environ['HEROES2_DATA'],f)))
    return AGG
def pal(): p=agg()['KB.PAL']; return [tuple(min(4*v,255) for v in p[3*k:3*k+3]) for k in range(256)]
def dec(b,w,h,t): # -> bytes: index; 0 transparent, 2..9 shadow
    o=bytearray(w*h); i=0; x=y=0; n=len(b); mono=t&0x20
    def put(v,k):
        nonlocal x
        for _ in range(k):
            if x<w and y<h: o[y*w+x]=v
            x+=1
    while i<n and y<h:
        v=b[i]; i+=1
        if v==0: x=0;y+=1;continue
        if v==0x80: break
        if mono:
            if v<0x80: put(12,v)
            else: x+=v-0x80
        elif v<0x80:
            for k in b[i:i+v]: put(k,1)
            i+=v
        elif v<0xC0: x+=v-0x80
        elif v==0xC0:
            k=b[i]; i+=1; m=k%4
            if m==0: m=b[i]; i+=1
            if k&0x40: put(2,m) if k&0x80 else put(2,m)
            else: x+=m
        elif v==0xC1: m=b[i]; put(b[i+1],m); i+=2
        else: put(b[i],v-0xC0); i+=1
    return bytes(o)
def icn(name):
    d=agg()[name.upper()+'.ICN']; n,tot=struct.unpack('<HI',d[:6]); hs=[struct.unpack('<hhHHBI',d[6+13*i:19+13*i]) for i in range(n)]
    return [(ox,oy,w,h,dec(d[6+o:6+(hs[i+1][5] if i+1<n else tot)],w,h,t)) for i,(ox,oy,w,h,t,o) in enumerate(hs)]
def til(name): d=agg()[name.upper()+'.TIL']; n,w,h=struct.unpack('<3H',d[:6]); return [(0,0,w,h,d[6+i*w*h:6+(i+1)*w*h]) for i in range(n)]
def image(px,w,h): # RGBA; shadows are left out
    P=pal(); im=Image.new('RGBA',(max(w,1),max(h,1)))
    if w and h: im.putdata([P[v]+(255,) if v>9 else (0,0,0,0) for v in px])
    return im
