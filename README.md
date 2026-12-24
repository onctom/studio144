# Studio144

**Studio144** is a desktop four-track cassette-workstation-style recording application and plug-in host, built with JUCE 9. It revives the hands-on workflow of a vintage four-track tape machine — four strips, two-band tone controls, chunky transport keys, VU meters, a glowing VFD timecode readout and a two-bar count-in — while recording to disk and hosting modern plug-ins.

![Studio144 control surface](Docs/screenshot.png)

The interface is a fixed 1500 × 900 control surface that scales cleanly when the window is resized. All panel artwork is drawn procedurally for a worn, three-dimensional hardware look; the only bitmap assets are the small embedded oncTom badge and the open-licensed Barlow Condensed typeface.

## Highlights

- **Four stereo tracks**, each switchable between **AUDIO** and **MIDI** mode.
- **Flexible input routing**: input 1, input 2, or inputs 1+2 stereo on every strip. With a 4-channel interface, inputs 3, 4 and 3+4 stereo become available too — and only one mixer track at a time may use inputs 3/4.
- **MIDI tracks** record and play MIDI through hosted instrument or MIDI plug-ins, with an OMNI or per-channel (1–16) input filter.
- **Plug-in hosting**: 24 insert slots — 4 per track (16), 4 on the send/return bus, and 4 on the master section. VST3 is hosted on Linux, macOS and Windows; Audio Unit (AU) is hosted on macOS as well.
- **Two-bar count-in** on every recording pass, at 4/4 with a 1320 Hz downbeat click and 880 Hz off-beats.
- **Analogue-style channel strip**: input trim, low/high shelving EQ (120 Hz and 8 kHz, ±12 dB), fader, stereo balance pan, post-fader aux send, VU meter and 12-segment LED peak ladder.
- **Send/return bus and master section** with their own inserts, returns, metering and output gain.
- **Tape timeline**: four lanes with waveform envelopes, MIDI note blocks, armed markers, count-in overlay, a live recording ghost, and click/drag seeking. Each lane has a **CLR** key to erase a whole track; drag the ruler (or Shift-drag a lane) to select a time range and clear that chunk with **CLEAR RANGE**, `Del`, or the right-click menu (across all tracks or on one lane only).
- **Drag-and-drop import**: drop WAV, AIFF, FLAC or OGG audio and `.mid`/`.midi` files from the file manager onto the window. Dropping on a lane targets that track (switching AUDIO/MIDI mode to match and confirming before replacing a take); dropping elsewhere auto-fills the next empty track. An amber overlay previews the destination while dragging.
- **24-bit stereo WAV mixdown** rendered offline from the complete graph, with a 2.0 s tail.
- **Project management**: name a session, create its folder, save, and reopen later. Creating a **NEW** project starts a clean session with all old tracks and clips cleared. A project folder holds a readable JSON session file plus the recorded 24-bit WAV takes.
- **Settings** for audio and MIDI interfaces, persisted between launches, plus background scanning of the plug-in library. Rescans rebuild the library from the plug-ins currently installed, so removed plug-ins drop off the list.
- **No product or brand names from the original era appear in the project** — the workstation is called **Studio144**, published under the oncTom name.

## Quick start

1. Launch **Studio144**. On first launch it scans standard VST3 (and, on macOS, AU) plug-in folders in the background.
2. Open **SETTINGS** to pick your audio interface, sample rate, buffer size and active input channels (up to 4 inputs and 2 outputs), and to enable MIDI inputs.
3. On a track strip choose **AUDIO** or **MIDI**. In AUDIO mode pick the input routing from the combo box; in MIDI mode pick **MIDI OMNI** or a channel.
4. Press **ARM** on one or more tracks (track 1 starts armed). While stopped, every armed or unarmed strip auditions its live input; while rolling, only armed tracks take live input or MIDI.
5. Press **REC**. Two bars of count-in clicks play first; recording then starts from 00:00.00. Press **STOP**, **REC** or the space bar to end the take (maximum 3:00 per pass).
6. To import existing material, drag WAV/AIFF/FLAC/OGG audio or MIDI files from your file manager onto the window: drop on a timeline lane for a specific track, or anywhere else to fill the next empty track.
7. Click an empty insert slot to open the **Plug-in Patchbay**, or click **PLUG-INS** in the header. Click a loaded slot to open its editor; right-click a slot to replace, bypass, enable or remove its plug-in.
8. Press **SAVE**, enter a session name and parent folder, and Studio144 creates the project folder and writes the session.
9. Press **EXPORT MIX** to render the four-track mix to a 24-bit stereo WAV file.

The full workflow, routing rules, mixer details and file format are described in **[Docs/MANUAL.md](Docs/MANUAL.md)**.

## Plug-in formats

| Platform | Hosted plug-in formats |
| --- | --- |
| Linux | VST3 |
| macOS | VST3, Audio Unit (AU) |
| Windows | VST3 |

VST2 and LV2 hosting are disabled in this build. Insert slots accept audio effects and instruments; instrument plug-ins belong on MIDI tracks (and audio effects can follow them in later inserts).

## Requirements

- CMake 3.22 or newer
- A C++20 compiler (GCC 11+, Clang 14+, Apple Clang 14+, MSVC 2022)
- Ninja (for the default presets)
- JUCE 9.0.7, either checked out locally or fetched automatically by CMake

## Quick start

Studio144 is a desktop application, not a plug-in. The helper scripts use a
local JUCE checkout at `~/JUCE` (or `%USERPROFILE%\JUCE`) when present and
otherwise fetch JUCE automatically from GitHub.

```bash
# Linux – release application
./Scripts/build-linux.sh

# Linux – debug application, engine tests and preview renderer, then run ctest
./Scripts/build-linux.sh dev

# macOS – universal release application (arm64 + x86_64)
./Scripts/build-macos.sh

# Windows – from a Developer PowerShell for Visual Studio
.\Scripts\build-windows.ps1
```

Or use the CMake presets directly:

```bash
JUCE_DIR=~/JUCE cmake --preset release
cmake --build --preset release --parallel
```

The build resolves JUCE from `JUCE_DIR`, then `~/JUCE` (or
`%USERPROFILE%\JUCE`), and finally downloads JUCE 9.0.7 through `FetchContent`.

### Presets

| Preset | Build type | What it builds |
| --- | --- | --- |
| `release` | Release | Application only |
| `dev` | Debug | Application, engine tests, preview renderer |
| `preview` | Release | Application, engine tests, preview renderer |
| `xcode` | Debug | Xcode project (macOS) |
| `windows` | Release | Visual Studio 17 2022 solution (Windows x64) |

```bash
cmake --preset dev
cmake --build --preset dev
ctest --preset dev

cmake --preset preview
cmake --build --preset preview
ctest --preset preview
```

Platform guides with prerequisites, running from source, test and preview
instructions, artifact paths and troubleshooting:

- [Building on Linux](Docs/BUILD-Linux.md)
- [Building on macOS](Docs/BUILD-macOS.md)
- [Building on Windows](Docs/BUILD-Windows.md)

### Options

| Option | Default | Purpose |
| --- | --- | --- |
| `STUDIO144_BUILD_TESTS` | `ON` in CMakeLists, `OFF` in base preset | Build the headless engine regression tests (`Studio144Tests`) |
| `STUDIO144_BUILD_PREVIEW` | `OFF` | Build the off-screen interface renderer (`Studio144Preview`) |
| `JUCE_DIR` | empty | Use a local JUCE source tree instead of fetching 9.0.7 |

The `release` preset turns tests and preview off; `dev` and `preview` turn both
on.

### Tests

The engine test executable runs 300 checks without an audio device: routing,
count-in timing, recording finalisation, EQ, aux bus, master clamp, MIDI
filtering, project reset, clear-track and clear-range editing, audio/MIDI file
import (mode switching, error handling and project round-trips), plug-in
library rescanning and loading (when test plug-ins are installed), project
save/load and offline mixdown.

```sh
./build/dev/Studio144Tests_artefacts/Debug/Studio144Tests
# or
ctest --preset dev
```

### Interface preview renderer

With `STUDIO144_BUILD_PREVIEW=ON`, the `Studio144Preview` console tool builds a
realistic demo session, loads matching installed VST3 plug-ins when available,
and writes a PNG of the 1500 × 900 panel:

```sh
./build/dev/Studio144Preview_artefacts/Debug/Studio144Preview --out Docs/screenshot.png --scale 2
```

Options: `--out <file.png>` (default `Docs/screenshot.png`), `--scale <0.5..4>`,
`--no-plugins`. Without `--no-plugins` it scans installed VST3 plug-ins and
loads matching ones for the screenshot; pass `--no-plugins` for a deterministic
headless render. The committed `Docs/screenshot.png` was rendered this way.

## Development layout

```text
Assets/                     Embedded oncTom logo and Barlow Condensed fonts (OFL)
Source/Engine/              Real-time audio engine, plug-in host, project I/O, audio/MIDI import
Source/UI/                  Theme, look-and-feel, widgets, timeline, dialogs, panels
Source/MainComponent.*      Window content: scaling, timers, dialogs, plug-in editors
Source/Main.cpp             JUCE application and main document window
Source/Tests/               Headless engine tests (300 checks)
Source/Tools/               Off-screen preview renderer
Docs/                       Build guides, user manual, screenshot
Scripts/                    One-step build scripts for Linux, macOS and Windows
.github/workflows/build.yml CI: Linux tests, screenshot rendering, release builds
CMakeLists.txt              Targets: Studio144, Studio144Tests, Studio144Preview
CMakePresets.json           dev, release, preview, xcode and windows presets
```

Engine architecture in brief:

- `AudioEngine` owns the audio device manager, plug-in format manager, known plug-in list and settings file. It runs as an `AudioIODeviceCallback` and a `MidiInputCallback`.
- Each audio block renders four track chains into a shared master mix and a send bus. Plug-in access is protected by a single graph lock; parameters and transport state use atomics.
- Transport commands (`play`, `stop`, `RTZ`, `seek`, `record`) are queued and executed on the audio thread at the start of the next block.
- Recording writes raw input (pre-insert, pre-EQ, pre-fader) into per-track buffers; monitoring runs through the full strip. A 2-bar count-in is rendered before capture begins; stopping schedules finalisation on the message thread.
- Projects are JSON text files (`.s144`) with embedded MIDI events; audio takes are stored as 24-bit stereo WAVs alongside them in `Audio/`.
- The GUI is a passive control surface: a 30 Hz timer pumps `finalizeIfNeeded()`, background scan results and meter/timeline refreshes.

## Keyboard shortcuts

| Shortcut | Action |
| --- | --- |
| `Space` | Play / stop the transport |
| `R` | Start recording with count-in, or stop the current pass |
| `Home` | Return to zero (RTZ) |
| `Ctrl/Cmd + N` | New project |
| `Ctrl/Cmd + O` | Open project |
| `Ctrl/Cmd + S` | Save project |
| `Ctrl/Cmd + E` | Export mix |
| `Del` / `Backspace` | Clear the selected timeline range across all tracks |
| `Esc` | Deselect the timeline range |
| Drag the timeline ruler / `Shift`-drag a lane | Select a timeline range |
| Double-click a knob or fader | Reset it to its default value |

## Licence and dependencies

Project source is available under the [MIT licence](LICENSE). The included typeface is distributed under the [SIL Open Font Licence](Assets/fonts/OFL.txt). JUCE is used as a build dependency (fetched or supplied locally) and remains subject to its own licensing terms; it is not copied into this repository. The small embedded logo (`Assets/onctom_logo.png`) is the oncTom brand artwork supplied for this project.
