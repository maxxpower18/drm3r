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
    defaults();
}

Drm3rProcessor::~Drm3rProcessor()
{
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
}

void Drm3rProcessor::renderSlot (int i)
{
    auto a = std::make_unique<SlotAudio>();
    a->main = perform (slots[(size_t) i]);
    a->fill = performFills (slots[(size_t) i]);
    shown[(size_t) i] = a->main;
    player.setSlot (i, std::move (a));
}

void Drm3rProcessor::changed() { updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true)); }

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

void Drm3rProcessor::setMap (int v, int note) { player.map[(size_t) v] = juce::jlimit (0, 127, note); changed(); }
void Drm3rProcessor::usePreset (int p)
{
    const auto& m = mapPresets()[(size_t) p].map;
    for (int v = 0; v < NumVoices; ++v) player.map[(size_t) v] = m[(size_t) v];
    changed();
}

void Drm3rProcessor::parameterValueChanged (int index, float value)
{
    if (index == onParam->getParameterIndex()) player.enabled = value > 0.5f;
    else if (index == fillParam->getParameterIndex()) { if (value > 0.5f) player.requestFill = true; }
    else if (index == slotParam->getParameterIndex())
    {
        const int s = juce::jlimit (0, kNumSlots - 1, juce::roundToInt (slotParam->convertFrom0to1 (value)) - 1);
        if (s != selected) { player.requestSlot = s; slotFromHost = s; triggerAsyncUpdate(); }
    }
}

void Drm3rProcessor::handleAsyncUpdate()
{
    const int s = slotFromHost.exchange (-1);
    if (s >= 0) { selected = s; ++stateVersion; }
    if (restored.exchange (false))
    {
        for (int i = 0; i < kNumSlots; ++i) renderSlot (i);
        setPower (player.enabled);
        select (selected, true);
        ++stateVersion;
    }
}

juce::File Drm3rProcessor::writeMidi (int i, int bars)
{
    const auto& s = slots[(size_t) i];
    NoteMap map;
    for (int v = 0; v < NumVoices; ++v) map[(size_t) v] = player.map[(size_t) v];
    const auto label = juce::String::fromUTF8 (s.name.c_str());
    const auto bytes = midiFile (shown[(size_t) i], bars, hostBpm, map, player.outChannel, player.velMin, player.velMax, s.name);
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("DRM3R");
    dir.createDirectory();
    auto file = dir.getChildFile (juce::File::createLegalFileName ("DRM3R " + label + " " + juce::String (bars) + (bars == 1 ? " bar" : " bars")) + ".mid");
    file.replaceWithData (bytes.data(), bytes.size());
    return file;
}

void Drm3rProcessor::prepareToPlay (double sr, int) { if (standalone) kit.prepare (sr); }

void Drm3rProcessor::processBlock (juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals nd;
    audio.clear();
    const int n = audio.getNumSamples();

    in.clear();
    juce::MidiBuffer others;                // controllers and the like (empty buffers don't allocate)
    for (const auto m : midi)
    {
        const auto* d = m.data;
        const int type = d[0] & 0xF0, ch = (d[0] & 0x0F) + 1;
        if (m.numBytes == 3 && (type == 0x90 || type == 0x80))
        {
            if (in.size() < in.capacity())
                in.push_back ({ juce::jlimit (0, juce::jmax (0, n - 1), m.samplePosition), d[1], d[2], type == 0x90 && d[2] > 0, ch });
        }
        else others.addEvent (d, m.numBytes, m.samplePosition);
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
            for (int v = 0; v < NumVoices; ++v)
                if (player.map[(size_t) v] == e.note) { kit.hit (v, e.velocity, e.sample); break; }
    }
    if (standalone && audio.getNumChannels() > 0) kit.render (audio);
}

// ---------------------------------------------------------------- saving
namespace
{
const juce::Identifier tRoot ("DRM3R"), tSlot ("SLOT"), tMap ("MAP");

juce::String stepsToText (const std::array<uint8_t, kSeqSteps>& s) { juce::String t; for (auto v : s) t << (int) v; return t; }
void textToSteps (const juce::String& t, std::array<uint8_t, kSeqSteps>& s) { for (int i = 0; i < kSeqSteps; ++i) s[(size_t) i] = (uint8_t) juce::jlimit (0, 3, i < t.length() ? (int) (t[i] - '0') : 0); }

juce::ValueTree save (const Slot& s)
{
    juce::ValueTree t (tSlot);
    auto put = [&t] (const char* k, juce::var v) { t.setProperty (k, v, nullptr); };
    put ("name", juce::String::fromUTF8 (s.name.c_str())); put ("genre", s.genre); put ("drummer", s.drummer); put ("pattern", s.pattern); put ("shuffle", s.shuffle);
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
    s.genre = i ("genre", 0, 0, kNumGenres - 1); s.drummer = i ("drummer", 0, 0, 2); s.pattern = i ("pattern", 0, 0, 24); s.shuffle = i ("shuffle", 0, 0, 100000);
    s.complexity = f ("complexity", .5f); s.intensity = f ("intensity", .62f); s.swing = f ("swing", 0); s.feel = f ("feel", .5f); s.humanize = f ("humanize", .5f);
    s.dynamics = f ("dynamics", .5f); s.ghosts = f ("ghosts", .5f); s.hats = f ("hats", .5f); s.swing8 = t.getProperty ("swing8", false);
    s.fillEvery = i ("fillEvery", 4, 0, 16); s.fillStart = i ("fillStart", 0, 0, 4); s.fillComplexity = f ("fillComplexity", .5f); s.fillIntensity = f ("fillIntensity", .6f);
    s.crash = t.getProperty ("crash", true);
    s.hands = (Hands) i ("hands", 0, 0, (int) Hands::Count - 1); s.time = (TimeFeel) i ("time", 1, 0, (int) TimeFeel::Count - 1); s.mutes = (uint8_t) i ("mutes", 0, 0, 63);
    s.ownKick = t.getProperty ("ownKick", false); s.ownSnare = t.getProperty ("ownSnare", false); s.seqBars = i ("seqBars", 1, 1, 2);
    textToSteps (t.getProperty ("kickSteps", "").toString(), s.kickSteps); textToSteps (t.getProperty ("snareSteps", "").toString(), s.snareSteps);
    return s;
}
}

void Drm3rProcessor::getStateInformation (juce::MemoryBlock& block)
{
    juce::ValueTree root (tRoot);
    root.setProperty ("version", 1, nullptr);
    {
        const juce::ScopedLock l (stateLock);
        for (const auto& s : slots) root.appendChild (save (s), nullptr);
        root.setProperty ("selected", selected, nullptr);
    }
    root.setProperty ("on", player.enabled.load(), nullptr);
    root.setProperty ("mode", player.mode.load(), nullptr);
    root.setProperty ("onBar", player.switchOnBar.load(), nullptr);
    root.setProperty ("base", player.baseNote.load(), nullptr);
    root.setProperty ("channel", player.outChannel.load(), nullptr);
    root.setProperty ("velMin", player.velMin.load(), nullptr);
    root.setProperty ("velMax", player.velMax.load(), nullptr);
    root.setProperty ("c3", noteNamesC3, nullptr);
    juce::ValueTree m (tMap);
    for (int v = 0; v < NumVoices; ++v) m.setProperty ("v" + juce::String (v), player.map[(size_t) v].load(), nullptr);
    root.appendChild (m, nullptr);
    juce::MemoryOutputStream o (block, false);
    root.writeToStream (o);
}

void Drm3rProcessor::setStateInformation (const void* data, int size)
{
    const auto root = juce::ValueTree::readFromData (data, (size_t) size);
    if (! root.hasType (tRoot)) return;
    {
        const juce::ScopedLock l (stateLock);
        int i = 0;
        for (const auto& c : root)
            if (c.hasType (tSlot) && i < kNumSlots) slots[(size_t) i++] = load (c);
        selected = juce::jlimit (0, kNumSlots - 1, (int) root.getProperty ("selected", 0));
    }
    player.enabled = (bool) root.getProperty ("on", true);
    player.mode = juce::jlimit (0, 1, (int) root.getProperty ("mode", 0));
    player.switchOnBar = (bool) root.getProperty ("onBar", true);
    player.baseNote = juce::jlimit (0, 127 - Player::kStopOffset, (int) root.getProperty ("base", 48));
    player.outChannel = juce::jlimit (1, 16, (int) root.getProperty ("channel", 10));
    player.velMin = juce::jlimit (1, 126, (int) root.getProperty ("velMin", 1));
    player.velMax = juce::jlimit (player.velMin.load() + 1, 127, (int) root.getProperty ("velMax", 127));
    noteNamesC3 = root.getProperty ("c3", true);
    if (const auto m = root.getChildWithName (tMap); m.isValid())
        for (int v = 0; v < NumVoices; ++v)
            player.map[(size_t) v] = juce::jlimit (0, 127, (int) m.getProperty ("v" + juce::String (v), player.map[(size_t) v].load()));

    // rendering touches what the screen reads, so it happens on the message thread
    restored = true;
    if (juce::MessageManager::existsAndIsCurrentThread()) { cancelPendingUpdate(); handleAsyncUpdate(); }
    else triggerAsyncUpdate();
}

juce::AudioProcessorEditor* Drm3rProcessor::createEditor() { return new Drm3rEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new Drm3rProcessor(); }
