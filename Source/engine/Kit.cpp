#include "Types.h"
#include <algorithm>
#include <cmath>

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
    static const char* const n[NumVoices] = { "Kick", "Snare", "Rimshot", "Side Stick", "Closed Hat", "Half-Open Hat", "Open Hat", "Foot Hat",
        "Ride", "Ride Bell", "Crash", "Second Crash", "China", "Splash", "High Tom", "Mid Tom", "Low Tom", "Floor Tom",
        "Clap", "Tambourine", "Cowbell", "Shaker", "Every beat", "8th notes", "Off-beats", "16th notes" };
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

int basicVoice (int b)
{
    static const int v[kBasics] = { Kick, Snare, HatClosed, HatOpen, Ride, Crash1, TomHi, TomMid, TomFloor };
    return v[b];
}
const char* basicName (int b) { return voiceName (basicVoice (b)); }

const std::vector<Role>& roles()
{
    static const std::vector<Role> r = {
        { "Nothing yet", -1, false, "" },
        { "Side stick parts", SideStick, false, "side stick,sidestick,cross,x-stick,xstick,stick" },
        { "Rimshots", Rim, false, "rim" },
        { "Half-open hats", HatHalf, false, "half,loose" },
        { "Foot hats", HatPedal, false, "foot,pedal" },
        { "Ride bell parts", RideBell, false, "bell" },
        { "Second crash", Crash2, false, "crash" },
        { "China parts", China, false, "china" },
        { "Splashes", Splash, false, "splash" },
        { "Low tom parts", TomLow, false, "tom" },
        { "Clap parts", Clap, false, "clap,snap" },
        { "Tambourine parts", Tamb, false, "" },
        { "Cowbell parts", Cowbell, false, "cowbell,cow,block,metal,clank" },
        { "Shaker parts", Shaker, false, "" },
        { "Along with the kick", Kick, true, "kick,sub,808,boom,layer" },
        { "Along with the snare", Snare, true, "snare,noise" },
        { "Along with the crash", Crash1, true, "impact,gong" },
        { "Every beat", PulseBeat, false, "click,tick" },
        { "8th notes", Pulse8, false, "tamb" },
        { "Off-beats", PulseOff, false, "" },
        { "16th notes", Pulse16, false, "shak,maraca,cabasa,egg" } };
    return r;
}
// plain copies for route(), which runs on the audio thread
const int roleVoice[]  = { -1, SideStick, Rim, HatHalf, HatPedal, RideBell, Crash2, China, Splash, TomLow, Clap, Tamb, Cowbell, Shaker, Kick, Snare, Crash1, PulseBeat, Pulse8, PulseOff, Pulse16 };
const bool roleLayer[] = { false, false, false, false, false, false, false, false, false, false, false, false, false, false, true, true, true, false, false, false, false };

int guessRole (const std::string& name)
{
    std::string n; for (char c : name) n += (char) (c >= 'A' && c <= 'Z' ? c + 32 : c);
    for (int i = 1; i < (int) roles().size(); ++i)
    {
        const std::string h = roles()[(size_t) i].hint;
        for (size_t a = 0; a < h.size();)
        {
            size_t b = h.find (',', a); if (b == std::string::npos) b = h.size();
            const std::string word = h.substr (a, b - a);
            // "cowbell" must not be taken for a ride bell
            if (! word.empty() && n.find (word) != std::string::npos && ! (word == "bell" && n.find ("cow") != std::string::npos)) return i;
            a = b + 1;
        }
    }
    return 0;
}

KitView viewOf (const Kit& k)
{
    KitView v;
    for (int i = 0; i < kBasics; ++i) { v.notes[(size_t) i] = (int16_t) k.notes[(size_t) i]; v.trims[(size_t) i] = (int8_t) k.trims[(size_t) i]; }
    for (int i = 0; i < kExtras; ++i)
        if (const auto& x = k.extras[(size_t) i]; x.on) { v.extras[(size_t) i] = { (int16_t) x.note, (int8_t) x.role }; v.trims[(size_t) (kBasics + i)] = (int8_t) x.trim; }
    v.channel = k.channel; v.velMin = k.velMin; v.velMax = k.velMax;
    return v;
}

int trimmed (int vel, int trim)
{
    if (trim == 0 || vel <= 0) return vel;
    const float v = (float) vel / 127.0f, t = (float) trim / (float) kTrimMax;
    const float out = t > 0 ? std::pow (v, 1.0f / (1.0f + 0.9f * t)) : v * (1.0f + 0.65f * t);
    return std::max (1, std::min (127, (int) std::lround (out * 127.0f)));
}

float foldLevel (int v)
{
    switch (v)
    {
        case SideStick: return 0.62f;  case HatHalf: return 0.93f;  case HatPedal: return 0.62f;  case Splash: return 0.72f;
        case China: return 0.96f;      case Clap: return 0.90f;     case Tamb: case Cowbell: case Shaker: return 0.80f;
        default: return 1.0f;
    }
}
} // namespace drm
