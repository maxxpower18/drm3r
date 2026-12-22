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
    void mouseDown (const juce::MouseEvent&) override { down = true; repaint(); }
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
        for (int i = 0; i < items.size(); ++i)
        {
            auto c = r.withWidth (w).translated (w * (float) i, 0);
            if (i == index) { g.setColour (purple); g.fillRoundedRectangle (c.reduced (2.0f), 5.0f); }
            write (g, items[i], c, bold (14.0f), i == index ? ink : text, juce::Justification::centred);
        }
    }
    void mouseDown (const juce::MouseEvent& e) override
    {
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
    float x = 0.5f, y = 0.5f; std::function<void (float, float)> onChange;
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
        const auto p = dot (r);
        g.setColour (purple.withAlpha (0.25f)); g.fillEllipse (Rectangle<float> (held ? 58.0f : 44.0f, held ? 58.0f : 44.0f).withCentre (p));
        g.setColour (purple); g.fillEllipse (Rectangle<float> (26, 26).withCentre (p));
        g.setColour (text); g.drawEllipse (Rectangle<float> (26, 26).withCentre (p), 2.0f);
    }
    juce::Point<float> dot (Rectangle<float> r) const { r = r.reduced (15); return { r.getX() + r.getWidth() * x, r.getBottom() - r.getHeight() * y }; }
    void mouseDown (const juce::MouseEvent& e) override { held = true; mouseDrag (e); repaint(); }
    void mouseUp (const juce::MouseEvent&) override { held = false; repaint(); }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        auto r = getLocalBounds().toFloat().reduced (15.5f);
        x = juce::jlimit (0.0f, 1.0f, (e.position.x - r.getX()) / r.getWidth());
        y = juce::jlimit (0.0f, 1.0f, (r.getBottom() - e.position.y) / r.getHeight());
        repaint(); if (onChange) onChange (x, y);
    }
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
    void mouseDown (const juce::MouseEvent& e) override { if (onStep) { if (e.x < 48) onStep (-1); else if (e.x > getWidth() - 48) onStep (1); } }
};
} // namespace ui
