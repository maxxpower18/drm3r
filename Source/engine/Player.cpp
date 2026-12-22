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
    kitChannel = k.channel; kitMin = k.velMin; kitMax = k.velMax;
}

KitView Player::readKit() const
{
    KitView k;
    for (int i = 0; i < kBasics; ++i) k.notes[(size_t) i] = (int16_t) kitNotes[(size_t) i].load (std::memory_order_relaxed);
    for (int i = 0; i < kExtras; ++i) if (const int x = kitExtras[(size_t) i].load (std::memory_order_relaxed); x > 0) k.extras[(size_t) i] = { (int16_t) (x / 256), (int8_t) (x % 256) };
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
    const int heard = route (kit, voice, alt, vel, [&] (int note, int v, int)
    {
        if (note < 0 || note > 127) return;
        // two written parts can share one drum: strike it once
        if (! grace && now - noteStart[(size_t) note] < (int64_t) (0.004 * sampleRate)) return;
        noteOn (note, mapVelocity (v, kit.velMin, kit.velMax), kit.channel, sample, out);
        noteStart[(size_t) note] = now;
    });
    lastPlayed[(size_t) voice] = now;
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

void Player::render (double t0, double t1, double blockStart, double beatsPerSample, int numSamples, std::vector<MidiOut>& out)
{
    if (! sounding || t1 <= t0) return;
    const SlotAudio* audio = current[(size_t) slot];
    if (audio == nullptr) return;
    const double msToBeats = bpm / 60000.0;
    constexpr double eps = 1.0e-9, reach = 0.6;

    auto emitRange = [&] (const Performance& perf, double org, double from, double to, double notBefore, double notAfter)
    {
        if (perf.notes.empty() || perf.lengthBeats <= 0) return;
        const double len = perf.lengthBeats;
        for (double cycle = std::floor ((from - reach - org) / len); org + cycle * len < to + reach; cycle += 1.0)
        {
            if (cycle < 0) continue;
            const double base = org + cycle * len;
            auto it = std::lower_bound (perf.notes.begin(), perf.notes.end(), from - reach - base,
                                        [] (const Note& n, double b) { return n.beat < b; });
            for (; it != perf.notes.end() && base + it->beat < to + reach; ++it)
            {
                const double grid = base + it->beat;
                if (grid < notBefore - 0.02 || grid >= notAfter - eps) continue;
                const double when = std::max (grid + (double) it->ms * msToBeats, notBefore);
                if (when < from - eps || when >= to - eps) continue;
                const int sample = std::max (0, std::min (numSamples - 1, (int) ((when - blockStart) / beatsPerSample)));
                // the outgoing slot may already have leaned into this downbeat
                if (when - notBefore < 0.05 && clock + sample - lastPlayed[it->voice] < (int64_t) (0.02 * sampleRate) && it->ms > -20.0f) continue;
                play (it->voice, it->alt, it->vel, sample, out, it->ms < -15.0f);
            }
        }
    };

    const double limit = pending >= 0 ? pendingAt : 1.0e18;
    const bool filling = fillHeld || t0 < fillUntil - eps;
    emitRange (filling ? audio->fill : audio->main, origin, t0, t1, startPpq, limit);

    if (crashAt >= t0 - eps && crashAt < t1 - eps)
    {
        const int sample = std::max (0, std::min (numSamples - 1, (int) ((crashAt - blockStart) / beatsPerSample)));
        play (Crash1, kSilent, 112, sample, out);
        if (clock + sample - lastPlayed[Kick] > (int64_t) (0.03 * sampleRate)) play (Kick, kSilent, 108, sample, out);
        crashAt = -1.0e9;
    }
}

void Player::process (const Host& host, int numSamples, const std::vector<MidiIn>& in, std::vector<MidiOut>& out)
{
    out.clear();
    sampleRate = host.sampleRate > 0 ? host.sampleRate : 48000.0;
    bpm = host.bpm > 1 ? host.bpm : 120.0;
    if (numSamples <= 0) return;

    // pick up freshly rendered slots
    for (int i = 0; i < kNumSlots; ++i)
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
    if (an >= 0) noteOn (an, mapVelocity (104, kit.velMin, kit.velMax), kit.channel, 0, out);

    if (! on)
    {
        if (wasEnabled) allOff (out, 0);
        for (const auto& e : in)
        {
            if (e.on) lastNoteIn.store (e.note, std::memory_order_relaxed);
            out.push_back ({ e.sample, e.note, e.on ? e.velocity : 0, e.channel });     // step aside: your own MIDI plays untouched
        }
        wasEnabled = false; wasPlaying = false; sounding = false; pending = -1; heldCount = 0; fillHeld = false;
        preview.store (false, std::memory_order_relaxed);
        playingSlot.store (-1, std::memory_order_relaxed); queuedSlot.store (-1, std::memory_order_relaxed); position.store (-1.0, std::memory_order_relaxed);
    }
    else
    {
        wasEnabled = true;
        bool prev = preview.load (std::memory_order_relaxed);
        if (host.playing && prev) { preview.store (false); prev = false; }
        const bool running = host.playing || prev;
        const double beatsPerSample = bpm / (60.0 * sampleRate);

        double t0 = host.playing ? host.ppq : previewPpq;
        if (! wasPlaying && running && prev) t0 = previewPpq = 0;
        const bool jumped = running && (! wasPlaying || std::abs (t0 - expected) > 0.02);
        const double t1 = t0 + numSamples * beatsPerSample;
        barOrigin = host.playing && host.hasBarStart ? host.barStart : 0.0;

        if (running && jumped)
        {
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
                if (fillUntil > t && fillUntil < stop) { render (t, fillUntil, t0, beatsPerSample, numSamples, out); t = fillUntil; continue; }
                render (t, stop, t0, beatsPerSample, numSamples, out);
            }
            t = stop;
            if (what == 0) break;
            if (what == 2) { start (pending, pendingAt, pendingAt); continue; }

            const auto& e = in[next++];
            const int k = e.note - base;
            if (e.on) lastNoteIn.store (e.note, std::memory_order_relaxed);
            if (k < 0 || k > kStopOffset || learning.load (std::memory_order_relaxed))
            {
                out.push_back ({ e.sample, e.note, e.on ? e.velocity : 0, e.channel });
                continue;
            }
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

        wasPlaying = running;
        expected = t1;
        if (! host.playing) previewPpq = t1;
        playingSlot.store (running && sounding ? slot : -1, std::memory_order_relaxed);
        queuedSlot.store (pending, std::memory_order_relaxed);
        position.store (running && sounding ? std::max (0.0, t1 - origin) : -1.0, std::memory_order_relaxed);
    }

    // finish ringing notes
    for (auto& a : active)
        if (a.note >= 0)
        {
            if (a.left < numSamples) { out.push_back ({ std::max (0, a.left), a.note, 0, a.channel }); a.note = -1; }
            else a.left -= numSamples;
        }
    std::stable_sort (out.begin(), out.end(), [] (const MidiOut& a, const MidiOut& b) { return a.sample < b.sample; });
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
        route (kit, n.voice, n.alt, n.vel, [&] (int note, int vel, int)
        {
            if (note >= 0 && note <= 127)
                notes.push_back ({ std::min ((int) std::lround (when * ppq), (int) (end * ppq) - 1), true, note, mapVelocity (vel, kit.velMin, kit.velMax) });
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
