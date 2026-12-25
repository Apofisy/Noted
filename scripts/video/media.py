"""Turns the recordings into the pictures and short silent clips of the help pages.

    python scripts/video/media.py            into ../Noted-tools/preview, to be looked at first
    python scripts/video/media.py --publish  into docs, the real site

Before it: record.py, record_pins.py and record_more.py. After it: scripts/make-help.py.
"""
import json
import pathlib
import subprocess
import sys

from PIL import Image, ImageDraw

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from build import PUBLIC, ROOT, ffmpeg  # noqa: E402

DOCS = ROOT / "docs" if "--publish" in sys.argv else ROOT.parent / "Noted-tools" / "preview"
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


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    for name, (scene, crop, rate) in CLIPS.items():
        clip(name, scene, crop, rate)

    for path in (PUBLIC / "more").glob("*.png"):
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
    print(len(list(OUT.iterdir())), "files in", OUT)


if __name__ == "__main__":
    main()
