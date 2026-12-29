#!/usr/bin/env python3
# expcmp.py: the exports of Windows XP SP3 that the port does not have, over every DLL both have.
# The SP3 files are those of an installed x86 SP3 (BigDisk/pixp-wineref/sp3, taken from cdv-xp/x86/disk.qcow2); the
# port's are the images of the three builds, with the files of an installed guest for what is not built from the tree.
#   expcmp.py [-c] [-a]       a TSV line for each function: DLL, NAME, SP3's ordinal, SP3's forwarder or "-", and for
#                             x86, ARM64 and ARM: "yes", "no", "#" (the DLL exports that ordinal without a name, so
#                             perhaps the same function) or "-" (no such DLL)
#       -c  the C++ names (mangled) too      -a  lines of functions that no build lacks too
# and to stderr the count of each build, and the DLLs of SP3 the port has not at all.
import glob, os, struct, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "wine"))
from peinfo import PE

BIG = os.environ.get("BIGDISK", "/run/media/dani/BigDisk")
PB = os.environ.get("PIXP_BUILD", os.path.expanduser("~/pixp-build"))
REF = os.environ.get("WINEREF", BIG + "/pixp-wineref")
PORT = [("x86", [PB + "/work86/RASPI/obj/xp/x86sys/files"]),
        ("arm64", [PB + "/work64/RASPI/obj/xp/image", REF + "/rc-a64"]),
        ("arm", [PB + "/work/RASPI/obj/xp/image", REF + "/rc-a32"])]
EXT = (".dll", ".ocx", ".cpl", ".drv", ".ax")

def exports(path):
    # {name: (ordinal, forwarder)}, {ordinals without a name}
    pe = PE(path)
    rva, size = pe.dirs[0] if pe.dirs else (0, 0)
    names, bare = {}, set()
    afun = struct.unpack_from("<I", pe.d, pe.off(rva) + 28)[0] if rva else 0
    base = struct.unpack_from("<I", pe.d, pe.off(rva) + 16)[0] if rva else 0
    for o, n in pe.exports():
        f = struct.unpack_from("<I", pe.d, pe.off(afun) + 4 * (o - base))[0]
        if n:
            names[n] = (o, pe.cstr(f) if rva <= f < rva + size else "-")
        else:
            bare.add(o)
    return names, bare

def index(dirs):
    r = {}
    for d in dirs:
        for f in glob.glob(d + "/*"):
            n = os.path.basename(f).lower()
            if n.endswith(EXT):
                r.setdefault(n, f)
    return r

def main():
    cxx, every = "-c" in sys.argv, "-a" in sys.argv
    sp3 = index([REF + "/sp3"])
    port = [(a, index(d)) for a, d in PORT]
    lack = {a: [0, 0, 0, set()] for a, _ in port}     # plain, C++, by number, DLLs
    absent = {a: [] for a, _ in port}
    for dll in sorted(sp3):
        try:
            names, _ = exports(sp3[dll])
        except ValueError:
            continue
        if not names:
            continue
        have = {}
        for a, ix in port:
            have[a] = None
            if dll in ix:
                try:
                    have[a] = exports(ix[dll])
                except ValueError as e:
                    print("%s %s: %s" % (a, dll, e), file=sys.stderr)
            else:
                absent[a].append(dll)
        for n, (o, fwd) in sorted(names.items(), key=lambda x: x[1][0]):
            st = []
            for a, _ in port:
                h = have[a]
                if h is None:
                    st.append("-"); continue
                if n in h[0]:
                    st.append("yes"); continue
                st.append("#" if o in h[1] else "no")
                lack[a][1 if n[0] == "?" else 0] += 1
                if n[0] != "?":
                    lack[a][3].add(dll)
                    lack[a][2] += o in h[1]
            if (n[0] != "?" or cxx) and (every or "no" in st or "#" in st):
                print("\t".join([dll, n, str(o), fwd] + st))
    for a, (p, c, num, d) in lack.items():
        print("%s lacks %d functions in %d DLLs (%d of them it exports by number), and %d C++ names" % (a, p, len(d), num, c), file=sys.stderr)
    for a in absent:
        print("%s has no: %s" % (a, " ".join(absent[a])), file=sys.stderr)

main()
