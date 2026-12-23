#include "PreviewKit.h"
using namespace drm;

void PreviewKit::prepare (double sr)
{
    juce::Random rnd (42);
    auto make = [&] (double seconds, auto&& f)
    {
        std::vector<float> s ((size_t) (seconds * sr));
        for (size_t i = 0; i < s.size(); ++i) s[i] = (float) f ((double) i / sr);
        return s;
    };
    auto noise = [&] { return rnd.nextDouble() * 2.0 - 1.0; };
    constexpr double tau = juce::MathConstants<double>::twoPi;

    auto drum = [&] (double f0, double f1, double drop, double decay, double click, double secs)
    {
        double ph = 0;
        return make (secs, [&, ph] (double t) mutable
        {
            ph += tau * (f1 + (f0 - f1) * std::exp (-t * drop)) / sr;
            return std::tanh (1.6 * std::sin (ph) * std::exp (-t * decay)) + click * noise() * std::exp (-t * 400.0);
        });
    };
    auto metal = [&] (double decay, double tone, double secs, double level, double attack = 0.0)
    {
        double lp = 0, lp2 = 0;
        static const double partials[] = { 317, 453, 611, 797, 1031, 1373 };
        return make (secs, [&, lp, lp2, decay, tone, level, attack] (double t) mutable
        {
            double x = 0;
            for (double p : partials) x += std::sin (tau * p * tone * t) > 0 ? 1.0 : -1.0;
            x = x / 6.0 * 0.5 + noise() * 0.8;
            lp += 0.55 * (x - lp); const double hp = x - lp;            // keep the top end only
            lp2 += 0.5 * (hp - lp2);
            const double a = attack > 0 ? 1.0 - std::exp (-t / attack) : 1.0;
            return (hp * 0.7 + lp2 * 0.3) * level * std::exp (-t * decay) * a;
        });
    };
    auto snare = [&] (double tone, double rattle, double body, double level)
    {
        double lp = 0;
        return make (0.35, [&, lp, tone, rattle, body, level] (double t) mutable
        {
            const double n = noise(); lp += 0.35 * (n - lp);
            return level * (body * std::sin (tau * tone * t * (1.0 + 0.4 * std::exp (-t * 60))) * std::exp (-t * 26)
                            + (n - lp) * 0.75 * std::exp (-t * rattle) + n * 0.4 * std::exp (-t * 220));
        });
    };

    sounds[Kick] = drum (170, 48, 38, 9, 0.35, 0.5);
    sounds[Snare] = snare (188, 17, 0.7, 0.8);
    sounds[Rim] = snare (232, 15, 0.95, 0.85);
    sounds[SideStick] = make (0.08, [&] (double t) { return (std::sin (tau * 820 * t) + 0.6 * std::sin (tau * 1740 * t)) * std::exp (-t * 90) * 0.5; });
    sounds[HatClosed] = metal (62, 1.35, 0.12, 0.62);
    sounds[HatHalf] = metal (15, 1.3, 0.45, 0.6);
    sounds[HatOpen] = metal (6.5, 1.3, 0.9, 0.6);
    sounds[HatPedal] = metal (48, 1.1, 0.12, 0.5);
    sounds[Ride] = metal (3.4, 1.0, 1.4, 0.32);
    sounds[RideBell] = make (1.2, [&] (double t) { return (std::sin (tau * 1180 * t) + 0.7 * std::sin (tau * 1790 * t) + 0.4 * std::sin (tau * 2710 * t)) * std::exp (-t * 5) * 0.2; });
    sounds[Crash1] = metal (2.0, 1.15, 2.2, 0.62, 0.002);
    sounds[Crash2] = metal (2.3, 1.35, 2.0, 0.6, 0.002);
    sounds[China] = metal (3.2, 0.8, 1.5, 0.75);
    sounds[Splash] = metal (6.0, 1.6, 0.8, 0.6);
    sounds[TomHi] = drum (230, 160, 22, 9, 0.18, 0.5);
    sounds[TomMid] = drum (185, 125, 20, 8, 0.18, 0.55);
    sounds[TomLow] = drum (145, 98, 18, 7, 0.18, 0.6);
    sounds[TomFloor] = drum (112, 74, 16, 6, 0.18, 0.7);
    sounds[Clap] = make (0.3, [&] (double t)
    {
        const double burst = t < 0.03 ? std::exp (-std::fmod (t, 0.01) * 260) : std::exp (-(t - 0.03) * 20);
        return noise() * burst * 0.55;
    });
    sounds[Tamb] = metal (24, 2.0, 0.25, 0.5);
    sounds[Cowbell] = make (0.35, [&] (double t) { return ((std::sin (tau * 562 * t) > 0 ? 1 : -1) + (std::sin (tau * 845 * t) > 0 ? 1 : -1)) * std::exp (-t * 14) * 0.17; });
    sounds[Shaker] = metal (42, 2.4, 0.14, 0.45, 0.012);
    for (auto& r : rings) r.voice = -1;
}

void PreviewKit::hit (int v, int vel, int sample)
{
    if (v < 0 || v >= NumVoices) return;
    if (v >= HatClosed && v <= HatPedal)
        for (auto& r : rings) if (r.voice >= HatClosed && r.voice <= HatPedal) r.choked = true;
    auto& r = rings[(size_t) nextRing];
    nextRing = (nextRing + 1) % (int) rings.size();
    r = { v, 0, sample, std::pow ((float) vel / 127.0f, 1.7f) * 0.55f, 1.0f, false };
}

void PreviewKit::render (juce::AudioBuffer<float>& b)
{
    static const float pan[NumVoices] = { 0, 0, 0, .05f, -.35f, -.35f, -.35f, -.35f, .4f, .4f, -.5f, .5f, .6f, -.2f, -.25f, .05f, .25f, .45f, .1f, -.3f, .3f, .35f, .3f, .3f, .3f, .3f };
    const int n = b.getNumSamples(), ch = b.getNumChannels();
    float* outL = b.getWritePointer (0); float* outR = ch > 1 ? b.getWritePointer (1) : nullptr;
    for (auto& r : rings)
    {
        if (r.voice < 0) continue;
        const auto& s = sounds[(size_t) r.voice];
        const float l = r.gain * (1.0f - juce::jmax (0.0f, pan[r.voice]) * 0.7f), rr = r.gain * (1.0f + juce::jmin (0.0f, pan[r.voice]) * 0.7f);
        for (int i = 0; i < n; ++i)
        {
            if (r.delay > 0) { --r.delay; continue; }
            if (r.pos >= (int) s.size() || r.fade < 0.001f) { r.voice = -1; break; }
            const float x = s[(size_t) r.pos++] * r.fade;
            if (r.choked) r.fade *= 0.992f;
            outL[i] += x * l;
            if (outR != nullptr) outR[i] += x * rr;
        }
    }
}
