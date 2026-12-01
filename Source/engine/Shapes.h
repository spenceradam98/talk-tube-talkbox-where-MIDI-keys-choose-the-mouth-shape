// Mouth shapes, the key-to-shape maps, the mod-wheel morph row and the 16-step vowel lane.
// A mouth is four formant resonators (frequency, bandwidth, level) plus a lip "close" amount:
// 0 is an open mouth, 1 is lips shut (a hum).
#pragma once

#include <array>
#include <string>
#include <vector>

namespace tt
{
constexpr int kNumFormants = 4;
constexpr int kNumShapes = 12;
constexpr int kLaneSteps = 16;
constexpr int kTie = -1;   // vowel lane step that holds the previous shape

struct Mouth
{
    std::array<float, kNumFormants> freq {}, bw {}, gain {};   // Hz, Hz, linear
    float close = 0;
};

struct ShapeDef
{
    const char* label;      // short label for keys and lane steps ("AH")
    const char* name;       // menu text ("AH  (father)")
    float freq[kNumFormants];
    float bw[kNumFormants];
    float gainDb[kNumFormants];
    float close;            // how far the lips close for this shape (scaled by Lip Close)
    bool consonant;
};

enum Shape : int { AH, AE, EH, EE, IH, OH, OO, UH, ER, W, M, N };

const ShapeDef& shapeDef (int index);          // index is clamped to 0..kNumShapes-1
Mouth mouthFor (int shape);                     // the open shape (close = the shape's own close)
Mouth blend (const Mouth& a, const Mouth& b, float t);   // log-frequency interpolation

// Which shape a MIDI note plays under each Shape Map choice.
int shapeForNote (int note, int map);

// Mod Wheel source: 0..1 sweeps along this row (the "oo-oh-ah-eh-ee" of a talkbox "wow-yeah").
const std::array<int, 5>& morphRow();
Mouth morphMouth (float wheel);

// Magnitude (linear) of a mouth's resonator bank at hz, ignoring the lips. For drawing.
float mouthResponse (const Mouth&, float hz);

// ---------------------------------------------------------------- vowel lane
struct Lane
{
    std::array<int, kLaneSteps> steps {};   // shape index, or kTie

    Lane() { steps.fill (kTie); steps[0] = AH; }
    // The shape that sounds at a step (ties resolved backwards, wrapping around).
    int resolved (int step) const;
    std::string toString() const;                         // "0 - 6 - ..." ('-' is a tie)
    static bool fromString (const std::string&, Lane&);   // false (and no change) if malformed
};

struct LanePattern
{
    const char* name;
    const char* steps;   // in Lane text form
};
const std::vector<LanePattern>& lanePatterns();
} // namespace tt
