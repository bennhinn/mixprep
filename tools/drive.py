import ctypes as C, os, sys, time, threading
from ctypes import wintypes as W
k = C.WinDLL('kernel32', use_last_error=True)
k.CreateFileW.restype = W.HANDLE; k.CreateFileW.argtypes = [W.LPCWSTR, W.DWORD, W.DWORD, W.LPVOID, W.DWORD, W.DWORD, W.HANDLE]
k.ReadFile.argtypes = [W.HANDLE, W.LPVOID, W.DWORD, C.POINTER(W.DWORD), W.LPVOID]; k.SetFilePointerEx.argtypes = [W.HANDLE, C.c_longlong, W.LPVOID, W.DWORD]; k.CloseHandle.argtypes = [W.HANDLE]
k.VirtualAlloc.restype = W.LPVOID; k.VirtualAlloc.argtypes = [W.LPVOID, C.c_size_t, W.DWORD, W.DWORD]
SEQ, RAW = 0x08000000, 0x20000000
def opened(p, flags): h = k.CreateFileW(p, 0x80000000, 7, None, 3, 0x80 | flags, None); assert h != W.HANDLE(-1).value; return h
def forget(files):      # opening without the cache throws out what Windows remembers of a file
    for f in files: k.CloseHandle(opened(f, RAW))
def run(files, flags, small, chunk, rounds, threads, start):
    forget(files); hs = [opened(f, flags) for f in files]
    size = small or chunk; times = []; begin = time.perf_counter(); worst = 0
    for r in range(rounds):
        t0 = time.perf_counter(); todo = iter(hs); lock = threading.Lock()
        def work():
            buf = k.VirtualAlloc(None, 1 << 21, 0x3000, 4); got = W.DWORD()
            while True:
                with lock: h = next(todo, None)
                if h is None: return
                t = time.perf_counter(); k.SetFilePointerEx(h, start + r * chunk, None, 0)
                for _ in range(0, chunk, size): k.ReadFile(h, buf, size, C.byref(got), None)
                times.append(time.perf_counter() - t)
        ts = [threading.Thread(target=work) for _ in range(threads)]; [t.start() for t in ts]; [t.join() for t in ts]
        worst = max(worst, time.perf_counter() - t0)
        if r == 0: first = time.perf_counter() - t0
    total = time.perf_counter() - begin; [k.CloseHandle(h) for h in hs]; times.sort()
    return "first round %.0f ms, worst %.0f ms, %.0f MB/s, one part %.1f ms (worst %.1f)" % (first * 1000, worst * 1000, len(files) * chunk * rounds / total / 1e6, times[len(times) // 2] * 1000, times[-1] * 1000)
for folder in sys.argv[1:]:
    os.makedirs(folder, exist_ok=True); files = [os.path.join(folder, "%d.bin" % i) for i in range(40)]; b = os.urandom(1 << 20)
    for f in files:
        with open(f, "wb") as o:
            for i in range(48): o.write(b)
    fd = [os.open(f, os.O_RDWR) for f in files]; [os.fsync(x) for x in fd]; [os.close(x) for x in fd]
    mb = 1 << 20; out = []
    def everything(flags, size):
        t = time.perf_counter(); buf = k.VirtualAlloc(None, 1 << 21, 0x3000, 4); got = W.DWORD()
        for f in files:
            h = opened(f, flags)
            while k.ReadFile(h, buf, size, C.byref(got), None) and got.value: pass
            k.CloseHandle(h)
        return time.perf_counter() - t
    for name, flags in [("with the hint for reading in order", SEQ), ("without", 0), ("hint for reading anywhere", 0x10000000)]:
        forget(files); first = everything(flags, mb); second = everything(flags, mb)
        # jumping back and forth in all of them, as a loop does
        hs = [opened(f, flags) for f in files]; buf = k.VirtualAlloc(None, 1 << 21, 0x3000, 4); got = W.DWORD(); worst = 0
        for r in range(12):
            t = time.perf_counter()
            for h in hs: k.SetFilePointerEx(h, (r % 6 * 7 + 1) * mb, None, 0); k.ReadFile(h, buf, mb // 2, C.byref(got), None)
            worst = max(worst, time.perf_counter() - t)
        [k.CloseHandle(h) for h in hs]
        line = "%s %s: all %.1f s, all again %.1f s, worst round after that %.0f ms" % (folder[:2], name, first, second, worst * 1000); print(line, flush=True); out.append(line)
    print("::notice title=Remembered %s::%s" % (folder[:2], "%0A".join(out)))
