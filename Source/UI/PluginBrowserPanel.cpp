#include "PluginBrowserPanel.h"
#include "Theme.h"
#include "StudioLookAndFeel.h"

namespace studio144
{
using namespace theme;

//==============================================================================
/** Custom drawn list of the 24 fixed insert locations, grouped by console section. */
class SlotBayComponent final : public juce::Component
{
public:
    explicit SlotBayComponent (AudioEngine& engineToUse) : engine (engineToUse) {}

    std::function<void (int)> onSelectSlot;

    void setSelectedSlot (int slotId, bool notify = false)
    {
        if (selectedSlot == slotId && ! notify)
            return;
        selectedSlot = slotId;
        scrollToSelection();
        repaint();
        if (notify && onSelectSlot)
            onSelectSlot (selectedSlot);
    }

    int getSelectedSlot() const noexcept { return selectedSlot; }

    void refresh()
    {
        for (int i = 0; i < kTotalSlots; ++i)
            infos[static_cast<std::size_t> (i)] = engine.getSlotInfo (i);
        repaint();
    }

    struct Row
    {
        int slotId = -1;
        juce::String section;   // group header, drawn before this row when non-empty
        juce::String label;
    };

    static std::vector<Row> buildRows()
    {
        std::vector<Row> rows;
        rows.push_back ({ -1, "TRACK 1 INSERTS", {} });
        for (int s = 0; s < kInsertSlots; ++s) rows.push_back ({ trackSlotId (0, s), {}, "INS " + juce::String (s + 1) });
        rows.push_back ({ -1, "TRACK 2 INSERTS", {} });
        for (int s = 0; s < kInsertSlots; ++s) rows.push_back ({ trackSlotId (1, s), {}, "INS " + juce::String (s + 1) });
        rows.push_back ({ -1, "TRACK 3 INSERTS", {} });
        for (int s = 0; s < kInsertSlots; ++s) rows.push_back ({ trackSlotId (2, s), {}, "INS " + juce::String (s + 1) });
        rows.push_back ({ -1, "TRACK 4 INSERTS", {} });
        for (int s = 0; s < kInsertSlots; ++s) rows.push_back ({ trackSlotId (3, s), {}, "INS " + juce::String (s + 1) });
        rows.push_back ({ -1, "SEND / RETURN BUS", {} });
        for (int s = 0; s < kInsertSlots; ++s) rows.push_back ({ sendReturnSlotId (s), {}, "SEND " + juce::String (s + 1) });
        rows.push_back ({ -1, "MASTER SECTION", {} });
        for (int s = 0; s < kInsertSlots; ++s) rows.push_back ({ masterSlotId (s), {}, "MASTER " + juce::String (s + 1) });
        return rows;
    }

    static constexpr float kRowHeight = 21.0f;
    static constexpr float kHeaderHeight = 20.0f;

    float totalContentHeight() const
    {
        float h = 4.0f;
        for (const auto& r : buildRows())
            h += r.slotId < 0 ? kHeaderHeight : kRowHeight;
        return h + 4.0f;
    }

    void paint (juce::Graphics& g) override
    {
        const auto bounds = getLocalBounds().toFloat();
        drawRecessedWell (g, bounds, 4.0f);

        g.saveState();
        g.reduceClipRegion (juce::Rectangle<int> (0, 0, getWidth(), getHeight()));

        float y = 4.0f - scrollOffset;
        const auto rows = buildRows();
        for (const auto& row : rows)
        {
            if (row.slotId < 0)
            {
                const juce::Rectangle<float> header (6.0f, y + 2.0f, bounds.getWidth() - 12.0f, kHeaderHeight - 4.0f);
                g.setColour (juce::Colour (0xff2a2723));
                g.fillRoundedRectangle (header, 2.5f);
                g.setColour (amber.withAlpha (0.55f));
                g.fillRoundedRectangle (header.getX(), header.getY(), 2.5f, header.getHeight(), 1.0f);
                g.setFont (theme::font (10.0f, 2, 0.14f));
                g.setColour (amber.withAlpha (0.9f));
                g.drawText (row.section, header.withTrimmedLeft (8.0f), juce::Justification::centredLeft, false);
                y += kHeaderHeight;
                continue;
            }

            const juce::Rectangle<float> r (6.0f, y + 1.0f, bounds.getWidth() - 12.0f, kRowHeight - 2.0f);
            const bool selected = row.slotId == selectedSlot;
            const bool hover = row.slotId == hoverRow;
            const auto info = infos[static_cast<std::size_t> (row.slotId)];

            if (selected)
            {
                g.setColour (amber.withAlpha (0.20f));
                g.fillRoundedRectangle (r, 3.0f);
                g.setColour (amber.withAlpha (0.85f));
                g.drawRoundedRectangle (r, 3.0f, 1.0f);
            }
            else if (hover)
            {
                g.setColour (juce::Colours::white.withAlpha (0.055f));
                g.fillRoundedRectangle (r, 3.0f);
            }

            // Section accent stripe.
            const int base = row.slotId >= kMasterBase ? 3 : (row.slotId >= kSendReturnBase ? 4 : row.slotId / kInsertSlots);
            const auto accent = base < 4 ? theme::trackColour (base) : amber;
            g.setColour (accent.withAlpha (info.loaded ? 0.95f : 0.4f));
            g.fillRoundedRectangle (r.getX() + 2.0f, r.getY() + 3.0f, 3.0f, r.getHeight() - 6.0f, 1.5f);

            g.setFont (theme::font (9.5f, 2, 0.08f));
            g.setColour (selected ? creamBright : creamDim.withAlpha (0.85f));
            g.drawText (row.label, juce::Rectangle<float> (r.getX() + 9.0f, r.getY(), 44.0f, r.getHeight()),
                        juce::Justification::centredLeft, false);

            // Status LED.
            const float ledSize = 6.0f;
            const juce::Rectangle<float> led (r.getX() + 55.0f, r.getCentreY() - ledSize * 0.5f, ledSize, ledSize);
            if (! info.hasPlugin)
                drawLed (g, led, juce::Colour (0xff7c7568), false, 0.0f);
            else if (! info.loaded)
                drawLed (g, led, recordRed, true, 0.9f);
            else if (info.bypassed)
                drawLed (g, led, amber, true, 0.9f);
            else
                drawLed (g, led, accent, true, 0.85f);

            if (info.hasPlugin)
            {
                auto name = info.name.isNotEmpty() ? info.name : juce::String ("Plug-in");
                g.setFont (theme::font (11.0f, 1, 0.02f));
                g.setColour (! info.loaded ? creamDim.withAlpha (0.75f) : (info.bypassed ? amber : cream));
                g.drawText (name, juce::Rectangle<float> (led.getRight() + 5.0f, r.getY(), r.getRight() - led.getRight() - 36.0f, r.getHeight()),
                            juce::Justification::centredLeft, true);

                g.setFont (theme::font (8.0f, 2, 0.08f));
                g.setColour (! info.loaded ? recordRed.withAlpha (0.9f) : (info.bypassed ? amber.withAlpha (0.85f) : creamFaint));
                const auto tag = ! info.loaded ? juce::String ("OFFLINE") : (info.bypassed ? juce::String ("BYP") : info.formatName);
                g.drawText (tag, juce::Rectangle<float> (r.getRight() - 44.0f, r.getY(), 40.0f, r.getHeight()),
                            juce::Justification::centredRight, false);
            }
            else
            {
                g.setFont (theme::font (10.5f, 1, 0.06f));
                g.setColour (creamFaint.withAlpha (0.62f));
                g.drawText (juce::String ("- empty -"), juce::Rectangle<float> (led.getRight() + 5.0f, r.getY(), r.getRight() - led.getRight() - 10.0f, r.getHeight()),
                            juce::Justification::centredLeft, false);
            }

            y += kRowHeight;
        }
        g.restoreState();
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        const int row = rowAt (e.position.y);
        if (row != hoverRow)
        {
            hoverRow = row;
            repaint();
        }
    }

    void mouseExit (const juce::MouseEvent&) override
    {
        if (hoverRow != -1)
        {
            hoverRow = -1;
            repaint();
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        const int row = rowAt (e.position.y);
        if (row >= 0)
            setSelectedSlot (row, true);
    }

    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& wheel) override
    {
        const float maxScroll = juce::jmax (0.0f, totalContentHeight() - static_cast<float> (getHeight()));
        const float next = juce::jlimit (0.0f, maxScroll, scrollOffset - wheel.deltaY * 60.0f);
        if (std::abs (next - scrollOffset) > 0.01f)
        {
            scrollOffset = next;
            repaint();
        }
    }

    void resized() override
    {
        scrollToSelection();
    }

private:
    int rowAt (float y) const
    {
        float cursor = 4.0f - scrollOffset;
        for (const auto& row : buildRows())
        {
            const float h = row.slotId < 0 ? kHeaderHeight : kRowHeight;
            if (y >= cursor && y < cursor + h)
                return row.slotId;
            cursor += h;
        }
        return -1;
    }

    void scrollToSelection()
    {
        const float visibleH = static_cast<float> (getHeight());
        if (visibleH <= 0.0f)
            return;

        float y = 4.0f;
        for (const auto& row : buildRows())
        {
            const float h = row.slotId < 0 ? kHeaderHeight : kRowHeight;
            if (row.slotId == selectedSlot)
            {
                const float maxScroll = juce::jmax (0.0f, totalContentHeight() - visibleH);
                if (y < scrollOffset + 4.0f)
                    scrollOffset = juce::jmax (0.0f, y - 4.0f);
                else if (y + h > scrollOffset + visibleH - 4.0f)
                    scrollOffset = juce::jmin (maxScroll, y + h - visibleH + 4.0f);
                scrollOffset = juce::jlimit (0.0f, maxScroll, scrollOffset);
                break;
            }
            y += h;
        }
    }

    AudioEngine& engine;
    std::array<SlotInfo, kTotalSlots> infos;
    int selectedSlot = 0;
    int hoverRow = -1;
    float scrollOffset = 0.0f;
};

//==============================================================================
PluginBrowserPanel::PluginBrowserPanel (AudioEngine& engineToUse) : engine (engineToUse)
{
    slotBay = std::make_unique<SlotBayComponent> (engine);
    slotBay->onSelectSlot = [this] (int slotId)
    {
        targetSlot = slotId;
        refreshSlotPanel();
    };
    addAndMakeVisible (*slotBay);

    searchBox.setTextToShowWhenEmpty ("SEARCH PLUG-INS...", creamFaint);
    searchBox.setFont (theme::font (14.0f, 1));
    searchBox.setMultiLine (false);
    searchBox.setReturnKeyStartsNewLine (false);
    searchBox.onTextChange = [this] { refreshLibrary(); };
    searchBox.onEscapeKey = [this] { onCloseRequested(); };
    addAndMakeVisible (searchBox);

    pluginList.setRowHeight (30);
    pluginList.setMultipleSelectionEnabled (false);
    pluginList.setOutlineThickness (1);
    pluginList.setColour (juce::ListBox::backgroundColourId, juce::Colour (0xff121110));
    pluginList.setColour (juce::ListBox::outlineColourId, juce::Colour (0xff3c3832));
    addAndMakeVisible (pluginList);

    auto configureButton = [this] (juce::TextButton& b, juce::Colour accent)
    {
        b.setColour (juce::TextButton::buttonColourId, accent.withMultipliedBrightness (0.55f));
        b.setColour (juce::TextButton::buttonOnColourId, accent);
        b.setColour (juce::TextButton::textColourOffId, creamBright);
        b.onClick = [this] { onCloseRequested(); };
        addAndMakeVisible (b);
    };

    configureButton (closeButton, juce::Colour (0xff5c564d));
    closeButton.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff3f3b35));

    for (auto* b : { &loadButton, &editorButton, &bypassButton, &removeButton, &rescanButton })
    {
        b->setColour (juce::TextButton::buttonColourId, juce::Colour (0xff3c3832));
        b->setColour (juce::TextButton::textColourOffId, creamBright);
        addAndMakeVisible (*b);
    }

    loadButton.onClick = [this] { loadSelectedIntoSlot(); };
    editorButton.onClick = [this] { openEditorOnTargetSlot(); };
    bypassButton.onClick = [this] { toggleBypassOnTargetSlot(); };
    removeButton.onClick = [this] { removeFromTargetSlot(); };
    rescanButton.onClick = [this]
    {
        engine.startPluginScan();
        setStatus ("Scanning standard plug-in folders in the background...", false);
        rescanButton.setEnabled (false);
        lastScanRunning = true;
    };

    slotBay->setSelectedSlot (targetSlot);
    refresh();
    startTimerHz (5);
}

PluginBrowserPanel::~PluginBrowserPanel()
{
    stopTimer();
}

void PluginBrowserPanel::setTargetSlot (int slotId)
{
    targetSlot = juce::jlimit (0, kTotalSlots - 1, slotId);
    slotBay->setSelectedSlot (targetSlot);
    refreshSlotPanel();
}

void PluginBrowserPanel::refresh()
{
    slotBay->refresh();
    refreshSlotPanel();

    const bool scanning = engine.isPluginScanRunning();
    if (scanning != lastScanRunning)
    {
        lastScanRunning = scanning;
        rescanButton.setEnabled (! scanning);
        if (! scanning)
        {
            refreshLibrary();
            if (statusText.startsWithIgnoreCase ("Scanning"))
                setStatus ("Library scan complete. " + juce::String (allPlugins.size()) + " plug-in(s) available.", false);
        }
    }

    // Rebuild the library whenever its revision changes (including removals
    // after a rescan, where the plug-in count may stay the same).
    if (libraryRevision != engine.getPluginLibraryRevision())
        refreshLibrary();
}

void PluginBrowserPanel::refreshLibrary()
{
    allPlugins = engine.getAvailablePlugins();
    libraryRevision = engine.getPluginLibraryRevision();

    const auto query = searchBox.getText().trim().toLowerCase();
    const int previousSelection = pluginList.getSelectedRow();

    filteredPlugins.clearQuick();
    filteredSourceIndices.clearQuick();
    for (int i = 0; i < allPlugins.size(); ++i)
    {
        const auto& d = allPlugins.getReference (i);
        const auto haystack = (d.name + " " + d.manufacturerName + " " + d.pluginFormatName + " " + d.category).toLowerCase();
        if (query.isEmpty() || haystack.contains (query))
        {
            filteredPlugins.add (d);
            filteredSourceIndices.add (i);
        }
    }

    pluginList.updateContent();
    if (filteredPlugins.size() > 0)
    {
        const int row = juce::jlimit (0, filteredPlugins.size() - 1, previousSelection < 0 ? 0 : previousSelection);
        pluginList.selectRow (row, true, true);
    }
    pluginList.repaint();
}

void PluginBrowserPanel::refreshSlotPanel()
{
    const auto info = engine.getSlotInfo (targetSlot);

    if (! info.hasPlugin)
    {
        editorButton.setEnabled (false);
        bypassButton.setEnabled (false);
        removeButton.setEnabled (false);
        if (statusText.isEmpty() || ! statusIsError)
            setStatus ("Select an empty or loaded insert to see its details. Double-click a plug-in to load it.", false);
    }
    else
    {
        editorButton.setEnabled (info.loaded);
        bypassButton.setEnabled (info.hasPlugin);
        bypassButton.setButtonText (info.bypassed ? "ENABLE" : "BYPASS");
        removeButton.setEnabled (true);
    }

    if (info.hasPlugin && ! info.loaded)
        setStatus (info.error.isNotEmpty() ? info.error
                                           : juce::String ("Offline: the plug-in file for this slot was not found on this machine."),
                   true);
    else if (info.hasPlugin)
        setStatus (info.name + "  [" + info.formatName + (info.bypassed ? ", bypassed" : "") + "]", false);

    loadButton.setEnabled (pluginList.getSelectedRow() >= 0 && filteredPlugins.size() > 0);
    repaint();
}

void PluginBrowserPanel::setStatus (const juce::String& text, bool isError)
{
    if (text == statusText && isError == statusIsError)
        return;
    statusText = text;
    statusIsError = isError;
    repaint();
}

void PluginBrowserPanel::loadSelectedIntoSlot()
{
    const int row = pluginList.getSelectedRow();
    if (row < 0 || row >= filteredPlugins.size())
    {
        setStatus ("Choose a plug-in from the library first.", true);
        return;
    }

    const auto desc = filteredPlugins.getReference (row);
    juce::String error;
    if (engine.loadPluginAt (targetSlot, desc, error))
    {
        setStatus ("Loaded " + desc.name + " into " + "slot " + juce::String (targetSlot + 1) + ".", false);
        refresh();
        if (onSlotStateChanged)
            onSlotStateChanged();
    }
    else
    {
        setStatus ("Could not load " + desc.name + ": " + (error.isNotEmpty() ? error : juce::String ("unknown error")), true);
    }
}

void PluginBrowserPanel::removeFromTargetSlot()
{
    engine.removePluginAt (targetSlot);
    refresh();
    if (onSlotStateChanged)
        onSlotStateChanged();
}

void PluginBrowserPanel::toggleBypassOnTargetSlot()
{
    engine.toggleBypass (targetSlot);
    refresh();
    if (onSlotStateChanged)
        onSlotStateChanged();
}

void PluginBrowserPanel::openEditorOnTargetSlot()
{
    if (onEditorRequested)
        onEditorRequested (targetSlot);
}

void PluginBrowserPanel::timerCallback()
{
    const bool scanning = engine.isPluginScanRunning();
    if (scanning != lastScanRunning)
    {
        lastScanRunning = scanning;
        rescanButton.setEnabled (! scanning);
        if (scanning)
        {
            setStatus ("Scanning standard plug-in folders in the background...", false);
        }
        else
        {
            refresh();
            refreshLibrary();
            setStatus ("Library scan complete. " + juce::String (allPlugins.size()) + " plug-in(s) available.", false);
        }
    }
    else if (scanning)
    {
        const int done = engine.getPluginScanCompletedCount();
        const int total = engine.getPluginScanTotalCount();
        const auto current = engine.getPluginScanCurrentName();
        const int dots = static_cast<int> ((juce::Time::getMillisecondCounter() / 400) % 4);
        const auto ellipsis = juce::String::repeatedString (".", dots);
        const auto text = total > 0
                              ? "Scanning plug-ins  " + juce::String (done) + " / " + juce::String (total)
                                    + (current.isNotEmpty() ? "  -  " + current : juce::String()) + ellipsis
                              : juce::String ("Scanning standard plug-in folders in the background") + ellipsis;
        setStatus (text, false);
    }
}

void PluginBrowserPanel::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff201e1b));

    // Column captions.
    g.setFont (theme::font (13.0f, 2, 0.16f));
    g.setColour (amber);
    g.drawText (juce::String::fromUTF8("INSERT PATCHBAY  \xC2\xB7  24 LOCATIONS"), 18, 12, 320, 20, juce::Justification::centredLeft, false);
    g.drawText ("PLUG-IN LIBRARY", 356, 12, 300, 20, juce::Justification::centredLeft, false);

    const int rightX = 356;
    const int rightW = getWidth() - rightX - 18;

    // Target slot info card (below the library list).
    const auto info = engine.getSlotInfo (targetSlot);
    const int cardY = getHeight() - 150;
    const juce::Rectangle<float> card (static_cast<float> (rightX), static_cast<float> (cardY),
                                       static_cast<float> (rightW), 104.0f);
    drawBrushedPanel (g, card, 5.0f, true);

    juce::String locationName;
    if (targetSlot < kSendReturnBase)
        locationName = "TRACK " + juce::String (targetSlot / kInsertSlots + 1) + juce::String::fromUTF8("  \xC2\xB7  INSERT ") + juce::String (targetSlot % kInsertSlots + 1);
    else if (targetSlot < kMasterBase)
        locationName = juce::String::fromUTF8("SEND / RETURN BUS  \xC2\xB7  INSERT ") + juce::String (targetSlot - kSendReturnBase + 1);
    else
        locationName = juce::String::fromUTF8("MASTER SECTION  \xC2\xB7  INSERT ") + juce::String (targetSlot - kMasterBase + 1);

    g.setFont (theme::font (11.0f, 2, 0.14f));
    g.setColour (amber.withAlpha (0.85f));
    g.drawText (juce::String::fromUTF8("TARGET  \xC2\xB7  ") + locationName, card.reduced (10.0f, 6.0f).withHeight (16.0f),
                juce::Justification::centredLeft, false);

    if (! info.hasPlugin)
    {
        g.setFont (theme::font (17.0f, 1, 0.02f));
        g.setColour (creamDim);
        g.drawText ("This insert is empty. Pick a plug-in on the right and press LOAD.",
                    card.reduced (10.0f, 6.0f).withTrimmedTop (20.0f).withHeight (24.0f),
                    juce::Justification::centredLeft, true);
    }
    else
    {
        g.setFont (theme::font (19.0f, 2, 0.02f));
        g.setColour (! info.loaded ? creamDim : (info.bypassed ? amber : creamBright));
        g.drawText (info.name, card.reduced (10.0f, 6.0f).withTrimmedTop (20.0f).withHeight (26.0f),
                    juce::Justification::centredLeft, true);

        g.setFont (theme::font (12.0f, 1, 0.05f));
        g.setColour (creamDim);
        const auto kind = info.isInstrument ? "Instrument" : "Audio effect";
        g.drawText (info.formatName + juce::String::fromUTF8("  \xC2\xB7  ") + kind + juce::String::fromUTF8("  \xC2\xB7  ") + (info.loaded ? (info.bypassed ? "Bypassed" : "Active") : "Offline"),
                    card.reduced (10.0f, 6.0f).withTrimmedTop (46.0f).withHeight (18.0f),
                    juce::Justification::centredLeft, false);

        if (! info.loaded && info.error.isNotEmpty())
        {
            g.setFont (theme::font (11.5f, 1, 0.01f));
            g.setColour (recordRed.brighter (0.2f));
            g.drawFittedText (info.error, card.reduced (10.0f, 6.0f).withTrimmedTop (66.0f).withHeight (32.0f).toNearestInt(),
                              juce::Justification::topLeft, 2);
        }
        else if (info.loaded)
        {
            g.setFont (theme::font (11.5f, 1, 0.01f));
            g.setColour (creamDim.withAlpha (0.8f));
            g.drawText ("Double-click the slot row in the patchbay to open the plug-in editor, or right-click any insert on the console.",
                        card.reduced (10.0f, 6.0f).withTrimmedTop (68.0f).withHeight (30.0f),
                        juce::Justification::topLeft, true);
        }
    }

    // Status line at the bottom.
    g.setFont (theme::font (12.0f, 1, 0.02f));
    g.setColour (statusIsError ? recordRed.brighter (0.25f) : creamDim);
    g.drawFittedText (statusText, 18, getHeight() - 34, getWidth() - 36, 22, juce::Justification::centredLeft, 1);
}

void PluginBrowserPanel::resized()
{
    const int margin = 18;
    const int top = 38;
    const int bottomButtons = getHeight() - 52;

    slotBay->setBounds (margin, top, 318, bottomButtons - top - 10);
    closeButton.setBounds (getWidth() - margin - 110, bottomButtons + 12, 110, 30);

    const int rightX = 356;
    const int rightW = getWidth() - rightX - margin;

    searchBox.setBounds (rightX, top, rightW - 138, 28);
    rescanButton.setBounds (rightX + rightW - 130, top - 1, 130, 30);

    const int cardY = getHeight() - 150;
    const int buttonRowY = cardY - 40;
    pluginList.setBounds (rightX, top + 36, rightW, buttonRowY - 8 - (top + 36));

    const int bw = (rightW - 3 * 6) / 4;
    loadButton.setBounds (rightX, buttonRowY, bw + 26, 30);
    editorButton.setBounds (rightX + bw + 26 + 6, buttonRowY, bw - 8, 30);
    bypassButton.setBounds (rightX + 2 * (bw + 6) + 18, buttonRowY, bw - 8, 30);
    removeButton.setBounds (rightX + rightW - bw + 8, buttonRowY, bw - 8, 30);
}

//==============================================================================
int PluginBrowserPanel::getNumRows()
{
    return filteredPlugins.size();
}

void PluginBrowserPanel::paintListBoxItem (int row, juce::Graphics& g, int width, int height, bool rowIsSelected)
{
    if (! juce::isPositiveAndBelow (row, filteredPlugins.size()))
        return;

    const auto& d = filteredPlugins.getReference (row);
    const juce::Rectangle<float> area (0.0f, 0.0f, static_cast<float> (width), static_cast<float> (height));

    if (rowIsSelected)
    {
        g.setColour (amber.withAlpha (0.20f));
        g.fillRect (area);
        g.setColour (amber.withAlpha (0.8f));
        g.fillRect (area.withWidth (3.0f));
    }
    else if (row % 2 == 1)
    {
        g.setColour (juce::Colours::white.withAlpha (0.022f));
        g.fillRect (area);
    }

    // Format badge on the right.
    const juce::String fmt = d.pluginFormatName.isNotEmpty() ? d.pluginFormatName : juce::String ("PLUG");
    const auto badge = juce::Rectangle<float> (static_cast<float> (width) - 56.0f, 6.0f, 44.0f, static_cast<float> (height) - 12.0f);
    g.setColour (juce::Colour (0xff2e2a25));
    g.fillRoundedRectangle (badge, 3.0f);
    g.setColour ((d.isInstrument ? blue : green).withAlpha (0.7f));
    g.drawRoundedRectangle (badge, 3.0f, 1.0f);
    g.setFont (theme::font (10.0f, 2, 0.06f));
    g.setColour (cream);
    g.drawText (fmt, badge, juce::Justification::centred, false);

    // Name.
    const auto name = d.name.isNotEmpty() ? d.name : d.descriptiveName;
    g.setFont (theme::font (14.0f, 2, 0.02f));
    g.setColour (rowIsSelected ? creamBright : cream);
    g.drawText (name, area.withTrimmedLeft (10.0f).withTrimmedRight (94.0f).withTrimmedTop (2.0f).withHeight (static_cast<float> (height) * 0.6f),
                juce::Justification::centredLeft, true);

    // Manufacturer / category line.
    auto sub = d.manufacturerName;
    if (d.isInstrument)
        sub = sub.isNotEmpty() ? sub + juce::String::fromUTF8("  \xC2\xB7  INSTRUMENT") : juce::String ("INSTRUMENT");
    else if (sub.isNotEmpty())
        sub += juce::String::fromUTF8("  \xC2\xB7  AUDIO EFFECT");
    g.setFont (theme::font (10.5f, 1, 0.05f));
    g.setColour (creamDim.withAlpha (0.8f));
    g.drawText (sub, area.withTrimmedLeft (10.0f).withTrimmedRight (94.0f).withTrimmedTop (static_cast<float> (height) * 0.52f),
                juce::Justification::centredLeft, true);
}

void PluginBrowserPanel::listBoxItemDoubleClicked (int row, const juce::MouseEvent&)
{
    if (juce::isPositiveAndBelow (row, filteredPlugins.size()))
    {
        pluginList.selectRow (row);
        loadSelectedIntoSlot();
    }
}

juce::String PluginBrowserPanel::getTooltipForRow (int row)
{
    if (! juce::isPositiveAndBelow (row, filteredPlugins.size()))
        return {};
    const auto& d = filteredPlugins.getReference (row);
    juce::String tip = (d.name.isNotEmpty() ? d.name : d.descriptiveName) + "  [" + d.pluginFormatName + "]";
    if (d.manufacturerName.isNotEmpty())
        tip += "\n" + d.manufacturerName;
    if (d.fileOrIdentifier.isNotEmpty())
        tip += "\n" + d.fileOrIdentifier;
    return tip;
}
} // namespace studio144
