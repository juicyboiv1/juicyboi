# 5150 hexagonal grille (Rev3.3.3)

GUI only. The audio, DSP, parameters, layout, the plugin name ("juicyboi Rev3"), the
Standalone app name ("juicyboi Rev3.app"), bundle IDs / codes and the build steps are
unchanged. Only the version number moves (3.3.2 to 3.3.3).

## Why

The 5150-inspired head used the same dark basket-weave cloth as a black version of the
Rectifier grille. The real 5150 head has a tight hexagonal perforated metal mesh
(honeycomb / chain-link) above the control panel, framed by black tolex and corner
protectors, with the logo sitting on top of the mesh. This revision replaces only that
grille cloth with a matching hex mesh. No brand logos and no "5150" / "Peavey" / "EVH"
text are drawn; the existing jagged metal "JUICYBOI" badge stays centred over the mesh.

The Rectifier's blonde basket-weave grille is unchanged.

## The look

`Source/gui/HexMesh.{h,cpp}` rasterises a flat-top hexagonal honeycomb in design units:

- Hole size: 8.8 design units flat-to-flat (about 8-10 px at the head's 1x width of 1100).
- Thin dark-gray metal webbing (1.35 design units) between the holes, in a tight stagger
  (row spacing is √3/2 of the centre pitch).
- Behind each hole is a lifted deep charcoal (`#1c1e22`), an intentional recess, not `#000`.
- The webbing is `#4a4e54` / `#383b40` metal with a subtle per-cell variation, a soft
  top-down sheen, a thin highlight on the upward rim of each hole and a slightly darker
  underside, so the holes read as punched metal.
- A soft inner shadow (lifted `#16181c`, not black) sits around the grille opening. The
  existing piping, tolex border and chrome corner protectors still frame it.

There is no script logo in the lower right and no white-filled hex lettering. The badge
plate and jagged metal word are drawn on top, as before, by `AmpHead`.

## Determinism, cache and Retina

The mesh is a pure function of `(seed, design-space x/y)`. There is no `Random`. It is
rendered into a software `juce::Image` at the *effective* paint scale (the physical pixel
scale times the current Graphics transform), so when the amp head caches its static layer
at 2x the hexes are drawn at native 2x pixels, not upscaled from a 1x bitmap. Images are
cached per (size, scale, seed) in a small LRU (8 entries, GUI thread only).

`brushed::effectivePaintScale` is the same helper the brushed-metal panels use, so the
control panel inside that cache is also crisp at 2x.

## Tests

`Tests/EditorTest.cpp` ("hex mesh"): same seed is pixel-identical, measured hole width is
8-10 design units, cavities are darker than the webbing, brightness matches at 1x / 2x /
3x, the cache is reused, the 5150 faceplate actually paints a dark mesh while the
Rectifier stays a warm blonde basket-weave, and the jagged metal badge still sits on top.

`juicyboi_screenshots <dir>` writes `rev3.3.3-closeup-5150-hex-mesh.png` (and a 2x crop),
`rev3.3.3-closeup-5150-badge-on-mesh.png`, and full 5150 / Rectifier editor shots.
