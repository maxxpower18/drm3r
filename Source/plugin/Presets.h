// Presets saved on the iPad: kit maps and whole set-ups. They live with the plugin, so every
// project and every copy of DRM3R sees the same list.
#pragma once
#include <juce_data_structures/juce_data_structures.h>

class PresetFolder
{
public:
    PresetFolder (const juce::String& folder, const juce::String& extension);
    juce::StringArray names() const;                                    // sorted, natural order
    bool save (const juce::String& name, const juce::ValueTree&) const;
    juce::ValueTree load (const juce::String& name) const;
    bool remove (const juce::String& name) const;
    bool rename (const juce::String& from, const juce::String& to) const;
    bool exists (const juce::String& name) const { return find (name).existsAsFile(); }
    bool usable() const { return dir.isDirectory() && dir.hasWriteAccess(); }
private:
    juce::File find (const juce::String& name) const;
    juce::File dir; juce::String ext;
};
