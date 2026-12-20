#pragma once
#include "Dialogs.h"
#include "Net.h"
#include "Pages.h"
#include "PatchPage.h"
#include "Web.h"
#include "Song.h"
#include "Mixer.h"
#include "Sound.h"
#include <juce_osc/juce_osc.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_audio_devices/juce_audio_devices.h>

namespace gl
{
class StageView : public juce::Component
{
public:
    explicit StageView (Show& s) : show (s) {}
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    std::function<void()> onSelect, onMoved;
private:
    juce::Point<float> toLogical (juce::Point<float>) const;
    juce::AffineTransform transform() const;
    Show& show;
    int dragging = -1;
    bool moved = false;
    juce::Point<float> downAt;
};

class ColourWheel : public juce::Component
{
public:
    void paint (juce::Graphics&) override;
    void resized() override { image = {}; }
    void mouseDown (const juce::MouseEvent& e) override { pick (e); }
    void mouseDrag (const juce::MouseEvent& e) override { pick (e); }
    std::function<void (juce::Colour)> onPick;
private:
    void pick (const juce::MouseEvent&);
    juce::Image image;
};

class CueDeck : public juce::Component
{
public:
    explicit CueDeck (Show& s) : show (s) {}
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    int heightFor (int width) const;
    std::function<void (int)> onGo, onMenu;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    int tileAt (juce::Point<int>) const;
    std::function<juce::String (int)> label;
    int page = -1;                       // -1 = todas las páginas
    std::vector<int> visible() const;
private:
    juce::Rectangle<int> tile (int i) const;
    int columns() const { return juce::jmax (1, getWidth() / 150); }
    Show& show;
};

// Pestañas de páginas del banco de escenas: Todas · General · … · +
class PageTabs : public juce::Component
{
public:
    explicit PageTabs (Show& s) : show (s) {}
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    int page = -1;
    std::function<void (int)> onSelect, onMenu;
    std::function<void()> onAdd;
private:
    std::vector<std::pair<int, juce::Rectangle<int>>> layout() const;
    Show& show;
};

// Barra de efectos en vivo: chips que se encienden/apagan, + y perillas generales
class FxBar : public juce::Component
{
public:
    explicit FxBar (Show&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    std::function<void (int)> onToggle, onMenu;
    std::function<void()> onAdd, onRelease;
    juce::Slider speed, size;
private:
    std::vector<std::pair<int, juce::Rectangle<int>>> layout() const;
    juce::Label speedLabel { {}, juce::String::fromUTF8 ("Vel. efectos") }, sizeLabel { {}, juce::String::fromUTF8 ("Tamaño efectos") };
public:
    void sync();   // atenúa las perillas si no hay ningún efecto encendido
private:
    juce::TextButton bRelease { "Soltar todo" };
    int chipsRight = 0;
    Show& show;
};

class FixtureList : public juce::Component, private juce::ListBoxModel
{
public:
    explicit FixtureList (Show&);
    void resized() override { list.setBounds (getLocalBounds()); }
    void refresh() { list.updateContent(); list.repaint(); }
    std::function<void()> onSelect, onDelete;
private:
    int getNumRows() override { return (int) show.rig.size(); }
    void deleteKeyPressed (int) override { if (onDelete) onDelete(); }
    void backgroundClicked (const juce::MouseEvent&) override {}
    void paintListBoxItem (int row, juce::Graphics&, int w, int h, bool) override;
    void listBoxItemClicked (int row, const juce::MouseEvent&) override;
    Show& show;
    juce::ListBox list;
};

class QlcRemote;

class Page : public juce::Component
{
public:
    std::function<void (juce::Graphics&)> onPaint;
    void paint (juce::Graphics& g) override { if (onPaint) onPaint (g); }
};

// Colores favoritos debajo de la rueda
class FavBar : public juce::Component
{
public:
    explicit FavBar (Show& s) : show (s) {}
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    std::function<void (juce::Colour)> onPick;
    std::function<void()> onAdd;
    std::function<void (int)> onRemove;
private:
    juce::Rectangle<int> slot (int i) const;
    Show& show;
};

// Pad XY para Pan y Tilt
class XYPad : public juce::Component
{
public:
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent& e) override { set (e); }
    void mouseDrag (const juce::MouseEvent& e) override { set (e); }
    void mouseDoubleClick (const juce::MouseEvent&) override { pan = tilt = 128; if (onChange) onChange (pan, tilt); repaint(); }
    int pan = 128, tilt = 128;
    std::function<void (int, int)> onChange;
private:
    void set (const juce::MouseEvent&);
};

class MainComponent : public juce::Component,
                      private juce::Timer,
                      private juce::MidiInputCallback,
                      private juce::OSCReceiver::Listener<juce::OSCReceiver::MessageLoopCallback>,
                      public juce::FileDragAndDropTarget
{
public:
    MainComponent();
    ~MainComponent() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    bool isInterestedInFileDrag (const juce::StringArray&) override { return true; }
    void filesDropped (const juce::StringArray& files, int, int) override;
    void saveAutosave();
    bool emitting() { return engine.emitting(); }
    friend class QlcRemote;

private:
    void timerCallback() override;
    void handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage&) override;

    // Acciones
    void newProject();
    void openFile();
    void openPath (const juce::File&);
    void loadProject (const Project&, const juce::String& source);
    void save (bool as);
    void exportScene();
    void patchDialog();
    void profileDialog (std::shared_ptr<Profile>);
    void exportAscii();
    void wizardDialog();
    void learnDialog();
    void routesDialog();
    void launchQlc();
    void setPage (int);
    void applyRouting (Routing, int count);
    void applyWeb (bool on, int port, const juce::String& pin);
    IOPage::State ioState();
    void recordDesk();
    void captureArtNet();
    void recordScene();
    void deleteScene();
    void cueMenu (int i);
    void renameScene (int i);
    void selectPage (int p);
    void pageMenu (int p);
    void timingDialog (int i);
    void addStep();
    void playShow (int i);
    void stopShowPlayback();
    void songToShow();
    bool loadAudio (const juce::String& path);
    void requestPeaks (const juce::String& path);
    juce::AudioDeviceManager audioDevices;
    juce::AudioSourcePlayer audioPlayer;
    juce::AudioTransportSource transport;
    std::unique_ptr<juce::AudioFormatReaderSource> audioSource;
    juce::TimeSliceThread audioThread { "lectura audio" };
    juce::String loadedAudio;
    bool audioReady = false;
    std::map<juce::String, std::vector<float>> peaks;
    std::set<juce::String> peaksPending;
    void removeFixtures();
    void deleteFixtures();
    void undo();
    void importProfile (const Profile&);
    juce::File userLibraryFile() const;
    std::optional<Project> undoProject;
    void selectionChanged();
    void edited();
    void fire (const Target&);
    void toggleBlackout();
    void tap();
    void setBpm (double);
    void log (const juce::String&);
    bool locked();

    // MIDI y QLC+
    void openMidiPorts();
    void midiIn (const std::vector<juce::uint8>&, const juce::String& source, double t);
    void connectQlc();
    void disconnectQlc (const juce::String& reason = {});
    void qlcWidgets (std::vector<QlcWidget>);
    void remoteTrigger (const juce::String& key);
    void armControl (bool);
    void refreshDeck();
    void layoutRemote();
    void rebuildChannels();

    juce::PropertiesFile& settings();
    static Library loadLibrary();
    juce::File autosaveFile() const;

    Show show;
    Engine engine { show };
    Theme theme;
    juce::ApplicationProperties props;
    juce::File currentFile;
    std::atomic<bool> dirty { false };
    int page = 0, universes = 4;
    Levels live;
    int lastActive = -2;
    size_t lastCueCount = 0;
    double lastTap = 0, lastSave = 0;

    MidiMapper mapper;
    std::vector<std::unique_ptr<juce::MidiInput>> inputs;
    juce::StringArray midiPorts;
    juce::MidiDeviceListConnection midiWatch;

    std::unique_ptr<QlcRemote> qlc;
    std::vector<QlcWidget> widgets;
    bool control = false;

    std::unique_ptr<juce::FileChooser> chooser;
    std::atomic<bool> capturing { false }, captureThread { false };

    // Interfaz
    LogoView logo;
    juce::Label version;
    juce::TextButton bNew { "Nuevo" }, bOpen { "Abrir" }, bSave { "Guardar" },
        bWizard { juce::String::fromUTF8 ("✦ Crear escenas") };
    juce::OwnedArray<juce::TextButton> tabs;
    std::vector<juce::Component*> stageComps;
    DeskPage deskPage { show, live };
    ShowPage showPage { show };
    Library library = loadLibrary();
    PatchPage patchPage { show, live, library };
    IOPage ioPage;
    WebServer web { show };
    juce::TooltipWindow tooltips { this, 500 };
    juce::Label listCap, inspectorCap, deckCap;
    juce::TextButton bAll { "Todas" }, bNone { "Ninguna" }, bRemove { juce::String::fromUTF8 ("Retirar selección") };
    FixtureList fixtures { show };
    juce::Label title, song, logLabel, hint;
    juce::TextButton bTap { "Tap" };
    juce::Slider bpm;
    StageView stage { show };
    ColourWheel wheel;
    juce::Label hex, intensityLabel;
    juce::Slider intensity;
    juce::Viewport channelView;
    juce::Component channelBox;
    juce::OwnedArray<juce::Slider> channelSliders;
    juce::OwnedArray<juce::Label> channelLabels;
    juce::TextButton bRecord { juce::String::fromUTF8 ("＋ Capturar escena") };
    juce::TextButton bListen { "Capturar Art-Net" }, bExport { "Guardar escena" }, bLearn { "Aprender MIDI" },
        bRoutes { "Mapa MIDI" }, bDelete { "Eliminar activa" };
    juce::Viewport deckView;
    CueDeck deck { show };
    PageTabs pageTabs { show };
    FxBar fxBar { show };
    FavBar favBar { show };
    XYPad xyPad;
    MixerPage mixerPage { show };
    SoundInput sound;
    bool soundOpen = false, followBeat = false;
    double lastBeatApply = 0;
    int mixerTick = 0;
    std::unique_ptr<juce::OSCReceiver> osc;
    bool oscOn = false; int oscPort = 8000; juce::String oscError;
    void oscMessageReceived (const juce::OSCMessage&) override;
    void applyOsc (bool on, int port);
    bool ensureAudio (bool input);
    void audioSetup();
    void groupMenu (int i);
    void addGroup();
    void selectGroup (int i);
    void playbackDialog (int i);
    void controlWindow (std::optional<Target> start);
    void blockMenu (int show, int block);
    int pageShowIndex() const;
    juce::TextButton bPageShow;
    void setGroupFlash (int g, bool on);
    int stepTarget = -1, lastLive = -1;
    void effectDialog (int i);
    void effectMenu (int i);
    void layerDialog (int i);
    juce::TextButton bStep { juce::String::fromUTF8 ("＋ Paso") }, bOn { "Encender" }, bOff { "Apagar" };
    juce::Label status, signal, masterLabel, percent;
    juce::Slider master;
    juce::TextButton bBlack { "Blackout" }, bStop { juce::String::fromUTF8 ("■ STOP") };
    juce::Component remotePanel, remoteBox;
    juce::Label remoteState;
    juce::TextButton bArm { "Habilitar control" }, bUnlink { "Desconectar" };
    juce::OwnedArray<juce::TextButton> remoteButtons;
    juce::Colour picked { 0xff37b7ff };
};
}
