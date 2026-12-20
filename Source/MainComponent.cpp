#include "MainComponent.h"
#include "Controls.h"
#include <BinaryData.h>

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
    if (auto* p = getParentComponent()) p->grabKeyboardFocus();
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
std::vector<int> CueDeck::visible() const
{
    std::vector<int> v;
    for (int i = 0; i < (int) show.cues.size(); ++i)
        if (page < 0 || show.cues[(size_t) i].page == page) v.push_back (i);
    return v;
}

Rectangle<int> CueDeck::tile (int i) const
{
    int cols = columns(), gap = 8;
    int w = (getWidth() - gap * (cols + 1)) / cols;
    return { gap + (i % cols) * (w + gap), gap + (i / cols) * (64 + gap), w, 64 };
}

int CueDeck::heightFor (int width) const
{
    int cols = jmax (1, width / 150);
    int rows = ((int) visible().size() + cols - 1) / cols;
    return 8 + rows * 72 + 20;
}

void CueDeck::paint (Graphics& g)
{
    auto vis = visible();
    for (int pos = 0; pos < (int) vis.size(); ++pos)
    {
        int i = vis[(size_t) pos];
        auto& q = show.cues[(size_t) i];
        auto r = tile (pos).toFloat();
        auto c = Colour (0xff000000 | parseHex (q.color));
        bool on = i == show.active || show.layerOn (i);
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
        bool stepsLine = q.frames.size() > 1 && ! q.timed();
        g.drawFittedText (q.name, r.reduced (14, 8).withTrimmedTop (18).withTrimmedBottom (stepsLine ? 12 : 0).toNearestInt(), Justification::topLeft, 2);
        if (q.layer)
        {
            auto badge = r.reduced (8, 7).removeFromTop (15).removeFromRight (40);
            g.setColour (on ? ui::lime : ui::dim.withAlpha (0.5f));
            g.drawRoundedRectangle (badge, 4, 1);
            g.setFont (ui::font (9.5f, true));
            g.drawText ("CAPA", badge, Justification::centred);
        }
        if (q.frames.size() > 1 && ! q.timed())
        {
            g.setColour (ui::dim);
            g.setFont (ui::font (10.5f));
            g.drawText (String ((int) q.frames.size()) + " pasos", r.reduced (10, 6).toNearestInt(), Justification::bottomRight);
        }
    }
    if (vis.empty())
    {
        g.setColour (ui::dim);
        g.setFont (ui::font (14));
        g.drawText (show.cues.empty() || page < 0 ? u8 ("Sin escenas · usá ✦ Crear escenas o ＋ Capturar escena")
                                                  : u8 ("Página vacía · las escenas que captures ahora se guardan aquí"), getLocalBounds(), Justification::centred);
    }
    else
    {
        g.setColour (ui::dim.withAlpha (0.6f));
        g.setFont (ui::font (11));
        g.drawText (u8 ("Clic derecho o doble clic en una escena: renombrar, color, pasos, tiempos, capa, página, mover"),
                    getLocalBounds().removeFromBottom (18).withTrimmedLeft (8), Justification::left);
    }
}

int CueDeck::tileAt (Point<int> p) const
{
    auto vis = visible();
    for (int pos = 0; pos < (int) vis.size(); ++pos)
        if (tile (pos).contains (p)) return vis[(size_t) pos];
    return -1;
}

// ================================================================ Pestañas de páginas
std::vector<std::pair<int, Rectangle<int>>> PageTabs::layout() const
{
    std::vector<std::pair<int, Rectangle<int>>> out;
    int x = 0;
    auto add = [&] (int id, const String& text) {
        int n = 0;
        for (auto& q : show.cues) if (id < 0 || q.page == id) ++n;
        int w = jlimit (70, 240, GlyphArrangement::getStringWidthInt (ui::font (13, true), text + "  " + String (n)) + 36);
        out.push_back ({ id, { x, 0, w, getHeight() } });
        x += w + 4;
    };
    add (-1, "Todas");
    for (int p = 0; p < show.pages.size(); ++p) add (p, show.pages[p]);
    out.push_back ({ -2, { x, 0, 34, getHeight() } });
    return out;
}

void PageTabs::paint (Graphics& g)
{
    for (auto& [id, r] : layout())
    {
        bool on = id == page;
        auto f = r.toFloat().reduced (0.5f);
        g.setColour (on ? Colour (0xff2f3a22) : Colour (0xff202227));
        g.fillRoundedRectangle (f, 6);
        g.setColour (on ? ui::lime : ui::edge);
        g.drawRoundedRectangle (f, 6, on ? 1.5f : 1.0f);
        g.setColour (on ? ui::lime : id == -2 ? ui::lime : ui::text);
        g.setFont (ui::font (13, on));
        if (id == -2) g.drawText ("+", r, Justification::centred);
        else
        {
            int n = 0;
            for (auto& q : show.cues) if (id < 0 || q.page == id) ++n;
            g.drawText ((id < 0 ? String ("Todas") : show.pages[id]) + "  " + String (n), r.reduced (10, 0), Justification::centred, true);
        }
    }
}

void PageTabs::mouseDown (const MouseEvent& e)
{
    for (auto& [id, r] : layout())
        if (r.contains (e.getPosition()))
        {
            if (id == -2) { if (onAdd) onAdd(); return; }
            if (e.mods.isPopupMenu() && id >= 0) { if (onMenu) onMenu (id); return; }
            if (onSelect) onSelect (id);
            return;
        }
}

// ================================================================ Colores favoritos
Rectangle<int> FavBar::slot (int i) const
{
    int size = getHeight() - 4;
    return { i * (size + 4), 2, size, size };
}

void FavBar::paint (Graphics& g)
{
    const ScopedLock sl (show.lock);
    int n = show.favorites.size();
    for (int i = 0; i < n; ++i)
    {
        auto r = slot (i);
        if (r.getRight() > getWidth() - slot (0).getWidth()) break;
        g.setColour (Colour (0xff000000 | parseHex (show.favorites[i])));
        g.fillRoundedRectangle (r.toFloat(), 5);
        g.setColour (ui::edge);
        g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 5, 1);
    }
    auto add = slot (n);
    if (add.getRight() > getWidth()) add = slot (0).withX (getWidth() - slot (0).getWidth());
    g.setColour (ui::edge);
    g.drawRoundedRectangle (add.toFloat().reduced (0.5f), 5, 1);
    g.setColour (ui::lime);
    g.setFont (ui::font (16, true));
    g.drawText ("+", add, Justification::centred);
    if (n == 0)
    {
        g.setColour (ui::dim);
        g.setFont (ui::font (11));
        g.drawText (String::fromUTF8 ("Guardar color favorito"), add.getRight() + 8, 0, getWidth() - add.getRight() - 8, getHeight(), Justification::centredLeft);
    }
}

void FavBar::mouseDown (const MouseEvent& e)
{
    int n;
    { const ScopedLock sl (show.lock); n = show.favorites.size(); }
    for (int i = 0; i < n; ++i)
        if (slot (i).contains (e.getPosition()) && slot (i).getRight() <= getWidth() - slot (0).getWidth())
        {
            if (e.mods.isPopupMenu()) { if (onRemove) onRemove (i); return; }
            String h;
            { const ScopedLock sl (show.lock); h = show.favorites[i]; }
            if (onPick) onPick (Colour (0xff000000 | parseHex (h)));
            return;
        }
    auto add = slot (n);
    if (add.getRight() > getWidth()) add = slot (0).withX (getWidth() - slot (0).getWidth());
    if (add.contains (e.getPosition()) && onAdd) onAdd();
}

// ================================================================ Pad XY
void XYPad::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (1);
    g.setColour (Colour (0xff15171b));
    g.fillRoundedRectangle (r, 8);
    g.setColour (ui::line);
    g.drawRoundedRectangle (r, 8, 1);
    g.drawLine (r.getCentreX(), r.getY() + 6, r.getCentreX(), r.getBottom() - 6, 1);
    g.drawLine (r.getX() + 6, r.getCentreY(), r.getRight() - 6, r.getCentreY(), 1);
    float x = r.getX() + r.getWidth() * pan / 255.0f, y = r.getBottom() - r.getHeight() * tilt / 255.0f;
    g.setColour (ui::lime.withAlpha (0.25f));
    g.fillEllipse (x - 14, y - 14, 28, 28);
    g.setColour (ui::lime);
    g.fillEllipse (x - 6, y - 6, 12, 12);
    g.setColour (ui::dim);
    g.setFont (ui::font (10.5f));
    g.drawText ("Pan " + String (pan) + u8 (" · Tilt ") + String (tilt), getLocalBounds().reduced (8, 4), Justification::topLeft);
}

void XYPad::set (const MouseEvent& e)
{
    auto r = getLocalBounds().toFloat().reduced (1);
    pan = jlimit (0, 255, roundToInt ((e.position.x - r.getX()) / r.getWidth() * 255));
    tilt = jlimit (0, 255, roundToInt ((r.getBottom() - e.position.y) / r.getHeight() * 255));
    repaint();
    if (onChange) onChange (pan, tilt);
}

// ================================================================ Barra de efectos
FxBar::FxBar (Show& s) : show (s)
{
    for (auto* sl : { &speed, &size })
    {
        sl->setSliderStyle (juce::Slider::LinearHorizontal);
        sl->setTextBoxStyle (juce::Slider::TextBoxRight, false, 44, 20);
        sl->setTextValueSuffix (" %");
        addAndMakeVisible (sl);
    }
    speed.setRange (25, 400, 1); speed.setSkewFactorFromMidPoint (100); speed.setValue (100, dontSendNotification);
    size.setRange (0, 100, 1); size.setValue (100, dontSendNotification);
    speed.setTooltip (u8 ("Velocidad de los efectos encendidos (100 % = la del BPM). No cambia las escenas: para eso usá En vivo > Velocidad."));
    size.setTooltip (u8 ("Cuánto se notan los efectos encendidos. Sin efectos encendidos no hace nada."));
    for (auto* l : { &speedLabel, &sizeLabel })
    {
        l->setFont (ui::font (11.5f));
        l->setColour (Label::textColourId, ui::dim);
        l->setJustificationType (Justification::centredRight);
        addAndMakeVisible (l);
    }
    bRelease.setTooltip (u8 ("Apaga todas las capas y efectos con su fundido"));
    bRelease.onClick = [this] { if (onRelease) onRelease(); };
    addAndMakeVisible (bRelease);
}

void FxBar::sync()
{
    bool any;
    { const ScopedLock sl (show.lock); any = false; for (auto& R : show.fxRuns) if (R.releaseAt < 0) any = true; }
    for (auto* c : std::initializer_list<Component*> { &speed, &size, &speedLabel, &sizeLabel }) c->setAlpha (any ? 1.0f : 0.4f);
}

void FxBar::resized()
{
    auto r = getLocalBounds();
    bRelease.setBounds (r.removeFromRight (bRelease.getBestWidthForHeight (28) + 14).reduced (0, 2));
    r.removeFromRight (8);
    int w = jmin (170, r.getWidth() / 6);
    size.setBounds (r.removeFromRight (w)); sizeLabel.setBounds (r.removeFromRight (96));
    speed.setBounds (r.removeFromRight (w)); speedLabel.setBounds (r.removeFromRight (80));
    chipsRight = r.getRight() - 10;
}

std::vector<std::pair<int, Rectangle<int>>> FxBar::layout() const
{
    std::vector<std::pair<int, Rectangle<int>>> out;
    int x = 78;
    for (int i = 0; i < (int) show.effects.size(); ++i)
    {
        int w = jlimit (64, 170, GlyphArrangement::getStringWidthInt (ui::font (12.5f, true), show.effects[(size_t) i].name) + 34);
        if (x + w + 38 > chipsRight) break;
        out.push_back ({ i, { x, 0, w, getHeight() } });
        x += w + 4;
    }
    out.push_back ({ -2, { x, 0, 92, getHeight() } });
    return out;
}

void FxBar::paint (Graphics& g)
{
    g.setColour (ui::dim);
    g.setFont (ui::font (10.5f, true));
    g.drawText ("EFECTOS", Rectangle<int> (0, 0, 74, getHeight()), Justification::centredLeft);
    for (auto& [id, r] : layout())
    {
        auto f = r.toFloat().reduced (0.5f);
        if (id == -2)
        {
            g.setColour (ui::edge);
            g.drawRoundedRectangle (f, 6, 1);
            g.setColour (ui::lime);
            g.setFont (ui::font (12.5f));
            g.drawText (u8 ("＋ Efecto"), r, Justification::centred);
            continue;
        }
        auto& e = show.effects[(size_t) id];
        bool on = show.effectOn (id);
        auto c = e.palette.isEmpty() ? ui::lime : Colour (0xff000000 | parseHex (e.palette[0]));
        g.setColour (on ? c.withAlpha (0.3f) : Colour (0xff202227));
        g.fillRoundedRectangle (f, 6);
        g.setColour (on ? ui::lime : ui::edge);
        g.drawRoundedRectangle (f, 6, on ? 1.8f : 1.0f);
        g.setColour (c);
        g.fillEllipse (Rectangle<float> (f.getX() + 9, f.getCentreY() - 4, 8, 8));
        g.setColour (on ? Colours::white : ui::text);
        g.setFont (ui::font (12.5f, on));
        g.drawText (e.name, r.withTrimmedLeft (22).withTrimmedRight (8), Justification::centredLeft, true);
    }
}

void FxBar::mouseDown (const MouseEvent& e)
{
    for (auto& [id, r] : layout())
        if (r.contains (e.getPosition()))
        {
            if (id == -2) { if (onAdd) onAdd(); return; }
            if (e.mods.isPopupMenu()) { if (onMenu) onMenu (id); return; }
            if (onToggle) onToggle (id);
            return;
        }
}

void CueDeck::mouseDown (const MouseEvent& e)
{
    int i = tileAt (e.getPosition());
    if (i < 0) return;
    if (e.mods.isPopupMenu()) { if (onMenu) onMenu (i); return; }
    if (onGo) onGo (i);
}

void CueDeck::mouseDoubleClick (const MouseEvent& e)
{
    int i = tileAt (e.getPosition());
    if (i >= 0 && onMenu) onMenu (i);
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
    addAndMakeVisible (logo);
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

    for (auto* b : { &bNew, &bOpen, &bSave, &bWizard, &bAll, &bNone, &bRemove, &bTap,
                     &bRecord, &bListen, &bExport, &bLearn, &bRoutes, &bDelete, &bBlack, &bStop })
        addAndMakeVisible (b);
    for (auto [name, tabIndex] : { std::pair<const char*, int> { "Escenas", 0 }, { "En vivo", 5 }, { "Canales", 1 }, { "Shows", 2 },
                                   { "Luminarias", 3 }, { "Conexiones", 4 } })
    {
        auto* t = tabs.add (new TextButton (name));
        t->setClickingTogglesState (false);
        t->getProperties().set ("page", tabIndex);
        int pageIndex = tabIndex;
        t->onClick = [this, pageIndex] { setPage (pageIndex); };
        addAndMakeVisible (t);
    }
    for (auto* c : std::initializer_list<Component*> { &deskPage, &showPage, &patchPage, &ioPage, &mixerPage }) addChildComponent (c);
    patchPage.onChanged = [this] { fixtures.refresh(); rebuildChannels(); refreshDeck(); edited(); };
    patchPage.onDelete = [this] { deleteFixtures(); };
    fixtures.onDelete = [this] { deleteFixtures(); };
    library.userFromVar (JSON::parse (userLibraryFile().loadFileAsString()));
    patchPage.focusEntry ({});
    patchPage.onLibraryChanged = [this] {
        userLibraryFile().getParentDirectory().createDirectory();
        userLibraryFile().replaceWithText (JSON::toString (library.userToVar()));
    };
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
    deck.onGo = [this] (int i) { stepTarget = i; show.go (i); refreshDeck(); };
    deck.onMenu = [this] (int i) { cueMenu (i); };
    addAndMakeVisible (pageTabs);
    pageTabs.onSelect = [this] (int p) { selectPage (p); };
    pageTabs.onMenu = [this] (int p) { pageMenu (p); };
    pageTabs.onAdd = [this] {
        form (u8 ("Nueva página"), u8 ("Agrupá escenas por evento o por función (Domingo, Navidad, Alabanza, Colores, Efectos…)."),
              { { "name", "Nombre", u8 ("Página ") + String (show.pages.size() + 1), {} } }, { "Crear", "Cancelar" },
              [this] (int r, const Values& v) {
                  if (r != 1) return;
                  show.addPage (v.at ("name"));
                  selectPage (show.pages.size() - 1);
              });
    };
    for (auto* b : { &bStep, &bOn, &bOff }) addAndMakeVisible (b);
    addAndMakeVisible (fxBar);
    fxBar.onToggle = [this] (int i) { show.toggleEffect (i); fxBar.repaint(); };
    fxBar.onMenu = [this] (int i) { effectMenu (i); };
    fxBar.onAdd = [this] { effectDialog (-1); };
    fxBar.onRelease = [this] { show.releaseAll(); refreshDeck(); log (u8 ("Capas y efectos soltados")); };
    addAndMakeVisible (favBar);
    favBar.onPick = [this] (Colour c) { wheel.onPick (c); };
    favBar.onAdd = [this] {
        auto h = hexOf (picked);
        { const ScopedLock sl (show.lock); if (! show.favorites.contains (h) && show.favorites.size() < 24) show.favorites.add (h); }
        favBar.repaint(); dirty = true;
    };
    favBar.onRemove = [this] (int i) { { const ScopedLock sl (show.lock); show.favorites.remove (i); } favBar.repaint(); dirty = true; };
    xyPad.onChange = [this] (int p, int t) { show.setPanTilt (p, t); edited(); };
    mixerPage.onSelectGroup = [this] (int i) { selectGroup (i); };
    mixerPage.onGroupMenu = [this] (int i) { groupMenu (i); };
    mixerPage.onAddGroup = [this] { addGroup(); };
    mixerPage.onAudioSetup = [this] { audioSetup(); };
    mixerPage.onRelease = [this] { show.releaseAll(); refreshDeck(); log (u8 ("Capas y efectos soltados")); };
    mixerPage.onChanged = [this] { dirty = true; refreshDeck(); };
    mixerPage.onFollowBeat = [this] (bool on) {
        if (on && ! ensureAudio (true)) { mixerPage.bFollow.setToggleState (false, dontSendNotification); return; }
        followBeat = on;
        log (on ? u8 ("El BPM sigue el ritmo del audio de entrada") : u8 ("BPM manual"));
    };
    mixerPage.onSound = [this] (bool on) {
        if (on && ! ensureAudio (true)) { mixerPage.bSound.setToggleState (false, dontSendNotification); return; }
        const ScopedLock sl (show.lock);
        show.soundToLight = on;
    };
    fxBar.speed.onValueChange = [this] { const ScopedLock sl (show.lock); show.fxSpeed = fxBar.speed.getValue(); };
    fxBar.size.onValueChange = [this] { const ScopedLock sl (show.lock); show.fxSize = fxBar.size.getValue(); };
    bStep.setTooltip (u8 ("Agrega lo que se ve ahora como un paso más de la última escena que tocaste (para armar secuencias)"));
    bStep.onClick = [this] { addStep(); };
    bOn.onClick = [this] { intensity.setValue (255, sendNotificationSync); };
    bOff.onClick = [this] { intensity.setValue (0, sendNotificationSync); };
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
        m.addSeparator();
        m.addItem (4, u8 ("Exportar escenas como USITT ASCII…"));
        m.showMenuAsync (PopupMenu::Options().withTargetComponent (&bSave), [this] (int r) {
            if (r == 1) save (false); else if (r == 2) save (true); else if (r == 3) exportScene(); else if (r == 4) exportAscii();
        });
    };
    bWizard.onClick = [this] { wizardDialog(); };
    stageComps = { &listCap, &inspectorCap, &deckCap, &title, &song, &hint, &hex, &intensityLabel, &bAll, &bNone, &bRemove, &fixtures,
                   &bTap, &bpm, &stage, &wheel, &intensity, &channelView, &bRecord, &bListen, &bExport, &bLearn, &bDelete, &deckView, &pageTabs, &bStep, &bOn, &bOff, &fxBar, &favBar };
    deskPage.onRecord = [this] { recordDesk(); };
    showPage.onChange = [this] { dirty = true; };
    showPage.onPlay = [this] (int i) { playShow (i); };
    showPage.onStop = [this] { stopShowPlayback(); };
    showPage.onSong = [this] { songToShow(); };
    showPage.peaksFor = [this] (const String& path) -> const std::vector<float>* {
        auto it = peaks.find (path);
        if (it != peaks.end()) return &it->second;
        requestPeaks (path);
        return nullptr;
    };
    ioPage.onRouting = [this] (Routing r, int n) { applyRouting (r, n); };
    ioPage.onMidi = [this] (StringArray ids, String clockId) {
        midiPorts = ids;
        mapper.clockPort = clockId;
        mapper.clock.clear();
        settings().setValue ("midiPorts", ids.joinIntoString ("\n"));
        settings().setValue ("clockPort", clockId);
        openMidiPorts();
        log (u8 ("MIDI aplicado · ") + String ((int) inputs.size()) + " entradas");
    };
    ioPage.onWeb = [this] (bool on, int port, String pin) { applyWeb (on, port, pin); ioPage.load (ioState()); };
    ioPage.onOsc = [this] (bool on, int port) { applyOsc (on, port); ioPage.load (ioState()); };
    ioPage.onLaunchQlc = [this] { launchQlc(); };
    ioPage.onToggleQlc = [this] { if (qlc) disconnectQlc(); else connectQlc(); ioPage.load (ioState()); };
    bAll.onClick = [this] { show.sel.clear(); for (int i = 0; i < (int) show.rig.size(); ++i) show.sel.insert (i); selectionChanged(); };
    bNone.onClick = [this] { show.sel.clear(); selectionChanged(); };
    bRemove.onClick = [this] { removeFixtures(); };
    bTap.onClick = [this] { tap(); };
    bRecord.onClick = [this] { recordScene(); };
    bListen.onClick = [this] { captureArtNet(); };
    bExport.onClick = [this] { exportScene(); };
    bLearn.setButtonText (u8 ("MIDI, teclas y OSC"));
    bLearn.onClick = [this] { controlWindow ({}); };
    addChildComponent (bPageShow);
    bPageShow.setColour (TextButton::textColourOffId, ui::lime);
    bPageShow.onClick = [this] {
        int i = pageShowIndex();
        if (i < 0) return;
        bool on;
        { const ScopedLock sl (show.lock); on = show.playing == i; }
        if (on) stopShowPlayback(); else playShow (i);
        refreshDeck();
    };
    showPage.onBlockMenu = [this] (int si, int b) { blockMenu (si, b); };
    showPage.onAudioChanged = [this] (int si) {
        // Si el show está sonando, aplicar ya: silenciar o retomar la canción donde va
        int playing; double pos = 0; String audio; bool muted = true;
        {
            const ScopedLock sl (show.lock);
            playing = show.playing;
            if (playing >= 0 && playing == si && si < (int) show.shows.size())
            {
                pos = (Show::clockMs() - show.showStart) / 1000.0;
                audio = show.shows[(size_t) si].audio; muted = show.shows[(size_t) si].muted;
            }
        }
        if (playing != si) { refreshDeck(); return; }
        if (muted || audio.isEmpty()) transport.stop();
        else if (loadAudio (audio)) { transport.setPosition (jmax (0.0, pos)); transport.start(); }
        refreshDeck();
    };
    mixerPage.onSong = [this] { songToShow(); };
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
    mapper.value = [this] (const Target& t, int v) {
        if (t.action.startsWith ("grp:"))
        {
            int g = t.action.fromFirstOccurrenceOf (":", false, false).getIntValue();
            const ScopedLock sl (show.lock);
            if (g >= 0 && g < (int) show.groups.size()) show.live (g).level = v;
        }
    };
    mapper.release = [this] (const Target& t) {
        if (t.action.startsWith ("grp:") && t.action.endsWith (":flash"))
            setGroupFlash (t.action.fromFirstOccurrenceOf (":", false, false).getIntValue(), false);
    };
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
    universes = jlimit (1, 16, settings().getIntValue ("universes", 4));
    if (settings().getBoolValue ("osc", false)) applyOsc (true, settings().getIntValue ("oscPort", 8000));
    if (settings().getBoolValue ("web", false)) applyWeb (true, settings().getIntValue ("webPort", 8080), settings().getValue ("webPin"));
    web.onAction = [this] { dirty = true; };
    if (! routingFromVar (JSON::parse (settings().getValue ("io"))).empty())
        log (u8 ("Salidas DMX apagadas · activalas en Conexiones"));
    else
        for (auto& d : findUsbInterfaces())
            if (looksDmx (d.key))
            {
                log (u8 ("Interfaz detectada: ") + d.label + u8 (" · Conexiones > Aplicar salidas"));
                break;
            }

    setWantsKeyboardFocus (true);
    setPage (0);
    selectionChanged();
    refreshDeck();
    setSize (1280, 760);
    startTimerHz (30);
}

MainComponent::~MainComponent()
{
    stopTimer();
    while (captureThread) Thread::sleep (20);
    transport.stop();
    transport.setSource (nullptr);
    audioPlayer.setSource (nullptr);
    if (audioReady) audioDevices.removeAudioCallback (&audioPlayer);
    if (soundOpen) audioDevices.removeAudioCallback (&sound);
    if (osc) { osc->removeListener (this); osc->disconnect(); }
    audioThread.stopThread (2000);
    web.stop();
    qlc.reset();
    inputs.clear();
    saveAutosave();
    engine.setRouting ({});
    LookAndFeel::setDefaultLookAndFeel (nullptr);
}

Library MainComponent::loadLibrary()
{
    Library l;
    l.load (BinaryData::library_json_gz, (size_t) BinaryData::library_json_gzSize);
    return l;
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
    if (page == 0)
    {
        g.setColour (ui::panel);
        g.fillRect (listCap.getBounds().getUnion (bRemove.getBounds()).expanded (10, 8));
        g.fillRect (inspectorCap.getBounds().getUnion (bRecord.getBounds()).expanded (10, 8));
        g.fillRect (deckCap.getBounds().getUnion (deckView.getBounds()).expanded (10, 6));
    }
    if (remotePanel.isVisible()) { g.setColour (Colour (0xff1a2216)); g.fillRect (remotePanel.getBounds()); }
}

void MainComponent::setPage (int p)
{
    page = jlimit (0, 5, p);
    for (int i = 0; i < tabs.size(); ++i) tabs[i]->setToggleState ((int) tabs[i]->getProperties()["page"] == page, dontSendNotification);
    mixerPage.setVisible (page == 5);
    bPageShow.setVisible (page == 0 && pageShowIndex() >= 0);
    if (page == 5) mixerPage.rebuild();
    for (auto* c : stageComps) c->setVisible (page == 0);
    deskPage.setVisible (page == 1);
    showPage.setVisible (page == 2);
    patchPage.setVisible (page == 3);
    ioPage.setVisible (page == 4);
    if (page == 1) deskPage.refresh (universes);
    if (page == 2) showPage.refresh();
    if (page == 3) { patchPage.refresh (universes); patchPage.patchChanged(); }
    if (page == 4) ioPage.load (ioState());
    resized();
    repaint();
}

void MainComponent::resized()
{
    auto r = getLocalBounds();
    auto head = r.removeFromTop (52).reduced (12, 9);
    bool narrow = getWidth() < 1280;
    logo.setBounds (head.removeFromLeft (narrow ? 140 : 200));
    version.setVisible (! narrow);
    if (! narrow) version.setBounds (head.removeFromRight (100));
    for (auto* b : { &bNew, &bOpen, &bSave, &bWizard })
    {
        int w = jlimit (58, 130, b->getBestWidthForHeight (34) + (narrow ? 8 : 14));
        b->setBounds (head.removeFromLeft (w));
        head.removeFromLeft (5);
    }
    head.removeFromLeft (narrow ? 8 : 18);
    for (auto* t : tabs)
    {
        int w = jlimit (64, 150, t->getBestWidthForHeight (34) + (narrow ? 8 : 16));
        t->setBounds (head.removeFromLeft (w));
        head.removeFromLeft (3);
    }
    if (remotePanel.isVisible())
    {
        remotePanel.setBounds (r.removeFromTop (48));
        layoutRemote();
    }
    auto foot = r.removeFromBottom (54).reduced (12, 10);
    bStop.setBounds (foot.removeFromRight (96)); foot.removeFromRight (8);
    bBlack.setBounds (foot.removeFromRight (104)); foot.removeFromRight (12);
    percent.setBounds (foot.removeFromRight (46));
    master.setBounds (foot.removeFromRight (jmin (240, foot.getWidth() / 4)));
    masterLabel.setBounds (foot.removeFromRight (56));
    signal.setBounds (foot.removeFromRight (120));
    status.setBounds (foot.removeFromLeft (jmin (330, foot.getWidth() / 2)));
    logLabel.setBounds (foot);

    for (auto* c : std::initializer_list<Component*> { &deskPage, &showPage, &patchPage, &ioPage, &mixerPage }) c->setBounds (r);
    if (page != 0) return;

    r.reduce (10, 8);
    auto deckArea = r.removeFromBottom (jlimit (230, 320, r.getHeight() * 9 / 20));
    r.removeFromBottom (10);
    auto deckRow = deckArea.removeFromTop (34);
    deckCap.setBounds (deckRow.removeFromLeft (150));
    bRoutes.setVisible (false);
    for (auto* b : { &bDelete, &bLearn, &bExport, &bListen, &bStep, &bPageShow })
    {
        if (! b->isVisible()) continue;
        b->setBounds (deckRow.removeFromRight (b->getBestWidthForHeight (30) + 16).reduced (0, 2));
        deckRow.removeFromRight (6);
    }
    fxBar.setBounds (deckArea.removeFromTop (34).withTrimmedTop (4));
    pageTabs.setBounds (deckArea.removeFromTop (34).withTrimmedTop (4));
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
    hint.setBounds (r.removeFromBottom (24));
    stage.setBounds (r.reduced (0, 4));

    inspectorCap.setBounds (right.removeFromTop (22));
    auto wheelSize = jmin (right.getWidth() - 40, 170);
    wheel.setBounds (right.removeFromTop (wheelSize + 8).withSizeKeepingCentre (wheelSize, wheelSize));
    hex.setBounds (right.removeFromTop (26));
    intensityLabel.setBounds (right.removeFromTop (20));
    intensity.setBounds (right.removeFromTop (30));
    {
        auto row = right.removeFromTop (34).withTrimmedTop (4);
        bOn.setBounds (row.removeFromLeft (row.getWidth() / 2 - 3));
        row.removeFromLeft (6);
        bOff.setBounds (row);
    }
    favBar.setBounds (right.removeFromTop (34).withTrimmedTop (6));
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

static String targetName (const Show& show, const std::vector<QlcWidget>& widgets, const Target& t);

void MainComponent::refreshDeck()
{
    if (pageTabs.page >= show.pages.size()) pageTabs.page = -1;
    deck.page = pageTabs.page;
    show.newPage = jmax (0, pageTabs.page);
    pageTabs.repaint();
    int w = deckView.getWidth() - deckView.getScrollBarThickness();
    deck.setSize (jmax (1, w), jmax (deckView.getHeight(), deck.heightFor (w)));
    deck.repaint();
    lastActive = show.active;
    lastCueCount = show.cues.size();
    title.setText (show.active >= 0 && show.active < (int) show.cues.size() ? show.cues[(size_t) show.active].name : String ("Manual"), dontSendNotification);
    int si = pageShowIndex();
    bool wasVisible = bPageShow.isVisible();
    auto oldText = bPageShow.getButtonText();
    if (si >= 0)
    {
        bool on;
        { const ScopedLock sl (show.lock); on = show.playing == si; }
        auto& st = show.shows[(size_t) si];
        bPageShow.setButtonText (on ? u8 ("■ Detener show") : u8 ("▶ Show completo") + (st.audio.isNotEmpty() && ! st.muted ? u8 (" con canción") : u8 (" (solo luces)")));
        bPageShow.setTooltip (u8 ("Reproduce el show «") + show.shows[(size_t) si].name + u8 ("» de esta página. Se puede asignar a MIDI en «MIDI, teclas y OSC»."));
    }
    bPageShow.setVisible (si >= 0 && page == 0);
    if (wasVisible != bPageShow.isVisible() || oldText != bPageShow.getButtonText())
        MessageManager::callAsync ([safe = Component::SafePointer<MainComponent> (this)] { if (safe) safe->resized(); });
}

int MainComponent::pageShowIndex() const
{
    if (pageTabs.page < 0 || pageTabs.page >= show.pages.size()) return -1;
    auto name = show.pages[pageTabs.page];
    for (int i = 0; i < (int) show.shows.size(); ++i) if (show.shows[(size_t) i].name == name) return i;
    return -1;
}

void MainComponent::controlWindow (std::optional<Target> start)
{
    std::vector<ControlWindow::Entry> e;
    auto head = [&e] (const String& t) { e.push_back ({ true, t, {} }); };
    auto add = [&e, this] (const Target& t) { e.push_back ({ false, targetName (show, widgets, t), t }); };
    head ("ESCENAS");
    for (int i = 0; i < (int) show.cues.size(); ++i)
        e.push_back ({ false, String (i + 1).paddedLeft ('0', 2) + "  " + show.cues[(size_t) i].name
                                  + (show.cues[(size_t) i].page < show.pages.size() ? u8 ("   · ") + show.pages[show.cues[(size_t) i].page] : String()),
                       { i, {} } });
    head ("GENERAL");
    for (auto a : { "next", "prev", "pause", "stop", "bo", "master", "tap", "release", "blind" }) add ({ -1, a });
    if (! show.shows.empty()) { head ("SHOWS"); for (int i = 0; i < (int) show.shows.size(); ++i) add ({ -1, "show:" + String (i) }); }
    if (! show.effects.empty()) { head ("EFECTOS"); for (int i = 0; i < (int) show.effects.size(); ++i) add ({ -1, "fx:" + String (i) }); }
    if (! show.groups.empty())
    {
        head ("GRUPOS");
        for (int g = 0; g < (int) show.groups.size(); ++g)
            for (auto w : { "level", "flash", "strobe", "solo" }) add ({ -1, "grp:" + String (g) + ":" + w });
    }
    if (! widgets.empty()) { head ("QLC+"); for (auto& w : widgets) add ({ -1, w.key }); }
    auto* win = new ControlWindow (show, mapper, e, [this] { return signal.getText(); });
    win->onChanged = [this] { dirty = true; deck.repaint(); };
    DialogWindow::LaunchOptions o;
    o.content.setOwned (win);
    o.dialogTitle = u8 ("MIDI, teclas y OSC");
    o.dialogBackgroundColour = ui::panel;
    o.escapeKeyTriggersCloseButton = false;
    o.useNativeTitleBar = true;
    o.resizable = true;
    o.componentToCentreAround = this;
    if (auto* w = o.launchAsync())
    {
        w->setResizeLimits (640, 420, 1600, 1400);
        if (start) win->startWaiting (*start);
    }
}

void MainComponent::blockMenu (int si, int bi)
{
    Block b; String cueName; int cue;
    {
        const ScopedLock sl (show.lock);
        if (si < 0 || si >= (int) show.shows.size() || bi < 0 || bi >= (int) show.shows[(size_t) si].blocks.size()) return;
        b = show.shows[(size_t) si].blocks[(size_t) bi];
        cue = b.cue;
        if (cue < 0 || cue >= (int) show.cues.size()) return;
        cueName = show.cues[(size_t) cue].name;
    }
    PopupMenu m, other, as, track;
    m.addSectionHeader (cueName);
    m.addItem (1, u8 ("Editar esta escena (va a Escenas)"));
    m.addItem (2, u8 ("Rehacer este bloque con otro estilo"));
    as.addItem (30, "Suave"); as.addItem (31, "Media"); as.addItem (32, "Fuerte");
    m.addSubMenu (u8 ("Rehacer como…"), as);
    for (int k = 0; k < (int) show.cues.size() && k < 400; ++k)
        other.addItem (1000 + k, String (k + 1).paddedLeft ('0', 2) + "  " + show.cues[(size_t) k].name, true, k == cue);
    m.addSubMenu ("Cambiar por otra escena", other);
    m.addSeparator();
    m.addItem (3, u8 ("Duración…"));
    const char* lanes[] = { "Principal", "Capa 1", "Capa 2", "Capa 3" };
    for (int t = 0; t < 4; ++t) track.addItem (20 + t, lanes[t], true, b.track == t);
    m.addSubMenu ("Mover a la pista", track);
    m.addItem (4, "Duplicar bloque");
    m.addItem (5, "Quitar bloque");
    m.showMenuAsync (PopupMenu::Options(), [this, si, bi, cue] (int r) {
        auto done = [this] { showPage.reloadLists(); showPage.timeline.repaint(); edited(); };
        auto blockRef = [this, si, bi]() -> Block* {
            if (si >= (int) show.shows.size() || bi >= (int) show.shows[(size_t) si].blocks.size()) return nullptr;
            return &show.shows[(size_t) si].blocks[(size_t) bi];
        };
        if (r == 1)
        {
            setPage (0);
            selectPage (show.cues[(size_t) cue].page);
            stepTarget = cue;
            show.go (cue);
            refreshDeck();
            info ("Editar escena", u8 ("La escena «") + show.cues[(size_t) cue].name
                  + u8 ("» quedó activa. Cambiá colores o intensidad con las luces seleccionadas y después clic derecho en la escena > Actualizar con lo que se ve.\n"
                        "Si querés más pasos, usá ＋ Paso. Para el ritmo, clic derecho > Tiempos."));
        }
        else if (r == 2 || (r >= 30 && r <= 32))
        {
            int target = cue;
            {
                // Si la escena se usa en otros bloques, este bloque recibe su propia copia
                int uses = 0;
                const ScopedLock sl (show.lock);
                for (auto& tl : show.shows) for (auto& x : tl.blocks) if (x.cue == cue) ++uses;
                if (uses > 1)
                {
                    show.duplicateCue (cue);
                    target = cue + 1;
                    if (auto* bp = blockRef()) bp->cue = target;
                }
            }
            auto q = show.cues[(size_t) target];
            int lv = r == 2 ? songLevelOf (q.name) : r - 30;
            if (lv < 0) lv = 1;
            int v = songVariantOf (q, lv);
            int next = r == 2 ? (v < 0 ? Random::getSystemRandom().nextInt (songLookCount()) : (v + 1) % songLookCount())
                              : Random::getSystemRandom().nextInt (songLookCount());
            auto name = q.name;
            if (r != 2)
            {
                static const char* lvl[] = { "suave", "media", "fuerte" };
                int old = songLevelOf (name);
                if (old >= 0) name = name.replace (lvl[old], lvl[lv]);
                else name << " " << lvl[lv];
                show.renameCue (target, name);
            }
            show.setCueLook (target, songLookCue (lv, next, name, show.rig));
            refreshDeck(); done();
            log (u8 ("Bloque rehecho: ") + name);
        }
        else if (r == 3)
        {
            auto* bp = blockRef();
            if (bp == nullptr) return;
            form (u8 ("Duración del bloque"), u8 ("También podés arrastrar el borde derecho del bloque (⋮)."),
                  { { "len", "Segundos", String (bp->length / 1000.0, 2), {} } }, { "Guardar", "Cancelar" },
                  [this, blockRef, done] (int rr, const Values& v) {
                      double secs;
                      if (rr != 1 || ! parseNum (v.at ("len"), secs, 0.25, 3600)) return;
                      { const ScopedLock sl (show.lock); if (auto* bp = blockRef()) bp->length = secs * 1000; }
                      done();
                  });
        }
        else if (r >= 20 && r <= 23) { { const ScopedLock sl (show.lock); if (auto* bp = blockRef()) bp->track = r - 20; } done(); }
        else if (r == 4)
        {
            const ScopedLock sl (show.lock);
            if (auto* bp = blockRef())
            {
                auto copy = *bp;
                copy.start = bp->end();
                show.shows[(size_t) si].blocks.push_back (copy);
            }
            done();
        }
        else if (r == 5)
        {
            { const ScopedLock sl (show.lock); if (blockRef()) show.shows[(size_t) si].blocks.erase (show.shows[(size_t) si].blocks.begin() + bi); }
            showPage.timeline.selected = -1;
            done();
        }
        else if (r >= 1000)
        {
            { const ScopedLock sl (show.lock); if (auto* bp = blockRef()) bp->cue = r - 1000; }
            done();
        }
    });
}

void MainComponent::rebuildChannels()
{
    channelSliders.clear();
    channelLabels.clear();
    int w = channelView.getWidth() - channelView.getScrollBarThickness() - 4;
    int y = 0;
    // Cabezas móviles: pad XY si alguna luz seleccionada tiene Pan/Tilt
    int moving = -1;
    for (int k : show.sel) if (k < (int) show.rig.size() && (show.rig[(size_t) k].has ('P') || show.rig[(size_t) k].has ('T'))) { moving = k; break; }
    if (moving >= 0 && w >= 40)
    {
        Frame snap = show.snapshot();
        auto& mf = show.rig[(size_t) moving];
        for (int k = 0; k < mf.ch.length(); ++k)
        {
            if ((size_t) moving >= snap.size() || (size_t) k >= snap[(size_t) moving].size()) break;
            if (mf.ch[k] == 'P') xyPad.pan = snap[(size_t) moving][(size_t) k];
            if (mf.ch[k] == 'T') xyPad.tilt = snap[(size_t) moving][(size_t) k];
        }
        int h = jmin (150, w * 3 / 4);
        xyPad.setBounds (0, 0, w, h);
        channelBox.addAndMakeVisible (xyPad);
        y = h + 10;
    }
    else xyPad.setVisible (false);
    if (show.sel.size() != 1 || w < 40) { channelBox.setSize (jmax (1, w), jmax (1, y)); return; }
    int i = *show.sel.begin();
    if (i >= (int) show.rig.size()) return;
    auto& f = show.rig[(size_t) i];
    Frame now = show.snapshot();
    for (int j = 0; j < f.ch.length(); ++j)
    {
        auto c = f.ch[j];
        auto* l = channelLabels.add (new Label ({}, String (f.a + j).paddedLeft ('0', 3) + "  " + f.label (j) + (c == 'X' ? String() : "  (" + String::charToString (c) + ")")));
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
    live = show.output();
    if (page == 0)
    {
        stage.repaint();
        int liveSig;
        { const ScopedLock sl (show.lock); liveSig = (int) (show.layers.size() * 1000 + show.fxRuns.size()); }
        if (show.active != lastActive || show.cues.size() != lastCueCount || liveSig != lastLive) { lastLive = liveSig; refreshDeck(); fxBar.sync(); fxBar.repaint(); }
        std::set<int> used;
        for (auto& f : show.rig) used.insert (f.u);
        song.setText (String ((int) show.rig.size()) + u8 (" FX  ·  ") + String ((int) used.size()) + " U", dontSendNotification);
        if (! channelSliders.isEmpty() && show.sel.size() == 1)
        {
            int i = *show.sel.begin();
            Frame now = show.snapshot();
            for (int j = 0; j < channelSliders.size(); ++j)
                if (! channelSliders[j]->isMouseButtonDown() && (size_t) i < now.size() && (size_t) j < now[(size_t) i].size())
                    channelSliders[j]->setValue (now[(size_t) i][(size_t) j], dontSendNotification);
        }
    }
    else if (page == 1) deskPage.refresh (universes);
    else if (page == 2) showPage.refresh();
    else if (page == 3) { patchPage.refresh (universes); patchPage.patchChanged(); }
    else if (page == 4) ioPage.statusFor ([this] (int u) { return engine.status (u); });
    else if (page == 5 && ++mixerTick % 3 == 0) mixerPage.refresh();
    if (soundOpen)
    {
        float lv = sound.tracker.level();
        show.soundLevel = lv;
        mixerPage.meter = lv;
        double b = sound.tracker.bpm();
        auto* dev = audioDevices.getCurrentAudioDevice();
        mixerPage.audioStatus = (dev != nullptr ? dev->getName() : String ("Sin dispositivo"))
                                + (! sound.hasInput ? u8 (" · sin entrada activa: tocá Entrada de audio…")
                                   : b > 0 ? u8 (" · ritmo ") + String (roundToInt (b)) + " BPM" : u8 (" · escuchando…"));
        auto t = Time::getMillisecondCounterHiRes();
        if (followBeat && b > 0 && t - lastBeatApply > 1000)
        {
            lastBeatApply = t;
            if (std::abs (b - bpm.getValue()) >= 1) setBpm (std::round (b));
        }
    }

    auto problem = engine.problem();
    if (problem.isNotEmpty()) { status.setText (u8 ("⚠ ") + problem, dontSendNotification); status.setColour (Label::textColourId, ui::red); }
    else if (engine.emitting()) { status.setText (u8 ("● ") + engine.summary(), dontSendNotification); status.setColour (Label::textColourId, ui::lime); }
    else status.setText ({}, dontSendNotification);

    double m, b;
    bool black;
    { const ScopedLock sl (show.lock); m = show.master; b = show.bpm; black = show.black; }
    if (! master.isMouseButtonDown() && std::abs (master.getValue() - m) > 0.5) master.setValue (m, sendNotificationSync);
    if (std::abs (bpm.getValue() - b) > 0.5) bpm.setValue (b, dontSendNotification);
    bBlack.setToggleState (black, dontSendNotification);
    if (transport.isPlaying())
    {
        bool showOn;
        { const ScopedLock sl (show.lock); showOn = show.playing >= 0; }
        bool muted = false;
        { const ScopedLock sl (show.lock); if (showOn && show.playing < (int) show.shows.size()) muted = show.shows[(size_t) show.playing].muted; }
        if (! showOn || muted) transport.stop();
        else
        {
            // El audio manda: el show sigue la posición real de la canción
            double audioMs = transport.getCurrentPosition() * 1000, target = Show::clockMs() - audioMs;
            const ScopedLock sl (show.lock);
            if (std::abs (show.showStart - target) > 15) show.showStart = target;
        }
    }
    if (dirty && Time::getMillisecondCounterHiRes() - lastSave > 2000) saveAutosave();
}

File MainComponent::userLibraryFile() const
{
    return File::getSpecialLocation (File::userApplicationDataDirectory).getChildFile ("G-Light").getChildFile ("mis-luminarias.json");
}

void MainComponent::deleteFixtures()
{
    if (show.sel.empty()) return;
    undoProject = show.project();
    int n = (int) show.sel.size();
    show.removeSelected();
    selectionChanged();
    refreshDeck();
    patchPage.patchChanged();
    edited();
    log (String (n) + (n == 1 ? u8 (" luminaria retirada") : u8 (" luminarias retiradas")) + u8 (" · Ctrl+Z para deshacer"));
}

void MainComponent::undo()
{
    if (! undoProject) return;
    show.load (*undoProject);
    undoProject.reset();
    show.sel.clear();
    selectionChanged();
    refreshDeck();
    patchPage.patchChanged();
    edited();
    log (u8 ("Deshecho: luminarias restauradas"));
}

void MainComponent::importProfile (const Profile& p)
{
    LibraryEntry e;
    e.maker = u8 ("Importado");
    e.model = p.name.isNotEmpty() ? p.name : String ("Perfil");
    e.type = u8 ("Perfil importado");
    e.modes = p.modes;
    library.addUser (e);
    if (patchPage.onLibraryChanged) patchPage.onLibraryChanged();
    setPage (3);
    patchPage.focusEntry (e.model);
    log (u8 ("Perfil agregado a Mis luminarias: ") + e.model);
}

bool MainComponent::keyPressed (const KeyPress& k)
{
    bool plain = ! k.getModifiers().isCommandDown() && ! k.getModifiers().isCtrlDown() && ! k.getModifiers().isAltDown();
    if (plain && k != KeyPress::escapeKey)
    {
        auto id = "Tecla " + k.getTextDescription();
        if (mapper.learn)
        {
            if (MidiMapper::continuous (mapper.learn->action)) return false;
            show.bindings[id] = *mapper.learn;
            mapper.learn.reset();
            log ("Asignado " + id); dirty = true; deck.repaint();
            return true;
        }
        auto it = show.bindings.find (id);
        if (it != show.bindings.end())
        {
            auto t = it->second;
            fire (t);
            if (t.action.startsWith ("grp:") && t.action.endsWith (":flash"))
            {
                int g = t.action.fromFirstOccurrenceOf (":", false, false).getIntValue();
                Timer::callAfterDelay (400, [safe = Component::SafePointer<MainComponent> (this), g] { if (safe) safe->setGroupFlash (g, false); });
            }
            return true;
        }
        if (page == 0 || page == 5)
        {
            if (k == KeyPress::rightKey) { show.next(); refreshDeck(); return true; }
            if (k == KeyPress::leftKey) { show.prev(); refreshDeck(); return true; }
            if (k == KeyPress::spaceKey) { show.togglePause(); return true; }
        }
    }
    if (k == KeyPress ('z', ModifierKeys::commandModifier, 0)) { undo(); return true; }
    if ((k == KeyPress::deleteKey || k == KeyPress::backspaceKey) && (page == 0 || page == 3) && ! show.sel.empty()) { deleteFixtures(); return true; }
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
    else if (t.action == "release") { show.releaseAll(); refreshDeck(); }
    else if (t.action == "next") { show.next(); refreshDeck(); }
    else if (t.action == "prev") { show.prev(); refreshDeck(); }
    else if (t.action == "pause") show.togglePause();
    else if (t.action == "blind") { bool b; { const ScopedLock sl (show.lock); b = show.blind; } show.setBlind (! b); log (! b ? u8 ("Salida congelada: podés preparar sin que se vea") : u8 ("Salida en vivo otra vez")); }
    else if (t.action.startsWith ("grp:"))
    {
        int g = t.action.fromFirstOccurrenceOf (":", false, false).getIntValue();
        auto what = t.action.fromLastOccurrenceOf (":", false, false);
        if (what == "flash") setGroupFlash (g, true);
        else
        {
            const ScopedLock sl (show.lock);
            if (g < 0 || g >= (int) show.groups.size()) return;
            if (what == "strobe") show.live (g).strobe = ! show.live (g).strobe;
            if (what == "solo") show.live (g).solo = ! show.live (g).solo;
        }
    }
    else if (t.action.startsWith ("fx:")) { show.toggleEffect (t.action.substring (3).getIntValue()); refreshDeck(); }
    else if (t.action.startsWith ("show:"))
    {
        int i = t.action.substring (5).getIntValue();
        bool on;
        { const ScopedLock sl (show.lock); on = show.playing == i; }
        if (on) stopShowPlayback(); else playShow (i);
    }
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
    auto go = [this] { show.clear(); currentFile = File(); settings().setValue ("lastFile", ""); selectionChanged(); refreshDeck(); setPage (3); };
    if (show.cues.empty()) return go();
    confirm ("Nuevo proyecto", u8 ("Se descartan el patch, las escenas y el mapa MIDI actuales. Guardá antes si los necesitás."), "Descartar", go);
}

void MainComponent::openFile()
{
    chooser = std::make_unique<FileChooser> (u8 ("Abrir proyecto, escena, perfil o archivo de otro programa"),
                                             currentFile.existsAsFile() ? currentFile.getParentDirectory() : File::getSpecialLocation (File::userDocumentsDirectory),
                                             "*.json;*.glscene;*.qxw;*.qxf;*.gdtf;*.mvr;*.asc;*.txt;*.lightkeyproj");
    chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc) {
        auto f = fc.getResult();
        if (f.existsAsFile()) openPath (f);
    });
}

void MainComponent::openPath (const File& file)
{
    Project p;
    auto ext = file.getFileExtension().toLowerCase();
    try
    {
        if (ext == ".lightkeyproj" || file.isDirectory())
            return info ("Lightkey", u8 ("Lightkey guarda sus proyectos en un formato cerrado que no está documentado, así que no se puede leer directamente.\n\n"
                                         "Para traer tu trabajo: (1) exportá el patch como MVR si tu versión lo permite y abrilo aquí; "
                                         "(2) para cada escena, enviá Art-Net desde Lightkey a esta PC y usá «Capturar Art-Net» en Escenas."));
        if (ext == ".qxf") return importProfile (parseQxf (file.loadFileAsString()));
        juce::MemoryBlock bytes;
        file.loadFileAsData (bytes);
        if (ext == ".gdtf") return importProfile (parseGdtf (bytes));
        if (ext == ".mvr") p = fromMvr (bytes);
        else
        {
            auto raw = file.loadFileAsString();
            auto lead = raw.trimStart();
            if (lead.startsWith ("<")) p = fromQLC (raw);
            else if (lead.startsWith ("{")) p = fromJson (JSON::parse (raw));
            else p = fromAscii (raw);
        }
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

void MainComponent::exportAscii()
{
    if (show.cues.empty()) return info ("USITT ASCII", u8 ("No hay escenas para exportar."));
    chooser = std::make_unique<FileChooser> ("Exportar USITT ASCII", File::getSpecialLocation (File::userDocumentsDirectory).getChildFile ("G-Light.asc"), "*.asc");
    chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::warnAboutOverwriting,
                          [this] (const FileChooser& fc) {
                              auto f = fc.getResult();
                              if (f == File()) return;
                              if (! f.hasFileExtension ("asc")) f = f.withFileExtension ("asc");
                              if (f.replaceWithText (toAscii (show.project()), false, false, "\r\n"))
                                  log (u8 ("Exportado ") + f.getFileName() + u8 (" · primer paso de cada escena, canal = dirección DMX"));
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

void MainComponent::profileDialog (std::shared_ptr<Profile> profile)
{
    if (locked()) return;
    StringArray modes;
    for (auto& m : profile->modes) modes.add (m.name);
    auto describe = [profile] (int i) {
        auto& m = profile->modes[(size_t) jlimit (0, (int) profile->modes.size() - 1, i)];
        String s = profile->name + "\n";
        for (int k = 0; k < m.channels.size(); ++k) s << (k + 1) << " " << m.channels[k] << (k + 1 < m.channels.size() ? u8 (" · ") : "");
        return s + u8 ("\nX es manual y parte de cero. Verificá obturador, movimiento y funciones especiales.");
    };
    form ("Importar perfil", describe (0),
          { { "mode", "Modo", modes[0], modes }, { "order", u8 ("Orden confirmado · D RGB W o X"), profile->modes[0].order, {} },
            { "u", "Universo (desde 0)", "0", {} }, { "a", u8 ("Dirección"), String (show.nextAddress (0)), {} }, { "n", "Cantidad", "1", {} } },
          { u8 ("Añadir modo revisado"), "Cancelar" },
          [this, profile] (int r, const Values& v) {
              if (r != 1) return;
              int idx = modesIndex (*profile, v.at ("mode"));
              auto& m = profile->modes[(size_t) idx];
              int u, a, n;
              auto order = v.at ("order").toUpperCase().removeCharacters (" ");
              if (! m.contiguous) return info ("Perfil", u8 ("Ese modo tiene canales salteados; no se puede añadir."));
              if (order.length() != m.channels.size() || ! parseInt (v.at ("u"), u, 0, 32767) || ! parseInt (v.at ("a"), a, 1, 512) || ! parseInt (v.at ("n"), n, 1, 128))
                  return info ("Perfil", u8 ("Revisá orden y cantidad."));
              try { show.add (profile->name, order, u, a, n); }
              catch (const Error& e) { return info ("Perfil", e.text()); }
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
}

int modesIndex (const QxfProfile& p, const String& name)
{
    for (size_t i = 0; i < p.modes.size(); ++i) if (p.modes[i].name == name) return (int) i;
    return 0;
}

void MainComponent::removeFixtures() { deleteFixtures(); }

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

void MainComponent::renameScene (int i)
{
    if (i < 0 || i >= (int) show.cues.size()) return;
    form ("Renombrar escena", {}, { { "name", "Nombre", show.cues[(size_t) i].name, {} } }, { "Guardar", "Cancelar" },
          [this, i] (int r, const Values& v) {
              if (r != 1 || v.at ("name").isEmpty()) return;
              show.renameCue (i, v.at ("name"));
              refreshDeck(); edited();
          });
}

bool MainComponent::loadAudio (const String& path)
{
    if (path == loadedAudio && audioSource) return true;
    if (! ensureAudio (false)) return false;
    File f (path);
    auto* reader = audioFormats().createReaderFor (f);
    if (reader == nullptr) { info ("Audio", u8 ("No se encontró o no se pudo leer ") + f.getFullPathName()); return false; }
    transport.stop();
    transport.setSource (nullptr);
    audioSource = std::make_unique<AudioFormatReaderSource> (reader, true);
    transport.setSource (audioSource.get(), 32768, &audioThread, reader->sampleRate);
    loadedAudio = path;
    return true;
}

void MainComponent::playShow (int i)
{
    String audio;
    {
        const ScopedLock sl (show.lock);
        if (i < 0 || i >= (int) show.shows.size()) return;
        if (! show.shows[(size_t) i].muted) audio = show.shows[(size_t) i].audio;
    }
    if (audio.isNotEmpty() && loadAudio (audio))
    {
        transport.setPosition (0);
        transport.start();
    }
    show.play (i);
    bpm.setValue (show.bpm, dontSendNotification);
}

void MainComponent::stopShowPlayback()
{
    transport.stop();
    show.stopShow();
}

void MainComponent::requestPeaks (const String& path)
{
    if (peaksPending.count (path) || ! File (path).existsAsFile()) return;
    peaksPending.insert (path);
    Thread::launch ([sp = Component::SafePointer<MainComponent> (this), path] {
        auto a = analyzeSong (File (path));
        MessageManager::callAsync ([sp, path, p = a.peaks] {
            if (sp == nullptr) return;
            sp->peaks[path] = p;
            sp->peaksPending.erase (path);
            sp->showPage.repaint();
        });
    });
}

void MainComponent::songToShow()
{
    if (show.rig.empty()) return info (u8 ("Show desde canción"), u8 ("Primero agregá luminarias en Luminarias."));
    chooser = std::make_unique<FileChooser> (u8 ("Elegí la canción"), File::getSpecialLocation (File::userMusicDirectory),
                                             "*.mp3;*.wav;*.m4a;*.aac;*.flac;*.ogg;*.aif;*.aiff;*.wma");
    chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc) {
        auto file = fc.getResult();
        if (! file.existsAsFile()) return;
        log (u8 ("Analizando «") + file.getFileNameWithoutExtension() + u8 ("»… (tempo y partes de la canción)"));
        Component::SafePointer<MainComponent> safe (this);
        Thread::launch ([sp = safe, file] {
            auto a = analyzeSong (file);
            MessageManager::callAsync ([sp, file, a] {
                if (sp == nullptr) return;
                auto& self = *sp;
                if (a.error.isNotEmpty() || a.sections.empty()) { self.log ({}); return info (u8 ("Show desde canción"), a.error.isNotEmpty() ? a.error : u8 ("No se detectaron partes en la canción.")); }
                auto title = file.getFileNameWithoutExtension();
                self.show.addPage (title);
                int page = self.show.pages.size() - 1;
                auto g = buildSongShow (a, self.show.rig, title, page);
                int base = (int) self.show.cues.size();
                for (auto& q : g.cues) self.show.addCue (q);
                for (auto& b : g.timeline.blocks) b.cue += base;
                g.timeline.audio = file.getFullPathName();
                int index;
                {
                    const ScopedLock sl (self.show.lock);
                    self.show.shows.push_back (g.timeline);
                    index = (int) self.show.shows.size() - 1;
                }
                self.peaks[file.getFullPathName()] = a.peaks;
                self.dirty = true;
                self.refreshDeck();
                self.setPage (2);
                self.showPage.selectShow (index);
                int counts[3] = { 0, 0, 0 };
                for (auto& s : a.sections) ++counts[s.level];
                int secs = (int) a.duration;
                self.log (u8 ("Show creado · ") + String (a.bpm, 1) + " BPM");
                info (u8 ("Show desde canción"),
                      u8 ("«") + title + u8 ("» · ") + String (secs / 60) + ":" + String (secs % 60).paddedLeft ('0', 2) + u8 (" · tempo ") + String (a.bpm, 1) + " BPM\n"
                      + String ((int) a.sections.size()) + u8 (" partes: ") + String (counts[0]) + " suaves, " + String (counts[1]) + " medias y " + String (counts[2]) + " fuertes.\n\n"
                      + u8 ("Las escenas quedaron en la página «") + title + u8 ("» del banco. Tocá ▶ Reproducir: la canción suena por la salida de audio de la PC y las luces la siguen. ")
                      + u8 ("Podés mover o cambiar cualquier bloque, o editar las escenas."));
            });
        });
    });
}

void MainComponent::selectPage (int p)
{
    pageTabs.page = p;
    { const ScopedLock sl (show.lock); show.deckPage = p; }
    refreshDeck();
}

void MainComponent::pageMenu (int p)
{
    PopupMenu m;
    m.addSectionHeader (show.pages[p]);
    m.addItem (1, "Renombrar");
    m.addItem (2, u8 ("Eliminar página (sus escenas pasan a «") + show.pages[0] + u8 ("»)"), p > 0);
    m.showMenuAsync (PopupMenu::Options(), [this, p] (int r) {
        if (r == 1)
            form (u8 ("Renombrar página"), {}, { { "name", "Nombre", show.pages[p], {} } }, { "Guardar", "Cancelar" },
                  [this, p] (int res, const Values& v) { if (res == 1) { show.renamePage (p, v.at ("name")); refreshDeck(); } });
        else if (r == 2) { show.deletePage (p); selectPage (-1); }
    });
}

void MainComponent::timingDialog (int i)
{
    if (i < 0 || i >= (int) show.cues.size()) return;
    auto& q = show.cues[(size_t) i];
    form (u8 ("Tiempos de «") + q.name + u8 ("»"),
          u8 ("Cada paso dura la cantidad de pulsos indicada (sigue el BPM o el Tap). El fundido es la parte del paso que tarda en pasar al siguiente: 0 % = corte seco, 100 % = transición continua."),
          { { "beats", u8 ("Pulsos por paso"), String (q.beats, 2), {} }, { "fade", "Fundido (%)", String (roundToInt (q.fade * 100)), {} } },
          { "Guardar", "Cancelar" },
          [this, i] (int r, const Values& v) {
              double beats, fade;
              if (r != 1) return;
              if (! parseNum (v.at ("beats"), beats, 0.25, 256) || ! parseNum (v.at ("fade"), fade, 0, 100))
                  return info ("Tiempos", u8 ("Pulsos de 0,25 a 256 y fundido de 0 a 100 %."));
              show.setCueTiming (i, beats, fade / 100);
              refreshDeck(); edited();
          });
}

void MainComponent::playbackDialog (int i)
{
    if (i < 0 || i >= (int) show.cues.size()) return;
    auto& q = show.cues[(size_t) i];
    StringArray thenOpts { u8 ("Quedarse en el último paso"), u8 ("Apagarse (con su fundido de salida)") };
    for (int k = 0; k < (int) show.cues.size(); ++k)
        if (k != i && ! show.cues[(size_t) k].layer) thenOpts.add (u8 ("Saltar a · ") + String (k + 1).paddedLeft ('0', 2) + " " + show.cues[(size_t) k].name);
    String thenText = thenOpts[q.then == -2 ? 1 : 0];
    if (q.then >= 0) thenText = u8 ("Saltar a · ") + String (q.then + 1).paddedLeft ('0', 2) + " " + show.cues[(size_t) q.then].name;
    form (u8 ("Reproducción «") + q.name + u8 ("»"),
          u8 ("Fundido de entrada: cuánto tarda en aparecer al tocarla. Fundido de salida: cuánto tarda en irse con STOP.\n"
              "Vueltas: 0 = se repite sin fin. Con 1 o más, al terminar hace lo que elijas abajo (por ejemplo, pasar sola a la siguiente escena)."),
          { { "in", "Fundido de entrada (s)", String (q.inMs / 1000.0, 1), {} },
            { "out", "Fundido de salida (s)", String (q.outMs / 1000.0, 1), {} },
            { "rep", "Vueltas", String (q.repeat), {} },
            { "then", "Al terminar", thenText, thenOpts } },
          { "Guardar", "Cancelar" },
          [this, i] (int r, const Values& v) {
              double a, b, n;
              if (r != 1) return;
              if (! parseNum (v.at ("in"), a, 0, 60) || ! parseNum (v.at ("out"), b, 0, 60) || ! parseNum (v.at ("rep"), n, 0, 999))
                  return info (u8 ("Reproducción"), u8 ("Fundidos de 0 a 60 s y vueltas de 0 a 999."));
              auto t = v.at ("then");
              int then = t.startsWith (u8 ("Apagarse")) ? -2 : -1;
              if (t.startsWith (u8 ("Saltar a · "))) then = t.fromFirstOccurrenceOf (u8 ("· "), false, false).getIntValue() - 1;
              show.setPlayback (i, a * 1000, b * 1000, (int) n, then);
              refreshDeck(); edited();
          });
}

void MainComponent::selectGroup (int i)
{
    {
        const ScopedLock sl (show.lock);
        if (i < 0 || i >= (int) show.groups.size()) return;
        show.sel = std::set<int> (show.groups[(size_t) i].fixtures.begin(), show.groups[(size_t) i].fixtures.end());
    }
    selectionChanged();
    log (u8 ("Grupo «") + show.groups[(size_t) i].name + u8 ("» seleccionado"));
}

void MainComponent::addGroup()
{
    if (show.sel.empty()) return info ("Grupo", u8 ("Primero seleccioná luces en Escenas (o en la lista de la izquierda) y después creá el grupo."));
    form ("Nuevo grupo", String ((int) show.sel.size()) + u8 (" luces seleccionadas."),
          { { "name", "Nombre", "Grupo " + String ((int) show.groups.size() + 1), {} } },
          { "Crear", "Cancelar" },
          [this] (int r, const Values& v) {
              if (r != 1) return;
              static const char* colors[] = { "#598ff1", "#37b7ff", "#12bca1", "#c8f577", "#ffd24a", "#ff893a", "#ff4b4b", "#ff5fd2", "#a385ff" };
              Group g;
              g.name = v.at ("name").trim().isEmpty() ? "Grupo" : v.at ("name").trim();
              g.fixtures.assign (show.sel.begin(), show.sel.end());
              g.color = colors[show.groups.size() % 9];
              show.addGroup (g);
              mixerPage.rebuild(); edited();
          });
}

void MainComponent::groupMenu (int i)
{
    if (i < 0 || i >= (int) show.groups.size()) return;
    PopupMenu m;
    m.addSectionHeader (show.groups[(size_t) i].name);
    m.addItem (1, "Seleccionar sus luces");
    m.addItem (2, "Renombrar");
    m.addItem (3, u8 ("Usar las luces seleccionadas"), ! show.sel.empty());
    m.addSeparator();
    m.addItem (4, "Eliminar grupo");
    m.showMenuAsync (PopupMenu::Options(), [this, i] (int r) {
        if (i >= (int) show.groups.size()) return;
        auto g = show.groups[(size_t) i];
        if (r == 1) selectGroup (i);
        else if (r == 2)
            form ("Renombrar grupo", {}, { { "name", "Nombre", g.name, {} } }, { "Guardar", "Cancelar" },
                  [this, i, g] (int rr, const Values& v) mutable {
                      if (rr != 1 || v.at ("name").trim().isEmpty()) return;
                      g.name = v.at ("name").trim(); show.updateGroup (i, g); mixerPage.repaint(); mixerPage.rebuild(); edited();
                  });
        else if (r == 3) { g.fixtures.assign (show.sel.begin(), show.sel.end()); show.updateGroup (i, g); mixerPage.rebuild(); edited(); }
        else if (r == 4)
            confirm ("Eliminar grupo", u8 ("¿Eliminar «") + g.name + u8 ("»? Las luces no se borran."), "Eliminar",
                     [this, i] { show.deleteGroup (i); mixerPage.rebuild(); edited(); });
    });
}

void MainComponent::setGroupFlash (int g, bool on)
{
    const ScopedLock sl (show.lock);
    if (g >= 0 && g < (int) show.groups.size()) show.live (g).flash = on;
}

bool MainComponent::ensureAudio (bool input)
{
    if (! audioReady)
    {
        auto xml = parseXML (settings().getValue ("audioState"));
        auto err = audioDevices.initialise (input ? 2 : 0, 2, xml.get(), true);
        if (err.isNotEmpty()) { info ("Audio", u8 ("No se pudo abrir el audio: ") + err); return false; }
        audioDevices.addAudioCallback (&audioPlayer);
        audioPlayer.setSource (&transport);
        audioThread.startThread();
        audioReady = true;
    }
    if (input)
    {
        auto setup = audioDevices.getAudioDeviceSetup();
        if (auto* dev = audioDevices.getCurrentAudioDevice(); dev != nullptr && dev->getActiveInputChannels().isZero()
                                                              && ! dev->getInputChannelNames().isEmpty())
        {
            setup.useDefaultInputChannels = true;
            audioDevices.setAudioDeviceSetup (setup, true);
        }
        if (! soundOpen) { audioDevices.addAudioCallback (&sound); soundOpen = true; }
    }
    return true;
}

void MainComponent::audioSetup()
{
    if (! ensureAudio (true)) return;
    auto* sel = new AudioDeviceSelectorComponent (audioDevices, 1, 2, 0, 2, false, false, true, false);
    sel->setSize (560, 420);
    DialogWindow::LaunchOptions o;
    o.content.setOwned (sel);
    o.dialogTitle = u8 ("Audio de entrada (micrófono, consola o interfaz)");
    o.dialogBackgroundColour = ui::panel;
    o.escapeKeyTriggersCloseButton = true;
    o.useNativeTitleBar = true;
    o.resizable = false;
    auto* w = o.launchAsync();
    if (w != nullptr)
        w->enterModalState (true, ModalCallbackFunction::create ([this] (int) {
            if (auto xml = audioDevices.createStateXml()) settings().setValue ("audioState", xml->toString());
            if (soundOpen) { audioDevices.removeAudioCallback (&sound); audioDevices.addAudioCallback (&sound); }
        }), true);
}

void MainComponent::applyOsc (bool on, int port)
{
    if (osc) { osc->removeListener (this); osc->disconnect(); osc.reset(); }
    oscOn = false; oscError.clear(); oscPort = port;
    if (on)
    {
        osc = std::make_unique<OSCReceiver>();
        if (osc->connect (port))
        {
            osc->addListener (this);
            oscOn = true;
            log (u8 ("OSC escuchando en el puerto ") + String (port));
        }
        else
        {
            osc.reset();
            oscError = u8 ("No se pudo abrir el puerto ") + String (port) + u8 (" (¿otro programa lo usa?)");
            log (oscError);
        }
    }
    settings().setValue ("osc", oscOn);
    settings().setValue ("oscPort", port);
}

void MainComponent::oscMessageReceived (const OSCMessage& m)
{
    auto addr = m.getAddressPattern().toString();
    float val = 1;
    if (m.size() > 0)
    {
        if (m[0].isFloat32()) val = m[0].getFloat32();
        else if (m[0].isInt32()) val = (float) m[0].getInt32();
    }
    signal.setText ("OSC " + addr + (m.size() > 0 ? " " + String (val, 2) : String()), dontSendNotification);
    auto pct = [val] { return val <= 1.0f ? (int) std::lround (val * 100) : val <= 100 ? (int) std::lround (val) : (int) std::lround (val * 100 / 127); };
    auto id = "OSC " + addr;
    if (mapper.learn)
    {
        show.bindings[id] = *mapper.learn;
        mapper.learn.reset();
        log ("Asignado " + id); dirty = true; deck.repaint();
        return;
    }
    if (auto it = show.bindings.find (id); it != show.bindings.end())
    {
        auto t = it->second;
        if (MidiMapper::continuous (t.action)) { if (t.action == "master") master.setValue (pct()); else mapper.value (t, pct()); }
        else if (val > 0) fire (t);
        else mapper.release (t);
        return;
    }
    auto parts = StringArray::fromTokens (addr, "/", {});
    parts.removeEmptyStrings();
    if (parts.size() < 2 || parts[0] != "glight") return;
    auto cmd = parts[1];
    int n = parts.size() > 2 ? parts[2].getIntValue() - 1 : -1;
    if (cmd == "cue" && n >= 0 && n < (int) show.cues.size()) { if (val > 0) { show.go (n); refreshDeck(); } }
    else if (cmd == "fx" && n >= 0 && val > 0) fire ({ -1, "fx:" + String (n) });
    else if (cmd == "master") master.setValue (pct());
    else if (cmd == "group" && n >= 0)
    {
        auto what = parts.size() > 3 ? parts[3] : String ("level");
        if (what == "flash") setGroupFlash (n, val > 0);
        else if (what == "level") mapper.value ({ -1, "grp:" + String (n) + ":level" }, pct());
        else if (val > 0) fire ({ -1, "grp:" + String (n) + ":" + what });
    }
    else if (cmd == "blind") show.setBlind (val > 0);
    else if (val > 0 && StringArray { "next", "prev", "pause", "stop", "release", "tap" }.contains (cmd)) fire ({ -1, cmd });
    else if (val > 0 && cmd == "blackout") toggleBlackout();
}

void MainComponent::layerDialog (int i)
{
    if (i < 0 || i >= (int) show.cues.size()) return;
    auto& q = show.cues[(size_t) i];
    form (u8 ("Capa «") + q.name + u8 ("»"),
          u8 ("Prioridad: si dos capas usan la misma luz, se ve la de número mayor (0 a 9).\nFundidos: cuánto tarda la capa en aparecer y en irse."),
          { { "prio", "Prioridad", String (q.priority), { "0", "1", "2", "3", "4", "5", "6", "7", "8", "9" } },
            { "in", "Fundido de entrada (s)", String (q.fadeIn / 1000.0, 1), {} },
            { "out", "Fundido de salida (s)", String (q.fadeOut / 1000.0, 1), {} } },
          { "Guardar", "Cancelar" },
          [this, i] (int r, const Values& v) {
              double a, b;
              if (r != 1) return;
              if (! parseNum (v.at ("in"), a, 0, 60) || ! parseNum (v.at ("out"), b, 0, 60))
                  return info ("Capa", u8 ("Fundidos de 0 a 60 segundos."));
              show.setLayerOptions (i, v.at ("prio").getIntValue(), a * 1000, b * 1000);
              edited();
          });
}

void MainComponent::effectDialog (int i)
{
    bool editing = i >= 0 && i < (int) show.effects.size();
    if (! editing && show.sel.empty() && show.rig.empty()) return info ("Efecto", u8 ("Primero agregá luminarias."));
    Effect e;
    if (editing) e = show.effects[(size_t) i];
    else e.name = "Efecto " + String ((int) show.effects.size() + 1);
    StringArray pals { u8 ("— (arcoíris)") };
    for (auto& [n, c] : palettes()) pals.add (n);
    String pal = pals[0];
    for (auto& [n, c] : palettes()) if (c == e.palette) pal = n;
    StringArray speeds { "1/4", "1/2", "1", "2", "4", "8", "16" };
    auto beatsText = e.beats == 0.25 ? String ("1/4") : e.beats == 0.5 ? String ("1/2") : String ((int) e.beats);
    int lights = editing ? (int) e.fixtures.size() : (show.sel.empty() ? (int) show.rig.size() : (int) show.sel.size());
    form (editing ? u8 ("Editar efecto") : u8 ("Nuevo efecto"),
          u8 ("Pulso, Persecución y Estrobo mueven la intensidad de lo que ya está encendido. Arcoíris y Colores cambian el color.\n"
              "Desfase: 0 % = todas las luces juntas, 100 % = repartidas en ola.\nLuces: ")
              + (editing ? String (lights) + u8 (" (para cambiarlas, seleccioná otras y usá el menú del efecto)")
                         : String (lights) + (show.sel.empty() ? u8 (" (todas; seleccioná algunas antes para limitarlo)") : u8 (" seleccionadas"))),
          { { "name", "Nombre", e.name, {} },
            { "kind", "Tipo", e.kind, effectKinds() },
            { "pal", "Colores", pal, pals },
            { "beats", u8 ("Pulsos por ciclo"), beatsText, speeds },
            { "size", u8 ("Tamaño (%)"), String (roundToInt (e.size)), {} },
            { "spread", "Desfase (%)", String (roundToInt (e.spread)), {} } },
          { editing ? "Guardar" : "Crear y encender", "Cancelar" },
          [this, i, editing, e] (int r, const Values& v) mutable {
              double size, spread;
              if (r != 1) return;
              if (! parseNum (v.at ("size"), size, 0, 100) || ! parseNum (v.at ("spread"), spread, 0, 100))
                  return info ("Efecto", u8 ("Tamaño y desfase de 0 a 100 %."));
              bool defaultName = v.at ("name").trim().isEmpty() || (! editing && v.at ("name").trim() == e.name);
              e.kind = v.at ("kind");
              e.name = defaultName ? e.kind : v.at ("name").trim();
              auto it = palettes().find (v.at ("pal"));
              e.palette = it != palettes().end() ? it->second : StringArray();
              auto b = v.at ("beats");
              e.beats = b == "1/4" ? 0.25 : b == "1/2" ? 0.5 : jmax (0.25, b.getDoubleValue());
              e.size = size; e.spread = spread;
              if (editing) { show.updateEffect (i, e); log (u8 ("Efecto actualizado")); }
              else
              {
                  if (show.sel.empty()) for (int k = 0; k < (int) show.rig.size(); ++k) e.fixtures.push_back (k);
                  else e.fixtures.assign (show.sel.begin(), show.sel.end());
                  show.addEffect (e);
                  show.toggleEffect ((int) show.effects.size() - 1);
                  log (u8 ("Efecto «") + e.name + u8 ("» encendido · tocalo otra vez para apagarlo"));
              }
              fxBar.repaint(); edited();
          });
}

void MainComponent::effectMenu (int i)
{
    if (i < 0 || i >= (int) show.effects.size()) return;
    PopupMenu m;
    m.addSectionHeader (show.effects[(size_t) i].name);
    m.addItem (1, u8 ("Editar…"));
    m.addItem (2, u8 ("Usar las luces seleccionadas"), ! show.sel.empty());
    m.addItem (3, "Duplicar");
    m.addSeparator();
    m.addItem (4, "Eliminar");
    m.showMenuAsync (PopupMenu::Options(), [this, i] (int r) {
        if (i >= (int) show.effects.size()) return;
        if (r == 1) return effectDialog (i);
        auto e = show.effects[(size_t) i];
        if (r == 2) { e.fixtures.assign (show.sel.begin(), show.sel.end()); show.updateEffect (i, e); log (u8 ("El efecto usa ") + String ((int) e.fixtures.size()) + " luces"); }
        else if (r == 3) { e.name << " 2"; show.addEffect (e); }
        else if (r == 4) return confirm ("Eliminar efecto", u8 ("¿Eliminar «") + e.name + u8 ("»?"), "Eliminar", [this, i] { show.deleteEffect (i); fxBar.repaint(); edited(); });
        else return;
        fxBar.repaint(); edited();
    });
}

void MainComponent::addStep()
{
    if (stepTarget < 0 || stepTarget >= (int) show.cues.size())
        return info (u8 ("Agregar paso"), u8 ("Tocá primero la escena a la que querés agregar el paso. Después armá las luces como quieras y tocá «＋ Paso»."));
    if (show.cues[(size_t) stepTarget].timed())
        return info (u8 ("Agregar paso"), u8 ("Esa escena viene de QLC+ con tiempos propios; duplicala o creá una nueva."));
    show.addStep (stepTarget);
    refreshDeck(); edited();
    log (u8 ("Paso ") + String ((int) show.cues[(size_t) stepTarget].frames.size()) + u8 (" agregado a «") + show.cues[(size_t) stepTarget].name + u8 ("»"));
}

void MainComponent::cueMenu (int i)
{
    if (i < 0 || i >= (int) show.cues.size()) return;
    PopupMenu colors;
    const std::pair<const char*, const char*> palette[] = { { "Azul", "#598ff1" }, { "Celeste", "#37b7ff" }, { "Verde", "#12bca1" }, { "Lima", "#c8f577" },
                                                           { "Amarillo", "#ffd24a" }, { "Naranja", "#ff893a" }, { "Rojo", "#ff4b4b" }, { "Rosa", "#ff5fd2" },
                                                           { "Violeta", "#a385ff" }, { "Blanco", "#e8e8e8" } };
    int id = 100;
    for (auto& [n, c] : palette)
    {
        PopupMenu::Item it (n);
        it.itemID = id++;
        it.colour = Colour (0xff000000 | parseHex (c));
        colors.addItem (it);
    }
    PopupMenu m;
    m.addSectionHeader (show.cues[(size_t) i].name);
    m.addItem (1, "Renombrar");
    m.addSubMenu ("Color", colors);
    m.addItem (2, "Duplicar");
    m.addItem (3, u8 ("Actualizar con lo que se ve ahora"));
    m.addItem (7, u8 ("Agregar paso con lo que se ve ahora"), ! show.cues[(size_t) i].timed());
    m.addItem (8, u8 ("Quitar último paso"), show.cues[(size_t) i].frames.size() > 1 && ! show.cues[(size_t) i].timed());
    m.addItem (9, u8 ("Tiempos (velocidad y fundido)…"));
    m.addItem (13, u8 ("Reproducción: repetir, saltar a, fundidos…"));
    m.addItem (14, u8 ("Asignar MIDI, tecla u OSC…"));
    m.addSeparator();
    m.addItem (10, u8 ("Usar como capa (encima de la escena principal)"), true, show.cues[(size_t) i].layer);
    m.addItem (11, u8 ("Capa: solo las luces seleccionadas"), show.cues[(size_t) i].layer && ! show.sel.empty());
    m.addItem (12, u8 ("Capa: prioridad y fundidos…"), show.cues[(size_t) i].layer);
    PopupMenu pagesMenu;
    for (int p = 0; p < show.pages.size(); ++p) pagesMenu.addItem (200 + p, show.pages[p], true, show.cues[(size_t) i].page == p);
    m.addSubMenu (u8 ("Mover a página"), pagesMenu);
    m.addSeparator();
    m.addItem (4, u8 ("Mover a la izquierda"), i > 0);
    m.addItem (5, u8 ("Mover a la derecha"), i + 1 < (int) show.cues.size());
    m.addSeparator();
    m.addItem (6, "Eliminar");
    m.showMenuAsync (PopupMenu::Options(), [this, i] (int r) {
        if (r == 1) return renameScene (i);
        if (r == 2) show.duplicateCue (i);
        else if (r == 3)
            return confirm ("Actualizar escena", u8 ("¿Reemplazar «") + show.cues[(size_t) i].name + u8 ("» con el estado actual de las luces?"), "Actualizar",
                            [this, i] { show.updateCue (i); refreshDeck(); edited(); log (u8 ("Escena actualizada")); });
        else if (r == 7) { show.addStep (i); stepTarget = i; log (u8 ("Paso agregado a «") + show.cues[(size_t) i].name + u8 ("»")); }
        else if (r == 8) show.removeLastStep (i);
        else if (r == 9) return timingDialog (i);
        else if (r == 10)
        {
            bool layer = ! show.cues[(size_t) i].layer;
            show.setLayer (i, layer, {});
            if (layer)
                info (u8 ("Escena como capa"), u8 ("«") + show.cues[(size_t) i].name
                      + u8 ("» ahora se enciende y apaga ENCIMA de la escena principal, sin reemplazarla. Solo toca las luces que tiene encendidas "
                            "(o elegí luces y usá «Capa: solo las luces seleccionadas»).\n\nPodés tener varias capas a la vez; si dos usan la misma luz, gana la de mayor prioridad."));
        }
        else if (r == 11)
        {
            std::vector<int> m (show.sel.begin(), show.sel.end());
            show.setLayer (i, true, m);
            log (u8 ("La capa «") + show.cues[(size_t) i].name + u8 ("» usa ") + String ((int) m.size()) + " luces");
        }
        else if (r == 12) return layerDialog (i);
        else if (r == 13) return playbackDialog (i);
        else if (r == 14) return controlWindow (Target { i, {} });
        else if (r >= 200 && r < 200 + show.pages.size()) show.setCuePage (i, r - 200);
        else if (r == 4) show.moveCue (i, i - 1);
        else if (r == 5) show.moveCue (i, i + 1);
        else if (r == 6)
            return confirm ("Eliminar escena", u8 ("¿Eliminar «") + show.cues[(size_t) i].name + u8 ("» y sus asignaciones MIDI?"), "Eliminar",
                            [this, i] { show.deleteCue (i); refreshDeck(); edited(); });
        else if (r >= 100 && r < 110)
        {
            const char* hex[] = { "#598ff1", "#37b7ff", "#12bca1", "#c8f577", "#ffd24a", "#ff893a", "#ff4b4b", "#ff5fd2", "#a385ff", "#e8e8e8" };
            show.recolorCue (i, hex[r - 100]);
        }
        else return;
        refreshDeck(); edited();
    });
}

void MainComponent::captureArtNet()
{
    if (capturing) return;
    if (control || show.rig.empty())
        return info ("Capturar Art-Net", u8 ("Prepará el patch y desactivá el control de QLC+ primero."));
    std::map<int, int> required;
    for (auto& f : show.rig) required[f.u] = jmax (required[f.u], f.a + f.ch.length() - 1);
    auto rig = show.rig;
    capturing = true;
    bListen.setButtonText (u8 ("Escuchando 5 s…"));
    bListen.setEnabled (false);
    captureThread = true;
    Thread::launch ([sp = Component::SafePointer<MainComponent> (this), eng = &engine, flag = &captureThread, required, rig] {
        auto result = eng->capture (required);
        *flag = false;
        MessageManager::callAsync ([sp, result, rig] {
            if (sp == nullptr) return;
            auto& self = *sp;
            self.capturing = false;
            self.bListen.setButtonText ("Capturar Art-Net");
            self.bListen.setEnabled (true);
            if (result.error.isNotEmpty()) return info ("Capturar Art-Net", result.error);
            if (! self.show.samePatch (rig) || self.control)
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
    if (t.action == "release") return u8 ("Soltar capas y efectos");
    if (t.action == "next") return "Escena siguiente";
    if (t.action == "prev") return "Escena anterior";
    if (t.action == "pause") return "Pausa";
    if (t.action == "blind") return "Congelar salida";
    if (t.action.startsWith ("grp:"))
    {
        int g = t.action.fromFirstOccurrenceOf (":", false, false).getIntValue();
        auto what = t.action.fromLastOccurrenceOf (":", false, false);
        auto name = g < (int) show.groups.size() ? show.groups[(size_t) g].name : String (g + 1);
        return u8 ("Grupo ") + name + u8 (" · ") + (what == "level" ? String ("Fader (CC)") : what == "flash" ? String ("Flash") : what == "strobe" ? String ("Estrobo") : String ("Solo"));
    }
    if (t.action.startsWith ("fx:"))
    {
        int i = t.action.substring (3).getIntValue();
        return u8 ("Efecto · ") + (i < (int) show.effects.size() ? show.effects[(size_t) i].name : String (i + 1));
    }
    if (t.action.startsWith ("show:"))
    {
        int i = t.action.substring (5).getIntValue();
        return u8 ("Show ▶/■ · ") + (i < (int) show.shows.size() ? show.shows[(size_t) i].name : String (i + 1));
    }
    for (auto& w : widgets) if (w.key == t.action) return u8 ("QLC+ · ") + w.caption;
    return t.action.startsWith ("qlc:") ? u8 ("QLC+ (sin conectar)") : t.action;
}

void MainComponent::learnDialog()
{
    auto targets = std::make_shared<std::vector<Target>>();
    for (int i = 0; i < (int) show.cues.size(); ++i) targets->push_back ({ i, {} });
    for (auto a : { "master", "bo", "stop", "tap", "release", "next", "prev", "pause", "blind" }) targets->push_back ({ -1, a });
    for (int g = 0; g < (int) show.groups.size(); ++g)
        for (auto w : { "level", "flash", "strobe", "solo" }) targets->push_back ({ -1, "grp:" + String (g) + ":" + w });
    for (int i = 0; i < (int) show.effects.size(); ++i) targets->push_back ({ -1, "fx:" + String (i) });
    for (int i = 0; i < (int) show.shows.size(); ++i) targets->push_back ({ -1, "show:" + String (i) });
    for (auto& w : widgets) targets->push_back ({ -1, w.key });
    StringArray names;
    for (size_t i = 0; i < targets->size(); ++i) names.add (String ((int) i + 1).paddedLeft ('0', 2) + u8 (" · ") + targetName (show, widgets, (*targets)[i]));
    form ("Aprender MIDI", u8 ("Elegí el destino y tocá «Esperar mensaje». Después enviá una nota, CC o Program Change, un mensaje OSC o apretá una tecla.\nMaster y los faders de grupo requieren CC. Una asignación nueva reemplaza la anterior para ese mensaje."),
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
void MainComponent::applyRouting (Routing r, int count)
{
    if (control && std::any_of (r.begin(), r.end(), [] (auto& x) { return x.mode != Out::off; }))
        return info ("Conexiones", u8 ("Desactivá el control de QLC+ primero. El control remoto y la salida propia son excluyentes."));
    auto problem = routingCheck (r);
    if (problem.isNotEmpty()) return info ("Conexiones", problem);
    bool wasOn = engine.emitting();
    bool turningOn = std::any_of (r.begin(), r.end(), [] (auto& x) { return x.mode != Out::off; });
    if (turningOn && ! wasOn) { const ScopedLock sl (show.lock); show.black = true; }
    universes = jlimit (1, 16, count);
    settings().setValue ("universes", universes);
    settings().setValue ("io", JSON::toString (routingToVar (r), true));
    engine.setRouting (r);
    log (! turningOn ? String (u8 ("Salidas DMX apagadas"))
         : wasOn ? String (u8 ("Salidas actualizadas"))
                 : u8 ("Salidas activas en blackout · levantá Blackout para emitir"));
    ioPage.load (ioState());
}

void MainComponent::applyWeb (bool on, int port, const String& pin)
{
    settings().setValue ("web", on);
    settings().setValue ("webPort", port);
    settings().setValue ("webPin", pin);
    if (! on) { web.stop(); return log ("Control web apagado"); }
    if (! web.start (port, pin)) return info ("Control web", "No se pudo abrir el puerto " + String (port) + u8 (". Probá otro (por ejemplo 8090)."));
    auto list = web.urls();
    log (list.isEmpty() ? u8 ("Control web activo, pero esta PC no tiene IP de red local") : u8 ("Control web: ") + list.joinIntoString ("  "));
}

IOPage::State MainComponent::ioState()
{
    IOPage::State s;
    s.routing = engine.emitting() || engine.listening() ? engine.routing() : routingFromVar (JSON::parse (settings().getValue ("io")));
    int maxU = 0;
    for (auto& f : show.rig) maxU = jmax (maxU, f.u + 1);
    s.universes = jlimit (1, 16, jmax (universes, maxU));
    s.fixturesPerUniverse.assign (16, 0);
    for (auto& f : show.rig) if (f.u < 16) ++s.fixturesPerUniverse[(size_t) f.u];
    s.midiPorts = midiPorts;
    s.clockPort = mapper.clockPort;
    s.web = web.running();
    s.webPort = settings().getIntValue ("webPort", 8080);
    s.webPin = settings().getValue ("webPin");
    s.webUrls = web.urls();
    s.qlcConnected = qlc != nullptr;
    s.osc = oscOn; s.oscPort = oscPort; s.oscError = oscError;
    return s;
}

void MainComponent::recordDesk()
{
    form ("Grabar escena del desk", u8 ("Guarda el estado actual con los valores fijos de Canales como una escena nueva."),
          { { "name", "Nombre", "Desk " + String ((int) show.cues.size() + 1), {} } }, { "Grabar", "Cancelar" },
          [this] (int r, const Values& v) {
              if (r != 1 || v.at ("name").isEmpty()) return;
              Cue q;
              q.name = v.at ("name"); q.color = "#8fd3ff"; q.frames = { show.deskFrame() }; q.beats = 2; q.fade = .5;
              show.addCue (q);
              refreshDeck(); edited();
              log (u8 ("Escena grabada · podés liberar el desk"));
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
