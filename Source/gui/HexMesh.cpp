#include "HexMesh.h"
#include "BrushedMetal.h"
#include <cmath>
#include <list>

namespace jb::gui::hexmesh
{
using namespace juce;

namespace
{
    constexpr float rt3 = 1.73205080757f;
    constexpr float pitch = holeSize + webWidth;                 // center-to-center
    constexpr float rowH  = pitch * (rt3 * 0.5f);                // staggered row spacing
    constexpr float apothem = holeSize * 0.5f;                   // hex apothem (flat-to-flat / 2)

    inline float cl01 (float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }
    inline float lerpf (float a, float b, float t) { return a + (b - a) * t; }
    inline float smooth (float t) { return t * t * (3.0f - 2.0f * t); }

    // Signed distance to a flat-top regular hexagon; negative inside. Also writes a unit outward normal.
    inline float sdHexFlat (float x, float y, float a, float& nx, float& ny)
    {
        const float ax = std::abs (x), ay = std::abs (y);
        const float dFlat = ax - a;                                      // vertical flats
        const float dDiag = 0.5f * ax + 0.86602540378f * ay - a;         // 60-degree flats
        const float sx = x < 0.0f ? -1.0f : 1.0f, sy = y < 0.0f ? -1.0f : 1.0f;
        if (dFlat > dDiag)
        {
            nx = sx; ny = 0.0f;
            return dFlat;
        }
        const float nl = 1.0f; // already unit-ish (0.5^2+0.866^2 = 1)
        nx = sx * 0.5f; ny = sy * 0.86602540378f;
        ignoreUnused (nl);
        return dDiag;
    }

    inline void nearestCentre (float x, float y, float& cx, float& cy)
    {
        const int row0 = (int) std::floor (y / rowH + 0.5f);
        float best = 1.0e12f;
        cx = 0.0f; cy = 0.0f;
        for (int rj = -1; rj <= 1; ++rj)
        {
            const int row = row0 + rj;
            const float xoff = (row & 1) ? 0.5f * pitch : 0.0f;
            const int col0 = (int) std::floor ((x - xoff) / pitch + 0.5f);
            for (int cj = -1; cj <= 1; ++cj)
            {
                const float tx = (float) (col0 + cj) * pitch + xoff;
                const float ty = (float) row * rowH;
                const float d2 = (x - tx) * (x - tx) + (y - ty) * (y - ty);
                if (d2 < best) { best = d2; cx = tx; cy = ty; }
            }
        }
    }

    // tiny deterministic hash -> [0,1)
    inline uint32 mix (uint32 x)
    {
        x ^= x >> 16; x *= 0x7feb352dU;
        x ^= x >> 15; x *= 0x846ca68bU;
        x ^= x >> 16;
        return x;
    }
    inline float h01 (uint32 a, uint32 b)
    {
        return (float) (mix (a * 0x9e3779b1U ^ mix (b + 0x85ebca6bU)) >> 8) * (1.0f / 16777216.0f);
    }
}

Image render (Rectangle<float> size, float scale, unsigned seed)
{
    const float w = size.getWidth(), h = size.getHeight();
    const int pw = jmax (1, roundToInt (w * scale)), ph = jmax (1, roundToInt (h * scale));
    const float sx = (float) pw / jmax (1.0e-6f, w), sy = (float) ph / jmax (1.0e-6f, h);
    const float aa = 0.5f / jmin (sx, sy);

    Image img (Image::ARGB, pw, ph, true, SoftwareImageType());
    Image::BitmapData bd (img, Image::BitmapData::writeOnly);

    // Cavity behind the holes: lifted deep charcoal (an intentional recess, not #000 crush).
    const float holeR = 0x1c / 255.0f, holeG = 0x1e / 255.0f, holeB = 0x22 / 255.0f;
    // Dark-gray metal webbing
    const float webR = 0x4a / 255.0f, webG = 0x4e / 255.0f, webB = 0x54 / 255.0f;
    const float webLoR = 0x38 / 255.0f, webLoG = 0x3b / 255.0f, webLoB = 0x40 / 255.0f;

    for (int py = 0; py < ph; ++py)
    {
        auto* line = bd.getLinePointer (py);
        const float y = ((float) py + 0.5f) / sy;            // design units from the top-left of the area
        const float tv = cl01 (y / jmax (1.0f, h));          // 0 at top .. 1 at bottom, for sheen
        const float fall = 1.0f - 0.22f * tv;                // slightly darker toward the bottom
        const float band = std::exp (-std::pow ((tv - 0.16f) / 0.14f, 2.0f));
        for (int px = 0; px < pw; ++px)
        {
            const float x = ((float) px + 0.5f) / sx;
            float cx, cy;
            nearestCentre (x, y, cx, cy);
            float nx, ny;
            const float sd = sdHexFlat (x - cx, y - cy, apothem, nx, ny);   // < 0 inside the hole
            const float webCover = cl01 (0.5f + sd / (2.0f * aa));          // 0 = hole, 1 = webbing

            float cr = holeR, cg = holeG, cb = holeB;
            if (webCover > 0.0f)
            {
                // Subtle per-cell metal variation (fixed per hex centre)
                const auto cell = (uint32) (int) std::floor (cx * 13.0f + 17.0f)
                                ^ ((uint32) (int) std::floor (cy * 11.0f + 9.0f) * 0x9e3779b1U);
                const float var = (h01 (seed, cell) - 0.5f) * 0.10f;
                float wr = lerpf (webLoR, webR, 0.55f + var) * fall;
                float wg = lerpf (webLoG, webG, 0.55f + var) * fall;
                float wb = lerpf (webLoB, webB, 0.55f + var) * fall;

                // Top-light sheen on the webbing, plus a thin highlight on the upward rim of each hole
                const float rim = (sd >= 0.0f) ? std::exp (-(sd * sd) / (0.18f * webWidth * webWidth)) : 0.0f;
                const float up  = cl01 (-ny);
                const float sheen = 0.10f * band + 0.28f * rim * up + 0.04f * cl01 (0.4f - tv);
                wr += (1.0f - wr) * sheen;
                wg += (1.0f - wg) * sheen;
                wb += (1.0f - wb) * sheen * 1.02f;

                // A slightly darker underside on the downward rim, so the holes read as punched
                const float shade = 0.22f * rim * cl01 (ny);
                wr *= 1.0f - shade; wg *= 1.0f - shade; wb *= 1.0f - shade;

                cr = lerpf (holeR, wr, webCover);
                cg = lerpf (holeG, wg, webCover);
                cb = lerpf (holeB, wb, webCover);
            }

            auto q = [] (float c) { return (uint8) jlimit (0, 255, roundToInt (cl01 (c) * 255.0f)); };
            *(PixelARGB*) (line + px * 4) = PixelARGB (255, q (cr), q (cg), q (cb));
        }
    }
    return img;
}

namespace
{
    struct Key
    {
        int w, h, scale8; unsigned seed;
        bool operator== (const Key& o) const noexcept { return w == o.w && h == o.h && scale8 == o.scale8 && seed == o.seed; }
    };
    struct Entry { Key key; Image image; };
    std::list<Entry>& cache() { static std::list<Entry> c; return c; }
    constexpr size_t maxEntries = 8;
}

int getCacheSize() { return (int) cache().size(); }
void clearCache() { cache().clear(); }

void paint (Graphics& g, Rectangle<float> area, unsigned seed)
{
    const float physical = brushed::effectivePaintScale (g);
    const int scale8 = jmax (2, roundToInt (physical * 8.0f));
    const float scale = (float) scale8 / 8.0f;
    auto q = [] (float v) { return roundToInt (v * 8.0f); };
    const Key key { q (area.getWidth()), q (area.getHeight()), scale8, seed };

    auto& c = cache();
    Image img;
    for (auto it = c.begin(); it != c.end(); ++it)
        if (it->key == key)
        {
            img = it->image;
            c.splice (c.begin(), c, it);
            break;
        }
    if (! img.isValid())
    {
        img = render (area.withZeroOrigin(), scale, seed);
        c.push_front ({ key, img });
        while (c.size() > maxEntries) c.pop_back();
    }

    {
        Graphics::ScopedSaveState ss (g);
        Path clip; clip.addRoundedRectangle (area, 4.0f);
        g.reduceClipRegion (clip);
        g.drawImageTransformed (img, AffineTransform::scale (area.getWidth() / (float) img.getWidth(),
                                                              area.getHeight() / (float) img.getHeight())
                                         .translated (area.getX(), area.getY()), false);
    }
}
}
