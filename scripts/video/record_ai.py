"""Records the scenes of the "Ask your notes" video from a demo copy of Noted with made-up notes.

    python scripts/video/record_ai.py

Needs the AI already downloaded in ../Noted-extras/ai-trial (it is linked, not copied), and a built
Noted-Portable.exe. Frames go to ../Noted-extras/Noted-tools/video/public/ai/<scene>/0001.png.
"""
import json
import os
import shutil
import time

from PIL import Image, ImageDraw, ImageFont

import notedwin as n
import record as r

EXTRAS = n.ROOT.parent / "Noted-extras"
n.DEMO = EXTRAS / "Noted-tools" / "demo-ai"
r.OUT = EXTRAS / "Noted-tools" / "video" / "public" / "ai"
I, M = n.ids(), n.idm()
QUESTION, ASK, STATE, SOURCE = 100, 1, 102, 110


def prepare():
    """A fresh demo folder that has the AI switched on."""
    if n.DEMO.exists():
        shutil.rmtree(n.DEMO)
    data = n.DEMO / "Noted-Data"
    for file in (EXTRAS / "ai-trial" / "Noted-Data" / "ai").rglob("*"):
        if file.is_file() and file.parent.name != "pictures":
            to = data / "ai" / file.relative_to(EXTRAS / "ai-trial" / "Noted-Data" / "ai")
            to.parent.mkdir(parents=True, exist_ok=True)
            os.link(file, to)  # the same file under a second name: nothing is copied or moved
    (data / "settings.ini").write_text(
        "[Noted]\nNotebook=1\nTheme=1\nLiveSpelling=1\nSpellLanguage=en-GB\nShowSections=1\nShowPages=1\n"
        "[Update]\nMode=3\n[AI]\nEnabled=1\n[Sounds]\nEnabled=0\n", encoding="ascii")


def invoice():
    """A made-up invoice, as a photo or scan would be."""
    picture = Image.new("RGB", (620, 360), "white")
    draw = ImageDraw.Draw(picture)
    big = ImageFont.truetype("C:/Windows/Fonts/segoeuib.ttf", 30)
    font = ImageFont.truetype("C:/Windows/Fonts/segoeui.ttf", 24)
    draw.text((30, 22), "Campus Bookshop", font=big, fill="black")
    for i, (what, cost) in enumerate((("Lab coat", "24.00"), ("Biology textbook", "46.50"), ("Notebooks", "8.00"),
                                      ("Total paid", "78.50"), ("Return by", "30 March 2027"))):
        draw.text((30, 90 + i * 48), what, font=font, fill="black")
        draw.text((390, 90 + i * 48), cost, font=font, fill="black")
    path = n.DEMO / "invoice.png"
    picture.save(path)
    return path


def insert_picture(path):
    n.post(n.manager(), 0x0111, I["PICTURE"], 0)
    time.sleep(2.0)
    box = r.one("#32770", wait=5)
    edit = [c for c in n.children(box, "Edit")][-1]
    r.text_of(edit, str(path))
    time.sleep(0.5)
    n.command(1, box, wait=2.0)


def answer(ask, question, scene):
    """Types a question, presses Ask and pictures the window until the answer is there."""
    edit = n.user32.GetDlgItem(ask, QUESTION)
    r.text_of(edit, "")
    r.scene(scene, lambda: ask)
    r.snap(4)
    r.typed(edit, question)
    n.post(ask, 0x0111, ASK, 0)
    end = time.time() + 60
    seen = ""
    while time.time() < end:
        r.snap(wait=0.12)
        seen = n.title_of(n.user32.GetDlgItem(ask, STATE))
        if seen.startswith(("From this note", "Not confirmed", "Worked out", "The closest", "No note")):
            break
    r.snap(20, wait=0.6)
    print(scene, "->", seen)


def main():
    prepare()
    n.start(fresh=False)
    try:
        record()
    finally:
        n.stop()
        r.OUT.mkdir(parents=True, exist_ok=True)
        (r.OUT / "scenes.json").write_text(json.dumps(r.scenes, indent=1))
    for name, info in r.scenes.items():
        print(name, info["frames"], info.get("size"))


def record():
    h = n.manager()
    n.place(h, 1600, 1000)
    r.named(h, I["NEW_TAG"], "Campus")
    r.named(h, I["NEW_GROUP"], "Biology")
    for title, words in (
            ("Exam dates", "Biology exam: Thursday 18 March at 10:30, Room B12.\nChemistry exam: Monday 22 March at 9am."),
            ("Lab group", "Partners: Sam and Priya.\nLab coat and goggles every Tuesday."),
            ("Reading list", "Chapter 4: cell membranes.\nChapter 7: photosynthesis."),
            ("Thesis ideas", "Enzymes and temperature, or light and plant growth.")):
        editor = r.new_page(h, title)
        n.type_text(editor, words)
        time.sleep(0.8)
    r.new_page(h, "Bookshop receipt")
    insert_picture(invoice())
    r.new_page(h, "To do")
    time.sleep(1.5)

    n.command(I["ASK"], wait=1.5)
    ask = r.one("NotedAskWindow")
    # the AI is started and the picture read before the camera runs: the video shows a warm start
    edit = n.user32.GetDlgItem(ask, QUESTION)
    r.text_of(edit, "Who is in my lab group?")
    n.post(ask, 0x0111, ASK, 0)
    time.sleep(20)
    n.post(ask, 0x0010, 0, 0)  # closed and opened again: an empty window
    time.sleep(1.0)
    n.command(I["ASK"], wait=1.5)
    ask = r.one("NotedAskWindow")

    r.scene("start", lambda: ask)
    r.snap(1)
    answer(ask, "When is my biology exam?", "ask")
    r.scene("open", lambda: h)
    r.snap(6)
    n.post(ask, 0x0111, SOURCE, n.user32.GetDlgItem(ask, SOURCE))
    for _ in range(14):
        r.snap(wait=0.12)
    r.snap(10, wait=0.5)
    answer(ask, "How much did I pay at the bookshop?", "picture")
    r.scene("invoice", lambda: h)
    n.post(ask, 0x0111, SOURCE, n.user32.GetDlgItem(ask, SOURCE))
    r.snap(6, wait=1.5)


if __name__ == "__main__":
    main()
