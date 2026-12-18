// Tema visual y diálogos simples (todos asíncronos).
#pragma once
#include <juce_gui_extra/juce_gui_extra.h>
#include <map>

namespace gl
{
namespace ui
{
const juce::Colour bg { 0xff101114 }, panel { 0xff17191e }, bar { 0xff1f2126 }, line { 0xff32353c },
                   button { 0xff2b2d33 }, edge { 0xff44464e }, text { 0xffeaecef }, dim { 0xff8a919c },
                   lime { 0xffc8f577 }, red { 0xffff5a52 }, amber { 0xffffb648 };
inline juce::Font font (float size, bool bold = false) { return juce::Font (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain)); }
}

class Theme : public juce::LookAndFeel_V4
{
public:
    Theme();
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    juce::Font getTextButtonFont (juce::TextButton&, int h) override;
    void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float pos, float min, float max,
                           juce::Slider::SliderStyle, juce::Slider&) override;
    juce::Font getAlertWindowMessageFont() override { return ui::font (14); }
    juce::Font getAlertWindowTitleFont() override { return ui::font (17, true); }
    juce::Typeface::Ptr getTypefaceForFont (const juce::Font&) override;
private:
    juce::Typeface::Ptr regular, medium, bold, mono;
};

// Logo de la barra superior: marca + G-LIGHT + STUDIO
class LogoView : public juce::Component
{
public:
    LogoView();
    void paint (juce::Graphics&) override;
private:
    juce::Image mark;
};

struct Field
{
    juce::String id, label, value;
    juce::StringArray options;     // vacío = texto libre
};
using Values = std::map<juce::String, juce::String>;

// Formulario modal. onDone recibe el número del botón pulsado (0 = cancelar) y los valores.
void form (const juce::String& title, const juce::String& message, const std::vector<Field>& fields,
           const juce::StringArray& buttons, std::function<void (int, const Values&)> onDone,
           std::shared_ptr<juce::Component> extra = {}, std::function<void (juce::AlertWindow&)> setup = {});
void confirm (const juce::String& title, const juce::String& message, const juce::String& yes, std::function<void()> onYes);
void info (const juce::String& title, const juce::String& message);
}
