#include "Performer.h"
#include "Rng.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>
#include <mutex>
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

uint32_t seedFor (const Slot& s, int take)
{
    return mix (mix (mix (0xD3A3Eu, (uint32_t) s.genre * 31u + (uint32_t) s.drummer), (uint32_t) s.pattern), (uint32_t) take);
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

// Every groove of one drummer, worked out once and shared by all copies of the plugin.
const std::array<Lanes, 25>& book (int g, int d)
{
    static std::array<std::unique_ptr<const std::array<Lanes, 25>>, kNumGenres * 3> books;
    static std::mutex lock;
    const std::lock_guard<std::mutex> l (lock);
    auto& b = books[(size_t) (g * 3 + d)];
    if (b == nullptr)
    {
        auto fresh = std::make_unique<std::array<Lanes, 25>>();
        for (int p = 0; p < 25; ++p) (*fresh)[(size_t) p] = written (g, d, p);
        b = std::move (fresh);
    }
    return *b;
}

// Shuffles from version 1.2 on are numbered from here and dig deeper into the hands and toms.
// Lower numbers keep playing exactly what they did in saved projects.
constexpr int kDeepShuffles = 1000;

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

Lanes shuffled (const Slot& s, const Lanes& base, int take)
{
    const int n = base.perBar;
    const int density = std::max (1, count (base.k) / base.bars);
    const bool blast = density >= n / 2;        // blasts and double bass keep their engine running
    Lanes prev = base;

    for (int attempt = 0; attempt < 24; ++attempt)
    {
        Rng r (mix (seedFor (s, take), 977u + (uint32_t) attempt));
        Lanes L = base;
        L.bars = std::max (2, base.bars);
        const int total = n * L.bars;
        L.k = tile (base.k, total); L.s = tile (base.s, total); L.c = tile (base.c, total);
        L.t = tile (base.t, total); L.p = tile (base.p, total);

        // borrow a kick phrase from somewhere else in this drummer's own book
        std::vector<const Lanes*> donors;
        for (int p = 0; p < 25; ++p)
        {
            if (p == s.pattern) continue;
            const Lanes& o = book (s.genre, s.drummer)[(size_t) p];
            const int d = count (o.k) / o.bars;
            if (o.perBar == n && d * 2 >= density && d <= density * 2)
                donors.push_back (&o);
        }

        const bool borrow = ! donors.empty() && r.f() < 0.6f;
        const Lanes* donor = donors.empty() ? nullptr : donors[(size_t) r.below ((int) donors.size())];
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
        if (take >= kDeepShuffles)
        {
            // borrow the leading hand, or a whole tom part, from a relative in this drummer's book
            auto borrowLane = [&] (std::string Lanes::* lane, std::string Lanes::* other)
            {
                std::vector<const Lanes*> from;
                for (const auto& o : book (s.genre, s.drummer))
                    if (o.perBar == n && ! blank (o.*lane) && blank (o.*other) == blank (base.*other) && tile (o.*lane, total) != tile (base.*lane, total)) from.push_back (&o);
                if (! from.empty()) L.*lane = tile (from[(size_t) r.below ((int) from.size())]->*lane, total);
            };
            if (! blank (base.c) && r.f() < 0.45f) borrowLane (&Lanes::c, &Lanes::t);
            if (! blank (base.t) && r.f() < 0.60f) borrowLane (&Lanes::t, &Lanes::c);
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
    uint8_t alt = kSilent;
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

float gaussOf (uint32_t h) { Rng r (h); return r.gauss(); }

class Playing
{
public:
    // occasion: the second chorus is the same groove, played again by a human
    Playing (const Slot& slot, double tempo, int occasion = 0) : s (slot), D (genre (slot.genre).drummers[(size_t) slot.drummer]),
        L (groove (slot)), who (mix (0xBEA7u, (uint32_t) slot.genre * 31u + (uint32_t) slot.drummer)),
        machine (D.machine), bpm (tempo > 20 ? tempo : 120.0), fillPower (slot.fillIntensity)
    {
        for (int i = 0; i < Slot::NumParts; ++i) { part[i] = seedFor (slot, slot.take[(size_t) i]); live[i] = occasion > 0 ? mix (part[i], 7000u + (uint32_t) occasion) : part[i]; }
        for (int i = 0; i < 8; ++i) layFlow (i);
        n = L.perBar;
        noHand = blank (L.c) && blank (L.t);
        noSnare = blank (L.s);
        tempoScale = std::max (0.70f, std::min (1.30f, (float) std::sqrt (120.0 / bpm)));
    }

    void bar (int b, FillPlan fill, bool crashHere, std::vector<Hit>& out)
    {
        std::string k = lane (L.k, b, false), sn = lane (L.s, b, false), c = lane (L.c, b, true),
                    t = lane (L.t, b, false), p = lane (L.p, b, false);
        const bool dense = count (k) >= n / 2;

        hands (c, t);
        if (s.complexity < 0.47f) simpler ((0.47f - s.complexity) / 0.47f, k, sn, c, t, p, dense);
        else if (s.complexity > 0.53f) busier (b, (s.complexity - 0.53f) / 0.47f, k, sn, c, t, dense);
        phrase (b, k, sn, c, dense, fill.def != nullptr);
        ghostNotes (b, sn, c);
        hatOpenness (c);
        loudness (c);

        if (crashHere && s.intensity > 0.10f)
        {
            c[0] = 'C';
            if (k[0] == '.' && ! s.ownKick) k[0] = 'x';
            // the crashing hand needs a moment to get back to the hats
            if (! machine && n == 16 && has ("hHi", c[1])) c[1] = '.';
        }

        // Fast 16ths take both hands, so the right one leaves the hats to play the backbeat.
        // Slow ones are played with one hand and carry on through it.
        int hatCount = 0;
        for (char ch : c) hatCount += hatType (ch) ? 1 : 0;
        const bool twoHanded = n == 16 && hatCount >= 13 && bpm >= 98.0;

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
        steadyParts (out);
        out.erase (std::remove_if (out.begin(), out.end(), [this] (const Hit& h) { return (s.mutes >> pieceOf (h.voice)) & 1; }), out.end());
        std::stable_sort (out.begin(), out.end(), [] (const Hit& a, const Hit& x) { return a.beat < x.beat; });
    }

    // touch and pocket
    void play (int b, const std::vector<Hit>& hits, bool leadsIntoFill, std::vector<Note>& notes)
    {
        const float hum = s.humanize * 2.0f * (machine ? 0.45f : 1.0f);
        const float dyn = lerp (0.40f, 1.60f, s.dynamics);
        const float push = (s.feel - 0.5f) * -44.0f;    // right = ahead of the beat
        // eight bars are one thought: land, settle, lift towards the turn
        static const float arc[8] = { 1.015f, 0.985f, 0.990f, 1.005f, 1.000f, 0.985f, 1.000f, 1.030f };
        const float settle = std::min (1.0f, hum);
        // some drummers lay the hat back when the snare speaks, others hit both hard
        const float hatWithSnare = lerp (0.86f, 1.06f, dice (who, 71));

        double lastKick = -9, lastSnare = -9, lastHand = -9;
        for (size_t at = 0; at < hits.size(); ++at)
        {
            const auto& h = hits[at];
            const int piece = pieceOf (h.voice);
            const bool pulse = h.voice >= PulseBeat;
            const int limb = piece == PieceKick ? 0 : (piece == PieceSnare || piece == PieceToms ? 1 : 2);
            const double now = b * 4.0 + h.beat;
            const int step = (int) std::lround (h.beat * 24.0);
            const double pos = h.beat - std::floor (h.beat + 1.0e-6);
            const bool onBeat = pos < 0.05, on8 = std::abs (pos - 0.5) < 0.05;
            float v = h.level;

            // ---- loudness
            if (piece == PieceHats || h.voice == Ride)
            {
                if (h.voice != HatPedal && ! h.accent) v *= leanOf (D.accent, h.beat);
                v *= D.hat;
                const double gap = h.beat - lastHand;
                if (gap < 0.27 && gap > 0.01) v *= 0.95f;
                for (size_t j = at < 4 ? 0 : at - 4; j < std::min (hits.size(), at + 5); ++j)
                    if (hits[j].voice == Snare && ! hits[j].tap && std::abs (hits[j].beat - h.beat) < 0.01) { v *= lerp (1.0f, hatWithSnare, settle); break; }
                lastHand = h.beat;
            }
            else if (piece == PieceKick)
            {
                v *= D.kick * (h.beat < 0.01 ? 1.03f : 1.0f);
                if (! h.accent && ! onBeat && ! on8) v *= 0.94f;
                const double gap = h.beat - lastKick, seconds = gap * 60.0 / bpm;
                if (gap > 0.01 && gap < 0.27) v *= h.accent ? 1.0f : 0.95f;     // second stroke of a double
                if (gap > 0.01 && seconds < 0.105) v *= 0.93f;                  // feet run out of swing at speed
                lastKick = h.beat;
            }
            else if (piece == PieceSnare && ! pulse)
            {
                if (h.tap) v *= D.ghost * lerp (0.65f, 1.35f, s.ghosts);
                else v *= D.backbeat * (h.beat > 2.5 ? 1.015f : 1.0f);          // "4" sits a touch above "2"
                if (h.tap && h.beat - lastSnare < 0.27) v *= 0.88f;             // bounce after the backbeat
                const double seconds = (h.beat - lastSnare) * 60.0 / bpm;
                if (! h.tap && ! h.fill && seconds > 0.001 && seconds < 0.13) v *= 0.93f;
                lastSnare = h.beat;
            }
            if (h.fill)
            {
                v *= lerp (0.80f, 1.02f, fillPower) + (0.05f + 0.13f * fillPower) * (h.fillPos - 0.35f);
                if (! h.accent && ! h.tap && limb == 1)                         // sticking: strong hand on the beat, weak hand between
                    v *= onBeat ? 1.05f : (on8 ? 0.99f : 0.91f);
            }

            v *= 1.0f + (arc[b % 8] - 1.0f) * (machine ? 0.4f : 1.3f);
            if (leadsIntoFill && h.beat > 1.9) v *= 1.0f + 0.03f * (float) (h.beat - 1.9);

            if (swellFrom != 0.0f || swellTo != 0.0f) v *= 1.0f + lerp (swellFrom, swellTo, (float) (h.beat * 0.25));

            // This drummer's signature: the same small lean on the same step, bar after bar ...
            v *= 1.0f + settle * 0.035f * D.velVar * gaussOf (mix (mix (who, 81u + (uint32_t) limb), (uint32_t) step));
            // ... energy that swells and relaxes over bars, and no two strokes quite alike.
            const uint32_t stroke = mix (mix (mix (liveFor (piece), 0x57u + (uint32_t) h.voice), (uint32_t) (b * 96 + step)), h.ownMs ? 7u + (uint32_t) -h.ms : 0u);
            const float gv = gaussOf (stroke), gt = gaussOf (mix (stroke, 991u));
            const float spread = h.tap ? 0.11f : (h.accent ? 0.022f : 0.042f);
            v *= 1.0f + hum * D.velVar * (spread * gv + 0.026f * flow (4, now) + 0.020f * flow (5 + limb, now));

            // Dynamics knob: distance between the quiet and the loud notes
            const float pivot = 0.66f;
            v = pivot + (v - pivot) * dyn;
            v = std::max (v, h.tap ? 0.10f : 0.20f);

            // Pad height. Playing softly takes far more off the accents than off the taps;
            // playing hard lifts everything, but ghost notes never catch up with the backbeat.
            const float weight = clamp01 ((v - 0.28f) / 0.60f), y = s.intensity;
            v *= y <= 0.62f ? lerp (lerp (0.74f, 0.44f, weight), 1.0f, std::pow (y / 0.62f, 0.92f))
                            : lerp (1.0f, h.tap ? 1.08f : lerp (1.24f, 1.15f, weight), (y - 0.62f) / 0.38f);
            if (v > 0.84f) v = 0.84f + 0.155f * std::tanh ((v - 0.84f) / 0.21f);
            int vel = 1 + (int) std::lround (clamp01 (v) * 126.0f);
            if (hum > 0.05f && vel == lastVel[h.voice] && vel > 4 && ! machine)
                vel += gv > 0 && vel < 126 ? 1 + (int) (gv > 1) : -1 - (int) (gv < -1);
            lastVel[h.voice] = vel;

            // ---- time
            float ms = h.ms * (h.ownMs ? tempoScale * (0.85f + 0.3f * unit (stroke)) : 1.0f);
            const float loose = D.jitter * hum * tempoScale;
            const float limbShare = limb == 0 ? 0.45f : (limb == 1 ? 1.0f : 0.7f);
            const float seat = limb == 0 ? D.kickMs : (piece == PieceSnare ? D.snareMs : D.hatMs);
            ms += (seat * std::min (1.0f, 0.4f + hum * 0.6f) + push * limbShare) * tempoScale;
            // One body, one clock: the whole kit leans together and wanders slowly back.
            // Each limb only strays a little from the others.
            ms += loose * (1.00f * flow (0, now) + 0.26f * flow (1 + limb, now)
                           + 0.30f * gaussOf (mix (mix (who, 91u + (uint32_t) limb), (uint32_t) step))
                           + 0.30f * gt * (h.accent ? 0.7f : 1.0f));
            if (h.tap && ! h.ownMs) ms += 1.8f * settle * tempoScale;           // ghosts drag a hair
            if (h.fill) ms += D.rush * h.fillPos * settle * tempoScale;
            ms = std::max (-70.0f, std::min (45.0f, ms));

            // a drummer's natural swing straightens out as the tempo climbs; the knob always means what it says
            const float own = D.swing * std::max (0.4f, std::min (1.0f, (float) (1.0 - (bpm - 118.0) / 160.0)));
            const double swing = n == 16 || h.userWritten ? swung (h.beat, clamp01 (s.swing + own * (1.0f - s.swing)), s.swing8) : h.beat;
            notes.push_back ({ b * 4.0 + swing, ms, (uint8_t) h.voice, (uint8_t) std::max (1, std::min (127, vel)), h.alt });
        }
    }

    const DrummerDef& drummer() const { return D; }
    int steps() const { return n; }
    uint32_t fillSeed() const { return live[Slot::PartToms]; }

    float swellFrom = 0, swellTo = 0;           // a rise or fall across the bar, used between song sections

private:
    // Slow wandering with equal energy at every time scale from one beat to eight bars, the way
    // real players drift. It closes on itself after 16 bars, so loops have no seam.
    // The random points are laid down once per performance; reading them back is cheap.
    static constexpr int kFlowPoints = 64 + 32 + 16 + 8 + 4 + 2;
    std::array<std::array<float, kFlowPoints>, 8> flows;
    void layFlow (int which)
    {
        static const uint32_t ids[8] = { 1, 2, 3, 4, 11, 12, 13, 14 };
        static const int owner[8] = { Slot::PartKick, Slot::PartKick, Slot::PartSnare, Slot::PartHands, Slot::PartKick, Slot::PartKick, Slot::PartSnare, Slot::PartHands };
        auto& f = flows[(size_t) which]; size_t at = 0;
        for (int period = 1; period <= 32; period *= 2)
            for (int c = 0; c < 64 / period; ++c)
                f[at++] = gaussOf (mix (mix (mix (live[owner[which]], ids[which] * 131u), (uint32_t) period), (uint32_t) c));
    }
    float flow (int which, double beat) const
    {
        const auto& f = flows[(size_t) which];
        float sum = 0, power = 0; int base = 0;
        for (int period = 1; period <= 32; period *= 2)
        {
            const int cells = 64 / period;
            const double at = beat / period; const int i = (int) std::floor (at);
            float x = (float) (at - i); x = x * x * (3.0f - 2.0f * x);
            const float w = period == 1 ? 0.6f : 1.0f;
            sum += w * lerp (f[(size_t) (base + (i & (cells - 1)))], f[(size_t) (base + ((i + 1) & (cells - 1)))], x); power += w * w * 0.74f;
            base += cells;
        }
        return sum / std::sqrt (power);
    }
    uint32_t liveFor (int piece) const
    {
        switch (piece)
        {
            case PieceKick: return live[Slot::PartKick];
            case PieceSnare: return live[Slot::PartSnare];
            case PieceHats: case PieceCymbals: return live[Slot::PartHands];
            default: return live[Slot::PartToms];
        }
    }

    enum Place { Beat, Off8, OffA, OffE };
    Place place (int i) const
    {
        if (n == 16) { static const Place p[] = { Beat, OffE, Off8, OffA }; return p[i % 4]; }
        if (n == 12) { static const Place p[] = { Beat, OffE, Off8 }; return p[i % 3]; }
        static const Place p[] = { Beat, OffE, OffA, OffE, Off8, OffA }; return p[i % 6];
    }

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

    // ---- pad, left half: take notes away one at a time, least important first
    void simpler (float a, std::string& k, std::string& sn, std::string& c, std::string& t, std::string& p, bool dense) const
    {
        const int q = n / 4;
        const int snares = count (sn);
        // the backbeat stays, wherever this groove keeps it
        std::vector<bool> keep ((size_t) n, false);
        {
            bool found = false;
            for (int i : { q, 2 * q, 3 * q }) if (backbeat (sn[(size_t) i])) keep[(size_t) i] = found = true;
            if (! found)
                for (int from : { q, 3 * q })
                    for (int i = from; i < n; ++i) if (backbeat (sn[(size_t) i])) { keep[(size_t) i] = true; break; }
        }
        for (int i = 1; i < n; ++i)
        {
            const auto at = (size_t) i;
            const Place w = place (i);
            auto gone = [&] (int which, float from, float range) { return a > from + range * dice (part[which - 11], which, i); };

            if (k[at] != '.')
            {
                bool drop;
                if (dense) drop = w == Beat ? i != 2 * q && gone (11, 0.80f, 0.25f) : (w == Off8 ? gone (11, 0.50f, 0.35f) : gone (11, 0.05f, 0.45f));
                else if (k[at] == 'o') drop = gone (11, 0.04f, 0.20f);
                else drop = w == Beat ? i != 2 * q && gone (11, 0.62f, 0.36f) : (w == Off8 ? gone (11, 0.32f, 0.45f) : gone (11, 0.10f, 0.36f));
                if (drop) k[at] = '.';
            }
            if (sn[at] == 'g' || sn[at] == 'b') { if (gone (12, 0.03f, 0.32f)) sn[at] = '.'; }
            else if (sn[at] == 'm') { if (gone (12, 0.22f, 0.50f)) sn[at] = '.'; }
            else if (sn[at] != '.' && ! keep[at]) { if (gone (12, w == Beat ? 0.55f : (snares >= 6 ? 0.12f : 0.25f), 0.50f)) sn[at] = '.'; }

            if (c[at] != '.' && w != Beat)
            {
                if (w == Off8 ? gone (13, 0.64f, 0.30f) : (w == OffA ? gone (13, 0.22f, 0.26f) : gone (13, 0.06f, 0.24f))) c[at] = '.';
                else if (has ("oO", c[at]) && a > 0.52f && n == 16) c[at] = 'h';
            }
            for (auto* l : { &t, &p })
                if ((*l)[at] != '.' && w != Beat
                    && (has ("auvw", (*l)[at]) ? gone (14, 0.10f, 0.35f) : (w == Off8 ? gone (14, 0.45f, 0.40f) : gone (14, 0.14f, 0.40f))))
                    (*l)[at] = '.';
        }
    }

    float spotWeight (const char* spots, int i) const
    {
        if (n == 16) return (float) (spots[i] - '0') / 9.0f;
        return place (i) == Off8 ? 0.65f : (place (i) == Beat ? 0.15f : 0.30f);
    }
    bool freeForKick (const std::string& k, const std::string& sn, int i) const
    {
        if (k[(size_t) i] != '.' || has ("XRKf", sn[(size_t) i])) return false;
        const bool before = i > 0 && k[(size_t) (i - 1)] != '.', after = i + 1 < n && k[(size_t) (i + 1)] != '.';
        return ! (before && after);
    }

    // Adds the `want` best notes for this drummer, so every bit of movement on the pad adds something.
    template <typename Weight, typename Free, typename Put> void addBest (int want, uint32_t from, uint32_t tag, Weight&& weight, Free&& isFree, Put&& put) const
    {
        std::vector<std::pair<float, int>> spots;
        for (int i = 1; i < n; ++i)
            if (const float w = weight (i); w > 0.0f) spots.push_back ({ -w * (0.55f + 0.45f * dice (from, tag, i)), i });
        std::sort (spots.begin(), spots.end());
        for (const auto& x : spots)
        {
            if (want <= 0) break;
            if (isFree (x.second)) { put (x.second); --want; }
        }
    }

    // ---- pad, right half: let the drummer off the leash
    void busier (int b, float a, std::string& k, std::string& sn, std::string& c, std::string& t, bool dense) const
    {
        const int q = n / 4;
        const bool answer = b % 2 == 1;             // the second bar of a pair replies to the first
        auto whole = [&] (float x) { return (int) std::floor (x + 0.35f); };

        if (! dense)
            addBest (whole (a * (1.4f + 3.4f * D.busy)) + (answer && a > 0.35f ? 1 : 0), part[Slot::PartKick], answer ? 22u : 21u,
                     [&] (int i) { return spotWeight (D.kickSpots, i); }, [&] (int i) { return freeForKick (k, sn, i); },
                     [&] (int i) { k[(size_t) i] = spotWeight (D.kickSpots, i) > 0.55f ? 'x' : 'o'; });
        else if (count (k) < n)                     // double bass: fill in the gaps until it rolls
        {
            addBest (whole (a * (float) (n - count (k))), part[Slot::PartKick], 23, [&] (int i) { return place (i) == Off8 ? 1.0f : 0.8f; },
                     [&] (int i) { return k[(size_t) i] == '.'; }, [&] (int i) { k[(size_t) i] = 'x'; });
        }

        if (! blank (sn) && ! dense && (! machine || D.ghosty > 0.1f))
            addBest (whole (a * (1.0f + 4.0f * D.ghosty)), part[Slot::PartSnare], 24,
                     [&] (int i) { const float w = spotWeight (D.ghostSpots, i); return w > 0 ? w : (place (i) >= OffA ? 0.08f : 0.0f); },
                     [&] (int i) { return sn[(size_t) i] == '.' && t[(size_t) i] == '.' && ! has ("CEn", c[(size_t) i]); }, [&] (int i) { sn[(size_t) i] = 'g'; });
        if (dense)                                  // blasts and rolls: extra snares push into the next bar
        {
            const int extra = whole (a * 3.0f);
            if (b % 2 == 1 || a > 0.7f)
                for (int i = n - 1, left = extra; i >= n - q && left > 0; --i)
                    if (sn[(size_t) i] == '.') { sn[(size_t) i] = 'x'; --left; }
        }

        // hands
        const char lead = leadOf (c);
        if (! blank (c))
        {
            const bool hats = has ("hl", lead), ride = lead == 'r';
            const char on = hats ? 'h' : 'r', tap = hats ? 'i' : 'r';
            int beats = 0, offs = 0;
            for (int i = 0; i < n; ++i) if (c[(size_t) i] != '.') { if (place (i) == Beat) ++beats; else if (place (i) == Off8) ++offs; }
            const float room = D.accent == AccLilt ? 8.0f : (hats ? 4.5f : 2.5f);
            if (beats < 4)                          // washes on 1 and 3 become steady quarters
                addBest (whole (a * 2.4f), part[Slot::PartHands], 25, [&] (int i) { return place (i) == Beat ? 1.0f : 0.0f; }, [&] (int i) { return c[(size_t) i] == '.'; },
                         [&] (int i) { c[(size_t) i] = has ("cno", lead) ? 'r' : on; });
            if (offs < 4)                           // then 8ths
                addBest (whole (a * (float) (4 - offs) * 1.1f), part[Slot::PartHands], 26, [&] (int i) { return place (i) == Off8 ? 1.0f : 0.0f; }, [&] (int i) { return c[(size_t) i] == '.'; },
                         [&] (int i) { c[(size_t) i] = on; });
            if (hats || ride)                       // then taps in between
                addBest (whole ((a - (offs < 4 ? 0.5f : 0.12f)) * room), part[Slot::PartHands], 27, [&] (int i) { return place (i) == OffA ? 1.0f : (place (i) == OffE ? 0.75f : 0.0f); },
                         [&] (int i) { return c[(size_t) i] == '.' && ! has ("oO", c[(size_t) (i - 1)]); }, [&] (int i) { c[(size_t) i] = tap; });
            if (hats && n == 16)
                for (int i = 2; i < 16; i += 4)
                    if (has ("hH", c[(size_t) i]) && dice (part[Slot::PartHands], 28, i, b % 4) < a * D.openy * 0.38f) c[(size_t) i] = 'O';
            if (ride)
                for (int i = 0; i < n; i += q) if (has ("rR", c[(size_t) i]) && dice (part[Slot::PartHands], 29, i) < a * 0.8f) c[(size_t) i] = 'b';
        }
        if (! blank (t))
            addBest (whole (a * 3.5f), part[Slot::PartToms], 30, [&] (int i) { return place (i) >= OffA ? 0.8f : (place (i) == Off8 ? 1.0f : 0.0f); },
                     [&] (int i) { return t[(size_t) i] == '.' && sn[(size_t) i] == '.'; }, [&] (int i) { t[(size_t) i] = dice (part[Slot::PartToms], 32, i) < 0.6f ? 'w' : 'v'; });
    }

    // ---- nobody plays the same bar sixteen times: state it, nudge it, state it, turn it around
    void phrase (int b, std::string& k, std::string& sn, std::string& c, bool dense, bool fillBar) const
    {
        const float amount = std::min (1.0f, s.humanize * 2.0f) * (machine ? 0.45f : 1.0f) * lerp (0.50f, 1.0f, s.complexity);
        if (amount <= 0.01f || fillBar) return;
        const bool ghosts = ! blank (sn) && D.ghosty > 0.08f && s.ghosts > 0.1f;
        const int last8 = n == 16 ? 14 : n - n / 12, last16 = n - 1;

        // Each part looks at the same decision through its own seed and only makes its own move.
        // Unlocked, the seeds agree and exactly one part moves; locked parts repeat what they did.
        const std::string kick0 = k, snare0 = sn, hand0 = c;
        for (const int mover : { (int) Slot::PartKick, (int) Slot::PartSnare, (int) Slot::PartHands })
        {
            const uint32_t from = live[mover];
            const bool feet = mover == Slot::PartKick, left = mover == Slot::PartSnare, right = mover == Slot::PartHands;
            const float roll = dice (from, 41, b), pick = dice (from, 42, b);

            auto addKick = [&] { if (feet) addBest (1, from, 43u + (uint32_t) b, [&] (int i) { return spotWeight (D.kickSpots, i); }, [&] (int i) { return ! dense && freeForKick (k, sn, i); }, [&] (int i) { k[(size_t) i] = 'o'; }); };
            auto addGhost = [&] { if (left && ghosts) addBest (1, from, 63u + (uint32_t) b, [&] (int i) { return spotWeight (D.ghostSpots, i); }, [&] (int i) { return sn[(size_t) i] == '.'; }, [&] (int i) { sn[(size_t) i] = 'g'; }); };
            auto dropKick = [&] { for (int i = n - 1; feet && i > 0 && ! dense; --i) if (k[(size_t) i] != '.' && place (i) != Beat && count (k) > 2) { k[(size_t) i] = '.'; break; } };
            auto openAt = [&] (int i) { if (! right) return; if (has ("hHiI", c[(size_t) i])) c[(size_t) i] = 'O'; else if (has ("rR", c[(size_t) i])) c[(size_t) i] = 'b'; };

            switch (b % 4)
            {
                case 0:
                    if (b % 8 == 4 && roll < 0.45f * amount) { if (pick < 0.5f + 0.4f * D.ghosty) addGhost(); else addKick(); }
                    break;
                case 1:
                    if (roll < 0.78f * amount) { if (pick < 0.35f + 0.4f * D.busy) addKick(); else if (ghosts && pick < 0.85f) addGhost(); else openAt (n == 16 ? 6 + 4 * (int) (pick * 20.0f) % 8 : n / 2 - 1); }
                    break;
                case 2:
                    if (roll < 0.55f * amount) { if (pick < 0.40f) dropKick(); else if (pick < 0.40f + 0.35f * D.openy) openAt (n == 16 ? 10 : n - 1); else addGhost(); }
                    break;
                default:                                // the turn
                    if (roll < 0.95f * amount)
                    {
                        if (dense)
                        {
                            if (snare0[(size_t) last8] == '.') { if (left) sn[(size_t) last8] = 'x'; }
                            else if (right) c[(size_t) (n / 2)] = hand0[(size_t) (n / 2)] == '.' ? 'c' : 'C';
                        }
                        else if (pick < 0.40f && freeForKick (kick0, snare0, last8)) { if (feet) { k[(size_t) last8] = 'x'; if (D.busy > 0.6f && pick < 0.15f && n == 16 && freeForKick (k, sn, 11)) k[11] = 'o'; } }
                        else if (pick < 0.40f + 0.35f * D.openy) openAt (last8);
                        else if (ghosts) { if (left) { if (sn[(size_t) last16] == '.') sn[(size_t) last16] = 'm'; if (n == 16 && sn[13] == '.' && D.ghosty > 0.5f) sn[13] = 'g'; } }
                        else if (left && ! blank (sn) && sn[(size_t) last8] == '.') sn[(size_t) last8] = 'm';
                    }
            }
        }
    }

    void ghostNotes (int b, std::string& sn, const std::string& c) const
    {
        const float g = s.ghosts;
        for (int i = 0; i < n; ++i)
        {
            auto& ch = sn[(size_t) i];
            if (ch == 'g' && g < 0.5f && dice (part[Slot::PartSnare], 45, i) > g * 2.0f - 0.02f) ch = '.';
            // nobody plays every ghost note every time
            else if (ch == 'g' && ! machine && g < 0.9f && dice (live[Slot::PartSnare], 46, i, b) < 0.16f * std::min (1.0f, s.humanize * 2.0f)) ch = '.';
        }
        if (g > 0.5f && ! blank (sn))
            for (int i = 1; i < n; ++i)
                if (sn[(size_t) i] == '.' && ! has ("CEn", c[(size_t) i])
                    && dice (part[Slot::PartSnare], 47, i, b % 2) < (g - 0.5f) * 1.7f * (spotWeight (D.ghostSpots, i) + 0.11f) * (0.35f + D.ghosty))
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
            for (int i = 0; i < n; ++i)
            {
                auto& ch = c[(size_t) i];
                const float late = 0.18f * dice (part[Slot::PartHands], 48, i);      // steps open up one after another
                if (ch == 'i' && a > 0.35f + late) ch = 'h';
                if (ch == 'H' && a > 0.10f + late) ch = 'L';
                else if (ch == 'h' && a > 0.40f + late) ch = 'l';
                if (ch == 'L' && a > 0.62f + late) ch = 'O';
                else if (ch == 'l' && a > 0.80f + late) ch = 'o';
            }
        }
        else if (h < 0.5f)
        {
            const float a = (0.5f - h) * 2.0f;
            for (int i = 0; i < n; ++i)
            {
                auto& ch = c[(size_t) i];
                const float late = 0.18f * dice (part[Slot::PartHands], 48, i);
                if (ch == 'l' && a > 0.12f + late) ch = 'h';
                if (ch == 'L' && a > 0.12f + late) ch = 'H';
                if (ch == 'o' && a > 0.34f + late) ch = a > 0.62f + late ? 'h' : 'l';
                if (ch == 'O' && a > 0.34f + late) ch = a > 0.62f + late ? 'H' : 'L';
            }
        }
    }

    // Pad height changes what is played, not just how hard: quiet drummers close the hats and
    // come off the crashes, loud ones open up.
    void loudness (std::string& c) const
    {
        const float y = s.intensity;
        if (y < 0.36f)
        {
            const float a = (0.36f - y) / 0.36f;
            for (int i = 0; i < n; ++i)
            {
                auto& ch = c[(size_t) i];
                const float late = 0.15f * dice (part[Slot::PartHands], 49, i);
                if (ch == 'L' && a > 0.05f + late) ch = 'H';
                if (ch == 'l' && a > 0.10f + late) ch = 'h';
                if (s.hands == Hands::Auto || s.hands == Hands::Hat)
                {
                    if (ch == 'O' && a > 0.40f + late) ch = 'H';
                    if (ch == 'o' && a > 0.30f + late) ch = 'h';
                }
                if (s.hands == Hands::Auto)
                {
                    if (has ("ce", ch) && a > 0.12f + late) ch = 'r';
                    if (has ("CEn", ch) && a > 0.35f + late) ch = 'R';
                    if (ch == 'b' && a > 0.60f + late) ch = 'R';
                }
            }
        }
        else if (y > 0.74f && ! machine && s.hands == Hands::Auto && s.hats > 0.35f)
        {
            const float a = (y - 0.74f) / 0.26f * (0.55f + 0.75f * D.openy);
            const bool sixteenths = count (c) > (n == 16 ? 9 : 7);
            for (int i = 0; i < n; ++i)
            {
                auto& ch = c[(size_t) i];
                const float late = 0.15f * dice (part[Slot::PartHands], 49, i);
                if (ch == 'H' && a > 0.12f + late) ch = 'L';
                else if (ch == 'h' && ! sixteenths && a > 0.42f + late) ch = 'l';
                else if (ch == 'r' && place (i) == Beat && a > 0.35f + late) ch = 'b';
                if (ch == 'L' && a > 0.62f + late) ch = 'O';
                else if (ch == 'l' && a > 0.82f + late) ch = 'o';
            }
        }
    }

    void emit (std::vector<Hit>& out, char laneId, char ch, double beat, bool weakHand = false) const
    {
        Hit h {};
        if (ch == '.' || ! voiceFor (laneId, ch, h.voice, h.level, h.tap)) return;
        h.beat = beat;
        h.accent = (ch >= 'A' && ch <= 'Z') || (laneId == 's' && has ("fd", ch));
        h.alt = standIn (h.voice, laneId);
        if (weakHand) h.level *= 0.88f;
        if (laneId == 's' && has ("fdK", ch))
        {
            Hit g = h;
            g.accent = false;
            if (ch == 'K') { g.voice = Clap; g.level = 0.78f; g.alt = kSilent; out.push_back (g); }
            else
            {
                g.tap = g.ownMs = true; g.level = 0.38f; g.ms = -27.0f; out.push_back (g);
                if (ch == 'd') { g.level = 0.33f; g.ms = -58.0f; out.push_back (g); }
            }
        }
        if (laneId == 's' && ch == 'b')
        {
            Hit g = h; g.beat += 0.125; g.level *= 0.9f; out.push_back (g);
        }
        out.push_back (h);
    }

    // where a part goes when the kit doesn't have that drum
    uint8_t standIn (int voice, char laneId) const
    {
        switch (voice)
        {
            case Rim: case SideStick: return Snare;
            case HatHalf: return HatOpen;
            case HatPedal: return HatClosed;
            case RideBell: return Ride;
            case Crash2: case China: case Splash: return Crash1;
            case TomLow: return TomMid;
            case Clap: return laneId == 's' || noSnare ? (uint8_t) Snare : kSilent;
            case Tamb: case Cowbell: case Shaker: return noHand ? (uint8_t) HatClosed : kSilent;    // the only timekeeper: keep time on the hat
            default: return kSilent;
        }
    }

    void steadyParts (std::vector<Hit>& out) const
    {
        const double off = n == 16 ? 0.5 : 2.0 / 3.0;
        auto put = [&] (int voice, double beat, float level) { Hit h {}; h.voice = voice; h.beat = beat; h.level = level; out.push_back (h); };
        for (int q = 0; q < 4; ++q)
        {
            const float back = q % 2 == 1 ? 1.10f : 1.0f;
            put (PulseBeat, q, 0.66f * back);
            put (Pulse8, q, 0.62f * back); put (Pulse8, q + off, 0.48f);
            put (PulseOff, q + off, 0.66f);
            if (n == 16) { put (Pulse16, q, 0.58f * back); put (Pulse16, q + 0.25, 0.34f); put (Pulse16, q + 0.5, 0.48f); put (Pulse16, q + 0.75, 0.37f); }
            else { put (Pulse16, q, 0.58f * back); put (Pulse16, q + 1.0 / 3.0, 0.36f); put (Pulse16, q + 2.0 / 3.0, 0.46f); }
        }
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
    uint32_t part[Slot::NumParts] {}, live[Slot::NumParts] {}, who;     // part: what is played, live: how, this time
    bool machine;
    double bpm;
public:
    float fillPower;                            // how hard fills are played
private:
    int n = 16;
    bool noHand = false, noSnare = false;
    float tempoScale = 1.0f;
    int lastVel[NumVoices] = {};
};

// The pad also colours the fills: a busy, loud drummer doesn't suddenly play timid ones.
Slot withPad (const Slot& in)
{
    Slot s = in;
    s.fillComplexity = clamp01 (in.fillComplexity + (in.complexity - 0.5f) * 0.55f);
    s.fillIntensity = clamp01 (in.fillIntensity + (in.intensity - 0.62f) * 0.5f);
    return s;
}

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
    // turning a knob asks for the same groove over and over
    struct Last { std::array<int, 7> key {}; Lanes lanes; bool valid = false; };
    static thread_local Last last;
    const std::array<int, 7> key { s.genre, s.drummer, s.pattern, s.take[0], s.take[1], s.take[2], s.take[3] };
    if (last.valid && last.key == key) return last.lanes;

    const Lanes& base = book (s.genre, s.drummer)[(size_t) s.pattern];
    Lanes out = base;
    if (s.shuffled())
    {
        std::array<Lanes, Slot::NumParts> from;
        for (size_t i = 0; i < from.size(); ++i)
        {
            size_t same = 0; while (same < i && s.take[same] != s.take[i]) ++same;
            from[i] = same < i ? from[same] : (s.take[i] <= 0 ? base : shuffled (s, base, s.take[i]));
            out.bars = std::max (out.bars, from[i].bars);
        }
        const int total = out.bars * out.perBar;
        out.k = tile (from[Slot::PartKick].k, total); out.s = tile (from[Slot::PartSnare].s, total); out.c = tile (from[Slot::PartHands].c, total);
        out.t = tile (from[Slot::PartToms].t, total); out.p = tile (from[Slot::PartToms].p, total);
    }
    last = { key, out, true };
    return out;
}

bool reshuffle (Slot& s)
{
    const Lanes before = groove (s);
    int next = kDeepShuffles;
    for (int t : s.take) next = std::max (next, t);
    for (int tries = 0; tries < 60; ++tries)
    {
        ++next;
        Slot q = s;
        for (int i = 0; i < Slot::NumParts; ++i) if (((s.locks >> i) & 1) == 0) q.take[(size_t) i] = next;
        if (q.take == s.take) return false;
        if (! groove (q).sameNotesAs (before)) { s.take = q.take; return true; }
    }
    return false;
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

namespace
{
// Where a run of bars sits in a song
struct Spot { int occasion = 0; Lead lead = Lead::Auto; bool inSong = false, crashIn = true; float nextLoud = 0.62f; bool finale = false; };

Performance performPart (const Slot& in, int bars, double bpm, const Spot& at)
{
    const Slot s = withPad (in);
    Performance p;
    p.lengthBeats = bars * 4.0;
    Playing player (s, bpm, at.occasion);
    const FillDef* lastFill = nullptr;

    auto fillAt = [&] (int b)
    {
        if (at.inSong && b == bars - 1) return at.lead != Lead::Stop && at.lead != Lead::Straight;
        if (at.inSong && b == bars - 2) return false;           // leave room for the hand-over
        return s.fillEvery > 0 && (b + 1) % s.fillEvery == 0;
    };
    for (int b = 0; b < bars; ++b)
    {
        const bool handOver = at.inSong && b == bars - 1;
        FillPlan plan;
        player.fillPower = s.fillIntensity; player.swellFrom = player.swellTo = 0;
        if (fillAt (b))
        {
            const bool big = (b + 1) % 8 == 0 || s.fillEvery >= 8;
            const float roll = dice (player.fillSeed(), 51, b);
            Slot how = s;
            if (handOver && at.lead == Lead::Build)
            {
                plan.beats = bars == 1 ? 2 : (at.finale || bars >= 8 || roll < 0.5f ? 4 : 2);
                how.fillComplexity = clamp01 (s.fillComplexity + 0.18f);
                player.fillPower = std::max (s.fillIntensity, std::max (0.72f, at.nextLoud));
            }
            else if (handOver && at.lead == Lead::PullBack)
            {
                plan.beats = 1;
                how.fillComplexity = std::min (s.fillComplexity, 0.22f);
                player.fillPower = std::min (s.fillIntensity, 0.15f);
            }
            else
                plan.beats = s.fillStart > 0 ? 5 - s.fillStart
                                             : (big ? (roll < 0.25f + 0.6f * s.fillIntensity * s.fillComplexity * 1.6f ? 4 : 2)
                                                    : (roll < 0.25f + 0.5f * s.fillIntensity ? 2 : 1));
            plan.def = chooseFill (how, player.drummer(), player.steps(), plan.beats, mix (player.fillSeed(), 61u + (uint32_t) b), lastFill);
            lastFill = plan.def;
            if (plan.def == nullptr) plan.beats = 0;
        }
        // lean into a bigger section over two bars, ease off into a quieter one
        if (at.inSong && at.lead == Lead::Build)
        {
            if (handOver) { player.swellFrom = bars > 2 ? 0.05f : 0.0f; player.swellTo = 0.10f; }
            else if (b == bars - 2 && bars > 2) player.swellTo = 0.05f;
        }
        else if (handOver && at.lead == Lead::PullBack) { player.swellFrom = -0.03f; player.swellTo = -0.26f; }

        const bool afterFill = b > 0 && fillAt (b - 1);
        const bool crash = s.crash && ((b == 0 && at.crashIn) || afterFill || (s.fillEvery == 0 && b > 0 && b % 8 == 0));
        std::vector<Hit> hits;
        player.bar (b, plan, crash, hits);
        if (handOver && at.lead == Lead::Stop)          // everybody stops, the next section lands in the gap
            hits.erase (std::remove_if (hits.begin(), hits.end(), [] (const Hit& h) { return h.beat > 2.01; }), hits.end());
        player.play (b, hits, plan.def != nullptr, p.notes);
    }
    finish (p);
    return p;
}

float energy (const Slot& s) { return s.intensity * 0.75f + s.complexity * 0.25f; }
} // namespace

Performance perform (const Slot& in, int bars, double bpm) { return performPart (in, bars, bpm, {}); }

Lead resolveLead (const Song& song, int i, const std::array<Slot, kNumSlots>& slots)
{
    const auto& now = song.sections[(size_t) i];
    if (now.lead != Lead::Auto) return now.lead;
    const Slot& a = slots[(size_t) now.slot];
    const bool last = i + 1 >= (int) song.sections.size();
    if (last) return song.ending == Ending::Big ? Lead::Build : (song.ending == Ending::Hit && a.fillEvery > 0 ? Lead::Fill : Lead::Straight);
    if (a.fillEvery == 0) return Lead::Straight;                // you switched this slot's fills off
    const float lift = energy (slots[(size_t) song.sections[(size_t) (i + 1)].slot]) - energy (a);
    return lift > 0.045f ? Lead::Build : (lift < -0.045f ? Lead::PullBack : Lead::Fill);
}

Performance performSong (const Song& song, const std::array<Slot, kNumSlots>& slots, double bpm, std::vector<SectionMark>* marks)
{
    Performance out;
    std::array<int, kNumSlots> heard {};
    double at = 0;
    Lead before = Lead::Build;
    for (int i = 0; i < (int) song.sections.size(); ++i)
    {
        const auto& sec = song.sections[(size_t) i];
        const Slot& s = slots[(size_t) sec.slot];
        const bool last = i + 1 >= (int) song.sections.size();
        Spot spot;
        spot.inSong = true;
        spot.occasion = heard[(size_t) sec.slot]++;
        spot.lead = resolveLead (song, i, slots);
        spot.crashIn = before != Lead::PullBack || s.intensity > 0.58f;     // a quiet verse doesn't start with a crash
        spot.nextLoud = last ? 0.85f : slots[(size_t) song.sections[(size_t) (i + 1)].slot].intensity;
        spot.finale = last && song.ending == Ending::Big;
        const auto part = performPart (s, sec.bars, bpm, spot);
        if (marks != nullptr) marks->push_back ({ at, sec.slot });
        for (auto n : part.notes) { n.beat += at; out.notes.push_back (n); }
        at += part.lengthBeats;
        before = spot.lead;
    }
    if (! song.sections.empty() && song.ending != Ending::None)
    {
        const Slot& s = slots[(size_t) song.sections.back().slot];
        const int v = (int) lerp (70.0f, 122.0f, clamp01 (s.intensity * 1.25f));
        auto hit = [&] (int voice, int vel, float ms)
        {
            if (((s.mutes >> pieceOf (voice)) & 1) == 0) out.notes.push_back ({ at, ms, (uint8_t) voice, (uint8_t) std::max (1, std::min (127, vel)), kSilent });
        };
        hit (Kick, v - 2, 0.0f); hit (Crash1, v, 1.5f);
        if (song.ending == Ending::Big) hit (TomFloor, v - 8, 3.0f);
        if (marks != nullptr) marks->push_back ({ at, song.sections.back().slot });
        at += 4.0;
    }
    out.lengthBeats = at;
    std::stable_sort (out.notes.begin(), out.notes.end(), [] (const Note& a, const Note& b) { return a.beat < b.beat; });
    return out;
}

Song suggestSong (const std::array<Slot, kNumSlots>& slots)
{
    auto lower = [] (std::string n) { for (auto& c : n) if (c >= 'A' && c <= 'Z') c = (char) (c + 32); return n; };
    auto all = [&] (std::initializer_list<const char*> words, std::initializer_list<const char*> notThese = {})
    {
        std::vector<int> f;
        for (int i = 0; i < kNumSlots; ++i)
        {
            const auto n = lower (slots[(size_t) i].name);
            bool yes = false; for (auto* w : words) yes = yes || n.find (w) != std::string::npos;
            for (auto* w : notThese) if (n.find (w) != std::string::npos) yes = false;
            if (yes) f.push_back (i);
        }
        return f;
    };
    const auto intro = all ({ "intro" }), verse = all ({ "verse" }), pre = all ({ "pre-", "pre c", "prec", "build", "lift" }), chorus = all ({ "chorus", "hook", "drop" }, { "pre", "post", "last", "final" }),
               bridge = all ({ "bridge", "breakdown", "middle", "solo" }), final = all ({ "last", "final" }), outro = all ({ "outro", "ending" });
    Song song;
    auto add = [&] (const std::vector<int>& from, size_t which, int bars) { if (! from.empty()) song.sections.push_back ({ from[std::min (which, from.size() - 1)], bars, Lead::Auto }); };
    if (verse.empty() || chorus.empty())            // names give nothing away: take the first slots in order
    {
        static const int form[][2] = { { 0, 4 }, { 1, 16 }, { 2, 8 }, { 1, 16 }, { 2, 8 }, { 3, 8 }, { 2, 16 } };
        for (const auto& f : form) song.sections.push_back ({ f[0], f[1], Lead::Auto });
        return song;
    }
    add (intro, 0, 4); add (verse, 0, 16); add (pre, 0, 4); add (chorus, 0, 8);
    add (verse, 1, 16); add (pre, 0, 4); add (chorus, 1, 8);
    add (bridge, 0, 8); add (final.empty() ? chorus : final, final.empty() ? 1 : 0, 16); add (outro, 0, 4);
    return song;
}

Performance performFills (const Slot& in, double bpm)
{
    const Slot s = withPad (in);
    Performance p;
    p.lengthBeats = 16.0;
    Playing player (s, bpm);
    const FillDef* last = nullptr;
    for (int b = 0; b < 4; ++b)
    {
        FillPlan plan;
        plan.beats = 4;
        plan.def = chooseFill (s, player.drummer(), player.steps(), 4, mix (player.fillSeed(), 161u + (uint32_t) b), last);
        last = plan.def;
        std::vector<Hit> hits;
        player.bar (b, plan, false, hits);
        player.play (b, hits, false, p.notes);
    }
    finish (p);
    return p;
}
} // namespace drm
