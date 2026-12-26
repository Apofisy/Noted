"""Turns the recordings into the pictures and short silent clips of the help pages.

    python scripts/video/media.py            into ../Noted-extras/Noted-tools/preview, to be looked at first
    python scripts/video/media.py --publish  into docs, the real site

Before it: record.py, record_pins.py, record_more.py and record_help.py. After it: scripts/make-help.py.
"""
import json
import pathlib
import subprocess
import sys

from PIL import Image, ImageDraw, ImageFont

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from build import PUBLIC, ROOT, ffmpeg  # noqa: E402

DOCS = ROOT / "docs" if "--publish" in sys.argv else ROOT.parent / "Noted-extras" / "Noted-tools" / "preview"
OUT = DOCS / "help" / "media"
TEAL = (31, 143, 128)

# clip name: (recorded scene, part of the window as left, top, width, height; pictures per second)
CLIPS = {
    "lists-clip": ("lists", (560, 170, 1026, 640), 14),
    "table-clip": ("table", (560, 170, 1026, 640), 9),
    "code-clip": ("code", None, 10),
    "shapes-clip": ("shapes", (320, 260, 1266, 700), 12),
    "board-clip": ("board", None, 14),
    "search-clip": ("search", (0, 0, 1100, 620), 8),
}


def clip(name, scene, crop, rate):
    frames = PUBLIC / "rec" / scene
    cut = f"crop={crop[2]}:{crop[3]}:{crop[0]}:{crop[1]}," if crop else ""
    even = "scale='min(1000,iw)':-2,crop=trunc(iw/2)*2:trunc(ih/2)*2"
    # the last picture stays for two seconds before the clip starts again
    subprocess.run([ffmpeg(), "-y", "-loglevel", "error", "-framerate", str(rate), "-i", str(frames / "%04d.png"),
                    "-vf", f"{cut}{even},tpad=stop_mode=clone:stop_duration=2,fps=24", "-c:v", "libx264",
                    "-pix_fmt", "yuv420p", "-crf", "24", "-movflags", "+faststart", str(OUT / f"{name}.mp4")],
                   check=True)
    subprocess.run([ffmpeg(), "-y", "-loglevel", "error", "-sseof", "-0.5", "-i", str(OUT / f"{name}.mp4"),
                    "-frames:v", "1", "-update", "1", "-q:v", "3", str(OUT / f"{name}.jpg")], check=True)


def still(name, picture):
    picture.thumbnail((1200, 1000), Image.LANCZOS)
    picture.save(OUT / f"{name}.png", optimize=True)


def usb():
    """A USB stick with a sticky note on it, the same drawing as on the main page."""
    s = 4  # drawn large, then shrunk, for smooth edges
    picture = Image.new("RGB", (360 * s, 260 * s), (255, 255, 255))
    draw = ImageDraw.Draw(picture)

    def box(x, y, w, h, colour, r=0):
        draw.rounded_rectangle([x * s, y * s, (x + w) * s, (y + h) * s], r * s, fill=colour)

    box(30, 92, 80, 76, "#b9c4c9", 6)
    box(46, 108, 16, 14, "#5d6b73")
    box(46, 138, 16, 14, "#5d6b73")
    box(100, 72, 230, 116, "#1f8f80", 26)
    draw.ellipse([292 * s, 120 * s, 312 * s, 140 * s], fill="#0c4a43")
    box(150, 62, 112, 136, "#ffe77a")
    for y, length in ((96, 80), (122, 80), (148, 52)):
        box(166, y, length, 6, "#14222b", 3)
    still("usb", picture.rotate(14, resample=Image.BICUBIC, fillcolor=(255, 255, 255)).resize((480, 347), Image.LANCZOS))


# raw recordings that help_pictures() frames itself, or that no page uses
RAW = {"file-tab", "import-menu", "installer", "gif-menu", "gif-frames", "recovery-code",
       "forgot-password-prompt", "password-set", "trash"}
RED = (217, 45, 32)
FONTS = "C:/Windows/Fonts/"


def help_pictures():
    """The pictures made by record_help.py, each framed for its page."""
    more = PUBLIC / "more"

    def load(name):
        return Image.open(more / f"{name}.png").convert("RGB")

    def marked(picture, box):
        ImageDraw.Draw(picture).rounded_rectangle(box, 8, outline=RED, width=3)
        return picture

    ribbon = load("file-tab").crop((0, 31, 830, 163))
    for name, box in (("print-button", (168, 50, 216, 106)), ("share-buttons", (162, 46, 360, 128)),
                      ("backup-buttons", (370, 46, 572, 128)), ("start-and-exit", (580, 45, 815, 67))):
        still(name, marked(ribbon.copy(), box))

    menu = load("import-menu")
    for name, box in (("import-menu", (93, 144, 447, 189)), ("import-onenote", (96, 169, 446, 189))):
        picture = load("file-tab").crop((0, 31, 830, 251))
        picture.paste(menu, (90, 141))
        still(name, marked(picture, box))

    installer = load("installer")  # the account name in the folder is replaced by a neutral one
    draw = ImageDraw.Draw(installer)
    draw.rectangle((300, 256, 652, 282), fill=installer.getpixel((640, 268)))
    draw.text((304, 268), r"C:\Users\You\AppData\Local\Programs\Noted", fill=(235, 238, 245),
              font=ImageFont.truetype(FONTS + "segoeui.ttf", 14), anchor="lm")
    still("installer", installer)

    still("gif-menu", load("gif-menu").crop((600, 215, 1180, 705)))
    still("gif-frames", load("gif-frames"))
    still("trash", load("trash"))
    still("recovery-code", load("recovery-code"))
    still("forgot-password", load("forgot-password-prompt"))
    smartscreen()


def smartscreen():
    """A drawing of the two clicks, not a picture of Windows itself."""
    s = 2
    picture = Image.new("RGB", (900 * s, 330 * s), (255, 255, 255))
    draw = ImageDraw.Draw(picture)

    def font(size, bold=False):
        return ImageFont.truetype(FONTS + ("segoeuib.ttf" if bold else "segoeui.ttf"), size * s)

    def text(x, y, words, size=17, colour="white", bold=False):
        draw.text((x * s, y * s), words, fill=colour, font=font(size, bold))

    for step, x in enumerate((20, 465)):
        draw.rounded_rectangle([x * s, 50 * s, (x + 415) * s, 310 * s], 8 * s, fill="#0a5cad")
        text(x, 10, "1.  Click More info" if step == 0 else "2.  Click Run anyway", 19, "#14222b", True)
        text(x + 24, 72, "Windows protected your PC", 22)
        text(x + 24, 118, "SmartScreen stopped an app it does not know.", 15)
    text(44, 160, "More info", 16, "white", True)
    draw.line([44 * s, 184 * s, 118 * s, 184 * s], fill="white", width=2 * s)
    draw.rounded_rectangle([34 * s, 152 * s, 132 * s, 192 * s], 8 * s, outline="#ffe77a", width=3 * s)
    text(489, 160, "App:  Noted-Setup.exe", 15)
    text(489, 186, "Publisher:  Unknown publisher", 15)
    for x, words in ((640, "Run anyway"), (758, "Don't run")):
        draw.rectangle([x * s, 252 * s, (x + 108) * s, 288 * s], fill="#d6d9dc")
        text(x + 15, 259, words, 15, "#14222b")
    draw.rounded_rectangle([632 * s, 244 * s, 756 * s, 296 * s], 8 * s, outline="#ffe77a", width=3 * s)
    still("smartscreen", picture.resize((900, 330), Image.LANCZOS))


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    for name, (scene, crop, rate) in CLIPS.items():
        clip(name, scene, crop, rate)

    for path in (PUBLIC / "more").glob("*.png"):
        if path.stem in RAW:
            continue
        picture = Image.open(path).convert("RGB")
        if path.stem.startswith("tab-"):
            picture = picture.crop((0, 0, 1000, 168))  # the tab and its buttons
        still(path.stem.replace("_", "-"), picture)

    recorded = json.loads((PUBLIC / "rec" / "scenes.json").read_text())

    def last(scene):
        return Image.open(PUBLIC / "rec" / scene / f"{recorded[scene]['frames']:04d}.png").convert("RGB")

    for scene in ("overview", "table", "inserted", "dark", "emoji", "tablegrid"):
        still(scene, last(scene))

    notes = [last(f"pin{i}") for i in (1, 2, 3)]
    desk = Image.new("RGB", (sum(p.width for p in notes) + 100, max(p.height for p in notes) + 60), TEAL)
    x = 25
    for note in notes:
        desk.paste(note, (x, 30))
        x += note.width + 25
    still("desktop", desk)
    usb()
    help_pictures()
    print(len(list(OUT.iterdir())), "files in", OUT)


if __name__ == "__main__":
    main()
