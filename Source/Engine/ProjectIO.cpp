#include "AudioEngine.h"

#include <unordered_map>

namespace studio144
{
namespace
{
constexpr int kProjectFormatVersion = 1;

juce::String routingKey (InputRouting r)
{
    switch (r)
    {
        case InputRouting::input1:   return "input1";
        case InputRouting::input2:   return "input2";
        case InputRouting::stereo12: return "stereo12";
        case InputRouting::input3:   return "input3";
        case InputRouting::input4:   return "input4";
        case InputRouting::stereo34: return "stereo34";
    }
    return "stereo12";
}

InputRouting routingFromKey (const juce::String& key)
{
    if (key == "input1")   return InputRouting::input1;
    if (key == "input2")   return InputRouting::input2;
    if (key == "input3")   return InputRouting::input3;
    if (key == "input4")   return InputRouting::input4;
    if (key == "stereo34") return InputRouting::stereo34;
    return InputRouting::stereo12;
}

bool writeStereoWav (const juce::File& file, const AudioClip& clip, juce::String& errorMessage)
{
    if (clip.audio.getNumChannels() < 1 || clip.audio.getNumSamples() <= 0)
    {
        errorMessage = "Clip has no audio.";
        return false;
    }

    file.getParentDirectory().createDirectory();
    file.deleteFile();

    auto fileStream = file.createOutputStream();
    if (fileStream == nullptr)
    {
        errorMessage = "Could not create " + file.getFullPathName();
        return false;
    }

    std::unique_ptr<juce::OutputStream> stream (std::move (fileStream));
    juce::WavAudioFormat wav;
    const auto options = juce::AudioFormatWriterOptions{}
                             .withSampleRate (clip.sampleRate)
                             .withNumChannels (2)
                             .withBitsPerSample (24);

    auto writer = wav.createWriterFor (stream, options);
    if (writer == nullptr)
    {
        errorMessage = "Could not create WAV writer for " + file.getFullPathName();
        return false;
    }

    juce::AudioBuffer<float> stereo (2, clip.audio.getNumSamples());
    stereo.clear();
    stereo.copyFrom (0, 0, clip.audio, 0, 0, clip.audio.getNumSamples());
    stereo.copyFrom (1, 0, clip.audio, juce::jmin (1, clip.audio.getNumChannels() - 1), 0,
                     clip.audio.getNumSamples());

    if (! writer->writeFromAudioSampleBuffer (stereo, 0, stereo.getNumSamples()))
    {
        errorMessage = "Writing audio data failed for " + file.getFullPathName();
        return false;
    }

    writer.reset();
    return true;
}

std::shared_ptr<AudioClip> readStereoWav (const juce::File& file, double expectedSampleRate)
{
    if (! file.existsAsFile())
        return nullptr;

    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatReader> reader (
        wav.createReaderFor (file.createInputStream().release(), true));
    if (reader == nullptr || reader->lengthInSamples <= 0 || reader->numChannels == 0)
        return nullptr;

    const auto length = static_cast<int> (juce::jmin<juce::int64> (reader->lengthInSamples,
                                                                   static_cast<juce::int64> (60 * 60 * 30) * 48000));
    auto clip = std::make_shared<AudioClip>();
    clip->sampleRate = reader->sampleRate > 0.0 ? reader->sampleRate : expectedSampleRate;
    clip->audio.setSize (2, length);
    clip->audio.clear();

    const int channels = juce::jmin (2, static_cast<int> (reader->numChannels));
    if (! reader->read (&clip->audio, 0, length, 0, true, true))
        return nullptr;

    if (channels == 1)
        clip->audio.copyFrom (1, 0, clip->audio, 0, 0, length);

    return clip;
}

juce::var makeArrayVar (std::initializer_list<double> values)
{
    juce::Array<juce::var> array;
    for (auto v : values)
        array.add (v);
    return array;
}
} // namespace

//==============================================================================
// Project naming and lifecycle
juce::String AudioEngine::sanitiseFileName (const juce::String& name)
{
    juce::String result = name.trim();
    juce::String out;

    for (int i = 0; i < result.length(); ++i)
    {
        const auto c = result[i];
        const bool allowed = juce::CharacterFunctions::isLetterOrDigit (c) || c == ' ' || c == '-'
                          || c == '_' || c == '.' || c == '(' || c == ')';
        out << (allowed ? juce::String::charToString (c) : juce::String ("_"));
    }

    out = out.trim().trimCharactersAtStart (".").trim();
    while (out.contains ("  "))
        out = out.replace ("  ", " ");

    if (out.isEmpty())
        out = "Untitled Session";
    if (out.length() > 72)
        out = out.substring (0, 72).trim();

    // Windows reserved device names.
    static const char* reserved[] { "CON", "PRN", "AUX", "NUL", "COM1", "COM2", "COM3", "COM4",
                                    "COM5", "COM6", "COM7", "COM8", "COM9", "LPT1", "LPT2", "LPT3",
                                    "LPT4", "LPT5", "LPT6", "LPT7", "LPT8", "LPT9" };
    for (auto* word : reserved)
        if (out.equalsIgnoreCase (word))
            out << "_";

    return out;
}

void AudioEngine::setProjectName (const juce::String& newName)
{
    const auto trimmed = newName.trim().isEmpty() ? juce::String ("Untitled Session") : newName.trim();
    if (trimmed != projectName)
    {
        projectName = trimmed;
        markDirty();
    }
}

void AudioEngine::resetToUnsavedProject (const juce::String& name)
{
    closeAllEditorsViaCallback();

    {
        const juce::ScopedLock sl (pluginLock);
        for (auto& slot : slots)
        {
            slot.instance.reset();
            slot.savedState.reset();
            slot.description = juce::PluginDescription();
            slot.hasDescription = false;
            slot.loadError.clear();
            slot.bypassed.store (false);
        }
    }

    initDefaultState();
    recordPrepared.fill (false);
    recordPreparedAsMidi.fill (false);
    for (int t = 0; t < kNumTracks; ++t)
    {
        recordLeft[t].clear();
        recordRight[t].clear();
        recordMidi[t].clear();
    }

    projectName = name.trim().isEmpty() ? juce::String ("Untitled Session") : name.trim();
    projectFolder = juce::File();
    projectFile = juce::File();
    dirty.store (false);

    if (dspPrepared.load())
    {
        for (int t = 0; t < kNumTracks; ++t)
            trackEq[t].prepare (currentSampleRate.load());
    }
}

bool AudioEngine::createProjectInFolder (const juce::String& name, const juce::File& parentFolder,
                                         juce::String& errorMessage, bool startFreshSession)
{
    const auto trimmed = name.trim();
    if (trimmed.isEmpty())
    {
        errorMessage = "Please enter a project name.";
        return false;
    }

    if (! parentFolder.isDirectory())
    {
        errorMessage = "The chosen location does not exist: " + parentFolder.getFullPathName();
        return false;
    }

    const auto safeName = sanitiseFileName (trimmed);
    const auto folder = parentFolder.getChildFile (safeName);

    if (folder.exists() && ! folder.isDirectory())
    {
        errorMessage = "A file with that name already exists in the chosen location.";
        return false;
    }

    const bool folderAlreadyExisted = folder.exists();
    if (! folder.createDirectory())
    {
        errorMessage = "Could not create the project folder: " + folder.getFullPathName();
        return false;
    }

    juce::StringArray existingEntries;
    for (const auto& child : juce::RangedDirectoryIterator (folder, false, "*", juce::File::findFilesAndDirectories))
        existingEntries.add (child.getFile().getFileName());

    const auto targetFile = folder.getChildFile (safeName + projectFileExtension);
    const bool hasExistingProject = targetFile.existsAsFile();

    if (folderAlreadyExisted && ! existingEntries.isEmpty() && ! hasExistingProject)
    {
        // Non-empty, unrelated folder: do not silently take it over.
        errorMessage = "The folder \"" + safeName + "\" already exists and does not contain a Studio144 project.";
        return false;
    }

    const bool overwriting = hasExistingProject;
    juce::ignoreUnused (overwriting);

    if (startFreshSession)
        resetToUnsavedProject (trimmed);

    projectName = trimmed;
    projectFolder = folder;
    projectFile = targetFile;
    markDirty();

    return saveProject (errorMessage);
}

bool AudioEngine::saveProject (juce::String& errorMessage)
{
    if (projectFolder == juce::File() || projectFile == juce::File())
    {
        errorMessage = "This session has no project folder yet. Use NEW PROJECT to create one.";
        return false;
    }

    if (! projectFolder.isDirectory() && ! projectFolder.createDirectory())
    {
        errorMessage = "Could not create the project folder: " + projectFolder.getFullPathName();
        return false;
    }

    const auto audioFolder = projectFolder.getChildFile ("Audio");
    if (! audioFolder.createDirectory())
    {
        juce::ignoreUnused (audioFolder);

        // It may already exist; only fail if writing clips fails below.
    }

    juce::var rootVar (new juce::DynamicObject());
    auto* root = rootVar.getDynamicObject();
    root->setProperty ("format", "Studio144 Project");
    root->setProperty ("version", kProjectFormatVersion);
    root->setProperty ("name", projectName);
    root->setProperty ("bpm", bpm.load());
    root->setProperty ("auxReturnGain", static_cast<double> (auxReturnGain.load()));
    root->setProperty ("masterGain", masterGain.load());

    // Clean stale audio files for tracks that no longer exist.
    juce::Array<juce::var> trackArray;
    for (int t = 0; t < kNumTracks; ++t)
    {
        const auto& tr = tracks[static_cast<std::size_t> (t)];
        auto* trackObject = new juce::DynamicObject();
        const auto isMidi = tr.mode.load() == static_cast<int> (TrackMode::midi);
        trackObject->setProperty ("mode", isMidi ? "midi" : "audio");
        trackObject->setProperty ("routing", routingKey (static_cast<InputRouting> (tr.routing.load())));
        trackObject->setProperty ("midiChannel", tr.midiChannel.load());
        trackObject->setProperty ("armed", tr.armed.load());
        trackObject->setProperty ("muted", tr.muted.load());
        trackObject->setProperty ("gain", tr.gain.load());
        trackObject->setProperty ("pan", static_cast<double> (tr.pan.load()));
        trackObject->setProperty ("trim", static_cast<double> (tr.trim.load()));
        trackObject->setProperty ("lowDb", static_cast<double> (tr.lowDb.load()));
        trackObject->setProperty ("highDb", static_cast<double> (tr.highDb.load()));
        trackObject->setProperty ("auxSend", static_cast<double> (tr.auxSend.load()));

        const auto audioFile = audioFolder.getChildFile ("Track_" + juce::String (t + 1) + ".wav");
        const auto audioClip = tr.audioClip.load (std::memory_order_acquire);
        const auto midiClip = tr.midiClip.load (std::memory_order_acquire);

        if (! isMidi && audioClip != nullptr && audioClip->audio.getNumSamples() > 0)
        {
            juce::String clipError;
            if (! writeStereoWav (audioFile, *audioClip, clipError))
            {
                errorMessage = "Could not save audio for track " + juce::String (t + 1) + ": " + clipError;
                return false;
            }

            auto* clipObject = new juce::DynamicObject();
            clipObject->setProperty ("file", "Audio/" + audioFile.getFileName());
            clipObject->setProperty ("sampleRate", audioClip->sampleRate);
            clipObject->setProperty ("lengthSeconds", audioClip->lengthSeconds());
            trackObject->setProperty ("audioClip", juce::var (clipObject));
        }
        else
        {
            if (audioFile.existsAsFile())
                audioFile.deleteFile();
            trackObject->setProperty ("audioClip", juce::var());
        }

        if (isMidi && midiClip != nullptr)
        {
            auto* clipObject = new juce::DynamicObject();
            clipObject->setProperty ("sampleRate", midiClip->sampleRate);
            clipObject->setProperty ("lengthSeconds", midiClip->lengthSeconds);
            juce::Array<juce::var> events;
            events.ensureStorageAllocated (static_cast<int> (midiClip->events.size()));
            for (const auto& ev : midiClip->events)
            {
                juce::Array<juce::var> tuple;
                tuple.add (ev.timeSamples);
                tuple.add (static_cast<int> (ev.status));
                tuple.add (static_cast<int> (ev.data1));
                tuple.add (static_cast<int> (ev.data2));
                events.add (juce::var (tuple));
            }
            clipObject->setProperty ("events", events);
            trackObject->setProperty ("midiClip", juce::var (clipObject));
        }
        else
        {
            trackObject->setProperty ("midiClip", juce::var());
        }

        trackArray.add (juce::var (trackObject));
    }
    root->setProperty ("tracks", trackArray);

    juce::Array<juce::var> slotArray;
    {
        const juce::ScopedLock sl (pluginLock);
        for (int id = 0; id < kTotalSlots; ++id)
        {
            const auto& slot = slots[static_cast<std::size_t> (id)];
            if (! slot.hasDescription)
                continue;

            auto* slotObject = new juce::DynamicObject();
            slotObject->setProperty ("slotId", id);
            slotObject->setProperty ("bypassed", slot.bypassed.load());

            juce::String descXml;
            if (auto xml = slot.description.createXml())
                descXml = xml->toString();
            slotObject->setProperty ("descriptionXml", descXml);

            juce::MemoryBlock state;
            if (slot.instance != nullptr)
            {
                slot.instance->getStateInformation (state);
            }
            else
            {
                state = slot.savedState;
            }

            if (state.getSize() > 0)
                slotObject->setProperty ("stateBase64", juce::Base64::toBase64 (state.getData(), state.getSize()));
            else
                slotObject->setProperty ("stateBase64", juce::String());

            slotArray.add (juce::var (slotObject));
        }
    }
    root->setProperty ("slots", slotArray);

    const auto json = juce::JSON::toString (rootVar, true);

    juce::TemporaryFile temp (projectFile);
    {
        auto out = temp.getFile().createOutputStream();
        if (out == nullptr)
        {
            errorMessage = "Could not write the project file: " + projectFile.getFullPathName();
            return false;
        }
        out->writeText (json, false, false, "\n");
        out->flush();
        if (out->getStatus().failed())
        {
            errorMessage = "Writing the project file failed: " + out->getStatus().getErrorMessage();
            return false;
        }
    }

    if (! temp.overwriteTargetFileWithTemporary())
    {
        errorMessage = "Could not replace the project file: " + projectFile.getFullPathName();
        return false;
    }

    dirty.store (false);
    sendChangeMessage();
    return true;
}

bool AudioEngine::loadProject (const juce::File& file, juce::String& errorMessage)
{
    if (! file.existsAsFile())
    {
        errorMessage = "The project file does not exist: " + file.getFullPathName();
        return false;
    }

    juce::var parsed;
    const auto parseResult = juce::JSON::parse (file.loadFileAsString(), parsed);
    if (parseResult.failed() || ! parsed.isObject())
    {
        errorMessage = "This is not a valid Studio144 project file.";
        return false;
    }

    auto* root = parsed.getDynamicObject();
    if (root == nullptr || root->getProperty ("format").toString() != "Studio144 Project")
    {
        errorMessage = "Unsupported project format.";
        return false;
    }

    const auto version = static_cast<int> (root->getProperty ("version"));
    if (version < 1 || version > kProjectFormatVersion)
    {
        errorMessage = "This project was created by a newer version of Studio144.";
        return false;
    }

    const auto folder = file.getParentDirectory();

    // Stop playback and edit sessions cleanly.
    closeAllEditorsViaCallback();

    transportMode.store (static_cast<int> (TransportMode::stopped));
    transportSample.store (0);
    pendingCommand.store (commandNone);
    countInRemainingSamples.store (0);
    panicPending.store (true);
    discardRecording.store (false);
    finalizePending.store (false);
    armedMaskAtRecord.store (0);

    for (int t = 0; t < kNumTracks; ++t)
    {
        recordPrepared[t] = false;
        recordPreparedAsMidi[t] = false;
        recordLeft[t].clear();
        recordRight[t].clear();
        recordMidi[t].clear();
    }

    // Reset mixer state before applying the stored values.
    const auto storedName = root->getProperty ("name").toString();
    projectName = storedName.isNotEmpty() ? storedName : file.getFileNameWithoutExtension();
    projectFolder = folder;
    projectFile = file;

    const auto storedBpm = static_cast<double> (root->getProperty ("bpm"));
    bpm.store (juce::jlimit (40.0, 240.0, storedBpm > 0.0 ? storedBpm : 120.0));
    const auto storedReturn = static_cast<double> (root->getProperty ("auxReturnGain"));
    const auto storedMaster = static_cast<double> (root->getProperty ("masterGain"));
    auxReturnGain.store (static_cast<float> (juce::jlimit (0.0, 2.5, storedReturn > 0.0 ? storedReturn : 0.8)));
    masterGain.store (juce::jlimit (0.0, 3.5, storedMaster > 0.0 ? storedMaster : 0.8));

    const auto trackArray = root->getProperty ("tracks");
    for (int t = 0; t < kNumTracks; ++t)
    {
        auto& tr = tracks[static_cast<std::size_t> (t)];
        auto* trackObject = trackArray.isArray() && t < trackArray.size()
                                ? trackArray[t].getDynamicObject() : nullptr;
        if (trackObject == nullptr)
        {
            tr.mode.store (static_cast<int> (TrackMode::audio));
            tr.routing.store (static_cast<int> (t == 0 ? InputRouting::input1
                                                       : t == 1 ? InputRouting::input2
                                                                : InputRouting::stereo12));
            tr.midiChannel.store (0);
            tr.armed.store (t == 0);
            tr.muted.store (false);
            tr.gain.store (0.8);
            tr.pan.store (0.0f);
            tr.trim.store (1.0f);
            tr.lowDb.store (0.0f);
            tr.highDb.store (0.0f);
            tr.auxSend.store (0.0f);
            tr.audioClip.store (nullptr);
            tr.midiClip.store (nullptr);
            continue;
        }

        const bool isMidi = trackObject->getProperty ("mode").toString() == "midi";
        tr.mode.store (static_cast<int> (isMidi ? TrackMode::midi : TrackMode::audio));
        tr.routing.store (static_cast<int> (routingFromKey (trackObject->getProperty ("routing").toString())));
        tr.midiChannel.store (juce::jlimit (0, 16, static_cast<int> (trackObject->getProperty ("midiChannel"))));
        tr.armed.store (static_cast<bool> (trackObject->getProperty ("armed")));
        tr.muted.store (static_cast<bool> (trackObject->getProperty ("muted")));
        tr.gain.store (juce::jlimit (0.0, 3.5, static_cast<double> (trackObject->getProperty ("gain")) > 0.0
                                         ? static_cast<double> (trackObject->getProperty ("gain")) : 0.8));
        tr.pan.store (juce::jlimit (-1.0f, 1.0f, static_cast<float> (static_cast<double> (trackObject->getProperty ("pan")))));
        tr.trim.store (juce::jlimit (0.0f, 4.0f, static_cast<float> (static_cast<double> (trackObject->getProperty ("trim"))) > 0.0f
                                         ? static_cast<float> (static_cast<double> (trackObject->getProperty ("trim"))) : 1.0f));
        tr.lowDb.store (juce::jlimit (-12.0f, 12.0f, static_cast<float> (static_cast<double> (trackObject->getProperty ("lowDb")))));
        tr.highDb.store (juce::jlimit (-12.0f, 12.0f, static_cast<float> (static_cast<double> (trackObject->getProperty ("highDb")))));
        tr.auxSend.store (juce::jlimit (0.0f, 1.5f, static_cast<float> (static_cast<double> (trackObject->getProperty ("auxSend")))));

        // Audio clip
        std::shared_ptr<const AudioClip> audioClip;
        if (! isMidi)
        {
            if (auto* clipObject = trackObject->getProperty ("audioClip").getDynamicObject())
            {
                const auto relative = clipObject->getProperty ("file").toString();
                if (relative.isNotEmpty())
                {
                    const auto clipFile = folder.getChildFile (relative);
                    audioClip = readStereoWav (clipFile, static_cast<double> (clipObject->getProperty ("sampleRate")));
                    if (audioClip == nullptr)
                        errorMessage = "Warning: missing or unreadable audio clip " + relative;
                }
            }
        }
        else
        {
            audioClip.reset();
        }
        tr.audioClip.store (audioClip, std::memory_order_release);

        // MIDI clip
        std::shared_ptr<const MidiClip> midiClip;
        if (isMidi)
        {
            if (auto* clipObject = trackObject->getProperty ("midiClip").getDynamicObject())
            {
                auto clip = std::make_shared<MidiClip>();
                clip->sampleRate = static_cast<double> (clipObject->getProperty ("sampleRate"));
                if (clip->sampleRate <= 0.0)
                    clip->sampleRate = 48000.0;
                clip->lengthSeconds = static_cast<double> (clipObject->getProperty ("lengthSeconds"));
                if (const auto* events = clipObject->getProperty ("events").getArray())
                {
                    clip->events.reserve (static_cast<std::size_t> (events->size()));
                    for (const auto& evVar : *events)
                    {
                        if (const auto* tuple = evVar.getArray(); tuple != nullptr && tuple->size() >= 4)
                        {
                            RecordedMidiEvent ev;
                            ev.timeSamples = static_cast<int> ((*tuple)[0]);
                            ev.status = static_cast<std::uint8_t> (static_cast<int> ((*tuple)[1]) & 0xFF);
                            ev.data1 = static_cast<std::uint8_t> (static_cast<int> ((*tuple)[2]) & 0x7F);
                            ev.data2 = static_cast<std::uint8_t> (static_cast<int> ((*tuple)[3]) & 0x7F);
                            clip->events.push_back (ev);
                        }
                    }
                }
                std::sort (clip->events.begin(), clip->events.end(),
                           [] (const RecordedMidiEvent& a, const RecordedMidiEvent& b)
                           { return a.timeSamples < b.timeSamples; });
                if (clip->lengthSeconds <= 0.0 && ! clip->events.empty())
                    clip->lengthSeconds = static_cast<double> (clip->events.back().timeSamples) / clip->sampleRate;
                midiClip = clip;
            }
        }
        else
        {
            midiClip.reset();
        }
        tr.midiClip.store (midiClip, std::memory_order_release);
    }

    // ---- Plug-in slots -------------------------------------------------------
    struct PendingSlot
    {
        int slotId = 0;
        juce::PluginDescription description;
        juce::MemoryBlock state;
        bool bypassed = false;
        bool valid = false;
    };
    std::vector<PendingSlot> pending;

    if (const auto* slotArray = root->getProperty ("slots").getArray())
    {
        for (const auto& slotVar : *slotArray)
        {
            auto* slotObject = slotVar.getDynamicObject();
            if (slotObject == nullptr)
                continue;
            PendingSlot ps;
            ps.slotId = static_cast<int> (slotObject->getProperty ("slotId"));
            if (! juce::isPositiveAndBelow (ps.slotId, kTotalSlots))
                continue;
            if (auto xml = juce::parseXML (slotObject->getProperty ("descriptionXml").toString()))
                ps.description.loadFromXml (*xml);
            if (ps.description.name.isEmpty() && ps.description.createIdentifierString().isEmpty())
                continue;
            ps.bypassed = static_cast<bool> (slotObject->getProperty ("bypassed"));
            const auto b64 = slotObject->getProperty ("stateBase64").toString();
            if (b64.isNotEmpty())
            {
                juce::MemoryOutputStream decoded;
                if (juce::Base64::convertFromBase64 (decoded, b64))
                    ps.state = decoded.getMemoryBlock();
            }
            ps.valid = true;
            pending.push_back (std::move (ps));
        }
    }

    // Instantiate new instances without holding the audio lock, then swap them in.
    std::array<std::unique_ptr<juce::AudioPluginInstance>, kTotalSlots> newInstances;
    std::array<juce::MemoryBlock, kTotalSlots> newStates;
    std::array<juce::PluginDescription, kTotalSlots> newDescriptions;
    std::array<bool, kTotalSlots> hasNew {};
    std::array<bool, kTotalSlots> newBypassed {};
    std::array<juce::String, kTotalSlots> newErrors;
    int firstLoadError = -1;

    const double sr = currentSampleRate.load() > 0.0 ? currentSampleRate.load() : 48000.0;
    const int blockSize = juce::jmax (64, currentBlockSize.load());

    for (const auto& ps : pending)
    {
        const auto index = static_cast<std::size_t> (ps.slotId);
        hasNew[index] = true;
        newDescriptions[index] = ps.description;
        newStates[index] = ps.state;
        newBypassed[index] = ps.bypassed;

        juce::String createError;
        auto instance = formatManager.createPluginInstance (ps.description, sr, blockSize, createError);
        if (instance != nullptr)
        {
            if (ps.state.getSize() > 0)
                instance->setStateInformation (ps.state.getData(), static_cast<int> (ps.state.getSize()));
            instance->setPlayHead (&playHead);
            configurePluginForStereo (*instance, sr, blockSize);
            newInstances[index] = std::move (instance);
        }
        else
        {
            newErrors[index] = createError.isNotEmpty() ? createError : juce::String ("Plug-in not found");
            if (firstLoadError < 0)
                firstLoadError = ps.slotId;
        }
    }

    {
        const juce::ScopedLock sl (pluginLock);
        for (int id = 0; id < kTotalSlots; ++id)
        {
            const auto index = static_cast<std::size_t> (id);
            auto& slot = slots[index];
            slot.instance = std::move (newInstances[index]);
            if (hasNew[index])
            {
                slot.description = newDescriptions[index];
                slot.hasDescription = true;
                slot.savedState = newStates[index];
                slot.bypassed.store (newBypassed[index]);
                slot.loadError = newErrors[index];
            }
            else
            {
                slot.description = juce::PluginDescription();
                slot.hasDescription = false;
                slot.savedState.reset();
                slot.bypassed.store (false);
                slot.loadError.clear();
            }
        }
    }

    if (dspPrepared.load())
    {
        for (int t = 0; t < kNumTracks; ++t)
            trackEq[t].prepare (currentSampleRate.load());
        midiCollector.reset (currentSampleRate.load());
    }

    // Clamp routings to whatever the current interface offers.
    if (dspPrepared.load() && currentInputChannels.load() > 0)
        sanitizeRoutingForInputCount (currentInputChannels.load());

    dirty.store (false);
    sendChangeMessage();

    if (firstLoadError >= 0 && errorMessage.isEmpty())
        errorMessage = "Some plug-ins could not be found and are shown offline.";

    return true;
}

//==============================================================================
// Offline mixdown
std::shared_ptr<AudioEngine::OfflineGraph> AudioEngine::buildOfflineGraph() const
{
    auto graph = std::make_shared<OfflineGraph>();
    const double sr = currentSampleRate.load() > 0.0 ? currentSampleRate.load() : 48000.0;
    graph->sampleRate = sr;
    graph->blockSize = juce::jlimit (64, 2048, juce::jmax (256, currentBlockSize.load()));
    graph->bpm = bpm.load();
    graph->auxReturnGain = static_cast<double> (auxReturnGain.load());
    graph->masterGain = masterGain.load();

    double longestSeconds = 0.0;
    for (int t = 0; t < kNumTracks; ++t)
    {
        const auto& tr = tracks[static_cast<std::size_t> (t)];
        auto& snap = graph->tracks[static_cast<std::size_t> (t)];
        snap.mode = static_cast<TrackMode> (tr.mode.load());
        snap.gain = tr.gain.load();
        snap.pan = tr.pan.load();
        snap.lowDb = tr.lowDb.load();
        snap.highDb = tr.highDb.load();
        snap.auxSend = tr.auxSend.load();
        snap.muted = tr.muted.load();
        if (snap.mode == TrackMode::audio)
        {
            snap.audioClip = tr.audioClip.load();
            if (snap.audioClip != nullptr)
                longestSeconds = juce::jmax (longestSeconds, snap.audioClip->lengthSeconds());
        }
        else
        {
            snap.midiClip = tr.midiClip.load();
            if (snap.midiClip != nullptr)
                longestSeconds = juce::jmax (longestSeconds, snap.midiClip->lengthSeconds);
        }
    }

    if (longestSeconds <= 0.0)
    {
        graph->totalSamples = 0;
        return graph;
    }

    graph->totalSamples = static_cast<juce::int64> (std::llround (longestSeconds * sr))
                        + static_cast<juce::int64> (std::llround (kMixdownTailSeconds * sr));

    // Snapshot and clone every loaded plug-in for a lock-free render.
    std::array<bool, kTotalSlots> hasDesc {};
    std::array<juce::PluginDescription, kTotalSlots> descriptions;
    std::array<juce::MemoryBlock, kTotalSlots> states;
    std::array<bool, kTotalSlots> bypassed {};

    {
        const juce::ScopedLock sl (pluginLock);
        for (int id = 0; id < kTotalSlots; ++id)
        {
            const auto& slot = slots[static_cast<std::size_t> (id)];
            if (! slot.hasDescription)
                continue;
            hasDesc[static_cast<std::size_t> (id)] = true;
            descriptions[static_cast<std::size_t> (id)] = slot.description;
            bypassed[static_cast<std::size_t> (id)] = slot.bypassed.load();
            if (slot.instance != nullptr)
                slot.instance->getStateInformation (states[static_cast<std::size_t> (id)]);
            else
                states[static_cast<std::size_t> (id)] = slot.savedState;
        }
    }

    for (int id = 0; id < kTotalSlots; ++id)
    {
        const auto index = static_cast<std::size_t> (id);
        auto& snap = graph->slots[index];
        snap.bypassed = bypassed[index];
        if (! hasDesc[index])
            continue;
        snap.hasDescription = true;
        snap.description = descriptions[index];
        snap.state = states[index];

        juce::String error;
        auto instance = formatManager.createPluginInstance (snap.description, sr, graph->blockSize, error);
        if (instance != nullptr)
        {
            if (snap.state.getSize() > 0)
                instance->setStateInformation (snap.state.getData(), static_cast<int> (snap.state.getSize()));
            instance->setPlayHead (&graph->playHead);
            configurePluginForStereo (*instance, sr, graph->blockSize);
            instance->reset();
            snap.instance = std::move (instance);
        }
    }

    return graph;
}

bool AudioEngine::renderOfflineGraph (OfflineGraph& graph, const juce::File& destination,
                                      std::shared_ptr<std::atomic<float>> progress,
                                      double& outSeconds, juce::String& errorMessage)
{
    outSeconds = 0.0;

    if (graph.totalSamples <= 0)
    {
        errorMessage = "There is nothing to export yet. Record a track or load a project first.";
        return false;
    }

    const double sr = graph.sampleRate;
    const int maxBlock = graph.blockSize;

    destination.getParentDirectory().createDirectory();
    destination.deleteFile();

    auto fileStream = destination.createOutputStream();
    if (fileStream == nullptr)
    {
        errorMessage = "Could not create the WAV file: " + destination.getFullPathName();
        return false;
    }

    std::unique_ptr<juce::OutputStream> stream (std::move (fileStream));
    juce::WavAudioFormat wav;
    const auto writerOptions = juce::AudioFormatWriterOptions{}
                                   .withSampleRate (sr)
                                   .withNumChannels (2)
                                   .withBitsPerSample (24);
    auto writer = wav.createWriterFor (stream, writerOptions);
    if (writer == nullptr)
    {
        errorMessage = "Could not open the WAV writer.";
        return false;
    }

    juce::AudioBuffer<float> masterMix (2, maxBlock);
    juce::AudioBuffer<float> sendBus (2, maxBlock);
    juce::AudioBuffer<float> trackBuffer (2, maxBlock);
    std::array<TwoBandEq, kNumTracks> eqs;
    for (auto& eq : eqs)
        eq.prepare (sr);

    juce::MidiBuffer liveMidi, dummyMidi, trackMidi;
    trackMidi.ensureSize (16384);
    dummyMidi.ensureSize (1024);

    auto processChain = [&graph] (int firstSlot, juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi,
                                  bool feedMidi)
    {
        for (int i = 0; i < kInsertSlots; ++i)
        {
            auto& slot = graph.slots[static_cast<std::size_t> (firstSlot + i)];
            if (slot.instance == nullptr || slot.bypassed)
                continue;

            if (! feedMidi)
                midi.clear();
            slot.instance->processBlock (buffer, midi);
        }
    };

    auto copyClip = [&] (const AudioClip& clip, juce::int64 pos, int numSamples)
    {
        trackBuffer.clear();
        if (clip.audio.getNumSamples() <= 1 || clip.sampleRate <= 0.0)
            return;

        const double ratio = clip.sampleRate / sr;
        const double start = static_cast<double> (pos) * ratio;
        const int clipLen = clip.audio.getNumSamples();
        if (start >= static_cast<double> (clipLen))
            return;

        const auto* srcL = clip.audio.getReadPointer (0);
        const auto* srcR = clip.audio.getReadPointer (juce::jmin (1, clip.audio.getNumChannels() - 1));
        auto* dstL = trackBuffer.getWritePointer (0);
        auto* dstR = trackBuffer.getWritePointer (1);

        if (std::abs (ratio - 1.0) < 1.0e-9)
        {
            const int sourceStart = static_cast<int> (std::llround (start));
            const int toCopy = juce::jmin (numSamples, clipLen - sourceStart);
            if (toCopy > 0)
            {
                trackBuffer.copyFrom (0, 0, srcL + sourceStart, toCopy);
                trackBuffer.copyFrom (1, 0, srcR + sourceStart, toCopy);
            }
            return;
        }

        for (int i = 0; i < numSamples; ++i)
        {
            const double index = start + static_cast<double> (i) * ratio;
            if (index >= static_cast<double> (clipLen - 1))
                break;
            const int i0 = static_cast<int> (index);
            const float frac = static_cast<float> (index - static_cast<double> (i0));
            dstL[i] = srcL[i0] + frac * (srcL[i0 + 1] - srcL[i0]);
            dstR[i] = srcR[i0] + frac * (srcR[i0 + 1] - srcR[i0]);
        }
    };

    auto addClipMidi = [&] (const MidiClip& clip, juce::int64 pos, int numSamples)
    {
        if (clip.sampleRate <= 0.0)
            return;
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
                trackMidi.addEvent (juce::MidiMessage (ev.status, ev.data1, 0.0), offsetInt);
            else
                trackMidi.addEvent (juce::MidiMessage (ev.status, ev.data1, ev.data2, 0.0), offsetInt);
        }
    };

    const juce::int64 totalSamples = graph.totalSamples;
    juce::int64 position = 0;

    while (position < totalSamples)
    {
        const int numSamples = static_cast<int> (juce::jmin<juce::int64> (maxBlock, totalSamples - position));
        graph.playHead.update (graph.bpm, sr, position, true, false);
        masterMix.clear (0, numSamples);
        sendBus.clear (0, numSamples);

        for (int t = 0; t < kNumTracks; ++t)
        {
            const auto& snap = graph.tracks[static_cast<std::size_t> (t)];
            trackBuffer.clear (0, numSamples);
            const bool isMidi = snap.mode == TrackMode::midi;

            if (isMidi)
            {
                trackMidi.clear();
                if (snap.midiClip != nullptr)
                    addClipMidi (*snap.midiClip, position, numSamples);
                processChain (trackSlotId (t, 0), trackBuffer, trackMidi, true);
            }
            else
            {
                if (snap.audioClip != nullptr)
                    copyClip (*snap.audioClip, position, numSamples);
                dummyMidi.clear();
                processChain (trackSlotId (t, 0), trackBuffer, dummyMidi, false);
            }

            eqs[static_cast<std::size_t> (t)].setGains (snap.lowDb, snap.highDb);
            eqs[static_cast<std::size_t> (t)].process (trackBuffer, numSamples);

            const float fader = static_cast<float> (snap.gain);
            const float pan = snap.pan;
            const float gainL = fader * (pan > 0.0f ? 1.0f - pan : 1.0f);
            const float gainR = fader * (pan < 0.0f ? 1.0f + pan : 1.0f);
            trackBuffer.applyGain (0, 0, numSamples, gainL);
            trackBuffer.applyGain (1, 0, numSamples, gainR);

            if (snap.muted)
                continue;

            masterMix.addFrom (0, 0, trackBuffer, 0, 0, numSamples);
            masterMix.addFrom (1, 0, trackBuffer, 1, 0, numSamples);

            if (snap.auxSend > 0.0f)
            {
                sendBus.addFrom (0, 0, trackBuffer, 0, 0, numSamples, snap.auxSend);
                sendBus.addFrom (1, 0, trackBuffer, 1, 0, numSamples, snap.auxSend);
            }
        }

        dummyMidi.clear();
        processChain (kSendReturnBase, sendBus, dummyMidi, false);
        sendBus.applyGain (0, numSamples, static_cast<float> (graph.auxReturnGain));
        masterMix.addFrom (0, 0, sendBus, 0, 0, numSamples);
        masterMix.addFrom (1, 0, sendBus, 1, 0, numSamples);

        dummyMidi.clear();
        processChain (kMasterBase, masterMix, dummyMidi, false);

        masterMix.applyGain (0, numSamples, static_cast<float> (graph.masterGain));

        auto* left = masterMix.getWritePointer (0);
        auto* right = masterMix.getWritePointer (1);
        for (int i = 0; i < numSamples; ++i)
        {
            left[i] = juce::jlimit (-1.0f, 1.0f, left[i]);
            right[i] = juce::jlimit (-1.0f, 1.0f, right[i]);
        }

        if (! writer->writeFromAudioSampleBuffer (masterMix, 0, numSamples))
        {
            errorMessage = "Writing audio to the WAV file failed (disk full?).";
            return false;
        }

        position += numSamples;
        if (progress != nullptr)
            progress->store (static_cast<float> (static_cast<double> (position) / static_cast<double> (totalSamples)));
    }

    writer.reset();
    outSeconds = static_cast<double> (totalSamples) / sr;
    if (progress != nullptr)
        progress->store (1.0f);
    return true;
}

float AudioEngine::getExportProgress() const noexcept
{
    return exportProgress != nullptr ? exportProgress->load() : -1.0f;
}

void AudioEngine::startMixdown (const juce::File& destination, std::function<void (const MixdownResult&)> onFinished)
{
    if (exportThread.joinable())
        exportThread.join();

    auto graph = buildOfflineGraph();
    auto progress = std::make_shared<std::atomic<float>> (0.0f);
    exportProgress = progress;

    exportThread = std::thread ([graph, destination, progress, onFinished = std::move (onFinished)] () mutable
    {
        MixdownResult result;
        result.file = destination;

        if (graph == nullptr || graph->totalSamples <= 0)
        {
            result.success = false;
            result.message = "There is nothing to export yet. Record a track or load a project first.";
        }
        else
        {
            juce::String error;
            double seconds = 0.0;
            result.success = renderOfflineGraph (*graph, destination, progress, seconds, error);
            result.seconds = seconds;
            result.message = result.success
                                 ? "Exported " + juce::String (seconds, 2) + " s to " + destination.getFileName()
                                 : error;
        }

        if (onFinished != nullptr)
        {
            juce::MessageManager::callAsync ([onFinished, result] { onFinished (result); });
        }
    });
}

bool AudioEngine::renderMixdownBlocking (const juce::File& destination, double* outSeconds, juce::String& errorMessage)
{
    auto graph = buildOfflineGraph();
    if (graph == nullptr || graph->totalSamples <= 0)
    {
        errorMessage = "There is nothing to export yet. Record a track or load a project first.";
        return false;
    }

    double seconds = 0.0;
    auto progress = std::make_shared<std::atomic<float>> (0.0f);
    exportProgress = progress;
    const bool ok = renderOfflineGraph (*graph, destination, progress, seconds, errorMessage);
    if (ok && outSeconds != nullptr)
        *outSeconds = seconds;
    return ok;
}
} // namespace studio144
