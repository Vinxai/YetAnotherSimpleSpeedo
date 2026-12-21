"""Shows the machine code of functions in the running title. Read-only. For finding things again after a title update.

    python disasm.py 127B350 [more offsets]      offsets from the title's base address; a place inside a function works too

Needs capstone once: python -m pip install --target build\\pylib capstone
"""
import bisect, struct, sys
from title import BASE, read, value
import capstone

pe = value(BASE + 0x3C, '<I')
table, size = struct.unpack('<2I', read(BASE + pe + 24 + 112 + 3 * 8, 8)) # the list of all functions
data = b''.join(read(BASE + table + o, min(1 << 20, size - o)) or bytes(min(1 << 20, size - o)) for o in range(0, size, 1 << 20))
functions = sorted(p[:2] for p in struct.iter_unpack('<3I', data[:len(data) // 12 * 12]) if p[0])
starts = [f[0] for f in functions]
engine = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)

for text in sys.argv[1:] or sys.exit(__doc__):
    at = int(text, 16)
    first, last = functions[bisect.bisect_right(starts, at) - 1]
    if not first <= at < last: first, last = at, at + 200 # small functions are not in the list
    print('== function', hex(first), 'to', hex(last))
    for i in engine.disasm(read(BASE + first, min(last - first, 4000)), first):
        note = ''
        if 'rip ' in i.op_str:
            sign, number = i.op_str.split('rip ')[1].split(']')[0].split(' ')
            note = ' ; ' + hex(i.address + i.size + int(number, 16) * (1 if sign == '+' else -1))
        print(hex(i.address), i.mnemonic, i.op_str + note)
        if i.mnemonic == 'int3': break
