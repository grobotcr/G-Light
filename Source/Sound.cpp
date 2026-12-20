#include "Sound.h"
#include <algorithm>
#include <cmath>

namespace gl
{
void BeatTracker::prepare (double sampleRate)
{
    sr = sampleRate > 0 ? sampleRate : 44100;
    lp = env = slow = 0; peak = 0.05; t = 0; lastBeat = -1; hop = 0; hopFill = 0;
    intervals.clear();
    tempo = 0;
}

void BeatTracker::process (const float* x, int n)
{
    const double aLow = 1.0 - std::exp (-2.0 * 3.14159265 * 150.0 / sr);   // filtro de graves ~150 Hz
    const int hopSize = (int) (sr * 0.0116);                                  // ~11,6 ms
    double sum = 0;
    for (int i = 0; i < n; ++i)
    {
        lp += aLow * (x[i] - lp);
        hop += lp * lp;
        sum += (double) x[i] * x[i];
        if (++hopFill < hopSize) continue;
        double e = std::sqrt (hop / hopFill);
        hop = 0; hopFill = 0;
        t += (double) hopSize / sr * 1000.0;
        env = e > env ? e : env * 0.9;              // ataque rápido
        slow += (e - slow) * 0.02;                  // promedio ~0,6 s
        // Pulso: los graves suben claramente sobre su promedio
        if (e > slow * 1.45 && e > 0.003 && (lastBeat < 0 || t - lastBeat > 280))
        {
            if (lastBeat >= 0)
            {
                double d = t - lastBeat;
                while (d < 375) d *= 2;             // plegar a 60–160 BPM
                while (d > 1000) d /= 2;
                intervals.push_back (d);
                if (intervals.size() > 12) intervals.pop_front();
                if (intervals.size() >= 6)
                {
                    std::vector<double> v (intervals.begin(), intervals.end());
                    std::nth_element (v.begin(), v.begin() + (long) v.size() / 2, v.end());
                    double med = v[v.size() / 2];
                    int near = 0;
                    for (double k : intervals) if (std::abs (k - med) < med * 0.08) ++near;
                    if (near * 2 >= (int) intervals.size())
                    {
                        double b = 60000.0 / med;
                        double old = tempo.load();
                        tempo = old > 0 ? old + (b - old) * 0.3 : b;
                    }
                }
            }
            lastBeat = t;
            ++beatCount;
        }
    }
    // Nivel con control automático de ganancia (el pico se va olvidando en ~10 s)
    double rms = n > 0 ? std::sqrt (sum / n) : 0;
    peak = std::max (rms, peak * std::pow (0.5, n / (sr * 3.0)));
    peak = std::max (peak, 0.01);
    lvl = (float) std::min (1.0, rms / peak);
}

void SoundInput::audioDeviceAboutToStart (juce::AudioIODevice* d)
{
    tracker.prepare (d != nullptr ? d->getCurrentSampleRate() : 44100);
    mono.assign (8192, 0);
    hasInput = d != nullptr && d->getActiveInputChannels().countNumberOfSetBits() > 0;
}

void SoundInput::audioDeviceIOCallbackWithContext (const float* const* in, int numIn, float* const* out, int numOut,
                                                   int n, const juce::AudioIODeviceCallbackContext&)
{
    for (int c = 0; c < numOut; ++c) if (out[c] != nullptr) std::fill (out[c], out[c] + n, 0.0f);   // no suena nada desde aquí
    if (numIn <= 0 || n <= 0) return;
    if ((int) mono.size() < n) mono.resize ((size_t) n);
    std::fill (mono.begin(), mono.begin() + n, 0.0f);
    int used = 0;
    for (int c = 0; c < numIn; ++c)
        if (in[c] != nullptr) { ++used; for (int i = 0; i < n; ++i) mono[(size_t) i] += in[c][i]; }
    if (used > 1) for (int i = 0; i < n; ++i) mono[(size_t) i] /= (float) used;
    if (used > 0) tracker.process (mono.data(), n);
}
}
