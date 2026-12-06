# Builds Noted and copies the three programs to the dist folder:
#   Noted-Portable.exe   one file, notes kept in a "Noted-Data" folder next to it
#   Noted-Setup.exe      installer (also uninstalls)
#   Noted.exe            the normal program (what the installer installs)
# Needs CMake and the Visual Studio 2022 Build Tools (or the portable ones in toolchain\).
$root = Split-Path -Parent $PSScriptRoot
$cmake = if (Test-Path "$root\toolchain\cmake\bin\cmake.exe") { "$root\toolchain\cmake\bin\cmake.exe" } else { "cmake" }
& $cmake -S $root -B "$root\build" -G "Visual Studio 17 2022" -A x64
& $cmake --build "$root\build" --config Release
New-Item -ItemType Directory -Force "$root\dist" | Out-Null
foreach ($name in 'Noted-Portable.exe', 'Noted-Setup.exe', 'Noted.exe') {
    $file = "$root\build\Release\$name"
    if (Test-Path $file) { Copy-Item $file "$root\dist\$name" -Force; "copied  $name" }
    else { "MISSING $name (an antivirus may have removed it: allow the build folder and try again)" }
}

