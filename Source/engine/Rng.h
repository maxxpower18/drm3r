#pragma once
#include <cmath>
#include <cstdint>

namespace drm
{
inline uint32_t mix (uint32_t h, uint32_t v)
{
    h ^= v + 0x9e3779b9u + (h << 6) + (h >> 2);
    h ^= h >> 16; h *= 0x7feb352du; h ^= h >> 15; h *= 0x846ca68bu; h ^= h >> 16;
    return h;
}
inline float unit (uint32_t h) { return (float) (h >> 8) * (1.0f / 16777216.0f); }

// Stable 0..1 value for a decision, so turning a knob adds or removes notes one by one
// instead of re-rolling the whole bar.
template <typename... A> float dice (uint32_t seed, A... parts)
{
    uint32_t h = mix (0x51ed270bu, seed);
    ((h = mix (h, (uint32_t) parts)), ...);
    return unit (h);
}

struct Rng
{
    uint32_t s;
    explicit Rng (uint32_t seed) : s (mix (0x2545f491u, seed) | 1u) {}
    uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return mix (s, 0x1234567u); }
    float f() { return unit (next()); }
    int below (int n) { return n <= 0 ? 0 : (int) (next() % (uint32_t) n); }
    float gauss()
    {
        const float a = std::fmax (f(), 1.0e-6f), b = f();
        const float g = std::sqrt (-2.0f * std::log (a)) * std::cos (6.2831853f * b);
        return g > 2.5f ? 2.5f : (g < -2.5f ? -2.5f : g);
    }
};
} // namespace drm
