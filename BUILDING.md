# Building Noted

## Requirements

- Windows 10 or later
- CMake 3.20+
- Visual Studio 2022 or its Build Tools, with C and C++

MinGW-w64 was supported early on but has not been tested recently.

## Build

```powershell
cmake -S . -B build
```

```powershell
cmake --build build --config Release
```

The programs appear in `build\Release`: `Noted.exe`, `Noted-Portable.exe` and `Noted-Setup.exe`. To build all three and copy them into `dist\`, run `scripts\build-release.ps1`.

Some antivirus programs remove a freshly built, unsigned `.exe`. If one disappears right after linking, that is the likely cause.

## Tests

```powershell
cmake --build build --config Release --target NotedTests
```

```powershell
ctest --test-dir build -C Release
```

The tests cover the password lock, the notes file, shapes, pixel tools and link finding. The interface is tested by hand.

## Where things are

| Path | What it is |
|---|---|
| `src\main.c` | The main program |
| `src\sketch.cpp` | Drawing board and GIF editor (GDI+) |
| `src\ribbon_draw.cpp` | Ribbon drawing (Direct2D / DirectWrite) |
| `src\note_lock.c` | Encryption of locked notes (Windows CNG) |
| `src\i18n.c`, `assets\lang\` | Translations |
| `src\setup.c` | The installer |
| `tests\` | Automated tests |
| `docs\` | The website (GitHub Pages) |

## Signing

`scripts\sign.ps1` signs everything in `dist\` if you have a code-signing certificate (or `-SelfSigned` for a local test one).

## Releasing an update

Noted only installs an update signed with the release key. Make the key once with `NotedSign keygen <key file> src\update_key.h` and keep the key file outside the project. For each release, run
`NotedSign sign <key file> dist\Noted-Setup.exe <version> update.txt`, then publish it under the tag `v<version>` with
`Noted-Setup.exe`, `Noted-Portable.exe` and `update.txt` attached.
