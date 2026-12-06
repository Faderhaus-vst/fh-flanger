#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <atomic>
#include <complex>
#include "ModDelay.h"

/** DSP von FH Flanger - ohne JUCE-Processor, damit der Test ihn direkt messen kann.
    Kurze Verzögerung (0,2..15 ms) mit Rückkopplung, von einem Sinus-LFO gefahren; rechts 90° versetzt.
    Der nasse Anteil wird mit sqrt(1 - fb²) skaliert, damit Rauschen bei jeder Rückkopplung gleich laut bleibt.
    Trockenes Signal unverzögert (Latenz 0). */
class FlangerDsp
{
public:
    struct Settings
    {
        float rateHz = 0.3f;    // LFO-Geschwindigkeit
        float depth = 0.7f;     // 0..1: Verzögerung schwankt um bis zu +-90 %
        float delayMs = 2.0f;   // Mittelwert 0,2..15 ms
        float feedback = 0.5f;  // -0,95..0,95
        float mix = 0.5f;       // 0..1
        float offsetDeg = 90.0f;  // LFO rechts gegenüber links versetzt, -360..360°
        float motionHz = 0.0f;    // -10..10 Hz: der Versatz dreht sich mit dieser Geschwindigkeit weiter
        float spread = 0.0f;      // 0..1: Verzögerung links kürzer, rechts länger (bis x0,5 / x1,5)
        bool scroll = false;      // Durchlauf: Verzögerung läuft stetig in eine Richtung (Barber-Pole)
    };

    static constexpr float maxSpreadFactor = 1.5f;

    void prepare (double sampleRate, int maxBlockSize, int numChannels);
    void reset();

    /** Verarbeitet den Block an Ort und Stelle. Einstellungen werden pro Block übernommen und geglättet. */
    void process (juce::AudioBuffer<float>&, const Settings&);

    float getPhase() const noexcept { return phaseOut.load(); }

    /** Verzögerung in ms bei LFO-Phase 'phase' (Zyklen) - gemeinsam für DSP und Anzeige. */
    static float delayAt (float delayMs, float depth, float phase) noexcept
    {
        return delayMs * (1.0f + 0.9f * depth * std::sin (juce::MathConstants<float>::twoPi * phase));
    }

    static float wetGain (float feedback) noexcept { return std::sqrt (1.0f - feedback * feedback); }

    /** Höchste Schleifenverstärkung im Durchlauf (Scroll), siehe process(). */
    static constexpr float maxScrollLoopGain = 0.97f;

    /** Schutz für das, was in die Verzögerung zurückgeschrieben wird: NaN/Inf und Denormale werden 0,
        über +12 dBFS (4,0) wird weich auf höchstens 8,0 begrenzt. Normale Pegel bleiben unberührt. */
    static float safeFeedback (float v) noexcept
    {
        if (! std::isfinite (v) || std::abs (v) < 1.0e-20f)
            return 0.0f;
        constexpr float knee = 4.0f;
        const float a = std::abs (v);
        if (a <= knee)
            return v;
        const float over = a - knee;
        return std::copysign (knee + over / (1.0f + over / knee), v);
    }

    /** Frequenzgang (Betrag) bei Verzögerung delayMs - für die Anzeige. */
    static float magnitude (double hz, double sampleRate, float delayMs, float feedback, float mix)
    {
        const double w = juce::MathConstants<double>::twoPi * hz / sampleRate;
        const std::complex<double> z = std::polar (1.0, -w * delayMs * sampleRate / 1000.0);
        const std::complex<double> h = (1.0 - (double) mix) + (double) mix * (double) wetGain (feedback) * z / (1.0 - (double) feedback * z);
        return (float) std::abs (h);
    }

private:
    double sampleRate = 44100.0, phase = 0.0, motionPhase = 0.0;
    std::array<ModDelay, 2> lines;
    juce::SmoothedValue<float> depth { 0.7f }, delay { 2.0f }, feedback { 0.5f }, mix { 0.5f },
                               offset { 0.25f }, spread { 0.0f }, scrollMix { 0.0f };
    std::atomic<float> phaseOut { 0.0f };
};
