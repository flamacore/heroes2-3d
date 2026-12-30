"""The zip for players: python tools/hd2d/pack.py VERSION [FOLDER of h3rt.exe] -> build/heroes2-3d.zip
Build fheroes2-vs2019.vcxproj (Release-SDL2, x64) first. The files are those of upstream's zip (.github/workflows/msvc.yml), and h3rt.exe
(ray tracing, DLSS, FSR) of github.com/flamacore/heroes3-hd2d. Never a file of the game, of NVIDIA or AMD."""
import glob, os, re, struct, subprocess, sys, zipfile
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
VERSION, HELPER = sys.argv[1], sys.argv[2] if len(sys.argv) > 2 else r'G:\Heroes3-HD\helper\bin'
OUT = os.path.join(ROOT, 'build', 'heroes2-3d.zip')
BUILD = 'build/x64/Release-SDL2/'
ICONV = r'C:\Program Files\Git\usr\bin\iconv.exe'
os.chdir(ROOT)

def translations(): # = files/lang/Makefile, which needs gettext
    rules = {}
    for langs, charset in re.findall(r'^((?:\w\w\.mo ?)+):.*\n\t\$\(call MSGFMT,([\w-]+)\)', open('files/lang/Makefile', encoding='utf-8').read(), re.M):
        rules.update((l[:-3], charset) for l in langs.split())
    assert len(rules) > 18, rules
    os.makedirs('build/lang', exist_ok=True)
    for po in glob.glob('files/lang/*.po'):
        name = os.path.basename(po)[:-3]
        charset, text = rules.get(name), open(po, encoding='utf-8').read()
        if not charset: # plain letters only
            charset, text = 'ascii//TRANSLIT', text.translate(str.maketrans('äëïöőüűÄËÏŐÖÜŰ', 'aeioouuAEIOOUU'))
        else: text = text.replace('UTF-8', charset, 1)
        b = subprocess.run([ICONV, '-f', 'utf-8', '-t', charset], input=text.encode('utf-8'), capture_output=True)
        assert not b.returncode, (po, b.stderr)
        catalog(b.stdout if '//' not in charset else b.stdout.replace(b'UTF-8', b'ISO-8859-1', 1), f'build/lang/{name}.mo')

def catalog(po, to): # what msgfmt does (Python's own drops most of these)
    found, now, skip = {}, {}, False
    def done():
        if b'msgid' in now and (not skip or not now[b'msgid']):
            text = b'\0'.join(v for k, v in now.items() if k.startswith(b'msgstr'))
            if text.strip(b'\0'): found[now[b'msgid'] + (b'\0' + now[b'msgid_plural'] if b'msgid_plural' in now else b'')] = text
        now.clear()
    fuzzy, escapes = False, {b'n': b'\n', b't': b'\t', b'"': b'"', b'\\': b'\\', b'r': b'\r'}
    for l in po.splitlines() + [b'msgid ""']:
        l = l.strip()
        if l.startswith(b'#,') and b'fuzzy' in l: fuzzy = True
        m = re.match(rb'(?:(msgid|msgid_plural|msgstr(?:\[\d\])?)\s+)?"(.*)"$', l)
        if not m: assert not l or l.startswith(b'#'), (to, l); continue
        if m[1] == b'msgid': done(); skip, fuzzy = fuzzy, False
        if m[1]: key = m[1]
        now[key] = now.get(key, b'') + re.sub(rb'\\(.)', lambda e: escapes[e[1]], m[2], flags=re.S)
    ids, n = sorted(found), len(found)
    assert b'' in found and n > 3, (to, n)
    head, at, data = [], 28 + 16 * n, b''
    for column in (ids, [found[i] for i in ids]):
        for v in column: head += [len(v), at + len(data)]; data += v + b'\0'
    open(to, 'wb').write(struct.pack('<7I%dI' % len(head), 0x950412de, 0, n, 28, 28 + 8 * n, 0, 0, *head) + data)

def private(b): # the user's name or folders in something that goes out
    names = {os.environ.get('USERNAME', ''), os.environ.get('COMPUTERNAME', ''), 'C:\\Users\\'} - {''}
    return [n for n in names if len(n) > 3 and (n.lower().encode() in b.lower() or n.lower().encode('utf-16le') in b.lower())]

translations()
files = {os.path.basename(f): f for f in [BUILD + 'fheroes2.exe', *glob.glob(BUILD + '*.dll'), 'changelog.txt', 'docs/README.txt', 'LICENSE', 'LICENSE-ART',
    *(HELPER + '/' + f for f in ('h3rt.exe', 'h3rt_nvngx.dll_forwarder.dll')), *(f for d in ('demo', 'homm2') for e in ('bat', 'ps1') for f in glob.glob(f'script/{d}/*.{e}'))]}
files.update({f.replace('\\', '/'): f for f in glob.glob('files/data/*.h2d') + glob.glob('maps/*.fh2m') + glob.glob('files/timidity/**/*', recursive=True) if os.path.isfile(f)})
files.update({'files/lang/' + os.path.basename(f): f for f in glob.glob('build/lang/*.mo')})
files.update({f'licenses/{n}.txt': f for n, f in (('imgui', 'src/thirdparty/imgui/LICENSE.txt'), ('glew', 'src/thirdparty/GL/LICENSE.txt'), ('stb', 'src/thirdparty/stb/LICENSE.txt'), ('h3rt', HELPER + '/../LICENSE'))})
bad = [n for n in files if re.search(r'nvngx_dlss|amd_fidelityfx|\.(agg|mp2|mx2|pdb)$', n, re.I)]
assert not bad, bad
os.makedirs('build', exist_ok=True)
with zipfile.ZipFile(OUT, 'w', zipfile.ZIP_DEFLATED, compresslevel=9) as z:
    for n, f in sorted(files.items()):
        b = open(f, 'rb').read()
        if n.endswith(('.exe', '.dll', '.txt')) and private(b): sys.exit(f'{n} contains {private(b)}')
        z.writestr(n, b)
    z.writestr('version-3d.txt', f'heroes2-3d {VERSION}, on fheroes2 {open("version.txt").read().strip()}\n')
print(OUT, len(files), 'files', os.path.getsize(OUT) >> 20, 'MB')
