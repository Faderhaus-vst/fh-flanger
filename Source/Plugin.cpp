#include "PbPlugin.h"
#include "FlangerDsp.h"

using namespace juce;

/** FH Flanger: Rate, Depth, Delay, Feedback, Mix - ohne Latenz. */
class FlangerProcessor : public pb::Processor
{
public:
    FlangerProcessor() : pb::Processor (createLayout()) {}

    static pb::Layout createLayout()
    {
        pb::Layout layout;
        layout.add (pb::floatParam ("rate", "param.rate", 0.02f, 10.0f, 0.3f, "Hz", 0.5f, 2));
        layout.add (pb::percentParam ("depth", "param.depth", 0.7f));
        layout.add (pb::msParam ("delay", "param.delay", 0.2f, 15.0f, 2.0f));
        layout.add (pb::floatParam ("feedback", "param.feedback", -95.0f, 95.0f, 50.0f, "%", 0.0f, 0));
        layout.add (pb::percentParam ("mix", "param.mix", 0.5f));
        // ab 1.1.0 hinten angehängt; Standardwerte = Verhalten von 1.0.0 (rechts 90° versetzt)
        layout.add (pb::floatParam ("offset", "param.offset", -360.0f, 360.0f, 90.0f, String::fromUTF8 ("°"), 0.0f, 0));
        layout.add (pb::floatParam ("motion", "param.motion", -10.0f, 10.0f, 0.0f, "Hz", 0.0f, 2));
        layout.add (pb::percentParam ("spread", "param.spread", 0.0f));
        layout.add (pb::boolParam ("scroll", "param.scroll", false));
        return layout;
    }

    StringArray getEditorParameters() const override { return { "rate", "depth", "delay", "feedback", "offset", "motion", "spread", "scroll", "mix" }; }
    Point<int> getEditorSize() const override { return { 940, 340 }; }
    std::unique_ptr<Component> createDisplay() override;
    Colour getPluginColour() const override { return Colour (0xFF4C8DFF); }
    // Werks-Presets: je Kategorie von sanft bis extrem. Nur Abweichungen vom Standard
    // (Rate 0,3 Hz, Depth 70 %, Delay 2 ms, Feedback 50 %, Offset 90°, Motion 0, Spread 0, Scroll aus, Mix 50 %).
    std::vector<pb::Preset> getFactoryPresets() const override
    {
        return {
            { "Sanft", "Leichtes Flangen",      { { "rate", 0.25f }, { "depth", 40 }, { "delay", 2.5f }, { "feedback", 30 }, { "mix", 35 } } },
            { "Sanft", "Langsam und lang",      { { "rate", 0.08f }, { "depth", 90 }, { "delay", 6 }, { "feedback", 60 } } },
            { "Sanft", "Breiter Flanger",       { { "offset", 180 }, { "spread", 100 } } },

            { "Drums", "Hi-Hat-Jet",            { { "rate", 0.15f }, { "depth", 80 }, { "delay", 1 }, { "feedback", 70 } } },

            { "Synth", "Metallisch",            { { "rate", 0.1f }, { "depth", 60 }, { "delay", 0.8f }, { "feedback", -90 } } },
            { "Synth", "Düsenjet",          { { "rate", 0.12f }, { "depth", 100 }, { "delay", 3 }, { "feedback", 90 } } },

            { "Kreativ", "Schnell flattern",    { { "rate", 4 }, { "depth", 40 }, { "delay", 1.5f }, { "feedback", 40 } } },
            { "Kreativ", "Endlos steigend",     { { "depth", 100 }, { "feedback", 80 }, { "motion", 0.5f }, { "scroll", 1 } } },
            { "Kreativ", "Laser",               { { "rate", 0.05f }, { "depth", 30 }, { "delay", 1 }, { "feedback", -95 }, { "motion", -10 }, { "scroll", 1 } } },
        };
    }

    void prepareDsp (double newSampleRate, int maxBlockSize, int numChannels) override
    {
        dsp.prepare (newSampleRate, maxBlockSize, numChannels);
    }

    void resetDsp() override { dsp.reset(); }

    void processDsp (AudioBuffer<float>& buffer) override
    {
        dsp.process (buffer, currentSettings());
    }

    FlangerDsp::Settings currentSettings() const
    {
        FlangerDsp::Settings s;
        s.rateHz = param ("rate");
        s.depth = param ("depth");
        s.delayMs = param ("delay");
        s.feedback = param ("feedback") / 100.0f;
        s.mix = param ("mix");
        s.offsetDeg = param ("offset");
        s.motionHz = param ("motion");
        s.spread = param ("spread");
        s.scroll = param ("scroll") > 0.5f;
        return s;
    }

    FlangerDsp dsp;
};

/** Anzeige: Frequenzgang des Kammfilters in diesem Moment - die Kerben wandern mit dem LFO. */
class FlangerDisplay : public pb::Display, private Timer
{
public:
    explicit FlangerDisplay (FlangerProcessor& p) : processor (p) { startTimerHz (30); }

    void paintBackground (Graphics& g, Rectangle<float> bounds, const ds::AluTheme& t, Colour) override
    {
        const auto area = bounds.reduced (0.0f, 12.0f);
        g.setFont (ds::alu::scaleFont());
        for (double hz : { 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0 })
        {
            const bool major = hz == 100.0 || hz == 1000.0 || hz == 10000.0;
            g.setColour (major ? t.gridStrong : t.grid);
            g.fillRect (Rectangle<float> (xFor (area, hz), area.getY(), 1.0f, area.getHeight()));
            if (major)
            {
                g.setColour (t.scale);
                g.drawText (hz >= 1000.0 ? String ((int) (hz / 1000.0)) + "k" : String ((int) hz),
                            Rectangle<float> (xFor (area, hz) + 4.0f, area.getBottom() - 14.0f, 60.0f, 14.0f), Justification::left);
            }
        }
        for (float db : { 10.0f, -10.0f, -20.0f })
        {
            g.setColour (t.grid);
            g.fillRect (Rectangle<float> (area.getX(), yFor (area, db), area.getWidth(), 1.0f));
            g.setColour (t.scale);
            g.drawText (ds::alu::withRealMinus ((db > 0 ? "+" : "") + String ((int) db)),
                        Rectangle<float> (area.getX() + 8.0f, yFor (area, db) - 14.0f, 32.0f, 13.0f), Justification::centredLeft);
        }
        g.setColour (t.gridStrong);
        g.fillRect (Rectangle<float> (area.getX(), yFor (area, 0.0f), area.getWidth(), 1.0f));
    }

    void paintContent (Graphics& g, Rectangle<float> bounds, const ds::AluTheme&, Colour pc) override
    {
        const auto area = bounds.reduced (0.0f, 12.0f);
        const auto s = processor.currentSettings();
        const double sr = juce::jmax (8000.0, processor.getProcessingSampleRate());

        const float delayMs = FlangerDsp::delayAt (s.delayMs, s.depth, processor.dsp.getPhase());
        Path curve;
        const int points = jmax (360, roundToInt (area.getWidth() * 4.0f));   // dichte Kerben in den Höhen sauber abtasten
        for (int i = 0; i <= points; ++i)
        {
            const double hz = loHz * std::pow (hiHz / loHz, (double) i / points);
            const float db = Decibels::gainToDecibels (FlangerDsp::magnitude (hz, sr, delayMs, s.feedback, s.mix), -100.0f);
            const Point<float> pt (xFor (area, hz), yFor (area, db));
            i == 0 ? curve.startNewSubPath (pt) : curve.lineTo (pt);
        }

        Path fill (curve);
        fill.lineTo (area.getRight(), area.getBottom());
        fill.lineTo (area.getX(), area.getBottom());
        fill.closeSubPath();
        g.setColour (pc.withAlpha (0.16f));
        g.fillPath (fill);
        ds::alu::strokeGlow (g, curve, pc, 2.0f, 2.2f);

        // Statuszeile oben rechts (Schema 7a, Kit): Delay und Feedback (links steht die dB-Skala)
        const int fb = roundToInt (s.feedback * 100.0f);
        drawStatus (g, bounds, String (s.delayMs, 1) + String::fromUTF8 (" ms · ") + (fb > 0 ? "+" : "") + String (fb) + " %");
    }

private:
    static constexpr float minDb = -30.0f, maxDb = 15.0f;
    static constexpr double loHz = 20.0, hiHz = 20000.0;

    static float xFor (Rectangle<float> area, double hz)
    {
        return area.getX() + area.getWidth() * (float) (std::log (hz / loHz) / std::log (hiHz / loHz));
    }

    static float yFor (Rectangle<float> area, float db)
    {
        return area.getY() + area.getHeight() * (maxDb - jlimit (minDb, maxDb, db)) / (maxDb - minDb);
    }

    void timerCallback() override { repaint(); }

    FlangerProcessor& processor;
};

std::unique_ptr<Component> FlangerProcessor::createDisplay() { return std::make_unique<FlangerDisplay> (*this); }

AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new FlangerProcessor(); }
