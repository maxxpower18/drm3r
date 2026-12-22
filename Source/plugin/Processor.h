#pragma once
#include "../engine/Performer.h"
#include "../engine/Player.h"
#include "PreviewKit.h"
#include <juce_audio_processors/juce_audio_processors.h>

class Drm3rProcessor : public juce::AudioProcessor, private juce::AudioProcessorParameter::Listener, private juce::AsyncUpdater
{
public:
    Drm3rProcessor();
    ~Drm3rProcessor() override;

    // ---- slots (message thread)
    const drm::Slot& slot (int i) const { return slots[(size_t) i]; }
    const drm::Slot& current() const { return slots[(size_t) selected]; }
    int selectedSlot() const { return selected; }
    void select (int i, bool cue);
    template <typename F> void edit (F&& change) { editSlot (selected, std::forward<F> (change)); }
    template <typename F> void editSlot (int i, F&& change)
    {
        { const juce::ScopedLock l (stateLock); change (slots[(size_t) i]); }
        renderSlot (i);
        changed();
    }
    const drm::Performance& performance (int i) const { return shown[(size_t) i]; }

    // ---- global
    drm::Player player;
    bool noteNamesC3 = true;            // middle C = C3 (Logic, REM.DAW, Ableton) or C4
    void setPower (bool);
    bool power() const { return player.enabled.load(); }
    void setMap (int voice, int note);
    void usePreset (int index);
    void globalsChanged() { changed(); }

    juce::File writeMidi (int slotIndex, int bars);
    std::atomic<double> hostBpm { 120.0 };
    std::atomic<bool> hostPlaying { false };
    std::atomic<int> stateVersion { 0 };        // bumps when the host restores a session

    // ---- AudioProcessor
    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override { return true; }
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "DRM3R"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return true; }
    double getTailLengthSeconds() const override { return 0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

private:
    void renderSlot (int);
    void changed();
    void defaults();
    void parameterValueChanged (int, float) override;
    void parameterGestureChanged (int, bool) override {}
    void handleAsyncUpdate() override;

    std::array<drm::Slot, drm::kNumSlots> slots;
    std::array<drm::Performance, drm::kNumSlots> shown;
    int selected = 0;
    juce::CriticalSection stateLock;
    juce::AudioParameterBool* onParam = nullptr;
    juce::AudioParameterInt* slotParam = nullptr;
    juce::AudioParameterBool* fillParam = nullptr;
    std::atomic<int> slotFromHost { -1 };
    std::atomic<bool> restored { false };

    double lastPpq = -1.0e9;
    const bool standalone;
    PreviewKit kit;
    std::vector<drm::MidiIn> in;
    std::vector<drm::MidiOut> out;
};
