// Real-time side: follows the host, switches slots from MIDI keys, never allocates or locks.
#pragma once
#include "Types.h"
#include <atomic>
#include <bitset>
#include <memory>

namespace drm
{
struct SlotAudio
{
    Performance main, fill;
    struct Mark { double beat; int slot; };
    std::vector<Mark> marks;            // songs only: which slot plays from where
};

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
    void setSong (std::unique_ptr<SlotAudio> s) { setSlot (kSong, std::move (s)); }
    void collectGarbage();

    std::atomic<bool> enabled { true }, switchOnBar { true }, learning { false };
    std::atomic<int> mode { 0 }, baseNote { 48 };
    void setKit (const KitView&);
    std::atomic<int> requestSlot { -1 };        // from the screen
    std::atomic<bool> requestFill { false }, preview { false };
    std::atomic<int> auditionNote { -1 };       // note + 128 * velocity
    std::atomic<bool> songOn { false }, previewSong { false };  // follow the song in the DAW / with the Preview button
    std::atomic<double> songStart { 0.0 };      // where the song sits in the project, in beats
    std::atomic<double> previewSeek { -1.0 };   // jump there, if Preview is playing the song
    std::atomic<double> previewFrom { 0.0 };    // where Preview starts in the song
    void allNotesOff() { releaseKeys = true; }  // audio thread: the host asked for silence

    // ---- for the screen
    std::atomic<int> playingSlot { -1 }, queuedSlot { -1 }, lastNoteIn { -1 };
    std::atomic<double> position { -1.0 };      // beats into the slot, -1 when silent
    std::atomic<double> songPosition { -1.0 };  // beats into the song, -1 when it isn't playing
    std::array<std::atomic<uint32_t>, NumVoices> hitCount {};
    std::array<std::atomic<int>, NumVoices> hitVel {};

    // ---- audio thread
    void process (const Host&, int numSamples, const std::vector<MidiIn>& in, std::vector<MidiOut>& out);
    int currentSlot() const { return slot; }

    static constexpr int kSong = kNumSlots;     // the song sits behind the last slot
    static constexpr int kFillOffset = kNumSlots, kStopOffset = kNumSlots + 1;

private:
    struct Active { int note = -1, channel = 10, left = 0; };

    struct Block { double start = 0, beatsPerSample = 0; int samples = 0; };
    void emit (const Performance&, double origin, bool loops, double from, double to, double notBefore, double notAfter, const Block&, std::vector<MidiOut>&);
    void crashInto (double from, double to, const Block&, std::vector<MidiOut>&);
    void playSong (double t0, double t1, bool jumped, const Block&, const std::vector<MidiIn>&, std::vector<MidiOut>&);
    void passOn (const MidiIn&, std::vector<MidiOut>&);
    bool wasPassed (const MidiIn& e) const { return ! e.on && passed[(size_t) ((e.channel - 1) * 128 + e.note)]; }
    void render (double t0, double t1, const Block&, std::vector<MidiOut>&);
    void play (int voice, int alt, int vel, int sample, std::vector<MidiOut>&, bool grace = false);
    KitView readKit() const;
    void noteOn (int note, int vel, int channel, int sample, std::vector<MidiOut>&);
    void allOff (std::vector<MidiOut>&, int sample);
    void start (int newSlot, double at, double origin);
    void trigger (int newSlot, double at);
    double barOf (double ppq) const;

    std::array<std::atomic<SlotAudio*>, kNumSlots + 1> incoming;
    std::array<SlotAudio*, kNumSlots + 1> current {};
    static constexpr int kTrash = 256;
    std::array<SlotAudio*, kTrash> trash {};
    std::atomic<int> trashWrite { 0 }, trashRead { 0 };

    std::array<Active, 64> active;
    std::bitset<16 * 128> passed;   // your own notes currently sounding: their note-offs must always get through
    bool releaseKeys = false, wasSong = false;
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
    std::array<std::atomic<int>, kOutputs> kitTrims;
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
