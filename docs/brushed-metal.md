# Brushed black-metal panels (Rev3.3.1)

GUI only. The audio, DSP, parameters, parameter IDs, saved state, layout, control sizes,
the plugin name ("juicyboi Rev3"), the Standalone app name ("juicyboi Rev3.app"), bundle
IDs / codes and the build steps are unchanged. Only the version number moves
(3.3.0 to 3.3.1, in `CMakeLists.txt`).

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

1. **Charcoal base.** A vertical gradient from `0xff3b3e43` (top) to `0xff222428` (bottom).
   Never pure black.
2. **Fine horizontal brushing.** Each 0.5-design-unit row has its own brightness, with a
   slow along-the-row streak, a wider banding term and a very long drift. Grain amplitude is
   about 5 % of full scale: visible when you look, not busy.
3. **Anisotropic sheen.** Two soft horizontal light bands (around 20 % and 80 % of the
   height, the upper one stronger), brighter toward the middle of the panel, and modulated by
   the grain so the strokes catch the light like real brushed metal.
4. **Bevel.** A 0.45-unit dark hairline outline, then a 1.4-unit lighter edge on the top and
   left and a darker one on the bottom and right (light from the top-left; follows the rounded
   corners).
5. **Drop shadow.** Offset 1.5 / 3.5, blurred, 62 % black, spilling up to `shadowPad` (8
   units) outside the panel and clipped by whatever contains it.

Existing chrome edges, inner keylines and screws are still drawn on top, so the panels keep
their style. Corner screws were not added to the helper: the amp panel, the stomp pedals and
the tuner already have their own.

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
below across rows), bevel is lighter at the top and darker at the bottom, a soft shadow sits
outside the panel, the cache reuses and is bounded, and the editor's amp panel actually
paints lighter with cream label contrast above 4.5 : 1 (WCAG AA) against the brightest
grain. The audio smoke tests, including the PITCH / pedal bypass renders, are unchanged and
still pass bit-exactly, since nothing in the DSP was touched.

`juicyboi_screenshots <dir>` also writes `rev3.3.1-closeup-*.png` (amp panel for both amps,
GATE, CAB, TUNE and a 10x texture patch).
