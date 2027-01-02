"""Does the game switch between a window and the whole screen at every key press, without stalling? (Windows, by hand: it opens a real window.)

    python tools/check_fullscreen.py build/games/data/RPGEngineStudio.exe --game games/exit_zero

It opens Settings, taps Z eight times on Screen, holds it for a second, and minimises and restores the game; the keys go to the
game's window only. Its settings are kept in a folder of its own. Leave the game in front while it runs (about 20 s).
"""
import ctypes as c, os, subprocess, sys, tempfile, time
from ctypes import wintypes as w

u, g = c.windll.user32, c.windll.gdi32
u.SetProcessDpiAwarenessContext(c.c_void_p(-4))
u.GetDC.restype = u.GetForegroundWindow.restype = c.c_void_p
g.GetPixel.argtypes = [c.c_void_p, c.c_int, c.c_int]
SCREEN = u.GetSystemMetrics(0), u.GetSystemMetrics(1)
S, Z, DOWN = 0x53, 0x5A, 0x28
failures = 0


def check(ok, what):
    global failures
    failures += not ok
    print("ok  " if ok else "FAIL", what)


with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as user:
    game = subprocess.Popen([os.path.abspath(sys.argv[1])] + sys.argv[2:], env=dict(os.environ, RPGENGINE_USER_DIR=user),
                            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    try:
        found = []

        @c.WINFUNCTYPE(w.BOOL, w.HWND, w.LPARAM)
        def each(h, _):
            pid = w.DWORD()
            u.GetWindowThreadProcessId(h, c.byref(pid))
            if pid.value == game.pid and u.IsWindowVisible(h) and u.GetWindowTextLengthW(h): found.append(h)
            return True

        while not found and game.poll() is None: time.sleep(.1); u.EnumWindows(each, 0)
        h = found[0]
        time.sleep(4)

        def front(): return u.GetForegroundWindow() == h

        def bring_to_front():   # Windows doesn't let a program in the background do it, but a restored window comes forward
            for _ in range(6):
                if front(): return
                u.ShowWindow(h, 6); time.sleep(.5); u.ShowWindow(h, 9); time.sleep(.8)

        def key(vk, down, again=False):
            bits = 1 | u.MapVirtualKeyW(vk, 0) << 16 | (vk == DOWN) << 24 | again << 30 | (not down) << 31
            u.PostMessageW(h, 0x100 if down else 0x101, vk, c.c_long(bits - (1 << 32) if bits >> 31 else bits))

        def tap(vk): key(vk, True); time.sleep(.08); key(vk, False)

        def full():
            r = w.RECT(); u.GetWindowRect(h, c.byref(r))
            return r.right - r.left >= SCREEN[0] and r.bottom - r.top >= SCREEN[1]

        def until(wanted, seconds):
            start = time.time()
            while time.time() - start < seconds:
                if full() == wanted: return time.time() - start
                time.sleep(.005)
            return None

        bring_to_front()
        tap(S); time.sleep(.3); tap(DOWN); time.sleep(.3)
        if not front(): sys.exit("The game's window didn't come to the front, so this would say nothing: click it, or run this again.")
        times = []
        for i in range(8):
            before = full(); tap(Z); times.append(until(not before, 1.5)); time.sleep(.3)
        check(None not in times, f"eight taps, eight switches: {[None if t is None else round(t * 1000) for t in times]} ms")
        before = full(); key(Z, True); time.sleep(.5)
        for _ in range(15): key(Z, True, True); time.sleep(.033)
        key(Z, False); time.sleep(.3)
        check(full() != before, "held for a second: one switch")
        check(full(), "on the whole screen now")
        dc = u.GetDC(None); x = SCREEN[0] // 2
        edges = [g.GetPixel(dc, x, 0), g.GetPixel(dc, x, SCREEN[1] - 1)]
        check(all(edges) and front(), f"the picture reaches the first and the last row of the screen: {[hex(e) for e in edges]}")
        u.ShowWindow(h, 6); time.sleep(.7); u.ShowWindow(h, 9); time.sleep(1)
        before = full(); tap(Z)
        check(before and until(False, 1.5) is not None, "minimised and back: still the whole screen, and a tap still switches")
        check(front(), "the game was still in front at the end")
    finally:
        game.kill(); game.wait()
sys.exit(1 if failures else 0)
