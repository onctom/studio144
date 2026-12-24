# Studio144 User Manual

Studio144 is a four-track, cassette-workstation-style recording application and plug-in host. This manual covers the control surface, the recording and mixing workflow, plug-in hosting, project files and mixdown export.

---

## 1. The control surface

The window is a fixed **1500 × 900** logical panel that scales uniformly to fit the window. The default window opens at 1500 × 900 and can be resized while keeping its aspect ratio.

From top to bottom and left to right:

| Area | What it contains |
| --- | --- |
| **Header** | oncTom badge, STUDIO144 wordmark, the SESSION plaque (project name, folder path or UNSAVED, MODIFIED/SAVED lamp), and the buttons **NEW**, **OPEN**, **SAVE**, **EXPORT MIX**, **PLUG-INS**, **SETTINGS**. |
| **Transport panel** | **REW**, **FF**, **STOP**, **PLAY**, **REC**, **RTZ** keys; the VFD timecode display; the **TEMPO** knob; and a session-clock readout showing clock settings, the audio device summary and MIDI status. |
| **Track strips** | Four colour-coded strips (1 orange, 2 red, 3 green, 4 blue). Each has a track badge, **MUTE** / **ARM** buttons, an **AUDIO / MIDI** mode switch, a routing combo, four insert slots, a VU meter with a 12-segment LED peak ladder, a level/route readout plate, five knobs (**TRIM**, **LOW**, **HIGH**, **AUX**, **PAN**), a fader and a channel-level readout plate. |
| **Send / return bus** | Four bus insert slots, **AUX RETURN** knob, VU meter and LED ladder, and a return-peak readout plate. |
| **Master section** | Four master insert slots, left and right VU meters with LED ladders, the **MASTER** output knob, and a master-output readout plate. |
| **Tape timeline** | Four lanes (one per track) with bar/beat ruler, audio waveform envelopes, MIDI note blocks, armed markers, live recording ghost, count-in overlay, playhead and hover cursor. Each lane badge has a **CLR** key for erasing that track; dragging the ruler selects a time range for erasing a chunk of the recording. |
| **Footer** | Status lamp and message, keyboard shortcut hints, and the export progress bar while a mixdown is rendering. |

### VFD readout

The VFD display is the main transport display. It shows:

- **Timecode** in `mm:ss.cc` (minutes:seconds.centiseconds), taken from the current transport position.
- **Transport status**, for example `STOPPED · TAPE PARKED`, `PLAYING · TAPE RUNNING`, `RECORDING · CAPTURING`, or `COUNT-IN · N BARS LEFT`.
- **Session line**: project name, tempo in BPM and `4/4`.
- **Session detail line**: armed track numbers, sample rate in kHz, and the number of active audio inputs.
- **Alert line**: contextual messages such as the count-in reminder, current recording pass information, an export/scan notice, or an error.

During count-in the timecode counts down in negative form (`-00:04.00`) and the alert line reminds you that capture begins after the count-in.

### Metering

Each track strip has a warm backlit **VU meter** and a **12-segment LED ladder** (green → amber → red). The VU meter is driven by block peak level with a damped mechanical response; the LED ladder responds quickly and decays slowly, with red over-light segments near 0 dBFS. Muted tracks read zero. The send bus has its own VU/ladder, and the master section has separate left and right meter pairs.

The small readout plates show exact values: per-track **PEAK** in dB, current routing and take length (`TAKE 26.0 s` or `NO TAKE`), the return peak, master L/R peaks and master gain, and the channel-level plate shows the fader gain in dB, pan, aux send, route, and state (`ARMED`, `MUTED`, `TAKE READY`, `IDLE`).

---

## 2. Transport

| Key / shortcut | Action |
| --- | --- |
| **PLAY** / `Space` | Starts playback from the current position; pressing PLAY or `Space` again while playing stops playback. |
| **STOP** / `Space` | Stops playback or recording. During a recording pass it schedules finalisation of the take. |
| **REC** / `R` | Starts a two-bar count-in followed by recording. Press again during count-in or recording to stop. |
| **RTZ** / `Home` | Returns the transport to zero. |
| **REW** / **FF** | Seeks backwards or forwards by **2 bars** at the current tempo. |
| Click or drag the timeline | Parks the playhead at the clicked time. Disabled during count-in and recording. |
| Drag the ruler (or Shift-drag a lane) | Selects a time range on the tape for the range erase actions. |
| `Del` / `Backspace` | Clears the selected time range on all tracks (with confirmation). |
| `Esc` | Deselects the current time range. |
| **TEMPO** knob | Sets the session tempo from **40** to **240 BPM** in 0.5 BPM steps. Default 120 BPM. Double-click to reset to 120. |

Transport requests are queued and applied on the next audio block, so the transport state changes as soon as the audio callback runs. Playback automatically stops at the end of the longest take on the four tracks. The **R** shortcut, the REC key and the timeline all use the same safety rules: seeking is ignored while rolling into a take, and a recording pass stops automatically at **3:00**.

If the audio engine is not running (no device selected or the device failed to open), transport requests cannot advance and REC reports `No audio device is running. Open SETTINGS and select an audio interface first.`

---

## 3. Track modes and input routing

Each of the four tracks is either an **AUDIO** track or a **MIDI** track. Use the **AUDIO | MIDI** switch at the top of the strip to toggle. Switching a track's mode changes the routing combo contents but does not delete the stored clip; clips of the non-current type are not played and are not written to the project file.

### Audio tracks

In **AUDIO** mode the routing combo lists the input routings currently offered by the interface:

| Routing | Shown as | Availability |
| --- | --- | --- |
| `input1` | `IN 1` | Always offered. Mono input 1 is copied to both sides of the stereo track. |
| `input2` | `IN 2` | Offered when at least 2 input channels are active (or when no device is prepared yet). |
| `stereo12` | `IN 1+2` | Always offered. Stereo pair on inputs 1/2; if only input 1 exists it falls back to mono input 1. |
| `input3` | `IN 3` | Offered when at least 3 active input channels exist. |
| `input4` | `IN 4` | Offered when at least 4 active input channels exist. |
| `stereo34` | `IN 3+4` | Offered when at least 4 active input channels exist (stereo pair on inputs 3/4). |

Rules:

- **Inputs 3, 4 and 3+4 require a 4-channel-capable interface** with those channels active. Input 3 needs 3 active inputs; input 4 and 3+4 need 4.
- **Only one mixer track at a time can use inputs 3/4.** Assigning `IN 3`, `IN 4` or `IN 3+4` to a track automatically resets any other track that was using one of those routings to `IN 1+2`.
- If the active device later exposes fewer input channels (for example after changing interfaces or disabling channels in **SETTINGS**), any routing that is no longer available is sanitised back to a valid routing, and the extra-input restriction is re-applied.
- Defaults on a fresh session: Track 1 = `IN 1`, Track 2 = `IN 2`, Tracks 3 and 4 = `IN 1+2`, all in AUDIO mode, with Track 1 armed and all other tracks unarmed.

### Live input versus tape playback

The engine decides per track what feeds its insert chain:

- **While stopped**, every track auditions its live input (audio input for AUDIO tracks, live MIDI for MIDI tracks). Use this to check levels and sound before recording.
- **While playing or recording**, armed tracks take live input or live MIDI, while **unarmed tracks play their stored clip** (or stay silent if they have none). This makes overdubbing work: arm the new track, press REC, and listen to the existing tracks as they play.

Audio input recording captures the **raw** input (pre-insert, pre-EQ, pre-fader, pre-trim): effects you hear while recording are monitoring only and are not baked into the take. Mono inputs are written to both channels of the stereo tape; stereo routings preserve left and right.

### MIDI tracks

In **MIDI** mode the routing combo becomes a MIDI channel selector: **MIDI OMNI** (all channels) or **MIDI CH 1** through **MIDI CH 16**. The selection filters incoming live MIDI for that track's audition, recording and instrument playing; messages on other channels are ignored. Default is OMNI.

MIDI tracks need an instrument plug-in in one of their insert slots to make sound. MIDI messages enter the track's insert chain, so load an instrument in insert 1 (and, optionally, audio effects such as reverb after it in inserts 2–4). Incoming MIDI is filtered by the channel selection and passed into the chain. With no instrument loaded, the track still records and plays back MIDI events but produces no audio.

MIDI recording captures:

- Note On and Note Off
- Polyphonic key pressure (aftertouch)
- Control Change
- Pitch Bend

Program Change messages are **not** recorded. On finalisation, any note that is still held at the stop point receives a Note Off at the end of the take, and events are sorted by time. Up to 250,000 MIDI events can be recorded per pass. A MIDI take's length is the pass duration, so the timeline shows the full take span.

### Arming and muting

- **ARM** arms the track for recording (red lamp lit). At least one track must be armed before REC starts; otherwise the status line and VFD report `Arm at least one track before recording.`
- **MUTE** silences the track after its fader/pan stage: it contributes nothing to the master mix and nothing to the send bus, and its meter reads zero. The stored clip and settings remain untouched.
- Arm and mute states are saved with the project.

---

## 4. Mixer controls

Each track strip has five knobs, a fader and the routing options described above.

| Control | Range / default | Behaviour |
| --- | --- | --- |
| **TRIM** | −20 … +20 dB, default 0 dB | Input trim applied to the **live input monitor path only** while the strip is auditioning or recording. It is not applied to the recorded raw data or to clip playback from tape. |
| **LOW** | −12 … +12 dB, default 0 dB | Low shelf of the track's two-band EQ, centred at **120 Hz**. |
| **HIGH** | −12 … +12 dB, default 0 dB | High shelf of the track's two-band EQ, centred at **8 kHz**. |
| **AUX** | 0 … 1 linear (`OFF` at zero), default OFF | Post-fader, post-pan send level into the send/return bus. |
| **PAN** | −1 … +1, default centre | Stereo **balance** law: centre passes both sides at unity; turning right fades the left side smoothly to zero, turning left fades the right side smoothly to zero. The knob readout shows `C`, `L n` or `R n`. |
| **Fader** | Tapered travel, readout in dB | Track output level feeding the master mix and the post-fader aux send. A double-click resets the fader to 0 dB. |
| **TEMPO** (transport) | 40 … 240 BPM, default 120 | Session tempo used for bar/beat tick spacing, count-in length, the timeline ruler and REW/FF 2-bar seeks. |

Knobs are dragged vertically; double-clicking any knob resets it to its factory default. Each knob shows its current value directly beneath it.

### Signal flow

The signal path is:

```text
AUDIO track:
  live input or tape clip (raw)
    → 4 track inserts
    → 2-band shelving EQ (LOW 120 Hz, HIGH 8 kHz, ±12 dB)
    → fader × stereo balance pan
    → (muted ? silence : master sum)
    → post-fader aux send × AUX level
    → send bus

MIDI track:
  live MIDI or MIDI clip
    → 4 track inserts (instruments then audio effects)
    → audio output of the chain
    → EQ → fader × pan → master sum + post-fader aux send

Send/return bus:
  sum of all track sends
    → 4 bus inserts
    → AUX RETURN gain
    → aux VU / ladder
    → master sum

Master:
  track sum + returned aux bus
    → 4 master inserts
    → MASTER gain
    → master L/R meters
    → hard clamp to [−1, +1]
    → outputs 1 / 2 (or mono sum if only one output is active)
```

- The fader is applied **before** the pan balance law, so gain and pan combine multiplicatively per side.
- The aux send is **post-fader and post-pan**; muting a track also removes its aux send.
- Plug-in and graph swapping is protected by a single lock so the audio thread always sees a complete chain.
- Track output is clamped in the master section before it leaves the application or is written to a mixdown file.

### Send / return bus

The single send/return bus is a parallel effects loop. Turn **AUX** up on any track to feed it; the bus sums those sends and passes the sum through its four insert slots. The **AUX RETURN** knob (0 … 1, default 0.8) scales the processed bus before it is added back into the master mix. Bus inserts can host effects such as tremolo, delay, reverb or modulation; the bus is mono-summed stereo (both channels are processed in stereo).

### Master section

The master section sums the four tracks and the returned aux bus, runs the result through four master insert slots, applies the **MASTER** knob (0 … 1.2, default 0.8), shows peaks on the left and right VU/ladder pairs, and clamps the output to ±1.0. Master inserts are ideal for bus compression, tone shaping or final limiting.

---

## 5. Inserts and plug-in hosting

Studio144 provides **24 insert slots**:

| Location | Slots | Slot IDs (internal) |
| --- | --- | --- |
| Each of the 4 track strips | 4 per track = 16 | 0–15 |
| Send / return bus | 4 | 16–19 |
| Master section | 4 | 20–23 |

### Working with insert slots

- **Empty slot** — click it (or press **PLUG-INS** in the header) to open the **Plug-in Patchbay** with that slot pre-selected as the target.
- **Loaded slot** — click it to open the plug-in's editor window. The strip LED shows the slot state: lit in the track/accent colour when active, **amber** when bypassed, **red** when the plug-in is offline. A small `INST` tag marks instrument plug-ins; the strip caption shows the route and insert count.
- **Right-click** any slot for a context menu: **Choose / replace plug-in…**, **Open editor**, **Bypass plug-in / Enable plug-in**, and **Remove plug-in**.
- Loading, replacing or removing a plug-in closes any editor window showing the old instance. Editor windows are separate resizable windows; closing one leaves the plug-in loaded and running.
- A bypassed plug-in stays in the slot (with its state and editor available) but audio/MIDI passes through it unchanged.

### The Plug-in Patchbay

Press **PLUG-INS** or click an empty slot. The patchbay window contains:

- **Slot bay** (left): all 24 slots grouped under **TRACK 1**, **TRACK 2**, **TRACK 3**, **TRACK 4**, **SEND / RETURN BUS** and **MASTER SECTION**, labelled `INS 1–4`, `SEND 1–4` and `MASTER 1–4`. Each row shows the plug-in name or `- EMPTY -`, plus `BYP`, `OFFLINE` or format tags. Click a row to choose the target slot.
- **Target card**: shows the selected slot location and its current plug-in, format, type and state, or an offline error message.
- **Search box**: filters the plug-in library by name, manufacturer or format.
- **Plug-in library**: the scanned list of available audio effects and instruments.
- **Buttons**: **LOAD INTO SLOT** (replace the target slot with the selected library plug-in), **EDITOR** (open the target's editor), **BYPASS / ENABLE**, **REMOVE**, **RESCAN LIBRARY** and **DONE**.
- **Scan status**: while a scan runs the rescan button is disabled and the status line reports progress. When the scan finishes the library is rebuilt from the plug-in files currently found: newly installed plug-ins appear, and entries whose files were removed or uninstalled are deleted from the list (and from the saved plug-in list).

The library is scanned in the background at first launch and whenever you press **RESCAN LIBRARY** (or **RESCAN PLUG-INS** in **SETTINGS**). Scanning uses each plug-in format's standard folders:

| Platform | Format | Typical folders |
| --- | --- | --- |
| Linux | VST3 | `~/.vst3`, `/usr/lib/vst3`, `/usr/local/lib/vst3` |
| macOS | VST3 | `~/Library/Audio/Plug-Ins/VST3`, `/Library/Audio/Plug-Ins/VST3` |
| macOS | AU | `~/Library/Audio/Plug-Ins/Components`, `/Library/Audio/Plug-Ins/Components` |
| Windows | VST3 | `%LOCALAPPDATA%\Programs\Common\VST3`, `C:\Program Files\Common Files\VST3` |

While a scan runs, the footer status line and the patchbay/settings status lines report progress as a count and the plug-in currently being scanned (for example `Scanning plug-ins  4 / 13  -  SmallStone`). Scanning runs on a background thread, so the mixer, transport and timeline remain usable. A small plain-text marker file (`scan-in-progress.txt`) in the settings folder records the plug-in being examined; if a plug-in crashes the scanner, the next launch skips that plug-in for one pass so the rest of the library still loads. A slot that already uses a plug-in whose file was later removed keeps its stored description and shows `OFFLINE` when a project is reopened; the missing plug-in itself no longer appears in the library list after a rescan.

The known plug-in list is saved to the application settings file, so it is available immediately on the next launch. VST2 and LV2 are not hosted.

### Choosing instruments and effects

- **Audio effects** (EQ, modulation, delay, dynamics, filters, etc.) work in any of the 24 slots, including MIDI tracks after the instrument.
- **Instruments** belong on MIDI tracks. Load an instrument in the first insert slot of a MIDI track; later slots process its audio output.
- If an instrument is loaded on an AUDIO track it receives no note input and may output silence, masking the audio input; remove it or move it to a MIDI track.
- Plug-ins are prepared and run in stereo even if their main bus defaults to mono, so mono effects can be inserted on stereo tracks.

### Transport and tempo synchronisation

Hosted plug-ins receive Studio144's transport and tempo on every audio block through JUCE's play-head interface (translated to the VST3 `ProcessContext` for VST3 plug-ins). Plug-ins that support host sync — tempo-synced delays and LFOs, step sequencers, arpeggiators and drum machines — follow the session automatically:

- **Tempo**: the current **TEMPO** knob value (40–240 BPM) is reported as the host tempo.
- **Time signature**: `4/4`, matching the count-in and timeline ruler.
- **Musical position**: PPQ position, start of the current bar (PPQ) and bar count are derived from the transport sample position and the current tempo.
- **Transport state**: **PLAY** reports playing, **REC** reports playing + recording, and **STOP** / **RTZ** report stopped while still exposing the parked position and tempo. The two-bar count-in is a stopped pre-roll, so synced instruments begin on beat 1 of the recording.
- **Offline mixdown**: exported WAVs run the cloned plug-ins through the same play head with the project tempo and advancing position, so tempo-synced effects and sequenced instruments render identically to playback.

Set any host-sync or tempo-sync option inside the plug-in's own editor if it has one; Studio144 supplies the timing automatically.

### Offline plug-ins

When a project is saved, each loaded slot stores the plug-in description and its full state. If a project is opened on a machine where a plug-in is missing or fails to instantiate, the slot is kept in the project as `OFFLINE` (red LED) and an alert reports the problem. You can replace the plug-in in the slot from the patchbay; the rest of the session loads normally.

---

## 6. Timeline

The tape timeline sits below the strips and master section, spanning four lanes labelled `TRK 1` to `TRK 4` in the track colours.

- **Ruler**: bar numbers and beat ticks laid out from the current tempo. The visible range automatically fits at least 16 bars in multiples of 4, expanding for longer takes.
- **Audio lanes**: an amber waveform envelope drawn from the stored stereo clip, with a label such as `AUDIO 26.0 s`.
- **MIDI lanes**: blue blocks for each note event, with a label such as `MIDI 152 EV 19.0 s`. Lane 4 in the screenshot shows such a MIDI arrangement.
- **Armed markers**: an armed empty track shows an `ARMED` marker and a waiting hint.
- **Recording ghost**: while recording, the lane shows a live take block with `RECORDING AUDIO...` or `RECORDING MIDI...`.
- **Count-in overlay**: during count-in, the timeline dims after a sweeping amber line and displays a banner with the bars/beats remaining.
- **Playhead and seeking**: the amber vertical line is the current transport position. Click or drag anywhere on the lanes (when not counting in or recording) to park the playhead; the hover cursor previews the target bar/time.
- **Track badge**: shows the track number, mode (`AUDIO` or `MIDI`) and, when armed, `ARMED`. Its **CLR** key erases the whole take on that track.

### Erasing tape while working on a project

Studio144 provides non-undoable tape edits. Every erase asks for confirmation first, marks the project **MODIFIED**, and only writes the change to disk when you **SAVE**. Erasing is disabled while the transport is counting in or recording; stop the pass first.

- **Clear one track**: press the **CLR** key beside a track badge (for example `TRK 2 · CLR`) or right-click its lane and choose **Clear Track N take**. This removes the track's audio or MIDI clip completely; the other three tracks, mixer settings and insert slots are untouched.
- **Select a range**: drag on the ruler above the lanes, or hold **Shift** and drag on a lane. A warm red overlay and a `RANGE start – end (n.n s)` chip show the selection. A plain click on the lanes parks the playhead and clears the selection.
- **Clear a chunk across all tracks**: with a range selected, click **CLEAR RANGE** in the top-right corner of the timeline, press `Del` or `Backspace`, or right-click and choose **Clear range on all tracks**.
- **Clear a chunk on one track**: with a range selected, right-click that track's lane and choose **Clear range on Track N**. Other lanes are unaffected, so you can carve the same time span out of several takes one at a time.
- **Deselect**: click **DESELECT**, press `Esc`, click once on a lane, or choose **Deselect range** from the right-click menu.

Range erasing preserves timing. On an audio take the samples inside the range are zeroed, leaving the clip length and the audio before and after the range in place. On a MIDI take, events inside the range are removed; notes that started before the range are terminated at its start, notes whose note-on falls inside the range are dropped together with their note-off, and if no notes remain the MIDI clip is removed. A range that covers an entire clip clears that clip. Ranges that lie completely outside a clip report that nothing changed.

### Importing audio and MIDI files

Drag files from your file manager and drop them onto the Studio144 window to import them as takes:

- **Supported files**: audio in `WAV`, `AIFF/AIF`, `FLAC` or `OGG` format (`.wav`, `.wave`, `.aif`, `.aiff`, `.aifc`, `.flac`, `.ogg`, `.oga`), and MIDI in `.mid` or `.midi` format. Audio is imported as a stereo clip at its source sample rate (mono files are duplicated to both channels); files longer than 10 minutes are rejected. MIDI files are merged across all their tracks, tempo events are converted to seconds using the file's own tempo map, and meta/sysex messages are dropped.
- **Drop on a lane**: dropping onto one of the four timeline lanes imports into that track. The track's **AUDIO / MIDI** mode switches automatically to match the file. If the lane already has a take, Studio144 asks for confirmation before replacing it.
- **Drop anywhere else**: dropping on the mixer, header or empty window area auto-assigns the file to the first empty track in the matching mode (or the next completely empty track). Dropping several files at once fills successive empty tracks; any file that cannot be placed is reported in the footer status line.
- **Feedback and editing**: while dragging over the window, the destination lane is outlined in amber and a banner reports the target (`TRACK N` or `AUTO-ASSIGN`). Supported drops mark the project **MODIFIED** so the imported take is written into the project folder on the next **SAVE**. Imported takes behave like recorded takes: they play, mix, export and can be erased with the timeline tools. Importing is disabled while the transport is counting in or recording.
- **Unsupported files**: text files, unsupported audio codecs, corrupt MIDI files and missing files are rejected with a status/alert message, and any existing take on the destination track is left untouched.

Clips are stored on their track with their recorded sample rate and length. If the audio device runs at a different sample rate than a clip was recorded at, clip audio is converted linearly on playback and MIDI event times are rescaled to match the new rate.

---

## 7. Projects

### Creating and saving

- **SAVE** (or `Ctrl/Cmd + S`): if the session has no project folder yet, a dialog asks for a **session name** and **parent folder** (with a **BROWSE** button and a live preview of the resulting folder). On confirmation Studio144 creates the folder and writes the project, then saves the session. For an existing project, **SAVE** writes the current state back immediately.
- **NEW** (or `Ctrl/Cmd + N`): asks for a name and parent folder, then starts a completely fresh session in that folder. All four tracks are cleared of audio and MIDI clips, the transport returns to zero, the timeline selection is dropped, insert slots are emptied and mixer/eq/tempo settings return to defaults. The old project's files on disk are not changed. If the current session has unsaved work (dirty, or never saved) with content, you are first asked whether to discard it.
- **OPEN** (or `Ctrl/Cmd + O`): opens a file chooser for `.s144` project files. If the current session has unsaved content you are first asked to confirm discarding it. After loading, the controls, meters, timeline and routing refresh from the loaded session.

The SESSION plaque shows the project name, the project folder path (or `UNSAVED · PRESS SAVE TO CREATE A PROJECT FOLDER`) and a status lamp: red **MODIFIED** when there are unsaved changes, green **SAVED** otherwise. A never-saved session counts as modified.

Session names are sanitised for use as folder and file names: letters, digits, spaces and `- _ . ( )` are kept; other characters become `_`; leading dots and repeated spaces are cleaned up; the result is limited to 72 characters; Windows reserved device names receive a trailing `_`; an empty result becomes `Untitled Session`. The folder, project file and audio files all use this sanitised name.

Studio144 refuses to take over a non-empty folder that does not already contain a project: creating a project in such a folder returns an error in the dialog instead of mixing the session with unrelated files.

### Folder layout

A project is a folder containing:

```text
<Parent>/<Project Name>/
    <Project Name>.s144          JSON session file
    Audio/
        Track_1.wav              24-bit stereo PCM for track 1 (only when an audio clip exists)
        Track_2.wav
        Track_3.wav
        Track_4.wav
```

Audio is stored as uncompressed 24-bit stereo WAV at the rate it was recorded. When you save, audio takes for tracks in MIDI mode or with no clip are removed from `Audio/`.

### Session file format

`<Project Name>.s144` is a JSON text file (`"format": "Studio144 Project"`, `"version": 1`). Top-level fields:

| Field | Meaning |
| --- | --- |
| `format` | Always `Studio144 Project` |
| `version` | Format version, currently `1` |
| `name` | Display name of the session |
| `bpm` | Session tempo |
| `auxReturnGain`, `masterGain` | Master section and return-bus gains |
| `tracks` | Array of four track objects |
| `slots` | Array of the 24 insert slot objects |

Each **track** stores `mode` (`audio`/`midi`), `routing` (`input1`, `input2`, `stereo12`, `input3`, `input4`, `stereo34`), `midiChannel` (0 = OMNI, 1–16), `armed`, `muted`, `gain`, `pan`, `trim`, `lowDb`, `highDb`, `auxSend`, plus `audioClip` (`file`, `sampleRate`, `lengthSeconds`) and/or `midiClip` (`sampleRate`, `lengthSeconds`, `events`). MIDI events are stored as `[timeSamples, status, data1, data2]` tuples.

Each **slot** stores `slotId`, `bypassed`, `descriptionXml` (the plug-in descriptor needed to find the plug-in again) and `stateBase64` (the plug-in's opaque state). Empty slots may be omitted. The project file is written through a temporary file and replaces the old one only after a successful write.

### Settings file

Audio device selection and the known plug-in list are kept separately from projects, in the per-user Studio144 settings file (an XML properties file):

- Linux: typically `~/.config/Studio144/Studio144.settings`
- macOS: typically `~/Library/Application Support/Studio144/Studio144.settings`
- Windows: typically `%APPDATA%\Studio144\Studio144.settings`

Audio device state is saved when the settings panel closes and when the application quits. The plug-in list is saved after each scan.

---

## 8. Audio and MIDI settings

Open **SETTINGS** in the header. The dialog embeds JUCE's audio/MIDI device selector configured for Studio144:

- **Audio output**: choose the output device, sample rate and buffer size (up to 2 output channels).
- **Audio input**: choose the input device and enable active input channels (0 to 4 inputs shown as stereo pairs). Channels 3/4 become usable for track routing as soon as they are active.
- **MIDI inputs**: enable or disable each available MIDI input device (MIDI output selection is not needed and is hidden). Enabled inputs feed MIDI tracks through the engine's MIDI collector.
- **Advanced options** remain available via the selector's expander.
- **RESCAN PLUG-INS**: starts a background plug-in library scan.
- **CLOSE**: closes the panel and applies/saves the audio device state.

Status lines inside the panel summarize the current audio device and MIDI inputs, and show scan progress. Changing the audio device or its channel count re-prepares the engine, keeps clips on the timeline, sanitises any routing that is no longer valid, and refreshes the routing combos on the strip panels.

MIDI status is also shown in the transport panel's session clock (`MIDI: NONE` or the enabled input count).

---

## 9. Recording in detail

1. Arm one or more tracks with **ARM**. Set each track's mode (AUDIO or MIDI) and routing/MIDI channel.
2. Adjust **TRIM** on live audio tracks so input levels sit comfortably in the VU and LED meters (avoid lighting the red segments).
3. Press **REC** (`R`). Studio144 starts a **two-bar count-in at 4/4** — eight beats at the current tempo. Clicks are a 45 ms decaying sine: **1320 Hz** on the downbeat of each bar and **880 Hz** on the other beats. The VFD shows the countdown in negative time and the timeline displays the count-in overlay.
4. During count-in the graph runs in its stopped/monitor state; monitor levels are live so you can get ready. When the count-in ends, the transport resets to **00:00.00** and recording begins on the next block.
5. While recording:
   - Armed AUDIO tracks write raw live input to their record buffers while monitoring through inserts, EQ, fader and pan.
   - Armed MIDI tracks capture channel messages into their MIDI record buffer while passing live MIDI through their insert chain.
   - Unarmed tracks play their existing tape clips (or MIDI clips) so you can overdub against them.
6. Stop with **STOP**, **REC** or `Space`, or let the pass reach its **3:00** limit. The engine finishes the pass, and the UI timer finalises the take:
   - For audio: the captured length becomes the new stereo tape clip on each armed audio track (replacing any previous take on that track).
   - For MIDI: held notes receive Note Offs, events are sorted, and the result becomes the new MIDI clip on each armed MIDI track.
7. Press **PLAY** (`Space`) or **RTZ** then **PLAY** to audition the take. Save the project to write the takes to disk.

Notes:

- Empty passes (stopped before any audio is captured) do not replace existing clips.
- Each pass is independent; recording again replaces the clip on the armed tracks. Different tracks can hold different-length takes.
- By default, Track 1 is armed and Tracks 2–4 are unarmed; arm the track(s) you want before every pass.
- The count-in length scales with tempo: at 120 BPM two 4/4 bars is 4 seconds (192,000 samples at 48 kHz); at 60 BPM it is 8 seconds.

---

## 10. Mixdown export

Press **EXPORT MIX** (or `Ctrl/Cmd + E`). Studio144 checks that at least one audio or MIDI clip exists on some track; otherwise it reports that there is nothing to export.

A save dialog suggests `<project folder>/<sanitised project name>.wav` (or the Music folder for unsaved sessions). The file extension is forced to `.wav`.

The export is rendered **offline**, independent of the live audio device: the engine snapshots the project and clones each loaded plug-in with its saved state, then processes the full graph — track inserts, EQ, fader/pan, muted-track rules, aux sends, send/return bus inserts and return gain, master inserts, master gain, and the final ±1.0 clamp — exactly as in real-time playback. Output is a **24-bit stereo WAV** at the current session sample rate, with **2.0 seconds of tail** appended after the end of the longest clip so reverb and delay tails can ring out.

While exporting, the footer shows an amber progress bar and percentage, and the alert line displays `RENDERING MIXDOWN · PLEASE WAIT`. When the job finishes, the status line shows the output path and duration, and an alert confirms `EXPORT COMPLETE · <filename>`. Failures (for example, an unwritable destination) are reported in the status line, VFD alert and an error dialog.

---

## 11. Keyboard shortcuts

| Shortcut | Action |
| --- | --- |
| `Space` | Start playback when stopped; stop when playing, counting in or recording |
| `R` | Start a recording pass with count-in; stop the current pass |
| `Home` | Return to zero (RTZ) |
| `Ctrl/Cmd + N` | New project |
| `Ctrl/Cmd + O` | Open project |
| `Ctrl/Cmd + S` | Save project (prompts for name/folder if unsaved) |
| `Ctrl/Cmd + E` | Export mixdown |
| `Del` / `Backspace` | Clear the selected timeline range across all tracks (asks for confirmation) |
| `Esc` | Deselect the current timeline range |
| Drag on timeline ruler / `Shift`-drag a lane | Select a timeline range |
| Double-click knob | Reset knob to its default value |
| Double-click fader | Reset fader to 0 dB |
| Right-click insert slot | Slot context menu: choose/replace, open editor, bypass/enable, remove |
| Right-click timeline lane | Tape edit menu: clear track, clear range on this track/all tracks, deselect |

Plugin editor windows are closed with their own window close button. Dialog windows close with **CLOSE**/**CANCEL**/`Esc` where applicable.

---

## 12. Limits and quick reference

| Item | Value |
| --- | --- |
| Tracks | 4 stereo tracks, each AUDIO or MIDI |
| Insert slots | 4 per track + 4 send/return + 4 master = 24 |
| Audio inputs supported | Up to 4 (routings 1, 2, 1+2, 3, 4, 3+4; inputs 3/4 restricted to one track at a time) |
| Audio outputs | 2 (outputs 1/2; mono sum if only one output is active) |
| Count-in | 2 bars of 4/4 (8 beats), 1320 Hz downbeats / 880 Hz off-beats |
| Maximum recording pass | 180 seconds (3:00) |
| MIDI event limit per pass | 250,000 events |
| MIDI messages recorded | Note On/Off, poly aftertouch, Control Change, Pitch Bend |
| Tempo range | 40–240 BPM (default 120) |
| Track trim | −20 … +20 dB (live input monitor only) |
| Track EQ | Low shelf 120 Hz ±12 dB, high shelf 8 kHz ±12 dB |
| Pan law | Stereo balance (unity at centre, opposite side fades to zero) |
| Default gains | Track faders, master gain and aux return start at 0.8 linear; fader double-click resets to 0 dB; AUX send defaults to OFF |
| Project file | `<Name>/<Name>.s144` JSON, version 1, takes in `Audio/Track_N.wav` |
| Mixdown | 24-bit stereo WAV, offline render, 2.0 s tail |
| Hosted plug-ins | VST3 (Linux, macOS, Windows); AU (macOS) |

### Troubleshooting

| Symptom | Suggestion |
| --- | --- |
| REC reports no audio device | Open **SETTINGS** and choose a working audio device, sample rate and buffer; ensure output channels are enabled. |
| REC reports no armed track | Press **ARM** on the track(s) you want to record. |
| Input routing lacks IN 3, IN 4 or IN 3+4 | Enable 3 or 4 active input channels in **SETTINGS** on a 4-channel interface; 3+4 and 4 need 4 active inputs. |
| Another track's routing changed when I chose IN 3+4 | This is expected: only one track at a time can use inputs 3/4; the other track is reset to IN 1+2. |
| A MIDI track plays no sound | Load an instrument plug-in in one of that track's insert slots and check the MIDI channel filter / MIDI input device in **SETTINGS**. |
| A slot is red and marked OFFLINE | The referenced plug-in is not installed or failed to load. Install it and rescan, or choose a replacement in the plug-in patchbay. |
| Plug-in library is empty | Press **RESCAN LIBRARY** in the patchbay or **RESCAN PLUG-INS** in **SETTINGS**; verify the `.vst3` files are in the standard folders for your platform. |
| An uninstalled plug-in is still listed | Press **RESCAN LIBRARY** or **RESCAN PLUG-INS**: each rescan rebuilds the list from the files currently on disk, so removed plug-ins disappear. Slots in saved projects that referenced the plug-in remain as `OFFLINE` until replaced. |
| Timeline clicks do not move the playhead | Seeking is disabled during count-in and recording; stop the pass first. |
| Export says nothing to export | No track holds a clip yet; record a take or load a project containing one. |
