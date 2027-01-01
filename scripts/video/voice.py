"""Speaks narration.json with Kokoro (Apache 2.0), one sound file per scene.

    ../Noted-extras/Noted-tools/voice/Scripts/python scripts/video/voice.py
"""
import json
import pathlib
import sys

import truststore

truststore.inject_into_ssl()  # trust what Windows trusts (some antivirus programs inspect HTTPS)

import numpy
import soundfile
from kokoro import KPipeline

HERE = pathlib.Path(__file__).resolve().parent
PUBLIC = HERE.parents[2] / "Noted-extras" / "Noted-tools" / "video" / "public"

NAME = sys.argv[1] if len(sys.argv) > 1 else "narration.json"  # ai-narration.json for the AI video
script = json.loads((HERE / NAME).read_text(encoding="utf-8"))
(PUBLIC / "voice").mkdir(parents=True, exist_ok=True)
speak = KPipeline(lang_code="a", repo_id="hexgrad/Kokoro-82M")
for scene in script["scenes"]:
    parts = [numpy.asarray(audio) for _, _, audio in speak(scene["say"], voice=script["voice"], speed=script["speed"])]
    audio = numpy.concatenate(parts)
    soundfile.write(PUBLIC / "voice" / f"{scene['id']}.wav", audio, 24000)
    scene["seconds"] = round(len(audio) / 24000, 2)
    print(scene["id"], scene["seconds"])
(PUBLIC / NAME).write_text(json.dumps(script, indent=1), encoding="utf-8")
print("total", round(sum(s["seconds"] for s in script["scenes"]), 1))
