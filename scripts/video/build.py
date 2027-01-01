"""Builds the tour video from the recordings, the voice and the music.

It goes to ../Noted-extras/Noted-tools/preview/video, to be looked at first. Add --publish to put it in docs/video.

    python scripts/video/build.py                 the whole video
    python scripts/video/build.py --still 400     one frame of it, to check the look
    python scripts/video/build.py --music calm    use the other music track
    python scripts/video/build.py --ai            the "Ask your notes" video (record_ai.py, voice.py ai-narration.json)

Before the first build: record.py then record_pins.py (pictures), voice.py (narration), music.py (music).
The video engine lives in ../Noted-extras/Noted-tools/video (Remotion).
"""
import pathlib
import shutil
import subprocess
import sys

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parents[1]
STUDIO = ROOT.parent / "Noted-extras" / "Noted-tools" / "video"
PUBLIC = STUDIO / "public"


def option(name, default=None):
    return sys.argv[sys.argv.index(name) + 1] if name in sys.argv else default


def ffmpeg():
    """ffmpeg, also when winget installed it and this program was not told where."""
    found = shutil.which("ffmpeg")
    if not found:
        winget = pathlib.Path.home() / "AppData/Local/Microsoft/WinGet/Packages"
        found = next((str(x) for x in winget.glob("Gyan.FFmpeg*/**/ffmpeg.exe")), None)
    if not found:
        sys.exit("ffmpeg was not found")
    return found


def main():
    (STUDIO / "src").mkdir(exist_ok=True)
    # --ai makes the "Ask your notes" video instead of the tour
    jsx, comp, name = ("Ask.jsx", "Ask", "noted-ai") if "--ai" in sys.argv else ("Tour.jsx", "Tour", "noted-tour")
    shutil.copy2(HERE / jsx, STUDIO / "src" / jsx)
    shutil.copy2(HERE / "Students.jsx", STUDIO / "src" / "Students.jsx")  # the opening of the tour
    shutil.copy2(ROOT / "docs" / "logo.png", PUBLIC / "logo.png")
    shutil.copy2(PUBLIC / "music" / f"{option('--music', 'bright')}.wav", PUBLIC / "music" / "music.wav")
    npx = shutil.which("npx")
    env = {**__import__("os").environ, "NODE_OPTIONS": "--use-system-ca"}

    still = option("--still")
    if still:
        subprocess.run([npx, "remotion", "still", f"src/{jsx}", comp, f"out/still-{still}.png", f"--frame={still}"],
                       cwd=STUDIO, env=env, check=True)
        return

    if "--finish" not in sys.argv:  # --finish: only redo the last step, from the last render
        subprocess.run([npx, "remotion", "render", f"src/{jsx}", comp, f"out/{name}.mp4", "--crf=21"],
                       cwd=STUDIO, env=env, check=True)
    out = (ROOT / "docs" if "--publish" in sys.argv else ROOT.parent / "Noted-extras" / "Noted-tools" / "preview") / "video"
    out.mkdir(parents=True, exist_ok=True)
    # --speed 1.1 plays the finished video faster; the voice keeps its pitch
    speed = float(option("--speed", "1"))
    picture = ["-c:v", "copy"] if speed == 1 else ["-vf", f"setpts=PTS/{speed},fps=30", "-c:v", "libx264", "-crf", "21",
                                                    "-pix_fmt", "yuv420p"]
    tempo = "" if speed == 1 else f"atempo={speed},"
    # loudness evened out to the usual level for web video
    subprocess.run([ffmpeg(), "-y", "-loglevel", "error", "-i", str(STUDIO / "out" / f"{name}.mp4"), *picture,
                    "-af", tempo + "loudnorm=I=-16:TP=-1.5:LRA=11", "-c:a", "aac", "-b:a", "160k", "-ar", "48000",
                    "-movflags", "+faststart", str(out / f"{name}.mp4")], check=True)
    subprocess.run([ffmpeg(), "-y", "-loglevel", "error", "-ss", "3" if name != "noted-tour" else "5", "-i", str(out / f"{name}.mp4"),
                    "-frames:v", "1", "-q:v", "3", str(out / ("poster.jpg" if name == "noted-tour" else f"{name}.jpg"))], check=True)
    print("made", out / f"{name}.mp4")


if __name__ == "__main__":
    main()
