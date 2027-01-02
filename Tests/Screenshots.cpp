// Offscreen editor screenshots (no window): juicyboi_screenshots <dir> [scale]
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "dsp/CabSim.h"
#include "gui/BrushedMetal.h"
#include "gui/HexMesh.h"
#include "dsp/Filters.h"
#include <cmath>
#include <complex>
#include <functional>
#include <cstdio>

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    const juce::File dir (argc > 1 ? juce::File::getCurrentWorkingDirectory().getChildFile (juce::String (argv[1]))
                                   : juce::File::getCurrentWorkingDirectory());
    const float scale = argc > 2 ? juce::String (argv[2]).getFloatValue() : 1.0f;
    const juce::String suffix = std::abs (scale - 1.0f) > 1.0e-6f ? "@" + juce::String (scale, 1) + "x" : juce::String();
    dir.createDirectory();

    auto shoot = [&] (JuicyboiAudioProcessorEditor& ed, const juce::String& name)
    {
        const auto img = ed.createComponentSnapshot (ed.getLocalBounds(), true, scale);
        const auto f = dir.getChildFile (name + suffix + ".png");
        f.deleteFile();
        juce::FileOutputStream os (f);
        juce::PNGImageFormat png;
        const bool ok = os.openedOk() && png.writeImageToStream (img, os);
        std::printf ("%s %dx%d %s\n", f.getFullPathName().toRawUTF8(), img.getWidth(), img.getHeight(), ok ? "ok" : "FAIL");
    };
    auto set = [] (JuicyboiAudioProcessor& p, const char* id, float v)
    {
        auto* prm = p.apvts.getParameter (id);
        prm->setValueNotifyingHost (prm->convertTo0to1 (v));
    };

    JuicyboiAudioProcessor p;
    set (p, "od_enable", 1.0f);
    set (p, "eq_enable", 1.0f);
    set (p, "cab_enable", 1.0f);
    const std::pair<const char*, float> eq[] = { { "eq_100", 3.0f }, { "eq_200", 1.0f }, { "eq_400", -2.0f }, { "eq_800", -4.0f },
                                                 { "eq_1k6", 1.5f }, { "eq_3k2", 4.0f }, { "eq_6k4", -3.0f } };
    for (auto& [id, v] : eq)
        set (p, id, v);
    std::unique_ptr<juce::AudioProcessorEditor> base (p.createEditor());
    auto& ed = dynamic_cast<JuicyboiAudioProcessorEditor&> (*base);

    ed.setDrawerOpen (false);
    ed.getHead().syncModelNow();
    shoot (ed, "rev2.4-rectifier");

    set (p, "preamp_model", 1.0f);
    set (p, "lead_presence", 5.0f);
    set (p, "lead_resonance", 4.0f);
    set (p, "m5150_gate_enable", 1.0f); // the 5150 has its own pedalboard settings (Rev2.4)
    ed.getHead().syncModelNow();
    ed.getDrawer().syncAmpNow();
    shoot (ed, "rev2.4-5150-lead");

    set (p, "m5150_channel", 0.0f);
    set (p, "m5150_crunch", 1.0f);
    ed.getHead().syncModelNow();
    shoot (ed, "rev2.4-5150-rhythm-crunch");
    set (p, "m5150_channel", 1.0f);
    ed.getHead().syncModelNow();

    ed.setDrawerOpen (true);
    shoot (ed, "rev2.4-5150-drawer-open");

    set (p, "preamp_out", 1.0f);
    ed.getHead().syncModelNow();
    ed.getDrawer().syncAmpNow();
    shoot (ed, "preamp-out-5150-drawer-open");
    set (p, "preamp_out", 0.0f);
    ed.getHead().syncModelNow();
    ed.getDrawer().syncAmpNow();

    set (p, "preamp_model", 0.0f);
    ed.getHead().syncModelNow();
    ed.getDrawer().syncAmpNow();
    shoot (ed, "rev2.4-rectifier-drawer-open");

    // Rev3.2: tuner pedal (preview readings; the live display needs audio) and GEQ-7
    auto shootPart = [&] (juce::Component& c, juce::Rectangle<int> area, const juce::String& name, float sc)
    {
        const auto img = c.createComponentSnapshot (area, true, sc);
        const auto f = dir.getChildFile (name + ".png");
        f.deleteFile();
        juce::FileOutputStream os (f);
        juce::PNGImageFormat png;
        const bool ok = os.openedOk() && png.writeImageToStream (img, os);
        std::printf ("%s %dx%d %s\n", f.getFullPathName().toRawUTF8(), img.getWidth(), img.getHeight(), ok ? "ok" : "FAIL");
    };
    auto& drawer = ed.getDrawer();
    auto& tp = drawer.getTunerPedal();
    const auto tb = tp.getBounds();
    const auto eqRect = drawer.getEqPedal().getBounds().expanded (6);
    const auto tunerRect = tb.expanded (6);
    auto reading = [] (int note, double cents)
    {
        jb::dsp::Tuner::Display d;
        d.hasPitch = true; d.midiNote = note; d.cents = cents;
        d.hz = 440.0 * std::pow (2.0, (note - 69 + cents / 100.0) / 12.0); d.rawHz = d.hz;
        return d;
    };

    set (p, "tuner_on", 1.0f);
    tp.previewDisplay = reading (40, 0.4);           // E2 in tune
    tp.refreshNow();
    shoot (ed, "rev3.2-editor-tuner-on");
    shootPart (drawer, tunerRect, "rev3.2-tuner-E2-in-tune", 3.0f);
    tp.previewDisplay = reading (45, -17.0);          // A2 flat
    tp.refreshNow();
    shootPart (drawer, tunerRect, "rev3.2-tuner-A2-flat", 3.0f);
    tp.previewDisplay = reading (61, 31.0);           // C#4 sharp
    tp.refreshNow();
    shootPart (drawer, tunerRect, "rev3.2-tuner-Csharp4-sharp", 3.0f);
    tp.previewDisplay = jb::dsp::Tuner::Display {};   // no signal
    tp.refreshNow();
    shootPart (drawer, tunerRect, "rev3.2-tuner-no-signal", 3.0f);
    set (p, "tuner_on", 0.0f);
    tp.previewDisplay.reset();
    tp.refreshNow();
    shootPart (drawer, tunerRect, "rev3.2-tuner-off", 3.0f);
    shootPart (drawer, eqRect, "rev3.2-geq7", 3.0f);
    shoot (ed, "rev3.2-editor-drawer-open");
    // Rev3.2.1: jagged metal amp badge close-ups (6x), full UI and the pedalboard (no "juicyboi" on any pedal)
    {
        const auto badge = jb::gui::AmpHead::badgeBounds().expanded (10.0f).toNearestInt();
        set (p, "tuner_on", 0.0f);
        ed.setDrawerOpen (false);
        set (p, "preamp_model", 0.0f);
        ed.getHead().syncModelNow();
        shootPart (ed.getHead(), badge, "rev3.2.1-badge-rectifier", 6.0f);
        shoot (ed, "rev3.2.1-editor-rectifier");
        set (p, "preamp_model", 1.0f);
        ed.getHead().syncModelNow();
        shootPart (ed.getHead(), badge, "rev3.2.1-badge-5150", 6.0f);
        shoot (ed, "rev3.2.1-editor-5150");
        ed.setDrawerOpen (true);
        ed.getDrawer().syncAmpNow();
        shoot (ed, "rev3.2.1-editor-5150-drawer-open");
        shootPart (drawer, drawer.getLocalBounds(), "rev3.2.1-pedalboard-5150", 2.0f);
        set (p, "preamp_model", 0.0f);
        ed.getHead().syncModelNow();
        ed.getDrawer().syncAmpNow();
        shoot (ed, "rev3.2.1-editor-rectifier-drawer-open");
        shootPart (drawer, drawer.getLocalBounds(), "rev3.2.1-pedalboard-rectifier", 2.0f);
        set (p, "tuner_on", 1.0f);
        tp.previewDisplay = reading (40, 0.4);
        tp.refreshNow();
        shootPart (drawer, tunerRect, "rev3.2.1-tuner-on", 4.0f);
        set (p, "tuner_on", 0.0f);
        tp.previewDisplay.reset();
        tp.refreshNow();
        shootPart (drawer, tunerRect, "rev3.2.1-tuner-off", 4.0f);
        shootPart (drawer, eqRect, "rev3.2.1-geq7", 4.0f);
    }
    // Rev3.2.2: cab HPF / LPF knobs (set away from the bypass ends so they read)
    {
        set (p, "tuner_on", 0.0f);
        tp.previewDisplay.reset();
        tp.refreshNow();
        set (p, "cab_enable", 1.0f);
        set (p, "cab_hpf", 80.0f);
        set (p, "cab_lpf", 5000.0f);
        set (p, "preamp_model", 0.0f);
        ed.setDrawerOpen (true);
        ed.getHead().syncModelNow();
        ed.getDrawer().syncAmpNow();
        const auto cabRect = drawer.getCabPedal().getBounds().expanded (8);
        shootPart (drawer, cabRect, "rev3.2.2-cab-hpf-lpf", 4.0f);
        shootPart (drawer, drawer.getLocalBounds(), "rev3.2.2-pedalboard-rectifier", 2.0f);
        shoot (ed, "rev3.2.2-editor-rectifier-drawer-open");
        set (p, "preamp_model", 1.0f);
        set (p, "m5150_cab_enable", 1.0f);
        set (p, "m5150_cab_hpf", 80.0f);
        set (p, "m5150_cab_lpf", 5000.0f);
        ed.getHead().syncModelNow();
        ed.getDrawer().syncAmpNow();
        shootPart (drawer, cabRect, "rev3.2.2-cab-hpf-lpf-5150", 4.0f);
        shootPart (drawer, drawer.getLocalBounds(), "rev3.2.2-pedalboard-5150", 2.0f);
        shoot (ed, "rev3.2.2-editor-5150-drawer-open");
        set (p, "preamp_model", 0.0f);
        ed.getHead().syncModelNow();
        ed.getDrawer().syncAmpNow();
    }
    // Rev3.3: slim PITCH pedal between TUNE and BOOST (pedalboard + close-ups)
    {
        set (p, "tuner_on", 0.0f);
        tp.previewDisplay.reset();
        tp.refreshNow();
        set (p, "preamp_model", 0.0f);
        set (p, "pitch_on", 1.0f);
        set (p, "pitch_shift", -2.0f);   // drop a whole step (Transpose, the default mode)
        ed.setDrawerOpen (true);
        ed.getHead().syncModelNow();
        drawer.syncAmpNow();
        drawer.syncPitchReadouts();
        drawer.pollLedsNow();
        const auto pitchRect = drawer.getPitchPedal().getBounds().expanded (6);
        shootPart (drawer, pitchRect, "rev3.3-pitch-closeup-transpose-drop", 4.0f);
        shootPart (drawer, drawer.getLocalBounds(), "rev3.3-pedalboard-rectifier", 2.0f);
        shoot (ed, "rev3.3-editor-rectifier-drawer-open");
        // every mode on: Whammy at half sweep, Harmony 60 %, Poly
        set (p, "pitch_shift", 12.0f);
        set (p, "pitch_detune", 7.0f);
        set (p, "pitch_whammy", 1.0f);
        set (p, "pitch_sweep", 0.5f);
        set (p, "pitch_harmony", 1.0f);
        set (p, "pitch_mix", 60.0f);
        set (p, "pitch_poly", 1.0f);
        drawer.syncPitchReadouts();
        drawer.pollLedsNow();
        shootPart (drawer, pitchRect, "rev3.3-pitch-closeup-all-modes", 4.0f);
        // pedal off (true bypass): LED dark
        set (p, "pitch_on", 0.0f);
        drawer.pollLedsNow();
        shootPart (drawer, pitchRect, "rev3.3-pitch-closeup-off", 4.0f);
        // the 5150 has its own PITCH settings
        set (p, "preamp_model", 1.0f);
        set (p, "m5150_pitch_on", 1.0f);
        set (p, "m5150_pitch_whammy", 1.0f);
        set (p, "m5150_pitch_transpose", 0.0f);
        set (p, "m5150_pitch_sweep", 0.8f);
        ed.getHead().syncModelNow();
        drawer.syncAmpNow();
        drawer.syncPitchReadouts();
        drawer.pollLedsNow();
        shootPart (drawer, pitchRect, "rev3.3-pitch-closeup-5150-whammy", 4.0f);
        shootPart (drawer, drawer.getLocalBounds(), "rev3.3-pedalboard-5150", 2.0f);
        shoot (ed, "rev3.3-editor-5150-drawer-open");
        set (p, "preamp_model", 0.0f);
        ed.getHead().syncModelNow();
        drawer.syncAmpNow();
    }
    // Rev3.3.1: brushed black-metal panels (amp panel, GATE, CAB, TUNE) at close range
    {
        set (p, "tuner_on", 0.0f);
        tp.previewDisplay.reset();
        tp.refreshNow();
        set (p, "pitch_on", 0.0f);
        set (p, "preamp_model", 0.0f);
        ed.setDrawerOpen (true);
        ed.getHead().syncModelNow();
        drawer.syncAmpNow();
        drawer.pollLedsNow();
        const juce::Rectangle<int> panelLeft (30, 282, 330, 128), panelRight (700, 282, 372, 128);
        shootPart (ed.getHead(), panelLeft, "rev3.3.1-closeup-rectifier-panel-left", 5.0f);
        shootPart (ed.getHead(), panelRight, "rev3.3.1-closeup-rectifier-panel-right", 5.0f);
        shootPart (drawer, drawer.getGatePedal().getBounds().expanded (6), "rev3.3.1-closeup-gate", 4.0f);
        shootPart (drawer, drawer.getCabPedal().getBounds().expanded (8), "rev3.3.1-closeup-cab", 4.0f);
        shootPart (drawer, tunerRect, "rev3.3.1-closeup-tuner", 4.0f);
        // pure texture: a patch of the GATE enclosure with no controls on it, 10x
        shootPart (drawer, juce::Rectangle<int> (drawer.getGatePedal().getX() + 8, drawer.getGatePedal().getY() + 6, 96, 40),
                   "rev3.3.1-closeup-texture-gate-top", 10.0f);
        set (p, "preamp_model", 1.0f);
        ed.getHead().syncModelNow();
        drawer.syncAmpNow();
        shootPart (ed.getHead(), panelLeft, "rev3.3.1-closeup-5150-panel-left", 5.0f);
        shootPart (ed.getHead(), panelRight, "rev3.3.1-closeup-5150-panel-right", 5.0f);
        // Rev3.3.2: same views under the new names (stronger grain, both amps)
        shootPart (ed.getHead(), panelLeft, "rev3.3.2-closeup-5150-panel-left", 5.0f);
        shootPart (ed.getHead(), panelRight, "rev3.3.2-closeup-5150-panel-right", 5.0f);
        set (p, "preamp_model", 0.0f);
        ed.getHead().syncModelNow();
        drawer.syncAmpNow();
        shootPart (ed.getHead(), panelLeft, "rev3.3.2-closeup-rectifier-panel-left", 5.0f);
        shootPart (ed.getHead(), panelRight, "rev3.3.2-closeup-rectifier-panel-right", 5.0f);
        shootPart (drawer, drawer.getGatePedal().getBounds().expanded (6), "rev3.3.2-closeup-gate", 4.0f);
        shootPart (drawer, drawer.getCabPedal().getBounds().expanded (8), "rev3.3.2-closeup-cab", 4.0f);
        shootPart (drawer, tunerRect, "rev3.3.2-closeup-tuner", 4.0f);
        shootPart (drawer, juce::Rectangle<int> (drawer.getGatePedal().getX() + 8, drawer.getGatePedal().getY() + 6, 96, 40),
                   "rev3.3.2-closeup-texture-gate-top", 10.0f);
        shoot (ed, "rev3.3.2-editor-rectifier-drawer-open");
        set (p, "preamp_model", 1.0f);
        ed.getHead().syncModelNow();
        drawer.syncAmpNow();
        shoot (ed, "rev3.3.2-editor-5150-drawer-open");
        ed.setDrawerOpen (false);
        ed.getHead().syncModelNow();
        shoot (ed, "rev3.3.2-editor-5150-closed");
        set (p, "preamp_model", 0.0f);
        ed.getHead().syncModelNow();
        shoot (ed, "rev3.3.2-editor-rectifier-closed");
        ed.setDrawerOpen (true);
        ed.getHead().syncModelNow();
        drawer.syncAmpNow();
    }
    // Rev3.3.3: lifted brushed metal + 5150 hexagonal grille
    {
        set (p, "tuner_on", 0.0f);
        tp.previewDisplay.reset();
        tp.refreshNow();
        set (p, "pitch_on", 0.0f);
        set (p, "preamp_model", 1.0f);
        ed.setDrawerOpen (false);
        ed.getHead().syncModelNow();
        shoot (ed, "rev3.3.3-editor-5150-closed");
        const juce::Rectangle<int> mesh (40, 36, 420, 220);
        shootPart (ed.getHead(), mesh, "rev3.3.3-closeup-5150-hex-mesh", 4.0f);
        shootPart (ed.getHead(), mesh, "rev3.3.3-closeup-5150-hex-mesh@2x", 2.0f);
        const auto badge = jb::gui::AmpHead::badgeBounds().expanded (10.0f).toNearestInt();
        shootPart (ed.getHead(), badge, "rev3.3.3-closeup-5150-badge-on-mesh", 5.0f);
        const juce::Rectangle<int> panelLeft (30, 282, 330, 128), panelRight (700, 282, 372, 128);
        shootPart (ed.getHead(), panelLeft, "rev3.3.3-closeup-5150-panel-left", 5.0f);
        shootPart (ed.getHead(), panelRight, "rev3.3.3-closeup-5150-panel-right", 5.0f);
        ed.setDrawerOpen (true);
        ed.getHead().syncModelNow();
        drawer.syncAmpNow();
        shoot (ed, "rev3.3.3-editor-5150-drawer-open");
        shootPart (drawer, drawer.getLocalBounds(), "rev3.3.3-pedalboard-5150", 2.0f);
        shootPart (drawer, drawer.getGatePedal().getBounds().expanded (6), "rev3.3.3-closeup-gate", 4.0f);
        shootPart (drawer, drawer.getCabPedal().getBounds().expanded (8), "rev3.3.3-closeup-cab", 4.0f);
        shootPart (drawer, tunerRect, "rev3.3.3-closeup-tuner", 4.0f);
        shootPart (drawer, juce::Rectangle<int> (drawer.getGatePedal().getX() + 8, drawer.getGatePedal().getY() + 6, 96, 40),
                   "rev3.3.3-closeup-texture-gate-top", 10.0f);
        set (p, "preamp_model", 0.0f);
        ed.getHead().syncModelNow();
        drawer.syncAmpNow();
        shoot (ed, "rev3.3.3-editor-rectifier-drawer-open");
        shootPart (ed.getHead(), panelLeft, "rev3.3.3-closeup-rectifier-panel-left", 5.0f);
        shootPart (ed.getHead(), panelRight, "rev3.3.3-closeup-rectifier-panel-right", 5.0f);
        ed.setDrawerOpen (false);
        ed.getHead().syncModelNow();
        shoot (ed, "rev3.3.3-editor-rectifier-closed");
        // a tight crop of the blonde grille, to confirm it was left alone
        shootPart (ed.getHead(), juce::Rectangle<int> (40, 36, 420, 220), "rev3.3.3-closeup-rectifier-grille", 3.0f);
        ed.setDrawerOpen (true);
        ed.getHead().syncModelNow();
        drawer.syncAmpNow();
    }
    // Rev3.5: Rectifier power group (POWER / 6L6-EL34 / DIODE-TUBE) in its states
    {
        set (p, "preamp_model", 0.0f);
        ed.setDrawerOpen (false);
        ed.getHead().syncModelNow();
        const juce::Rectangle<int> powerArea (30, 282, 460, 128);
        shoot (ed, "rev3.5.1-editor-rectifier-power-default");
        shootPart (ed.getHead(), powerArea, "rev3.5.1-closeup-power-on-6L6-modern", 4.0f);
        set (p, "rect_power_tubes", 1.0f); set (p, "rect_mode", 1.0f); ed.getHead().syncModelNow();
        shootPart (ed.getHead(), powerArea, "rev3.5.1-closeup-power-on-EL34-vintage", 4.0f);
        set (p, "rect_power", 0.0f); ed.getHead().syncModelNow();
        shootPart (ed.getHead(), powerArea, "rev3.5.1-closeup-power-off", 4.0f);
        set (p, "rect_power", 1.0f); set (p, "rect_power_tubes", 0.0f); set (p, "rect_mode", 0.0f);
        set (p, "preamp_out", 1.0f); ed.getHead().syncModelNow();
        shootPart (ed.getHead(), powerArea, "rev3.5.1-closeup-power-preamp-out-dimmed", 4.0f);
        set (p, "preamp_out", 0.0f);
        set (p, "preamp_model", 1.0f); ed.getHead().syncModelNow();
        shoot (ed, "rev3.5.1-editor-5150-unchanged");
        shootPart (ed.getHead(), powerArea, "rev3.5.1-closeup-5150-panel-left", 4.0f);
        set (p, "preamp_model", 0.0f);
        ed.setDrawerOpen (true);
        ed.getHead().syncModelNow();
        drawer.syncAmpNow();
    }
    // Rev3.3.1 paint cost: first render of each panel per scale, then the cached repaint
    {
        namespace bm = jb::gui::brushed;
        struct P { const char* name; juce::Rectangle<float> r; float rad; unsigned seed; };
        const P panels[] = { { "amp panel 1032x120", { 0, 0, 1032, 120 }, 5.0f, 33 }, { "GATE 156x278", { 0, 0, 156, 278 }, 14.0f, 202 },
                             { "CAB 132x278", { 0, 0, 132, 278 }, 8.0f, 303 }, { "TUNE 116x278", { 0, 0, 116, 278 }, 12.0f, 101 } };
        for (float sc : { 1.0f, 2.0f })
        {
            double firstMs = 0.0, cachedUs = 0.0;
            bm::clearCache();
            juce::Image target (juce::Image::ARGB, (int) (1100 * sc), (int) (300 * sc), true);
            for (auto& pn : panels)
            {
                juce::Graphics g (target);
                g.addTransform (juce::AffineTransform::scale (sc));
                const auto t0 = juce::Time::getMillisecondCounterHiRes();
                bm::paintPanel (g, pn.r, pn.rad, bm::charcoal (pn.seed));
                const auto t1 = juce::Time::getMillisecondCounterHiRes();
                firstMs += t1 - t0;
                const int reps = 200;
                const auto t2 = juce::Time::getMillisecondCounterHiRes();
                for (int i = 0; i < reps; ++i) bm::paintPanel (g, pn.r, pn.rad, bm::charcoal (pn.seed));
                const auto t3 = juce::Time::getMillisecondCounterHiRes();
                std::printf ("brushed %.0fx  %-20s first paint %6.2f ms   cached repaint %7.1f us\n", (double) sc, pn.name, t1 - t0, (t3 - t2) * 1000.0 / reps);
                cachedUs += (t3 - t2) * 1000.0 / reps;
            }
            std::printf ("brushed %.0fx  all four panels: first paint total %.1f ms, cached repaint total %.0f us\n", (double) sc, firstMs, cachedUs);
        }
    }
    // Filter-response plot (analytic digital biquads, 48 kHz)
    {
        using C = jb::dsp::CabSim;
        const double fs = 48000.0;
        const int W = 1400, H = 800, l = 70, r = 36, tpad = 48, b = 56;
        juce::Image img (juce::Image::ARGB, W, H, true);
        juce::Graphics g (img);
        g.fillAll (juce::Colour (0xff161616));
        const juce::Rectangle<float> plot ((float) l, (float) tpad, (float) (W - l - r), (float) (H - tpad - b));
        g.setColour (juce::Colour (0xff222222));
        g.fillRect (plot);
        const float fMin = 20.0f, fMax = 20000.0f, dbMin = -36.0f, dbMax = 6.0f;
        auto xOf = [&] (double f) { return plot.getX() + plot.getWidth() * (float) (std::log (f / fMin) / std::log (fMax / fMin)); };
        auto yOf = [&] (double db) { return plot.getY() + plot.getHeight() * (float) ((dbMax - db) / (dbMax - dbMin)); };
        g.setColour (juce::Colour (0xff333333));
        for (auto f : { 20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000 })
            g.drawVerticalLine (juce::roundToInt (xOf ((double) f)), plot.getY(), plot.getBottom());
        for (int db = -36; db <= 6; db += 6)
            g.drawHorizontalLine (juce::roundToInt (yOf ((double) db)), plot.getX(), plot.getRight());
        g.setColour (juce::Colour (0xff888888));
        g.drawRect (plot, 1.0f);
        g.setFont (juce::FontOptions (12.0f));
        auto labelHz = [] (int f) -> juce::String
        {
            if (f >= 1000) return juce::String (f / 1000) + " k";
            return juce::String (f);
        };
        for (auto f : { 20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000 })
            g.drawText (labelHz (f), juce::Rectangle<float> (xOf ((double) f) - 22.0f, plot.getBottom() + 4.0f, 44.0f, 16.0f),
                        juce::Justification::centred, false);
        for (int db = -36; db <= 6; db += 6)
            g.drawText ((db > 0 ? "+" : "") + juce::String (db),
                        juce::Rectangle<float> (4.0f, yOf ((double) db) - 8.0f, (float) l - 8.0f, 16.0f),
                        juce::Justification::centredRight, false);
        auto mag = [&] (const jb::dsp::BiquadCoeffs& c, double f)
        {
            const auto w = std::complex<double> (0.0, 2.0 * juce::MathConstants<double>::pi * f / fs);
            const auto z = std::exp (w), z2 = z * z;
            const auto num = (double) c.b0 * z2 + (double) c.b1 * z + (double) c.b2;
            const auto den = z2 + (double) c.a1 * z + (double) c.a2;
            return 20.0 * std::log10 (std::max (std::abs (num / den), 1.0e-12));
        };
        auto stroke = [&] (const juce::Colour& col, const std::function<double (double)>& dbOf)
        {
            juce::Path path;
            bool first = true;
            for (int i = 0; i <= 400; ++i)
            {
                const auto f = (double) fMin * std::pow ((double) fMax / fMin, (double) i / 400.0);
                const auto y = yOf (juce::jlimit ((double) dbMin, (double) dbMax, dbOf (f)));
                if (first) path.startNewSubPath (xOf (f), y);
                else       path.lineTo (xOf (f), y);
                first = false;
            }
            g.setColour (col);
            g.strokePath (path, juce::PathStrokeType (2.2f));
        };
        const auto hp80  = jb::dsp::BiquadCoeffs::highPass (fs, 80.0,   (double) C::butterworthQ);
        const auto lp5k  = jb::dsp::BiquadCoeffs::lowPass  (fs, 5000.0, (double) C::butterworthQ);
        const auto hp20  = jb::dsp::BiquadCoeffs::highPass (fs, 20.0,   (double) C::butterworthQ);
        const auto lp20k = jb::dsp::BiquadCoeffs::lowPass  (fs, 20000.0,(double) C::butterworthQ);
        stroke (juce::Colour (0xff6ea8ff), [&] (double f) { return mag (hp80, f); });
        stroke (juce::Colour (0xffff8a4a), [&] (double f) { return mag (lp5k, f); });
        stroke (juce::Colour (0xff9dde6e), [&] (double f) { return mag (hp80, f) + mag (lp5k, f); });
        stroke (juce::Colour (0xff888888), [&] (double f) { return mag (hp20, f) + mag (lp20k, f); });
        g.setFont (juce::FontOptions (16.0f));
        g.setColour (juce::Colours::white);
        g.drawText ("Cab HPF / LPF  (12 dB/oct Butterworth, 48 kHz)",
                    juce::Rectangle<float> (plot.getX(), 8.0f, plot.getWidth(), 28.0f),
                    juce::Justification::centredLeft, false);
        g.setFont (juce::FontOptions (13.0f));
        const struct { juce::Colour c; const char* t; } legs[] = {
            { juce::Colour (0xff6ea8ff), "HPF 80 Hz" },
            { juce::Colour (0xffff8a4a), "LPF 5 kHz" },
            { juce::Colour (0xff9dde6e), "HPF 80 + LPF 5 kHz" },
            { juce::Colour (0xff888888), "defaults 20 Hz / 20 kHz (bypassed in the plugin)" },
        };
        float lx = plot.getX() + 8.0f, ly = plot.getY() + 10.0f;
        for (auto& e : legs)
        {
            g.setColour (e.c);
            g.fillRect (lx, ly + 3.0f, 18.0f, 4.0f);
            g.setColour (juce::Colour (0xffdddddd));
            g.drawText (e.t, juce::Rectangle<float> (lx + 24.0f, ly - 4.0f, 420.0f, 18.0f),
                        juce::Justification::centredLeft, false);
            ly += 18.0f;
        }
        g.setColour (juce::Colour (0xff888888));
        g.setFont (juce::FontOptions (11.0f));
        g.drawText ("Hz", juce::Rectangle<float> (plot.getRight() - 30.0f, plot.getBottom() + 22.0f, 40.0f, 16.0f),
                    juce::Justification::centredLeft, false);
        g.drawText ("dB", juce::Rectangle<float> (8.0f, 14.0f, 40.0f, 16.0f), juce::Justification::centredLeft, false);
        const auto f = dir.getChildFile ("rev3.2.2-cab-filters-response.png");
        f.deleteFile();
        juce::FileOutputStream os (f);
        juce::PNGImageFormat png;
        const bool ok = os.openedOk() && png.writeImageToStream (img, os);
        std::printf ("%s %dx%d %s\n", f.getFullPathName().toRawUTF8(), img.getWidth(), img.getHeight(), ok ? "ok" : "FAIL");
    }
    return 0;
}
