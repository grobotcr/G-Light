#include "Show.h"

namespace gl
{
using juce::String;

void Show::tick (double t)
{
    const juce::ScopedLock sl (lock);
    double dt = lastTick < 0 ? 0 : juce::jlimit (0.0, 1000.0, t - lastTick);
    lastTick = t;
    std::map<int, double> wanted;   // capas que pide el show: escena → inicio
    double curve = 100;
    if (playing >= 0 && playing < (int) shows.size())
    {
        auto& tl = shows[(size_t) playing];
        double len = tl.length(), pos = t - showStart;
        if (len <= 0) playing = -1;
        else
        {
            if (pos >= len)
            {
                if (tl.loop) { showStart += len * std::floor (pos / len); pos = t - showStart; playBlock = -1; }
                else { playing = -1; playBlock = -1; }
            }
            if (playing >= 0)
            {
                int b = tl.blockAt (pos);
                if (b != playBlock)
                {
                    playBlock = b;
                    if (b >= 0 && tl.blocks[(size_t) b].cue < (int) cues.size())
                    {
                        origin = now; active = tl.blocks[(size_t) b].cue;
                        start = showStart + tl.blocks[(size_t) b].start;
                    }
                }
                for (auto& bl : tl.blocks)
                    if (bl.track > 0 && bl.start <= pos && pos < bl.end() && bl.cue < (int) cues.size())
                        wanted[bl.cue] = showStart + bl.start;
                curve = tl.curveAt (pos);
            }
        }
    }
    else playing = -1;

    // Pistas 2–4 del show: encienden y apagan capas
    for (auto& [c, st] : wanted)
    {
        bool have = false;
        for (auto& L : layers) if (L.cue == c && L.fromShow && L.releaseAt < 0) have = true;
        if (! have) { LayerRun L; L.cue = c; L.start = st; L.fromShow = true; layers.push_back (L); }
    }
    for (auto& L : layers)
        if (L.fromShow && L.releaseAt < 0 && ! wanted.count (L.cue)) { L.releaseAt = t; L.releaseFrom = 1; }

    const Cue* q = (active >= 0 && active < (int) cues.size()) ? &cues[(size_t) active] : nullptr;
    if (q != nullptr && playing < 0)
    {
        if (! paused) elapsed += dt * q->speed / 100.0;
        if (q->repeat > 0)
        {
            double len = cycleMs (*q, bpm);
            if (len > 0 && elapsed >= len * q->repeat)
            {
                int then = q->then;
                if (then >= 0 && then < (int) cues.size() && then != active && ! cues[(size_t) then].layer)
                {
                    go (then);
                    q = &cues[(size_t) active];
                }
                else if (then == -2) { fadeOutMain(); q = nullptr; }
                else elapsed = len * q->repeat - 1;
            }
        }
    }
    else elapsed = t - start;
    now = mix (q, elapsed, bpm, origin, base);
    if (q != nullptr && q->level < 100)
        for (size_t i = 0; i < rig.size() && i < now.size(); ++i) scaleIntensity (rig[i], now[i], q->level / 100.0);
    if (xfAt >= 0)
    {
        double m = xfMs > 0 ? (t - xfAt) / xfMs : 1;
        if (m >= 1 || xfFrom.size() != now.size()) xfAt = -1;
        else now = blend (xfFrom, now, m);
    }
    out = now;

    // Capas: de menor a mayor prioridad; a igual prioridad, la última encendida queda arriba
    std::vector<size_t> order;
    for (size_t k = 0; k < layers.size(); ++k) order.push_back (k);
    std::stable_sort (order.begin(), order.end(), [this] (size_t a, size_t b) {
        auto pa = layers[a].cue < (int) cues.size() ? cues[(size_t) layers[a].cue].priority : 0;
        auto pb = layers[b].cue < (int) cues.size() ? cues[(size_t) layers[b].cue].priority : 0;
        return pa != pb ? pa < pb : layers[a].start < layers[b].start;
    });
    std::vector<int> dead;
    for (auto k : order)
    {
        auto& L = layers[k];
        if (L.cue < 0 || L.cue >= (int) cues.size()) { dead.push_back ((int) k); continue; }
        auto& c = cues[(size_t) L.cue];
        double w = c.fadeIn > 0 ? juce::jmin (1.0, (t - L.start) / c.fadeIn) : 1.0;
        if (L.releaseAt >= 0)
        {
            w = c.fadeOut > 0 ? L.releaseFrom * (1.0 - (t - L.releaseAt) / c.fadeOut) : 0.0;
            if (w <= 0) { dead.push_back ((int) k); continue; }
        }
        if (c.frames.empty()) { dead.push_back ((int) k); continue; }
        // La capa aparece con su propio fundido; entre pasos, el primero llega desde el último (bucle)
        auto row = mix (&c, t - L.start, bpm, c.frames.back(), c.frames.back());
        out = overlay (out, row, usedFixtures (c, rig), w);
    }
    std::sort (dead.rbegin(), dead.rend());
    for (int k : dead) layers.erase (layers.begin() + k);

    // Efectos encima de todo
    std::vector<int> fxDead;
    for (size_t k = 0; k < fxRuns.size(); ++k)
    {
        auto& R = fxRuns[k];
        if (R.fx < 0 || R.fx >= (int) effects.size()) { fxDead.push_back ((int) k); continue; }
        double w = juce::jmin (1.0, (t - R.start) / 300.0);
        if (R.releaseAt >= 0)
        {
            w = R.releaseFrom * (1.0 - (t - R.releaseAt) / 400.0);
            if (w <= 0) { fxDead.push_back ((int) k); continue; }
        }
        auto e = effects[(size_t) R.fx];
        e.size = e.size * fxSize / 100.0;
        double beats = (t - R.start) * juce::jlimit (30.0, 300.0, bpm) / 60000.0 * fxSpeed / 100.0;
        applyEffect (e, rig, out, beats, w);
    }
    std::sort (fxDead.rbegin(), fxDead.rend());
    for (int k : fxDead) fxRuns.erase (fxRuns.begin() + k);

    // Mezclador por grupos: solo, nivel, flash y estrobo
    if (! groups.empty())
    {
        groupLive.resize (groups.size());
        std::vector<char> soloed (rig.size(), 0);
        bool anySolo = false;
        for (size_t g = 0; g < groups.size(); ++g)
            if (groupLive[g].solo) { anySolo = true; for (int i : groups[g].fixtures) if (i >= 0 && i < (int) rig.size()) soloed[(size_t) i] = 1; }
        if (anySolo)
            for (size_t i = 0; i < rig.size() && i < out.size(); ++i) if (! soloed[i]) scaleIntensity (rig[i], out[i], 0);
        bool strobeOff = std::fmod (t, 100.0) > 35;
        for (size_t g = 0; g < groups.size(); ++g)
            for (int i : groups[g].fixtures)
            {
                if (i < 0 || i >= (int) rig.size() || (size_t) i >= out.size()) continue;
                auto& L = groupLive[g];
                if (L.level < 100) scaleIntensity (rig[(size_t) i], out[(size_t) i], L.level / 100.0);
                if (L.flash) flashRow (rig[(size_t) i], out[(size_t) i]);
                if (L.strobe && strobeOff) scaleIntensity (rig[(size_t) i], out[(size_t) i], 0);
            }
    }
    // Curva de intensidad del show y sonido a luz
    double general = curve / 100.0;
    if (soundToLight) general *= 1.0 - soundDepth / 100.0 * (1.0 - juce::jlimit (0.0f, 1.0f, soundLevel.load()));
    if (general < 1)
        for (size_t i = 0; i < rig.size() && i < out.size(); ++i) scaleIntensity (rig[i], out[i], general);
}

void Show::next()
{
    const juce::ScopedLock sl (lock);
    std::vector<int> list;
    for (int i = 0; i < (int) cues.size(); ++i)
        if (! cues[(size_t) i].layer && (deckPage < 0 || cues[(size_t) i].page == deckPage)) list.push_back (i);
    if (list.empty()) return;
    auto it = std::find (list.begin(), list.end(), active);
    go (it == list.end() || ++it == list.end() ? list.front() : *it);
}

void Show::prev()
{
    const juce::ScopedLock sl (lock);
    std::vector<int> list;
    for (int i = 0; i < (int) cues.size(); ++i)
        if (! cues[(size_t) i].layer && (deckPage < 0 || cues[(size_t) i].page == deckPage)) list.push_back (i);
    if (list.empty()) return;
    auto it = std::find (list.begin(), list.end(), active);
    go (it == list.end() || it == list.begin() ? list.back() : *(it - 1));
}

void Show::togglePause()
{
    const juce::ScopedLock sl (lock);
    paused = ! paused;
}

void Show::fadeOutMain()
{
    const juce::ScopedLock sl (lock);
    double ms = (active >= 0 && active < (int) cues.size()) ? cues[(size_t) active].outMs : 0;
    if (ms > 0) { xfFrom = now; xfAt = clockMs(); xfMs = ms; }
    playing = -1;
    manual();
    base = rest (rig);
    now = ms > 0 ? now : base;
    paused = false;
}

void Show::setPlayback (int cue, double inMs, double outMs, int repeat, int then)
{
    {
        const juce::ScopedLock sl (lock);
        if (cue < 0 || cue >= (int) cues.size()) return;
        auto& c = cues[(size_t) cue];
        c.inMs = juce::jlimit (0.0, 60000.0, inMs);
        c.outMs = juce::jlimit (0.0, 60000.0, outMs);
        c.repeat = juce::jlimit (0, 999, repeat);
        c.then = (then >= -2 && then < (int) cues.size() && then != cue) ? then : -1;
    }
    notify();
}

void Show::setCueLive (int cue, double level, double speed)
{
    const juce::ScopedLock sl (lock);
    if (cue < 0 || cue >= (int) cues.size()) return;
    cues[(size_t) cue].level = juce::jlimit (0.0, 100.0, level);
    cues[(size_t) cue].speed = juce::jlimit (10.0, 400.0, speed);
}

void Show::addGroup (const Group& g)
{
    { const juce::ScopedLock sl (lock); groups.push_back (g); groupLive.resize (groups.size()); }
    notify();
}

void Show::updateGroup (int i, const Group& g)
{
    { const juce::ScopedLock sl (lock); if (i >= 0 && i < (int) groups.size()) groups[(size_t) i] = g; }
    notify();
}

void Show::deleteGroup (int i)
{
    {
        const juce::ScopedLock sl (lock);
        if (i < 0 || i >= (int) groups.size()) return;
        groups.erase (groups.begin() + i);
        if (i < (int) groupLive.size()) groupLive.erase (groupLive.begin() + i);
        for (auto it = bindings.begin(); it != bindings.end();)
        {
            auto& a = it->second.action;
            if (a.startsWith ("grp:") && a.fromFirstOccurrenceOf (":", false, false).upToFirstOccurrenceOf (":", false, false).getIntValue() == i)
            { it = bindings.erase (it); continue; }
            if (a.startsWith ("grp:"))
            {
                int k = a.fromFirstOccurrenceOf (":", false, false).upToFirstOccurrenceOf (":", false, false).getIntValue();
                if (k > i) a = "grp:" + String (k - 1) + ":" + a.fromLastOccurrenceOf (":", false, false);
            }
            ++it;
        }
    }
    notify();
}

Show::GroupLive& Show::live (int i)
{
    groupLive.resize (groups.size());
    return groupLive[(size_t) juce::jlimit (0, juce::jmax (0, (int) groupLive.size() - 1), i)];
}

void Show::setBlind (bool on)
{
    const juce::ScopedLock sl (lock);
    if (on == blind) return;
    if (on) { blindFrame = out.size() == rig.size() ? out : now; blind = true; blindOffAt = -1; }
    else { blind = false; blindOffAt = clockMs(); }
}

bool Show::layerOn (int cue) const
{
    for (auto& L : layers) if (L.cue == cue && L.releaseAt < 0) return true;
    return false;
}

void Show::toggleLayer (int cue)
{
    const juce::ScopedLock sl (lock);
    if (cue < 0 || cue >= (int) cues.size()) return;
    auto t = clockMs();
    for (auto& L : layers)
        if (L.cue == cue && L.releaseAt < 0)
        {
            auto& c = cues[(size_t) cue];
            L.releaseFrom = c.fadeIn > 0 ? juce::jmin (1.0, (t - L.start) / c.fadeIn) : 1.0;
            L.releaseAt = t;
            return;
        }
    LayerRun L;
    L.cue = cue; L.start = t; L.origin = out.empty() ? now : out;
    layers.push_back (L);
}

void Show::setLayer (int cue, bool layer, const std::vector<int>& mask)
{
    {
        const juce::ScopedLock sl (lock);
        if (cue < 0 || cue >= (int) cues.size()) return;
        auto& c = cues[(size_t) cue];
        c.layer = layer;
        c.mask = layer ? mask : std::vector<int>();
        if (! layer) for (auto& L : layers) if (L.cue == cue && L.releaseAt < 0) { L.releaseAt = clockMs(); L.releaseFrom = 1; }
        if (layer && active == cue) manual();
    }
    notify();
}

void Show::setLayerOptions (int cue, int priority, double fadeIn, double fadeOut)
{
    {
        const juce::ScopedLock sl (lock);
        if (cue < 0 || cue >= (int) cues.size()) return;
        auto& c = cues[(size_t) cue];
        c.priority = juce::jlimit (0, 9, priority);
        c.fadeIn = juce::jlimit (0.0, 60000.0, fadeIn);
        c.fadeOut = juce::jlimit (0.0, 60000.0, fadeOut);
    }
    notify();
}

bool Show::effectOn (int i) const
{
    for (auto& R : fxRuns) if (R.fx == i && R.releaseAt < 0) return true;
    return false;
}

void Show::toggleEffect (int i)
{
    const juce::ScopedLock sl (lock);
    if (i < 0 || i >= (int) effects.size()) return;
    auto t = clockMs();
    for (auto& R : fxRuns)
        if (R.fx == i && R.releaseAt < 0)
        {
            R.releaseFrom = juce::jmin (1.0, (t - R.start) / 300.0);
            R.releaseAt = t;
            return;
        }
    fxRuns.push_back ({ i, t });
}

void Show::addEffect (const Effect& e)
{
    { const juce::ScopedLock sl (lock); effects.push_back (e); }
    notify();
}

void Show::updateEffect (int i, const Effect& e)
{
    { const juce::ScopedLock sl (lock); if (i >= 0 && i < (int) effects.size()) effects[(size_t) i] = e; }
    notify();
}

void Show::deleteEffect (int i)
{
    {
        const juce::ScopedLock sl (lock);
        if (i < 0 || i >= (int) effects.size()) return;
        effects.erase (effects.begin() + i);
        std::vector<FxRun> keep;
        for (auto R : fxRuns) { if (R.fx == i) continue; if (R.fx > i) --R.fx; keep.push_back (R); }
        fxRuns = keep;
        for (auto it = bindings.begin(); it != bindings.end();)
        {
            if (it->second.action == "fx:" + String (i)) { it = bindings.erase (it); continue; }
            if (it->second.action.startsWith ("fx:") && it->second.action.substring (3).getIntValue() > i)
                it->second.action = "fx:" + String (it->second.action.substring (3).getIntValue() - 1);
            ++it;
        }
    }
    notify();
}

void Show::releaseAll()
{
    const juce::ScopedLock sl (lock);
    auto t = clockMs();
    for (auto& L : layers) if (L.releaseAt < 0) { L.releaseAt = t; L.releaseFrom = 1; }
    for (auto& R : fxRuns) if (R.releaseAt < 0) { R.releaseAt = t; R.releaseFrom = 1; }
}

Levels Show::output()
{
    const juce::ScopedLock sl (lock);
    Frame shown = out.size() == rig.size() ? out : now;
    if (blind && blindFrame.size() == rig.size()) shown = blindFrame;
    else if (blindOffAt >= 0)
    {
        double m = (clockMs() - blindOffAt) / 800.0;
        if (m >= 1 || blindFrame.size() != shown.size()) blindOffAt = -1;
        else shown = blend (blindFrame, shown, m);
    }
    auto lv = levels (rig, shown, black, master);
    auto t = clockMs();
    for (int u : inputMerge)
    {
        auto it = input.find (u);
        if (it == input.end() || t - inputTime[u] > 2500) continue;
        auto& dst = lv[u];
        for (size_t k = 0; k < 512; ++k) dst[k] = black ? 0 : juce::jmax (dst[k], it->second[k]);
    }
    for (auto& [u, values] : desk)
    {
        bool any = false;
        for (auto v : values) any = any || v >= 0;
        if (! any) continue;
        auto& dst = lv[u];
        for (size_t k = 0; k < 512; ++k) if (values[k] >= 0) dst[k] = black ? 0 : (juce::uint8) values[k];
    }
    return lv;
}

void Show::setDesk (int u, int ch, int v)
{
    const juce::ScopedLock sl (lock);
    if (ch < 0 || ch >= 512) return;
    auto it = desk.find (u);
    if (it == desk.end()) { std::array<int, 512> a; a.fill (-1); it = desk.emplace (u, a).first; }
    it->second[(size_t) ch] = v < 0 ? -1 : juce::jlimit (0, 255, v);
}

void Show::releaseDesk (int u)
{
    const juce::ScopedLock sl (lock);
    if (u < 0) desk.clear(); else desk.erase (u);
}

Frame Show::deskFrame()
{
    const juce::ScopedLock sl (lock);
    Frame f = out.size() == rig.size() ? out : now;
    for (size_t i = 0; i < rig.size() && i < f.size(); ++i)
        if (auto it = desk.find (rig[i].u); it != desk.end())
            for (int k = 0; k < rig[i].ch.length() && (size_t) k < f[i].size(); ++k)
            {
                int v = it->second[(size_t) (rig[i].a - 1 + k)];
                if (v >= 0) f[i][(size_t) k] = (juce::uint8) v;
            }
    return f;
}

void Show::play (int i)
{
    {
        const juce::ScopedLock sl (lock);
        if (i < 0 || i >= (int) shows.size() || shows[(size_t) i].blocks.empty()) return;
        playing = i; playBlock = -1; showStart = clockMs();
        if (shows[(size_t) i].bpm > 0) bpm = juce::jlimit (30.0, 300.0, shows[(size_t) i].bpm);
    }
    tick (clockMs());
}

void Show::stopShow()
{
    const juce::ScopedLock sl (lock);
    playing = -1; playBlock = -1;
    for (auto& L : layers) if (L.fromShow && L.releaseAt < 0) { L.releaseAt = clockMs(); L.releaseFrom = 1; }
}

double Show::showTime()
{
    const juce::ScopedLock sl (lock);
    return playing >= 0 ? clockMs() - showStart : 0;
}

Frame Show::snapshot()
{
    const juce::ScopedLock sl (lock);
    return out.size() == rig.size() ? out : now;
}

void Show::load (const Project& p)
{
    {
        const juce::ScopedLock sl (lock);
        rig = p.rig; cues = p.cues; bindings = p.bindings; bpm = p.bpm; shows = p.shows; pages = p.pages; effects = p.effects; groups = p.groups; favorites = p.favorites;
        layers.clear(); fxRuns.clear(); groupLive.assign (groups.size(), {}); xfAt = -1; blind = false;
        if (pages.isEmpty()) pages.add ("General");
        active = -1; playing = -1; desk.clear();
        base = rest (rig); now = base; origin = base;
        sel.clear();
        for (int i = 0; i < (int) rig.size(); ++i) sel.insert (i);
    }
    notify();
}

Project Show::project()
{
    const juce::ScopedLock sl (lock);
    Project p;
    p.rig = rig; p.cues = cues; p.bindings = bindings; p.bpm = bpm; p.shows = shows; p.pages = pages; p.effects = effects; p.groups = groups; p.favorites = favorites;
    return p;
}

void Show::clear()
{
    {
        const juce::ScopedLock sl (lock);
        rig.clear(); cues.clear(); bindings.clear(); sel.clear(); shows.clear(); desk.clear();
        effects.clear(); layers.clear(); fxRuns.clear(); groups.clear(); groupLive.clear(); favorites.clear();
        blind = false; xfAt = -1;
        pages = { "General" };
        active = -1; playing = -1; base.clear(); now.clear(); origin.clear();
    }
    notify();
}

int Show::nextAddress (int u) const
{
    int a = 0;
    for (auto& f : rig) if (f.u == u) a = juce::jmax (a, f.a + f.ch.length() - 1);
    return a + 1;
}

void Show::add (const String& name, const String& map, int u, int a, int n, const juce::StringArray& labels, const std::vector<int>& defaults)
{
    {
        const juce::ScopedLock sl (lock);
        if (n < 1 || n > 128) throw Error ("Cantidad de 1 a 128");
        Rig next = rig;
        for (int i = 0; i < n; ++i)
        {
            Fixture f;
            f.name = name + " " + String (i + 1);
            f.ch = refineLetters (map.toUpperCase().removeCharacters (" "), labels);
            f.u = u; f.a = a + i * f.ch.length();
            f.x = (float) (95 + 910 * ((i + .5) / n));
            f.y = (float) (100 + (rig.size() % 4) * 100);
            f.labels = labels;
            for (auto v : defaults) f.defaults.push_back (clamp (v));
            for (int k = 0; k < f.ch.length(); ++k)   // cabezas móviles: reposo al centro
                if ((f.ch[k] == 'P' || f.ch[k] == 'T') && f.def (k) == 0)
                {
                    if ((int) f.defaults.size() <= k) f.defaults.resize ((size_t) k + 1, 0);
                    f.defaults[(size_t) k] = 128;
                }
            next.push_back (f);
        }
        validate (next);
        auto old = rig.size();
        manual();
        rig = next;
        Frame extra;
        for (size_t i = old; i < rig.size(); ++i)
        {
            Row r ((size_t) rig[i].ch.length(), 0);
            for (int k = 0; k < rig[i].ch.length(); ++k) r[(size_t) k] = (juce::uint8) rig[i].def (k);
            extra.push_back (r);
        }
        base.insert (base.end(), extra.begin(), extra.end());
        now = base;
        for (auto& q : cues)
            for (auto& f : q.frames) f.insert (f.end(), extra.begin(), extra.end());
        sel.clear();
        for (auto i = old; i < rig.size(); ++i) sel.insert ((int) i);
    }
    notify();
}

void Show::moveFixture (int i, int u, int a)
{
    {
        const juce::ScopedLock sl (lock);
        if (i < 0 || i >= (int) rig.size()) return;
        Rig next = rig;
        next[(size_t) i].u = u; next[(size_t) i].a = a;
        validate (next);
        rig = next;
    }
    notify();
}

void Show::renameFixture (int i, const String& name)
{
    {
        const juce::ScopedLock sl (lock);
        if (i < 0 || i >= (int) rig.size() || name.trim().isEmpty()) return;
        rig[(size_t) i].name = name.trim();
    }
    notify();
}

int Show::nextFree (int u, int length) const
{
    std::vector<bool> used (513, false);
    for (auto& f : rig)
        if (f.u == u) for (int k = 0; k < f.ch.length(); ++k) if (f.a + k <= 512) used[(size_t) (f.a + k)] = true;
    for (int a = 1; a + length - 1 <= 512; ++a)
    {
        bool ok = true;
        for (int k = 0; k < length && ok; ++k) ok = ! used[(size_t) (a + k)];
        if (ok) return a;
    }
    return -1;
}

void Show::removeSelected()
{
    {
        const juce::ScopedLock sl (lock);
        if (sel.empty()) return;
        manual();
        auto keep = [this] (auto& vec) {
            using V = std::decay_t<decltype (vec)>;
            V out;
            for (size_t i = 0; i < vec.size(); ++i) if (! sel.count ((int) i)) out.push_back (vec[i]);
            vec = out;
        };
        auto remap = [this] (std::vector<int>& v) {
            std::vector<int> o;
            for (int i : v)
            {
                if (sel.count (i)) continue;
                int shift = 0;
                for (int s2 : sel) if (s2 < i) ++shift;
                o.push_back (i - shift);
            }
            v = o;
        };
        keep (rig); keep (base); keep (now); keep (origin); out = now;
        for (auto& q : cues) { for (auto& f : q.frames) keep (f); remap (q.mask); }
        for (auto& e : effects) remap (e.fixtures);
        for (auto& g : groups) remap (g.fixtures);
        for (auto& L : layers) keep (L.origin);
        xfAt = -1; blindOffAt = -1;
        if (blind) keep (blindFrame);
        sel.clear();
    }
    notify();
}

void Show::manual()
{
    const juce::ScopedLock sl (lock);
    if (active >= 0) { base = now; active = -1; }
}

void Show::edit (juce::uint32 rgb, double dim)
{
    {
        const juce::ScopedLock sl (lock);
        manual();
        for (int i : sel) if (i < (int) rig.size()) base[(size_t) i] = look (rig[(size_t) i], rgb, dim);
        now = base;
    }
    notify();
}

void Show::setChannel (int i, int j, int v)
{
    {
        const juce::ScopedLock sl (lock);
        if (i < 0 || i >= (int) base.size() || j < 0 || j >= (int) base[(size_t) i].size()) return;
        manual();
        base[(size_t) i][(size_t) j] = clamp (v);
        now = base;
    }
    notify();
}

void Show::setCueLook (int i, const Cue& look)
{
    {
        const juce::ScopedLock sl (lock);
        if (i < 0 || i >= (int) cues.size() || look.frames.empty()) return;
        auto& c = cues[(size_t) i];
        c.frames = look.frames; c.beats = look.beats; c.fade = look.fade; c.color = look.color;
        c.fadeMs.reset(); c.times.clear(); c.fades.clear(); c.end = 0;
        if (active == i) { origin = now; start = clockMs(); elapsed = 0; }
    }
    notify();
}

void Show::setPanTilt (int pan, int tilt)
{
    {
        const juce::ScopedLock sl (lock);
        manual();
        for (int i : sel)
        {
            if (i < 0 || i >= (int) rig.size() || (size_t) i >= base.size()) continue;
            auto& f = rig[(size_t) i];
            for (int k = 0; k < f.ch.length() && (size_t) k < base[(size_t) i].size(); ++k)
            {
                if (f.ch[k] == 'P') base[(size_t) i][(size_t) k] = clamp (pan);
                if (f.ch[k] == 'T') base[(size_t) i][(size_t) k] = clamp (tilt);
            }
        }
        now = base;
    }
    notify();
}

void Show::go (int i, bool fromShow)
{
    const juce::ScopedLock sl (lock);
    if (i < 0 || i >= (int) cues.size()) return;
    if (cues[(size_t) i].layer && ! fromShow) { toggleLayer (i); return; }
    if (! fromShow) playing = -1;
    auto& c = cues[(size_t) i];
    if (! fromShow && c.inMs > 0 && now.size() == rig.size()) { xfFrom = now; xfAt = clockMs(); xfMs = c.inMs; }
    origin = now; active = i; start = clockMs(); elapsed = 0; paused = false;
}

void Show::stop()
{
    const juce::ScopedLock sl (lock);
    fadeOutMain();
    releaseAll();
}

void Show::record (const String& name, const String& color)
{
    {
        const juce::ScopedLock sl (lock);
        Cue q;
        q.name = name; q.color = color; q.frames = { now }; q.beats = 2; q.fade = .5;
        q.page = juce::jlimit (0, juce::jmax (0, pages.size() - 1), newPage);
        cues.push_back (q);
    }
    notify();
}

void Show::create (const String& name, const juce::StringArray& pal, double level, double beats, double fade, const String& kind)
{
    {
        const juce::ScopedLock sl (lock);
        std::vector<int> idx (sel.begin(), sel.end());
        cues.push_back (pattern (name, pal, level, beats, fade, kind, rig, idx, now));
        cues.back().page = juce::jlimit (0, juce::jmax (0, pages.size() - 1), newPage);
    }
    notify();
}

void Show::addCue (Cue q)
{
    if (q.page >= pages.size()) q.page = 0;
    {
        const juce::ScopedLock sl (lock);
        cues.push_back (std::move (q));
    }
    notify();
}

void Show::deleteActive()
{
    int i;
    { const juce::ScopedLock sl (lock); i = active; }
    if (i >= 0) deleteCue (i);
}

void Show::deleteCue (int i)
{
    {
        const juce::ScopedLock sl (lock);
        if (i < 0 || i >= (int) cues.size()) return;
        if (active == i) manual();
        else if (active > i) --active;
        cues.erase (cues.begin() + i);
        for (auto& c : cues) { if (c.then == i) c.then = -1; else if (c.then > i) --c.then; }
        {
            std::vector<LayerRun> keepL;
            for (auto L : layers) { if (L.cue == i) continue; if (L.cue > i) --L.cue; keepL.push_back (L); }
            layers = keepL;
        }
        for (auto& tl : shows)
        {
            std::vector<Block> keep;
            for (auto b : tl.blocks) { if (b.cue == i) continue; if (b.cue > i) --b.cue; keep.push_back (b); }
            tl.blocks = keep;
        }
        playing = -1;
        for (auto it = bindings.begin(); it != bindings.end();)
        {
            if (it->second.cue == i) { it = bindings.erase (it); continue; }
            if (it->second.cue > i) --it->second.cue;
            ++it;
        }
    }
    notify();
}

void Show::renameCue (int i, const String& name)
{
    {
        const juce::ScopedLock sl (lock);
        if (i < 0 || i >= (int) cues.size() || name.trim().isEmpty()) return;
        cues[(size_t) i].name = name.trim();
    }
    notify();
}

void Show::recolorCue (int i, const String& color)
{
    {
        const juce::ScopedLock sl (lock);
        if (i < 0 || i >= (int) cues.size()) return;
        cues[(size_t) i].color = color;
    }
    notify();
}

void Show::duplicateCue (int i)
{
    {
        const juce::ScopedLock sl (lock);
        if (i < 0 || i >= (int) cues.size()) return;
        auto q = cues[(size_t) i];
        q.name << String::fromUTF8 (" (copia)");
        cues.insert (cues.begin() + i + 1, q);
        auto shift = [i] (int c) { return c > i ? c + 1 : c; };
        if (active > i) ++active;
        for (auto& tl : shows) for (auto& b : tl.blocks) b.cue = shift (b.cue);
        for (auto& [k, t] : bindings) if (t.cue >= 0) t.cue = shift (t.cue);
        for (auto& L : layers) L.cue = shift (L.cue);
        for (auto& c : cues) if (c.then >= 0) c.then = shift (c.then);
    }
    notify();
}

void Show::moveCue (int from, int to)
{
    {
        const juce::ScopedLock sl (lock);
        int n = (int) cues.size();
        if (from < 0 || from >= n || to < 0 || to >= n || from == to) return;
        auto q = cues[(size_t) from];
        cues.erase (cues.begin() + from);
        cues.insert (cues.begin() + to, q);
        auto map = [from, to] (int c) {
            if (c == from) return to;
            if (from < to && c > from && c <= to) return c - 1;
            if (to < from && c >= to && c < from) return c + 1;
            return c;
        };
        if (active >= 0) active = map (active);
        for (auto& L : layers) L.cue = map (L.cue);
        for (auto& c : cues) if (c.then >= 0) c.then = map (c.then);
        for (auto& tl : shows) for (auto& b : tl.blocks) b.cue = map (b.cue);
        for (auto& [k, t] : bindings) if (t.cue >= 0) t.cue = map (t.cue);
    }
    notify();
}

void Show::addStep (int i)
{
    {
        const juce::ScopedLock sl (lock);
        if (i < 0 || i >= (int) cues.size()) return;
        auto& q = cues[(size_t) i];
        q.times.clear(); q.fades.clear(); q.end = 0; q.loop = false; q.fadeMs.reset();
        q.frames.push_back (now);
    }
    notify();
}

void Show::removeLastStep (int i)
{
    {
        const juce::ScopedLock sl (lock);
        if (i < 0 || i >= (int) cues.size() || cues[(size_t) i].frames.size() < 2 || cues[(size_t) i].timed()) return;
        cues[(size_t) i].frames.pop_back();
    }
    notify();
}

void Show::setCueTiming (int i, double beats, double fade)
{
    {
        const juce::ScopedLock sl (lock);
        if (i < 0 || i >= (int) cues.size()) return;
        auto& q = cues[(size_t) i];
        q.beats = juce::jlimit (0.25, 256.0, beats);
        q.fade = juce::jlimit (0.0, 1.0, fade);
        q.fadeMs.reset();
    }
    notify();
}

void Show::addPage (const String& name)
{
    { const juce::ScopedLock sl (lock); pages.add (name.trim().isNotEmpty() ? name.trim() : String::fromUTF8 ("Página")); }
    notify();
}

void Show::renamePage (int p, const String& name)
{
    { const juce::ScopedLock sl (lock); if (p >= 0 && p < pages.size() && name.trim().isNotEmpty()) pages.set (p, name.trim()); }
    notify();
}

void Show::deletePage (int p)
{
    {
        const juce::ScopedLock sl (lock);
        if (p <= 0 || p >= pages.size()) return;
        pages.remove (p);
        for (auto& q : cues) { if (q.page == p) q.page = 0; else if (q.page > p) --q.page; }
    }
    notify();
}

void Show::setCuePage (int cue, int p)
{
    { const juce::ScopedLock sl (lock); if (cue >= 0 && cue < (int) cues.size() && p >= 0 && p < pages.size()) cues[(size_t) cue].page = p; }
    notify();
}

void Show::updateCue (int i)
{
    {
        const juce::ScopedLock sl (lock);
        if (i < 0 || i >= (int) cues.size()) return;
        auto& q = cues[(size_t) i];
        q.frames = { now };
        q.times.clear(); q.fades.clear(); q.end = 0; q.loop = false;
    }
    notify();
}


bool Show::samePatch (const Rig& other) const
{
    if (other.size() != rig.size()) return false;
    for (size_t i = 0; i < rig.size(); ++i)
        if (other[i].u != rig[i].u || other[i].a != rig[i].a || other[i].ch != rig[i].ch) return false;
    return true;
}

void Show::merge (const Project& p)
{
    {
        const juce::ScopedLock sl (lock);
        for (auto& q : p.cues) cues.push_back (q);
    }
    notify();
}

void Show::demo()
{
    clear();
    add ("Wash", "DRGBW", 0, 1, 8);
    add ("Front", "D", 0, 41, 4);
    add ("Back", "RGB", 0, 45, 6);
    const juce::ScopedLock sl (lock);
    for (size_t i = 0; i < rig.size(); ++i) rig[i].y = i < 8 ? 76.f : i < 12 ? 306.f : 540.f;
    for (int i = 8; i < 12; ++i) base[(size_t) i] = { 94 };
    now = base;
    sel.clear();
    for (int i = 0; i < (int) rig.size(); ++i) if (i < 8 || i >= 12) sel.insert (i);
    for (auto& name : { "Polar", "Fuego", "Bosque", "Navidad" })
        create (name, palettes().at (name), 210, 5, .95, "Ola");
    create ("Contraluz", { "#3088ff" }, 200, 1, .5, "Barrido");
    create ("Cobre", { "#ff893a" }, 176, 4, .8, "Fijo");
    create ("Hielo", { "#60baff" }, 230, 2, .8, "Fijo");
    go (0);
}
}
