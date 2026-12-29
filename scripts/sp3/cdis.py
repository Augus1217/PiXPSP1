#!/usr/bin/env python3
"""cdis.py IMAGE NAME|0xVA...: a function of an x86 image as short pseudo-C, for reading: registers and pushes are folded into the
expressions that use them, block by block; calls show their arguments. A reading aid beside fdis.py, never proof of a detail:
the instruction listing decides. -r N: with the functions it calls, N levels deep (those below the size -m, 400 instructions)."""
import os, re, sys, struct
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import fdis
from capstone import x86 as X
def sz(o): return {1: 'b:', 2: 'w:', 4: '', 8: 'q:'}.get(o.size, '')
class Cd:
    def __init__(s, img): s.i = img; s.pe = img.pe
    def string(s, v):
        try:
            o = s.pe.off(v - s.i.base)
        except Exception: return None
        if not o or v < s.i.base + 0x1000: return None
        d = s.pe.d
        w = d[o:o + 400]; m = re.match(rb'(?:[\x09\x0a\x0d\x20-\x7e]\0){2,}\0\0', w)
        if m: return 'L"%s"' % m.group(0)[:-2].decode('utf-16le')[:90].replace('\n', '\\n')
        m = re.match(rb'[\x20-\x7e]{4,}\0', w)
        return '"%s"' % m.group(0)[:-1].decode()[:90] if m else None
    def fname(s, v):
        n = s.i.name.get(v) if hasattr(s.i, 'name') else None
        return n if n else 'f_%x' % v
    def body(s, va):
        md, d = s.i.md, s.pe.d; seen, todo, ins = set(), [va], {}
        while todo:
            a = todo.pop()
            while a not in seen:
                seen.add(a)
                try: o = s.pe.off(a - s.i.base)
                except Exception: break
                if not o: break
                n = next(md.disasm(d[o:o + 16], a), None)
                if n is None: break
                ins[a] = n
                if n.mnemonic.startswith('j'):
                    if n.operands[0].type == X.X86_OP_IMM: todo.append(n.operands[0].imm)
                    elif n.operands[0].type == X.X86_OP_MEM and n.operands[0].mem.scale == 4:
                        t = n.operands[0].mem.disp
                        for k in range(64):
                            try: e = struct.unpack_from('<I', d, s.pe.off(t - s.i.base) + 4 * k)[0]
                            except Exception: break
                            if not (va - 0x4000 < e < va + 0x8000): break
                            todo.append(e)
                        s.tab = (a, t)
                    if n.mnemonic == 'jmp': break
                if n.mnemonic.startswith('ret') or n.mnemonic == 'int3': break
                a += n.size
        return ins
    def run(s, va, out, callees):
        ins = s.body(va); adr = sorted(ins)
        tgt = {n.operands[0].imm for n in ins.values() if n.mnemonic.startswith('j') and n.operands[0].type == X.X86_OP_IMM}
        R, stk, cmpx, frame = {}, [], ('', '', ''), any(n.mnemonic == 'mov' and n.op_str == 'ebp, esp' for n in ins.values()) or any(n.mnemonic == 'call' and i < 4 for i, n in enumerate(ins[a] for a in adr[:4]))
        def reg(r):
            n = s.i.md.reg_name(r) or '?'
            full = {'al': 'eax', 'ax': 'eax', 'ah': 'eax', 'bl': 'ebx', 'bx': 'ebx', 'cl': 'ecx', 'cx': 'ecx', 'dl': 'edx', 'dx': 'edx', 'si': 'esi', 'di': 'edi'}.get(n, n)
            return full
        def val(v):
            v &= 0xffffffff
            t = s.string(v) if v > s.i.base else None
            return t or (hex(v) if v > 9 else str(v))
        def mem(m, lea=False):
            b = reg(m.base) if m.base else None
            if m.segment and s.i.md.reg_name(m.segment) == 'fs': return 'fs:%x' % m.disp
            if b == 'ebp' and frame and not m.index:
                x = ('a%d' % ((m.disp - 8) // 4 + 1) + ('+%d' % (m.disp % 4) if m.disp % 4 else '')) if m.disp >= 8 else 'v%x' % -m.disp
                return '&' + x if lea else x
            e = R.get(b, b) if b else ''
            if m.index: ix = reg(m.index); e = (e + '+' if e else '') + R.get(ix, ix) + ('*%d' % m.scale if m.scale > 1 else '')
            if not b and not m.index:
                n = s.i.name.get(m.disp & 0xffffffff) if hasattr(s.i, 'name') else None
                x = n or 'g_%x' % (m.disp & 0xffffffff); return '&' + x if lea else x
            if m.disp: e += ('+%x' if m.disp > 0 else '-%x') % abs(m.disp)
            return '(%s)' % e if lea else '[%s]' % e
        def opv(o):
            if o.type == X.X86_OP_IMM: return val(o.imm)
            if o.type == X.X86_OP_REG: r = reg(o.reg); return R.get(r, r)
            return sz(o) + mem(o.mem)
        ntemp = 0
        def dirty(why=''):
            pass
        prev = None
        for a in adr:
            n = ins[a]; m = n.mnemonic; o = n.operands
            if a in tgt or prev is not None and prev != a:
                if a in tgt: out.append('%x:' % a)
                R.clear()
            prev = a + n.size
            tx = None
            if m == 'mov' and o[0].type == X.X86_OP_REG:
                r, v = reg(o[0].reg), opv(o[1])
                if r in ('ebp', 'esp'): continue
                for k in [k for k, x in R.items() if re.search(r'\b%s\b' % r, x)]: out.append('  %s = %s' % (k, R.pop(k))) if k != r else R.pop(k)
                if r == 'edi' and v == 'edi': continue
                tx = '  %s = %s' % (r, v) if len(v) > 60 or '[' in v or re.match(r'[bwq]:|[va]\w*$|g_', v) else None
                R[r] = v if len(v) < 60 else r
                if not tx and re.match(r'(0x[0-9a-f]+|[0-9])$', v): tx = '  %s = %s' % (r, v)
                if tx and len(v) >= 60: R.pop(r)
                if re.match(r'^(v|a|g_)', v) or '[' in v: out.append(tx or '  %s = %s' % (r, v)); R.pop(r, None); tx = None
            elif m in ('mov',) or m.startswith('movs') and len(o) == 2 and o[0].type == X.X86_OP_MEM and not n.op_str.startswith(('dword ptr es', 'word ptr es', 'byte ptr es')): tx = '  %s = %s' % (opv(o[0]), opv(o[1]))
            elif m in ('movzx', 'movsx'): r = reg(o[0].reg); tx = '  %s = %s' % (r, opv(o[1])); R.pop(r, None)
            elif m == 'lea': r = reg(o[0].reg); v = mem(o[1].mem, True); R.pop(r, None); tx = '  %s = %s' % (r, v) if r in v else None; R.update({r: v} if not tx else {})
            elif m == 'xor' and n.op_str.split(', ')[0] == n.op_str.split(', ')[1]: R[reg(o[0].reg)] = '0'; tx = '  %s = 0' % reg(o[0].reg)
            elif m == 'push': stk.append(opv(o[0]))
            elif m == 'pop':
                r = reg(o[0].reg) if o[0].type == X.X86_OP_REG else None; v = stk.pop() if stk else '?'
                if r and r not in ('ebp',):
                    if re.match(r'^(0x)?[0-9a-f]+$', v): R[r] = v; tx = '  %s = %s' % (r, v)
                    else: R.pop(r, None)
            elif m == 'call':
                t = o[0]
                if t.type == X.X86_OP_IMM: f = s.fname(t.imm); callees.append(t.imm)
                else: f = opv(t)
                g = a + n.size; cl = 0; k = ins.get(g)
                if k and k.mnemonic == 'add' and k.op_str.startswith('esp,'): cl = k.operands[1].imm // 4
                elif t.type == X.X86_OP_IMM: cl = s.retn(t.imm)
                else: cl = len(stk) if len(stk) < 12 else 0
                args = [stk.pop() for _ in range(min(cl, len(stk)))] if cl else []
                if not cl and k and k.mnemonic == 'pop' and stk and k.op_str == 'ecx': args = [stk[-1]]
                th = 'ecx=%s; ' % R['ecx'] if 'ecx' in R else ''
                out.append('  eax = %s(%s%s)' % (f, th, ', '.join(args)))
                for r in ('eax', 'ecx', 'edx'): R.pop(r, None)
                for q in [q for q, x in R.items() if re.search(r'\b(eax|ecx|edx)\b', x)]: R.pop(q)
            elif m in ('cmp', 'test'): cmpx = (m, opv(o[0]), opv(o[1]))
            elif m == 'jmp': tx = '  goto %s' % ('%x' % o[0].imm if o[0].type == X.X86_OP_IMM else opv(o[0]))
            elif m.startswith('j'):
                c = {'je': '==', 'jne': '!=', 'jl': '<', 'jge': '>=', 'jg': '>', 'jle': '<=', 'jb': '<u', 'jae': '>=u', 'ja': '>u', 'jbe': '<=u', 'js': '<', 'jns': '>='}.get(m, m)
                x, l, r = cmpx
                if x == 'test': e = '%s %s 0' % (l if l == r else '(%s & %s)' % (l, r), c)
                else: e = '%s %s %s' % (l, c, r)
                tx = '  if (%s) goto %x' % (e, o[0].imm)
            elif m.startswith('ret'): tx = '  return %s' % R.get('eax', 'eax')
            elif m == 'add' and n.op_str.startswith('esp,') or m == 'sub' and n.op_str.startswith('esp,') or m == 'leave' or m == 'nop': pass
            else:
                if len(o) and o[0].type == X.X86_OP_REG and m not in ('cld', 'std'):
                    r = reg(o[0].reg); v = opv(o[1]) if len(o) > 1 else ''
                    tx = '  %s = %s %s %s' % (r, R.get(r, r), m, v); R.pop(r, None); cmpx = ('cmp', r, '0')
                else: tx = '  %s %s' % (m, ', '.join(opv(x) for x in o) if o else n.op_str); cmpx = ('cmp', opv(o[0]) if o else '', '0')
                for q in ('eax', 'edx') if m in ('cdq', 'mul', 'div', 'idiv') else (('ecx', 'edi', 'esi') if m.startswith('rep') else ()): R.pop(q, None)
            if tx: out.append(tx)
    rc = {}
    def retn(s, va):
        if va in s.rc: return s.rc[va]
        s.rc[va] = 0; b = s.body(va)
        for n in b.values():
            if n.mnemonic.startswith('ret') and n.operands: s.rc[va] = n.operands[0].imm // 4; break
            if n.mnemonic == 'jmp' and len(b) < 6 and n.operands[0].type == X.X86_OP_IMM: s.rc[va] = s.retn(n.operands[0].imm)
        return s.rc[va]
def noise(l): return l
def main():
    a = sys.argv[1:]; deep, big = 0, 400
    if '-r' in a: i = a.index('-r'); deep = int(a[i + 1]); del a[i:i + 2]
    if '-m' in a: i = a.index('-m'); big = int(a[i + 1]); del a[i:i + 2]
    img = fdis.Img(a[0]); c = Cd(img); done = set(); q = []
    for x in a[1:]:
        q.append((int(x, 16) if x.startswith('0x') else next(v for v, n in img.name.items() if n == x or n.endswith('!' + x)), deep))
    while q:
        va, d = q.pop(0)
        if va in done: continue
        done.add(va); out, ca = [], []
        c.run(va, out, ca)
        print('=== %s %x (%d args)' % (c.fname(va), va, c.retn(va))); print('\n'.join(out))
        if d:
            for t in ca:
                if t not in done and len(c.body(t)) < big: q.append((t, d - 1))
if __name__ == '__main__': main()
