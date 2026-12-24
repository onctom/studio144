#include "Engine/AudioEngine.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <cmath>
#include <cstdio>
#include <limits>

using namespace studio144;

namespace
{
int testsRun = 0;
int testsFailed = 0;

void check (bool condition, const juce::String& message)
{
    ++testsRun;
    if (! condition)
    {
        ++testsFailed;
        std::printf ("  FAIL: %s\n", message.toRawUTF8());
    }
}

void checkNear (double a, double b, double tolerance, const juce::String& message)
{
    check (std::abs (a - b) <= tolerance,
           message + " (got " + juce::String (a, 6) + ", expected " + juce::String (b, 6) + ")");
}

struct BlockOutput
{
    std::vector<float> left;
    std::vector<float> right;
};

/** Runs `blocks` blocks of blockSize samples with a constant DC input on each channel. */
BlockOutput runBlocks (AudioEngine& engine, int blocks, int blockSize, float in1, float in2,
                       float in3 = 0.0f, float in4 = 0.0f, int numInputs = 2)
{
    BlockOutput result;
    result.left.resize (static_cast<std::size_t> (blocks * blockSize), 0.0f);
    result.right.resize (static_cast<std::size_t> (blocks * blockSize), 0.0f);

    std::vector<float> in[4];
    for (auto& ch : in)
        ch.resize (static_cast<std::size_t> (blockSize), 0.0f);
    std::fill (in[0].begin(), in[0].end(), in1);
    std::fill (in[1].begin(), in[1].end(), in2);
    std::fill (in[2].begin(), in[2].end(), in3);
    std::fill (in[3].begin(), in[3].end(), in4);

    const float* ins[4] { in[0].data(), in[1].data(), in[2].data(), in[3].data() };
    std::vector<float> outL (static_cast<std::size_t> (blockSize), 0.0f);
    std::vector<float> outR (static_cast<std::size_t> (blockSize), 0.0f);
    float* outs[2] { outL.data(), outR.data() };

    for (int b = 0; b < blocks; ++b)
    {
        std::fill (outL.begin(), outL.end(), 0.0f);
        std::fill (outR.begin(), outR.end(), 0.0f);
        engine.processAudioBlock (ins, numInputs, outs, 2, blockSize);
        std::copy (outL.begin(), outL.end(), result.left.begin() + b * blockSize);
        std::copy (outR.begin(), outR.end(), result.right.begin() + b * blockSize);
    }
    return result;
}

float rms (const std::vector<float>& data, std::size_t begin = 0, std::size_t count = std::numeric_limits<std::size_t>::max())
{
    if (begin >= data.size())
        return 0.0f;
    const auto n = std::min (count, data.size() - begin);
    double sum = 0.0;
    for (std::size_t i = 0; i < n; ++i)
        sum += static_cast<double> (data[begin + i]) * data[begin + i];
    return n > 0 ? static_cast<float> (std::sqrt (sum / static_cast<double> (n))) : 0.0f;
}

float peak (const std::vector<float>& data)
{
    float p = 0.0f;
    for (auto v : data)
        p = std::max (p, std::abs (v));
    return p;
}

juce::File makeTempDir (const juce::String& name)
{
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("studio144_tests_" + name);
    dir.deleteRecursively();
    dir.createDirectory();
    return dir;
}

void armOnly (AudioEngine& engine, int track)
{
    for (int t = 0; t < kNumTracks; ++t)
        engine.setTrackArmed (t, t == track);
}

bool writeTestWav (const juce::File& file, double sampleRate, int channels, int numSamples,
                   float leftValue, float rightValue)
{
    auto fileStream = file.createOutputStream();
    if (fileStream == nullptr)
        return false;

    std::unique_ptr<juce::OutputStream> stream (std::move (fileStream));
    juce::WavAudioFormat wav;
    const auto options = juce::AudioFormatWriterOptions{}
                             .withSampleRate (sampleRate)
                             .withNumChannels (channels)
                             .withBitsPerSample (24);
    auto writer = wav.createWriterFor (stream, options);
    if (writer == nullptr)
        return false;

    juce::AudioBuffer<float> buffer (channels, numSamples);
    for (int ch = 0; ch < channels; ++ch)
        buffer.clear (ch, 0, numSamples);
    std::fill (buffer.getWritePointer (0), buffer.getWritePointer (0) + numSamples, leftValue);
    if (channels > 1)
        std::fill (buffer.getWritePointer (1), buffer.getWritePointer (1) + numSamples, rightValue);

    const bool ok = writer->writeFromAudioSampleBuffer (buffer, 0, numSamples);
    writer.reset();
    return ok;
}

bool writeTestMidi (const juce::File& file, int ticksPerQuarterNote, int microsecondsPerQuarter)
{
    juce::MidiFile midi;
    midi.setTicksPerQuarterNote (ticksPerQuarterNote);

    juce::MidiMessageSequence sequence;
    sequence.addEvent (juce::MidiMessage::tempoMetaEvent (microsecondsPerQuarter), 0.0);
    sequence.addEvent (juce::MidiMessage::noteOn (1, 60, static_cast<juce::uint8> (100)), 0.0);
    sequence.addEvent (juce::MidiMessage::controllerEvent (1, 7, 110), 240.0);
    sequence.addEvent (juce::MidiMessage::noteOff (1, 60, static_cast<juce::uint8> (0)), 480.0);
    midi.addTrack (sequence);

    auto fileStream = file.createOutputStream();
    if (fileStream == nullptr)
        return false;
    std::unique_ptr<juce::OutputStream> stream (std::move (fileStream));
    const bool ok = midi.writeTo (*stream, 1);
    stream.reset();
    return ok;
}

//==============================================================================
void testCountInMath()
{
    std::printf ("[count-in math]\n");
    check (AudioEngine::computeCountInSamples (120.0, 48000.0) == 192000, "120 bpm @ 48k => 4 s = 192000 samples");
    check (AudioEngine::computeCountInSamples (60.0, 44100.0) == 352800, "60 bpm @ 44.1k => 8 s = 352800 samples");
    check (AudioEngine::computeCountInSamples (90.0, 48000.0) == 256000, "90 bpm @ 48k => 5.333 s");
}

void testCountInAndRecording()
{
    std::printf ("[count-in + audio recording]\n");
    AudioEngine engine (false, false);
    constexpr int blockSize = 256;
    constexpr double sr = 48000.0;
    engine.prepareDsp (sr, blockSize, 2, 2);
    engine.setTrackMode (0, TrackMode::audio);
    engine.setTrackInputRouting (0, InputRouting::input1);
    engine.setTrackGain (0, 1.0);
    engine.setMasterGain (1.0);
    engine.setAuxReturnGain (0.0f);
    armOnly (engine, 0);
    engine.setBpm (120.0);

    juce::String error;
    check (engine.requestRecord (error), "requestRecord succeeds when prepared and armed");
    check (error.isEmpty(), "no error message on successful record request");

    // 192000 samples count-in / 256 = 750 blocks exactly.
    int countInBlocks = 0;
    float totalClickPeak = 0.0f;
    while (engine.getTransportMode() == TransportMode::countIn || countInBlocks == 0)
    {
        auto out = runBlocks (engine, 1, blockSize, 0.0f, 0.0f);
        totalClickPeak = std::max (totalClickPeak, peak (out.left));
        ++countInBlocks;
        if (engine.getTransportMode() == TransportMode::recording)
            break;
        if (countInBlocks > 2000)
            break;
    }

    check (engine.getTransportMode() == TransportMode::recording, "transport enters recording after count-in");
    check (countInBlocks == 750, "count-in lasts exactly 2 bars of 4/4 at 120 bpm (750 blocks of 256)");
    check (totalClickPeak > 0.05f, "count-in produces audible click signal");
    check (engine.getCountInBarsRemaining() == 0 || engine.getTransportMode() != TransportMode::countIn,
           "no count-in left once recording starts");

    // Record 200 blocks (51200 samples) of 0.5 DC on input 1.
    const int recordBlocks = 200;
    const auto recorded = runBlocks (engine, recordBlocks, blockSize, 0.5f, -0.25f);
    checkNear (recorded.left[100], 0.5, 1.0e-4, "live input is monitored through mixer (left)");
    checkNear (recorded.right[100], 0.5, 1.0e-4, "mono input 1 is duplicated to both channels");
    checkNear (engine.getTransportSeconds(), 51200.0 / sr, 1.0e-3, "transport position advances during recording");

    engine.requestStop();
    runBlocks (engine, 1, blockSize, 0.0f, 0.0f);
    check (engine.getTransportMode() == TransportMode::stopped, "transport stops after requestStop");
    check (engine.getTransportSample() == 51200, "transport sample equals recorded length after stop");

    engine.finalizeIfNeeded();
    auto clip = engine.getAudioClip (0);
    check (clip != nullptr, "recording pass creates an audio clip on the armed track");
    if (clip != nullptr)
    {
        check (clip->audio.getNumSamples() == 51200, "clip length matches recorded samples");
        checkNear (clip->audio.getSample (0, 1000), 0.5, 1.0e-4, "clip stores raw input channel 1");
        checkNear (clip->audio.getSample (1, 1000), 0.5, 1.0e-4, "clip right channel duplicates mono input");
        checkNear (clip->lengthSeconds(), 51200.0 / sr, 1.0e-6, "clip length in seconds");
    }
    check (engine.getAudioClip (1) == nullptr, "unarmed track records nothing");
    check (engine.isDirty(), "recording marks the session dirty");

    // Playback after recording reads from the clip even though input is silent.
    engine.setTrackArmed (0, false);
    engine.requestRtz();
    runBlocks (engine, 1, blockSize, 0.0f, 0.0f);
    check (engine.getTransportSample() == 0, "RTZ resets transport to zero");
    engine.requestPlay();
    auto playback = runBlocks (engine, 4, blockSize, 1.0f, 1.0f);
    checkNear (playback.left[300], 0.5, 1.0e-4, "unarmed track 1 plays its clip instead of live input");
    engine.requestStop();
    runBlocks (engine, 1, blockSize, 0.0f, 0.0f);
    check (engine.getTransportMode() == TransportMode::stopped, "playback stop works");

    // Route track 2 to input 2 and record simultaneously with track 0 to verify channel separation.
    engine.resetToUnsavedProject ("Routing");
    engine.prepareDsp (sr, blockSize, 4, 2);
    engine.setTrackMode (0, TrackMode::audio);
    engine.setTrackMode (1, TrackMode::audio);
    engine.setTrackInputRouting (0, InputRouting::input1);
    engine.setTrackInputRouting (1, InputRouting::input2);
    engine.setTrackGain (0, 1.0);
    engine.setTrackGain (1, 1.0);
    engine.setMasterGain (1.0);
    for (int t = 0; t < kNumTracks; ++t)
        engine.setTrackArmed (t, t < 2);
    engine.setBpm (120.0);
    check (engine.requestRecord (error), "second recording request succeeds");
    for (int i = 0; i < 800 && engine.getTransportMode() != TransportMode::recording; ++i)
        runBlocks (engine, 1, blockSize, 0.0f, 0.0f);
    runBlocks (engine, 50, blockSize, 0.25f, 0.75f, 0.0f, 0.0f, 4);
    engine.requestStop();
    runBlocks (engine, 1, blockSize, 0.0f, 0.0f);
    engine.finalizeIfNeeded();
    auto clipA = engine.getAudioClip (0);
    auto clipB = engine.getAudioClip (1);
    check (clipA != nullptr && clipB != nullptr, "both armed tracks produce clips");
    if (clipA != nullptr && clipB != nullptr)
    {
        checkNear (clipA->audio.getSample (0, 10), 0.25, 1.0e-4, "track 1 capures input 1");
        checkNear (clipA->audio.getSample (1, 10), 0.25, 1.0e-4, "track 1 input 1 duplicated to right");
        checkNear (clipB->audio.getSample (0, 10), 0.75, 1.0e-4, "track 2 capures input 2");
        checkNear (clipB->audio.getSample (1, 10), 0.75, 1.0e-4, "track 2 input 2 duplicated to right");
    }

    // 4-input recording: stereo 3+4 on a single track.
    engine.resetToUnsavedProject ("Inputs34");
    engine.prepareDsp (sr, blockSize, 4, 2);
    engine.setTrackInputRouting (0, InputRouting::stereo34);
    engine.setTrackGain (0, 1.0);
    engine.setMasterGain (1.0);
    engine.setAuxReturnGain (0.0f);
    armOnly (engine, 0);
    check (engine.requestRecord (error), "record request for stereo 3+4");
    for (int i = 0; i < 800 && engine.getTransportMode() != TransportMode::recording; ++i)
        runBlocks (engine, 1, blockSize, 0.0f, 0.0f);
    runBlocks (engine, 20, blockSize, 0.1f, 0.2f, 0.3f, -0.6f, 4);
    engine.requestStop();
    runBlocks (engine, 1, blockSize, 0.0f, 0.0f);
    engine.finalizeIfNeeded();
    auto clip34 = engine.getAudioClip (0);
    check (clip34 != nullptr, "stereo 3+4 recording produces clip");
    if (clip34 != nullptr)
    {
        checkNear (clip34->audio.getSample (0, 10), 0.3, 1.0e-4, "stereo 3+4 left uses input 3");
        checkNear (clip34->audio.getSample (1, 10), -0.6, 1.0e-4, "stereo 3+4 right uses input 4");
    }
}

void testRoutingRules()
{
    std::printf ("[input routing rules]\n");
    AudioEngine engine (false, false);
    engine.prepareDsp (48000.0, 256, 2, 2);

    check (engine.isRoutingAvailable (0, InputRouting::input1), "input 1 available with 2 inputs");
    check (engine.isRoutingAvailable (0, InputRouting::stereo12), "stereo 1+2 available with 2 inputs");
    check (! engine.isRoutingAvailable (0, InputRouting::input3), "input 3 hidden with 2-input interface");
    check (! engine.isRoutingAvailable (0, InputRouting::input4), "input 4 hidden with 2-input interface");
    check (! engine.isRoutingAvailable (0, InputRouting::stereo34), "stereo 3+4 hidden with 2-input interface");

    engine.prepareDsp (48000.0, 256, 4, 2);
    check (engine.isRoutingAvailable (0, InputRouting::input3), "input 3 available with 4-input interface");
    check (engine.isRoutingAvailable (0, InputRouting::input4), "input 4 available with 4-input interface");
    check (engine.isRoutingAvailable (0, InputRouting::stereo34), "stereo 3+4 available with 4-input interface");

    engine.setTrackInputRouting (0, InputRouting::input3);
    check (engine.getTrackInputRouting (0) == InputRouting::input3, "track 1 takes inputs 3");
    engine.setTrackInputRouting (1, InputRouting::stereo34);
    check (engine.getTrackInputRouting (1) == InputRouting::stereo34, "track 2 takes inputs 3+4");
    check (engine.getTrackInputRouting (0) == InputRouting::stereo12,
           "only one track at a time may use inputs 3/4 (track 1 falls back to 1+2)");

    engine.setTrackInputRouting (2, InputRouting::input4);
    check (engine.getTrackInputRouting (2) == InputRouting::input4, "track 3 takes input 4");
    check (engine.getTrackInputRouting (1) == InputRouting::stereo12, "track 2 falls back when track 3 takes 3/4");
    check (engine.getTrackInputRouting (0) == InputRouting::stereo12, "track 1 untouched");

    engine.sanitizeRoutingForInputCount (2);
    check (engine.getTrackInputRouting (2) == InputRouting::stereo12, "3/4 routings fall back to stereo 1+2 on 2-input device");
}

void testMixerSignalPath()
{
    std::printf ("[mixer signal path]\n");
    AudioEngine engine (false, false);
    constexpr int blockSize = 256;
    engine.prepareDsp (48000.0, blockSize, 2, 2);
    engine.setBpm (120.0);
    for (int t = 0; t < kNumTracks; ++t)
        engine.setTrackArmed (t, false);
    engine.installSyntheticAudioClip (0, 2.0, 440.0, 0.4);
    auto clip = engine.getAudioClip (0);
    check (clip != nullptr && clip->audio.getNumSamples() == 96000, "synthetic clip has 2 s length");

    // gain 0.8 * master 0.8 = 0.64
    engine.requestPlay();
    auto out = runBlocks (engine, 25, blockSize, 0.0f, 0.0f);
    checkNear (out.left[200], clip->audio.getSample (0, 200) * 0.64f, 1.0e-4, "clip playback passes fader and master gain");
    checkNear (out.right[200], clip->audio.getSample (1, 200) * 0.64f, 1.0e-4, "right channel follows clip and gains");

    // Pan hard right mutes the left output.
    engine.setTrackPan (0, 1.0f);
    auto panned = runBlocks (engine, 5, blockSize, 0.0f, 0.0f);
    checkNear (panned.left[100], 0.0, 1.0e-5, "pan hard right silences left");
    const auto clipIndex = static_cast<std::size_t> (25) * blockSize + 100;
    checkNear (panned.right[100], clip->audio.getSample (1, static_cast<int> (clipIndex)) * 0.64f, 1.0e-4,
               "pan hard right keeps right at unity");
    engine.setTrackPan (0, 0.0f);

    // Mute silences everything.
    engine.setTrackMuted (0, true);
    auto muted = runBlocks (engine, 3, blockSize, 0.0f, 0.0f);
    checkNear (rms (muted.left), 0.0, 1.0e-6, "muted track is silent in master");
    engine.setTrackMuted (0, false);

    // Aux send adds the returned signal: send 1.0, return 0.5 -> extra 0.5x.
    engine.setTrackAuxSend (0, 1.0f);
    engine.setAuxReturnGain (0.5f);
    auto auxOut = runBlocks (engine, 3, blockSize, 0.0f, 0.0f);
    const auto auxClipIndex = static_cast<std::size_t> (33) * blockSize + 100;
    const float baseValue = clip->audio.getSample (0, static_cast<int> (auxClipIndex)) * 0.64f;
    checkNear (auxOut.left[100], baseValue * 1.5f, 1.0e-4, "aux send/return sums into master with return gain");

    // Track tone controls alter the signal (high shelf boost increases high-frequency content).
    engine.setTrackAuxSend (0, 0.0f);
    engine.setAuxReturnGain (0.8f);
    engine.setTrackLowDb (0, 0.0f);
    engine.setTrackHighDb (0, 0.0f);

    // Disarmed clip playback ends automatically at the clip end.
    engine.requestRtz();
    runBlocks (engine, 1, blockSize, 0.0f, 0.0f);
    engine.requestPlay();
    // 96000 samples = 375 blocks; transport should stop right at the end.
    runBlocks (engine, 380, blockSize, 0.0f, 0.0f);
    check (engine.getTransportMode() == TransportMode::stopped, "playback stops at the end of the longest clip");
    check (engine.getTransportSample() == 96000, "transport parks at clip end");

    // Live input monitoring while stopped, and mix of tracks.
    engine.setTrackMuted (0, false);
    engine.setTrackMuted (1, true);
    engine.setTrackMuted (2, true);
    engine.setTrackMuted (3, true);
    engine.setTrackGain (0, 0.5);
    engine.setMasterGain (1.0);
    auto live = runBlocks (engine, 2, blockSize, 0.4f, -0.6f);
    checkNear (live.left[100], 0.2, 1.0e-4, "stopped armed track monitors live input through fader");
    checkNear (live.right[100], 0.2, 1.0e-4, "mono input 1 is duplicated when monitoring");
}

void testMidiRecordingAndPlayback()
{
    std::printf ("[MIDI recording]\n");
    AudioEngine engine (false, false);
    constexpr int blockSize = 256;
    engine.prepareDsp (48000.0, blockSize, 2, 2);
    engine.setTrackMode (0, TrackMode::midi);
    engine.setTrackMode (1, TrackMode::audio);
    engine.setTrackMidiChannel (0, 1);
    armOnly (engine, 0);
    engine.setBpm (120.0);

    juce::String error;
    check (engine.requestRecord (error), "record request for MIDI track");
    for (int i = 0; i < 800 && engine.getTransportMode() != TransportMode::recording; ++i)
        runBlocks (engine, 1, blockSize, 0.0f, 0.0f);
    check (engine.getTransportMode() == TransportMode::recording, "MIDI recording starts after count-in");

    runBlocks (engine, 2, blockSize, 0.0f, 0.0f);
    engine.handleIncomingMidiMessage (nullptr, juce::MidiMessage::noteOn (1, 60, static_cast<juce::uint8> (100)));
    runBlocks (engine, 1, blockSize, 0.0f, 0.0f);
    // Channel 2 should be filtered out by the channel-1 setting.
    engine.handleIncomingMidiMessage (nullptr, juce::MidiMessage::noteOn (2, 64, static_cast<juce::uint8> (100)));
    runBlocks (engine, 1, blockSize, 0.0f, 0.0f);
    engine.handleIncomingMidiMessage (nullptr, juce::MidiMessage::noteOff (1, 60));
    runBlocks (engine, 1, blockSize, 0.0f, 0.0f);
    engine.requestStop();
    runBlocks (engine, 1, blockSize, 0.0f, 0.0f);
    engine.finalizeIfNeeded();

    auto clip = engine.getMidiClip (0);
    check (clip != nullptr, "MIDI recording produces a MIDI clip");
    if (clip != nullptr)
    {
        bool hasNoteOn = false, hasNoteOff = false, hasOtherChannel = false;
        for (const auto& ev : clip->events)
        {
            if ((ev.status & 0xF0) == 0x90 && ev.data1 == 60 && (ev.status & 0x0F) == 0)
                hasNoteOn = true;
            if (((ev.status & 0xF0) == 0x80 || (ev.status & 0xF0) == 0x90) && ev.data1 == 60
                && (ev.status & 0x0F) == 0)
                hasNoteOff = true;
            if (ev.data1 == 64)
                hasOtherChannel = true;
            check (ev.timeSamples < 6 * blockSize, "MIDI event times stay inside the recorded pass");
        }
        check (hasNoteOn, "MIDI clip contains the recorded note-on");
        check (hasNoteOff, "MIDI clip contains the recorded note-off");
        check (! hasOtherChannel, "MIDI channel filter drops events from other channels");
        check (clip->lengthSeconds > 0.02, "MIDI clip length reflects the pass duration");
    }
    check (engine.getAudioClip (0) == nullptr, "MIDI track does not create an audio clip");

    // Synthetic MIDI clip installs and has events.
    engine.installSyntheticMidiClip (0, 2.0);
    auto synth = engine.getMidiClip (0);
    check (synth != nullptr && synth->events.size() >= 16, "synthetic MIDI clip generated");
}

void testExport()
{
    std::printf ("[WAV export]\n");
    AudioEngine engine (false, false);
    constexpr int blockSize = 256;
    engine.prepareDsp (48000.0, blockSize, 2, 2);
    for (int t = 0; t < kNumTracks; ++t)
        engine.setTrackArmed (t, false);
    engine.installSyntheticAudioClip (0, 2.0, 220.0, 0.35);
    engine.installSyntheticAudioClip (3, 1.5, 660.0, 0.25);

    const auto dir = makeTempDir ("export");
    const auto outFile = dir.getChildFile ("mix.wav");
    double seconds = 0.0;
    juce::String error;
    check (engine.renderMixdownBlocking (outFile, &seconds, error), "mixdown render succeeds: " + error);
    check (outFile.existsAsFile() && outFile.getSize() > 1000, "exported WAV file exists");
    checkNear (seconds, 4.0, 1.0e-6, "export length = longest clip (2 s) + 2 s tail");

    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatReader> reader (wav.createReaderFor (outFile.createInputStream().release(), true));
    check (reader != nullptr, "exported file can be read as WAV");
    if (reader != nullptr)
    {
        checkNear (reader->sampleRate, 48000.0, 1.0e-6, "export sample rate");
        check (reader->numChannels == 2, "export is stereo");
        check (reader->bitsPerSample == 24, "export is 24-bit");
        check (reader->lengthInSamples == 192000, "export length = 96000 + 96000 samples");

        juce::AudioBuffer<float> buffer (2, static_cast<int> (reader->lengthInSamples));
        reader->read (&buffer, 0, static_cast<int> (reader->lengthInSamples), 0, true, true);
        float maxValue = 0.0f;
        for (int ch = 0; ch < 2; ++ch)
            maxValue = std::max (maxValue, buffer.getMagnitude (ch, 0, buffer.getNumSamples()));
        check (maxValue > 0.05f && maxValue <= 1.0f, "export contains non-silent, bounded audio");

        // Silence in the tail (no reverb here).
        check (buffer.getMagnitude (0, 96000 + 5000, 48000) < 1.0e-4f, "export tail is silent without effects");
    }

    // Realtime render vs offline export should match sample-for-sample.
    engine.requestPlay();
    auto realtime = runBlocks (engine, 376, blockSize, 0.0f, 0.0f);
    juce::AudioBuffer<float> buffer (2, static_cast<int> (reader->lengthInSamples));
    reader->read (&buffer, 0, static_cast<int> (reader->lengthInSamples), 0, true, true);
    double sumDiff = 0.0;
    for (int i = 0; i < 376 * blockSize; ++i)
    {
        const double d = realtime.left[static_cast<std::size_t> (i)] - buffer.getSample (0, i);
        sumDiff += d * d;
    }
    const double rmsDiff = std::sqrt (sumDiff / static_cast<double> (376 * blockSize));
    check (rmsDiff < 1.0e-4, "offline export matches realtime mix (rms diff " + juce::String (rmsDiff, 8) + ")");

    AudioEngine emptyEngine (false, false);
    emptyEngine.prepareDsp (48000.0, blockSize, 2, 2);
    juce::String emptyError;
    check (! emptyEngine.renderMixdownBlocking (makeTempDir ("export_empty").getChildFile ("none.wav"), nullptr, emptyError),
           "export fails cleanly when there is no content");
    check (emptyError.isNotEmpty(), "empty export provides an error message");
}

void testProjectRoundtrip()
{
    std::printf ("[project save/load]\n");
    AudioEngine engine (false, false);
    constexpr int blockSize = 256;
    engine.prepareDsp (48000.0, blockSize, 4, 2);
    engine.setProjectName ("Tape Sketches #1");
    engine.setBpm (132.0);
    engine.setTrackMode (0, TrackMode::audio);
    engine.setTrackMode (1, TrackMode::midi);
    engine.setTrackInputRouting (0, InputRouting::input3);
    engine.setTrackInputRouting (2, InputRouting::input2);
    engine.setTrackInputRouting (1, InputRouting::stereo34);
    // input3 on track 0 must have fallen back when track 1 took 3/4.
    engine.setTrackInputRouting (3, InputRouting::stereo34);
    check (engine.getTrackInputRouting (3) == InputRouting::stereo34, "track 4 owns 3+4 before save");
    engine.setTrackGain (0, 1.1);
    engine.setTrackPan (1, -0.35f);
    engine.setTrackTrim (2, 1.25f);
    engine.setTrackLowDb (2, 3.5f);
    engine.setTrackHighDb (2, -2.5f);
    engine.setTrackAuxSend (2, 0.4f);
    engine.setTrackMuted (3, true);
    engine.setTrackMidiChannel (1, 5);
    engine.setTrackArmed (0, true);
    engine.setTrackArmed (1, true);
    engine.setAuxReturnGain (0.65f);
    engine.setMasterGain (0.9);
    engine.installSyntheticAudioClip (0, 1.5, 330.0, 0.4);
    engine.installSyntheticAudioClip (2, 1.0, 550.0, 0.2);
    engine.installSyntheticMidiClip (1, 2.0);

    const auto parent = makeTempDir ("projects");
    juce::String error;
    check (engine.createProjectInFolder ("Tape Sketches #1", parent, error), "createProjectInFolder succeeds: " + error);
    const auto expectedFolder = parent.getChildFile (engine.sanitiseFileName ("Tape Sketches #1"));
    check (engine.getProjectFolder() == expectedFolder, "project folder created with sanitised name");
    check (engine.getProjectFile().existsAsFile(), "project JSON file written");
    check (engine.getProjectFile().getFileExtension() == ".s144", "project uses .s144 extension");
    check (expectedFolder.getChildFile ("Audio/Track_1.wav").existsAsFile(), "track 1 audio clip saved as WAV");
    check (expectedFolder.getChildFile ("Audio/Track_3.wav").existsAsFile(), "track 3 audio clip saved as WAV");
    check (! engine.isDirty(), "saving clears the dirty flag");

    // A second project with the same name in a non-project folder should not be created blindly.
    const auto unrelated = parent.getChildFile ("Occupied");
    unrelated.createDirectory();
    unrelated.getChildFile ("keep.txt").replaceWithText ("hello");
    juce::String unrelatedError;
    check (! engine.createProjectInFolder ("Occupied", parent, unrelatedError), "refuses to take over an unrelated non-empty folder");
    check (unrelated.getChildFile ("keep.txt").existsAsFile(), "unrelated folder content is untouched");

    auto savedFile = engine.getProjectFile();

    // Load into a brand new engine.
    AudioEngine loaded (false, false);
    loaded.prepareDsp (48000.0, blockSize, 4, 2);
    juce::String loadMessage;
    check (loaded.loadProject (savedFile, loadMessage), "loadProject succeeds: " + loadMessage);
    check (loaded.getProjectName() == "Tape Sketches #1", "project name restored");
    check (loaded.getProjectFolder() == expectedFolder, "project folder restored");
    checkNear (loaded.getBpm(), 132.0, 1.0e-9, "bpm restored");
    check (loaded.getTrackMode (1) == TrackMode::midi, "MIDI track mode restored");
    check (loaded.getTrackInputRouting (3) == InputRouting::stereo34, "input routing restored");
    check (loaded.getTrackMidiChannel (1) == 5, "MIDI channel restored");
    check (loaded.isTrackArmed (0) && loaded.isTrackArmed (1) && ! loaded.isTrackArmed (2), "arm states restored");
    check (loaded.isTrackMuted (3), "mute state restored");
    checkNear (loaded.getTrackGain (0), 1.1, 1.0e-6, "track gain restored");
    checkNear (loaded.getTrackPan (1), -0.35, 1.0e-5, "track pan restored");
    checkNear (loaded.getTrackTrim (2), 1.25, 1.0e-5, "track trim restored");
    checkNear (loaded.getTrackLowDb (2), 3.5, 1.0e-5, "track low EQ restored");
    checkNear (loaded.getTrackHighDb (2), -2.5, 1.0e-5, "track high EQ restored");
    checkNear (loaded.getTrackAuxSend (2), 0.4, 1.0e-5, "aux send restored");
    checkNear (loaded.getAuxReturnGain(), 0.65, 1.0e-5, "aux return restored");
    checkNear (loaded.getMasterGain(), 0.9, 1.0e-6, "master gain restored");
    check (! loaded.isDirty(), "freshly loaded project is clean");

    auto originalClip = engine.getAudioClip (0);
    auto loadedClip = loaded.getAudioClip (0);
    check (loadedClip != nullptr && originalClip != nullptr, "track 1 audio clip loaded");
    if (loadedClip != nullptr && originalClip != nullptr)
    {
        check (loadedClip->audio.getNumSamples() == originalClip->audio.getNumSamples(), "audio clip length preserved");
        double maxDiff = 0.0;
        for (int i = 0; i < originalClip->audio.getNumSamples(); i += 97)
        {
            maxDiff = std::max (maxDiff, static_cast<double> (std::abs (loadedClip->audio.getSample (0, i)
                                                                           - originalClip->audio.getSample (0, i))));
            maxDiff = std::max (maxDiff, static_cast<double> (std::abs (loadedClip->audio.getSample (1, i)
                                                                           - originalClip->audio.getSample (1, i))));
        }
        check (maxDiff < 1.0e-4, "audio clip samples preserved within 24-bit tolerance (max diff " + juce::String (maxDiff, 7) + ")");
    }
    auto originalMidi = engine.getMidiClip (1);
    auto loadedMidi = loaded.getMidiClip (1);
    check (loadedMidi != nullptr && originalMidi != nullptr, "track 2 MIDI clip loaded");
    if (loadedMidi != nullptr && originalMidi != nullptr)
    {
        check (loadedMidi->events.size() == originalMidi->events.size(), "MIDI event count preserved");
        check (loadedMidi->events.size() >= 2 && loadedMidi->events[0].data1 == originalMidi->events[0].data1
                   && loadedMidi->events[0].timeSamples == originalMidi->events[0].timeSamples,
               "MIDI event content preserved");
    }
    check (loaded.getAudioClip (2) != nullptr, "track 3 clip loaded");
    check (loaded.getAudioClip (1) == nullptr, "MIDI track has no audio clip after load");
    check (loaded.getMidiClip (0) == nullptr, "audio track has no MIDI clip after load");

    // Export from the loaded project produces audio that matches the original offline render.
    const auto exportA = parent.getChildFile ("a.wav");
    const auto exportB = parent.getChildFile ("b.wav");
    juce::String e1, e2;
    double sa = 0.0, sb = 0.0;
    check (engine.renderMixdownBlocking (exportA, &sa, e1), "original engine exports: " + e1);
    check (loaded.renderMixdownBlocking (exportB, &sb, e2), "loaded engine exports: " + e2);
    checkNear (sa, sb, 1.0e-3, "export durations match after reload");
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatReader> ra (wav.createReaderFor (exportA.createInputStream().release(), true));
    std::unique_ptr<juce::AudioFormatReader> rb (wav.createReaderFor (exportB.createInputStream().release(), true));
    if (ra != nullptr && rb != nullptr)
    {
        const auto len = static_cast<int> (std::min (ra->lengthInSamples, rb->lengthInSamples));
        juce::AudioBuffer<float> ba (2, len), bb (2, len);
        ra->read (&ba, 0, len, 0, true, true);
        rb->read (&bb, 0, len, 0, true, true);
        float maxDiff = 0.0f;
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < len; i += 7)
                maxDiff = std::max (maxDiff, std::abs (ba.getSample (ch, i) - bb.getSample (ch, i)));
        check (maxDiff < 1.0e-3f, "mixdown after project reload matches original (max diff " + juce::String (maxDiff, 7) + ")");
    }

    // Round-trip a second save after changing parameters.
    loaded.setTrackGain (0, 0.5);
    loaded.setProjectName ("Renamed Session");
    check (loaded.saveProject (error), "saveProject after edits succeeds: " + error);
    AudioEngine third (false, false);
    third.prepareDsp (48000.0, blockSize, 4, 2);
    juce::String m3;
    check (third.loadProject (savedFile, m3), "renamed project loads: " + m3);
    check (third.getProjectName() == "Renamed Session", "renamed project name persisted");
    checkNear (third.getTrackGain (0), 0.5, 1.0e-6, "edited gain persisted");

    // Corrupt file handling.
    auto badFile = parent.getChildFile ("bad.s144");
    badFile.replaceWithText ("{ not really json");
    AudioEngine bad (false, false);
    juce::String badError;
    check (! bad.loadProject (badFile, badError), "invalid project file rejected");
    check (badError.isNotEmpty(), "invalid project gives an error message");
    check (! bad.loadProject (parent.getChildFile ("missing.s144"), badError), "missing project file rejected");
}

void testTransportPlayHeadSync()
{
    std::printf ("[transport playhead / host sync]\n");
    HostPlayHead head;

    head.update (120.0, 48000.0, 48000, true, false);
    auto pos = head.getPosition();
    check (pos.hasValue(), "playhead reports position information");
    if (pos.hasValue())
    {
        check (pos->getTimeInSamples().hasValue() && *pos->getTimeInSamples() == 48000,
               "playhead time in samples matches transport sample");
        check (pos->getTimeInSeconds().hasValue() && std::abs (*pos->getTimeInSeconds() - 1.0) < 1.0e-9,
               "playhead time in seconds matches sample rate");
        check (pos->getBpm().hasValue() && std::abs (*pos->getBpm() - 120.0) < 1.0e-9,
               "playhead reports tempo in BPM");
        const auto sig = pos->getTimeSignature();
        check (sig.hasValue() && sig->numerator == 4 && sig->denominator == 4,
               "playhead reports 4/4 time signature");
        check (pos->getPpqPosition().hasValue() && std::abs (*pos->getPpqPosition() - 2.0) < 1.0e-9,
               "1 s at 120 BPM is 2 quarter notes of PPQ");
        check (pos->getPpqPositionOfLastBarStart().hasValue()
                   && std::abs (*pos->getPpqPositionOfLastBarStart()) < 1.0e-9,
               "bar start PPQ is zero in the first bar");
        check (pos->getBarCount().hasValue() && *pos->getBarCount() == 0,
               "bar count is zero in the first bar");
        check (pos->getIsPlaying() && ! pos->getIsRecording() && ! pos->getIsLooping(),
               "playing state is exposed without recording or looping");
    }

    // 3 s at 120 BPM = 6 quarter notes: second bar starts at PPQ 4.
    head.update (120.0, 48000.0, 144000, true, false);
    pos = head.getPosition();
    if (pos.hasValue())
    {
        checkNear (*pos->getPpqPosition(), 6.0, 1.0e-9, "3 s at 120 BPM = PPQ 6");
        checkNear (*pos->getPpqPositionOfLastBarStart(), 4.0, 1.0e-9, "bar start PPQ is 4 in bar 2");
        check (*pos->getBarCount() == 1, "bar count advances to 1 in bar 2");
    }

    // Tempo changes are reflected immediately; 90 BPM at 1 s = 1.5 quarter notes.
    head.update (90.0, 48000.0, 48000, true, true);
    pos = head.getPosition();
    if (pos.hasValue())
    {
        check (std::abs (*pos->getBpm() - 90.0) < 1.0e-9, "tempo change reaches playhead");
        checkNear (*pos->getPpqPosition(), 1.5, 1.0e-9, "1 s at 90 BPM = PPQ 1.5");
        check (pos->getIsPlaying() && pos->getIsRecording(), "recording implies playing and recording flags");
    }

    // Stopped transport still reports tempo and the parked sample position.
    head.update (120.0, 48000.0, 96000, false, false);
    pos = head.getPosition();
    if (pos.hasValue())
    {
        check (! pos->getIsPlaying() && ! pos->getIsRecording(), "stopped transport is not rolling");
        check (*pos->getTimeInSamples() == 96000 && *pos->getPpqPosition() == 4.0,
               "stopped playhead keeps parked position and PPQ");
    }
}

void testPluginHosting()
{
    std::printf ("[plug-in hosting]\n");
    AudioEngine engine (false, false);
    engine.prepareDsp (48000.0, 256, 2, 2);

    // Seed a stale entry for a plug-in file that does not exist: a full rescan
    // must drop it from the library instead of merging it forever.
    juce::PluginDescription ghost;
    ghost.name = "Ghost Removed Plug-in";
    ghost.descriptiveName = ghost.name;
    ghost.pluginFormatName = "VST3";
    ghost.fileOrIdentifier = "/tmp/studio144-missing/Ghost Removed.vst3";
    ghost.uniqueId = 0x51445331;
    ghost.deprecatedUid = 0x51445331;
    engine.getKnownPlugins().addType (ghost);
    check (engine.getAvailablePlugins().size() == 1, "stale plug-in entry present before rescan");
    const int revisionBefore = engine.getPluginLibraryRevision();

    engine.scanPluginsBlocking();
    auto available = engine.getAvailablePlugins();
    bool ghostStillPresent = false;
    for (const auto& desc : available)
        if (desc.name == ghost.name)
            ghostStillPresent = true;
    check (! ghostStillPresent, "rescan removes plug-in entries whose files are gone");
    check (engine.getPluginLibraryRevision() > revisionBefore, "rescan bumps the plug-in library revision");
    std::printf ("  scanned %d plug-in(s)\n", available.size());
    check (! engine.isPluginScanRunning(), "plugin scan finished");

    // Prefer an audio effect (the installed MIDI-only utility effects are valid hosts
    // targets too, but they do not necessarily pass audio through unmodified).
    const juce::PluginDescription* chosenEffect = nullptr;
    const juce::PluginDescription* fallbackEffect = nullptr;
    const juce::PluginDescription* chosenInstrument = nullptr;
    for (const auto& desc : available)
    {
        std::printf ("   - %s [%s]%s\n", desc.name.toRawUTF8(), desc.pluginFormatName.toRawUTF8(),
                     desc.isInstrument ? " (instrument)" : "");
        if (desc.isInstrument && chosenInstrument == nullptr)
            chosenInstrument = &desc;
        if (! desc.isInstrument && fallbackEffect == nullptr)
            fallbackEffect = &desc;
        if (! desc.isInstrument && (desc.name.containsIgnoreCase ("SmallStone")
                                    || desc.name.containsIgnoreCase ("Tremolo")))
            chosenEffect = &desc;
    }
    if (chosenEffect == nullptr)
        chosenEffect = fallbackEffect;

    if (chosenEffect != nullptr)
    {
        juce::String error;
        const int slot = trackSlotId (0, 0);
        // Keep a copy because the array is local.
        const auto description = *chosenEffect;
        const bool loaded = engine.loadPluginAt (slot, description, error);
        std::printf ("  loading effect '%s': %s\n", description.name.toRawUTF8(), loaded ? "ok" : error.toRawUTF8());
        if (loaded)
        {
            auto info = engine.getSlotInfo (slot);
            check (info.hasPlugin && info.loaded, "plug-in shows as loaded in slot info");
            check (info.name.isNotEmpty(), "slot info exposes plug-in name");
            engine.setTrackGain (0, 1.0);
            engine.setMasterGain (1.0);
            engine.setTrackArmed (0, false);
            engine.installSyntheticAudioClip (0, 1.0, 440.0, 0.4);
            engine.requestPlay();
            auto processed = runBlocks (engine, 20, 256, 0.0f, 0.0f);
            check (rms (processed.left) > 1.0e-4f && std::isfinite (rms (processed.left)),
                   "audio passes through hosted plug-in in realtime");

            engine.toggleBypass (slot);
            check (engine.getSlotInfo (slot).bypassed, "bypass toggles on");
            engine.toggleBypass (slot);
            check (! engine.getSlotInfo (slot).bypassed, "bypass toggles off");
            engine.requestStop();
            runBlocks (engine, 1, 256, 0.0f, 0.0f);

            const auto dir = makeTempDir ("plugin");
            const auto out = dir.getChildFile ("fx.wav");
            double seconds = 0.0;
            juce::String exportError;
            check (engine.renderMixdownBlocking (out, &seconds, exportError),
                   "offline export with hosted plug-in succeeds: " + exportError);
            check (out.existsAsFile() && out.getSize() > 1000, "plug-in processed WAV written");

            // Save + reload project with the plug-in in its slot.
            const auto projFolder = dir.getChildFile ("WithPlugin");
            juce::String projError;
            check (engine.createProjectInFolder ("WithPlugin", dir, projError), "project with plug-in saves: " + projError);
            AudioEngine reloaded (false, false);
            reloaded.prepareDsp (48000.0, 256, 2, 2);
            juce::String reloadError;
            check (reloaded.loadProject (engine.getProjectFile(), reloadError), "project with plug-in loads: " + reloadError);
            const auto reloadedInfo = reloaded.getSlotInfo (slot);
            check (reloadedInfo.hasPlugin, "saved plug-in slot restored in project");
            check (reloadedInfo.name == info.name, "saved plug-in identity restored");

            engine.removePluginAt (slot);
            check (! engine.getSlotInfo (slot).hasPlugin, "removePluginAt clears the slot");
        }
    }
    else
    {
        std::printf ("  (no effect plug-ins installed, skipping instantiation checks)\n");
    }

    if (chosenInstrument != nullptr)
    {
        const auto description = *chosenInstrument;
        juce::String error;
        const int slot = trackSlotId (0, 0);
        const bool loaded = engine.loadPluginAt (slot, description, error);
        std::printf ("  loading instrument '%s': %s\n", description.name.toRawUTF8(), loaded ? "ok" : error.toRawUTF8());
        if (loaded)
        {
            engine.removePluginAt (slot);
            engine.resetToUnsavedProject ("Instrument");
            engine.prepareDsp (48000.0, 256, 2, 2);
            check (engine.loadPluginAt (slot, description, error), "instrument loads into MIDI track slot: " + error);
            engine.setTrackMode (0, TrackMode::midi);
            engine.setTrackGain (0, 1.0);
            engine.setMasterGain (1.0);
            engine.installSyntheticMidiClip (0, 1.5);
            engine.requestPlay();
            auto sound = runBlocks (engine, 100, 256, 0.0f, 0.0f);
            std::printf ("  instrument output rms: %.5f\n", rms (sound.left, 0, 25600));
            check (std::isfinite (rms (sound.left)), "instrument output is finite");
            engine.requestStop();
            runBlocks (engine, 1, 256, 0.0f, 0.0f);
            engine.removePluginAt (slot);
        }
    }
}

void testRenderStress()
{
    std::printf ("[DSP edge cases]\n");
    AudioEngine engine (false, false);
    // Process without prepare must be harmless.
    float in[2][64] {};
    float out[2][64] {};
    const float* ins[2] { in[0], in[1] };
    float* outs[2] { out[0], out[1] };
    engine.processAudioBlock (ins, 2, outs, 2, 64);
    check (! engine.isPrepared(), "engine not prepared before prepareDsp");
    juce::String error;
    check (! engine.requestRecord (error), "record request refused when no audio device is prepared");
    check (error.isNotEmpty(), "refused record request explains why");
    engine.prepareDsp (48000.0, 128, 2, 2);
    check (engine.isPrepared(), "engine prepared after prepareDsp");
    // Oversized block is ignored safely.
    std::vector<float> bigL (512, 0.0f), bigR (512, 0.0f);
    float* bigOuts[2] { bigL.data(), bigR.data() };
    engine.processAudioBlock (ins, 2, bigOuts, 2, 512);
    check (peak (bigL) == 0.0f, "oversized block rejected without crashing");

    // Tempo changes affect count-in length.
    engine.setBpm (60.0);
    engine.setTrackArmed (0, true);
    for (int t = 1; t < kNumTracks; ++t)
        engine.setTrackArmed (t, false);
    check (engine.requestRecord (error), "record at 60 bpm requested");
    check (engine.getCountInTotalSamples() == 384000, "2-bar count-in at 60 bpm = 8 s = 384000 samples");
    auto clip = engine.getAudioClip (0);
    check (clip == nullptr, "no clip yet before recording");
}

void testTapeClearing()
{
    std::printf ("[new project / clear track / clear range]\n");

    // ---- New project clears the previous session -------------------------------------
    {
        AudioEngine engine (false, false);
        engine.prepareDsp (48000.0, 256, 2, 2);
        engine.setBpm (144.0);
        engine.installSyntheticAudioClip (0, 1.5, 330.0, 0.4);
        engine.installSyntheticMidiClip (1, 2.0);
        engine.installSyntheticAudioClip (3, 1.0, 550.0, 0.2);
        engine.requestSeek (48000);
        check (engine.hasAnyContent(), "engine has content before creating a fresh project");

        const auto parent = makeTempDir ("fresh_project");
        juce::String error;
        check (engine.createProjectInFolder ("Fresh Start", parent, error, true),
               "createProjectInFolder with fresh session succeeds: " + error);
        check (! engine.hasAnyContent(), "new project clears all recorded clips");
        for (int t = 0; t < kNumTracks; ++t)
            check (engine.getAudioClip (t) == nullptr && engine.getMidiClip (t) == nullptr,
                   "track " + juce::String (t + 1) + " is empty after new project");
        check (engine.getTransportSample() == 0, "new project rewinds transport to zero");
        checkNear (engine.getBpm(), 120.0, 1.0e-9, "new project restores default tempo");
        check (! engine.isDirty(), "fresh project is saved clean");

        AudioEngine reloaded (false, false);
        reloaded.prepareDsp (48000.0, 256, 2, 2);
        juce::String loadMessage;
        check (reloaded.loadProject (engine.getProjectFile(), loadMessage),
               "fresh project file reloads: " + loadMessage);
        check (! reloaded.hasAnyContent(), "saved fresh project contains no old clips");
    }

    // ---- Clear whole track -------------------------------------------------------------
    {
        AudioEngine engine (false, false);
        engine.prepareDsp (48000.0, 256, 2, 2);
        engine.installSyntheticAudioClip (0, 1.0, 440.0, 0.4);
        engine.installSyntheticMidiClip (1, 1.0);
        engine.installSyntheticAudioClip (2, 1.0, 550.0, 0.3);

        const auto parent = makeTempDir ("clear_track");
        juce::String error;
        check (engine.createProjectInFolder ("Clear Track", parent, error),
               "project saves before clearing a track: " + error);
        check (! engine.isDirty(), "dirty flag is clear after save");

        check (engine.clearTrack (0), "clearTrack removes the audio take");
        check (engine.getAudioClip (0) == nullptr, "track 1 audio clip is gone");
        check (engine.isDirty(), "clearing a track marks the project dirty");
        check (! engine.clearTrack (0), "clearing an empty track reports no change");
        check (engine.getAudioClip (2) != nullptr, "other tracks are untouched by clearTrack");

        check (engine.clearTrack (1), "clearTrack removes a MIDI take");
        check (engine.getMidiClip (1) == nullptr, "track 2 MIDI clip is gone");
        check (! engine.clearTrack (-1), "invalid negative track is rejected");
        check (! engine.clearTrack (kNumTracks), "out-of-range track is rejected");
        check (engine.getAudioClip (2) != nullptr, "valid track still intact");
    }

    // ---- Clear a time range from an audio take ------------------------------------------
    {
        AudioEngine engine (false, false);
        engine.prepareDsp (48000.0, 256, 2, 2);
        engine.installSyntheticAudioClip (0, 2.0, 440.0, 0.4);
        engine.installSyntheticAudioClip (1, 2.0, 660.0, 0.2);

        auto clipBefore = engine.getAudioClip (0);
        check (clipBefore != nullptr && clipBefore->audio.getNumSamples() == 96000, "audio take is 96000 samples");
        const int originalSamples = clipBefore != nullptr ? clipBefore->audio.getNumSamples() : 0;

        auto windowPeak = [] (const AudioClip& clip, int start, int count)
        {
            float p = 0.0f;
            for (int ch = 0; ch < clip.audio.getNumChannels(); ++ch)
            {
                const float* data = clip.audio.getReadPointer (ch);
                for (int s = start; s < start + count && s < clip.audio.getNumSamples(); ++s)
                    p = std::max (p, std::abs (data[s]));
            }
            return p;
        };

        check (engine.clearTrackRange (0, 0.5, 1.0), "clearTrackRange erases part of the audio take");
        auto clipAfter = engine.getAudioClip (0);
        check (clipAfter != nullptr, "partial range clear keeps the audio take");
        if (clipAfter != nullptr)
        {
            check (clipAfter->audio.getNumSamples() == originalSamples, "partial range clear preserves take length");
            checkNear (clipAfter->lengthSeconds(), 2.0, 1.0e-9, "partial range clear preserves take duration");
            check (windowPeak (*clipAfter, 24000, 24000) == 0.0f, "samples inside the cleared range are silent");
            check (windowPeak (*clipAfter, 0, 24000) > 0.05f, "audio before the cleared range is untouched");
            check (windowPeak (*clipAfter, 48000, 24000) > 0.05f, "audio after the cleared range is untouched");
            check (windowPeak (*clipAfter, 23900, 100) > 0.0f, "audio just before the boundary survives");
            check (windowPeak (*clipAfter, 48000, 100) > 0.0f, "audio just after the boundary survives");
        }
        check (engine.getAudioClip (1) != nullptr, "other tracks are untouched by range clear");
        check (! engine.clearTrackRange (0, 5.0, 6.0), "range outside the take reports no change");
        check (! engine.clearTrackRange (1, 0.5, 0.5), "empty range is rejected");
        check (! engine.clearTrackRange (9, 0.0, 1.0), "invalid track range clear is rejected");

        check (engine.clearTrackRange (0, 0.0, 5.0), "full-length range clear succeeds");
        check (engine.getAudioClip (0) == nullptr, "clearing the whole take removes the clip");
    }

    // ---- Clear a time range from a MIDI take --------------------------------------------
    {
        AudioEngine engine (false, false);
        engine.prepareDsp (48000.0, 256, 2, 2);
        engine.setTrackMode (0, TrackMode::midi);
        engine.installSyntheticMidiClip (0, 2.0);

        auto midiBefore = engine.getMidiClip (0);
        const std::size_t originalEventCount = midiBefore != nullptr ? midiBefore->events.size() : 0;
        check (originalEventCount == 16, "synthetic MIDI take starts with 16 events");

        // Erase 0.25 s .. 0.75 s: notes 2 and 3 fall completely inside and disappear.
        check (engine.clearTrackRange (0, 0.25, 0.75), "clearTrackRange erases part of the MIDI take");
        auto midiAfter = engine.getMidiClip (0);
        check (midiAfter != nullptr, "partial MIDI range clear keeps the clip");
        if (midiAfter != nullptr)
        {
            check (midiAfter->events.size() == 12, "MIDI events inside the cleared range are removed");
            checkNear (midiAfter->lengthSeconds, 2.0, 1.0e-9, "MIDI clip duration is preserved");
            bool anyInside = false;
            for (const auto& ev : midiAfter->events)
                if (ev.timeSamples >= 12000 && ev.timeSamples < 36000)
                    anyInside = true;
            check (! anyInside, "no MIDI events remain inside the cleared range");
            check (midiAfter->events.size() >= 2 && midiAfter->events.front().timeSamples == 1500,
                   "MIDI event before the cleared range is kept");
        }

        // Erase a range that begins inside the first note and ends inside the second.
        AudioEngine edgeEngine (false, false);
        edgeEngine.prepareDsp (48000.0, 256, 2, 2);
        edgeEngine.setTrackMode (0, TrackMode::midi);
        edgeEngine.installSyntheticMidiClip (0, 2.0);
        // 0.20 s .. 0.40 s = 9600 .. 19200 samples. Note 1 starts at 1500 and ends at 10500;
        // note 2 starts at 13500 and ends at 22500.
        check (edgeEngine.clearTrackRange (0, 0.20, 0.40), "MIDI boundary-crossing clear succeeds");
        auto edge = edgeEngine.getMidiClip (0);
        check (edge != nullptr, "MIDI clip survives a boundary-crossing clear");
        if (edge != nullptr)
        {
            bool hasStartOn = false, hasTruncatedOff = false, hasErasedOn = false, hasOrphanOff = false;
            for (const auto& ev : edge->events)
            {
                const bool noteOn = (ev.status & 0xf0) == 0x90 && ev.data2 > 0;
                const bool noteOff = (ev.status & 0xf0) == 0x80
                                  || ((ev.status & 0xf0) == 0x90 && ev.data2 == 0);
                if (ev.timeSamples == 1500 && noteOn)
                    hasStartOn = true;
                if (ev.timeSamples == 9600 && noteOff)
                    hasTruncatedOff = true;
                if (ev.timeSamples == 13500 && noteOn)
                    hasErasedOn = true;
                if (ev.timeSamples == 22500 && noteOff)
                    hasOrphanOff = true;
            }
            check (hasStartOn, "note starting before the range is kept");
            check (hasTruncatedOff, "note crossing the range start is terminated at the boundary");
            check (! hasErasedOn, "note starting inside the range is removed");
            check (! hasOrphanOff, "note-off after the range belonging to an erased note is dropped");
        }

        // Erasing every note removes the MIDI clip entirely.
        AudioEngine allGone (false, false);
        allGone.prepareDsp (48000.0, 256, 2, 2);
        allGone.setTrackMode (0, TrackMode::midi);
        allGone.installSyntheticMidiClip (0, 0.25);
        check (allGone.clearTrackRange (0, 0.02, 0.25), "clearing every MIDI note succeeds");
        check (allGone.getMidiClip (0) == nullptr, "MIDI clip is removed when no notes remain");
    }
}

void testFileImport()
{
    std::printf ("[file import]\n");

    auto dir = makeTempDir ("import");
    auto stereoWav = dir.getChildFile ("stereo.wav");
    auto monoWav = dir.getChildFile ("mono.wav");
    auto midiFile = dir.getChildFile ("phrase.mid");
    auto badMidi = dir.getChildFile ("broken.mid");
    auto textFile = dir.getChildFile ("notes.txt");

    check (writeTestWav (stereoWav, 44100.0, 2, 4410, 0.5f, -0.25f), "test stereo WAV written");
    check (writeTestWav (monoWav, 48000.0, 1, 9600, 0.25f, 0.25f), "test mono WAV written");
    check (writeTestMidi (midiFile, 480, 500000), "test MIDI file written");
    badMidi.replaceWithText ("not a midi file");
    textFile.replaceWithText ("hello");

    check (AudioEngine::isSupportedAudioFile (stereoWav), "WAV recognised as audio");
    check (AudioEngine::isSupportedMidiFile (midiFile), "MID recognised as MIDI");
    check (! AudioEngine::isSupportedMidiFile (stereoWav), "WAV is not treated as MIDI");
    check (! AudioEngine::isSupportedImportFile (textFile), "text file is not a supported import");
    check (AudioEngine::isSupportedAudioFile (juce::File ("/tmp/loop.FLAC")), "extension matching is case-insensitive");

    AudioEngine engine (false, false);
    engine.prepareDsp (48000.0, 256, 2, 2);
    engine.markClean();

    juce::String error;
    check (engine.importFileToTrack (0, stereoWav, error), "import stereo WAV into track 1");
    check (engine.isDirty(), "importing marks the session dirty");
    auto clip = engine.getAudioClip (0);
    check (clip != nullptr, "imported audio clip exists on track 1");
    if (clip != nullptr)
    {
        check (clip->sampleRate == 44100.0, "imported audio keeps its source sample rate");
        check (clip->audio.getNumChannels() == 2 && clip->audio.getNumSamples() == 4410,
               "imported audio clip has stereo samples at source length");
        checkNear (clip->audio.getSample (0, 100), 0.5, 1.0e-4, "left channel imported");
        checkNear (clip->audio.getSample (1, 100), -0.25, 1.0e-4, "right channel imported");
        checkNear (clip->lengthSeconds(), 0.1, 1.0e-6, "imported clip length matches file length");
    }
    check (engine.getMidiClip (0) == nullptr, "audio import leaves no MIDI clip");
    check (engine.getTrackMode (0) == TrackMode::audio, "audio import keeps audio mode");

    check (engine.importFileToTrack (1, monoWav, error), "import mono WAV into track 2");
    auto monClip = engine.getAudioClip (1);
    check (monClip != nullptr && monClip->audio.getNumChannels() == 2, "mono import is expanded to stereo");
    if (monClip != nullptr && monClip->audio.getNumSamples() > 0)
    {
        checkNear (monClip->audio.getSample (0, 50), 0.25, 1.0e-4, "mono left sample imported");
        checkNear (monClip->audio.getSample (1, 50), 0.25, 1.0e-4, "mono right channel duplicates left");
    }

    // Import a MIDI file onto an audio-mode track: mode switches to MIDI.
    check (engine.importFileToTrack (2, midiFile, error), "import MIDI into track 3");
    check (engine.getTrackMode (2) == TrackMode::midi, "MIDI import switches the track to MIDI mode");
    check (engine.getAudioClip (2) == nullptr, "MIDI import leaves no audio clip");
    auto midiClip = engine.getMidiClip (2);
    check (midiClip != nullptr, "imported MIDI clip exists on track 3");
    if (midiClip != nullptr)
    {
        check (midiClip->events.size() == 3, "MIDI import keeps note and controller events and drops meta events");
        checkNear (midiClip->lengthSeconds, 0.5, 1.0e-6, "MIDI import converts ticks to seconds at the file tempo");
        bool hasNoteOn = false, hasNoteOff = false, hasCc = false;
        for (const auto& ev : midiClip->events)
        {
            const int kind = ev.status & 0xF0;
            if (kind == 0x90 && ev.data1 == 60 && ev.data2 == 100 && ev.timeSamples == 0)
                hasNoteOn = true;
            if ((kind == 0x80 || (kind == 0x90 && ev.data2 == 0))
                && ev.data1 == 60 && ev.timeSamples == 24000)
                hasNoteOff = true;
            if (kind == 0xB0 && ev.data1 == 7 && ev.data2 == 110 && ev.timeSamples == 12000)
                hasCc = true;
        }
        check (hasNoteOn, "imported note-on lands at 0 s");
        check (hasCc, "imported controller lands at 0.25 s (12000 samples at 48 kHz)");
        check (hasNoteOff, "imported note-off lands at 0.5 s (24000 samples at 48 kHz)");
    }

    // MIDI -> audio on the same track clears the old MIDI clip and switches mode back.
    check (engine.importFileToTrack (2, monoWav, error), "audio import replaces a MIDI take");
    check (engine.getTrackMode (2) == TrackMode::audio, "audio import switches the track back to audio mode");
    check (engine.getAudioClip (2) != nullptr && engine.getMidiClip (2) == nullptr,
           "audio replacement clears the previous MIDI clip");

    // Import MIDI on a track that already has audio.
    check (engine.importFileToTrack (0, midiFile, error), "MIDI import replaces an audio take");
    check (engine.getTrackMode (0) == TrackMode::midi, "track mode follows replacement MIDI import");
    check (engine.getAudioClip (0) == nullptr && engine.getMidiClip (0) != nullptr,
           "MIDI replacement clears the previous audio clip");

    // Failures must leave the destination track untouched.
    auto beforeMidi = engine.getMidiClip (0);
    check (! engine.importFileToTrack (0, badMidi, error), "corrupt MIDI import fails");
    check (error.isNotEmpty(), "corrupt MIDI reports an error");
    check (engine.getMidiClip (0) == beforeMidi, "failed MIDI import leaves the existing take untouched");

    auto beforeMono = engine.getAudioClip (1);
    check (! engine.importFileToTrack (1, textFile, error), "unsupported file import fails");
    check (error.isNotEmpty(), "unsupported file reports an error");
    check (engine.getAudioClip (1) == beforeMono, "failed import leaves the existing take untouched");
    check (! engine.importFileToTrack (9, monoWav, error), "invalid destination track is rejected");
    check (! engine.importFileToTrack (1, dir.getChildFile ("missing.wav"), error), "missing file is rejected");

    // Target picking.
    AudioEngine picker (false, false);
    picker.prepareDsp (48000.0, 256, 2, 2);
    check (picker.findImportTargetTrack (false) == 0, "empty session offers track 1 first");
    picker.installSyntheticAudioClip (0, 0.1, 220.0);
    check (picker.findImportTargetTrack (false) == 1, "occupied track 1 is skipped for the next empty track");
    picker.installSyntheticAudioClip (1, 0.1, 220.0);
    picker.installSyntheticAudioClip (2, 0.1, 220.0);
    picker.installSyntheticAudioClip (3, 0.1, 220.0);
    check (picker.findImportTargetTrack (false) == -1, "all full tracks report no free target");
    check (picker.findImportTargetTrack (true, 2) == 2, "explicit drop track is honoured");

    // Imported takes survive project save/load.
    AudioEngine session (false, false);
    session.prepareDsp (48000.0, 256, 2, 2);
    juce::String error2;
    check (session.importFileToTrack (0, stereoWav, error2), "session import audio");
    check (session.importFileToTrack (3, midiFile, error2), "session import MIDI");
    juce::String projectError;
    check (session.createProjectInFolder ("Import Session", dir, projectError), "import project folder created");
    check (session.saveProject (projectError), "import project saved");
    AudioEngine reloaded (false, false);
    reloaded.prepareDsp (48000.0, 256, 2, 2);
    check (reloaded.loadProject (session.getProjectFile(), projectError), "import project reloaded");
    auto reloadedAudio = reloaded.getAudioClip (0);
    check (reloadedAudio != nullptr && reloadedAudio->audio.getNumSamples() == 4410,
           "imported audio clip reloads with its length");
    if (reloadedAudio != nullptr && reloadedAudio->audio.getNumSamples() > 100)
    {
        checkNear (reloadedAudio->audio.getSample (0, 100), 0.5, 1.0e-4, "reloaded audio left channel matches");
        checkNear (reloadedAudio->audio.getSample (1, 100), -0.25, 1.0e-4, "reloaded audio right channel matches");
    }
    check (reloaded.getTrackMode (3) == TrackMode::midi, "imported MIDI track reloads in MIDI mode");
    auto reloadedMidi = reloaded.getMidiClip (3);
    check (reloadedMidi != nullptr && reloadedMidi->events.size() == 3,
           "imported MIDI clip reloads with its events");

    dir.deleteRecursively();
}

void testDataModel()
{
    std::printf ("[data model helpers]\n");
    check (trackSlotId (0, 0) == 0 && trackSlotId (3, 3) == 15, "track insert slot ids 0..15");
    check (sendReturnSlotId (0) == 16 && sendReturnSlotId (3) == 19, "send/return slot ids 16..19");
    check (masterSlotId (0) == 20 && masterSlotId (3) == 23, "master slot ids 20..23");
    check (kTotalSlots == 24, "24 plug-in slots in total (4 per location)");
    check (AudioEngine::sanitiseFileName ("  My/Session:One?  ") == "My_Session_One_", "file name sanitisation");
    check (AudioEngine::sanitiseFileName ("   ") == "Untitled Session", "empty name fallback");
    check (routingUsesExtraInputs (InputRouting::input3), "input 3 counts as extra input");
    check (routingUsesExtraInputs (InputRouting::stereo34), "stereo 3+4 counts as extra input");
    check (! routingUsesExtraInputs (InputRouting::stereo12), "stereo 1+2 is standard");
}
} // namespace

int main()
{
    juce::ScopedJuceInitialiser_GUI juceInit;

    std::printf ("Studio144 engine tests\n======================\n");
    testDataModel();
    testCountInMath();
    testRoutingRules();
    testCountInAndRecording();
    testMixerSignalPath();
    testMidiRecordingAndPlayback();
    testExport();
    testProjectRoundtrip();
    testTapeClearing();
    testFileImport();
    testTransportPlayHeadSync();
    testPluginHosting();
    testRenderStress();

    std::printf ("======================\n%d checks, %d failure(s)\n", testsRun, testsFailed);
    return testsFailed == 0 ? 0 : 1;
}
