#include "Presets.h"

PresetFolder::PresetFolder (const juce::String& folder, const juce::String& extension) : ext (extension)
{
    auto base = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);
    dir = base.getChildFile ("DRM3R").getChildFile (folder);
    dir.createDirectory();
}

// The name is stored inside the file too, so any characters the user types survive.
juce::File PresetFolder::find (const juce::String& name) const
{
    for (const auto& f : dir.findChildFiles (juce::File::findFiles, false, "*" + ext))
        if (auto x = juce::parseXML (f); x != nullptr && x->getStringAttribute ("name").equalsIgnoreCase (name)) return f;
    return {};
}

juce::StringArray PresetFolder::names() const
{
    juce::StringArray n;
    for (const auto& f : dir.findChildFiles (juce::File::findFiles, false, "*" + ext))
        if (auto x = juce::parseXML (f)) n.add (x->getStringAttribute ("name", f.getFileNameWithoutExtension()));
    n.sortNatural();
    return n;
}

bool PresetFolder::save (const juce::String& name, const juce::ValueTree& tree) const
{
    dir.createDirectory();
    juce::XmlElement x ("PRESET");
    x.setAttribute ("name", name);
    if (auto body = tree.createXml()) x.addChildElement (body.release());
    auto f = find (name);
    if (! f.existsAsFile())
    {
        auto legal = juce::File::createLegalFileName (name).trim();
        f = dir.getNonexistentChildFile (legal.isEmpty() ? "Preset" : legal, ext, false);
    }
    // written beside the old file and swapped in, so a crash can't leave half a preset
    return x.writeTo (f);
}

juce::ValueTree PresetFolder::load (const juce::String& name) const
{
    if (auto x = juce::parseXML (find (name)))
        if (auto* body = x->getFirstChildElement()) return juce::ValueTree::fromXml (*body);
    return {};
}

bool PresetFolder::remove (const juce::String& name) const { const auto f = find (name); return f.existsAsFile() && f.deleteFile(); }
bool PresetFolder::rename (const juce::String& from, const juce::String& to) const
{
    const auto t = load (from);
    if (! t.isValid()) return false;
    if (from.equalsIgnoreCase (to)) { return remove (from) && save (to, t); }
    return ! exists (to) && save (to, t) && remove (from);
}
