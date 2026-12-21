"""The loaded vehicles as the title sees them: type, gears, engines, lights, anchor, landing gear. Read-only.

    python vehicles.py          the player's vehicle, then all others, the same ones counted together
    python vehicles.py watch 40     the player's vehicle for 40 seconds, a line for every change: drop the anchor, switch lights...
    python vehicles.py others 40    the same for all aircraft and boats around

Types are the title's own numbers (model info +0x1DC): 0 car, 1 plane, 2 quad, 5 helicopter, 7 and 8 bikes,
9 to 11 boat, 12 and 13 train. -v adds gear, revs and all light groups the vehicle has.
"""
import collections, struct, sys, time
from title import BASE, read, value

WIDTH, ROWS, COLUMNS = value(BASE + 0xABBDFE4, '<I'), value(BASE + 0xABBDFF0), value(BASE + 0xABBE000)
MODELS, MODEL_SIZE = value(BASE + 0x76D5C98), value(BASE + 0x76D5CA0, '<I')

def record(handle, column):
    place = value(ROWS + ((handle & 0x1FFFF) * WIDTH + column) * 2, '<H')
    if place in (None, 0xFFFF): return 0
    start, size = struct.unpack('<2Q', read(COLUMNS + column * 16, 16))
    return start + place * size

def model(car):
    entry = value(car + 0x20)
    index = value(entry + 0x5C, '<I') if entry else None
    return value(MODELS + (index & 0x3FFFFF) * MODEL_SIZE) if index is not None else None

def light_names(): # light number -> name hash
    names, table = {}, value(BASE + 0x6BEF9 + 7 + value(BASE + 0x6BEF9 + 3, '<i'))
    for i in range(value(BASE + 0x6BEE1 + 7 + value(BASE + 0x6BEE1 + 3, '<i'), '<I')):
        block = read(table + i * 144, 144)
        for k in range(16):
            if not block[k] & 0x80:
                name, number = struct.unpack_from('<2I', block, 16 + k * 8)
                names[number] = name
    return names
KNOWN = {0xE91D4563: 'left', 0xF9C8D7FC: 'right', 0xC6A2C4F2: 'low', 0xE3A0BAC9: 'high'}
LIGHTS = light_names()
name = lambda h: KNOWN.get(h, f'{h:08X}')

def describe(car, handle):
    out, info = {}, model(car)
    out['type'] = value(info + 0x1DC, '<I') if info else None
    g, e, l, wheels = record(handle, 0x10), record(handle, 0x12), record(handle, 0x1C), record(handle, 0x32)
    out['gears'] = value(g + 0xE4, '<I') if g else None
    out['engines'] = value(e + 0xEC, '<I') if e else None
    if '-v' in sys.argv:
        out['gear'] = value(g + 0xD4, '<I') if g else None
        first = value(e + 0xF0) if e else 0
        out['revs'] = [round(value(first + i * 0x120 + 0x34, '<f') / (value(first + i * 0x120 + 0x70, '<f') or 1), 2) for i in range(min(8, out['engines']))] if e and first else None
    out['wheels'] = value(wheels + 0x94, '<I') if wheels else None
    if l:
        on, count, places = value(l + 0x20), value(l + 0x6C, '<I'), value(l + 0x70)
        out['on'] = ' '.join(name(LIGHTS.get(b, b)) for b in range(64) if on >> b & 1)
        out['has'] = ' '.join(name(value(value(places + i * 0x28 + 8) + 0x10, '<I')) for i in range(min(count, 32))) if count else ''
    for column, place in ((0x2A, 0x118), (0x30, 0x7E8)): # the title asks the first, and the second if there is none
        r = record(handle, column)
        if r: out[f'anchor{column:X}'] = f'{value(r + place, "<B"):08b}'
    r = record(handle, 0x1A)
    if r: out['landing'] = (value(r + 0x14, '<I'), value(r + 0x40, '<I'))
    return out

def player():
    person = value(BASE + 0xAB56E38)
    handle = value(person + 0x9C, '<I')
    width, rows, columns = value(BASE + 0xABBEECC, '<I'), value(BASE + 0xABBEED8), value(BASE + 0xABBEEE8)
    place = value(rows + ((handle & 0x1FFFF) * width + 0x47) * 2, '<H')
    start, size = struct.unpack('<2Q', read(columns + 0x47 * 16, 16))
    seat = start + place * size
    state = value(seat + 0x10, '<I')
    return value(seat + 0x898) if state & 0x20 else value(seat + 0x8E8) if state & 0x800 else 0

def loaded(): # every vehicle has gears or engines or lights: go through the rows
    seen = set() # unused rows can point to a vehicle too
    for row in range(4096):
        for column in (0x12, 0x1C):
            r = record(row, column)
            car = (value(r + 8) or 0) & ~15 if r else 0
            if car and car not in seen and value(car + 0x30, '<B') == 2:
                seen.add(car)
                yield car, value(car + 0x9C, '<I')
                break

def watch(cars, seconds):
    last, end = {}, time.time() + seconds
    while time.time() < end:
        for car, handle in cars():
            now = describe(car, handle)
            if last.get(handle) != now: print(time.strftime('%H:%M:%S'), hex(handle), now, flush=True)
            last[handle] = now
        time.sleep(.05)

if __name__ == '__main__':
    mine = lambda: [(c, value(c + 0x9C, '<I')) for c in [player()] if c]
    what = sys.argv[1] if len(sys.argv) > 1 else ''
    if what == 'watch': watch(mine, float(sys.argv[2]))
    elif what == 'others': watch(lambda: [x for x in loaded() if (describe(*x)['type'] or 0) not in (0,)], float(sys.argv[2]))
    else:
        for car, handle in mine(): print('player', hex(handle), describe(car, handle))
        found = collections.Counter(str({k: v for k, v in describe(*x).items() }) for x in loaded())
        for text, count in found.most_common(): print(count, text)
