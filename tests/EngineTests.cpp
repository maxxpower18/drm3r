#include "../Source/engine/Performer.h"
#include "../Source/engine/Player.h"
#include "../Source/engine/Rng.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <new>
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
            s.take.fill (n);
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

static std::array<Slot, kNumSlots> band()
{
    std::array<Slot, kNumSlots> b;
    static const char* const names[] = { "Intro", "Verse 1", "Verse 2", "Pre-Chorus", "Chorus 1", "Chorus 2", "Post-Chorus", "Bridge", "Breakdown", "Solo", "Build", "Last Chorus", "Outro" };
    for (int i = 0; i < kNumSlots; ++i) { b[(size_t) i] = slotFor (i % kNumGenres, i % 3, i); b[(size_t) i].name = i < 13 ? names[i] : "Slot"; b[(size_t) i].intensity = i == 4 || i == 5 || i == 11 ? 0.8f : 0.5f; }
    return b;
}
static double loudness (const Performance& p, double from, double to) { double v = 0; int n = 0; for (auto& x : p.notes) if (x.beat >= from - 0.01 && x.beat < to - 0.01 && x.voice < PulseBeat) { v += x.vel; ++n; } return n ? v / n : 0; }
static int notesIn (const Performance& p, double from, double to) { int n = 0; for (auto& x : p.notes) n += x.beat >= from - 0.01 && x.beat < to - 0.01 && x.voice < PulseBeat; return n; }

static void parts()
{
    // Shuffle leaves a locked part exactly as it was, down to touch and timing, and changes something else
    int changed = 0, total = 0; double kept = 0, all = 0;
    for (int g = 0; g < kNumGenres; ++g) for (int d = 0; d < 3; ++d) for (int p = 0; p < 25; p += 4) for (int part = 0; part < Slot::NumParts; ++part)
    {
        Slot s = slotFor (g, d, p); s.fillEvery = 0; reshuffle (s); s.locks = (uint8_t) (1 << part);
        const Lanes before = groove (s); const auto was = perform (s); const Slot old = s;
        ++total; if (! reshuffle (s)) { CHECK (s.take == old.take, "a failed shuffle changed the groove"); continue; }
        ++changed; const Lanes now = groove (s); const auto is = perform (s);
        CHECK (now.sameNotesAs (before) == false, "nothing changed");
        const std::string Lanes::* lane[] = { &Lanes::k, &Lanes::s, &Lanes::c, &Lanes::t };
        const auto& a = before.*lane[part]; const auto& b = now.*lane[part];
        for (size_t i = 0; i < std::max (a.size(), b.size()); ++i) CHECK (a[i % a.size()] == b[i % b.size()], "%s d%d p%d: locked part %d moved", genre (g).name, d, p, part);
        if (part == Slot::PartKick) for (auto& x : was.notes) if (x.voice == Kick) { ++all; for (auto& y : is.notes) if (y.voice == Kick && std::abs (x.beat - y.beat) < 1e-6 && std::abs (x.ms - y.ms) < 0.01f && std::abs (x.vel - y.vel) < 3) { ++kept; break; } }
    }
    std::printf ("locks: %d of %d shuffles found something new, %.1f%% of locked kicks untouched\n", changed, total, 100.0 * kept / all);
    CHECK (changed * 100 > total * 97, "locked shuffles run dry"); CHECK (kept > all * 0.96, "locked kicks drift");
    Slot s = slotFor (0, 0, 0); s.locks = 15; CHECK (! reshuffle (s), "everything is locked");
}

static void trims()
{
    int last = 0; for (int t = -10; t <= 10; ++t) { const int v = trimmed (40, t); CHECK (v >= last, "trim goes backwards"); last = v; }
    CHECK (trimmed (34, 0) == 34 && trimmed (34, 6) > 50 && trimmed (120, 10) <= 127 && trimmed (110, -10) < 45 && trimmed (1, -10) == 1, "trim range");
    Kit k; k.trims[1] = 5; k.extras[0] = { "Clap", true, 39, guessRole ("Clap"), -4 }; const auto v = viewOf (k);
    CHECK (finalVelocity (v, 1, 40) > 52 && finalVelocity (v, 0, 40) == 40 && finalVelocity (v, kBasics, 100) < 80, "trim reaches the drum");
}

static void songs()
{
    const auto b = band(); const Song song = suggestSong (b);
    CHECK (song.sections.size() == 10 && song.sections[0].slot == 0 && song.sections[4].slot == 2 && song.sections[8].slot == 11 && song.sections.back().slot == 12, "suggested song");
    std::vector<SectionMark> marks; const auto p = performSong (song, b, 124, &marks);
    CHECK (std::abs (p.lengthBeats - song.bars() * 4.0) < 1e-9 && marks.size() == song.sections.size() + 1, "song length");
    for (size_t i = 1; i < p.notes.size(); ++i) CHECK (p.notes[i].beat >= p.notes[i - 1].beat, "song out of order");
    // pre-chorus (bars 21-24) builds into the chorus; the chorus (25-32) hands over gently to the verse
    CHECK (resolveLead (song, 2, b) == Lead::Build && resolveLead (song, 3, b) == Lead::PullBack, "auto hand-overs");
    CHECK (loudness (p, 92, 96) > loudness (p, 80, 84), "no build: %.1f then %.1f", loudness (p, 80, 84), loudness (p, 92, 96));
    CHECK (loudness (p, 126, 128) < loudness (p, 112, 124) - 8, "no pull-back: %.1f then %.1f", loudness (p, 112, 124), loudness (p, 126, 128));
    int first = 0, second = 0; Song twice; twice.sections = { { 4, 8, Lead::Straight }, { 4, 8, Lead::Straight } }; twice.ending = Ending::None; const auto q = performSong (twice, b, 124);
    int sameFeel = 0; for (auto& x : q.notes) if (x.beat < 32) { ++first; for (auto& y : q.notes) if (y.voice == x.voice && std::abs (y.beat - 32 - x.beat) < 1e-6 && y.vel == x.vel && std::abs (y.ms - x.ms) < 0.05f) { ++sameFeel; break; } } else ++second;
    CHECK (std::abs (first - second) < first / 6 && sameFeel * 4 < first, "the second chorus is a photocopy: %d of %d", sameFeel, first);
    Song stop; stop.sections = { { 1, 4, Lead::Stop }, { 4, 4, Lead::Straight } }; stop.ending = Ending::Hit; const auto t = performSong (stop, b, 124);
    CHECK (notesIn (t, 14.1, 16) == 0 && notesIn (t, 12, 14.1) > 0 && notesIn (t, 32, 33) >= 2 && notesIn (t, 33, 36) == 0 && std::abs (t.lengthBeats - 36) < 1e-9, "stop and final hit");
    CHECK (performSong (Song(), b, 120).notes.empty() && Song().bars() == 0, "empty song");
    Song one; one.sections = { { 0, 1, Lead::Build } }; CHECK (performSong (one, b, 120).notes.size() > 4, "one-bar song");
    std::array<Slot, kNumSlots> plain; for (auto& s : plain) s.name = "Slot"; CHECK (suggestSong (plain).sections.size() == 7, "song without names");
}

static long allocations = 0; static bool counting = false;
static void songPlayback()
{
    const auto b = band(); const Song song = suggestSong (b);
    auto put = [&] (Rig& r) { std::vector<SectionMark> m; auto a = std::make_unique<SlotAudio>(); a->main = performSong (song, b, 120, &m); for (auto& x : m) a->marks.push_back ({ x.beat, x.slot }); r.player.setSong (std::move (a)); r.player.songOn = true; };
    const auto file = midiFile (performSong (song, b, 120), song.bars(), 120, viewOf (Kit()), "Song"); int written = 0;
    for (size_t i = 22; i + 2 < file.size(); ++i) if (file[i] == 0x99 && file[i + 1] < 128 && file[i + 2] > 0 && file[i + 2] < 128) { ++written; i += 2; }
    for (int block : { 64, 1024 }) { Rig r; put (r); r.run (song.bars() * 4 + 16, {}, block); CHECK (std::abs (r.ons() - written) < 8, "song at block %d: played %d of %d", block, r.ons(), written); CHECK (r.player.playingSlot == -1, "song never ends"); }
    { Rig r; put (r); r.host.ppq = 82; r.run (1); CHECK (r.player.playingSlot == 3 && std::abs (r.player.songPosition - 83) < 0.2, "joining mid-song: slot %d", r.player.playingSlot.load());
      r.player.songOn = false; r.run (4); CHECK (r.player.playingSlot >= 0 && r.player.songPosition < 0, "back to slots"); }
    { Rig r; put (r); r.player.songStart = 8; r.run (7.5); CHECK (r.ons() == 0, "started early"); r.run (4); CHECK (r.ons() > 4, "late start"); }
    { Rig r; put (r); r.host.playing = false; r.player.previewSong = true; r.player.previewFrom = 96; r.player.preview = true; r.run (2); CHECK (r.player.playingSlot == 4, "preview from the chorus"); }
    {   // tapping another part while previewing jumps there, and leaves nothing hanging
        Rig r; put (r); r.host.playing = false; r.player.previewSong = true; r.player.preview = true; r.run (1.1); CHECK (r.player.playingSlot == song.sections[0].slot, "preview from the top");
        for (double to : { 96.0, 20.0, 97.3, 0.0, 96.0 }) { r.player.previewSeek = to; r.run (1.1); CHECK (std::abs (r.player.songPosition - (to + 1.1)) < 0.2, "jump to %.1f landed on %.2f", to, r.player.songPosition.load()); }
        CHECK (r.player.playingSlot == 4, "jump to the chorus"); r.player.preview = false; r.run (1);
        std::map<int, int> open; for (auto& l : r.log) open[l.second.note] += l.second.velocity > 0 ? 1 : -1; for (auto& o : open) CHECK (o.second <= 0, "note %d left on after jumping", o.first);
        r.player.previewSeek = 96; r.run (1); const int before = r.ons(); r.player.previewFrom = 0.0; r.player.preview = true; r.run (1); CHECK (r.player.playingSlot == song.sections[0].slot && r.ons() > before, "an old jump must not come back");
    }
    { Rig r; put (r); r.run (2, { { 1, { 0, 50, 90, true, 1 } }, { 1.5, { 0, 30, 90, true, 1 } }, { 1.8, { 0, 30, 0, false, 1 } } }); int own = 0; for (auto& l : r.log) own += l.second.channel == 1; CHECK (own == 2, "keys during a song"); }
}

static void oldBugs()
{
    {   // the fill button must not double the next downbeat
        Rig r; int doubled = 0;
        for (int k = 0; k < 40; ++k)
        {
            r.host.ppq = std::floor (r.host.ppq / 4) * 4 + 4; r.player.requestSlot = k % kNumSlots; r.run (5); r.player.requestFill = true; r.log.clear(); r.run (7);
            double last = -9; for (auto& l : r.log) if (l.second.note == 36 && l.second.velocity > 0) { doubled += l.first - last < 0.04; last = l.first; }
        }
        CHECK (doubled == 0, "%d doubled kicks", doubled);
    }
    {   // switching on mid-note must not strand it
        Rig r; r.player.enabled = false; r.run (1, { { 0, { 0, 50, 100, true, 10 } } }); r.player.enabled = true; r.host.playing = false; r.log.clear(); r.run (1, { { r.host.ppq, { 0, 50, 0, false, 10 } } });
        CHECK (r.log.size() == 1 && r.log[0].second.velocity == 0, "stranded note");
    }
    {   // hosts that stop without note-offs
        Rig r; r.player.mode = 1; r.run (4, { { 0, { 0, 48, 100, true, 1 } } }); r.host.playing = false; r.run (1); r.host.playing = true; r.host.ppq = 0; r.log.clear(); r.run (4); CHECK (r.ons() == 0, "phantom slot");
    }
    {   // never ask for memory on the audio thread
        Rig r; r.out.reserve (4096); r.in.reserve (64); r.run (1); std::vector<MidiIn> none; none.reserve (8);
        allocations = 0; for (int i = 0; i < 6000; ++i) { counting = true; r.player.process (r.host, 256, none, r.out); counting = false; r.host.ppq += 256 * 2.0 / 48000; }
        CHECK (allocations == 0, "%ld allocations while playing", allocations);
    }
}

static void fileOutput()
{
    const Slot s = slotFor (0, 2, 0);
    const auto f = midiFile (perform (s), 4, 120, viewOf (Kit()), "Verse");
    CHECK (f.size() > 200 && f[0] == 'M' && f[12] == 3 && f[13] == 0xC0, "bad header");
    if (FILE* o = std::fopen ("test.mid", "wb")) { std::fwrite (f.data(), 1, f.size(), o); std::fclose (o); }
}

void* operator new (size_t n) { if (counting) ++allocations; if (void* p = std::malloc (n ? n : 1)) return p; throw std::bad_alloc(); }
void* operator new (size_t n, const std::nothrow_t&) noexcept { if (counting) ++allocations; return std::malloc (n ? n : 1); }
void operator delete (void* p) noexcept { std::free (p); }
void operator delete (void* p, const std::nothrow_t&) noexcept { std::free (p); }
void operator delete (void* p, size_t) noexcept { std::free (p); }

int main()
{
    content(); if (failures) { std::printf ("%d failures\n", failures); return 1; }
    shuffles(); playable(); dynamics(); feel(); kits(); parts(); trims(); songs(); playback(); songPlayback(); oldBugs(); fileOutput();
    std::printf (failures ? "%d failures\n" : "all good\n", failures);
    return failures != 0;
}
