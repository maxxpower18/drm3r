// DRM3R engine - shared types. No JUCE here, so everything can be unit-tested alone.
#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace drm
{
// ---------------------------------------------------------------- kit
enum Voice : int
{
    Kick, Snare, Rim, SideStick,
    HatClosed, HatHalf, HatOpen, HatPedal,
    Ride, RideBell, Crash1, Crash2, China, Splash,
    TomHi, TomMid, TomLow, TomFloor,
    Clap, Tamb, Cowbell, Shaker,
    PulseBeat, Pulse8, PulseOff, Pulse16,       // steady parts, only heard when one of your extra drums asks for them
    NumVoices
};
constexpr uint8_t kSilent = 255;

enum Piece : int { PieceKick, PieceSnare, PieceHats, PieceCymbals, PieceToms, PiecePerc, NumPieces };

const char* voiceName (int voice);
const char* pieceName (int piece);
int pieceOf (int voice);

// ---------------------------------------------------------------- your kit
// Nine drums every sampler has, plus extras that stay silent until you name them, switch them
// on and choose what they play. Anything a drummer plays on a drum you don't have moves to the
// nearest one you do.
constexpr int kBasics = 9, kExtras = 8, kOutputs = kBasics + kExtras;
int basicVoice (int basic);                 // which written part each basic drum plays
const char* basicName (int basic);

struct Role { const char* name; int voice; bool layer; const char* hint; };     // hint: words in a drum's name that suggest this role
const std::vector<Role>& roles();           // [0] is "nothing yet"
int guessRole (const std::string& drumName);

struct Extra { std::string name; bool on = false; int note = -1; int role = 0; int trim = 0; };
constexpr int kTrimMax = 10;                // loudness trim runs from -10 to +10
struct Kit
{
    std::array<int, kBasics> notes {{ 36, 38, 42, 46, 51, 49, 50, 47, 43 }};    // General MIDI
    std::array<int, kBasics> trims {};
    std::array<Extra, kExtras> extras;
    int channel = 10, velMin = 1, velMax = 127;
};

// The same thing without strings, for the audio thread
struct KitView
{
    std::array<int16_t, kBasics> notes {};
    struct X { int16_t note = -1; int8_t role = 0; };       // role 0 = off
    std::array<X, kExtras> extras {};
    std::array<int8_t, kOutputs> trims {};
    int channel = 10, velMin = 1, velMax = 127;
};
KitView viewOf (const Kit&);
float foldLevel (int voice);                // how hard to hit the stand-in when a drum is missing
int mapVelocity (int vel, int velMin, int velMax);
int trimmed (int vel, int trim);            // up lifts the quiet notes most, down turns everything down
inline int finalVelocity (const KitView& k, int output, int vel) { return mapVelocity (trimmed (vel, k.trims[(size_t) output]), k.velMin, k.velMax); }

// ---------------------------------------------------------------- written material
// Lanes are strings, one character per grid step; short lanes repeat to fill the pattern.
//  kick  : X accent  x normal  o soft
//  snare : X accent  x normal  m medium  g ghost  s side-stick  f flam  d drag  b buzz  k clap  K snare+clap
//  cym   : h/H closed  i quiet closed  l/L half-open  o/O open  p pedal  r/R ride  b bell
//          c/C crash 1  e/E crash 2  n china  z splash     (capital = accent)
//  tom   : 1-4 high..floor   A B D F the same, accented   a u v w the same, soft
//  perc  : t/T tambourine  k/K clap  w cowbell  s/S shaker
// grid   : 's' = 16 steps a bar, 't' = 12 (8th triplets), 'x' = 24 (16th triplets)
struct PatternDef
{
    const char* name = "";
    const char* kick = "";
    const char* snare = "";
    const char* cym = "";
    const char* tom = "";
    const char* perc = "";
    char grid = 's';
};

struct FillDef
{
    const char* tags;   // which drummers reach for it
    int complexity;     // 1..5
    int beats;          // 1, 2 or 4
    const char* kick;
    const char* snare;
    const char* cym;
    const char* tom;
    char grid = 's';
};

enum Accent : int { AccDown, AccUp, AccFlat, AccHeavy, AccLilt };

struct DrummerDef
{
    const char* name;
    const char* blurb;
    Accent accent;                              // how the leading hand leans on the bar
    float backbeat, ghost, hat, kick;           // touch: relative loudness of each voice
    float jitter, kickMs, snareMs, hatMs;       // pocket: looseness and where each limb sits (ms)
    float swing, velVar;
    float busy, ghosty, openy, rush;            // taste: extra kicks, ghosts, open hats; rushing in fills (ms)
    const char* kickSpots;                      // 16 digits: where extra kicks like to land
    const char* ghostSpots;                     // 16 digits: where extra ghost notes like to land
    const char* fillTags;
    bool machine;                               // programmed: tight, may exceed two hands
    const char* takeCym;                        // 15 codes: this drummer's own take on the genre's 15 patterns
    const char* takeKick;
    const char* takeSnare;
    std::array<PatternDef, 10> own;             // the drummer's 10 personal patterns
};

struct GenreDef
{
    const char* name;
    int bpm;
    std::array<PatternDef, 15> patterns;
    std::array<DrummerDef, 3> drummers;
};

constexpr int kNumGenres = 11;
const GenreDef& genre (int index);
const std::vector<FillDef>& fills();

// ---------------------------------------------------------------- what the user sets, per slot
enum class Hands : int { Auto, Hat, Open, Ride, Crash, Toms, Count };
enum class TimeFeel : int { Half, Normal, Double, Count };

constexpr int kNumSlots = 20;
constexpr int kSeqSteps = 32;
constexpr int kCycleBars = 16;

struct Slot
{
    std::string name;
    int genre = 0, drummer = 0;
    int pattern = 0;                // 0-14 genre patterns, 15-24 the drummer's own
    // Which shuffle each part is on (0 = as written). They move together unless you lock some.
    enum Part : int { PartKick, PartSnare, PartHands, PartToms, NumParts };
    std::array<int, NumParts> take {};
    uint8_t locks = 0;              // bit per Part: Shuffle leaves these alone
    bool shuffled() const { for (int t : take) if (t > 0) return true; return false; }

    float complexity = 0.5f, intensity = 0.62f;
    float swing = 0.0f, feel = 0.5f, humanize = 0.5f, dynamics = 0.5f, ghosts = 0.5f, hats = 0.5f;
    bool swing8 = false;            // swing 8ths instead of 16ths

    int fillEvery = 4;              // bars; 0 = off
    int fillStart = 0;              // 0 = drummer decides, 1..4 = that beat
    float fillComplexity = 0.5f, fillIntensity = 0.6f;
    bool crash = true;

    Hands hands = Hands::Auto;
    TimeFeel time = TimeFeel::Normal;
    uint8_t mutes = 0;              // bit per Piece

    bool ownKick = false, ownSnare = false;
    int seqBars = 1;                // 1 or 2
    std::array<uint8_t, kSeqSteps> kickSteps {};    // 0 off, 1 soft, 2 normal, 3 accent
    std::array<uint8_t, kSeqSteps> snareSteps {};
};

// ---------------------------------------------------------------- a rendered performance
struct Note
{
    double beat;        // quarter notes from the start of the performance, on the (swung) grid
    float ms;           // human timing offset
    uint8_t voice;
    uint8_t vel;        // 1..127
    uint8_t alt = kSilent;      // where it goes if the kit has no such drum
};

extern const int roleVoice[];       // roles() without the names, for the audio thread
extern const bool roleLayer[];

// Sends one written note to the drums that should play it: out (midi note, velocity, output index)
template <typename F> int route (const KitView& k, int voice, int alt, int vel, F&& out)
{
    static constexpr int8_t basicOf[NumVoices] = { 0, 1, -1, -1, 2, -1, 3, -1, 4, -1, 5, -1, -1, -1, 6, 7, -1, 8, -1, -1, -1, -1, -1, -1, -1, -1 };
    for (int pass = 0; pass < 2; ++pass)
    {
        bool found = false;
        if (const int b = basicOf[voice]; b >= 0) { out ((int) k.notes[(size_t) b], vel, b); found = true; }
        else
            for (int e = 0; e < kExtras; ++e)
                if (const auto& x = k.extras[(size_t) e]; x.role > 0 && x.note >= 0 && ! roleLayer[x.role] && roleVoice[x.role] == voice)
                    { out ((int) x.note, vel, kBasics + e); found = true; }
        if (found)
        {
            for (int e = 0; e < kExtras; ++e)
                if (const auto& x = k.extras[(size_t) e]; x.role > 0 && x.note >= 0 && roleLayer[x.role] && roleVoice[x.role] == voice)
                    out ((int) x.note, vel, kBasics + e);
            return voice;
        }
        if (alt >= NumVoices) return -1;
        const float f = foldLevel (voice); vel = vel * f < 1.0f ? 1 : (int) ((float) vel * f + 0.5f);
        voice = alt; alt = kSilent;
    }
    return -1;
}

struct Performance
{
    double lengthBeats = 0;
    std::vector<Note> notes;    // sorted by beat
};

// ---------------------------------------------------------------- a whole song
enum class Lead : int { Auto, Build, Fill, PullBack, Stop, Straight, Count };       // how a section hands over to the next
enum class Ending : int { None, Hit, Big, Count };
struct Section { int slot = 0, bars = 8; Lead lead = Lead::Auto; };
struct Song
{
    std::vector<Section> sections;
    Ending ending = Ending::Big;
    int startBar = 1;               // the bar of your project where the song begins
    static constexpr int kMaxSections = 48, kMaxBars = 64;
    int bars() const { int n = 0; for (const auto& s : sections) n += s.bars; return n + (sections.empty() || ending == Ending::None ? 0 : 1); }
};
} // namespace drm
