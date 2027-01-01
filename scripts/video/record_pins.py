"""Records three sticky notes for the "pinned on your desktop" scene, using the notes record.py made.

    python scripts/video/record_pins.py
"""
import json
import time

import notedwin as n
import record as r

NOTES = (("timetable", "IDM_COLOR_PINK", 380, 300),
         ("revision", "IDM_COLOR_CREAM", 420, 560),
         ("supervisor", "IDM_COLOR_BLUE", 460, 420))


def main():
    n.start(fresh=False)
    info = json.loads((r.OUT / "scenes.json").read_text())
    try:
        h = n.manager()
        n.place(h, 1600, 1000)
        search = [c for c in n.children(h, "Edit") if n.rect(c)[1] < n.rect(h)[1] + 250][0]
        for index, (words, colour, width, height) in enumerate(NOTES, 1):
            before = set(n.windows())
            r.text_of(search, words)
            time.sleep(1.2)
            listing = n.children(h, "SysListView32")[0]
            n.key(listing, 0x24, 0.8)
            n.command(r.M["ID_PANE_POPOUT"], wait=1.5)
            new = [x for x in n.windows() if x not in before and n.class_of(x) != "SysShadow"]
            note = max(new, key=lambda x: (n.rect(x)[2] - n.rect(x)[0]) * (n.rect(x)[3] - n.rect(x)[1]))
            print(index, n.class_of(note), [n.class_of(x) for x in new])
            n.command(r.M[colour], note, wait=0.6)
            n.place(note, width, height, 40 + index * 60, 40 + index * 40)
            time.sleep(0.6)
            picture = n.shot(note)
            folder = r.OUT / f"pin{index}"
            folder.mkdir(exist_ok=True)
            picture.save(folder / "0001.png")
            info[f"pin{index}"] = {"frames": 1, "size": picture.size}
            r.text_of(search, "")
            time.sleep(0.5)
    finally:
        n.stop()
        (r.OUT / "scenes.json").write_text(json.dumps(info, indent=1))


if __name__ == "__main__":
    main()
