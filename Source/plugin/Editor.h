#pragma once
#include "MidiDrag.h"
#include "Processor.h"
#include "Widgets.h"

class Drm3rEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit Drm3rEditor (Drm3rProcessor&);
    ~Drm3rEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

    struct Page;            // everything, laid out in design units and scaled to whatever the host gives us
private:
    void timerCallback() override;
    std::unique_ptr<Page> page;
    juce::ComponentBoundsConstrainer limits;
    int seenState = 0;
};
