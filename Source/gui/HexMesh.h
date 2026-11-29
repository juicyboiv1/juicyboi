#pragma once

#include <juce_graphics/juce_graphics.h>

namespace jb::gui::hexmesh
{
/** Rev3.3.3 5150-inspired front grille: a tight hexagonal perforated metal mesh
    (honeycomb / chain-link), drawn from a cached juce::Image at the physical pixel
    scale so it stays crisp at 2x. Deterministic (fixed seed, no Random). No brand
    logos or '5150' / 'Peavey' / 'EVH' text; the existing jagged metal badge is
    painted on top by AmpHead. See docs/hex-grille.md. */

/** Flat-to-flat size of each hexagonal hole, in design units (~8-10 px at the
    head's 1x display size of 1100 wide). */
constexpr float holeSize = 8.8f;
/** Thickness of the dark-gray metal webbing between holes, in design units. */
constexpr float webWidth = 1.35f;

/** Paints the mesh clipped to `area` (design units). Cached per size/scale. */
void paint (juce::Graphics&, juce::Rectangle<float> area, unsigned seed = 5150u);

/** Offline render of a rectangle of this size at `scale` physical pixels per
    design unit. Deterministic. Used by the cache and by tests. */
juce::Image render (juce::Rectangle<float> size, float scale, unsigned seed = 5150u);

int getCacheSize();
void clearCache();
}
