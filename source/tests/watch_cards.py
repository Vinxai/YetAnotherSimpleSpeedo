"""Logs phone cards, stored texts and HUD message types while the title runs. Only reads memory.

    python watch_cards.py <process id of the title> <title base from vise.log, "matched target image: ... base=">
Title build 1.0.2.1 only.
"""
import ctypes, struct, sys, time
from ctypes import wintypes as w

k = ctypes.WinDLL('kernel32')
k.OpenProcess.restype = ctypes.c_void_p
k.ReadProcessMemory.argtypes = [ctypes.c_void_p, ctypes.c_void_p, ctypes.c_void_p, ctypes.c_size_t, ctypes.POINTER(ctypes.c_size_t)]
handle, base = k.OpenProcess(0x410, 0, int(sys.argv[1])), int(sys.argv[2], 16)

def read(address, size):
    b, got = ctypes.create_string_buffer(size), ctypes.c_size_t()
    k.ReadProcessMemory(handle, address, b, size, ctypes.byref(got))
    return b.raw[:got.value]

def u64(address):
    b = read(address, 8)
    return struct.unpack('<Q', b)[0] if len(b) == 8 else 0

def log(*a): print(time.strftime('%H:%M:%S') + '.%d' % (time.time() % 1 * 10), *a, flush=True)

def find():
    heap = u64(base + 0xABCE1E8); data = b''
    while len(data) < 64 << 20:
        page = read(heap + len(data), 65536)
        if not page: break
        data += page
    head = data.find(struct.pack('<QIII', base + 0xABC4750, 5280, 5280, 8))
    if head < 0: return 0, 0
    some = struct.unpack_from('<Q', data, head + 0x20)[0]; seen = {}; card = 0
    for i in range(0, len(data) - 0xB8, 8):
        t = struct.unpack_from('<Q', data, i)[0]
        if abs(t - some) < 1 << 29:
            if t not in seen: seen[t] = read(t + 0x18, 4) == struct.pack('<I', 0x7E30DB0A)
            if seen[t]: card = heap + i; break
    return heap + head + 0x28, card

texts, card = find()
log('text list', hex(texts), 'card object', hex(card))
if not base or not texts: sys.exit('not found: is a save loaded, and are the pid and base right?')
before = {}
while read(base, 2):
    now = {'card slot': read(card + 0xB4, 4)[::-1].hex() if card else '?'}
    z = struct.unpack('<28I', read(u64(base + 0x9E249B0) + 0x250, 112) or bytes(112))
    now['hud types'] = [i for i in range(14) if z[14 + i] and z[14 + i] >= z[i]]
    d = read(texts, 5278 * 8); now['texts'] = [struct.unpack_from('<II', d, i) for i in range(0, len(d), 8)]
    for n, v in now.items():
        if v == before.get(n): continue
        if n != 'texts': log(n, v)
        elif before and len(v) == len(before[n]):
            c = [i for i in range(len(v)) if v[i] != before[n][i]]
            log('texts changed', len(c), ['%d: %08x %06x -> %08x %06x' % ((i,) + before[n][i] + v[i]) for i in c[:6]])
    before = now; time.sleep(.05)
log('title closed')
