// Factory presets. Each lists only what differs from the parameter defaults, plus an optional lane.
//
// Choice indices, for reference:
//   source:      0 MIDI Keys, 1 Vowel Lane, 2 Mod Wheel
//   shape_map:   0 White Vowels, 1 Chromatic, 2 Vowels Only
//   lane_length: 0 1 Bar, 1 2 Bars, 2 4 Bars
// Lane shape numbers: 0 AH 1 AE 2 EH 3 EE 4 IH 5 OH 6 OO 7 UH 8 ER 9 W 10 M 11 N, '-' ties.
#include "Engine.h"

namespace tt
{
namespace
{
const char* kBasics = "Basics";
const char* kFunk = "Electrofunk";
const char* kGarage = "Garage";
const char* kLane = "Lane Grooves";
const char* kWheel = "Mod Wheel";
} // namespace

const std::vector<Preset>& factoryPresets()
{
    static const std::vector<Preset> list {
        { "Wah-Yeah Lead", kFunk, { { "glide", 70 }, { "tube", 0.4f }, { "lip_close", 0.6f }, { "drive", 0.3f } }, "" },
        { "Init", kBasics, {}, "" },
        { "Clean Mouth", kBasics, { { "tube", 0.1f }, { "drive", 0 }, { "breath", 0 }, { "lip_close", 0.3f } }, "" },
        { "Half Wet", kBasics, { { "mix", 0.5f } }, "" },

        { "Robot Soul", kFunk, { { "glide", 25 }, { "mouth_size", 0.9f }, { "tube", 0.55f }, { "drive", 0.45f }, { "lip_close", 0.7f } }, "" },
        { "Slow Mouth Bass", kFunk, { { "glide", 160 }, { "mouth_size", 0.82f }, { "tube", 0.3f }, { "breath", 0.04f }, { "out_gain", 2 } }, "" },
        { "Bright Chatter", kFunk, { { "glide", 15 }, { "mouth_size", 1.15f }, { "lip_close", 0.8f }, { "drive", 0.25f } }, "" },
        { "Chrome Talk", kFunk, { { "glide", 35 }, { "tube", 0.65f }, { "drive", 0.6f }, { "out_gain", -3 } }, "" },
        { "Machine Choir", kFunk, { { "glide", 110 }, { "mouth_size", 1.2f }, { "tube", 0.7f }, { "shape_map", 2 } }, "" },
        { "Shut on Release", kFunk, { { "glide", 50 }, { "close_rel", 1 }, { "lip_close", 0.75f } }, "" },

        { "Soft Vowel Pad", kGarage, { { "glide", 240 }, { "breath", 0.15f }, { "mix", 0.8f }, { "tube", 0.2f }, { "drive", 0.05f } }, "" },
        { "Late Night Ooh", kGarage, { { "glide", 120 }, { "mouth_size", 0.92f }, { "shape_map", 2 }, { "breath", 0.12f } }, "" },
        { "Small Singer", kGarage, { { "glide", 45 }, { "mouth_size", 1.3f }, { "tube", 0.25f }, { "breath", 0.1f } }, "" },

        { "Wow Wow 1 Bar", kLane, { { "source", 1 }, { "glide", 90 } }, "6 - 0 - 6 - 0 - 6 - 0 - 6 - 0 -" },
        { "Yeah Yeah", kLane, { { "source", 1 }, { "glide", 55 }, { "drive", 0.3f } }, "3 - 1 - - - 3 - 1 - - - 3 1 - -" },
        { "Ma Ma Ma", kLane, { { "source", 1 }, { "glide", 30 }, { "lip_close", 0.9f } }, "10 0 - - 10 0 - - 10 0 - - 10 0 - -" },
        { "Talking Bass Line", kLane, { { "source", 1 }, { "lane_length", 1 }, { "glide", 40 }, { "mouth_size", 0.85f }, { "tube", 0.45f } },
          "9 0 - 7 - 10 5 - 9 0 - 3 - 11 0 -" },
        { "Slow Open 4 Bars", kLane, { { "source", 1 }, { "lane_length", 2 }, { "glide", 600 } }, "6 - - - - - - - 0 - - - - - - -" },

        { "Morph Sweep", kWheel, { { "source", 2 }, { "glide", 20 } }, "" },
        { "Breathy Morph", kWheel, { { "source", 2 }, { "glide", 30 }, { "breath", 0.4f }, { "tube", 0.5f } }, "" },
    };
    return list;
}

const std::vector<std::string>& presetBanks()
{
    static const std::vector<std::string> banks { kBasics, kFunk, kGarage, kLane, kWheel };
    return banks;
}

std::array<float, NumParams> presetValues (const Preset& p)
{
    std::array<float, NumParams> v {};
    const auto* d = paramDefs();
    for (int i = 0; i < NumParams; ++i) v[(size_t) i] = d[i].def;
    for (const auto& kv : p.values)
    {
        const int idx = paramIndex (kv.first.c_str());
        if (idx >= 0) v[(size_t) idx] = kv.second;
    }
    return v;
}

Lane presetLane (const Preset& p)
{
    Lane l;
    if (! p.lane.empty()) Lane::fromString (p.lane, l);
    return l;
}
} // namespace tt
