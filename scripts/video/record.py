"""Records the scenes of the tour from a demo copy of Noted with made-up notes.

    python scripts/video/record.py

Frames go to ../Noted-extras/Noted-tools/video/public/rec/<scene>/0001.png ... and are used by the video.
"""
import ctypes
import json
import shutil
import sys
import time

import notedwin as n

I, M = n.ids(), n.idm()
OUT = n.ROOT.parent / "Noted-extras" / "Noted-tools" / "video" / "public" / "rec"
scenes = {}
current = [None, None]  # scene name, function giving the window to picture


def scene(name, window):
    folder = OUT / name
    shutil.rmtree(folder, ignore_errors=True)
    folder.mkdir(parents=True)
    current[0], current[1] = name, window
    scenes[name] = {"frames": 0}


def snap(times=1, wait=0.0):
    if wait:
        time.sleep(wait)
    image = n.shot(current[1]())
    for _ in range(times):
        scenes[current[0]]["frames"] += 1
        image.save(OUT / current[0] / f"{scenes[current[0]]['frames']:04d}.png")
    scenes[current[0]]["size"] = image.size


def typed(editor, words, every=2):
    """Types and takes a picture every few characters."""
    count = [0]

    def each():
        count[0] += 1
        if count[0] % every == 0:
            snap(wait=0.02)

    n.type_text(editor, words, pause=0.006, each=each)
    snap(wait=0.15)


def text_of(hwnd, words):
    buffer = ctypes.create_unicode_buffer(words)
    n.send(hwnd, 0x000C, 0, ctypes.addressof(buffer))


def others():
    return [x for x in n.windows() if n.class_of(x) not in ("NotedManagerWindow", "SysShadow")]


def one(cls, wait=2.0):
    end = time.time() + wait
    while time.time() < end:
        for x in n.windows(cls):
            return x
        time.sleep(0.1)
    raise RuntimeError(f"no {cls} window")


def at(hwnd, x, y):
    """A point of the window's picture as that window's own client point."""
    left, top, _, _ = n.rect(hwnd)
    frame = n.w.RECT()
    n.dwm.DwmGetWindowAttribute(n.w.HWND(hwnd), 9, ctypes.byref(frame), ctypes.sizeof(frame))
    origin = n.w.POINT(0, 0)
    n.user32.ClientToScreen(hwnd, ctypes.byref(origin))
    return int(frame.left + x - origin.x), int(frame.top + y - origin.y)


def click_at(hwnd, x, y, wait=0.3):
    n.click(hwnd, *at(hwnd, x, y), wait=wait)


def draw(hwnd, start, end, steps=14):
    points = [at(hwnd, start[0] + (end[0] - start[0]) * i / steps, start[1] + (end[1] - start[1]) * i / steps)
              for i in range(steps + 1)]
    n.drag(hwnd, points, pause=0.03, each=lambda: snap())
    snap(2, wait=0.2)


def pane(main):
    editor = n.children(main, "RICHEDIT50W")[0]
    edits = [c for c in n.children(main, "Edit") if n.rect(c)[1] > n.rect(main)[1] + 200]
    title = min(edits, key=lambda c: n.rect(c)[1])
    return title, editor


def new_page(main, title):
    n.command(1831, wait=1.0)
    box, editor = pane(main)
    text_of(box, title)
    time.sleep(0.3)
    n.click(editor, 30, 12)
    return editor


def named(main, command, name):
    n.command(command, wait=0.8)
    prompt = one("NotedTextPromptWindow")
    text_of(n.children(prompt, "Edit")[0], name)
    n.command(1, prompt, wait=0.8)


def style(number):
    """Heading 1, 2 or 3, chosen from the ribbon's Styles menu as a person would."""
    n.command(I["STYLES"], wait=0.5)
    window = n.manager()
    for _ in range(number):
        n.key(window, 0x28, 0.1)
    n.key(window, 0x0D, 0.5)


def main():
    n.start()
    try:
        record()
    finally:
        n.stop()
        (OUT / "scenes.json").write_text(json.dumps(scenes, indent=1))
    for name, info in scenes.items():
        print(name, info["frames"], info.get("size"))


def record():
    h = n.manager()
    n.place(h, 1600, 1000)
    window = lambda: h

    # A believable notebook.
    for branch, group, pages in (
            ("PhD", "Thesis", (("Supervisor meeting", "Draft of chapter three by Friday."),)),
            ("Campus", "Student life", (("Exam timetable", "Biology on Monday at 9, room B12."),)),
            ("Biology", "Lectures", (("Lecture 6: Cells", "Mitochondria release energy. Chloroplasts catch light."),
                                     ("Lecture 7: Photosynthesis", "Light reactions first, then the Calvin cycle.")))):
        named(h, I["NEW_TAG"], branch)
        named(h, I["NEW_GROUP"], group)
        for title, words in pages:
            editor = new_page(h, title)
            n.type_text(editor, words)
            time.sleep(0.5)

    # Lists that write themselves.
    editor = new_page(h, "Biology revision plan")
    time.sleep(0.5)
    scene("lists", window)
    snap(4)
    style(2)
    typed(editor, "This week\n")
    typed(editor, "1. Reread lecture 7\nMake flashcards\n\tlight reactions\nthe Calvin cycle\n\n")
    typed(editor, "Past paper on Friday\n\n")
    style(2)
    typed(editor, "Exam day\n")
    typed(editor, "[] Student card\nTwo black pens\nCalculator\n\n")
    snap(10, wait=0.4)

    # A table: pick its size, fill it, colour the header.
    style(2)
    n.type_text(editor, "Lab results\n")
    time.sleep(0.5)
    scene("table", window)
    snap(4)
    n.command(I["TABLE"], wait=1.0)
    grid = one("NotedTableGrid")
    current[1] = lambda: grid
    scenes["table"]["frames"] += 0
    scene("tablegrid", lambda: grid)
    for column, row in ((1, 1), (2, 2), (3, 3), (3, 4)):
        n.post(grid, 0x0200, 0, ((33 + (row - 1) * 20 + 7) << 16) | (9 + (column - 1) * 20 + 7))
        snap(5, wait=0.25)
    n.post(grid, 0x0200, 0, (100 << 16) | 56)
    n.post(grid, 0x0201, 1, (100 << 16) | 56)
    n.post(grid, 0x0202, 0, (100 << 16) | 56)
    time.sleep(1.2)
    current[0], current[1] = "table", window
    snap(4)
    for word in ("Sample", "Light", "Oxygen"):
        n.command(I["BOLD"], wait=0.2)
        typed(editor, word)
        n.key(editor, 0x09, 0.2)
    typed(editor, "A\tBright\t24 ml\tB\tMedium\t17 ml\tC\tDark\t2 ml")
    snap(14, wait=0.4)

    # A code block.
    n.command(I["CODE"], wait=1.2)
    dialog = one("NotedCodeDialog")
    scene("code", lambda: dialog)
    combo = n.children(dialog, "ComboBox")[0]
    index = n.send(combo, 0x0158, -1, ctypes.addressof(ctypes.create_unicode_buffer("Python")))
    n.send(combo, 0x014E, max(index, 0), 0)
    n.post(dialog, 0x0111, (1 << 16) | (n.user32.GetDlgCtrlID(combo) & 0xFFFF), combo)
    time.sleep(0.5)
    box = n.children(dialog, "RICHEDIT50W")[0]
    snap(4)
    typed(box, "def mean(values):\n    # average of the readings\n    return sum(values) / len(values)\n\nprint(mean([24, 23, 25]))", every=3)
    snap(12, wait=0.4)
    n.post(dialog, 0x0010)
    time.sleep(0.8)

    # Drawing on a note.
    editor = new_page(h, "Experiment setup")
    n.type_text(editor, "Light goes in on the left, oxygen comes out on the right.\n")
    time.sleep(0.6)
    scene("shapes", window)
    snap(6)
    left, top, _, _ = n.rect(h)
    for tool, start, end in (("SHAPE_RECT", (760, 520), (980, 660)), ("SHAPE_CIRCLE", (1180, 500), (1340, 660)),
                             ("SHAPE_ARROW", (990, 590), (1170, 585))):
        n.command(I[tool], wait=0.6)
        target = n.children(h, "RICHEDIT50W")[0]
        screen = lambda p: (left + p[0], top + p[1])
        ex, ey, _, _ = n.rect(target)
        overlay = [c for c in n.children(h) if n.class_of(c).startswith("Noted") and n.class_of(c) != "NotedMainRibbon"]
        surface = overlay[0] if overlay else target
        sx, sy, _, _ = n.rect(surface)
        points = []
        for i in range(15):
            px, py = screen((start[0] + (end[0] - start[0]) * i / 14, start[1] + (end[1] - start[1]) * i / 14))
            points.append((int(px - sx), int(py - sy)))
        n.drag(surface, points, pause=0.03, each=lambda: snap())
        snap(3, wait=0.3)
    for point in ((800, 700), (1260, 700)):
        n.command(I["SHAPE_STEP"], wait=0.4)
        target = n.children(h, "RICHEDIT50W")[0]
        sx, sy, _, _ = n.rect(target)
        n.click(target, int(left + point[0] - sx), int(top + point[1] - sy))
        snap(6, wait=0.2)
    n.key(n.children(h, "RICHEDIT50W")[0], 0x1B, 0.3)
    snap(12, wait=0.4)

    # The Drawing board.
    n.command(I["DRAW_PEN"], wait=2.0)
    board = one("NotedSketchWindow")
    scene("board", lambda: board)
    snap(8)
    pencil, fill, line, arrow, box, oval, steps = (476, 54), (548, 54), (635, 54), (665, 54), (728, 54), (759, 54), (548, 89)
    blue, green, orange, red, black = (1281, 45), (1245, 45), (1209, 45), (1191, 45), (1137, 45)
    click_at(board, 1052, 60)
    click_at(board, 932, 89)  # thicker lines
    for colour, start, end in ((blue, (270, 270), (470, 390)), (orange, (515, 270), (715, 390)),
                               (green, (760, 270), (960, 390))):
        click_at(board, *colour)
        click_at(board, *box)
        snap(2, wait=0.2)
        draw(board, start, end)
    click_at(board, *black)
    click_at(board, *arrow)
    draw(board, (475, 330), (510, 330), 8)
    click_at(board, *arrow)
    draw(board, (720, 330), (755, 330), 8)
    click_at(board, *steps)
    click_at(board, *red)
    for spot in ((370, 440), (615, 440), (860, 440)):
        click_at(board, *spot)
        snap(5, wait=0.3)
    click_at(board, *green)
    click_at(board, *pencil)
    draw(board, (770, 500), (960, 480), 18)
    snap(15, wait=0.3)
    click_at(board, 1358, 679, wait=2.0)  # Insert into note
    if n.windows("NotedSketchWindow"):
        raise RuntimeError("the drawing board did not close")
    scene("inserted", window)
    snap(6, wait=1.0)

    # Search everything.
    search = [c for c in n.children(h, "Edit") if n.rect(c)[1] < n.rect(h)[1] + 250][0]
    scene("search", window)
    snap(6)
    typed(search, "photosynthesis", every=1)
    time.sleep(0.8)
    n.key(n.children(h, "SysListView32")[0], 0x24, 0.8)
    snap(14, wait=0.8)
    text_of(search, "")
    time.sleep(0.8)

    # Back to the revision plan, popped out as a sticky note.
    n.command(I["SEARCH"], wait=0.2)
    for x in others():
        n.post(x, 0x0100, 0x1B)
    text_of(search, "revision")
    time.sleep(1.2)
    listing = n.children(h, "SysListView32")[0]
    n.key(listing, 0x24, 0.3)
    n.key(listing, 0x28, 0.3)
    n.key(listing, 0x26, 0.8)
    scene("overview", window)
    snap(2, wait=0.5)
    n.command(M["ID_PANE_POPOUT"], wait=1.5)
    sticky = max(others(), key=lambda x: (n.rect(x)[2] - n.rect(x)[0]) * (n.rect(x)[3] - n.rect(x)[1]))
    n.place(sticky, 940, 760)
    scene("sticky", lambda: sticky)
    snap(4, wait=0.5)
    n.post(sticky, 0x0010)
    time.sleep(0.8)
    text_of(search, "")
    time.sleep(0.8)

    # Reminder picker and emoji picker.
    n.command(I["REMIND_CUSTOM"], wait=1.5)
    picker = one("NotedReminderPicker")
    scene("reminder", lambda: picker)
    snap(4)
    n.post(picker, 0x0010)
    time.sleep(0.8)
    n.command(I["EMOJI"], wait=1.5)
    emoji = one("NotedEmojiPicker")
    scene("emoji", lambda: emoji)
    snap(4)
    n.post(emoji, 0x0010)
    time.sleep(0.8)

    # Dark mode.
    scene("dark", window)
    n.command(I["DARK"], wait=1.5)
    snap(4)
    n.command(I["DARK"], wait=1.0)


if __name__ == "__main__":
    sys.exit(main())
