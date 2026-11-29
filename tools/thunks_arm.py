#!/usr/bin/env python3
"""thunks.S (x86, do native_gen.py) -> ARM (Thumb-2 interworking via b)."""
import re, sys
src, dst = sys.argv[1], sys.argv[2]
out = ['/* gerado por thunks_arm.py a partir de thunks.S (x86) */', '.syntax unified', '.arm', '.text']
n_add = n_jmp = 0
for line in open(src):
    s = line.strip()
    if not s or s.startswith('/*') or s == '.text' or s.startswith('.section .note'):
        continue
    m = re.match(r'\.type (\S+), @function', s)
    if m:
        out += ['.align 2', '.type %s, %%function' % m.group(1)]; continue
    if s.startswith('.weak') or s.endswith(':'):
        out.append(s); continue
    m = re.match(r'addl \$(-?\d+), 4\(%esp\)$', s)
    if m:
        v = int(m.group(1)); n_add += 1
        op = 'add' if v >= 0 else 'sub'
        a = abs(v)
        # imediato ARM valido? (8 bits rotacionados)
        def ok(x):
            for r in range(0, 32, 2):
                if ((x << r | x >> (32 - r)) & 0xFFFFFFFF) < 256: return True
            return False
        if ok(a):
            out.append('    %s r0, r0, #%d' % (op, a))
        else:
            out.append('    ldr ip, =%d' % a); out.append('    %s r0, r0, ip' % op)
        continue
    m = re.match(r'jmp (\S+)$', s)
    if m:
        n_jmp += 1
        out.append('    b %s' % m.group(1)); out.append('    .ltorg'); continue
    sys.exit('linha desconhecida: ' + s)
open(dst, 'w').write('\n'.join(out) + '\n')
print('thunks: %d saltos, %d ajustes de this' % (n_jmp, n_add))
