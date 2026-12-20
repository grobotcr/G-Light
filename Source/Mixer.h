// Mezclador en vivo: reproducción, escena activa, grupos (fader, flash, estrobo, solo),
// a ciegas y audio en vivo (ritmo y sonido a luz).
#pragma once
#include "Dialogs.h"
#include "Show.h"

namespace gl
{
class GroupStrip : public juce::Component
{
public:
    GroupStrip (Show&, int index);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void sync();
    std::function<void (int)> onSelect, onMenu;
    int index;
private:
    Show& show;
    juce::Slider fader { juce::Slider::LinearVertical, juce::Slider::TextBoxBelow };
    juce::TextButton flash { "Flash" }, strobe { "Estrobo" }, solo { "Solo" };
};

class MixerPage : public juce::Component
{
public:
    explicit MixerPage (Show&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void rebuild();          // grupos agregados o quitados
    void refresh();          // 10 veces por segundo: estado y medidores
    std::function<void (int)> onSelectGroup, onGroupMenu;
    std::function<void()> onAddGroup, onAudioSetup, onRelease, onChanged, onSong;
    std::function<void (bool)> onFollowBeat, onSound;
    juce::TextButton bFollow { "Seguir el ritmo" }, bSound { "Luces al volumen" };
    juce::String audioStatus = juce::String::fromUTF8 ("Audio apagado · tocá Entrada de audio… para elegir el micrófono o la consola");
    float meter = 0;
private:
    Show& show;
    juce::Label capPlay, capScene, capGroups, sceneName, capAudio, help;
    juce::TextButton bPrev { juce::String::fromUTF8 ("◀  Anterior") }, bPause { juce::String::fromUTF8 ("❚❚  Pausa") },
        bNext { juce::String::fromUTF8 ("Siguiente  ▶") }, bRelease { "Soltar capas y efectos" }, bBlind { "Congelar salida" },
        bSong { juce::String::fromUTF8 ("♪ Show desde una canción (archivo)…") },
        bAudio { juce::String::fromUTF8 ("Entrada de audio…") }, bAdd { juce::String::fromUTF8 ("＋ Grupo con la selección") };
    juce::Slider sceneDim { juce::Slider::LinearVertical, juce::Slider::TextBoxBelow },
        sceneSpeed { juce::Slider::LinearVertical, juce::Slider::TextBoxBelow }, depth;
    juce::Label dimLabel, speedLabel, depthLabel;
    juce::Viewport view;
    juce::Component strips;
    juce::OwnedArray<GroupStrip> groupStrips;
    juce::Rectangle<int> meterArea;
    int lastActive = -2;
};
}
