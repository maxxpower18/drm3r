// A tiny synthesised kit, used only by the standalone app so grooves can be heard
// without a sampler. Inside a DAW, DRM3R is MIDI only.
#pragma once
#include "../engine/Types.h"
#include <juce_audio_basics/juce_audio_basics.h>

class PreviewKit
{
public:
    void prepare (double sampleRate);
    void hit (int voice, int velocity, int sample);
    void render (juce::AudioBuffer<float>&);
private:
    struct Ring { int voice = -1, pos = 0, delay = 0; float gain = 0, fade = 1; bool choked = false; };
    std::array<std::vector<float>, drm::NumVoices> sounds;
    std::array<Ring, 40> rings;
    int nextRing = 0;
};
