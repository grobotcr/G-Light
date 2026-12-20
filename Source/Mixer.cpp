#include "Mixer.h"

namespace gl
{
using namespace juce;
static String u8 (const char* s) { return String::fromUTF8 (s); }

// ================================================================ Tira de grupo
GroupStrip::GroupStrip (Show& s, int i) : index (i), show (s)
{
    fader.setRange (0, 100, 1);
    fader.setTextValueSuffix (" %");
    fader.setTextBoxStyle (Slider::TextBoxBelow, false, 60, 20);
    fader.setDoubleClickReturnValue (true, 100);
    fader.onValueChange = [this] { const ScopedLock sl (show.lock); show.live (index).level = fader.getValue(); };
    addAndMakeVisible (fader);
    // Flash: solo mientras se mantiene apretado
    flash.onStateChange = [this] {
        bool down = flash.isDown();
        const ScopedLock sl (show.lock);
        show.live (index).flash = down;
    };
    for (auto* b : { &strobe, &solo })
    {
        b->setClickingTogglesState (true);
        b->setColour (TextButton::buttonOnColourId, b == &solo ? ui::amber.darker (0.3f) : ui::red.darker (0.2f));
        addAndMakeVisible (b);
    }
    strobe.onClick = [this] { const ScopedLock sl (show.lock); show.live (index).strobe = strobe.getToggleState(); };
    solo.onClick = [this] { const ScopedLock sl (show.lock); show.live (index).solo = solo.getToggleState(); };
    flash.setColour (TextButton::buttonDown, ui::lime.darker (0.4f));
    addAndMakeVisible (flash);
    sync();
}

void GroupStrip::sync()
{
    const ScopedLock sl (show.lock);
    if (index >= (int) show.groups.size()) return;
    auto& L = show.live (index);
    if (! fader.isMouseButtonDown()) fader.setValue (L.level, dontSendNotification);
    strobe.setToggleState (L.strobe, dontSendNotification);
    solo.setToggleState (L.solo, dontSendNotification);
}

void GroupStrip::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (2);
    g.setColour (ui::panel);
    g.fillRoundedRectangle (r, 8);
    String name; Colour c = ui::dim; int n = 0;
    {
        const ScopedLock sl (show.lock);
        if (index < (int) show.groups.size())
        {
            auto& gr = show.groups[(size_t) index];
            name = gr.name; n = (int) gr.fixtures.size();
            c = Colour (0xff000000 | parseHex (gr.color));
        }
    }
    g.setColour (c);
    g.fillRoundedRectangle (r.removeFromTop (5).reduced (8, 0), 2);
    g.setColour (ui::text);
    g.setFont (ui::font (13, true));
    g.drawFittedText (name, Rectangle<int> (6, 10, getWidth() - 12, 34), Justification::centred, 2);
    g.setColour (ui::dim);
    g.setFont (ui::font (10.5f));
    g.drawText (String (n) + " luces", Rectangle<int> (6, 42, getWidth() - 12, 14), Justification::centred);
}

void GroupStrip::resized()
{
    auto r = getLocalBounds().reduced (8, 0);
    r.removeFromTop (60);
    solo.setBounds (r.removeFromBottom (28)); r.removeFromBottom (4);
    strobe.setBounds (r.removeFromBottom (28)); r.removeFromBottom (4);
    flash.setBounds (r.removeFromBottom (40)); r.removeFromBottom (8);
    fader.setBounds (r);
}

void GroupStrip::mouseDown (const MouseEvent& e)
{
    if (e.y > 60) return;
    if (e.mods.isPopupMenu()) { if (onMenu) onMenu (index); }
    else if (onSelect) onSelect (index);
}

// ================================================================ Página
MixerPage::MixerPage (Show& s) : show (s)
{
    auto cap = [this] (Label& l, const String& t) {
        l.setText (t, dontSendNotification);
        l.setFont (ui::font (11.5f, true));
        l.setColour (Label::textColourId, ui::dim);
        addAndMakeVisible (l);
    };
    cap (capPlay, u8 ("REPRODUCCIÓN"));
    cap (capScene, "ESCENA ACTIVA");
    cap (capGroups, "GRUPOS");
    cap (capAudio, u8 ("AUDIO EN VIVO · MICRÓFONO O CONSOLA"));
    sceneName.setFont (ui::font (15, true));
    sceneName.setColour (Label::textColourId, ui::text);
    sceneName.setJustificationType (Justification::centred);
    addAndMakeVisible (sceneName);
    help.setFont (ui::font (12));
    help.setColour (Label::textColourId, ui::dim);
    help.setText (u8 ("Tocá el nombre de un grupo para seleccionar sus luces; clic derecho para renombrarlo, cambiar sus luces o borrarlo. "
                      "Flash funciona mientras lo mantenés apretado. Congelar salida: las luces del templo se quedan como están mientras probás o preparás escenas en pantalla; al soltarlo vuelven con fundido. Seguir el ritmo y Luces al volumen escuchan el micrófono o la consola en vivo; para una canción guardada usá «♪ Show desde una canción»."),
                  dontSendNotification);
    addAndMakeVisible (help);

    for (auto* b : { &bPrev, &bPause, &bNext, &bRelease, &bBlind, &bAudio, &bAdd, &bFollow, &bSound, &bSong }) addAndMakeVisible (b);
    bSong.onClick = [this] { if (onSong) onSong(); };
    bSong.setColour (TextButton::textColourOffId, ui::lime);
    bSong.setTooltip (u8 ("Elegí un MP3/WAV de tu computadora: G-Light detecta el tempo y las partes y arma las escenas y el show"));
    bBlind.setTooltip (u8 ("Las luces se quedan fijas mientras preparás; al apagarlo vuelven con fundido"));
    for (auto* b : { &bPause, &bBlind, &bFollow, &bSound }) b->setClickingTogglesState (true);
    bBlind.setColour (TextButton::buttonOnColourId, ui::red.darker (0.3f));
    bPause.setColour (TextButton::buttonOnColourId, ui::amber.darker (0.4f));
    bFollow.setColour (TextButton::buttonOnColourId, ui::lime.darker (0.5f));
    bSound.setColour (TextButton::buttonOnColourId, ui::lime.darker (0.5f));
    bPrev.onClick = [this] { show.prev(); if (onChanged) onChanged(); };
    bNext.onClick = [this] { show.next(); if (onChanged) onChanged(); };
    bPause.onClick = [this] { show.togglePause(); };
    bRelease.onClick = [this] { if (onRelease) onRelease(); };
    bBlind.onClick = [this] { show.setBlind (bBlind.getToggleState()); };
    bAudio.onClick = [this] { if (onAudioSetup) onAudioSetup(); };
    bAdd.onClick = [this] { if (onAddGroup) onAddGroup(); };
    bFollow.onClick = [this] { if (onFollowBeat) onFollowBeat (bFollow.getToggleState()); };
    bSound.onClick = [this] { if (onSound) onSound (bSound.getToggleState()); };
    bFollow.setTooltip (u8 ("El BPM sigue el ritmo que entra por el micrófono o la consola"));
    bSound.setTooltip (u8 ("La intensidad general sube y baja con el volumen de la música"));

    for (auto* sl : { &sceneDim, &sceneSpeed })
    {
        sl->setTextBoxStyle (Slider::TextBoxBelow, false, 60, 20);
        sl->setTextValueSuffix (" %");
        addAndMakeVisible (sl);
    }
    sceneDim.setRange (0, 100, 1);
    sceneSpeed.setRange (10, 400, 1);
    sceneSpeed.setSkewFactorFromMidPoint (100);
    sceneDim.setDoubleClickReturnValue (true, 100);
    sceneSpeed.setDoubleClickReturnValue (true, 100);
    auto setLive = [this] {
        int a;
        { const ScopedLock sl (show.lock); a = show.active; }
        if (a >= 0) show.setCueLive (a, sceneDim.getValue(), sceneSpeed.getValue());
        if (onChanged) onChanged();
    };
    sceneDim.onValueChange = setLive;
    sceneSpeed.onValueChange = setLive;
    depth.setSliderStyle (Slider::LinearHorizontal);
    depth.setTextBoxStyle (Slider::TextBoxRight, false, 50, 20);
    depth.setRange (10, 100, 1);
    depth.setTextValueSuffix (" %");
    depth.setValue (70, dontSendNotification);
    depth.onValueChange = [this] { const ScopedLock sl (show.lock); show.soundDepth = depth.getValue(); };
    addAndMakeVisible (depth);
    for (auto [l, t] : { std::pair<Label*, const char*> { &dimLabel, "Intensidad" }, { &speedLabel, "Velocidad" }, { &depthLabel, "Profundidad" } })
    {
        l->setText (u8 (t), dontSendNotification);
        l->setFont (ui::font (11.5f));
        l->setColour (Label::textColourId, ui::dim);
        l->setJustificationType (Justification::centred);
        addAndMakeVisible (l);
    }
    view.setViewedComponent (&strips, false);
    view.setScrollBarsShown (false, true);
    addAndMakeVisible (view);
    rebuild();
}

void MixerPage::rebuild()
{
    groupStrips.clear();
    int n;
    { const ScopedLock sl (show.lock); n = (int) show.groups.size(); }
    for (int i = 0; i < n; ++i)
    {
        auto* st = groupStrips.add (new GroupStrip (show, i));
        st->onSelect = [this] (int k) { if (onSelectGroup) onSelectGroup (k); };
        st->onMenu = [this] (int k) { if (onGroupMenu) onGroupMenu (k); };
        strips.addAndMakeVisible (st);
    }
    resized();
}

void MixerPage::refresh()
{
    int a; bool paused, blind;
    String name = u8 ("— ninguna —");
    double dim = 100, speed = 100;
    {
        const ScopedLock sl (show.lock);
        a = show.active; paused = show.paused; blind = show.blind;
        if (a >= 0 && a < (int) show.cues.size())
        {
            name = show.cues[(size_t) a].name;
            dim = show.cues[(size_t) a].level; speed = show.cues[(size_t) a].speed;
        }
        if ((int) show.groups.size() != groupStrips.size()) { a = -3; }
    }
    if (a == -3) { rebuild(); return; }
    sceneName.setText (name, dontSendNotification);
    if (! sceneDim.isMouseButtonDown()) sceneDim.setValue (dim, dontSendNotification);
    if (! sceneSpeed.isMouseButtonDown()) sceneSpeed.setValue (speed, dontSendNotification);
    sceneDim.setEnabled (a >= 0);
    sceneSpeed.setEnabled (a >= 0);
    bPause.setToggleState (paused, dontSendNotification);
    bBlind.setToggleState (blind, dontSendNotification);
    for (auto* st : groupStrips) st->sync();
    repaint (meterArea);
}

void MixerPage::paint (Graphics& g)
{
    g.fillAll (ui::bg);
    g.setColour (ui::panel);
    auto sceneBox = capScene.getBounds().getUnion (sceneSpeed.getBounds()).expanded (10, 8);
    g.fillRoundedRectangle (sceneBox.toFloat(), 10);
    // Medidor de audio
    if (! meterArea.isEmpty())
    {
        g.setColour (Colour (0xff202227));
        g.fillRoundedRectangle (meterArea.toFloat(), 4);
        g.setColour (meter > 0.85f ? ui::red : ui::lime);
        g.fillRoundedRectangle (meterArea.toFloat().withWidth (meterArea.getWidth() * jlimit (0.0f, 1.0f, meter)), 4);
        g.setColour (ui::dim);
        g.setFont (ui::font (11.5f));
        g.drawText (audioStatus, meterArea.translated (0, 14).withHeight (18).withRight (getWidth() - 16), Justification::left);
    }
}

void MixerPage::resized()
{
    auto r = getLocalBounds().reduced (16, 12);
    capPlay.setBounds (r.removeFromTop (20));
    {
        auto row = r.removeFromTop (40);
        for (auto* b : { &bPrev, &bPause, &bNext })
        {
            b->setBounds (row.removeFromLeft (130)); row.removeFromLeft (6);
        }
        row.removeFromLeft (14);
        bRelease.setBounds (row.removeFromLeft (190)); row.removeFromLeft (6);
        bBlind.setBounds (row.removeFromLeft (150));
        row.removeFromLeft (14);
        bSong.setBounds (row.removeFromLeft (jmin (300, row.getWidth())));
    }
    r.removeFromTop (14);
    capAudio.setBounds (r.removeFromTop (20));
    {
        auto row = r.removeFromTop (34);
        bAudio.setBounds (row.removeFromLeft (170)); row.removeFromLeft (6);
        bFollow.setBounds (row.removeFromLeft (140)); row.removeFromLeft (6);
        bSound.setBounds (row.removeFromLeft (140)); row.removeFromLeft (10);
        depthLabel.setBounds (row.removeFromLeft (84));
        depth.setBounds (row.removeFromLeft (200)); row.removeFromLeft (16);
        meterArea = row.removeFromLeft (jmin (260, row.getWidth())).withSizeKeepingCentre (jmin (260, row.getWidth()), 10).translated (0, -6);
    }
    r.removeFromTop (14);
    help.setBounds (r.removeFromBottom (40));
    auto body = r;
    auto scene = body.removeFromLeft (220).reduced (10, 8);
    capScene.setBounds (scene.removeFromTop (20));
    sceneName.setBounds (scene.removeFromTop (40));
    auto labels = scene.removeFromBottom (20);
    dimLabel.setBounds (labels.removeFromLeft (labels.getWidth() / 2));
    speedLabel.setBounds (labels);
    sceneDim.setBounds (scene.removeFromLeft (scene.getWidth() / 2));
    sceneSpeed.setBounds (scene);
    body.removeFromLeft (20);
    auto head = body.removeFromTop (34);
    capGroups.setBounds (head.removeFromLeft (80));
    bAdd.setBounds (head.removeFromLeft (220));
    body.removeFromTop (6);
    view.setBounds (body);
    int w = 118, h = jmax (240, body.getHeight() - 12);
    for (int i = 0; i < groupStrips.size(); ++i) groupStrips[i]->setBounds (i * (w + 6), 0, w, h);
    strips.setSize (jmax (body.getWidth(), groupStrips.size() * (w + 6)), h);
}
}
