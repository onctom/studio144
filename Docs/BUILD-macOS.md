# Building Studio144 on macOS

Studio144 is a native macOS **desktop application** (not an audio plug-in). On
macOS it builds as a universal application bundle for Apple Silicon and Intel
Macs (`arm64;x86_64`) with a minimum deployment target of macOS 11.0, and it
hosts VST3 and Audio Unit (AU) plug-ins.

## Prerequisites

| Tool | Minimum | Notes |
| --- | --- | --- |
| macOS | 11.0 | Big Sur or newer |
| Xcode Command Line Tools | Xcode 14+ | Provides Apple Clang and the macOS SDK |
| CMake | 3.22 | 3.25+ recommended |
| Ninja | any | Required by the `release` / `dev` / `preview` presets |
| Git | any | Only needed for the automatic JUCE download |
| JUCE | 9.0.7 | Local checkout or automatic FetchContent |

## Install the tools

```bash
# Compiler and SDK
xcode-select --install

# CMake and Ninja (Homebrew)
brew install cmake ninja

# Verify
cmake --version
ninja --version
clang++ --version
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

> JUCE 9 is dual-licensed under AGPLv3 and a commercial JUCE licence. Review
> the JUCE licence before distributing binaries.

## Build with the helper script

```bash
# Universal release application
./Scripts/build-macos.sh

# Debug app + engine tests + preview renderer, then run ctest
./Scripts/build-macos.sh dev

# Release app + tests + preview renderer
./Scripts/build-macos.sh preview

# Xcode project, built in Debug
./Scripts/build-macos.sh xcode
```

The script exports `JUCE_DIR="$HOME/JUCE"` automatically when that directory
exists.

## Build with CMake presets directly

```bash
# Universal release build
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

# Xcode project
JUCE_DIR=~/JUCE cmake --preset xcode
cmake --build --preset xcode --parallel
```

After configuring the `xcode` preset, open `build/xcode/Studio144.xcodeproj`
to edit, run and debug from Xcode. Pick the `Studio144` scheme (or
`Studio144Tests` for the test executable).

### Building only one architecture

To speed up local development you can override the universal list:

```bash
cmake --preset release -DCMAKE_OSX_ARCHITECTURES=arm64
```

or use `x86_64` on an Intel Mac. Re-configure without the override before
producing a universal release. If you change architectures after a previous
configure, delete the build directory first so CMake starts clean.

## Artefacts

| Preset | Artefact | Path |
| --- | --- | --- |
| `release` | Application | `build/release/Studio144_artefacts/Release/Studio144.app` |
| `dev` | Application | `build/dev/Studio144_artefacts/Debug/Studio144.app` |
| `dev` | Tests | `build/dev/Studio144Tests_artefacts/Debug/Studio144Tests` |
| `dev` | Preview tool | `build/dev/Studio144Preview_artefacts/Debug/Studio144Preview` |
| `preview` | Application | `build/preview/Studio144_artefacts/Release/Studio144.app` |

For the Xcode preset, artefacts live under `build/xcode/<target>_artefacts/Debug/`.

Verify the universal architectures with:

```bash
lipo -info build/release/Studio144_artefacts/Release/Studio144.app/Contents/MacOS/Studio144
```

## Running from the build tree

```bash
open build/release/Studio144_artefacts/Release/Studio144.app
```

On first launch Studio144 scans the standard VST3 and AU plug-in folders in the
background and opens **SETTINGS** so you can pick your audio and MIDI
interfaces. On first use macOS asks for microphone/input permission; the app
declares its usage string for recording from your audio interface inputs.

## Running the tests

```bash
ctest --preset dev --output-on-failure
```

or directly:

```bash
./build/dev/Studio144Tests_artefacts/Debug/Studio144Tests
```

The engine tests run without an audio device and exit non-zero if any check
fails.

## Rendering the interface

From the repository root:

```bash
./build/dev/Studio144Preview_artefacts/Debug/Studio144Preview \
    --out Docs/screenshot.png --scale 2 --no-plugins
```

Options: `--out <file.png>` (default `Docs/screenshot.png`), `--scale <0.5..4>`,
`--no-plugins`. Without `--no-plugins` the tool scans installed VST3 plug-ins
and loads matching ones for the screenshot. macOS desktop sessions have a
window server, so the tool renders directly from the repository root.

## Installing the application

Copy the application bundle to `/Applications` or `~/Applications` and launch
it from Finder:

```bash
cp -R build/release/Studio144_artefacts/Release/Studio144.app /Applications/
```

No plug-in bundle is installed: Studio144 is the host, and VST3 plug-ins live
in `~/Library/Audio/Plug-Ins/VST3` or `/Library/Audio/Plug-Ins/VST3`, while AU
plug-ins live in `~/Library/Audio/Plug-Ins/Components` or
`/Library/Audio/Plug-Ins/Components`.

## Code signing and notarisation

Local development builds are ad-hoc signed and work on the machine that built
them. If you download a pre-built application through a browser, macOS may
attach a quarantine flag; you can clear it for local testing:

```bash
xattr -dr com.apple.quarantine /Applications/Studio144.app
```

For distribution, sign the bundle with a Developer ID Application certificate,
enable the hardened runtime and notarise the archive.

## Troubleshooting

**`xcrun: error: invalid active developer path`.**  
Run `xcode-select --install` and make sure the command completes.

**CMake cannot find a generator named Ninja.**  
Install Ninja with `brew install ninja`. Alternatively use the `xcode` preset,
which uses the Xcode generator and does not need Ninja.

**The application is blocked by Gatekeeper.**  
Unsigned builds downloaded from the internet are quarantined. Build locally,
remove the quarantine attribute for testing (see above), or sign and notarise
the bundle for distribution.

**No audio in the application.**  
Open **SETTINGS** and pick an input/output device, sample rate and buffer size.
Check macOS Privacy & Security has granted input access to Studio144, and that
the chosen input channels are enabled.

**Plug-ins are not listed.**  
Studio144 hosts 64-bit VST3 and AU plug-ins. Confirm the plug-in is installed
in the user or system plug-in folder, run `auval -a` to check AU components,
then use **PLUG-INS** to rescan the library.
