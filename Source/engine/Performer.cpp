#include "Performer.h"
#include "Rng.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>

namespace drm
{
namespace
{
float clamp01 (float v) { return v < 0 ? 0.0f : (v > 1 ? 1.0f : v); }
float lerp (float a, float b, float t) { return a + (b - a) * t; }
bool has (const char* set, char c) { return c != 0 && std::strchr (set, c) != nullptr; }
bool backbeat (char c) { return has ("XxRKkfds", c); }
bool hatType (char c) { return has ("hHilLoOp", c); }

int perBarOf (char grid) { return grid == 't' ? 12 : (grid == 'x' ? 24 : 16); }

std::string tile (const std::string& lane, int total)
{
    if (lane.empty())
        return std::string ((size_t) total, '.');
    std::string out ((size_t) total, '.');
    for (int i = 0; i < total; ++i)
        out[(size_t) i] = lane[(size_t) i % lane.size()];
    return out;
}

bool blank (const std::string& s) { return s.find_first_not_of ('.') == std::string::npos; }
int count (const std::string& s) { return (int) (s.size() - (size_t) std::count (s.begin(), s.end(), '.')); }

// the character class of the leading hand: which instrument it is on
char leadOf (const std::string& c)
{
    int n[6] = {};
    for (char ch : c)
    {
        if (has ("hHi", ch)) ++n[0];
        else if (has ("lL", ch)) ++n[1];
        else if (has ("oO", ch)) ++n[2];
        else if (has ("rRb", ch)) ++n[3];
        else if (has ("cCeE", ch)) ++n[4];
        else if (ch == 'n') ++n[5];
    }
    // off-beat open hats don't make it an open-hat groove
    if (n[0] > 0 && n[2] <= n[0]) n[2] = 0;
    return "hlorcn"[std::max_element (n, n + 6) - n];
}

std::string repeatTo (const std::string& unit, const Lanes& L) { return tile (unit, L.perBar * L.bars); }
char upper (char c) { return (char) (c >= 'a' && c <= 'z' ? c - 32 : c); }

// ---------------------------------------------------------------- drummer's takes
void takeCym (Lanes& L, char code)
{
    const bool trip = L.perBar != 16;
    const int q = L.perBar / 4;                     // steps per beat
    const bool noHand = blank (L.c);
    const char lead = noHand ? 'h' : leadOf (L.c);
    const char loud = lead == 'n' ? 'n' : upper (lead);

    auto every = [&] (int step, char on, char off)  // on = quarter notes, off = the rest
    {
        std::string s ((size_t) (L.perBar * L.bars), '.');
        for (int i = 0; i < (int) s.size(); i += step)
            s[(size_t) i] = i % q == 0 ? on : off;
        return s;
    };
    auto swap = [&] (char normal, char accent)
    {
        for (auto& ch : L.c)
            if (ch != '.' && ch != 'p')
                ch = (ch >= 'A' && ch <= 'Z') ? accent : normal;
    };

    if (noHand)
    {
        // no cymbal written: only add one when the take really asks for it
        if (code == 'r') L.c = every (q, 'r', 'r');
        else if (code == 'b') L.c = every (q, 'b', 'b');
        else if (code == 'l') L.c = every (q * 2, 'l', 'l');
        else if (code == 'c' || code == 'n') L.c = every (q * 2, code, code);
        else if (code != 'k' && code != 'f') L.c = every (q, 'p', 'p');
        return;
    }

    switch (code)
    {
        case '8': L.c = trip ? repeatTo (q == 3 ? std::string { loud, '.', lead } : std::string { loud, '.', '.', '.', lead, '.' }, L)
                             : every (2, loud, lead); break;
        case '4': L.c = every (q, loud, loud); break;
        case '6': L.c = trip ? every (q == 3 ? 1 : 2, lead == 'r' ? 'R' : 'H', lead == 'r' ? 'r' : 'h')
                             : every (1, lead == 'r' ? 'R' : 'H', lead == 'r' ? 'r' : 'h'); break;
        case 'u': L.c = trip ? repeatTo (q == 3 ? "h.o" : "h...o.", L) : repeatTo ("h.O.", L); break;
        case 'd': L.c = trip ? repeatTo (q == 3 ? "hho" : "h.h.o.", L) : repeatTo ("hhOh", L); break;
        case 'e': L.c = trip ? repeatTo (q == 3 ? "hh." : "h.h...", L) : repeatTo ("h.hhh.hh", L); break;
        case 'i': L.c = trip ? repeatTo (q == 3 ? "hii" : "h.i.i.", L) : repeatTo ("hihi", L); break;
        case 'r': swap ('r', 'R'); break;
        case 'b': swap ('r', 'R'); for (int i = 0; i < (int) L.c.size(); i += q) if (L.c[(size_t) i] != '.') L.c[(size_t) i] = 'b'; break;
        case 'l': swap ('l', 'L'); break;
        case 'c': L.c = every (q, 'C', 'c'); break;
        case 'n': L.c = every (q, 'n', 'n'); break;
        case 'p':
            for (int b = 0; b < L.bars; ++b)
            {
                const int e = b * L.perBar + L.perBar - (trip ? L.perBar / 12 : 2);
                if (has ("oO", L.c[(size_t) e])) L.c[(size_t) (b * L.perBar + (trip ? L.perBar / 2 - L.perBar / 12 : 6))] = 'O';
                else L.c[(size_t) e] = 'O';
            }
            break;
        case 'f':
            if (blank (L.t))
            {
                for (size_t i = 0; i < L.c.size(); ++i)
                    if (L.c[i] != '.')
                        L.t[i] = (L.c[i] >= 'A' && L.c[i] <= 'Z') || (int) i % q == 0 ? 'F' : '4';
            }
            L.c = repeatTo (std::string ((size_t) L.perBar, '.'), L);
            break;
        default: break;
    }
}

void takeKick (Lanes& L, char code)
{
    const int n = L.perBar, q = n / 4;
    const bool trip = n != 16;
    for (int b = 0; b < L.bars; ++b)
    {
        auto K = [&] (int i) -> char& { return L.k[(size_t) (b * n + i)]; };
        auto clear = [&] (int i) { return K (i) == '.' && ! has ("XRKf", L.s[(size_t) (b * n + i)]); };
        switch (code)
        {
            case 's':
            {
                bool removed = false;
                for (int i = 1; i < n; ++i)
                    if (K (i) == 'o') { K (i) = '.'; removed = true; }
                for (int i = n - 1; i > 0 && ! removed; --i)
                    if (K (i) != '.' && i % q != 0) { K (i) = '.'; removed = true; }
                for (int i = n - 1; i > 0 && ! removed; --i)
                    if (K (i) != '.') { K (i) = '.'; removed = true; }
                break;
            }
            case 'p':
                if (b == L.bars - 1)
                {
                    if (trip) { if (clear (n - 1)) K (n - 1) = 'x'; }
                    else if (clear (14)) K (14) = 'x';
                    else if (clear (15)) K (15) = 'x';
                }
                break;
            case 'a':
                if (trip) { if (clear (n / 2 - 1)) K (n / 2 - 1) = 'x'; }
                else if (K (8) != '.' && clear (7)) { K (7) = 'X'; K (8) = '.'; }
                else if (clear (6)) K (6) = 'x';
                else if (clear (10)) K (10) = 'x';
                break;
            case 'd':
            {
                static const int s16[] = { 7, 2, 10, 14, 11, 3 }, s12[] = { 5, 11, 8, 2 };
                const int* c = trip ? s12 : s16;
                const int m = trip ? 4 : 6, mul = trip ? n / 12 : 1;
                for (int i = 0; i < m; ++i)
                    if (clear (c[i] * mul)) { K (c[i] * mul) = 'x'; break; }
                break;
            }
            case 'f':
                for (int i = 0; i < n; ++i)
                    K (i) = i % q == 0 ? 'X' : (! trip && i == 14 && b == L.bars - 1 && K (i) != '.' ? 'x' : '.');
                break;
            case 'x':
            {
                bool all = true;
                for (int i = n - q; i < n; ++i) all = all && K (i) != '.';
                for (int i = all ? 0 : n - q; i < n; ++i) if (K (i) == '.') K (i) = 'x';
                break;
            }
            case 'o':
            {
                const int by = trip ? n / 12 : 2;
                for (int i = n / 2; i + by < n; ++i)
                    if (K (i) != '.' && clear (i + by)) { K (i + by) = K (i); K (i) = '.'; break; }
                break;
            }
            case 'h':
                for (int i = 0; i < n; ++i)
                    if (has ("XRKf", L.s[(size_t) (b * n + i)]) && K (i) == '.') K (i) = 'x';
                break;
            default: break;
        }
    }
}

void takeSnare (Lanes& L, char code)
{
    const int n = L.perBar;
    const bool trip = n != 16;
    if (blank (L.s))
        return;
    for (int b = 0; b < L.bars; ++b)
    {
        auto S = [&] (int i) -> char& { return L.s[(size_t) (b * n + i)]; };
        int first = -1, last = -1;
        for (int i = 0; i < n; ++i)
            if (backbeat (S (i))) { if (first < 0) first = i; last = i; }

        auto ghostAt = [&] (std::initializer_list<int> spots)
        {
            for (int i : spots) if (S (i) == '.') S (i) = 'g';
        };
        switch (code)
        {
            case 'g': if (trip) ghostAt ({ 5 * n / 12, 8 * n / 12 }); else ghostAt ({ 7, 9 }); break;
            case 'G': if (trip) ghostAt ({ 2 * n / 12, 5 * n / 12, 8 * n / 12, 11 * n / 12 }); else ghostAt ({ 3, 7, 9, 15 }); break;
            case 'f': if (last >= 0) S (last) = 'f'; break;
            case 'd': if (last >= 0) S (last) = 'd'; break;
            case 'e': { const int i = trip ? n - n / 12 : 14; if (S (i) == '.') S (i) = 'x'; else if (S (n - 1) == '.') S (n - 1) = 'x'; break; }
            case 'c': for (int i = 0; i < n; ++i) if (has ("XxRk", S (i))) S (i) = 'K'; break;
            case 'x': for (int i = 0; i < n; ++i) if (has ("XxRKfd", S (i))) S (i) = 's'; break;
            case 'X': for (int i = 0; i < n; ++i) if (has ("XxK", S (i))) S (i) = 'R'; break;
            case '1': if (first >= 0 && last > first) S (first) = '.'; break;
            case 't': for (int i = 0; i < n; ++i) if (backbeat (S (i))) L.t[(size_t) (b * n + i)] = 'F'; break;
            default: break;
        }
    }
}

uint32_t seedFor (const Slot& s)
{
    return mix (mix (mix (0xD3A3Eu, (uint32_t) s.genre * 31u + (uint32_t) s.drummer), (uint32_t) s.pattern), (uint32_t) s.shuffle);
}

Lanes written (int g, int d, int pattern)
{
    const auto& G = genre (g);
    const auto& D = G.drummers[(size_t) d];
    if (pattern >= 15)
        return parse (D.own[(size_t) (pattern - 15)]);

    std::vector<Lanes> earlier;
    for (int who = 0; who <= d; ++who)
    {
        const auto& W = G.drummers[(size_t) who];
        Lanes L = parse (G.patterns[(size_t) pattern]);
        takeCym (L, W.takeCym[pattern]);
        takeKick (L, W.takeKick[pattern]);
        takeSnare (L, W.takeSnare[pattern]);

        // two drummers never play a genre pattern the same way
        auto clash = [&] { return std::any_of (earlier.begin(), earlier.end(), [&] (const Lanes& o) { return o.sameNotesAs (L); }); };
        for (const char* extra = "gadpoesh"; *extra != 0 && clash(); ++extra)
        {
            if (has ("ge", *extra)) takeSnare (L, *extra);
            else takeKick (L, *extra);
        }
        if (clash() && blank (L.c)) L.c = tile ("p...", L.perBar * L.bars);
        earlier.push_back (L);
    }
    return earlier.back();
}

// ---------------------------------------------------------------- reshuffle
std::string barOf (const std::string& lane, const Lanes& L, int b)
{
    return lane.substr ((size_t) ((b % L.bars) * L.perBar), (size_t) L.perBar);
}

void mutateKick (std::string& bar, const std::string& snare, Rng& r)
{
    const int n = (int) bar.size(), unit = n == 16 ? 2 : (n == 24 ? 2 : 1);
    std::vector<int> movable, open;
    for (int i = 1; i < n; ++i)
    {
        if (bar[(size_t) i] != '.') movable.push_back (i);
        else if (! has ("XRKf", snare[(size_t) i]) && i % unit == 0) open.push_back (i);
    }
    const int what = r.below (3);
    if (what != 1 && ! open.empty())
        bar[(size_t) open[(size_t) r.below ((int) open.size())]] = 'x';
    if (what != 0 && ! movable.empty())
        bar[(size_t) movable[(size_t) r.below ((int) movable.size())]] = '.';
}

Lanes shuffled (const Slot& s, const Lanes& base)
{
    const int n = base.perBar;
    const int density = std::max (1, count (base.k) / base.bars);
    const bool blast = density >= n / 2;        // blasts and double bass keep their engine running
    Lanes prev = base;

    for (int attempt = 0; attempt < 24; ++attempt)
    {
        Rng r (mix (seedFor (s), 977u + (uint32_t) attempt));
        Lanes L = base;
        L.bars = std::max (2, base.bars);
        const int total = n * L.bars;
        L.k = tile (base.k, total); L.s = tile (base.s, total); L.c = tile (base.c, total);
        L.t = tile (base.t, total); L.p = tile (base.p, total);

        // borrow a kick phrase from somewhere else in this drummer's own book
        std::vector<Lanes> donors;
        for (int p = 0; p < 25; ++p)
        {
            if (p == s.pattern) continue;
            Lanes o = written (s.genre, s.drummer, p);
            const int d = count (o.k) / o.bars;
            if (o.perBar == n && d * 2 >= density && d <= density * 2)
                donors.push_back (std::move (o));
        }

        const bool borrow = ! donors.empty() && r.f() < 0.6f;
        const Lanes* donor = donors.empty() ? nullptr : &donors[(size_t) r.below ((int) donors.size())];
        for (int b = 0; b < L.bars; ++b)
        {
            std::string kick = borrow && (b % 2 == 0 || r.f() < 0.5f) ? barOf (donor->k, *donor, b) : barOf (L.k, L, b);
            const std::string snare = barOf (L.s, L, b);
            if (! blast || r.f() < 0.4f)
                mutateKick (kick, snare, r);
            if (b % 2 == 1 && r.f() < 0.6f)
                mutateKick (kick, snare, r);
            if (! blast)
                for (int i = 0; i < n; ++i)     // a borrowed kick must not flatten this groove's backbeat
                    if (kick[(size_t) i] != '.' && has ("XRKf", snare[(size_t) i]) && barOf (base.k, base, b)[(size_t) i] == '.')
                        kick[(size_t) i] = '.';
            L.k.replace ((size_t) (b * n), (size_t) n, kick);
        }

        // re-deal the ghost notes
        const auto& D = genre (s.genre).drummers[(size_t) s.drummer];
        if (n == 16 && D.ghosty > 0.25f && ! blank (L.s))
            for (int i = 0; i < total; ++i)
            {
                auto& ch = L.s[(size_t) i];
                if (ch == 'g' && r.f() < 0.5f) ch = '.';
                else if (ch == '.' && r.f() < 0.035f * (float) (D.ghostSpots[i % 16] - '0') * D.ghosty) ch = 'g';
            }

        // and let the leading hand breathe differently
        if (! blank (L.c))
        {
            const float roll = r.f();
            if (roll < 0.35f && ! has ("cn", leadOf (L.c)))
            {
                const int at = n == 16 ? 2 + 4 * r.below (4) : n - n / 12;
                auto& ch = L.c[(size_t) ((L.bars - 1) * n + at)];
                if (has ("hHlL", ch) || ch == '.') ch = 'O';
                else if (has ("rR", ch)) ch = 'b';
            }
            else if (roll < 0.6f && n == 16 && leadOf (L.c) == 'h' && ! blast)
            {
                static const char* const hats[] = { "H.h.", "hihi", "h.hhh.hh", "h.h.h.hh", "Hh.hHhh.", "h.O.", "h.h.h.O." };
                L.c = tile (hats[r.below (7)], total);
            }
        }

        // occasionally an extra snare to answer the second bar
        if (n == 16 && ! blast && r.f() < 0.22f && L.s[(size_t) (total - 2)] == '.' && ! blank (L.s))
            L.s[(size_t) (total - 2)] = r.f() < 0.5f ? 'x' : 'm';

        if (! L.sameNotesAs (base))
            return L;
        prev = L;
    }
    return prev;
}

// ---------------------------------------------------------------- hits
struct Hit
{
    double beat;            // within the bar, straight grid
    int voice;
    float level;            // written loudness 0..1
    bool tap = false;       // ghost note
    bool ownMs = false;     // grace notes carry their own offset
    float ms = 0;
    bool fill = false;
    float fillPos = 0;
    bool accent = false;
    bool userWritten = false;
};

bool voiceFor (char lane, char ch, int& voice, float& lv, bool& tap)
{
    tap = false;
    auto set = [&] (int v, float l) { voice = v; lv = l; return true; };
    if (lane == 'k')
    {
        if (ch == 'X') return set (Kick, 0.90f);
        if (ch == 'x') return set (Kick, 0.80f);
        if (ch == 'o') return set (Kick, 0.58f);
    }
    else if (lane == 's')
    {
        switch (ch)
        {
            case 'X': case 'f': case 'd': case 'K': return set (Snare, 0.91f);
            case 'x': return set (Snare, 0.80f);
            case 'm': return set (Snare, 0.60f);
            case 'g': tap = true; return set (Snare, 0.27f);
            case 'b': tap = true; return set (Snare, 0.36f);
            case 's': return set (SideStick, 0.72f);
            case 'R': return set (Rim, 0.95f);
            case 'k': return set (Clap, 0.80f);
            default: break;
        }
    }
    else if (lane == 'c')
    {
        switch (ch)
        {
            case 'h': return set (HatClosed, 0.59f);
            case 'H': return set (HatClosed, 0.74f);
            case 'i': return set (HatClosed, 0.41f);
            case 'l': return set (HatHalf, 0.66f);
            case 'L': return set (HatHalf, 0.80f);
            case 'o': return set (HatOpen, 0.70f);
            case 'O': return set (HatOpen, 0.81f);
            case 'p': return set (HatPedal, 0.46f);
            case 'r': return set (Ride, 0.58f);
            case 'R': return set (Ride, 0.72f);
            case 'b': return set (RideBell, 0.76f);
            case 'c': return set (Crash1, 0.72f);
            case 'C': return set (Crash1, 0.89f);
            case 'e': return set (Crash2, 0.72f);
            case 'E': return set (Crash2, 0.89f);
            case 'n': return set (China, 0.82f);
            case 'z': return set (Splash, 0.76f);
            default: break;
        }
    }
    else if (lane == 't')
    {
        if (ch >= '1' && ch <= '4') return set (TomHi + (ch - '1'), 0.78f);
        const char* acc = "ABDF"; const char* soft = "auvw";
        if (const char* p = std::strchr (acc, ch)) if (ch) return set (TomHi + (int) (p - acc), 0.91f);
        if (const char* p = std::strchr (soft, ch)) if (ch) return set (TomHi + (int) (p - soft), 0.50f);
    }
    else if (lane == 'p')
    {
        switch (ch)
        {
            case 't': return set (Tamb, 0.50f);
            case 'T': return set (Tamb, 0.70f);
            case 'k': return set (Clap, 0.70f);
            case 'K': return set (Clap, 0.84f);
            case 'w': return set (Cowbell, 0.60f);
            case 'W': return set (Cowbell, 0.77f);
            case 's': return set (Shaker, 0.38f);
            case 'S': return set (Shaker, 0.56f);
            default: break;
        }
    }
    return false;
}

float leanOf (Accent a, double beatInBar)
{
    const double pos = beatInBar - std::floor (beatInBar + 1.0e-6);
    const int beat = (int) std::floor (beatInBar + 1.0e-6);
    const bool on = pos < 0.05, eighth = std::abs (pos - 0.5) < 0.05;
    switch (a)
    {
        case AccDown:  return on ? 1.10f : (eighth ? 0.90f : 0.74f);
        case AccUp:    return on ? 0.93f : (eighth ? 1.09f : 0.75f);
        case AccFlat:  return on ? 1.02f : (eighth ? 0.97f : 0.90f);
        case AccHeavy: return on ? (beat == 0 ? 1.15f : (beat == 2 ? 1.10f : 1.03f)) : (eighth ? 0.90f : 0.77f);
        case AccLilt:  return on ? 1.08f : (eighth ? 0.95f : (pos < 0.5 ? 0.70f : 0.82f));
    }
    return 1.0f;
}

// Fast swing/shuffle: stretches time inside each pair of steps, so everything in between follows
double swung (double beat, float amount, bool eighths)
{
    if (amount <= 0) return beat;
    const double pair = eighths ? 1.0 : 0.5;
    const double base = std::floor (beat / pair + 1.0e-9) * pair;
    const double x = (beat - base) / pair;
    const double mid = 0.5 + (1.0 / 6.0) * (double) amount;
    return base + pair * (x < 0.5 ? x * mid / 0.5 : mid + (x - 0.5) * (1.0 - mid) / 0.5);
}

const FillDef* chooseFill (const Slot& s, const DrummerDef& D, int perBar, int beats, uint32_t seed, const FillDef* avoid)
{
    const bool trip = perBar != 16;
    const float want = 1.0f + 4.0f * s.fillComplexity;
    const int need = beats == 3 ? 4 : beats;
    const FillDef* best = nullptr;
    float bestScore = -1.0e9f;
    int i = 0;
    for (const auto& f : fills())
    {
        ++i;
        if (f.beats != need || &f == avoid) continue;
        bool known = false;
        for (const char* t = D.fillTags; *t != 0; ++t) known = known || has (f.tags, *t);
        float score = dice (seed, i) * 1.6f - std::abs ((float) f.complexity - want) * 0.9f;
        if (trip) score += f.grid == 's' ? -6.0f : 0.0f;
        else if (f.grid == 't') score -= s.fillComplexity > 0.55f && known ? 0.3f : 5.0f;
        else if (f.grid == 'x' && s.fillComplexity < 0.65f) score -= 4.0f;
        if (! known) score -= trip && f.grid != 's' ? 0.4f : 3.0f;
        if (score > bestScore) { bestScore = score; best = &f; }
    }
    return best;
}

struct FillPlan { const FillDef* def = nullptr; int beats = 0; };

class Playing
{
public:
    Playing (const Slot& slot) : s (slot), D (genre (slot.genre).drummers[(size_t) slot.drummer]),
        L (groove (slot)), seed (seedFor (slot)), human (seed), machine (D.machine)
    {
        n = L.perBar;
    }

    void bar (int b, FillPlan fill, bool crashHere, std::vector<Hit>& out)
    {
        std::string k = lane (L.k, b, false), sn = lane (L.s, b, false), c = lane (L.c, b, true),
                    t = lane (L.t, b, false), p = lane (L.p, b, false);

        hands (c, t);
        complexity (b, k, sn, c, t, fill.def != nullptr);
        ghostNotes (b, sn, c);
        hatOpenness (c);

        if (crashHere)
        {
            if (! has ("Cc", c[0]) || c[0] == 'c') c[0] = 'C';
            if (k[0] == '.' && ! s.ownKick) k[0] = 'x';
        }

        // two hands on the hats: the right hand leaves them to play the backbeat
        int hatCount = 0;
        for (char ch : c) hatCount += hatType (ch) ? 1 : 0;
        const bool twoHanded = n == 16 && hatCount >= 13;

        const double fillFrom = fill.def != nullptr ? 4.0 - fill.beats : 99.0;
        const double step = 4.0 / n;
        for (int i = 0; i < n; ++i)
        {
            const double beat = i * step;
            const bool inFill = beat >= fillFrom - 1.0e-6;
            char kc = k[(size_t) i], sc = sn[(size_t) i], cc = c[(size_t) i], tc = t[(size_t) i];
            const char pc = p[(size_t) i];
            if (s.ownKick) kc = '.';
            if (s.ownSnare) sc = '.';
            if (inFill) { kc = sc = cc = tc = '.'; }

            if (! machine)
            {
                const bool flam = has ("fd", sc);
                if (twoHanded && has ("XRKfd", sc) && hatType (cc)) cc = '.';
                if (flam && cc != '.' && ! has ("CEn", cc)) cc = '.';
                if (flam && cc != '.') sc = 'X';
                if (sc != '.' && tc != '.' && cc != '.' && cc != 'p') { if (has ("CEn", cc)) tc = '.'; else cc = '.'; }
            }
            emit (out, 'k', kc, beat); emit (out, 's', sc, beat); emit (out, 'c', cc, beat, twoHanded && i % 2 == 1);
            emit (out, 't', tc, beat);
            if (! inFill || has ("sStT", pc)) emit (out, 'p', pc, beat);
        }

        if (fill.def != nullptr)
            addFill (*fill.def, fill.beats, out);

        // the player's own kick / snare
        for (int i = 0; i < 16; ++i)
        {
            const size_t at = (size_t) ((b % s.seqBars) * 16 + i);
            static const char kk[] = ".oxX", ss[] = ".gxX";
            if (s.ownKick && s.kickSteps[at] > 0) { emit (out, 'k', kk[s.kickSteps[at] & 3], i * 0.25); out.back().userWritten = true; }
            if (s.ownSnare && s.snareSteps[at] > 0 && i * 0.25 < fillFrom - 1.0e-6)
            { emit (out, 's', ss[s.snareSteps[at] & 3], i * 0.25); out.back().userWritten = true; }
        }
        out.erase (std::remove_if (out.begin(), out.end(), [this] (const Hit& h) { return (s.mutes >> pieceOf (h.voice)) & 1; }), out.end());
        std::stable_sort (out.begin(), out.end(), [] (const Hit& a, const Hit& x) { return a.beat < x.beat; });
    }

    // touch and pocket
    void play (int b, const std::vector<Hit>& hits, bool leadsIntoFill, std::vector<Note>& notes)
    {
        const float hum = s.humanize * 2.0f * (machine ? 0.45f : 1.0f);
        const float dyn = lerp (0.40f, 1.60f, s.dynamics);
        const float push = (s.feel - 0.5f) * -44.0f;   // right = ahead of the beat
        static const float phrase[4] = { 1.0f, 0.985f, 0.99f, 1.02f };

        double lastKick = -9, lastSnare = -9, lastHand = -9;
        for (const auto& h : hits)
        {
            const int piece = pieceOf (h.voice);
            float v = h.level;

            // ---- loudness
            if (piece == PieceHats || h.voice == Ride)
            {
                if (h.voice != HatPedal && ! h.accent) v *= leanOf (D.accent, h.beat);
                v *= D.hat;
                if (h.beat - lastHand < 0.27 && h.beat - lastHand > 0.01) v *= 0.95f;
                lastHand = h.beat;
            }
            else if (piece == PieceKick)
            {
                v *= D.kick * (h.beat < 0.01 ? 1.03f : 1.0f);
                const double pos = h.beat - std::floor (h.beat + 1.0e-6);
                if (! h.accent && std::abs (pos - 0.5) > 0.05 && pos > 0.05) v *= 0.94f;
                const double gap = h.beat - lastKick;
                if (gap > 0.01 && gap < 0.27) v *= h.accent ? 1.0f : 0.95f;     // second stroke of a double
                lastKick = h.beat;
            }
            else if (piece == PieceSnare)
            {
                if (h.tap) v *= D.ghost * lerp (0.65f, 1.35f, s.ghosts);
                else v *= D.backbeat * (h.beat > 2.5 ? 1.015f : 1.0f);          // "4" sits a touch above "2"
                if (h.tap && h.beat - lastSnare < 0.27) v *= 0.88f;             // bounce after the backbeat
                lastSnare = h.beat;
            }
            if (h.fill)
                v *= lerp (0.80f, 1.02f, s.fillIntensity) + (0.05f + 0.13f * s.fillIntensity) * (h.fillPos - 0.35f);

            v *= phrase[b % 4];
            if (leadsIntoFill && h.beat > 1.9) v *= 1.0f + 0.03f * (float) (h.beat - 1.9);

            // slow drift (arms are never perfectly even) plus stroke-to-stroke variation
            const int limb = piece == PieceKick ? 0 : (piece == PieceSnare || piece == PieceToms ? 1 : 2);
            driftV[limb] = 0.86f * driftV[limb] + 0.14f * human.gauss();
            driftT[limb] = 0.90f * driftT[limb] + 0.10f * human.gauss();
            const float spread = h.tap ? 0.11f : (h.accent ? 0.024f : 0.046f);
            const float gv = human.gauss(), gt = human.gauss();
            v *= 1.0f + hum * D.velVar * (spread * gv + 0.075f * driftV[limb]);

            // Dynamics knob: distance between the quiet and the loud notes
            const float pivot = 0.66f;
            v = pivot + (v - pivot) * dyn;
            v = std::max (v, h.tap ? 0.10f : 0.20f);
            v *= 0.62f + 0.61f * s.intensity;
            if (v > 0.86f) v = 0.86f + 0.14f * std::tanh ((v - 0.86f) / 0.14f);
            int vel = 1 + (int) std::lround (clamp01 (v) * 126.0f);
            if (hum > 0.05f && vel == lastVel[h.voice] && vel > 4 && ! machine)
                vel += gv > 0 && vel < 126 ? 1 + (int) (gv > 1) : -1 - (int) (gv < -1);
            lastVel[h.voice] = vel;

            // ---- time
            float ms = h.ms;
            const float loose = D.jitter * hum;
            const float limbShare = limb == 0 ? 0.45f : (limb == 1 ? 1.0f : 0.7f);
            const float seat = limb == 0 ? D.kickMs : (piece == PieceSnare ? D.snareMs : D.hatMs);
            ms += seat * std::min (1.0f, 0.4f + hum * 0.6f) + push * limbShare;
            ms += loose * (0.75f * gt * (h.accent ? 0.7f : 1.0f) + 1.6f * driftT[limb]);
            if (h.fill) ms += D.rush * h.fillPos * std::min (1.0f, hum);
            ms = std::max (-70.0f, std::min (45.0f, ms));

            const double swing = n == 16 || h.userWritten ? swung (h.beat, clamp01 (s.swing + D.swing * (1.0f - s.swing)), s.swing8) : h.beat;
            notes.push_back ({ b * 4.0 + swing, ms, (uint8_t) h.voice, (uint8_t) std::max (1, std::min (127, vel)) });
        }
    }

    const DrummerDef& drummer() const { return D; }
    int steps() const { return n; }
    uint32_t theSeed() const { return seed; }

private:
    std::string lane (const std::string& src, int b, bool isHand) const
    {
        const int total = n * L.bars;
        std::string out ((size_t) n, '.');
        for (int i = 0; i < n; ++i)
        {
            const int g = b * n + i;
            if (isHand || s.time == TimeFeel::Normal) out[(size_t) i] = src[(size_t) (g % total)];
            else if (s.time == TimeFeel::Half) out[(size_t) i] = g % 2 == 0 ? src[(size_t) ((g / 2) % total)] : '.';
            else
            {
                char ch = src[(size_t) ((g * 2) % total)];
                if (ch == '.') { const char next = src[(size_t) ((g * 2 + 1) % total)]; if (! has ("go", next)) ch = next; }
                out[(size_t) i] = ch;
            }
        }
        return out;
    }

    void hands (std::string& c, std::string& t) const
    {
        if (s.hands == Hands::Auto) return;
        if (blank (c))
            for (int i = 0; i < n; i += (n == 16 ? 2 : (n == 24 ? 4 : 2)))
                c[(size_t) i] = i % (n / 4) == 0 ? 'H' : 'h';
        for (int i = 0; i < n; ++i)
        {
            auto& ch = c[(size_t) i];
            if (ch == '.' || ch == 'p') continue;
            const bool loud = has ("HLORCEbn", ch);
            switch (s.hands)
            {
                case Hands::Hat:   ch = loud ? 'H' : 'h'; break;
                case Hands::Open:  ch = loud ? 'O' : 'o'; break;
                case Hands::Ride:  ch = ch == 'b' ? 'b' : (loud ? 'R' : 'r'); break;
                case Hands::Crash: ch = i % (n / 4) == 0 ? 'C' : (i % (n / 8 > 0 ? n / 8 : 1) == 0 ? 'c' : '.'); break;
                case Hands::Toms:  if (t[(size_t) i] == '.') t[(size_t) i] = loud ? 'F' : '4'; ch = '.'; break;
                default: break;
            }
        }
    }

    void complexity (int b, std::string& k, std::string& sn, std::string& c, std::string& t, bool fillBar) const
    {
        const int q = n / 4;
        const float x = s.complexity;
        const bool dense = count (k) >= n / 2;
        if (x < 0.5f)
        {
            const float a = (0.5f - x) * 2.0f;
            for (int i = 1; i < n; ++i)
            {
                const auto at = (size_t) i;
                const bool onBeat = i % q == 0, off8 = n == 16 && i % 2 == 0;
                if (k[at] != '.')
                {
                    const float ease = k[at] == 'o' ? 1.6f : (onBeat ? (i == n / 2 ? 0.0f : 0.45f) : (off8 ? 0.85f : 1.3f));
                    if (dice (seed, 11, i) < a * ease - 0.15f && ! (dense && a < 0.4f)) k[at] = '.';
                }
                if (sn[at] == 'g' || sn[at] == 'm') if (dice (seed, 12, i) < a * 1.4f) sn[at] = '.';
                if (c[at] != '.' && ! onBeat)
                {
                    if (! off8 && a > 0.35f) c[at] = '.';
                    if (off8 && a > 0.8f) c[at] = '.';
                    if (has ("oO", c[at]) && n == 16 && a > 0.55f) c[at] = 'h';
                }
                if (has ("auvw", t[at]) && a > 0.4f) t[at] = '.';
            }
            return;
        }

        const float a = (x - 0.5f) * 2.0f;
        if (n == 16)
        {
            const bool answer = b % 2 == 1;             // embellish the second bar of each pair a little more
            for (int i = 1; i < 16; ++i)
            {
                const auto at = (size_t) i;
                const float w = (float) (D.kickSpots[i] - '0') / 9.0f;
                if (! dense && k[at] == '.' && ! has ("XRKf", sn[at])
                    && dice (seed, 21, i, answer) < a * w * (0.35f + 0.9f * D.busy) * (answer ? 1.15f : 0.8f))
                    k[at] = w > 0.55f ? 'x' : 'o';

                const float g = (float) (D.ghostSpots[i] - '0') / 9.0f;
                if (sn[at] == '.' && t[at] == '.' && dice (seed, 22, i, answer) < a * g * D.ghosty * 1.5f && ! dense)
                    sn[at] = 'g';

                if (i % 4 == 2 && has ("hH", c[at]) && dice (seed, 23, i, b % 4) < a * D.openy * 0.35f)
                    c[at] = 'O';
                if (i % 2 == 1 && c[at] == '.' && has ("hH", c[at - 1]) && dice (seed, 24, i, answer) < (a - 0.25f) * 0.45f)
                    c[at] = 'i';
            }
        }
        else if (! dense)
        {
            const int u = n / 12;
            for (int i = 1; i < 12; ++i)
            {
                const auto at = (size_t) (i * u);
                if (i % 3 == 2 && sn[at] == '.' && dice (seed, 25, i, b % 2) < a * D.ghosty) sn[at] = 'g';
                if (i % 3 == 2 && k[at] == '.' && dice (seed, 26, i, b % 2) < a * D.busy * 0.5f) k[at] = 'o';
            }
        }

        // small turnarounds at the end of a four-bar thought
        if (b % 4 == 3 && ! fillBar && n == 16)
        {
            const float roll = dice (seed, 31, b);
            if (roll < 0.35f + 0.3f * a && k[14] == '.' && ! has ("XRKf", sn[14]) && ! dense) k[14] = 'o';
            else if (roll > 0.75f - 0.2f * a && has ("hH", c[14])) c[14] = 'O';
        }
    }

    void ghostNotes (int b, std::string& sn, const std::string& c) const
    {
        const float g = s.ghosts;
        for (int i = 0; i < n; ++i)
        {
            auto& ch = sn[(size_t) i];
            if (ch == 'g' && g < 0.5f && dice (seed, 41, i) > g * 2.0f - 0.02f) ch = '.';
            // nobody plays every ghost note every time
            else if (ch == 'g' && ! machine && g < 0.9f && dice (seed, 42, i, b) < 0.12f * s.humanize) ch = '.';
        }
        if (g > 0.5f && n == 16 && ! blank (sn))
            for (int i = 1; i < 16; ++i)
                if (sn[(size_t) i] == '.' && ! has ("CEn", c[(size_t) i])
                    && dice (seed, 43, i, b % 2) < (g - 0.5f) * 1.7f * (float) (D.ghostSpots[i] - '0' + 1) / 9.0f * (0.35f + D.ghosty))
                    sn[(size_t) i] = 'g';
        if (g <= 0.02f)
            std::replace (sn.begin(), sn.end(), 'g', '.');
    }

    void hatOpenness (std::string& c) const
    {
        const float h = s.hats;
        if (h > 0.5f)
        {
            const float a = (h - 0.5f) * 2.0f;
            for (auto& ch : c)
            {
                if (ch == 'i' && a > 0.4f) ch = 'h';
                if (ch == 'H' && a > 0.15f) ch = 'L';
                else if (ch == 'h' && a > 0.45f) ch = 'l';
                if (ch == 'L' && a > 0.7f) ch = 'O';
                else if (ch == 'l' && a > 0.88f) ch = 'o';
            }
        }
        else if (h < 0.5f)
        {
            const float a = (0.5f - h) * 2.0f;
            for (auto& ch : c)
            {
                if (ch == 'l' && a > 0.2f) ch = 'h';
                if (ch == 'L' && a > 0.2f) ch = 'H';
                if (ch == 'o' && a > 0.4f) ch = a > 0.7f ? 'h' : 'l';
                if (ch == 'O' && a > 0.4f) ch = a > 0.7f ? 'H' : 'L';
            }
        }
    }

    void emit (std::vector<Hit>& out, char laneId, char ch, double beat, bool weakHand = false) const
    {
        Hit h {};
        if (ch == '.' || ! voiceFor (laneId, ch, h.voice, h.level, h.tap)) return;
        h.beat = beat;
        h.accent = (ch >= 'A' && ch <= 'Z') || (laneId == 's' && has ("fd", ch));
        if (weakHand) h.level *= 0.88f;
        if (laneId == 's' && has ("fdK", ch))
        {
            Hit g = h;
            g.accent = false;
            if (ch == 'K') { g.voice = Clap; g.level = 0.78f; out.push_back (g); }
            else
            {
                g.tap = true; g.level = 0.38f; g.ms = -27.0f; out.push_back (g);
                if (ch == 'd') { g.level = 0.33f; g.ms = -58.0f; out.push_back (g); }
            }
        }
        if (laneId == 's' && ch == 'b')
        {
            Hit g = h; g.beat += 0.125; g.level *= 0.9f; out.push_back (g);
        }
        out.push_back (h);
    }

    void addFill (const FillDef& f, int beats, std::vector<Hit>& out) const
    {
        const int per = f.grid == 't' ? 3 : (f.grid == 'x' ? 6 : 4), total = per * f.beats;
        const int skip = (f.beats - beats) * per;
        const std::string k = tile (f.kick, total), sn = tile (f.snare, total), c = tile (f.cym, total), t = tile (f.tom, total);
        // a fill string that is shorter than the fill plays once, it does not repeat
        auto at = [&] (const char* src, const std::string& tiled, int i, bool loop) { return loop || i < (int) std::strlen (src) ? tiled[(size_t) i] : '.'; };
        for (int i = skip; i < total; ++i)
        {
            const double beat = 4.0 - beats + (double) (i - skip) / per;
            const size_t from = out.size();
            if (! s.ownKick) emit (out, 'k', at (f.kick, k, i, true), beat);
            emit (out, 's', at (f.snare, sn, i, false), beat);
            emit (out, 'c', at (f.cym, c, i, false), beat);
            emit (out, 't', at (f.tom, t, i, false), beat);
            for (size_t j = from; j < out.size(); ++j)
            {
                out[j].fill = true;
                out[j].fillPos = (float) (i - skip) / (float) std::max (1, total - skip - 1);
            }
        }
    }

    const Slot& s;
    const DrummerDef& D;
    Lanes L;
    uint32_t seed;
    Rng human;
    bool machine;
    int n = 16;
    float driftV[3] = {}, driftT[3] = {};
    int lastVel[NumVoices] = {};
};

void finish (Performance& p)
{
    std::stable_sort (p.notes.begin(), p.notes.end(), [] (const Note& a, const Note& b) { return a.beat < b.beat; });
    // one drum can't be hit twice at once
    std::vector<Note> clean;
    for (const auto& n : p.notes)
    {
        bool merged = false;
        for (size_t i = clean.size(); i-- > 0 && n.beat - clean[i].beat < 0.02;)
            if (clean[i].voice == n.voice && std::abs (clean[i].ms - n.ms) < 12.0f)
            {
                if (n.vel > clean[i].vel) clean[i] = n;
                merged = true;
                break;
            }
        if (! merged) clean.push_back (n);
    }
    p.notes = std::move (clean);
}
} // namespace

// ---------------------------------------------------------------- public
bool Lanes::sameNotesAs (const Lanes& o) const
{
    if (perBar != o.perBar) return false;
    const int total = perBar * std::max (bars, o.bars);
    auto same = [total] (const std::string& a, const std::string& b, char lane)
    {
        for (int i = 0; i < total; ++i)
        {
            int va = -1, vb = -1; float l; bool ta = false, tb = false;
            const char ca = a[(size_t) i % a.size()], cb = b[(size_t) i % b.size()];
            if (! voiceFor (lane, ca, va, l, ta)) va = -1;
            if (! voiceFor (lane, cb, vb, l, tb)) vb = -1;
            const bool fa = has ("fdK", ca), fb = has ("fdK", cb);
            if (va != vb || ta != tb || (lane == 's' && (fa || fb) && ca != cb)) return false;
        }
        return true;
    };
    return same (k, o.k, 'k') && same (s, o.s, 's') && same (c, o.c, 'c') && same (t, o.t, 't') && same (p, o.p, 'p');
}

const PatternDef& patternDef (const Slot& s)
{
    const auto& g = genre (s.genre);
    return s.pattern < 15 ? g.patterns[(size_t) s.pattern] : g.drummers[(size_t) s.drummer].own[(size_t) (s.pattern - 15)];
}

Lanes parse (const PatternDef& d)
{
    Lanes L;
    L.perBar = perBarOf (d.grid);
    size_t longest = (size_t) L.perBar;
    const char* src[] = { d.kick, d.snare, d.cym, d.tom, d.perc };
    std::string* dst[] = { &L.k, &L.s, &L.c, &L.t, &L.p };
    static const char* const ok[] = { ".Xxo", ".XxmgsfdbkKR", ".hHilLoOprRbcCeEnz", ".1234ABDFauvw", ".tTkKwWsS" };
    for (auto* s : src) longest = std::max (longest, std::strlen (s));
    if (longest % (size_t) L.perBar != 0) throw std::runtime_error (std::string (d.name) + ": length is not whole bars");
    L.bars = (int) longest / L.perBar;
    for (int i = 0; i < 5; ++i)
    {
        const std::string s = src[i];
        if (! s.empty() && longest % s.size() != 0) throw std::runtime_error (std::string (d.name) + ": lane does not tile: " + s);
        for (char c : s) if (! has (ok[i], c)) throw std::runtime_error (std::string (d.name) + ": bad character in " + s);
        *dst[i] = tile (s, (int) longest);
    }
    return L;
}

Lanes groove (const Slot& s)
{
    const Lanes base = written (s.genre, s.drummer, s.pattern);
    return s.shuffle <= 0 ? base : shuffled (s, base);
}

std::vector<uint8_t> grooveToSteps (const Slot& s, bool snare, int seqBars)
{
    const Lanes L = groove (s);
    std::vector<uint8_t> out (kSeqSteps, 0);
    const auto& lane = snare ? L.s : L.k;
    for (int i = 0; i < 16 * seqBars; ++i)
    {
        const double at = (double) i * L.perBar / 16.0;
        const char ch = L.perBar == 16 ? lane[(size_t) (i % (16 * L.bars))]
                                       : (at == std::floor (at) ? lane[(size_t) ((int) at % (L.perBar * L.bars))] : '.');
        out[(size_t) i] = ch == '.' ? 0 : (has ("ogb", ch) ? 1 : (has ("XRKfd", ch) ? 3 : 2));
    }
    return out;
}

Performance perform (const Slot& s, int bars)
{
    Performance p;
    p.lengthBeats = bars * 4.0;
    Playing player (s);
    const FillDef* lastFill = nullptr;

    auto fillAt = [&] (int b) { return s.fillEvery > 0 && (b + 1) % s.fillEvery == 0; };
    for (int b = 0; b < bars; ++b)
    {
        FillPlan plan;
        if (fillAt (b))
        {
            const bool big = (b + 1) % 8 == 0 || s.fillEvery >= 8;
            const float roll = dice (player.theSeed(), 51, b);
            plan.beats = s.fillStart > 0 ? 5 - s.fillStart
                                         : (big ? (roll < 0.25f + 0.6f * s.fillIntensity * s.fillComplexity * 1.6f ? 4 : 2)
                                                : (roll < 0.25f + 0.5f * s.fillIntensity ? 2 : 1));
            plan.def = chooseFill (s, player.drummer(), player.steps(), plan.beats, mix (player.theSeed(), 61u + (uint32_t) b), lastFill);
            lastFill = plan.def;
            if (plan.def == nullptr) plan.beats = 0;
        }
        const bool afterFill = b > 0 && fillAt (b - 1);
        const bool crash = s.crash && (b == 0 || afterFill || (s.fillEvery == 0 && b % 8 == 0));
        std::vector<Hit> hits;
        player.bar (b, plan, crash, hits);
        player.play (b, hits, plan.def != nullptr, p.notes);
    }
    finish (p);
    return p;
}

Performance performFills (const Slot& s)
{
    Performance p;
    p.lengthBeats = 16.0;
    Playing player (s);
    const FillDef* last = nullptr;
    for (int b = 0; b < 4; ++b)
    {
        FillPlan plan;
        plan.beats = 4;
        plan.def = chooseFill (s, player.drummer(), player.steps(), 4, mix (player.theSeed(), 161u + (uint32_t) b), last);
        last = plan.def;
        std::vector<Hit> hits;
        player.bar (b, plan, false, hits);
        player.play (b, hits, false, p.notes);
    }
    finish (p);
    return p;
}
} // namespace drm
