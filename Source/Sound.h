// Entrada de audio en vivo: nivel (sonido a luz) y detección de pulsos (BPM).
#pragma once
#include <juce_audio_devices/juce_audio_devices.h>
#include <atomic>
#include <deque>
#include <vector>

namespace gl
{
// Análisis independiente del dispositivo: se le pasan muestras mono y la frecuencia.
class BeatTracker
{
public:
    void prepare (double sampleRate);
    void process (const float* mono, int n);
    float level() const { return lvl.load(); }      // 0–1 con control automático de ganancia
    double bpm() const { return tempo.load(); }      // 0 hasta tener pulsos estables
    int beats() const { return beatCount.load(); }
private:
    double sr = 44100, lp = 0, env = 0, slow = 0, peak = 0.05, t = 0, lastBeat = -1;
    double hop = 0; int hopFill = 0;
    std::deque<double> intervals;
    std::atomic<float> lvl { 0 };
    std::atomic<double> tempo { 0 };
    std::atomic<int> beatCount { 0 };
};

class SoundInput : public juce::AudioIODeviceCallback
{
public:
    BeatTracker tracker;
    std::atomic<bool> hasInput { false };
    void audioDeviceIOCallbackWithContext (const float* const* in, int numIn, float* const* out, int numOut,
                                           int n, const juce::AudioIODeviceCallbackContext&) override;
    void audioDeviceAboutToStart (juce::AudioIODevice*) override;
    void audioDeviceStopped() override {}
private:
    std::vector<float> mono;
};
}
