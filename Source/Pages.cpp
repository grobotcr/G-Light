#include "Pages.h"

namespace gl
{
using namespace juce;

static String u8 (const char* s) { return String::fromUTF8 (s); }
static Colour fixtureColour (int i) { return Colour::fromHSV (std::fmod (i * 0.137f, 1.0f), 0.55f, 0.95f, 1.0f); }

static std::pair<int, int> fixtureAt (const Rig& rig, int u, int ch)   // ch desde 0
{
    for (int i = 0; i < (int) rig.size(); ++i)
    {
        auto& f = rig[(size_t) i];
        if (f.u == u && ch >= f.a - 1 && ch < f.a - 1 + f.ch.length()) return { i, ch - (f.a - 1) };
    }
    return { -1, -1 };
}

StringArray universeNames (int count, const Rig& rig)
{
    StringArray out;
    for (int u = 0; u < count; ++u)
    {
        int n = 0;
        for (auto& f : rig) if (f.u == u) ++n;
        out.add ("Universo " + String (u + 1) + (n ? u8 (" · ") + String (n) + " luces" : String()));
    }
    return out;
}

static void styleLabel (Label& l, float size, Colour c, bool bold = false)
{
    l.setFont (ui::font (size, bold));
    l.setColour (Label::textColourId, c);
}

// ================================================================ Simple Desk
Rectangle<float> FaderBank::slot (int i) const
{
    float w = getWidth() / (float) count;
    return { i * w + 3, 46, w - 6, (float) getHeight() - 46 - 30 };
}

int FaderBank::column (float x) const { return jlimit (0, count - 1, (int) (x / (getWidth() / (float) count))); }

void FaderBank::paint (Graphics& g)
{
    std::array<int, 512> fixed;
    fixed.fill (-1);
    {
        const ScopedLock sl (show.lock);
        if (auto it = show.desk.find (universe); it != show.desk.end()) fixed = it->second;
    }
    auto lv = live.find (universe);
    for (int i = 0; i < count; ++i)
    {
        int ch = first + i;
        auto r = slot (i);
        auto [fx, k] = fixtureAt (show.rig, universe, ch);
        int value = fixed[(size_t) ch] >= 0 ? fixed[(size_t) ch] : (lv != live.end() ? lv->second[(size_t) ch] : 0);
        bool held = fixed[(size_t) ch] >= 0;
        g.setColour (ui::text);
        g.setFont (ui::font (12.5f, true));
        g.drawText (String (ch + 1), (int) r.getX() - 2, 2, (int) r.getWidth() + 4, 16, Justification::centred);
        g.setFont (ui::font (10.5f));
        g.setColour (fx >= 0 ? fixtureColour (fx) : ui::dim.withAlpha (0.5f));
        String tag = fx >= 0 ? show.rig[(size_t) fx].name.substring (0, 7) : u8 ("—");
        g.drawText (tag, (int) r.getX() - 2, 17, (int) r.getWidth() + 4, 13, Justification::centred, false);
        if (fx >= 0) g.drawText (String::charToString (show.rig[(size_t) fx].ch[k]), (int) r.getX(), 30, (int) r.getWidth(), 13, Justification::centred);
        g.setColour (Colour (0xff1c1e23));
        g.fillRoundedRectangle (r, 4);
        auto fill = r.withTop (r.getBottom() - r.getHeight() * value / 255.0f);
        g.setColour (held ? ui::lime.withAlpha (0.85f) : Colour (0xff4a6a8a).withAlpha (0.8f));
        g.fillRoundedRectangle (fill, 4);
        g.setColour (held ? ui::lime : ui::edge);
        g.drawRoundedRectangle (r, 4, held ? 1.5f : 1.0f);
        g.setColour (held ? ui::lime : ui::dim);
        g.setFont (ui::font (12, held));
        g.drawText (String (value), (int) r.getX() - 4, getHeight() - 26, (int) r.getWidth() + 8, 18, Justification::centred);
    }
}

void FaderBank::set (int col, float y)
{
    auto r = slot (col);
    int v = roundToInt (jlimit (0.0f, 1.0f, (r.getBottom() - y) / r.getHeight()) * 255);
    show.setDesk (universe, first + col, v);
    if (onChange) onChange();
    repaint();
}

void FaderBank::mouseDown (const MouseEvent& e) { dragging = column (e.position.x); set (dragging, e.position.y); }
void FaderBank::mouseDrag (const MouseEvent& e) { if (dragging >= 0) set (dragging, e.position.y); }
void FaderBank::mouseDoubleClick (const MouseEvent& e)
{
    show.setDesk (universe, first + column (e.position.x), -1);
    if (onChange) onChange();
    repaint();
}

void FaderBank::mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w)
{
    int col = column (e.position.x), ch = first + col, value = 0;
    {
        const ScopedLock sl (show.lock);
        if (auto it = show.desk.find (universe); it != show.desk.end() && it->second[(size_t) ch] >= 0) value = it->second[(size_t) ch];
        else if (auto l = live.find (universe); l != live.end()) value = l->second[(size_t) ch];
    }
    show.setDesk (universe, ch, jlimit (0, 255, value + (w.deltaY > 0 ? 5 : -5)));
    if (onChange) onChange();
    repaint();
}

DeskPage::DeskPage (Show& s, const Levels& l) : show (s), bank (s, l)
{
    for (auto* c : std::initializer_list<Component*> { &bank, &universe, &prev, &next, &releaseU, &releaseAll, &record, &pageLabel, &help })
        addAndMakeVisible (c);
    styleLabel (pageLabel, 14, ui::text, true);
    pageLabel.setJustificationType (Justification::centred);
    styleLabel (help, 12.5f, ui::dim);
    help.setText (u8 ("Arrastrá un fader o usá la rueda para fijar el canal (verde). Doble clic lo libera. Los valores fijos tienen prioridad sobre escenas y shows; Blackout sigue apagando todo."),
                  dontSendNotification);
    record.setColour (TextButton::textColourOffId, ui::lime);
    universe.onChange = [this] { bank.universe = jmax (0, universe.getSelectedItemIndex()); update(); };
    prev.onClick = [this] { bank.first = jmax (0, bank.first - FaderBank::count); update(); };
    next.onClick = [this] { bank.first = jmin (512 - FaderBank::count, bank.first + FaderBank::count); update(); };
    releaseU.onClick = [this] { show.releaseDesk (bank.universe); if (onChange) onChange(); bank.repaint(); };
    releaseAll.onClick = [this] { show.releaseDesk(); if (onChange) onChange(); bank.repaint(); };
    record.onClick = [this] { if (onRecord) onRecord(); };
    bank.onChange = [this] { if (onChange) onChange(); };
    update();
}

void DeskPage::update()
{
    pageLabel.setText ("Canales " + String (bank.first + 1) + u8 ("–") + String (bank.first + FaderBank::count), dontSendNotification);
    bank.repaint();
}

void DeskPage::refresh (int count)
{
    auto names = universeNames (count, show.rig);
    if (count != universes || universe.getNumItems() != names.size())
    {
        universes = count;
        universe.clear (dontSendNotification);
        universe.addItemList (names, 1);
        universe.setSelectedItemIndex (jlimit (0, count - 1, bank.universe), dontSendNotification);
        bank.universe = universe.getSelectedItemIndex();
    }
    else
        for (int i = 0; i < names.size(); ++i) universe.changeItemText (i + 1, names[i]);
    bank.repaint();
}

void DeskPage::paint (Graphics& g) { g.fillAll (ui::bg); }

void DeskPage::resized()
{
    auto r = getLocalBounds().reduced (14, 10);
    auto top = r.removeFromTop (34);
    universe.setBounds (top.removeFromLeft (220));
    top.removeFromLeft (14);
    prev.setBounds (top.removeFromLeft (40));
    pageLabel.setBounds (top.removeFromLeft (140));
    next.setBounds (top.removeFromLeft (40));
    releaseAll.setBounds (top.removeFromRight (110)); top.removeFromRight (6);
    releaseU.setBounds (top.removeFromRight (140)); top.removeFromRight (6);
    record.setBounds (top.removeFromRight (210));
    help.setBounds (r.removeFromBottom (24));
    bank.setBounds (r.withTrimmedTop (10));
}

// ================================================================ Monitor de universos
Rectangle<float> UniverseGrid::cell (int i) const
{
    float w = getWidth() / 32.0f, h = getHeight() / 16.0f;
    return { (i % 32) * w + 1, (i / 32) * h + 1, w - 2, h - 2 };
}

void UniverseGrid::paint (Graphics& g)
{
    auto lv = live.find (universe);
    std::vector<int> owner (512, -1);
    std::vector<juce_wchar> letter (512, 0);
    for (int i = 0; i < (int) show.rig.size(); ++i)
    {
        auto& f = show.rig[(size_t) i];
        if (f.u != universe) continue;
        for (int k = 0; k < f.ch.length(); ++k)
            if (f.a - 1 + k < 512) { owner[(size_t) (f.a - 1 + k)] = i; letter[(size_t) (f.a - 1 + k)] = f.ch[k]; }
    }
    bool big = getWidth() > 900;
    for (int i = 0; i < 512; ++i)
    {
        auto r = cell (i);
        int v = lv != live.end() ? lv->second[(size_t) i] : 0;
        g.setColour (owner[(size_t) i] >= 0 ? Colour (0xff22252b) : Colour (0xff17191d));
        g.fillRect (r);
        if (v > 0)
        {
            g.setColour (ui::lime.withAlpha (0.12f + 0.55f * v / 255.0f));
            g.fillRect (r.withTop (r.getBottom() - r.getHeight() * v / 255.0f));
        }
        if (owner[(size_t) i] >= 0)
        {
            g.setColour (fixtureColour (owner[(size_t) i]));
            g.fillRect (r.removeFromTop (3));
        }
        auto rr = cell (i);
        g.setColour (ui::dim.withAlpha (0.8f));
        g.setFont (ui::font (big ? 10.0f : 8.5f));
        g.drawText (String (i + 1), rr.reduced (3, 2).toNearestInt(), Justification::topLeft);
        if (letter[(size_t) i] && big) g.drawText (String::charToString (letter[(size_t) i]), rr.reduced (3, 2).toNearestInt(), Justification::topRight);
        g.setColour (v > 0 ? Colours::white : ui::dim.withAlpha (0.35f));
        g.setFont (ui::font (big ? 13.0f : 10.5f, v > 0));
        g.drawText (String (v), rr.withTrimmedTop (rr.getHeight() * 0.35f).toNearestInt(), Justification::centred);
    }
}

void UniverseGrid::mouseMove (const MouseEvent& e)
{
    int col = jlimit (0, 31, (int) (e.position.x / (getWidth() / 32.0f)));
    int row = jlimit (0, 15, (int) (e.position.y / (getHeight() / 16.0f)));
    int ch = row * 32 + col;
    auto [fx, k] = fixtureAt (show.rig, universe, ch);
    auto lv = live.find (universe);
    int v = lv != live.end() ? lv->second[(size_t) ch] : 0;
    setTooltip ("Canal " + String (ch + 1) + " = " + String (v) + " (" + String (roundToInt (v / 2.55)) + "%)"
                + (fx >= 0 ? u8 (" · ") + show.rig[(size_t) fx].name + " · " + String::charToString (show.rig[(size_t) fx].ch[k]) : u8 (" · libre")));
}

MonitorPage::MonitorPage (Show& s, const Levels& l) : show (s), grid (s, l)
{
    addAndMakeVisible (grid);
    addAndMakeVisible (universe);
    addAndMakeVisible (info);
    styleLabel (info, 12.5f, ui::dim);
    universe.onChange = [this] { grid.universe = jmax (0, universe.getSelectedItemIndex()); grid.repaint(); };
}

void MonitorPage::refresh (int count)
{
    auto names = universeNames (count, show.rig);
    if (count != universes || universe.getNumItems() != names.size())
    {
        universes = count;
        universe.clear (dontSendNotification);
        universe.addItemList (names, 1);
        universe.setSelectedItemIndex (jlimit (0, count - 1, grid.universe), dontSendNotification);
        grid.universe = universe.getSelectedItemIndex();
    }
    else
        for (int i = 0; i < names.size(); ++i) universe.changeItemText (i + 1, names[i]);
    info.setText (u8 ("Salida real de los 512 canales (después de master, blackout, Canales y entrada). La franja de color marca a qué luz pertenece cada canal. Pasá el mouse para ver el detalle."),
                  dontSendNotification);
    grid.repaint();
}

void MonitorPage::resized()
{
    auto r = getLocalBounds().reduced (14, 10);
    auto top = r.removeFromTop (34);
    universe.setBounds (top.removeFromLeft (240));
    top.removeFromLeft (14);
    info.setBounds (top);
    grid.setBounds (r.withTrimmedTop (10));
}

// ================================================================ Shows
Rectangle<float> TimelineView::rect (const Block& b) const
{
    return { (float) (b.start * pxPerMs) + 10, (float) laneY (jlimit (0, lanes - 1, b.track)) + 2, (float) jmax (6.0, b.length * pxPerMs), (float) laneH - 4 };
}

Point<float> TimelineView::curvePoint (double ms, double v) const
{
    return { (float) (ms * pxPerMs) + 10, (float) curveTop() + 6 + (float) ((100 - v) / 100.0 * (curveH - 12)) };
}

int TimelineView::curveHit (Point<float> p) const
{
    if (index < 0 || index >= (int) show.shows.size()) return -1;
    auto& c = show.shows[(size_t) index].curve;
    for (int i = 0; i < (int) c.size(); ++i)
        if (curvePoint (c[(size_t) i].first, c[(size_t) i].second).getDistanceFrom (p) < 8) return i;
    return -1;
}

int TimelineView::widthFor() const
{
    double len = 60000;
    {
        const ScopedLock sl (show.lock);
        if (index >= 0 && index < (int) show.shows.size()) len = jmax (len, show.shows[(size_t) index].length() + 30000);
    }
    return (int) (len * pxPerMs) + 20;
}

void TimelineView::paint (Graphics& g)
{
    g.fillAll (Colour (0xff0e1014));
    const ScopedLock sl (show.lock);
    // Regla
    g.setColour (ui::bar);
    g.fillRect (0, 0, getWidth(), 28);
    double stepMs = pxPerMs > 0.08 ? 1000 : pxPerMs > 0.02 ? 5000 : 15000;
    g.setFont (ui::font (11));
    for (double t = 0; t * pxPerMs < getWidth(); t += stepMs)
    {
        int x = (int) (t * pxPerMs) + 10;
        g.setColour (ui::line);
        g.drawVerticalLine (x, 22, (float) getHeight());
        g.setColour (ui::dim);
        int s = (int) (t / 1000);
        g.drawText (String (s / 60) + ":" + String (s % 60).paddedLeft ('0', 2), x + 3, 4, 60, 16, Justification::left);
    }
    const char* laneNames[] = { "PRINCIPAL", "CAPA 1", "CAPA 2", "CAPA 3" };
    for (int k = 0; k < lanes; ++k)
    {
        g.setColour (k == 0 ? Colour (0xff17191e) : Colour (0xff14161a));
        g.fillRect (0, laneY (k), getWidth(), laneH);
        g.setColour (ui::dim.withAlpha (0.45f));
        g.setFont (ui::font (9.5f, true));
        for (int x = 14; x < getWidth(); x += 900)
            g.drawText (laneNames[k], x, laneY (k) + 2, 90, 12, Justification::left);
    }
    g.setColour (Colour (0xff121418));
    g.fillRect (0, curveTop(), getWidth(), curveH);
    g.setColour (ui::dim.withAlpha (0.45f));
    g.setFont (ui::font (9.5f, true));
    g.drawText ("INTENSIDAD", 14, curveTop() + 2, 120, 12, Justification::left);
    if (index < 0 || index >= (int) show.shows.size())
    {
        g.setColour (ui::dim);
        g.setFont (ui::font (14));
        g.drawText (u8 ("Creá un show con «Nuevo show» y añadí escenas."), getLocalBounds().withTrimmedTop (36), Justification::centred);
        return;
    }
    auto& tl = show.shows[(size_t) index];
    if (tl.audio.isNotEmpty())
    {
        Rectangle<float> lane (0, (float) audioTop(), (float) getWidth(), (float) jmax (40, getHeight() - audioTop() - 4));
        g.setColour (Colour (0xff15171b));
        g.fillRect (lane);
        g.setColour (ui::dim);
        g.setFont (ui::font (11));
        g.drawText (String::fromUTF8 ("♪ ") + File (tl.audio).getFileName() + (tl.bpm > 0 ? String::fromUTF8 (" · ") + String (tl.bpm, 1) + " BPM" : String()),
                    lane.reduced (8, 2).toNearestInt().removeFromTop (14), Justification::left);
        if (auto* peaks = peaksFor ? peaksFor (tl.audio) : nullptr)
        {
            g.setColour (ui::lime.withAlpha (0.45f));
            float mid = lane.getCentreY() + 6, half = lane.getHeight() / 2 - 10;
            double msPerPeak = 50;
            int px0 = 10;
            for (int x = 0; x < getWidth() - px0; ++x)
            {
                size_t k = (size_t) ((x / pxPerMs) / msPerPeak);
                if (k >= peaks->size()) break;
                float h = (*peaks)[k] * half;
                g.drawVerticalLine (x + px0, mid - h, mid + h);
            }
        }
        else
        {
            g.drawText (String::fromUTF8 ("Cargando forma de onda…"), lane.toNearestInt(), Justification::centred);
        }
    }
    for (int i = 0; i < (int) tl.blocks.size(); ++i)
    {
        auto& b = tl.blocks[(size_t) i];
        auto r = rect (b);
        auto c = b.cue < (int) show.cues.size() ? Colour (0xff000000 | parseHex (show.cues[(size_t) b.cue].color)) : ui::dim;
        g.setColour (c.withAlpha (0.35f));
        g.fillRoundedRectangle (r, 6);
        g.setColour (i == selected ? ui::lime : c);
        g.drawRoundedRectangle (r.reduced (0.5f), 6, i == selected ? 2.5f : 1.2f);
        g.fillRect (r.getRight() - 5, r.getY() + 30, 2.0f, r.getHeight() - 60);
        g.setColour (Colours::white);
        g.setFont (ui::font (13.5f, true));
        auto name = b.cue < (int) show.cues.size() ? show.cues[(size_t) b.cue].name : String ("?");
        g.drawFittedText (name, r.reduced (8, 6).toNearestInt().withTrimmedBottom (20), Justification::topLeft, 2);
        g.setColour (ui::text.withAlpha (0.7f));
        g.setFont (ui::font (11));
        g.drawText (String (b.length / 1000.0, 1) + " s", r.reduced (8, 6).toNearestInt(), Justification::bottomLeft);
        // Asa para alargar o achicar
        if (r.getWidth() > 24)
        {
            g.setColour (Colours::white.withAlpha (0.35f));
            float gx = r.getRight() - 6;
            for (float dy : { -6.0f, 0.0f, 6.0f }) g.fillEllipse (gx - 1.5f, r.getCentreY() + dy - 1.5f, 3, 3);
        }
    }
    // Curva de intensidad
    {
        Path p;
        auto& c = tl.curve;
        if (c.empty())
        {
            g.setColour (ui::dim.withAlpha (0.5f));
            float y = curvePoint (0, 100).y;
            float dashes[] = { 4, 4 };
            g.drawDashedLine (Line<float> (10, y, (float) getWidth(), y), dashes, 2);
            g.setFont (ui::font (11));
            g.drawText (String::fromUTF8 ("Clic para dibujar la intensidad del show · doble clic en un punto lo borra"),
                        Rectangle<int> (140, curveTop() + 20, 520, 20), Justification::left);
        }
        else
        {
            p.startNewSubPath (10, curvePoint (0, c.front().second).y);
            for (auto& [ms, v] : c) p.lineTo (curvePoint (ms, v));
            p.lineTo ((float) getWidth(), curvePoint (0, c.back().second).y);
            g.setColour (ui::lime);
            g.strokePath (p, PathStrokeType (2));
            for (auto& [ms, v] : c)
            {
                auto pt = curvePoint (ms, v);
                g.setColour (Colour (0xff0e1014)); g.fillEllipse (pt.x - 5, pt.y - 5, 10, 10);
                g.setColour (ui::lime); g.drawEllipse (pt.x - 5, pt.y - 5, 10, 10, 2);
            }
        }
    }
    if (show.playing == index)
    {
        double t = Show::clockMs() - show.showStart;
        float x = (float) (t * pxPerMs) + 10;
        g.setColour (ui::red);
        g.drawLine (x, 0, x, (float) getHeight(), 2);
    }
}

void TimelineView::mouseDown (const MouseEvent& e)
{
    const ScopedLock sl (show.lock);
    mode = none;
    if (index >= 0 && index < (int) show.shows.size() && e.position.y >= curveTop() && e.position.y < curveTop() + curveH)
    {
        auto& c = show.shows[(size_t) index].curve;
        int hit = curveHit (e.position);
        if (hit < 0)
        {
            double ms = jmax (0.0, (e.position.x - 10) / pxPerMs);
            double v = jlimit (0.0, 100.0, 100 - (double) (e.position.y - (float) curveTop() - 6) / (curveH - 12) * 100);
            if (c.empty()) c.push_back ({ 0, 100 });
            c.push_back ({ ms, std::round (v) });
            std::sort (c.begin(), c.end());
            hit = curveHit (e.position);
        }
        grabPoint = hit;
        mode = curve;
        repaint();
        return;
    }
    selected = -1;
    if (index >= 0 && index < (int) show.shows.size())
    {
        auto& tl = show.shows[(size_t) index];
        for (int i = (int) tl.blocks.size(); --i >= 0;)
        {
            auto r = rect (tl.blocks[(size_t) i]);
            if (! r.contains (e.position)) continue;
            selected = i;
            if (e.mods.isPopupMenu())
            {
                mode = none;
                if (onSelect) onSelect();
                repaint();
                if (onBlockMenu) onBlockMenu (i);
                return;
            }
            mode = e.position.x > r.getRight() - 12 ? resize : move;
            grabStart = tl.blocks[(size_t) i].start;
            grabLength = tl.blocks[(size_t) i].length;
            grabX = e.position.x;
            break;
        }
    }
    if (onSelect) onSelect();
    repaint();
}

void TimelineView::mouseMove (const MouseEvent& e)
{
    MouseCursor c = MouseCursor::NormalCursor;
    const ScopedLock sl (show.lock);
    if (index >= 0 && index < (int) show.shows.size())
        for (auto& b : show.shows[(size_t) index].blocks)
        {
            auto r = rect (b);
            if (r.contains (e.position)) { c = e.position.x > r.getRight() - 12 ? MouseCursor::LeftRightResizeCursor : MouseCursor::DraggingHandCursor; break; }
        }
    setMouseCursor (c);
}

void TimelineView::mouseDrag (const MouseEvent& e)
{
    if (mode == curve)
    {
        const ScopedLock sl (show.lock);
        if (index < 0 || index >= (int) show.shows.size()) return;
        auto& c = show.shows[(size_t) index].curve;
        if (grabPoint < 0 || grabPoint >= (int) c.size()) return;
        double lo = grabPoint > 0 ? c[(size_t) grabPoint - 1].first : 0;
        double hi = grabPoint + 1 < (int) c.size() ? c[(size_t) grabPoint + 1].first : 1e9;
        c[(size_t) grabPoint].first = jlimit (lo, hi, std::round ((e.position.x - 10) / pxPerMs / 100.0) * 100.0);
        c[(size_t) grabPoint].second = std::round (jlimit (0.0, 100.0, 100 - (double) (e.position.y - (float) curveTop() - 6) / (curveH - 12) * 100));
        repaint();
        return;
    }
    if (mode == none || selected < 0) return;
    {
        const ScopedLock sl (show.lock);
        if (index < 0 || index >= (int) show.shows.size() || selected >= (int) show.shows[(size_t) index].blocks.size()) return;
        auto& b = show.shows[(size_t) index].blocks[(size_t) selected];
        double delta = (e.position.x - grabX) / pxPerMs;
        auto snap = [] (double ms) { return std::round (ms / 250.0) * 250.0; };
        if (mode == move)
        {
            b.start = jmax (0.0, snap (grabStart + delta));
            b.track = jlimit (0, lanes - 1, (int) ((e.position.y - laneTop) / (laneH + laneGap)));
        }
        else b.length = jmax (250.0, snap (grabLength + delta));
    }
    if (onSelect) onSelect();
    repaint();
}

void TimelineView::mouseUp (const MouseEvent&)
{
    if (mode != none && onChange) onChange();
    mode = none;
}

void TimelineView::mouseDoubleClick (const MouseEvent& e)
{
    if (e.position.y >= curveTop() && e.position.y < curveTop() + curveH)
    {
        {
            const ScopedLock sl (show.lock);
            int hit = curveHit (e.position);
            if (hit < 0 || index < 0 || index >= (int) show.shows.size()) return;
            auto& c = show.shows[(size_t) index].curve;
            c.erase (c.begin() + hit);
            if (c.size() == 1 && c[0].second == 100) c.clear();
        }
        repaint();
        if (onChange) onChange();
        return;
    }
    int cue = -1;
    {
        const ScopedLock sl (show.lock);
        if (index >= 0 && index < (int) show.shows.size() && selected >= 0 && selected < (int) show.shows[(size_t) index].blocks.size())
            cue = show.shows[(size_t) index].blocks[(size_t) selected].cue;
    }
    if (cue >= 0) show.go (cue);   // vista previa de la escena
}

ShowPage::ShowPage (Show& s) : show (s), timeline (s)
{
    view.setViewedComponent (&timeline, false);
    view.setScrollBarsShown (false, true);
    addAndMakeVisible (bSong);
    bSong.setColour (TextButton::textColourOffId, ui::lime);
    bSong.setTooltip (String::fromUTF8 ("Elegí un archivo de audio: G-Light detecta el tempo y las partes suaves y fuertes, y arma las escenas y el show completo."));
    bSong.onClick = [this] { if (onSong) onSong(); };
    timeline.peaksFor = [this] (const String& path) -> const std::vector<float>* { return peaksFor ? peaksFor (path) : nullptr; };
    for (auto* c : std::initializer_list<Component*> { &view, &shows, &cueSel, &bNew, &bRename, &bDelete, &bPlay, &bLoop, &bAdd, &bRemove,
                                                        &bZoomIn, &bZoomOut, &time, &blockLabel, &help, &duration })
        addAndMakeVisible (c);
    styleLabel (time, 18, ui::text, true);
    time.setJustificationType (Justification::centredRight);
    styleLabel (blockLabel, 13, ui::text);
    styleLabel (help, 12.5f, ui::dim);
    help.setText (u8 ("«♪ Show desde canción» arma todo solo a partir de un audio. Arrastrá un bloque para moverlo (también a otra pista); arrastrá su borde derecho (⋮) para alargarlo o achicarlo. Clic derecho: editar, cambiar o rehacer el bloque. Doble clic: vista previa. "
                      "Las pistas CAPA suman escenas encima de la principal. En INTENSIDAD, clic agrega un punto y doble clic lo borra."), dontSendNotification);
    bPlay.setColour (TextButton::textColourOffId, ui::lime);
    bLoop.setClickingTogglesState (true);
    duration.setInputRestrictions (6, "0123456789.,");
    duration.setTextToShowWhenEmpty ("seg", ui::dim);

    shows.onChange = [this] { timeline.index = shows.getSelectedItemIndex(); timeline.selected = -1; selectionChanged(); };
    bNew.onClick = [this] {
        form ("Nuevo show", u8 ("Un show reproduce escenas en el tiempo, una detrás de otra."), { { "name", "Nombre", "Show " + String ((int) show.shows.size() + 1), {} } },
              { "Crear", "Cancelar" }, [this] (int r, const Values& v) {
                  if (r != 1) return;
                  {
                      const ScopedLock sl (show.lock);
                      Timeline tl;
                      tl.name = v.at ("name").isNotEmpty() ? v.at ("name") : String ("Show");
                      show.shows.push_back (tl);
                  }
                  reloadLists();
                  shows.setSelectedItemIndex ((int) show.shows.size() - 1);
                  if (onChange) onChange();
              });
    };
    bRename.onClick = [this] {
        auto* tl = current();
        if (tl == nullptr) return;
        form ("Renombrar show", {}, { { "name", "Nombre", tl->name, {} } }, { "Guardar", "Cancelar" }, [this] (int r, const Values& v) {
            if (r != 1 || v.at ("name").isEmpty()) return;
            { const ScopedLock sl (show.lock); if (auto* t = current()) t->name = v.at ("name"); }
            reloadLists();
            if (onChange) onChange();
        });
    };
    bDelete.onClick = [this] {
        if (current() == nullptr) return;
        confirm ("Eliminar show", u8 ("¿Eliminar «") + current()->name + u8 ("»? Las escenas no se borran."), "Eliminar", [this] {
            {
                const ScopedLock sl (show.lock);
                int i = timeline.index;
                if (i < 0 || i >= (int) show.shows.size()) return;
                if (show.playing == i) show.playing = -1;
                else if (show.playing > i) --show.playing;
                show.shows.erase (show.shows.begin() + i);
                for (auto it = show.bindings.begin(); it != show.bindings.end();)
                {
                    if (it->second.action == "show:" + String (i)) { it = show.bindings.erase (it); continue; }
                    if (it->second.action.startsWith ("show:") && it->second.action.substring (5).getIntValue() > i)
                        it->second.action = "show:" + String (it->second.action.substring (5).getIntValue() - 1);
                    ++it;
                }
            }
            timeline.index = -1;
            reloadLists();
            if (onChange) onChange();
        });
    };
    bPlay.onClick = [this] {
        if (current() == nullptr) return;
        bool on;
        { const ScopedLock sl (show.lock); on = show.playing == timeline.index; }
        if (on) { if (onStop) onStop(); else show.stopShow(); }
        else { if (onPlay) onPlay (timeline.index); else show.play (timeline.index); }
    };
    addChildComponent (bAudio);
    bAudio.setTooltip (String::fromUTF8 ("Elegí si el show suena con la canción o solo hace las luces"));
    bAudio.onClick = [this] {
        Timeline* tl = current();
        if (tl == nullptr || tl->audio.isEmpty()) return;
        PopupMenu m;
        m.addSectionHeader (File (tl->audio).getFileName());
        m.addItem (1, String::fromUTF8 ("Con la canción"), true, ! tl->muted);
        m.addItem (2, String::fromUTF8 ("Solo luces (silenciar la canción)"), true, tl->muted);
        m.addSeparator();
        m.addItem (3, String::fromUTF8 ("Quitar la canción de este show"));
        m.showMenuAsync (PopupMenu::Options().withTargetComponent (&bAudio), [this] (int r) {
            int idx = shows.getSelectedItemIndex();
            if (r == 1 || r == 2)
            {
                { const ScopedLock sl (show.lock); if (auto* t = current()) t->muted = r == 2; }
                selectionChanged();
                if (onAudioChanged) onAudioChanged (idx);
                if (onChange) onChange();
            }
            else if (r == 3)
                confirm (String::fromUTF8 ("Quitar canción"),
                         String::fromUTF8 ("El show queda solo con las luces, con los mismos tiempos. El archivo de audio no se borra de tu computadora."),
                         "Quitar", [this, idx] {
                             { const ScopedLock sl (show.lock); if (auto* t = current()) { t->audio.clear(); t->muted = false; } }
                             selectionChanged(); timeline.repaint();
                             if (onAudioChanged) onAudioChanged (idx);
                             if (onChange) onChange();
                         });
        });
    };
    bLoop.onClick = [this] {
        { const ScopedLock sl (show.lock); if (auto* t = current()) t->loop = bLoop.getToggleState(); }
        if (onChange) onChange();
    };
    bAdd.onClick = [this] {
        if (current() == nullptr || cueSel.getSelectedItemIndex() < 0) return info ("Shows", u8 ("Creá un show y elegí la escena que querés añadir."));
        {
            const ScopedLock sl (show.lock);
            auto* tl = current();
            Block b;
            b.cue = cueSel.getSelectedItemIndex();
            if (timeline.selected >= 0 && timeline.selected < (int) tl->blocks.size()) b.track = tl->blocks[(size_t) timeline.selected].track;
            b.start = 0;
            for (auto& x : tl->blocks) if (x.track == b.track) b.start = jmax (b.start, x.end());
            b.length = 8000;
            tl->blocks.push_back (b);
            timeline.selected = (int) tl->blocks.size() - 1;
        }
        selectionChanged();
        if (onChange) onChange();
    };
    bRemove.onClick = [this] {
        {
            const ScopedLock sl (show.lock);
            auto* tl = current();
            if (tl == nullptr || timeline.selected < 0 || timeline.selected >= (int) tl->blocks.size()) return;
            tl->blocks.erase (tl->blocks.begin() + timeline.selected);
            timeline.selected = -1;
        }
        selectionChanged();
        if (onChange) onChange();
    };
    duration.onReturnKey = duration.onFocusLost = [this] {
        double secs = duration.getText().replaceCharacter (',', '.').getDoubleValue();
        if (secs < 0.25 || secs > 3600) return;
        {
            const ScopedLock sl (show.lock);
            auto* tl = current();
            if (tl == nullptr || timeline.selected < 0 || timeline.selected >= (int) tl->blocks.size()) return;
            tl->blocks[(size_t) timeline.selected].length = std::round (secs * 4) * 250;
        }
        selectionChanged();
        if (onChange) onChange();
    };
    bZoomIn.onClick = [this] { timeline.pxPerMs = jmin (0.4, timeline.pxPerMs * 1.5); resized(); };
    bZoomOut.onClick = [this] { timeline.pxPerMs = jmax (0.004, timeline.pxPerMs / 1.5); resized(); };
    timeline.onSelect = [this] { selectionChanged(); };
    timeline.onChange = [this] { if (onChange) onChange(); };
    timeline.onBlockMenu = [this] (int b) { if (onBlockMenu) onBlockMenu (timeline.index, b); };
    reloadLists();
}

void ShowPage::selectShow (int i)
{
    reloadLists();
    timeline.index = jlimit (-1, (int) show.shows.size() - 1, i);
    timeline.selected = -1;
    shows.setSelectedItemIndex (timeline.index, dontSendNotification);
    selectionChanged();
}

Timeline* ShowPage::current()
{
    return timeline.index >= 0 && timeline.index < (int) show.shows.size() ? &show.shows[(size_t) timeline.index] : nullptr;
}

void ShowPage::reloadLists()
{
    shows.clear (dontSendNotification);
    for (int i = 0; i < (int) show.shows.size(); ++i) shows.addItem (String (i + 1) + u8 (" · ") + show.shows[(size_t) i].name, i + 1);
    if (timeline.index >= (int) show.shows.size() || (timeline.index < 0 && ! show.shows.empty())) timeline.index = show.shows.empty() ? -1 : 0;
    shows.setSelectedItemIndex (timeline.index, dontSendNotification);
    int keep = cueSel.getSelectedItemIndex();
    cueSel.clear (dontSendNotification);
    for (int i = 0; i < (int) show.cues.size(); ++i) cueSel.addItem (String (i + 1).paddedLeft ('0', 2) + u8 (" · ") + show.cues[(size_t) i].name, i + 1);
    cueSel.setSelectedItemIndex (jlimit (-1, (int) show.cues.size() - 1, keep < 0 ? 0 : keep), dontSendNotification);
    lastShows = show.shows.size();
    lastCues = show.cues.size();
    selectionChanged();
}

void ShowPage::selectionChanged()
{
    String text = u8 ("Ningún bloque seleccionado");
    {
        const ScopedLock sl (show.lock);
        auto* tl = current();
        bLoop.setToggleState (tl != nullptr && tl->loop, dontSendNotification);
        bool hasAudio = tl != nullptr && tl->audio.isNotEmpty();
        bAudio.setVisible (hasAudio);
        if (hasAudio)
        {
            bAudio.setButtonText (tl->muted ? String::fromUTF8 ("Solo luces  ▾") : String::fromUTF8 ("♪ Con canción  ▾"));
            bAudio.setColour (TextButton::textColourOffId, tl->muted ? ui::amber : ui::lime);
        }
        if (tl != nullptr && timeline.selected >= 0 && timeline.selected < (int) tl->blocks.size())
        {
            auto& b = tl->blocks[(size_t) timeline.selected];
            text = (b.cue < (int) show.cues.size() ? show.cues[(size_t) b.cue].name : String ("?")) + u8 (" · inicio ") + String (b.start / 1000.0, 2) + " s";
            if (! duration.hasKeyboardFocus (true)) duration.setText (String (b.length / 1000.0, 2), false);
        }
        else duration.clear();
    }
    blockLabel.setText (text, dontSendNotification);
    timeline.setSize (jmax (view.getWidth(), timeline.widthFor()), jmax (1, view.getHeight() - view.getScrollBarThickness()));
    timeline.repaint();
}

void ShowPage::refresh()
{
    if (show.shows.size() != lastShows || show.cues.size() != lastCues) reloadLists();
    double t = 0, len = 0;
    bool on;
    {
        const ScopedLock sl (show.lock);
        on = show.playing >= 0 && show.playing == timeline.index;
        if (on) t = Show::clockMs() - show.showStart;
        if (auto* tl = current()) len = tl->length();
    }
    auto fmt = [] (double ms) { int s = (int) (ms / 1000); return String (s / 60) + ":" + String (s % 60).paddedLeft ('0', 2) + "." + String ((int) std::fmod (ms / 100, 10)); };
    time.setText (fmt (t) + " / " + fmt (len), dontSendNotification);
    bPlay.setButtonText (on ? u8 ("■ Detener") : u8 ("▶ Reproducir"));
    bPlay.setToggleState (on, dontSendNotification);
    timeline.repaint();
}

void ShowPage::paint (Graphics& g) { g.fillAll (ui::bg); }

void ShowPage::resized()
{
    auto r = getLocalBounds().reduced (14, 10);
    auto top = r.removeFromTop (34);
    shows.setBounds (top.removeFromLeft (230)); top.removeFromLeft (8);
    bNew.setBounds (top.removeFromLeft (110)); top.removeFromLeft (6);
    bRename.setBounds (top.removeFromLeft (100)); top.removeFromLeft (6);
    bDelete.setBounds (top.removeFromLeft (120)); top.removeFromLeft (20);
    bPlay.setBounds (top.removeFromLeft (130)); top.removeFromLeft (6);
    bLoop.setBounds (top.removeFromLeft (70));
    top.removeFromLeft (12);
    bSong.setBounds (top.removeFromLeft (190));
    top.removeFromLeft (6);
    bAudio.setBounds (top.removeFromLeft (150));
    time.setBounds (top);
    r.removeFromTop (10);
    auto row = r.removeFromTop (32);
    cueSel.setBounds (row.removeFromLeft (230)); row.removeFromLeft (8);
    bAdd.setBounds (row.removeFromLeft (150)); row.removeFromLeft (20);
    blockLabel.setBounds (row.removeFromLeft (jmin (300, row.getWidth() / 3))); row.removeFromLeft (6);
    duration.setBounds (row.removeFromLeft (70)); row.removeFromLeft (6);
    bRemove.setBounds (row.removeFromLeft (120));
    bZoomIn.setBounds (row.removeFromRight (34)); row.removeFromRight (4);
    bZoomOut.setBounds (row.removeFromRight (34));
    help.setBounds (r.removeFromBottom (40));
    view.setBounds (r.withTrimmedTop (10));
    selectionChanged();
}

// ================================================================ Entradas / Salidas
IOPage::IOPage()
{
    view.setViewedComponent (&content, false);
    view.setScrollBarsShown (true, false);
    addAndMakeVisible (view);
    auto header = [this] (Label& l, const char* t) { l.setText (u8 (t), dontSendNotification); styleLabel (l, 12, ui::dim, true); content.addAndMakeVisible (l); };
    header (hUniverses, "UNIVERSOS Y SALIDAS DMX");
    header (hMidi, "ENTRADAS MIDI");
    header (hWeb, "CONTROL WEB (CELULAR O TABLET)");
    header (hQlc, "QLC+");
    header (hOsc, "CONTROL OSC (TOUCHOSC, COMPANION, STREAM DECK, QLAB)");
    oscPortLabel.setText ("Puerto UDP", dontSendNotification);
    oscNote.setText (String::fromUTF8 ("Direcciones: /glight/cue/N · /glight/next · /glight/prev · /glight/pause · /glight/stop · /glight/blackout · /glight/release · "
                                        "/glight/fx/N · /glight/master 0–1 · /glight/group/N 0–1 · /glight/group/N/flash 1|0 · /glight/blind 1|0 · /glight/tap. "
                                        "También podés asignar cualquier dirección en «MIDI, teclas y OSC» (Escenas)."), dontSendNotification);
    for (auto* l : { &oscPortLabel, &oscNote }) { l->setFont (ui::font (12.5f)); l->setColour (Label::textColourId, ui::dim); content.addAndMakeVisible (l); }
    oscNote.setJustificationType (Justification::topLeft);
    for (auto* c : std::initializer_list<Component*> { &oscOn, &oscPort, &applyOsc }) content.addAndMakeVisible (c);
    oscPort.setInputRestrictions (5, "0123456789");
    oscPort.setJustification (Justification::centredLeft); oscPort.setIndents (8, 0);
    applyOsc.onClick = [this] { if (onOsc) onOsc (oscOn.getToggleState(), jlimit (1024, 65535, oscPort.getText().getIntValue())); };
    for (auto* l : { &cols, &midiNote, &webUrls, &qlcNote, &countLabel, &webPortLabel, &webPinLabel })
    {
        styleLabel (*l, 12.5f, ui::dim);
        content.addAndMakeVisible (l);
    }
    for (auto t : { "Universo", "Luces", "Salida", "IP del nodo / puerto USB", "Nº en red", "Entrada Art-Net", "Estado" })
    {
        auto* l = colLabels.add (new Label ({}, u8 (t)));
        styleLabel (*l, 12, ui::dim);
        content.addAndMakeVisible (l);
    }
    countLabel.setText ("Cantidad de universos", dontSendNotification);
    midiNote.setText (u8 ("Elegí uno o varios puertos (controladores, GLoop, rtpMIDI). Comparten el mismo mapa; la selección se recuerda y se reconecta sola."), dontSendNotification);
    qlcNote.setText (u8 ("Para usar G-Light como control remoto de la consola virtual de QLC+ en esta PC. Abrir archivos de QLC+ (.qxw, .qxf) se hace desde Abrir."), dontSendNotification);
    webPortLabel.setText ("Puerto", dontSendNotification);
    webPinLabel.setText ("PIN (opcional)", dontSendNotification);
    webUrls.setColour (Label::textColourId, ui::lime);
    for (int i = 1; i <= 16; ++i) count.addItem (String (i), i);
    for (auto* c : std::initializer_list<Component*> { &count, &clock, &applyOut, &allOff, &applyMidi, &rescan, &applyWeb, &launchQlc, &toggleQlc, &webOn, &webPort, &webPin })
        content.addAndMakeVisible (c);
    applyOut.setColour (TextButton::textColourOffId, ui::lime);
    webPort.setInputRestrictions (5, "0123456789");
    webPin.setInputRestrictions (8, "0123456789");
    for (auto* e : { &webPort, &webPin }) { e->setJustification (Justification::centredLeft); e->setIndents (8, 0); }
    count.onChange = [this] { auto r = collect(); buildRows (count.getSelectedId(), r); layoutContent(); };
    applyOut.onClick = [this] { if (onRouting) onRouting (collect(), count.getSelectedId()); };
    allOff.onClick = [this] {
        for (auto* r : rows) { r->mode.setSelectedItemIndex (0, dontSendNotification); r->input.setToggleState (false, dontSendNotification); }
        if (onRouting) onRouting (collect(), count.getSelectedId());
    };
    applyMidi.onClick = [this] {
        StringArray ids;
        for (int i = 0; i < devices.size() && i < midiToggles.size(); ++i) if (midiToggles[i]->getToggleState()) ids.add (devices[i].identifier);
        int c = clock.getSelectedId();
        if (onMidi) onMidi (ids, c >= 2 && c - 2 < devices.size() ? devices[c - 2].identifier : String());
    };
    rescan.onClick = [this] { load (state); };
    applyWeb.onClick = [this] { if (onWeb) onWeb (webOn.getToggleState(), jlimit (1024, 65535, webPort.getText().getIntValue()), webPin.getText()); };
    launchQlc.onClick = [this] { if (onLaunchQlc) onLaunchQlc(); };
    toggleQlc.onClick = [this] { if (onToggleQlc) onToggleQlc(); };
}

void IOPage::buildRows (int n, const Routing& routing)
{
    rows.clear();
    usbFound = findUsbInterfaces();
    suggested = false;
    for (int u = 0; u < n; ++u)
    {
        auto* r = rows.add (new Row());
        r->name.setText ("Universo " + String (u + 1), dontSendNotification);
        styleLabel (r->name, 13.5f, ui::text, true);
        int fx = u < (int) fixtureCounts.size() ? fixtureCounts[(size_t) u] : 0;
        r->fixtures.setText (fx ? String (fx) + " luces" : u8 ("—"), dontSendNotification);
        styleLabel (r->fixtures, 12.5f, ui::dim);
        styleLabel (r->status, 12.5f, ui::dim);
        r->mode.addItemList ({ u8 ("Sin salida"), "Art-Net", "sACN (E1.31)", "Enttec DMX USB Pro", "Open DMX USB (FTDI FT232R)" }, 1);
        for (auto& d : usbFound) { r->port.addItem (d.label, r->port.getNumItems() + 1); r->keys.add (d.key); r->pro.push_back (d.pro); }
        if (usbFound.empty()) { r->port.addItem (u8 ("(no se encontró ninguna interfaz USB)"), 1); r->keys.add ("("); r->pro.push_back (false); }
        r->ip.setTextToShowWhenEmpty ("192.168.1.20", ui::dim.withAlpha (0.6f));
        r->net.setTextToShowWhenEmpty ("auto", ui::dim.withAlpha (0.6f));
        r->net.setInputRestrictions (5, "0123456789");
        UniverseIO cfg;
        cfg.u = u;
        for (auto& x : routing) if (x.u == u) cfg = x;
        r->mode.setSelectedItemIndex ((int) cfg.mode, dontSendNotification);
        r->ip.setText (cfg.ip, false);
        if (cfg.port.isNotEmpty() && r->keys.contains (cfg.port)) r->port.setSelectedItemIndex (r->keys.indexOf (cfg.port), dontSendNotification);
        else if (cfg.port.isNotEmpty() && ! cfg.port.startsWith ("("))
        {
            r->port.addItem (cfg.port + u8 (" (no conectada)"), r->port.getNumItems() + 1);
            r->keys.add (cfg.port); r->pro.push_back (cfg.mode == Out::usb);
            r->port.setSelectedItemIndex (r->keys.size() - 1, dontSendNotification);
        }
        else r->port.setSelectedItemIndex (0, dontSendNotification);
        // Detección automática: si no hay ninguna salida USB guardada, se propone la interfaz FTDI encontrada en el universo 1.
        bool anyUsb = std::any_of (routing.begin(), routing.end(), [] (auto& x) { return x.mode == Out::usb || x.mode == Out::opendmx; });
        if (u == 0 && ! anyUsb && cfg.mode == Out::off)
            for (int k = 0; k < (int) usbFound.size(); ++k)
                if (looksDmx (usbFound[(size_t) k].key))
                {
                    r->mode.setSelectedItemIndex (usbFound[(size_t) k].pro ? 3 : 4, dontSendNotification);
                    r->port.setSelectedItemIndex (k, dontSendNotification);
                    suggested = true;
                    break;
                }
        r->net.setText (cfg.net >= 0 ? String (cfg.net) : String(), false);
        r->input.setToggleState (cfg.input, dontSendNotification);
        auto sync = [r] {
            int m = r->mode.getSelectedItemIndex();
            r->ip.setVisible (m == 1 || m == 2);
            r->port.setVisible (m == 3 || m == 4);
            r->net.setEnabled (m == 1 || m == 2);
        };
        r->mode.onChange = sync;
        r->port.onChange = [r] {
            int k = r->port.getSelectedItemIndex();
            int m = r->mode.getSelectedItemIndex();
            if (k >= 0 && k < r->keys.size() && looksDmx (r->keys[k]) && (m == 3 || m == 4))
                r->mode.setSelectedItemIndex (r->pro[(size_t) k] ? 3 : 4, dontSendNotification);
        };
        for (auto* c : std::initializer_list<Component*> { &r->name, &r->fixtures, &r->status, &r->mode, &r->port, &r->ip, &r->net, &r->input })
            content.addAndMakeVisible (c);
        for (auto* e : { &r->ip, &r->net }) { e->setJustification (Justification::centredLeft); e->setIndents (8, 0); }
        sync();
    }
}

Routing IOPage::collect()
{
    Routing out;
    for (int u = 0; u < rows.size(); ++u)
    {
        auto* r = rows[u];
        UniverseIO x;
        x.u = u;
        x.mode = (Out) jmax (0, r->mode.getSelectedItemIndex());
        x.ip = r->ip.getText().trim();
        int k = r->port.getSelectedItemIndex();
        x.port = k >= 0 && k < r->keys.size() ? r->keys[k] : String();
        x.net = r->net.getText().isEmpty() ? -1 : r->net.getText().getIntValue();
        x.input = r->input.getToggleState();
        if (x.mode != Out::off || x.input || x.ip.isNotEmpty()) out.push_back (x);
    }
    return out;
}

void IOPage::load (const State& s)
{
    state = s;
    fixtureCounts = s.fixturesPerUniverse;
    count.setSelectedId (jlimit (1, 16, s.universes), dontSendNotification);
    buildRows (count.getSelectedId(), s.routing);

    midiToggles.clear();
    devices = MidiInput::getAvailableDevices();
    clock.clear (dontSendNotification);
    clock.addItem ("Reloj: tempo manual", 1);
    for (int i = 0; i < devices.size(); ++i)
    {
        auto* t = midiToggles.add (new ToggleButton (devices[i].name));
        t->setToggleState (s.midiPorts.contains (devices[i].identifier), dontSendNotification);
        content.addAndMakeVisible (t);
        clock.addItem ("Reloj: " + devices[i].name, i + 2);
        if (devices[i].identifier == s.clockPort) clock.setSelectedId (i + 2, dontSendNotification);
    }
    if (clock.getSelectedId() == 0) clock.setSelectedId (1, dontSendNotification);
    if (devices.isEmpty()) midiNote.setText (u8 ("No hay entradas MIDI. Conectá el controlador o abrí GLoop/rtpMIDI y tocá «Buscar dispositivos»."), dontSendNotification);

    oscOn.setToggleState (s.osc, dontSendNotification);
    oscPort.setText (String (s.oscPort), false);
    if (s.oscError.isNotEmpty()) oscNote.setColour (Label::textColourId, ui::red);
    else oscNote.setColour (Label::textColourId, ui::dim);
    webOn.setToggleState (s.web, dontSendNotification);
    webPort.setText (String (s.webPort), false);
    webPin.setText (s.webPin, false);
    webUrls.setColour (Label::textColourId, s.web ? ui::lime : ui::dim);
    webUrls.setText (s.web && ! s.webUrls.isEmpty() ? u8 ("Abrí en el celular (misma red Wi-Fi): ") + s.webUrls.joinIntoString ("   ")
                                                     : s.web ? u8 ("Activo, pero esta PC no tiene IP de red local (¿está conectada al Wi-Fi o al cable de red?).")
                                                             : u8 ("Apagado. Al activarlo, Windows puede pedir permiso de red: aceptá en redes privadas."), dontSendNotification);
    toggleQlc.setButtonText (s.qlcConnected ? "Desconectar consola virtual" : "Conectar a la consola virtual");
    layoutContent();
}

void IOPage::statusFor (std::function<String (int)> f)
{
    for (int u = 0; u < rows.size(); ++u)
    {
        auto t = f (u);
        if (t.isEmpty() && u == 0 && suggested) t = u8 ("Interfaz detectada · tocá «Aplicar salidas»");
        rows[u]->status.setText (t, dontSendNotification);
        rows[u]->status.setColour (Label::textColourId, t.startsWith (u8 ("⚠")) ? ui::red : t.startsWith (u8 ("●")) ? ui::lime : ui::dim);
    }
}

void IOPage::paint (Graphics& g) { g.fillAll (ui::bg); }

void IOPage::resized()
{
    view.setBounds (getLocalBounds().reduced (14, 6));
    layoutContent();
}

void IOPage::layoutContent()
{
    int w = jmax (900, view.getWidth() - view.getScrollBarThickness() - 4);
    int y = 6;
    hUniverses.setBounds (0, y, 300, 20);
    countLabel.setBounds (w - 260, y - 4, 160, 28);
    count.setBounds (w - 96, y - 4, 90, 28);
    y += 30;
    {
        int xs[] = { 0, 112, 196, 406, 666, 766, 906 };
        for (int i = 0; i < colLabels.size(); ++i) colLabels[i]->setBounds (xs[i], y, 220, 18);
    }
    y += 24;
    for (auto* r : rows)
    {
        int x = 0;
        r->name.setBounds (x, y, 110, 30); x += 112;
        r->fixtures.setBounds (x, y, 80, 30); x += 84;
        r->mode.setBounds (x, y, 200, 30); x += 210;
        r->ip.setBounds (x, y, 250, 30);
        r->port.setBounds (x, y, 250, 30); x += 260;
        r->net.setBounds (x, y, 90, 30); x += 100;
        r->input.setBounds (x, y, 130, 30); x += 140;
        r->status.setBounds (x, y, w - x, 30);
        y += 36;
    }
    y += 4;
    applyOut.setBounds (0, y, 150, 32);
    allOff.setBounds (158, y, 130, 32);
    y += 50;

    hMidi.setBounds (0, y, 300, 20); y += 24;
    midiNote.setBounds (0, y, w, 20); y += 26;
    for (auto* t : midiToggles) { t->setBounds (0, y, 420, 26); y += 28; }
    clock.setBounds (0, y, 320, 30);
    applyMidi.setBounds (330, y, 120, 30);
    rescan.setBounds (458, y, 160, 30);
    y += 52;

    hWeb.setBounds (0, y, 400, 20); y += 26;
    webOn.setBounds (0, y, 200, 30);
    webPortLabel.setBounds (210, y, 50, 30);
    webPort.setBounds (262, y, 80, 30);
    webPinLabel.setBounds (356, y, 100, 30);
    webPin.setBounds (458, y, 100, 30);
    applyWeb.setBounds (570, y, 100, 30);
    y += 36;
    webUrls.setBounds (0, y, w, 22);
    y += 44;

    hOsc.setBounds (0, y, 600, 20); y += 26;
    oscOn.setBounds (0, y, 200, 30);
    oscPortLabel.setBounds (210, y, 80, 30);
    oscPort.setBounds (292, y, 80, 30);
    applyOsc.setBounds (384, y, 100, 30);
    y += 36;
    oscNote.setBounds (0, y, jmin (w, 900), 40);
    y += 56;

    for (auto* c : std::initializer_list<Component*> { &hQlc, &qlcNote, &launchQlc, &toggleQlc }) c->setVisible (false);
    content.setSize (w, y);
}
}
