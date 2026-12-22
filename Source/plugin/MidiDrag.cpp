#include "MidiDrag.h"
// Desktop preview build: plain file drag, no share sheet.
struct MidiDrag::Native : juce::MouseListener
{
    MidiDrag& o; bool dragging = false;
    explicit Native (MidiDrag& d) : o (d) { o.addMouseListener (this, false); }
    void mouseDown (const juce::MouseEvent&) override { dragging = false; if (o.onActive) o.onActive (true); }
    void mouseUp (const juce::MouseEvent&) override { if (o.onActive) o.onActive (false); }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (! dragging && e.getDistanceFromDragStart() > 6 && o.makeFile)
        {
            dragging = true;
            juce::DragAndDropContainer::performExternalDragDropOfFiles ({ o.makeFile().getFullPathName() }, false, &o);
        }
    }
};
MidiDrag::MidiDrag() : native (std::make_unique<Native> (*this)) {}
MidiDrag::~MidiDrag() { removeMouseListener (native.get()); }
void MidiDrag::resized() {}
