#!/usr/bin/env python3
"""x86full.py [-a arm64|arm] COMPONENT...: build components with x86deps.py until none of them misses a library:
what it says is still missing is built by the component it names, then the component again. At the end a table: compiled,
failed, names unresolved, libraries that no component makes."""
import os, re, subprocess, sys
R = os.path.dirname(os.path.dirname(os.path.dirname(os.path.realpath(__file__))))
B = os.environ.get('PIXP_BUILD', os.path.expanduser('~/pixp-build'))
arch, args = 'x86', sys.argv[1:]
if args[:1] == ['-a']:
    arch, args = args[1], args[2:]
tried, table, made = set(), [], {}
comps = [l.strip() for l in open(R + '/build/xp-components.lst') if l.strip() and l[0] != '#']
def maker(lib, w):
    """the component of a library that is said to come from the common directory of its depot: the one with a directory of its name"""
    if w.lower() in [c.lower() for c in comps]:
        return w
    if not made:                    # the logs of the ARM64 mirror say who wrote what
        by = {c.replace('/', '_').lower(): c for c in comps}
        d = B + '/work64/RASPI/obj/xp/cache/log'
        for f in os.listdir(d):
            for m in re.findall(r'wrote \S+/([^/\s]+\.lib)', open(d + '/' + f, errors='replace').read()):
                made.setdefault(m.lower(), by.get(f.rsplit('.', 1)[0].lower(), ''))
    return made.get(lib.lower(), '')
def deps(c):
    r = subprocess.run([sys.executable, '-u', R + '/scripts/build/x86deps.py', '-a', arch, c] if arch != 'x86' else
                       [sys.executable, '-u', R + '/scripts/build/x86deps.py', c], capture_output=True, text=True, cwd=R)
    out = r.stdout + r.stderr
    print('\n'.join(l[:220] for l in out.split('\n') if l), flush=True)
    return {(m[0], m[1]) for l in out.split('\n') if 'still missing' in l for m in re.findall(r'(\S+?)\(([^)]*)\)', l)}
def full(c, depth=0):
    miss = deps(c)
    for turn in range(3):
        new = sorted({w for w in (maker(*m) for m in miss) if w and w.lower() not in tried and '/' in w})
        if not new or depth > 4:
            break
        for w in new:
            tried.add(w.lower()); full(w, depth + 1)
        miss = deps(c)
    return miss
for c in args:
    miss = full(c)
    f = '%s/logs/build/%s/%s.out' % (B, arch, c.replace('/', '_'))
    s = open(f, errors='replace').read() if os.path.exists(f) else ''
    m = re.findall(r'(\d+) compiled, (\d+) failed', s); u = re.findall(r'unresolved: (.*)', s)
    table.append((c, m[-1] if m else ('-', '-'), len(u[-1].split()) if u else 0, ' '.join(sorted({l for l, _ in miss}))))
print('\ncomponent, compiled, failed, unresolved, missing')
for c, (a, b), u, l in table:
    print('%-55s %4s %3s %4d  %s' % (c, a, b, u, l[:150]))
