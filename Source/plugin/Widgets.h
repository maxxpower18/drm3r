#pragma once
#include <BinaryData.h>
#include <juce_gui_extra/juce_gui_extra.h>

namespace ui
{
using juce::Colour; using juce::Graphics; using juce::Rectangle; using juce::String;

const Colour ink    { 0xff08070b }, panel { 0xff121017 }, raised { 0xff1c1924 }, line { 0xff2e2939 },
             purple { 0xffa24bff }, lilac { 0xffd3b0ff }, text { 0xfff0ebf7 }, muted { 0xff9a92a8 },
             dim    { 0xff5f576d }, amber { 0xffffb52e }, deep { 0xff3a1d60 };

struct Fonts
{
    juce::Typeface::Ptr black  = juce::Typeface::createSystemTypefaceFor (BinaryData::BigShouldersBlack_ttf, BinaryData::BigShouldersBlack_ttfSize);
    juce::Typeface::Ptr medium = juce::Typeface::createSystemTypefaceFor (BinaryData::BarlowMedium_ttf, BinaryData::BarlowMedium_ttfSize);
    juce::Typeface::Ptr bold   = juce::Typeface::createSystemTypefaceFor (BinaryData::BarlowBold_ttf, BinaryData::BarlowBold_ttfSize);
};
inline juce::Font face (const juce::Typeface::Ptr& t, float h) { return juce::Font (juce::FontOptions (t).withHeight (h)); }
inline Fonts& fonts() { static juce::SharedResourcePointer<Fonts> f; return *f; }
inline juce::Font poster (float h) { return face (fonts().black, h); }
inline juce::Font body (float h)   { return face (fonts().medium, h); }
inline juce::Font bold (float h)   { return face (fonts().bold, h); }

inline void write (Graphics& g, const String& s, Rectangle<float> r, const juce::Font& f, Colour c, juce::Justification j = juce::Justification::centredLeft)
{
    g.setColour (c); g.setFont (f);
    g.drawText (s, r, j, true);
}
inline void heading (Graphics& g, const String& s, Rectangle<float> r) { write (g, s, r, poster (19.0f), lilac); }

// ---------------------------------------------------------------- button
struct Button : juce::Component
{
    enum Style { Plain, Solid, Quiet };
    String label, hint; bool on = false; Style style = Plain; float size = 15.0f;
    std::function<void()> onTap;
    explicit Button (String l = {}, Style s = Plain) : label (std::move (l)), style (s) { setTitle (label); }
    void set (bool state, const String& l = {}) { if (state != on || (l.isNotEmpty() && l != label)) { on = state; if (l.isNotEmpty()) label = l; repaint(); } }
    void paint (Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (0.75f);
        const bool lit = on || style == Solid;
        const float a = isEnabled() ? 1.0f : 0.35f;
        g.setColour ((lit ? purple : raised).withMultipliedAlpha (a).brighter (down ? 0.25f : 0.0f));
        if (style != Quiet || lit || down) g.fillRoundedRectangle (r, 6.0f);
        if (! lit && style != Quiet) { g.setColour (line); g.drawRoundedRectangle (r, 6.0f, 1.0f); }
        if (hint.isNotEmpty())
        {
            auto t = r.reduced (12, 0);
            write (g, hint, t.removeFromRight (50), body (13.0f), muted, juce::Justification::centredRight);
            write (g, label, t, bold (size), text);
        }
        else write (g, label, r.reduced (4, 0), bold (size), (lit ? ink : text).withMultipliedAlpha (a), juce::Justification::centred);
    }
    void mouseDown (const juce::MouseEvent&) override { down = isEnabled(); repaint(); }
    void mouseUp (const juce::MouseEvent& e) override { down = false; repaint(); if (isEnabled() && getLocalBounds().expanded (12).contains (e.getPosition()) && onTap) onTap(); }
    bool down = false;
};

// ---------------------------------------------------------------- segmented choice
struct Choice : juce::Component
{
    String title; juce::StringArray items; int index = 0; std::function<void (int)> onPick; float titleHeight = 17.0f;
    Choice (String t, juce::StringArray i) : title (std::move (t)), items (std::move (i)) { setTitle (title); }
    void set (int i) { if (i != index) { index = i; repaint(); } }
    Rectangle<float> strip() const { auto r = getLocalBounds().toFloat(); if (title.isNotEmpty()) r.removeFromTop (titleHeight); return r.reduced (0.5f); }
    void paint (Graphics& g) override
    {
        if (title.isNotEmpty()) write (g, title, getLocalBounds().toFloat().removeFromTop (titleHeight), body (13.5f), muted);
        auto r = strip();
        g.setColour (raised); g.fillRoundedRectangle (r, 6.0f);
        const float w = r.getWidth() / (float) items.size();
        const float letters = w < 46.0f ? 13.0f : 14.0f;
        for (int i = 0; i < items.size(); ++i)
        {
            auto c = r.withWidth (w).translated (w * (float) i, 0);
            if (i == index) { g.setColour (purple); g.fillRoundedRectangle (c.reduced (2.0f), 5.0f); }
            write (g, items[i], c, bold (letters), i == index ? ink : text, juce::Justification::centred);
        }
    }
    void mouseDown (const juce::MouseEvent& e) override
    {
        if (! isEnabled()) return;
        auto r = strip();
        const int i = juce::jlimit (0, items.size() - 1, (int) ((e.position.x - r.getX()) / r.getWidth() * (float) items.size()));
        if (e.position.y >= r.getY() - 4 && i != index) { index = i; repaint(); if (onPick) onPick (i); }
    }
};

// ---------------------------------------------------------------- knob
struct Knob : juce::Component
{
    String name; float value = 0.5f, home = 0.5f; bool centred = false;
    std::function<void (float)> onChange; std::function<String (float)> show;
    Knob (String n, float h, bool c = false) : name (std::move (n)), home (h), centred (c) { setTitle (name); }
    void set (float v) { if (v != value) { value = v; repaint(); } }
    void paint (Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        auto label = r.removeFromBottom (18.0f);
        const float d = juce::jmin (r.getWidth(), r.getHeight()) - 6.0f;
        auto c = Rectangle<float> (d, d).withCentre (r.getCentre());
        constexpr float a0 = -2.35f, a1 = 2.35f;
        const float a = a0 + (a1 - a0) * value;
        juce::Path track, arc;
        track.addCentredArc (c.getCentreX(), c.getCentreY(), d * 0.5f - 3, d * 0.5f - 3, 0, a0, a1, true);
        g.setColour (line); g.strokePath (track, juce::PathStrokeType (5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        const float from = centred ? 0.0f : a0;
        if (std::abs (a - from) > 0.02f)
        {
            arc.addCentredArc (c.getCentreX(), c.getCentreY(), d * 0.5f - 3, d * 0.5f - 3, 0, juce::jmin (from, a), juce::jmax (from, a), true);
            g.setColour (purple); g.strokePath (arc, juce::PathStrokeType (5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        g.setColour (raised.brighter (held ? 0.2f : 0.05f)); g.fillEllipse (c.reduced (9.0f));
        if (held) write (g, show ? show (value) : String (juce::roundToInt (value * 100)), c, bold (15.0f), text, juce::Justification::centred);
        else
        {
            const auto p = c.getCentre().getPointOnCircumference (d * 0.5f - 12.0f, a), q = c.getCentre().getPointOnCircumference (d * 0.5f - 21.0f, a);
            g.setColour (text); g.drawLine ({ q, p }, 3.0f);
        }
        write (g, name, label, body (14.0f), held ? text : muted, juce::Justification::centred);
    }
    void mouseDown (const juce::MouseEvent&) override { start = value; held = true; repaint(); }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        const float v = juce::jlimit (0.0f, 1.0f, start + (e.position.x - e.mouseDownPosition.x - (e.position.y - e.mouseDownPosition.y)) / 190.0f);
        const float snapped = centred && std::abs (v - 0.5f) < 0.02f ? 0.5f : v;
        if (snapped != value) { value = snapped; repaint(); if (onChange) onChange (value); }
    }
    void mouseUp (const juce::MouseEvent&) override { held = false; repaint(); }
    void mouseDoubleClick (const juce::MouseEvent&) override { value = home; repaint(); if (onChange) onChange (value); }
    bool held = false; float start = 0;
};

// ---------------------------------------------------------------- complexity / intensity pad
struct Pad : juce::Component
{
    float x = 0.5f, y = 0.62f; std::function<void (float, float)> onChange;
    static constexpr float homeX = 0.5f, homeY = 0.62f;        // the groove exactly as written
    Pad() { setTitle ("Complexity and intensity"); }
    void set (float a, float b) { if (a != x || b != y) { x = a; y = b; repaint(); } }
    void paint (Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (0.5f);
        g.setGradientFill (juce::ColourGradient (raised, r.getBottomLeft(), deep, r.getTopRight(), false)); g.fillRoundedRectangle (r, 8.0f);
        // the grid thickens to the right (busier) and brightens to the top (louder)
        for (int i = 1; i < 8; ++i)
            for (int j = 1; j < 6; ++j)
            {
                if (j == 3 && (i == 1 || i == 7)) continue;         // room for the labels
                const float u = (float) i / 8.0f, v = (float) j / 6.0f;
                const float near = juce::jmax (0.0f, 1.0f - std::hypot ((u - x) * 1.5f, v - y) * 2.2f);
                const float s = 2.0f + 2.5f * u + 4.0f * near;
                g.setColour (lilac.withAlpha (0.14f + 0.22f * v + 0.6f * near));
                g.fillEllipse (Rectangle<float> (s, s).withCentre ({ r.getX() + r.getWidth() * u, r.getBottom() - r.getHeight() * v }));
            }
        write (g, "Louder", r.reduced (10, 6), body (13.0f), muted, juce::Justification::centredTop);
        write (g, "Softer", r.reduced (10, 6), body (13.0f), muted, juce::Justification::centredBottom);
        write (g, "Simpler", r.reduced (10, 6), body (13.0f), muted, juce::Justification::centredLeft);
        write (g, "Busier", r.reduced (10, 6), body (13.0f), muted, juce::Justification::centredRight);
        const auto p = dot (r, x, y), home = dot (r, homeX, homeY);
        g.setColour (lilac.withAlpha (0.35f)); g.drawEllipse (Rectangle<float> (15, 15).withCentre (home), 1.5f);
        if (held)
        {
            auto say = [] (float v, float mid, const char* less, const char* more) { const int d = juce::roundToInt ((v - mid) / (v < mid ? mid : 1.0f - mid) * 100.0f); return std::abs (d) < 7 ? String ("as written") : String (d < 0 ? less : more) + " " + String (std::abs (d)); };
            auto tag = Rectangle<float> (r.getX() + 8, y > 0.72f ? r.getBottom() - 32 : r.getY() + 8, r.getWidth() - 16, 24);
            g.setColour (ink.withAlpha (0.75f)); g.fillRoundedRectangle (tag, 5);
            write (g, say (x, homeX, "Simpler", "Busier") + "   /   " + say (y, homeY, "Softer", "Louder"), tag, bold (14.0f), text, juce::Justification::centred);
            g.setColour (lilac.withAlpha (0.25f)); g.fillRect (p.x - 0.5f, r.getY(), 1.0f, r.getHeight()); g.fillRect (r.getX(), p.y - 0.5f, r.getWidth(), 1.0f);
        }
        g.setColour (purple.withAlpha (0.25f)); g.fillEllipse (Rectangle<float> (held ? 58.0f : 44.0f, held ? 58.0f : 44.0f).withCentre (p));
        g.setColour (purple); g.fillEllipse (Rectangle<float> (26, 26).withCentre (p));
        g.setColour (text); g.drawEllipse (Rectangle<float> (26, 26).withCentre (p), 2.0f);
    }
    juce::Point<float> dot (Rectangle<float> r, float x, float y) const { r = r.reduced (15); return { r.getX() + r.getWidth() * x, r.getBottom() - r.getHeight() * y }; }
    void mouseDown (const juce::MouseEvent& e) override { held = true; mouseDrag (e); repaint(); }
    void mouseUp (const juce::MouseEvent&) override { held = false; repaint(); }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        auto r = getLocalBounds().toFloat().reduced (15.5f);
        x = juce::jlimit (0.0f, 1.0f, (e.position.x - r.getX()) / r.getWidth());
        y = juce::jlimit (0.0f, 1.0f, (r.getBottom() - e.position.y) / r.getHeight());
        if (std::abs (x - homeX) < 0.025f) x = homeX;           // settles gently on "as written"
        if (std::abs (y - homeY) < 0.02f) y = homeY;
        repaint(); if (onChange) onChange (x, y);
    }
    void mouseDoubleClick (const juce::MouseEvent&) override { x = homeX; y = homeY; repaint(); if (onChange) onChange (x, y); }
    bool held = false;
};

// ---------------------------------------------------------------- - value +
struct Stepper : juce::Component
{
    String title, shown; std::function<void (int)> onStep;
    explicit Stepper (String t) : title (std::move (t)) { setTitle (title); }
    void set (const String& s) { if (s != shown) { shown = s; repaint(); } }
    void paint (Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        if (title.isNotEmpty()) write (g, title, r.removeFromTop (17.0f), body (13.5f), muted);
        r = r.reduced (0.5f);
        g.setColour (raised); g.fillRoundedRectangle (r, 6.0f);
        write (g, "-", r.withWidth (40), bold (22.0f), lilac, juce::Justification::centred);
        write (g, "+", r.withLeft (r.getRight() - 40), bold (22.0f), lilac, juce::Justification::centred);
        write (g, shown, r.reduced (40, 0), bold (15.0f), text, juce::Justification::centred);
    }
    void mouseDown (const juce::MouseEvent& e) override { if (onStep && isEnabled()) { if (e.x < 48) onStep (-1); else if (e.x > getWidth() - 48) onStep (1); } }
};

// ---------------------------------------------------------------- star, lit when the groove is a favorite
struct StarButton : Button
{
    StarButton() : Button ("Star") {}
    void paint (Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat().reduced (0.75f);
        g.setColour (raised.brighter (down ? 0.25f : 0.0f)); g.fillRoundedRectangle (r, 6); g.setColour (on ? amber : line); g.drawRoundedRectangle (r, 6, 1);
        juce::Path p; p.addStar (r.getCentre(), 5, 4.6f, 10.5f, 0.0f);
        g.setColour (on ? amber : muted); if (on) g.fillPath (p); else g.strokePath (p, juce::PathStrokeType (1.6f));
    }
};

// ---------------------------------------------------------------- loudness trim: a line with a centre
struct TrimBar : juce::Component
{
    int value = 0, range = 10; String label; std::function<void (int)> onChange;
    TrimBar() { setTitle ("Loudness"); }
    void set (int v, const String& l) { if (v != value || l != label) { value = v; label = l; repaint(); } }
    Rectangle<float> track() const { return getLocalBounds().toFloat().withTrimmedLeft (96).withTrimmedRight (46); }
    void paint (Graphics& g) override
    {
        auto r = getLocalBounds().toFloat(); g.setColour (raised); g.fillRoundedRectangle (r, 6);
        write (g, "Loudness", r.withWidth (88).withTrimmedLeft (12), body (14.5f), muted);
        const auto t = track(); const float y = t.getCentreY(), mid = t.getCentreX(), x = mid + t.getWidth() * 0.5f * (float) value / (float) range;
        g.setColour (line); g.fillRoundedRectangle (t.withSizeKeepingCentre (t.getWidth(), 5), 2.5f); g.setColour (muted); g.fillRect (mid - 0.75f, y - 7, 1.5f, 14.0f);
        g.setColour (purple); g.fillRoundedRectangle (juce::jmin (x, mid), y - 2.5f, std::abs (x - mid), 5, 2.5f);
        g.setColour (text); g.fillEllipse (Rectangle<float> (18, 18).withCentre ({ x, y }));
        write (g, value > 0 ? "+" + String (value) : String (value), r.withLeft (r.getRight() - 40), bold (15.0f), text, juce::Justification::centred);
    }
    void mouseDown (const juce::MouseEvent& e) override { mouseDrag (e); }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        const auto t = track(); const int v = juce::jlimit (-range, range, juce::roundToInt ((e.position.x - t.getCentreX()) / (t.getWidth() * 0.5f) * (float) range));
        if (v != value) { value = v; repaint(); if (onChange) onChange (v); }
    }
    void mouseDoubleClick (const juce::MouseEvent&) override { value = 0; repaint(); if (onChange) onChange (0); }
};

// ---------------------------------------------------------------- scrolling list of saved things
struct PresetList : juce::Component
{
    juce::StringArray items; int index = -1, fixed = 0; String active, empty; float scroll = 0, startScroll = 0; bool dragged = false;
    std::function<void()> onSelect, onOpen;
    static constexpr float rowH = 34.0f;
    void set (const juce::StringArray& all, const String& loaded)
    {
        const auto was = chosen(); items = all; active = loaded;
        index = items.indexOf (was.isNotEmpty() ? was : loaded, true); if (index < 0) index = items.indexOf (loaded, true);
        clamp(); repaint();
    }
    String chosen() const { return juce::isPositiveAndBelow (index, items.size()) ? items[index] : String(); }
    void clamp() { scroll = juce::jlimit (0.0f, juce::jmax (0.0f, rowH * (float) items.size() - (float) getHeight() + 6.0f), scroll); }
    void resized() override { clamp(); }
    void paint (Graphics& g) override
    {
        auto r = getLocalBounds().toFloat(); g.setColour (ink); g.fillRoundedRectangle (r, 7);
        if (items.isEmpty()) { g.setColour (muted); g.setFont (body (15.0f)); g.drawFittedText (empty, r.reduced (18).toNearestInt(), juce::Justification::centred, 4); return; }
        juce::Path clip; clip.addRoundedRectangle (r.reduced (1), 6); g.reduceClipRegion (clip);
        for (int i = 0; i < items.size(); ++i)
        {
            auto c = Rectangle<float> (3, 3 + rowH * (float) i - scroll, r.getWidth() - 6, rowH - 3); if (c.getBottom() < 0 || c.getY() > r.getBottom()) continue;
            const bool on = i == index;
            g.setColour (on ? deep : raised); g.fillRoundedRectangle (c, 5); if (on) { g.setColour (purple); g.drawRoundedRectangle (c.reduced (0.75f), 5, 1.5f); }
            auto t = c.reduced (10, 0);
            if (items[i].equalsIgnoreCase (active)) { g.setColour (purple); g.fillEllipse (Rectangle<float> (7, 7).withCentre ({ t.getRight() - 4, t.getCentreY() })); t.removeFromRight (14); }
            write (g, items[i], t, bold (15.0f), i < fixed ? lilac : text);
        }
        const float all = rowH * (float) items.size();
        if (all > r.getHeight()) { const float h = r.getHeight() * r.getHeight() / all; g.setColour (muted.withAlpha (0.5f)); g.fillRoundedRectangle (r.getRight() - 5, r.getHeight() * scroll / all, 3, h, 1.5f); }
    }
    void mouseDown (const juce::MouseEvent&) override { startScroll = scroll; dragged = false; }
    void mouseDrag (const juce::MouseEvent& e) override { if (std::abs (e.getDistanceFromDragStartY()) > 7) dragged = true; if (dragged) { scroll = startScroll - (float) e.getDistanceFromDragStartY(); clamp(); repaint(); } }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override { scroll -= w.deltaY * 120.0f; clamp(); repaint(); }
    void mouseUp (const juce::MouseEvent& e) override { if (dragged) return; const int i = (int) ((e.position.y - 3 + scroll) / rowH); if (juce::isPositiveAndBelow (i, items.size())) { index = i; repaint(); if (onSelect) onSelect(); } }
    void mouseDoubleClick (const juce::MouseEvent&) override { if (index >= 0 && onOpen) onOpen(); }
};
} // namespace ui
