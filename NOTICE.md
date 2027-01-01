# Notices

Noted is free software, released under the GNU General Public License version 3
(see `LICENSE`). Copyright (C) 2026 Apofisy.

This program is distributed in the hope that it will be useful, but WITHOUT ANY
WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A
PARTICULAR PURPOSE. Back up your notes.

## Code

Written by Apofisy with the help of AI (Claude, by Anthropic). Noted uses only
components that come with Windows (Win32, RichEdit, GDI+, Direct2D, DirectWrite,
Windows cryptography). No third-party libraries are built into Noted.

## Pictures and sounds (assets\)

Made by the author with ComfyUI and released under the same licence as the code.

| What | Made with | Model licence |
|------|-----------|---------------|
| Logo, 40 emoji, ribbon icons | Z-Image Turbo | Apache License 2.0 |
| Sounds | Stable Audio 3 Medium | Stability AI Community License |

The Stability AI Community License lets you use the generated sounds freely while
your organisation earns under about USD 1 million a year; above that, Stability AI
asks for an enterprise licence. If you reuse the sounds in something bigger, read:
https://stability.ai/license

## The website's video (docs\video)

The pictures are recordings of Noted with made-up notes. None of the tools below is part of Noted.

| What | Made with | Licence |
|------|-----------|---------|
| Narrator's voice | [Kokoro-82M](https://huggingface.co/hexgrad/Kokoro-82M) | Apache License 2.0 |
| Music | [ACE-Step 1.5](https://github.com/ace-step/ACE-Step-1.5) | MIT |
| Video editing | [Remotion](https://www.remotion.dev) | Remotion License (free for individuals) |

Kokoro was trained partly on recordings shared under Creative Commons Attribution:
Koniwa `tnc` (CC BY 3.0) and SIWIS (CC BY 4.0).

## The AI for Ask your notes

Not part of Noted's download. It is fetched only when you ask for it, and copies are kept on Hugging Face
and GitHub in case the originals move.

| What | Made by | Licence |
|------|---------|---------|
| Engine: [llama.cpp](https://github.com/ggml-org/llama.cpp) b13810 | The ggml authors | MIT |
| Model: [Qwen3.5-4B](https://huggingface.co/ggml-org/Qwen3.5-4B-GGUF), with its picture part | Qwen team, Alibaba | Apache License 2.0 |

## Microsoft Visual C++ files

Noted carries `msvcp140.dll`, `vcruntime140.dll` and `vcruntime140_1.dll`, unchanged from Microsoft's
Visual C++ redistributable files, and puts them beside the AI engine, which needs them. They are
Microsoft's, not under Noted's licence.

## Warning

The programs are not code-signed, so Windows SmartScreen or an antivirus may warn
about them. Download only from the Releases page of this repository, and compare the
SHA-256 listed there with the file you downloaded.
