#include "AudioEngine.h"

namespace studio144
{
namespace
{
constexpr double kDefaultGain = 0.8;
constexpr double kDefaultAuxReturn = 0.8;
constexpr float kMeterCeiling = 4.0f;
constexpr int kMaxMidiEventsPerPass = 250000;

juce::File getSettingsFile()
{
    auto base = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);
   #if JUCE_MAC
    base = base.getChildFile ("Application Support");
   #endif
    return base.getChildFile ("Studio144").getChildFile ("Studio144.settings");
}

std::unique_ptr<juce::PropertiesFile> createPropertiesFile()
{
    juce::PropertiesFile::Options options;
    options.applicationName     = "Studio144";
    options.filenameSuffix      = "settings";
    options.folderName          = "Studio144";
    options.osxLibrarySubFolder = "Application Support";
    options.storageFormat       = juce::PropertiesFile::storeAsXML;

    auto file = getSettingsFile();

   #if JUCE_LINUX || JUCE_BSD
    // Older builds stored settings and scan markers directly in ~/Studio144.
    // Move an existing settings file to the XDG config folder on first launch.
    if (! file.exists())
    {
        auto legacyDir = juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Studio144");
        auto legacySettings = legacyDir.getChildFile ("Studio144.settings");
        if (legacySettings.existsAsFile())
        {
            file.getParentDirectory().createDirectory();
            if (legacySettings.moveFileTo (file))
            {
                legacyDir.getChildFile ("Studio144-plugin-scan-failures.txt").deleteFile();
                if (legacyDir.getNumberOfChildFiles (juce::File::findFilesAndDirectories) == 0)
                    legacyDir.deleteRecursively();
            }
        }
    }
   #endif

    return std::make_unique<juce::PropertiesFile> (file, options);
}
} // namespace

//==============================================================================
AudioEngine::AudioEngine (bool openAudioDevice, bool useUserSettings)
    : properties (createPropertiesFile()),
      exportProgress (std::make_shared<std::atomic<float>> (-1.0f))
{
    juce::addDefaultFormatsToManager (formatManager);

    deviceManager.addAudioCallback (this);
    deviceManager.addMidiInputDeviceCallback ({}, this);

    initDefaultState();

    if (useUserSettings)
    {
        loadPluginListFromSettings();
        loadAudioSettings();
    }
    else if (openAudioDevice)
    {
        deviceManager.initialise (2, 2, nullptr, true);
    }

    if (! openAudioDevice && properties != nullptr)
        properties->setValue ("lastOpenWithoutDevice", true);
}

AudioEngine::~AudioEngine()
{
    // Give editor windows a chance to close before the instances they display are destroyed.
    closeAllEditorsViaCallback();

    discardRecording.store (true);
    pendingCommand.store (commandStop);
    if (exportThread.joinable())
        exportThread.join();
    scanCancel.store (true);
    if (scanThread.joinable())
        scanThread.join();

    deviceManager.removeMidiInputDeviceCallback ({}, this);
    deviceManager.removeAudioCallback (this);

    {
        const juce::ScopedLock sl (pluginLock);
        for (auto& slot : slots)
        {
            slot.instance.reset();
            slot.savedState.reset();
        }
    }

    dspPrepared.store (false);
}

void AudioEngine::closeAllEditorsViaCallback()
{
    if (slotChangeCallback != nullptr)
        for (int id = 0; id < kTotalSlots; ++id)
            slotChangeCallback (id);
}

void AudioEngine::initDefaultState()
{
    for (int t = 0; t < kNumTracks; ++t)
    {
        auto& tr = tracks[t];
        tr.mode.store (static_cast<int> (TrackMode::audio));
        const InputRouting defaultRouting = t == 0 ? InputRouting::input1
                                           : t == 1 ? InputRouting::input2
                                                    : InputRouting::stereo12;
        tr.routing.store (static_cast<int> (defaultRouting));
        tr.midiChannel.store (0);
        tr.armed.store (t == 0);
        tr.muted.store (false);
        tr.gain.store (kDefaultGain);
        tr.pan.store (0.0f);
        tr.trim.store (1.0f);
        tr.lowDb.store (0.0f);
        tr.highDb.store (0.0f);
        tr.auxSend.store (0.0f);
        tr.audioClip.store (nullptr);
        tr.midiClip.store (nullptr);

        recordLeft[t].clear();
        recordRight[t].clear();
        recordMidi[t].clear();
        recordPrepared[t] = false;
        recordPreparedAsMidi[t] = false;
        trackEq[t].reset();
        trackMeters[t].store (0.0f);
    }

    auxReturnGain.store (static_cast<float> (kDefaultAuxReturn));
    masterGain.store (kDefaultGain);
    bpm.store (120.0);
    auxMeter.store (0.0f);
    masterMeterL.store (0.0f);
    masterMeterR.store (0.0f);

    transportMode.store (static_cast<int> (TransportMode::stopped));
    transportSample.store (0);
    pendingCommand.store (commandNone);
    pendingSeekSample.store (0);
    countInTotalSamples.store (0);
    countInRemainingSamples.store (0);
    countInBeatSamples.store (24000.0);
    panicPending.store (false);
    armedMaskAtRecord.store (0);
    discardRecording.store (false);
    finalizePending.store (false);
    finalizeLength.store (0);
}

//==============================================================================
void AudioEngine::loadAudioSettings()
{
    if (auto xmlString = properties->getValue ("audioDeviceState"); xmlString.isNotEmpty())
    {
        if (auto xml = juce::parseXML (xmlString))
        {
            const auto error = deviceManager.initialise (2, 2, xml.get(), true);
            if (error.isEmpty())
                return;

            lastDeviceError = error;
            if (deviceManager.getCurrentAudioDevice() != nullptr)
                return;
        }
    }

    const auto error = deviceManager.initialise (2, 2, nullptr, true);
    if (error.isNotEmpty())
    {
        lastDeviceError = error;
        // Last resort: output-only device.
        if (deviceManager.getCurrentAudioDevice() == nullptr)
            deviceManager.initialise (0, 2, nullptr, true);
    }
}

void AudioEngine::saveAudioSettings()
{
    if (properties == nullptr)
        return;

    if (auto state = deviceManager.createStateXml())
        properties->setValue ("audioDeviceState", state->toString());

    properties->saveIfNeeded();
}

juce::String AudioEngine::getAudioDeviceDescription() const
{
    if (auto* device = deviceManager.getCurrentAudioDevice())
    {
        const auto rate = device->getCurrentSampleRate();
        const auto buffer = device->getCurrentBufferSizeSamples();
        const auto ins = device->getActiveInputChannels().countNumberOfSetBits();
        const auto outs = device->getActiveOutputChannels().countNumberOfSetBits();
        return device->getName() + "  |  " + juce::String (ins) + " IN / " + juce::String (outs)
             + " OUT  |  " + juce::String (rate / 1000.0, 1) + " kHz  |  " + juce::String (buffer) + " smp";
    }

    if (dspPrepared.load())
        return "OFFLINE DSP  |  " + juce::String (currentInputChannels.load()) + " IN / "
             + juce::String (currentOutputChannels.load()) + " OUT  |  "
             + juce::String (currentSampleRate.load() / 1000.0, 1) + " kHz  |  "
             + juce::String (currentBlockSize.load()) + " smp";

    if (lastDeviceError.isNotEmpty())
        return "NO AUDIO DEVICE  |  " + lastDeviceError;

    return "NO AUDIO DEVICE  |  Open SETTINGS to choose an interface";
}

juce::String AudioEngine::getMidiStatusText() const
{
    juce::StringArray active;
    for (const auto& info : juce::MidiInput::getAvailableDevices())
        if (deviceManager.isMidiInputDeviceEnabled (info.identifier))
            active.add (info.name);

    if (active.isEmpty())
        return "MIDI: none";

    return "MIDI: " + active.joinIntoString (", ");
}

//==============================================================================
// Device callback plumbing
void AudioEngine::audioDeviceAboutToStart (juce::AudioIODevice* device)
{
    if (device == nullptr)
        return;

    const int inputs = device->getActiveInputChannels().countNumberOfSetBits();
    const int outputs = device->getActiveOutputChannels().countNumberOfSetBits();
    prepareDsp (device->getCurrentSampleRate(), device->getCurrentBufferSizeSamples(), inputs, outputs);
    lastDeviceError.clear();
}

void AudioEngine::audioDeviceStopped()
{
    // Keep the prepared buffers and plug-ins alive so that an immediate restart is seamless.
}

void AudioEngine::audioDeviceError (const juce::String& errorMessage)
{
    // This callback is delivered on the message thread by JUCE's device backends.
    if (juce::MessageManager::existsAndIsCurrentThread())
        lastDeviceError = errorMessage;
}

void AudioEngine::audioDeviceIOCallbackWithContext (const float* const* inputChannelData,
                                                    int numInputChannels,
                                                    float* const* outputChannelData,
                                                    int numOutputChannels,
                                                    int numSamples,
                                                    const juce::AudioIODeviceCallbackContext&)
{
    if (numSamples <= 0 || numOutputChannels <= 0 || outputChannelData == nullptr)
        return;

    // Studio144 is a stereo output application; silence any extra device outputs.
    for (int ch = 2; ch < numOutputChannels; ++ch)
        if (outputChannelData[ch] != nullptr)
            juce::FloatVectorOperations::clear (outputChannelData[ch], numSamples);

    if (! dspPrepared.load())
    {
        for (int ch = 0; ch < juce::jmin (2, numOutputChannels); ++ch)
            if (outputChannelData[ch] != nullptr)
                juce::FloatVectorOperations::clear (outputChannelData[ch], numSamples);
        return;
    }

    int done = 0;
    const int maxBlock = juce::jmax (1, currentBlockSize.load());

    while (done < numSamples)
    {
        const int chunk = juce::jmin (maxBlock, numSamples - done);

        const float* inputs[64] {};
        const int inputCount = juce::jmin (numInputChannels, 64);
        for (int ch = 0; ch < inputCount; ++ch)
            inputs[ch] = (inputChannelData != nullptr && inputChannelData[ch] != nullptr)
                             ? inputChannelData[ch] + done : nullptr;

        float* outputs[2] {};
        for (int ch = 0; ch < 2; ++ch)
            outputs[ch] = (ch < numOutputChannels && outputChannelData[ch] != nullptr)
                              ? outputChannelData[ch] + done : nullptr;

        processAudioBlock (inputs, inputCount, outputs, juce::jmin (2, numOutputChannels), chunk);
        done += chunk;
    }
}

void AudioEngine::handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage& message)
{
    if (! dspPrepared.load())
        return;

    auto stamped = message;
    if (stamped.getTimeStamp() <= 0.0)
        stamped.setTimeStamp (juce::Time::getMillisecondCounterHiRes() * 0.001);

    midiCollector.addMessageToQueue (stamped);
}

void AudioEngine::prepareDsp (double sampleRate, int maxBlockSize, int numInputs, int numOutputs)
{
    if (sampleRate <= 0.0)
        sampleRate = 48000.0;
    maxBlockSize = juce::jmax (32, maxBlockSize);

    dspPrepared.store (false);

    const int scratchSize = juce::jmax (maxBlockSize, 256);
    masterMix.setSize (2, scratchSize, false, true, true);
    sendBus.setSize (2, scratchSize, false, true, true);
    for (auto& buffer : trackScratch)
        buffer.setSize (2, scratchSize, false, true, true);

    liveMidi.ensureSize (16384);
    for (auto& buffer : trackMidi)
        buffer.ensureSize (16384);
    dummyMidi.ensureSize (1024);

    const juce::ScopedLock sl (pluginLock);
    for (auto& slot : slots)
    {
        if (slot.instance != nullptr)
        {
            slot.instance->releaseResources();
            slot.instance->setPlayHead (&playHead);
            configurePluginForStereo (*slot.instance, sampleRate, maxBlockSize);
        }
    }

    for (int t = 0; t < kNumTracks; ++t)
        trackEq[t].prepare (sampleRate);

    midiCollector.reset (sampleRate);

    currentSampleRate.store (sampleRate);
    currentBlockSize.store (maxBlockSize);
    currentInputChannels.store (juce::jmax (0, numInputs));
    currentOutputChannels.store (juce::jmax (0, numOutputs));
    dspPrepared.store (true);
}

//==============================================================================
// Parameter access
void AudioEngine::setTrackMode (int t, TrackMode mode)
{
    if (! juce::isPositiveAndBelow (t, kNumTracks))
        return;
    if (tracks[t].mode.exchange (static_cast<int> (mode)) != static_cast<int> (mode))
        markDirty();
}

TrackMode AudioEngine::getTrackMode (int t) const noexcept
{
    return juce::isPositiveAndBelow (t, kNumTracks)
               ? static_cast<TrackMode> (tracks[t].mode.load()) : TrackMode::audio;
}

bool AudioEngine::isRoutingAvailable (int, InputRouting routing) const noexcept
{
    const int inputs = currentInputChannels.load();
    switch (routing)
    {
        case InputRouting::input1:
        case InputRouting::stereo12:
            return true;
        case InputRouting::input2:
            return inputs >= 2 || ! dspPrepared.load();
        case InputRouting::input3:
            return inputs >= 3 || ! dspPrepared.load();
        case InputRouting::input4:
        case InputRouting::stereo34:
            return inputs >= 4 || ! dspPrepared.load();
    }
    return false;
}

void AudioEngine::setTrackInputRouting (int t, InputRouting routing)
{
    if (! juce::isPositiveAndBelow (t, kNumTracks))
        return;

    if (routingUsesExtraInputs (routing))
    {
        // Extra inputs 3/4 are offered to one mixer track at a time.
        for (int other = 0; other < kNumTracks; ++other)
        {
            if (other == t)
                continue;
            const auto otherRouting = static_cast<InputRouting> (tracks[other].routing.load());
            if (routingUsesExtraInputs (otherRouting))
                tracks[other].routing.store (static_cast<int> (InputRouting::stereo12));
        }
    }

    if (tracks[t].routing.exchange (static_cast<int> (routing)) != static_cast<int> (routing))
        markDirty();
}

InputRouting AudioEngine::getTrackInputRouting (int t) const noexcept
{
    return juce::isPositiveAndBelow (t, kNumTracks)
               ? static_cast<InputRouting> (tracks[t].routing.load()) : InputRouting::input1;
}

void AudioEngine::sanitizeRoutingForInputCount (int maxInputs)
{
    if (maxInputs <= 0)
        return;

    bool extraInputTrackSeen = false;
    for (int t = 0; t < kNumTracks; ++t)
    {
        auto routing = static_cast<InputRouting> (tracks[t].routing.load());
        bool available = true;

        switch (routing)
        {
            case InputRouting::input1:
            case InputRouting::stereo12:
                available = true;
                break;
            case InputRouting::input2:
                available = maxInputs >= 2;
                break;
            case InputRouting::input3:
                available = maxInputs >= 3;
                break;
            case InputRouting::input4:
            case InputRouting::stereo34:
                available = maxInputs >= 4;
                break;
        }

        if (! available)
            routing = maxInputs >= 2 ? InputRouting::stereo12 : InputRouting::input1;

        if (routingUsesExtraInputs (routing))
        {
            if (extraInputTrackSeen)
                routing = maxInputs >= 2 ? InputRouting::stereo12 : InputRouting::input1;
            else
                extraInputTrackSeen = true;
        }

        tracks[t].routing.store (static_cast<int> (routing));
    }
}

void AudioEngine::setTrackMidiChannel (int t, int channel)
{
    if (! juce::isPositiveAndBelow (t, kNumTracks))
        return;
    channel = juce::jlimit (0, 16, channel);
    if (tracks[t].midiChannel.exchange (channel) != channel)
        markDirty();
}

int AudioEngine::getTrackMidiChannel (int t) const noexcept
{
    return juce::isPositiveAndBelow (t, kNumTracks) ? tracks[t].midiChannel.load() : 0;
}

void AudioEngine::setTrackArmed (int t, bool shouldBeArmed)
{
    if (juce::isPositiveAndBelow (t, kNumTracks))
        tracks[t].armed.store (shouldBeArmed);
}

bool AudioEngine::isTrackArmed (int t) const noexcept
{
    return juce::isPositiveAndBelow (t, kNumTracks) && tracks[t].armed.load();
}

void AudioEngine::setTrackMuted (int t, bool shouldBeMuted)
{
    if (! juce::isPositiveAndBelow (t, kNumTracks))
        return;
    if (tracks[t].muted.exchange (shouldBeMuted) != shouldBeMuted)
        markDirty();
}

bool AudioEngine::isTrackMuted (int t) const noexcept
{
    return juce::isPositiveAndBelow (t, kNumTracks) && tracks[t].muted.load();
}

void AudioEngine::setTrackGain (int t, double linearGain)
{
    if (! juce::isPositiveAndBelow (t, kNumTracks))
        return;
    linearGain = juce::jlimit (0.0, 3.5, linearGain);
    const auto old = tracks[t].gain.exchange (linearGain);
    if (std::abs (old - linearGain) > 1.0e-6)
        markDirty();
}

double AudioEngine::getTrackGain (int t) const noexcept
{
    return juce::isPositiveAndBelow (t, kNumTracks) ? tracks[t].gain.load() : 0.0;
}

void AudioEngine::setTrackPan (int t, float pan)
{
    if (! juce::isPositiveAndBelow (t, kNumTracks))
        return;
    pan = juce::jlimit (-1.0f, 1.0f, pan);
    if (std::abs (tracks[t].pan.exchange (pan) - pan) > 1.0e-6f)
        markDirty();
}

float AudioEngine::getTrackPan (int t) const noexcept
{
    return juce::isPositiveAndBelow (t, kNumTracks) ? tracks[t].pan.load() : 0.0f;
}

void AudioEngine::setTrackTrim (int t, float linearGain)
{
    if (! juce::isPositiveAndBelow (t, kNumTracks))
        return;
    linearGain = juce::jlimit (0.0f, 4.0f, linearGain);
    if (std::abs (tracks[t].trim.exchange (linearGain) - linearGain) > 1.0e-6f)
        markDirty();
}

float AudioEngine::getTrackTrim (int t) const noexcept
{
    return juce::isPositiveAndBelow (t, kNumTracks) ? tracks[t].trim.load() : 1.0f;
}

void AudioEngine::setTrackLowDb (int t, float db)
{
    if (! juce::isPositiveAndBelow (t, kNumTracks))
        return;
    db = juce::jlimit (-12.0f, 12.0f, db);
    if (std::abs (tracks[t].lowDb.exchange (db) - db) > 1.0e-5f)
        markDirty();
}

float AudioEngine::getTrackLowDb (int t) const noexcept
{
    return juce::isPositiveAndBelow (t, kNumTracks) ? tracks[t].lowDb.load() : 0.0f;
}

void AudioEngine::setTrackHighDb (int t, float db)
{
    if (! juce::isPositiveAndBelow (t, kNumTracks))
        return;
    db = juce::jlimit (-12.0f, 12.0f, db);
    if (std::abs (tracks[t].highDb.exchange (db) - db) > 1.0e-5f)
        markDirty();
}

float AudioEngine::getTrackHighDb (int t) const noexcept
{
    return juce::isPositiveAndBelow (t, kNumTracks) ? tracks[t].highDb.load() : 0.0f;
}

void AudioEngine::setTrackAuxSend (int t, float linear)
{
    if (! juce::isPositiveAndBelow (t, kNumTracks))
        return;
    linear = juce::jlimit (0.0f, 1.5f, linear);
    if (std::abs (tracks[t].auxSend.exchange (linear) - linear) > 1.0e-6f)
        markDirty();
}

float AudioEngine::getTrackAuxSend (int t) const noexcept
{
    return juce::isPositiveAndBelow (t, kNumTracks) ? tracks[t].auxSend.load() : 0.0f;
}

void AudioEngine::setAuxReturnGain (float linearGain)
{
    linearGain = juce::jlimit (0.0f, 2.5f, linearGain);
    if (std::abs (auxReturnGain.exchange (linearGain) - linearGain) > 1.0e-6f)
        markDirty();
}

float AudioEngine::getAuxReturnGain() const noexcept { return auxReturnGain.load(); }

void AudioEngine::setMasterGain (double linearGain)
{
    linearGain = juce::jlimit (0.0, 3.5, linearGain);
    if (std::abs (masterGain.exchange (linearGain) - linearGain) > 1.0e-6)
        markDirty();
}

double AudioEngine::getMasterGain() const noexcept { return masterGain.load(); }

void AudioEngine::setBpm (double newBpm)
{
    newBpm = juce::jlimit (40.0, 240.0, newBpm);
    if (std::abs (bpm.exchange (newBpm) - newBpm) > 1.0e-5)
        markDirty();
}

double AudioEngine::getBpm() const noexcept { return bpm.load(); }

//==============================================================================
// Clips and meters
std::shared_ptr<const AudioClip> AudioEngine::getAudioClip (int t) const
{
    return juce::isPositiveAndBelow (t, kNumTracks) ? tracks[t].audioClip.load (std::memory_order_acquire) : nullptr;
}

std::shared_ptr<const MidiClip> AudioEngine::getMidiClip (int t) const
{
    return juce::isPositiveAndBelow (t, kNumTracks) ? tracks[t].midiClip.load (std::memory_order_acquire) : nullptr;
}

double AudioEngine::getTrackClipLengthSeconds (int t) const
{
    if (! juce::isPositiveAndBelow (t, kNumTracks))
        return 0.0;
    if (const auto a = getAudioClip (t))
        return a->lengthSeconds();
    if (const auto m = getMidiClip (t))
        return m->lengthSeconds;
    return 0.0;
}

double AudioEngine::getMaxClipLengthSeconds() const
{
    double maximum = 0.0;
    for (int t = 0; t < kNumTracks; ++t)
        maximum = juce::jmax (maximum, getTrackClipLengthSeconds (t));
    return maximum;
}

bool AudioEngine::hasAnyContent() const
{
    for (int t = 0; t < kNumTracks; ++t)
        if (getAudioClip (t) != nullptr || getMidiClip (t) != nullptr)
            return true;
    return false;
}

bool AudioEngine::hasAnyAudioClip() const
{
    for (int t = 0; t < kNumTracks; ++t)
    {
        if (const auto clip = getAudioClip (t))
            if (clip->audio.getNumSamples() > 0)
                return true;
    }
    return false;
}

float AudioEngine::getTrackMeter (int t) const noexcept
{
    return juce::isPositiveAndBelow (t, kNumTracks) ? trackMeters[t].load() : 0.0f;
}

float AudioEngine::getAuxMeter() const noexcept            { return auxMeter.load(); }
float AudioEngine::getMasterMeterL() const noexcept        { return masterMeterL.load(); }
float AudioEngine::getMasterMeterR() const noexcept        { return masterMeterR.load(); }

void AudioEngine::setPreviewMeters (float t1, float t2, float t3, float t4,
                                    float aux, float masterL, float masterR)
{
    const float values[kNumTracks] { t1, t2, t3, t4 };
    for (int t = 0; t < kNumTracks; ++t)
        trackMeters[t].store (values[t]);
    auxMeter.store (aux);
    masterMeterL.store (masterL);
    masterMeterR.store (masterR);
}

void AudioEngine::installSyntheticAudioClip (int t, double seconds, double frequencyHz, double amplitude)
{
    if (! juce::isPositiveAndBelow (t, kNumTracks) || seconds <= 0.0)
        return;

    const double sr = currentSampleRate.load() > 0.0 ? currentSampleRate.load() : 48000.0;
    const int numSamples = juce::jmax (1, static_cast<int> (std::llround (seconds * sr)));
    auto clip = std::make_shared<AudioClip>();
    clip->sampleRate = sr;
    clip->audio.setSize (2, numSamples);
    clip->audio.clear();

    // A gently enveloped tone with a second harmonic makes the waveform preview look musical.
    for (int i = 0; i < numSamples; ++i)
    {
        const double time = static_cast<double> (i) / sr;
        const double envelope = juce::jmin (1.0, time * 6.0) * juce::jmin (1.0, (seconds - time) * 4.0);
        const double lfo = 0.72 + 0.28 * std::sin (2.0 * 3.141592653589793 * 0.35 * time);
        const double value = amplitude * envelope * lfo
                           * (0.72 * std::sin (2.0 * 3.141592653589793 * frequencyHz * time)
                              + 0.28 * std::sin (4.0 * 3.141592653589793 * frequencyHz * time));
        clip->audio.setSample (0, i, static_cast<float> (value * 0.9));
        clip->audio.setSample (1, i, static_cast<float> (value * (0.65 + 0.35 * std::sin (time * 0.9))));
    }

    tracks[t].audioClip.store (clip, std::memory_order_release);
}

void AudioEngine::installSyntheticMidiClip (int t, double seconds)
{
    if (! juce::isPositiveAndBelow (t, kNumTracks) || seconds <= 0.0)
        return;

    const double sr = currentSampleRate.load() > 0.0 ? currentSampleRate.load() : 48000.0;
    auto clip = std::make_shared<MidiClip>();
    clip->sampleRate = sr;
    clip->lengthSeconds = seconds;

    const int step = static_cast<int> (std::llround (0.25 * sr));
    const int steps = juce::jmax (1, static_cast<int> (seconds * 4.0));
    static constexpr int notes[] { 60, 64, 67, 72, 67, 64, 62, 65 };

    for (int s = 0; s < steps; ++s)
    {
        const int start = s * step + step / 8;
        const int length = step * 3 / 4;
        const int note = notes[s % static_cast<int> (std::size (notes))];
        clip->events.push_back ({ start, 0x90, static_cast<std::uint8_t> (note), 100 });
        clip->events.push_back ({ start + length, 0x80, static_cast<std::uint8_t> (note), 0 });
    }

    tracks[t].midiClip.store (clip, std::memory_order_release);
}

void AudioEngine::clearTrackClips()
{
    for (int t = 0; t < kNumTracks; ++t)
    {
        tracks[t].audioClip.store (nullptr, std::memory_order_release);
        tracks[t].midiClip.store (nullptr, std::memory_order_release);
    }
    transportSample.store (0);
    markDirty();
}

bool AudioEngine::clearTrack (int track)
{
    if (! juce::isPositiveAndBelow (track, kNumTracks))
        return false;

    auto& tr = tracks[static_cast<std::size_t> (track)];
    const bool hadAudio = tr.audioClip.load (std::memory_order_acquire) != nullptr;
    const bool hadMidi = tr.midiClip.load (std::memory_order_acquire) != nullptr;
    if (! hadAudio && ! hadMidi)
        return false;

    tr.audioClip.store (nullptr, std::memory_order_release);
    tr.midiClip.store (nullptr, std::memory_order_release);
    markDirty();
    return true;
}

bool AudioEngine::clearTrackRange (int track, double startSeconds, double endSeconds)
{
    if (! juce::isPositiveAndBelow (track, kNumTracks))
        return false;

    const double rangeStart = juce::jmax (0.0, juce::jmin (startSeconds, endSeconds));
    const double rangeEnd = juce::jmax (rangeStart, juce::jmax (startSeconds, endSeconds));
    if (rangeEnd - rangeStart <= 1.0e-9)
        return false;

    auto& tr = tracks[static_cast<std::size_t> (track)];
    bool changed = false;

    // ---- Audio clip: zero the selected span, preserving the take length/timing ----
    if (auto oldAudio = tr.audioClip.load (std::memory_order_acquire))
    {
        const double sr = oldAudio->sampleRate > 0.0 ? oldAudio->sampleRate : currentSampleRate.load();
        const int total = oldAudio->audio.getNumSamples();
        const int startSample = juce::jlimit (0, total, static_cast<int> (std::llround (rangeStart * sr)));
        const int endSample = juce::jlimit (0, total, static_cast<int> (std::llround (rangeEnd * sr)));

        if (startSample < endSample && oldAudio->audio.getNumChannels() > 0)
        {
            if (startSample <= 0 && endSample >= total)
            {
                tr.audioClip.store (nullptr, std::memory_order_release);
            }
            else
            {
                auto updated = std::make_shared<AudioClip>();
                updated->sampleRate = oldAudio->sampleRate;
                updated->audio.makeCopyOf (oldAudio->audio);
                for (int ch = 0; ch < updated->audio.getNumChannels(); ++ch)
                    updated->audio.clear (ch, startSample, endSample - startSample);
                tr.audioClip.store (updated, std::memory_order_release);
            }
            changed = true;
        }
    }

    // ---- MIDI clip: drop events in the span and tidy notes crossing boundaries ----
    if (auto oldMidi = tr.midiClip.load (std::memory_order_acquire))
    {
        const double sr = oldMidi->sampleRate > 0.0 ? oldMidi->sampleRate : currentSampleRate.load();
        const int startSample = static_cast<int> (std::llround (rangeStart * sr));
        const int endSample = static_cast<int> (std::llround (rangeEnd * sr));
        const int clipEndSample = static_cast<int> (std::llround (oldMidi->lengthSeconds * sr));

        if (startSample <= 0 && endSample >= clipEndSample && clipEndSample > 0)
        {
            tr.midiClip.store (nullptr, std::memory_order_release);
            changed = true;
        }
        else
        {
            std::array<bool, 16 * 128> heldBefore {};
            std::array<bool, 16 * 128> startedInRange {};
            std::array<bool, 16 * 128> truncatedAtStart {};
            bool hadNotes = false;
            std::vector<RecordedMidiEvent> kept;
            kept.reserve (oldMidi->events.size());

            auto eventKey = [] (const RecordedMidiEvent& ev)
            {
                return (static_cast<int> (ev.status & 0x0f) * 128) + static_cast<int> (ev.data1 & 0x7f);
            };
            auto isNoteOn = [] (const RecordedMidiEvent& ev)
            {
                return (ev.status & 0xf0) == 0x90 && ev.data2 > 0;
            };
            auto isNoteOff = [] (const RecordedMidiEvent& ev)
            {
                return (ev.status & 0xf0) == 0x80
                    || ((ev.status & 0xf0) == 0x90 && ev.data2 == 0);
            };

            std::vector<RecordedMidiEvent> pendingOffs;
            bool anyNotesInKept = false;

            for (const auto& ev : oldMidi->events)
            {
                if (isNoteOn (ev))
                    hadNotes = true;

                if (ev.timeSamples < startSample)
                {
                    kept.push_back (ev);
                    if (isNoteOn (ev))
                    {
                        heldBefore[static_cast<std::size_t> (eventKey (ev))] = true;
                        anyNotesInKept = true;
                    }
                    else if (isNoteOff (ev))
                    {
                        heldBefore[static_cast<std::size_t> (eventKey (ev))] = false;
                    }
                }
                else if (ev.timeSamples < endSample)
                {
                    if (isNoteOff (ev))
                    {
                        const auto key = static_cast<std::size_t> (eventKey (ev));
                        if (startedInRange[key])
                        {
                            // Both ends of this note were inside the cleared range.
                            startedInRange[key] = false;
                        }
                        else if (heldBefore[key])
                        {
                            // Truncate a note that started before the cleared range.
                            RecordedMidiEvent off;
                            off.timeSamples = startSample;
                            off.status = static_cast<std::uint8_t> (0x80 | (ev.status & 0x0f));
                            off.data1 = ev.data1;
                            off.data2 = 0;
                            pendingOffs.push_back (off);
                            heldBefore[key] = false;
                            truncatedAtStart[key] = true;
                            anyNotesInKept = true;
                        }
                    }
                    else if (isNoteOn (ev))
                    {
                        startedInRange[static_cast<std::size_t> (eventKey (ev))] = true;
                    }
                }
                else
                {
                    if (isNoteOff (ev))
                    {
                        const auto key = static_cast<std::size_t> (eventKey (ev));
                        if (startedInRange[key])
                        {
                            // Its note-on was erased; drop the orphan note-off.
                            startedInRange[key] = false;
                            continue;
                        }
                        if (truncatedAtStart[key])
                        {
                            // Already terminated at the start of the cleared range.
                            truncatedAtStart[key] = false;
                            continue;
                        }
                    }
                    else if (isNoteOn (ev))
                    {
                        anyNotesInKept = true;
                    }
                    kept.push_back (ev);
                }
            }

            kept.insert (kept.end(), pendingOffs.begin(), pendingOffs.end());
            std::stable_sort (kept.begin(), kept.end(),
                              [] (const RecordedMidiEvent& a, const RecordedMidiEvent& b)
                              { return a.timeSamples < b.timeSamples; });

            if (hadNotes && ! anyNotesInKept)
            {
                // The erased range contained every note in this take.
                tr.midiClip.store (nullptr, std::memory_order_release);
            }
            else
            {
                auto updated = std::make_shared<MidiClip>();
                updated->sampleRate = oldMidi->sampleRate;
                updated->lengthSeconds = oldMidi->lengthSeconds;
                updated->events = std::move (kept);
                tr.midiClip.store (updated, std::memory_order_release);
            }
            changed = true;
        }
    }

    if (changed)
        markDirty();
    return changed;
}

//==============================================================================
// Transport
juce::int64 AudioEngine::computeCountInSamples (double bpmValue, double sampleRate,
                                                 int bars, int beatsPerBar)
{
    const double safeBpm = bpmValue > 1.0 ? bpmValue : 120.0;
    const double safeRate = sampleRate > 0.0 ? sampleRate : 48000.0;
    const double seconds = static_cast<double> (bars * beatsPerBar) * 60.0 / safeBpm;
    return static_cast<juce::int64> (std::llround (seconds * safeRate));
}

double AudioEngine::getTransportSeconds() const noexcept
{
    const double sr = currentSampleRate.load();
    return sr > 0.0 ? static_cast<double> (transportSample.load()) / sr : 0.0;
}

double AudioEngine::getCountInBeatsRemaining() const noexcept
{
    if (getTransportMode() != TransportMode::countIn)
        return 0.0;

    const double beat = countInBeatSamples.load();
    const auto remaining = countInRemainingSamples.load();
    if (beat <= 0.0 || remaining <= 0)
        return 0.0;
    return std::ceil (static_cast<double> (remaining) / beat - 1.0e-9);
}

int AudioEngine::getCountInBarsRemaining() const noexcept
{
    const auto beats = static_cast<int> (getCountInBeatsRemaining());
    return beats <= 0 ? 0 : (beats + kBeatsPerBar - 1) / kBeatsPerBar;
}

bool AudioEngine::requestRecord (juce::String& errorMessage)
{
    if (! dspPrepared.load())
    {
        errorMessage = "No audio device is running. Open SETTINGS and select an audio interface first.";
        return false;
    }

    const auto mode = getTransportMode();
    if (mode == TransportMode::countIn || mode == TransportMode::recording)
        return true; // already rolling into a recording pass

    finalizeIfNeeded();

    int mask = 0;
    for (int t = 0; t < kNumTracks; ++t)
        if (tracks[t].armed.load())
            mask |= (1 << t);

    if (mask == 0)
    {
        errorMessage = "Arm at least one track before recording.";
        return false;
    }

    const double sr = currentSampleRate.load();
    activeMaxRecordSamples = static_cast<juce::int64> (std::llround (kMaxRecordSeconds * sr));
    recordSampleRate = sr;

    for (int t = 0; t < kNumTracks; ++t)
    {
        recordPrepared[t] = (mask & (1 << t)) != 0;
        recordPreparedAsMidi[t] = tracks[t].mode.load() == static_cast<int> (TrackMode::midi);

        if (recordPrepared[t])
        {
            if (recordPreparedAsMidi[t])
            {
                recordLeft[t].clear();
                recordRight[t].clear();
                recordMidi[t].clear();
                recordMidi[t].reserve (4096);
            }
            else
            {
                recordLeft[t].assign (static_cast<std::size_t> (activeMaxRecordSamples), 0.0f);
                recordRight[t].assign (static_cast<std::size_t> (activeMaxRecordSamples), 0.0f);
                recordMidi[t].clear();
            }
        }
        else
        {
            recordLeft[t].clear();
            recordRight[t].clear();
            recordMidi[t].clear();
        }
    }

    discardRecording.store (false);
    finalizePending.store (false);
    finalizeLength.store (0);
    armedMaskAtRecord.store (mask);

    const auto total = computeCountInSamples (bpm.load(), sr, kCountInBars, kBeatsPerBar);
    countInTotalSamples.store (total);
    countInRemainingSamples.store (total);
    countInBeatSamples.store (60.0 / bpm.load() * sr);
    pendingSeekSample.store (0);
    pendingCommand.store (commandStartCountIn);
    return true;
}

void AudioEngine::requestPlay()
{
    pendingCommand.store (commandPlay);
}

void AudioEngine::requestStop (bool discard)
{
    discardRecording.store (discard);
    pendingCommand.store (commandStop);
}

void AudioEngine::requestRtz()
{
    pendingCommand.store (commandRtz);
}

void AudioEngine::requestSeek (juce::int64 sample)
{
    pendingSeekSample.store (juce::jmax<juce::int64> (0, sample));
    pendingCommand.store (commandSeek);
}

void AudioEngine::finalizeIfNeeded()
{
    if (! finalizePending.exchange (false))
        return;

    const auto length = juce::jlimit<juce::int64> (0, activeMaxRecordSamples, finalizeLength.load());
    const double sr = recordSampleRate > 0.0 ? recordSampleRate : 48000.0;
    bool changed = false;

    for (int t = 0; t < kNumTracks; ++t)
    {
        if (! recordPrepared[t])
            continue;

        if (length > 0)
        {
            if (recordPreparedAsMidi[t])
            {
                auto clip = std::make_shared<MidiClip>();
                clip->sampleRate = sr;
                clip->lengthSeconds = static_cast<double> (length) / sr;

                // Track held notes so that a note-off is added at the stop point if needed.
                std::array<bool, 16 * 128> activeNotes {};
                for (const auto& ev : recordMidi[t])
                {
                    if (ev.timeSamples < 0 || ev.timeSamples >= length)
                        continue;
                    if ((ev.status & 0xF0) == 0x90 && ev.data2 > 0)
                    {
                        clip->events.push_back (ev);
                        const int key = (ev.status & 0x0F) * 128 + (ev.data1 & 0x7F);
                        activeNotes[static_cast<std::size_t> (key)] = true;
                    }
                    else if ((ev.status & 0xF0) == 0x80
                             || ((ev.status & 0xF0) == 0x90 && ev.data2 == 0))
                    {
                        clip->events.push_back (ev);
                        const int key = (ev.status & 0x0F) * 128 + (ev.data1 & 0x7F);
                        activeNotes[static_cast<std::size_t> (key)] = false;
                    }
                    else
                    {
                        clip->events.push_back (ev);
                    }
                }

                for (int key = 0; key < 16 * 128; ++key)
                    if (activeNotes[static_cast<std::size_t> (key)])
                        clip->events.push_back ({ static_cast<int> (juce::jmax<juce::int64> (0, length - 1)),
                                                  0x80, static_cast<std::uint8_t> (key % 128), 0 });

                std::sort (clip->events.begin(), clip->events.end(),
                           [] (const RecordedMidiEvent& a, const RecordedMidiEvent& b)
                           { return a.timeSamples < b.timeSamples; });

                tracks[t].midiClip.store (clip, std::memory_order_release);
                changed = true;
            }
            else
            {
                auto clip = std::make_shared<AudioClip>();
                clip->sampleRate = sr;
                clip->audio.setSize (2, static_cast<int> (length));
                const auto count = static_cast<std::size_t> (length);
                if (recordLeft[t].size() >= count)
                    std::copy_n (recordLeft[t].begin(), count, clip->audio.getWritePointer (0));
                else
                    clip->audio.clear (0, 0, static_cast<int> (length));
                if (recordRight[t].size() >= count)
                    std::copy_n (recordRight[t].begin(), count, clip->audio.getWritePointer (1));
                else
                    clip->audio.clear (1, 0, static_cast<int> (length));

                tracks[t].audioClip.store (clip, std::memory_order_release);
                changed = true;
            }
        }

        recordLeft[t].clear();
        recordLeft[t].shrink_to_fit();
        recordRight[t].clear();
        recordRight[t].shrink_to_fit();
        recordMidi[t].clear();
        recordMidi[t].shrink_to_fit();
        recordPrepared[t] = false;
        recordPreparedAsMidi[t] = false;
    }

    if (changed)
        markDirty();
}

void AudioEngine::applyPendingCommand()
{
    const int command = pendingCommand.exchange (commandNone);
    auto mode = getTransportMode();

    switch (command)
    {
        case commandPlay:
            if (mode == TransportMode::stopped)
            {
                const auto maxLen = getMaxClipLengthSamplesAt (currentSampleRate.load());
                if (maxLen > 0 && transportSample.load() >= maxLen)
                    transportSample.store (0);
                transportMode.store (static_cast<int> (TransportMode::playing));
            }
            break;

        case commandStop:
            if (mode == TransportMode::recording)
            {
                finishRecording (transportSample.load());
            }
            else
            {
                discardRecording.store (false);
                if (mode != TransportMode::stopped)
                    panicPending.store (true);
                countInRemainingSamples.store (0);
                transportMode.store (static_cast<int> (TransportMode::stopped));
            }
            break;

        case commandStartCountIn:
            countInRemainingSamples.store (countInTotalSamples.load());
            transportSample.store (0);
            transportMode.store (static_cast<int> (TransportMode::countIn));
            panicPending.store (true);
            break;

        case commandRtz:
            if (mode == TransportMode::recording)
            {
                discardRecording.store (true);
                finishRecording (transportSample.load());
            }
            else
            {
                discardRecording.store (false);
                countInRemainingSamples.store (0);
                transportMode.store (static_cast<int> (TransportMode::stopped));
            }
            panicPending.store (mode == TransportMode::playing || mode == TransportMode::countIn);
            transportSample.store (0);
            break;

        case commandSeek:
            if (mode == TransportMode::stopped || mode == TransportMode::playing)
            {
                const auto maxLen = getMaxClipLengthSamplesAt (currentSampleRate.load());
                transportSample.store (juce::jlimit<juce::int64> (0, juce::jmax<juce::int64> (maxLen, 0),
                                                                   pendingSeekSample.load()));
            }
            break;

        default:
            break;
    }
}

void AudioEngine::finishRecording (juce::int64 length)
{
    finalizeLength.store (length);
    transportSample.store (length);
    transportMode.store (static_cast<int> (TransportMode::stopped));
    panicPending.store (true);

    const bool discard = discardRecording.exchange (false);
    if (! discard)
        finalizePending.store (true);
}

juce::int64 AudioEngine::getMaxClipLengthSamplesAt (double sr) const
{
    const double maxSeconds = getMaxClipLengthSeconds();
    if (maxSeconds <= 0.0 || sr <= 0.0)
        return 0;
    return static_cast<juce::int64> (std::llround (maxSeconds * sr));
}

//==============================================================================
// Audio rendering
void AudioEngine::copyLiveInput (int routingInt, const float* const* inputs, int numInputs,
                                 juce::AudioBuffer<float>& destination, int numSamples) noexcept
{
    destination.clear (0, numSamples);

    auto hasChannel = [inputs, numInputs] (int ch) { return ch >= 0 && ch < numInputs && inputs != nullptr && inputs[ch] != nullptr; };

    auto copyMono = [&] (int ch)
    {
        if (! hasChannel (ch))
            return;
        for (int c = 0; c < 2; ++c)
            destination.copyFrom (c, 0, inputs[ch], numSamples);
    };

    auto copyStereo = [&] (int left, int right)
    {
        if (! hasChannel (left))
            return;
        destination.copyFrom (0, 0, inputs[left], numSamples);
        if (hasChannel (right))
            destination.copyFrom (1, 0, inputs[right], numSamples);
        else
            destination.copyFrom (1, 0, inputs[left], numSamples);
    };

    const bool has2 = numInputs >= 2;
    const bool has4 = numInputs >= 4;
    const auto routing = static_cast<InputRouting> (routingInt);

    switch (routing)
    {
        case InputRouting::input1:
            copyMono (0);
            break;
        case InputRouting::input2:
            copyMono (has2 ? 1 : 0);
            break;
        case InputRouting::stereo12:
            if (has2) copyStereo (0, 1); else copyMono (0);
            break;
        case InputRouting::input3:
            copyMono (numInputs >= 3 ? 2 : 0);
            break;
        case InputRouting::input4:
            copyMono (has4 ? 3 : (numInputs >= 3 ? 2 : 0));
            break;
        case InputRouting::stereo34:
            if (has4) copyStereo (2, 3);
            else if (numInputs >= 3) copyMono (2);
            else copyMono (0);
            break;
    }
}

void AudioEngine::copyClipAudio (const AudioClip& clip, juce::int64 pos,
                                 juce::AudioBuffer<float>& destination) const noexcept
{
    const int numSamples = destination.getNumSamples();
    destination.clear (0, numSamples);

    if (clip.audio.getNumChannels() < 1 || clip.audio.getNumSamples() <= 1 || clip.sampleRate <= 0.0)
        return;

    const double sr = currentSampleRate.load();
    const double ratio = clip.sampleRate / sr; // destination advances this many clip samples per output sample
    const double start = static_cast<double> (pos) * ratio;
    const int clipLen = clip.audio.getNumSamples();

    if (start >= static_cast<double> (clipLen))
        return;

    const auto* srcL = clip.audio.getReadPointer (0);
    const auto* srcR = clip.audio.getReadPointer (juce::jmin (1, clip.audio.getNumChannels() - 1));

    // Fast bit-exact path when sample rates match.
    if (std::abs (ratio - 1.0) < 1.0e-9 && std::abs (start - std::round (start)) < 1.0e-9)
    {
        const int sourceStart = static_cast<int> (std::llround (start));
        const int toCopy = juce::jmin (numSamples, clipLen - sourceStart);
        if (toCopy > 0)
        {
            destination.copyFrom (0, 0, srcL + sourceStart, toCopy);
            destination.copyFrom (1, 0, srcR + sourceStart, toCopy);
        }
        return;
    }

    // Linear interpolation for rate conversion after a device or project sample-rate change.
    auto* dstL = destination.getWritePointer (0);
    auto* dstR = destination.getWritePointer (1);

    for (int i = 0; i < numSamples; ++i)
    {
        const double index = start + static_cast<double> (i) * ratio;
        if (index >= static_cast<double> (clipLen - 1))
            break;
        const int i0 = static_cast<int> (index);
        const float frac = static_cast<float> (index - static_cast<double> (i0));
        const float aL = srcL[i0], bL = srcL[i0 + 1];
        const float aR = srcR[i0], bR = srcR[i0 + 1];
        dstL[i] = aL + frac * (bL - aL);
        dstR[i] = aR + frac * (bR - aR);
    }
}

void AudioEngine::addMidiClipEvents (const MidiClip& clip, juce::int64 pos, int numSamples,
                                     juce::MidiBuffer& destination) const
{
    if (clip.sampleRate <= 0.0)
        return;

    const double sr = currentSampleRate.load();
    const double scale = sr / clip.sampleRate;

    for (const auto& ev : clip.events)
    {
        const double absolute = static_cast<double> (ev.timeSamples) * scale;
        const double offset = absolute - static_cast<double> (pos);
        if (offset < 0.0)
            continue;
        if (offset >= static_cast<double> (numSamples))
            break;

        const int offsetInt = juce::jlimit (0, numSamples - 1, static_cast<int> (offset));
        if ((ev.status & 0xF0) == 0xC0 || (ev.status & 0xF0) == 0xD0)
            destination.addEvent (juce::MidiMessage (ev.status, ev.data1, 0.0), offsetInt);
        else
            destination.addEvent (juce::MidiMessage (ev.status, ev.data1, ev.data2, 0.0), offsetInt);
    }
}

void AudioEngine::processSlotChainUnlocked (int firstSlot, int slotCount, juce::AudioBuffer<float>& buffer,
                                            juce::MidiBuffer& midi, int numSamples, bool feedMidi)
{
    for (int i = 0; i < slotCount; ++i)
    {
        auto& slot = slots[firstSlot + i];
        if (slot.instance == nullptr || slot.bypassed.load (std::memory_order_relaxed))
            continue;

        if (feedMidi)
        {
            slot.instance->processBlock (buffer, midi);
        }
        else
        {
            dummyMidi.clear();
            slot.instance->processBlock (buffer, dummyMidi);
        }

        juce::ignoreUnused (numSamples);
    }
}

void AudioEngine::renderTrack (int t, TransportMode mode, juce::int64 pos, int numSamples,
                               const float* const* inputs, int numInputs)
{
    auto& tr = tracks[t];
    auto& buffer = trackScratch[t];
    buffer.clear (0, numSamples);

    const bool isRecording = mode == TransportMode::recording;
    const bool isRolling = mode == TransportMode::playing || mode == TransportMode::recording;
    const bool isMidiTrack = tr.mode.load (std::memory_order_relaxed) == static_cast<int> (TrackMode::midi);
    const int armedMask = armedMaskAtRecord.load (std::memory_order_relaxed);
    const bool armedForRecord = isRecording && (armedMask & (1 << t)) != 0 && recordPrepared[t];
    const bool armed = tr.armed.load (std::memory_order_relaxed) || armedForRecord;

    const auto audioClip = tr.audioClip.load (std::memory_order_acquire);
    const auto midiClip = tr.midiClip.load (std::memory_order_acquire);

    // While stopped every strip auditions its live input. While rolling, only armed
    // tracks take the live input / MIDI; unarmed tracks play their clip (or silence).
    const bool useLiveSource = armed || ! isRolling;

    juce::MidiBuffer* midiForTrack = nullptr;

    if (! isMidiTrack)
    {
        if (useLiveSource)
        {
            copyLiveInput (tr.routing.load (std::memory_order_relaxed), inputs, numInputs, buffer, numSamples);

            if (armedForRecord && recordPrepared[t])
            {
                const auto offset = static_cast<std::size_t> (juce::jmax<juce::int64> (0, pos));
                auto& left = recordLeft[t];
                auto& right = recordRight[t];
                if (offset < left.size())
                {
                    const auto writable = juce::jmin (static_cast<std::size_t> (numSamples), left.size() - offset);
                    std::copy_n (buffer.getReadPointer (0), writable, left.begin() + static_cast<std::ptrdiff_t> (offset));
                    std::copy_n (buffer.getReadPointer (1), writable, right.begin() + static_cast<std::ptrdiff_t> (offset));
                }
            }

            // Input trim is only in the live input path, never on replay from "tape".
            buffer.applyGain (0, numSamples, tr.trim.load (std::memory_order_relaxed));
        }
        else if (audioClip != nullptr)
        {
            copyClipAudio (*audioClip, pos, buffer);
        }

        processSlotChainUnlocked (trackSlotId (t, 0), kInsertSlots, buffer, dummyMidi, numSamples, false);
    }
    else
    {
        auto& midi = trackMidi[t];
        midi.clear();
        midiForTrack = &midi;

        const int wantedChannel = tr.midiChannel.load (std::memory_order_relaxed); // 0 = omni

        if (useLiveSource)
        {
            for (const auto metadata : liveMidi)
            {
                const auto message = metadata.getMessage();
                const int channel = message.getChannel(); // 1..16, 0 if not a channel message
                if (wantedChannel != 0 && channel != 0 && channel != wantedChannel)
                    continue;
                if (metadata.samplePosition < 0 || metadata.samplePosition >= numSamples)
                    continue;

                midi.addEvent (message, metadata.samplePosition);

                if (armedForRecord && recordPrepared[t] && recordPreparedAsMidi[t])
                {
                    const bool isChannelMessage = channel != 0 && metadata.numBytes >= 3;
                    const int status = message.getRawData()[0] & 0xF0;
                    const bool recordable = isChannelMessage
                                            && (status == 0x80 || status == 0x90 || status == 0xA0
                                                || status == 0xB0 || status == 0xE0);
                    if (recordable)
                    {
                        const auto time = pos + metadata.samplePosition;
                        if (time >= 0 && time < activeMaxRecordSamples
                            && recordMidi[t].size() < static_cast<std::size_t> (kMaxMidiEventsPerPass))
                        {
                            recordMidi[t].push_back ({ static_cast<int> (time), message.getRawData()[0],
                                                       message.getRawData()[1], message.getRawData()[2] });
                        }
                    }
                }
            }
        }
        else if (midiClip != nullptr)
        {
            addMidiClipEvents (*midiClip, pos, numSamples, midi);
        }

        processSlotChainUnlocked (trackSlotId (t, 0), kInsertSlots, buffer, midi, numSamples, true);
    }

    // Per-track tone controls.
    trackEq[t].setGains (tr.lowDb.load (std::memory_order_relaxed), tr.highDb.load (std::memory_order_relaxed));
    trackEq[t].process (buffer, numSamples);

    const float fader = static_cast<float> (tr.gain.load (std::memory_order_relaxed));
    const float pan = tr.pan.load (std::memory_order_relaxed);
    // Stereo balance law: unity at centre, opposite side fades smoothly to zero.
    const float panL = pan > 0.0f ? 1.0f - pan : 1.0f;
    const float panR = pan < 0.0f ? 1.0f + pan : 1.0f;
    const float gainL = fader * panL;
    const float gainR = fader * panR;
    buffer.applyGain (0, 0, numSamples, gainL);
    buffer.applyGain (1, 0, numSamples, gainR);

    const float peak = juce::jlimit (0.0f, kMeterCeiling, buffer.getMagnitude (0, numSamples));
    const bool muted = tr.muted.load (std::memory_order_relaxed);
    trackMeters[t].store (muted ? 0.0f : peak, std::memory_order_relaxed);

    if (muted)
        return;

    masterMix.addFrom (0, 0, buffer, 0, 0, numSamples);
    masterMix.addFrom (1, 0, buffer, 1, 0, numSamples);

    const float send = tr.auxSend.load (std::memory_order_relaxed);
    if (send > 0.0f)
    {
        sendBus.addFrom (0, 0, buffer, 0, 0, numSamples, send);
        sendBus.addFrom (1, 0, buffer, 1, 0, numSamples, send);
    }

    juce::ignoreUnused (midiForTrack);
}

void AudioEngine::renderBlock (TransportMode mode, juce::int64 pos, int numSamples,
                               const float* const* inputs, int numInputs,
                               float* const* outputs, int numOutputs)
{
    juce::ScopedNoDenormals noDenormals;

    masterMix.clear (0, numSamples);
    sendBus.clear (0, numSamples);

    for (int t = 0; t < kNumTracks; ++t)
        trackMidi[t].clear();

    {
        // One lock covers the entire graph so a chain is never half-swapped.
        const juce::ScopedLock sl (pluginLock);

        for (int t = 0; t < kNumTracks; ++t)
            renderTrack (t, mode, pos, numSamples, inputs, numInputs);

        // ---- Send / return bus -------------------------------------------------
        dummyMidi.clear();
        processSlotChainUnlocked (kSendReturnBase, kInsertSlots, sendBus, dummyMidi, numSamples, false);
        const float returnGain = auxReturnGain.load (std::memory_order_relaxed);
        sendBus.applyGain (0, numSamples, returnGain);
        auxMeter.store (juce::jlimit (0.0f, kMeterCeiling, sendBus.getMagnitude (0, numSamples)),
                        std::memory_order_relaxed);
        masterMix.addFrom (0, 0, sendBus, 0, 0, numSamples);
        masterMix.addFrom (1, 0, sendBus, 1, 0, numSamples);

        // ---- Master section ----------------------------------------------------
        dummyMidi.clear();
        processSlotChainUnlocked (kMasterBase, kInsertSlots, masterMix, dummyMidi, numSamples, false);
    }

    const float master = static_cast<float> (masterGain.load (std::memory_order_relaxed));
    masterMix.applyGain (0, numSamples, master);

    const float peakL = masterMix.getMagnitude (0, 0, numSamples);
    const float peakR = masterMix.getMagnitude (1, 0, numSamples);
    masterMeterL.store (juce::jlimit (0.0f, kMeterCeiling, peakL), std::memory_order_relaxed);
    masterMeterR.store (juce::jlimit (0.0f, kMeterCeiling, peakR), std::memory_order_relaxed);

    auto* left = masterMix.getWritePointer (0);
    auto* right = masterMix.getWritePointer (1);
    for (int i = 0; i < numSamples; ++i)
    {
        left[i] = juce::jlimit (-1.0f, 1.0f, left[i]);
        right[i] = juce::jlimit (-1.0f, 1.0f, right[i]);
    }

    if (outputs == nullptr)
        return;

    if (numOutputs >= 2)
    {
        if (outputs[0] != nullptr) juce::FloatVectorOperations::copy (outputs[0], left, numSamples);
        if (outputs[1] != nullptr) juce::FloatVectorOperations::copy (outputs[1], right, numSamples);
    }
    else if (numOutputs == 1 && outputs[0] != nullptr)
    {
        for (int i = 0; i < numSamples; ++i)
            outputs[0][i] = 0.5f * (left[i] + right[i]);
    }
}

void AudioEngine::addCountInClicks (float* const* outputs, int numOutputs, int numSamples) noexcept
{
    if (outputs == nullptr || numOutputs <= 0 || outputs[0] == nullptr)
        return;

    const double sr = currentSampleRate.load();
    const double beatSamples = countInBeatSamples.load();
    const auto total = countInTotalSamples.load();
    const auto remaining = countInRemainingSamples.load();
    const auto elapsed = total - remaining;

    if (sr <= 0.0 || beatSamples <= 0.0)
        return;

    const double clickSeconds = 0.045;
    const int clickLength = static_cast<int> (clickSeconds * sr);
    const double twoPi = 2.0 * juce::MathConstants<double>::pi;
    const int totalBeats = kCountInBars * kBeatsPerBar;

    for (int beat = 0; beat < totalBeats; ++beat)
    {
        const auto clickStart = static_cast<juce::int64> (std::llround (static_cast<double> (beat) * beatSamples));
        const auto clickEnd = clickStart + clickLength;
        if (clickEnd <= elapsed || clickStart >= elapsed + numSamples)
            continue;

        const int frequency = (beat % kBeatsPerBar) == 0 ? 1320 : 880;
        const double amplitude = (beat % kBeatsPerBar) == 0 ? 0.36 : 0.24;

        for (int i = 0; i < numSamples; ++i)
        {
            const auto absolute = elapsed + i;
            if (absolute < clickStart || absolute >= clickEnd)
                continue;

            const auto j = static_cast<double> (absolute - clickStart);
            const double decay = std::exp (-j / (sr * 0.011));
            const float value = static_cast<float> (amplitude * decay * std::sin (twoPi * frequency * j / sr));
            outputs[0][i] += value;
            if (numOutputs >= 2 && outputs[1] != nullptr)
                outputs[1][i] += value;
        }
    }
}

void AudioEngine::processAudioBlock (const float* const* inputChannelData,
                                     int numInputChannels,
                                     float* const* outputChannelData,
                                     int numOutputChannels,
                                     int numSamples)
{
    if (! dspPrepared.load() || numSamples <= 0 || numSamples > currentBlockSize.load())
        return;

    // Zero requested outputs up front; renderBlock writes each output channel.
    if (outputChannelData != nullptr)
        for (int ch = 0; ch < numOutputChannels; ++ch)
            if (outputChannelData[ch] != nullptr)
                juce::FloatVectorOperations::clear (outputChannelData[ch], numSamples);

    applyPendingCommand();

    // Gather live MIDI for this block.
    liveMidi.clear();
    midiCollector.removeNextBlockOfMessages (liveMidi, numSamples);

    if (panicPending.exchange (false))
    {
        for (int ch = 1; ch <= 16; ++ch)
        {
            liveMidi.addEvent (juce::MidiMessage (0xB0 | (ch - 1), 120, 0, 0.0), 0);
            liveMidi.addEvent (juce::MidiMessage (0xB0 | (ch - 1), 123, 0, 0.0), 0);
        }
    }

    auto mode = getTransportMode();
    const double sr = currentSampleRate.load();
    const double tempo = bpm.load();

    auto updatePlayHead = [this, sr, tempo] (TransportMode blockMode, juce::int64 pos)
    {
        const bool rolling = blockMode == TransportMode::playing || blockMode == TransportMode::recording;
        playHead.update (tempo, sr, pos, rolling, blockMode == TransportMode::recording);
    };

    if (mode == TransportMode::countIn)
    {
        // Count-in is a pre-roll: the transport itself is not rolling yet.
        updatePlayHead (TransportMode::stopped, transportSample.load());
        renderBlock (TransportMode::stopped, 0, numSamples, inputChannelData, numInputChannels,
                     outputChannelData, numOutputChannels);
        addCountInClicks (outputChannelData, numOutputChannels, numSamples);

        const auto remaining = countInRemainingSamples.load() - numSamples;
        countInRemainingSamples.store (juce::jmax<juce::int64> (0, remaining));

        if (remaining <= 0)
        {
            // The two-bar pre-roll is over: recording starts on the next audio block.
            transportSample.store (0);
            transportMode.store (static_cast<int> (TransportMode::recording));
            panicPending.store (true);
        }
        return;
    }

    if (mode == TransportMode::playing)
    {
        const auto maxLen = getMaxClipLengthSamplesAt (currentSampleRate.load());
        if (maxLen > 0 && transportSample.load() >= maxLen)
        {
            transportSample.store (maxLen);
            transportMode.store (static_cast<int> (TransportMode::stopped));
            panicPending.store (true);
            mode = TransportMode::stopped;
        }
    }

    if (mode == TransportMode::playing || mode == TransportMode::recording)
    {
        const auto pos = transportSample.load();
        updatePlayHead (mode, pos);
        renderBlock (mode, pos, numSamples, inputChannelData, numInputChannels,
                     outputChannelData, numOutputChannels);

        const auto newPos = pos + numSamples;

        if (mode == TransportMode::recording)
        {
            if (newPos >= activeMaxRecordSamples)
                finishRecording (activeMaxRecordSamples);
            else
                transportSample.store (newPos);
        }
        else
        {
            const auto maxLen = getMaxClipLengthSamplesAt (currentSampleRate.load());
            if (maxLen > 0 && newPos >= maxLen)
            {
                transportSample.store (maxLen);
                transportMode.store (static_cast<int> (TransportMode::stopped));
                panicPending.store (true);
            }
            else
            {
                transportSample.store (newPos);
            }
        }
    }
    else
    {
        updatePlayHead (TransportMode::stopped, transportSample.load());
        renderBlock (TransportMode::stopped, 0, numSamples, inputChannelData, numInputChannels,
                     outputChannelData, numOutputChannels);
    }
}
} // namespace studio144
