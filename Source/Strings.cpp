// FH Flanger: Wörterbuch Englisch/Deutsch (Schlüssel, Englisch, Deutsch). Anleitung: FH Kit\I18N.md.
// Preset-Namen: Schlüssel = bisheriger deutscher Name (steht so in gespeicherten Projekten), nie ändern.
#include "PbI18n.h"

const pb::i18n::Table& pb::i18n::pluginStrings()
{
    static const Table table {
        // Parameter
        { "param.rate",      "Rate",      "Rate" },
        { "param.depth",     "Depth",     "Depth" },
        { "param.delay",     "Delay",     "Delay" },
        { "param.feedback",  "Feedback",  "Feedback" },
        { "param.mix",       "Mix",       "Mix" },
        { "param.offset",    "Offset",    "Offset" },
        { "param.motion",    "Motion",    "Motion" },
        { "param.spread",    "Spread",    "Spread" },
        { "param.scroll",    "Scroll",    "Scroll" },

        // Preset-Kategorie (nicht im Kit)
        { "Sanft",           "Gentle",    "Sanft" },

        // Werks-Presets (Kategorie Kreativ steht im Kit)
        { "Leichtes Flangen",  "Light Flange",       "Leichtes Flangen" },
        { "Langsam und lang",  "Slow and Long",      "Langsam und lang" },
        { "Breiter Flanger",   "Wide Flanger",       "Breiter Flanger" },
        { "Metallisch",        "Metallic",           "Metallisch" },
        { "Düsenjet",          "Jet Engine",         "Düsenjet" },
        { "Schnell flattern",  "Fast Flutter",       "Schnell flattern" },
        { "Endlos steigend",   "Endless Rise",       "Endlos steigend" },
    };
    return table;
}
