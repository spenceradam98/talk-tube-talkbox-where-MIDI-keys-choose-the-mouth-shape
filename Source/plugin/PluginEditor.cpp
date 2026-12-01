#include "PluginEditor.h"

using namespace juce;

namespace
{
constexpr float kStart = MathConstants<float>::pi * -0.78f, kEnd = MathConstants<float>::pi * 0.78f;

Font titleFont (float size) { return Font (FontOptions (size, Font::bold)).withExtraKerningFactor (0.18f); }
bool lightPanel (const Theme& t) { return t.panel.getPerceivedBrightness() > 0.6f && t.panel.getFloatAlpha() > 0.8f; }

tt::Mouth liveMouth (const tt::Engine& e)
{
    tt::Mouth m;
    for (size_t i = 0; i < (size_t) tt::kNumFormants; ++i)
    {
        m.freq[i] = jmax (50.0f, e.liveFreq[i].load());
        m.bw[i] = jmax (10.0f, e.liveBw[i].load());
        m.gain[i] = e.liveGain[i].load();
    }
    m.close = e.liveClose.load();
    return m;
}
} // namespace

// ============================================================================ mouth display
void MouthDisplay::drawLips (Graphics& g, Rectangle<float> r, const tt::Mouth& m)
{
    const float open = jlimit (0.0f, 1.0f, (m.freq[0] - 220.0f) / 560.0f) * (1.0f - m.close);
    const float wide = 0.55f + 0.45f * jlimit (0.0f, 1.0f, (m.freq[1] - 600.0f) / 1700.0f);
    const auto c = r.getCentre();
    const float hw = r.getWidth() * 0.42f * wide;
    const float oh = r.getHeight() * 0.42f * open;
    const float lip = r.getHeight() * 0.11f;

    Path outer;
    outer.startNewSubPath (c.x - hw - lip * 0.6f, c.y);
    outer.quadraticTo (c.x - hw * 0.5f, c.y - oh * 0.75f - lip * 1.6f, c.x, c.y - oh * 0.55f - lip * 0.9f);
    outer.quadraticTo (c.x + hw * 0.5f, c.y - oh * 0.75f - lip * 1.6f, c.x + hw + lip * 0.6f, c.y);
    outer.quadraticTo (c.x, c.y + oh * 1.1f + lip * 2.4f, c.x - hw - lip * 0.6f, c.y);
    outer.closeSubPath();

    Path inner;
    inner.startNewSubPath (c.x - hw, c.y);
    inner.quadraticTo (c.x, c.y - oh * 1.05f, c.x + hw, c.y);
    inner.quadraticTo (c.x, c.y + oh * 1.05f, c.x - hw, c.y);
    inner.closeSubPath();

    if (t->glow) { g.setColour (t->accent.withAlpha (0.18f)); g.strokePath (outer, PathStrokeType (8.0f)); }
    g.setGradientFill (ColourGradient (t->accent.brighter (0.2f), c.x, c.y - oh - lip, t->accent.darker (0.5f), c.x, c.y + oh + lip * 2, false));
    g.fillPath (outer);
    g.setColour (Colour (0xff120608));
    g.fillPath (inner);
    if (open > 0.15f)   // a hint of teeth and tongue
    {
        g.saveState();
        g.reduceClipRegion (inner);
        g.setColour (Colour (0xfff3ece0));
        g.fillRect (Rectangle<float> (c.x - hw * 0.6f, c.y - oh * 0.55f - 4, hw * 1.2f, jmax (3.0f, oh * 0.18f)));
        g.setColour (Colour (0xffb5404e));
        g.fillEllipse (Rectangle<float> (hw * 1.1f, oh * 0.6f).withCentre ({ c.x, c.y + oh * 0.55f }));
        g.restoreState();
    }
    g.setColour (t->accent.darker (0.8f).withAlpha (0.8f));
    g.strokePath (inner, PathStrokeType (1.5f));
}

void MouthDisplay::drawResponse (Graphics& g, Rectangle<float> r, const tt::Mouth& m)
{
    const float fLo = 80.0f, fHi = 8000.0f, dbLo = -36.0f, dbHi = 6.0f;
    auto xOf = [&] (float hz) { return r.getX() + r.getWidth() * std::log (hz / fLo) / std::log (fHi / fLo); };
    auto yOf = [&] (float dbv) { return r.getBottom() - r.getHeight() * (jlimit (dbLo, dbHi, dbv) - dbLo) / (dbHi - dbLo); };
    const float lipHz = 16000.0f * std::pow (250.0f / 16000.0f, m.close);
    const float lipGain = 1.0f - 0.9f * m.close;
    auto dbAt = [&] (float hz)
    {
        const float lp = 1.0f / std::sqrt (1.0f + (hz / lipHz) * (hz / lipHz));
        return Decibels::gainToDecibels (mouthResponse (m, hz) * lp * lipGain, -60.0f);
    };

    // grid
    g.setColour (t->textDim.withAlpha (t->curveStyle == 3 ? 0.35f : 0.18f));
    for (float hz : { 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f })
    {
        g.drawVerticalLine (roundToInt (xOf (hz)), r.getY(), r.getBottom());
        g.setFont (Font (FontOptions (9.0f)));
        g.drawText (hz >= 1000 ? String (hz / 1000.0f, 0) + "k" : String ((int) hz), (int) xOf (hz) + 2, (int) r.getBottom() - 12, 30, 11, Justification::left);
    }
    for (float d = dbLo; d <= dbHi; d += 12.0f) g.drawHorizontalLine (roundToInt (yOf (d)), r.getX(), r.getRight());
    if (t->curveStyle == 3)
        for (float x = r.getX(); x < r.getRight(); x += 8.0f) { g.setColour (t->accent2.withAlpha (0.08f)); g.drawVerticalLine ((int) x, r.getY(), r.getBottom()); }

    Path p;
    const int steps = 160;
    for (int i = 0; i <= steps; ++i)
    {
        const float hz = fLo * std::pow (fHi / fLo, (float) i / steps);
        const Point<float> pt (xOf (hz), yOf (dbAt (hz)));
        if (i == 0) p.startNewSubPath (pt); else p.lineTo (pt);
    }

    switch (t->curveStyle)
    {
        case 1:   // neon tube
            for (int i = 3; i >= 1; --i) { g.setColour (t->accent.withAlpha (0.12f)); g.strokePath (p, PathStrokeType (2.0f + i * 4.0f)); }
            g.setColour (t->accent);
            g.strokePath (p, PathStrokeType (2.0f));
            break;
        case 2:   // LED dot matrix
            for (float x = r.getX() + 3; x < r.getRight(); x += 6.0f)
            {
                const float hz = fLo * std::pow (fHi / fLo, (x - r.getX()) / r.getWidth());
                const float top = yOf (dbAt (hz));
                for (float y = r.getBottom() - 3; y > r.getY(); y -= 6.0f)
                {
                    g.setColour (y >= top ? t->accent : t->accent.withAlpha (0.07f));
                    g.fillEllipse (x - 1.6f, y - 1.6f, 3.2f, 3.2f);
                }
            }
            break;
        case 3:   // ink on graph paper
            g.setColour (t->text);
            g.strokePath (p, PathStrokeType (1.8f, PathStrokeType::curved, PathStrokeType::rounded));
            break;
        default:  // filled gradient
        {
            Path fill (p);
            fill.lineTo (r.getRight(), r.getBottom());
            fill.lineTo (r.getX(), r.getBottom());
            fill.closeSubPath();
            g.setGradientFill (ColourGradient (t->accent.withAlpha (0.55f), 0, r.getY(), t->accent.withAlpha (0.05f), 0, r.getBottom(), false));
            g.fillPath (fill);
            g.setColour (t->accent);
            g.strokePath (p, PathStrokeType (2.0f));
            break;
        }
    }
    // formant markers
    g.setFont (Font (FontOptions (9.0f, Font::bold)));
    for (int i = 0; i < tt::kNumFormants; ++i)
    {
        const float x = xOf (m.freq[(size_t) i]);
        g.setColour (t->accent2.withAlpha (0.8f));
        g.fillEllipse (x - 3, r.getY() + 3, 6, 6);
        g.drawText ("F" + String (i + 1), (int) x - 10, (int) r.getY() + 10, 20, 10, Justification::centred);
    }
}

void MouthDisplay::paint (Graphics& g)
{
    if (t == nullptr) return;
    const auto m = liveMouth (proc.getEngine());
    auto r = getLocalBounds().toFloat();
    auto left = r.removeFromLeft (150.0f);
    r.removeFromLeft (10.0f);

    const auto& sd = tt::shapeDef (proc.getEngine().liveShape.load());
    g.setColour (t->text);
    g.setFont (titleFont (34.0f));
    g.drawText (sd.label, left.removeFromBottom (44.0f), Justification::centred);
    g.setColour (t->textDim);
    g.setFont (Font (FontOptions (10.0f)));
    const String nm (sd.name);
    g.drawText (nm.fromFirstOccurrenceOf ("(", false, false).upToFirstOccurrenceOf (")", false, false), left.removeFromBottom (14.0f), Justification::centred);
    drawLips (g, left.reduced (6.0f, 10.0f), m);

    g.setColour (Colours::black.withAlpha (lightPanel (*t) ? 0.06f : 0.25f));
    g.fillRoundedRectangle (r, jmin (6.0f, t->corner));
    drawResponse (g, r.reduced (4.0f), m);
}

// ============================================================================ vowel lane
Rectangle<float> LaneEditor::cell (int step) const
{
    const auto r = getLocalBounds().toFloat();
    const float gap = 4.0f, groupGap = 6.0f;
    const float w = (r.getWidth() - gap * 15 - groupGap * 3) / (float) tt::kLaneSteps;
    const float x = r.getX() + step * (w + gap) + (float) (step / 4) * groupGap;
    return { x, r.getY(), w, r.getHeight() };
}

int LaneEditor::stepAt (Point<float> p) const
{
    for (int s = 0; s < tt::kLaneSteps; ++s)
        if (cell (s).expanded (2.0f, 0).contains (p)) return s;
    return -1;
}

void LaneEditor::setStep (int step, int value)
{
    auto l = proc.getLane();
    if (l.steps[(size_t) step] == value) return;
    l.steps[(size_t) step] = value;
    proc.setLane (l);
    repaint();
}

void LaneEditor::showStepMenu (int step)
{
    PopupMenu menu;
    const int cur = proc.getLane().steps[(size_t) step];
    menu.addSectionHeader ("Step " + String (step + 1));
    for (int s = 0; s < tt::kNumShapes; ++s)
    {
        if (s == tt::W) menu.addSeparator();
        menu.addItem (s + 1, tt::shapeDef (s).name, true, cur == s);
    }
    menu.addSeparator();
    menu.addItem (100, "Tie (hold the previous shape)", true, cur == tt::kTie);
    menu.showMenuAsync (PopupMenu::Options().withTargetScreenArea (localAreaToGlobal (cell (step).toNearestInt())),
                        [this, step] (int r)
                        {
                            if (r <= 0) return;
                            setStep (step, r == 100 ? tt::kTie : r - 1);
                        });
}

void LaneEditor::mouseDown (const MouseEvent& e)
{
    dragStep = stepAt (e.position);
    dragged = false;
    if (dragStep < 0) return;
    if (e.mods.isPopupMenu() || e.mods.isAltDown()) { setStep (dragStep, tt::kTie); dragStep = -1; return; }
    const auto& l = proc.getLane();
    dragStartValue = l.steps[(size_t) dragStep] == tt::kTie ? l.resolved (dragStep) : l.steps[(size_t) dragStep];
    dragStartY = e.position.y;
}

void LaneEditor::mouseDrag (const MouseEvent& e)
{
    if (dragStep < 0) return;
    const float dy = dragStartY - e.position.y;
    if (! dragged && std::abs (dy) < 4.0f) return;
    dragged = true;
    setStep (dragStep, jlimit (0, tt::kNumShapes - 1, dragStartValue + (int) std::round (dy / 12.0f)));
}

void LaneEditor::mouseUp (const MouseEvent&)
{
    if (dragStep >= 0 && ! dragged) showStepMenu (dragStep);
    dragStep = -1;
}

void LaneEditor::paint (Graphics& g)
{
    if (t == nullptr) return;
    const auto& l = proc.getLane();
    const int live = proc.getEngine().liveStep.load();
    const bool laneOn = (int) proc.apvts.getRawParameterValue ("source")->load() == 1;
    for (int s = 0; s < tt::kLaneSteps; ++s)
    {
        const auto c = cell (s);
        const int v = l.steps[(size_t) s];
        const bool tie = v == tt::kTie;
        const bool consonant = ! tie && tt::shapeDef (v).consonant;
        Colour fill = t->panel.contrasting (0.08f).withMultipliedAlpha ((s / 4) % 2 ? 1.0f : 0.7f);
        if (! tie) fill = (consonant ? t->accent2 : t->accent).withAlpha (laneOn ? 0.55f : 0.25f);
        g.setColour (fill);
        const float corner = jmin (t->corner * 0.5f, 6.0f);
        if (tie) g.fillRoundedRectangle (c.reduced (0, c.getHeight() * 0.3f), corner);
        else g.fillRoundedRectangle (c, corner);
        if (s == live && laneOn)
        {
            if (t->glow) { g.setColour (t->accent.withAlpha (0.25f)); g.drawRoundedRectangle (c.expanded (2), corner, 5.0f); }
            g.setColour (t->text);
            g.drawRoundedRectangle (c, corner, 2.0f);
        }
        g.setColour (tie ? t->textDim : t->text);
        g.setFont (titleFont (tie ? 12.0f : 15.0f));
        if (tie)
        {
            g.drawText (String (CharPointer_UTF8 ("\xe2\x80\x94")), c, Justification::centred);
        }
        else
        {
            g.saveState();
            g.addTransform (AffineTransform::rotation (-MathConstants<float>::halfPi, c.getCentreX(), c.getCentreY()));
            g.drawText (tt::shapeDef (v).label, Rectangle<float> (c.getHeight(), c.getWidth()).withCentre (c.getCentre()), Justification::centred);
            g.restoreState();
        }
        g.setColour (t->textDim);
        g.setFont (Font (FontOptions (9.0f)));
    }
}

// ============================================================================ key map
void KeyMap::paint (Graphics& g)
{
    if (t == nullptr) return;
    const int map = (int) proc.apvts.getRawParameterValue ("shape_map")->load();
    const bool keysOn = (int) proc.apvts.getRawParameterValue ("source")->load() == 0;
    const int live = proc.getEngine().liveNote.load();
    const int livePc = live >= 0 ? live % 12 : -1;
    const auto r = getLocalBounds().toFloat();
    const int whitePc[7] = { 0, 2, 4, 5, 7, 9, 11 };
    const int blackPc[5] = { 1, 3, 6, 8, 10 };
    const float blackPos[5] = { 1, 2, 4, 5, 6 };   // boundary index between white keys
    const float ww = r.getWidth() / 7.0f;

    g.setOpacity (keysOn ? 1.0f : 0.45f);
    for (int i = 0; i < 7; ++i)
    {
        auto k = Rectangle<float> (r.getX() + i * ww, r.getY(), ww, r.getHeight()).reduced (1.5f, 0);
        const bool lit = keysOn && whitePc[i] == livePc;
        g.setColour (lit ? t->accent : Colour (0xfff4f0e8).withAlpha (keysOn ? 1.0f : 0.5f));
        g.fillRoundedRectangle (k, 3.0f);
        g.setColour (Colour (0xff201a16));
        g.setFont (titleFont (13.0f));
        g.drawText (tt::shapeDef (tt::shapeForNote (60 + whitePc[i], map)).label, k.removeFromBottom (24.0f), Justification::centred);
    }
    for (int i = 0; i < 5; ++i)
    {
        auto k = Rectangle<float> (ww * 0.64f, r.getHeight() * 0.58f).withCentre ({ r.getX() + blackPos[i] * ww, r.getY() + r.getHeight() * 0.29f });
        const bool lit = keysOn && blackPc[i] == livePc;
        g.setColour (lit ? t->accent2 : Colour (0xff17120f));
        g.fillRoundedRectangle (k, 3.0f);
        g.setColour (lit ? Colour (0xff17120f) : Colour (0xffe8e2d8));
        g.setFont (titleFont (11.0f));
        g.drawText (tt::shapeDef (tt::shapeForNote (60 + blackPc[i], map)).label, k.removeFromBottom (20.0f), Justification::centred);
    }
}

// ============================================================================ content
TalkTubeContent::TalkTubeContent (TalkTubeProcessor& p) : proc (p), mouth (p), laneEditor (p), keyMap (p)
{
    setLookAndFeel (&lnf);
    using namespace tt;
    const auto* defs = paramDefs();

    addAndMakeVisible (mouth);
    addAndMakeVisible (laneEditor);
    addAndMakeVisible (keyMap);

    addKnob (Glide, "Glide", "How long the mouth takes to move from one shape to the next");
    addKnob (MouthSize, "Mouth Size", "Shifts every formant: below 1 is a bigger, deeper mouth, above 1 a smaller one");
    addKnob (Tube, "Tube", "Resonance of the plastic tube between the speaker and the mouth");
    addKnob (LipClose, "Lip Close", "How far the lips shut on M, N and W, and on the start of a fresh note");
    addKnob (Breath, "Breath", "Air noise that follows the input's level, shaped by the mouth");
    addKnob (Drive, "Drive", "Pushes the driver into the tube for a grittier, more compressed talk");
    addKnob (Mix, "Mix", "Dry instrument against the talking tube");
    auto* out = addKnob (OutGain, "Output", "Output level");
    out->slider.getProperties().set ("bipolar", true);

    setupBox (sourceBox, Source, sourceAttach);
    setupBox (mapBox, ShapeMap, mapAttach);
    setupBox (lengthBox, LaneLength, lengthAttach);
    sourceBox.setTooltip ("What picks the mouth shape: keys on the MIDI input, the vowel lane in time with the song, or the mod wheel sweeping oo-oh-ah-eh-ee");
    mapBox.setTooltip ("Which key plays which shape (shown on the keyboard)");
    lengthBox.setTooltip ("How long the 16-step vowel lane is");

    closeRelButton.setTooltip ("Close on Release: shut the lips when the last key lifts. Off holds the last shape like a real talkbox.");
    bypassButton.setTooltip ("Bypass");
    addAndMakeVisible (closeRelButton);
    addAndMakeVisible (bypassButton);
    closeRelAttach = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, defs[CloseOnRel].id, closeRelButton);
    bypassAttach = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, defs[Bypass].id, bypassButton);

    presetButton.onClick = [this] { showPresetMenu(); };
    prevButton.onClick = [this] { proc.stepPreset (-1); };
    nextButton.onClick = [this] { proc.stepPreset (1); };
    saveButton.onClick = [this] { savePresetDialog(); };
    patternButton.onClick = [this] { showPatternMenu(); };
    clearButton.onClick = [this] { proc.setLane (Lane()); laneEditor.repaint(); };
    presetButton.setTooltip ("Browse presets");
    saveButton.setTooltip ("Save the current settings and lane as a user preset");
    patternButton.setTooltip ("Load a ready-made vowel lane");
    clearButton.setTooltip ("Reset the lane to one held AH");
    for (auto* b : { &presetButton, &prevButton, &nextButton, &saveButton, &patternButton, &clearButton }) addAndMakeVisible (*b);

    for (int i = 0; i < (int) themes().size(); ++i) themeBox.addItem (themes()[(size_t) i].name, i + 1);
    themeBox.onChange = [this] { applyTheme (themeBox.getSelectedId() - 1); };
    addAndMakeVisible (themeBox);

    setSize (W, H);
    applyTheme (jlimit (0, (int) themes().size() - 1, proc.themeIndex));
    themeBox.setSelectedId (proc.themeIndex + 1, dontSendNotification);
    timerCallback();
    startTimerHz (30);
}

TalkTubeContent::~TalkTubeContent()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

TalkTubeContent::Knob* TalkTubeContent::addKnob (int param, const char* label, const char* tip)
{
    const auto* defs = tt::paramDefs();
    auto k = std::make_unique<Knob>();
    k->param = param;
    k->label = label;
    k->slider.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
    k->slider.setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
    k->slider.setRotaryParameters (MathConstants<float>::twoPi + kStart, MathConstants<float>::twoPi + kEnd, true);
    k->slider.setPopupDisplayEnabled (true, true, this, 1200);
    k->slider.setTooltip (tip);
    addAndMakeVisible (k->slider);
    k->attach = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, defs[param].id, k->slider);
    if (auto* prm = proc.apvts.getParameter (defs[param].id))
        k->slider.setDoubleClickReturnValue (true, prm->convertFrom0to1 (prm->getDefaultValue()));
    knobs.push_back (std::move (k));
    return knobs.back().get();
}

void TalkTubeContent::setupBox (ComboBox& box, int param, std::unique_ptr<AudioProcessorValueTreeState::ComboBoxAttachment>& att)
{
    const auto* defs = tt::paramDefs();
    box.addItemList (StringArray::fromTokens (defs[param].choices, "|", ""), 1);
    box.setJustificationType (Justification::centred);
    addAndMakeVisible (box);
    att = std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, defs[param].id, box);
}

void TalkTubeContent::applyTheme (int index)
{
    index = jlimit (0, (int) themes().size() - 1, index);
    proc.themeIndex = index;
    const auto& t = themes()[(size_t) index];
    lnf.setTheme (t);
    mouth.setTheme (&lnf.theme());
    laneEditor.setTheme (&lnf.theme());
    keyMap.setTheme (&lnf.theme());

    // pre-render the background at 2x
    background = Image (Image::ARGB, W * 2, H * 2, true);
    Graphics g (background);
    g.addTransform (AffineTransform::scale (2.0f));
    g.setGradientFill (ColourGradient (t.bgTop, 0, 0, t.bgBottom, (float) W * 0.3f, (float) H, false));
    g.fillAll();
    Random rnd (7);
    if (t.stars)
        for (int i = 0; i < 110; ++i)
        {
            const float x = rnd.nextFloat() * W, y = rnd.nextFloat() * 64.0f, s = 0.6f + rnd.nextFloat() * 1.4f;
            g.setColour (Colours::white.withAlpha (0.1f + 0.3f * rnd.nextFloat()));
            g.fillEllipse (x, y, s, s);
        }
    if (t.glow)
    {
        g.setGradientFill (ColourGradient (t.accent.withAlpha (0.16f), W * 0.25f, H * 0.4f, t.accent.withAlpha (0.0f), W * 0.25f + 480, H * 0.4f + 300, true));
        g.fillAll();
    }
    if (t.grain)
        for (int i = 0; i < W * H / 6; ++i)
        {
            g.setColour ((rnd.nextBool() ? Colours::white : Colours::black).withAlpha (t.grainAmount * rnd.nextFloat()));
            g.fillRect (rnd.nextFloat() * W, rnd.nextFloat() * H, 1.0f, 1.0f);
        }
    if (t.scanlines)
    {
        g.setColour (Colours::black.withAlpha (0.2f));
        for (int y = 0; y < H; y += 3) g.fillRect (0.0f, (float) y, (float) W, 1.0f);
    }
    // header controls sit on the background, panel controls on the panels
    const auto headerText = t.text;   // header buttons and the theme box are drawn on panel colour
    themeBox.setColour (ComboBox::textColourId, headerText);
    for (auto* b : { &presetButton, &prevButton, &nextButton, &saveButton })
    {
        b->setColour (TextButton::textColourOffId, headerText);
        b->setColour (TextButton::textColourOnId, headerText);
    }
    for (auto* b : { &sourceBox, &mapBox, &lengthBox }) b->setColour (ComboBox::textColourId, t.text);
    sendLookAndFeelChange();
    repaint();
}

// ---------------------------------------------------------------- layout
void TalkTubeContent::resized()
{
    themeBox.setBounds (W - 24 - 140, 18, 140, 28);
    bypassButton.setBounds (W - 24 - 140 - 64, 22, 46, 22);
    auto bar = Rectangle<int> (290, 16, 420, 32);
    prevButton.setBounds (bar.removeFromLeft (32));
    bar.removeFromLeft (6);
    saveButton.setBounds (bar.removeFromRight (64));
    bar.removeFromRight (6);
    nextButton.setBounds (bar.removeFromRight (32));
    bar.removeFromRight (6);
    presetButton.setBounds (bar);

    mouthPanel = { 20, 80, 440, 320 };
    mouth.setBounds (34, 108, 412, 280);

    mapPanel = { 476, 80, 504, 150 };
    keyMap.setBounds (496, 108, 330, 110);
    closeRelButton.setBounds (896, 150, 50, 22);

    lanePanel = { 476, 246, 504, 154 };
    laneEditor.setBounds (492, 274, 472, 82);
    patternButton.setBounds (492, 364, 104, 26);
    clearButton.setBounds (604, 364, 80, 26);
    lengthBox.setBounds (840, 364, 124, 26);

    bottomPanel = { 20, 416, 960, 184 };
    sourceBox.setBounds (40, 456, 150, 28);
    mapBox.setBounds (40, 526, 150, 28);
    int x = 222;
    for (auto& k : knobs)
    {
        k->slider.setBounds (x, 446, 64, 64);
        x += 84;
    }
    meterArea = { 908, 448, 52, 120 };
}

// ---------------------------------------------------------------- painting
void TalkTubeContent::drawPanel (Graphics& g, Rectangle<float> r, const String& title)
{
    const auto& t = lnf.theme();
    g.setColour (Colours::black.withAlpha (0.25f));
    g.fillRoundedRectangle (r.translated (0, 3), t.corner);
    g.setColour (t.panel);
    g.fillRoundedRectangle (r, t.corner);
    g.setColour (t.panelEdge);
    g.drawRoundedRectangle (r, t.corner, 1.0f);
    if (title.isNotEmpty())
    {
        g.setColour (t.textDim);
        g.setFont (titleFont (11.0f));
        g.drawText (title, r.getX() + 14, r.getY() + 8, 300, 16, Justification::left);
    }
}

void TalkTubeContent::drawMeters (Graphics& g, Rectangle<float> r)
{
    const auto& t = lnf.theme();
    const auto& e = proc.getEngine();
    const float levels[2] = { e.inLevel.load(), e.outLevel.load() };
    const char* lab[2] = { "IN", "OUT" };
    const float bw = 14.0f;
    for (int i = 0; i < 2; ++i)
    {
        auto b = Rectangle<float> (r.getX() + 6 + i * (bw + 12), r.getY(), bw, r.getHeight() - 14);
        g.setColour (t.track);
        g.fillRoundedRectangle (b, 2.0f);
        const float db = Decibels::gainToDecibels (levels[i], -60.0f);
        const float frac = jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f);
        g.setColour (db > -1.0f ? t.accent2 : t.accent);
        g.fillRoundedRectangle (b.withTop (b.getBottom() - b.getHeight() * frac), 2.0f);
        g.setColour (t.textDim);
        g.setFont (Font (FontOptions (9.0f)));
        g.drawText (lab[i], b.getX() - 6, b.getBottom() + 2, b.getWidth() + 12, 11, Justification::centred);
    }
}

void TalkTubeContent::drawKnobLabels (Graphics& g)
{
    const auto& t = lnf.theme();
    for (auto& k : knobs)
    {
        const auto sb = k->slider.getBounds();
        g.setColour (t.text);
        g.setFont (Font (FontOptions (11.0f, Font::bold)));
        g.drawText (k->label.toUpperCase(), sb.getX() - 14, sb.getBottom() + 2, sb.getWidth() + 28, 12, Justification::centred);
        g.setColour (t.textDim);
        g.setFont (Font (FontOptions (10.0f)));
        g.drawText (k->slider.getTextFromValue (k->slider.getValue()), sb.getX() - 14, sb.getBottom() + 15, sb.getWidth() + 28, 11, Justification::centred);
    }
}

void TalkTubeContent::paint (Graphics& g)
{
    const auto& t = lnf.theme();
    g.drawImage (background, getLocalBounds().toFloat());

    g.setColour (lightPanel (t) ? Colours::white : t.text);
    g.setFont (titleFont (26.0f));
    g.drawText ("TALK TUBE", 24, 12, 260, 30, Justification::left);
    g.setColour (lightPanel (t) ? Colours::white.withAlpha (0.7f) : t.textDim);
    g.setFont (Font (FontOptions (11.0f)));
    g.drawText (String (proc.getTempo(), 1) + " BPM  " + (proc.isHostPlaying() ? String (CharPointer_UTF8 ("\xe2\x96\xb6")) : String ("free")), 26, 40, 240, 14, Justification::left);
    g.setFont (titleFont (9.0f));
    g.drawText ("BYPASS", bypassButton.getBounds().translated (0, 20).withHeight (12).expanded (10, 0), Justification::centred);

    drawPanel (g, mouthPanel, "MOUTH");
    drawPanel (g, mapPanel, "SHAPE MAP");
    drawPanel (g, lanePanel, "VOWEL LANE");
    drawPanel (g, bottomPanel, {});

    g.setColour (t.textDim);
    g.setFont (titleFont (9.0f));
    g.drawText ("CLOSE ON", Rectangle<int> (846, 116, 150, 12), Justification::centred);
    g.drawText ("RELEASE", Rectangle<int> (846, 128, 150, 12), Justification::centred);
    g.setFont (Font (FontOptions (10.0f)));
    g.drawFittedText ("Play keys on the\nMIDI input to pick\nthe shape", Rectangle<int> (846, 178, 150, 40), Justification::centred, 3);
    g.setFont (titleFont (9.0f));
    g.drawText ("LENGTH", lengthBox.getBounds().translated (-60, 0).withWidth (56), Justification::centredRight);
    g.drawText ("SHAPE SOURCE", sourceBox.getBounds().translated (0, -16).withHeight (14), Justification::centredLeft);
    g.drawText ("SHAPE MAP", mapBox.getBounds().translated (0, -16).withHeight (14), Justification::centredLeft);
    drawKnobLabels (g);
    drawMeters (g, meterArea);
}

// ---------------------------------------------------------------- menus
void TalkTubeContent::showPresetMenu()
{
    PopupMenu menu;
    const auto& ps = tt::factoryPresets();
    for (const auto& bank : tt::presetBanks())
    {
        PopupMenu sub;
        for (size_t i = 0; i < ps.size(); ++i)
            if (ps[i].bank == bank) sub.addItem ((int) i + 1, ps[i].name, true, (int) i == proc.getCurrentProgram() && proc.getPresetName() == String (ps[i].name));
        menu.addSubMenu (bank, sub);
    }
    const auto users = proc.userPresets();
    PopupMenu userMenu;
    for (int i = 0; i < users.size(); ++i) userMenu.addItem (10000 + i, users[i].getFileNameWithoutExtension());
    if (users.isEmpty()) userMenu.addItem (-1, "(none saved yet)", false);
    menu.addSubMenu ("User", userMenu);
    menu.addSeparator();
    menu.addItem (20000, "Save current as...");
    menu.addItem (20001, "Show preset folder");

    menu.showMenuAsync (PopupMenu::Options().withTargetComponent (&presetButton).withMinimumWidth (presetButton.getWidth()),
                        [this, users] (int r)
                        {
                            if (r <= 0) return;
                            if (r < 10000) proc.loadFactoryPreset (r - 1);
                            else if (r < 20000) proc.loadUserPreset (users[r - 10000]);
                            else if (r == 20000) savePresetDialog();
                            else if (r == 20001)
                            {
                                TalkTubeProcessor::userPresetFolder().createDirectory();
                                TalkTubeProcessor::userPresetFolder().revealToUser();
                            }
                        });
}

void TalkTubeContent::showPatternMenu()
{
    PopupMenu menu;
    const auto& pats = tt::lanePatterns();
    for (size_t i = 0; i < pats.size(); ++i) menu.addItem ((int) i + 1, pats[i].name);
    menu.showMenuAsync (PopupMenu::Options().withTargetComponent (&patternButton),
                        [this] (int r)
                        {
                            if (r <= 0) return;
                            tt::Lane l;
                            if (tt::Lane::fromString (tt::lanePatterns()[(size_t) r - 1].steps, l)) proc.setLane (l);
                            laneEditor.repaint();
                        });
}

void TalkTubeContent::savePresetDialog()
{
    saveWindow = std::make_unique<AlertWindow> ("Save preset", "Name for this preset:", MessageBoxIconType::NoIcon, this);
    saveWindow->setLookAndFeel (&lnf);
    saveWindow->addTextEditor ("name", proc.getPresetName());
    saveWindow->addButton ("Save", 1, KeyPress (KeyPress::returnKey));
    saveWindow->addButton ("Cancel", 0, KeyPress (KeyPress::escapeKey));
    saveWindow->enterModalState (true, ModalCallbackFunction::create ([this] (int result)
    {
        if (result == 1 && saveWindow != nullptr) proc.saveUserPreset (saveWindow->getTextEditorContents ("name"));
        saveWindow.reset();
    }), false);
}

// ---------------------------------------------------------------- animation and live labels
void TalkTubeContent::timerCallback()
{
    if (shownPreset != proc.getPresetName())
    {
        shownPreset = proc.getPresetName();
        const int idx = proc.getCurrentProgram();
        const auto& ps = tt::factoryPresets();
        String bank = "User";
        if (isPositiveAndBelow (idx, (int) ps.size()) && String (ps[(size_t) idx].name) == shownPreset) bank = ps[(size_t) idx].bank;
        presetButton.setButtonText (shownPreset + String (CharPointer_UTF8 ("   \xc2\xb7   ")) + bank);
    }
    const int source = (int) proc.apvts.getRawParameterValue ("source")->load();
    mapBox.setAlpha (source == 0 ? 1.0f : 0.45f);
    closeRelButton.setAlpha (source == 0 ? 1.0f : 0.45f);
    for (auto* c : std::initializer_list<Component*> { &patternButton, &clearButton, &lengthBox }) c->setAlpha (source == 1 ? 1.0f : 0.6f);
    repaint();
}

// ============================================================================ editor
TalkTubeEditor::TalkTubeEditor (TalkTubeProcessor& p) : AudioProcessorEditor (p), proc (p), content (p)
{
    addAndMakeVisible (content);
    const double ratio = (double) TalkTubeContent::W / TalkTubeContent::H;
    setResizable (true, true);
    setResizeLimits ((int) (TalkTubeContent::W * 0.7), (int) (TalkTubeContent::H * 0.7), TalkTubeContent::W * 2, TalkTubeContent::H * 2);
    getConstrainer()->setFixedAspectRatio (ratio);
    const float s = jlimit (0.7f, 2.0f, proc.uiScale);
    setSize (roundToInt (TalkTubeContent::W * s), roundToInt (TalkTubeContent::H * s));
}

void TalkTubeEditor::resized()
{
    const float s = jmin ((float) getWidth() / (float) TalkTubeContent::W, (float) getHeight() / (float) TalkTubeContent::H);
    content.setTransform (AffineTransform::scale (s).translated ((getWidth() - TalkTubeContent::W * s) * 0.5f, 0.0f));
    content.setBounds (0, 0, TalkTubeContent::W, TalkTubeContent::H);
    proc.uiScale = s;
}
