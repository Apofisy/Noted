"""Pictures for the help pages that had none, from the demo copy and from the installer's first page.

    python scripts/video/record_help.py [step ...]

Pictures go to ../Noted-extras/Noted-tools/video/public/more/<name>.png. Nothing is installed: the installer is only
pictured and then closed again.
"""
import subprocess
import sys
import time

import notedwin as n
import record as r

OUT = n.ROOT.parent / "Noted-extras" / "Noted-tools" / "video" / "public" / "more"


def extra():
    return [x for x in n.windows() if n.class_of(x) not in ("NotedManagerWindow", "SysShadow", "IME")]


def size(hwnd):
    left, top, right, bottom = n.rect(hwnd)
    return (right - left) * (bottom - top)


def keep(name, picture):
    picture.save(OUT / f"{name}.png")
    print(name, picture.size)


def close(window):
    n.key(window, 0x1B, 0.3)
    n.post(window, 0x0010)
    time.sleep(0.6)


def ribbon_click(h, x, y=43, wait=1.0):
    ribbon = n.children(h, "NotedMainRibbon")[0]
    frame = n.w.RECT()
    n.dwm.DwmGetWindowAttribute(n.w.HWND(h), 9, n.ctypes.byref(frame), n.ctypes.sizeof(frame))
    left, top, _, _ = n.rect(ribbon)
    n.click(ribbon, frame.left + x - left, frame.top + y - top, wait=wait)


def command(h, name, wait=1.8):
    """Sends a command and returns the window it opened, the largest if several."""
    before = set(extra())
    n.command(r.I[name], wait=wait)
    new = [x for x in extra() if x not in before]
    return max(new, key=size) if new else None


def select(h, words):
    """Selects the demo page that contains the words, so the buttons that need a page are lit."""
    search = [c for c in n.children(h, "Edit") if n.rect(c)[1] < n.rect(h)[1] + 250][0]
    r.text_of(search, words)
    time.sleep(1.2)
    n.key(n.children(h, "SysListView32")[0], 0x24, 0.8)
    r.text_of(search, "")
    time.sleep(1.0)


def file_menu(h):
    select(h, "Lisbon")
    ribbon_click(h, 118)
    keep("file-tab", n.shot(h))
    ribbon_click(h, 170)


def import_menu(h):
    window = command(h, "IMPORT", wait=1.0)
    if window:
        keep("import-menu", n.shot(window))
        n.post(h, 0x001F)  # WM_CANCELMODE closes the menu
        time.sleep(0.5)


def trash(h):
    """Moves one made-up page to the demo copy's Trash, if it is not there yet, and pictures the Trash."""
    select(h, "garden")
    ribbon_click(h, 170)
    n.command(r.I["DELETE"], wait=1.5)
    for window in extra():
        if n.class_of(window) == "#32770":
            n.command(6, hwnd=window, wait=1.0)  # Yes
    n.command(r.M["ID_TRASH_BUTTON"], wait=1.2)
    n.key(n.children(h, "SysListView32")[0], 0x24, 1.0)
    keep("trash", n.shot(h))


def installer():
    process = subprocess.Popen([str(n.ROOT / "dist" / "Noted-Setup.exe")])
    mine, n.process = n.process, process
    try:
        for _ in range(60):
            time.sleep(0.25)
            if n.windows("NotedSetupWindow"):
                time.sleep(1.5)
                keep("installer", n.shot(n.windows("NotedSetupWindow")[0]))
                break
    finally:
        process.terminate()
        process.wait(10)
        n.process = mine


def gif_file():
    """A small made-up animation: a ball crossing a card."""
    from PIL import Image, ImageDraw
    frames = []
    for i in range(8):
        picture = Image.new("RGB", (360, 200), "white")
        draw = ImageDraw.Draw(picture)
        draw.rectangle([0, 160, 360, 200], fill="#1f8f80")
        x, y = 30 + i * 40, 110 - (i % 4) * 25
        draw.ellipse([x, y, x + 50, y + 50], fill="#ffb020")
        frames.append(picture)
    path = n.DEMO / "bouncing-ball.gif"
    frames[0].save(path, save_all=True, append_images=frames[1:], duration=150, loop=0)
    return path


def gif(h):
    """Puts the animation in a new demo page, then pictures its right-click menu and the frame editor."""
    path = gif_file()
    n.command(1831, wait=1.0)
    box, editor = r.pane(h)
    r.text_of(box, "A bouncing ball")
    time.sleep(0.4)
    n.click(editor, 30, 12)
    before = set(extra())
    n.command(r.I["PICTURE"], wait=2.5)
    dialog = [x for x in extra() if x not in before and n.class_of(x) == "#32770"][0]
    name = [c for c in n.children(dialog, "Edit")][0]
    r.text_of(name, str(path))
    n.command(1, hwnd=dialog, wait=2.5)

    left, top, _, _ = n.rect(editor)
    at = ((top + 80) << 16) | ((left + 100) & 0xFFFF)
    n.post(editor, 0x007B, editor, at)  # WM_CONTEXTMENU on the picture
    time.sleep(1.2)
    menus = [x for x in n.windows("#32768")]
    if not menus:
        keep("gif-page", n.shot(h))
        return
    menu = menus[0]
    page = n.shot(h)
    popup = n.shot(menu)
    ml, mt = n.rect(menu)[:2]
    frame = n.w.RECT()
    n.dwm.DwmGetWindowAttribute(n.w.HWND(h), 9, n.ctypes.byref(frame), n.ctypes.sizeof(frame))
    page.paste(popup, (ml - frame.left, mt - frame.top))
    keep("gif-menu", page)
    before = set(n.windows())
    for _ in range(menu_position(menu, "frame by frame")):
        n.key(editor, 0x28, 0.1)
    n.key(editor, 0x0D, 2.5)
    new = [x for x in n.windows() if x not in before and n.class_of(x) not in ("SysShadow", "IME", "#32768")]
    if new:
        window = max(new, key=size)
        keep("gif-frames", n.shot(window))
        close(window)


def menu_position(menu, words):
    """How many times to press Down to reach the item with these words."""
    handle = n.send(menu, 0x01E1)  # MN_GETHMENU
    position = 0
    for i in range(n.user32.GetMenuItemCount(handle)):
        text = n.ctypes.create_unicode_buffer(128)
        n.user32.GetMenuStringW(handle, i, text, 128, 0x400)
        if text.value:
            position += 1
        if words in text.value:
            return position
    return 0


def answer(window, words):
    """Fills every box of a prompt with the same words and presses Enter."""
    edits = n.children(window, "Edit")
    for edit in edits:
        r.text_of(edit, words)
    time.sleep(0.4)
    n.key(edits[-1], 0x0D, 1.5)


def password(h):
    """Sets a made-up password on the demo copy, then pictures the recovery code and the way back in."""
    for name, key in (("recovery-code", "PASSWORD"), ("forgot", "FORGOT_PASSWORD")):
        before = set(extra())
        n.command(r.I[key], wait=2.0)
        new = [x for x in extra() if x not in before]
        if not new:
            print(key, "opened no window")
            continue
        window = max(new, key=size)
        keep("password-set" if key == "PASSWORD" else "forgot-password-prompt", n.shot(window))
        if key == "PASSWORD":
            answer(window, "demo-password-1234")
            later = [x for x in extra() if x not in before]
            if later:
                shown = max(later, key=size)
                keep(name, n.shot(shown))
                close(shown)
        for left_over in [x for x in extra() if x not in before]:
            close(left_over)


STEPS = {"file": file_menu, "import": import_menu, "trash": trash, "gif": gif, "password": password}


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    wanted = sys.argv[1:] or [*STEPS, "installer"]
    if "installer" in wanted:
        installer()
    steps = [STEPS[name] for name in wanted if name in STEPS]
    if not steps:
        return
    n.start(fresh=False)
    try:
        h = n.manager()
        n.place(h, 1600, 1000)
        for step in steps:
            step(h)
    finally:
        n.stop()


if __name__ == "__main__":
    main()
