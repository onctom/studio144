# Building Studio144 on Linux

Studio144 is a **desktop application** (a four-track cassette-workstation-style
recorder and VST3 plug-in host), not an audio plug-in. On Linux it builds as a
native x86-64 executable and hosts 64-bit VST3 plug-ins.

## Prerequisites

Tested on Ubuntu 24.04 / Debian 13, but any recent distribution with a C++20
compiler works.

| Tool | Minimum | Notes |
| --- | --- | --- |
| CMake | 3.22 | 3.25+ recommended |
| Ninja | any | Used by all Linux presets |
| GCC or Clang | GCC 11+ / Clang 14+ | C++20 support required |
| Git | any | Only needed for the automatic JUCE download |
| JUCE | 9.0.7 | Local checkout or automatic FetchContent |
| `pkg-config` | any | Find packages during configure |

### Ubuntu / Debian

```bash
sudo apt-get update
sudo apt-get install -y --no-install-recommends \
    build-essential cmake ninja-build git pkg-config \
    libasound2-dev libfreetype6-dev libfontconfig1-dev \
    libx11-dev libxcomposite-dev libxcursor-dev libxext-dev \
    libxinerama-dev libxrandr-dev libxrender-dev libglu1-mesa-dev
```

Running the application and the interface preview needs an X11 or Wayland
desktop session; on a headless machine or CI runner install `xvfb` and use
`xvfb-run -a`. The engine tests run without a display or audio device.

### Fedora

```bash
sudo dnf install -y gcc-c++ cmake ninja-build git pkgconf-pkg-config \
    alsa-lib-devel freetype-devel fontconfig-devel \
    libX11-devel libXcomposite-devel libXcursor-devel libXext-devel \
    libXinerama-devel libXrandr-devel libXrender-devel mesa-libGLU-devel
```

### Arch Linux

```bash
sudo pacman -S --needed base-devel cmake ninja git pkgconf \
    alsa-lib freetype2 fontconfig libx11 libxcomposite libxcursor \
    libxext libxinerama libxrandr libxrender glu
```

## Getting JUCE

The build looks for JUCE in this order:

1. `JUCE_DIR` (environment or CMake cache variable)
2. `~/JUCE/CMakeLists.txt`
3. GitHub (`juce-framework/JUCE`, tag `9.0.7`) through CMake `FetchContent`

To use a local checkout (recommended, and required for offline builds):

```bash
git clone --branch 9.0.7 --depth 1 https://github.com/juce-framework/JUCE.git ~/JUCE
```

The first configure compiles JUCE's `juceaide` helper, which takes a minute or
two. Later configures are fast.

During configure on Linux, Studio144 applies a small compatibility patch to the
JUCE source tree (`modules/juce_gui_basics/native/juce_DragAndDrop_linux.cpp`).
JUCE 9.0.7 rejects incoming XDND drags that announce a protocol version above
3, which is what GNOME/GTK file managers use today (version 5); without the
patch the desktop shows the "forbidden" cursor when dragging files over the
window. The patch is idempotent and only touches the version check and the
`XdndFinished` reply.

> JUCE 9 is dual-licensed under AGPLv3 and a commercial JUCE licence. Review
> the JUCE licence before distributing binaries.

## Build with the helper script

```bash
# Release application
./Scripts/build-linux.sh

# Debug application + engine tests + preview renderer, then run ctest
./Scripts/build-linux.sh dev

# Release application + tests + preview renderer
./Scripts/build-linux.sh preview
```

The script exports `JUCE_DIR="$HOME/JUCE"` automatically when that directory
exists. For `dev` and `preview`, it wraps `ctest` with `xvfb-run -a` when no
display is set and `xvfb-run` is available.

## Build with CMake presets directly

```bash
# Release application
JUCE_DIR=~/JUCE cmake --preset release
cmake --build --preset release --parallel

# Debug + preview + tests
JUCE_DIR=~/JUCE cmake --preset dev
cmake --build --preset dev --parallel
ctest --preset dev --output-on-failure

# Release + preview + tests
JUCE_DIR=~/JUCE cmake --preset preview
cmake --build --preset preview --parallel
ctest --preset preview --output-on-failure
```

`JUCE_DIR` may be omitted if JUCE lives in `~/JUCE` or you are happy for CMake
to download it.

## Artefacts

| Preset | Artefact | Path |
| --- | --- | --- |
| `release` | Application | `build/release/Studio144_artefacts/Release/Studio144` |
| `dev` | Application | `build/dev/Studio144_artefacts/Debug/Studio144` |
| `dev` | Tests | `build/dev/Studio144Tests_artefacts/Debug/Studio144Tests` |
| `dev` | Preview tool | `build/dev/Studio144Preview_artefacts/Debug/Studio144Preview` |
| `preview` | Application | `build/preview/Studio144_artefacts/Release/Studio144` |

## Running from the build tree

```bash
./build/release/Studio144_artefacts/Release/Studio144
```

On first launch Studio144 scans the standard VST3 plug-in folder
(`~/.vst3` and `/usr/local/lib/vst3`) in the background and opens **SETTINGS**
so you can pick your audio and MIDI interfaces. Open it from a desktop session
with access to your audio device (ALSA/PulseAudio/PipeWire).

## Running the tests

```bash
ctest --preset dev --output-on-failure
```

or directly:

```bash
./build/dev/Studio144Tests_artefacts/Debug/Studio144Tests
```

The engine tests exercise routing, count-in timing, recording finalisation, EQ,
aux bus, master clamp, MIDI filtering, project editing, plug-in library
rescanning, project save/load and offline mixdown. They exit non-zero if any
check fails.

## Rendering the interface

From the repository root:

```bash
./build/dev/Studio144Preview_artefacts/Debug/Studio144Preview \
    --out Docs/screenshot.png --scale 2 --no-plugins
```

Options: `--out <file.png>` (default `Docs/screenshot.png`), `--scale <0.5..4>`,
`--no-plugins`. Without `--no-plugins` the tool scans installed VST3 plug-ins
and loads matching ones for the screenshot. On a headless machine or CI runner,
prefix the command with `xvfb-run -a`.

## Installing the application

Studio144 is portable: copy the built executable wherever you like, for
example:

```bash
mkdir -p ~/.local/bin
install -m 755 build/release/Studio144_artefacts/Release/Studio144 ~/.local/bin/

# Optional desktop entry (adjust Exec if you moved the binary)
mkdir -p ~/.local/share/applications
cat > ~/.local/share/applications/studio144.desktop <<'EOF'
[Desktop Entry]
Type=Application
Name=Studio144
Exec=/home/USER/.local/bin/Studio144
Terminal=false
Categories=AudioVideo;Audio;
EOF
```

No plug-in bundle is installed: Studio144 is the host, and you place VST3
plug-ins in `~/.vst3` for it to discover.

## Troubleshooting

**`Could NOT find ALSA` or missing X11 headers.**  
Install the development packages listed above. On Debian/Ubuntu the runtime
libraries alone are not enough; the `-dev` packages are required.

**Configure stops while building `juceaide`.**  
Make sure `g++` or `clang++`, `ninja` and `pkg-config` are installed and that
`pkg-config --modversion freetype2` succeeds. You can also pass
`-DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++` to use Clang.

**The application or preview tool fails to open a display.**  
Set `DISPLAY` to a running X server (or `WAYLAND_DISPLAY` to a Wayland
session), or wrap headless commands with `xvfb-run -a`. The engine tests do
not need a display.

**Linker errors about `-lGL` or `-lGLU`.**  
Install `libglu1-mesa-dev` (Debian/Ubuntu) or `mesa-libGLU-devel` (Fedora).

**No audio in the application.**  
Open **SETTINGS** and pick an input/output device, sample rate and buffer size.
Check the desktop session can access ALSA/PulseAudio/PipeWire and that the
chosen input channels are enabled.

**Plug-ins are not listed.**  
Studio144 hosts 64-bit VST3 plug-ins only. Confirm the plug-in is installed in
`~/.vst3` or `/usr/local/lib/vst3`, then use **PLUG-INS** to rescan the
library.
