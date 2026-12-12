#!/usr/bin/env python3
"""(Vita, builds 91/160) 0x004127B8 e a posicao (x, y) da luz do cartao 2, nao um ponteiro:
native_gen.py a toma por MusicDir_Get14. Uso: fix_cartao2.py <2AC800.data.S> [--strip]"""
import sys
p = sys.argv[1]; strip = "--strip" in sys.argv
s = open(p).read()
old = ".Lptr_004127B8:\n.Lhgr4309:\n    /* 312838 004127B8 */ .long MusicDir_Get14\n"
if old not in s:
    sys.exit("fix_cartao2: ja aplicado ou arquivo diferente")
new = "    /* luz do cartao 2: vem do SLUS */ .long 0\n" if strip else "    /* luz do cartao 2: x, y */ .short 384, 44\n"
s = s.replace(old, new)
for n in range(10000):
    a = ".Lhgend - hgslus_2AC800_data, %d\n" % n
    if a in s:
        s = s.replace(a, ".Lhgend - hgslus_2AC800_data, %d\n" % (n - 1)); break
s = s.replace("    .long .Lhgr4309 - hgslus_2AC800_data, 4\n", "", 1)
open(p, "w").write(s)
