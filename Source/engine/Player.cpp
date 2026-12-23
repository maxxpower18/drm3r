#include "Player.h"
#include <algorithm>
#include <cmath>

namespace drm
{
int mapVelocity (int v, int lo, int hi)
{
    if (v <= 0) return 0;
    const float t = (float) (v - 1) / 126.0f;
    return std::max (1, std::min (127, (int) std::lround ((float) lo + t * (float) (hi - lo))));
}

Player::Player()
{
    for (auto& i : incoming) i.store (nullptr);
    for (int v = 0; v < NumVoices; ++v) { hitCount[(size_t) v] = 0; hitVel[(size_t) v] = 0; }
    for (auto& t : kitTrims) t = 0;
    lastPlayed.fill (-1000000);
    noteStart.fill (-1000000);
    setKit (viewOf (Kit()));
    kit = readKit();
}

Player::~Player()
{
    collectGarbage();
    for (auto& i : incoming) delete i.exchange (nullptr);
    for (auto* c : current) delete c;
}

void Player::setSlot (int index, std::unique_ptr<SlotAudio> s)
{
    delete incoming[(size_t) index].exchange (s.release());     // an unused older render is simply dropped
    collectGarbage();
}

void Player::setKit (const KitView& k)
{
    for (int i = 0; i < kBasics; ++i) kitNotes[(size_t) i].store (k.notes[(size_t) i]);
    for (int i = 0; i < kExtras; ++i) { const auto& x = k.extras[(size_t) i]; kitExtras[(size_t) i].store (x.role > 0 && x.note >= 0 ? x.note * 256 + x.role : 0); }
    for (int i = 0; i < kOutputs; ++i) kitTrims[(size_t) i].store (k.trims[(size_t) i]);
    kitChannel = k.channel; kitMin = k.velMin; kitMax = k.velMax;
}

KitView Player::readKit() const
{
    KitView k;
    for (int i = 0; i < kBasics; ++i) k.notes[(size_t) i] = (int16_t) kitNotes[(size_t) i].load (std::memory_order_relaxed);
    for (int i = 0; i < kExtras; ++i) if (const int x = kitExtras[(size_t) i].load (std::memory_order_relaxed); x > 0) k.extras[(size_t) i] = { (int16_t) (x / 256), (int8_t) (x % 256) };
    for (int i = 0; i < kOutputs; ++i) k.trims[(size_t) i] = (int8_t) kitTrims[(size_t) i].load (std::memory_order_relaxed);
    k.channel = kitChannel.load (std::memory_order_relaxed); k.velMin = kitMin.load (std::memory_order_relaxed); k.velMax = kitMax.load (std::memory_order_relaxed);
    return k;
}

void Player::collectGarbage()
{
    int r = trashRead.load (std::memory_order_relaxed);
    const int w = trashWrite.load (std::memory_order_acquire);
    while (r != w) { delete trash[(size_t) r]; r = (r + 1) % kTrash; }
    trashRead.store (r, std::memory_order_release);
}

double Player::barOf (double p) const { return barOrigin + std::floor ((p - barOrigin) / 4.0 + 1.0e-6) * 4.0; }

void Player::noteOn (int note, int vel, int channel, int sample, std::vector<MidiOut>& out)
{
    if (note < 0 || note > 127) return;
    Active* freeSlot = nullptr;
    for (auto& a : active)
    {
        if (a.note == note && a.channel == channel) { out.push_back ({ sample, note, 0, channel }); a.note = -1; }
        if (a.note < 0 && freeSlot == nullptr) freeSlot = &a;
    }
    if (freeSlot == nullptr) return;
    out.push_back ({ sample, note, vel, channel });
    *freeSlot = { note, channel, sample + (int) (0.07 * sampleRate) };
}

void Player::play (int voice, int alt, int vel, int sample, std::vector<MidiOut>& out, bool grace)
{
    const int64_t now = clock + sample;
    const int heard = route (kit, voice, alt, vel, [&] (int note, int v, int output)
    {
        if (note < 0 || note > 127) return;
        // two written parts can share one drum: strike it once
        if (! grace && now - noteStart[(size_t) note] < (int64_t) (0.004 * sampleRate)) return;
        noteOn (note, finalVelocity (kit, output, v), kit.channel, sample, out);
        noteStart[(size_t) note] = now;
    });
    if (! grace) lastPlayed[(size_t) voice] = now;      // the soft stroke of a flam never blocks the main one
    if (heard < 0) return;
    hitVel[(size_t) heard].store (vel, std::memory_order_relaxed);
    hitCount[(size_t) heard].fetch_add (1, std::memory_order_relaxed);
}

void Player::allOff (std::vector<MidiOut>& out, int sample)
{
    for (auto& a : active)
        if (a.note >= 0) { out.push_back ({ sample, a.note, 0, a.channel }); a.note = -1; }
}

void Player::start (int newSlot, double at, double newOrigin)
{
    slot = newSlot; sounding = true; origin = newOrigin; startPpq = at; pending = -1;
}

// A slot key arrived (or a slot was tapped) at time `at`
void Player::trigger (int newSlot, double at)
{
    const double bar = barOf (at), into = at - bar;
    if (4.0 - into < 0.15)                              // a hair early: it means the next bar
        { pending = newSlot; pendingAt = bar + 4.0; return; }
    if (into < 0.26)                                    // on (or just after) the bar line
        { start (newSlot, at, bar); return; }
    if (sounding && switchOnBar.load (std::memory_order_relaxed))
        { pending = newSlot; pendingAt = bar + 4.0; return; }
    start (newSlot, at, bar);                           // drop in mid-bar, in time
}

// Everything in `perf` whose performed time falls in [from, to)
void Player::emit (const Performance& perf, double org, bool loops, double from, double to, double notBefore, double notAfter, const Block& block, std::vector<MidiOut>& out)
{
    if (perf.notes.empty() || perf.lengthBeats <= 0 || to <= from) return;
    constexpr double eps = 1.0e-9;
    const double msToBeats = bpm / 60000.0;
    const double reach = std::max (0.05, 75.0 * msToBeats);     // no note sits further than this from its grid line
    const double len = perf.lengthBeats;
    for (double cycle = loops ? std::max (0.0, std::floor ((from - reach - org) / len)) : 0.0; org + cycle * len < to + reach; cycle += 1.0)
    {
        const double base = org + cycle * len;
        auto it = std::lower_bound (perf.notes.begin(), perf.notes.end(), from - reach - base, [] (const Note& n, double b) { return n.beat < b; });
        for (; it != perf.notes.end() && base + it->beat < to + reach; ++it)
        {
            const double grid = base + it->beat;
            if (grid < notBefore - 0.02 || grid >= notAfter - eps) continue;
            const double when = std::max (grid + (double) it->ms * msToBeats, notBefore);
            if (when < from - eps || when >= to - eps) continue;
            const int sample = std::max (0, std::min (block.samples - 1, (int) ((when - block.start) / block.beatsPerSample)));
            // Nobody strikes one drum twice within 20 ms: an outgoing slot, or a crash after a fill,
            // may already have played this downbeat.
            const bool grace = it->ms < -15.0f && it->vel < 70;
            if (! grace && clock + sample - lastPlayed[it->voice] < (int64_t) (0.02 * sampleRate)) continue;
            play (it->voice, it->alt, it->vel, sample, out, grace);
        }
        if (! loops) break;
    }
}

void Player::crashInto (double from, double to, const Block& block, std::vector<MidiOut>& out)
{
    if (crashAt < from - 1.0e-9 || crashAt >= to - 1.0e-9) return;
    const int sample = std::max (0, std::min (block.samples - 1, (int) ((crashAt - block.start) / block.beatsPerSample)));
    for (const auto& hit : { std::pair<int, int> (Crash1, 112), std::pair<int, int> (Kick, 108) })
        if (clock + sample - lastPlayed[(size_t) hit.first] > (int64_t) (0.03 * sampleRate)) play (hit.first, kSilent, hit.second, sample, out);
    crashAt = -1.0e9;
}

void Player::render (double t0, double t1, const Block& block, std::vector<MidiOut>& out)
{
    if (! sounding || t1 <= t0) return;
    const SlotAudio* audio = current[(size_t) slot];
    if (audio == nullptr) return;
    const double limit = pending >= 0 ? pendingAt : 1.0e18;
    const bool filling = fillHeld || t0 < fillUntil - 1.0e-9;
    crashInto (t0, t1, block, out);
    emit (filling ? audio->fill : audio->main, origin, true, t0, t1, startPpq, limit, block, out);
}

// The arranged song: follows the host's position, ignores the slot keys
void Player::playSong (double t0, double t1, bool jumped, const Block& block, const std::vector<MidiIn>& in, std::vector<MidiOut>& out)
{
    const auto& song = *current[kSong];
    const int base = baseNote.load (std::memory_order_relaxed);
    if (jumped || ! wasSong) { startPpq = t0; fillUntil = crashAt = -1.0e9; }
    origin = preview.load (std::memory_order_relaxed) ? 0.0 : songStart.load (std::memory_order_relaxed);
    sounding = false; pending = -1;

    for (const auto& e : in)
    {
        const int k = e.note - base;
        if (e.on) lastNoteIn.store (e.note, std::memory_order_relaxed);
        if (wasPassed (e) || k < 0 || k > kStopOffset || learning.load (std::memory_order_relaxed)) passOn (e, out);
    }

    const double at = t0 - origin;
    int playing = -1; double from = 0;
    for (const auto& m : song.marks) if (at >= m.beat - 1.0e-6) { playing = m.slot; from = m.beat; }
    if (at >= song.main.lengthBeats || at < 0) playing = -1;

    if (requestFill.exchange (false) && playing >= 0) fillUntil = crashAt = origin + std::floor (at / 4.0 + 1.0e-6) * 4.0 + 4.0;
    double t = t0;
    if (fillUntil > t && playing >= 0 && current[(size_t) playing] != nullptr)
    {
        const double end = std::min (t1, fillUntil);
        emit (current[(size_t) playing]->fill, origin + std::floor (from / 16.0) * 16.0, true, t, end, startPpq, fillUntil, block, out);
        t = end;
    }
    crashInto (t, t1, block, out);
    emit (song.main, origin, false, t, t1, startPpq, 1.0e18, block, out);

    playingSlot.store (playing, std::memory_order_relaxed);
    if (playing >= 0) slot = playing;
    queuedSlot.store (-1, std::memory_order_relaxed);
    position.store (-1.0, std::memory_order_relaxed);
    songPosition.store (playing >= 0 ? at : -1.0, std::memory_order_relaxed);
    if (at > song.main.lengthBeats) preview.store (false, std::memory_order_relaxed);
}

// Your own MIDI, untouched
void Player::passOn (const MidiIn& e, std::vector<MidiOut>& out)
{
    out.push_back ({ e.sample, e.note, e.on ? e.velocity : 0, e.channel });
    passed[(size_t) ((e.channel - 1) * 128 + e.note)] = e.on;
}

void Player::process (const Host& host, int numSamples, const std::vector<MidiIn>& in, std::vector<MidiOut>& out)
{
    out.clear();
    sampleRate = host.sampleRate > 0 ? host.sampleRate : 48000.0;
    bpm = host.bpm > 1 ? host.bpm : 120.0;
    if (numSamples <= 0) return;

    // pick up freshly rendered slots
    for (int i = 0; i <= kSong; ++i)
    {
        if (incoming[(size_t) i].load (std::memory_order_relaxed) == nullptr) continue;
        const int w = trashWrite.load (std::memory_order_relaxed), next = (w + 1) % kTrash;
        if (next == trashRead.load (std::memory_order_acquire)) break;          // bin is full: next block
        if (auto* fresh = incoming[(size_t) i].exchange (nullptr))
        {
            if (current[(size_t) i] != nullptr) { trash[(size_t) w] = current[(size_t) i]; trashWrite.store (next, std::memory_order_release); }
            current[(size_t) i] = fresh;
        }
    }

    const bool on = enabled.load (std::memory_order_relaxed);
    const int base = baseNote.load (std::memory_order_relaxed);
    const bool keys = mode.load (std::memory_order_relaxed) == (int) PlayMode::Keys;

    // auditions work whether or not the drummer is on
    kit = readKit();
    const int an = auditionNote.exchange (-1);
    if (an >= 0) noteOn (an % 128, std::max (1, std::min (127, an / 128)), kit.channel, 0, out);

    if (! on)
    {
        if (wasEnabled) allOff (out, 0);
        for (const auto& e : in)
        {
            if (e.on) lastNoteIn.store (e.note, std::memory_order_relaxed);
            passOn (e, out);                                                            // step aside: your own MIDI plays untouched
        }
        wasEnabled = false; wasPlaying = false; sounding = false; pending = -1; heldCount = 0; fillHeld = false; wasSong = false;
        preview.store (false, std::memory_order_relaxed);
        playingSlot.store (-1, std::memory_order_relaxed); queuedSlot.store (-1, std::memory_order_relaxed); position.store (-1.0, std::memory_order_relaxed); songPosition.store (-1.0, std::memory_order_relaxed);
    }
    else
    {
        wasEnabled = true;
        bool prev = preview.load (std::memory_order_relaxed);
        if (host.playing && prev) { preview.store (false); prev = false; }
        const bool running = host.playing || prev;
        const double beatsPerSample = bpm / (60.0 * sampleRate);

        double t0 = host.playing ? host.ppq : previewPpq;
        const bool song = (host.playing ? songOn : previewSong).load (std::memory_order_relaxed) && current[kSong] != nullptr && ! current[kSong]->main.notes.empty();
        if (! wasPlaying && running && prev) t0 = previewPpq = song ? previewFrom.load (std::memory_order_relaxed) : 0.0;
        if (const double to = previewSeek.exchange (-1.0); to >= 0 && song && ! host.playing && wasPlaying) t0 = previewPpq = to;
        const bool jumped = running && (! wasPlaying || std::abs (t0 - expected) > 0.02);
        const double t1 = t0 + numSamples * beatsPerSample;
        const Block block { t0, beatsPerSample, numSamples };
        if (releaseKeys || (! running && wasPlaying)) heldCount = 0;                    // hosts often stop without lifting the keys
        releaseKeys = false;
        barOrigin = host.playing && host.hasBarStart ? host.barStart : 0.0;

        if (running && song)
        {
            playSong (t0, t1, jumped, block, in, out);
            requestSlot.store (-1, std::memory_order_relaxed);
        }
        else
        {
        if (wasSong) { sounding = false; fillUntil = crashAt = -1.0e9; }
        songPosition.store (-1.0, std::memory_order_relaxed);
        if (running && jumped)
        {
            stopped = false;
            pending = -1; fillUntil = crashAt = -1.0e9;
            if (! wasPlaying && ! host.playing) sounding = true;
            const bool shouldSound = prev || ! keys || heldCount > 0;
            // line the phrase up with the song, so fills land where a song expects them
            if (shouldSound) start (slot, t0, barOf (t0) - std::fmod (std::max (0.0, barOf (t0) - (host.hasBarStart ? barOf (0) : 0.0)), kCycleBars * 4.0));
            else sounding = false;
        }
        if (! running && wasPlaying) { sounding = false; pending = -1; allOff (out, 0); }
        if (running && ! jumped && ! keys && ! sounding && ! stopped) start (slot, t0, barOf (t0));

        const int asked = requestSlot.exchange (-1);
        if (asked >= 0 && asked < kNumSlots)
        {
            stopped = false;
            if (running && (sounding || ! keys)) trigger (asked, t0);
            else slot = asked;
        }
        if (requestFill.exchange (false) && running && sounding)
        {
            const double bar = barOf (t0);
            fillUntil = bar + 4.0; crashAt = bar + 4.0;
        }

        double t = t0;
        size_t next = 0;
        while (true)
        {
            double stop = t1;
            int what = 0;                                                           // 0 block end, 1 midi, 2 slot change
            if (next < in.size())
            {
                const double at = t0 + in[next].sample * beatsPerSample;
                if (at < stop) { stop = std::max (t, at); what = 1; }
            }
            if (running && pending >= 0 && pendingAt < stop) { stop = std::max (t, pendingAt); what = 2; }
            if (running)
            {
                if (fillUntil > t && fillUntil < stop) { render (t, fillUntil, block, out); t = fillUntil; continue; }
                render (t, stop, block, out);
            }
            t = stop;
            if (what == 0) break;
            if (what == 2) { start (pending, pendingAt, pendingAt); continue; }

            const auto& e = in[next++];
            const int k = e.note - base;
            if (e.on) lastNoteIn.store (e.note, std::memory_order_relaxed);
            if (wasPassed (e) || k < 0 || k > kStopOffset || learning.load (std::memory_order_relaxed)) { passOn (e, out); continue; }
            if (k < kNumSlots)
            {
                if (e.on)
                {
                    stopped = false;
                    if (heldCount < 32) heldStack[heldCount++] = k;
                    if (running) trigger (k, t); else slot = k;
                }
                else
                {
                    int w = 0;
                    for (int i = 0; i < heldCount; ++i) if (heldStack[i] != k) heldStack[w++] = heldStack[i];
                    heldCount = w;
                    if (keys && ! prev)
                    {
                        if (pending == k) pending = -1;
                        if (heldCount == 0) { if (pending < 0 || slot == k) { sounding = false; pending = -1; } }
                        else if (slot == k && pending < 0 && running) trigger (heldStack[heldCount - 1], t);
                    }
                }
            }
            else if (k == kFillOffset)
            {
                if (e.on) fillHeld = true;
                else if (fillHeld) { fillHeld = false; if (running) crashAt = barOf (t) + (t - barOf (t) < 0.3 ? 0.0 : 4.0); if (crashAt < t) crashAt = t; }
            }
            else if (e.on && k == kStopOffset) { sounding = false; pending = -1; stopped = true; }
        }

        playingSlot.store (running && sounding ? slot : -1, std::memory_order_relaxed);
        queuedSlot.store (pending, std::memory_order_relaxed);
        position.store (running && sounding ? std::max (0.0, t1 - origin) : -1.0, std::memory_order_relaxed);
        }

        wasSong = running && song;
        wasPlaying = running;
        expected = t1;
        if (! host.playing) previewPpq = t1;
    }

    // finish ringing notes
    for (auto& a : active)
        if (a.note >= 0)
        {
            if (a.left < numSamples) { out.push_back ({ std::max (0, a.left), a.note, 0, a.channel }); a.note = -1; }
            else a.left -= numSamples;
        }
    // already nearly in order; std::stable_sort would ask for memory here
    for (size_t i = 1; i < out.size(); ++i)
    {
        const MidiOut x = out[i]; size_t j = i;
        for (; j > 0 && out[j - 1].sample > x.sample; --j) out[j] = out[j - 1];
        out[j] = x;
    }
    clock += numSamples;
}

// ---------------------------------------------------------------- MIDI file
std::vector<uint8_t> midiFile (const Performance& p, int bars, double bpm, const KitView& kit, const std::string& name)
{
    constexpr int ppq = 960;
    struct Ev { int tick; bool on; int note, vel; };
    std::vector<Ev> notes;
    const double end = bars * 4.0;
    for (const auto& n : p.notes)
    {
        if (n.beat >= end - 1.0e-6) break;
        const double when = std::max (0.0, n.beat + n.ms * bpm / 60000.0);
        route (kit, n.voice, n.alt, n.vel, [&] (int note, int vel, int output)
        {
            if (note >= 0 && note <= 127)
                notes.push_back ({ std::min ((int) std::lround (when * ppq), (int) (end * ppq) - 1), true, note, finalVelocity (kit, output, vel) });
        });
    }
    std::stable_sort (notes.begin(), notes.end(), [] (const Ev& a, const Ev& b) { return a.tick < b.tick; });

    std::vector<Ev> ev;
    for (size_t i = 0; i < notes.size(); ++i)
    {
        bool duplicate = false;
        int off = std::min (notes[i].tick + ppq / 8, (int) (end * ppq));
        for (size_t j = i + 1; j < notes.size() && notes[j].tick < off; ++j)
            if (notes[j].note == notes[i].note)
            {
                if (notes[j].tick - notes[i].tick < 8) { duplicate = true; notes[j].vel = std::max (notes[j].vel, notes[i].vel); }
                off = notes[j].tick; break;
            }
        if (duplicate) continue;
        ev.push_back (notes[i]);
        ev.push_back ({ off, false, notes[i].note, 0 });
    }
    std::stable_sort (ev.begin(), ev.end(), [] (const Ev& a, const Ev& b) { return a.tick != b.tick ? a.tick < b.tick : (! a.on && b.on); });

    std::vector<uint8_t> t;
    auto var = [&t] (uint32_t v)
    {
        uint8_t buf[5]; int n = 0;
        do { buf[n++] = (uint8_t) (v & 127); v >>= 7; } while (v > 0);
        while (n > 0) { --n; t.push_back ((uint8_t) (buf[n] | (n > 0 ? 128 : 0))); }
    };
    auto put = [&t] (std::initializer_list<int> b) { for (int x : b) t.push_back ((uint8_t) x); };
    put ({ 0, 0xFF, 0x03 }); var ((uint32_t) name.size()); t.insert (t.end(), name.begin(), name.end());
    put ({ 0, 0xFF, 0x58, 4, 4, 2, 24, 8 });
    int last = 0;
    for (const auto& e : ev)
    {
        var ((uint32_t) (e.tick - last)); last = e.tick;
        put ({ (e.on ? 0x90 : 0x80) | (kit.channel - 1), e.note, e.on ? e.vel : 0 });
    }
    var ((uint32_t) (std::max (last, (int) (end * ppq)) - last));      // the clip is exactly N bars long
    put ({ 0xFF, 0x2F, 0 });

    std::vector<uint8_t> f = { 'M', 'T', 'h', 'd', 0, 0, 0, 6, 0, 0, 0, 1, ppq >> 8, ppq & 255, 'M', 'T', 'r', 'k' };
    const uint32_t n = (uint32_t) t.size();
    for (int s = 24; s >= 0; s -= 8) f.push_back ((uint8_t) (n >> s));
    f.insert (f.end(), t.begin(), t.end());
    return f;
}
} // namespace drm
