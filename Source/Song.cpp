#include "Song.h"
#include <cmath>

namespace gl
{
using juce::String;

juce::AudioFormatManager& audioFormats()
{
    static juce::AudioFormatManager m;
    static bool init = false;
    if (! init) { m.registerBasicFormats(); init = true; }
    return m;
}

static float percentile (std::vector<float> v, float p)
{
    if (v.empty()) return 0;
    std::sort (v.begin(), v.end());
    return v[(size_t) juce::jlimit (0, (int) v.size() - 1, (int) std::lround (p * (v.size() - 1)))];
}

SongAnalysis analyzeSamples (const float* x, int n, double sr)
{
    SongAnalysis a;
    if (n <= 0 || sr <= 0) { a.error = "Audio vacío"; return a; }
    a.duration = n / sr;
    // Forma de onda: máximo cada 50 ms
    int peakStep = juce::jmax (1, (int) (sr / 20));
    for (int i = 0; i < n; i += peakStep)
    {
        float m = 0;
        for (int k = i; k < juce::jmin (n, i + peakStep); ++k) m = juce::jmax (m, std::abs (x[k]));
        a.peaks.push_back (m);
    }
    float maxPeak = 0;
    for (auto p : a.peaks) maxPeak = juce::jmax (maxPeak, p);
    if (maxPeak > 0) for (auto& p : a.peaks) p /= maxPeak;

    // Envolvente de ataques: energía total y de agudos (diferencia) por ventana de ~23 ms
    int step = juce::jmax (1, (int) std::lround (sr / 11025.0));
    double sr2 = sr / step;
    std::vector<float> y;
    y.reserve ((size_t) (n / step + 1));
    for (int i = 0; i + step <= n; i += step)
    {
        float s = 0;
        for (int k = 0; k < step; ++k) s += x[i + k];
        y.push_back (s / step);
    }
    const int hop = 256;
    double fr = sr2 / hop;
    int frames = (int) y.size() / hop;
    if (frames < 64) { a.error = String::fromUTF8 ("La canción es demasiado corta"); return a; }
    std::vector<float> energy ((size_t) frames), onset ((size_t) frames, 0.0f);
    float prevE = 0, prevH = 0;
    for (int f = 0; f < frames; ++f)
    {
        double e = 0, h = 0;
        for (int k = 0; k < hop; ++k)
        {
            float v = y[(size_t) (f * hop + k)];
            float d = v - (f * hop + k > 0 ? y[(size_t) (f * hop + k - 1)] : 0.0f);
            e += v * v; h += d * d;
        }
        energy[(size_t) f] = (float) std::sqrt (e / hop);
        float le = (float) std::log (1e-6 + e), lh = (float) std::log (1e-6 + h);
        if (f > 0) onset[(size_t) f] = juce::jmax (0.0f, lh - prevH) + 0.5f * juce::jmax (0.0f, le - prevE);
        prevE = le; prevH = lh;
    }
    // Quitar la media local (~0,5 s) para quedarnos con los golpes
    int w = juce::jmax (2, (int) (fr * 0.5));
    std::vector<float> o2 ((size_t) frames, 0.0f);
    double run = 0;
    for (int f = 0; f < frames; ++f)
    {
        run += onset[(size_t) f];
        if (f >= w) run -= onset[(size_t) (f - w)];
        o2[(size_t) f] = juce::jmax (0.0f, onset[(size_t) f] - (float) (run / juce::jmin (f + 1, w)));
    }
    // Tempo por autocorrelación, con preferencia suave por ~110 BPM
    auto ac = [&] (int lag) {
        if (lag <= 0 || lag >= frames) return 0.0;
        double s = 0;
        for (int f = 0; f + lag < frames; ++f) s += o2[(size_t) f] * o2[(size_t) (f + lag)];
        return s / (frames - lag);
    };
    int minLag = (int) std::floor (fr * 60 / 200), maxLag = (int) std::ceil (fr * 60 / 55);
    std::vector<double> score ((size_t) maxLag + 2, 0.0);
    int best = minLag;
    for (int lag = minLag; lag <= maxLag; ++lag)
    {
        double bpm = 60 * fr / lag;
        double weight = std::exp (-0.5 * std::pow (std::log2 (bpm / 110.0) / 0.9, 2));
        score[(size_t) lag] = weight * (ac (lag) + 0.5 * ac (lag * 2) + 0.25 * ac (lag / 2));
        if (score[(size_t) lag] > score[(size_t) best]) best = lag;
    }
    double lagF = best;
    if (best > minLag && best < maxLag)
    {
        double l = score[(size_t) best - 1], c = score[(size_t) best], r = score[(size_t) best + 1];
        double den = l - 2 * c + r;
        if (std::abs (den) > 1e-12) lagF = best + 0.5 * (l - r) / den;
    }
    double bpm = 60 * fr / lagF;
    while (bpm < 62) bpm *= 2;
    while (bpm > 170) bpm /= 2;
    a.bpm = std::round (bpm * 10) / 10;
    // Fase: dónde caen los pulsos
    double period = fr * 60 / a.bpm;
    double bestSum = -1;
    int bestOffset = 0;
    for (int off = 0; off < (int) period; ++off)
    {
        double s = 0;
        for (double t = off; t < frames; t += period) s += o2[(size_t) (int) t];
        if (s > bestSum) { bestSum = s; bestOffset = off; }
    }
    a.firstBeat = bestOffset / fr;
    // Energía por compás (4 pulsos)
    double bar = a.barSeconds();
    int bars = juce::jmax (1, (int) std::ceil ((a.duration - a.firstBeat) / bar));
    std::vector<float> raw;
    for (int b = 0; b < bars; ++b)
    {
        int f0 = (int) ((a.firstBeat + b * bar) * fr), f1 = juce::jmin (frames, (int) ((a.firstBeat + (b + 1) * bar) * fr));
        double s = 0;
        int c = 0;
        for (int f = juce::jmax (0, f0); f < f1; ++f) { s += energy[(size_t) f]; ++c; }
        raw.push_back (c ? (float) (s / c) : 0.0f);
    }
    std::vector<float> smooth (raw.size());
    for (size_t b = 0; b < raw.size(); ++b)
    {
        float s = 0; int c = 0;
        for (int k = -1; k <= 1; ++k)
            if ((int) b + k >= 0 && (int) b + k < (int) raw.size()) { s += raw[b + (size_t) k]; ++c; }
        smooth[b] = s / c;
    }
    float lo = percentile (smooth, 0.1f), hi = percentile (smooth, 0.9f);
    for (auto v : smooth) a.barEnergy.push_back (hi > lo ? juce::jlimit (0.0f, 1.0f, (v - lo) / (hi - lo)) : 0.5f);
    // Secciones por nivel de energía, mínimo 4 compases, máximo 16
    std::vector<SongAnalysis::Section> secs;
    for (int b = 0; b < (int) a.barEnergy.size(); ++b)
    {
        float v = a.barEnergy[(size_t) b];
        int level = v < 0.35f ? 0 : v < 0.7f ? 1 : 2;
        if (secs.empty() || secs.back().level != level) secs.push_back ({ b, b + 1, level });
        else secs.back().endBar = b + 1;
    }
    std::vector<SongAnalysis::Section> merged;
    for (auto s : secs)
    {
        if (! merged.empty() && s.endBar - s.startBar < 4) { merged.back().endBar = s.endBar; continue; }
        if (! merged.empty() && merged.back().endBar - merged.back().startBar < 4) { merged.back().endBar = s.endBar; merged.back().level = s.level; continue; }
        if (! merged.empty() && merged.back().level == s.level) { merged.back().endBar = s.endBar; continue; }
        merged.push_back (s);
    }
    for (auto s : merged)
        for (int b = s.startBar; b < s.endBar; b += 16)
            a.sections.push_back ({ b, juce::jmin (s.endBar, b + 16), s.level });
    return a;
}

SongAnalysis analyzeSong (const juce::File& file)
{
    SongAnalysis a;
    std::unique_ptr<juce::AudioFormatReader> reader (audioFormats().createReaderFor (file));
    if (reader == nullptr) { a.error = String::fromUTF8 ("No se pudo leer el audio (usá WAV, MP3, FLAC, OGG o M4A)"); return a; }
    auto n = (int) juce::jmin<juce::int64> (reader->lengthInSamples, (juce::int64) (reader->sampleRate * 60 * 20));
    juce::AudioBuffer<float> buf ((int) juce::jmax (1u, reader->numChannels), n);
    reader->read (&buf, 0, n, 0, true, true);
    std::vector<float> mono ((size_t) n, 0.0f);
    for (int c = 0; c < buf.getNumChannels(); ++c)
    {
        auto* d = buf.getReadPointer (c);
        for (int i = 0; i < n; ++i) mono[(size_t) i] += d[i] / buf.getNumChannels();
    }
    return analyzeSamples (mono.data(), n, reader->sampleRate);
}

namespace
{
struct Look { const char* palette; const char* kind; double level, beats, fade; };
const Look looks[3][5] = {
    { { "Templo", "Respirar", 0.45, 8, 0.95 }, { u8"Orquídea", "Fijo", 0.4, 8, 0.9 }, { "Polar", "Respirar", 0.5, 8, 0.95 },
      { "Bosque", "Fijo", 0.4, 8, 0.9 }, { u8"Adoración", "Respirar", 0.45, 8, 0.95 } },
    { { u8"Adoración", "Ola", 0.75, 4, 0.85 }, { "Polar", "Ola", 0.7, 4, 0.85 }, { "Bosque", "Ola", 0.7, 4, 0.85 },
      { u8"Orquídea", "Barrido", 0.75, 2, 0.7 }, { "Templo", "Ola", 0.8, 4, 0.85 } },
    { { "Fuego", "Ola", 1.0, 1, 0.5 }, { u8"Adoración", "Barrido", 1.0, 1, 0.35 }, { "Polar", "Ola", 1.0, 2, 0.5 },
      { "Navidad", "Ola", 1.0, 1, 0.5 }, { u8"Orquídea", "Barrido", 1.0, 1, 0.35 } },
};
const char* levelNames[3] = { "suave", "media", "fuerte" };
}

int songLookCount() { return 5; }

Cue songLookCue (int level, int variant, const String& name, const Rig& rig)
{
    level = juce::jlimit (0, 2, level);
    auto& look = looks[level][((variant % 5) + 5) % 5];
    auto pal = palettes().count (String::fromUTF8 (look.palette)) ? palettes().at (String::fromUTF8 (look.palette)) : palettes().begin()->second;
    std::vector<int> all;
    for (int i = 0; i < (int) rig.size(); ++i) all.push_back (i);
    return pattern (name, pal, look.level * 255, look.beats, look.fade, look.kind, rig, all, rest (rig));
}

int songLevelOf (const String& n)
{
    for (int l = 2; l >= 0; --l) if (n.endsWithIgnoreCase (levelNames[l]) || n.containsIgnoreCase (String (" ") + levelNames[l])) return l;
    return -1;
}

int songVariantOf (const Cue& q, int level)
{
    level = juce::jlimit (0, 2, level);
    for (int v = 0; v < 5; ++v)
    {
        auto& look = looks[level][v];
        auto it = palettes().find (String::fromUTF8 (look.palette));
        if (it != palettes().end() && q.color.equalsIgnoreCase (it->second[0]) && std::abs (q.beats - look.beats) < 0.01) return v;
    }
    return -1;
}

GeneratedShow buildSongShow (const SongAnalysis& a, const Rig& rig, const String& title, int page)
{
    GeneratedShow g;
    Frame base = rest (rig);
    int used[3] = { 0, 0, 0 };
    double bar = a.barSeconds() * 1000;
    for (size_t s = 0; s < a.sections.size(); ++s)
    {
        auto& sec = a.sections[s];
        int lv = juce::jlimit (0, 2, sec.level);
        auto name = title + String::fromUTF8 (" · ") + String ((int) s + 1).paddedLeft ('0', 2) + " " + levelNames[lv];
        auto q = songLookCue (lv, used[lv]++ % 3, name, rig);
        q.page = page;
        g.cues.push_back (q);
        Block b;
        b.cue = (int) g.cues.size() - 1;
        b.start = s == 0 ? 0.0 : (a.firstBeat * 1000 + sec.startBar * bar);
        double end = s + 1 < a.sections.size() ? a.firstBeat * 1000 + a.sections[s + 1].startBar * bar : a.duration * 1000;
        b.length = juce::jmax (250.0, end - b.start);
        g.timeline.blocks.push_back (b);
    }
    Cue last;
    last.name = title + String::fromUTF8 (" · final");
    last.color = "#3b3f48";
    last.frames = { base };
    last.fadeMs = 3000.0;
    last.page = page;
    g.cues.push_back (last);
    g.timeline.blocks.push_back ({ (int) g.cues.size() - 1, a.duration * 1000, 4000 });
    g.timeline.name = title;
    g.timeline.bpm = a.bpm;
    return g;
}
}
