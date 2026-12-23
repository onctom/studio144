#include "AudioEngine.h"

namespace studio144
{
namespace
{
std::unique_ptr<juce::AudioPluginInstance> instantiatePlugin (juce::AudioPluginFormatManager& formats,
                                                              const juce::PluginDescription& description,
                                                              const juce::MemoryBlock* state,
                                                              double sampleRate, int blockSize,
                                                              juce::AudioPlayHead* playHead,
                                                              juce::String& errorMessage)
{
    auto instance = formats.createPluginInstance (description, sampleRate, blockSize, errorMessage);
    if (instance == nullptr)
        return nullptr;

    if (state != nullptr && state->getSize() > 0)
        instance->setStateInformation (state->getData(), static_cast<int> (state->getSize()));

    instance->setPlayHead (playHead);
    configurePluginForStereo (*instance, sampleRate, blockSize);
    return instance;
}
} // namespace

SlotInfo AudioEngine::getSlotInfo (int slotId) const
{
    SlotInfo info;
    info.slotId = slotId;

    if (! juce::isPositiveAndBelow (slotId, kTotalSlots))
        return info;

    const juce::ScopedLock sl (pluginLock);
    const auto& slot = slots[static_cast<std::size_t> (slotId)];
    info.hasPlugin = slot.hasDescription;
    info.loaded = slot.instance != nullptr;
    info.bypassed = slot.bypassed.load (std::memory_order_relaxed);
    info.error = slot.loadError;

    if (slot.hasDescription)
    {
        info.name = slot.description.name.isNotEmpty() ? slot.description.name : slot.description.descriptiveName;
        info.formatName = slot.description.pluginFormatName;
        info.isInstrument = slot.description.isInstrument;
    }

    return info;
}

bool AudioEngine::loadPluginAt (int slotId, const juce::PluginDescription& description, juce::String& errorMessage)
{
    if (! juce::isPositiveAndBelow (slotId, kTotalSlots))
    {
        errorMessage = "Invalid insert slot.";
        return false;
    }

    const double sr = currentSampleRate.load();
    const int blockSize = juce::jmax (64, currentBlockSize.load());

    auto instance = instantiatePlugin (formatManager, description, nullptr, sr, blockSize, &playHead, errorMessage);
    if (instance == nullptr)
    {
        if (errorMessage.isEmpty())
            errorMessage = "The plug-in could not be instantiated.";
        return false;
    }

    // Close any editor showing the old instance before swapping it.
    if (slotChangeCallback != nullptr)
        slotChangeCallback (slotId);

    {
        const juce::ScopedLock sl (pluginLock);
        auto& slot = slots[static_cast<std::size_t> (slotId)];
        slot.instance = std::move (instance);
        slot.description = description;
        slot.hasDescription = true;
        slot.savedState.reset();
        slot.loadError.clear();
        slot.bypassed.store (false, std::memory_order_relaxed);
    }

    markDirty();
    return true;
}

void AudioEngine::removePluginAt (int slotId)
{
    if (! juce::isPositiveAndBelow (slotId, kTotalSlots))
        return;

    if (slotChangeCallback != nullptr)
        slotChangeCallback (slotId);

    {
        const juce::ScopedLock sl (pluginLock);
        auto& slot = slots[static_cast<std::size_t> (slotId)];
        slot.instance.reset();
        slot.savedState.reset();
        slot.description = juce::PluginDescription();
        slot.hasDescription = false;
        slot.loadError.clear();
        slot.bypassed.store (false, std::memory_order_relaxed);
    }

    markDirty();
}

void AudioEngine::toggleBypass (int slotId)
{
    if (! juce::isPositiveAndBelow (slotId, kTotalSlots))
        return;

    auto& slot = slots[static_cast<std::size_t> (slotId)];
    if (! slot.hasDescription)
        return;

    slot.bypassed.store (! slot.bypassed.load (std::memory_order_relaxed), std::memory_order_relaxed);
    markDirty();
}

std::unique_ptr<juce::AudioProcessorEditor> AudioEngine::createEditorForSlot (int slotId, juce::String& errorMessage)
{
    if (! juce::isPositiveAndBelow (slotId, kTotalSlots))
    {
        errorMessage = "Invalid insert slot.";
        return nullptr;
    }

    const juce::ScopedLock sl (pluginLock);
    auto& slot = slots[static_cast<std::size_t> (slotId)];
    if (slot.instance == nullptr)
    {
        errorMessage = slot.hasDescription
                           ? "This plug-in is offline. Its file or format could not be found."
                           : "No plug-in is loaded in this slot.";
        return nullptr;
    }

    if (! slot.instance->hasEditor())
    {
        errorMessage = "This plug-in does not provide an editor window.";
        return nullptr;
    }

    if (slot.instance->getActiveEditor() != nullptr)
        return nullptr; // window already open

    auto* editor = slot.instance->createEditorAndMakeActive();
    if (editor == nullptr)
    {
        errorMessage = "The plug-in editor could not be created.";
        return nullptr;
    }

    return std::unique_ptr<juce::AudioProcessorEditor> (editor);
}

//==============================================================================
juce::Array<juce::PluginDescription> AudioEngine::getAvailablePlugins() const
{
    auto types = knownPlugins.getTypes();
    std::sort (types.begin(), types.end(),
               [] (const juce::PluginDescription& a, const juce::PluginDescription& b)
               {
                   const auto an = a.name.isNotEmpty() ? a.name : a.descriptiveName;
                   const auto bn = b.name.isNotEmpty() ? b.name : b.descriptiveName;
                   return an.compareNatural (bn) < 0;
               });
    return types;
}

void AudioEngine::loadPluginListFromSettings()
{
    if (properties == nullptr)
        return;

    const auto stored = properties->getValue ("knownPlugins");
    if (stored.isEmpty())
        return;

    if (auto xml = juce::parseXML (stored))
    {
        if (xml->hasTagName ("KNOWNPLUGINS"))
        {
            knownPlugins.recreateFromXml (*xml);
            pluginLibraryRevision.fetch_add (1);
        }
    }
}

void AudioEngine::savePluginListToSettings()
{
    if (properties == nullptr)
        return;

    if (auto xml = knownPlugins.createXml())
    {
        properties->setValue ("knownPlugins", xml->toString());
        properties->saveIfNeeded();
    }
}

juce::String AudioEngine::getPluginScanCurrentName() const
{
    const std::lock_guard<std::mutex> lock (scanProgressMutex);
    return scanCurrentName;
}

void AudioEngine::startPluginScan()
{
    if (scanInProgress.exchange (true))
        return;

    if (scanThread.joinable())
        scanThread.join();

    // Merge any result that was waiting before starting the new pass.
    {
        std::lock_guard<std::mutex> lock (scanResultMutex);
        pendingScanTypes.clear();
        pendingScanFailures.clear();
    }
    scanCompleted.store (false);
    scanCancel.store (false);
    scanProgressDone.store (0);
    scanProgressTotal.store (0);
    {
        const std::lock_guard<std::mutex> lock (scanProgressMutex);
        scanCurrentName.clear();
    }

    const auto pedalFile = properties != nullptr
                               ? properties->getFile().getSiblingFile ("scan-in-progress.txt")
                               : juce::File();

    scanThread = std::thread ([this, pedalFile]()
    {
        // A full rescan rebuilds the library from the files currently present on
        // disk, so plug-ins that were uninstalled no longer linger in the list.
        juce::KnownPluginList localList;

        if (pedalFile != juce::File())
            pedalFile.getParentDirectory().createDirectory();

        // Crash recovery: the marker file holds the plug-in file that was being
        // scanned when a previous pass died. Skip it for this pass so the host
        // can start and finish the rest of the library.
        juce::StringArray crashBlacklist;
        if (pedalFile != juce::File() && pedalFile.existsAsFile())
        {
            const auto stuck = pedalFile.loadFileAsString().trim();
            if (stuck.isNotEmpty())
                crashBlacklist.add (stuck);
            pedalFile.deleteFile();
        }

        struct FormatWork
        {
            juce::AudioPluginFormat* format = nullptr;
            juce::StringArray files;
        };

        std::vector<FormatWork> work;
        int totalFiles = 0;

        for (auto* format : formatManager.getFormats())
        {
            if (format == nullptr)
                continue;

            FormatWork item;
            item.format = format;
            const auto searchPath = format->getDefaultLocationsToSearch();
            for (int i = 0; i < searchPath.getNumPaths(); ++i)
            {
                const auto directory = searchPath[i];
                if (! directory.isDirectory())
                    continue;

                const auto found = format->searchPathsForPlugins (juce::FileSearchPath (directory.getFullPathName()),
                                                                  true, false);
                for (const auto& entry : found)
                    if (! item.files.contains (entry))
                        item.files.add (entry);
            }

            totalFiles += item.files.size();
            work.push_back (std::move (item));
        }

        scanProgressTotal.store (totalFiles);

        juce::StringArray failures;
        for (auto& item : work)
        {
            if (scanCancel.load())
                break;

            for (const auto& file : item.files)
            {
                if (scanCancel.load())
                    break;

                {
                    const std::lock_guard<std::mutex> lock (scanProgressMutex);
                    scanCurrentName = item.format->getNameOfPluginFromIdentifier (file);
                    if (scanCurrentName.isEmpty())
                        scanCurrentName = juce::File (file).getFileName();
                }

                if (crashBlacklist.contains (file))
                {
                    failures.add (file);
                }
                else
                {
                    if (pedalFile != juce::File())
                        pedalFile.replaceWithText (file);

                    juce::OwnedArray<juce::PluginDescription> typesFound;
                    localList.scanAndAddFile (file, true, typesFound, *item.format);

                    if (typesFound.isEmpty() && ! localList.getBlacklistedFiles().contains (file))
                        failures.add (file);

                    if (pedalFile != juce::File())
                        pedalFile.deleteFile();
                }

                scanProgressDone.fetch_add (1);
            }
        }

        {
            const std::lock_guard<std::mutex> lock (scanProgressMutex);
            scanCurrentName.clear();
        }

        const auto localTypes = localList.getTypes();
        std::lock_guard<std::mutex> lock (scanResultMutex);
        pendingScanTypes.clear();
        pendingScanTypes.reserve (static_cast<std::size_t> (localTypes.size()));
        for (const auto& type : localTypes)
            pendingScanTypes.push_back (type);
        pendingScanFailures = failures;
        scanCompleted.store (true);
    });
}

void AudioEngine::pollPluginScanResults()
{
    if (! scanCompleted.exchange (false))
        return;

    if (scanThread.joinable())
        scanThread.join();

    std::vector<juce::PluginDescription> found;
    juce::StringArray failures;
    {
        std::lock_guard<std::mutex> lock (scanResultMutex);
        found.swap (pendingScanTypes);
        failures = pendingScanFailures;
        pendingScanFailures.clear();
    }

    // Remove entries whose files are no longer found, then merge the fresh scan.
    const auto previousTypes = knownPlugins.getTypes();
    for (const auto& oldType : previousTypes)
    {
        bool stillPresent = false;
        for (const auto& newType : found)
        {
            if (oldType.isDuplicateOf (newType))
            {
                stillPresent = true;
                break;
            }
        }

        if (! stillPresent)
            knownPlugins.removeType (oldType);
    }

    for (const auto& type : found)
        knownPlugins.addType (type);

    scanInProgress.store (false);
    knownPlugins.sort (juce::KnownPluginList::sortAlphabetically, true);
    savePluginListToSettings();

    pluginLibraryRevision.fetch_add (1);
    sendChangeMessage();
}

void AudioEngine::scanPluginsBlocking()
{
    startPluginScan();
    while (scanInProgress.load())
    {
        pollPluginScanResults();
        if (scanInProgress.load())
            juce::Thread::sleep (15);
    }
    pollPluginScanResults();
}

} // namespace studio144
