#include "Processor.h"
#include "Editor.h"
using namespace drm;

static bool isStandalone() { return juce::PluginHostType::getPluginLoadedAs() == juce::AudioProcessor::wrapperType_Standalone; }

Drm3rProcessor::Drm3rProcessor()
    : AudioProcessor (isStandalone() ? BusesProperties().withOutput ("Out", juce::AudioChannelSet::stereo(), true) : BusesProperties()),
      standalone (isStandalone())
{
    addParameter (onParam = new juce::AudioParameterBool ({ "on", 1 }, "Drummer On", true));
    addParameter (slotParam = new juce::AudioParameterInt ({ "slot", 1 }, "Slot", 1, kNumSlots, 2));
    addParameter (fillParam = new juce::AudioParameterBool ({ "fill", 1 }, "Fill Now", false));
    for (auto* p : getParameters()) p->addListener (this);
    in.reserve (1024);
    out.reserve (4096);
    for (auto& s : soundFor) s = -1;
    others.ensureSize (4096);
    readFavorites();
    defaults();
    startTimerHz (10);
}

Drm3rProcessor::~Drm3rProcessor()
{
    stopTimer();
    cancelPendingUpdate();
    for (auto* p : getParameters()) p->removeListener (this);
}

void Drm3rProcessor::defaults()
{
    struct Start { const char* name; int pattern; float complexity, intensity; int fillEvery; };
    static const Start song[kNumSlots] = {
        { "Intro", 13, .45f, .55f, 4 },      { "Verse 1", 0, .45f, .56f, 8 },   { "Verse 2", 2, .55f, .60f, 8 },  { "Pre-Chorus", 4, .50f, .64f, 4 },
        { "Chorus 1", 6, .50f, .72f, 4 },    { "Chorus 2", 7, .55f, .78f, 4 },  { "Post-Chorus", 8, .5f, .72f, 4 }, { "Bridge", 5, .5f, .62f, 8 },
        { "Breakdown", 9, .45f, .62f, 8 },   { "Solo", 12, .62f, .74f, 4 },     { "Build", 10, .55f, .70f, 4 },   { "Last Chorus", 16, .6f, .84f, 4 },
        { "Outro", 24, .45f, .60f, 8 },      { "Slot 14", 15, .5f, .62f, 4 },   { "Slot 15", 17, .5f, .62f, 4 },  { "Slot 16", 18, .5f, .62f, 4 },
        { "Slot 17", 19, .5f, .62f, 4 },     { "Slot 18", 20, .5f, .62f, 4 },   { "Slot 19", 21, .5f, .62f, 4 },  { "Slot 20", 22, .5f, .62f, 4 } };
    for (int i = 0; i < kNumSlots; ++i)
    {
        Slot s;
        s.name = song[i].name; s.pattern = song[i].pattern; s.complexity = song[i].complexity; s.intensity = song[i].intensity; s.fillEvery = song[i].fillEvery;
        slots[(size_t) i] = s;
        renderSlot (i);
    }
    selected = 1;
    player.requestSlot = 1;
    for (auto& h : past) h.clear();
    arrangement = suggestSong (slots);
    songBefore.reset();
    player.songStart = 0.0;
    songStale = true;
}

void Drm3rProcessor::renderSlot (int i)
{
    auto a = std::make_unique<SlotAudio>();
    a->main = perform (slots[(size_t) i], kCycleBars, renderedBpm);
    a->fill = performFills (slots[(size_t) i], renderedBpm);
    shown[(size_t) i] = a->main;
    player.setSlot (i, std::move (a));
    stale[(size_t) i] = false;
}

void Drm3rProcessor::renderSong()
{
    std::vector<SectionMark> marks;
    songNotes = performSong (arrangement, slots, renderedBpm, &marks);
    auto a = std::make_unique<SlotAudio>();
    a->main = songNotes;
    for (const auto& m : marks) a->marks.push_back ({ m.beat, m.slot });
    player.setSong (std::move (a));
    songStale = false;
}

// Telling the host about every pixel of a knob movement would swamp it, so changes are collected here.
// Drummers also play differently at different tempos: follow the song when it moves.
void Drm3rProcessor::timerCallback()
{
    if (const int s = slotFromHost.exchange (-1); s >= 0) { selected = s; ++stateVersion; }

    const double bpm = hostBpm;
    if (std::abs (bpm - renderedBpm) > renderedBpm * 0.02)
    {
        renderedBpm = bpm;
        stale.fill (true);
        songStale = true;
        ++stateVersion;
    }
    // what you can hear or see first, the other slots a few at a time
    if (stale[(size_t) selected]) renderSlot (selected);
    if (const int p = player.playingSlot; p >= 0 && stale[(size_t) p]) renderSlot (p);
    if (const int q = player.queuedSlot; q >= 0 && stale[(size_t) q]) renderSlot (q);
    int budget = 4;
    for (int i = 0; i < kNumSlots && budget > 0; ++i) if (stale[(size_t) i]) { renderSlot (i); --budget; }
    if (songStale) renderSong();
    player.collectGarbage();
    if (standalone)
        for (int n = 0; n < 128; ++n)
        {
            int v = -1;
            for (int e = 0; e < kExtras; ++e) if (const auto& x = drums.extras[(size_t) e]; x.on && x.note == n && x.role > 0) v = roles()[(size_t) x.role].voice;
            for (int b = 0; b < kBasics; ++b) if (drums.notes[(size_t) b] == n) v = basicVoice (b);
            soundFor[(size_t) n] = v >= PulseBeat ? (int) Shaker : v;
        }
    if (dirty) { dirty = false; updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true)); }
}

void Drm3rProcessor::select (int i, bool cue)
{
    selected = juce::jlimit (0, kNumSlots - 1, i);
    if (cue) player.requestSlot = selected;
    if (slotParam->get() != selected + 1) slotParam->setValueNotifyingHost (slotParam->convertTo0to1 ((float) (selected + 1)));
}

void Drm3rProcessor::setPower (bool on)
{
    player.enabled = on;
    if (onParam->get() != on) onParam->setValueNotifyingHost (on ? 1.0f : 0.0f);
}


void Drm3rProcessor::parameterValueChanged (int index, float value)
{
    if (index == onParam->getParameterIndex()) player.enabled = value > 0.5f;
    else if (index == fillParam->getParameterIndex()) { if (value > 0.5f) player.requestFill = true; }
    else if (index == slotParam->getParameterIndex())
    {
        const int s = juce::jlimit (0, kNumSlots - 1, juce::roundToInt (slotParam->convertFrom0to1 (value)) - 1);
        if (s != selected) { player.requestSlot = s; slotFromHost = s; }        // may be the audio thread: the timer picks it up
    }
}

void Drm3rProcessor::handleAsyncUpdate()
{
    juce::ValueTree late;
    { const juce::ScopedLock l (stateLock); std::swap (late, incoming); }
    if (late.isValid())
    {
        setupName = late.getProperty ("setup").toString();
        kitPresetName = late.getProperty ("kitName").toString();
        restore (late, true);
        return;
    }
    if (restored.exchange (false))
    {
        for (int i = 0; i < kNumSlots; ++i) renderSlot (i);
        setPower (player.enabled);
        select (selected, true);
        ++stateVersion;
    }
}

namespace
{
juce::File midiInto (const juce::String& label, const std::vector<uint8_t>& bytes)
{
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("DRM3R");
    dir.createDirectory();
    auto file = dir.getChildFile (juce::File::createLegalFileName (label) + ".mid");
    file.replaceWithData (bytes.data(), bytes.size());
    return file;
}
juce::String barsText (int n) { return juce::String (n) + (n == 1 ? " bar" : " bars"); }

// which groove this is, whatever the knobs say
juce::String grooveKey (const Slot& s) { juce::String k; k << s.genre << "/" << s.drummer << "/" << s.pattern; for (int t : s.take) k << "/" << t; return k; }
}

juce::File Drm3rProcessor::writeSong()
{
    renderSong();
    return midiInto ("DRM3R Song " + barsText (arrangement.bars()), midiFile (songNotes, arrangement.bars(), hostBpm, viewOf (drums), "DRM3R Song"));
}

// ---------------------------------------------------------------- shuffling and favorites
bool Drm3rProcessor::shuffle()
{
    Slot next = current();
    if (! reshuffle (next)) return false;
    auto& h = past[(size_t) selected];
    h.push_back ({ false, current() });
    if (h.size() > 64) h.erase (h.begin());
    edit ([&next] (Slot& s) { s.take = next.take; });
    return true;
}

void Drm3rProcessor::goBack()
{
    auto& h = past[(size_t) selected];
    if (! h.empty())
    {
        const auto p = h.back(); h.pop_back();
        edit ([&p] (Slot& s) { if (p.whole) { const auto n = s.name; s = p.slot; s.name = n; } else s.take = p.slot.take; });
    }
    else    // a project reopened after shuffling: step towards the groove as written
        edit ([] (Slot& s) { const int top = *std::max_element (s.take.begin(), s.take.end()); for (auto& t : s.take) if (t == top) t = top > 1000 || top <= 1 ? 0 : top - 1; });
}

void Drm3rProcessor::readFavorites()
{
    starredKeys.clear(); starredNames.clear();
    for (const auto& n : favorites.names())
        if (const auto t = favorites.load (n); t.isValid()) { starredNames.add (n); starredKeys.add (t.getProperty ("groove").toString()); }
}
bool Drm3rProcessor::isStarred() const { return starredKeys.contains (grooveKey (current())); }


juce::File Drm3rProcessor::writeMidi (int i, int bars)
{
    const auto& s = slots[(size_t) i];
    return midiInto ("DRM3R " + juce::String::fromUTF8 (s.name.c_str()) + " " + barsText (bars), midiFile (performance (i), bars, hostBpm, viewOf (drums), s.name));
}

void Drm3rProcessor::prepareToPlay (double sr, int) { if (standalone) sounds.prepare (sr); }

void Drm3rProcessor::processBlock (juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals nd;
    audio.clear();
    const int n = audio.getNumSamples();

    in.clear();
    others.clear();                         // controllers and the like
    for (const auto m : midi)
    {
        const auto* d = m.data;
        const int type = d[0] & 0xF0, ch = (d[0] & 0x0F) + 1;
        if (m.numBytes == 3 && (type == 0x90 || type == 0x80))
        {
            if (in.size() < in.capacity())
                in.push_back ({ juce::jlimit (0, juce::jmax (0, n - 1), m.samplePosition), d[1], d[2], type == 0x90 && d[2] > 0, ch });
        }
        else
        {
            if (type == 0xB0 && m.numBytes == 3 && (d[1] == 120 || d[1] == 123)) player.allNotesOff();      // the host wants silence
            others.addEvent (d, m.numBytes, m.samplePosition);
        }
    }

    Host h;
    h.sampleRate = getSampleRate();
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto b = pos->getBpm(); b && *b > 1.0) h.bpm = *b;
            if (auto q = pos->getPpqPosition())
            {
                h.ppq = *q;
                // some hosts move the playhead without ever saying "playing"
                const double moved = h.ppq - lastPpq, block = n * h.bpm / (60.0 * juce::jmax (1.0, h.sampleRate));
                h.playing = pos->getIsPlaying() || (moved > 0 && moved < block * 4.0);
                lastPpq = h.ppq;
            }
            if (auto bar = pos->getPpqPositionOfLastBarStart()) { h.barStart = *bar; h.hasBarStart = std::abs (h.ppq - *bar) < 8.0; }
        }
    hostBpm = h.bpm;
    hostPlaying = h.playing;
    if (standalone) h.playing = false;      // no transport in the app: the play button runs it

    player.process (h, n, in, out);

    midi.clear();
    for (const auto m : others) midi.addEvent (m.data, m.numBytes, m.samplePosition);
    for (const auto& e : out)
    {
        const juce::uint8 b[3] = { (juce::uint8) ((e.velocity > 0 ? 0x90 : 0x80) | (e.channel - 1)), (juce::uint8) e.note, (juce::uint8) e.velocity };
        midi.addEvent (b, 3, juce::jlimit (0, juce::jmax (0, n - 1), e.sample));
        if (standalone && e.velocity > 0)
            if (const int v = soundFor[(size_t) e.note]; v >= 0) sounds.hit (v, e.velocity, e.sample);
    }
    if (standalone && audio.getNumChannels() > 0) sounds.render (audio);
}

// ---------------------------------------------------------------- saving
namespace
{
const juce::Identifier tRoot ("DRM3R"), tSlot ("SLOT"), tMap ("MAP"), tKit ("KIT"), tExtra ("EXTRA"), tSong ("SONG"), tPart ("PART");

juce::String stepsToText (const std::array<uint8_t, kSeqSteps>& s) { juce::String t; for (auto v : s) t << (int) v; return t; }
void textToSteps (const juce::String& t, std::array<uint8_t, kSeqSteps>& s) { for (int i = 0; i < kSeqSteps; ++i) s[(size_t) i] = (uint8_t) juce::jlimit (0, 3, i < t.length() ? (int) (t[i] - '0') : 0); }

juce::ValueTree save (const Slot& s)
{
    juce::ValueTree t (tSlot);
    auto put = [&t] (const char* k, juce::var v) { t.setProperty (k, v, nullptr); };
    put ("name", juce::String::fromUTF8 (s.name.c_str())); put ("genre", s.genre); put ("drummer", s.drummer); put ("pattern", s.pattern); put ("shuffle", s.take[0]); { juce::String t4; for (int x : s.take) t4 << x << " "; put ("takes", t4.trim()); } put ("locks", (int) s.locks);
    put ("complexity", s.complexity); put ("intensity", s.intensity); put ("swing", s.swing); put ("feel", s.feel); put ("humanize", s.humanize);
    put ("dynamics", s.dynamics); put ("ghosts", s.ghosts); put ("hats", s.hats); put ("swing8", s.swing8);
    put ("fillEvery", s.fillEvery); put ("fillStart", s.fillStart); put ("fillComplexity", s.fillComplexity); put ("fillIntensity", s.fillIntensity); put ("crash", s.crash);
    put ("hands", (int) s.hands); put ("time", (int) s.time); put ("mutes", (int) s.mutes);
    put ("ownKick", s.ownKick); put ("ownSnare", s.ownSnare); put ("seqBars", s.seqBars); put ("kickSteps", stepsToText (s.kickSteps)); put ("snareSteps", stepsToText (s.snareSteps));
    return t;
}

Slot load (const juce::ValueTree& t)
{
    Slot s;
    auto f = [&t] (const char* k, float d) { return juce::jlimit (0.0f, 1.0f, (float) t.getProperty (k, d)); };
    auto i = [&t] (const char* k, int d, int lo, int hi) { return juce::jlimit (lo, hi, (int) t.getProperty (k, d)); };
    s.name = t.getProperty ("name", "Slot").toString().toStdString();
    s.genre = i ("genre", 0, 0, kNumGenres - 1); s.drummer = i ("drummer", 0, 0, 2); s.pattern = i ("pattern", 0, 0, 24); s.take.fill (i ("shuffle", 0, 0, 100000));
    if (const auto takes = juce::StringArray::fromTokens (t.getProperty ("takes", "").toString(), " ", ""); takes.size() == Slot::NumParts)
        for (int k = 0; k < Slot::NumParts; ++k) s.take[(size_t) k] = juce::jlimit (0, 100000, takes[k].getIntValue());
    s.locks = (uint8_t) i ("locks", 0, 0, 15);
    s.complexity = f ("complexity", .5f); s.intensity = f ("intensity", .62f); s.swing = f ("swing", 0); s.feel = f ("feel", .5f); s.humanize = f ("humanize", .5f);
    s.dynamics = f ("dynamics", .5f); s.ghosts = f ("ghosts", .5f); s.hats = f ("hats", .5f); s.swing8 = t.getProperty ("swing8", false);
    s.fillEvery = i ("fillEvery", 4, 0, 16); s.fillStart = i ("fillStart", 0, 0, 4); s.fillComplexity = f ("fillComplexity", .5f); s.fillIntensity = f ("fillIntensity", .6f);
    s.crash = t.getProperty ("crash", true);
    s.hands = (Hands) i ("hands", 0, 0, (int) Hands::Count - 1); s.time = (TimeFeel) i ("time", 1, 0, (int) TimeFeel::Count - 1); s.mutes = (uint8_t) i ("mutes", 0, 0, 63);
    s.ownKick = t.getProperty ("ownKick", false); s.ownSnare = t.getProperty ("ownSnare", false); s.seqBars = i ("seqBars", 1, 1, 2);
    textToSteps (t.getProperty ("kickSteps", "").toString(), s.kickSteps); textToSteps (t.getProperty ("snareSteps", "").toString(), s.snareSteps);
    return s;
}

juce::ValueTree saveDrums (const Kit& k)
{
    juce::ValueTree t (tKit);
    for (int i = 0; i < kBasics; ++i) { t.setProperty ("n" + juce::String (i), k.notes[(size_t) i], nullptr); t.setProperty ("t" + juce::String (i), k.trims[(size_t) i], nullptr); }
    t.setProperty ("channel", k.channel, nullptr); t.setProperty ("velMin", k.velMin, nullptr); t.setProperty ("velMax", k.velMax, nullptr);
    for (const auto& x : k.extras)
    {
        juce::ValueTree e (tExtra);
        e.setProperty ("name", juce::String::fromUTF8 (x.name.c_str()), nullptr); e.setProperty ("on", x.on, nullptr); e.setProperty ("note", x.note, nullptr); e.setProperty ("role", x.role, nullptr); e.setProperty ("trim", x.trim, nullptr);
        t.appendChild (e, nullptr);
    }
    return t;
}
Kit loadDrums (const juce::ValueTree& t)
{
    Kit k;
    for (int i = 0; i < kBasics; ++i) { k.notes[(size_t) i] = juce::jlimit (0, 127, (int) t.getProperty ("n" + juce::String (i), k.notes[(size_t) i])); k.trims[(size_t) i] = juce::jlimit (-kTrimMax, kTrimMax, (int) t.getProperty ("t" + juce::String (i), 0)); }
    k.channel = juce::jlimit (1, 16, (int) t.getProperty ("channel", 10));
    k.velMin = juce::jlimit (1, 126, (int) t.getProperty ("velMin", 1)); k.velMax = juce::jlimit (k.velMin + 1, 127, (int) t.getProperty ("velMax", 127));
    int i = 0;
    for (const auto& e : t)
        if (e.hasType (tExtra) && i < kExtras)
            k.extras[(size_t) i++] = { e.getProperty ("name").toString().toStdString(), (bool) e.getProperty ("on", false), juce::jlimit (-1, 127, (int) e.getProperty ("note", -1)),
                                       juce::jlimit (0, (int) roles().size() - 1, (int) e.getProperty ("role", 0)), juce::jlimit (-kTrimMax, kTrimMax, (int) e.getProperty ("trim", 0)) };
    return k;
}

juce::ValueTree saveArrangement (const Song& s)
{
    juce::ValueTree t (tSong);
    t.setProperty ("ending", (int) s.ending, nullptr); t.setProperty ("startBar", s.startBar, nullptr);
    for (const auto& x : s.sections)
    {
        juce::ValueTree e (tPart);
        e.setProperty ("slot", x.slot, nullptr); e.setProperty ("bars", x.bars, nullptr); e.setProperty ("lead", (int) x.lead, nullptr);
        t.appendChild (e, nullptr);
    }
    return t;
}
Song loadArrangement (const juce::ValueTree& t)
{
    Song s;
    s.ending = (Ending) juce::jlimit (0, (int) Ending::Count - 1, (int) t.getProperty ("ending", (int) Ending::Big));
    s.startBar = juce::jlimit (1, 999, (int) t.getProperty ("startBar", 1));
    for (const auto& e : t)
        if (e.hasType (tPart) && (int) s.sections.size() < Song::kMaxSections)
            s.sections.push_back ({ juce::jlimit (0, kNumSlots - 1, (int) e.getProperty ("slot", 0)), juce::jlimit (1, Song::kMaxBars, (int) e.getProperty ("bars", 8)), (Lead) juce::jlimit (0, (int) Lead::Count - 1, (int) e.getProperty ("lead", 0)) });
    return s;
}
}

juce::String Drm3rProcessor::toggleStar()
{
    const auto key = grooveKey (current());
    if (const int i = starredKeys.indexOf (key); i >= 0)
    {
        const auto name = starredNames[i];
        if (! favorites.remove (name)) return "Couldn't change favorites here.";
        readFavorites(); return name + " removed from favorites.";
    }
    const auto& s = current();
    auto base = juce::String (patternDef (s).name) + " - " + genre (s.genre).drummers[(size_t) s.drummer].name, name = base;
    for (int i = 2; starredNames.contains (name, true); ++i) name = base + " " + juce::String (i);
    auto t = save (s); t.setProperty ("groove", key, nullptr);
    if (! favorites.save (name, t)) return "Couldn't save favorites here.";
    readFavorites(); return "Starred. Find it under Favorites.";
}

bool Drm3rProcessor::loadFavorite (const juce::String& name)
{
    const auto t = favorites.load (name);
    if (! t.hasType (tSlot)) return false;
    past[(size_t) selected].push_back ({ true, current() });
    edit ([&t] (Slot& s) { const auto n = s.name; s = load (t); s.name = n; });
    return true;
}

juce::ValueTree Drm3rProcessor::everything()
{
    juce::ValueTree root (tRoot);
    root.setProperty ("version", 3, nullptr);
    {
        const juce::ScopedLock l (stateLock);
        for (const auto& s : slots) root.appendChild (save (s), nullptr);
        root.setProperty ("selected", selected, nullptr);
        root.appendChild (saveDrums (drums), nullptr);
        root.appendChild (saveArrangement (arrangement), nullptr);
    }
    root.setProperty ("on", player.enabled.load(), nullptr);
    root.setProperty ("songOn", player.songOn.load(), nullptr);
    root.setProperty ("mode", player.mode.load(), nullptr);
    root.setProperty ("onBar", player.switchOnBar.load(), nullptr);
    root.setProperty ("base", player.baseNote.load(), nullptr);
    root.setProperty ("c3", noteNamesC3, nullptr);
    root.setProperty ("bars", dragBars, nullptr);
    root.setProperty ("setup", setupName, nullptr);
    root.setProperty ("kitName", kitPresetName, nullptr);
    return root;
}

void Drm3rProcessor::getStateInformation (juce::MemoryBlock& block)
{
    juce::MemoryOutputStream o (block, false);
    {
        const juce::ScopedLock l (stateLock);
        if (incoming.isValid()) { incoming.writeToStream (o); return; }
    }
    everything().writeToStream (o);
}

void Drm3rProcessor::restore (const juce::ValueTree& root, bool withKit)
{
    {
        const juce::ScopedLock l (stateLock);
        int i = 0;
        for (const auto& c : root)
            if (c.hasType (tSlot) && i < kNumSlots) slots[(size_t) i++] = load (c);
        selected = juce::jlimit (0, kNumSlots - 1, (int) root.getProperty ("selected", 0));
        arrangement = loadArrangement (root.getChildWithName (tSong));     // projects from before songs simply have none
        if (withKit)
        {
            if (const auto k = root.getChildWithName (tKit); k.isValid()) drums = loadDrums (k);
            else if (const auto m = root.getChildWithName (tMap); m.isValid())      // projects saved with version 1.0
            {
                drums = Kit();
                for (int b = 0; b < kBasics; ++b)
                {
                    static const int old[kBasics] = { 0, 1, 4, 6, 8, 10, 14, 15, 17 };
                    drums.notes[(size_t) b] = juce::jlimit (0, 127, (int) m.getProperty ("v" + juce::String (old[b]), drums.notes[(size_t) b]));
                }
                drums.channel = juce::jlimit (1, 16, (int) root.getProperty ("channel", 10));
                drums.velMin = juce::jlimit (1, 126, (int) root.getProperty ("velMin", 1));
                drums.velMax = juce::jlimit (drums.velMin + 1, 127, (int) root.getProperty ("velMax", 127));
            }
            player.setKit (viewOf (drums));
        }
    }
    player.enabled = (bool) root.getProperty ("on", true);
    songBefore.reset();
    for (auto& h : past) h.clear();
    player.songStart = (arrangement.startBar - 1) * 4.0;
    songStale = true;
    player.songOn = (bool) root.getProperty ("songOn", false);
    player.mode = juce::jlimit (0, 1, (int) root.getProperty ("mode", 0));
    player.switchOnBar = (bool) root.getProperty ("onBar", true);
    player.baseNote = juce::jlimit (0, 127 - Player::kStopOffset, (int) root.getProperty ("base", 48));
    noteNamesC3 = root.getProperty ("c3", true);
    dragBars = juce::jlimit (1, 16, (int) root.getProperty ("bars", 8));

    // rendering touches what the screen reads, so it happens on the message thread
    restored = true;
    cancelPendingUpdate();
    handleAsyncUpdate();
}

void Drm3rProcessor::setStateInformation (const void* data, int size)
{
    const auto root = juce::ValueTree::readFromData (data, (size_t) size);
    if (! root.hasType (tRoot)) return;
    if (! juce::MessageManager::existsAndIsCurrentThread())
    {
        { const juce::ScopedLock l (stateLock); incoming = root; }
        triggerAsyncUpdate();
        return;
    }
    setupName = root.getProperty ("setup").toString();
    kitPresetName = root.getProperty ("kitName").toString();
    restore (root, true);
}

// ---------------------------------------------------------------- presets
bool Drm3rProcessor::saveKit (const juce::String& name)
{
    if (! kitPresets.save (name, saveDrums (drums))) return false;
    kitPresetName = name; changed(); return true;
}
bool Drm3rProcessor::loadKit (const juce::String& name)
{
    const auto t = kitPresets.load (name);
    if (! t.hasType (tKit)) return false;
    kitPresetName = name;
    editKit ([&t] (Kit& k) { k = loadDrums (t); });
    return true;
}
bool Drm3rProcessor::saveSetup (const juce::String& name)
{
    const auto before = setupName;
    setupName = name;
    if (! setups.save (name, everything())) { setupName = before; return false; }
    ++stateVersion; changed(); return true;
}
bool Drm3rProcessor::loadSetup (const juce::String& name, bool withKit)
{
    const auto t = setups.load (name);
    if (! t.hasType (tRoot)) return false;
    setupName = name;
    if (withKit) kitPresetName = t.getProperty ("kitName").toString();
    const bool on = player.enabled;
    restore (t, withKit);
    setPower (on);                  // loading sounds never turns the drummer on or off behind your back
    changed(); return true;
}
void Drm3rProcessor::startFresh()
{
    { const juce::ScopedLock l (stateLock); defaults(); }
    setupName.clear(); select (1, true); ++stateVersion; changed();
}

juce::AudioProcessorEditor* Drm3rProcessor::createEditor() { return new Drm3rEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new Drm3rProcessor(); }
