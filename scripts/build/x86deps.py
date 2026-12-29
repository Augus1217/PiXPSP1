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
def ttype(c):
    p = XP
    for x in c.split('/'):
        p = next((p + '/' + n for n in os.listdir(p) if n.lower() == x.lower()), None) if p and os.path.isdir(p) else None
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
        miss = re.findall(r'not built yet: (\S+)(?: \((\S+)\))?', log)
        new = []
        for lib, cc in miss:
            cand = [cc] if cc and cc.lower() in comps else [w for w in where.get(lib.lower(), []) if w != '.' and not w.startswith('public')]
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
for c in [a for a in sys.argv[1:] if a != '-n']:
    build(c, top=True)
print('x86deps: %d built, failed: %s' % (len(done), ' '.join(failed) or 'none'))
