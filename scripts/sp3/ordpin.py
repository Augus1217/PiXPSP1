#!/usr/bin/env python3
# ordpin.py IMAGE > sdk/defs/sp1/NAME.ord: the names an x86 DLL of the XP SP1 CD exports, each with its ordinal.
# Many a .def of the tree names exports without numbers, and the linker numbers those by the alphabet: each name
# added moves all after it (SP3 itself moved 917 of kernel32's 942 so). make-xplib.sh gives SP1's numbers from these
# lists (tools/xpdeford.pl); what is new comes after them.
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "wine"))
from peinfo import PE
for o, n in sorted(PE(sys.argv[1]).exports()):
    if n:
        print("%d\t%s" % (o, n))
