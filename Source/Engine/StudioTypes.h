#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_devices/juce_audio_devices.h>

#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <memory>
#include <vector>

namespace studio144
{
constexpr int kNumTracks        = 4;
constexpr int kInsertSlots      = 4;
constexpr int kTrackInsertBase  = 0;
constexpr int kSendReturnBase   = kNumTracks * kInsertSlots;          // 16
constexpr int kMasterBase       = kSendReturnBase + kInsertSlots;     // 20
constexpr int kTotalSlots       = kMasterBase + kInsertSlots;         // 24
constexpr int kCountInBars      = 2;
constexpr int kBeatsPerBar      = 4;
constexpr double kMaxRecordSeconds = 180.0;                           // per pass, 3 minutes

inline int trackSlotId (int track, int slot) noexcept { return kTrackInsertBase + track * kInsertSlots + slot; }
inline int sendReturnSlotId (int slot) noexcept       { return kSendReturnBase + slot; }
inline int masterSlotId (int slot) noexcept           { return kMasterBase + slot; }

enum class TrackMode : int { audio = 0, midi = 1 };

/** Audio input routing for one stereo track. */
enum class InputRouting : int
{
    input1 = 0,      // interface input 1 -> L + R
    input2 = 1,      // interface input 2 -> L + R
    stereo12 = 2,    // interface inputs 1 + 2 -> L / R
    input3 = 3,      // interface input 3 -> L + R (4-channel interfaces only)
    input4 = 4,      // interface input 4 -> L + R (4-channel interfaces only)
    stereo34 = 5     // interface inputs 3 + 4 -> L / R (4-channel interfaces only)
};

inline bool routingUsesExtraInputs (InputRouting r) noexcept
{
    return r == InputRouting::input3 || r == InputRouting::input4 || r == InputRouting::stereo34;
}

enum class TransportMode : int
{
    stopped = 0,
    playing = 1,
    countIn = 2,
    recording = 3
};

/** Immutable stereo audio clip held by a track after a recording pass. */
struct AudioClip
{
    juce::AudioBuffer<float> audio;
    double sampleRate = 48000.0;

    double lengthSeconds() const noexcept
    {
        return sampleRate > 0.0 ? static_cast<double> (audio.getNumSamples()) / sampleRate : 0.0;
    }
};

/** Fixed-size channel MIDI message stored in a clip or in the recording buffer. */
struct RecordedMidiEvent
{
    int timeSamples = 0;
    std::uint8_t status = 0;
    std::uint8_t data1 = 0;
    std::uint8_t data2 = 0;
};

struct MidiClip
{
    std::vector<RecordedMidiEvent> events;
    double sampleRate = 48000.0;
    double lengthSeconds = 0.0;
};

struct SlotInfo
{
    int slotId = 0;
    juce::String name;
    juce::String formatName;
    juce::String error;
    bool hasPlugin = false;       // a description exists (maybe offline after project load)
    bool loaded = false;          // the plug-in instance is alive
    bool bypassed = false;
    bool isInstrument = false;
};

struct MixdownResult
{
    bool success = false;
    juce::File file;
    juce::String message;
    double seconds = 0.0;
};

/** Snapshot of everything the offline mixdown renderer needs from one track. */
struct TrackSnapshot
{
    TrackMode mode = TrackMode::audio;
    double gain = 0.8;
    float pan = 0.0f;
    float lowDb = 0.0f;
    float highDb = 0.0f;
    float auxSend = 0.0f;
    bool muted = false;
    std::shared_ptr<const AudioClip> audioClip;
    std::shared_ptr<const MidiClip> midiClip;
};

struct SlotSnapshot
{
    bool bypassed = false;
    juce::PluginDescription description;
    bool hasDescription = false;
    juce::MemoryBlock state;
    std::unique_ptr<juce::AudioPluginInstance> instance;
};

inline juce::String routingName (InputRouting r)
{
    switch (r)
    {
        case InputRouting::input1:   return "IN 1";
        case InputRouting::input2:   return "IN 2";
        case InputRouting::stereo12: return "IN 1+2 STEREO";
        case InputRouting::input3:   return "IN 3";
        case InputRouting::input4:   return "IN 4";
        case InputRouting::stereo34: return "IN 3+4 STEREO";
    }
    return "IN 1";
}

inline juce::String routingShortName (InputRouting r)
{
    switch (r)
    {
        case InputRouting::input1:   return "IN 1";
        case InputRouting::input2:   return "IN 2";
        case InputRouting::stereo12: return "IN 1+2";
        case InputRouting::input3:   return "IN 3";
        case InputRouting::input4:   return "IN 4";
        case InputRouting::stereo34: return "IN 3+4";
    }
    return "IN 1";
}

inline juce::String transportModeName (TransportMode m)
{
    switch (m)
    {
        case TransportMode::stopped:   return "STOP";
        case TransportMode::playing:   return "PLAY";
        case TransportMode::countIn:   return "COUNT-IN";
        case TransportMode::recording: return "REC";
    }
    return "STOP";
}

/**
    Supplies transport, tempo and musical position to hosted plug-ins through JUCE's
    AudioPlayHead. VST3 wrappers translate this into the VST3 ProcessContext, so
    tempo-synced effects and host-synced instruments follow the Studio144 transport.
*/
class HostPlayHead final : public juce::AudioPlayHead
{
public:
    void update (double bpmValue, double sampleRateValue, juce::int64 positionSamples,
                 bool playing, bool recording) noexcept
    {
        bpm = bpmValue > 0.0 ? bpmValue : 120.0;
        sampleRate = sampleRateValue > 0.0 ? sampleRateValue : 48000.0;
        position = juce::jmax<juce::int64> (0, positionSamples);
        isPlaying = playing;
        isRecording = recording;
    }

    juce::Optional<juce::AudioPlayHead::PositionInfo> getPosition() const override
    {
        PositionInfo info;
        const double seconds = sampleRate > 0.0
                                   ? static_cast<double> (position) / sampleRate
                                   : 0.0;
        const double ppq = seconds * bpm / 60.0;
        const double beatsPerBar = static_cast<double> (timeSigNumerator) * 4.0
                                 / static_cast<double> (juce::jmax (1, timeSigDenominator));
        const double barStart = std::floor (ppq / beatsPerBar) * beatsPerBar;

        info.setTimeInSamples (position);
        info.setTimeInSeconds (seconds);
        info.setBpm (bpm);
        info.setTimeSignature (TimeSignature { timeSigNumerator, timeSigDenominator });
        info.setPpqPosition (ppq);
        info.setPpqPositionOfLastBarStart (barStart);
        info.setBarCount (static_cast<juce::int64> (std::floor (ppq / beatsPerBar)));
        info.setIsPlaying (isPlaying);
        info.setIsRecording (isRecording);
        info.setIsLooping (false);
        return info;
    }

private:
    double bpm = 120.0;
    double sampleRate = 48000.0;
    juce::int64 position = 0;
    int timeSigNumerator = 4;
    int timeSigDenominator = 4;
    bool isPlaying = false;
    bool isRecording = false;
};

/**
    Prepares a hosted plug-in for the engine's stereo graph without tripping JUCE's bus
    assertions on mono-only or MIDI-only plug-ins. Mono main buses are promoted to stereo
    whenever the plug-in accepts that layout; otherwise the plug-in keeps its own layout.
*/
inline void configurePluginForStereo (juce::AudioPluginInstance& instance, double sampleRate, int blockSize)
{
    auto layout = instance.getBusesLayout();
    bool layoutChanged = false;

    for (int dir = 0; dir < 2; ++dir)
    {
        const bool isInput = dir == 0;
        if (instance.getBusCount (isInput) > 0)
        {
            const int channels = layout.getNumChannels (isInput, 0);
            if (channels == 1)
            {
                layout.getChannelSet (isInput, 0) = juce::AudioChannelSet::stereo();
                layoutChanged = true;
            }
        }
    }

    if (layoutChanged)
        instance.setBusesLayout (layout);

    instance.setRateAndBufferSizeDetails (sampleRate, blockSize);
    instance.prepareToPlay (sampleRate, blockSize);
}
} // namespace studio144
