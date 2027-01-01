"""Drives a demo copy of Noted and pictures only its own windows.

Everything goes to the demo copy as window messages, so the real mouse, keyboard and screen are left
alone, and the installed Noted (which has its own notes folder) is never touched.
"""
import ctypes
import pathlib
import shutil
import subprocess
import time
from ctypes import wintypes as w

from PIL import Image

user32 = ctypes.windll.user32
gdi32 = ctypes.windll.gdi32
dwm = ctypes.windll.dwmapi
user32.SetProcessDpiAwarenessContext(ctypes.c_void_p(-4))

ROOT = pathlib.Path(__file__).resolve().parents[2]
DEMO = ROOT.parent / "Noted-extras" / "Noted-tools" / "demo"
ENUM = ctypes.WINFUNCTYPE(w.BOOL, w.HWND, w.LPARAM)
user32.SendMessageW.argtypes = [w.HWND, w.UINT, w.WPARAM, w.LPARAM]
user32.PostMessageW.argtypes = [w.HWND, w.UINT, w.WPARAM, w.LPARAM]

process = None


def start(fresh=True):
    global process
    if fresh and DEMO.exists():
        shutil.rmtree(DEMO)
    DEMO.mkdir(parents=True, exist_ok=True)
    if fresh:  # no question about updates in the pictures, and no sounds
        (DEMO / "Noted-Data").mkdir()
        (DEMO / "Noted-Data" / "settings.ini").write_text("[Update]\nMode=3\n[Sounds]\nEnabled=0\n", encoding="ascii")
    exe = DEMO / "Noted-Portable.exe"
    if not exe.exists():
        shutil.copy2(ROOT / "build" / "Release" / "Noted-Portable.exe", exe)
    process = subprocess.Popen([str(exe)], cwd=DEMO)
    for _ in range(80):
        time.sleep(0.25)
        if windows("NotedManagerWindow"):
            time.sleep(2.5)
            return
    raise RuntimeError("the demo copy did not open its window")


def stop():
    """Closes the demo copy, and only it: it is stopped by the process this script started."""
    if process and process.poll() is None:
        process.terminate()
        process.wait(10)


def class_of(hwnd):
    buffer = ctypes.create_unicode_buffer(128)
    user32.GetClassNameW(hwnd, buffer, 128)
    return buffer.value


def title_of(hwnd):
    buffer = ctypes.create_unicode_buffer(512)
    user32.GetWindowTextW(hwnd, buffer, 512)
    return buffer.value


def windows(name=None):
    """The demo copy's visible top-level windows."""
    found = []

    def each(hwnd, _):
        pid = w.DWORD()
        user32.GetWindowThreadProcessId(hwnd, ctypes.byref(pid))
        if pid.value == process.pid and user32.IsWindowVisible(hwnd) and (not name or class_of(hwnd) == name):
            found.append(hwnd)
        return True

    user32.EnumWindows(ENUM(each), 0)
    return found


def manager():
    return windows("NotedManagerWindow")[0]


def children(hwnd, name=None, visible=True):
    found = []

    def each(child, _):
        if (not visible or user32.IsWindowVisible(child)) and (not name or class_of(child).lower() == name.lower()):
            found.append(child)
        return True

    user32.EnumChildWindows(hwnd, ENUM(each), 0)
    return found


def rect(hwnd):
    r = w.RECT()
    user32.GetWindowRect(hwnd, ctypes.byref(r))
    return r.left, r.top, r.right, r.bottom


def place(hwnd, width, height, x=40, y=40):
    user32.ShowWindow(hwnd, 9)
    user32.SetWindowPos(hwnd, 1, x, y, width, height, 0x0010)  # behind other windows, not activated
    time.sleep(0.5)


def send(hwnd, message, wparam=0, lparam=0):
    return user32.SendMessageW(hwnd, message, wparam, lparam)


def post(hwnd, message, wparam=0, lparam=0):
    user32.PostMessageW(hwnd, message, wparam, lparam)


def command(number, hwnd=None, wait=0.4):
    post(hwnd or manager(), 0x0111, number, 0)
    time.sleep(wait)


def key(hwnd, code, wait=0.05):
    post(hwnd, 0x0100, code, 1)
    post(hwnd, 0x0101, code, 0xC0000001)
    time.sleep(wait)


def type_text(hwnd, words, pause=0.0, each=None):
    """Types as a person would, one character at a time, so that lists start by themselves."""
    for letter in words:
        if letter == "\n":
            key(hwnd, 0x0D, 0.03)
        elif letter == "\t":
            key(hwnd, 0x09, 0.03)
        else:
            post(hwnd, 0x0102, ord(letter), 1)
        time.sleep(pause or 0.004)
        if each:
            each()


def click(hwnd, x, y, double=False, wait=0.4):
    at = (y << 16) | (x & 0xFFFF)
    post(hwnd, 0x0200, 0, at)
    post(hwnd, 0x0201, 1, at)
    post(hwnd, 0x0202, 0, at)
    if double:
        post(hwnd, 0x0203, 1, at)
        post(hwnd, 0x0202, 0, at)
    time.sleep(wait)


def drag(hwnd, points, pause=0.02, each=None):
    at = lambda p: (int(p[1]) << 16) | (int(p[0]) & 0xFFFF)
    post(hwnd, 0x0200, 0, at(points[0]))
    post(hwnd, 0x0201, 1, at(points[0]))
    for point in points[1:]:
        post(hwnd, 0x0200, 1, at(point))
        time.sleep(pause)
        if each:
            each()
    post(hwnd, 0x0202, 0, at(points[-1]))
    time.sleep(0.3)


class _Header(ctypes.Structure):
    _fields_ = [("size", w.DWORD), ("width", w.LONG), ("height", w.LONG), ("planes", w.WORD), ("bits", w.WORD),
                ("compression", w.DWORD), ("image", w.DWORD), ("xppm", w.LONG), ("yppm", w.LONG),
                ("used", w.DWORD), ("important", w.DWORD)]


def shot(hwnd):
    """A picture of one window, drawn by that window itself, without its invisible resize border."""
    left, top, right, bottom = rect(hwnd)
    width, height = right - left, bottom - top
    screen = user32.GetDC(0)
    memory = gdi32.CreateCompatibleDC(screen)
    bitmap = gdi32.CreateCompatibleBitmap(screen, width, height)
    previous = gdi32.SelectObject(memory, bitmap)
    user32.PrintWindow(hwnd, memory, 2)
    header = _Header(ctypes.sizeof(_Header), width, -height, 1, 32)
    data = ctypes.create_string_buffer(width * height * 4)
    gdi32.GetDIBits(memory, bitmap, 0, height, data, ctypes.byref(header), 0)
    gdi32.SelectObject(memory, previous)
    gdi32.DeleteObject(bitmap)
    gdi32.DeleteDC(memory)
    user32.ReleaseDC(0, screen)
    image = Image.frombuffer("RGB", (width, height), data.raw, "raw", "BGRX", 0, 1)
    real = w.RECT()
    if dwm.DwmGetWindowAttribute(w.HWND(hwnd), 9, ctypes.byref(real), ctypes.sizeof(real)) == 0:
        box = (real.left - left, real.top - top, real.right - left, real.bottom - top)
        if 0 <= box[0] < box[2] <= width and 0 <= box[1] < box[3] <= height:
            image = image.crop(box)
    return image


def ids():
    """The command numbers Noted answers to, read from the source so they never drift."""
    import re
    text = (ROOT / "src" / "main_menu.h").read_text(encoding="utf-8", errors="ignore")
    body = text[text.index("NOTED_RIBBON_FIRST = "):]
    body = re.sub(r"/\*.*?\*/", "", body[:body.index("}")], flags=re.S)
    table, value = {}, 3000
    for entry in body.split(","):
        name, _, given = (part.strip() for part in entry.partition("="))
        if not name:
            continue
        given = given.replace("NOTED_RIBBON_", "")
        value = table.get(given, int(given) if given.isdigit() else value + 1) if given else value + 1
        table[name.replace("NOTED_RIBBON_", "")] = value
    return table


def idm():
    """Every IDM_ and ID_ number in main.c, worked out from the enums and #defines."""
    import re
    text = (ROOT / "src" / "main.c").read_text(encoding="utf-8", errors="ignore")
    text = re.sub(r"/\*.*?\*/|//[^\n]*", "", text, flags=re.S)
    table = {}

    def value(expression):
        try:
            return int(eval(expression, {}, dict(table)))
        except Exception:
            return None

    for name, expression in re.findall(r"^#define (I[A-Z_0-9]+) +([0-9A-Z_a-z +()-]+?) *$", text, re.M):
        number = value(expression)
        if number is not None:
            table[name] = number
    for body in re.findall(r"\benum\s*(?:\w+\s*)?\{(.*?)\}", text, re.S):
        number = -1
        for entry in body.split(","):
            name, _, given = (part.strip() for part in entry.partition("="))
            if not name:
                continue
            number = value(given) if given else (None if number is None else number + 1)
            if number is not None:
                table[name] = number
    return table
