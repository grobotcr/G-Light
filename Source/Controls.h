// Ventana única de control: todas las escenas y funciones, con su MIDI, tecla u OSC,
// para asignar y quitar desde un solo lugar.
#pragma once
#include "Dialogs.h"
#include "Show.h"

namespace gl
{
class ControlWindow : public juce::Component, private juce::ListBoxModel, private juce::Timer
{
public:
    struct Entry { bool header = false; juce::String text; Target target; };
    ControlWindow (Show&, MidiMapper&, std::vector<Entry>, std::function<juce::String()> lastSignal);
    ~ControlWindow() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    void startWaiting (const Target&);
    void chooseManual (const Target&);   // elegir a mano: tipo, canal y nota/número
    static int parseNote (const juce::String&);        // "60", "C3", "Do3", "F#2" → 0–127, -1 si no se entiende
    static juce::String noteName (int note);          // 60 → "C3 / Do3"
    std::function<void()> onChanged;
    static juce::String pretty (const juce::String& id);   // "N1/60" → "Nota 60 · canal 1"
private:
    friend class ControlRow;
    int getNumRows() override { return (int) shown.size(); }
    void paintListBoxItem (int, juce::Graphics&, int, int, bool) override {}
    juce::Component* refreshComponentForRow (int row, bool, juce::Component* existing) override;
    void timerCallback() override;
    void filter();
    juce::StringArray idsFor (const Target&) const;
    void remove (const Target&);
    juce::String nameOf (const Target&) const;
    Show& show;
    MidiMapper& mapper;
    std::vector<Entry> all, shown;
    std::function<juce::String()> lastSignal;
    std::optional<Target> waiting;
    juce::Label title, help, signal;
    juce::TextEditor search;
    juce::ListBox list;
    juce::TextButton bClear { "Borrar todas" }, bClose { "Cerrar" };
};
}
