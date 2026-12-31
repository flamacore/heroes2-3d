# The hidden, silent test game's remote control (Windows; build it with /p:HD2DTest=1).
#   h2.py start [ENV=VAL ..] | stop | "command; command; .."
#   shot NAME: the game's own picture -> work\NAME.png; hd NAME [1]: ours (1: and its layers)
# HD2D_MAP=file starts that map at once. Never writes to the game's folder: the game's files are a copy in <root>\run.
import ctypes as C,os,sys,glob,shutil,subprocess,time,struct
from ctypes import wintypes as W
REPO=os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))); ROOT=os.environ.get('H2_ROOT',os.path.dirname(REPO))
DATA=ROOT+r'\run'; NAME=os.environ.get('H2_NAME','a'); RUN=DATA+r'\test_'+NAME; OWN=RUN+r'\fheroes2'
HELPER=os.environ.get('H2_HELPER',r'G:\Heroes3-HD\helper\bin') # (h3rt.exe, of Heroes3D)
CFG='sound volume = 0\nmusic volume = 0\nfirst time game run = off\nfullscreen = off\nvideomode = %s\nv-sync = off\ncursor soft rendering = off\nscreen scaling type = nearest\nmusic = original\n'
class SI(C.Structure): _fields_=[('cb',W.DWORD),('r',W.LPWSTR),('desk',W.LPWSTR),('title',W.LPWSTR)]+[(n,W.DWORD) for n in 'x y xs ys xc yc fill flags'.split()]+[('show',W.WORD),('cb2',W.WORD),('r2',C.c_void_p),('i',W.HANDLE),('o',W.HANDLE),('e',W.HANDLE)]
class PI(C.Structure): _fields_=[('p',W.HANDLE),('t',W.HANDLE),('pid',W.DWORD),('tid',W.DWORD)]
def stop(): # asks it to end, and ends it if it doesn't: none may stay behind
    try: Pipe(.3)('quit')
    except SystemExit: pass
    try: pid=int(open(OWN+r'\pid').read())
    except (OSError,ValueError): return
    k=C.WinDLL('kernel32'); k.OpenProcess.restype=W.HANDLE; k.OpenProcess.argtypes=[W.DWORD,W.BOOL,W.DWORD]
    h=k.OpenProcess(0x101001,False,pid); n=C.create_unicode_buffer(600); l=W.DWORD(600)
    if h and k.QueryFullProcessImageNameW(W.HANDLE(h),0,n,C.byref(l)) and n.value.lower()==(RUN+r'\fheroes2.exe').lower() and k.WaitForSingleObject(W.HANDLE(h),3000):
        print(NAME+' had to be ended'); k.TerminateProcess(W.HANDLE(h),1); k.WaitForSingleObject(W.HANDLE(h),3000)
    if h: k.CloseHandle(W.HANDLE(h))
    os.remove(OWN+r'\pid')
def fetch(f,to): # (the last game and its helper may still be closing)
    os.makedirs(to,exist_ok=True); t=to+'\\'+os.path.basename(f)
    if not os.path.exists(f) or (os.path.exists(t) and os.path.getmtime(t)==os.path.getmtime(f) and os.path.getsize(t)==os.path.getsize(f)): return
    for i in range(50):
        try: shutil.copy2(f,t); return
        except PermissionError: time.sleep(.1)
    raise SystemExit(f+' is in use')
def start(env={}):
    stop()
    if subprocess.run(['tasklist','/fi','imagename eq fheroes2.exe','/fo','csv','/nh'],capture_output=True).stdout.count(b'fheroes2.exe')>=3: raise SystemExit('three games are running already')
    u,k=C.WinDLL('user32',use_last_error=True),C.WinDLL('kernel32',use_last_error=True)
    u.CreateDesktopW.restype=W.HANDLE; u.CreateDesktopW.argtypes=[W.LPCWSTR,W.LPCWSTR,C.c_void_p,W.DWORD,W.DWORD,C.c_void_p]
    if not u.CreateDesktopW('h2hd',None,None,0,0x1ff,None): raise SystemExit('no desktop: %d'%C.get_last_error())
    exe=os.environ.get('H2_EXE',REPO+r'\build\test\fheroes2.exe'); fetch(exe,RUN)
    for f in glob.glob(os.path.dirname(exe)+r'\*.dll') or glob.glob(REPO+r'\build\x64\Release-SDL2\*.dll'): fetch(f,RUN)
    for f in ('h3rt.exe','h3rt_nvngx.dll_forwarder.dll'): fetch(HELPER+'\\'+f,RUN)
    fetch(REPO+r'\files\data\resurrection.h2d',RUN+r'\files\data')
    env=dict(env); size=env.pop('SIZE','1280x720'); keep=env.pop('KEEP',''); cfg=env.pop('CFG','') # CFG: more lines for fheroes2.cfg, split by |
    os.makedirs(OWN,exist_ok=True); open(OWN+r'\fheroes2.cfg','w').write(CFG%size+cfg.replace('|','\n')+'\n')
    if not keep: open(OWN+r'\heroes2-3d.ini','w').write('fps_limit=30\n')
    e=dict(os.environ,HD2D_TEST=NAME,SDL_AUDIODRIVER='dummy',APPDATA=RUN,FHEROES2_DATA=DATA,**env); e['__COMPAT_LAYER']='RunAsInvoker'; e.pop('HOME',None) # (it goes before APPDATA)
    s=SI(cb=C.sizeof(SI),desk='winsta0\\h2hd'); p=PI()
    if not k.CreateProcessW(RUN+r'\fheroes2.exe',None,None,None,False,0x400|0x8|0x200|0x4000,C.create_unicode_buffer('\0'.join('%s=%s'%i for i in sorted(e.items()))+'\0\0'),RUN,C.byref(s),C.byref(p)): raise SystemExit('not started: %d'%C.get_last_error())
    open(OWN+r'\pid','w').write(str(p.pid))
    t=time.time() # until something other than the start-up is in sight, or it has ended
    while k.WaitForSingleObject(p.p,0) and time.time()-t<30:
        if os.path.exists(r'\\.\pipe\h2hd_'+NAME) and (Pipe(.3)('state').split()[0]!='flat' or 'HD2D_MAP' not in env or 'test: town' in log()): return p.pid
        time.sleep(.2)
    raise SystemExit('it ended or shows no map:\n'+log()[-1500:])
class Pipe:
    def __init__(s,wait=30):
        t=time.time()
        while 1:
            try: s.f=open(r'\\.\pipe\h2hd_'+NAME,'r+b',0); return
            except OSError:
                if time.time()-t>wait: raise SystemExit('no game: '+log()[-600:])
                time.sleep(.1)
    def __call__(s,c):
        try:
            s.f.write(c.encode()+b'\n'); r=b''
            while not r.endswith(b'\n'):
                x=s.f.read(1)
                if not x: return 'gone'
                r+=x
            return r.decode('latin1').strip()
        except OSError: return 'gone'
def log():
    try: return open(OWN+r'\heroes2-3d.log',errors='replace').read()
    except OSError: return ''
def shot(p,name):
    from PIL import Image
    r=p('shot '+RUN+r'\shot.raw')
    if r!='ok': return r
    d=open(RUN+r'\shot.raw','rb').read(); w,h=struct.unpack('<2i',d[:8])
    Image.frombytes('RGB',(w,h),d[8:],'raw','BGRX').save(ROOT+r'\work\%s.png'%name); return '%dx%d'%(w,h)
def hd(p,a): # hd NAME [1: the layers too]: what the player sees
    from PIL import Image
    a=a.split(); base=ROOT+'\\work\\'+a[0]
    for f in glob.glob(base+'*.bmp'): os.remove(f)
    r=p('hd %s.bmp %s'%(base,' '.join(a[1:])))
    if not glob.glob(base+'*.bmp'): return 'no picture came: '+r
    for f in glob.glob(base+'*.bmp'): Image.open(f).save(f[:-3]+'png',compress_level=1); os.remove(f)
    return r
if __name__=='__main__':
    a=sys.argv[1:]
    if a[0]=='start': print('pid',start(dict(x.split('=',1) for x in a[1:]))); a=['state']
    if a[0]=='stop': stop(); sys.exit()
    p=Pipe()
    for c in ' '.join(a).split(';'):
        c=c.strip()
        if not c: continue
        if c.startswith('sleep'): time.sleep(float(c.split()[1])); continue
        r=shot(p,c.split()[1]) if c.startswith('shot ') else hd(p,c[3:]) if c.startswith('hd ') else p(c)
        print(c[:60],'->',r[:3000])
        if r=='gone': print(log()[-1500:]); break
