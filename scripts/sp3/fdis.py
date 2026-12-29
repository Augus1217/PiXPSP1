#!/usr/bin/env python3
# fdis.py: a function of an x86 or x64 image, followed through its jumps to its end, with the names of exports,
# imports and strings where the image tells them. For reading what a function of SP3 does.
#   fdis.py IMAGE NAME|0xVA|#ORDINAL...      each function
#   fdis.py -r IMAGE NAME...                 and the functions of the image it calls that have no name (one level)
#   fdis.py -x IMAGE HEXBYTES                the places of a byte string in the image's code (?? is any byte)
import os, re, struct, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "wine"))
from peinfo import PE
import capstone
from capstone import x86 as X

class Img:
    def __init__(s, path):
        s.pe = pe = PE(path); d = pe.d
        o = struct.unpack_from("<I", d, 0x3c)[0] + 24
        s.w = 8 if pe.machine == 0x8664 else 4
        s.base = struct.unpack_from("<Q", d, o + 24)[0] if s.w == 8 else struct.unpack_from("<I", d, o + 28)[0]
        s.md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64 if s.w == 8 else capstone.CS_MODE_32); s.md.detail = True
        s.name, s.ent, s.ords, s.fwd = {}, {}, {}, {}
        rva, size = pe.dirs[0]
        if rva:
            afun = struct.unpack_from("<I", d, pe.off(rva) + 28)[0]; b = struct.unpack_from("<I", d, pe.off(rva) + 16)[0]
            for q, n in pe.exports():
                f = struct.unpack_from("<I", d, pe.off(afun) + 4 * (q - b))[0]
                if rva <= f < rva + size:
                    s.fwd[n or q] = pe.cstr(f); continue
                s.name.setdefault(s.base + f, n or "ord%d" % q); s.ords[q] = s.base + f
                if n: s.ent[n] = s.base + f
        s.imp = {}
        for di, step, no, lo, ao in ((1, 20, 12, 0, 16), (13, 32, 4, 16, 12)):
            if len(pe.dirs) <= di or not pe.dirs[di][0]: continue
            e = pe.off(pe.dirs[di][0])
            while d[e:e + step].strip(b"\0"):
                dll = pe.cstr(s.rel(struct.unpack_from("<I", d, e + no)[0], di)); lt = s.rel(struct.unpack_from("<I", d, e + lo)[0], di); at = s.rel(struct.unpack_from("<I", d, e + ao)[0], di)
                i = 0
                while pe.off((lt or at) + i * s.w) is not None:
                    v = struct.unpack_from("<Q" if s.w == 8 else "<I", d, pe.off((lt or at) + i * s.w))[0]
                    if not v: break
                    hi = 1 << (8 * s.w - 1)
                    s.imp[s.base + at + i * s.w] = dll.split(".")[0] + "!" + ("#%d" % (v & 0xffff) if v & hi else pe.cstr(s.rel(v, di) + 2))
                    i += 1
                e += step
    def rel(s, v, di):
        return v - s.base if di == 13 and v >= s.base else v
    def bytes(s, va, n):
        o = s.pe.off(va - s.base)
        return s.pe.d[o:o + n] if o is not None else b""
    def string(s, va):
        b = s.bytes(va, 160)
        m = re.match(rb"(?:[\x20-\x7e]\0){3,}(?=\0\0)", b)
        if m: return 'L"%s"' % m.group().decode("utf-16le")
        m = re.match(rb"[\x20-\x7e]{4,}(?=\0)", b)
        return '"%s"' % m.group().decode() if m else None
    def table(s, ins):
        # the targets of jmp [reg*4+table]
        m = ins.operands[0].mem
        if s.w != 4 or not m.index or not m.disp: return []
        r = []
        while len(r) < 256:
            b = s.bytes((m.disp & 0xffffffff) + 4 * len(r), 4)
            if len(b) < 4: break
            v = struct.unpack("<I", b)[0]
            if not (s.base + 0x1000 < v < s.base + 0x1000000) or s.string(v): break
            if (m.disp & 0xffffffff) + 4 * len(r) in r: break      # (the code after the table)
            r.append(v)
        return r
    def walk(s, va):
        code, todo, calls = {}, [va], []
        while todo:
            a = todo.pop()
            while a not in code:
                i = next(s.md.disasm(s.bytes(a, 16), a), None)
                if i is None: break
                note = ""
                for op in i.operands:
                    v = None
                    if op.type == X.X86_OP_IMM: v = op.imm & (2 ** (8 * s.w) - 1)
                    elif op.type == X.X86_OP_MEM:
                        if op.mem.base == X.X86_REG_RIP: v = i.address + i.size + op.mem.disp
                        elif not op.mem.base and not op.mem.index: v = op.mem.disp & (2 ** (8 * s.w) - 1)
                    if v is None: continue
                    n = s.imp.get(v) or s.name.get(v)
                    if not n and v > s.base + 0x1000 and not i.group(X.X86_GRP_JUMP) and not i.group(X.X86_GRP_CALL): n = s.string(v)
                    if n: note += "  ; " + n
                code[a] = (i.mnemonic + " " + i.op_str, note)
                nxt = a + i.size
                if i.group(X.X86_GRP_CALL) and i.operands[0].type == X.X86_OP_IMM:
                    t = i.operands[0].imm
                    if t not in calls: calls.append(t)
                if i.group(X.X86_GRP_JUMP):
                    op = i.operands[0]
                    if op.type == X.X86_OP_IMM:
                        t = op.imm
                        if t in s.name and t != va: code[a] = (code[a][0], note + "  (tail)")
                        else: todo.append(t)
                    elif op.type == X.X86_OP_MEM:
                        t = s.table(i); todo += t
                        if t: code[a] = (code[a][0], note + "  ; table " + " ".join("%x" % v for v in t))
                    if i.mnemonic == "jmp": break
                if i.group(X.X86_GRP_RET) or i.mnemonic in ("int3", "hlt"): break
                a = nxt
        return code, calls
    def show(s, va, title):
        code, calls = s.walk(va)
        print("=== %s  %x" % (title, va)); last = None
        labels = set(int(m.group(1), 16) for t, _ in code.values() for m in [re.match(r"j\w+ 0x([0-9a-f]+)$", t)] if m)
        for a in sorted(code):
            if last is not None and a > last + 15: print("   ...")
            print("%s%x  %s%s" % (">" if a in labels else " ", a, *code[a])); last = a
        return calls

def main():
    a = sys.argv[1:]; rec = "-r" in a; x = "-x" in a; a = [v for v in a if v not in ("-r", "-x")]
    im = Img(a[0])
    if x:
        pat = b"".join(b"." if h == "??" else re.escape(bytes.fromhex(h)) for h in re.findall(r"\?\?|[0-9a-fA-F]{2}", a[1]))
        for va, size, raw, rs in im.pe.secs:
            for m in re.finditer(pat, im.pe.d[raw:raw + rs], re.S): print("%x" % (im.base + va + m.start()))
        return
    for n in a[1:]:
        if n in im.fwd: print("=== %s -> %s (forwarder)" % (n, im.fwd[n])); continue
        va = int(n, 16) if n.startswith("0x") else im.ords.get(int(n[1:])) if n[0] == "#" else im.ent.get(n)
        if va is None: print("no %s" % n); continue
        calls = im.show(va, n)
        if rec:
            for t in calls:
                if t not in im.name: im.show(t, "sub of " + n)

if __name__ == "__main__": main()
