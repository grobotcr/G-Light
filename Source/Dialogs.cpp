#include "Dialogs.h"
#include <BinaryData.h>

namespace gl
{
using namespace juce;

Theme::Theme()
{
    regular = Typeface::createSystemTypefaceFor (BinaryData::SpaceGroteskRegular_ttf, BinaryData::SpaceGroteskRegular_ttfSize);
    medium = Typeface::createSystemTypefaceFor (BinaryData::SpaceGroteskMedium_ttf, BinaryData::SpaceGroteskMedium_ttfSize);
    bold = Typeface::createSystemTypefaceFor (BinaryData::SpaceGroteskBold_ttf, BinaryData::SpaceGroteskBold_ttfSize);
    mono = Typeface::createSystemTypefaceFor (BinaryData::JetBrainsMonoMedium_ttf, BinaryData::JetBrainsMonoMedium_ttfSize);
    setColourScheme ({ ui::bg, ui::panel, ui::bar, ui::edge, ui::text, ui::button, ui::text, ui::lime.withAlpha (0.35f), ui::text });
    setColour (TextButton::buttonColourId, ui::button);
    setColour (TextButton::buttonOnColourId, Colour (0xff3a4030));
    setColour (TextButton::textColourOffId, ui::text);
    setColour (TextButton::textColourOnId, ui::lime);
    setColour (ComboBox::backgroundColourId, ui::button);
    setColour (ComboBox::outlineColourId, ui::edge);
    setColour (TextEditor::backgroundColourId, Colour (0xff24262b));
    setColour (TextEditor::outlineColourId, ui::edge);
    setColour (TextEditor::focusedOutlineColourId, ui::lime);
    setColour (Label::textColourId, ui::text);
    setColour (Slider::thumbColourId, ui::lime);
    setColour (Slider::trackColourId, ui::lime.withAlpha (0.8f));
    setColour (Slider::backgroundColourId, Colour (0xff2c2f35));
    setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
    setColour (ListBox::backgroundColourId, ui::panel);
    setColour (AlertWindow::backgroundColourId, ui::bar);
    setColour (AlertWindow::textColourId, ui::text);
    setColour (AlertWindow::outlineColourId, ui::edge);
    setColour (ToggleButton::tickColourId, ui::lime);
    setColour (ToggleButton::textColourId, ui::text);
    setColour (PopupMenu::backgroundColourId, ui::bar);
    setColour (PopupMenu::highlightedBackgroundColourId, ui::lime.withAlpha (0.25f));
    setColour (ScrollBar::thumbColourId, Colour (0xff3b3e45));
}

Typeface::Ptr Theme::getTypefaceForFont (const Font& f)
{
    if (f.getTypefaceName() == Font::getDefaultMonospacedFontName()) return mono ? mono : LookAndFeel_V4::getTypefaceForFont (f);
    if (f.getTypefaceName() == Font::getDefaultSansSerifFontName())
    {
        if (f.isBold() && bold) return bold;
        if (medium) return medium;
    }
    return LookAndFeel_V4::getTypefaceForFont (f);
}

LogoView::LogoView()
{
    mark = ImageCache::getFromMemory (BinaryData::logomark_png, BinaryData::logomark_pngSize);
    setInterceptsMouseClicks (false, false);
}

void LogoView::paint (Graphics& g)
{
    auto r = getLocalBounds();
    int s = jmin (r.getHeight(), 34);
    g.drawImage (mark, r.removeFromLeft (s).withSizeKeepingCentre (s, s).toFloat());
    r.removeFromLeft (10);
    g.setColour (ui::text);
    g.setFont (ui::font (19, true).withExtraKerningFactor (0.08f));
    auto word = r.removeFromLeft (getWidth() > 190 ? 92 : r.getWidth());
    g.drawText ("G-LIGHT", word, Justification::centredLeft, false);
    if (getWidth() > 190)
    {
        g.setColour (ui::lime);
        g.setFont (ui::font (10, true).withExtraKerningFactor (0.25f));
        g.drawText ("STUDIO", r.withTrimmedTop (3), Justification::centredLeft, false);
    }
}

void Theme::drawButtonBackground (Graphics& g, Button& b, const Colour& base, bool over, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    auto c = b.getToggleState() ? findColour (TextButton::buttonOnColourId) : base;
    if (over) c = c.brighter (0.12f);
    if (down) c = c.brighter (0.25f);
    g.setColour (c);
    g.fillRoundedRectangle (r, 6.0f);
    g.setColour (b.getToggleState() ? ui::lime.withAlpha (0.8f) : (over ? Colour (0xffa1ada8) : ui::edge));
    g.drawRoundedRectangle (r, 6.0f, 1.0f);
}

Font Theme::getTextButtonFont (TextButton&, int h) { return ui::font (jmin (14.0f, h * 0.48f)); }

void Theme::drawLinearSlider (Graphics& g, int x, int y, int w, int h, float pos, float, float,
                              Slider::SliderStyle style, Slider& s)
{
    if (style == Slider::LinearVertical)
    {
        // Fader de consola: riel, nivel y tapa
        auto cx = (float) x + w * 0.5f;
        Rectangle<float> track (cx - 3, (float) y, 6, (float) h);
        g.setColour (findColour (Slider::backgroundColourId));
        g.fillRoundedRectangle (track, 3);
        g.setColour (s.findColour (Slider::trackColourId));
        g.fillRoundedRectangle (track.withTop (pos), 3);
        Rectangle<float> cap (cx - 17, pos - 9, 34, 18);
        g.setColour (Colour (0xff3a3d44));
        g.fillRoundedRectangle (cap, 4);
        g.setColour (ui::text);
        g.fillRect (cap.reduced (5, 8));
        return;
    }
    if (style != Slider::LinearHorizontal) return LookAndFeel_V4::drawLinearSlider (g, x, y, w, h, pos, 0, 0, style, s);
    auto cy = (float) y + h * 0.5f;
    Rectangle<float> track ((float) x, cy - 3, (float) w, 6);
    g.setColour (findColour (Slider::backgroundColourId));
    g.fillRoundedRectangle (track, 3);
    g.setColour (s.findColour (Slider::trackColourId));
    g.fillRoundedRectangle (track.withRight (pos), 3);
    g.setColour (ui::text);
    g.fillEllipse (pos - 7, cy - 7, 14, 14);
}

void form (const String& title, const String& message, const std::vector<Field>& fields, const StringArray& buttons,
           std::function<void (int, const Values&)> onDone, std::shared_ptr<Component> extra, std::function<void (AlertWindow&)> setup)
{
    auto* w = new AlertWindow (title, message, MessageBoxIconType::NoIcon);
    for (auto& f : fields)
    {
        if (f.options.isEmpty()) w->addTextEditor (f.id, f.value, f.label);
        else
        {
            w->addComboBox (f.id, f.options, f.label);
            auto* c = w->getComboBoxComponent (f.id);
            c->setText (f.value.isNotEmpty() ? f.value : f.options[0], dontSendNotification);
        }
    }
    if (extra) w->addCustomComponent (extra.get());
    for (int i = 0; i < buttons.size(); ++i)
    {
        int result = i == buttons.size() - 1 ? 0 : i + 1;
        w->addButton (buttons[i], result, result == 1 ? KeyPress (KeyPress::returnKey) : result == 0 ? KeyPress (KeyPress::escapeKey) : KeyPress());
    }
    if (setup) setup (*w);
    w->enterModalState (true, ModalCallbackFunction::create ([w, fields, onDone, extra] (int r) {
        Values v;
        for (auto& f : fields)
            v[f.id] = f.options.isEmpty() ? w->getTextEditorContents (f.id).trim() : w->getComboBoxComponent (f.id)->getText();
        if (onDone) onDone (r, v);
    }), true);
}

void confirm (const String& title, const String& message, const String& yes, std::function<void()> onYes)
{
    AlertWindow::showAsync (MessageBoxOptions().withIconType (MessageBoxIconType::NoIcon).withTitle (title)
                                .withMessage (message).withButton (yes).withButton ("Cancelar"),
                            [onYes] (int r) { if (r == 1 && onYes) onYes(); });
}

void info (const String& title, const String& message)
{
    AlertWindow::showAsync (MessageBoxOptions().withIconType (MessageBoxIconType::NoIcon).withTitle (title)
                                .withMessage (message).withButton ("Aceptar"), nullptr);
}
}
