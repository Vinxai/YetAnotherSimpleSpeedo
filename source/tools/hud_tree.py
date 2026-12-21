"""What the title's HUD shows, as its tree of elements. Read-only.

    python hud_tree.py column          the column at the bottom right, hidden elements too (they often keep their last size)
    python hud_tree.py watch 40        its changes for 40 seconds: start it, then open the menu, card or display in the title
    python hud_tree.py tree [root]     everything that is shown under a root, such as 0x74E40B0 (default: both known ones)

One line per element: name hash, shown (two flags, 11 = visible), size @ place, in 3840x2160 units over the 16:9 area.
This is how the race display, the race browser and the prompts were found.
"""
import struct, sys, time
from title import BASE, read, value

CARDS, PROMPTS = 0x74E40B0, 0x74F2870
COLUMN = (0x5D7D553F, 0x8A596BB3, 0x521BF930, 0x5E5AF3EA, 0xBF1F310E)
PROMPT = (0x8C7C61E8, 0x8A596BB3, 0x07D0E461, 0x817F94DE, 0xF26B8A3A)

class Element:
    def __init__(self, address):
        self.data = read(address, 0x178)
        if not self.data: raise ValueError('not readable')
        u32 = lambda o: struct.unpack_from('<I', self.data, o)[0]
        self.name, self.count, self.list = u32(0x134), u32(0x16C), struct.unpack_from('<Q', self.data, 0x170)[0]
        self.w, self.h, self.x, self.y = struct.unpack_from('<4f', self.data, 0x118)
        self.flags = self.data[0x154], self.data[0x155]
    def shown(self): return bool(self.flags[0] and self.flags[1])
    def children(self): return [c for c in (value(self.list + 8 * i) for i in range(self.count)) if c] if 0 < self.count <= 64 else []
    def __str__(self): return f'{self.name:08X}:{self.flags[0]}{self.flags[1]} {self.w:.0f}x{self.h:.0f}@{self.x:.0f},{self.y:.0f}'

def find(root, names):
    address = BASE + root
    for name in names:
        address = next((c for c in Element(address).children() if Element(c).name == name), None)
        if not address: sys.exit(f'{name:08X} not found: another title build, or the interface is not made yet.')
    return address

def show(address, hidden, depth=0, most=8):
    try: e = Element(address)
    except ValueError: return
    if depth > most or not (hidden or e.shown()): return
    print('  ' * depth + str(e), 'children', e.count)
    for c in e.children(): show(c, hidden, depth + 1, most)

def watch(seconds):
    column, prompts, last, end = find(CARDS, COLUMN), find(PROMPTS, PROMPT), None, time.time() + seconds
    while time.time() < end:
        try:
            now = [str(Element(a)) for a in [column] + Element(column).children()] + ['prompts:'] + [str(Element(a)) for a in Element(prompts).children()]
            now = [t for t in now if ':11 ' in t or t == 'prompts:']
        except ValueError: now = ['not readable']
        if now != last: print(time.strftime('%H:%M:%S'), ' | '.join(now), flush=True)
        last = now
        time.sleep(.05)

what = sys.argv[1] if len(sys.argv) > 1 else ''
if what == 'column': show(find(CARDS, COLUMN), True, most=3); print('prompts'); show(find(PROMPTS, PROMPT), True, most=2)
elif what == 'watch': watch(float(sys.argv[2]))
elif what == 'tree':
    for root in ([int(sys.argv[2], 16)] if len(sys.argv) > 2 else [PROMPTS, CARDS]): print('root', hex(root)); show(BASE + root, False)
else: print(__doc__)
