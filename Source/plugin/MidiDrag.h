// The "drag to track" tile: hold and drag drops a .mid file into the host, tap opens the share sheet.
#pragma once
#include <juce_gui_extra/juce_gui_extra.h>

class MidiDrag : public juce::Component
{
public:
    MidiDrag();
    ~MidiDrag() override;
    void resized() override;

    std::function<juce::File()> makeFile;       // called when a drag or share starts
    std::function<void (bool)> onActive;        // finger down / up, for the highlight
private:
    struct Native;
    std::unique_ptr<Native> native;
};
