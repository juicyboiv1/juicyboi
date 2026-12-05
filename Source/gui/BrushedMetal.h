#pragma once

#include <juce_graphics/juce_graphics.h>

namespace jb::gui::brushed
{
/** Rev3.3.3 brushed black-metal finish for every black panel / enclosure (amp control
    panels, TUNE, GATE, CAB). Drawn from a cached juce::Image per size and physical
    scale: the grain is a pure function of (style.seed, design-space position), so it is
    identical on every repaint, every machine and every UI scale (sharper at 2x, never
    different). See docs/brushed-metal.md. */
struct Style
{
    juce::Colour top    { 0xff4e5157 };   ///< charcoal at the top edge (mid around #45484d)
    juce::Colour bottom { 0xff32353a };   ///< charcoal at the bottom; body pixels floor at #2a2c30
    unsigned seed       = 1;              ///< fixes the grain; one per surface so panels differ
    float grain         = 1.0f;           ///< 0 = smooth .. 1 = default brushing strength
    float sheen         = 1.0f;           ///< soft horizontal anisotropic light band
    float bevel         = 1.0f;           ///< top/left highlight + bottom/right shade strength
    float shadow        = 1.0f;           ///< faint drop shadow onto the background
};

/** Charcoal brushed metal, default strength; `seed` varies the grain per panel. */
Style charcoal (unsigned seed);

/** Extra room (design units) the drop shadow needs around the panel rectangle. */
constexpr float shadowPad = 8.0f;

/** Fills a rounded panel (design units) with the finish, bevel, and a soft drop shadow
    that spills up to `shadowPad` outside `panel` (clipped by the target as usual).
    Everything is rendered once per (size, radius, style, physical scale) and cached. */
void paintPanel (juce::Graphics&, juce::Rectangle<float> panel, float cornerRadius, const Style&);

/** Renders the panel (with shadow) offline: the image covers `panel` expanded by
    shadowPad on every side, at `scale` physical pixels per design unit. Used by the
    cache and by tests. Deterministic. */
juce::Image render (juce::Rectangle<float> panelSize, float cornerRadius, const Style&, float scale);

/** Number of cached panel images (tests / diagnostics) and a way to drop them. */
int getCacheSize();
void clearCache();

/** Physical pixels per design unit, including the current Graphics transform
    (so a panel painted into the amp-head's scaled cache stays crisp at 2x). */
float effectivePaintScale (juce::Graphics&);
}
