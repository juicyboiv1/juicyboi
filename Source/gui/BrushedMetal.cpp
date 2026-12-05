#include "BrushedMetal.h"
#include <cmath>
#include <list>

namespace jb::gui::brushed
{
using namespace juce;

Style charcoal (unsigned seed)
{
    Style s;
    s.seed = seed;
    return s;
}

namespace
{
    // --- deterministic integer hash -> [0,1), and 1-D value noise built from it
    inline uint32 mix (uint32 x)
    {
        x ^= x >> 16; x *= 0x7feb352dU;
        x ^= x >> 15; x *= 0x846ca68bU;
        x ^= x >> 16;
        return x;
    }
    inline float h01 (uint32 a, uint32 b, uint32 c = 0)
    {
        return (float) (mix (a * 0x9e3779b1U ^ mix (b + 0x85ebca6bU * (c + 1U))) >> 8) * (1.0f / 16777216.0f);
    }
    inline float smooth (float t) { return t * t * (3.0f - 2.0f * t); }
    inline float vnoise (float x, uint32 seed, uint32 lane)   // [-1,1]
    {
        const float f = std::floor (x);
        const float t = smooth (x - f);
        const auto i = (int) f;
        const float a = h01 (seed, (uint32) i, lane), b = h01 (seed, (uint32) (i + 1), lane);
        return 2.0f * (a + (b - a) * t) - 1.0f;
    }

    // Grain luminance offset (about -1.5..1) at a design-space point. Rev3.3.2: a mix of
    // fine rows and coarser bands, long dark scratches, and a little micro-noise. Rows are
    // 0.5 design units tall (1 px at 2x). Everything is a pure function of (seed, x, y).
    float scratchAt (float x, float y, uint32 seed)
    {
        float acc = 0.0f;
        // Thin, occasional strokes (~2 du groups, ~6.5 % of them)
        {
            const uint32 pack = (uint32) (int) std::floor (y * 0.5f + 2048.0f);
            if (h01 (seed, pack, 21) > 0.935f)
            {
                const float y0 = (std::floor (y * 0.5f) + 0.5f) * 2.0f
                                 + (h01 (seed, pack, 27) - 0.5f) * 0.7f;
                const float thick = 0.40f + 0.55f * h01 (seed, pack, 26);
                const float dy = y - y0;
                const float across = std::exp (-(dy * dy) / (0.28f * thick * thick));
                const float origin = h01 (seed, pack, 22) * 280.0f;
                const float length = 90.0f + 260.0f * h01 (seed, pack, 23);
                const float period = 420.0f + 80.0f * h01 (seed, pack, 28);
                float xx = x - origin;
                xx -= period * std::floor (xx / period);
                if (xx >= 0.0f && xx < length)
                {
                    const float env = std::sin (xx / length * 3.14159265f);
                    const float depth = 0.65f + 0.40f * h01 (seed, pack, 24);
                    const float sign = h01 (seed, pack, 25) > 0.82f ? 0.45f : -1.15f;
                    acc += sign * depth * env * env * across;
                }
            }
        }
        // Rarer, longer, deeper gouges (~6 du groups, always darker)
        {
            const uint32 pack = (uint32) (int) std::floor (y / 6.0f + 1024.0f);
            if (h01 (seed, pack, 31) > 0.88f)
            {
                const float y0 = (std::floor (y / 6.0f) + 0.5f) * 6.0f;
                const float thick = 0.70f + 0.55f * h01 (seed, pack, 36);
                const float dy = y - y0;
                const float across = std::exp (-(dy * dy) / (0.36f * thick * thick));
                const float origin = h01 (seed, pack, 32) * 200.0f;
                const float length = 180.0f + 320.0f * h01 (seed, pack, 33);
                const float period = 700.0f;
                float xx = x - origin;
                xx -= period * std::floor (xx / period);
                if (xx >= 0.0f && xx < length)
                {
                    const float env = std::sin (xx / length * 3.14159265f);
                    const float depth = 0.85f + 0.40f * h01 (seed, pack, 34);
                    acc += -1.20f * depth * env * env * across;
                }
            }
        }
        return acc;
    }

    float grainAt (float x, float y, uint32 seed)
    {
        const float rowF = y * 2.0f;
        const auto  row  = (uint32) (int) std::floor (rowF);
        const float fine     = 2.0f * h01 (seed, row, 11) - 1.0f;
        const float streak   = vnoise (x * (1.0f / 22.0f) + 19.0f * h01 (seed, row, 12), seed, row * 7U + 3U);
        const float streakMd = vnoise (x * (1.0f / 70.0f) + 11.0f * h01 (seed, row >> 1, 14), seed, (row >> 1) * 11U + 5U);
        const float mid      = vnoise (y * (1.0f / 1.6f), seed, 87);          // ~1.6 du bands
        const float coarse   = vnoise (y * (1.0f / 4.5f), seed, 99);          // wider brushing
        const float long_    = vnoise (x * (1.0f / 160.0f) + 5.0f * h01 (seed, row >> 3, 13), seed ^ 0x5bd1e995U, row >> 2);
        const auto  mx = (uint32) (int) std::floor (x * 4.0f + 4096.0f);
        const auto  my = (uint32) (int) std::floor (y * 4.0f + 4096.0f);
        const float micro    = 2.0f * h01 (seed, mx, my ^ 0x9e3779b9U) - 1.0f;
        const float scratch  = scratchAt (x, y, seed);
        return 0.42f * fine
             + 0.28f * fine * streak
             + 0.22f * mid * (0.55f + 0.45f * streakMd)
             + 0.24f * coarse
             + 0.18f * long_
             + 0.70f * scratch
             + 0.10f * micro;
    }

    inline float sdRoundRect (Point<float> p, Point<float> half, float r, Point<float>& n)
    {
        const float ax = std::abs (p.x), ay = std::abs (p.y);
        const float qx = ax - (half.x - r), qy = ay - (half.y - r);
        const float sx = p.x < 0 ? -1.0f : 1.0f, sy = p.y < 0 ? -1.0f : 1.0f;
        if (qx > 0.0f && qy > 0.0f)
        {
            const float l = std::sqrt (qx * qx + qy * qy);
            n = { sx * qx / jmax (1.0e-6f, l), sy * qy / jmax (1.0e-6f, l) };
            return l - r;
        }
        n = qx > qy ? Point<float> (sx, 0.0f) : Point<float> (0.0f, sy);
        return jmax (qx, qy) - r;
    }

    inline float lerpf (float a, float b, float t) { return a + (b - a) * t; }
    inline float clamp01 (float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }
}


float effectivePaintScale (Graphics& g)
{
    // Software renderers include the current AffineTransform in this factor
    // (sqrt of the transform determinant), so a panel painted into the amp-head's
    // scaled cache is rasterised at the cache's native pixel size, not upscaled.
    return jmax (0.25f, g.getInternalContext().getPhysicalPixelScaleFactor());
}

Image render (Rectangle<float> panelSize, float cornerRadius, const Style& st, float scale)
{
    const float w = panelSize.getWidth(), h = panelSize.getHeight();
    const float pad = shadowPad;
    const int pw = jmax (1, roundToInt ((w + 2.0f * pad) * scale)), ph = jmax (1, roundToInt ((h + 2.0f * pad) * scale));
    // actual scale in each axis so the image maps exactly onto the design rectangle
    const float sx = (float) pw / (w + 2.0f * pad), sy = (float) ph / (h + 2.0f * pad);

    Image img (Image::ARGB, pw, ph, true, SoftwareImageType());
    Image::BitmapData bd (img, Image::BitmapData::writeOnly);

    const Point<float> half (w * 0.5f, h * 0.5f);
    const float r = jmin (cornerRadius, half.x, half.y);
    const Point<float> shadowOff (1.5f, 3.5f);
    const float blur = 3.0f;
    const int sub = jmax (1, roundToInt (2.0f / jmin (sx, sy)));            // vertical supersampling at low scales
    const float bw = 1.4f * jlimit (0.5f, 1.6f, st.bevel);                    // bevel width, design units
    const float c0r = st.top.getFloatRed(), c0g = st.top.getFloatGreen(), c0b = st.top.getFloatBlue();
    const float c1r = st.bottom.getFloatRed(), c1g = st.bottom.getFloatGreen(), c1b = st.bottom.getFloatBlue();

    for (int py = 0; py < ph; ++py)
    {
        auto* line = bd.getLinePointer (py);
        for (int px = 0; px < pw; ++px)
        {
            // design-space position relative to the panel centre
            const float dx = ((float) px + 0.5f) / sx - pad - half.x;
            const float dy = ((float) py + 0.5f) / sy - pad - half.y;
            const Point<float> p (dx, dy);
            Point<float> n;
            const float sd = sdRoundRect (p, half, r, n);                     // < 0 inside, design units
            const float aa = 0.5f / jmin (sx, sy);
            const float cover = clamp01 (0.5f - sd / (2.0f * aa));

            // soft drop shadow (offset, blurred rounded rect)
            Point<float> n2;
            const float sd2 = sdRoundRect (p - shadowOff, half, r, n2);
            const float shadowA = 0.62f * st.shadow * smooth (clamp01 (0.5f - sd2 / (2.0f * blur)));

            if (cover <= 0.0f)
            {
                const auto a = (uint8) jlimit (0, 255, roundToInt (shadowA * 255.0f));
                *(PixelARGB*) (line + px * 4) = PixelARGB (a, 0x16, 0x18, 0x1c);  // lifted shadow, not #000
                continue;
            }

            // --- base: vertical charcoal gradient across the panel
            const float t = clamp01 ((dy + half.y) / jmax (1.0f, h));
            float cr = lerpf (c0r, c1r, t), cg = lerpf (c0g, c1g, t), cb = lerpf (c0b, c1b, t);

            // --- brushed grain (averaged over the vertical sub-samples)
            float gsum = 0.0f;
            for (int s = 0; s < sub; ++s)
                gsum += grainAt (dx + half.x, (dy + half.y) + ((float) s + 0.5f - (float) sub * 0.5f) / (sy * (float) sub) , st.seed);
            const float gr = gsum / (float) sub;
            const float gk = 0.125f * st.grain;                               // Rev3.3.3: further contrast, lifted base
            cr += gr * gk; cg += gr * gk; cb += gr * gk * 1.04f;

            // --- anisotropic sheen: slightly stronger, three soft horizontal bands
            {
                const float b1 = std::exp (-std::pow ((t - 0.18f) / 0.10f, 2.0f));
                const float b2 = std::exp (-std::pow ((t - 0.48f) / 0.08f, 2.0f));
                const float b3 = std::exp (-std::pow ((t - 0.82f) / 0.08f, 2.0f));
                const float xl = (dx + half.x) / jmax (1.0f, w);
                const float along = 0.62f + 0.38f * std::sin (xl * 3.14159265f)                // brighter toward the middle
                                    + 0.10f * vnoise (xl * 5.0f, st.seed ^ 0x77U, 5);
                const float mod = 0.70f + 0.30f * gr;                                          // grain catches the light
                const float s = st.sheen * (0.180f * b1 + 0.070f * b2 + 0.090f * b3) * along * mod;
                cr += (1.0f - cr) * s * 1.0f; cg += (1.0f - cg) * s * 1.0f; cb += (1.0f - cb) * s * 1.02f;
            }

            // keep body highlights in charcoal so cream labels stay at WCAG AA (4.5:1)
            {
                const float luma = 0.299f * cr + 0.587f * cg + 0.114f * cb;
                const float cap = 0.360f;
                if (luma > cap)
                {
                    const float k = cap / luma;
                    cr *= k; cg *= k; cb *= k;
                }
            }

            // --- bevel: hairline dark outline, then light on top/left, shade on bottom/right
            const float d = -sd;                                                 // distance inside the edge
            if (d < 0.45f + bw)
            {
                const float facing = -(n.x + n.y) * 0.70710678f;                  // light from the top-left
                if (d < 0.45f)
                {
                    const float k = 0.55f * (1.0f - d / 0.45f * 0.4f);
                    cr *= 1.0f - k; cg *= 1.0f - k; cb *= 1.0f - k;
                }
                else
                {
                    const float k = 1.0f - smooth (clamp01 ((d - 0.45f) / bw));
                    if (facing > 0.0f)
                    {
                        const float a = 0.42f * st.bevel * facing * k;
                        cr += (1.0f - cr) * a; cg += (1.0f - cg) * a; cb += (1.0f - cb) * a;
                    }
                    else
                    {
                        const float a = 0.55f * st.bevel * (-facing) * k;
                        cr *= 1.0f - a; cg *= 1.0f - a; cb *= 1.0f - a;
                    }
                }
            }

            // Rev3.3.3: floor the body (including the bevel) so Retina/P3 cannot crush it to #000
            {
                const float fl = 42.0f / 255.0f, fg_ = 44.0f / 255.0f, fb_ = 48.0f / 255.0f;   // #2a2c30
                if (cr < fl) cr = fl; if (cg < fg_) cg = fg_; if (cb < fb_) cb = fb_;
            }

            // premultiplied composite of panel over its shadow
            const float outA = cover + shadowA * (1.0f - cover);
            auto q = [&] (float c) { return (uint8) jlimit (0, 255, roundToInt (clamp01 (c) * cover * 255.0f)); };
            *(PixelARGB*) (line + px * 4) = PixelARGB ((uint8) jlimit (0, 255, roundToInt (outA * 255.0f)), q (cr), q (cg), q (cb));
        }
    }
    return img;
}

namespace
{
    struct Key
    {
        int w, h, r, scale8; unsigned seed;
        int top, bottom, grain, sheen, bevel, shadow;
        bool operator== (const Key& o) const noexcept
        {
            return w == o.w && h == o.h && r == o.r && scale8 == o.scale8 && seed == o.seed && top == o.top && bottom == o.bottom
                   && grain == o.grain && sheen == o.sheen && bevel == o.bevel && shadow == o.shadow;
        }
    };
    struct Entry { Key key; Image image; float scale; };
    std::list<Entry>& cache() { static std::list<Entry> c; return c; }   // message-thread only, small LRU
    constexpr size_t maxEntries = 24;
}

int getCacheSize() { return (int) cache().size(); }
void clearCache() { cache().clear(); }

void paintPanel (Graphics& g, Rectangle<float> panel, float cornerRadius, const Style& st)
{
    const float physical = effectivePaintScale (g);
    const int scale8 = jmax (2, roundToInt (physical * 8.0f));                  // quantised to 1/8: resizing doesn't thrash
    const float scale = (float) scale8 / 8.0f;
    auto q = [] (float v) { return roundToInt (v * 8.0f); };
    const Key key { q (panel.getWidth()), q (panel.getHeight()), q (cornerRadius), scale8, st.seed,
                    (int) st.top.getARGB(), (int) st.bottom.getARGB(), q (st.grain), q (st.sheen), q (st.bevel), q (st.shadow) };

    auto& c = cache();
    Image img;
    for (auto it = c.begin(); it != c.end(); ++it)
        if (it->key == key)
        {
            img = it->image;
            c.splice (c.begin(), c, it);                                           // most recently used first
            break;
        }
    if (! img.isValid())
    {
        img = render (panel.withZeroOrigin(), cornerRadius, st, scale);
        c.push_front ({ key, img, scale });
        while (c.size() > maxEntries) c.pop_back();
    }

    const float pad = shadowPad;
    const auto dest = panel.expanded (pad);
    g.drawImageTransformed (img, AffineTransform::scale (dest.getWidth() / (float) img.getWidth(),
                                                          dest.getHeight() / (float) img.getHeight())
                                     .translated (dest.getX(), dest.getY()), false);
}
}
