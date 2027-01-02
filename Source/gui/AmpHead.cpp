#include "AmpHead.h"
#include "../PluginProcessor.h"
#include "../Parameters.h"
#include "../LevelTaper.h"
#include "../dsp/Amp5150.h"
#include "MetalBadge.h"
#include "BrushedMetal.h"
#include "HexMesh.h"

namespace jb::gui
{
using namespace juce;
namespace pid = jb::params::id;

namespace
{
    constexpr float fadeSeconds = 0.2f;
    const Rectangle<float> grilleArea { 34.0f, 30.0f, 1032.0f, 236.0f };
    const Rectangle<float> panelArea  { 34.0f, 286.0f, 1032.0f, 120.0f };
    constexpr int panelCentreY = 346;
    constexpr int knobCentreY = 340;            // knobs sit a little high to leave room for captions
    constexpr int labelTop = 381, labelHeight = 13; // below the tick dots (knob bottom 374), above the pinstripe (399)
    constexpr int knobSize = 68;
    constexpr int knobLeft = 488, knobRight = 1052;
    constexpr int knob5150Size = 54, knob5150Left = 500; // 9 knobs on the 5150 faceplate (no Input)
    constexpr int rectToggleLeftCx = 152, rectTogglePitch = 45; // Rev3.13: seven Rectifier switches, evenly spaced

    String knobTip (const String& name, double v, const String& extra = {})
    {
        auto t = name + " " + String (v, 1);
        if (extra.isNotEmpty()) t << "  -  " << extra;
        return t;
    }
}

namespace
{
    String postTip (const char* name, double v)
    {
        return String (name) + " " + String (v, 1) + (v > 0.0 ? String (" = ") + String (20.0 * std::log10 (jb::dsp::audioTaper (v)), 1) + " dB re 10"
                                                             : String (" (silent)"));
    }
}

Rectangle<float> AmpHead::badgeBounds()
{
    return Rectangle<float> (310.0f, 112.0f).withCentre (grilleArea.getCentre().translated (0.0f, -4.0f));
}

AmpHead::AmpHead (JuicyboiAudioProcessor& p, Component* popupParent)
    : proc (p),
      gain (p.apvts, pid::gain, ParamSlider::Style::ampKnob, [] (double v) { return knobTip ("Gain", v); }),
      bass (p.apvts, pid::bass, ParamSlider::Style::ampKnob, [] (double v) { return knobTip ("Bass", v); }),
      mid (p.apvts, pid::mid, ParamSlider::Style::ampKnob, [] (double v) { return knobTip ("Mid", v); }),
      treble (p.apvts, pid::treble, ParamSlider::Style::ampKnob, [] (double v) { return knobTip ("Treble", v); }),
      presence (p.apvts, pid::presence, ParamSlider::Style::ampKnob, [] (double v)
                { return knobTip ("Presence", v, "Rectifier preamp presence"); }),
      master (p.apvts, pid::master, ParamSlider::Style::ampKnob, [] (double v)
              { return "Master " + String (v, 1) + " = " + (v > 0.0 ? String (taper::masterKnobToDb (v), 1) + " dB" : String ("mute"))
                       + " (7.5 = unity, 10 = +12 dB, 0 = silent)"; }),
      rhythmPre (p.apvts, pid::m5150RhythmPre, ParamSlider::Style::ampKnob, [] (double v)
                 { return knobTip ("Rhythm Pre Gain", v, "Rhythm channel input gain (Bright/Crunch change its network)"); }),
      leadPre (p.apvts, pid::m5150LeadPre, ParamSlider::Style::ampKnob, [] (double v)
               { return knobTip ("Lead Pre Gain", v, "470K/.0022 into 1M, .001 bright cap"); }),
      low5 (p.apvts, pid::m5150Low, ParamSlider::Style::ampKnob, [] (double v) { return knobTip ("Low", v); }),
      mid5 (p.apvts, pid::m5150Mid, ParamSlider::Style::ampKnob, [] (double v) { return knobTip ("Mid", v); }),
      high5 (p.apvts, pid::m5150High, ParamSlider::Style::ampKnob, [] (double v) { return knobTip ("High", v); }),
      rhythmPost (p.apvts, pid::m5150RhythmPost, ParamSlider::Style::ampKnob, [] (double v) { return postTip ("Rhythm Post Gain", v); }),
      leadPost (p.apvts, pid::m5150LeadPost, ParamSlider::Style::ampKnob, [] (double v)
                { return postTip ("Lead Post Gain", v) + "  -  drives the power section"; }),
      leadResonance (p.apvts, pid::leadResonance, ParamSlider::Style::ampKnob, [] (double v)
                     { return knobTip ("Resonance", v, "NFB Resonance (VR8 1M + C12 .0068u) acting on the 4x12 low resonance"); }),
      leadPresence (p.apvts, pid::leadPresence, ParamSlider::Style::ampKnob, [] (double v)
                    { return knobTip ("Presence", v, "NFB Presence (power-section feedback)"); }),
      standby (p.apvts, pid::bypass, "STBY", "ON", false),
      model (p.apvts, pid::preampModel, "5150", "RECT", true),
      channel (p.apvts, pid::channel, "ORNG", "RED", true),
      revF    (p.apvts, pid::rectVoicing, "REV F", "RED2", true),
      input5 (p.apvts, pid::m5150Input, "HIGH", "NORMAL", true),
      channel5 (p.apvts, pid::m5150Channel, "LEAD", "RHY", true),
      bright (p.apvts, pid::m5150Bright, "BRT", "OFF", true),
      crunch (p.apvts, pid::m5150Crunch, "CRN", "OFF", true),
      circuit5 (p.apvts, pid::m5150Voicing, "CIRC", "STD", true),
      power (p.apvts, pid::rectPower, "PWR", "OFF", true),
      powerTubes (p.apvts, pid::rectPowerTubes, "EL34", "6L6", true),
      ampMode (p.apvts, pid::rectMode, "VINT", "MDRN", true)
{
    setOpaque (false);
    for (auto* k : labelledKnobs())
    {
        k->setPopupDisplayEnabled (true, false, popupParent);
        addChildComponent (*k);
    }
    standby.extraTip = "Standby = plugin bypass (latency-aligned dry signal).";
    model.extraTip = "Swaps amps: Rectifier (Red/Orange) or 5150-inspired. Each amp keeps its own knobs, boost, EQ, cab and gate.";
    channel.extraTip = "Rectifier channel: Red (Ch1) or Orange (Ch2).";
    input5.extraTip = "5150-inspired input jack: HIGH (11K series, full level) or NORMAL (22K/22K 6 dB pad).";
    channel5.extraTip = "5150 channel: Rhythm or Lead (each has its own Pre and Post Gain).";
    bright.extraTip = "Rhythm Bright: treble boost through the Rhythm Pre Gain (strongest at low Pre). Rhythm channel only.";
    crunch.extraTip = "Rhythm Crunch: more gain and a tighter Rhythm pre network. Rhythm channel only.";
    circuit5.extraTip = "5150-inspired preamp voicing: STD = Standard (Rev3.12 default); CIRC = 5150 Circuit (full EVH 5150 drawing 81501510 solved 12AX7 cascade with local-NFB V5A).";
    power.extraTip = "Rectifier power section: PI -> 4 push-pull power tubes -> OT with NFB, supply sag and its own 4x12 load. "
                     "Off = the Rev3.4.1 sound. Bypassed automatically in Preamp Out.";
    powerTubes.extraTip = "Power tubes: 6L6 (-51 V bias, more headroom, rounder) or EL34 (-39 V bias, more mids, earlier breakup).";
    ampMode.extraTip = "Power-amp mode (switching table, LDR19): MDRN = Modern, no global negative feedback (default); VINT = Vintage, "
                       "feedback through R276 47K. Rectifier is the Silicon Diode.";
    revF.extraTip = "Rectifier Red voicing: RED2 = Red v2 (Rev3.12 default); REV F = full component-level RF-1F solved 12AX7 circuit "
                    "(V1A -> 250K Gain / .002u+.001u network -> V2A -> V2B + 1nF snubber -> V3A -> V3B CF). Red channel only.";
    for (auto* t : { &standby, &model })
        addAndMakeVisible (*t);
    for (auto* t : { &channel, &revF, &input5, &channel5, &bright, &crunch, &circuit5, &power, &powerTubes, &ampMode })
        addChildComponent (*t);
    addAndMakeVisible (pilot);
    for (auto& l : knobLabels)
    {
        l.setFont (uiFont (10.5f));
        l.setColour (Label::textColourId, colours::creme);
        l.setJustificationType (Justification::centred);
        l.setBorderSize ({});
        l.setInterceptsMouseClicks (false, false);
        addChildComponent (l);
    }

    channel.onChange = [this] { updateFaceplate(); };
    channel5.onChange = [this] { updateFaceplate(); };
    power.onChange = [this] { updateFaceplate(); };
    mix = (float) targetModel();
    updateFaceplate();
    startTimerHz (15);
}

AmpHead::~AmpHead() { stopTimer(); }

int AmpHead::targetModel() const
{
    return proc.apvts.getRawParameterValue (pid::preampModel)->load() > 0.5f ? 1 : 0;
}

void AmpHead::syncModelNow()
{
    mix = (float) targetModel();
    updateFaceplate();
    repaint();
}

void AmpHead::timerCallback()
{
    const auto now = Time::getMillisecondCounterHiRes() * 0.001;
    const auto dt = (float) jlimit (0.0, 0.1, now - lastTime);
    lastTime = now;

    const auto lit = proc.apvts.getRawParameterValue (pid::bypass)->load() < 0.5f;
    if (lit != pilot.lit) { pilot.lit = lit; pilot.repaint(); }

    const auto target = (float) targetModel();
    if (std::abs (mix - target) > 1.0e-6f)
    {
        const auto step = dt / fadeSeconds;
        mix = target > mix ? jmin (target, mix + step) : jmax (target, mix - step);
        updateFaceplate();
        repaint (panelArea.getUnion (grilleArea).expanded (4.0f).toNearestInt());
        if (getTimerInterval() > 20) startTimerHz (60);
    }
    else if (getTimerInterval() < 50)
    {
        startTimerHz (15);
    }
    // keep the Rhythm-only switch dimming in step with automation of the channel
    const bool rhythmNow = ! channel5.isOne();
    if (rhythmNow != bright.isEnabled()) updateFaceplate();
    // 5150 Presence/Resonance dim when Preamp Out is engaged (power-amp NFB is bypassed)
    const bool preampOut = proc.apvts.getRawParameterValue (pid::preampOut)->load() > 0.5f;
    if (preampOut == leadPresence.isEnabled()) updateFaceplate();
    // Rectifier power switches dim with POWER off / Preamp Out (automation too)
    const int pw = (proc.apvts.getRawParameterValue (pid::rectPower)->load() > 0.5f ? 1 : 0) + (preampOut ? 2 : 0);
    if (pw != powerUiState) updateFaceplate();
}

void AmpHead::updateFaceplate()
{
    const int m = mix < 0.5f ? 0 : 1;
    if (m != shownModel)
    {
        shownModel = m;
        layoutKnobs (m);
    }
    const auto a = jlimit (0.0f, 1.0f, std::abs (1.0f - 2.0f * mix)); // dips to 0 mid-fade, controls hop

    const bool rect = m == 0;
    const auto knobs = labelledKnobs();
    for (size_t i = 0; i < knobs.size(); ++i)
    {
        knobs[i]->setVisible ((i < (size_t) numRectKnobs) == rect);
        knobs[i]->setAlpha (a);
    }
    channel.setVisible (rect);
    revF.setVisible (rect);
    for (auto* t : { &power, &powerTubes, &ampMode })
        t->setVisible (rect);
    input5.setVisible (! rect);
    channel5.setVisible (! rect);
    bright.setVisible (! rect);
    crunch.setVisible (! rect);
    circuit5.setVisible (! rect);

    channel.setAlpha (a);
    const bool redActive = ! channel.isOne();
    revF.setEnabled (redActive);
    revF.setAlpha (a * (redActive ? 1.0f : 0.45f));

    const bool rhythm = ! channel5.isOne();
    bright.setEnabled (rhythm);
    crunch.setEnabled (rhythm);
    input5.setAlpha (a);
    channel5.setAlpha (a);
    bright.setAlpha (a * (rhythm ? 1.0f : 0.45f));
    crunch.setAlpha (a * (rhythm ? 1.0f : 0.45f));
    circuit5.setAlpha (a);
    // the inactive channel's Pre/Post knobs dim (still editable)
    rhythmPre.setAlpha (a * (rhythm ? 1.0f : 0.6f));
    rhythmPost.setAlpha (a * (rhythm ? 1.0f : 0.6f));
    leadPre.setAlpha (a * (rhythm ? 0.6f : 1.0f));
    leadPost.setAlpha (a * (rhythm ? 0.6f : 1.0f));
    const bool preampOut = proc.apvts.getRawParameterValue (pid::preampOut)->load() > 0.5f;
    leadResonance.setEnabled (! preampOut);
    leadPresence.setEnabled (! preampOut);
    if (preampOut)
    {
        leadResonance.setAlpha (a * 0.45f);
        leadPresence.setAlpha (a * 0.45f);
    }
    // Rev3.5: the power switches stay editable; they dim while POWER is off (tubes /
    // rectifier) and all three dim in Preamp Out (the power section is bypassed there)
    {
        const bool on = proc.apvts.getRawParameterValue (pid::rectPower)->load() > 0.5f;
        powerUiState = (on ? 1 : 0) + (preampOut ? 2 : 0);
        power.setAlpha (a * (preampOut ? 0.45f : 1.0f));
        powerTubes.setAlpha (a * (preampOut || ! on ? 0.45f : 1.0f));
        ampMode.setAlpha (a * (preampOut || ! on ? 0.45f : 1.0f));
    }
    syncKnobLabels();
}

std::array<ParamSlider*, AmpHead::numKnobs> AmpHead::labelledKnobs() noexcept
{
    return { &gain, &bass, &mid, &treble, &presence, &master,
             &rhythmPre, &leadPre, &low5, &mid5, &high5, &rhythmPost, &leadPost, &leadResonance, &leadPresence };
}

void AmpHead::syncKnobLabels()
{
    const auto knobs = labelledKnobs();
    for (size_t i = 0; i < knobs.size(); ++i)
    {
        knobLabels[i].setVisible (knobs[i]->isVisible());
        knobLabels[i].setAlpha (knobs[i]->getAlpha());
    }
}

void AmpHead::layoutKnobs (int m)
{
    pilot.setBounds (Rectangle<int> (44, 44).withCentre ({ m == 1 ? 486 : 466, panelCentreY }));
    // Rev3.5.1: the Rectifier faceplate has six evenly spaced switches (52 px pitch, 42 px
    // wide): PWR, 6L6/EL34, MDRN/VINT, STBY, 5150/RECT, RED/ORNG. The 5150 layout is unchanged.
    auto place = [] (Component& c, int cx, int w) { c.setBounds (Rectangle<int> (w, 104).withCentre ({ cx, panelCentreY })); };
    if (m == 1)
    {
        // Rev3.14: seven evenly spaced 5150 switches (matching the Rectifier row)
        place (standby,  160, 40);
        place (model,    206, 40);
        place (input5,   256, 48);
        place (channel5, 306, 40);
        place (bright,   350, 38);
        place (crunch,   392, 38);
        place (circuit5, 436, 40);
    }
    else
    {
        Component* row[] { &power, &powerTubes, &ampMode, &standby, &model, &channel, &revF };
        for (int i = 0; i < 7; ++i) place (*row[i], rectToggleLeftCx + rectTogglePitch * i, 38);
    }
    const auto knobs = labelledKnobs();
    const int first = m == 0 ? 0 : numRectKnobs, count = m == 0 ? numRectKnobs : num5150Knobs;
    const int left = m == 0 ? knobLeft : knob5150Left;
    const int size = m == 0 ? knobSize : knob5150Size;
    const auto pitch = (float) (knobRight - left) / (float) count;
    for (int i = 0; i < count; ++i)
    {
        const auto cx = (float) left + pitch * ((float) i + 0.5f);
        knobs[(size_t) (first + i)]->setBounds (Rectangle<int> (size, size).withCentre ({ roundToInt (cx), knobCentreY }));
    }

    // captions below the knobs; the short form is used only if a caption would not fit its column
    struct Caption { const char* full; const char* brief; };
    static const Caption names[numKnobs] = {
        { "GAIN", "GAIN" }, { "BASS", "BASS" }, { "MID", "MID" }, { "TREBLE", "TREB" }, { "PRESENCE", "PRES" }, { "MASTER", "MAST" },
        { "RHY PRE", "R PRE" }, { "LEAD PRE", "L PRE" }, { "LOW", "LOW" }, { "MID", "MID" }, { "HIGH", "HIGH" },
        { "RHY POST", "R POST" }, { "LEAD POST", "L POST" }, { "RESONANCE", "RESO" }, { "PRESENCE", "PRES" } };
    const auto font = uiFont (m == 0 ? 10.5f : 9.5f); // nine 5150 knobs share the same width
    const auto colW = roundToInt (pitch) - 2;
    for (int i = 0; i < count; ++i)
    {
        const auto k = (size_t) (first + i);
        String text = names[k].full;
        if (GlyphArrangement::getStringWidth (font, text) > (float) colW - 2.0f)
            text = names[k].brief;
        knobLabels[k].setFont (font);
        knobLabels[k].setText (text, dontSendNotification);
        knobLabels[k].setTooltip (knobs[k]->getName());
        knobLabels[k].setBounds (Rectangle<int> (colW, labelHeight)
                                     .withCentre ({ knobs[k]->getBounds().getCentreX(), labelTop + labelHeight / 2 }));
    }
}

void AmpHead::resized()
{
    layoutKnobs (shownModel < 0 ? 0 : shownModel);
}

//==============================================================================
void AmpHead::Pilot::paint (Graphics& g)
{
    const auto c = getLocalBounds().toFloat().getCentre();
    // chrome jewel bezel
    Path bezel; bezel.addEllipse (c.x - 11.0f, c.y - 11.0f, 22.0f, 22.0f);
    fillChrome (g, bezel, bezel.getBounds());
    drawLed (g, c, 6.5f, colours::ledGreen, lit ? 0.85f : 0.0f);
}

//==============================================================================
const Image& AmpHead::getCache (int m, float scale)
{
    if (cache[m].isNull() || std::abs (cacheScale[m] - scale) > 0.001f)
    {
        const auto w = roundToInt ((float) designWidth * scale), h = roundToInt ((float) designHeight * scale);
        cache[m] = Image (Image::ARGB, jmax (1, w), jmax (1, h), true);
        Graphics ig (cache[m]);
        ig.addTransform (AffineTransform::scale ((float) w / (float) designWidth, (float) h / (float) designHeight));
        paintStatic (ig, m);
        cacheScale[m] = scale;
    }
    return cache[m];
}

void AmpHead::paint (Graphics& g)
{
    const auto scale = jmax (0.25f, g.getInternalContext().getPhysicalPixelScaleFactor());
    const auto area = getLocalBounds().toFloat();
    g.setImageResamplingQuality (Graphics::highResamplingQuality);
    if (mix < 1.0f)
        g.drawImage (getCache (0, scale), area);
    if (mix > 0.0f)
    {
        g.setOpacity (jmin (1.0f, mix));
        g.drawImage (getCache (1, scale), area);
        g.setOpacity (1.0f);
    }
}

static void paintBasketweave (Graphics& g, Rectangle<float> area, bool dark)
{
    const auto gap   = dark ? Colour (0xff050505) : colours::blondeGap;
    const auto base  = dark ? Colour (0xff2b2b2b) : colours::blonde;
    const auto hi    = dark ? Colour (0xff474747) : colours::blondeHi;
    const auto lo    = dark ? Colour (0xff141414) : colours::blondeLo;

    g.setColour (gap);
    g.fillRect (area);
    Graphics::ScopedSaveState ss (g);
    g.reduceClipRegion (area.toNearestInt());

    const float cell = dark ? 10.0f : 15.0f;
    const int strands = 3;
    const float sw = cell / (float) strands;
    Random rng (dark ? 5150 : 1959);
    for (float y = area.getY(); y < area.getBottom(); y += cell)
        for (float x = area.getX(); x < area.getRight(); x += cell)
        {
            const int i = (int) ((x - area.getX()) / cell), j = (int) ((y - area.getY()) / cell);
            const bool horiz = ((i + j) & 1) == 0;
            for (int s = 0; s < strands; ++s)
            {
                const auto jitter = (rng.nextFloat() - 0.5f) * 0.08f;
                const auto shade = base.interpolatedWith (rng.nextBool() ? hi : lo, 0.12f + 0.1f * rng.nextFloat()).brighter (jitter);
                Rectangle<float> r = horiz ? Rectangle<float> (x + 0.6f, y + (float) s * sw + 0.45f, cell - 1.2f, sw - 0.9f)
                                           : Rectangle<float> (x + (float) s * sw + 0.45f, y + 0.6f, sw - 0.9f, cell - 1.2f);
                g.setColour (shade);
                g.fillRoundedRectangle (r, sw * 0.35f);
                g.setColour (hi.withAlpha (0.55f));
                if (horiz) g.fillRect (r.getX() + 0.8f, r.getY() + 0.25f, r.getWidth() - 1.6f, 0.7f);
                else       g.fillRect (r.getX() + 0.25f, r.getY() + 0.8f, 0.7f, r.getHeight() - 1.6f);
                g.setColour (lo.withAlpha (0.8f));
                if (horiz) g.fillRect (r.getX() + 0.8f, r.getBottom() - 0.8f, r.getWidth() - 1.6f, 0.7f);
                else       g.fillRect (r.getRight() - 0.8f, r.getY() + 0.8f, 0.7f, r.getHeight() - 1.6f);
            }
        }

    // depth: soft inner shadow around the grille opening, plus a gentle light falloff
    const auto d = 18.0f;
    auto edge = [&] (Rectangle<float> r, float x1, float y1, float x2, float y2)
    {
        ColourGradient cg (Colours::black.withAlpha (0.55f), x1, y1, Colours::black.withAlpha (0.0f), x2, y2, false);
        g.setGradientFill (cg);
        g.fillRect (r);
    };
    edge (area.withHeight (d), 0, area.getY(), 0, area.getY() + d);
    edge (area.withTrimmedTop (area.getHeight() - d), 0, area.getBottom(), 0, area.getBottom() - d);
    edge (area.withWidth (d), area.getX(), 0, area.getX() + d, 0);
    edge (area.withTrimmedLeft (area.getWidth() - d), area.getRight(), 0, area.getRight() - d, 0);
    ColourGradient sheen (Colours::white.withAlpha (dark ? 0.04f : 0.10f), area.getCentreX(), area.getY(),
                          Colours::black.withAlpha (dark ? 0.15f : 0.18f), area.getCentreX(), area.getBottom(), false);
    g.setGradientFill (sheen);
    g.fillRect (area);
}

static void paintCornerCap (Graphics& g, float cx, float cy, bool flipX, bool flipY)
{
    const float s = 50.0f, t = 17.0f;
    Path cap;
    cap.addRoundedRectangle (0.0f, 0.0f, s, s, 11.0f);
    Path inner; inner.addRoundedRectangle (t, t, s, s, 5.0f);
    cap.setUsingNonZeroWinding (false);
    cap.addPath (inner);
    auto tf = AffineTransform::scale (flipX ? -1.0f : 1.0f, flipY ? -1.0f : 1.0f).translated (cx, cy);
    Graphics::ScopedSaveState ss (g);
    Path clipRect; clipRect.addRectangle (0.0f, 0.0f, s, s);
    g.reduceClipRegion (clipRect, tf);
    Path shadow (cap); shadow.applyTransform (tf.translated (1.5f, 2.0f));
    g.setColour (Colours::black.withAlpha (0.6f));
    g.fillPath (shadow);
    cap.applyTransform (tf);
    fillChrome (g, cap, cap.getBounds());
    g.setColour (Colours::black.withAlpha (0.5f));
    g.strokePath (cap, PathStrokeType (0.8f));
    const auto rivet = Point<float> (8.5f, 8.5f).transformedBy (tf);
    drawChromeScrew (g, Point<float> (t * 0.5f + 1.0f, s - 12.0f).transformedBy (tf), 3.2f);
    drawChromeScrew (g, Point<float> (s - 12.0f, t * 0.5f + 1.0f).transformedBy (tf), 3.2f);
    ignoreUnused (rivet);
}

void AmpHead::paintStatic (Graphics& g, int m)
{
    const bool lead = m == 1;
    const auto all = Rectangle<float> ((float) designWidth, (float) designHeight);

    // --- tolex body
    g.setColour (colours::tolex);
    g.fillRoundedRectangle (all, 12.0f);
    {
        Graphics::ScopedSaveState ss (g);
        Path body; body.addRoundedRectangle (all, 12.0f);
        g.reduceClipRegion (body);
        Random rng (4412);
        for (int i = 0; i < 9000; ++i)
        {
            const auto x = rng.nextFloat() * all.getWidth(), y = rng.nextFloat() * all.getHeight();
            g.setColour (rng.nextBool() ? Colours::white.withAlpha (0.045f) : Colours::black.withAlpha (0.35f));
            g.fillRect (x, y, 1.1f + rng.nextFloat(), 1.1f + rng.nextFloat());
        }
        ColourGradient light (Colours::white.withAlpha (0.07f), 0, 0, Colours::black.withAlpha (0.25f), 0, all.getHeight(), false);
        g.setGradientFill (light);
        g.fillRect (all);
    }
    g.setColour (Colours::black);
    g.drawRoundedRectangle (all.reduced (0.5f), 12.0f, 1.0f);

    // --- grille + piping (Rev3.3.3: 5150 gets a hexagonal perforated metal mesh)
    if (lead)
    {
        hexmesh::paint (g, grilleArea);
        // soft inner shadow around the opening (lifted charcoal, not #000)
        const auto d = 18.0f;
        auto edge = [&] (Rectangle<float> r, float x1, float y1, float x2, float y2)
        {
            ColourGradient cg (Colour (0xff16181c).withAlpha (0.55f), x1, y1, Colour (0xff16181c).withAlpha (0.0f), x2, y2, false);
            g.setGradientFill (cg);
            g.fillRect (r);
        };
        edge (grilleArea.withHeight (d), 0, grilleArea.getY(), 0, grilleArea.getY() + d);
        edge (grilleArea.withTrimmedTop (grilleArea.getHeight() - d), 0, grilleArea.getBottom(), 0, grilleArea.getBottom() - d);
        edge (grilleArea.withWidth (d), grilleArea.getX(), 0, grilleArea.getX() + d, 0);
        edge (grilleArea.withTrimmedLeft (grilleArea.getWidth() - d), grilleArea.getRight(), 0, grilleArea.getRight() - d, 0);
    }
    else
        paintBasketweave (g, grilleArea, false);
    g.setColour (lead ? Colour (0xff4a4e54) : colours::creme.withAlpha (0.9f));
    g.drawRoundedRectangle (grilleArea.expanded (3.0f), 5.0f, 2.4f);
    g.setColour (Colours::black.withAlpha (0.6f));
    g.drawRoundedRectangle (grilleArea.expanded (5.0f), 6.0f, 1.0f);

    // --- the one amp badge (grille only)
    {
        const auto badge = badgeBounds();
        g.setColour (Colours::black.withAlpha (0.55f));
        g.fillRoundedRectangle (badge.translated (2.0f, 4.0f), 12.0f);
        Path rim; rim.addRoundedRectangle (badge, 12.0f);
        fillChrome (g, rim, badge);
        const auto inner = badge.reduced (4.0f);
        ColourGradient plate (Colour (0xff32353a), inner.getX(), inner.getY(), Colour (0xff2a2c30), inner.getX(), inner.getBottom(), false);
        g.setGradientFill (plate);
        g.fillRoundedRectangle (inner, 9.0f);
        g.setColour (colours::creme.withAlpha (0.7f));
        g.drawRoundedRectangle (inner.reduced (3.0f), 7.0f, 1.0f);
        // Rev3.2.1: jagged metal lettering (vector outlines, spikes overshoot the word body)
        metal::drawWord (g, "JUICYBOI", inner.reduced (7.0f, 3.0f));
    }

    // --- control panel
    {
        // Rev3.3.1: brushed black-metal control panel (cached image at this cache's scale)
        brushed::paintPanel (g, panelArea, 5.0f, brushed::charcoal (lead ? 77u : 33u));
        Path edge; edge.addRoundedRectangle (panelArea, 5.0f);
        ColourGradient eg (colours::chromeHi.withAlpha (0.8f), 0, panelArea.getY(), colours::chromeLo, 0, panelArea.getBottom(), false);
        g.setGradientFill (eg);
        g.strokePath (edge, PathStrokeType (1.6f));
        if (! lead)
        {
            g.setColour (colours::creme.withAlpha (0.35f));
            g.drawRoundedRectangle (panelArea.reduced (7.0f), 3.0f, 0.8f);
        }
        else
        {
            g.setColour (Colour (0xff2e2e2e));
            g.drawRoundedRectangle (panelArea.reduced (7.0f), 3.0f, 0.8f);
        }
        // panel screws
        for (auto x : { panelArea.getX() + 16.0f, panelArea.getRight() - 16.0f })
            for (auto y : { panelArea.getY() + 16.0f, panelArea.getBottom() - 16.0f })
                drawChromeScrew (g, { x, y }, 3.0f);
    }

    // --- Revision plate (next to the controls)
    {
        const auto text = revisionPlateText (lead);
        const auto w = lead ? 116.0f : 82.0f; // Rev3.5 / Rev3.11: room for six switches on both faceplates
        const auto plate = Rectangle<float> (46.0f, (float) panelCentreY - 17.0f, w, 34.0f);
        g.setColour (Colours::black.withAlpha (0.6f));
        g.fillRoundedRectangle (plate.translated (1.0f, 2.0f), 4.0f);
        Path pp; pp.addRoundedRectangle (plate, 4.0f);
        if (lead)
        {
            fillChrome (g, pp, plate);
        }
        else
        {
            ColourGradient cg (colours::creme, plate.getX(), plate.getY(), colours::eqCremeD, plate.getX(), plate.getBottom(), false);
            g.setGradientFill (cg);
            g.fillPath (pp);
        }
        g.setColour (Colours::black.withAlpha (0.5f));
        g.strokePath (pp, PathStrokeType (0.8f));
        drawChromeScrew (g, { plate.getX() + 9.0f, plate.getCentreY() }, 2.6f);
        drawChromeScrew (g, { plate.getRight() - 9.0f, plate.getCentreY() }, 2.6f);
        g.setColour (colours::ink);
        g.setFont (uiFont (17.0f));
        g.drawText (text, plate.reduced (16.0f, 0.0f), Justification::centred, false);
    }

    // --- build version, top-right of the brushed control panel, left of the corner
    // screw and above the knobs (knob tops sit around y = 306). Text comes from
    // the CMake project version (JucePlugin_VersionString), so it tracks 3.7.2 / 3.8.1
    // etc. without a hard-coded string. Low-contrast, no branding.
    {
        const auto text = versionLabelText();
        const auto area = Rectangle<float> (panelArea.getRight() - 100.0f,
                                            panelArea.getY() + 4.0f, 68.0f, 16.0f);
        g.setFont (uiFont (10.0f, false));
        g.setColour ((lead ? Colour (0xffc8c8c8) : colours::creme).withAlpha (0.40f));
        g.drawText (text, area, Justification::centredRight, false);
    }

    // --- corner caps
    paintCornerCap (g, 0.0f, 0.0f, false, false);
    paintCornerCap (g, all.getRight(), 0.0f, true, false);
    paintCornerCap (g, 0.0f, all.getBottom(), false, true);
    paintCornerCap (g, all.getRight(), all.getBottom(), true, true);
}
String AmpHead::revisionPlateText (bool leadFaceplate)
{
    return leadFaceplate ? String (CharPointer_UTF8 ("Rev3 \xc2\xb7 5150")) : String ("Rev3");
}

String AmpHead::versionLabelText()
{
    return String ("v") + JucePlugin_VersionString;
}
} // namespace jb::gui
