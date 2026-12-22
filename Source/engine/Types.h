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
    NumVoices
};

enum Piece : int { PieceKick, PieceSnare, PieceHats, PieceCymbals, PieceToms, PiecePerc, NumPieces };

const char* voiceName (int voice);
const char* voiceShort (int voice);
const char* pieceName (int piece);
int pieceOf (int voice);

using NoteMap = std::array<int, NumVoices>;
struct MapPreset { const char* name; NoteMap map; };
const std::vector<MapPreset>& mapPresets();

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
    int shuffle = 0;                // 0 = as written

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
};

struct Performance
{
    double lengthBeats = 0;
    std::vector<Note> notes;    // sorted by beat
};
} // namespace drm
