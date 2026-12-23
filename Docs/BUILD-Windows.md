# Building Studio144 on Windows

Studio144 is a native 64-bit Windows **desktop application** (not an audio
plug-in), built with MSVC (Visual Studio 2022) and CMake. It hosts VST3
plug-ins.

## Prerequisites

| Tool | Minimum | Notes |
| --- | --- | --- |
| Windows | 10 / 11 (64-bit) | |
| Visual Studio 2022 | 17.x | Build Tools are sufficient; install the **Desktop development with C++** workload |
| Windows SDK | 10.0.19041 or newer | Included with the C++ workload |
| CMake | 3.22 | 3.25+ recommended; the copy bundled with Visual Studio also works |
| Ninja | any | Needed for the `release`, `dev` and `preview` presets |
| Git | any | Only needed for the automatic JUCE download |
| JUCE | 9.0.7 | Local checkout or automatic FetchContent |

### Installing the compiler toolchain

1. Download **Visual Studio 2022 Build Tools** (or Visual Studio 2022
   Community) from <https://visualstudio.microsoft.com/downloads/>.
2. In the installer, check **Desktop development with C++**. Make sure it
   includes:
   - MSVC v143 x64/x86 build tools
   - Windows 11 SDK (or Windows 10 SDK)
   - C++ CMake tools for Windows (optional if you install CMake separately)
3. Install **CMake** and **Ninja** with one of:

   ```powershell
   winget install Kitware.CMake
   winget install Ninja-build.Ninja
   ```

   or with Chocolatey:

   ```powershell
   choco install cmake ninja -y
   ```

4. Install Git from <https://git-scm.com/download/win> or with
   `winget install Git.Git`.

Open a new **Developer PowerShell for VS 2022** (or an *x64 Native Tools
Command Prompt for VS 2022*) after installing so that `cl`, `cmake` and
`ninja` are on `PATH`:

```powershell
cl
cmake --version
ninja --version
```

## Getting JUCE

The build looks for JUCE in this order:

1. `JUCE_DIR` (environment or CMake cache variable)
2. `%USERPROFILE%\JUCE\CMakeLists.txt`
3. GitHub (`juce-framework/JUCE`, tag `9.0.7`) through CMake `FetchContent`

To use a local checkout (recommended, and required for offline builds):

```powershell
git clone --branch 9.0.7 --depth 1 https://github.com/juce-framework/JUCE.git "$HOME\JUCE"
```

> JUCE 9 is dual-licensed under AGPLv3 and a commercial JUCE licence. Review
> the JUCE licence before distributing binaries.

## Build with the helper script

From a Developer PowerShell for Visual Studio, in the repository root:

```powershell
# Release application with Ninja - default
.\Scripts\build-windows.ps1

# Debug app + engine tests + preview renderer, then run ctest
.\Scripts\build-windows.ps1 -Preset dev

# Release app + tests + preview renderer
.\Scripts\build-windows.ps1 -Preset preview

# Visual Studio 17 2022 solution, Release configuration
.\Scripts\build-windows.ps1 -Preset windows

# Point at a JUCE checkout in a custom location
.\Scripts\build-windows.ps1 -Preset release -JuceDir C:\JUCE
```

If script execution is disabled on your machine, either run
`Set-ExecutionPolicy -Scope Process Bypass` in the current PowerShell session
or invoke `cmake` directly as shown below.

## Build with CMake presets directly

```powershell
# Release (Ninja + MSVC)
$env:JUCE_DIR = "$HOME\JUCE"
cmake --preset release
cmake --build --preset release --parallel

# Debug + preview + tests
$env:JUCE_DIR = "$HOME\JUCE"
cmake --preset dev
cmake --build --preset dev --parallel
ctest --preset dev --output-on-failure

# Release + preview + tests
$env:JUCE_DIR = "$HOME\JUCE"
cmake --preset preview
cmake --build --preset preview --parallel
ctest --preset preview --output-on-failure

# Visual Studio 2022 solution
cmake --preset windows
cmake --build --preset windows --parallel
```

After configuring the `windows` preset, open `build\windows\Studio144.sln` in
Visual Studio to build and debug from the IDE. Pick `Studio144` as the startup
project.

### Note on PowerShell environment variables

`$env:JUCE_DIR = "C:\JUCE"` sets the variable only for the current PowerShell
session. To persist it:

```powershell
[Environment]::SetEnvironmentVariable("JUCE_DIR", "C:\JUCE", "User")
```

The presets and scripts fall back to `%USERPROFILE%\JUCE` when `JUCE_DIR` is
not set.

## Artefacts

| Preset | Artefact | Path |
| --- | --- | --- |
| `release` | Application | `build\release\Studio144_artefacts\Release\Studio144.exe` |
| `dev` | Application | `build\dev\Studio144_artefacts\Debug\Studio144.exe` |
| `dev` | Tests | `build\dev\Studio144Tests_artefacts\Debug\Studio144Tests.exe` |
| `dev` | Preview tool | `build\dev\Studio144Preview_artefacts\Debug\Studio144Preview.exe` |
| `preview` | Application | `build\preview\Studio144_artefacts\Release\Studio144.exe` |
| `windows` | Application | `build\windows\Studio144_artefacts\Release\Studio144.exe` |

## Running from the build tree

```powershell
.\build\release\Studio144_artefacts\Release\Studio144.exe
```

On first launch Studio144 scans the standard VST3 plug-in folder
(`C:\Program Files\Common Files\VST3`) in the background and opens
**SETTINGS** so you can pick your audio and MIDI interfaces.

## Running the tests

```powershell
ctest --preset dev --output-on-failure
```

or directly:

```powershell
.\build\dev\Studio144Tests_artefacts\Debug\Studio144Tests.exe
```

The engine tests run without an audio device and exit non-zero if any check
fails.

## Rendering the interface

Windows desktop sessions have a window station, so the preview tool renders
directly from the repository root:

```powershell
.\build\dev\Studio144Preview_artefacts\Debug\Studio144Preview.exe `
    --out Docs\screenshot.png --scale 2 --no-plugins
```

Options: `--out <file.png>` (default `Docs\screenshot.png`), `--scale <0.5..4>`,
`--no-plugins`. Without `--no-plugins` the tool scans installed VST3 plug-ins
and loads matching ones for the screenshot.

## Installing the application

Studio144 is portable: copy the built executable to a convenient folder and
create a shortcut to it, or copy it to `C:\Program Files\Studio144\`:

```powershell
Copy-Item `
    "build\release\Studio144_artefacts\Release\Studio144.exe" `
    "C:\Program Files\Studio144\" -Force
```

No plug-in bundle is installed: Studio144 is the host, and VST3 plug-ins are
discovered from `C:\Program Files\Common Files\VST3` and the per-user VST3
folders.

## Troubleshooting

**`cl` is not recognized.**  
Open a **Developer PowerShell for VS 2022** (not a plain PowerShell window).
You can also use the *x64 Native Tools Command Prompt for VS 2022* and run the
commands from there.

**`cmake --preset release` says the Ninja generator was not found.**  
Install Ninja and make sure it is on `PATH` (`where.exe ninja`). Alternatively
use `cmake --preset windows`, which uses the Visual Studio 17 2022 generator.

**CMake fails while downloading JUCE (FetchContent).**  
Configure behind a proxy, or clone JUCE manually and set `JUCE_DIR`:

```powershell
git clone --branch 9.0.7 --depth 1 https://github.com/juce-framework/JUCE.git C:\JUCE
.\Scripts\build-windows.ps1 -Preset release -JuceDir C:\JUCE
```

**The test or preview executable fails to start with a missing DLL.**  
Run it from the Developer PowerShell so the MSVC runtime and JUCE runtime DLLs
are on `PATH`, or run `ctest --preset dev --output-on-failure`, which sets the
working directory and environment correctly.

**No audio in the application.**  
Open **SETTINGS** and pick an input/output device, sample rate and buffer size.
Check Windows Privacy & Security allows microphone/input access to desktop
apps, and that the chosen input channels are enabled.

**Plug-ins are not listed.**  
Studio144 hosts 64-bit VST3 plug-ins only. Confirm the plug-in is installed in
a standard VST3 folder, restart or rescan via **PLUG-INS**, and check the host
is 64-bit.
