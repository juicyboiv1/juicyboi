// Rev1 editor checks, painted offscreen only (no native window / desktop interaction):
// every parameter has a bound control, the Model toggle swaps faceplates without
// touching other parameters, the drawer opens/closes with a fixed aspect ratio,
// and the head never labels its knobs (tooltips name them instead).
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "gui/AmpHead.h"
#include "gui/MetalBadge.h"
#include "gui/BrushedMetal.h"
#include "gui/HexMesh.h"
#include <cstdio>
#include <algorithm>
#include <vector>

namespace
{
int failures = 0;
void check (const char* what, bool ok)
{
    std::printf ("editor: %-64s %s\n", what, ok ? "ok" : "FAIL");
    if (! ok) ++failures;
}

juce::Component* findById (juce::Component& c, const juce::String& id)
{
    if (c.getComponentID() == id) return &c;
    for (auto* child : c.getChildren())
        if (auto* f = findById (*child, id)) return f;
    return nullptr;
}

bool showing (juce::Component* c)
{
    if (c == nullptr) return false;
    // up to (not including) the editor itself, which is only visible once a host shows it
    for (; c->getParentComponent() != nullptr; c = c->getParentComponent())
        if (! c->isVisible()) return false;
    return true;
}

void setParam (JuicyboiAudioProcessor& p, const char* id, float plain)
{
    auto* prm = p.apvts.getParameter (id);
    prm->setValueNotifyingHost (prm->convertTo0to1 (plain));
}
float getParam (JuicyboiAudioProcessor& p, const char* id) { return p.apvts.getRawParameterValue (id)->load(); }
} // namespace

int editorValidation()
{
    failures = 0;
    JuicyboiAudioProcessor p;
    setParam (p, "channel", 1.0f);
    setParam (p, "red_voice", 0.0f);
    std::unique_ptr<juce::AudioProcessorEditor> base (p.createEditor());
    auto* ed = dynamic_cast<JuicyboiAudioProcessorEditor*> (base.get());
    check ("editor is the amp-head editor", ed != nullptr);
    if (ed == nullptr) return failures;
    check ("revision plate reads Rev3 / Rev3 \xc2\xb7 5150 and the plugin is named juicyboi Rev3",
           jb::gui::AmpHead::revisionPlateText (false) == "Rev3"
           && jb::gui::AmpHead::revisionPlateText (true) == juce::String (juce::CharPointer_UTF8 ("Rev3 \xc2\xb7 5150"))
           && p.getName() == "juicyboi Rev3");
    auto& root = ed->getRoot();
    check ("opens at 1100 x open design height (scale 1.0)",
           ed->getWidth() == 1100 && ed->getHeight() == JuicyboiAudioProcessorEditor::openHeight);

    // 1. every parameter is bound to a control with the same component ID
    bool allBound = true;
    for (auto* prm : p.getParameters())
        if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (prm))
            // rect_rectifier (Rev3.5.0 Tube/Diode) and red_voice (Rev1 V1/V2): kept for session compatibility, ignored, no control
            if (r->getParameterID() != "rect_rectifier" && r->getParameterID() != "red_voice" && findById (root, r->getParameterID()) == nullptr)
            {
                std::printf ("  no control for %s\n", r->getParameterID().toRawUTF8());
                allBound = false;
            }
    check ("every parameter has a control (same ID)", allBound);
    check ("IR A / IR B load targets present for both amps", findById (root, "ir_a") != nullptr && findById (root, "ir_b") != nullptr
           && findById (root, "m5150_ir_a") != nullptr && findById (root, "m5150_ir_b") != nullptr);

    // 2. head knobs: a creme caption BELOW each visible knob, nothing above; tooltips kept
    auto checkCaptions = [&] (const char* what, juce::StringArray expected)
    {
        auto& head = ed->getHead();
        bool below = true, noneAbove = true, tipsOk = true, insidePanel = true;
        juce::StringArray seen;
        for (auto* c : head.getChildren())
            if (auto* s = dynamic_cast<juce::Slider*> (c); s != nullptr && s->isVisible())
            {
                tipsOk = tipsOk && s->getTooltip().isNotEmpty();
                bool found = false;
                for (auto* lc : head.getChildren())
                    if (auto* l = dynamic_cast<juce::Label*> (lc); l != nullptr && l->isVisible())
                    {
                        const bool sameColumn = std::abs (l->getBounds().getCentreX() - s->getBounds().getCentreX()) <= 1;
                        if (! sameColumn) continue;
                        if (l->getY() >= s->getBottom()) { found = true; seen.add (l->getText()); }
                        if (l->getBottom() <= s->getY()) noneAbove = false;
                        insidePanel = insidePanel && l->getBottom() <= 399
                                      && l->findColour (juce::Label::textColourId) == jb::gui::colours::creme;
                    }
                below = below && found;
            }
        for (auto* lc : head.getChildren())
            if (auto* l = dynamic_cast<juce::Label*> (lc); l != nullptr && l->isVisible())
                for (auto* c : head.getChildren())
                    if (c != l && c->isVisible() && dynamic_cast<juce::Label*> (c) == nullptr && l->getBounds().intersects (c->getBounds()))
                        insidePanel = false; // overlaps a knob, toggle or lamp
        check ((juce::String (what) + ": caption below every knob").toRawUTF8(), below);
        check ((juce::String (what) + ": no labels above the knobs").toRawUTF8(), noneAbove);
        check ((juce::String (what) + ": captions creme, clear of controls and panel edge").toRawUTF8(), insidePanel);
        std::printf ("  %s captions seen: %s\n", what, seen.joinIntoString (" | ").toRawUTF8());
        check ((juce::String (what) + ": captions read " + expected.joinIntoString (" ")).toRawUTF8(),
               [&] { // "FULL/SHORT": the short form is allowed when the full caption does not fit its column
                   for (auto& e : expected)
                   {
                       bool any = false;
                       for (auto& alt : juce::StringArray::fromTokens (e, "/", "")) any = any || seen.contains (alt);
                       if (! any) return false;
                   }
                   return seen.size() == expected.size(); }());
        check ((juce::String (what) + ": every head knob keeps its hover tooltip").toRawUTF8(), tipsOk);
    };
    ed->getHead().syncModelNow();
    checkCaptions ("Rectifier", { "GAIN", "BASS", "MID", "TREBLE", "PRESENCE", "MASTER" });
    if (auto* in = dynamic_cast<juce::Slider*> (findById (root, "input_trim")))
        check ("Input Cal tooltip keeps the dB equivalent", in->getTooltip().contains ("= 0.0 dB"));
    check ("Input Cal lives on the drawer, not on the Rectifier faceplate; 5150 Input slot is hidden",
           showing (findById (root, "input_trim")) && findById (ed->getHead(), "input_trim") == nullptr
               && findById (root, "m5150_input_trim") != nullptr && ! showing (findById (root, "m5150_input_trim")));
    check ("Preamp Out toggle is on the drawer, not on the head, default Full Amp",
           showing (findById (root, "preamp_out")) && findById (ed->getHead(), "preamp_out") == nullptr
               && getParam (p, "preamp_out") < 0.5f);
    if (auto* ma = dynamic_cast<juce::Slider*> (findById (root, "master")))
        check ("Master tooltip keeps the dB equivalent", ma->getTooltip().contains ("-6.0 dB"));

    // 3. Rectifier faceplate
    ed->getHead().syncModelNow();
    check ("Rectifier faceplate: channel/presence shown, no Red V1/V2 toggle, 5150 knobs hidden",
           showing (findById (root, "channel")) && findById (ed->getHead(), "red_voice") == nullptr && showing (findById (root, "pre_presence"))
               && ! showing (findById (root, "lead_presence")) && ! showing (findById (root, "lead_resonance")));
    {   // Rev3.5 power group: POWER / 6L6-EL34 / DIODE-TUBE on the Rectifier head, no overlaps
        auto* pw = findById (ed->getHead(), "rect_power");
        auto* tb = findById (ed->getHead(), "rect_power_tubes");
        auto* rc = findById (ed->getHead(), "rect_mode");
        auto* sb = findById (ed->getHead(), "bypass");
        bool ok = showing (pw) && showing (tb) && showing (rc) && sb != nullptr
                  && dynamic_cast<jb::gui::ToggleSwitch*> (pw) != nullptr;
        if (ok)
        {
            // Rev3.5.1: six evenly spaced switches PWR, 6L6/EL34, VINT/MDRN, STBY, 5150/RECT, RED/ORNG
            const juce::Component* row[] { pw, tb, rc, sb, findById (ed->getHead(), "preamp_model"), findById (root, "channel") };
            auto* pilotLike = findById (ed->getHead(), "pre_gain"); // first knob: everything must end left of it
            for (auto* c : row) ok = ok && c != nullptr && showing (const_cast<juce::Component*> (c));
            for (size_t i = 0; ok && i + 1 < std::size (row); ++i)
            {
                ok = ok && row[i + 1]->getX() > row[i]->getRight() - 1 && row[i]->getWidth() == row[0]->getWidth();
                ok = ok && std::abs ((row[i + 1]->getBounds().getCentreX() - row[i]->getBounds().getCentreX())
                                     - (row[1]->getBounds().getCentreX() - row[0]->getBounds().getCentreX())) <= 1;
            }
            // right of the revision plate (x 46..128), inside the panel, left of the knobs
            ok = ok && pw->getX() > 128 && pilotLike != nullptr && row[5]->getRight() < pilotLike->getX() - 44
                 && pw->getY() >= 286 && pw->getBottom() <= 406;
        }
        check ("Rectifier head: PWR, 6L6/EL34, VINT/MDRN, STBY, 5150/RECT, RED/ORNG evenly spaced, no overlaps", ok);
        setParam (p, "rect_power", 0.0f); ed->getHead().syncModelNow();
        const bool dimOff = tb->getAlpha() < 0.6f && rc->getAlpha() < 0.6f && pw->getAlpha() > 0.9f && tb->isEnabled();
        setParam (p, "rect_power", 1.0f); setParam (p, "preamp_out", 1.0f); ed->getHead().syncModelNow();
        const bool dimPo = pw->getAlpha() < 0.6f && tb->getAlpha() < 0.6f;
        setParam (p, "preamp_out", 0.0f); ed->getHead().syncModelNow();
        check ("power switches dim with POWER off (tubes/mode) and in Preamp Out (all three)",
               dimOff && dimPo && tb->getAlpha() > 0.9f && rc->getAlpha() > 0.9f);
    }

    // 4. Model toggle (= preamp_model) swaps to the 5150 faceplate, other params untouched
    if (auto* model = dynamic_cast<jb::gui::ToggleSwitch*> (findById (root, "preamp_model")))
        model->flip();
    check ("Model toggle sets preamp_model = 5150", getParam (p, "preamp_model") > 0.5f);
    check ("faceplate fade starts from Rectifier", ed->getHead().getFaceplateMix() < 0.5f);
    ed->getHead().syncModelNow();
    checkCaptions ("5150", { "RHY PRE/R PRE", "LEAD PRE/L PRE", "LOW", "MID", "HIGH", "RHY POST/R POST", "LEAD POST/L POST",
                             "RESONANCE/RESO", "PRESENCE/PRES" });
    check ("5150 faceplate: 5150 Presence/Resonance shown, Rectifier-only hidden",
           showing (findById (root, "lead_presence")) && showing (findById (root, "lead_resonance"))
               && ! showing (findById (root, "channel")) && ! showing (findById (root, "red_voice")) && ! showing (findById (root, "pre_presence"))
               && ! showing (findById (root, "rect_power")) && ! showing (findById (root, "rect_power_tubes")) && ! showing (findById (root, "rect_mode")));
    {   // 5150 faceplate: no Master, no Input (shared Input Cal stays on the drawer)
        bool all5150 = true;
        for (auto* id : { "m5150_channel", "m5150_bright", "m5150_crunch", "m5150_rhythm_pre", "m5150_lead_pre",
                          "m5150_low", "m5150_mid", "m5150_high", "m5150_rhythm_post", "m5150_lead_post" })
            all5150 = all5150 && showing (findById (root, id));
        check ("5150 faceplate: RHY/LEAD, Bright, Crunch, Pre/Post per channel; no Master or Input knob",
               all5150 && ! showing (findById (root, "master")) && ! showing (findById (root, "pre_gain"))
                   && ! showing (findById (root, "m5150_input_trim")) && showing (findById (root, "input_trim"))
                   && findById (ed->getHead(), "input_trim") == nullptr);
        check ("Bright/Crunch dimmed/disabled on Lead", ! findById (root, "m5150_bright")->isEnabled() && ! findById (root, "m5150_crunch")->isEnabled());
        setParam (p, "m5150_channel", 0.0f);
        ed->getHead().syncModelNow();
        check ("Bright/Crunch enabled on Rhythm", findById (root, "m5150_bright")->isEnabled() && findById (root, "m5150_crunch")->isEnabled());
        setParam (p, "m5150_channel", 1.0f);
        ed->getHead().syncModelNow();
        ed->getDrawer().syncAmpNow(); // the drawer follows the model on its timer
        check ("pedalboard shows the 5150 set (boost, EQ, gate, cab)",
               showing (findById (root, "m5150_od_drive")) && showing (findById (root, "m5150_eq_6k4")) && showing (findById (root, "m5150_gate_threshold"))
                   && showing (findById (root, "m5150_cab_level")) && ! showing (findById (root, "od_drive")) && ! showing (findById (root, "eq_6k4")));
        check ("5150 Presence, Resonance and cab are enabled in Full Amp",
               findById (root, "lead_presence")->isEnabled() && findById (root, "lead_resonance")->isEnabled()
                   && findById (root, "m5150_cab_level")->isEnabled());
        if (auto* po = dynamic_cast<jb::gui::ToggleSwitch*> (findById (root, "preamp_out")))
            po->flip();
        ed->getHead().syncModelNow();
        ed->getDrawer().syncAmpNow();
        check ("Preamp Out greys out 5150 Presence, Resonance and cab",
               getParam (p, "preamp_out") > 0.5f
                   && ! findById (root, "lead_presence")->isEnabled() && ! findById (root, "lead_resonance")->isEnabled()
                   && ! findById (root, "m5150_cab_level")->isEnabled() && ! findById (root, "m5150_cab_enable")->isEnabled());
        setParam (p, "preamp_out", 0.0f);
        ed->getHead().syncModelNow();
        ed->getDrawer().syncAmpNow();
    }
    check ("Rectifier channel/voice retained under 5150", getParam (p, "channel") > 0.5f && getParam (p, "red_voice") < 0.5f);
    setParam (p, "preamp_model", 0.0f);
    ed->getHead().syncModelNow();
    check ("back to Rectifier faceplate", showing (findById (root, "channel")) && ! showing (findById (root, "lead_presence")));
    ed->getDrawer().syncAmpNow();
    check ("pedalboard back on the Rectifier set", showing (findById (root, "od_drive")) && ! showing (findById (root, "m5150_od_drive")));

    // 5. drawer + fixed-aspect scaling
    check ("drawer open by default, pedals visible", ed->isDrawerOpen() && showing (findById (root, "od_drive")) && showing (findById (root, "eq_6k4")));
    const auto openH = ed->getHeight();
    ed->setDrawerOpen (false);
    check ("drawer closed hides pedals and shrinks the window",
           ! showing (findById (root, "od_drive")) && ed->getHeight() < openH && ! p.editorDrawerOpen);
    check ("Input Cal stays visible when the drawer is closed", showing (findById (root, "input_trim")));
    check ("Preamp Out stays visible when the drawer is closed", showing (findById (root, "preamp_out")));
    check ("closed aspect = 1100 x closed design height",
           std::abs ((double) ed->getWidth() / ed->getHeight() - 1100.0 / JuicyboiAudioProcessorEditor::closedHeight) < 0.01);
    ed->setDrawerOpen (true);
    ed->setSize (1650, juce::roundToInt (1650.0 * JuicyboiAudioProcessorEditor::openHeight / 1100.0));
    check ("scaled 1.5x keeps the whole design visible",
           std::abs (root.getTransform().mat00 - 1.5f) < 1e-4f && root.getHeight() == JuicyboiAudioProcessorEditor::openHeight);

    // 6. all 7 EQ bands present on the pedal
    int bands = 0;
    for (auto* id : { "eq_100", "eq_200", "eq_400", "eq_800", "eq_1k6", "eq_3k2", "eq_6k4" })
        bands += showing (findById (root, id)) ? 1 : 0;
    check ("EQ pedal shows all 7 bands + level", bands == 7 && showing (findById (root, "eq_level")));

    // 7. offscreen paint
    ed->setSize (1100, JuicyboiAudioProcessorEditor::openHeight);
    const auto img = ed->createComponentSnapshot (ed->getLocalBounds());
    check ("offscreen snapshot renders", img.isValid() && img.getWidth() == 1100);

    // 8. the editor never touches session state: identical before/after open + resize + close
    {
        JuicyboiAudioProcessor q;
        juce::MemoryBlock before, after;
        q.getStateInformation (before);
        { std::unique_ptr<juce::AudioProcessorEditor> e2 (q.createEditor()); e2->setSize (900, 702); }
        q.getStateInformation (after);
        check ("opening/closing the editor leaves session state identical", before == after);
    }

    // 9. Pedal LEDs (Cory's Apple-Silicon MacBook bug, docs/led-repaint.md): the LED must follow
    //    the parameter with no audio running and no help from the OS's dirty-rect merging.
    {
        JuicyboiAudioProcessor q;
        std::unique_ptr<juce::AudioProcessorEditor> base2 (q.createEditor());
        auto* e = dynamic_cast<JuicyboiAudioProcessorEditor*> (base2.get());
        e->setSize (1100, JuicyboiAudioProcessorEditor::openHeight);
        auto& drawer = e->getDrawer();
        auto& tp = drawer.getTunerPedal();
        auto& gp = drawer.getGatePedal();
        auto sample = [] (juce::Component& c, juce::Point<float> centre, float r)
        {
            const auto area = juce::Rectangle<int> (3, 3).withCentre ((centre + juce::Point<float> (0.0f, r * 0.5f)).roundToInt());
            return c.createComponentSnapshot (area, false, 1.0f).getPixelAt (1, 1);
        };
        auto lit = [] (juce::Colour c) { return std::max ({ c.getRed(), c.getGreen(), c.getBlue() }) > 150; };

        // tuner LED: dark until engaged, red while engaged, dark again when released
        const auto tc = tp.ledCentre();
        check ("tuner LED is dark when the tuner is off", ! lit (sample (tp, tc, 5.0f)) && ! tp.isLedLit());
        setParam (q, "tuner_on", 1.0f);
        tp.refreshNow();
        const auto onPix = sample (tp, tc, 5.0f);
        check ("tuner LED lights red as soon as the tuner is engaged", tp.isLedLit() && lit (onPix) && onPix.getRed() > onPix.getGreen());
        setParam (q, "tuner_on", 0.0f);
        tp.refreshNow();
        check ("tuner LED goes dark again when the tuner is released", ! tp.isLedLit() && ! lit (sample (tp, tc, 5.0f)));
        check ("tuner LED glow lies inside the pedal (whole-pedal repaint covers it)",
               tp.getLocalBounds().toFloat().contains (tp.ledFootprint()));

        // gate LED: lit whenever enabled (no audio has run), green while open; dark when off
        const auto gc = gp.ledCentre;
        check ("gate LED is dark with the gate off", ! lit (sample (gp, gc, 6.0f)));
        setParam (q, "gate_enable", 1.0f);
        drawer.pollLedsNow();
        const auto gOn = sample (gp, gc, 6.0f);
        check ("gate LED lights green when the gate is on (open, audio not running)", lit (gOn) && gOn.getGreen() > gOn.getRed());
        check ("gate pollLed notices the change (shown amount 1)", gp.getShownLed() > 0.99f);
        check ("LED repaint area is the whole pedal and contains the LED glow",
               gp.ledRepaintArea() == gp.getLocalBounds() && gp.getLocalBounds().toFloat().contains (gp.ledFootprint()));
        setParam (q, "gate_enable", 0.0f);
        drawer.pollLedsNow();
        check ("gate LED goes dark when the gate is switched off", ! lit (sample (gp, gc, 6.0f)) && gp.getShownLed() < 0.01f);
    }
    // Rev3.2.1: jagged metal badge lettering and no plugin name on the pedals
    {
        namespace metal = jb::gui::metal;
        const auto word = metal::wordPath ("JUICYBOI");
        const auto wb = word.getBounds();
        check ("metal badge can spell JUICYBOI (and takes lower case)",
               metal::canSpell ("JUICYBOI") && metal::canSpell ("juicyboi") && ! metal::canSpell ("JUICYBOIZ"));
        check ("metal badge path is the same on every call (no shimmer between repaints)",
               metal::wordPath ("JUICYBOI").toString() == word.toString() && metal::wordPath ("juicyboi").toString() == word.toString());
        check ("metal badge is tall and narrow: spikes overshoot above the cap line and below the baseline",
               wb.getY() < -25.0f && wb.getBottom() > 125.0f && wb.getWidth() > 300.0f);
        bool straight = true;
        for (juce::Path::Iterator it (word); it.next();)
            if (it.elementType == juce::Path::Iterator::quadraticTo || it.elementType == juce::Path::Iterator::cubicTo)
                straight = false;
        check ("metal badge outlines are straight segments only (no curves)", straight);

        auto sampleBadge = [] (JuicyboiAudioProcessorEditor& e, float scale)
        {
            return e.getHead().createComponentSnapshot (jb::gui::AmpHead::badgeBounds().toNearestInt(), true, scale);
        };
        const auto a = sampleBadge (*ed, 2.0f), b = sampleBadge (*ed, 2.0f);
        bool same = a.getWidth() == b.getWidth() && a.getHeight() == b.getHeight();
        for (int y = 0; same && y < a.getHeight(); ++y)
            for (int x = 0; same && x < a.getWidth(); ++x)
                same = a.getPixelAt (x, y) == b.getPixelAt (x, y);
        check ("badge paints identically twice", same);
        int bright = 0;
        for (int y = 0; y < a.getHeight(); ++y)
            for (int x = 0; x < a.getWidth(); ++x)
                if (a.getPixelAt (x, y).getBrightness() > 0.6f) ++bright;
        check ("badge shows steel lettering on the dark plate", bright > 800);

        auto& dr = ed->getDrawer();
        const auto contains = [] (const juce::String& s) { return s.containsIgnoreCase ("juicyboi"); };
        check ("no pedal carries the plugin name (BOOST, GEQ-7, GATE, CAB, TUNE)",
               ! contains (dr.getBoostPedal().getTitle()) && ! contains (dr.getEqPedal().getTitle())
               && ! contains (dr.getGatePedal().getTitle()) && ! contains (dr.getCabPedal().getTitle())
               && ! contains (jb::gui::TunerPedal::nameplateText()));
        check ("pedal names are the model names", dr.getEqPedal().getTitle() == "GEQ-7" && dr.getGatePedal().getTitle() == "GATE"
               && dr.getBoostPedal().getTitle() == "BOOST" && jb::gui::TunerPedal::nameplateText() == "TUNE");
        check ("plugin name is unchanged (juicyboi Rev3)", p.getName() == "juicyboi Rev3");
    }
    // Rev3.2.2: HPF / LPF knobs on the CAB panel, both amps, no clipped labels
    {
        auto& drawer = ed->getDrawer();
        auto& cab = drawer.getCabPedal();
        const auto cabBounds = cab.getLocalBounds();
        juce::StringArray caps;
        bool capsInside = true, capsClear = true;
        for (auto& c : cab.captions)
        {
            caps.add (c.text);
            capsInside = capsInside && cabBounds.toFloat().contains (c.area);
        }
        check ("CAB captions include BLEND LEVEL HPF LPF",
               caps.contains ("BLEND") && caps.contains ("LEVEL") && caps.contains ("HPF") && caps.contains ("LPF"));
        check ("CAB captions sit inside the panel", capsInside);

        bool knobsOk = true;
        for (auto* id : { "cab_hpf", "cab_lpf", "cab_mic_blend", "cab_level",
                          "m5150_cab_hpf", "m5150_cab_lpf", "m5150_cab_mic_blend", "m5150_cab_level" })
        {
            auto* c = findById (root, id);
            if (c == nullptr) { std::printf ("  missing %s\n", id); knobsOk = false; continue; }
            const auto r = cab.getLocalArea (c, c->getLocalBounds());
            if (! cabBounds.contains (r))
            {
                std::printf ("  %s bounds %d,%d %dx%d outside cab %d,%d %dx%d\n",
                             id, r.getX(), r.getY(), r.getWidth(), r.getHeight(),
                             cabBounds.getX(), cabBounds.getY(), cabBounds.getWidth(), cabBounds.getHeight());
                knobsOk = false;
            }
            // captions must not cover the knob body (they sit just below)
            for (auto& cap : cab.captions)
                if (cap.area.reduced (2.0f, 1.0f).toNearestInt().intersects (r)
                    && (cap.text == "HPF" || cap.text == "LPF" || cap.text == "BLEND" || cap.text == "LEVEL"))
                {
                    // A 1-2 px kiss at the bottom of the knob is ok; a real overlap is not.
                    const auto hit = cap.area.toNearestInt().getIntersection (r);
                    if (hit.getHeight() > 3)
                    {
                        std::printf ("  %s overlaps caption %s (%dx%d)\n",
                                     id, cap.text.toRawUTF8(), hit.getWidth(), hit.getHeight());
                        capsClear = false;
                    }
                }
        }
        check ("HPF/LPF (and Blend/Level) knobs sit inside the CAB panel, both amps", knobsOk);
        check ("CAB captions do not cover the knobs", capsClear);

        // IR drop zones stay inside the panel and below the LPF row
        bool irsOk = true;
        for (auto* id : { "ir_a", "ir_b", "m5150_ir_a", "m5150_ir_b" })
        {
            auto* c = findById (root, id);
            if (c == nullptr) { irsOk = false; continue; }
            const auto r = cab.getLocalArea (c, c->getLocalBounds());
            irsOk = irsOk && cabBounds.contains (r) && r.getY() > 170;
        }
        check ("IR A/B drop zones remain inside the CAB panel under the filters", irsOk);
    }
    // Rev3.3: slim PITCH pedal between TUNE and BOOST, every control fits legibly
    {
        auto& drawer = ed->getDrawer();
        ed->setDrawerOpen (true);
        auto& pp = drawer.getPitchPedal();
        const auto tb = drawer.getTunerPedal().getBounds(), pb = pp.getBounds(), bb = drawer.getBoostPedal().getBounds();
        check ("PITCH sits between TUNE and BOOST and is slim (no wider than TUNE)",
               tb.getRight() < pb.getX() && pb.getRight() < bb.getX() && pb.getWidth() <= tb.getWidth());
        check ("PITCH is named PITCH (no plugin name on it)", pp.getTitle() == "PITCH" && ! pp.getTitle().containsIgnoreCase ("juicyboi"));
        // all pedals inside the drawer walls, none overlapping
        std::vector<juce::Rectangle<int>> all { tb, pb, bb, drawer.getEqPedal().getBounds(), drawer.getGatePedal().getBounds(), drawer.getCabPedal().getBounds() };
        bool board = true;
        for (size_t i = 0; i < all.size(); ++i)
        {
            board = board && all[i].getX() >= 26 && all[i].getRight() <= jb::gui::Pedalboard::designWidth - 26;
            for (size_t j = i + 1; j < all.size(); ++j) board = board && ! all[i].intersects (all[j]);
        }
        check ("six pedals fit inside the drawer walls without overlapping", board);

        bool inside = true, apart = true, textFits = true, capsClear = true;
        const auto local = pp.getLocalBounds().reduced (4);
        for (int amp = 0; amp < 2; ++amp)
        {
            setParam (p, "preamp_model", (float) amp);
            drawer.syncAmpNow();
            std::vector<juce::Rectangle<int>> rs;
            for (int i = 0; i < 4; ++i) rs.push_back (drawer.getPitchKnob (amp, i).getBounds());
            for (int i = 0; i < 4; ++i) rs.push_back (drawer.getPitchMode (amp, i).getBounds());
            rs.push_back (drawer.getPitchSwitch (amp).getBounds());
            for (size_t i = 0; i < rs.size(); ++i)
            {
                inside = inside && local.contains (rs[i]);
                for (size_t j = i + 1; j < rs.size(); ++j) apart = apart && ! rs[i].intersects (rs[j]);
                for (auto& cap : pp.captions)
                    if (cap.area.toNearestInt().getIntersection (rs[i]).getHeight() > 3) capsClear = false;
            }
            const auto led = juce::Rectangle<float> (12.0f, 12.0f).withCentre (pp.ledCentre).toNearestInt();
            apart = apart && ! led.intersects (drawer.getPitchSwitch (amp).getBounds());
            for (int i = 0; i < 4; ++i)
            {
                auto& m = drawer.getPitchMode (amp, i);
                textFits = textFits && juce::GlyphArrangement::getStringWidth (jb::gui::uiFont (8.5f), m.getLabel()) <= (float) m.getWidth() - 12.0f;
            }
        }
        drawer.syncPitchReadouts();
        juce::StringArray caps;
        for (auto& cap : pp.captions)
        {
            caps.add (cap.text);
            textFits = textFits && juce::GlyphArrangement::getStringWidth (jb::gui::uiFont (cap.size), cap.text) <= cap.area.getWidth();
            inside = inside && local.toFloat().contains (cap.area);
        }
        check ("PITCH: SHIFT DETUNE MIX SWEEP knobs, 4 mode buttons and footswitch inside the slim pedal, both amps", inside);
        check ("PITCH: no control overlaps another (or the LED)", apart);
        check ("PITCH: captions / value readouts never cover a control", capsClear);
        check ("PITCH: every label and readout fits its slot (\"+12 st\", \"WHAM\" ...)",
               textFits && caps.contains ("SHIFT") && caps.contains ("DETUNE") && caps.contains ("MIX") && caps.contains ("SWEEP") && caps.contains ("+12 st"));

        // mode buttons and footswitch are bound to the active amp's parameters
        setParam (p, "preamp_model", 0.0f);
        drawer.syncAmpNow();
        auto& wham = drawer.getPitchMode (0, 0);
        const bool before = p.apvts.getRawParameterValue ("pitch_whammy")->load() > 0.5f;
        wham.flip();
        const bool after = p.apvts.getRawParameterValue ("pitch_whammy")->load() > 0.5f;
        wham.flip();
        setParam (p, "pitch_on", 1.0f);
        drawer.pollLedsNow();
        const bool lit = pp.getShownLed() > 0.5f;
        setParam (p, "pitch_on", 0.0f);
        drawer.pollLedsNow();
        const bool dark = pp.getShownLed() < 0.5f;
        check ("PITCH mode button toggles its parameter; LED follows pitch_on", before != after && lit && dark
               && drawer.getPitchMode (1, 0).getComponentID() == "m5150_pitch_whammy");
    }

    // Rev3.3.1 / Rev3.3.2: brushed black-metal panels (3.3.2 is more textured)
    {
        namespace bm = jb::gui::brushed;
        auto lum = [] (juce::Colour c) { return 0.299f * c.getFloatRed() + 0.587f * c.getFloatGreen() + 0.114f * c.getFloatBlue(); };
        const juce::Rectangle<float> size (0.0f, 0.0f, 136.0f, 282.0f);
        const auto a = bm::render (size, 8.0f, bm::charcoal (303), 2.0f);
        const auto b = bm::render (size, 8.0f, bm::charcoal (303), 2.0f);
        bool same = a.getWidth() == b.getWidth() && a.getHeight() == b.getHeight();
        for (int y = 0; same && y < a.getHeight(); ++y)
            for (int x = 0; same && x < a.getWidth(); ++x)
                same = a.getPixelAt (x, y) == b.getPixelAt (x, y);
        check ("brushed metal: same seed renders pixel-identical images", same);
        const auto c = bm::render (size, 8.0f, bm::charcoal (101), 2.0f);
        bool differs = false;
        for (int y = 0; ! differs && y < c.getHeight(); y += 7)
            for (int x = 0; ! differs && x < c.getWidth(); x += 5)
                differs = c.getPixelAt (x, y) != a.getPixelAt (x, y);
        check ("brushed metal: a different seed gives a different grain", differs);

        // scale stable: the 1x and 2x renders have the same average brightness (grain is a function of design position)
        auto meanLum = [&] (const juce::Image& im)
        {
            double sum = 0.0; int n = 0;
            const auto pad = (int) (bm::shadowPad * (float) im.getWidth() / (size.getWidth() + 2.0f * bm::shadowPad));
            for (int y = pad + im.getHeight() / 6; y < im.getHeight() - pad - im.getHeight() / 6; ++y)
                for (int x = pad + im.getWidth() / 6; x < im.getWidth() - pad - im.getWidth() / 6; ++x)
                { sum += lum (im.getPixelAt (x, y)); ++n; }
            return (float) (sum / juce::jmax (1, n));
        };
        const auto m1 = meanLum (bm::render (size, 8.0f, bm::charcoal (303), 1.0f)), m2 = meanLum (a), m3 = meanLum (bm::render (size, 8.0f, bm::charcoal (303), 3.0f));
        std::printf ("  mean luminance of the panel body: 1x %.3f  2x %.3f  3x %.3f\n", m1, m2, m3);
        check ("brushed metal: same brightness at 1x, 2x and 3x (crisper, not different)", std::abs (m1 - m2) < 0.012f && std::abs (m3 - m2) < 0.012f);
        check ("brushed metal: charcoal mid-range, never pure black, still darker than mid-grey",
               m2 > 0.22f && m2 < 0.42f && m2 > lum (juce::Colour (0xff0b0b0b)) + 0.10f);
        // anisotropic: neighbouring pixels along a row match far better than down a column
        double dRow = 0.0, dCol = 0.0; int n = 0;
        for (int y = a.getHeight() / 3; y < a.getHeight() * 2 / 3; ++y)
            for (int x = a.getWidth() / 3; x < a.getWidth() * 2 / 3; ++x)
            {
                dRow += std::abs (lum (a.getPixelAt (x, y)) - lum (a.getPixelAt (x + 1, y)));
                dCol += std::abs (lum (a.getPixelAt (x, y)) - lum (a.getPixelAt (x, y + 1)));
                ++n;
            }
        std::printf ("  neighbour difference along the grain %.5f, across it %.5f\n", dRow / n, dCol / n);
        check ("brushed metal: grain is horizontal (less variation along a row than across rows)", dRow * 2.0 < dCol);
        // Rev3.3.2: across-row variation was ~0.020 in 3.3.1; it should be clearly stronger now
        check ("brushed metal: grain contrast is clearly stronger than Rev3.3.1", dCol / n > 0.032);
        // bevel: lighter at the top edge, darker at the bottom edge than the body just inside
        const int pad2 = juce::roundToInt (bm::shadowPad * 2.0f), cx = a.getWidth() / 2;
        const float topEdge = lum (a.getPixelAt (cx, pad2 + 1)), topIn = lum (a.getPixelAt (cx, pad2 + 12));
        const float botEdge = lum (a.getPixelAt (cx, a.getHeight() - pad2 - 2)), botIn = lum (a.getPixelAt (cx, a.getHeight() - pad2 - 14));
        std::printf ("  edge/body luminance: top %.3f/%.3f  bottom %.3f/%.3f\n", topEdge, topIn, botEdge, botIn);
        check ("brushed metal: lighter bevel on the top edge, darker on the bottom edge", topEdge > topIn && botEdge < botIn);
        check ("brushed metal: a soft drop shadow outside the panel (transparent far away)",
               a.getPixelAt (cx, a.getHeight() - pad2 + 4).getAlpha() > 10 && a.getPixelAt (cx, a.getHeight() - pad2 + 4).getAlpha() < 200
               && a.getPixelAt (0, 0).getAlpha() == 0);

        // cache: one image per size/scale, reused, bounded
        bm::clearCache();
        {
            juce::Image img (juce::Image::ARGB, 300, 300, true);
            juce::Graphics g (img);
            bm::paintPanel (g, size.withPosition (20.0f, 10.0f), 8.0f, bm::charcoal (303));
            bm::paintPanel (g, size.withPosition (50.0f, 10.0f), 8.0f, bm::charcoal (303));
            check ("brushed metal: repaints at another position reuse the cached image", bm::getCacheSize() == 1);
            for (int i = 0; i < 60; ++i)
                bm::paintPanel (g, juce::Rectangle<float> (0.0f, 0.0f, 40.0f + (float) i, 30.0f), 4.0f, bm::charcoal (1));
            check ("brushed metal: the cache is bounded", bm::getCacheSize() <= 24);
        }

        // the editor really paints it: panel body is lighter than the surround, text stays legible
        setParam (p, "preamp_model", 0.0f);
        ed->getHead().syncModelNow();
        const auto head = ed->getHead().createComponentSnapshot (ed->getHead().getLocalBounds(), true, 2.0f);
        const auto sampleLum = [&] (int dx, int dy) { return lum (head.getPixelAt (dx * 2, dy * 2)); };
        float panelMean = 0.0f; int pn = 0;
        for (int x = 760; x < 774; x += 2) for (int y = 300; y < 312; y += 2) { panelMean += sampleLum (x, y); ++pn; }
        panelMean /= (float) pn;
        check ("brushed metal: the amp control panel paints lighter than the old 0x1a1a1a..0x070707 black", panelMean > 0.16f);
        // WCAG relative luminance (linear light) contrast of the cream label text on the panel
        auto rel = [] (juce::Colour c)
        {
            auto lin = [] (float v) { return v <= 0.03928f ? v / 12.92f : std::pow ((v + 0.055f) / 1.055f, 2.4f); };
            return 0.2126f * lin (c.getFloatRed()) + 0.7152f * lin (c.getFloatGreen()) + 0.0722f * lin (c.getFloatBlue());
        };
        float worst = 1.0e9f, brightest = 0.0f;
        for (int x = 760; x < 774; x += 2)
            for (int y = 300; y < 312; y += 2)
                brightest = juce::jmax (brightest, rel (head.getPixelAt (x * 2, y * 2)));
        worst = (rel (jb::gui::colours::creme) + 0.05f) / (brightest + 0.05f);
        std::printf ("  cream label vs the brightest panel pixel: %.2f : 1\n", worst);
        check ("brushed metal: cream label contrast against the brightest panel grain stays at or above 4.5:1 (WCAG AA)", worst >= 4.5f);

        // Rev3.3.2: the 5150-inspired panel uses the same finish (seed 77) and must be
        // as textured as the Rectifier (seed 33), not flatter, with the same contrast floor.
        struct PanelStats { float mean, std, mn, mx; };
        auto statsOf = [&] (unsigned seed) -> PanelStats
        {
            const juce::Rectangle<float> amp (0.0f, 0.0f, 1032.0f, 120.0f);
            const auto im = bm::render (amp, 5.0f, bm::charcoal (seed), 2.0f);
            const auto pad = (int) (bm::shadowPad * (float) im.getWidth() / (1032.0f + 2.0f * bm::shadowPad));
            double sum = 0.0, sum2 = 0.0; int k = 0; float mn = 1.0f, mx = 0.0f;
            for (int y = pad + 20; y < im.getHeight() - pad - 20; ++y)
                for (int x = pad + 40; x < im.getWidth() - pad - 40; x += 2)
                {
                    const float L = lum (im.getPixelAt (x, y));
                    sum += L; sum2 += (double) L * L; mn = juce::jmin (mn, L); mx = juce::jmax (mx, L); ++k;
                }
            const float mean = (float) (sum / juce::jmax (1, k));
            const float var = (float) (sum2 / juce::jmax (1, k)) - mean * mean;
            return { mean, std::sqrt (juce::jmax (0.0f, var)), mn, mx };
        };
        const auto rec = statsOf (33), lead = statsOf (77);
        std::printf ("  Rectifier seed 33: mean %.3f  std %.3f  range %.3f..%.3f\n", rec.mean, rec.std, rec.mn, rec.mx);
        std::printf ("  5150 seed 77:      mean %.3f  std %.3f  range %.3f..%.3f\n", lead.mean, lead.std, lead.mn, lead.mx);
        check ("brushed metal: both amp panels have a wide grain range (coarse streaks + scratches)",
               (rec.mx - rec.mn) > 0.10f && (lead.mx - lead.mn) > 0.10f && rec.std > 0.025f && lead.std > 0.025f);
        check ("brushed metal: the 5150 panel is as textured as the Rectifier (same finish, similar contrast)",
               std::abs (rec.std - lead.std) / juce::jmax (rec.std, lead.std) < 0.25f && std::abs (rec.mean - lead.mean) < 0.03f);

        setParam (p, "preamp_model", 1.0f);
        ed->getHead().syncModelNow();
        const auto head5150 = ed->getHead().createComponentSnapshot (ed->getHead().getLocalBounds(), true, 2.0f);
        float bright5150 = 0.0f, mean5150 = 0.0f; int n5150 = 0;
        for (int x = 760; x < 774; x += 2)
            for (int y = 300; y < 312; y += 2)
            {
                const auto c = head5150.getPixelAt (x * 2, y * 2);
                bright5150 = juce::jmax (bright5150, rel (c));
                mean5150 += lum (c); ++n5150;
            }
        mean5150 /= (float) juce::jmax (1, n5150);
        const float contrast5150 = (rel (jb::gui::colours::creme) + 0.05f) / (bright5150 + 0.05f);
        std::printf ("  5150 painted panel mean %.3f, cream contrast %.2f : 1\n", mean5150, contrast5150);
        check ("brushed metal: the 5150 control panel paints the same charcoal finish", mean5150 > 0.16f);
        check ("brushed metal: cream label contrast on the 5150 panel stays at or above 4.5:1 (WCAG AA)", contrast5150 >= 4.5f);

        // Rev3.3.3: body pixels stay at or above #2a2c30 so Retina/P3 cannot crush them
        const float floorL = lum (juce::Colour (0xff2a2c30));
        float minBody = 1.0f;
        const auto bodyImg = bm::render (size, 8.0f, bm::charcoal (303), 2.0f);
        const auto padB = (int) (bm::shadowPad * (float) bodyImg.getWidth() / (size.getWidth() + 2.0f * bm::shadowPad));
        for (int y = padB + 16; y < bodyImg.getHeight() - padB - 16; ++y)
            for (int x = padB + 16; x < bodyImg.getWidth() - padB - 16; x += 2)
                minBody = juce::jmin (minBody, lum (bodyImg.getPixelAt (x, y)));
        std::printf ("  darkest body pixel luma %.3f (floor #2a2c30 = %.3f)\n", minBody, floorL);
        check ("brushed metal: no body pixel is darker than #2a2c30", minBody + 0.002f >= floorL);
    }

    // Rev3.3.3: hexagonal perforated mesh on the 5150 grille; Rectifier stays basketweave
    {
        namespace hx = jb::gui::hexmesh;
        const juce::Rectangle<float> sz (0.0f, 0.0f, 240.0f, 160.0f);
        const auto a = hx::render (sz, 2.0f), b = hx::render (sz, 2.0f);
        bool same = a.getWidth() == b.getWidth() && a.getHeight() == b.getHeight();
        for (int y = 0; same && y < a.getHeight(); ++y)
            for (int x = 0; same && x < a.getWidth(); ++x)
                same = a.getPixelAt (x, y) == b.getPixelAt (x, y);
        check ("hex mesh: same seed renders pixel-identical images", same);

        // Hole width along a row of centres, in design units, should be ~8-10
        const float scale = 2.0f;
        // walk several scanlines near the first few rows and find typical dark runs
        auto luma = [] (juce::Colour c) { return 0.299f * c.getFloatRed() + 0.587f * c.getFloatGreen() + 0.114f * c.getFloatBlue(); };
        const float holeL = luma (juce::Colour (0xff2a2c30));   // cavities are darker than the floor
        std::vector<float> runs;
        for (int row = 2; row <= 6; ++row)
        {
            const int y = juce::roundToInt (((float) row * (hx::holeSize + hx::webWidth) * 0.8660254f) * scale);
            if (y < 0 || y >= a.getHeight()) continue;
            int run = 0;
            for (int x = 0; x < a.getWidth(); ++x)
            {
                const bool hole = luma (a.getPixelAt (x, y)) < holeL;
                if (hole) ++run;
                else if (run > 0)
                {
                    runs.push_back ((float) run / scale);
                    run = 0;
                }
            }
        }
        float med = 0.0f;
        if (! runs.empty())
        {
            std::sort (runs.begin(), runs.end());
            med = runs[runs.size() / 2];
        }
        std::printf ("  hex hole flat width (median of %d runs) %.2f design units\n", (int) runs.size(), med);
        check ("hex mesh: holes are about 8-10 design units across (tight honeycomb)",
               med >= 7.5f && med <= 10.5f && runs.size() >= 8);

        // Webbing is clearly lighter than the cavity
        double holeSum = 0, webSum = 0; int hn = 0, wn = 0;
        for (int y = a.getHeight() / 4; y < a.getHeight() * 3 / 4; y += 2)
            for (int x = a.getWidth() / 4; x < a.getWidth() * 3 / 4; x += 2)
            {
                const float L = luma (a.getPixelAt (x, y));
                if (L < holeL) { holeSum += L; ++hn; }
                else           { webSum  += L; ++wn; }
            }
        const float holeMean = (float) (holeSum / juce::jmax (1, hn)), webMean = (float) (webSum / juce::jmax (1, wn));
        std::printf ("  hex cavity mean %.3f, webbing mean %.3f (n hole %d web %d)\n", holeMean, webMean, hn, wn);
        check ("hex mesh: dark cavities behind the holes, lighter metal webbing",
               hn > 50 && wn > 50 && webMean > holeMean + 0.08f);

        // 1x and 2x have similar average brightness (pattern is a function of design position)
        auto meanLum = [&] (const juce::Image& im)
        {
            double sum = 0.0; int n = 0;
            for (int y = im.getHeight() / 6; y < im.getHeight() * 5 / 6; y += 2)
                for (int x = im.getWidth() / 6; x < im.getWidth() * 5 / 6; x += 2)
                { sum += luma (im.getPixelAt (x, y)); ++n; }
            return (float) (sum / juce::jmax (1, n));
        };
        const auto m1 = meanLum (hx::render (sz, 1.0f)), m2 = meanLum (a), m3 = meanLum (hx::render (sz, 3.0f));
        std::printf ("  hex mesh mean luminance: 1x %.3f  2x %.3f  3x %.3f\n", m1, m2, m3);
        check ("hex mesh: same brightness at 1x, 2x and 3x (crisper, not different)",
               std::abs (m1 - m2) < 0.02f && std::abs (m3 - m2) < 0.02f);

        hx::clearCache();
        {
            juce::Image img (juce::Image::ARGB, 400, 300, true);
            juce::Graphics g (img);
            hx::paint (g, sz.withPosition (10.0f, 8.0f));
            hx::paint (g, sz.withPosition (20.0f, 8.0f));
            check ("hex mesh: repaints at another position reuse the cached image", hx::getCacheSize() == 1);
        }

        // The 5150 faceplate actually paints the mesh; the Rectifier stays warm basketweave
        auto grilleMean = [&] (bool lead) -> float
        {
            setParam (p, "preamp_model", lead ? 1.0f : 0.0f);
            ed->getHead().syncModelNow();
            const auto snap = ed->getHead().createComponentSnapshot (ed->getHead().getLocalBounds(), true, 2.0f);
            // a patch on the grille, well away from the badge (centred ~550, 144)
            double sum = 0.0; int n = 0;
            for (int y = 70; y < 110; y += 2)
                for (int x = 100; x < 180; x += 2)
                { sum += luma (snap.getPixelAt (x * 2, y * 2)); ++n; }
            return (float) (sum / juce::jmax (1, n));
        };
        const float rectL = grilleMean (false), leadL = grilleMean (true);
        std::printf ("  grille patch mean: Rectifier %.3f, 5150 %.3f\n", rectL, leadL);
        check ("5150 grille is the dark hex mesh, not the Rectifier's blonde basketweave",
               rectL > 0.35f && leadL < 0.28f);

        // Badge still sits on top of the 5150 mesh (steel lettering is bright)
        setParam (p, "preamp_model", 1.0f);
        ed->getHead().syncModelNow();
        const auto badge = ed->getHead().createComponentSnapshot (jb::gui::AmpHead::badgeBounds().toNearestInt(), true, 3.0f);
        int bright = 0;
        for (int y = 0; y < badge.getHeight(); y += 3)
            for (int x = 0; x < badge.getWidth(); x += 3)
                if (luma (badge.getPixelAt (x, y)) > 0.45f) ++bright;
        check ("5150 grille keeps the jagged metal badge on top of the mesh", bright > 400);
    }
    return failures;
}
