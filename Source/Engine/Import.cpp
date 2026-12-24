#include "AudioEngine.h"

#include <algorithm>
#include <cmath>

namespace studio144
{
namespace
{
constexpr double kMaxImportAudioSeconds = 600.0; // 10 minutes

juce::String lowerExtension (const juce::File& file)
{
    return file.getFileExtension().toLowerCase().trimCharactersAtStart (".");
}

bool isAudioExtension (const juce::String& ext)
{
    return ext == "wav" || ext == "wave" || ext == "aif" || ext == "aiff" || ext == "aifc"
        || ext == "flac" || ext == "ogg" || ext == "oga";
}

bool isMidiExtension (const juce::String& ext)
{
    return ext == "mid" || ext == "midi";
}

std::shared_ptr<AudioClip> readAudioFile (const juce::File& file, double fallbackSampleRate,
                                          juce::String& errorMessage)
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();

    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
    if (reader == nullptr)
    {
        errorMessage = "Unsupported or unreadable audio file: " + file.getFileName();
        return nullptr;
    }

    if (reader->lengthInSamples <= 0 || reader->numChannels <= 0)
    {
        errorMessage = "Audio file is empty: " + file.getFileName();
        return nullptr;
    }

    const double sourceRate = reader->sampleRate > 0.0 ? reader->sampleRate : fallbackSampleRate;
    if (sourceRate <= 0.0)
    {
        errorMessage = "Audio file has an invalid sample rate: " + file.getFileName();
        return nullptr;
    }

    const double sourceSeconds = static_cast<double> (reader->lengthInSamples) / sourceRate;
    if (sourceSeconds > kMaxImportAudioSeconds + 1.0e-6)
    {
        errorMessage = "Audio file is longer than the 10 minute import limit: " + file.getFileName();
        return nullptr;
    }

    const int numSamples = static_cast<int> (juce::jmin<juce::int64> (
        reader->lengthInSamples,
        static_cast<juce::int64> (std::ceil (kMaxImportAudioSeconds * sourceRate))));

    const int sourceChannels = juce::jmin (2, static_cast<int> (reader->numChannels));
    juce::AudioBuffer<float> source (sourceChannels, numSamples);
    source.clear();
    if (! reader->read (&source, 0, numSamples, 0, true, true))
    {
        errorMessage = "Could not read audio data from " + file.getFileName();
        return nullptr;
    }

    auto clip = std::make_shared<AudioClip>();
    clip->sampleRate = sourceRate;
    clip->audio.setSize (2, numSamples);
    clip->audio.clear();
    clip->audio.copyFrom (0, 0, source, 0, 0, numSamples);
    clip->audio.copyFrom (1, 0, source, sourceChannels > 1 ? 1 : 0, 0, numSamples);
    return clip;
}

std::shared_ptr<MidiClip> readMidiFile (const juce::File& file, double sampleRate, juce::String& errorMessage)
{
    juce::FileInputStream stream (file);
    if (! stream.openedOk())
    {
        errorMessage = "Could not open MIDI file: " + file.getFileName();
        return nullptr;
    }

    juce::MidiFile midi;
    if (! midi.readFrom (stream))
    {
        errorMessage = "This is not a valid MIDI file: " + file.getFileName();
        return nullptr;
    }

    midi.convertTimestampTicksToSeconds();

    auto clip = std::make_shared<MidiClip>();
    clip->sampleRate = sampleRate;

    double lastSeconds = 0.0;
    for (int t = 0; t < midi.getNumTracks(); ++t)
    {
        const auto* sequence = midi.getTrack (t);
        if (sequence == nullptr)
            continue;

        for (int i = 0; i < sequence->getNumEvents(); ++i)
        {
            const auto* holder = sequence->getEventPointer (i);
            if (holder == nullptr)
                continue;

            const auto& msg = holder->message;
            const int size = msg.getRawDataSize();
            const auto* raw = msg.getRawData();
            if (raw == nullptr || size < 2)
                continue;

            const std::uint8_t status = raw[0];
            // Keep channel voice messages only (no meta, sysex or system messages).
            if (status < 0x80 || status >= 0xF0)
                continue;

            const double seconds = juce::jmax (0.0, msg.getTimeStamp());
            RecordedMidiEvent ev;
            ev.timeSamples = static_cast<int> (std::llround (seconds * sampleRate));
            ev.status = status;
            ev.data1 = static_cast<std::uint8_t> (raw[1] & 0x7F);
            ev.data2 = size > 2 ? static_cast<std::uint8_t> (raw[2] & 0x7F) : static_cast<std::uint8_t> (0);
            clip->events.push_back (ev);
            lastSeconds = juce::jmax (lastSeconds, seconds);
        }
    }

    if (clip->events.empty())
    {
        errorMessage = "The MIDI file contains no playable events: " + file.getFileName();
        return nullptr;
    }

    std::stable_sort (clip->events.begin(), clip->events.end(),
                      [] (const RecordedMidiEvent& a, const RecordedMidiEvent& b)
                      { return a.timeSamples < b.timeSamples; });
    clip->lengthSeconds = juce::jmax (lastSeconds,
                                      static_cast<double> (clip->events.back().timeSamples) / sampleRate);
    return clip;
}
} // namespace

bool AudioEngine::isSupportedAudioFile (const juce::File& file)
{
    return isAudioExtension (lowerExtension (file));
}

bool AudioEngine::isSupportedMidiFile (const juce::File& file)
{
    return isMidiExtension (lowerExtension (file));
}

bool AudioEngine::isSupportedImportFile (const juce::File& file)
{
    const auto ext = lowerExtension (file);
    return isAudioExtension (ext) || isMidiExtension (ext);
}

int AudioEngine::findImportTargetTrack (bool forMidi, int preferredTrack) const
{
    if (juce::isPositiveAndBelow (preferredTrack, kNumTracks))
        return preferredTrack;

    const auto wantedMode = forMidi ? TrackMode::midi : TrackMode::audio;

    // First choice: an empty track already in the matching mode.
    for (int t = 0; t < kNumTracks; ++t)
    {
        const auto& tr = tracks[static_cast<std::size_t> (t)];
        if (static_cast<TrackMode> (tr.mode.load()) == wantedMode
            && tr.audioClip.load (std::memory_order_acquire) == nullptr
            && tr.midiClip.load (std::memory_order_acquire) == nullptr)
            return t;
    }

    // Second choice: any completely empty track (its mode will be switched).
    for (int t = 0; t < kNumTracks; ++t)
    {
        const auto& tr = tracks[static_cast<std::size_t> (t)];
        if (tr.audioClip.load (std::memory_order_acquire) == nullptr
            && tr.midiClip.load (std::memory_order_acquire) == nullptr)
            return t;
    }

    return -1;
}

bool AudioEngine::importFileToTrack (int track, const juce::File& file, juce::String& errorMessage)
{
    errorMessage.clear();

    if (! juce::isPositiveAndBelow (track, kNumTracks))
    {
        errorMessage = "Invalid destination track.";
        return false;
    }

    const auto mode = getTransportMode();
    if (mode == TransportMode::countIn || mode == TransportMode::recording)
    {
        errorMessage = "Stop the recording pass before importing files.";
        return false;
    }

    if (! file.existsAsFile())
    {
        errorMessage = "File not found: " + file.getFileName();
        return false;
    }

    const auto ext = lowerExtension (file);
    const bool audio = isAudioExtension (ext);
    const bool midi = isMidiExtension (ext);
    if (! audio && ! midi)
    {
        errorMessage = "Unsupported file type: " + file.getFileName()
                     + ". Drop WAV, AIFF, FLAC, OGG or MIDI files.";
        return false;
    }

    const double engineRate = currentSampleRate.load() > 0.0 ? currentSampleRate.load() : 48000.0;

    if (audio)
    {
        auto clip = readAudioFile (file, engineRate, errorMessage);
        if (clip == nullptr)
            return false;

        setTrackMode (track, TrackMode::audio);
        auto& tr = tracks[static_cast<std::size_t> (track)];
        tr.midiClip.store (nullptr, std::memory_order_release);
        tr.audioClip.store (clip, std::memory_order_release);
        markDirty();
        sendChangeMessage();
        return true;
    }

    auto clip = readMidiFile (file, engineRate, errorMessage);
    if (clip == nullptr)
        return false;

    setTrackMode (track, TrackMode::midi);
    auto& tr = tracks[static_cast<std::size_t> (track)];
    tr.audioClip.store (nullptr, std::memory_order_release);
    tr.midiClip.store (clip, std::memory_order_release);
    markDirty();
    sendChangeMessage();
    return true;
}

} // namespace studio144
