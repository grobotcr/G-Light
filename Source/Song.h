// Análisis de una canción (tempo, compases, energía por sección) y generación automática de un show.
#pragma once
#include "Show.h"
#include <juce_audio_formats/juce_audio_formats.h>

namespace gl
{
struct SongAnalysis
{
    struct Section { int startBar = 0, endBar = 0, level = 1; };   // level: 0 suave, 1 media, 2 fuerte
    double duration = 0, bpm = 0, firstBeat = 0;                     // segundos / pulsos por minuto
    std::vector<float> peaks;                                        // forma de onda, 20 valores por segundo
    std::vector<float> barEnergy;                                    // 0..1 por compás de 4 pulsos
    std::vector<Section> sections;
    juce::String error;
    double barSeconds() const { return bpm > 0 ? 4 * 60.0 / bpm : 2.0; }
};

SongAnalysis analyzeSamples (const float* mono, int count, double sampleRate);
SongAnalysis analyzeSong (const juce::File&);
juce::AudioFormatManager& audioFormats();

struct GeneratedShow
{
    std::vector<Cue> cues;        // escenas nuevas (los bloques apuntan a ellas desde 0)
    Timeline timeline;
};
// Arma escenas acordes a cada sección (suave = respirar cálido, media = ola, fuerte = ola/barrido rápido) y el show.
// Estilos de escena por intensidad (0 suave, 1 media, 2 fuerte); 5 variantes cada una
int songLookCount();
Cue songLookCue (int level, int variant, const juce::String& name, const Rig&);
int songLevelOf (const juce::String& cueName);   // -1 si el nombre no lo dice
int songVariantOf (const Cue&, int level);       // -1 si no coincide con ninguno

GeneratedShow buildSongShow (const SongAnalysis&, const Rig&, const juce::String& title, int page);
}
