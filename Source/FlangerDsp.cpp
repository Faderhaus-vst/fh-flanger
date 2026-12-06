#include "FlangerDsp.h"

void FlangerDsp::prepare (double sr, int, int)
{
    sampleRate = sr;
    for (auto& l : lines)
        l.prepare ((int) std::ceil (0.015 * maxSpreadFactor * 1.9 * sr) + 8);   // max. 15 ms * Spread 1,5 * 1,9

    for (auto* v : { &depth, &delay, &feedback, &mix, &offset, &spread, &scrollMix })
        v->reset (sr, 0.05);

    reset();
}

void FlangerDsp::reset()
{
    for (auto& l : lines)
        l.reset();
    phase = 0.0;
    motionPhase = 0.0;
    phaseOut = 0.0f;

    for (auto* v : { &depth, &delay, &feedback, &mix, &offset, &spread, &scrollMix })
        v->setCurrentAndTargetValue (v->getTargetValue());
}

void FlangerDsp::process (juce::AudioBuffer<float>& buffer, const Settings& s)
{
    const int numSamples = buffer.getNumSamples();
    const int numChannels = juce::jmin (2, buffer.getNumChannels());

    depth.setTargetValue (juce::jlimit (0.0f, 1.0f, s.depth));
    delay.setTargetValue (juce::jlimit (0.2f, 15.0f, s.delayMs));
    feedback.setTargetValue (juce::jlimit (-0.95f, 0.95f, s.feedback));
    mix.setTargetValue (juce::jlimit (0.0f, 1.0f, s.mix));
    offset.setTargetValue (juce::jlimit (-360.0f, 360.0f, s.offsetDeg) / 360.0f);
    spread.setTargetValue (juce::jlimit (0.0f, 1.0f, s.spread));
    scrollMix.setTargetValue (s.scroll ? 1.0f : 0.0f);

    const double increment = juce::jlimit (0.0, 50.0, (double) s.rateHz) / sampleRate;
    const double motionIncrement = juce::jlimit (-10.0, 10.0, (double) s.motionHz) / sampleRate;
    const float msToSamples = (float) (sampleRate / 1000.0);
    constexpr float pi = juce::MathConstants<float>::pi;

    for (int i = 0; i < numSamples; ++i)
    {
        const float d = depth.getNextValue(), dl = delay.getNextValue(), fb = feedback.getNextValue(), m = mix.getNextValue();
        const float off = offset.getNextValue(), sp = spread.getNextValue(), sc = scrollMix.getNextValue();
        const float gain = wetGain (fb);

        for (int ch = 0; ch < numChannels; ++ch)
        {
            auto* data = buffer.getWritePointer (ch);
            const float x = data[i];
            auto& line = lines[(size_t) ch];

            const float p = (float) phase + (ch == 1 ? off + (float) motionPhase : 0.0f);
            const float base = dl * (1.0f + (ch == 1 ? 0.5f : -0.5f) * sp);   // Spread: L kürzer, R länger

            // vor dem Schreiben gelesen: 'samples' Samples zurück
            auto tap = [&] (float ms) { return line.read (juce::jmax (2.0f, ms * msToSamples) - 1.0f); };

            float delayed = 0.0f, fedBack = 0.0f;
            if (sc < 1.0f)
            {
                const float plain = (1.0f - sc) * tap (delayAt (base, d, p));
                delayed += plain;
                fedBack += plain;
            }
            if (sc > 0.0f)
            {
                // Durchlauf: zwei Abgriffe mit Sägezahn, um eine halbe Periode versetzt, Gewichte sin / cos
                // (gleiche Leistung, die Abgriffe sind für breitbandiges Material kaum korreliert).
                // Die Verzögerung wird stetig kürzer -> die Kerben wandern immer nach oben.
                const float r0 = p - std::floor (p), r1 = r0 + 0.5f - std::floor (r0 + 0.5f);
                const float w0 = std::sin (pi * r0), w1 = std::sin (pi * r1);
                const float swept = w0 * tap (base * (1.0f + 0.9f * d * (1.0f - 2.0f * r0)))
                                  + w1 * tap (base * (1.0f + 0.9f * d * (1.0f - 2.0f * r1)));
                delayed += sc * swept;

                // Für korrelierte Signale (Sinus, tiefe Töne) addieren sich die Gewichte bis 1,41: die Schleife
                // hätte dann bis |Feedback| * 1,41 Verstärkung und schaukelt sich ab etwa 71 % auf. Daher die
                // Rückkopplung des Durchlaufs auf höchstens 0,97 Schleifenverstärkung begrenzen; bis etwa
                // 68 % Feedback greift das nie, der Klang bleibt dort unverändert.
                const float loop = std::abs (fb) * (w0 + w1);
                fedBack += sc * swept * (loop > maxScrollLoopGain ? maxScrollLoopGain / loop : 1.0f);
            }
            line.push (safeFeedback (x + fb * fedBack));

            data[i] = x + m * (gain * delayed - x);
        }

        phase += increment;
        if (phase >= 1.0)
            phase -= 1.0;
        motionPhase += motionIncrement;
        motionPhase -= std::floor (motionPhase);
    }

    phaseOut = (float) phase;
}
