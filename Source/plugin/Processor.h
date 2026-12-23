#pragma once
#include "../engine/Performer.h"
#include "../engine/Player.h"
#include "Presets.h"
#include "PreviewKit.h"
#include <juce_audio_processors/juce_audio_processors.h>
#include <optional>

class Drm3rProcessor : public juce::AudioProcessor, private juce::AudioProcessorParameter::Listener, private juce::AsyncUpdater, private juce::Timer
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
        songStale = true;
        changed();
    }
    const drm::Performance& performance (int i) { if (stale[(size_t) i]) renderSlot (i); return shown[(size_t) i]; }

    // ---- shuffling: Back undoes shuffles, and loading a favorite
    bool shuffle();
    bool canGoBack() const { return ! past[(size_t) selected].empty() || current().shuffled(); }
    void goBack();
    void forgetPast() { past[(size_t) selected].clear(); }      // a different pattern is a new start

    // ---- starred grooves, shared by every project
    PresetFolder favorites { "Favorites", ".drm3rgroove" };
    bool isStarred() const;
    juce::String toggleStar();                                  // returns what happened, for the screen
    bool loadFavorite (const juce::String& name);
    void readFavorites();

    // ---- the song
    const drm::Song& song() const { return arrangement; }
    template <typename F> void editSong (F&& change)
    {
        songBefore = arrangement;
        { const juce::ScopedLock l (stateLock); change (arrangement); }
        songChanged();
    }
    bool canUndoSong() const { return songBefore.has_value(); }
    void undoSong() { if (songBefore) { std::swap (*songBefore, arrangement); songChanged(); } }
    const std::array<drm::Slot, drm::kNumSlots>& allSlots() const { return slots; }
    juce::File writeSong();

    // ---- global
    drm::Player player;
    bool noteNamesC3 = true;            // middle C = C3 (Logic, REM.DAW, Ableton) or C4
    void setPower (bool);
    bool power() const { return player.enabled.load(); }
    const drm::Kit& kit() const { return drums; }
    template <typename F> void editKit (F&& change)
    {
        { const juce::ScopedLock l (stateLock); change (drums); }
        player.setKit (drm::viewOf (drums));
        ++kitVersion;
        changed();
    }
    int kitVersion = 0;
    void globalsChanged() { changed(); }

    // ---- presets (message thread)
    PresetFolder kitPresets { "Kit Maps", ".drm3rkit" }, setups { "Presets", ".drm3r" };
    juce::String kitPresetName, setupName;      // what was last loaded or saved
    bool saveKit (const juce::String& name);
    bool loadKit (const juce::String& name);
    bool saveSetup (const juce::String& name);
    bool loadSetup (const juce::String& name, bool withKit);
    void startFresh();
    juce::ValueTree snapshot() { return everything(); }
    void bringBack (const juce::ValueTree& t) { setupName = t.getProperty ("setup").toString(); kitPresetName = t.getProperty ("kitName").toString(); restore (t, true); changed(); }

    juce::File writeMidi (int slotIndex, int bars);
    std::atomic<double> hostBpm { 120.0 };
    std::atomic<bool> hostPlaying { false };
    int dragBars = 8;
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
    void renderSong();
    void songChanged() { player.songStart = (arrangement.startBar - 1) * 4.0; songStale = true; ++stateVersion; changed(); }
    struct Past { bool whole; drm::Slot slot; };
    std::array<std::vector<Past>, drm::kNumSlots> past;
    juce::StringArray starredKeys, starredNames;
    drm::Song arrangement;
    std::optional<drm::Song> songBefore;
    drm::Performance songNotes;
    std::array<bool, drm::kNumSlots> stale {};
    bool songStale = true;
    juce::MidiBuffer others;
    void changed() { dirty = true; }
    juce::ValueTree everything();
    void restore (const juce::ValueTree&, bool withKit);
    void timerCallback() override;
    void defaults();
    void parameterValueChanged (int, float) override;
    void parameterGestureChanged (int, bool) override {}
    void handleAsyncUpdate() override;
    juce::ValueTree incoming;       // a session restored from another thread, waiting for the message thread

    std::array<drm::Slot, drm::kNumSlots> slots;
    std::array<drm::Performance, drm::kNumSlots> shown;
    drm::Kit drums;
    bool dirty = false;
    double renderedBpm = 120.0;
    int selected = 0;
    juce::CriticalSection stateLock;
    juce::AudioParameterBool* onParam = nullptr;
    juce::AudioParameterInt* slotParam = nullptr;
    juce::AudioParameterBool* fillParam = nullptr;
    std::atomic<int> slotFromHost { -1 };
    std::atomic<bool> restored { false };

    double lastPpq = -1.0e9;
    const bool standalone;
    PreviewKit sounds;
    std::array<std::atomic<int>, 128> soundFor;     // standalone app: which built-in sound a note makes
    std::vector<drm::MidiIn> in;
    std::vector<drm::MidiOut> out;
};
