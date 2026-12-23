// Developer tool: renders the plugin screen to PNG files at several iPad window sizes.
#include "../Source/plugin/Processor.h"
#include "../Source/plugin/Editor.h"
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();

struct FakeHost : juce::AudioPlayHead
{
    double ppq = 0; bool playing = true;
    juce::Optional<PositionInfo> getPosition() const override { PositionInfo i; i.setBpm (124.0); i.setPpqPosition (ppq); i.setIsPlaying (playing); i.setPpqPositionOfLastBarStart (std::floor (ppq / 4) * 4); return i; }
};

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::File out (argc > 1 ? argv[1] : "/tmp/shots"); out.createDirectory();
    std::unique_ptr<juce::AudioProcessor> base (createPluginFilter());
    auto& p = static_cast<Drm3rProcessor&> (*base);
    FakeHost host; p.setPlayHead (&host); p.setRateAndBufferSizeDetails (48000, 512); p.prepareToPlay (48000, 512);
    std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());

    auto run = [&] (double beats) { juce::AudioBuffer<float> b (2, 512); for (double e = host.ppq + beats; host.ppq < e; host.ppq += 512.0 / 48000 * 124 / 60) { juce::MidiBuffer m; p.processBlock (b, m); } juce::MessageManager::getInstance()->runDispatchLoopUntil (120); };
    auto shot = [&] (const char* name, int w, int h, float scale = 1.5f)
    {
        ed->setSize (w, h); juce::MessageManager::getInstance()->runDispatchLoopUntil (120);
        auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, scale);
        auto f = out.getChildFile (juce::String (name) + ".png"); f.deleteFile(); juce::FileOutputStream s (f); juce::PNGImageFormat().writeImageToStream (img, s);
    };
    auto& page = *ed->getChildComponent (0);
    auto tap = [&] (const juce::String& title) { std::function<bool (juce::Component&)> go = [&] (juce::Component& c) { if (auto* b = dynamic_cast<ui::Button*> (&c); b && b->label.startsWith (title) && b->onTap) { b->onTap(); return true; } for (auto* k : c.getChildren()) if (k->isVisible() && go (*k)) return true; return false; }; go (page); };

    run (18.6); shot ("landscape", 1194, 834);
    p.edit ([] (drm::Slot& s) { s.genre = 7; s.drummer = 1; s.pattern = 15; s.ownKick = true; s.kickSteps = { 3,0,0,1,0,0,3,0,2,0,0,0,0,0,2,0 }; s.take.fill (0); s.locks = 1; s.complexity = .7f; });
    p.player.requestSlot = 6; p.setPower (true); tap ("Shuffle"); run (1.0);
    shot ("portrait", 834, 1194); shot ("strip", 1194, 420); shot ("small", 900, 600);
    p.editKit ([] (drm::Kit& k) { k.extras[0] = { "Clap", true, 39, drm::guessRole ("Clap") }; k.extras[1] = { "Trash Can", true, 60, 0 }; k.extras[2] = { "Shaker", false, 70, drm::guessRole ("Shaker") }; });
    p.saveKit ("OneShot Rock Kit"); p.saveKit ("OneShot 808"); p.saveSetup ("Grunge song in D"); p.saveSetup ("Black metal demo"); p.loadKit ("OneShot Rock Kit");
    tap ("Kit map"); run (0.1); shot ("map", 1194, 834); shot ("map_strip", 1194, 420); shot ("map_portrait", 834, 1194);
    if (auto* km = [&] () -> juce::Component* { for (auto* c : page.getChildren()) if (c->getTitle() == "Kit map" && c->getNumChildComponents() > 5) return c; return nullptr; }())
        { auto src = juce::Desktop::getInstance().getMainMouseSource(); juce::ignoreUnused (src, km); }
    p.editKit ([] (drm::Kit& k) { k.trims[1] = 4; k.trims[2] = -3; k.extras[0].trim = -2; }); shot ("map", 1194, 834);
    tap ("Song"); p.player.songOn = true; host.ppq = 4 * 25; run (1.0); shot ("song", 1194, 834); shot ("song_strip", 1194, 420); shot ("song_portrait", 834, 1194); tap ("Song"); p.player.songOn = false;
    p.toggleStar(); p.select (4, false); p.toggleStar(); ++p.stateVersion; run (0.1); tap ("Favorites"); shot ("favorites", 1194, 834); tap ("Back to");
    tap ("Presets"); tap ("Black"); run (0.1); shot ("presets", 1194, 834); shot ("presets_strip", 1194, 420); tap ("Done");
    tap ("C#2"); shot ("dialog", 1194, 834);
    for (auto* c : page.getChildren()) if (c->getBounds() == page.getLocalBounds()) c->setVisible (false);
    p.setPower (false); run (0.1); shot ("off", 1194, 834);
    ed.reset(); p.setPlayHead (nullptr);
    return 0;
}
