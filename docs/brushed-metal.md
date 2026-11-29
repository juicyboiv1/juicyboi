# Brushed black-metal panels (Rev3.3.3)

GUI only. The audio, DSP, parameters, parameter IDs, saved state, layout, control sizes,
the plugin name ("juicyboi Rev3"), the Standalone app name ("juicyboi Rev3.app"), bundle
IDs / codes and the build steps are unchanged. Only the version number moves
(3.3.2 to 3.3.3, in `CMakeLists.txt`). Rev3.3.1 introduced the finish and Rev3.3.2 strengthened the grain. Rev3.3.3 lifts the deep blacks (Retina/P3 was crushing them) and pushes the grain and sheen further, on every brushed surface including both amp panels.

## Why

The black enclosures were near-black gradients (`0x1a1a1a`..`0x070707`) on a near-black
background (`0x0b0b0b`, `0x1b1b1b`..`0x070707`) and a black felt floor, so the control panel,
TUNE, GATE and CAB lost their edges. They are now brushed charcoal metal with a bevel and a
soft shadow, so they read as solid objects without changing the look of anything else.

## What changed

| Surface | Where | Seed |
|---|---|---|
| Rectifier control panel (knobs, toggles, pilot light) | `AmpHead::paintStatic` | 33 |
| 5150-inspired control panel | `AmpHead::paintStatic` | 77 |
| TUNE pedal enclosure | `TunerPedal::paint` | 101 |
| GATE pedal enclosure | `Pedal::paint` (`brushedMetalSeed`) | 202 |
| CAB side panel (BLEND / LEVEL / HPF / LPF and the IR slots sit on it) | `Pedal::paint` (`brushedMetalSeed`) | 303 |

Not changed on purpose:

- BOOST (green), GEQ-7 (cream) and PITCH (purple) keep their colours.
- The amp's black tolex and the 5150's dark basket-weave grille are cloth / vinyl, not metal
  panels, so they keep their own textures.
- The metal badge (lettering and plate), chrome trim, screws, knobs, switches, LEDs, the tuner
  glass and the wood drawer are untouched.
- The two IR drop slots stay a darker recessed black on top of the brushed CAB panel.
- No "juicyboi" text was added anywhere; pedals still carry only their own name.

## The look

`Source/gui/BrushedMetal.{h,cpp}` renders one panel image with:

1. **Charcoal base (Rev3.3.3, lifted).** A vertical gradient from `0xff4e5157` (top) to
   `0xff32353a` (bottom), mid around `#45484d`. After grain, sheen and bevel, every body
   pixel is floored at `#2a2c30` so Retina and P3 displays cannot crush the texture to
   black. The drop shadow is a lifted `#16181c`, not `#000`. It still reads as dark
   black-anodized metal, not grey.
2. **Horizontal brushing (stronger than 3.3.2).** A mix of fine 0.5-design-unit rows and
   coarser ~1.6 / ~4.5 du bands, plus along-the-row streaks at short, medium and long
   scales. Grain amplitude is about 12.5 % of full scale. Occasional longer, deeper
   brush scratches and a little per-pixel micro-noise remain. Body highlights are softly
   compressed (hard cap 0.360) so cream labels stay at WCAG AA.
3. **Anisotropic sheen.** Three soft horizontal light bands (around 18 %, 48 % and 82 % of
   the height, the upper one strongest), brighter toward the middle of the panel, and
   modulated by the grain. A step more pronounced than 3.3.2, still not glossy.
4. **Bevel.** A 0.45-unit dark hairline outline, then a 1.4-unit lighter edge on the top and
   left and a darker one on the bottom and right (light from the top-left; follows the rounded
   corners).
5. **Drop shadow.** Offset 1.5 / 3.5, blurred, 62 % black, spilling up to `shadowPad` (8
   units) outside the panel and clipped by whatever contains it.

Existing chrome edges, inner keylines and screws are still drawn on top, so the panels keep
their style. Corner screws were not added to the helper: the amp panel, the stomp pedals and
the tuner already have their own.

## Black-lift audit (Rev3.3.3)

Retina / P3 was crushing anything near `#000`. Surfaces that are not intentional holes
were lifted:

| Surface | Was | Now |
|---|---|---|
| Brushed body floor (including bevel) | could go below `#1e2024` | `#2a2c30` |
| Editor void / root gradient | `#0b0b0b`, `#1b1b1b`..`#070707` | `#1a1c20`, `#2a2c30`..`#18191c` |
| Tolex | `#151515` | `#222428` |
| Pedalboard felt | `#141414` | `#1e2024` |
| Pedal rails | `#000000` | `#2a2c30` |
| Rubber feet | down to `#050505` | down to `#1a1c20` |
| Badge plate | `#1e1e1e`..`#050505` | `#32353a`..`#2a2c30` |
| Knob / LED bezels (darkest stops) | `#050505`..`#0a0a0a` | `#1a1c20`..`#2a2c30` |
| IR drop slots, tuner glass, hex cavities | `#0b0b0b` / `#07090c` / true black | `#1c1e22` / `#14161a` (still clearly recessed) |

Ink (`#141414`) on cream plates was left dark so those labels keep their contrast. The
Rectifier's blonde grille was left alone aside from this audit (it was never a near-black
fill). The 5150 grille is a new hex mesh (`docs/hex-grille.md`), not a black lift of the
old basketweave.

## Same finish on both amps

The Rectifier panel (seed 33) and the 5150-inspired panel (seed 77) call the same
`brushed::charcoal` helper, so they get the same grain strength, scratch density, sheen
and bevel. Only the stroke pattern differs (so they don't look copied). Editor tests
check that their mean brightness and grain contrast stay close, and that cream labels
on both painted faceplates stay above 4.5 : 1 (WCAG AA).

The 5150's dark basket-weave grille and the shared black tolex body are still cloth /
vinyl, not metal panels, so they were left alone. No other 5150-only dark metal area was
missed: there is one control panel per faceplate, and both use this finish.

## Determinism, cache and Retina

- The grain is a pure function of `(style.seed, design-space x/y)` (an integer hash plus 1-D
  value noise). There is no `Random` and no state, so every repaint, every machine and every
  scale produces the same pattern; a 2x render just resolves it more sharply (the 1x render
  averages sub-rows, and the mean brightness matches at 1x / 2x / 3x, tested).
- `paintPanel` renders into a software `juce::Image` at the physical pixel scale reported by
  the graphics context (`getPhysicalPixelScaleFactor`, quantised to 1/8 so a window drag does
  not create an image per pixel step), so it is crisp on Retina and at the 0.7x to 1.6x editor
  scales.
- Images are cached per (size, corner radius, style, scale) in a small LRU (24 entries, GUI
  thread only). Repainting a pedal when its LED changes just blits the cached image; moving
  or repainting at another position reuses it. The amp head additionally caches its whole
  static layer per scale as before, so the panel is drawn once per scale there.

## Using it

```cpp
#include "BrushedMetal.h"
jb::gui::brushed::paintPanel (g, rect, cornerRadius, jb::gui::brushed::charcoal (seed));
```

Give each surface its own `seed` so neighbouring panels do not share the exact same strokes.
`Style` also exposes `top`, `bottom`, `grain`, `sheen`, `bevel` and `shadow`.
To make another pedal metal, set `pedal.brushedMetalSeed = <seed>;` (0 = the old flat body).

## Tests

`Tests/EditorTest.cpp` ("brushed metal" checks): same seed is pixel-identical, a different
seed differs, brightness is the same at 1x / 2x / 3x, charcoal is well above the background
and never pure black, the grain is horizontal (neighbour difference along a row is far
below across rows), grain contrast is stronger than Rev3.3.1, both amp-panel seeds have a
wide luminance range and similar mean / std (the 5150 is not flatter), bevel is lighter at
the top and darker at the bottom, a soft shadow sits outside the panel, the cache reuses
and is bounded, body pixels stay at or above #2a2c30, and both painted faceplates stay lighter than the old flat black with cream
label contrast above 4.5 : 1 (WCAG AA) against the brightest grain. The audio smoke tests,
including the PITCH / pedal bypass renders, are unchanged and still pass bit-exactly, since
nothing in the DSP was touched.

`juicyboi_screenshots <dir>` writes `rev3.3.3-*.png` (full UI for both amps, close-ups of
each control panel, GATE, CAB, TUNE, and the 5150 hex mesh).
