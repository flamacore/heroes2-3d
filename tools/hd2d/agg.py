# reads the game's art (AGG): h2art.py ground | icn NAME [scale] | bld RACE  -> work\*.png; for my own eyes while working
import struct,sys,os
from PIL import Image,ImageDraw
R=r'G:\Heroes2-HD'
def load(p):
    d=open(p,'rb').read(); n=struct.unpack('<H',d[:2])[0]
    out={}
    for i in range(n):
        h,o,s=struct.unpack('<III',d[2+12*i:14+12*i]); out[d[len(d)-15*n+15*i:len(d)-15*n+15*i+15].split(b'\0')[0].decode('latin1').upper()]=d[o:o+s]
    return out
AGG={}
def agg():
    if not AGG:
        for f in ('HEROES2.AGG','HEROES2X.AGG'): AGG.update(load(R+'\\run\\DATA\\'+f))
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
CYC=set(range(214,222))|set(range(231,242))
def image(px,w,h,mark=False,bg=(90,60,110)):
    P=pal(); im=Image.new('RGB',(max(w,1),max(h,1)))
    if w and h: im.putdata([((255,0,255) if mark and v in CYC else P[v]) if v>9 or bg is None else (50,40,60) if v else bg for v in px])
    return im
def sheet(items,out,s=2,cols=None,mark=False,width=1600):
    x=y=rh=0; pos=[]
    for i,(ox,oy,w,h,px) in enumerate(items):
        W=max(w*s*(2 if mark else 1),24)+4
        if x+W>width: x=0;y+=rh+14;rh=0
        pos.append((x,y)); x+=W; rh=max(rh,h*s)
    im=Image.new('RGB',(width,y+rh+14),(20,20,20)); d=ImageDraw.Draw(im)
    for (x,y),(i,(ox,oy,w,h,px)) in zip(pos,enumerate(items)):
        if w and h:
            im.paste(image(px,w,h).resize((w*s,h*s),0),(x,y+11))
            if mark: im.paste(image(px,w,h,True).resize((w*s,h*s),0),(x+w*s,y+11))
        d.text((x,y),str(i),fill=(255,255,0))
    im.save(out); print(out,im.size,len(items))
if __name__=='__main__':
    a=sys.argv[1:]
    if a[0]=='ground': g=til('GROUND32'); sheet(g[:92],R+r'\work\ground_a.png',1,mark=True,width=1000); sheet(g,R+r'\work\ground.png',1,width=1400)
    elif a[0]=='list': print(' '.join(sorted(agg())))
    else: sheet(icn(a[1]),R+r'\work\%s.png'%a[1].lower(),int(a[2]) if len(a)>2 else 1,mark=len(a)>3)
