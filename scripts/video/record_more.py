"""Pictures for the help pages: the ribbon tabs and the dialogs, from the notes record.py made.

    python scripts/video/record_more.py

Pictures go to ../Noted-extras/Noted-tools/video/public/more/<name>.png.
"""
import ctypes
import time

import notedwin as n
import record as r

OUT = n.ROOT.parent / "Noted-extras" / "Noted-tools" / "video" / "public" / "more"
TABS = {"file": 120, "home": 170, "format": 235, "insert": 300, "draw": 355, "organize": 420,
        "remind": 496, "review": 560, "view": 620, "help": 678}
DIALOGS = ("SETTINGS", "NEW_GROUP", "TAGS", "LOCK", "HISTORY", "NOTE_LINK", "FIND", "STYLES", "TEXT_COLOR",
           "HIGHLIGHT", "SHORTCUTS", "REMIND_CUSTOM", "APP_LANGUAGE", "TRANSPARENCY", "COLOR", "PRINT")


def extra():
    return [x for x in n.windows() if n.class_of(x) not in ("NotedManagerWindow", "SysShadow", "IME")]


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    n.start(fresh=False)
    try:
        h = n.manager()
        n.place(h, 1600, 1000)
        search = [c for c in n.children(h, "Edit") if n.rect(c)[1] < n.rect(h)[1] + 250][0]
        r.text_of(search, "Lisbon")
        time.sleep(1.2)
        n.key(n.children(h, "SysListView32")[0], 0x24, 0.8)
        r.text_of(search, "")
        time.sleep(1.0)

        ribbon = n.children(h, "NotedMainRibbon")[0]
        for name, x in TABS.items():
            frame = n.w.RECT()
            n.dwm.DwmGetWindowAttribute(n.w.HWND(h), 9, ctypes.byref(frame), ctypes.sizeof(frame))
            left, top, _, _ = n.rect(ribbon)
            n.click(ribbon, frame.left + x - left, frame.top + 43 - top, wait=0.8)
            popups = extra()
            picture = n.shot(popups[0] if name == "file" and popups else h)
            picture.save(OUT / f"tab-{name}.png")
            print("tab", name, picture.size, [n.class_of(p) for p in popups])
            for popup in popups:
                n.key(popup, 0x1B, 0.3)
        left, top, _, _ = n.rect(ribbon)
        frame = n.w.RECT()
        n.dwm.DwmGetWindowAttribute(n.w.HWND(h), 9, ctypes.byref(frame), ctypes.sizeof(frame))
        n.click(ribbon, frame.left + TABS["home"] - left, frame.top + 43 - top, wait=0.8)

        for name in DIALOGS:
            if name not in r.I:
                continue
            before = set(extra())
            n.command(r.I[name], wait=1.8)
            new = [x for x in extra() if x not in before]
            if not new:
                print(name, "opened no window")
                continue
            biggest = max(new, key=lambda x: (n.rect(x)[2] - n.rect(x)[0]) * (n.rect(x)[3] - n.rect(x)[1]))
            picture = n.shot(biggest)
            picture.save(OUT / f"{name.lower()}.png")
            print(name, n.class_of(biggest), picture.size)
            for window in new:
                n.key(window, 0x1B, 0.3)
                n.post(window, 0x0010)
            time.sleep(1.0)
    finally:
        n.stop()


if __name__ == "__main__":
    main()
