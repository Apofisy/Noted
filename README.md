<div align="center">

<img src="https://raw.githubusercontent.com/Apofisy/Noted/main/docs/logo.png" alt="Noted logo" width="96">

# Noted

**Sticky notes and a notebook for Windows. Free, open source, no account.**

For people who want quick notes on the desktop and a real notebook behind them, kept on their own PC. Coming from OneNote? Bring your notebooks with you.

[**Download**](https://github.com/Apofisy/Noted/releases/latest) &nbsp;·&nbsp; [Website](https://apofisy.github.io/Noted/) &nbsp;·&nbsp; [What's new](https://github.com/Apofisy/Noted/blob/main/CHANGELOG.md) &nbsp;·&nbsp; [Roadmap](https://github.com/Apofisy/Noted/blob/main/ROADMAP.md) &nbsp;·&nbsp; [Questions and ideas](https://github.com/Apofisy/Noted/discussions)

<img src="https://raw.githubusercontent.com/Apofisy/Noted/main/docs/screenshots/lists-demo.gif" alt="Lists and to-dos formatting themselves while typing" width="90%">

<a href="https://apofisy.github.io/Noted/#tour"><img src="https://raw.githubusercontent.com/Apofisy/Noted/main/docs/video/poster.jpg" alt="Watch the two-minute tour of Noted" width="90%"></a>

▶ [Watch the two-minute tour](https://apofisy.github.io/Noted/#tour)

</div>

## Features

| | |
|---|---|
| 📓 **Notebook** | Organise pages into branches and groups, link them with `[[links]]`, search everything |
| 💬 **Ask your notes** | Ask a question and get an answer from your own notes, by an AI that runs on your PC (optional download) |
| 🔤 **Picture text** | Copy the words out of a screenshot or photo |
| 📌 **Sticky notes** | Pop any page out onto your desktop |
| ✅ **Lists and to-dos** | Numbered, lettered, bulleted and checklists that format as you type |
| 📊 **Tables** | Merge, split and colour cells; import from and export to Excel or CSV |
| 🎨 **Drawing board** | A Paint-style editor with layers, shapes, selections and text |
| ⏰ **Reminders** | One-off or repeating |
| 🔒 **Locked notes** | Password protected, encrypted with AES-256 |
| 💾 **Safe** | Automatic backups, version history and a Trash |
| 🎞️ **GIFs** | Draw on a GIF while it plays, or edit it frame by frame |
| 📥 **OneNote import** | Bring your notebooks with you, with drawings and attached files |
| 🌍 **9 languages** | English, Deutsch, Español, Français, Italiano, Português, 简体中文, हिन्दी, Polski |

## Screenshots

<p align="center">
  <img src="https://raw.githubusercontent.com/Apofisy/Noted/main/docs/screenshots/main-window.png" alt="Noted's main window with a page about a weekend trip" width="90%">
</p>
<p align="center">
  <img src="https://raw.githubusercontent.com/Apofisy/Noted/main/docs/screenshots/sticky-note.png" alt="A page popped out as a sticky note" width="37%">
  <img src="https://raw.githubusercontent.com/Apofisy/Noted/main/docs/screenshots/drawing-board.png" alt="The Drawing board editing a picture from a note" width="54%">
</p>

## Install

Get it from the [latest release](https://github.com/Apofisy/Noted/releases/latest). Windows 10 or later. About 7 MB to download, about 13 MB installed. The AI for Ask your notes is separate, see below.

- **[Noted-Setup.exe](https://github.com/Apofisy/Noted/releases/latest/download/Noted-Setup.exe)** installs Noted for your user. No administrator needed.
- **[Noted-Portable.exe](https://github.com/Apofisy/Noted/releases/latest/download/Noted-Portable.exe)** runs without installing and keeps your notes in a `Noted-Data` folder beside it.

> [!NOTE]
> Noted is not code-signed yet, so Windows may say "Windows protected your PC". Click **More info**, then **Run anyway**. Every release lists SHA-256 checksums so you can verify your download.

## Your notes stay yours

Everything is stored on your PC, in `%APPDATA%\Noted` (or `Noted-Data` for the portable version). Nothing is uploaded and there is nothing to sign up for.

## Ask your notes

The AI is not part of Noted's download. Get it under **File > Settings > Ask your notes**, if you want it:

- about 3.1 GB to download, plus 0.7 GB to read the words in pictures
- recommended: a PC with 8 GB of memory or more
- no graphics card needed, though one makes answers faster

It is downloaded from Hugging Face and GitHub, and then runs on your PC. Each answer names the pages it came from, so you can check the details in one click.

Forgot the password of your locked notes? Use your recovery code (**Review > Forgot password?**). Without the password or the recovery code, locked notes cannot be opened, so keep the code somewhere safe.

## Contributing

Found a bug or want a feature? [Open an issue](https://github.com/Apofisy/Noted/issues/new/choose). To build Noted yourself, see [BUILDING.md](https://github.com/Apofisy/Noted/blob/main/BUILDING.md).

## Licence and credits

[GPL-3.0](https://github.com/Apofisy/Noted/blob/main/LICENSE). Made by **Apofisy**; the code was written with AI help (Claude, by Anthropic). Pictures and sounds are credited in [NOTICE.md](https://github.com/Apofisy/Noted/blob/main/NOTICE.md).

Noted is an independent project, inspired by [Zhorn Stickies](https://www.zhornsoftware.co.uk/stickies/). It uses none of its code or assets.
