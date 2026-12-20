// G-Light · núcleo independiente de la interfaz: modelo, mezcla, protocolos e importación.
#pragma once
#include <juce_core/juce_core.h>
#include <array>
#include <deque>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <stdexcept>
#include <vector>

namespace gl
{
using Row = std::vector<juce::uint8>;
using Frame = std::vector<Row>;
using Universe = std::array<juce::uint8, 512>;
using Levels = std::map<int, Universe>;

struct Error : std::runtime_error
{
    explicit Error (const juce::String& m) : std::runtime_error (m.toStdString()) {}
    juce::String text() const { return juce::String::fromUTF8 (what()); }
};

struct Fixture
{
    juce::String name, ch;   // ch: una letra por canal: D R G B W P(an) T(ilt) X
    int u = 0, a = 1;        // universo desde 0, dirección desde 1
    float x = 100, y = 100;  // posición en la planta lógica de 1100×620
    juce::StringArray labels; // nombre de cada canal (opcional, de la biblioteca o perfil)
    Row defaults;             // valor de reposo de cada canal (p. ej. obturador abierto)
    int def (int k) const { return k < (int) defaults.size() ? defaults[(size_t) k] : 0; }
    juce::String label (int k) const;
    bool has (juce::juce_wchar c) const { return ch.containsChar (c); }
};
using Rig = std::vector<Fixture>;

struct Cue
{
    juce::String name, color = "#598ff1";
    std::vector<Frame> frames;
    double beats = 1, fade = 0;                // modo por pulsos
    std::optional<double> fadeMs;              // escena QXW con fundido en ms
    std::vector<double> times, fades;          // secuencias con tiempos absolutos (ms)
    double end = 0;
    bool loop = false;
    int page = 0;                              // página (pestaña) del banco de escenas
    bool layer = false;                        // capa: se suma encima de la escena principal
    std::vector<int> mask;                     // luces que toca la capa (vacío = todas las usadas)
    int priority = 1;                          // entre capas, gana la de mayor prioridad
    double fadeIn = 400, fadeOut = 600;        // ms al entrar y salir como capa
    double inMs = 0, outMs = 0;                // fundido al entrar y al apagarse como escena principal
    double level = 100, speed = 100;           // perillas en vivo: intensidad y velocidad (%)
    int repeat = 0;                            // vueltas antes de seguir (0 = sin fin)
    int then = -1;                             // al terminar: -1 queda en el último paso, -2 apaga, >= 0 salta a esa escena
    bool timed() const { return ! times.empty() || fadeMs.has_value(); }
};

// Efecto en vivo que modula la mezcla (relativo: intensidad · absoluto: color)
struct Effect
{
    juce::String name, kind = "Pulso";         // Pulso, Persecución, Estrobo, Arcoíris, Colores
    juce::StringArray palette;
    double beats = 2;                          // pulsos por ciclo
    double size = 100;                         // profundidad 0–100 %
    double spread = 100;                       // desfase entre luces 0–100 % del ciclo
    std::vector<int> fixtures;                 // luces afectadas
    int page = 0;
};

const juce::StringArray& effectKinds();
juce::String refineLetters (const juce::String& ch, const juce::StringArray& labels);   // X → P/T según el nombre del canal
bool isIntensity (const Fixture&, int k);
void scaleIntensity (const Fixture&, Row&, double factor);
void flashRow (const Fixture&, Row&);
double cycleMs (const Cue&, double bpm);   // duración de una vuelta de la escena
juce::uint32 hsv (double h, double s = 1, double v = 1);

struct Target
{
    int cue = -1;            // índice de escena, o -1
    juce::String action;     // master, bo, stop, tap, qlc:…
    bool operator== (const Target& o) const { return cue == o.cue && action == o.action; }
    bool valid() const { return cue >= 0 || action.isNotEmpty(); }
};
using Bindings = std::map<juce::String, Target>;

struct Group
{
    juce::String name, color = "#598ff1";
    std::vector<int> fixtures;
};

struct Block
{
    int cue = 0;
    double start = 0, length = 8000;   // ms
    int track = 0;                     // 0 = principal; 1–3 = capas encima
    double end() const { return start + length; }
};

struct Timeline
{
    juce::String name = "Show";
    std::vector<Block> blocks;
    bool loop = false;
    juce::String audio;                // canción asociada (ruta del archivo)
    double bpm = 0;                    // tempo del show (0 = el global)
    bool muted = false;                // reproducir solo las luces, sin la canción
    std::vector<std::pair<double, double>> curve;   // intensidad general (ms, %) ordenada por tiempo
    double curveAt (double ms) const;
    double length() const { double e = 0; for (auto& b : blocks) e = juce::jmax (e, b.end()); return e; }
    int blockAt (double ms) const;
};

struct Project
{
    Rig rig;
    std::vector<Cue> cues;
    std::vector<Timeline> shows;
    Bindings bindings;
    juce::StringArray pages { "General" };
    std::vector<Effect> effects;
    std::vector<Group> groups;
    juce::StringArray favorites;       // colores favoritos (#rrggbb)
    double bpm = 120;
    bool sceneOnly = false;
    juce::String report;
};

juce::uint8 clamp (double);
void validate (const Rig&);
Row look (const Fixture&, juce::uint32 rgb, double dim);
juce::uint32 parseHex (const juce::String&);
Frame zeros (const Rig&);
Frame rest (const Rig&);   // valores de reposo (obturadores abiertos, intensidad en 0)
Frame blend (const Frame& from, const Frame& to, double m);
Frame timeline (const Cue&, double ms, const Frame& initial);
Frame mix (const Cue* active, double elapsedMs, double bpm, const Frame& origin, const Frame& base);
std::vector<int> usedFixtures (const Cue&, const Rig&);   // luces que la escena cambia respecto del reposo
Frame overlay (const Frame& under, const Frame& top, const std::vector<int>& mask, double weight);
void applyEffect (const Effect&, const Rig&, Frame&, double beatsElapsed, double weight = 1);
Levels levels (const Rig&, const Frame& now, bool black, double master);
Cue pattern (const juce::String& name, const juce::StringArray& palette, double level, double beats, double fade,
             const juce::String& kind, const Rig&, const std::vector<int>& selection, const Frame& now);

// Protocolos
juce::MemoryBlock artnetPacket (int universe, const Universe&, juce::uint8 sequence);
bool artnetDecode (const void*, size_t, int& universe, std::vector<juce::uint8>& values);
juce::MemoryBlock sacnPacket (int universe, const Universe&, juce::uint8 sequence, const juce::uint8 (&cid)[16], const juce::String& sourceName);
juce::MemoryBlock enttecProPacket (const Universe&);
bool validTarget (const juce::String& ip);

// Archivos
juce::var toJson (const Project&);
Project fromJson (const juce::var&);
void checkProject (const Project&);
Project fromQLC (const juce::String& xml);

struct QxfProfile
{
    struct Mode { juce::String name, order; juce::StringArray channels; std::vector<int> defaults; bool contiguous = true; };
    juce::String name;
    std::vector<Mode> modes;
};
using Profile = QxfProfile;
QxfProfile parseQxf (const juce::String& xml);
Profile parseGdtf (const juce::MemoryBlock& zip);
Profile parseGdtfXml (const juce::String& xml);
Project fromMvr (const juce::MemoryBlock& zip);
Project fromAscii (const juce::String& text);
juce::String toAscii (const Project&);


// MIDI: notas, CC, Program Change y reloj, con el mismo mapa para todos los puertos
struct MidiMapper
{
    Bindings* bindings = nullptr;
    std::optional<Target> learn;
    std::set<juce::String> held;
    std::deque<double> clock;
    juce::String clockPort;
    std::function<void (const Target&)> fire;
    std::function<void (int)> master;
    std::function<void (const Target&, int)> value;     // destinos continuos (CC): 0–100
    std::function<void (const Target&)> release;        // nota soltada (para Flash)
    std::function<void (int)> bpm;
    std::function<void (const juce::String&)> signal, learned;
    void handle (const juce::uint8* data, int size, const juce::String& source, double nowMs);
    static bool continuous (const juce::String& action) { return action == "master" || action.endsWith (":level"); }
};
}
