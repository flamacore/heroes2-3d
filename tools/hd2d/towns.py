# How deep the six paintings of the castles are, set by hand: what of each is sky and water, and which parts stand how far away.
# Writes src/hd2d/towns_data.cpp: our own numbers, nothing of the game's art. It needs the game's DATA/HEROES2.AGG (HEROES2_DATA=folder), because it follows the
# painted outlines. "towns.py FILE" also makes a picture of all depths.
# Depth: 1 is the ground at the painting's lower edge; the ground goes away to a line at row H, above the painting.
import sys,os,zlib,numpy as np,cv2
import agg
W,HH=640,256; H=-137.
zg=lambda y:(HH-H)/(np.asarray(y,float)-H)
# W k slope poly [base]: stands up: each column as far as the ground at its lower end (or at row base), times k; slope: how much farther with each px up
# G y0 k0 y1 k1 poly: ground, k0 times farther at row y0 .. k1 at y1.   H slope poly: stands on whatever is there already
T=[
dict(name='knight',sky=[(0,16),(20,12),(60,13),(110,9),(128,8),(150,18),(162,28),(200,30),(240,28),(262,22),(285,30),(310,38),(325,42),(345,45),(370,45),(395,55),(410,65),(425,60),(440,66),(465,66),(500,62),(520,58),(545,60),(570,50),(590,42),(620,40),(640,42)],
 L=[('G',98,5.7,160,1,[(0,96),(640,96),(640,152),(0,152)]),('W',6,.4,[(0,0),(640,0),(640,96),(330,100),(0,98)],100),('W',5.5,.4,[(0,75),(40,72),(85,58),(120,45),(150,30),(165,45),(170,65),(185,85),(215,98),(0,98)],100),
 ('W',4.6,.3,[(250,94),(290,84),(340,88),(410,92),(640,92),(640,116),(560,112),(400,108),(300,104),(250,98)],112),('H',.1,[(70,158),(72,148),(100,112),(106,112),(133,155),(128,160)])],patch=(260,190,630,254)),
dict(name='barbarian',sky=[(0,10),(15,16),(40,28),(65,36),(80,29),(115,29),(145,28),(165,38),(185,48),(230,58),(245,45),(275,38),(290,20),(305,5),(320,-9),(370,-9),(385,15),(395,24),(415,25),(435,33),(465,35),(485,45),(500,50),(520,42),(535,35),(560,27),(575,30),(590,26),(615,25),(640,28)],
 L=[('G',86,2.2,135,1,[(0,82),(640,82),(640,136),(0,136)]),('W',8,.4,[(50,40),(80,26),(150,26),(215,55),(232,64),(160,76),(100,66)],100),('W',6,.5,[(230,64),(250,40),(280,36),(305,0),(385,0),(400,22),(470,32),(502,54),(480,62),(430,64),(300,62)],100),
 ('W',3,.6,[(150,74),(240,58),(330,50),(430,55),(480,58),(520,45),(520,98),(360,98),(330,90),(160,86)],97),('W',2.6,.7,[(470,64),(520,41),(555,25),(580,25),(610,23),(640,26),(640,62),(590,62),(555,90),(520,92),(480,76)],98),('W',2,.7,[(0,8),(65,34),(120,60),(182,84),(130,88),(0,86)],88),
 ('H',.2,[(370,84),(385,80),(412,88),(412,97),(375,97)]),('H',.2,[(402,84),(420,70),(440,68),(458,76),(456,90),(420,98),(405,95)]),('H',.2,[(470,86),(490,80),(508,90),(500,96),(475,94)]),('H',.2,[(515,90),(530,84),(553,90),(553,98),(520,97)]),
 ('W',1,.6,[(556,112),(555,92),(575,68),(610,50),(640,42),(640,117),(575,119)],122),('H',.1,[(30,148),(54,106),(58,106),(112,100),(118,100),(118,140),(134,140),(95,154)])],
 water=[[(562,98),(520,102),(480,111),(455,117),(434,121),(434,130),(426,140),(433,148),(430,158),(398,177),(378,195),(364,205),(364,215),(370,222),(393,245),(413,256),(545,256),(512,247),(467,239),(432,227),(410,217),(400,209),(402,196),(427,180),(458,160),(444,155),(441,148),(448,138),(443,128),(457,122),(492,115),(532,105),(562,103)]],flow=[(0,.7,[(429,126),(446,126),(447,151),(431,151)])],patch=(60,190,240,250)),
dict(name='sorceress',sky=[(0,22),(15,26),(40,30),(50,15),(60,15),(70,20),(100,18),(110,24),(125,30),(135,25),(144,12),(152,28),(170,30),(185,30),(200,40),(215,52),(230,40),(240,33),(250,38),(270,28),(280,28),(290,35),(300,20),(315,9),(325,18),(332,34),(350,22),(362,35),(372,40),(386,25),(395,35),(410,36),(425,32),(440,34),(455,36),(465,30),(475,36),(480,25),(492,15),(500,4),(510,14),(530,18),(545,12),(560,16),(575,20),(590,12),(605,24),(620,22),(640,26)],
 L=[('G',100,2.6,150,1,[(0,96),(640,96),(640,152),(0,152)]),('W',5,.5,[(0,0),(640,0),(640,108),(0,108)],108),('W',3.2,.6,[(0,40),(25,45),(50,75),(85,108),(80,122),(0,122)],118),('W',3.4,.6,[(80,110),(125,68),(140,60),(160,70),(185,92),(165,108),(90,112)],108),
 ('W',3.2,.6,[(205,100),(215,80),(240,90),(280,88),(295,65),(310,65),(335,85),(350,105),(335,112),(210,112)],110),('W',2.6,.6,[(360,105),(380,75),(400,42),(410,38),(425,50),(440,42),(455,70),(470,90),(478,105),(450,130),(400,125),(380,115)],118),
 ('W',3,.6,[(580,70),(592,60),(605,80),(602,110),(580,110)],108),('W',3,.6,[(610,70),(640,35),(640,100),(615,100)],108),
 ('H',.1,[(20,160),(35,148),(60,140),(72,148),(70,170),(64,182),(45,198),(40,198),(38,182),(22,180)]),('H',.1,[(88,176),(100,150),(120,135),(140,150),(148,172),(130,176)]),('H',.1,[(78,140),(85,115),(100,107),(118,115),(122,135),(105,150),(104,182),(98,182),(95,150)]),
 ('H',.1,[(250,142),(262,127),(278,127),(289,145),(282,162),(275,166),(275,184),(267,184),(267,166),(253,157)]),('H',.1,[(324,146),(335,129),(350,127),(361,145),(357,166),(350,170),(350,195),(341,195),(342,170),(327,162)]),('H',.1,[(387,166),(400,141),(420,137),(437,155),(433,181),(416,186),(416,210),(403,210),(406,186),(389,181)]),
 ('H',.1,[(468,122),(483,85),(510,64),(545,57),(577,74),(584,110),(572,152),(545,167),(536,172),(541,190),(556,209),(504,207),(524,190),(525,167),(500,180),(478,167),(478,142)]),('H',.1,[(594,152),(601,100),(620,86),(640,83),(640,224),(624,224),(631,200),(627,187),(604,177)])],patch=(170,215,330,254)),
dict(name='warlock',sky=[(0,-9),(40,-9),(45,8),(60,6),(70,30),(85,55),(110,60),(130,62),(135,40),(145,28),(155,38),(160,60),(200,55),(225,50),(235,60),(245,28),(255,40),(265,50),(280,50),(285,22),(300,35),(315,32),(325,60),(340,65),(355,38),(365,55),(370,30),(380,10),(390,30),(398,55),(430,50),(445,25),(455,60),(465,70),(478,28),(485,-9),(520,-9),(530,15),(550,20),(555,80),(565,92),(580,50),(585,30),(600,35),(620,20),(640,18)],
 L=[('G',112,3,146,1.7,[(80,104),(640,104),(640,141),(400,142),(300,146),(200,153),(80,144)]),('W',8,.4,[(60,0),(640,0),(640,112),(60,112)],115),('W',4,.4,[(100,118),(110,88),(150,80),(160,50),(170,80),(215,70),(235,95),(230,60),(280,50),(300,60),(400,60),(400,118),(270,118)],118),
 ('W',3.6,.4,[(420,115),(440,95),(470,85),(500,55),(515,50),(530,85),(552,110),(545,126),(440,122)],124),('H',.2,[(80,122),(150,95),(230,100),(258,112),(235,128),(225,137),(205,137),(170,130),(80,140)]),('W',2.4,.5,[(542,140),(548,100),(590,85),(600,50),(620,30),(640,15),(640,140)],140),
 ('H',.1,[(254,133),(265,133),(263,142),(253,141)]),('H',.1,[(296,163),(310,145),(328,126),(332,126),(350,145),(372,163),(350,164)]),('W',1,.3,[(0,0),(40,14),(75,34),(93,65),(86,110),(82,150),(103,165),(100,180),(94,195),(102,215),(82,226),(0,233)],228)],patch=(200,175,340,250)),
dict(name='wizard',leaves=[[(318,28),(350,27),(372,24),(400,21),(440,20),(470,17),(520,20),(545,24),(560,40),(318,44)]],sky=[(0,22),(25,18),(30,3),(40,3),(45,8),(50,0),(60,0),(70,15),(80,28),(88,25),(100,30),(105,12),(115,5),(120,12),(138,20),(145,2),(155,8),(165,30),(175,45),(185,28),(192,38),(200,20),(210,22),(220,8),(225,8),(230,18),(240,22),(245,38),(262,36),(275,20),(288,18),(295,35),(310,38),(320,30),(345,28),(355,5),(365,3),(370,22),(400,18),(405,30),(428,15),(432,32),(465,15),(470,28),(490,24),(520,28),(540,28),(550,8),(565,5),(580,10),(595,28),(602,10),(615,-9),(640,-9)],
 L=[('G',78,1.6,102,.86,[(0,74),(640,74),(640,104),(0,104)]),('W',2.8,.3,[(0,0),(640,0),(640,78),(0,78)],80),('W',.98,.15,[(278,100),(280,45),(300,34),(325,28),(345,27),(372,24),(400,21),(440,20),(470,17),(520,20),(545,24),(600,26),(640,27),(640,100)],100),
 ('W',1,.3,[(0,102),(200,102),(640,100),(640,112),(460,112),(440,150),(330,155),(230,158),(190,165),(100,165),(60,165),(0,174)]),('H',.1,[(58,98),(62,70),(80,45),(105,60),(104,97)]),
 ('W',1,.15,[(440,205),(458,118),(470,111),(490,114),(514,175),(507,200),(470,203)],205),('W',1,.1,[(518,230),(525,120),(560,122),(640,128),(640,256),(560,250)],238),('G',108,1,124,.71,[(524,113),(560,109),(640,107),(640,129),(562,126),(526,120)]),('H',.2,[(588,190),(594,136),(602,133),(616,165),(626,195),(600,200)])],
 water=[[(368,256),(385,238),(400,224),(415,219),(432,229),(447,245),(457,256)]],patch=(60,185,230,250)),
dict(name='necromancer',sky=[(0,25),(15,12),(25,8),(40,25),(50,40),(60,45),(72,35),(85,28),(95,50),(105,32),(120,22),(145,20),(155,20),(165,45),(180,55),(190,80),(205,55),(218,32),(225,42),(245,35),(252,22),(262,35),(275,30),(288,50),(295,90),(318,100),(325,80),(345,78),(355,72),(375,75),(380,58),(395,55),(405,55),(412,25),(420,4),(428,20),(432,25),(440,60),(465,75),(475,58),(495,55),(505,25),(512,12),(522,14),(528,40),(545,52),(560,30),(565,22),(575,40),(595,55),(602,30),(618,10),(625,30),(640,35)],
 L=[('G',132,1.7,165,1,[(0,126),(640,126),(640,166),(0,166)]),('W',3.5,.5,[(0,0),(640,0),(640,112),(0,112)],135),('W',2.2,.6,[(0,70),(60,60),(130,70),(170,75),(200,80),(230,65),(290,95),(320,100),(400,90),(440,85),(480,95),(540,70),(600,60),(640,50),(640,135),(400,130),(320,128),(240,138),(0,145)]),
 ('H',.1,[(332,176),(353,117),(359,117),(380,176),(374,185),(336,185)])],patch=(400,190,620,250))]
def smooth(v,s): return cv2.GaussianBlur(np.pad(v,60,'edge')[None].astype(np.float32),(0,0),s)[0,60:-60]
def poly(p):
    m=np.zeros((HH,W),np.uint8); cv2.fillPoly(m,[np.round(np.array(p)*16).astype(np.int32)],1,shift=4); return m>0
def foot_of(m): # the lowest row of each column, smooth; outside: the nearest column's
    any_=m.any(0); f=HH-1-np.argmax(m[::-1],0); x=np.arange(W); f=np.interp(x,x[any_],f[any_].astype(float)); return smooth(f,4)
def join(Z,ground,far): # below a mountain's foot the ground goes up to it, or the two tear apart when the camera moves
    l=np.log(Z); w=ground.astype(np.float32)
    def sweep(l):
        for y in range(1,HH):
            v=np.maximum(l[y],l[y-1]-.031) # (steeper is an edge to town.cpp)
            l[y]=np.where(ground[y],np.where(ground[y-1]|far[y-1],np.minimum(v,l[y-1]),v),l[y])
        return l
    l=sweep(l); s=cv2.blur(l.astype(np.float32)*w,(25,1))/np.maximum(cv2.blur(w,(25,1)),1e-6); l=sweep(np.where(ground,s,l))
    d=np.zeros((HH,W)) # rows from the foot: from there on what is left and right of it mixes in
    for y in range(HH): d[y]=np.where(ground[y],d[y-1]+1 if y else 99,0)
    for k in range(3): s=cv2.blur(l.astype(np.float32)*w,(31,1))/np.maximum(cv2.blur(w,(31,1)),1e-6); l=np.where(ground,l+(s-l)*np.clip(d/14,0,1),l)
    return np.exp(l)
def town(k,bg=None):
    t=T[k]; ys,xs=np.mgrid[0:HH,0:W].astype(float); Z=np.repeat(zg(ys[:,:1]),W,1); ground=np.ones((HH,W),bool); far=~ground; joined=False
    for n,l in enumerate(t['L']):
        if l[0]=='G': m=poly(l[5]); Z[m]=(zg(ys)*np.exp(np.interp(ys,[l[1],l[3]],np.log([l[2],l[4]]))))[m]; continue
        if l[0]=='H':
            if not joined: Z=join(Z,ground,far); joined=True
            m=poly(l[2]); f=foot_of(m); r=np.clip(np.round(f+2).astype(int),0,HH-1); z0=smooth(Z[r,np.arange(W)],3); s=l[1]
        else:
            m=poly(l[3]); f=np.full(W,float(l[4])) if len(l)>4 else foot_of(m); z0=zg(f)*l[1]; s=l[2]
        Z[m]=(z0*(1+s*np.maximum(f-ys,0)/688))[m]; ground[m]=False; far[m]=l[0]=='W'
    Z=join(Z,ground,far)
    sky=np.zeros((HH,W),np.float32)
    if 'sky' in t:
        p=np.array(t['sky'],float); line=np.interp(np.arange(W),p[:,0],p[:,1]); sky=(ys<line).astype(np.float32); soft=t.get('soft')
        for h in t.get('holes',[]): sky[poly(h)]=1
        if bg is not None and not soft: # to the picture's own edge near the drawn line
            near=t.get('near',9); near=cv2.dilate(sky,np.ones((near,near)))-cv2.erode(sky,np.ones((near,near)),borderValue=1)>.5
            g=np.where(sky>.5,cv2.GC_BGD,cv2.GC_FGD).astype(np.uint8); g[near&(sky>.5)]=cv2.GC_PR_BGD; g[near&(sky<=.5)]=cv2.GC_PR_FGD
            cv2.grabCut(bg[...,::-1].copy(),g,None,np.zeros((1,65)),np.zeros((1,65)),3,cv2.GC_INIT_WITH_MASK); sky=((g==cv2.GC_BGD)|(g==cv2.GC_PR_BGD)).astype(np.float32)
            n,lab,st,_=cv2.connectedComponentsWithStats((sky>.5).astype(np.uint8)); keep=st[:,4]>400; keep[0]=False; sky=keep[lab].astype(np.float32) # no lone specks
            n,lab,st,_=cv2.connectedComponentsWithStats((sky<.5).astype(np.uint8)); keep=st[:,4]>400; keep[0]=False; sky=1-keep[lab].astype(np.float32)
        for h in t.get('leaves',[]): # the sky shows between them
            if bg is not None: c=bg.astype(int); m=poly(h); sky[m]=((c[...,2]>c[...,1]+5)&(c[...,2]>c[...,0]-8))[m]
        sky=cv2.GaussianBlur(sky,(0,0),soft or .7)
        if soft and bg is not None: sky*=np.clip((cv2.GaussianBlur((bg@np.array([.3,.6,.1])).astype(np.float32),(0,0),1.5)-88)/40,0,1) # (not over the trees in the mist)
        # what the line cut off keeps its neighbour's depth, not the ground's
        solid=sky<.5; idx=cv2.distanceTransformWithLabels((~solid).astype(np.uint8),cv2.DIST_L2,3,labelType=cv2.DIST_LABEL_PIXEL)[1]; lut=np.zeros(idx.max()+1); lut[idx[solid]]=Z[solid]; Z=np.where(solid,Z,lut[idx])
    water=np.zeros((HH,W),np.float32)
    for p in t.get('water',[]): water=np.maximum(water,poly(p))
    if water.any() and bg is not None:
        for l in t['L']: # not on what stands in it
            if l[0]=='H': water[poly(l[2])]=0
        c=bg.astype(int); water*=(c[...,2]>c[...,0]+6); water=cv2.morphologyEx(water,cv2.MORPH_CLOSE,np.ones((3,3)))
    water=cv2.GaussianBlur(water,(0,0),1.2)
    flow=np.zeros((HH,W,2),np.float32)
    for f in t.get('flow',[]): flow[poly(f[2])]=(f[0],f[1])
    flow=cv2.GaussianBlur(flow,(0,0),1.5)
    return Z,sky,water,flow
def art(k): a=agg.icn('TOWNBKG%d'%k)[0]; return np.array(agg.image(a[4],W,HH).convert('RGB'))
def as_text(b): # the numbers as C++, for every compiler
    b+=bytes(-len(b)%4); v=np.frombuffer(b,np.uint32)
    return "// Made by tools/hd2d/towns.py: how far away each point of the six town paintings is, where their sky and water are, their\n// lit windows. Our own numbers, nothing of the game's art. First where each town's part begins, then the parts, each a zlib stream.\n#include <cstdint>\nnamespace hd { extern const uint32_t TOWNS_BIN[]; }\nconst uint32_t hd::TOWNS_BIN[] = {\n"+'\n'.join(','.join('%#x'%x for x in v[i:i+24])+',' for i in range(0,len(v),24))+'\n};\n'
if __name__=='__main__':
    from concurrent.futures import ThreadPoolExecutor
    from lamps import lamps # after each town's planes: its windows, 8 bytes for each row of one
    def one(k):
        bg=art(k); Z,sky,water,flow=town(k,bg)
        q=np.clip(np.log2(Z)/5*65535+.5,0,65535).astype(np.uint16) # 1 .. 32 times as far
        d=np.diff(np.concatenate([np.zeros((1,W),np.uint16),q]).astype(np.int32),axis=0).astype(np.uint16) # each row from the one above
        m=np.dstack([np.round(sky*255),np.round(water*255),np.round(np.clip(flow[...,0]*50+128,0,255)),np.round(np.clip(flow[...,1]*50+128,0,255))]).astype(np.uint8)
        out=np.array(T[k]['patch']+(0,),np.uint16).tobytes()+(d&255).astype(np.uint8).tobytes()+(d>>8).astype(np.uint8).tobytes()+m.transpose(2,0,1).tobytes()+lamps(k)
        g=np.clip(255-np.log2(Z)*80,0,255).astype(np.uint8); c=cv2.applyColorMap(g,cv2.COLORMAP_TURBO)[...,::-1]
        s=bg*(1-sky[...,None]*.7)+np.array([255,0,255])*sky[...,None]*.7; s=s*(1-water[...,None]*.6)+np.array([0,255,255])*water[...,None]*.6
        return zlib.compress(out,9),np.concatenate([bg*.4+c*.6,s],1)
    with ThreadPoolExecutor(6) as e: r=list(e.map(one,range(6)))
    b=np.cumsum([4*7]+[len(x[0]) for x in r]).astype(np.uint32).tobytes()+b''.join(x[0] for x in r); open(os.path.join(os.path.dirname(os.path.abspath(__file__)),'../../src/hd2d/towns_data.cpp'),'w',newline='\n').write(as_text(b)); print(len(b),'bytes')
    if sys.argv[1:]: cv2.imwrite(sys.argv[1],np.concatenate([x[1] for x in r],0)[...,::-1].astype(np.uint8))
