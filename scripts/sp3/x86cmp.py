#!/usr/bin/env python3
"""x86cmp.py [NAME...]: DLLs built for x86 (work86 obj/xp/image) against the XP CD's own that programs on ARM64 get now
(obj/xp/x86sys/files): exports lost, ordinals moved, functions gained that an installed SP3 has too; names the linker left
unresolved; and imports that no DLL of the set has, which would keep the DLL from loading."""
import re, glob, os, struct, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "wine"))
from peinfo import PE
PB = os.environ.get("PIXP_BUILD", os.path.expanduser("~/pixp-build"))
REF = os.environ.get("WINEREF", os.environ.get("BIGDISK", "/run/media/dani/BigDisk") + "/pixp-wineref") + "/sp3"
CD, NEW = PB + "/work/RASPI/obj/xp/x86sys/files", PB + "/work86/RASPI/obj/xp/image"
def imports(pe):
    """(DLL, name or ordinal) of the import table; those of delayed loading only fail when they are called"""
    if len(pe.dirs) < 2 or not pe.dirs[1][0]: return
    o = pe.off(pe.dirs[1][0])
    while pe.d[o:o + 20] != bytes(20):
        ilt, _, _, name, iat = struct.unpack_from("<5I", pe.d, o); o += 20
        p = pe.off(ilt or iat)
        while True:
            v = struct.unpack_from("<I", pe.d, p)[0]; p += 4
            if not v: break
            yield pe.cstr(name), v & 0xffff if v >> 31 else pe.cstr(v + 2)
def index(d): return {os.path.basename(f).lower(): f for f in glob.glob(d + "/*") if os.path.isfile(f)}
cd, new, sp3 = index(CD), index(NEW), index(REF)
memo = {}
def ex(path):
    if path not in memo:
        n, o = {}, set()
        for i, k in PE(path).exports():
            o.add(i)
            if k: n[k] = i
        memo[path] = (n, o)
    return memo[path]
names = [a.lower() if "." in a else a.lower() + ".dll" for a in sys.argv[1:]] or sorted(set(new) & set(cd))
have = dict(cd); have.update({n: new[n] for n in names if n in new and len(sys.argv) > 1})     # (all of the directory: not, it has unfinished ones)
own = re.search(r'^OWN="([^"]*)"', open(os.path.dirname(os.path.realpath(__file__)) + "/../../build/make-wow64x86.sh").read(), re.M).group(1)
have.update({n: new[n] for n in (x.split(":")[1].lower() for x in own.replace("\\\n", " ").split()) if n in new})     # (what we ship already, as built now)
for n in names:
    if n not in new: print("%-13s not built" % n); continue
    N, NO = ex(new[n]); O, OO = ex(cd[n]) if n in cd else ({}, set()); T, _ = ex(sp3[n]) if n in sp3 else ({}, set())
    lost = sorted(set(O) - set(N)); moved = sorted(k for k in O if k in N and N[k] != O[k]); bare = sorted(OO - NO)
    gain = sorted(k for k in N if k not in O and k in T); still = sorted(k for k in T if k not in N and k not in O and not k.startswith("?"))
    u = os.path.splitext(new[n])[0] + ".unresolved"
    un = sorted({l.strip() for l in open(u)}) if os.path.exists(u) else []
    bad = []
    for d, sym in imports(PE(new[n])):
        d = d.lower()
        if d not in have: bad.append(d + "(no file)"); continue
        e, eo = ex(have[d])
        if (sym not in eo) if isinstance(sym, int) else (sym not in e): bad.append("%s!%s" % (d, sym))
    print("%-13s %s  lost %d, moved %d, ordinals gone %d, gained %d, SP3 more %d, unresolved %d, bad imports %d" % (n, "ok " if not (lost or moved or bare or un or bad) else "BAD", len(lost), len(moved), len(bare), len(gain), len(still), len(un), len(bad)))
    for t, l in (("lost", lost), ("moved", ["%s %d>%d" % (k, O[k], N[k]) for k in moved]), ("gone", bare), ("unresolved", un), ("bad imports", bad), ("SP3 more", still)):
        if l: print("    %s: %s" % (t, " ".join(map(str, l[:14])) + (" ..." if len(l) > 14 else "")))
