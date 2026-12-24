#pragma once

#include "StudioTypes.h"
#include "ShelvingEq.h"

#include <juce_audio_utils/juce_audio_utils.h>

#include <functional>
#include <mutex>
#include <thread>

namespace studio144
{
/**
    The complete four-track recorder, mixer, plug-in host and transport.

    The audio thread only touches atomics, pre-allocated scratch buffers, plug-in
    instances guarded by pluginLock, and pre-allocated recording buffers. All
    project I/O and plug-in management happens on the message thread.
*/
class AudioEngine final : public juce::AudioIODeviceCallback,
                          public juce::MidiInputCallback,
                          public juce::ChangeBroadcaster
{
public:
    //==========================================================================
    AudioEngine (bool openAudioDevice = true, bool useUserSettings = true);
    ~AudioEngine() override;

    //==========================================================================
    // Audio device and transport callbacks
    void audioDeviceIOCallbackWithContext (const float* const* inputChannelData,
                                           int numInputChannels,
                                           float* const* outputChannelData,
                                           int numOutputChannels,
                                           int numSamples,
                                           const juce::AudioIODeviceCallbackContext& context) override;
    void audioDeviceAboutToStart (juce::AudioIODevice* device) override;
    void audioDeviceStopped() override;
    void audioDeviceError (const juce::String& errorMessage) override;
    void handleIncomingMidiMessage (juce::MidiInput* source, const juce::MidiMessage& message) override;

    /** Prepares all DSP state. Called by audioDeviceAboutToStart, and directly by tests/tools. */
    void prepareDsp (double sampleRate, int maxBlockSize, int numInputs, int numOutputs);

    /** Processes one block. numSamples must not exceed the prepared block size. */
    void processAudioBlock (const float* const* inputChannelData,
                            int numInputChannels,
                            float* const* outputChannelData,
                            int numOutputChannels,
                            int numSamples);

    bool isPrepared() const noexcept                 { return dspPrepared.load(); }
    double getSampleRate() const noexcept             { return currentSampleRate.load(); }
    int getInputChannelCount() const noexcept         { return currentInputChannels.load(); }
    int getBlockSize() const noexcept                 { return currentBlockSize.load(); }
    int getOutputChannelCount() const noexcept        { return currentOutputChannels.load(); }
    juce::String getAudioDeviceDescription() const;
    juce::String getMidiStatusText() const;

    juce::AudioDeviceManager& getDeviceManager() noexcept       { return deviceManager; }
    juce::AudioPluginFormatManager& getFormatManager() noexcept  { return formatManager; }
    juce::KnownPluginList& getKnownPlugins() noexcept            { return knownPlugins; }
    juce::PropertiesFile& getProperties() noexcept              { return *properties; }
    void saveAudioSettings();
    void loadAudioSettings();

    //==========================================================================
    // Mixer parameters (message thread)
    void setTrackMode (int track, TrackMode mode);
    TrackMode getTrackMode (int track) const noexcept;

    void setTrackInputRouting (int track, InputRouting routing);
    InputRouting getTrackInputRouting (int track) const noexcept;
    bool isRoutingAvailable (int track, InputRouting routing) const noexcept;
    void sanitizeRoutingForInputCount (int maxInputs);

    void setTrackMidiChannel (int track, int channel); // 0 = omni, 1..16
    int getTrackMidiChannel (int track) const noexcept;

    void setTrackArmed (int track, bool shouldBeArmed);
    bool isTrackArmed (int track) const noexcept;

    void setTrackMuted (int track, bool shouldBeMuted);
    bool isTrackMuted (int track) const noexcept;

    void setTrackGain (int track, double linearGain);
    double getTrackGain (int track) const noexcept;

    void setTrackPan (int track, float pan);
    float getTrackPan (int track) const noexcept;

    void setTrackTrim (int track, float linearGain);
    float getTrackTrim (int track) const noexcept;

    void setTrackLowDb (int track, float db);
    float getTrackLowDb (int track) const noexcept;
    void setTrackHighDb (int track, float db);
    float getTrackHighDb (int track) const noexcept;

    void setTrackAuxSend (int track, float linear);
    float getTrackAuxSend (int track) const noexcept;

    void setAuxReturnGain (float linearGain);
    float getAuxReturnGain() const noexcept;

    void setMasterGain (double linearGain);
    double getMasterGain() const noexcept;

    void setBpm (double newBpm);
    double getBpm() const noexcept;

    //==========================================================================
    // Transport
    static juce::int64 computeCountInSamples (double bpm, double sampleRate,
                                               int bars = kCountInBars, int beatsPerBar = kBeatsPerBar);

    /** Starts a two-bar count-in and then records every armed track. */
    bool requestRecord (juce::String& errorMessage);
    void requestPlay();
    void requestStop (bool discardRecording = false);
    void requestRtz();
    void requestSeek (juce::int64 transportSample);
    void finalizeIfNeeded();

    TransportMode getTransportMode() const noexcept   { return static_cast<TransportMode> (transportMode.load()); }
    juce::int64 getTransportSample() const noexcept   { return transportSample.load(); }
    double getTransportSeconds() const noexcept;
    bool isCountInActive() const noexcept             { return getTransportMode() == TransportMode::countIn; }
    juce::int64 getCountInTotalSamples() const noexcept { return countInTotalSamples.load(); }
    juce::int64 getCountInRemainingSamples() const noexcept { return countInRemainingSamples.load(); }
    double getCountInBeatsRemaining() const noexcept;
    int getCountInBarsRemaining() const noexcept;

    double getMaxClipLengthSeconds() const;
    bool hasAnyContent() const;
    bool hasAnyAudioClip() const;

    //==========================================================================
    // Clips, meters and preview/test helpers
    std::shared_ptr<const AudioClip> getAudioClip (int track) const;
    std::shared_ptr<const MidiClip> getMidiClip (int track) const;
    double getTrackClipLengthSeconds (int track) const;

    float getTrackMeter (int track) const noexcept;
    float getAuxMeter() const noexcept;
    float getMasterMeterL() const noexcept;
    float getMasterMeterR() const noexcept;

    void installSyntheticAudioClip (int track, double seconds, double frequencyHz, double amplitude = 0.4);
    void installSyntheticMidiClip (int track, double seconds);
    void clearTrackClips();

    /** Removes the recorded audio/MIDI clip from one track. Returns true if anything was cleared. */
    bool clearTrack (int track);
    /** Erases the audio/MIDI content between two timeline positions (in seconds), leaving timing intact. */
    bool clearTrackRange (int track, double startSeconds, double endSeconds);

    //==========================================================================
    // File import (drag and drop)
    static bool isSupportedAudioFile (const juce::File& file);
    static bool isSupportedMidiFile (const juce::File& file);
    static bool isSupportedImportFile (const juce::File& file);
    /**
        Imports a WAV/AIFF/FLAC/OGG or MIDI (.mid/.midi) file into one track.
        The track's mode is switched to AUDIO or MIDI to match the file, and
        any existing take on that track is replaced. Returns false and fills
        errorMessage without touching the track when the file cannot be read.
    */
    bool importFileToTrack (int track, const juce::File& file, juce::String& errorMessage);
    /** Picks the best empty track for an import, or -1 if all tracks are occupied. */
    int findImportTargetTrack (bool forMidi, int preferredTrack = -1) const;
    void setPreviewMeters (float track1, float track2, float track3, float track4,
                           float aux, float masterL, float masterR);

    /** Preview/test helper: forces the displayed transport position and mode without the audio thread. */
    void setPreviewTransport (double seconds, TransportMode mode,
                              double countInRemainingSeconds = 0.0, double countInTotalSeconds = 0.0)
    {
        const double sr = currentSampleRate.load();
        transportMode.store (static_cast<int> (mode));
        transportSample.store (static_cast<juce::int64> (std::llround (juce::jmax (0.0, seconds) * sr)));
        countInRemainingSamples.store (static_cast<juce::int64> (std::llround (juce::jmax (0.0, countInRemainingSeconds) * sr)));
        countInTotalSamples.store (static_cast<juce::int64> (std::llround (juce::jmax (0.0, countInTotalSeconds) * sr)));
    }

    //==========================================================================
    // Plug-in hosting
    /** Called on the message thread before a slot's instance is removed or replaced. */
    void setSlotChangeCallback (std::function<void (int)> callback) { slotChangeCallback = std::move (callback); }

    SlotInfo getSlotInfo (int slotId) const;
    bool loadPluginAt (int slotId, const juce::PluginDescription& description, juce::String& errorMessage);
    void removePluginAt (int slotId);
    void toggleBypass (int slotId);
    std::unique_ptr<juce::AudioProcessorEditor> createEditorForSlot (int slotId, juce::String& errorMessage);

    juce::Array<juce::PluginDescription> getAvailablePlugins() const;

    //==========================================================================
    // Plug-in library scanning
    void loadPluginListFromSettings();
    void savePluginListToSettings();
    void startPluginScan();
    void pollPluginScanResults();
    void scanPluginsBlocking();
    /** Increments whenever the scanned plug-in library changes or a scan finishes. */
    int getPluginLibraryRevision() const noexcept { return pluginLibraryRevision.load(); }
    bool isPluginScanRunning() const noexcept { return scanInProgress.load(); }
    int getPluginScanCompletedCount() const noexcept { return scanProgressDone.load(); }
    int getPluginScanTotalCount() const noexcept { return scanProgressTotal.load(); }
    juce::String getPluginScanCurrentName() const;

    //==========================================================================
    // Project management
    bool createProjectInFolder (const juce::String& name, const juce::File& parentFolder, juce::String& errorMessage,
                                bool startFreshSession = false);
    bool saveProject (juce::String& errorMessage);
    bool loadProject (const juce::File& projectFile, juce::String& errorMessage);
    void resetToUnsavedProject (const juce::String& name = "Untitled Session");

    const juce::String& getProjectName() const noexcept      { return projectName; }
    const juce::File& getProjectFolder() const noexcept      { return projectFolder; }
    const juce::File& getProjectFile() const noexcept        { return projectFile; }
    bool hasProjectFolder() const noexcept                   { return projectFolder != juce::File(); }
    void setProjectName (const juce::String& newName);
    bool isDirty() const noexcept                            { return dirty.load(); }
    void markClean() noexcept                                { dirty.store (false); }
    static juce::String sanitiseFileName (const juce::String& name);
    static constexpr const char* projectFileExtension = ".s144";

    //==========================================================================
    // WAV mixdown
    void startMixdown (const juce::File& destination, std::function<void (const MixdownResult&)> onFinished);
    bool renderMixdownBlocking (const juce::File& destination, double* outSeconds, juce::String& errorMessage);
    float getExportProgress() const noexcept;

    /** Adds short room/effect tail after the last clip in exported WAV files. */
    static constexpr double kMixdownTailSeconds = 2.0;

private:
    //==========================================================================
    struct TrackState
    {
        std::atomic<int> mode { static_cast<int> (TrackMode::audio) };
        std::atomic<int> routing { static_cast<int> (InputRouting::stereo12) };
        std::atomic<int> midiChannel { 0 };
        std::atomic<bool> armed { false };
        std::atomic<bool> muted { false };
        std::atomic<double> gain { 0.8 };
        std::atomic<float> pan { 0.0f };
        std::atomic<float> trim { 1.0f };
        std::atomic<float> lowDb { 0.0f };
        std::atomic<float> highDb { 0.0f };
        std::atomic<float> auxSend { 0.0f };
        std::atomic<std::shared_ptr<const AudioClip>> audioClip;
        std::atomic<std::shared_ptr<const MidiClip>> midiClip;
    };

    struct HostSlot
    {
        juce::PluginDescription description;
        juce::MemoryBlock savedState;
        std::unique_ptr<juce::AudioPluginInstance> instance;
        std::atomic<bool> bypassed { false };
        bool hasDescription = false;
        juce::String loadError;
    };

    enum PendingCommand
    {
        commandNone = 0,
        commandPlay,
        commandStop,
        commandStartCountIn,
        commandRtz,
        commandSeek
    };

    struct OfflineGraph
    {
        double sampleRate = 48000.0;
        int blockSize = 512;
        double bpm = 120.0;
        juce::int64 totalSamples = 0;
        HostPlayHead playHead;
        std::array<TrackSnapshot, kNumTracks> tracks;
        std::array<SlotSnapshot, kTotalSlots> slots;
        double auxReturnGain = 0.8;
        double masterGain = 0.8;
    };

    void initDefaultState();
    void markDirty() noexcept { dirty.store (true); }
    void applyPendingCommand();
    void finishRecording (juce::int64 length);
    void renderBlock (TransportMode mode, juce::int64 pos, int numSamples,
                      const float* const* inputs, int numInputs,
                      float* const* outputs, int numOutputs);
    void renderTrack (int track, TransportMode mode, juce::int64 pos, int numSamples,
                      const float* const* inputs, int numInputs);
    void addCountInClicks (float* const* outputs, int numOutputs, int numSamples) noexcept;
    void copyLiveInput (int routing, const float* const* inputs, int numInputs,
                        juce::AudioBuffer<float>& destination, int numSamples) noexcept;
    void copyClipAudio (const AudioClip& clip, juce::int64 pos, juce::AudioBuffer<float>& destination)
        const noexcept;
    void addMidiClipEvents (const MidiClip& clip, juce::int64 pos, int numSamples,
                            juce::MidiBuffer& destination) const;
    void processSlotChainUnlocked (int firstSlot, int slotCount, juce::AudioBuffer<float>& buffer,
                                   juce::MidiBuffer& midi, int numSamples, bool feedMidi);
    juce::int64 getMaxClipLengthSamplesAt (double sampleRate) const;
    std::shared_ptr<OfflineGraph> buildOfflineGraph() const;
    static bool renderOfflineGraph (OfflineGraph& graph, const juce::File& destination,
                                    std::shared_ptr<std::atomic<float>> progress,
                                    double& outSeconds, juce::String& errorMessage);
    void closeAllEditorsViaCallback();

    //==========================================================================
    juce::AudioDeviceManager deviceManager;
    juce::AudioPluginFormatManager formatManager;
    juce::KnownPluginList knownPlugins;
    std::unique_ptr<juce::PropertiesFile> properties;
    std::function<void (int)> slotChangeCallback;

    HostPlayHead playHead;
    std::array<TrackState, kNumTracks> tracks;
    std::array<HostSlot, kTotalSlots> slots;
    juce::CriticalSection pluginLock;
    juce::MidiMessageCollector midiCollector;

    std::atomic<float> auxReturnGain { 0.8f };
    std::atomic<double> masterGain { 0.8 };
    std::atomic<double> bpm { 120.0 };

    // DSP state
    std::atomic<bool> dspPrepared { false };
    std::atomic<double> currentSampleRate { 48000.0 };
    std::atomic<int> currentBlockSize { 512 };
    std::atomic<int> currentInputChannels { 0 };
    std::atomic<int> currentOutputChannels { 0 };
    juce::String lastDeviceError;

    juce::AudioBuffer<float> masterMix;
    juce::AudioBuffer<float> sendBus;
    std::array<juce::AudioBuffer<float>, kNumTracks> trackScratch;
    std::array<TwoBandEq, kNumTracks> trackEq;
    juce::MidiBuffer liveMidi;
    juce::MidiBuffer dummyMidi;
    std::array<juce::MidiBuffer, kNumTracks> trackMidi;

    // Transport state
    std::atomic<int> transportMode { static_cast<int> (TransportMode::stopped) };
    std::atomic<juce::int64> transportSample { 0 };
    std::atomic<int> pendingCommand { commandNone };
    std::atomic<juce::int64> pendingSeekSample { 0 };
    std::atomic<juce::int64> countInTotalSamples { 0 };
    std::atomic<juce::int64> countInRemainingSamples { 0 };
    std::atomic<double> countInBeatSamples { 24000.0 };
    std::atomic<bool> panicPending { false };

    // Recording state
    std::atomic<int> armedMaskAtRecord { 0 };
    std::atomic<bool> discardRecording { false };
    std::atomic<bool> finalizePending { false };
    std::atomic<juce::int64> finalizeLength { 0 };
    juce::int64 activeMaxRecordSamples = 0;
    double recordSampleRate = 48000.0;
    std::array<std::vector<float>, kNumTracks> recordLeft;
    std::array<std::vector<float>, kNumTracks> recordRight;
    std::array<std::vector<RecordedMidiEvent>, kNumTracks> recordMidi;
    std::array<bool, kNumTracks> recordPrepared {};
    std::array<bool, kNumTracks> recordPreparedAsMidi {};

    // Meters (linear peak values, read by the editor's 30 Hz timer)
    std::array<std::atomic<float>, kNumTracks> trackMeters;
    std::atomic<float> auxMeter { 0.0f };
    std::atomic<float> masterMeterL { 0.0f };
    std::atomic<float> masterMeterR { 0.0f };

    // Project state (message thread only)
    juce::String projectName { "Untitled Session" };
    juce::File projectFolder;
    juce::File projectFile;
    std::atomic<bool> dirty { false };

    // Plug-in scanning
    std::thread scanThread;
    std::atomic<bool> scanInProgress { false };
    std::atomic<bool> scanCompleted { false };
    std::atomic<bool> scanCancel { false };
    std::atomic<int> scanProgressDone { 0 };
    std::atomic<int> scanProgressTotal { 0 };
    std::atomic<int> pluginLibraryRevision { 0 };
    mutable std::mutex scanProgressMutex;
    juce::String scanCurrentName;
    std::mutex scanResultMutex;
    std::vector<juce::PluginDescription> pendingScanTypes;
    juce::StringArray pendingScanFailures;

    // Mixdown
    std::thread exportThread;
    std::shared_ptr<std::atomic<float>> exportProgress;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AudioEngine)
};
} // namespace studio144
