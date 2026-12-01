// Talk Tube engine: a talkbox without the mouth. The incoming instrument plays into a modelled
// tube (a short resonant delay), then through a "mouth" of four formant resonators and a lip
// stage. MIDI notes, a 16-step vowel lane or the mod wheel choose the mouth shape, and the shape
// glides from one to the next. Plain C++17 with no JUCE, so it can be unit tested.
#pragma once

#include "Dsp.h"
#include "Params.h"
#include "Shapes.h"
#include <array>
#include <atomic>
#include <string>
#include <utility>
#include <vector>

namespace tt
{
class Engine
{
public:
    Engine();

    void prepare (double sampleRate, int maxBlock);
    void reset();

    // Parameter values in their natural units (as in the ParamDef table).
    void setParam (int index, float value) { if (index >= 0 && index < NumParams) values[(size_t) index] = value; }
    float getParam (int index) const { return values[(size_t) index]; }

    // The vowel lane. Safe to call from any thread while audio runs (each step is one atomic).
    void setLane (const Lane&);
    Lane getLane() const;

    // Host transport for the next block. ppq is the position at the block's first sample.
    void setTransport (bool playing, double ppq, double bpm);

    // MIDI for the next block, at sample offsets within it. Call in time order.
    void noteOn (int sampleOffset, int note, float velocity);
    void noteOff (int sampleOffset, int note);
    void allNotesOff (int sampleOffset);
    void modWheel (int sampleOffset, float value01);

    // In-place safe (out may alias in).
    void process (const float* inL, const float* inR, float* outL, float* outR, int numSamples);

    // The mouth the engine is aiming for right now (before Mouth Size and glide). For tests and the UI.
    Mouth targetMouth() const;
    int targetShape() const { return targetIndex; }

    // Live state for the UI (written on the audio thread).
    std::array<std::atomic<float>, kNumFormants> liveFreq {}, liveBw {}, liveGain {};
    std::atomic<float> liveClose { 0 }, inLevel { 0 }, outLevel { 0 };
    std::atomic<int> liveShape { 0 }, liveNote { -1 }, liveStep { -1 };

    // Current (glided) formant frequency, for tests.
    float formantNow (int i) const { return (float) std::exp (logF[(size_t) i]); }
    float closeNow() const { return (float) closeCur; }

private:
    struct Event { int offset; int type; int note; float value; };
    enum { NoteOn, NoteOff, AllOff, Wheel };
    void pushEvent (Event);
    void handle (const Event&);
    void controlTick();
    void updateTarget();

    double fs = 48000, tempo = 120;
    std::array<float, NumParams> values {};
    std::array<std::atomic<int>, kLaneSteps> lane {};

    // transport
    bool hostPlaying = false;
    double hostPpq = 0, freePos = 0, blockPos = 0;
    int sampleInBlock = 0;

    // MIDI
    std::array<Event, 512> events {};
    int numEvents = 0;
    std::array<int, 32> held {};
    int numHeld = 0, lastNote = -1;
    float wheel = 0;

    // mouth state (log frequency so glides sound even)
    int targetIndex = AH;
    Mouth target;
    std::array<double, kNumFormants> logF {}, bwNow {}, gainNow {};
    double closeCur = 0, articulation = 0;
    int ctrlCounter = 0;
    static constexpr int kCtrl = 16;

    // DSP
    std::array<Svf, kNumFormants> res;
    std::vector<float> tubeBuf;
    int tubeWrite = 0;
    double tubeDelay = 80, tubeFb = 0;
    OnePole tubeLp, lipLp, envF;
    double env = 0, envAtt = 0, envRel = 0;
    Noise noise;
    Smoothed mix, outGain, bypass, drive, breath, lipGain;
    float meterIn = 0, meterOut = 0;
};

// ---------------------------------------------------------------- presets
struct Preset
{
    std::string name;
    std::string bank;
    std::vector<std::pair<std::string, float>> values;   // overrides on top of the parameter defaults
    std::string lane;                                    // Lane text form, or empty for the default lane
};

const std::vector<Preset>& factoryPresets();
const std::vector<std::string>& presetBanks();

// Full parameter vector for a preset (defaults + overrides).
std::array<float, NumParams> presetValues (const Preset&);
// Lane for a preset (its lane, or the default lane).
Lane presetLane (const Preset&);
} // namespace tt
