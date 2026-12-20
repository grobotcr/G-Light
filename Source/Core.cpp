#include "Core.h"
#include <cmath>

namespace gl
{
using juce::String;
using juce::var;

double Timeline::curveAt (double ms) const
{
    if (curve.empty()) return 100;
    if (ms <= curve.front().first) return curve.front().second;
    for (size_t i = 1; i < curve.size(); ++i)
        if (ms < curve[i].first)
        {
            auto& a = curve[i - 1]; auto& b = curve[i];
            double m = b.first > a.first ? (ms - a.first) / (b.first - a.first) : 1;
            return a.second + (b.second - a.second) * m;
        }
    return curve.back().second;
}

int Timeline::blockAt (double ms) const
{
    int best = -1;
    for (int i = 0; i < (int) blocks.size(); ++i)
        if (blocks[(size_t) i].track == 0 && blocks[(size_t) i].start <= ms && ms < blocks[(size_t) i].end() && (best < 0 || blocks[(size_t) i].start >= blocks[(size_t) best].start))
            best = i;
    return best;
}

juce::uint8 clamp (double n)
{
    if (! std::isfinite (n)) return 0;
    return (juce::uint8) juce::jlimit (0, 255, (int) std::lround (n));
}

void validate (const Rig& rig)
{
    std::set<int> used, universes;
    for (auto& f : rig)
    {
        if (f.u < 0 || f.u > 32767 || f.a < 1 || f.ch.isEmpty() || f.a + f.ch.length() > 513
            || ! f.ch.containsOnly ("DRGBWXPT"))
            throw Error (String::fromUTF8 ("Revisá perfil o dirección DMX de ") + f.name);
        for (int i = 0; i < f.ch.length(); ++i)
            if (! used.insert (f.u * 512 + f.a + i).second)
                throw Error ("Direcciones superpuestas en " + f.name);
        universes.insert (f.u);
    }
    if (universes.size() > 16) throw Error (String::fromUTF8 ("Máximo 16 universos"));
}

juce::uint32 parseHex (const String& h)
{
    auto s = h.trim().removeCharacters ("#");
    if (s.length() != 6 || ! s.containsOnly ("0123456789abcdefABCDEF")) return 0x598ff1;
    return (juce::uint32) s.getHexValue32();
}

Row look (const Fixture& f, juce::uint32 rgb, double d)
{
    double r = (rgb >> 16) & 255, g = (rgb >> 8) & 255, b = rgb & 255;
    double m = f.has ('D') ? 1.0 : d / 255.0;
    Row row;
    for (auto c : f.ch)
    {
        double v = 0;
        switch (c)
        {
            case 'R': v = r * m; break;
            case 'G': v = g * m; break;
            case 'B': v = b * m; break;
            case 'D': v = d; break;
            case 'W': v = f.has ('R') ? 0 : d; break;
            default: v = f.def ((int) row.size());
        }
        row.push_back (clamp (v));
    }
    return row;
}

String Fixture::label (int k) const
{
    if (k < labels.size() && labels[k].isNotEmpty()) return labels[k];
    switch (k < ch.length() ? ch[k] : 'X')
    {
        case 'D': return "Dimmer";
        case 'R': return "Rojo";
        case 'G': return "Verde";
        case 'B': return "Azul";
        case 'W': return "Blanco";
        case 'P': return "Pan";
        case 'T': return "Tilt";
        default: return "Auxiliar";
    }
}

String refineLetters (const String& ch, const juce::StringArray& labels)
{
    String out;
    for (int k = 0; k < ch.length(); ++k)
    {
        auto c = ch[k];
        if (c == 'X' && k < labels.size())
        {
            auto l = labels[k].toLowerCase().trim();
            bool fine = l.contains ("fine") || l.contains ("fino") || l.contains ("16") || l.contains ("lsb");
            if (! fine && (l == "pan" || l.startsWith ("pan ") || l == "pan movement" || l.startsWith ("pan (") || l == "x")) c = 'P';
            else if (! fine && (l == "tilt" || l.startsWith ("tilt ") || l.startsWith ("tilt (") || l == "y")) c = 'T';
        }
        out << String::charToString (c);
    }
    return out;
}

bool isIntensity (const Fixture& f, int k)
{
    if (k < 0 || k >= f.ch.length()) return false;
    auto c = f.ch[k];
    return c == 'D' || (! f.has ('D') && String ("RGBW").containsChar (c));
}

void scaleIntensity (const Fixture& f, Row& r, double factor)
{
    if (factor >= 1) return;
    for (int k = 0; k < f.ch.length() && (size_t) k < r.size(); ++k)
        if (isIntensity (f, k)) r[(size_t) k] = clamp (r[(size_t) k] * juce::jmax (0.0, factor));
}

void flashRow (const Fixture& f, Row& r)
{
    bool dark = true;
    for (int k = 0; k < f.ch.length() && (size_t) k < r.size(); ++k)
        if (String ("RGBW").containsChar (f.ch[k]) && r[(size_t) k] > 0) dark = false;
    int mx = 0;
    for (int k = 0; k < f.ch.length() && (size_t) k < r.size(); ++k)
        if (String ("RGBW").containsChar (f.ch[k])) mx = juce::jmax (mx, (int) r[(size_t) k]);
    for (int k = 0; k < f.ch.length() && (size_t) k < r.size(); ++k)
    {
        auto c = f.ch[k];
        if (c == 'D') r[(size_t) k] = 255;
        else if (String ("RGBW").containsChar (c))
            r[(size_t) k] = dark ? (juce::uint8) 255 : (f.has ('D') ? r[(size_t) k] : clamp (r[(size_t) k] * 255.0 / juce::jmax (1, mx)));
    }
}

double cycleMs (const Cue& q, double bpm)
{
    if (q.frames.empty()) return 0;
    if (q.timed()) return q.end > 0 ? q.end : (q.times.empty() ? q.fadeMs.value_or (0) : q.times.back() + (q.fades.empty() ? 0 : q.fades.back()));
    return (double) q.frames.size() * juce::jmax (0.01, q.beats) * 60000.0 / juce::jlimit (30.0, 300.0, bpm);
}

Frame rest (const Rig& rig)
{
    Frame f;
    for (auto& x : rig)
    {
        Row r ((size_t) x.ch.length(), 0);
        for (int k = 0; k < x.ch.length(); ++k) r[(size_t) k] = (juce::uint8) x.def (k);
        f.push_back (r);
    }
    return f;
}

Frame zeros (const Rig& rig)
{
    Frame f;
    for (auto& x : rig) f.emplace_back ((size_t) x.ch.length(), 0);
    return f;
}

Frame blend (const Frame& from, const Frame& to, double m)
{
    if (m >= 1) return to;
    Frame out = to;
    for (size_t j = 0; j < out.size(); ++j)
        for (size_t k = 0; k < out[j].size(); ++k)
        {
            double p = (j < from.size() && k < from[j].size()) ? from[j][k] : 0;
            out[j][k] = clamp (p * (1 - m) + to[j][k] * m);
        }
    return out;
}

Frame timeline (const Cue& q, double ms, const Frame& initial)
{
    if (q.frames.empty()) return initial;
    bool repeated = q.loop && ms >= q.end;
    if (q.loop && q.end > 0) ms = std::fmod (ms, q.end);
    else if (q.end > 0 && ms >= q.end)
        return q.frames.back();   // al terminar, queda la última escena (no se apaga en pleno servicio)
    size_t lo = 0, hi = q.frames.size();
    if (! q.times.empty())
        while (lo + 1 < hi)
        {
            auto mid = (lo + hi) / 2;
            if (q.times[mid] <= ms) lo = mid; else hi = mid;
        }
    double duration = lo < q.fades.size() ? q.fades[lo] : q.fadeMs.value_or (0);
    double at = lo < q.times.size() ? q.times[lo] : 0;
    double m = duration > 0 ? juce::jmin (1.0, (ms - at) / duration) : 1.0;
    const Frame& prev = lo ? q.frames[lo - 1] : repeated ? q.frames.back() : initial;
    return blend (prev, q.frames[lo], m);
}

Frame mix (const Cue* q, double elapsed, double bpm, const Frame& origin, const Frame& base)
{
    if (q == nullptr || q->frames.empty()) return base;
    elapsed = juce::jmax (0.0, elapsed);
    if (q->timed()) return timeline (*q, elapsed, origin);
    double t = elapsed * juce::jlimit (30.0, 300.0, bpm) / (60000.0 * juce::jmax (0.01, q->beats));
    auto i = (size_t) std::floor (t);
    auto n = q->frames.size();
    const Frame& b = q->frames[i % n];
    const Frame& p = i ? q->frames[(i - 1) % n] : origin;
    double m = q->fade > 0 ? juce::jmin (1.0, (t - (double) i) / q->fade) : 1.0;
    return blend (p, b, m);
}

// ---------------------------------------------------------------- Capas y efectos
const juce::StringArray& effectKinds()
{
    static const juce::StringArray k { "Pulso", String::fromUTF8 ("Persecución"), "Estrobo", String::fromUTF8 ("Arcoíris"), "Colores", String::fromUTF8 ("Círculo") };
    return k;
}

juce::uint32 hsv (double h, double s, double v)
{
    h = (h - std::floor (h)) * 6.0;
    int i = (int) h % 6;
    double f = h - std::floor (h), p = v * (1 - s), q = v * (1 - s * f), t = v * (1 - s * (1 - f));
    double r = 0, g = 0, b = 0;
    switch (i) { case 0: r = v; g = t; b = p; break; case 1: r = q; g = v; b = p; break; case 2: r = p; g = v; b = t; break;
                 case 3: r = p; g = q; b = v; break; case 4: r = t; g = p; b = v; break; default: r = v; g = p; b = q; }
    return ((juce::uint32) clamp (r * 255) << 16) | ((juce::uint32) clamp (g * 255) << 8) | (juce::uint32) clamp (b * 255);
}

static bool lit (const Fixture& f, const Row& r)
{
    bool hasD = f.has ('D');
    for (int k = 0; k < f.ch.length() && (size_t) k < r.size(); ++k)
    {
        auto c = f.ch[k];
        if ((c == 'D' || (! hasD && String ("RGBW").containsChar (c))) && r[(size_t) k] > 0) return true;
    }
    return false;
}

std::vector<int> usedFixtures (const Cue& q, const Rig& rig)
{
    if (! q.mask.empty())
    {
        std::vector<int> m;
        for (int i : q.mask) if (i >= 0 && i < (int) rig.size()) m.push_back (i);
        return m;
    }
    std::vector<int> out;
    for (size_t i = 0; i < rig.size(); ++i)
        for (auto& f : q.frames)
            if (i < f.size() && lit (rig[i], f[i])) { out.push_back ((int) i); break; }
    return out;
}

Frame overlay (const Frame& under, const Frame& top, const std::vector<int>& mask, double w)
{
    Frame out = under;
    w = juce::jlimit (0.0, 1.0, w);
    for (int i : mask)
    {
        if (i < 0 || (size_t) i >= out.size() || (size_t) i >= top.size()) continue;
        auto& o = out[(size_t) i];
        auto& t = top[(size_t) i];
        for (size_t k = 0; k < o.size() && k < t.size(); ++k)
            o[k] = clamp (o[k] + (t[k] - o[k]) * w);
    }
    return out;
}

void applyEffect (const Effect& e, const Rig& rig, Frame& f, double beatsElapsed, double weight)
{
    std::vector<int> idx;
    for (int i : e.fixtures) if (i >= 0 && i < (int) rig.size() && (size_t) i < f.size()) idx.push_back (i);
    if (idx.empty() || weight <= 0) return;
    double n = (double) idx.size(), size = juce::jlimit (0.0, 1.0, e.size / 100.0) * juce::jlimit (0.0, 1.0, weight);
    double cycle = beatsElapsed / juce::jmax (0.05, e.beats);
    int kind = effectKinds().indexOf (e.kind);
    for (size_t j = 0; j < idx.size(); ++j)
    {
        auto& fx = rig[(size_t) idx[j]];
        auto& row = f[(size_t) idx[j]];
        double p = cycle - (double) j / n * juce::jlimit (0.0, 1.0, e.spread / 100.0);
        p -= std::floor (p);
        bool hasD = fx.has ('D');
        auto scaleIntensity = [&] (double factor) {
            for (int k = 0; k < fx.ch.length() && (size_t) k < row.size(); ++k)
            {
                auto c = fx.ch[k];
                if (c == 'D' || (! hasD && String ("RGBW").containsChar (c))) row[(size_t) k] = clamp (row[(size_t) k] * factor);
            }
        };
        if (kind == 0)        // Pulso: respira la intensidad
            scaleIntensity (1.0 - size * (0.5 - 0.5 * std::cos (2 * juce::MathConstants<double>::pi * p)));
        else if (kind == 1)   // Persecución: se enciende una luz por vez
            scaleIntensity (p < juce::jmax (0.12, 1.0 / n) ? 1.0 : 1.0 - size);
        else if (kind == 2)   // Estrobo
            scaleIntensity (p < 0.18 ? 1.0 : 1.0 - size);
        else if (kind == 5)   // Círculo: mueve Pan y Tilt alrededor de su posición
        {
            double a = 2 * juce::MathConstants<double>::pi * p, amp = 60.0 * size;
            for (int k = 0; k < fx.ch.length() && (size_t) k < row.size(); ++k)
            {
                if (fx.ch[k] == 'P') row[(size_t) k] = clamp (row[(size_t) k] + amp * std::sin (a));
                if (fx.ch[k] == 'T') row[(size_t) k] = clamp (row[(size_t) k] + amp * std::cos (a));
            }
        }
        else                  // Arcoíris / Colores: cambia el color, respeta la intensidad
        {
            juce::uint32 rgb;
            if (kind == 3 || e.palette.isEmpty()) rgb = hsv (p);
            else
            {
                double x = p * e.palette.size();
                int a = (int) std::floor (x) % e.palette.size(), b = (a + 1) % e.palette.size();
                double m = juce::jlimit (0.0, 1.0, (x - std::floor (x) - 0.7) / 0.3);
                auto ca = parseHex (e.palette[a]), cb = parseHex (e.palette[b]);
                rgb = 0;
                for (int sh : { 16, 8, 0 })
                {
                    double x0 = (ca >> sh) & 255, x1 = (cb >> sh) & 255;
                    rgb |= (juce::uint32) clamp (x0 + (x1 - x0) * m) << sh;
                }
            }
            double level = 1;
            if (! hasD)
            {
                int mx = 0;
                for (int k = 0; k < fx.ch.length() && (size_t) k < row.size(); ++k)
                    if (String ("RGBW").containsChar (fx.ch[k])) mx = juce::jmax (mx, (int) row[(size_t) k]);
                level = mx / 255.0;
            }
            double col[3] = { double ((rgb >> 16) & 255), double ((rgb >> 8) & 255), double (rgb & 255) };
            for (int k = 0; k < fx.ch.length() && (size_t) k < row.size(); ++k)
            {
                int c = String ("RGB").indexOfChar (fx.ch[k]);
                double target = c >= 0 ? col[c] * level : (fx.ch[k] == 'W' && fx.has ('R') ? 0.0 : -1.0);
                if (target >= 0) row[(size_t) k] = clamp (row[(size_t) k] + (target - row[(size_t) k]) * size);
            }
        }
    }
}

Levels levels (const Rig& rig, const Frame& now, bool black, double master)
{
    Levels out;
    for (size_t i = 0; i < rig.size(); ++i)
    {
        auto& f = rig[i];
        auto& u = out.try_emplace (f.u).first->second;
        bool hasD = f.has ('D');
        for (int k = 0; k < f.ch.length(); ++k)
        {
            auto c = f.ch[k];
            double v = (i < now.size() && (size_t) k < now[i].size()) ? now[i][(size_t) k] : 0;
            bool scaled = c == 'D' || (! hasD && String ("RGBW").containsChar (c));
            int addr = f.a + k - 1;
            if (addr >= 0 && addr < 512) u[(size_t) addr] = black ? 0 : clamp (v * (scaled ? master / 100.0 : 1.0));
        }
    }
    return out;
}

Cue pattern (const String& name, const juce::StringArray& palIn, double level, double beats, double fade,
             const String& kind, const Rig& rig, const std::vector<int>& idx, const Frame& now)
{
    auto pal = palIn;
    if (kind == "Respirar") pal = { pal[0], pal[0] };
    size_t count = kind == "Fijo" ? 1 : kind == "Barrido" ? juce::jmax<size_t> (1, idx.size()) : (size_t) pal.size();
    Cue q;
    q.name = name; q.color = pal[0]; q.beats = beats; q.fade = fade;
    for (size_t j = 0; j < count; ++j)
    {
        Frame row = now;
        for (size_t k = 0; k < idx.size(); ++k)
        {
            auto i = (size_t) idx[k];
            if (i >= rig.size()) continue;
            auto colour = pal[(int) ((j + (kind == "Ola" ? k : 0)) % (size_t) pal.size())];
            double d = kind == "Respirar" && j ? level * .25 : kind == "Barrido" && k != j ? level * .15 : level;
            row[i] = look (rig[i], parseHex (colour), d);
        }
        q.frames.push_back (row);
    }
    return q;
}

// ---------------------------------------------------------------- Protocolos
juce::MemoryBlock artnetPacket (int u, const Universe& lv, juce::uint8 seq)
{
    if (u < 0 || u > 32767) throw Error ("Universo Art-Net fuera de rango");
    juce::MemoryBlock b (530, true);
    auto* p = static_cast<juce::uint8*> (b.getData());
    memcpy (p, "Art-Net", 8);
    p[8] = 0x00; p[9] = 0x50;          // OpDmx, little endian
    p[10] = 0; p[11] = 14;             // versión de protocolo
    p[12] = seq; p[13] = 0;
    p[14] = (juce::uint8) (u & 255); p[15] = (juce::uint8) (u >> 8);
    p[16] = 2; p[17] = 0;              // 512, big endian
    memcpy (p + 18, lv.data(), 512);
    return b;
}

bool artnetDecode (const void* data, size_t n, int& u, std::vector<juce::uint8>& values)
{
    auto* b = static_cast<const juce::uint8*> (data);
    if (n < 20 || memcmp (b, "Art-Net\0", 8) != 0 || (b[8] | (b[9] << 8)) != 0x5000 || ((b[10] << 8) | b[11]) < 14) return false;
    int length = (b[16] << 8) | b[17];
    if (length < 2 || length > 512 || length % 2 || n != (size_t) (18 + length)) return false;
    u = b[14] | (b[15] << 8);
    values.assign (b + 18, b + 18 + length);
    return true;
}

juce::MemoryBlock sacnPacket (int universe, const Universe& lv, juce::uint8 seq, const juce::uint8 (&cid)[16], const String& source)
{
    if (universe < 1 || universe > 63999) throw Error ("Universo sACN fuera de rango");
    juce::MemoryBlock m (638, true);
    auto* p = static_cast<juce::uint8*> (m.getData());
    auto be16 = [p] (int at, int v) { p[at] = (juce::uint8) (v >> 8); p[at + 1] = (juce::uint8) (v & 255); };
    be16 (0, 0x0010); be16 (2, 0);
    memcpy (p + 4, "ASC-E1.17\0\0\0", 12);
    be16 (16, 0x7000 | (638 - 16));
    p[21] = 0x04;
    memcpy (p + 22, cid, 16);
    be16 (38, 0x7000 | (638 - 38));
    p[43] = 0x02;
    auto name = source.toUTF8();
    memcpy (p + 44, name.getAddress(), juce::jmin<size_t> (63, strlen (name.getAddress())));
    p[108] = 100;
    p[111] = seq;
    be16 (113, universe);
    be16 (115, 0x7000 | (638 - 115));
    p[117] = 0x02; p[118] = 0xa1;
    be16 (119, 0); be16 (121, 1); be16 (123, 513);
    p[125] = 0;
    memcpy (p + 126, lv.data(), 512);
    return m;
}

juce::MemoryBlock enttecProPacket (const Universe& lv)
{
    juce::MemoryBlock m (518, true);
    auto* p = static_cast<juce::uint8*> (m.getData());
    p[0] = 0x7e; p[1] = 6; p[2] = 513 & 255; p[3] = 513 >> 8; p[4] = 0;
    memcpy (p + 5, lv.data(), 512);
    p[517] = 0xe7;
    return m;
}

bool validTarget (const String& ip)
{
    auto parts = juce::StringArray::fromTokens (ip.trim(), ".", "");
    if (parts.size() != 4) return false;
    int a[4];
    for (int i = 0; i < 4; ++i)
    {
        if (! parts[i].containsOnly ("0123456789") || parts[i].isEmpty() || parts[i].length() > 3) return false;
        a[i] = parts[i].getIntValue();
        if (a[i] > 255 || String (a[i]) != parts[i]) return false;
    }
    if (a[3] == 0) return false;
    return a[0] == 10 || a[0] == 2 || (a[0] == 192 && a[1] == 168) || (a[0] == 172 && a[1] >= 16 && a[1] <= 31);
}

// ---------------------------------------------------------------- JSON
static var frameJson (const Frame& f)
{
    juce::Array<var> rows;
    for (auto& r : f)
    {
        juce::Array<var> vals;
        for (auto v : r) vals.add ((int) v);
        rows.add (vals);
    }
    return rows;
}

static var numbers (const std::vector<double>& v)
{
    juce::Array<var> a;
    for (auto x : v) a.add (x);
    return a;
}

var toJson (const Project& p)
{
    auto* root = new juce::DynamicObject();
    juce::Array<var> rig, cues;
    for (auto& f : p.rig)
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("name", f.name);
        juce::Array<var> ch;
        for (auto c : f.ch) ch.add (String::charToString (c));
        o->setProperty ("ch", ch);
        o->setProperty ("u", f.u); o->setProperty ("a", f.a);
        o->setProperty ("x", std::round (f.x)); o->setProperty ("y", std::round (f.y));
        if (! f.labels.isEmpty()) { juce::Array<var> l; for (auto& t : f.labels) l.add (t); o->setProperty ("labels", l); }
        if (std::any_of (f.defaults.begin(), f.defaults.end(), [] (auto v) { return v != 0; }))
        { juce::Array<var> d; for (auto v : f.defaults) d.add ((int) v); o->setProperty ("defaults", d); }
        rig.add (var (o));
    }
    for (auto& q : p.cues)
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("name", q.name); o->setProperty ("color", q.color);
        juce::Array<var> frames;
        for (auto& f : q.frames) frames.add (frameJson (f));
        o->setProperty ("frames", frames);
        o->setProperty ("beats", q.beats); o->setProperty ("fade", q.fade);
        if (q.page) o->setProperty ("page", q.page);
        if (q.layer)
        {
            o->setProperty ("layer", true); o->setProperty ("priority", q.priority);
            o->setProperty ("fadeIn", q.fadeIn); o->setProperty ("fadeOut", q.fadeOut);
            juce::Array<var> m; for (int i : q.mask) m.add (i); o->setProperty ("mask", m);
        }
        if (q.inMs > 0) o->setProperty ("inMs", q.inMs);
        if (q.outMs > 0) o->setProperty ("outMs", q.outMs);
        if (q.level != 100) o->setProperty ("level", q.level);
        if (q.speed != 100) o->setProperty ("speed", q.speed);
        if (q.repeat > 0) o->setProperty ("repeat", q.repeat);
        if (q.then != -1) o->setProperty ("then", q.then);
        if (q.fadeMs) o->setProperty ("fadeMs", *q.fadeMs);
        if (! q.times.empty())
        {
            o->setProperty ("times", numbers (q.times)); o->setProperty ("fades", numbers (q.fades));
            o->setProperty ("end", q.end); o->setProperty ("loop", q.loop);
        }
        cues.add (var (o));
    }
    juce::Array<var> shows;
    for (auto& tl : p.shows)
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("name", tl.name);
        o->setProperty ("loop", tl.loop);
        if (tl.audio.isNotEmpty()) o->setProperty ("audio", tl.audio);
        if (tl.bpm > 0) o->setProperty ("bpm", tl.bpm);
        juce::Array<var> blocks;
        for (auto& bl : tl.blocks)
        {
            auto* x = new juce::DynamicObject();
            x->setProperty ("cue", bl.cue); x->setProperty ("start", bl.start); x->setProperty ("length", bl.length);
            if (bl.track) x->setProperty ("track", bl.track);
            blocks.add (var (x));
        }
        o->setProperty ("blocks", blocks);
        if (tl.muted) o->setProperty ("muted", true);
        if (! tl.curve.empty())
        {
            juce::Array<var> c;
            for (auto& [ms, v] : tl.curve) { juce::Array<var> pt { ms, v }; c.add (pt); }
            o->setProperty ("curve", c);
        }
        shows.add (var (o));
    }
    root->setProperty ("shows", shows);
    { juce::Array<var> pg; for (auto& x : p.pages) pg.add (x); root->setProperty ("pages", pg); }
    if (! p.groups.empty())
    {
        juce::Array<var> gs;
        for (auto& g : p.groups)
        {
            auto* o = new juce::DynamicObject();
            o->setProperty ("name", g.name); o->setProperty ("color", g.color);
            juce::Array<var> m; for (int i : g.fixtures) m.add (i); o->setProperty ("fixtures", m);
            gs.add (var (o));
        }
        root->setProperty ("groups", gs);
    }
    if (! p.favorites.isEmpty()) { juce::Array<var> f; for (auto& c : p.favorites) f.add (c); root->setProperty ("favorites", f); }
    if (! p.effects.empty())
    {
        juce::Array<var> fx;
        for (auto& e : p.effects)
        {
            auto* o = new juce::DynamicObject();
            o->setProperty ("name", e.name); o->setProperty ("kind", e.kind);
            juce::Array<var> pal; for (auto& c : e.palette) pal.add (c); o->setProperty ("palette", pal);
            o->setProperty ("beats", e.beats); o->setProperty ("size", e.size); o->setProperty ("spread", e.spread);
            juce::Array<var> m; for (int i : e.fixtures) m.add (i); o->setProperty ("fixtures", m);
            if (e.page) o->setProperty ("page", e.page);
            fx.add (var (o));
        }
        root->setProperty ("effects", fx);
    }
    auto* b = new juce::DynamicObject();
    for (auto& [k, t] : p.bindings)
        b->setProperty (k, t.cue >= 0 ? var (t.cue) : var (t.action));
    root->setProperty ("app", "G-Light");
    root->setProperty ("version", 1);
    if (p.sceneOnly) root->setProperty ("kind", "scene");
    root->setProperty ("rig", rig);
    root->setProperty ("cues", cues);
    root->setProperty ("bindings", var (b));
    root->setProperty ("bpm", p.bpm);
    return var (root);
}

static bool isInt (const var& v) { return v.isInt() || v.isInt64() || (v.isDouble() && std::floor ((double) v) == (double) v); }
static double num (const var& v, double fallback = 0) { return (v.isInt() || v.isInt64() || v.isDouble()) ? (double) v : fallback; }

static Frame frameFrom (const var& v)
{
    Frame f;
    if (auto* rows = v.getArray())
        for (auto& r : *rows)
        {
            Row row;
            auto* vals = r.getArray();
            if (vals == nullptr) throw Error (String::fromUTF8 ("Escena inválida"));
            for (auto& x : *vals)
            {
                if (! isInt (x) || (int) x < 0 || (int) x > 255) throw Error (String::fromUTF8 ("Escena inválida"));
                row.push_back ((juce::uint8) (int) x);
            }
            f.push_back (row);
        }
    else throw Error (String::fromUTF8 ("Escena inválida"));
    return f;
}

static std::vector<double> numsFrom (const var& v)
{
    std::vector<double> out;
    if (auto* a = v.getArray())
        for (auto& x : *a) out.push_back (num (x, -1));
    return out;
}

Project fromJson (const var& d)
{
    Project p;
    auto* rig = d["rig"].getArray();
    auto* cues = d["cues"].getArray();
    if (rig == nullptr || cues == nullptr) throw Error (String::fromUTF8 ("El archivo no es un proyecto G-Light"));
    for (auto& v : *rig)
    {
        Fixture f;
        f.name = v["name"].toString();
        if (auto* ch = v["ch"].getArray()) for (auto& c : *ch) f.ch << c.toString();
        else f.ch = v["ch"].toString();
        if (! isInt (v["u"]) || ! isInt (v["a"])) throw Error (String::fromUTF8 ("Revisá perfil o dirección DMX"));
        f.u = (int) v["u"]; f.a = (int) v["a"];
        f.x = (float) num (v["x"], 100); f.y = (float) num (v["y"], 100);
        if (auto* l = v["labels"].getArray()) for (auto& t : *l) f.labels.add (t.toString());
        if (auto* d = v["defaults"].getArray()) for (auto& t : *d) f.defaults.push_back (clamp ((double) num (t)));
        f.ch = refineLetters (f.ch, f.labels);
        p.rig.push_back (f);
    }
    for (auto& v : *cues)
    {
        Cue q;
        q.name = v["name"].toString();
        q.color = v["color"].toString();
        q.beats = num (v["beats"], -1); q.fade = num (v["fade"], -1);
        q.page = juce::jmax (0, (int) num (v["page"], 0));
        q.layer = (bool) v["layer"];
        if (q.layer)
        {
            q.priority = juce::jlimit (0, 9, (int) num (v["priority"], 1));
            q.fadeIn = juce::jlimit (0.0, 60000.0, num (v["fadeIn"], 400));
            q.fadeOut = juce::jlimit (0.0, 60000.0, num (v["fadeOut"], 600));
            if (auto* m = v["mask"].getArray()) for (auto& x : *m) if (isInt (x)) q.mask.push_back ((int) x);
        }
        q.inMs = juce::jlimit (0.0, 60000.0, num (v["inMs"], 0));
        q.outMs = juce::jlimit (0.0, 60000.0, num (v["outMs"], 0));
        q.level = juce::jlimit (0.0, 100.0, num (v["level"], 100));
        q.speed = juce::jlimit (10.0, 400.0, num (v["speed"], 100));
        q.repeat = juce::jlimit (0, 999, (int) num (v["repeat"], 0));
        q.then = (int) num (v["then"], -1);
        if (auto* fr = v["frames"].getArray()) for (auto& f : *fr) q.frames.push_back (frameFrom (f));
        if (! v["fadeMs"].isVoid()) q.fadeMs = num (v["fadeMs"], -1);
        if (! v["times"].isVoid())
        {
            q.times = numsFrom (v["times"]); q.fades = numsFrom (v["fades"]);
            q.end = num (v["end"], -1); q.loop = (bool) v["loop"];
            if (q.times.empty()) throw Error (String::fromUTF8 ("Escena inválida"));
        }
        else if (num (v["end"]) != 0 || (bool) v["loop"]) throw Error (String::fromUTF8 ("Escena inválida"));
        p.cues.push_back (q);
    }
    if (auto* shows = d["shows"].getArray())
        for (auto& v : *shows)
        {
            Timeline tl;
            tl.name = v["name"].toString();
            tl.loop = (bool) v["loop"];
            tl.audio = v["audio"].toString();
            tl.bpm = num (v["bpm"], 0);
            if (auto* blocks = v["blocks"].getArray())
                for (auto& x : *blocks)
                {
                    Block bl;
                    if (! isInt (x["cue"])) throw Error (String::fromUTF8 ("Show inválido"));
                    bl.cue = (int) x["cue"]; bl.start = num (x["start"], -1); bl.length = num (x["length"], -1);
                    bl.track = juce::jlimit (0, 3, (int) num (x["track"], 0));
                    tl.blocks.push_back (bl);
                }
            tl.muted = (bool) v["muted"];
            if (auto* c = v["curve"].getArray())
                for (auto& pt : *c)
                    if (auto* a = pt.getArray(); a != nullptr && a->size() == 2)
                        tl.curve.push_back ({ juce::jmax (0.0, num ((*a)[0], 0)), juce::jlimit (0.0, 100.0, num ((*a)[1], 100)) });
            std::sort (tl.curve.begin(), tl.curve.end());
            p.shows.push_back (tl);
        }
    if (auto* b = d["bindings"].getDynamicObject())
        for (auto& prop : b->getProperties())
        {
            Target t;
            if (isInt (prop.value)) t.cue = (int) prop.value; else t.action = prop.value.toString();
            p.bindings[prop.name.toString()] = t;
        }
    if (auto* pg = d["pages"].getArray()) { p.pages.clear(); for (auto& x : *pg) p.pages.add (x.toString()); }
    if (p.pages.isEmpty()) p.pages.add ("General");
    for (auto& q : p.cues) if (q.page >= p.pages.size()) q.page = 0;
    if (auto* gs = d["groups"].getArray())
        for (auto& v : *gs)
        {
            Group g;
            g.name = v["name"].toString(); g.color = v["color"].toString();
            if (g.color.isEmpty()) g.color = "#598ff1";
            if (auto* m = v["fixtures"].getArray()) for (auto& x : *m) if (isInt (x) && (int) x >= 0 && (int) x < (int) p.rig.size()) g.fixtures.push_back ((int) x);
            p.groups.push_back (g);
        }
    if (auto* fv = d["favorites"].getArray()) for (auto& c : *fv) p.favorites.add (c.toString());
    for (auto& q : p.cues) if (q.then >= (int) p.cues.size() || q.then < -2) q.then = -1;
    if (auto* fx = d["effects"].getArray())
        for (auto& v : *fx)
        {
            Effect e;
            e.name = v["name"].toString(); e.kind = v["kind"].toString();
            if (! effectKinds().contains (e.kind)) e.kind = "Pulso";
            if (auto* pal = v["palette"].getArray()) for (auto& c : *pal) e.palette.add (c.toString());
            e.beats = juce::jlimit (0.05, 64.0, num (v["beats"], 2));
            e.size = juce::jlimit (0.0, 100.0, num (v["size"], 100));
            e.spread = juce::jlimit (0.0, 100.0, num (v["spread"], 100));
            if (auto* m = v["fixtures"].getArray()) for (auto& x : *m) if (isInt (x) && (int) x >= 0 && (int) x < (int) p.rig.size()) e.fixtures.push_back ((int) x);
            e.page = juce::jmax (0, (int) num (v["page"], 0));
            if (e.page >= p.pages.size()) e.page = 0;
            p.effects.push_back (e);
        }
    p.bpm = juce::jlimit (30.0, 300.0, num (d["bpm"], 120));
    p.sceneOnly = d["kind"].toString() == "scene";
    p.report = d["report"].toString();
    checkProject (p);
    return p;
}

void checkProject (const Project& d)
{
    validate (d.rig);
    if (d.rig.empty()) throw Error ("Sin luminarias");
    auto bad = [] { return Error (String::fromUTF8 ("Escena inválida")); };
    auto positive = [] (double n) { return std::isfinite (n) && n >= 0; };
    for (auto& q : d.cues)
    {
        auto hex = q.color.substring (1);
        if (! q.color.startsWith ("#") || hex.length() != 6 || ! hex.containsOnly ("0123456789abcdefABCDEF")) throw bad();
        if (! positive (q.fade) || ! std::isfinite (q.beats) || q.beats <= 0) throw bad();
        if (q.fadeMs && ! positive (*q.fadeMs)) throw bad();
        if (q.frames.empty()) throw bad();
        if (! q.times.empty())
        {
            if (q.times.size() != q.frames.size() || q.fades.size() != q.times.size() || q.times[0] != 0 || ! positive (q.end) || q.end <= q.times.back()) throw bad();
            for (size_t i = 0; i < q.times.size(); ++i)
                if (! positive (q.times[i]) || (i && q.times[i] <= q.times[i - 1]) || ! positive (q.fades[i])) throw bad();
        }
        for (auto& f : q.frames)
        {
            if (f.size() != d.rig.size()) throw bad();
            for (size_t i = 0; i < f.size(); ++i)
                if ((int) f[i].size() != d.rig[i].ch.length()) throw bad();
        }
    }
    for (auto& [k, t] : d.bindings)
        if (t.cue >= (int) d.cues.size() || ! t.valid()) throw Error (String::fromUTF8 ("Asignación MIDI inválida: ") + k);
    for (auto& tl : d.shows)
        for (auto& b : tl.blocks)
            if (b.cue < 0 || b.cue >= (int) d.cues.size() || ! std::isfinite (b.start) || b.start < 0 || ! std::isfinite (b.length) || b.length <= 0)
                throw Error (String::fromUTF8 ("Show inválido: ") + tl.name);
}

// ---------------------------------------------------------------- QLC+
static std::vector<juce::XmlElement*> kids (const juce::XmlElement* e, const String& tag)
{
    std::vector<juce::XmlElement*> out;
    if (e != nullptr) for (auto* c : e->getChildWithTagNameIterator (tag)) out.push_back (c);
    return out;
}

static int qnum (const String& s)
{
    if (s.isEmpty() || ! s.containsOnly ("0123456789") || s.length() > 9) throw Error (String::fromUTF8 ("Número QLC+ inválido"));
    return s.getIntValue();
}

static void allDescendants (juce::XmlElement* e, const String& tag, std::vector<juce::XmlElement*>& out)
{
    for (auto* c : e->getChildIterator())
    {
        if (c->hasTagName (tag)) out.push_back (c);
        allDescendants (c, tag, out);
    }
}

Project fromQLC (const String& xml)
{
    if (xml.containsIgnoreCase ("<!ENTITY")) throw Error ("Entidades XML no admitidas");
    auto doc = juce::parseXML (xml);
    if (doc == nullptr || ! doc->hasTagName ("Workspace")) throw Error (String::fromUTF8 ("Workspace QLC+ inválido"));
    auto* engine = doc->getChildByName ("Engine");
    if (engine == nullptr) throw Error (String::fromUTF8 ("Workspace QLC+ inválido"));
    Project p;
    std::map<String, int> fixtures;
    juce::StringArray unknown;
    int i = 0;
    for (auto* f : kids (engine, "Fixture"))
    {
        auto field = [f] (const char* k) { auto* c = f->getChildByName (k); return c ? c->getAllSubText().trim() : String(); };
        int count = qnum (field ("Channels"));
        auto model = field ("Model"), id = field ("ID");
        if (count < 1 || count > 512 || fixtures.count (id)) throw Error (String::fromUTF8 ("Luminaria inválida"));
        fixtures[id] = i;
        String map;
        if (model == "LPC010N" && count == 8) map = "DRGBWXXX";
        else if (model == "200W COB LED" && count == 6) map = "DXXXXX";
        else if (count == 1 && model.containsIgnoreCase ("dimmer")) map = "D";
        if (map.isEmpty()) { unknown.add (field ("Name")); map = String::repeatedString ("X", count); }
        Fixture fx;
        fx.name = field ("Name").isNotEmpty() ? field ("Name") : model;
        fx.ch = map; fx.a = 1 + qnum (field ("Address")); fx.u = qnum (field ("Universe"));
        fx.x = (float) (80 + i % 10 * 101); fx.y = (float) (80 + (i / 10) % 5 * 110);
        p.rig.push_back (fx);
        ++i;
    }
    validate (p.rig);
    if (p.rig.empty()) throw Error ("Sin luminarias");

    auto functions = kids (engine, "Function");
    std::map<String, Cue> scenes, bank;
    std::vector<String> sceneOrder, bankOrder;
    std::set<String> used;
    auto make = [] (juce::XmlElement* f, std::vector<Frame> frames) {
        Cue q;
        q.name = f->getStringAttribute ("Name");
        if (q.name.isEmpty()) q.name = "Cue " + f->getStringAttribute ("ID");
        q.frames = std::move (frames);
        return q;
    };
    for (auto* f : functions)
    {
        if (f->getStringAttribute ("Type") != "Scene") continue;
        Frame frame = zeros (p.rig);
        for (auto* v : kids (f, "FixtureVal"))
        {
            auto it = fixtures.find (v->getStringAttribute ("ID"));
            auto vals = juce::StringArray::fromTokens (v->getAllSubText().trim(), ",", "");
            vals.removeEmptyStrings();
            for (int k = 0; k + 1 < vals.size(); k += 2)
            {
                int ch = qnum (vals[k].trim()), val = qnum (vals[k + 1].trim());
                if (it == fixtures.end() || ch >= (int) frame[(size_t) it->second].size() || val > 255)
                    throw Error (String::fromUTF8 ("Canal inválido en ") + f->getStringAttribute ("ID"));
                frame[(size_t) it->second][(size_t) ch] = (juce::uint8) val;
            }
        }
        auto q = make (f, { frame });
        auto* speed = f->getChildByName ("Speed");
        q.fadeMs = speed ? speed->getStringAttribute ("FadeIn").getDoubleValue() : 0.0;
        if (! std::isfinite (*q.fadeMs) || *q.fadeMs < 0 || *q.fadeMs > 3.6e6) q.fadeMs = 0.0;
        auto id = f->getStringAttribute ("ID");
        scenes[id] = q; sceneOrder.push_back (id);
    }
    int skipped = 0;
    for (auto* f : functions)
    {
        auto type = f->getStringAttribute ("Type");
        if (type == "Scene") continue;
        bool show = type == "Show";
        std::vector<juce::XmlElement*> tracks;
        for (auto* t : kids (f, "Track"))
        {
            auto m = t->getStringAttribute ("isMute").toLowerCase();
            if (m != "1" && m != "true") tracks.push_back (t);
        }
        auto text = [f] (const char* k) { auto* c = f->getChildByName (k); return c ? c->getAllSubText().trim() : String(); };
        if (show ? tracks.size() != 1 : (type != "Chaser" || text ("Direction") != "Forward" || text ("RunOrder") != "Loop")) { ++skipped; continue; }
        auto steps = show ? kids (tracks[0], "ShowFunction") : kids (f, "Step");
        if (show)
            std::stable_sort (steps.begin(), steps.end(), [] (auto* a, auto* b) {
                return a->getStringAttribute ("StartTime").getDoubleValue() < b->getStringAttribute ("StartTime").getDoubleValue(); });
        double end = 0;
        std::vector<Frame> frames;
        std::vector<double> times, fades;
        std::vector<String> refs;
        for (auto* s : steps)
        {
            auto ref = show ? s->getStringAttribute ("ID") : s->getAllSubText().trim();
            auto it = scenes.find (ref);
            double at = show ? qnum (s->getStringAttribute ("StartTime")) : end;
            double duration = qnum (s->getStringAttribute (show ? "Duration" : "Hold"));
            if (it == scenes.end() || duration <= 0 || std::abs (at - end) > 1) break;
            refs.push_back (ref);
            frames.push_back (it->second.frames[0]);
            times.push_back (at);
            fades.push_back (show ? it->second.fadeMs.value_or (0) : (double) qnum (s->getStringAttribute ("FadeIn")));
            end = at + duration;
        }
        if (frames.empty() || frames.size() != steps.size()) { ++skipped; continue; }
        for (auto& r : refs) used.insert (r);
        auto q = make (f, frames);
        q.times = times; q.fades = fades; q.end = end; q.loop = ! show;
        q.color = show ? "#a385ff" : "#12bca1";
        auto id = f->getStringAttribute ("ID");
        bank[id] = q; bankOrder.push_back (id);
    }
    std::map<String, int> routes;
    auto include = [&] (const String& ref) -> int {
        auto b = bank.find (ref);
        auto s = scenes.find (ref);
        if (b == bank.end() && s == scenes.end()) return -1;
        if (! routes.count (ref)) { routes[ref] = (int) p.cues.size(); p.cues.push_back (b != bank.end() ? b->second : s->second); }
        return routes[ref];
    };
    if (auto* vc = doc->getChildByName ("VirtualConsole"))
    {
        std::vector<juce::XmlElement*> buttons;
        allDescendants (vc, "Button", buttons);
        for (auto* b : buttons)
        {
            auto* fn = b->getChildByName ("Function");
            int idx = include (fn ? fn->getStringAttribute ("ID") : String());
            auto* in = b->getChildByName ("Input");
            int channel = in ? in->getStringAttribute ("Channel").getIntValue() : -1;
            auto caption = b->getStringAttribute ("Caption").trim().upToFirstOccurrenceOf (" ", false, false);
            if (idx >= 0 && channel >= 128 && channel < 256 && caption == String (channel - 128))
                p.bindings["N1/" + String (channel - 128)] = Target { idx, {} };
        }
    }
    for (auto& r : bankOrder) include (r);
    for (auto& r : sceneOrder) if (! used.count (r)) include (r);
    if (p.cues.empty()) throw Error ("Sin escenas compatibles");
    p.report = String (scenes.size()) + String::fromUTF8 (" escenas fuente · ") + String (bank.size()) + String::fromUTF8 (" secuencias · ")
             + String (skipped) + String::fromUTF8 (" funciones omitidas · ") + String (unknown.size())
             + String::fromUTF8 (" perfiles manuales X. Canales ausentes en cero. Revisá MIDI y direcciones antes de emitir.");
    checkProject (p);
    return p;
}

QxfProfile parseQxf (const String& xml)
{
    if (xml.containsIgnoreCase ("<!ENTITY")) throw Error ("Entidades XML no admitidas");
    auto root = juce::parseXML (xml);
    if (root == nullptr || ! root->hasTagName ("FixtureDefinition")) throw Error (String::fromUTF8 ("Perfil QXF sin modos válidos"));
    QxfProfile p;
    std::map<String, String> letter;
    std::map<String, int> openValue;
    for (auto* c : kids (root.get(), "Channel"))
    {
        auto* group = c->getChildByName ("Group");
        bool shutter = (group && group->getAllSubText().trim() == "Shutter") || c->getStringAttribute ("Preset").startsWith ("Shutter");
        if (shutter)
            for (auto* cap : kids (c, "Capability"))
            {
                auto t = cap->getAllSubText().toLowerCase();
                if (cap->getStringAttribute ("Preset") == "ShutterOpen" || ((t.contains ("open") || t == "on") && ! t.contains ("clos")))
                { openValue[c->getStringAttribute ("Name")] = cap->getIntAttribute ("Min"); break; }
            }
        auto name = c->getStringAttribute ("Name");
        auto preset = c->getStringAttribute ("Preset");
        auto* colour = c->getChildByName ("Colour");
        auto col = colour ? colour->getAllSubText().trim() : String();
        String l;
        if (col == "Red" || preset == "IntensityRed") l = "R";
        else if (col == "Green" || preset == "IntensityGreen") l = "G";
        else if (col == "Blue" || preset == "IntensityBlue") l = "B";
        else if (col == "White" || preset == "IntensityWhite") l = "W";
        else if (preset == "IntensityMasterDimmer" || preset == "IntensityDimmer") l = "D";
        letter[name] = l;
    }
    auto text = [&] (const char* k) { auto* c = root->getChildByName (k); return c ? c->getAllSubText().trim() : String(); };
    p.name = (text ("Manufacturer") + " " + text ("Model")).trim();
    for (auto* m : kids (root.get(), "Mode"))
    {
        QxfProfile::Mode mode;
        mode.name = m->getStringAttribute ("Name");
        auto list = kids (m, "Channel");
        std::stable_sort (list.begin(), list.end(), [] (auto* a, auto* b) {
            return a->getIntAttribute ("Number") < b->getIntAttribute ("Number"); });
        for (int i = 0; i < (int) list.size(); ++i)
        {
            auto n = list[(size_t) i]->getAllSubText().trim();
            if (list[(size_t) i]->getIntAttribute ("Number", -1) != i) mode.contiguous = false;
            mode.channels.add (n);
            mode.defaults.push_back (openValue.count (n) ? openValue[n] : 0);
            auto l = letter[n];
            if (l.isEmpty())
            {
                auto low = n.toLowerCase();
                l = (low == "master dimmer" || low == "dimmer" || low == "intensity" || low == "master") ? "D" : "X";
            }
            mode.order << l;
        }
        mode.order = refineLetters (mode.order, mode.channels);
        if (! list.empty() && list.size() <= 512) p.modes.push_back (mode);
    }
    if (p.modes.empty()) throw Error (String::fromUTF8 ("Perfil QXF sin modos válidos"));
    return p;
}

// ---------------------------------------------------------------- MIDI
void MidiMapper::handle (const juce::uint8* d, int n, const String& source, double now)
{
    if (n < 1 || bindings == nullptr) return;
    int s = d[0];
    if (s == 0xf8)
    {
        if (source.isNotEmpty() && source != clockPort) return;
        if (clockPort.isEmpty()) return;
        clock.push_back (now);
        if (clock.size() > 24)
        {
            double span = clock[24] - clock.front();
            clock.pop_front();
            int b = span > 0 ? (int) std::lround (60000.0 / span) : 0;
            if (b >= 30 && b <= 300 && bpm) bpm (b);
        }
        return;
    }
    int type = s >> 4;
    if (type != 8 && type != 9 && type != 11 && type != 12) return;
    if (n < 2) return;
    int k = d[1];
    bool hasV = n >= 3 && type != 12;
    int v = hasV ? d[2] : 0;
    String id = String (type == 9 || type == 8 ? "N" : type == 11 ? "CC" : "PC") + String ((s & 15) + 1) + "/" + String (k);
    if (signal && type != 8) signal (id + (hasV ? " " + String (v) : String()));
    auto it = bindings->find (id);
    if (type == 8 || (type == 9 && ! v))
    {
        if (! learn && it != bindings->end() && release) release (it->second);
        return;
    }
    auto holdKey = source.isNotEmpty() ? source + "|" + id : id;
    bool isMaster = it != bindings->end() && continuous (it->second.action);
    if (type == 11)
    {
        if (v < 64)
        {
            if (held.count (holdKey) && it != bindings->end() && ! isMaster && release) release (it->second);
            held.erase (holdKey);
        }
        else if (! isMaster && ! learn)
        {
            if (held.count (holdKey)) return;
            held.insert (holdKey);
        }
    }
    if (learn)
    {
        if (continuous (learn->action) && type != 11) return;
        if (type == 11 && ! continuous (learn->action) && v >= 64) held.insert (holdKey);
        (*bindings)[id] = *learn;
        learn.reset();
        if (learned) learned (id);
        return;
    }
    if (it == bindings->end()) return;
    if (isMaster)
    {
        int pct = (int) std::lround (v * 100.0 / 127.0);
        if (it->second.action == "master") { if (master) master (pct); }
        else if (value) value (it->second, pct);
    }
    else if (type != 11 || v >= 64) { if (fire) fire (it->second); }
}
}
