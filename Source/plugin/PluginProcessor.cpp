#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace juce;

namespace
{
String formatValue (const tt::ParamDef& d, float v)
{
    const String unit (d.unit);
    if (unit == "dB") return (v > 0 ? "+" : "") + String (v, 1) + " dB";
    if (unit == "Hz") return v >= 1000.0f ? String (v / 1000.0f, 2) + " kHz" : String (roundToInt (v)) + " Hz";
    if (unit == "ms") return String (v, 1) + " ms";
    if (unit == "pct") return String (roundToInt (v)) + "%";
    if (unit == "x") return String (v, 2) + "x";
    return String (roundToInt (v * 100.0f)) + "%";
}
} // namespace

AudioProcessorValueTreeState::ParameterLayout TalkTubeProcessor::createLayout()
{
    std::vector<std::unique_ptr<RangedAudioParameter>> p;
    const auto* defs = tt::paramDefs();
    for (int i = 0; i < tt::NumParams; ++i)
    {
        const auto& d = defs[i];
        const ParameterID pid { d.id, 1 };
        switch (d.kind)
        {
            case tt::Kind::Bool:
                p.push_back (std::make_unique<AudioParameterBool> (pid, d.name, d.def > 0.5f));
                break;
            case tt::Kind::Choice:
                p.push_back (std::make_unique<AudioParameterChoice> (pid, d.name, StringArray::fromTokens (d.choices, "|", ""), (int) d.def));
                break;
            case tt::Kind::Float:
            default:
            {
                NormalisableRange<float> range (d.min, d.max);
                if (d.centre > d.min && d.centre < d.max) range.setSkewForCentre (d.centre);
                const auto attrs = AudioParameterFloatAttributes()
                                       .withLabel (d.unit)
                                       .withStringFromValueFunction ([d] (float v, int) { return formatValue (d, v); });
                p.push_back (std::make_unique<AudioParameterFloat> (pid, d.name, range, d.def, attrs));
                break;
            }
        }
    }
    return { p.begin(), p.end() };
}

TalkTubeProcessor::TalkTubeProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", AudioChannelSet::stereo(), true)
                          .withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "TalkTube", createLayout())
{
    const auto* defs = tt::paramDefs();
    for (int i = 0; i < tt::NumParams; ++i) raw[(size_t) i] = apvts.getRawParameterValue (defs[i].id);
    loadFactoryPreset (0);
}

bool TalkTubeProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet(), in = layouts.getMainInputChannelSet();
    const bool okOut = out == AudioChannelSet::mono() || out == AudioChannelSet::stereo();
    const bool okIn = in == AudioChannelSet::mono() || in == AudioChannelSet::stereo();
    return okOut && okIn;
}

void TalkTubeProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    for (int i = 0; i < tt::NumParams; ++i) engine.setParam (i, raw[(size_t) i]->load());
    engine.setLane (lane);
    engine.prepare (sampleRate, samplesPerBlock);
    scratchL.assign ((size_t) jmax (1, samplesPerBlock), 0.0f);
    scratchR.assign ((size_t) jmax (1, samplesPerBlock), 0.0f);
}

void TalkTubeProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer& midi)
{
    ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int inCh = getTotalNumInputChannels(), outCh = getTotalNumOutputChannels();
    if (n == 0 || outCh == 0) return;
    if ((int) scratchL.size() < n) { scratchL.resize ((size_t) n); scratchR.resize ((size_t) n); }   // hosts may exceed the announced size

    for (int i = 0; i < tt::NumParams; ++i) engine.setParam (i, raw[(size_t) i]->load());

    bool playing = false;
    double ppq = 0, bpm = lastTempo.load();
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto b = pos->getBpm()) bpm = *b;
            playing = pos->getIsPlaying();
            if (auto q = pos->getPpqPosition()) ppq = *q;
            else playing = false;   // no musical position: run on the free clock
        }
    engine.setTransport (playing, ppq, bpm);
    lastTempo = bpm;
    lastPlaying = playing;

    for (const auto m : midi)
    {
        const auto msg = m.getMessage();
        if (msg.isNoteOn()) engine.noteOn (m.samplePosition, msg.getNoteNumber(), msg.getFloatVelocity());
        else if (msg.isNoteOff()) engine.noteOff (m.samplePosition, msg.getNoteNumber());
        else if (msg.isAllNotesOff() || msg.isAllSoundOff()) engine.allNotesOff (m.samplePosition);
        else if (msg.isControllerOfType (1)) engine.modWheel (m.samplePosition, (float) msg.getControllerValue() / 127.0f);
    }

    const float* inL = inCh > 0 ? buffer.getReadPointer (0) : scratchL.data();
    const float* inR = inCh > 1 ? buffer.getReadPointer (1) : inL;
    if (inCh == 0) std::fill (scratchL.begin(), scratchL.begin() + n, 0.0f);

    engine.process (inL, inR, scratchL.data(), scratchR.data(), n);

    if (outCh == 1)
    {
        auto* o = buffer.getWritePointer (0);
        for (int i = 0; i < n; ++i) o[i] = 0.5f * (scratchL[(size_t) i] + scratchR[(size_t) i]);
    }
    else
    {
        buffer.copyFrom (0, 0, scratchL.data(), n);
        buffer.copyFrom (1, 0, scratchR.data(), n);
        for (int c = 2; c < outCh; ++c) buffer.clear (c, 0, n);
    }
}

AudioProcessorParameter* TalkTubeProcessor::getBypassParameter() const { return apvts.getParameter ("bypass"); }

void TalkTubeProcessor::setLane (const tt::Lane& l)
{
    lane = l;
    engine.setLane (lane);
    ++laneRevision;
}

// ---------------------------------------------------------------- presets
int TalkTubeProcessor::getNumPrograms() { return (int) tt::factoryPresets().size(); }

const String TalkTubeProcessor::getProgramName (int index)
{
    const auto& ps = tt::factoryPresets();
    return isPositiveAndBelow (index, (int) ps.size()) ? String (ps[(size_t) index].name) : String();
}

void TalkTubeProcessor::setCurrentProgram (int index) { loadFactoryPreset (index); }

void TalkTubeProcessor::applyValues (const std::array<float, tt::NumParams>& v)
{
    const auto* defs = tt::paramDefs();
    for (int i = 0; i < tt::NumParams; ++i)
        if (i == tt::Bypass) continue;   // a preset never bypasses (or un-bypasses) the plugin
        else if (auto* prm = apvts.getParameter (defs[i].id))
            prm->setValueNotifyingHost (prm->convertTo0to1 (v[(size_t) i]));
}

void TalkTubeProcessor::loadFactoryPreset (int index)
{
    const auto& ps = tt::factoryPresets();
    if (! isPositiveAndBelow (index, (int) ps.size())) return;
    currentProgram = index;
    presetName = ps[(size_t) index].name;
    applyValues (tt::presetValues (ps[(size_t) index]));
    setLane (tt::presetLane (ps[(size_t) index]));
}

File TalkTubeProcessor::userPresetFolder()
{
    return File::getSpecialLocation (File::userApplicationDataDirectory).getChildFile ("Talk Tube").getChildFile ("Presets");
}

Array<File> TalkTubeProcessor::userPresets() const
{
    auto files = userPresetFolder().findChildFiles (File::findFiles, false, "*.ttpreset");
    files.sort();
    return files;
}

bool TalkTubeProcessor::saveUserPreset (const String& name)
{
    const auto clean = File::createLegalFileName (name.trim());
    if (clean.isEmpty()) return false;
    XmlElement xml ("TalkTubePreset");
    xml.setAttribute ("name", name.trim());
    xml.setAttribute ("version", 1);
    xml.setAttribute ("lane", String (lane.toString()));
    const auto* defs = tt::paramDefs();
    for (int i = 0; i < tt::NumParams; ++i)
    {
        auto* e = xml.createNewChildElement ("param");
        e->setAttribute ("id", defs[i].id);
        e->setAttribute ("value", (double) raw[(size_t) i]->load());
    }
    userPresetFolder().createDirectory();
    if (! xml.writeTo (userPresetFolder().getChildFile (clean + ".ttpreset"))) return false;
    presetName = name.trim();
    currentProgram = -1;
    return true;
}

bool TalkTubeProcessor::loadUserPreset (const File& f)
{
    auto xml = XmlDocument::parse (f);
    if (xml == nullptr || ! xml->hasTagName ("TalkTubePreset")) return false;
    auto v = tt::presetValues (tt::Preset {});
    for (auto* e : xml->getChildWithTagNameIterator ("param"))
    {
        const int idx = tt::paramIndex (e->getStringAttribute ("id").toRawUTF8());
        if (idx >= 0) v[(size_t) idx] = (float) e->getDoubleAttribute ("value", v[(size_t) idx]);
    }
    applyValues (v);
    tt::Lane l;
    if (tt::Lane::fromString (xml->getStringAttribute ("lane").toStdString(), l)) setLane (l);
    presetName = xml->getStringAttribute ("name", f.getFileNameWithoutExtension());
    currentProgram = -1;
    return true;
}

void TalkTubeProcessor::stepPreset (int delta)
{
    const int nf = getNumPrograms();
    const auto users = userPresets();
    const int total = nf + users.size();
    int cur = currentProgram;
    if (cur < 0)
    {
        cur = nf;
        for (int i = 0; i < users.size(); ++i)
            if (users[i].getFileNameWithoutExtension() == File::createLegalFileName (presetName)) cur = nf + i;
    }
    const int next = ((cur + delta) % total + total) % total;
    if (next < nf) loadFactoryPreset (next);
    else loadUserPreset (users[next - nf]);
}

// ---------------------------------------------------------------- state
void TalkTubeProcessor::getStateInformation (MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("program", currentProgram, nullptr);
    state.setProperty ("presetName", presetName, nullptr);
    state.setProperty ("lane", String (lane.toString()), nullptr);
    state.setProperty ("theme", themeIndex, nullptr);
    state.setProperty ("uiScale", uiScale, nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, destData);
}

void TalkTubeProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto tree = ValueTree::fromXml (*xml);
            currentProgram = tree.getProperty ("program", 0);
            presetName = tree.getProperty ("presetName", presetName).toString();
            themeIndex = tree.getProperty ("theme", 0);
            uiScale = (float) (double) tree.getProperty ("uiScale", 1.0);
            tt::Lane l;
            if (tt::Lane::fromString (tree.getProperty ("lane").toString().toStdString(), l)) setLane (l);
            apvts.replaceState (tree);
        }
}

AudioProcessorEditor* TalkTubeProcessor::createEditor() { return new TalkTubeEditor (*this); }

AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new TalkTubeProcessor(); }
