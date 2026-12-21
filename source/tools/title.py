"""Finds the running title and reads its memory. Read-only. Used by the other tools here.

The title folder comes from title-folder.txt in the project folder (one line, not in git) or the variable YASS_GAME.
"""
import ctypes as C, os, re, struct, subprocess, sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(ROOT, 'build', 'pylib'))
k = C.WinDLL('kernel32', use_last_error=True)
k.OpenProcess.restype = C.c_void_p
k.ReadProcessMemory.argtypes = [C.c_void_p, C.c_void_p, C.c_void_p, C.c_size_t, C.POINTER(C.c_size_t)]

def folder():
    path = os.environ.get('YASS_GAME') or open(os.path.join(ROOT, 'title-folder.txt'), encoding='utf-8-sig').readline()
    return path.strip()

def attach():
    """(process id, base address of the title). The base is the one in vise.log, not the one Windows reports."""
    look = "Get-Process | Where-Object { $_.Path -like ($env:YASS_LOOK + '\\*') } | ForEach-Object { $_.Id }"
    found = subprocess.run(['powershell', '-NoProfile', '-Command', look], capture_output=True, text=True, env={**os.environ, 'YASS_LOOK': folder()}).stdout.split()
    if not found: sys.exit('The title is not running.')
    log = open(os.path.join(folder(), 'vise.log'), errors='replace').read()
    base = re.search(r'matched target image.*?base=(0x[0-9A-Fa-f]+)', log)
    if not base: sys.exit('vise.log does not name the title yet.')
    return int(found[0]), int(base.group(1), 16)

PID, BASE = attach()
_handle = k.OpenProcess(0x410, False, PID) # look and read, nothing else

def read(address, size):
    data, done = C.create_string_buffer(size), C.c_size_t()
    return data.raw if k.ReadProcessMemory(_handle, address, data, size, C.byref(done)) and done.value == size else None

def value(address, kind='<Q'):
    data = read(address, struct.calcsize(kind))
    return struct.unpack(kind, data)[0] if data else None

if __name__ == '__main__':
    print(PID, hex(BASE))
