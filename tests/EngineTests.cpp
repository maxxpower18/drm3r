#include "../Source/engine/Performer.h"
#include "../Source/engine/Player.h"
#include "../Source/engine/Rng.h"
#include <cmath>
#include <cstdio>
#include <map>
#include <set>
using namespace drm;

static int failures = 0;
#define CHECK(c, ...) do { if (! (c)) { ++failures; std::printf ("FAIL %s:%d  ", __FILE__, __LINE__); std::printf (__VA_ARGS__); std::printf ("\n"); } } while (0)

static Slot slotFor (int g, int d, int p) { Slot s; s.genre = g; s.drummer = d; s.pattern = p; s.name = "Test"; return s; }

static void content()
{
    std::vector<std::pair<std::string, Lanes>> all;
    int takes = 0;
    for (int g = 0; g < kNumGenres; ++g)
    {
        const auto& G = genre (g);
        auto add = [&] (const PatternDef& d)
        {
            try { all.emplace_back (std::string (G.name) + " / " + d.name, parse (d)); }
            catch (const std::exception& e) { CHECK (false, "%s: %s", G.name, e.what()); }
        };
        for (const auto& p : G.patterns) add (p);
        for (const auto& d : G.drummers)
        {
            for (const auto& p : d.own) add (p);
            for (const char* c : { d.takeCym, d.takeKick, d.takeSnare }) CHECK (std::string (c).size() == 15, "%s take codes: %s", d.name, c);
            CHECK (std::string (d.kickSpots).size() == 16 && std::string (d.ghostSpots).size() == 16, "%s spots", d.name);
        }
        for (int p = 0; p < 15; ++p)
        {
            Lanes a = groove (slotFor (g, 0, p)), b = groove (slotFor (g, 1, p)), c = groove (slotFor (g, 2, p));
            CHECK (! a.sameNotesAs (b) && ! a.sameNotesAs (c) && ! b.sameNotesAs (c), "%s / %s: two drummers play it the same", G.name, G.patterns[(size_t) p].name);
            takes += 3;
        }
    }
    for (size_t i = 0; i < all.size(); ++i)
        for (size_t j = i + 1; j < all.size(); ++j)
            CHECK (! all[i].second.sameNotesAs (all[j].second), "duplicate pattern: %s = %s", all[i].first.c_str(), all[j].first.c_str());
    CHECK (all.size() == 495, "expected 495 written patterns, got %d", (int) all.size());
    std::printf ("content: %d written patterns, %d drummer takes, %d fills\n", (int) all.size(), takes, (int) fills().size());
    for (const auto& f : fills())
    {
        const int per = f.grid == 't' ? 3 : (f.grid == 'x' ? 6 : 4);
        for (const char* l : { f.snare, f.cym, f.tom }) CHECK ((int) std::string (l).size() <= per * f.beats, "fill too long: %s", l);
        CHECK (std::string (f.kick).empty() || (per * f.beats) % (int) std::string (f.kick).size() == 0, "fill kick does not tile: %s", f.kick);
    }
}

static void shuffles()
{
    int same = 0, total = 0;
    for (int g = 0; g < kNumGenres; ++g) for (int d = 0; d < 3; ++d) for (int p = 0; p < 25; ++p)
    {
        Slot s = slotFor (g, d, p);
        std::vector<Lanes> seen { groove (s) };
        for (int n = 1; n <= 6; ++n)
        {
            s.shuffle = n;
            Lanes L = groove (s);
            CHECK (! L.sameNotesAs (seen[0]), "%s d%d p%d shuffle %d equals the original", genre (g).name, d, p, n);
            for (size_t i = 1; i < seen.size(); ++i) { ++total; same += L.sameNotesAs (seen[i]); }
            seen.push_back (L);
        }
    }
    std::printf ("shuffles: %d of %d pairs coincide\n", same, total);
    CHECK (same * 100 < total, "shuffles repeat too often");
}

static void playable()
{
    int worst = 0; long notes = 0;
    for (int g = 0; g < kNumGenres; ++g) for (int d = 0; d < 3; ++d) for (int p = 0; p < 25; ++p)
        for (float x : { 0.0f, 0.5f, 1.0f }) for (double bpm : { 70.0, 125.0, 200.0 })
        {
            Slot s = slotFor (g, d, p);
            s.complexity = s.fillComplexity = s.ghosts = x;
            const auto perf = perform (s, kCycleBars, bpm);
            notes += (long) perf.notes.size();
            int real = 0; for (const auto& n : perf.notes) real += n.voice < PulseBeat;
            CHECK (real > 4, "%s d%d p%d nearly empty", genre (g).name, d, p);
            if (genre (g).drummers[(size_t) d].machine) continue;
            std::map<long, std::set<int>> at;
            for (const auto& n : perf.notes)
            {
                CHECK (n.vel >= 1 && n.vel <= 127, "velocity %d", n.vel);
                CHECK (std::abs (n.ms) <= 70.1f, "timing %f", (double) n.ms);
                if (n.voice >= PulseBeat) continue;
                const int piece = pieceOf (n.voice);
                if (piece != PieceKick && piece != PiecePerc && n.voice != HatPedal) at[std::lround (n.beat * 960)].insert (n.voice);
            }
            for (auto& a : at)
            {
                worst = std::max (worst, (int) a.second.size());
                CHECK (a.second.size() <= 2, "%s / %s p%d (%s) needs %d hands at beat %.2f", genre (g).name, genre (g).drummers[(size_t) d].name, p, patternDef (s).name, (int) a.second.size(), (double) a.first / 960.0);
            }
        }
    std::printf ("playable: most hands in use at once = %d (over %ld notes)\n", worst, notes);
}

static void dynamics()
{
    // backbeats loud and steady, ghosts far below, hats alive in between
    double sum[4] = {}, sq[4] = {}; int n[4] = {};
    int repeats = 0, hats = 0, lastHat = -1, pinned = 0, all = 0;
    for (int g : { 0, 1, 6, 7 }) for (int d = 0; d < 3; ++d) for (int p = 0; p < 25; ++p)
    {
        Slot s = slotFor (g, d, p); s.fillEvery = 0;
        for (const auto& note : perform (s).notes)
        {
            int c = -1;
            if (note.voice == Snare) c = note.vel < 60 ? 1 : (note.vel > 88 ? 0 : -1);
            else if (note.voice == HatClosed) { c = 2; ++hats; repeats += note.vel == lastHat; lastHat = note.vel; }
            else if (note.voice == Kick) c = 3;
            ++all; pinned += note.vel >= 126;
            if (c >= 0) { sum[c] += note.vel; sq[c] += note.vel * note.vel; ++n[c]; }
        }
    }
    const char* names[] = { "backbeat", "ghosts", "closed hat", "kick" };
    double mean[4], sd[4];
    for (int i = 0; i < 4; ++i) { mean[i] = sum[i] / n[i]; sd[i] = std::sqrt (sq[i] / n[i] - mean[i] * mean[i]); std::printf ("  %-11s mean %5.1f  spread %4.1f  (%d notes)\n", names[i], mean[i], sd[i], n[i]); }
    std::printf ("  identical neighbouring hats: %.1f%%, notes at the ceiling: %.2f%%\n", 100.0 * repeats / hats, 100.0 * pinned / all);
    CHECK (mean[0] > 100 && mean[1] < 48 && mean[2] > 55 && mean[2] < 88, "balance is off");
    CHECK (repeats < hats / 25, "machine-gun hats");

    Slot s = slotFor (0, 0, 0);
    auto avg = [] (const Performance& p) { double t = 0; for (auto& x : p.notes) t += x.vel; return t / (double) p.notes.size(); };
    s.intensity = 0.1f; const double soft = avg (perform (s)); s.intensity = 0.95f; const double loud = avg (perform (s));
    CHECK (loud - soft > 30, "intensity does little: %.1f to %.1f", soft, loud);
    CHECK (loud - soft > 35, "pad height does too little");
    s.intensity = 0.62f; s.humanize = 0;
    float ms = 0; for (auto& x : perform (s).notes) ms = std::max (ms, std::abs (x.ms));
    CHECK (ms < 6.0f, "humanize 0 still loose: %f ms", (double) ms);
    // complexity adds notes steadily
    s.humanize = 0.5f; size_t before = 0;
    for (float x = 0; x <= 1.01f; x += 0.25f) { s.complexity = x; size_t c = 0; for (auto& n : perform (s).notes) c += n.voice < PulseBeat; std::printf ("  complexity %.2f -> %d notes\n", (double) x, (int) c); CHECK (c + 6 >= before, "complexity went backwards"); before = c; }
    // same settings, same performance
    CHECK (perform (s).notes.size() == perform (s).notes.size() && perform (s).notes[20].vel == perform (s).notes[20].vel, "not repeatable");
}

struct Rig
{
    Player player; std::vector<MidiOut> out; std::vector<MidiIn> in; Host host; std::vector<std::pair<double, MidiOut>> log;
    Rig() { for (int i = 0; i < kNumSlots; ++i) { auto a = std::make_unique<SlotAudio>(); Slot s = slotFor (i % kNumGenres, i % 3, i); a->main = perform (s); a->fill = performFills (s); player.setSlot (i, std::move (a)); } host.playing = true; }
    void run (double beats, std::vector<std::pair<double, MidiIn>> events = {}, int block = 512)
    {
        const double bps = host.bpm / 60.0 / host.sampleRate; const double end = host.ppq + beats;
        while (host.ppq < end - 1e-9)
        {
            const int n = std::min (block, (int) std::ceil ((end - host.ppq) / bps - 1e-6));
            in.clear();
            for (auto& e : events) if (e.first >= host.ppq - 1e-9 && e.first < host.ppq + n * bps - 1e-9) { auto m = e.second; m.sample = std::min (n - 1, std::max (0, (int) std::lround ((e.first - host.ppq) / bps))); in.push_back (m); }
            player.process (host, n, in, out);
            for (auto& o : out) { CHECK (o.sample >= 0 && o.sample < std::max (n, 1), "sample out of block"); log.push_back ({ host.ppq + o.sample * bps, o }); }
            host.ppq += n * bps;
        }
    }
    int ons() const { int c = 0; for (auto& l : log) c += l.second.velocity > 0; return c; }
};

static void playback()
{
    {   // what you hear is what you drag, whatever the buffer size
        const auto f = midiFile (perform (slotFor (0, 0, 0)), 16, 120, viewOf (Kit()), "x"); int written = 0;
        for (size_t i = 22; i + 2 < f.size(); ++i) if (f[i] == 0x99 && f[i + 1] < 128 && f[i + 2] > 0 && f[i + 2] < 128) { ++written; i += 2; }
        for (int block : { 64, 512, 1024, 4096 })
        {
            Rig r; r.run (64.0, {}, block);
            CHECK (std::abs (r.ons() - written) <= 3, "block %d: played %d of %d notes", block, r.ons(), written);
        }
    }
    {   // every note on gets its note off
        Rig r; r.run (16.0); r.host.playing = false; r.run (1.0);
        std::map<int, int> open; for (auto& l : r.log) open[l.second.note] += l.second.velocity > 0 ? 1 : -1;
        for (auto& o : open) CHECK (o.second == 0, "note %d left hanging (%d)", o.first, o.second);
    }
    {   // keys mode: silent until a slot key is held, stops on release
        Rig r; r.player.mode = 1;
        r.run (12.0, { { 4.0, { 0, 48 + 5, 100, true, 1 } }, { 8.0, { 0, 48 + 5, 0, false, 1 } } });
        for (auto& l : r.log) if (l.second.velocity > 0) CHECK (l.first > 3.99 && l.first < 8.01, "keys mode played at %.2f", l.first);
        CHECK (r.ons() > 5, "keys mode never played");
        for (auto& l : r.log) CHECK (l.second.channel == 10, "trigger key leaked to the kit");
    }
    {   // back-to-back slot clips switch exactly on the bar
        Rig r; r.player.mode = 1;
        r.run (4.0, { { 0.0, { 0, 48, 100, true, 1 } } }); CHECK (r.player.playingSlot == 0, "slot 0");
        r.run (4.0, { { 4.0, { 0, 49, 100, true, 1 } }, { 4.0, { 0, 48, 0, false, 1 } } }); CHECK (r.player.playingSlot == 1, "slot 1, got %d", r.player.playingSlot.load());
    }
    {   // follow mode: a live key press waits for the bar line
        Rig r; r.run (3.0, { { 1.5, { 0, 48 + 7, 100, true, 1 } } }); CHECK (r.player.playingSlot == 0 && r.player.queuedSlot == 7, "queue");
        r.run (2.0); CHECK (r.player.playingSlot == 7, "switch");
    }
    {   // off = your own MIDI passes through untouched, nothing added
        Rig r; r.player.enabled = false;
        r.run (8.0, { { 1.0, { 0, 50, 77, true, 3 } }, { 2.0, { 0, 50, 0, false, 3 } } });
        CHECK (r.log.size() == 2 && r.log[0].second.velocity == 77 && r.log[0].second.channel == 3, "bypass is not clean (%d events)", (int) r.log.size());
    }
    {   // fill key, then a crash on the next bar
        Rig r; r.run (8.0, { { 4.0, { 0, 68, 100, true, 1 } }, { 7.9, { 0, 68, 0, false, 1 } } });
        r.run (0.5); bool crash = false; for (auto& l : r.log) crash = crash || (l.second.note == 49 && l.second.velocity > 0 && std::abs (l.first - 8.0) < 0.05);
        CHECK (crash, "no crash after a triggered fill");
    }
    {   // preview runs with the transport stopped
        Rig r; r.host.playing = false; r.player.preview = true; r.run (8.0); CHECK (r.ons() > 10, "preview silent");
    }
    {   // loop jump
        Rig r; r.run (8.0); r.host.ppq = 0; const int before = r.ons(); r.run (8.0); CHECK (r.ons() > before + 10, "loop");
    }
}

static void kits()
{
    // a bare kit plays every groove using only its nine drums
    const Kit bare; std::set<int> have (bare.notes.begin(), bare.notes.end());
    for (int g = 0; g < kNumGenres; ++g) for (int d = 0; d < 3; ++d) for (int p = 0; p < 25; ++p)
    {
        int heard = 0;
        for (const auto& n : perform (slotFor (g, d, p)).notes) route (viewOf (bare), n.voice, n.alt, n.vel, [&] (int note, int v, int) { ++heard; CHECK (have.count (note) == 1, "stray note %d", note); CHECK (v >= 1 && v <= 127, "vel %d", v); });
        CHECK (heard > 8, "%s d%d p%d (%s) nearly silent on the basic kit: %d", genre (g).name, d, p, patternDef (slotFor (g, d, p)).name, heard);
    }
    // extras: off = silent; a shaker on 16ths plays in every groove; layers double the snare; claps go to a clap once there is one
    Kit k; k.extras[0] = { "Shaker", true, 70, guessRole ("Shaker") }; k.extras[1] = { "Noise snare", true, 71, guessRole ("Noise snare") }; k.extras[2] = { "Claps", false, 39, guessRole ("Claps") };
    auto count = [&] (int g, int p, int note) { int c = 0; Slot s = slotFor (g, 0, p); s.fillEvery = 0; for (const auto& n : perform (s).notes) route (viewOf (k), n.voice, n.alt, n.vel, [&] (int x, int, int) { c += x == note; }); return c; };
    CHECK (count (0, 0, 70) == 256, "shaker 16ths: %d", count (0, 0, 70));
    CHECK (count (0, 0, 71) == count (0, 0, 38), "snare layer");
    CHECK (count (3, 1, 39) == 0, "an extra that is off made a sound"); const int before = count (3, 1, 38); k.extras[2].on = true;
    CHECK (count (3, 1, 39) > 16, "claps"); CHECK (count (3, 1, 38) == before, "snare lost to the clap");
    CHECK (std::string (roles()[(size_t) guessRole ("Cowbell")].name) == "Cowbell parts" && std::string (roles()[(size_t) guessRole ("Ride Bell")].name) == "Ride bell parts" && guessRole ("Bob") == 0
           && std::string (roles()[(size_t) guessRole ("Side Stick")].name) == "Side stick parts", "name guessing");
    CHECK (roles().size() == 21, "roles table");
    for (int i = 0; i < (int) roles().size(); ++i) CHECK (roles()[(size_t) i].voice == roleVoice[i] && roles()[(size_t) i].layer == roleLayer[i], "role %d tables differ", i);
}

static void feel()
{
    // the pad never goes backwards or stalls for long, and both ends are worth going to
    int stuck = 0;
    for (int g = 0; g < kNumGenres; ++g) for (int d = 0; d < 3; ++d) for (int p = 0; p < 25; ++p)
    {
        Slot s = slotFor (g, d, p); s.fillEvery = 0; int last = -1, first = 0;
        for (float x : { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f })
        {
            s.complexity = x; int c = 0; for (auto& n : perform (s).notes) c += n.voice < PulseBeat;
            if (last >= 0) CHECK (c + 10 >= last, "%s d%d p%d: moving right to %.2f lost notes (%d to %d)", genre (g).name, d, p, (double) x, last, c);
            if (last < 0) first = c;
            last = c;
        }
        stuck += last - first < 16;
    }
    CHECK (stuck < 25, "%d grooves ignore the pad", stuck);
    // a small move on the pad must not re-roll the notes that stay
    Slot s = slotFor (0, 2, 3); s.complexity = 0.60f; const auto a = perform (s); s.complexity = 0.66f; const auto b = perform (s);
    int kept = 0, moved = 0;
    for (auto& x : a.notes) for (auto& y : b.notes) if (x.voice == y.voice && std::abs (x.beat - y.beat) < 1e-6 && std::abs (x.ms - y.ms) < 30) { ++kept; moved += std::abs (x.ms - y.ms) > 0.01f || std::abs (x.vel - y.vel) > 6; }
    CHECK (moved * 12 < kept, "moving the pad re-rolled %d of %d notes", moved, kept);
}

static void fileOutput()
{
    const Slot s = slotFor (0, 2, 0);
    const auto f = midiFile (perform (s), 4, 120, viewOf (Kit()), "Verse");
    CHECK (f.size() > 200 && f[0] == 'M' && f[12] == 3 && f[13] == 0xC0, "bad header");
    if (FILE* o = std::fopen ("test.mid", "wb")) { std::fwrite (f.data(), 1, f.size(), o); std::fclose (o); }
}

int main()
{
    content(); if (failures) { std::printf ("%d failures\n", failures); return 1; }
    shuffles(); playable(); dynamics(); feel(); kits(); playback(); fileOutput();
    std::printf (failures ? "%d failures\n" : "all good\n", failures);
    return failures != 0;
}
