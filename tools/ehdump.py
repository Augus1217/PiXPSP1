#!/usr/bin/env python3
# ehdump.py IMAGE RVA: the C++ function information (FuncInfo, magic 0x199305xx) of an ARM or ARM64 image whose
# address-to-state map covers RVA (0: of every function): its try blocks with their catches, its unwind map and
# the map from addresses to states. For a look at what the compiler gave the frame handler of the C run-time
# (ported/base/crts/crtw32/eh); sdktools/ehtest is the test of that handler.
import struct,sys
b=open(sys.argv[1],'rb').read(); want=int(sys.argv[2],16)
pe=struct.unpack_from('<I',b,0x3c)[0]; hs=20 if struct.unpack_from('<H',b,pe+4)[0]==0xaa64 else 16   # a catch has no frame displacement on 32 bits
ns=struct.unpack_from('<H',b,pe+6)[0]; oh=struct.unpack_from('<H',b,pe+20)[0]
secs=[struct.unpack_from('<IIII',b,pe+24+oh+40*i+8) for i in range(ns)]   # vsize, va, rawsize, raw
def off(rva):
    for vs,va,rs,ro in secs:
        if va<=rva<va+max(vs,rs): return ro+rva-va
    return None
def i32(rva,n=1): return struct.unpack_from('<%di'%n,b,off(rva))
for vs,va,rs,ro in secs:
    for o in range(ro,ro+rs-40,4):
        m=struct.unpack_from('<I',b,o)[0]
        if m&0x1fffffff not in (0x19930520,0x19930521,0x19930522): continue
        mx,du,nt,dt,ni,di,dh=struct.unpack_from('<iiiiiii',b,o+4)
        if not (0<ni<4096 and 0<=nt<512 and off(di)): continue
        ips=[i32(di+8*k,2) for k in range(ni)]
        # (the map of a function has its catch blocks far behind its body: a hit is an address between two
        # entries that lie close together, or shortly behind the last)
        if want and not (any(a[0]<=want<b[0] and b[0]-a[0]<0x400 for a,b in zip(ips,ips[1:])) or ips[-1][0]<=want<ips[-1][0]+0x100): continue
        print("FuncInfo at file %x: maxState %d, %d try blocks, %d map entries, unwind help %d"%(o,mx,nt,ni,dh))
        for k in range(nt):
            lo,hi,ch,nc,dc=i32(dt+20*k,5); print("  try %d: low %d high %d catchHigh %d, %d catches:"%(k,lo,hi,ch,nc),end='')
            for c in range(nc):
                h=i32(dc+hs*c,hs//4); print(" [handler %x dispCatchObj %d]"%(h[3]&~1,h[2]),end='')
            print()
        for k in range(mx):
            print("  unwind %d: to %d action %x"%((k,)+i32(du+8*k,2)))
        for ip,st in ips: print("  ip %x state %d"%(ip,st))
