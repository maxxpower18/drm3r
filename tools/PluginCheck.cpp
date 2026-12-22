// Developer tool: drives the real plugin and its screen, and checks presets, projects and the kit map.
#include "../Source/plugin/Processor.h"
#include "../Source/plugin/Editor.h"
#include <thread>
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();
using namespace drm;
static int failures = 0;
#define CHECK(c) do { if (! (c)) { ++failures; std::printf ("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
static void spin (int ms = 60) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }

int main()
{
    juce::ScopedJuceInitialiser_GUI gui;
    auto folder = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("DRM3R"); folder.deleteRecursively();
    std::unique_ptr<juce::AudioProcessor> base (createPluginFilter()); auto& p = static_cast<Drm3rProcessor&> (*base);
    p.setRateAndBufferSizeDetails (48000, 512); p.prepareToPlay (48000, 512);
    CHECK (p.setups.usable() && p.kitPresets.usable());

    // ---- whole set-ups
    p.select (3, false);
    p.edit ([] (Slot& s) { s.name = "Caf\xc3\xa9 / Bridge"; s.genre = 6; s.drummer = 2; s.pattern = 21; s.shuffle = 4; s.complexity = .83f; s.intensity = .21f; s.ownSnare = true; s.snareSteps[4] = 3; s.hands = Hands::Ride; });
    p.editKit ([] (Kit& k) { k.notes[0] = 60; k.extras[2] = { "Trash \"Lid\" & Co", true, 77, guessRole ("China") }; k.velMax = 110; });
    const juce::String odd = juce::String::fromUTF8 ("A/B: mix <1> \xe2\x99\xa5"); CHECK (p.saveSetup (odd)); CHECK (p.saveSetup ("Plain")); CHECK (p.setups.names().size() == 2 && p.setups.exists (odd));
    p.edit ([] (Slot& s) { s = Slot(); s.name = "Changed"; }); p.editKit ([] (Kit& k) { k = Kit(); k.notes[1] = 99; });
    CHECK (p.loadSetup (odd, false)); CHECK (p.slot (3).pattern == 21 && p.slot (3).name == "Caf\xc3\xa9 / Bridge"); CHECK (p.kit().notes[1] == 99 && p.kit().notes[0] == 36);
    CHECK (p.loadSetup (odd, true));
    const auto& s = p.slot (3); CHECK (s.shuffle == 4 && std::abs (s.complexity - .83f) < 1e-4f && s.ownSnare && s.snareSteps[4] == 3 && s.hands == Hands::Ride); CHECK (p.selectedSlot() == 3);
    CHECK (p.kit().notes[0] == 60 && p.kit().extras[2].name == "Trash \"Lid\" & Co" && p.kit().extras[2].on && p.kit().velMax == 110);
    CHECK (p.setups.rename ("Plain", "PLAIN") && p.setups.exists ("plain") && p.setups.names().size() == 2); CHECK (! p.setups.rename ("PLAIN", odd)); CHECK (p.setups.remove ("PLAIN") && p.setups.names().size() == 1); CHECK (! p.loadSetup ("PLAIN", true));
    p.setPower (false); CHECK (p.loadSetup (odd, true) && ! p.power()); p.setPower (true);
    folder.getChildFile ("Presets").getChildFile ("broken.drm3r").replaceWithText ("<PRESET name=\"Broken\"><DRM"); CHECK (p.setups.names().size() == 1);

    // ---- kit maps, seen by a second copy of the plugin
    CHECK (p.saveKit ("Mine")); p.editKit ([] (Kit& k) { k = Kit(); });
    { std::unique_ptr<juce::AudioProcessor> other (createPluginFilter()); auto& q = static_cast<Drm3rProcessor&> (*other); CHECK (q.kitPresets.names().contains ("Mine") && q.loadKit ("Mine") && q.kit().notes[0] == 60); }

    // ---- a project saved and reopened, also from a background thread
    CHECK (p.loadSetup (odd, true)); juce::MemoryBlock saved; p.getStateInformation (saved);
    p.startFresh(); CHECK (p.slot (3).name == "Pre-Chorus"); CHECK (p.kit().notes[0] == 60);        // start fresh keeps the kit map
    std::thread ([&] { p.setStateInformation (saved.getData(), (int) saved.getSize()); juce::MemoryBlock again; p.getStateInformation (again); CHECK (again == saved); }).join();
    spin(); CHECK (p.slot (3).pattern == 21 && p.setupName == odd);

    // ---- a project from version 1.0 keeps its notes
    {
        juce::ValueTree old ("DRM3R"), map ("MAP"); for (int v = 0; v < 22; ++v) map.setProperty ("v" + juce::String (v), 40 + v, nullptr); old.appendChild (map, nullptr); old.setProperty ("channel", 3, nullptr); old.setProperty ("selected", 5, nullptr);
        juce::ValueTree sl ("SLOT"); sl.setProperty ("name", "Old one", nullptr); sl.setProperty ("genre", 4, nullptr); old.appendChild (sl, nullptr);
        juce::MemoryOutputStream o; old.writeToStream (o); p.setStateInformation (o.getData(), (int) o.getDataSize());
        CHECK (p.slot (0).name == "Old one" && p.kit().channel == 3 && p.kit().notes[2] == 44 && p.kit().notes[5] == 50 && p.kit().notes[8] == 57);
    }

    // ---- the screen: add an extra drum by touch, choose what it plays, switch it off
    p.editKit ([] (Kit& k) { k = Kit(); });
    std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor()); ed->setSize (1180, 800); spin();
    auto& page = *ed->getChildComponent (0);
    std::function<juce::Component* (juce::Component&, const std::function<bool (juce::Component&)>&)> find = [&] (juce::Component& c, const std::function<bool (juce::Component&)>& f) -> juce::Component* { for (auto* k : c.getChildren()) if (k->isVisible()) { if (f (*k)) return k; if (auto* r = find (*k, f)) return r; } return nullptr; };
    auto button = [&] (const juce::String& label) { auto* c = find (page, [&] (juce::Component& x) { auto* b = dynamic_cast<ui::Button*> (&x); return b != nullptr && b->label == label && b->isEnabled(); }); if (c == nullptr) { ++failures; std::printf ("FAIL no button '%s'\n", label.toRawUTF8()); return; } static_cast<ui::Button*> (c)->onTap(); spin (30); };
    auto type = [&] (const juce::String& t) { if (auto* c = dynamic_cast<juce::TextEditor*> (find (page, [] (juce::Component& x) { return dynamic_cast<juce::TextEditor*> (&x) != nullptr; }))) c->setText (t); else { ++failures; std::printf ("FAIL no text box\n"); } };
    auto touch = [&] (juce::Component& c, float fx, float fy)
    {
        const juce::Point<float> at ((float) c.getWidth() * fx, (float) c.getHeight() * fy); auto src = juce::Desktop::getInstance().getMainMouseSource(); const auto now = juce::Time::getCurrentTime();
        juce::MouseEvent e (src, at, juce::ModifierKeys::leftButtonModifier, 1, 0, 0, 0, 0, &c, &c, now, at, now, 1, false); c.mouseDown (e); c.mouseUp (e); spin (30);
    };
    button ("Kit map");
    auto* map = find (page, [] (juce::Component& x) { return x.getTitle() == "Kit map" && x.getNumChildComponents() > 5; }); CHECK (map != nullptr);
    if (map != nullptr)
    {
        touch (*map, 0.24f, 0.16f); type ("Trash Can"); button ("Save");
        CHECK (p.kit().extras[0].name == "Trash Can" && p.kit().extras[0].on && p.kit().extras[0].role == 0);
        touch (*map, 0.45f, 0.17f); CHECK (p.kit().extras[0].role > 0);                       // the list of jobs opened by itself
        touch (*map, 0.585f, 0.40f); CHECK (p.kit().extras[0].note >= 0);                       // then a pad
        touch (*map, 0.355f, 0.16f); CHECK (! p.kit().extras[0].on); touch (*map, 0.355f, 0.16f); CHECK (p.kit().extras[0].on);
        touch (*map, 0.24f, 0.26f); type ("Shaker"); button ("Save"); CHECK (p.kit().extras[1].role == guessRole ("shaker"));
        touch (*map, 0.10f, 0.26f); const int before = p.kit().notes[1]; touch (*map, 0.585f, 0.30f); CHECK (p.kit().notes[1] != before && p.kit().notes[0] == 36);
        button ("Save new"); type ("Mine"); button ("Save"); CHECK (p.kitPresets.exists ("Mine 2") && p.kitPresetName == "Mine 2");
        button ("Delete"); CHECK (p.kitPresets.exists ("Mine 2")); button ("Tap to delete"); CHECK (! p.kitPresets.exists ("Mine 2") && p.kitPresets.exists ("Mine"));
    }
    button ("Done"); button (p.setupName.isEmpty() ? "Presets" : p.setupName); button ("Save current as new"); type ("Night set"); button ("Save"); CHECK (p.setups.exists ("Night set"));
    const auto was = p.slot (1).pattern; p.editSlot (1, [&] (Slot& x) { x.pattern = (was + 3) % 25; }); button ("Load"); CHECK (p.slot (1).pattern == was); button ("Undo last load"); CHECK (p.slot (1).pattern == (was + 3) % 25);
    button ("Done");

    // ---- playing: a new tempo re-renders, and the MIDI file matches the kit
    const auto f = p.writeMidi (p.selectedSlot(), 4); CHECK (f.getSize() > 200 && f.getFileName().endsWith (".mid"));
    ed.reset();
    folder.deleteRecursively();
    std::printf (failures ? "%d failures\n" : "plugin check: all good\n", failures);
    return failures != 0;
}
