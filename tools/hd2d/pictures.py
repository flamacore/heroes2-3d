"""Pictures of the game in 3D on a Mac or on Linux: pictures.py PROGRAM GAME OUT
PROGRAM: built with make HD2D_TEST=1. GAME: the folder with data and maps, the free demo will do. Writes only to OUT and to a socket in /tmp.
Fails if there is no picture of the map or if it is black. What else is missing, the demo may not have."""
import os, socket, subprocess, sys, time
from concurrent.futures import ThreadPoolExecutor
program, game, out = map(os.path.abspath, sys.argv[1:4])
mac = sys.platform == 'darwin'
os.makedirs(out, exist_ok=True)
MAP = min((os.path.join(d, f) for d, _, fs in os.walk(game) for f in fs if f.lower().endswith('.mp2')), key=lambda f: 'brokena' not in f.lower())
SCENES = {
    'map': ({}, ['reveal', 'center 28 30']),
    'fog': ({}, ['set fog_smoke 1']),
    'battle': ({'HD2D_BATTLE': 'grass trees'}, []),
    'siege': ({'HD2D_BATTLE': 'siege 3'}, []),
    'town': ({'HD2D_TOWN': '0 all'}, []),
}

def ask(talk, line):
    talk.write(line.encode() + b'\n')
    talk.flush()
    return talk.readline().decode('latin1').strip()

def scene(name):
    env, commands = SCENES[name]
    home = f'{out}/home/{name}'
    own = home + ('/.fheroes2' if mac else '/.config/fheroes2')
    os.makedirs(own, exist_ok=True)
    with open(own + '/fheroes2.cfg', 'w') as f:
        f.write('sound volume = 0\nmusic volume = 0\nfirst time game run = off\nfullscreen = off\nvideomode = 1280x720\nv-sync = off\n')
    with open(own + '/heroes2-3d.ini', 'w') as f:
        f.write('fps_limit = 30\n')
    path, picture = '/tmp/h2hd_' + name, f'{out}/{name}.bmp'
    for f in (path, picture):
        if os.path.exists(f):
            os.remove(f)
    env = {**os.environ, 'HOME': home, 'FHEROES2_DATA': game, 'SDL_AUDIODRIVER': 'dummy', 'HD2D_TEST': name, 'HD2D_MAP': MAP, 'HD2D_SHOW': '1', **env}
    env.pop('XDG_CONFIG_HOME', None)
    with open(f'{out}/{name}.txt', 'wb') as log:
        p = subprocess.Popen([program], env=env, stdout=log, stderr=log)
    try:
        s, end = socket.socket(socket.AF_UNIX), time.time() + 60
        while s.connect_ex(path):
            if p.poll() is not None or time.time() > end:
                return f'no game ({p.returncode})'
            time.sleep(.3)
        s.settimeout(90)
        talk = s.makefile('rwb')
        time.sleep(12) # until the game shows the scene, also where the processor draws
        for c in commands:
            ask(talk, c)
        time.sleep(4)
        size = ask(talk, 'win')
        said = ask(talk, 'hd ' + picture)
        if mac: # what the window shows, if the system lets us see it
            subprocess.run(['screencapture', '-x', f'{out}/{name}_screen.png'])
        data = open(picture, 'rb').read()[54:]
        return f'brightness {sum(data[::97]) / len(data[::97]):.0f}, {size}, {said[:120]}'
    except (OSError, ZeroDivisionError) as e:
        return f'no picture: {e!r} ({p.poll()})'
    finally:
        p.kill()
        p.wait()
        if os.path.exists(own + '/heroes2-3d.log'):
            os.replace(own + '/heroes2-3d.log', f'{out}/{name}.log')

with ThreadPoolExecutor(1 if mac else 3) as pool: # (a Mac's screen shows one game at a time)
    done = dict(zip(SCENES, pool.map(scene, SCENES)))
for name, said in done.items():
    print(name, said, flush=True)
print(open(out + '/map.log', errors='replace').read()[:3000] if os.path.exists(out + '/map.log') else 'no log')
sys.exit(not done['map'].startswith('brightness') or int(done['map'].split()[1].strip(',')) < 10)
