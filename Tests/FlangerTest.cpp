// Messprogramm für FH Flanger - läuft im Release-CI, Release nur wenn alles grün ist.
#include "FlangerDsp.h"
#include "PbTest.h"

using namespace pbtest;
using juce::String;

namespace
{
    constexpr double sr = 48000.0;

    void run (FlangerDsp& dsp, Buffer& b, const FlangerDsp::Settings& s, int start = 0, int length = -1)
    {
        length = length < 0 ? b.getNumSamples() - start : length;
        for (int pos = start; pos < start + length; pos += 512)
        {
            const int n = juce::jmin (512, start + length - pos);
            Buffer view (b.getArrayOfWritePointers(), b.getNumChannels(), pos, n);
            dsp.process (view, s);
        }
    }

    std::unique_ptr<FlangerDsp> make (const FlangerDsp::Settings& s, int channels = 2)
    {
        auto dsp = std::make_unique<FlangerDsp>();
        dsp->prepare (sr, 512, channels);
        auto warm = silence (0.3, sr, channels);
        run (*dsp, warm, s);
        dsp->reset();
        return dsp;
    }

    /** Pegel einer Frequenz durch den Flanger (eingeschwungen), in dB relativ zum Eingang. */
    float responseDb (const FlangerDsp::Settings& s, double hz)
    {
        auto dsp = make (s);
        auto x = sine (hz, 1.0, sr, 0.25f);
        run (*dsp, x, s);
        return toDb (magnitudeAt (x, hz, sr, 0, 24000, 24000) / 0.25f);
    }
}

int main()
{
    Report r ("FH Flanger");

    // Mix 0: unverändert, ohne Latenz
    {
        FlangerDsp::Settings s;
        s.mix = 0.0f;
        auto dsp = make (s);
        auto x = impulse (4096, 100);
        run (*dsp, x, s);
        r.check (indexOfPeak (x) == 100 && near (x.getSample (0, 100), 1.0f, 1.0e-6f) && peak (x, 101) < 1.0e-6f,
                 "Mix 0: Signal unverändert, Latenz 0 Samples");
    }

    // Depth 0, ohne Rückkopplung, Mix 100: reine Verzögerung um genau 2 ms
    {
        FlangerDsp::Settings s;
        s.mix = 1.0f; s.depth = 0.0f; s.feedback = 0.0f; s.delayMs = 2.0f;
        auto dsp = make (s);
        auto x = impulse (4096, 100);
        run (*dsp, x, s);
        r.check (indexOfPeak (x) == 196 && near (x.getSample (0, 196), 1.0f, 1.0e-4f),
                 "Delay 2 ms: Impuls bei Sample " + String (indexOfPeak (x)) + " (soll 196)");
    }

    // Kammfilter: Delay 1 ms, Mix 50 % -> Kerbe bei 500 Hz, Spitze bei 1 kHz
    {
        FlangerDsp::Settings s;
        s.mix = 0.5f; s.depth = 0.0f; s.feedback = 0.0f; s.delayMs = 1.0f;
        const float notch = responseDb (s, 500.0), top = responseDb (s, 1000.0);
        r.check (notch < -30.0f, "Delay 1 ms: Kerbe bei 500 Hz " + fmt (notch, 1) + " dB (soll < -30)");
        r.check (near (top, 0.0f, 0.1f), "Delay 1 ms: Spitze bei 1 kHz " + fmt (top) + " dB (soll 0)");
    }

    // Rückkopplung +90 % / -90 %: Spitzen und Täler wie berechnet
    for (float fb : { 0.9f, -0.9f })
    {
        FlangerDsp::Settings s;
        s.mix = 1.0f; s.depth = 0.0f; s.feedback = fb; s.delayMs = 1.0f;
        for (double hz : { 500.0, 1000.0 })
        {
            const float measured = responseDb (s, hz);
            const float expected = toDb (FlangerDsp::magnitude (hz, sr, 1.0f, fb, 1.0f));
            r.check (near (measured, expected, 0.3f), "Feedback " + String (juce::roundToInt (fb * 100)) + " %, " + String ((int) hz)
                     + " Hz: " + fmt (measured, 1) + " dB (berechnet " + fmt (expected, 1) + ")");
        }
    }

    // Pegel: Rauschen bleibt bei starker Rückkopplung und voller Modulation etwa gleich laut
    // (moduliert verliert jeder Durchlauf durch die Interpolation etwas Höhen, daher dort etwas mehr Spielraum)
    for (float depth : { 0.0f, 1.0f })
    {
        FlangerDsp::Settings s;
        s.mix = 1.0f; s.depth = depth; s.feedback = 0.9f; s.rateHz = 0.5f;
        auto dsp = make (s);
        auto x = noise (3.0, sr, 0.3f);
        const float inDb = rmsDb (x, 48000, 96000);
        run (*dsp, x, s);
        const float outDb = rmsDb (x, 48000, 96000);
        const float tolerance = depth == 0.0f ? 1.0f : 3.0f;
        r.check (near (outDb, inDb, tolerance), "Feedback 90 %, Depth " + String (juce::roundToInt (depth * 100)) + " %, Rauschen: Pegel "
                 + fmt (outDb - inDb) + " dB zum Original (soll +-" + String ((int) tolerance) + ")");
    }

    // Stereo: LFO rechts versetzt -> Kanäle verschieden
    {
        FlangerDsp::Settings s;
        s.mix = 0.5f; s.depth = 1.0f;
        auto dsp = make (s);
        auto x = noise (1.0, sr, 0.5f, 1, 4);
        Buffer st (2, x.getNumSamples());
        st.copyFrom (0, 0, x, 0, 0, x.getNumSamples());
        st.copyFrom (1, 0, x, 0, 0, x.getNumSamples());
        run (*dsp, st, s);
        float diff = 0.0f;
        for (int i = 24000; i < 48000; ++i)
            diff = juce::jmax (diff, std::abs (st.getSample (0, i) - st.getSample (1, i)));
        r.check (diff > 0.05f, "Stereo: LFO rechts 90° versetzt (Abstand " + fmt (diff, 3) + ")");
    }

    // Delay und Feedback weit drehen ohne Knackser
    {
        FlangerDsp::Settings a, b;
        a.delayMs = 0.5f; a.feedback = 0.0f; a.depth = 0.2f; a.mix = 0.5f;
        b.delayMs = 12.0f; b.feedback = 0.9f; b.depth = 1.0f; b.mix = 1.0f;
        auto dsp = make (a);
        auto x = sine (200.0, 2.0, sr, 0.25f);
        run (*dsp, x, a, 0, 48000);
        run (*dsp, x, b, 48000, 48000);
        const float step = maxStep (Buffer (x.getArrayOfWritePointers(), 2, 2400, 93600));
        r.check (step < 0.06f, "Delay 0,5->12 ms, Feedback 0->90 %: ohne Sprung (größter Schritt " + fmt (step, 4) + ")");
    }

    // Mono, Extremwerte, Stille
    {
        FlangerDsp::Settings s;
        s.mix = 1.0f; s.depth = 1.0f; s.rateHz = 10.0f; s.delayMs = 0.2f; s.feedback = -0.95f;
        auto dsp = make (s, 1);
        auto mono = noise (1.0, sr, 1.0f, 1);
        run (*dsp, mono, s);
        r.check (allFinite (mono) && peak (mono) < 8.0f, "Mono, Extremwerte, lautes Rauschen: gültig und begrenzt (Spitze " + fmt (peak (mono)) + ")");

        auto dsp2 = make (s);
        auto quiet = silence (0.5, sr);
        run (*dsp2, quiet, s);
        r.check (peak (quiet) < 1.0e-6f, "Stille bleibt still");
    }

    // Pegel mit Standardwerten wie FH Inspect (1 kHz, -18 dBFS): nicht lauter als das Original, L/R gleich
    {
        FlangerDsp::Settings s;
        auto dsp = make (s);
        auto x = sine (1000.0, 3.0, sr, juce::Decibels::decibelsToGain (-18.0f));
        run (*dsp, x, s);
        const float gL = rmsDb (x, 96000, 48000, 0) + 21.0103f, gR = rmsDb (x, 96000, 48000, 1) + 21.0103f;
        r.check (gL < 1.0f && gR < 1.0f, "Standardwerte: Pegel L " + fmt (gL, 1) + " / R " + fmt (gR, 1) + " dB (Referenz -1,6 dB)");
    }

    // Offset 0 und Spread 0: links und rechts identisch; Spread 100 %: verschieden
    auto lrDiff = [] (FlangerDsp::Settings s, double seconds = 1.0)
    {
        auto dsp = make (s);
        auto x = noise (seconds, sr, 0.25f, 1);
        Buffer st (2, x.getNumSamples());
        st.copyFrom (0, 0, x, 0, 0, x.getNumSamples());
        st.copyFrom (1, 0, x, 0, 0, x.getNumSamples());
        run (*dsp, st, s);
        float m = 0.0f;
        for (int i = 0; i < st.getNumSamples(); ++i)
            m = juce::jmax (m, std::abs (st.getSample (0, i) - st.getSample (1, i)));
        return m;
    };
    {
        FlangerDsp::Settings s;
        s.offsetDeg = 0.0f;
        r.check (lrDiff (s) < 1.0e-6f, "Offset 0°: links und rechts gleich");
        s.offsetDeg = 360.0f;
        r.check (lrDiff (s) < 1.0e-4f, "Offset 360°: wieder gleich");
        s.offsetDeg = 0.0f;
        s.spread = 1.0f;
        r.check (lrDiff (s) > 0.05f, "Spread 100 %: links und rechts verschieden (Abstand " + fmt (lrDiff (s), 3) + ")");
    }

    // Motion: der Versatz dreht weiter -> bei Offset 0 sind L und R nach einer Weile verschieden
    {
        FlangerDsp::Settings s;
        s.offsetDeg = 0.0f;
        s.motionHz = 1.0f;
        r.check (lrDiff (s) > 0.05f, "Motion 1 Hz: Versatz läuft, L und R werden verschieden");
    }

    // Spread: Kerbe links bei halber, rechts bei 1,5-facher Verzögerung (Depth 0, ohne Feedback, Mix 50 %)
    {
        FlangerDsp::Settings s;
        s.depth = 0.0f;
        s.feedback = 0.0f;
        s.delayMs = 2.0f;
        s.spread = 1.0f;
        // erste Kerbe bei 1/(2·Verzögerung): links 1 ms -> 500 Hz, rechts 3 ms -> 166,7 Hz
        auto dsp = make (s);
        auto a = sine (500.0, 1.0, sr, 0.25f);
        run (*dsp, a, s);
        const float leftNotch = toDb (magnitudeAt (a, 500.0, sr, 0, 24000, 24000) / 0.25f);
        auto dsp2 = make (s);
        auto b = sine (1000.0 / 6.0, 1.0, sr, 0.25f);
        run (*dsp2, b, s);
        const float rightNotch = toDb (magnitudeAt (b, 1000.0 / 6.0, sr, 1, 24000, 24000) / 0.25f);
        r.check (leftNotch < -30.0f && rightNotch < -30.0f,
                 "Spread 100 %: Kerbe links bei 500 Hz (" + fmt (leftNotch, 1) + " dB), rechts bei 167 Hz (" + fmt (rightNotch, 1) + " dB)");
    }

    // Scroll: Verzögerung läuft stetig kürzer -> Ton wird gleichmäßig höher (Doppler), Pegel bleibt
    {
        FlangerDsp::Settings s;
        s.scroll = true;
        s.rateHz = 1.0f;
        s.depth = 1.0f;
        s.delayMs = 5.0f;
        s.feedback = 0.0f;
        s.mix = 1.0f;
        // Verzögerung 9,5 ms -> 0,5 ms je Sekunde: 1 kHz kommt als 1009 Hz heraus
        auto dsp = make (s);
        auto x = sine (1000.0, 3.0, sr, 0.25f);
        run (*dsp, x, s);
        // Energie im Band um 1009 Hz gegen das Band um 1000 Hz (Überblendungen erzeugen Seitenbänder im 1-Hz-Raster)
        auto band = [&] (double from, double to)
        {
            double e = 0.0;
            for (double hz = from; hz <= to; hz += 0.5)
                e += std::pow ((double) magnitudeAt (x, hz, sr, 0, 48000, 96000), 2.0);
            return (float) e;
        };
        const float shifted = band (1005.5, 1012.5), original = band (996.5, 1003.5);
        r.check (shifted > 10.0f * original, "Scroll: 1 kHz läuft nach oben (Band um 1009 Hz " + fmt (10.0f * std::log10 (shifted / original), 1)
                                                + " dB über dem Band um 1000 Hz)");

        // Pegel mit Rauschen: Abgriffe kaum korreliert, Überblendung mit gleicher Leistung
        auto dspN = make (s);
        auto n = noise (3.0, sr, 0.25f);
        const auto in = n;
        run (*dspN, n, s);
        const float level = rmsDb (n, 48000, 96000) - rmsDb (in, 48000, 96000);
        r.check (std::abs (level) < 1.0f, "Scroll: Pegel bei Rauschen " + fmt (level, 2) + " dB");

        // Umschalten beim Spielen ohne Sprung
        FlangerDsp::Settings a;
        auto dsp2 = make (a);
        auto y = sine (200.0, 2.0, sr, 0.25f);
        run (*dsp2, y, a, 0, 48000);
        a.scroll = true;
        run (*dsp2, y, a, 48000, 48000);
        const float step = maxStep (Buffer (y.getArrayOfWritePointers(), 2, 2400, 93600));
        r.check (step < 0.06f, "Scroll an beim Spielen: ohne Sprung (größter Schritt " + fmt (step, 4) + ")");
    }

    // Scroll mit extremem Feedback: früher schaukelte sich die Schleife ab etwa 71 % auf (NaN).
    // Feedback +-100 % wird auf +-95 % begrenzt; Rauschen und Sinus, mehrere Raten, je 4 s.
    for (float fb : { 1.0f, -1.0f })
        for (float rate : { 0.02f, 0.3f, 4.0f, 10.0f })
            for (int signal = 0; signal < 2; ++signal)
            {
                FlangerDsp::Settings s;
                s.scroll = true; s.feedback = fb; s.rateHz = rate; s.depth = 1.0f; s.delayMs = 1.0f;
                s.mix = 1.0f; s.motionHz = -10.0f;
                auto dsp = make (s);
                auto x = signal == 0 ? noise (4.0, sr, 0.5f) : sine (1000.0, 4.0, sr, 0.5f);
                run (*dsp, x, s);
                r.check (allFinite (x) && peak (x) < 8.0f,
                         "Scroll, Feedback " + String (juce::roundToInt (fb * 100)) + " %, Rate " + fmt (rate, 2) + " Hz, "
                             + (signal == 0 ? "Rauschen" : "Sinus 1 kHz") + ": gültig und begrenzt (Spitze " + fmt (peak (x)) + ")");
            }

    return r.finish();
}
