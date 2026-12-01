#include "Shapes.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <sstream>

namespace tt
{
namespace
{
// Adult formant averages (rounded), with levels tuned by ear so each shape reads clearly through a
// bright synth. The nasals and W close the lips; their level drops come from the close stage.
const ShapeDef kShapes[kNumShapes] = {
    { "AH", "AH  (father)", { 730, 1090, 2440, 3400 }, { 90, 110, 160, 240 }, { 0, -4, -14, -20 }, 0.00f, false },
    { "AE", "AE  (cat)",    { 660, 1720, 2410, 3400 }, { 90, 110, 160, 240 }, { 0, -5, -15, -20 }, 0.00f, false },
    { "EH", "EH  (bed)",    { 530, 1840, 2480, 3500 }, { 80, 110, 160, 240 }, { 0, -6, -14, -20 }, 0.00f, false },
    { "EE", "EE  (see)",    { 270, 2290, 3010, 3600 }, { 60, 110, 170, 240 }, { 0, -4, -6, -14 }, 0.05f, false },
    { "IH", "IH  (bit)",    { 390, 1990, 2550, 3500 }, { 70, 110, 160, 240 }, { 0, -7, -12, -20 }, 0.00f, false },
    { "OH", "OH  (go)",     { 570,  840, 2410, 3300 }, { 80, 100, 160, 240 }, { 0, -2, -20, -26 }, 0.10f, false },
    { "OO", "OO  (food)",   { 300,  870, 2240, 3200 }, { 60, 100, 160, 240 }, { 0, -6, -24, -30 }, 0.20f, false },
    { "UH", "UH  (but)",    { 640, 1190, 2390, 3300 }, { 90, 110, 160, 240 }, { 0, -3, -16, -22 }, 0.00f, false },
    { "ER", "ER  (bird)",   { 490, 1350, 1690, 3300 }, { 80, 110, 140, 240 }, { 0, -6, -8, -20 },  0.05f, false },
    { "W",  "W  (lips round)", { 290, 610, 2150, 3200 }, { 70, 90, 160, 240 }, { 0, -8, -28, -32 }, 0.45f, true },
    { "M",  "M  (lips shut)",  { 250, 1100, 2300, 3300 }, { 100, 120, 180, 240 }, { 0, -18, -26, -30 }, 1.00f, true },
    { "N",  "N  (tongue up)",  { 250, 1650, 2600, 3400 }, { 100, 120, 180, 240 }, { 0, -16, -20, -28 }, 0.80f, true },
};

// White Vowels: white keys C D E F G A B, black keys C# D# F# G# A#
const int kWhiteMap[12] = { AH, W, EH, M, EE, OH, N, OO, IH, AE, UH, ER };
// Vowels Only cycles through the nine vowels, so every key opens the mouth
const int kVowels[9] = { AH, AE, EH, EE, IH, OH, OO, UH, ER };
} // namespace

const ShapeDef& shapeDef (int index) { return kShapes[std::clamp (index, 0, kNumShapes - 1)]; }

Mouth mouthFor (int shape)
{
    const auto& d = shapeDef (shape);
    Mouth m;
    for (int i = 0; i < kNumFormants; ++i)
    {
        m.freq[(size_t) i] = d.freq[i];
        m.bw[(size_t) i] = d.bw[i];
        m.gain[(size_t) i] = (float) std::pow (10.0, d.gainDb[i] / 20.0);
    }
    m.close = d.close;
    return m;
}

Mouth blend (const Mouth& a, const Mouth& b, float t)
{
    t = std::clamp (t, 0.0f, 1.0f);
    Mouth m;
    for (size_t i = 0; i < (size_t) kNumFormants; ++i)
    {
        m.freq[i] = a.freq[i] * std::pow (b.freq[i] / a.freq[i], t);
        m.bw[i] = a.bw[i] + (b.bw[i] - a.bw[i]) * t;
        m.gain[i] = a.gain[i] + (b.gain[i] - a.gain[i]) * t;
    }
    m.close = a.close + (b.close - a.close) * t;
    return m;
}

int shapeForNote (int note, int map)
{
    const int pc = ((note % 12) + 12) % 12;
    switch (map)
    {
        case 1:  return pc;                            // Chromatic: table order
        case 2:  return kVowels[((note % 9) + 9) % 9]; // Vowels Only
        default: return kWhiteMap[pc];                 // White Vowels
    }
}

const std::array<int, 5>& morphRow()
{
    static const std::array<int, 5> row { OO, OH, AH, EH, EE };
    return row;
}

Mouth morphMouth (float wheel)
{
    const auto& row = morphRow();
    const float pos = std::clamp (wheel, 0.0f, 1.0f) * (float) (row.size() - 1);
    const int i = std::min ((int) pos, (int) row.size() - 2);
    return blend (mouthFor (row[(size_t) i]), mouthFor (row[(size_t) i + 1]), pos - (float) i);
}

float mouthResponse (const Mouth& m, float hz)
{
    double sum = 0;
    for (size_t i = 0; i < (size_t) kNumFormants; ++i)
    {
        const double q = m.freq[i] / std::max (1.0f, m.bw[i]);
        const double r = hz / m.freq[i] - m.freq[i] / hz;
        sum += m.gain[i] / std::sqrt (1.0 + q * q * r * r);
    }
    return (float) sum;
}

// ---------------------------------------------------------------- lane
int Lane::resolved (int step) const
{
    step = ((step % kLaneSteps) + kLaneSteps) % kLaneSteps;
    for (int k = 0; k < kLaneSteps; ++k)
    {
        const int s = steps[(size_t) ((step - k + kLaneSteps) % kLaneSteps)];
        if (s != kTie) return std::clamp (s, 0, kNumShapes - 1);
    }
    return AH;
}

std::string Lane::toString() const
{
    std::string out;
    for (int i = 0; i < kLaneSteps; ++i)
    {
        if (i) out += ' ';
        out += steps[(size_t) i] == kTie ? std::string ("-") : std::to_string (steps[(size_t) i]);
    }
    return out;
}

bool Lane::fromString (const std::string& text, Lane& lane)
{
    std::istringstream in (text);
    Lane l;
    std::string tok;
    int n = 0;
    while (in >> tok)
    {
        if (n >= kLaneSteps) return false;
        if (tok == "-") l.steps[(size_t) n++] = kTie;
        else
        {
            char* end = nullptr;
            const long v = std::strtol (tok.c_str(), &end, 10);
            if (end == tok.c_str() || *end != 0 || v < 0 || v >= kNumShapes) return false;
            l.steps[(size_t) n++] = (int) v;
        }
    }
    if (n != kLaneSteps) return false;
    lane = l;
    return true;
}

const std::vector<LanePattern>& lanePatterns()
{
    // shape numbers: 0 AH 1 AE 2 EH 3 EE 4 IH 5 OH 6 OO 7 UH 8 ER 9 W 10 M 11 N
    static const std::vector<LanePattern> list {
        { "Wow Wow",        "6 - 0 - 6 - 0 - 6 - 0 - 6 - 0 -" },
        { "Yeah Yeah",      "3 - 1 - - - 3 - 1 - - - 3 1 - -" },
        { "Ma Ma Ma",       "10 0 - - 10 0 - - 10 0 - - 10 0 - -" },
        { "Oh Ee Oh",       "5 - - - 3 - - - 5 - - - 3 - 0 -" },
        { "Talking Bass",   "9 0 - 7 - 10 5 - 9 0 - 3 - 11 0 -" },
        { "Slow Open",      "6 - - - - - - - 0 - - - - - - -" },
        { "Robot Chatter",  "3 0 3 0 6 0 6 0 2 0 2 0 8 0 8 0" },
        { "Hum and Shout",  "10 - - - - - - - 1 - - - 0 - - -" },
    };
    return list;
}
} // namespace tt
