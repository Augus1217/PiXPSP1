#!/usr/bin/env python3
"""x86deps.py [-a arm64|arm] COMPONENT...: build components for x86 (scripts/build/lib.sh x86) and first the libraries they link that are
not there yet: what make-xplib.sh says is "not built yet", by the component it names or, for a name alone, the component
whose directory of the ARM64 mirror has the library. The import library alone of a DLL that stays the CD's own (IMPLIB=1).
-a: for another processor, whose DLLs are all built from the tree (no IMPLIB).
-n: say what is missing, build only the components named. Logs as lib.sh; a summary on stdout."""
import os, re, subprocess, sys
R = os.path.dirname(os.path.dirname(os.path.dirname(os.path.realpath(__file__))))
B = os.environ.get('PIXP_BUILD', os.path.expanduser('~/pixp-build'))
L64, L86 = B + '/work64/RASPI/obj/xp/lib', B + '/work86/RASPI/obj/xp/lib'
XP = os.environ.get('XPSP1', os.path.expanduser('~/pixp-src/xpsp1'))
ARCH = 'x86'
if '-a' in sys.argv:
    i = sys.argv.index('-a'); ARCH = sys.argv[i + 1]; del sys.argv[i:i + 2]
comps = {l.strip().lower(): l.strip() for l in open(R + '/build/xp-components.lst') if l.strip() and not l.startswith('#')}
where = {}
for d, _, fs in os.walk(L64):
    for f in fs:
        if f.lower().endswith('.lib'):
            where.setdefault(f.lower(), []).append(os.path.relpath(d, L64))
made = {}       # what MIDL and mc make: the file name, the components of the ARM64 mirror that have it
for d, _, fs in os.walk(B + '/work64/RASPI/obj/xp/tree'):
    if d.endswith('/obj/arm64'):
        for f in fs:
            if re.search(r'\.(h|c|cpp|cxx|hxx|hpp|tlb|bin|rc)$', f, re.I):
                made.setdefault(f.lower(), []).append(os.path.relpath(d[:-10], B + '/work64/RASPI/obj/xp/tree'))
def tdir(c):
    p = XP
    for x in c.split('/'):
        p = next((p + '/' + n for n in os.listdir(p) if n.lower() == x.lower()), None) if p and os.path.isdir(p) else None
    return p
names = {}      # a library's name, the components whose TARGETNAME it is
def byname(lib):
    if not names:
        for c in comps.values():
            try:
                m = re.search(r'^\s*TARGETNAME\s*=\s*([\w.]+)', open((tdir(c) or '') + '/sources', errors='replace').read(), re.M | re.I)
            except OSError:
                continue
            if m:
                names.setdefault(m.group(1).lower(), []).append(c)
    return names.get(lib.lower()[:-4], [])
def near(c, cands):
    """the component of cands that shares the longest path with c"""
    return max(cands, key=lambda k: len(os.path.commonprefix([k.lower(), c.lower()])))
def ttype(c):
    p = tdir(c)
    try:
        s = open(p + '/sources', errors='replace').read()
    except (OSError, TypeError):
        return ''
    m = re.search(r'^\s*TARGETTYPE\s*=\s*(\w+)', s, re.M | re.I)
    if not m:
        for i in re.findall(r'^\s*!include\s+(\S+)', s, re.M | re.I):
            try:
                m = m or re.search(r'^\s*TARGETTYPE\s*=\s*(\w+)', open(os.path.join(p, i.replace('\\', '/')), errors='replace').read(), re.M | re.I)
            except OSError:
                pass
    return m.group(1).upper() if m else ''
def owner(lib, d):
    """the components that make the library lib of the directory d, by the ARM64 mirror: the same file with a component of its own"""
    def data(w):
        n = next(n for n in os.listdir(L64 + '/' + w) if n.lower() == lib.lower())
        return open(L64 + '/' + w + '/' + n, 'rb').read()
    ws = where.get(lib.lower(), [])
    want = next((data(w) for w in ws if w.lower() == d.lower()), None)      # (DS and ds are two directories there)
    return [comps[w.lower()] for w in ws if want is not None and w.lower() in comps and data(w) == want]
done, failed = {}, []
def build(c, want=None, top=False, depth=0):
    if c.lower() in done:
        return
    done[c.lower()] = 1
    env = dict(os.environ)
    if ARCH == 'x86' and not top and ttype(c) == 'DYNLINK':
        env['IMPLIB'] = '1'
    for go in range(2):
        regen = False
        r = subprocess.run(['bash', R + '/scripts/build/lib.sh', ARCH, c], env=env, capture_output=True, text=True, errors='replace').stdout
        log = open(B + '/logs/build/' + ARCH + '/' + c.replace('/', '_') + '.out', errors='replace').read()
        # (a file MIDL or mc makes in another component, which a step of pass 0 copies: that component first)
        for g in re.findall(r"cannot stat '((?:\.\./)+[^']*?)/obj/[^/']+/[^']*'", log):
            k = os.path.normpath(c + '/' + g)
            k = comps.get(k.lower(), k)
            if not go and k.lower() not in done and '-n' not in sys.argv:
                build(k, None, False, depth + 1); regen = True
        # (a header or source MIDL or mc makes in another component)
        for g in set(re.findall(r"Cannot open (?:include|source) file: '([^']+)'", log)):
            cand = [k for k in made.get(os.path.basename(g.replace('\\', '/')).lower(), []) if k.lower() != c.lower()]
            if cand and not go and '-n' not in sys.argv:
                k = near(c, cand); k = comps.get(k.lower(), k)
                if k.lower() not in done:
                    build(k, None, False, depth + 1); regen = True
        miss = re.findall(r'not built yet: (\S+)(?: \((\S+)\))?', log)
        new = []
        # (a library of another component that has the name of one of its own, which is only not built yet)
        for lib, d, f in re.findall(r'library by its name: (\S+) of (\S+) is (\S+)', log):
            m = owner(lib, re.sub(r'(/obj)?/(i386|\*)$', '', d))
            if m and os.path.dirname(f).lower() not in [x.lower() for x in m] and m[0].lower() not in done:
                miss.append((lib, m[0]))
        for lib, cc in miss:
            # (Net/lib, DS/lib: the directory of the libraries of a project, not the component that makes one)
            cand = [cc] if cc and cc.lower() in comps and not cc.lower().endswith('/lib') else []
            cand = cand or owner(lib, cc or '')[:1] or [near(c, w) for w in [byname(lib)] if w] or [w for w in where.get(lib.lower(), []) if w != '.' and not w.startswith('public')]
            for w in cand[:1]:
                k = comps.get(w.lower(), w)
                if k.lower() not in done:
                    new.append((k, lib))
        if go or not (new or regen) or '-n' in sys.argv or env.get('IMPLIB'):
            break
        for k, lib in new:
            build(k, lib, False, depth + 1)
    line = r.split('\n')[0][:230]
    bad = 'FAIL;' in line and not re.search(r': 0 P0 FAIL, 0 CC FAIL, 0 AS FAIL', line) or 'LINK FAILED' in line or 'LIB FAIL' in line
    print('%s%s%s' % ('  ' * depth, 'IMPLIB ' if env.get('IMPLIB') else '', line), flush=True)
    if top and miss:
        print('  still missing: ' + ' '.join('%s(%s)' % m for m in miss), flush=True)
    if bad:
        failed.append(c); print('\n'.join('      ' + x[:200] for x in r.split('\n')[1:7]), flush=True)
def sizes(c):
    """x86: what c calls with the size of its arguments, _Name@16, of a DLL that has only an import library made of its .def: written
    down in obj/xp/x86args.lst of the mirror, the import library made again; the libraries it did that for"""
    log = open(B + '/logs/build/x86/' + c.replace('/', '_') + '.out', errors='replace', newline='').read().replace('\r', '')
    want = {m[1]: m[2] for l in re.findall(r'unresolved: (.*)', log) for m in re.finditer(r'(?<!\S)_(?:_imp__)?(\w+)@(\d+)', l)}
    lst = B + '/work86/RASPI/obj/xp/x86args.lst'
    have = open(lst).read() if os.path.exists(lst) else ''
    redo, new = {}, ''
    if want and os.path.isdir(os.path.dirname(L86) + '/nosize'):
        for f in os.listdir(os.path.dirname(L86) + '/nosize'):
            try:
                names = set(re.findall(rb'__imp__(\w+)\0', open(L86 + '/' + f, 'rb').read()))
            except OSError:
                continue
            for n in names & {w.encode() for w in want}:
                line = '%s %s %s\n' % (f[:-4], n.decode(), want[n.decode()])
                if line not in have + new:
                    new += line; redo[f] = 1
    if new:
        open(lst, 'a').write(new)
    mk = {}
    for f in os.listdir(B + '/logs/build/x86') if redo else []:
        for m in re.findall(r'wrote obj/xp/lib/([\w.]+\.lib) \((?:private )?import library\)', open(B + '/logs/build/x86/' + f, errors='replace').read()):
            k = [x for x in comps.values() if x.replace('/', '_') == f[:-4]]
            mk[m.lower()] = k[0] if k else None
    for f in redo:
        if mk.get(f.lower()):
            r = subprocess.run(['bash', R + '/scripts/build/lib.sh', 'x86', mk[f.lower()]], env=dict(os.environ, IMPLIB='1', NOCACHE='1'), capture_output=True, text=True, errors='replace').stdout
            print('  sizes for %s: %s' % (f, r.split('\n')[0][:150]), flush=True)
    return redo
for c in [a for a in sys.argv[1:] if a != '-n']:
    build(c, top=True)
    if ARCH == 'x86' and '-n' not in sys.argv and sizes(c):
        del done[c.lower()]; build(c, top=True)
print('x86deps: %d built, failed: %s' % (len(done), ' '.join(failed) or 'none'))
