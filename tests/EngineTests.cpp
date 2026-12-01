// Engine tests: parameter table and presets, shape table and key maps, the lane text form, silence
// in = silence out, vowels audibly different (formant energy), glide timing, mouth size, lip close,
// note articulation, close on release, mod wheel morph, the vowel lane following the host, mix and
// bypass transparency, block-size independence, every preset finite at several sample rates, and CPU.
#include "Engine.h"
#include <chrono>
#include <cstdio>
#include <cstring>
#include <functional>
#include <random>
#include <set>
#include <string>

using namespace tt;

static int failures = 0;
#define CHECK(cond, ...) do { if (! (cond)) { ++failures; std::printf ("FAIL %s:%d: ", __FILE__, __LINE__); std::printf (__VA_ARGS__); std::printf ("\n"); } } while (0)

static void applyAll (Engine& e, const std::array<float, NumParams>& v) { for (int i = 0; i < NumParams; ++i) e.setParam (i, v[(size_t) i]); }
static void defaults (Engine& e) { applyAll (e, presetValues (Preset {})); }

static double rms (const std::vector<float>& x, size_t from = 0, size_t to = 0)
{
    if (to == 0 || to > x.size()) to = x.size();
    double s = 0;
    for (size_t i = from; i < to; ++i) s += (double) x[i] * x[i];
    return std::sqrt (s / (double) std::max<size_t> (1, to - from));
}
static double db (double g) { return 20.0 * std::log10 (std::max (1.0e-12, g)); }

// band-limited-ish saw (sum of harmonics below 0.45 fs)
static std::vector<float> saw (double hz, double fs, int n, double amp = 0.3)
{
    std::vector<float> v ((size_t) n, 0.0f);
    const int harm = (int) (0.45 * fs / hz);
    for (int k = 1; k <= harm; ++k)
        for (int i = 0; i < n; ++i) v[(size_t) i] += (float) (amp * 0.6 / k * std::sin (kTwoPi * hz * k * i / fs));
    return v;
}

// Energy of x in a band (sum of Goertzel powers at the harmonics of f0 inside lo..hi).
static double bandEnergy (const std::vector<float>& x, size_t from, double fs, double f0, double lo, double hi)
{
    double total = 0;
    for (double f = f0; f < hi; f += f0)
    {
        if (f < lo) continue;
        const double w = kTwoPi * f / fs, c = 2.0 * std::cos (w);
        double s1 = 0, s2 = 0;
        for (size_t i = from; i < x.size(); ++i) { const double s = x[i] + c * s1 - s2; s2 = s1; s1 = s; }
        total += s1 * s1 + s2 * s2 - c * s1 * s2;
    }
    return total;
}

struct Midi { int offset; int type; int note; float v; };   // type 0 on, 1 off, 2 wheel

// Runs a mono signal through both channels in blocks; MIDI events are at absolute sample positions.
static std::vector<float> run (Engine& e, const std::vector<float>& in, double fs, int block = 256,
                               std::vector<Midi> midi = {}, bool playing = false, double ppq0 = 0, double bpm = 120)
{
    std::vector<float> out (in.size()), l ((size_t) block), r ((size_t) block), ol ((size_t) block), or_ ((size_t) block);
    size_t m = 0;
    for (size_t pos = 0; pos < in.size(); pos += (size_t) block)
    {
        const int n = (int) std::min ((size_t) block, in.size() - pos);
        for (int i = 0; i < n; ++i) l[(size_t) i] = r[(size_t) i] = in[pos + (size_t) i];
        e.setTransport (playing, ppq0 + (double) pos * bpm / 60.0 / fs, bpm);
        while (m < midi.size() && (size_t) midi[m].offset < pos + (size_t) n)
        {
            const int off = (int) ((size_t) midi[m].offset - pos);
            if (midi[m].type == 0) e.noteOn (off, midi[m].note, midi[m].v);
            else if (midi[m].type == 1) e.noteOff (off, midi[m].note);
            else e.modWheel (off, midi[m].v);
            ++m;
        }
        e.process (l.data(), r.data(), ol.data(), or_.data(), n);
        for (int i = 0; i < n; ++i) out[pos + (size_t) i] = ol[(size_t) i];
    }
    return out;
}

static void testParamTable()
{
    std::set<std::string> ids;
    const auto* d = paramDefs();
    for (int i = 0; i < NumParams; ++i)
    {
        CHECK (ids.insert (d[i].id).second, "duplicate id %s", d[i].id);
        CHECK (d[i].min < d[i].max, "%s range", d[i].id);
        CHECK (d[i].def >= d[i].min && d[i].def <= d[i].max, "%s default out of range", d[i].id);
        CHECK (paramIndex (d[i].id) == i, "paramIndex %s", d[i].id);
        if (d[i].kind == Kind::Choice)
        {
            int bars = 1;
            for (const char* c = d[i].choices; *c; ++c) bars += *c == '|';
            CHECK (bars == (int) d[i].max + 1, "%s choices %d vs max %g", d[i].id, bars, d[i].max);
        }
    }
    CHECK (paramIndex ("nope") == -1, "unknown id");
}

static void testPresets()
{
    const auto& ps = factoryPresets();
    CHECK (ps.size() >= 16, "only %zu presets", ps.size());
    std::set<std::string> names;
    const auto* d = paramDefs();
    for (const auto& p : ps)
    {
        CHECK (names.insert (p.name).second, "duplicate preset %s", p.name.c_str());
        bool bankOk = false;
        for (const auto& b : presetBanks()) bankOk |= b == p.bank;
        CHECK (bankOk, "preset %s bank %s", p.name.c_str(), p.bank.c_str());
        for (const auto& kv : p.values)
        {
            const int idx = paramIndex (kv.first.c_str());
            CHECK (idx >= 0, "preset %s unknown param %s", p.name.c_str(), kv.first.c_str());
            if (idx >= 0) CHECK (kv.second >= d[idx].min && kv.second <= d[idx].max, "preset %s %s out of range", p.name.c_str(), kv.first.c_str());
        }
        if (! p.lane.empty()) { Lane l; CHECK (Lane::fromString (p.lane, l), "preset %s lane malformed", p.name.c_str()); }
        const auto v = presetValues (p);
        CHECK (v[Bypass] == 0.0f, "preset %s bypasses", p.name.c_str());
    }
    for (const auto& lp : lanePatterns()) { Lane l; CHECK (Lane::fromString (lp.steps, l), "pattern %s malformed", lp.name); }
}

static void testShapesAndMaps()
{
    for (int s = 0; s < kNumShapes; ++s)
    {
        const auto m = mouthFor (s);
        for (int i = 0; i + 1 < kNumFormants; ++i) CHECK (m.freq[(size_t) i] < m.freq[(size_t) i + 1], "shape %d formants not rising", s);
        CHECK (shapeDef (s).consonant == (m.close >= 0.4f), "shape %d consonant vs close", s);
    }
    // White Vowels: white keys open vowels, the consonant closes sit on black keys
    const int whites[] = { 0, 2, 4, 5, 7, 9, 11 };
    for (int pc : whites) CHECK (! shapeDef (shapeForNote (60 + pc, 0)).consonant, "white key %d is a consonant", pc);
    CHECK (shapeForNote (60, 0) == AH && shapeForNote (64, 0) == EE && shapeForNote (67, 0) == OO, "white map");
    CHECK (shapeForNote (48, 0) == shapeForNote (60, 0), "map repeats per octave");
    // Chromatic: all 12 shapes in one octave
    std::set<int> seen;
    for (int n = 60; n < 72; ++n) seen.insert (shapeForNote (n, 1));
    CHECK (seen.size() == 12, "chromatic covers %zu shapes", seen.size());
    // Vowels Only never closes
    for (int n = 0; n < 128; ++n) CHECK (! shapeDef (shapeForNote (n, 2)).consonant, "vowels-only note %d", n);
    // blend ends
    const auto b0 = blend (mouthFor (AH), mouthFor (EE), 0), b1 = blend (mouthFor (AH), mouthFor (EE), 1);
    CHECK (std::fabs (b0.freq[1] - 1090) < 1 && std::fabs (b1.freq[1] - 2290) < 1, "blend ends");
    // response peaks near a formant
    const auto ah = mouthFor (AH);
    CHECK (mouthResponse (ah, 730) > 2.0f * mouthResponse (ah, 1600), "response peak at F1");
}

static void testLaneText()
{
    Lane l;
    l.steps = { 0, kTie, 6, kTie, 10, 0, kTie, kTie, 3, kTie, kTie, kTie, 11, kTie, 9, kTie };
    Lane back;
    CHECK (Lane::fromString (l.toString(), back) && back.steps == l.steps, "lane round trip: %s", l.toString().c_str());
    CHECK (l.resolved (1) == 0 && l.resolved (7) == 0 && l.resolved (11) == 3 && l.resolved (15) == 9, "tie resolve");
    Lane all; all.steps.fill (kTie); all.steps[5] = OO;
    CHECK (all.resolved (2) == OO, "tie wraps around");
    Lane keep = l;
    CHECK (! Lane::fromString ("0 1 2", keep) && keep.steps == l.steps, "short lane rejected");
    CHECK (! Lane::fromString ("0 1 2 3 4 5 6 7 8 9 10 11 12 0 0 0", keep), "shape 12 rejected");
    CHECK (! Lane::fromString ("0 x - - - - - - - - - - - - - -", keep), "junk rejected");
}

static void testSilence()
{
    const double fs = 48000;
    Engine e; defaults (e);
    e.setParam (Breath, 1.0f); e.setParam (Drive, 1.0f); e.setParam (Tube, 1.0f);
    e.prepare (fs, 256);
    const auto out = run (e, std::vector<float> (48000, 0.0f), fs, 256, { { 0, 0, 60, 1 } });
    CHECK (rms (out) < 1.0e-7, "silence in gives %g out", rms (out));
}

// Plays a held key on a saw and returns the output.
static std::vector<float> playShape (int note, double fs, std::function<void (Engine&)> setup = nullptr, int n = 48000)
{
    Engine e; defaults (e);
    e.setParam (Breath, 0); e.setParam (Tube, 0.2f);
    if (setup) setup (e);
    e.prepare (fs, 256);
    return run (e, saw (110, fs, n), fs, 256, { { 0, 0, note, 1 } });
}

static void testVowelsDiffer()
{
    const double fs = 48000;
    // White Vowels: C4 = AH, E4 = EE, G4 = OO
    const auto ah = playShape (60, fs), ee = playShape (64, fs), oo = playShape (67, fs);
    const size_t from = 12000;
    const double eeHi = bandEnergy (ee, from, fs, 110, 2000, 3200), ooHi = bandEnergy (oo, from, fs, 110, 2000, 3200);
    CHECK (db (std::sqrt (eeHi / ooHi)) > 12, "EE vs OO in 2-3.2 kHz: %.1f dB", db (std::sqrt (eeHi / ooHi)));
    const double ahF1 = bandEnergy (ah, from, fs, 110, 600, 900), eeF1 = bandEnergy (ee, from, fs, 110, 600, 900);
    CHECK (db (std::sqrt (ahF1 / eeF1)) > 8, "AH vs EE around 700 Hz: %.1f dB", db (std::sqrt (ahF1 / eeF1)));
    // level stays in the same ballpark as the input
    const double inRms = rms (saw (110, fs, 48000), from);
    const double ahDb = db (rms (ah, from) / inRms);
    CHECK (ahDb > -9 && ahDb < 4, "AH level vs input %.1f dB", ahDb);
}

static void testGlide()
{
    const double fs = 48000;
    Engine e; defaults (e);
    e.setParam (Glide, 300);
    e.prepare (fs, 256);
    run (e, saw (110, fs, 24000), fs, 256, { { 0, 0, 60, 1 } });   // settle on AH
    CHECK (std::fabs (e.formantNow (1) - 1090) < 10, "settled F2 %.0f", e.formantNow (1));
    run (e, saw (110, fs, 2400), fs, 256, { { 0, 0, 64, 1 } });    // EE, 50 ms in
    const float mid = e.formantNow (1);
    CHECK (mid > 1150 && mid < 2200, "F2 50 ms into a 300 ms glide: %.0f", mid);
    run (e, saw (110, fs, 19200), fs, 256);                        // 450 ms in total
    CHECK (std::fabs (e.formantNow (1) - 2290) < 60, "F2 after the glide: %.0f", e.formantNow (1));

    Engine f; defaults (f); f.setParam (Glide, 5); f.prepare (fs, 256);
    run (f, saw (110, fs, 4800), fs, 256, { { 0, 0, 60, 1 } });
    run (f, saw (110, fs, 960), fs, 256, { { 0, 0, 64, 1 } });     // 20 ms
    CHECK (std::fabs (f.formantNow (1) - 2290) < 30, "5 ms glide arrives in 20 ms: %.0f", f.formantNow (1));
}

static void testMouthSize()
{
    const double fs = 48000;
    Engine e; defaults (e); e.setParam (MouthSize, 1.3f); e.setParam (Glide, 5); e.prepare (fs, 256);
    run (e, saw (110, fs, 9600), fs, 256, { { 0, 0, 60, 1 } });
    CHECK (std::fabs (e.formantNow (0) - 730 * 1.3f) < 8 && std::fabs (e.formantNow (2) - 2440 * 1.3f) < 20, "size 1.3: F1 %.0f F3 %.0f", e.formantNow (0), e.formantNow (2));
}

static void testLipClose()
{
    const double fs = 48000;
    const size_t from = 12000;
    // M (D#4 in White Vowels) with full lip close is much quieter and darker than AH
    auto withLip = [] (float v) { return [v] (Engine& e) { e.setParam (LipClose, v); }; };
    const auto ah = playShape (60, fs, withLip (1)), m = playShape (63, fs, withLip (1)), mOpen = playShape (63, fs, withLip (0));
    CHECK (db (rms (m, from) / rms (ah, from)) < -9, "M vs AH at full lip close: %.1f dB", db (rms (m, from) / rms (ah, from)));
    CHECK (rms (mOpen, from) > 2.0 * rms (m, from), "Lip Close 0 keeps M open");
}

static void testArticulationAndRelease()
{
    const double fs = 48000;
    Engine e; defaults (e); e.setParam (LipClose, 1); e.setParam (Glide, 40); e.prepare (fs, 256);
    run (e, saw (110, fs, 32), fs, 32, { { 0, 0, 60, 1 } });   // ~0.7 ms in
    CHECK (e.closeNow() > 0.5f, "fresh note starts closed: %.2f", e.closeNow());
    run (e, saw (110, fs, 9600), fs, 256);
    CHECK (e.closeNow() < 0.05f, "then opens: %.2f", e.closeNow());
    run (e, saw (110, fs, 256), fs, 256, { { 0, 0, 62, 1 } });     // legato: no new close
    CHECK (e.closeNow() < 0.1f, "legato stays open: %.2f", e.closeNow());

    // Close on Release shuts the mouth when the last key lifts; off holds the last shape
    Engine r; defaults (r); r.setParam (CloseOnRel, 1); r.setParam (LipClose, 0); r.prepare (fs, 256);
    run (r, saw (110, fs, 9600), fs, 256, { { 0, 0, 60, 1 }, { 4800, 1, 60, 0 } });
    CHECK (r.closeNow() > 0.9f, "close on release: %.2f", r.closeNow());
    Engine h; defaults (h); h.setParam (LipClose, 0); h.prepare (fs, 256);
    run (h, saw (110, fs, 9600), fs, 256, { { 0, 0, 64, 1 }, { 4800, 1, 64, 0 } });
    CHECK (h.closeNow() < 0.1f && h.targetShape() == EE, "hold last shape after release");

    // last-note priority
    Engine p; defaults (p); p.prepare (fs, 256);
    run (p, saw (110, fs, 4800), fs, 256, { { 0, 0, 60, 1 }, { 100, 0, 64, 1 }, { 200, 0, 67, 1 }, { 300, 1, 67, 0 } });
    CHECK (p.targetShape() == EE, "falls back to the previous held key: %d", p.targetShape());
}

static void testModWheel()
{
    const double fs = 48000;
    Engine e; defaults (e); e.setParam (Source, 2); e.setParam (Glide, 5); e.prepare (fs, 256);
    run (e, saw (110, fs, 4800), fs, 256, { { 0, 2, 0, 0.0f } });
    CHECK (std::fabs (e.formantNow (1) - 870) < 15, "wheel 0 is OO: F2 %.0f", e.formantNow (1));
    run (e, saw (110, fs, 4800), fs, 256, { { 0, 2, 0, 1.0f } });
    CHECK (std::fabs (e.formantNow (1) - 2290) < 30, "wheel 1 is EE: F2 %.0f", e.formantNow (1));
    run (e, saw (110, fs, 4800), fs, 256, { { 0, 2, 0, 0.5f } });
    CHECK (std::fabs (e.formantNow (1) - 1090) < 20 && e.targetShape() == AH, "wheel 0.5 is AH: F2 %.0f", e.formantNow (1));
    run (e, saw (110, fs, 4800), fs, 256, { { 0, 0, 64, 1 } });   // keys ignored in this mode
    CHECK (e.targetShape() == AH, "keys ignored on Mod Wheel");
}

static void testLane()
{
    const double fs = 48000, bpm = 120;   // 1 bar = 2 s, one step (1/16) = 0.125 s
    Engine e; defaults (e); e.setParam (Source, 1);
    Lane l; l.steps.fill (kTie); l.steps[0] = OO; l.steps[4] = EE; l.steps[8] = M; l.steps[12] = AH;
    e.setLane (l);
    e.prepare (fs, 256);
    auto shapeAt = [&] (double ppq)
    {
        run (e, saw (110, fs, 256), fs, 256, {}, true, ppq, bpm);
        return e.targetShape();
    };
    CHECK (shapeAt (0.1) == OO, "beat 0");
    CHECK (shapeAt (1.1) == EE, "beat 1");
    CHECK (shapeAt (2.6) == M, "beat 2.5 (tie holds M)");
    CHECK (shapeAt (3.9) == AH, "beat 3.9");
    CHECK (shapeAt (4.1) == OO, "wraps at the bar");
    CHECK (shapeAt (17.05) == EE, "bar 5 beat 1");
    CHECK (e.liveStep.load() == 4, "live step %d", e.liveStep.load());
    e.setParam (LaneLength, 1);   // 2 bars: steps are half notes
    CHECK (shapeAt (1.1) == OO && shapeAt (2.1) == EE, "2-bar lane");
    // keys do nothing in lane mode
    e.setParam (LaneLength, 0);
    run (e, saw (110, fs, 256), fs, 256, { { 0, 0, 64, 1 } }, true, 0.1, bpm);
    CHECK (e.targetShape() == OO, "keys ignored on Vowel Lane");
    // stopped host: the lane runs on its own clock
    Engine s; defaults (s); s.setParam (Source, 1); s.setLane (l); s.prepare (fs, 256);
    run (s, saw (110, fs, 48000 + 2400), fs, 256, {}, false, 0, bpm);   // 1.05 s = beat 2.1
    CHECK (s.targetShape() == M, "free-running lane at beat 2.1: %d", s.targetShape());
}

static void testMixAndBypass()
{
    const double fs = 44100;
    const auto in = saw (220, fs, 22050);
    Engine e; defaults (e); e.setParam (Mix, 0); e.prepare (fs, 256);
    auto out = run (e, in, fs, 256, { { 0, 0, 60, 1 } });
    double maxErr = 0;
    for (size_t i = 0; i < in.size(); ++i) maxErr = std::max (maxErr, (double) std::fabs (out[i] - in[i]));
    CHECK (maxErr < 1.0e-6, "mix 0 is dry: err %g", maxErr);

    Engine b; defaults (b); b.setParam (Bypass, 1); b.setParam (OutGain, 9); b.prepare (fs, 256);
    out = run (b, in, fs, 256, { { 0, 0, 60, 1 } });
    maxErr = 0;
    for (size_t i = 0; i < in.size(); ++i) maxErr = std::max (maxErr, (double) std::fabs (out[i] - in[i]));
    CHECK (maxErr < 1.0e-6, "bypass is dry: err %g", maxErr);

    // stereo: dry keeps its sides at mix 0.5, the wet is centred
    Engine st; defaults (st); st.setParam (Mix, 0.5f); st.prepare (fs, 64);
    std::vector<float> l (64, 0.5f), r (64, -0.5f), ol (64), or_ (64);
    for (int k = 0; k < 20; ++k) st.process (l.data(), r.data(), ol.data(), or_.data(), 64);
    CHECK (std::fabs ((ol[63] - or_[63]) - 0.5f) < 1.0e-3f, "side kept at half mix: %g", ol[63] - or_[63]);
}

static void testBlockSizeIndependence()
{
    const double fs = 48000;
    const auto in = saw (98, fs, 30000);
    std::vector<Midi> midi { { 0, 0, 60, 1 }, { 5003, 0, 64, 1 }, { 9001, 1, 64, 0 }, { 12345, 1, 60, 0 }, { 15000, 0, 63, 1 }, { 21111, 0, 67, 0.5f } };
    auto render = [&] (int block)
    {
        Engine e; defaults (e); e.setParam (Breath, 0.3f); e.setParam (Drive, 0.5f); e.setParam (CloseOnRel, 1);
        e.prepare (fs, block);
        return run (e, in, fs, block, midi);
    };
    const auto a = render (512), b = render (37), c = render (1);
    double err = 0;
    for (size_t i = 0; i < a.size(); ++i) err = std::max ({ err, (double) std::fabs (a[i] - b[i]), (double) std::fabs (a[i] - c[i]) });
    CHECK (err < 1.0e-5, "block size changes output by %g", err);
}

static void testPresetsFinite()
{
    for (double fs : { 44100.0, 48000.0, 96000.0, 192000.0 })
        for (const auto& p : factoryPresets())
        {
            Engine e; applyAll (e, presetValues (p)); e.setLane (presetLane (p)); e.prepare (fs, 512);
            std::mt19937 rng (3);
            std::uniform_real_distribution<float> d (-0.9f, 0.9f);
            std::vector<float> in ((size_t) (fs * 0.5));
            for (auto& s : in) s = d (rng);
            const auto out = run (e, in, fs, 512, { { 0, 0, 60, 1 }, { 3000, 0, 63, 1 }, { 9000, 2, 0, 0.7f } }, true, 0, 128);
            bool finite = true; double peak = 0;
            for (float s : out) { finite &= std::isfinite (s); peak = std::max (peak, (double) std::fabs (s)); }
            CHECK (finite && peak < 8.0, "preset %s at %g: finite %d peak %g", p.name.c_str(), fs, (int) finite, peak);
        }
}

static void testCpu()
{
    const double fs = 48000;
    Engine e; defaults (e); e.prepare (fs, 256);
    const auto in = saw (110, fs, (int) fs * 10);
    const auto t0 = std::chrono::steady_clock::now();
    run (e, in, fs, 256, { { 0, 0, 60, 1 } });
    const double secs = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
    std::printf ("CPU: 10 s of stereo audio in %.3f s (%.1f%% of one core)\n", secs, secs * 10.0);
    CHECK (secs < 2.0, "too slow: %.3f s for 10 s", secs);
}

int main()
{
    testParamTable();
    testPresets();
    testShapesAndMaps();
    testLaneText();
    testSilence();
    testVowelsDiffer();
    testGlide();
    testMouthSize();
    testLipClose();
    testArticulationAndRelease();
    testModWheel();
    testLane();
    testMixAndBypass();
    testBlockSizeIndependence();
    testPresetsFinite();
    testCpu();
    if (failures == 0) std::printf ("All engine tests passed\n");
    else std::printf ("%d failure(s)\n", failures);
    return failures == 0 ? 0 : 1;
}
