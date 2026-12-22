// Real-time side: follows the host, switches slots from MIDI keys, never allocates or locks.
#pragma once
#include "Types.h"
#include <atomic>
#include <memory>

namespace drm
{
struct SlotAudio { Performance main, fill; };

struct MidiIn  { int sample; int note; int velocity; bool on; int channel; };
struct MidiOut { int sample; int note; int velocity; int channel; };      // velocity 0 = note off

struct Host
{
    bool playing = false;
    double ppq = 0, bpm = 120, sampleRate = 48000;
    double barStart = 0;            // ppq of the current bar line, if the host tells us
    bool hasBarStart = false;
};

enum class PlayMode : int { Follow, Keys };     // Follow: slot loops with the song. Keys: only while a slot note is held.

class Player
{
public:
    Player();
    ~Player();

    // ---- message thread
    void setSlot (int index, std::unique_ptr<SlotAudio>);
    void collectGarbage();

    std::atomic<bool> enabled { true }, switchOnBar { true }, learning { false };
    std::atomic<int> mode { 0 }, baseNote { 48 };
    void setKit (const KitView&);
    std::atomic<int> requestSlot { -1 };        // from the screen
    std::atomic<bool> requestFill { false }, preview { false };
    std::atomic<int> auditionNote { -1 };

    // ---- for the screen
    std::atomic<int> playingSlot { -1 }, queuedSlot { -1 }, lastNoteIn { -1 };
    std::atomic<double> position { -1.0 };      // beats into the slot, -1 when silent
    std::array<std::atomic<uint32_t>, NumVoices> hitCount {};
    std::array<std::atomic<int>, NumVoices> hitVel {};

    // ---- audio thread
    void process (const Host&, int numSamples, const std::vector<MidiIn>& in, std::vector<MidiOut>& out);
    int currentSlot() const { return slot; }

    static constexpr int kFillOffset = kNumSlots, kStopOffset = kNumSlots + 1;

private:
    struct Active { int note = -1, channel = 10, left = 0; };

    void render (double t0, double t1, double blockStart, double beatsPerSample, int numSamples, std::vector<MidiOut>&);
    void play (int voice, int alt, int vel, int sample, std::vector<MidiOut>&, bool grace = false);
    KitView readKit() const;
    void noteOn (int note, int vel, int channel, int sample, std::vector<MidiOut>&);
    void allOff (std::vector<MidiOut>&, int sample);
    void start (int newSlot, double at, double origin);
    void trigger (int newSlot, double at);
    double barOf (double ppq) const;

    std::array<std::atomic<SlotAudio*>, kNumSlots> incoming;
    std::array<SlotAudio*, kNumSlots> current {};
    static constexpr int kTrash = 256;
    std::array<SlotAudio*, kTrash> trash {};
    std::atomic<int> trashWrite { 0 }, trashRead { 0 };

    std::array<Active, 64> active;
    int heldStack[32] = {}; int heldCount = 0;

    int slot = 0;                   // what plays (Follow) / last triggered (Keys)
    bool sounding = false, stopped = false;
    double origin = 0, startPpq = 0, barOrigin = 0;
    int pending = -1; double pendingAt = 0;
    double fillUntil = -1.0e9, crashAt = -1.0e9; bool fillHeld = false;
    bool wasPlaying = false, wasEnabled = true;
    double expected = 0, previewPpq = 0;
    double bpm = 120, sampleRate = 48000;
    // the kit crosses to the audio thread as plain numbers
    std::array<std::atomic<int>, kBasics> kitNotes;
    std::array<std::atomic<int>, kExtras> kitExtras;    // note * 256 + role, 0 = off
    std::atomic<int> kitChannel { 10 }, kitMin { 1 }, kitMax { 127 };
    KitView kit;
    std::array<int64_t, 128> noteStart {};
    int64_t clock = 0;
    std::array<int64_t, NumVoices> lastPlayed {};
};

// Standard MIDI file (type 0, 960 ticks per quarter) of the first `bars` bars
std::vector<uint8_t> midiFile (const Performance&, int bars, double bpm, const KitView&, const std::string& name);
} // namespace drm
