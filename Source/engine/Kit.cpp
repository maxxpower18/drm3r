#include "Types.h"

namespace drm
{
extern const GenreDef kStandardRock, kIndieRock, kIndiePop, kPop, kBlackMetal, kDoomMetal,
                      kGrunge, kPostPunk, kPunk, kSynthPop, kIndustrial;

const GenreDef& genre (int i)
{
    static const GenreDef* const all[kNumGenres] = { &kStandardRock, &kIndieRock, &kIndiePop, &kPop, &kBlackMetal, &kDoomMetal,
                                                     &kGrunge, &kPostPunk, &kPunk, &kSynthPop, &kIndustrial };
    return *all[i < 0 ? 0 : (i >= kNumGenres ? kNumGenres - 1 : i)];
}

const char* voiceName (int v)
{
    static const char* const n[NumVoices] = { "Kick", "Snare", "Rimshot", "Side Stick", "Closed Hat", "Half-Open Hat", "Open Hat", "Pedal Hat",
        "Ride", "Ride Bell", "Crash 1", "Crash 2", "China", "Splash", "High Tom", "Mid Tom", "Low Tom", "Floor Tom",
        "Clap", "Tambourine", "Cowbell", "Shaker" };
    return v >= 0 && v < NumVoices ? n[v] : "";
}
const char* voiceShort (int v)
{
    static const char* const n[NumVoices] = { "KICK", "SNARE", "RIM", "STICK", "CL HAT", "HALF HAT", "OP HAT", "PEDAL", "RIDE", "BELL",
        "CRASH 1", "CRASH 2", "CHINA", "SPLASH", "HI TOM", "MID TOM", "LOW TOM", "FLOOR", "CLAP", "TAMB", "COWBELL", "SHAKER" };
    return v >= 0 && v < NumVoices ? n[v] : "";
}
const char* pieceName (int p)
{
    static const char* const n[NumPieces] = { "Kick", "Snare", "Hats", "Cymbals", "Toms", "Perc" };
    return p >= 0 && p < NumPieces ? n[p] : "";
}
int pieceOf (int v)
{
    if (v == Kick) return PieceKick;
    if (v <= SideStick) return PieceSnare;
    if (v <= HatPedal) return PieceHats;
    if (v <= Splash) return PieceCymbals;
    if (v <= TomFloor) return PieceToms;
    return PiecePerc;
}

const std::vector<MapPreset>& mapPresets()
{
    //                         K   S   Rim Stk CH  HH  OH  PH  Rd  Bl  C1  C2  Chi Spl T1  T2  T3  T4  Clp Tam Cow Shk
    static const std::vector<MapPreset> p = {
        { "General MIDI",   {{ 36, 38, 38, 37, 42, 46, 46, 44, 51, 53, 49, 57, 52, 55, 50, 47, 45, 41, 39, 54, 56, 70 }} },
        { "V-Drums",        {{ 36, 38, 40, 37, 42, 26, 46, 44, 51, 53, 49, 57, 52, 55, 48, 45, 43, 41, 39, 54, 56, 70 }} },
        { "Basic 8", {{ 36, 38, 38, 37, 42, 46, 46, 42, 51, 51, 49, 49, 49, 49, 48, 48, 45, 45, 39, 42, 37, 42 }} },
        { "16 Pads", {{ 36, 37, 37, 38, 40, 41, 41, 40, 42, 43, 44, 45, 45, 44, 46, 47, 48, 49, 39, 50, 51, 50 }} },
    };
    return p;
}
} // namespace drm
