// Developer tool: measures how the drummers play, over every groove in the plugin.
#include "../Source/engine/Performer.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <set>
using namespace drm;
static double sd (const std::vector<double>& v) { double m = 0, s = 0; for (double x : v) m += x; m /= (double) v.size(); for (double x : v) s += (x - m) * (x - m); return std::sqrt (s / (double) v.size()); }
template <typename F> static void every (F&& f) { for (int g = 0; g < kNumGenres; ++g) for (int d = 0; d < 3; ++d) for (int p = 0; p < 25; ++p) { Slot s; s.genre = g; s.drummer = d; s.pattern = p; f (s, genre (g).drummers[(size_t) d]); } }
static std::set<std::pair<int, int>> barNotes (const Performance& p, int b) { std::set<std::pair<int, int>> s; for (auto& n : p.notes) if (n.voice < 22 && n.beat >= b * 4 - .01 && n.beat < b * 4 + 3.99) s.insert ({ (int) std::lround ((n.beat - b * 4) * 24), n.voice }); return s; }
static double distance (const std::set<std::pair<int, int>>& a, const std::set<std::pair<int, int>>& b) { int d = 0; for (auto& x : a) d += ! b.count (x); for (auto& x : b) d += ! a.count (x); return d; }

int main()
{
    // 1. do limbs that strike together stay together, and does the time breathe rather than twitch?
    std::vector<double> together; double ac = 0; int acn = 0; int same = 0, pairs = 0; std::vector<double> diffs;
    every ([&] (Slot s, const DrummerDef& d)
    {
        if (d.machine) return;
        s.fillEvery = 0; const auto p = perform (s);
        std::map<int, std::vector<const Note*>> at; for (auto& n : p.notes) if (n.voice < 22 && n.ms > -18) at[(int) std::lround (n.beat * 48)].push_back (&n);
        std::vector<double> clock;
        for (auto& a : at) { double m = 0; for (auto* n : a.second) m += n->ms; clock.push_back (m / (double) a.second.size());
            for (auto* x : a.second) for (auto* y : a.second) if (x->voice == Kick && pieceOf (y->voice) == PieceHats) together.push_back (x->ms - y->ms); }
        double m = 0, c0 = 0, c1 = 0; for (double x : clock) m += x; m /= (double) clock.size();
        for (size_t i = 0; i + 4 < clock.size(); ++i) { c0 += (clock[i] - m) * (clock[i] - m); c1 += (clock[i] - m) * (clock[i + 4] - m); }
        if (c0 > 0) { ac += c1 / c0; ++acn; }
        for (int b = 1; b < 8; ++b) { const double x = distance (barNotes (p, b), barNotes (p, b - 1)); ++pairs; same += x == 0; diffs.push_back (x); }
    });
    double dm = 0; for (double x : diffs) dm += x;
    std::printf ("kick against hat, spread        %.1f ms\n", sd (together));
    std::printf ("timing carried over 4 strokes   %.2f  (0 = random twitch, 1 = steady drift)\n", ac / acn);
    std::printf ("bars identical to the last one  %.0f%%   notes changed per bar %.1f\n", 100.0 * same / pairs, dm / (double) diffs.size());

    // 2. the pad: complexity
    const float xs[] = { 0, .125f, .25f, .375f, .5f, .625f, .75f, .875f, 1 };
    double total[9] = {}; int dead[8] = {}, back[8] = {}, count = 0; double cliff = 0; std::map<std::string, int> stuck; int nothingRight = 0, nothingLeft = 0;
    every ([&] (Slot s, const DrummerDef&)
    {
        s.fillEvery = 0; double c[9]; for (int i = 0; i < 9; ++i) { s.complexity = xs[i]; int n = 0; for (auto& x : perform (s).notes) n += x.voice < 22; c[i] = n; total[i] += n; }
        ++count; for (int i = 0; i < 8; ++i) { dead[i] += c[i + 1] == c[i]; back[i] += c[i + 1] < c[i] - 2; cliff = std::max (cliff, (c[i + 1] - c[i]) / c[4]); }
        if (c[8] - c[4] < 8) { ++nothingRight; ++stuck[genre (s.genre).name]; } if (c[4] - c[0] < 8) ++nothingLeft;
    });
    std::printf ("pad left to right, notes per bar "); for (double t : total) std::printf ("%5.1f", t / count / 16); std::printf ("\n");
    std::printf ("  no change between positions   "); for (int d : dead) std::printf (" %3.0f%%", 100.0 * d / count); std::printf ("\n");
    std::printf ("  biggest single jump %.0f%% of the groove; grooves the right half barely changes: %d, the left half: %d of %d\n   ", 100 * cliff, nothingRight, nothingLeft, count);
    for (auto& x : stuck) std::printf (" %s %d", x.first.c_str(), x.second); std::printf ("\n");

    // 3. the pad: intensity
    for (float y : { 0.0f, .2f, .4f, .62f, .8f, 1.0f })
    {
        double sum[3] = {}; int n[3] = {}, open = 0, hats = 0, ceiling = 0, all = 0;
        every ([&] (Slot s, const DrummerDef&) { s.intensity = y; s.fillEvery = 0; Slot ref = s; ref.intensity = .62f;
            for (auto& x : perform (s).notes) { if (x.voice >= 22) continue; ++all; ceiling += x.vel > 125; if (pieceOf (x.voice) == PieceHats) { ++hats; open += x.voice == HatOpen || x.voice == HatHalf; sum[2] += x.vel; ++n[2]; }
                if (x.voice == Snare) { const double b = x.beat - std::floor (x.beat / 4) * 4; const bool bb = std::abs (b - 1) < .02 || std::abs (b - 3) < .02; if (bb) { sum[0] += x.vel; ++n[0]; } else if (std::abs (b * 4 - std::round (b * 4)) < .1 && ((int) std::lround (b * 4)) % 2) { sum[1] += x.vel; ++n[1]; } } } });
        std::printf ("pad height %.2f  backbeat %5.1f  in-between snares %5.1f  hats %5.1f  open hats %2.0f%%  at ceiling %.1f%%\n", (double) y, sum[0] / n[0], sum[1] / n[1], sum[2] / n[2], 100.0 * open / hats, 100.0 * ceiling / all);
    }
}
