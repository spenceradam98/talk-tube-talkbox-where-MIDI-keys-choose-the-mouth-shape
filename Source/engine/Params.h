// The parameter table: the single source of truth for the engine, the plugin's
// AudioProcessorValueTreeState, the presets and the editor.
#pragma once

namespace tt
{
enum class Kind { Float, Choice, Bool };

struct ParamDef
{
    const char* id;
    const char* name;
    Kind kind;
    float min, max, def;
    float centre;          // value shown at 12 o'clock for skewed ranges (0 = linear)
    const char* unit;
    const char* choices;   // '|' separated, for Choice
};

// X(enumName, id, display name, kind, min, max, default, centre, unit, choices)
#define TT_PARAMS(X) \
    X (Source,     "source",      "Shape Source",     Choice, 0, 2, 0, 0, "", "MIDI Keys|Vowel Lane|Mod Wheel") \
    X (ShapeMap,   "shape_map",   "Shape Map",        Choice, 0, 2, 0, 0, "", "White Vowels|Chromatic|Vowels Only") \
    X (LaneLength, "lane_length", "Lane Length",      Choice, 0, 2, 0, 0, "", "1 Bar|2 Bars|4 Bars") \
    X (Glide,      "glide",       "Glide",            Float,  5, 600, 60, 80, "ms", "") \
    X (MouthSize,  "mouth_size",  "Mouth Size",       Float,  0.7f, 1.4f, 1.0f, 1.0f, "x", "") \
    X (Tube,       "tube",        "Tube Resonance",   Float,  0, 1, 0.35f, 0, "", "") \
    X (LipClose,   "lip_close",   "Lip Close",        Float,  0, 1, 0.5f, 0, "", "") \
    X (Breath,     "breath",      "Breath Noise",     Float,  0, 1, 0.08f, 0, "", "") \
    X (Drive,      "drive",       "Drive",            Float,  0, 1, 0.2f, 0, "", "") \
    X (Mix,        "mix",         "Mix",              Float,  0, 1, 1.0f, 0, "", "") \
    X (OutGain,    "out_gain",    "Output",           Float, -24, 12, 0, 0, "dB", "") \
    X (CloseOnRel, "close_rel",   "Close on Release", Bool,   0, 1, 0, 0, "", "") \
    X (Bypass,     "bypass",      "Bypass",           Bool,   0, 1, 0, 0, "", "")

enum P : int
{
#define TT_ENUM(e, ...) e,
    TT_PARAMS (TT_ENUM)
#undef TT_ENUM
    NumParams
};

inline const ParamDef* paramDefs()
{
#define TT_DEF(e, id, name, kind, mn, mx, df, ct, unit, ch) ParamDef { id, name, Kind::kind, (float) (mn), (float) (mx), (float) (df), (float) (ct), unit, ch },
    static const ParamDef defs[NumParams] = { TT_PARAMS (TT_DEF) };
#undef TT_DEF
    return defs;
}

// Index for an id string, or -1.
int paramIndex (const char* id);

// Beats (quarter notes) covered by the 16-step vowel lane for each Lane Length choice.
inline double laneBeats (int index)
{
    static const double beats[] = { 4.0, 8.0, 16.0 };
    return (index >= 0 && index < 3) ? beats[index] : 4.0;
}
} // namespace tt
