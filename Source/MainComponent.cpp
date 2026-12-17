#include "MainComponent.h"

namespace gl
{
using namespace juce;

int modesIndex (const QxfProfile&, const String&);
static String u8 (const char* s) { return String::fromUTF8 (s); }
static String hexOf (Colour c) { return "#" + c.toDisplayString (false).toLowerCase(); }
static bool parseInt (const String& s, int& out, int lo, int hi)
{
    auto t = s.trim();
    if (t.isEmpty() || ! t.containsOnly ("0123456789") || t.length() > 6) return false;
    out = t.getIntValue();
    return out >= lo && out <= hi;
}
static bool parseNum (const String& s, double& out, double lo, double hi)
{
    auto t = s.trim().replaceCharacter (',', '.');
    if (t.isEmpty() || ! t.containsOnly ("0123456789.")) return false;
    out = t.getDoubleValue();
    return out >= lo && out <= hi;
}

// ================================================================ QLC+
class QlcRemote : public Thread
{
public:
    explicit QlcRemote (MainComponent* o) : Thread ("QLC+"), owner (o) { startThread(); }
    ~QlcRemote() override { signalThreadShouldExit(); ws.close(); stopThread (4000); }
    void send (const String& s) { ws.sendText (s); }

    void run() override
    {
        if (! ws.connect ("127.0.0.1", 9999, "/qlcplusWS", 1500))
            return post ({}, u8 ("No se pudo conectar. Abrí QLC+ con el servidor web (puerto 9999)."));
        double last = 0;
        bool dirty = true;
        while (! threadShouldExit())
        {
            String m;
            int r = ws.readText (m, 100);
            if (threadShouldExit()) return;
            if (r < 0) return post ({}, u8 ("QLC+ desconectado · verificá el servidor web y el puerto 9999"));
            if (r == 1 && m.contains ("|BUTTON|")) dirty = true;
            auto now = Time::getMillisecondCounterHiRes();
            if (dirty || now - last > 1000)
            {
                dirty = false; last = now;
                auto body = httpGet ("127.0.0.1", 9999, "/vc.json", 1500);
                auto data = JSON::parse (body);
                if (body.isEmpty() || ! data.isObject()) return post ({}, "No se pudo leer vc.json");
                auto list = parseVc (data);
                MessageManager::callAsync ([o = owner, self = this, list] {
                    if (o != nullptr && o->qlc.get() == self) o->qlcWidgets (list);
                });
            }
        }
    }

private:
    void post (std::vector<QlcWidget>, const String& reason)
    {
        MessageManager::callAsync ([o = owner, self = this, reason] {
            if (o != nullptr && o->qlc.get() == self) o->disconnectQlc (reason);
        });
    }
    Component::SafePointer<MainComponent> owner;
    WebSocket ws;
};

// ================================================================ Planta
AffineTransform StageView::transform() const
{
    auto s = jmin (getWidth() / 1100.0f, getHeight() / 620.0f);
    return AffineTransform::scale (s).translated ((getWidth() - 1100 * s) / 2, (getHeight() - 620 * s) / 2);
}

Point<float> StageView::toLogical (Point<float> p) const { return p.transformedBy (transform().inverted()); }

void StageView::paint (Graphics& g)
{
    g.fillAll (Colour (0xff0e1014));
    Graphics::ScopedSaveState ss (g);
    g.addTransform (transform());
    g.setColour (Colour (0xff1b1e24));
    g.fillRoundedRectangle (38, 34, 1024, 213, 8);
    g.setColour (Colour (0xff2a2d33));
    for (int x = 20; x < 1100; x += 30)
        for (int y = 10; y < 620; y += 30) g.fillRect (x, y, 2, 2);
    g.setColour (Colour (0xff89909d));
    g.setFont (Font (FontOptions (Font::getDefaultMonospacedFontName(), 16.0f, Font::plain)));
    g.drawText ("S T A G E", 450, 212, 200, 22, Justification::centred);

    Frame now = show.snapshot();
    bool black; double master;
    { const ScopedLock sl (show.lock); black = show.black; master = show.master; }
    for (int pass = 0; pass < 2; ++pass)
        for (size_t i = 0; i < show.rig.size() && i < now.size(); ++i)
        {
            auto& f = show.rig[i];
            auto get = [&] (juce_wchar c) { int k = f.ch.indexOfChar (c); return k >= 0 && (size_t) k < now[i].size() ? (int) now[i][(size_t) k] : 0; };
            float d = (f.has ('D') ? get ('D') : 255) / 255.0f * (black ? 0.0f : (float) master / 100.0f);
            if (! f.has ('D') && ! f.has ('R') && ! f.has ('W')) d = 0;
            if (! f.has ('D') && (f.has ('R') || f.has ('W')))
                d = (black ? 0.0f : (float) master / 100.0f);
            Colour col = f.has ('R') ? Colour ((uint8) jmin (255, get ('R') + get ('W')), (uint8) jmin (255, get ('G') + get ('W')), (uint8) jmin (255, get ('B') + get ('W')))
                       : f.has ('W') ? Colour ((uint8) get ('W'), (uint8) get ('W'), (uint8) get ('W')) : Colour (255, 213, 155);
            float x = f.x, y = f.y, a = y < 245 ? 218.0f : -229.0f;
            if (pass == 0)
            {
                if (d <= 0.01f) continue;
                Path beam;
                beam.startNewSubPath (x - 12, y); beam.lineTo (x + 12, y); beam.lineTo (x + 115, y + a); beam.lineTo (x - 115, y + a); beam.closeSubPath();
                g.setGradientFill (ColourGradient (col.withAlpha (d * 0.85f), x, y, col.withAlpha (0.0f), x, y + a, false));
                g.fillPath (beam);
            }
            else
            {
                bool selected = show.sel.count ((int) i) > 0;
                g.setColour (col.withAlpha (d * 0.35f));
                g.fillEllipse (x - 30, y - 30, 60, 60);
                g.setColour (Colour (0xff111318));
                g.fillEllipse (x - 24, y - 24, 48, 48);
                g.setColour (selected ? Colour (0xffd3ff91) : Colour (0xff696c74));
                g.drawEllipse (x - 24, y - 24, 48, 48, selected ? 3.0f : 2.0f);
                g.setColour (col.withAlpha (jmax (0.06f, d)));
                g.fillEllipse (x - 16, y - 16, 32, 32);
                g.setColour (Colours::white.withAlpha (0.85f));
                g.setFont (Font (FontOptions (Font::getDefaultMonospacedFontName(), 14.0f, Font::plain)));
                g.drawText (String (f.a).paddedLeft ('0', 3), (int) x - 30, (int) y + 28, 60, 18, Justification::centred);
            }
        }
}

void StageView::mouseDown (const MouseEvent& e)
{
    auto p = toLogical (e.position);
    dragging = -1; moved = false; downAt = p;
    for (int i = (int) show.rig.size(); --i >= 0;)
        if (p.getDistanceFrom ({ show.rig[(size_t) i].x, show.rig[(size_t) i].y }) < 34) { dragging = i; break; }
}

void StageView::mouseDrag (const MouseEvent& e)
{
    if (dragging < 0 || dragging >= (int) show.rig.size()) return;
    auto p = toLogical (e.position);
    if (! moved && p.getDistanceFrom (downAt) < 6) return;
    moved = true;
    show.rig[(size_t) dragging].x = jlimit (34.0f, 1066.0f, p.x);
    show.rig[(size_t) dragging].y = jlimit (35.0f, 585.0f, p.y);
    repaint();
}

void StageView::mouseUp (const MouseEvent&)
{
    if (dragging >= 0 && ! moved)
    {
        if (show.sel.count (dragging)) show.sel.erase (dragging); else show.sel.insert (dragging);
        if (onSelect) onSelect();
    }
    else if (moved && onMoved) onMoved();
    dragging = -1;
}

// ================================================================ Rueda de color
void ColourWheel::paint (Graphics& g)
{
    auto size = jmin (getWidth(), getHeight());
    if (size < 4) return;
    if (! image.isValid() || image.getWidth() != size)
    {
        image = Image (Image::ARGB, size, size, true);
        Image::BitmapData px (image, Image::BitmapData::writeOnly);
        float r = size / 2.0f;
        for (int y = 0; y < size; ++y)
            for (int x = 0; x < size; ++x)
            {
                float dx = x + 0.5f - r, dy = y + 0.5f - r, dist = std::hypot (dx, dy);
                if (dist > r) continue;
                float hue = std::fmod (std::atan2 (dx, -dy) / MathConstants<float>::twoPi + 1.0f, 1.0f);
                float alpha = jlimit (0.0f, 1.0f, r - dist);
                px.setPixelColour (x, y, Colour::fromHSV (hue, jmin (1.0f, dist / r), 1.0f, alpha));
            }
    }
    auto area = getLocalBounds().withSizeKeepingCentre (size, size);
    g.drawImageAt (image, area.getX(), area.getY());
    g.setColour (ui::line);
    g.drawEllipse (area.toFloat().reduced (0.5f), 1.0f);
}

void ColourWheel::pick (const MouseEvent& e)
{
    auto size = (float) jmin (getWidth(), getHeight());
    auto c = getLocalBounds().toFloat().getCentre();
    float dx = e.position.x - c.x, dy = e.position.y - c.y;
    float hue = std::fmod (std::atan2 (dx, -dy) / MathConstants<float>::twoPi + 1.0f, 1.0f);
    float sat = jmin (1.0f, std::hypot (dx, dy) * 2 / size);
    if (onPick) onPick (Colour::fromHSV (hue, sat, 1.0f, 1.0f));
}

// ================================================================ Banco de escenas
Rectangle<int> CueDeck::tile (int i) const
{
    int cols = columns(), gap = 8;
    int w = (getWidth() - gap * (cols + 1)) / cols;
    return { gap + (i % cols) * (w + gap), gap + (i / cols) * (64 + gap), w, 64 };
}

int CueDeck::heightFor (int width) const
{
    int cols = jmax (1, width / 150);
    int rows = ((int) show.cues.size() + cols - 1) / cols;
    return 8 + rows * 72;
}

void CueDeck::paint (Graphics& g)
{
    for (int i = 0; i < (int) show.cues.size(); ++i)
    {
        auto& q = show.cues[(size_t) i];
        auto r = tile (i).toFloat();
        auto c = Colour (0xff000000 | parseHex (q.color));
        bool on = i == show.active;
        g.setColour (on ? c.withAlpha (0.28f).overlaidWith (Colour (0x00000000)) : Colour (0xff24262c));
        g.fillRoundedRectangle (r, 7);
        if (on)
        {
            g.setGradientFill (ColourGradient (c.withAlpha (0.45f), r.getX(), r.getY(), c.withAlpha (0.08f), r.getRight(), r.getBottom(), false));
            g.fillRoundedRectangle (r, 7);
        }
        g.setColour (c);
        g.fillRoundedRectangle (r.withWidth (5), 2.5f);
        g.setColour (on ? ui::lime : ui::edge);
        g.drawRoundedRectangle (r.reduced (0.5f), 7, on ? 2.0f : 1.0f);
        g.setColour (ui::dim);
        g.setFont (ui::font (11.5f));
        g.drawText (label ? label (i) : String (i + 1), r.reduced (14, 8).removeFromTop (14), Justification::left);
        g.setColour (on ? Colours::white : ui::text);
        g.setFont (ui::font (14.5f, true));
        g.drawFittedText (q.name, r.reduced (14, 8).withTrimmedTop (18).toNearestInt(), Justification::topLeft, 2);
    }
    if (show.cues.empty())
    {
        g.setColour (ui::dim);
        g.setFont (ui::font (14));
        g.drawText (u8 ("Sin escenas · usá ✦ Crear escenas o ＋ Capturar escena"), getLocalBounds(), Justification::centred);
    }
}

void CueDeck::mouseDown (const MouseEvent& e)
{
    for (int i = 0; i < (int) show.cues.size(); ++i)
        if (tile (i).contains (e.getPosition()) && onGo) return onGo (i);
}

// ================================================================ Lista de luminarias
FixtureList::FixtureList (Show& s) : show (s)
{
    list.setModel (this);
    list.setRowHeight (30);
    list.setColour (ListBox::backgroundColourId, Colours::transparentBlack);
    addAndMakeVisible (list);
}

void FixtureList::paintListBoxItem (int row, Graphics& g, int w, int h, bool)
{
    if (row < 0 || row >= (int) show.rig.size()) return;
    auto& f = show.rig[(size_t) row];
    bool on = show.sel.count (row) > 0;
    Rectangle<float> r (4, 2, (float) w - 8, (float) h - 4);
    g.setColour (on ? Colour (0xff2f3a22) : Colour (0xff202227));
    g.fillRoundedRectangle (r, 5);
    if (on) { g.setColour (ui::lime.withAlpha (0.6f)); g.drawRoundedRectangle (r, 5, 1); }
    g.setColour (ui::dim);
    g.setFont (Font (FontOptions (Font::getDefaultMonospacedFontName(), 12.0f, Font::plain)));
    g.drawText (String (f.u) + "." + String (f.a).paddedLeft ('0', 3), 12, 0, 52, h, Justification::centredLeft);
    g.setColour (on ? ui::lime : ui::text);
    g.setFont (ui::font (13.5f));
    g.drawText (f.name, 66, 0, w - 70, h, Justification::centredLeft, true);
}

void FixtureList::listBoxItemClicked (int row, const MouseEvent&)
{
    if (show.sel.count (row)) show.sel.erase (row); else show.sel.insert (row);
    list.repaint();
    if (onSelect) onSelect();
}

// ================================================================ Ventana principal
MainComponent::MainComponent()
{
    LookAndFeel::setDefaultLookAndFeel (&theme);
    PropertiesFile::Options o;
    o.applicationName = "G-Light"; o.filenameSuffix = ".settings"; o.folderName = "G-Light";
    o.osxLibrarySubFolder = "Application Support";
    props.setStorageParameters (o);

    auto setupLabel = [this] (Label& l, const String& t, float size, Colour c, bool bold = false) {
        l.setText (t, dontSendNotification); l.setFont (ui::font (size, bold)); l.setColour (Label::textColourId, c);
        addAndMakeVisible (l);
    };
    setupLabel (logo, u8 ("◢ G-LIGHT"), 18, ui::text, true);
    setupLabel (version, "STUDIO " + String (JUCE_APPLICATION_VERSION_STRING), 12, ui::dim);
    version.setJustificationType (Justification::centredRight);
    setupLabel (listCap, "LUMINARIAS", 11.5f, ui::dim, true);
    setupLabel (inspectorCap, "INSPECTOR", 11.5f, ui::dim, true);
    setupLabel (deckCap, u8 ("DIRECTO · ESCENAS"), 11.5f, ui::dim, true);
    setupLabel (title, "Manual", 16, ui::text, true);
    setupLabel (song, "", 12.5f, ui::dim);
    setupLabel (logLabel, "", 12.5f, ui::lime);
    setupLabel (hint, u8 ("Arrastrá para ubicar · tocá para seleccionar"), 12, ui::dim);
    setupLabel (hex, "#37B7FF", 14, ui::text, true);
    setupLabel (intensityLabel, "Intensidad", 12.5f, ui::dim);
    setupLabel (status, u8 ("● Simulación"), 13, ui::dim, true);
    setupLabel (signal, "", 12, ui::dim);
    setupLabel (masterLabel, "Master", 13, ui::text);
    setupLabel (percent, "100%", 13, ui::text);
    logLabel.setJustificationType (Justification::centredRight);
    signal.setJustificationType (Justification::centredRight);

    for (auto* b : { &bNew, &bOpen, &bSave, &bPatch, &bQxf, &bWizard, &bMidi, &bQlc, &bOut, &bAll, &bNone, &bRemove, &bTap,
                     &bRecord, &bListen, &bExport, &bLearn, &bRoutes, &bDelete, &bBlack, &bStop })
        addAndMakeVisible (b);
    bWizard.setColour (TextButton::textColourOffId, ui::lime);
    bStop.setColour (TextButton::buttonColourId, Colour (0xff4a2424));
    bBlack.setClickingTogglesState (false);

    addAndMakeVisible (fixtures);
    addAndMakeVisible (stage);
    addAndMakeVisible (wheel);
    deckView.setViewedComponent (&deck, false);
    deckView.setScrollBarsShown (true, false);
    addAndMakeVisible (deckView);
    channelView.setViewedComponent (&channelBox, false);
    channelView.setScrollBarsShown (true, false);
    addAndMakeVisible (channelView);

    bpm.setSliderStyle (Slider::IncDecButtons);
    bpm.setRange (30, 300, 1);
    bpm.setTextBoxStyle (Slider::TextBoxLeft, false, 52, 26);
    bpm.setTextValueSuffix (" BPM");
    bpm.setValue (show.bpm, dontSendNotification);
    bpm.onValueChange = [this] { setBpm (bpm.getValue()); };
    addAndMakeVisible (bpm);

    intensity.setSliderStyle (Slider::LinearHorizontal);
    intensity.setTextBoxStyle (Slider::TextBoxRight, false, 44, 22);
    intensity.setRange (0, 255, 1);
    intensity.setValue (190, dontSendNotification);
    intensity.textFromValueFunction = [] (double v) { return String (roundToInt (v / 2.55)) + "%"; };
    intensity.onValueChange = [this] { show.edit (picked.getARGB() & 0xffffff, intensity.getValue()); edited(); };
    addAndMakeVisible (intensity);

    master.setSliderStyle (Slider::LinearHorizontal);
    master.setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
    master.setRange (0, 100, 1);
    master.setValue (100, dontSendNotification);
    master.onValueChange = [this] {
        { const ScopedLock sl (show.lock); show.master = master.getValue(); }
        percent.setText (String (roundToInt (master.getValue())) + "%", dontSendNotification);
    };
    addAndMakeVisible (master);

    wheel.onPick = [this] (Colour c) {
        picked = c;
        hex.setText (hexOf (c).toUpperCase(), dontSendNotification);
        show.edit (c.getARGB() & 0xffffff, intensity.getValue());
        edited();
    };
    fixtures.onSelect = stage.onSelect = [this] { selectionChanged(); };
    stage.onMoved = [this] { dirty = true; };
    deck.onGo = [this] (int i) { show.go (i); refreshDeck(); };
    deck.label = [this] (int i) {
        String key = u8 ("—");
        for (auto& [k, t] : show.bindings) if (t.cue == i) { key = k; break; }
        return String (i + 1).paddedLeft ('0', 2) + "   " + key;
    };

    bNew.onClick = [this] { newProject(); };
    bOpen.onClick = [this] { openFile(); };
    bSave.onClick = [this] {
        PopupMenu m;
        m.addItem (1, "Guardar", true);
        m.addItem (2, u8 ("Guardar como…"));
        m.addItem (3, u8 ("Guardar escena activa…"));
        m.showMenuAsync (PopupMenu::Options().withTargetComponent (&bSave), [this] (int r) {
            if (r == 1) save (false); else if (r == 2) save (true); else if (r == 3) exportScene();
        });
    };
    bPatch.onClick = [this] { patchDialog(); };
    bQxf.onClick = [this] { qxfDialog(); };
    bWizard.onClick = [this] { wizardDialog(); };
    bMidi.onClick = [this] { midiDialog(); };
    bQlc.onClick = [this] { qlcMenu(); };
    bOut.onClick = [this] { outputDialog(); };
    bAll.onClick = [this] { show.sel.clear(); for (int i = 0; i < (int) show.rig.size(); ++i) show.sel.insert (i); selectionChanged(); };
    bNone.onClick = [this] { show.sel.clear(); selectionChanged(); };
    bRemove.onClick = [this] { removeFixtures(); };
    bTap.onClick = [this] { tap(); };
    bRecord.onClick = [this] { recordScene(); };
    bListen.onClick = [this] { captureArtNet(); };
    bExport.onClick = [this] { exportScene(); };
    bLearn.onClick = [this] { learnDialog(); };
    bRoutes.onClick = [this] { routesDialog(); };
    bDelete.onClick = [this] { deleteScene(); };
    bBlack.onClick = [this] { toggleBlackout(); };
    bStop.onClick = [this] { show.stop(); refreshDeck(); edited(); };

    addChildComponent (remotePanel);
    remotePanel.addAndMakeVisible (remoteState);
    remotePanel.addAndMakeVisible (bArm);
    remotePanel.addAndMakeVisible (bUnlink);
    remotePanel.addAndMakeVisible (remoteBox);
    remoteState.setFont (ui::font (12.5f));
    remoteState.setColour (Label::textColourId, ui::dim);
    bArm.onClick = [this] {
        if (control) return armControl (false);
        if (widgets.empty() || engine.emitting())
            return info ("QLC+", u8 ("Esperá la carga de botones y desactivá la salida DMX local."));
        confirm ("QLC+", u8 ("Los botones QLC+ y sus asignaciones MIDI controlarán la consola real. Evitá asignar dos veces la misma nota en QLC+ y G-Light. ¿Habilitar?"),
                 "Habilitar", [this] { armControl (true); });
    };
    bUnlink.onClick = [this] { disconnectQlc(); };

    mapper.bindings = &show.bindings;
    mapper.fire = [this] (const Target& t) { fire (t); };
    mapper.master = [this] (int v) { master.setValue (v); };
    mapper.bpm = [this] (int b) { setBpm (b); };
    mapper.signal = [this] (const String& s) { signal.setText (s, dontSendNotification); };
    mapper.learned = [this] (const String& id) { log ("Asignado " + id); dirty = true; deck.repaint(); };

    show.changed = [this] { dirty = true; };
    bool restored = false;
    if (autosaveFile().existsAsFile())
    {
        try { show.load (fromJson (JSON::parse (autosaveFile().loadFileAsString()))); restored = true; log (u8 ("Sesión anterior recuperada")); }
        catch (const Error&) {}
    }
    if (! restored) show.demo();
    setBpm (show.bpm);
    currentFile = File (settings().getValue ("lastFile"));
    if (! currentFile.existsAsFile()) currentFile = File();

    midiPorts = StringArray::fromLines (settings().getValue ("midiPorts"));
    midiPorts.removeEmptyStrings();
    mapper.clockPort = settings().getValue ("clockPort");
    openMidiPorts();
    midiWatch = MidiDeviceListConnection::make ([this] { openMidiPorts(); });

    setWantsKeyboardFocus (true);
    selectionChanged();
    refreshDeck();
    setSize (1280, 760);
    startTimerHz (30);
}

MainComponent::~MainComponent()
{
    stopTimer();
    qlc.reset();
    inputs.clear();
    saveAutosave();
    engine.setOutput ({});
    LookAndFeel::setDefaultLookAndFeel (nullptr);
}

PropertiesFile& MainComponent::settings() { return *props.getUserSettings(); }

File MainComponent::autosaveFile() const
{
    return File::getSpecialLocation (File::userApplicationDataDirectory).getChildFile ("G-Light").getChildFile ("autosave.json");
}

void MainComponent::saveAutosave()
{
    auto f = autosaveFile();
    f.getParentDirectory().createDirectory();
    auto tmp = f.getSiblingFile ("autosave.tmp");
    if (tmp.replaceWithText (JSON::toString (toJson (show.project()), true))) tmp.moveFileTo (f);
    dirty = false;
    lastSave = Time::getMillisecondCounterHiRes();
}

void MainComponent::paint (Graphics& g)
{
    g.fillAll (ui::bg);
    auto r = getLocalBounds();
    g.setColour (ui::bar);
    g.fillRect (r.removeFromTop (52));
    g.fillRect (r.removeFromBottom (54));
    g.setColour (ui::line);
    g.drawHorizontalLine (52, 0, (float) getWidth());
    g.drawHorizontalLine (getHeight() - 54, 0, (float) getWidth());
    for (auto* c : { (Component*) &fixtures, (Component*) &channelView })
        ignoreUnused (c);
    g.setColour (ui::panel);
    g.fillRect (listCap.getBounds().getUnion (bRemove.getBounds()).expanded (10, 8));
    g.fillRect (inspectorCap.getBounds().getUnion (bRecord.getBounds()).expanded (10, 8));
    g.fillRect (deckCap.getBounds().getUnion (deckView.getBounds()).expanded (10, 6));
    if (remotePanel.isVisible()) { g.setColour (Colour (0xff1a2216)); g.fillRect (remotePanel.getBounds()); }
}

void MainComponent::resized()
{
    auto r = getLocalBounds();
    auto head = r.removeFromTop (52).reduced (12, 9);
    logo.setBounds (head.removeFromLeft (122));
    version.setBounds (head.removeFromRight (110));
    for (auto* b : { &bNew, &bOpen, &bSave, &bPatch, &bQxf, &bWizard, &bMidi, &bQlc, &bOut })
    {
        int w = jlimit (62, 130, b->getBestWidthForHeight (34) + 14);
        b->setBounds (head.removeFromLeft (w));
        head.removeFromLeft (6);
    }
    if (remotePanel.isVisible())
    {
        remotePanel.setBounds (r.removeFromTop (48));
        layoutRemote();
    }
    auto foot = r.removeFromBottom (54).reduced (12, 10);
    status.setBounds (foot.removeFromLeft (260));
    bStop.setBounds (foot.removeFromRight (96)); foot.removeFromRight (8);
    bBlack.setBounds (foot.removeFromRight (104)); foot.removeFromRight (12);
    percent.setBounds (foot.removeFromRight (46));
    master.setBounds (foot.removeFromRight (jmin (260, foot.getWidth() / 3)));
    masterLabel.setBounds (foot.removeFromRight (56));
    signal.setBounds (foot);

    r.reduce (10, 8);
    auto deckArea = r.removeFromBottom (jlimit (170, 260, r.getHeight() / 3));
    r.removeFromBottom (10);
    auto deckRow = deckArea.removeFromTop (34);
    deckCap.setBounds (deckRow.removeFromLeft (150));
    for (auto* b : { &bDelete, &bRoutes, &bLearn, &bExport, &bListen })
    {
        b->setBounds (deckRow.removeFromRight (b->getBestWidthForHeight (30) + 16).reduced (0, 2));
        deckRow.removeFromRight (6);
    }
    deckView.setBounds (deckArea.withTrimmedTop (4));

    int side = getWidth() < 1150 ? 190 : 220;
    auto left = r.removeFromLeft (side);
    r.removeFromLeft (14);
    auto right = r.removeFromRight (side + 30);
    r.removeFromRight (14);

    listCap.setBounds (left.removeFromTop (22));
    auto sel = left.removeFromTop (32);
    bAll.setBounds (sel.removeFromLeft (sel.getWidth() / 2 - 3));
    bNone.setBounds (sel.removeFromRight (sel.getWidth() - 6));
    bRemove.setBounds (left.removeFromBottom (32));
    left.removeFromBottom (6);
    fixtures.setBounds (left.withTrimmedTop (6));

    auto top = r.removeFromTop (34);
    title.setBounds (top.removeFromLeft (jmax (120, top.getWidth() / 3)));
    bTap.setBounds (top.removeFromRight (56));
    top.removeFromRight (6);
    bpm.setBounds (top.removeFromRight (150));
    song.setBounds (top);
    auto bottom = r.removeFromBottom (24);
    hint.setBounds (bottom.removeFromLeft (bottom.getWidth() / 2));
    logLabel.setBounds (bottom);
    stage.setBounds (r.reduced (0, 4));

    inspectorCap.setBounds (right.removeFromTop (22));
    auto wheelSize = jmin (right.getWidth() - 40, 170);
    wheel.setBounds (right.removeFromTop (wheelSize + 8).withSizeKeepingCentre (wheelSize, wheelSize));
    hex.setBounds (right.removeFromTop (26));
    intensityLabel.setBounds (right.removeFromTop (20));
    intensity.setBounds (right.removeFromTop (30));
    bRecord.setBounds (right.removeFromBottom (36));
    right.removeFromBottom (6);
    channelView.setBounds (right.withTrimmedTop (6));
    rebuildChannels();
    refreshDeck();
}

void MainComponent::layoutRemote()
{
    auto r = remotePanel.getLocalBounds().reduced (12, 8);
    remoteState.setBounds (r.removeFromLeft (230));
    bUnlink.setBounds (r.removeFromRight (110)); r.removeFromRight (6);
    bArm.setBounds (r.removeFromRight (140)); r.removeFromRight (12);
    remoteBox.setBounds (r);
    int x = 0;
    for (auto* b : remoteButtons)
    {
        int w = jlimit (70, 170, b->getBestWidthForHeight (32) + 16);
        b->setBounds (x, 0, w, r.getHeight());
        x += w + 6;
        b->setVisible (x <= r.getWidth());
    }
}

void MainComponent::refreshDeck()
{
    int w = deckView.getWidth() - deckView.getScrollBarThickness();
    deck.setSize (jmax (1, w), jmax (deckView.getHeight(), deck.heightFor (w)));
    deck.repaint();
    lastActive = show.active;
    lastCueCount = show.cues.size();
    title.setText (show.active >= 0 && show.active < (int) show.cues.size() ? show.cues[(size_t) show.active].name : String ("Manual"), dontSendNotification);
}

void MainComponent::rebuildChannels()
{
    channelSliders.clear();
    channelLabels.clear();
    int w = channelView.getWidth() - channelView.getScrollBarThickness() - 4;
    if (show.sel.size() != 1 || w < 40) { channelBox.setSize (jmax (1, w), 1); return; }
    int i = *show.sel.begin();
    if (i >= (int) show.rig.size()) return;
    auto& f = show.rig[(size_t) i];
    Frame now = show.snapshot();
    int y = 0;
    for (int j = 0; j < f.ch.length(); ++j)
    {
        auto c = f.ch[j];
        auto* l = channelLabels.add (new Label ({}, String (f.a + j).paddedLeft ('0', 3) + "  " + (c == 'X' ? String ("Auxiliar") : String::charToString (c))));
        l->setFont (ui::font (12)); l->setColour (Label::textColourId, ui::dim);
        l->setBounds (0, y, w, 18);
        channelBox.addAndMakeVisible (l);
        auto* s = channelSliders.add (new Slider (Slider::LinearHorizontal, Slider::TextBoxRight));
        s->setRange (0, 255, 1);
        s->setTextBoxStyle (Slider::TextBoxRight, false, 40, 20);
        if ((size_t) i < now.size() && (size_t) j < now[(size_t) i].size()) s->setValue (now[(size_t) i][(size_t) j], dontSendNotification);
        s->onValueChange = [this, i, j, s] { show.setChannel (i, j, (int) s->getValue()); edited(); };
        s->setBounds (0, y + 18, w, 24);
        channelBox.addAndMakeVisible (s);
        y += 46;
    }
    channelBox.setSize (w, y);
}

void MainComponent::selectionChanged()
{
    fixtures.refresh();
    inspectorCap.setText (u8 ("INSPECTOR · ") + String ((int) show.sel.size()) + " luces", dontSendNotification);
    rebuildChannels();
    stage.repaint();
}

void MainComponent::edited()
{
    dirty = true;
    if (show.active != lastActive) refreshDeck();
}

void MainComponent::timerCallback()
{
    stage.repaint();
    if (show.active != lastActive || show.cues.size() != lastCueCount) refreshDeck();
    song.setText (String ((int) show.rig.size()) + u8 (" FX  ·  ") + String ((int) [this] { std::set<int> u; for (auto& f : show.rig) u.insert (f.u); return u.size(); }()) + " U", dontSendNotification);
    auto cfg = engine.output();
    auto problem = engine.problem();
    if (problem.isNotEmpty()) { status.setText (u8 ("⚠ ") + problem, dontSendNotification); status.setColour (Label::textColourId, ui::red); }
    else if (cfg.mode != OutputConfig::off) { status.setText (u8 ("● ") + cfg.describe(), dontSendNotification); status.setColour (Label::textColourId, ui::lime); }
    else { status.setText (u8 ("● Simulación"), dontSendNotification); status.setColour (Label::textColourId, ui::dim); }
    bBlack.setToggleState (show.black, dontSendNotification);
    bOut.setToggleState (cfg.mode != OutputConfig::off, dontSendNotification);

    if (! channelSliders.isEmpty() && show.sel.size() == 1)
    {
        int i = *show.sel.begin();
        Frame now = show.snapshot();
        for (int j = 0; j < channelSliders.size(); ++j)
            if (! channelSliders[j]->isMouseButtonDown() && (size_t) i < now.size() && (size_t) j < now[(size_t) i].size())
                channelSliders[j]->setValue (now[(size_t) i][(size_t) j], dontSendNotification);
    }
    if (dirty && Time::getMillisecondCounterHiRes() - lastSave > 2000) saveAutosave();
}

bool MainComponent::keyPressed (const KeyPress& k)
{
    if (k == KeyPress ('s', ModifierKeys::commandModifier, 0)) { save (false); return true; }
    if (k == KeyPress ('s', ModifierKeys::commandModifier | ModifierKeys::shiftModifier, 0)) { save (true); return true; }
    if (k == KeyPress ('o', ModifierKeys::commandModifier, 0)) { openFile(); return true; }
    return false;
}

void MainComponent::filesDropped (const StringArray& files, int, int)
{
    if (! files.isEmpty()) openPath (File (files[0]));
}

void MainComponent::log (const String& s) { logLabel.setText (s, dontSendNotification); }

bool MainComponent::locked()
{
    if (! engine.emitting()) return false;
    info (u8 ("Salida activa"), u8 ("Desactivá la salida DMX antes de cambiar el montaje."));
    return true;
}

void MainComponent::fire (const Target& t)
{
    if (t.cue >= 0) { show.go (t.cue); refreshDeck(); }
    else if (t.action == "bo") toggleBlackout();
    else if (t.action == "stop") bStop.triggerClick();
    else if (t.action == "tap") tap();
    else if (t.action.startsWith ("qlc:")) remoteTrigger (t.action);
}

void MainComponent::toggleBlackout()
{
    { const ScopedLock sl (show.lock); show.black = ! show.black; }
    bBlack.setToggleState (show.black, dontSendNotification);
}

void MainComponent::tap()
{
    auto n = Time::getMillisecondCounterHiRes(), dt = n - lastTap;
    if (dt >= 200 && dt <= 2000) setBpm (std::round (60000 / dt));
    lastTap = n;
}

void MainComponent::setBpm (double v)
{
    v = jlimit (30.0, 300.0, v);
    { const ScopedLock sl (show.lock); if (show.bpm != v) dirty = true; show.bpm = v; }
    bpm.setValue (v, dontSendNotification);
}

// ---------------------------------------------------------------- Archivos
void MainComponent::newProject()
{
    if (locked()) return;
    auto go = [this] { show.clear(); currentFile = File(); settings().setValue ("lastFile", ""); selectionChanged(); refreshDeck(); patchDialog(); };
    if (show.cues.empty()) return go();
    confirm ("Nuevo proyecto", u8 ("Se descartan el patch, las escenas y el mapa MIDI actuales. Guardá antes si los necesitás."), "Descartar", go);
}

void MainComponent::openFile()
{
    chooser = std::make_unique<FileChooser> ("Abrir proyecto G-Light, escena o workspace QLC+",
                                             currentFile.existsAsFile() ? currentFile.getParentDirectory() : File::getSpecialLocation (File::userDocumentsDirectory),
                                             "*.json;*.glscene;*.qxw");
    chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc) {
        auto f = fc.getResult();
        if (f.existsAsFile()) openPath (f);
    });
}

void MainComponent::openPath (const File& file)
{
    Project p;
    try
    {
        auto raw = file.loadFileAsString();
        if (raw.trimStart().startsWith ("<")) p = fromQLC (raw);
        else p = fromJson (JSON::parse (raw));
    }
    catch (const Error& e) { return info ("No se pudo abrir", e.text()); }

    if (p.sceneOnly && show.samePatch (p.rig))
    {
        show.merge (p);
        refreshDeck();
        return log (u8 ("Escena agregada al banco"));
    }
    if (locked()) return;
    auto summary = String ((int) p.rig.size()) + u8 (" luminarias · ") + String ((int) p.cues.size()) + u8 (" escenas · ")
                 + String ((int) p.bindings.size()) + " asignaciones MIDI.\n" + (p.report.isNotEmpty() ? p.report + "\n" : String())
                 + u8 ("¿Reemplazar el proyecto actual?");
    confirm (file.getFileName(), summary, "Reemplazar", [this, p, file] {
        loadProject (p, file.getFileName());
        if (file.hasFileExtension ("json") && ! p.sceneOnly) { currentFile = file; settings().setValue ("lastFile", file.getFullPathName()); }
    });
}

void MainComponent::loadProject (const Project& p, const String& source)
{
    if (control) armControl (false);
    show.load (p);
    mapper.learn.reset();
    mapper.held.clear();
    setBpm (p.bpm);
    selectionChanged();
    refreshDeck();
    dirty = true;
    log ("Abierto " + source);
}

void MainComponent::save (bool as)
{
    auto write = [this] (File f) {
        if (! f.hasFileExtension ("json")) f = f.withFileExtension ("json");
        if (! f.replaceWithText (JSON::toString (toJson (show.project()), true))) return info ("Guardar", "No se pudo escribir " + f.getFullPathName());
        currentFile = f;
        settings().setValue ("lastFile", f.getFullPathName());
        log ("Guardado " + f.getFileName());
    };
    if (! as && currentFile != File()) return write (currentFile);
    chooser = std::make_unique<FileChooser> ("Guardar proyecto",
                                             currentFile != File() ? currentFile : File::getSpecialLocation (File::userDocumentsDirectory).getChildFile ("G-Light.json"),
                                             "*.json");
    chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::warnAboutOverwriting,
                          [write] (const FileChooser& fc) { if (fc.getResult() != File()) write (fc.getResult()); });
}

void MainComponent::exportScene()
{
    if (show.active < 0) return info ("Guardar escena", u8 ("Activá la escena que querés guardar."));
    Project p;
    p.rig = show.rig; p.cues = { show.cues[(size_t) show.active] }; p.sceneOnly = true; p.bpm = show.bpm;
    auto name = File::createLegalFileName (p.cues[0].name) + ".glscene";
    chooser = std::make_unique<FileChooser> ("Guardar escena", File::getSpecialLocation (File::userDocumentsDirectory).getChildFile (name), "*.glscene");
    chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::warnAboutOverwriting,
                          [this, p] (const FileChooser& fc) {
                              auto f = fc.getResult();
                              if (f == File()) return;
                              if (! f.hasFileExtension ("glscene")) f = f.withFileExtension ("glscene");
                              if (f.replaceWithText (JSON::toString (toJson (p), true))) log ("Escena guardada " + f.getFileName());
                          });
}

// ---------------------------------------------------------------- Patch
void MainComponent::patchDialog()
{
    if (locked()) return;
    form (u8 ("Añadir luminarias"),
          u8 ("D intensidad · RGB colores · W blanco · X auxiliar manual.\nVerificá el orden de canales en el manual de la luminaria."),
          { { "model", "Nombre", "PAR", {} },
            { "mode", "Perfil", "DRGBW", { "RGB", "RGBW", "DRGB", "DRGBW", "DRGBWXXX", "D", "GRB", "Personalizado" } },
            { "map", "Orden personalizado", "DRGBWXXX", {} },
            { "u", u8 ("Universo (desde 0)"), "0", {} },
            { "a", u8 ("Dirección inicial (desde 1)"), String (show.nextAddress (0)), {} },
            { "n", "Cantidad", "1", {} } },
          { u8 ("Añadir"), "Cancelar" },
          [this] (int r, const Values& v) {
              if (r != 1) return;
              int u, a, n;
              if (! parseInt (v.at ("u"), u, 0, 32767) || ! parseInt (v.at ("a"), a, 1, 512) || ! parseInt (v.at ("n"), n, 1, 128))
                  return info ("Patch", u8 ("Revisá universo, dirección (1–512) y cantidad (1–128)."));
              auto map = v.at ("mode") == "Personalizado" ? v.at ("map").toUpperCase() : v.at ("mode");
              try { show.add (v.at ("model").isNotEmpty() ? v.at ("model") : String ("PAR"), map, u, a, n); }
              catch (const Error& e) { return info ("Patch", e.text()); }
              selectionChanged(); refreshDeck(); edited();
          });
}

void MainComponent::qxfDialog()
{
    if (locked()) return;
    chooser = std::make_unique<FileChooser> ("Perfil QLC+ (QXF)", File::getSpecialLocation (File::userDocumentsDirectory), "*.qxf");
    chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc) {
        auto file = fc.getResult();
        if (! file.existsAsFile()) return;
        auto profile = std::make_shared<QxfProfile>();
        try { *profile = parseQxf (file.loadFileAsString()); }
        catch (const Error& e) { return info ("Perfil QXF", e.text()); }
        StringArray modes;
        for (auto& m : profile->modes) modes.add (m.name);
        auto describe = [profile] (int i) {
            auto& m = profile->modes[(size_t) jlimit (0, (int) profile->modes.size() - 1, i)];
            String s = profile->name + "\n";
            for (int k = 0; k < m.channels.size(); ++k) s << (k + 1) << " " << m.channels[k] << (k + 1 < m.channels.size() ? u8 (" · ") : "");
            return s + u8 ("\nX es manual y parte de cero. Verificá obturador, movimiento y funciones especiales.");
        };
        form ("Importar perfil QXF", describe (0),
              { { "mode", "Modo", modes[0], modes }, { "order", u8 ("Orden confirmado · D RGB W o X"), profile->modes[0].order, {} },
                { "u", "Universo", "0", {} }, { "a", u8 ("Dirección"), String (show.nextAddress (0)), {} }, { "n", "Cantidad", "1", {} } },
              { u8 ("Añadir modo revisado"), "Cancelar" },
              [this, profile] (int r, const Values& v) {
                  if (r != 1) return;
                  int idx = modesIndex (*profile, v.at ("mode"));
                  auto& m = profile->modes[(size_t) idx];
                  int u, a, n;
                  auto order = v.at ("order").toUpperCase().removeCharacters (" ");
                  if (! m.contiguous) return info ("Perfil QXF", u8 ("Ese modo tiene canales salteados; no se puede añadir."));
                  if (order.length() != m.channels.size() || ! parseInt (v.at ("u"), u, 0, 32767) || ! parseInt (v.at ("a"), a, 1, 512) || ! parseInt (v.at ("n"), n, 1, 128))
                      return info ("Perfil QXF", u8 ("Revisá orden y cantidad."));
                  try { show.add (profile->name, order, u, a, n); }
                  catch (const Error& e) { return info ("Perfil QXF", e.text()); }
                  selectionChanged(); refreshDeck(); edited();
              },
              {},
              [profile, describe] (AlertWindow& w) {
                  auto* combo = w.getComboBoxComponent ("mode");
                  auto* order = w.getTextEditor ("order");
                  combo->onChange = [&w, combo, order, profile, describe] {
                      int i = jmax (0, combo->getSelectedItemIndex());
                      order->setText (profile->modes[(size_t) i].order);
                      w.setMessage (describe (i));
                  };
              });
    });
}

int modesIndex (const QxfProfile& p, const String& name)
{
    for (size_t i = 0; i < p.modes.size(); ++i) if (p.modes[i].name == name) return (int) i;
    return 0;
}

void MainComponent::removeFixtures()
{
    if (show.sel.empty() || locked()) return;
    confirm (u8 ("Retirar luminarias"), u8 ("¿Retirar ") + String ((int) show.sel.size()) + u8 (" luces? Las escenas se conservan para el resto del patch."), "Retirar",
             [this] { show.removeSelected(); selectionChanged(); refreshDeck(); edited(); });
}

// ---------------------------------------------------------------- Escenas
void MainComponent::wizardDialog()
{
    if (show.sel.empty()) return info ("Asistente de escenas", u8 ("Seleccioná luminarias primero."));
    StringArray pals;
    for (auto& [k, v] : palettes()) pals.add (k);
    form ("Asistente de escenas", String ((int) show.sel.size()) + u8 (" luces · las demás conservan su estado actual.\nOla reparte los colores, Respirar alterna intensidad, Barrido mueve el acento y Fijo toma el primer color."),
          { { "pal", "Paleta", pals[0], pals }, { "pattern", u8 ("Patrón"), "Ola", { "Ola", "Respirar", "Barrido", "Fijo" } },
            { "lev", "Intensidad (%)", "70", {} }, { "beats", "Pulsos por paso", "4", {} }, { "fade", "Fundido (%)", "85", {} } },
          { "Crear sin activar", "Cancelar" },
          [this] (int r, const Values& v) {
              if (r != 1) return;
              double lev, beats, fade;
              if (! parseNum (v.at ("lev"), lev, 0, 100) || ! parseNum (v.at ("beats"), beats, 0.25, 128) || ! parseNum (v.at ("fade"), fade, 0, 100))
                  return info ("Asistente", u8 ("Revisá porcentajes y pulsos (0,25–128)."));
              auto pal = palettes().count (v.at ("pal")) ? palettes().at (v.at ("pal")) : palettes().begin()->second;
              show.create (v.at ("pal") + u8 (" · ") + v.at ("pattern"), pal, lev * 2.55, beats, fade / 100, v.at ("pattern"));
              refreshDeck(); edited();
          });
}

void MainComponent::recordScene()
{
    form ("Capturar escena", u8 ("Guarda el estado actual (antes del master y blackout) como una escena nueva."),
          { { "name", "Nombre", "Escena " + String ((int) show.cues.size() + 1), {} } }, { "Capturar", "Cancelar" },
          [this] (int r, const Values& v) {
              if (r != 1 || v.at ("name").isEmpty()) return;
              show.record (v.at ("name"), hexOf (picked));
              refreshDeck(); edited();
          });
}

void MainComponent::deleteScene()
{
    if (show.active < 0) return info ("Eliminar", u8 ("Activá la escena que querés eliminar."));
    confirm ("Eliminar escena", u8 ("¿Eliminar «") + show.cues[(size_t) show.active].name + u8 ("» y sus asignaciones MIDI?"), "Eliminar",
             [this] { show.deleteActive(); refreshDeck(); edited(); });
}

void MainComponent::captureArtNet()
{
    if (capturing) return;
    if (engine.emitting() || control || show.rig.empty())
        return info ("Capturar Art-Net", u8 ("Desactivá las salidas y prepará el patch primero."));
    std::map<int, int> required;
    for (auto& f : show.rig) required[f.u] = jmax (required[f.u], f.a + f.ch.length() - 1);
    auto rig = show.rig;
    capturing = true;
    bListen.setButtonText (u8 ("Escuchando 5 s…"));
    bListen.setEnabled (false);
    Thread::launch ([sp = Component::SafePointer<MainComponent> (this), required, rig] {
        auto result = capture (required);
        MessageManager::callAsync ([sp, result, rig] {
            if (sp == nullptr) return;
            auto& self = *sp;
            self.capturing = false;
            self.bListen.setButtonText ("Capturar Art-Net");
            self.bListen.setEnabled (true);
            if (result.error.isNotEmpty()) return info ("Capturar Art-Net", result.error);
            if (! self.show.samePatch (rig) || self.engine.emitting() || self.control)
                return info ("Capturar Art-Net", u8 ("Cambió la configuración. Repetí la captura."));
            form ("Capturar Art-Net", "Fuente " + result.source + u8 (" · se guarda en el banco sin activar."),
                  { { "name", "Nombre", "Captura " + String ((int) self.show.cues.size() + 1), {} } }, { "Guardar", "Cancelar" },
                  [sp, result, rig] (int r, const Values& v) {
                      if (sp == nullptr || r != 1 || v.at ("name").isEmpty() || ! sp->show.samePatch (rig)) return;
                      Cue q;
                      q.name = v.at ("name"); q.color = "#25c2a5"; q.beats = 1; q.fade = 0;
                      Frame f;
                      for (auto& fx : rig)
                      {
                          auto& src = result.frames.at (fx.u);
                          f.emplace_back (src.begin() + fx.a - 1, src.begin() + fx.a - 1 + fx.ch.length());
                      }
                      q.frames = { f };
                      sp->show.addCue (q);
                      sp->refreshDeck(); sp->edited();
                  });
        });
    });
}

// ---------------------------------------------------------------- MIDI
struct MidiPicker : public Component
{
    MidiPicker (const StringArray& selected, const String& clockPort)
    {
        devices = MidiInput::getAvailableDevices();
        clock.addItem ("Tempo manual", 1);
        for (int i = 0; i < devices.size(); ++i)
        {
            auto* t = toggles.add (new ToggleButton (devices[i].name));
            t->setToggleState (selected.contains (devices[i].identifier), dontSendNotification);
            addAndMakeVisible (t);
            clock.addItem (devices[i].name, i + 2);
            if (devices[i].identifier == clockPort) clock.setSelectedId (i + 2, dontSendNotification);
        }
        if (clock.getSelectedId() == 0) clock.setSelectedId (1, dontSendNotification);
        label.setText ("Fuente de reloj (BPM)", dontSendNotification);
        empty.setText (u8 ("No hay entradas MIDI. Conectá el controlador o abrí GLoop/rtpMIDI y volvé a abrir este diálogo."), dontSendNotification);
        empty.setVisible (devices.isEmpty());
        addAndMakeVisible (empty);
        addAndMakeVisible (label);
        addAndMakeVisible (clock);
        setSize (420, jmax (1, devices.size()) * 28 + 70);
    }
    void resized() override
    {
        auto r = getLocalBounds();
        if (devices.isEmpty()) empty.setBounds (r.removeFromTop (28));
        for (auto* t : toggles) t->setBounds (r.removeFromTop (28));
        r.removeFromTop (8);
        label.setBounds (r.removeFromTop (20));
        clock.setBounds (r.removeFromTop (28));
    }
    Array<MidiDeviceInfo> devices;
    OwnedArray<ToggleButton> toggles;
    ComboBox clock;
    Label label, empty;
};

void MainComponent::midiDialog()
{
    auto picker = std::make_shared<MidiPicker> (midiPorts, mapper.clockPort);
    form ("Entradas MIDI", u8 ("Elegí uno o varios puertos. Comparten el mismo mapa; usá canales distintos para separar controladores. La selección se recuerda y se reconecta sola."),
          {}, { "Aplicar", "Cancelar" },
          [this, picker] (int r, const Values&) {
              if (r != 1) return;
              StringArray ids;
              for (int i = 0; i < picker->devices.size(); ++i)
                  if (picker->toggles[i]->getToggleState()) ids.add (picker->devices[i].identifier);
              int c = picker->clock.getSelectedId();
              String clockId = c >= 2 ? picker->devices[c - 2].identifier : String();
              if (clockId.isNotEmpty() && ! ids.contains (clockId))
                  return info ("MIDI", u8 ("Seleccioná también el puerto de reloj en la lista de entradas."));
              midiPorts = ids;
              mapper.clockPort = clockId;
              mapper.clock.clear();
              settings().setValue ("midiPorts", ids.joinIntoString ("\n"));
              settings().setValue ("clockPort", clockId);
              openMidiPorts();
          },
          picker);
}

void MainComponent::openMidiPorts()
{
    inputs.clear();
    mapper.held.clear();
    for (auto& d : MidiInput::getAvailableDevices())
        if (midiPorts.contains (d.identifier))
            if (auto in = MidiInput::openDevice (d.identifier, this))
            {
                in->start();
                inputs.push_back (std::move (in));
            }
    bMidi.setButtonText (inputs.empty() ? String ("MIDI") : u8 ("MIDI · ") + String ((int) inputs.size()));
}

void MainComponent::handleIncomingMidiMessage (MidiInput* source, const MidiMessage& m)
{
    if (m.isSysEx() || source == nullptr) return;
    std::vector<uint8> bytes (m.getRawData(), m.getRawData() + m.getRawDataSize());
    auto id = source->getIdentifier();
    auto t = Time::getMillisecondCounterHiRes();
    MessageManager::callAsync ([sp = Component::SafePointer<MainComponent> (this), bytes, id, t] {
        if (sp != nullptr) sp->midiIn (bytes, id, t);
    });
}

void MainComponent::midiIn (const std::vector<uint8>& d, const String& source, double t)
{
    mapper.handle (d.data(), (int) d.size(), source, t);
}

static String targetName (const Show& show, const std::vector<QlcWidget>& widgets, const Target& t)
{
    if (t.cue >= 0) return t.cue < (int) show.cues.size() ? show.cues[(size_t) t.cue].name : "Escena " + String (t.cue + 1);
    if (t.action == "master") return "Master";
    if (t.action == "bo") return "Blackout";
    if (t.action == "stop") return "STOP";
    if (t.action == "tap") return "Tap";
    for (auto& w : widgets) if (w.key == t.action) return u8 ("QLC+ · ") + w.caption;
    return t.action.startsWith ("qlc:") ? u8 ("QLC+ (sin conectar)") : t.action;
}

void MainComponent::learnDialog()
{
    auto targets = std::make_shared<std::vector<Target>>();
    for (int i = 0; i < (int) show.cues.size(); ++i) targets->push_back ({ i, {} });
    for (auto a : { "master", "bo", "stop", "tap" }) targets->push_back ({ -1, a });
    for (auto& w : widgets) targets->push_back ({ -1, w.key });
    StringArray names;
    for (size_t i = 0; i < targets->size(); ++i) names.add (String ((int) i + 1).paddedLeft ('0', 2) + u8 (" · ") + targetName (show, widgets, (*targets)[i]));
    form ("Aprender MIDI", u8 ("Elegí el destino y tocá «Esperar mensaje». Después enviá una nota, CC o Program Change.\nMaster requiere CC. Una asignación nueva reemplaza la anterior para ese mensaje."),
          { { "target", "Destino", names[0], names } },
          { "Esperar mensaje", u8 ("Cancelar aprendizaje"), "Borrar mapa", "Cerrar" },
          [this, targets, names] (int r, const Values& v) {
              if (r == 1)
              {
                  int i = names.indexOf (v.at ("target"));
                  if (i < 0) return;
                  mapper.learn = (*targets)[(size_t) i];
                  log (u8 ("Esperando MIDI… (") + targetName (show, widgets, (*targets)[(size_t) i]) + ")");
              }
              else if (r == 2) { mapper.learn.reset(); log ({}); }
              else if (r == 3)
                  confirm ("Mapa MIDI", u8 ("¿Borrar todas las asignaciones?"), "Borrar", [this] { show.bindings.clear(); mapper.held.clear(); deck.repaint(); dirty = true; });
          });
}

struct RoutesList : public Component
{
    std::function<void (const String&)> onRemove;
    OwnedArray<TextButton> rows;
    void set (const std::vector<std::pair<String, String>>& items)
    {
        rows.clear();
        for (auto& [k, label] : items)
        {
            auto* b = rows.add (new TextButton (k + u8 ("  →  ") + label + u8 ("    ×")));
            b->onClick = [this, key = k] { if (onRemove) onRemove (key); };
            addAndMakeVisible (b);
        }
        setSize (420, jmax (30, (int) items.size() * 34));
        resized();
    }
    void resized() override { int y = 0; for (auto* b : rows) { b->setBounds (0, y, getWidth(), 30); y += 34; } }
};

void MainComponent::routesDialog()
{
    auto list = std::make_shared<RoutesList>();
    auto fill = [this, raw = list.get()] {
        std::vector<std::pair<String, String>> items;
        for (auto& [k, t] : show.bindings) items.push_back ({ k, targetName (show, widgets, t) });
        raw->set (items);
    };
    list->onRemove = [this, fill] (const String& key) { show.bindings.erase (key); mapper.held.clear(); dirty = true; deck.repaint(); fill(); };
    fill();
    form ("Mapa MIDI", show.bindings.empty() ? String ("Sin asignaciones.") : u8 ("Canal y mensaje → destino. Tocá una asignación para quitarla."),
          {}, { "Cerrar" }, nullptr, list);
}

// ---------------------------------------------------------------- Salida
void MainComponent::outputDialog()
{
    if (control) return info (u8 ("Salida DMX"), u8 ("Desactivá el control de QLC+ primero. El control remoto y la salida propia son excluyentes."));
    auto cfg = engine.output();
    StringArray modes { u8 ("Simulación (sin salida)"), "Art-Net (unicast)", "sACN / E1.31", "Enttec DMX USB Pro" };
    auto ports = Serial::list();
    if (ports.isEmpty()) ports.add (u8 ("(no se encontró ningún puerto COM)"));
    auto savedMode = cfg.mode != OutputConfig::off ? (int) cfg.mode : settings().getIntValue ("outMode", 0);
    form (u8 ("Salida DMX"),
          u8 ("Art-Net: UDP 6454 a la IP privada del nodo, universos desde 0.\nsACN: universo G-Light 0 = sACN 1. Dejá la IP vacía para multicast.\n"
              "USB: Enttec DMX USB Pro u otra interfaz compatible (un universo).\n"
              "La salida se inicia en blackout. Verificá que no haya otro emisor en el mismo universo. Al desactivarla el nodo podría retener el último estado: usá STOP antes."),
          { { "mode", "Salida", modes[jlimit (0, 3, savedMode)], modes },
            { "ip", u8 ("IP del nodo (Art-Net / sACN)"), cfg.ip.isNotEmpty() ? cfg.ip : settings().getValue ("outIp"), {} },
            { "port", "Puerto USB", settings().getValue ("outPort", ports[0]), ports },
            { "usbU", "Universo que sale por USB", settings().getValue ("outUsbU", "0"), {} } },
          { "Aplicar", "Cancelar" },
          [this, modes] (int r, const Values& v) {
              if (r != 1) return;
              OutputConfig c;
              c.mode = (OutputConfig::Mode) jmax (0, modes.indexOf (v.at ("mode")));
              c.ip = v.at ("ip");
              c.port = v.at ("port");
              int uu = 0;
              if (c.mode == OutputConfig::artnet && ! validTarget (c.ip))
                  return info (u8 ("Salida DMX"), u8 ("Usá una IP privada del nodo (10.x, 2.x, 172.16–31.x o 192.168.x)."));
              if (c.mode == OutputConfig::sacn && c.ip.isNotEmpty() && ! validTarget (c.ip))
                  return info (u8 ("Salida DMX"), u8 ("La IP de sACN debe ser privada, o dejala vacía para multicast."));
              if (c.mode == OutputConfig::usb && (c.port.startsWith ("(") || ! parseInt (v.at ("usbU"), uu, 0, 32767)))
                  return info (u8 ("Salida DMX"), u8 ("Elegí el puerto COM de la interfaz y un universo válido."));
              c.usbUniverse = uu;
              settings().setValue ("outMode", (int) c.mode);
              settings().setValue ("outIp", c.ip);
              settings().setValue ("outPort", c.port);
              settings().setValue ("outUsbU", uu);
              if (c.mode != OutputConfig::off && ! engine.emitting())
              {
                  const ScopedLock sl (show.lock);
                  show.black = true;
              }
              engine.setOutput (c);
              log (c.mode == OutputConfig::off ? String (u8 ("Salida desactivada")) : u8 ("Salida activa en blackout · levantá Blackout para emitir"));
          });
}

// ---------------------------------------------------------------- QLC+
void MainComponent::qlcMenu()
{
    PopupMenu m;
    m.addItem (1, u8 ("Abrir QLC+ con servidor web"));
    m.addItem (2, qlc ? u8 ("Desconectar consola virtual") : u8 ("Conectar a la consola virtual de QLC+"));
    m.showMenuAsync (PopupMenu::Options().withTargetComponent (&bQlc), [this] (int r) {
        if (r == 1) launchQlc();
        else if (r == 2) { if (qlc) disconnectQlc(); else connectQlc(); }
    });
}

void MainComponent::launchQlc()
{
    Array<File> candidates { File (settings().getValue ("qlcPath")) };
#if JUCE_WINDOWS
    for (auto p : { "C:\\QLC+5\\qlcplus5.exe", "C:\\QLC+5\\qlcplus.exe", "C:\\QLC+\\qlcplus.exe" }) candidates.add (File (p));
    for (auto base : { File::globalApplicationsDirectory, File::globalApplicationsDirectoryX86 })
        for (auto name : { "QLC+\\qlcplus.exe", "QLC+5\\qlcplus5.exe", "QLC+ 5\\qlcplus5.exe" })
            candidates.add (File::getSpecialLocation (base).getChildFile (name));
#else
    for (auto p : { "/usr/bin/qlcplus", "/usr/local/bin/qlcplus", "/Applications/QLC+.app" }) candidates.add (File (p));
#endif
    for (auto& f : candidates)
        if (f.exists() && f.getFullPathName().isNotEmpty())
        {
            f.startAsProcess ("--web");
            return log (u8 ("Abriendo QLC+… luego conectá la consola virtual"));
        }
    chooser = std::make_unique<FileChooser> (u8 ("¿Dónde está QLC+?"), File::getSpecialLocation (File::globalApplicationsDirectory), "*.exe;*");
    chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc) {
        auto f = fc.getResult();
        if (! f.existsAsFile()) return;
        settings().setValue ("qlcPath", f.getFullPathName());
        f.startAsProcess ("--web");
    });
}

void MainComponent::connectQlc()
{
    remotePanel.setVisible (true);
    armControl (false);
    remoteState.setText (u8 ("Conectando a 127.0.0.1:9999…"), dontSendNotification);
    qlc = std::make_unique<QlcRemote> (this);
    resized();
    repaint();
}

void MainComponent::disconnectQlc (const String& reason)
{
    qlc.reset();
    armControl (false);
    widgets.clear();
    remoteButtons.clear();
    remotePanel.setVisible (false);
    bQlc.setButtonText ("QLC+");
    if (reason.isNotEmpty()) log (reason);
    resized();
    repaint();
}

void MainComponent::qlcWidgets (std::vector<QlcWidget> list)
{
    bool same = list.size() == widgets.size();
    for (size_t i = 0; same && i < list.size(); ++i) same = list[i].key == widgets[i].key;
    widgets = std::move (list);
    if (! same)
    {
        armControl (false);
        remoteButtons.clear();
        for (auto& w : widgets)
        {
            auto* b = remoteButtons.add (new TextButton (w.caption.isNotEmpty() ? w.caption : "Control " + String (w.id)));
            b->onClick = [this, key = w.key] { remoteTrigger (key); };
            remoteBox.addAndMakeVisible (b);
        }
        layoutRemote();
    }
    for (size_t i = 0; i < widgets.size() && (int) i < remoteButtons.size(); ++i)
    {
        remoteButtons[(int) i]->setToggleState (widgets[i].on(), dontSendNotification);
        remoteButtons[(int) i]->setEnabled (control && ! widgets[i].disabled);
    }
    bQlc.setButtonText (u8 ("QLC+ · ") + String ((int) widgets.size()));
    if (! control) remoteState.setText (u8 ("Solo lectura · ") + String ((int) widgets.size()) + " botones", dontSendNotification);
}

void MainComponent::remoteTrigger (const String& key)
{
    for (auto& w : widgets)
        if (w.key == key)
        {
            if (! control || ! qlc || w.disabled || w.actionType == 1) return;
            qlc->send (qlcCommand (w));
            return;
        }
}

void MainComponent::armControl (bool v)
{
    control = v;
    bArm.setButtonText (v ? "Deshabilitar control" : "Habilitar control");
    bArm.setToggleState (v, dontSendNotification);
    remoteState.setText (v ? u8 ("Control activo · STOP local no detiene QLC+") : String ("Solo lectura"), dontSendNotification);
    for (size_t i = 0; i < widgets.size() && (int) i < remoteButtons.size(); ++i)
        remoteButtons[(int) i]->setEnabled (v && ! widgets[i].disabled);
}
}
