#include "Engine.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace tt
{
namespace
{
constexpr double kTubeMs = 1.7;        // the tube's round trip: resonances at ~590 Hz multiples
constexpr double kMakeup = 2.4;        // brings a bright saw through "AH" back to about input level
constexpr double kLeak = 0.04;         // a little of the tube's sound that escapes past the mouth
} // namespace

int paramIndex (const char* id)
{
    const auto* d = paramDefs();
    for (int i = 0; i < NumParams; ++i)
        if (std::strcmp (d[i].id, id) == 0) return i;
    return -1;
}

Engine::Engine()
{
    const auto* d = paramDefs();
    for (int i = 0; i < NumParams; ++i) values[(size_t) i] = d[i].def;
    setLane (Lane());
    target = mouthFor (AH);
}

void Engine::setLane (const Lane& l)
{
    for (size_t i = 0; i < (size_t) kLaneSteps; ++i) lane[i].store (l.steps[i], std::memory_order_relaxed);
}

Lane Engine::getLane() const
{
    Lane l;
    for (size_t i = 0; i < (size_t) kLaneSteps; ++i) l.steps[i] = lane[i].load (std::memory_order_relaxed);
    return l;
}

void Engine::prepare (double sampleRate, int)
{
    fs = sampleRate > 0 ? sampleRate : 48000.0;
    tubeBuf.assign ((size_t) (fs * 0.01) + 8, 0.0f);
    tubeDelay = kTubeMs * 0.001 * fs;
    tubeLp.setCutoff (5200.0, fs);
    envAtt = 1.0 - std::exp (-1.0 / (0.004 * fs));
    envRel = 1.0 - std::exp (-1.0 / (0.090 * fs));
    for (auto* s : { &mix, &outGain, &bypass, &drive, &breath }) s->prepare (fs, 0.02);
    lipGain.prepare (fs, (double) kCtrl / fs);
    reset();
}

void Engine::reset()
{
    std::fill (tubeBuf.begin(), tubeBuf.end(), 0.0f);
    tubeWrite = 0;
    for (auto& r : res) r.reset();
    tubeLp.reset();
    lipLp.reset();
    env = 0;
    noise.seed (0x51ed2701u);
    numHeld = 0;
    lastNote = -1;
    numEvents = 0;
    articulation = 0;
    freePos = 0;
    ctrlCounter = 0;

    updateTarget();
    const double size = values[MouthSize];
    for (size_t i = 0; i < (size_t) kNumFormants; ++i)
    {
        logF[i] = std::log (target.freq[i] * size);
        bwNow[i] = target.bw[i] * size;
        gainNow[i] = target.gain[i];
    }
    closeCur = target.close * values[LipClose];
    mix.reset (values[Mix]);
    outGain.reset (dbToGain (values[OutGain]));
    bypass.reset (values[Bypass] > 0.5f ? 1.0 : 0.0);
    drive.reset (values[Drive]);
    breath.reset (values[Breath]);
    lipGain.reset (1.0 - 0.9 * closeCur);
    controlTick();
}

void Engine::setTransport (bool playing, double ppq, double bpm)
{
    hostPlaying = playing;
    hostPpq = ppq;
    if (bpm > 1.0 && std::isfinite (bpm)) tempo = bpm;
}

void Engine::pushEvent (Event e)
{
    if (numEvents < (int) events.size()) events[(size_t) numEvents++] = e;
}

void Engine::noteOn (int off, int note, float vel) { pushEvent ({ off, vel > 0 ? NoteOn : NoteOff, note, vel }); }
void Engine::noteOff (int off, int note) { pushEvent ({ off, NoteOff, note, 0 }); }
void Engine::allNotesOff (int off) { pushEvent ({ off, AllOff, 0, 0 }); }
void Engine::modWheel (int off, float v) { pushEvent ({ off, Wheel, 0, std::clamp (v, 0.0f, 1.0f) }); }

void Engine::handle (const Event& e)
{
    switch (e.type)
    {
        case NoteOn:
        {
            const bool wasEmpty = numHeld == 0;
            int k = 0;
            for (int i = 0; i < numHeld; ++i)
                if (held[(size_t) i] != e.note) held[(size_t) k++] = held[(size_t) i];
            numHeld = k;
            if (numHeld < (int) held.size()) held[(size_t) numHeld++] = e.note;
            lastNote = e.note;
            // a fresh (not legato) note starts from closed lips, the "b/w" attack of a talkbox
            if (wasEmpty && (int) values[Source] == 0) articulation = 0.85 * values[LipClose];
            break;
        }
        case NoteOff:
        {
            int k = 0;
            for (int i = 0; i < numHeld; ++i)
                if (held[(size_t) i] != e.note) held[(size_t) k++] = held[(size_t) i];
            numHeld = k;
            if (numHeld > 0) lastNote = held[(size_t) numHeld - 1];
            break;
        }
        case AllOff: numHeld = 0; break;
        case Wheel:  wheel = e.value; break;
        default: break;
    }
    if (e.type != Wheel || (int) values[Source] == 2)
    {
        updateTarget();
        ctrlCounter = 0;   // react on this sample, not up to 16 samples later
    }
}

Mouth Engine::targetMouth() const { return target; }

void Engine::updateTarget()
{
    const int source = std::clamp ((int) values[Source], 0, 2);
    if (source == 2)
    {
        target = morphMouth (wheel);
        const auto& row = morphRow();
        targetIndex = row[(size_t) std::clamp ((int) std::lround (wheel * (float) (row.size() - 1)), 0, (int) row.size() - 1)];
        return;
    }
    int shape = AH;
    if (source == 1)
    {
        const double beats = laneBeats ((int) values[LaneLength]);
        double pos = std::fmod (blockPos, beats);
        if (pos < 0) pos += beats;
        const int step = std::clamp ((int) (pos / (beats / kLaneSteps)), 0, kLaneSteps - 1);
        liveStep.store (step, std::memory_order_relaxed);
        shape = getLane().resolved (step);
    }
    else if (lastNote >= 0)
        shape = shapeForNote (lastNote, (int) values[ShapeMap]);
    targetIndex = shape;
    target = mouthFor (shape);
}

void Engine::controlTick()
{
    updateTarget();
    const int source = std::clamp ((int) values[Source], 0, 2);
    const double lip = std::clamp ((double) values[LipClose], 0.0, 1.0);
    const double size = std::clamp ((double) values[MouthSize], 0.5, 2.0);

    double closeT = target.close * lip;
    if (source == 0 && numHeld == 0 && lastNote >= 0 && values[CloseOnRel] > 0.5f) closeT = 1.0;
    if (articulation > 0)
    {
        closeCur = std::max (closeCur, articulation);
        articulation = 0;
    }

    const double tau = std::max (0.001, values[Glide] * 0.001 / 3.0);   // glide = time to get ~95% there
    const double a = 1.0 - std::exp (-(double) kCtrl / (tau * fs));
    const double tauC = std::clamp (tau * 0.5, 0.004, 0.06);
    const double ac = 1.0 - std::exp (-(double) kCtrl / (tauC * fs));

    for (size_t i = 0; i < (size_t) kNumFormants; ++i)
    {
        logF[i] += a * (std::log (target.freq[i] * size) - logF[i]);
        bwNow[i] += a * (target.bw[i] * size - bwNow[i]);
        gainNow[i] += a * (target.gain[i] - gainNow[i]);
        const double f = std::exp (logF[i]);
        res[i].set (f, f / std::max (20.0, bwNow[i]), fs);
        liveFreq[i].store ((float) f, std::memory_order_relaxed);
        liveBw[i].store ((float) bwNow[i], std::memory_order_relaxed);
        liveGain[i].store ((float) gainNow[i], std::memory_order_relaxed);
    }
    closeCur += ac * (closeT - closeCur);
    lipLp.setCutoff (16000.0 * std::pow (250.0 / 16000.0, closeCur), fs);
    lipGain.set (1.0 - 0.9 * closeCur);
    liveClose.store ((float) closeCur, std::memory_order_relaxed);
    liveShape.store (targetIndex, std::memory_order_relaxed);
    liveNote.store (source == 0 && numHeld > 0 ? lastNote : -1, std::memory_order_relaxed);
    if (source != 1) liveStep.store (-1, std::memory_order_relaxed);
}

void Engine::process (const float* inL, const float* inR, float* outL, float* outR, int n)
{
    mix.set (std::clamp ((double) values[Mix], 0.0, 1.0));
    outGain.set (dbToGain (values[OutGain]));
    bypass.set (values[Bypass] > 0.5f ? 1.0 : 0.0);
    drive.set (values[Drive]);
    breath.set (values[Breath]);
    tubeFb = 0.85 * std::clamp ((double) values[Tube], 0.0, 1.0);

    blockPos = hostPlaying ? hostPpq : freePos;
    const double beatInc = tempo / 60.0 / fs;
    const int size = (int) tubeBuf.size();
    float pkIn = 0, pkOut = 0;
    int ev = 0;

    for (int i = 0; i < n; ++i)
    {
        while (ev < numEvents && events[(size_t) ev].offset <= i) handle (events[(size_t) ev++]);
        if (ctrlCounter <= 0) { controlTick(); ctrlCounter = kCtrl; }
        --ctrlCounter;

        const double l = inL[i], r = inR[i];
        const double x = 0.5 * (l + r);

        // envelope (gates the breath noise so silence stays silent)
        const double ax = std::fabs (x);
        env += (ax > env ? envAtt : envRel) * (ax - env);

        // drive: the speaker driver pushed hard into the tube
        const double d = drive.next();
        const double g = 1.0 + 24.0 * d * d;
        double y = std::tanh (g * x) / std::sqrt (g);
        y += breath.next() * 0.8 * env * noise.next();

        // tube: a short resonant delay with a soft high cut in its loop
        double rp = tubeWrite - tubeDelay;
        if (rp < 0) rp += size;
        const int i0 = (int) rp;
        const double fr = rp - i0;
        const double delayed = tubeBuf[(size_t) i0] + fr * (tubeBuf[(size_t) ((i0 + 1) % size)] - tubeBuf[(size_t) i0]);
        const double t = y + tubeFb * tubeLp.lp (delayed);
        tubeBuf[(size_t) tubeWrite] = (float) t;
        if (++tubeWrite >= size) tubeWrite = 0;
        const double tube = t * (1.0 - 0.55 * tubeFb);

        // mouth: four formant resonators, then the lips
        double m = kLeak * tube;
        for (size_t f = 0; f < (size_t) kNumFormants; ++f) m += gainNow[f] * res[f].bpNorm (tube);
        const double wet = lipLp.lp (m) * lipGain.next() * kMakeup;

        const double mx = mix.next(), og = outGain.next(), bp = bypass.next();
        const double oL = (l * (1.0 - mx) + wet * mx) * og;
        const double oR = (r * (1.0 - mx) + wet * mx) * og;
        outL[i] = (float) (oL + bp * (l - oL));
        outR[i] = (float) (oR + bp * (r - oR));

        pkIn = std::max (pkIn, (float) std::fabs (x));
        pkOut = std::max (pkOut, std::max (std::fabs (outL[i]), std::fabs (outR[i])));
        blockPos += beatInc;
    }
    while (ev < numEvents) handle (events[(size_t) ev++]);   // events past the end of the block
    numEvents = 0;
    freePos = blockPos;

    const float fall = std::exp (-(float) n / (float) (0.25 * fs));
    meterIn = std::max (pkIn, meterIn * fall);
    meterOut = std::max (pkOut, meterOut * fall);
    inLevel.store (meterIn, std::memory_order_relaxed);
    outLevel.store (meterOut, std::memory_order_relaxed);
}
} // namespace tt
