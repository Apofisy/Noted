"""Composes the background music with ACE-Step 1.5 (MIT), on this PC's graphics card.

    cd ../Noted-extras/Noted-tools/music && uv run python ../../../Noted-test/scripts/video/music.py
"""
import pathlib
import shutil
import sys

import truststore

truststore.inject_into_ssl()  # trust what Windows trusts (some antivirus programs inspect HTTPS)

ROOT = pathlib.Path(__file__).resolve().parents[2]
MUSIC = ROOT.parent / "Noted-extras" / "Noted-tools" / "music"
OUT = ROOT.parent / "Noted-extras" / "Noted-tools" / "video" / "public" / "music"
sys.path.insert(0, str(MUSIC))

from acestep.handler import AceStepHandler
from acestep.inference import GenerationConfig, GenerationParams, generate_music
from acestep.llm_inference import LLMHandler


def main():
    dit, llm = AceStepHandler(), LLMHandler()
    message, ok = dit.initialize_service(project_root=str(MUSIC), config_path="acestep-v15-turbo", device="cuda")
    print(message)
    if not ok:
        sys.exit(1)
    OUT.mkdir(parents=True, exist_ok=True)
    moods = {
        "bright": "uplifting instrumental for a product video, warm acoustic guitar, light piano, soft claps, "
                  "gentle bass, optimistic, clean studio mix, no vocals",
        "calm": "modern minimal instrumental, felt piano, warm synth pads, soft rhythmic pulse, inspiring, "
                "understated background music, no vocals",
    }
    for name, caption in moods.items():
        params = GenerationParams(task_type="text2music", caption=caption, lyrics="[Instrumental]",
                                  instrumental=True, bpm=100, duration=150, inference_steps=8, seed=7,
                                  thinking=False)
        config = GenerationConfig(batch_size=1, audio_format="wav", use_random_seed=False, seeds=[7])
        result = generate_music(dit, llm, params, config, save_dir=str(OUT / "raw"))
        if not result.success:
            sys.exit(f"{name}: {result.error}")
        shutil.copy2(result.audios[0]["path"], OUT / f"{name}.wav")
        print("made", name)


if __name__ == "__main__":
    main()
