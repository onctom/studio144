#include "StudioLookAndFeel.h"
#include "Theme.h"

namespace studio144
{
using namespace theme;

StudioLookAndFeel::StudioLookAndFeel()
{
    setColour (juce::ResizableWindow::backgroundColourId, juce::Colour (0xff1c1a18));
    setColour (juce::DocumentWindow::textColourId, cream);
    setColour (juce::Label::textColourId, cream);
    setColour (juce::Label::backgroundColourId, juce::Colour (0x00000000));
    setColour (juce::TextButton::buttonColourId, panelRaised);
    setColour (juce::TextButton::buttonOnColourId, amber);
    setColour (juce::TextButton::textColourOffId, cream);
    setColour (juce::TextButton::textColourOnId, ink);

    setColour (juce::TextEditor::backgroundColourId, panelRecess);
    setColour (juce::TextEditor::textColourId, creamBright);
    setColour (juce::TextEditor::highlightColourId, amber.withAlpha (0.35f));
    setColour (juce::TextEditor::highlightedTextColourId, ink);
    setColour (juce::TextEditor::outlineColourId, juce::Colour (0xff4b463e));
    setColour (juce::TextEditor::focusedOutlineColourId, amber);

    setColour (juce::ComboBox::backgroundColourId, panelRecess);
    setColour (juce::ComboBox::textColourId, cream);
    setColour (juce::ComboBox::outlineColourId, juce::Colour (0xff4f4a41));
    setColour (juce::ComboBox::arrowColourId, amber);
    setColour (juce::ComboBox::buttonColourId, panelRaised);

    setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xff22201d));
    setColour (juce::PopupMenu::textColourId, cream);
    setColour (juce::PopupMenu::headerTextColourId, creamDim);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, amber.withAlpha (0.9f));
    setColour (juce::PopupMenu::highlightedTextColourId, ink);

    setColour (juce::ScrollBar::thumbColourId, juce::Colour (0xff6b6355));
    setColour (juce::ScrollBar::trackColourId, panelRecess);
    setColour (juce::ListBox::backgroundColourId, panelRecess);
    setColour (juce::ListBox::textColourId, cream);
    setColour (juce::ListBox::outlineColourId, juce::Colour (0xff4f4a41));

    setColour (juce::AlertWindow::backgroundColourId, juce::Colour (0xff262421));
    setColour (juce::AlertWindow::textColourId, cream);
    setColour (juce::AlertWindow::outlineColourId, amber.withAlpha (0.45f));

    setColour (juce::ToggleButton::textColourId, cream);
    setColour (juce::ToggleButton::tickColourId, amber);
    setColour (juce::ToggleButton::tickDisabledColourId, creamFaint);
    setColour (juce::TooltipWindow::backgroundColourId, juce::Colour (0xff2e2b26));
    setColour (juce::TooltipWindow::textColourId, cream);
    setColour (juce::TooltipWindow::outlineColourId, amber.withAlpha (0.4f));
    setColour (juce::CaretComponent::caretColourId, amber);
}

juce::Typeface::Ptr StudioLookAndFeel::getTypefaceForFont (const juce::Font& font)
{
    return theme::barlowTypeface (font.isBold() ? 2 : 1);
}

juce::Font StudioLookAndFeel::getTextButtonFont (juce::TextButton&, int buttonHeight)
{
    return theme::font (juce::jlimit (13.0f, 17.0f, static_cast<float> (buttonHeight) * 0.48f), 2, 0.08f);
}

juce::Font StudioLookAndFeel::getComboBoxFont (juce::ComboBox&)
{
    return theme::font (15.0f, 2, 0.05f);
}

juce::Font StudioLookAndFeel::getPopupMenuFont()
{
    return theme::font (15.5f, 1, 0.03f);
}

juce::Font StudioLookAndFeel::getAlertWindowMessageFont()   { return theme::font (16.0f, 0, 0.01f); }
juce::Font StudioLookAndFeel::getAlertWindowTitleFont()     { return theme::font (18.0f, 2, 0.06f); }
juce::Font StudioLookAndFeel::getAlertWindowFont()          { return theme::font (15.0f, 2, 0.06f); }

void StudioLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& button,
                                              const juce::Colour& backgroundColour,
                                              bool highlighted, bool down)
{
    auto bounds = button.getLocalBounds().toFloat().reduced (0.5f);
    const float radius = juce::jmin (5.0f, bounds.getHeight() * 0.3f);
    const bool isClose = button.getButtonText().isEmpty();

    if (isClose)
    {
        g.setColour (juce::Colour (0xff3a3732));
        g.fillRoundedRectangle (bounds, 3.0f);
        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.drawRoundedRectangle (bounds, 3.0f, 1.0f);
        return;
    }

    auto base = backgroundColour;
    if (base == juce::Colour())
        base = panelRaised;

    juce::ColourGradient grad (base.brighter (down ? 0.0f : (highlighted ? 0.22f : 0.12f)), 0.0f, bounds.getY(),
                               base.darker (down ? 0.2f : 0.35f), 0.0f, bounds.getBottom(), false);
    g.setGradientFill (grad);
    g.fillRoundedRectangle (bounds.translated (0.0f, down ? 1.0f : 0.0f), radius);

    g.setColour (juce::Colours::black.withAlpha (0.75f));
    g.drawRoundedRectangle (bounds.translated (0.0f, down ? 1.0f : 0.0f), radius, 1.0f);

    if (! down)
    {
        g.setColour (juce::Colours::white.withAlpha (0.16f));
        g.drawLine (bounds.getX() + radius, bounds.getY() + 1.2f, bounds.getRight() - radius, bounds.getY() + 1.2f, 0.9f);
    }
}

void StudioLookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& button, bool highlighted, bool down)
{
    const auto text = button.getButtonText();

    if (text.isEmpty())
    {
        // Draw a small "x" on title-bar close buttons.
        if (button.findParentComponentOfClass<juce::DocumentWindow>() != nullptr)
        {
            const auto b = button.getLocalBounds().toFloat();
            g.setColour (creamDim.withAlpha (highlighted ? 1.0f : 0.7f));
            g.drawLine (b.getCentreX() - 4.0f, b.getCentreY() - 4.0f, b.getCentreX() + 4.0f, b.getCentreY() + 4.0f, 1.5f);
            g.drawLine (b.getCentreX() + 4.0f, b.getCentreY() - 4.0f, b.getCentreX() - 4.0f, b.getCentreY() + 4.0f, 1.5f);
        }
        return;
    }

    const auto colour = button.findColour (button.getToggleState() ? juce::TextButton::textColourOnId
                                                                   : juce::TextButton::textColourOffId);
    g.setFont (getTextButtonFont (button, button.getHeight()));
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.drawFittedText (text, button.getLocalBounds().translated (0, 1), juce::Justification::centred, 1);
    g.setColour (colour.withAlpha (down ? 0.85f : 1.0f));
    g.drawFittedText (text, button.getLocalBounds().translated (0, down ? 1 : 0), juce::Justification::centred, 1);
}

void StudioLookAndFeel::drawComboBox (juce::Graphics& g, int width, int height, bool isButtonDown,
                                      int buttonX, int buttonY, int buttonW, int buttonH, juce::ComboBox& box)
{
    juce::ignoreUnused (isButtonDown, buttonX, buttonY, buttonW, buttonH);
    const juce::Rectangle<float> r (0.5f, 0.5f, static_cast<float> (width) - 1.0f, static_cast<float> (height) - 1.0f);
    const float radius = 3.5f;

    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.fillRoundedRectangle (r.translated (0.0f, 1.0f), radius);

    juce::ColourGradient grad (juce::Colour (0xff12110f), 0.0f, r.getY(),
                               juce::Colour (0xff23211e), 0.0f, r.getBottom(), false);
    g.setGradientFill (grad);
    g.fillRoundedRectangle (r, radius);

    g.setColour (box.hasKeyboardFocus (false) ? amber.withAlpha (0.8f) : juce::Colour (0xff575147));
    g.drawRoundedRectangle (r, radius, 1.0f);

    // Arrow chevron on the right.
    juce::Path arrow;
    const float ax = static_cast<float> (width) - 13.0f;
    const float ay = static_cast<float> (height) * 0.5f - 2.0f;
    arrow.startNewSubPath (ax - 4.5f, ay);
    arrow.lineTo (ax, ay + 4.8f);
    arrow.lineTo (ax + 4.5f, ay);
    g.setColour (amber.withAlpha (0.9f));
    g.strokePath (arrow, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // Separator before the arrow.
    g.setColour (juce::Colours::black.withAlpha (0.4f));
    g.drawVerticalLine (width - 26, 5.0f, static_cast<float> (height) - 5.0f);
}

void StudioLookAndFeel::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    label.setBounds (7, 0, box.getWidth() - 28, box.getHeight());
    label.setFont (getComboBoxFont (box));
    label.setColour (juce::Label::textColourId, cream);
    label.setJustificationType (juce::Justification::centredLeft);
}

void StudioLookAndFeel::drawDocumentWindowTitleBar (juce::DocumentWindow& window, juce::Graphics& g,
                                                    int w, int h, int titleSpaceX, int titleSpaceW,
                                                    const juce::Image* icon, bool drawTitleTextOnLeft)
{
    juce::ignoreUnused (icon, drawTitleTextOnLeft);
    juce::Rectangle<int> bar (0, 0, w, h);

    juce::ColourGradient grad (juce::Colour (0xff3a3631), 0.0f, 0.0f,
                               juce::Colour (0xff1d1b19), 0.0f, static_cast<float> (h), false);
    g.setGradientFill (grad);
    g.fillRect (bar);

    g.setColour (amber.withAlpha (0.55f));
    g.fillRect (0, h - 2, w, 2);
    g.setColour (juce::Colours::black.withAlpha (0.7f));
    g.fillRect (0, h - 1, w, 1);

    auto title = window.getName();
    juce::Rectangle<int> titleArea (titleSpaceX, 0, juce::jmax (10, titleSpaceW), h);
    g.setFont (theme::font (15.0f, 2, 0.08f));
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.drawText (title, titleArea.translated (0, 1), juce::Justification::centredLeft, true);
    g.setColour (cream);
    g.drawText (title, titleArea, juce::Justification::centredLeft, true);
}
} // namespace studio144
