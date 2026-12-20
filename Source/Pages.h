// Páginas: Simple Desk, Shows (Show Manager), Universos (monitor DMX) y Entradas/Salidas.
#pragma once
#include "Dialogs.h"
#include "Net.h"
#include <juce_audio_devices/juce_audio_devices.h>

namespace gl
{
juce::StringArray universeNames (int count, const Rig&);

// ---------------------------------------------------------------- Simple Desk
class FaderBank : public juce::Component, public juce::SettableTooltipClient
{
public:
    FaderBank (Show& s, const Levels& l) : show (s), live (l) {}
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override { dragging = -1; }
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    int universe = 0, first = 0;
    static constexpr int count = 32;
    std::function<void()> onChange;
private:
    int column (float x) const;
    juce::Rectangle<float> slot (int i) const;
    void set (int col, float y);
    Show& show;
    const Levels& live;
    int dragging = -1;
};

class DeskPage : public juce::Component
{
public:
    DeskPage (Show&, const Levels&);
    void resized() override;
    void paint (juce::Graphics&) override;
    void refresh (int universes);
    std::function<void()> onRecord, onChange;
private:
    void update();
    Show& show;
    FaderBank bank;
    juce::ComboBox universe;
    juce::TextButton prev { "<" }, next { ">" }, releaseU { "Liberar universo" }, releaseAll { "Liberar todo" },
        record { juce::String::fromUTF8 ("＋ Grabar escena del desk") };
    juce::Label pageLabel, help;
    int universes = 0;
};

// ---------------------------------------------------------------- Universos (monitor)
class UniverseGrid : public juce::Component, public juce::SettableTooltipClient
{
public:
    UniverseGrid (Show& s, const Levels& l) : show (s), live (l) {}
    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    int universe = 0;
private:
    juce::Rectangle<float> cell (int i) const;
    Show& show;
    const Levels& live;
};

class MonitorPage : public juce::Component
{
public:
    MonitorPage (Show&, const Levels&);
    void resized() override;
    void refresh (int universes);
private:
    Show& show;
    UniverseGrid grid;
    juce::ComboBox universe;
    juce::Label info;
    int universes = 0;
};

// ---------------------------------------------------------------- Shows
class TimelineView : public juce::Component
{
public:
    explicit TimelineView (Show& s) : show (s) {}
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    int index = -1, selected = -1;
    double pxPerMs = 0.04;
    std::function<void()> onSelect, onChange;
    std::function<void (int)> onBlockMenu;   // clic derecho en un bloque
    void mouseMove (const juce::MouseEvent&) override;
    std::function<const std::vector<float>* (const juce::String&)> peaksFor;
    int widthFor() const;
private:
    juce::Rectangle<float> rect (const Block&) const;
public:
    static constexpr int laneTop = 34, laneH = 54, laneGap = 4, lanes = 4;
    static int laneY (int k) { return laneTop + k * (laneH + laneGap); }
    static int curveTop() { return laneY (lanes) + 2; }
    static constexpr int curveH = 64;
    static int audioTop() { return curveTop() + curveH + 8; }
private:
    juce::Point<float> curvePoint (double ms, double v) const;
    int curveHit (juce::Point<float>) const;
    Show& show;
    enum { none, move, resize, curve } mode = none;
    double grabStart = 0, grabLength = 0;
    float grabX = 0;
    int grabPoint = -1;
};

class ShowPage : public juce::Component
{
public:
    explicit ShowPage (Show&);
    void resized() override;
    void paint (juce::Graphics&) override;
    void refresh();
    void selectShow (int i);
    void reloadLists();
    std::function<void()> onChange, onSong, onStop;
    std::function<void (int)> onPlay;
    std::function<void (int, int)> onBlockMenu;   // show, bloque
    std::function<void (int)> onAudioChanged;     // se silenció, activó o quitó la canción
    std::function<const std::vector<float>* (const juce::String&)> peaksFor;
private:
    void selectionChanged();
    Timeline* current();
    Show& show;
public:
    TimelineView timeline;
private:
    juce::Viewport view;
    juce::ComboBox shows, cueSel;
    juce::TextButton bNew { "Nuevo show" }, bRename { "Renombrar" }, bDelete { "Eliminar show" }, bPlay { juce::String::fromUTF8 ("▶ Reproducir") },
        bLoop { "Bucle" }, bSong { juce::String::fromUTF8 ("♪ Show desde canción") }, bAdd { juce::String::fromUTF8 ("＋ Añadir al final") }, bRemove { "Quitar bloque" }, bZoomIn { "+" }, bZoomOut { "-" }, bAudio;
    juce::Label time, blockLabel, help;
    juce::TextEditor duration;
    size_t lastShows = 999, lastCues = 999;
};

// ---------------------------------------------------------------- Entradas / Salidas
class IOPage : public juce::Component
{
public:
    IOPage();
    void resized() override;
    void paint (juce::Graphics&) override;
    struct State
    {
        Routing routing;
        int universes = 4;
        std::vector<int> fixturesPerUniverse;
        juce::StringArray midiPorts;
        juce::String clockPort;
        bool web = false;
        int webPort = 8080;
        juce::String webPin;
        juce::StringArray webUrls;
        bool qlcConnected = false;
        bool osc = false;
        int oscPort = 8000;
        juce::String oscError;
    };
    void load (const State&);
    void statusFor (std::function<juce::String (int)>);
    std::function<void (Routing, int universes)> onRouting;
    std::function<void (juce::StringArray, juce::String)> onMidi;
    std::function<void (bool, int, juce::String)> onWeb;
    std::function<void (bool, int)> onOsc;
    std::function<void()> onLaunchQlc, onToggleQlc;
private:
    struct Row
    {
        juce::Label name, fixtures, status;
        juce::ComboBox mode, port;
        juce::TextEditor ip, net;
        juce::ToggleButton input { "Mezclar" };
        juce::StringArray keys;
        std::vector<bool> pro;
    };
    void buildRows (int count, const Routing&);
    Routing collect();
    juce::Viewport view;
    juce::Component content;
    juce::Label hUniverses, hMidi, hWeb, hQlc, cols, midiNote, webUrls, qlcNote, countLabel;
    juce::ComboBox count, clock;
    juce::TextButton applyOut { "Aplicar salidas" }, allOff { "Apagar todas" }, applyMidi { "Aplicar MIDI" }, rescan { "Buscar dispositivos" },
        applyWeb { "Aplicar" }, launchQlc { "Abrir QLC+ con servidor web" }, toggleQlc { "Conectar a la consola virtual" };
    juce::ToggleButton webOn { "Activar control web" }, oscOn { "Recibir OSC" };
    juce::TextEditor webPort, webPin, oscPort;
    juce::Label webPortLabel, webPinLabel, hOsc, oscPortLabel, oscNote;
    juce::TextButton applyOsc { "Aplicar" };
    juce::OwnedArray<Row> rows;
    juce::OwnedArray<juce::Label> colLabels;
    juce::OwnedArray<juce::ToggleButton> midiToggles;
    juce::Array<juce::MidiDeviceInfo> devices;
    std::vector<int> fixtureCounts;
    std::vector<UsbInterface> usbFound;
    bool suggested = false;
    State state;
    void layoutContent();
};
}
