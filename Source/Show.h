// Estado en vivo del show. El hilo de salida y la interfaz lo comparten bajo un candado.
#pragma once
#include "Core.h"
#include <atomic>

namespace gl
{
class Show
{
public:
    juce::CriticalSection lock;
    Rig rig;
    std::vector<Cue> cues;
    std::vector<Timeline> shows;
    Bindings bindings;
    juce::StringArray pages { "General" };
    int newPage = 0;   // página donde se guardan las escenas nuevas
    std::set<int> sel;
    Frame base, origin, now;   // now: escena principal (o manual)
    Frame out;                 // lo que sale: principal + capas + efectos

    // Capas: escenas que se suman encima de la principal
    struct LayerRun { int cue = -1; double start = 0; Frame origin; double releaseAt = -1, releaseFrom = 1; bool fromShow = false; };
    std::vector<LayerRun> layers;
    bool layerOn (int cue) const;
    void toggleLayer (int cue);
    void setLayer (int cue, bool layer, const std::vector<int>& mask);
    void setLayerOptions (int cue, int priority, double fadeIn, double fadeOut);

    // Efectos en vivo
    std::vector<Effect> effects;
    struct FxRun { int fx = -1; double start = 0, releaseAt = -1, releaseFrom = 1; };
    std::vector<FxRun> fxRuns;
    double fxSpeed = 100, fxSize = 100;   // perillas generales (%)
    bool effectOn (int i) const;
    void toggleEffect (int i);
    void addEffect (const Effect&);
    void updateEffect (int i, const Effect&);
    void deleteEffect (int i);
    void releaseAll();   // suelta capas y efectos
    int active = -1;
    double start = 0, bpm = 105, master = 100;
    bool black = false;

    // Reproducción de la escena principal
    double elapsed = 0, lastTick = -1;
    bool paused = false;
    Frame xfFrom; double xfAt = -1, xfMs = 0;    // fundido de entrada / salida en curso
    int deckPage = -1;                          // página visible (-1 = todas) para Anterior/Siguiente
    void next();
    void prev();
    void togglePause();
    void fadeOutMain();
    void setPlayback (int cue, double inMs, double outMs, int repeat, int then);
    void setCueLive (int cue, double level, double speed);

    // Grupos de luces y mezclador en vivo
    std::vector<Group> groups;
    struct GroupLive { double level = 100; bool flash = false, strobe = false, solo = false; };
    std::vector<GroupLive> groupLive;
    void addGroup (const Group&);
    void updateGroup (int i, const Group&);
    void deleteGroup (int i);
    GroupLive& live (int i);

    juce::StringArray favorites;   // colores favoritos

    // A ciegas: la salida queda fija mientras se edita
    bool blind = false;
    Frame blindFrame;
    double blindOffAt = -1;
    void setBlind (bool);

    // Sonido a luz (nivel 0–1 que llega de la entrada de audio)
    std::atomic<float> soundLevel { 0 };
    bool soundToLight = false;
    double soundDepth = 70;

    // Show Manager
    int playing = -1, playBlock = -1;
    double showStart = 0;
    void play (int show);
    void stopShow();
    double showTime();

    // Simple Desk: valores fijos por canal (-1 = libre)
    std::map<int, std::array<int, 512>> desk;
    void setDesk (int u, int ch, int v);
    void releaseDesk (int u = -1);
    Frame deskFrame();

    // Entrada Art-Net mezclada (HTP) por universo
    std::set<int> inputMerge;
    std::map<int, Universe> input;
    std::map<int, double> inputTime;
    std::function<void()> changed;   // se llama tras cada edición (autoguardado)

    static double clockMs() { return juce::Time::getMillisecondCounterHiRes(); }

    void tick (double t);
    Levels output();
    Frame snapshot();

    void load (const Project&);
    Project project();
    void clear();
    void demo();

    void add (const juce::String& name, const juce::String& map, int u, int a, int n,
              const juce::StringArray& labels = {}, const std::vector<int>& defaults = {});
    void moveFixture (int i, int u, int a);
    void renameFixture (int i, const juce::String& name);
    int nextFree (int u, int length) const;   // primera dirección con espacio, o -1
    void removeSelected();
    void manual();
    void setPanTilt (int pan, int tilt);
    void setCueLook (int i, const Cue& look);   // cambia colores y pasos, conserva nombre, página y opciones   // a las luces seleccionadas que tengan P/T
    void edit (juce::uint32 rgb, double dim);
    void setChannel (int fixture, int channel, int value);
    void go (int i, bool fromShow = false);
    void stop();
    void record (const juce::String& name, const juce::String& color);
    void create (const juce::String& name, const juce::StringArray& palette, double level, double beats, double fade, const juce::String& kind);
    void deleteActive();
    void deleteCue (int i);
    void renameCue (int i, const juce::String& name);
    void recolorCue (int i, const juce::String& color);
    void duplicateCue (int i);
    void moveCue (int from, int to);
    void updateCue (int i);   // reemplaza la escena con el estado actual
    void addStep (int i);     // agrega el estado actual como un paso nuevo
    void removeLastStep (int i);
    void setCueTiming (int i, double beats, double fade);
    void addPage (const juce::String&);
    void renamePage (int p, const juce::String&);
    void deletePage (int p);      // sus escenas pasan a la primera página
    void setCuePage (int cue, int p);
    void addCue (Cue);
    void merge (const Project&);   // escena independiente con el mismo patch
    bool samePatch (const Rig&) const;
    int nextAddress (int universe) const;

private:
    void notify() { if (changed) changed(); }
};

inline const std::map<juce::String, juce::StringArray>& palettes()
{
    static const std::map<juce::String, juce::StringArray> p {
        { "Polar", { "#287bff", "#24e6ce", "#976aff" } },
        { "Fuego", { "#ff382c", "#ff9626", "#ffe177" } },
        { juce::String::fromUTF8 ("Orquídea"), { "#782aff", "#ff4191", "#4131fe" } },
        { "Bosque", { "#0ec568", "#1be2cf", "#096489" } },
        { "Navidad", { "#f31c37", "#ffb839", "#17ae53" } },
        { "Templo", { "#ffd9a0", "#ffb35c", "#fff3e0" } },
        { juce::String::fromUTF8 ("Adoración"), { "#3a2bff", "#8f3bff", "#ff5fd2" } },
    };
    return p;
}
}
