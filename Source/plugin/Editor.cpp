#include "Editor.h"
using namespace drm;
using namespace ui;

namespace
{
String noteName (int n, bool c3)
{
    static const char* const names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return String (names[n % 12]) + String (n / 12 - (c3 ? 2 : 1));
}
String utf (const std::string& s) { return String::fromUTF8 (s.c_str()); }
}

struct Drm3rEditor::Page : juce::Component
{
    Drm3rProcessor& p;
    Slot clipboard; bool hasClip = false;

    // ============================================================ slots
    struct Slots : juce::Component
    {
        Page& o; int columns = 10; int playing = -2, queued = -2; double pos = 0; int down = -1;
        explicit Slots (Page& pg) : o (pg) { setTitle ("Slots"); }
        Rectangle<float> cell (int i) const
        {
            const int rows = (kNumSlots + columns - 1) / columns;
            const float w = (float) getWidth() / (float) columns, h = (float) getHeight() / (float) rows;
            return Rectangle<float> ((float) (i % columns) * w, (float) (i / columns) * h, w, h).reduced (2.5f);
        }
        void paint (Graphics& g) override
        {
            for (int i = 0; i < kNumSlots; ++i)
            {
                auto r = cell (i);
                const auto& s = o.p.slot (i);
                const bool sel = i == o.p.selectedSlot(), play = i == playing, next = i == queued;
                g.setColour (sel ? deep : (i == down ? raised.brighter (0.15f) : raised)); g.fillRoundedRectangle (r, 6.0f);
                if (play)
                {
                    const float f = (float) (std::fmod (pos, kCycleBars * 4.0) / (kCycleBars * 4.0));
                    juce::Graphics::ScopedSaveState ss (g);
                    juce::Path clip; clip.addRoundedRectangle (r, 6.0f); g.reduceClipRegion (clip);
                    g.setColour (purple.withAlpha (0.55f)); g.fillRect (r.withWidth (r.getWidth() * f));
                    g.setColour (purple); g.fillRect (r.removeFromBottom (3.0f)); r = cell (i);
                }
                if (sel || next) { g.setColour (next ? amber : purple); g.drawRoundedRectangle (r.reduced (0.75f), 6.0f, 1.8f); }
                auto t = r.reduced (8, 3);
                const auto key = noteName (o.p.player.baseNote + i, o.p.noteNamesC3);
                if (r.getWidth() < 100.0f) { write (g, key, t.removeFromTop (t.getHeight() * 0.42f), body (12.0f), next ? amber : (sel ? lilac : muted)); write (g, utf (s.name), t, bold (13.5f), text); }
                else { write (g, key, t.removeFromLeft (29), bold (13.5f), next ? amber : (sel ? lilac : muted)); write (g, utf (s.name), t, bold (15.0f), text); }
            }
        }
        int at (juce::Point<float> q) const { for (int i = 0; i < kNumSlots; ++i) if (cell (i).expanded (2.5f).contains (q)) return i; return -1; }
        void mouseDown (const juce::MouseEvent& e) override { down = at (e.position); repaint(); }
        void mouseUp (const juce::MouseEvent& e) override
        {
            const int i = at (e.position), was = down; down = -1; repaint();
            if (i < 0 || i != was) return;
            if (o.songPage.isVisible()) o.songPage.add (i);         // while building a song, slots are the bricks
            else { o.p.select (i, true); o.refresh(); }
        }
        void mouseDoubleClick (const juce::MouseEvent& e) override { if (at (e.position) >= 0 && ! o.songPage.isVisible()) o.startRename(); }
    } slots { *this };

    // ============================================================ genres
    struct Genres : juce::Component
    {
        Page& o; explicit Genres (Page& pg) : o (pg) { setTitle ("Genre"); }
        Rectangle<float> cell (int i) const
        {
            auto r = getLocalBounds().toFloat().withTrimmedTop (26); const float h = r.getHeight() / 6.0f, w = r.getWidth() / 2.0f;
            if (i == 10) return { r.getX(), r.getY() + 5 * h, r.getWidth(), h };
            return { r.getX() + (float) (i % 2) * w, r.getY() + (float) (i / 2) * h, w, h };
        }
        void paint (Graphics& g) override
        {
            heading (g, "GENRE", getLocalBounds().toFloat().removeFromTop (24));
            write (g, "at home around " + String (genre (o.p.current().genre).bpm) + " BPM", getLocalBounds().toFloat().removeFromTop (24).withTrimmedRight (4), body (13.0f), muted, juce::Justification::centredRight);
            for (int i = 0; i < kNumGenres; ++i)
            {
                auto r = cell (i).reduced (2.0f); const bool on = o.p.current().genre == i;
                g.setColour (on ? purple : raised); g.fillRoundedRectangle (r, 6.0f);
                write (g, genre (i).name, r.reduced (10, 0), bold (15.5f), on ? ink : text, i == 10 ? juce::Justification::centred : juce::Justification::centredLeft);
            }
        }
        void mouseUp (const juce::MouseEvent& e) override
        {
            for (int i = 0; i < kNumGenres; ++i) if (cell (i).contains (e.position) && i != o.p.current().genre)
            { o.p.forgetPast(); o.p.edit ([i] (Slot& s) { s.genre = i; s.take.fill (0); }); o.refresh(); break; }
        }
    } genres { *this };

    // ============================================================ drummers
    struct Drummers : juce::Component
    {
        Page& o; explicit Drummers (Page& pg) : o (pg) { setTitle ("Drummer"); }
        Rectangle<float> cell (int i) const { auto r = getLocalBounds().toFloat().withTrimmedTop (26); const float h = r.getHeight() / 3.0f; return { r.getX(), r.getY() + (float) i * h, r.getWidth(), h }; }
        static juce::StringArray traits (const DrummerDef& d)
        {
            juce::StringArray t;
            if (d.machine) t.add ("Programmed"); else if (d.jitter < 2.1f) t.add ("Very tight"); else if (d.jitter > 5.7f) t.add ("Loose");
            if (d.snareMs > 5.5f) t.add ("Laid back"); else if (d.snareMs < -1.5f) t.add ("On top");
            if (d.swing > 0.07f) t.add ("Swung");
            if (d.ghosty > 0.65f) t.add ("Ghost notes");
            if (d.busy > 0.68f) t.add ("Busy feet"); else if (d.busy < 0.36f) t.add ("Simple feet");
            if (d.openy > 0.62f) t.add ("Open hats");
            return t;
        }
        void paint (Graphics& g) override
        {
            heading (g, "DRUMMER", getLocalBounds().toFloat().removeFromTop (24));
            for (int i = 0; i < 3; ++i)
            {
                const auto& d = genre (o.p.current().genre).drummers[(size_t) i]; const bool on = o.p.current().drummer == i;
                auto r = cell (i).reduced (2.0f, 3.0f);
                g.setColour (on ? deep : raised); g.fillRoundedRectangle (r, 7.0f);
                if (on) { g.setColour (purple); g.drawRoundedRectangle (r.reduced (0.75f), 7.0f, 1.8f); }
                auto t = r.reduced (12, 7);
                write (g, String (d.name).toUpperCase(), t.removeFromTop (22), poster (21.0f), on ? lilac : text);
                g.setColour (on ? text.withAlpha (0.85f) : muted); g.setFont (body (13.5f));
                auto chips = t.getHeight() > 62.0f ? t.removeFromBottom (21) : Rectangle<float>();
                g.drawFittedText (d.blurb, t.toNearestInt(), juce::Justification::topLeft, 4, 1.0f);
                for (const auto& w : traits (d))
                {
                    const float cw = juce::GlyphArrangement::getStringWidth (body (12.5f), w) + 14.0f;
                    if (chips.getWidth() < cw) break;
                    auto c = chips.removeFromLeft (cw); chips.removeFromLeft (5);
                    g.setColour (on ? purple.withAlpha (0.35f) : line); g.fillRoundedRectangle (c, 5);
                    write (g, w, c, body (12.5f), on ? text : muted, juce::Justification::centred);
                }
            }
        }
        void mouseUp (const juce::MouseEvent& e) override
        {
            for (int i = 0; i < 3; ++i) if (cell (i).contains (e.position) && i != o.p.current().drummer)
            { o.p.forgetPast(); o.p.edit ([i] (Slot& s) { s.drummer = i; s.take.fill (0); }); o.refresh(); break; }
        }
    } drummers { *this };

    // ============================================================ patterns
    struct Patterns : juce::Component
    {
        Page& o; std::array<Lanes, 25> art; int artGenre = -1, artDrummer = -1;
        Button flip { "Favorites" }, rename { "Rename" }, remove { "Remove" }; PresetList stars; bool showing = false;
        explicit Patterns (Page& pg) : o (pg)
        {
            setTitle ("Patterns"); addAndMakeVisible (flip); flip.size = 13.5f;
            for (auto* c : std::initializer_list<Component*> { &stars, &rename, &remove }) addChildComponent (c);
            stars.empty = "No favorites yet. When a groove feels right, tap the star next to Shuffle and it will be here in every project.";
            flip.onTap = [this] { show (! showing); };
            stars.onSelect = [this] { if (! o.p.loadFavorite (stars.chosen())) o.toast ("Couldn't open that favorite."); o.refresh(); };
            rename.onTap = [this] { const auto from = stars.chosen(); if (from.isEmpty()) return; o.sheet.open ("RENAME THIS FAVORITE", from, {}, [this, from] (String n) { if (! o.p.favorites.rename (from, n)) o.toast ("That name is taken."); else { o.p.readFavorites(); stars.index = -1; fill (n); } }, 48); };
            remove.onTap = [this] { const auto n = stars.chosen(); if (n.isEmpty()) return; o.p.favorites.remove (n); o.p.readFavorites(); stars.index = -1; fill ({}); o.refresh(); o.toast (n + " removed from favorites."); };
        }
        void fill (const String& pick) { stars.set (o.p.favorites.names(), pick); const bool any = stars.index >= 0; rename.setEnabled (any); remove.setEnabled (any); rename.repaint(); remove.repaint(); }
        void show (bool on)
        {
            showing = on; flip.set (on, on ? "Back to grooves" : "Favorites"); stars.index = -1; if (on) fill ({});
            for (auto* c : std::initializer_list<Component*> { &stars, &rename, &remove }) c->setVisible (on);
            repaint();
        }
        void resized() override
        {
            auto r = getLocalBounds(); flip.setBounds (r.removeFromTop (22).removeFromRight (124)); r.removeFromTop (4);
            auto f = r.removeFromBottom (32); r.removeFromBottom (6); stars.setBounds (r); rename.setBounds (f.removeFromLeft (f.getWidth() / 2 - 3)); f.removeFromLeft (6); remove.setBounds (f);
        }
        void update()
        {
            const auto& s = o.p.current();
            if (showing) fill ({});
            if (s.genre != artGenre || s.drummer != artDrummer)
            {
                artGenre = s.genre; artDrummer = s.drummer;
                for (int i = 0; i < 25; ++i) { Slot q; q.genre = s.genre; q.drummer = s.drummer; q.pattern = i; art[(size_t) i] = groove (q); }
            }
            repaint();
        }
        Rectangle<float> cell (int i) const
        {
            auto r = getLocalBounds().toFloat(); const float head = 25, w = r.getWidth() / 5.0f, h = (r.getHeight() - head * 2 - 4) / 5.0f;
            const int row = i / 5; return { (float) (i % 5) * w, head + (float) row * h + (row >= 3 ? head + 4 : 0), w, h };
        }
        void paint (Graphics& g) override
        {
            if (artGenre < 0) return;
            const auto& s = o.p.current(); const auto& G = genre (s.genre); const auto& D = G.drummers[(size_t) s.drummer];
            if (showing) { heading (g, "FAVORITES", getLocalBounds().toFloat().removeFromTop (22)); return; }
            heading (g, String (G.name).toUpperCase() + " GROOVES", getLocalBounds().toFloat().removeFromTop (22).withTrimmedRight (128));
            heading (g, String (D.name).toUpperCase() + "'S OWN", cell (15).withY (cell (15).getY() - 25).withHeight (22).withWidth ((float) getWidth()));
            for (int i = 0; i < 25; ++i)
            {
                auto r = cell (i).reduced (2.0f); const bool on = s.pattern == i;
                g.setColour (on ? purple : raised); g.fillRoundedRectangle (r, 5.0f);
                auto t = r.reduced (7, 3);
                auto pic = t.removeFromBottom (juce::jmin (12.0f, t.getHeight() * 0.42f));
                g.setColour (on ? ink : text); g.setFont (bold (juce::jmin (14.0f, t.getHeight() * 0.9f)));
                g.drawFittedText ((i < 15 ? G.patterns[(size_t) i] : D.own[(size_t) (i - 15)]).name, t.toNearestInt(), juce::Justification::centredLeft, t.getHeight() > 30 ? 2 : 1, 0.8f);
                const auto& L = art[(size_t) i]; const float w = pic.getWidth() / (float) L.perBar;
                for (int k = 0; k < L.perBar; ++k)
                {
                    auto dot = [&] (const std::string& lane, float y, float hh, Colour c)
                    {
                        const char ch = lane[(size_t) k]; if (ch == '.') return;
                        const bool soft = juce::String ("goimauvw").containsChar ((juce::juce_wchar) ch);
                        g.setColour (c.withMultipliedAlpha (soft ? 0.45f : 1.0f));
                        g.fillRect (pic.getX() + w * (float) k, pic.getY() + pic.getHeight() * y, juce::jmax (1.5f, w - 1.0f), hh);
                    };
                    const float hh = pic.getHeight() * 0.26f;
                    dot (L.c, 0.0f, hh, on ? ink.withAlpha (0.5f) : dim); dot (L.t, 0.0f, hh, on ? ink.withAlpha (0.8f) : muted);
                    dot (L.s, 0.36f, hh, on ? ink : lilac); dot (L.k, 0.72f, hh, on ? ink : purple);
                }
            }
        }
        void mouseUp (const juce::MouseEvent& e) override
        {
            if (! showing) for (int i = 0; i < 25; ++i) if (cell (i).contains (e.position)) { o.p.forgetPast(); o.p.edit ([i] (Slot& s) { s.pattern = i; s.take.fill (0); }); o.refresh(); break; }
        }
    } patterns { *this };

    // ============================================================ groove view + kick/snare editor
    struct Groove : juce::Component
    {
        Page& o; int bar = 0; int pinned = -1; double pos = -1;
        std::array<uint32_t, NumVoices> seen {}; std::array<float, NumPieces> glow {};
        float labelW = 142;
        explicit Groove (Page& pg) : o (pg) { setTitle ("Groove"); }

        static int pieceAt (int row) { static const int order[] = { PieceCymbals, PieceHats, PieceToms, PiecePerc, PieceSnare, PieceKick }; return order[row]; }
        Rectangle<float> loopTag() const { return { labelW - 84, 1, 76, 20 }; }
        Rectangle<float> strip() const { return getLocalBounds().toFloat().removeFromTop (24).withTrimmedLeft (labelW); }
        Rectangle<float> row (int i) const
        {
            auto r = getLocalBounds().toFloat().withTrimmedTop (30);
            const float unit = r.getHeight() / 7.2f;            // kick and snare are taller: they are for fingers
            return { r.getX(), r.getY() + (i < 4 ? (float) i * unit : 4 * unit + (float) (i - 4) * unit * 1.6f), r.getWidth(), i < 4 ? unit : unit * 1.6f };
        }
        // kick and snare have a lock each, hats and cymbals share one hand, toms bring the fills
        static int partOf (int piece) { static const int part[NumPieces] = { Slot::PartKick, Slot::PartSnare, Slot::PartHands, Slot::PartHands, Slot::PartToms, Slot::PartToms }; return part[piece]; }
        Rectangle<float> lockArea (int i) const { auto r = row (i); return { labelW - 74, r.getY(), 34, i >= 4 ? r.getHeight() * 0.5f : r.getHeight() }; }      // Reset and Clear sit below it
        bool triplet() const { return patternDef (o.p.current()).grid != 's'; }
        void setPosition (double beats)
        {
            pos = beats;
            const int b = pinned >= 0 ? pinned : (beats >= 0 ? (int) (std::fmod (beats, kCycleBars * 4.0) / 4.0) : bar);
            if (b != bar) { bar = b; repaint(); }
        }
        float headX() const { return labelW + (float) (std::fmod (pos, 4.0) / 4.0) * ((float) getWidth() - labelW); }
        void moveHead (double beats)            // only the strips the line leaves and enters need drawing again
        {
            const double before = pos; const float x0 = headX(); setPosition (beats); if (before == pos) return;
            if ((before < 0) != (pos < 0)) { repaint(); return; }
            for (float x : { x0, headX() }) repaint (Rectangle<float> (x - 3, 28, 8, (float) getHeight() - 28).toNearestInt());
        }
        bool animate()
        {
            bool any = false;
            for (auto& x : glow) { if (x > 0.02f) any = true; x *= 0.8f; }
            for (int v = 0; v < NumVoices; ++v)
            {
                const auto c = o.p.player.hitCount[(size_t) v].load();
                if (c != seen[(size_t) v]) { seen[(size_t) v] = c; auto& x = glow[(size_t) pieceOf (v)]; x = juce::jmax (x, (float) o.p.player.hitVel[(size_t) v] / 127.0f); any = true; }
            }
            return any;
        }
        void paint (Graphics& g) override
        {
            const auto& s = o.p.current(); const auto& perf = o.p.performance (o.p.selectedSlot());
            const auto kit = viewOf (o.p.kit());
            const bool here = o.p.player.playingSlot == o.p.selectedSlot();

            heading (g, "BAR " + String (bar + 1), getLocalBounds().toFloat().removeFromTop (22).withWidth (labelW));
            if (s.ownKick || s.ownSnare)
            {
                auto c = loopTag(); g.setColour (amber.withAlpha (0.2f)); g.fillRoundedRectangle (c, 5);
                write (g, s.seqBars == 1 ? "1-bar loop" : "2-bar loop", c, body (12.5f), amber, juce::Justification::centred);
            }
            auto st = strip();
            for (int b = 0; b < kCycleBars; ++b)
            {
                auto c = Rectangle<float> (st.getX() + st.getWidth() / 16.0f * (float) b, st.getY(), st.getWidth() / 16.0f, 20).reduced (1.5f, 1.0f);
                const bool fill = s.fillEvery > 0 && (b + 1) % s.fillEvery == 0;
                g.setColour (b == bar ? purple : raised); g.fillRoundedRectangle (c, 4);
                write (g, String (b + 1), c.expanded (3, 0), bold (c.getWidth() < 20 ? 10.0f : 12.0f), b == bar ? ink : (fill ? amber : muted), juce::Justification::centred);
                if (b == pinned) { g.setColour (text); g.drawRoundedRectangle (c, 4, 1.4f); }
            }

            const int steps = triplet() ? 12 : 16;
            for (int i = 0; i < 6; ++i)
            {
                const int piece = pieceAt (i); auto r = row (i).reduced (0, 1.5f); auto lab = r.removeFromLeft (labelW - 6); r.removeFromLeft (6);
                const bool off = (s.mutes >> piece) & 1;
                const bool own = (piece == PieceKick && s.ownKick) || (piece == PieceSnare && s.ownSnare);
                const Colour hue = own ? amber : purple;

                g.setColour (raised.interpolatedWith (hue, here || glow[(size_t) piece] > 0.05f ? glow[(size_t) piece] * 0.6f : 0.0f)); g.fillRoundedRectangle (lab, 5);
                auto name = lab.reduced (9, 0);
                if (i >= 4)
                {
                    auto tag = name.removeFromBottom (name.getHeight() * 0.46f).withTrimmedBottom (5);
                    if (own) { write (g, "Reset", tag.removeFromLeft (52), bold (13.0f), amber); write (g, "Clear", tag, bold (13.0f), amber); }
                    else write (g, "Tap steps to write", tag, body (12.5f), muted);
                }
                // speaker: hear the drum
                auto ear = lab.withLeft (lab.getRight() - 34).withHeight (juce::jmin (lab.getHeight(), 34.0f));
                juce::Path sp; const auto c = ear.getCentre(); sp.addTriangle (c.x - 5, c.y - 6, c.x - 5, c.y + 6, c.x + 6, c.y);
                g.setColour (lilac); g.fillPath (sp);
                write (g, pieceName (piece), name, bold (15.5f), off ? dim : text);
                {
                    const bool locked = (s.locks >> partOf (piece)) & 1; const auto k = lockArea (i).getCentre();
                    juce::Path shackle; shackle.addCentredArc (k.x + (locked ? 0.0f : 3.0f), k.y - 1.5f, 3.6f, 4.6f, 0, -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi, true);
                    g.setColour (locked ? amber : dim); g.strokePath (shackle, juce::PathStrokeType (1.8f)); g.fillRoundedRectangle (k.x - 5.5f, k.y - 1.5f, 11, 8.5f, 2);
                }
                if (off) { g.setColour (dim); g.drawLine (name.getX(), name.getCentreY(), name.getX() + 46, name.getCentreY(), 1.5f); }

                for (int k = 0; k < (i >= 4 ? 16 : steps); ++k)
                {
                    const int n = i >= 4 ? 16 : steps; const float w = r.getWidth() / (float) n;
                    auto cellR = Rectangle<float> (r.getX() + w * (float) k, r.getY(), w, r.getHeight()).reduced (i >= 4 ? 1.5f : 0.75f, 0);
                    if (! g.clipRegionIntersects (cellR.getSmallestIntegerContainer())) continue;
                    g.setColour (k % (n / 4) == 0 ? raised.brighter (0.06f) : panel.brighter (0.04f)); g.fillRoundedRectangle (cellR, i >= 4 ? 4.0f : 2.0f);
                    if (own)
                    {
                        const auto lv = (piece == PieceKick ? s.kickSteps : s.snareSteps)[(size_t) ((bar % s.seqBars) * 16 + k)];
                        if (lv > 0) { g.setColour (amber.withAlpha (off ? 0.25f : (lv == 1 ? 0.45f : (lv == 2 ? 0.75f : 1.0f)))); const float hh = cellR.getHeight() * (lv == 1 ? 0.38f : (lv == 2 ? 0.7f : 1.0f)); g.fillRoundedRectangle (cellR.withTop (cellR.getBottom() - hh), 4.0f); }
                    }
                }
                // what the drummer actually plays, velocity as height, timing as position
                const double b0 = bar * 4.0; const double msToBeat = o.p.hostBpm / 60000.0;
                auto it = std::lower_bound (perf.notes.begin(), perf.notes.end(), b0 - 0.01, [] (const Note& n, double b) { return n.beat < b; });
                for (; it != perf.notes.end() && it->beat < b0 + 4.0 - 0.01; ++it)
                {
                    const int voice = route (kit, it->voice, it->alt, it->vel, [] (int, int, int) {});      // the drum that really sounds
                    if (voice < 0 || pieceOf (voice) != piece || (own && voice != Clap)) continue;
                    const float bw = juce::jmin (13.0f, r.getWidth() / 32.0f), v = (float) it->vel / 127.0f;
                    const float stepW = r.getWidth() / 16.0f;
                    const float x = r.getX() + (float) ((it->beat - b0 + it->ms * msToBeat) / 4.0) * r.getWidth() + (stepW - bw) * 0.5f;
                    auto h = Rectangle<float> (x, r.getBottom() - 2 - (r.getHeight() - 4) * v, bw, (r.getHeight() - 4) * v);
                    if (x < r.getX() - 2 || ! g.clipRegionIntersects (h.getSmallestIntegerContainer())) continue;
                    const Colour c2 = purple.interpolatedWith (lilac, juce::jlimit (0.0f, 1.0f, v * 1.4f - 0.5f)).withAlpha (off ? 0.2f : 0.35f + 0.65f * v);
                    g.setColour (c2);
                    if (voice == HatOpen || voice == HatHalf || voice == Ride) g.drawRoundedRectangle (h.reduced (1), 2.5f, 2.0f);
                    else g.fillRoundedRectangle (h, 2.5f);
                }
            }
            if (pos >= 0 && here && (int) (std::fmod (pos, 64.0) / 4.0) == bar)
            {
                auto area = getLocalBounds().toFloat().withTrimmedTop (30).withTrimmedLeft (labelW);
                const float x = area.getX() + (float) (std::fmod (pos, 4.0) / 4.0) * area.getWidth();
                g.setColour (text.withAlpha (0.85f)); g.fillRect (x, area.getY(), 2.0f, area.getHeight());
            }
            if (! o.p.power())
            {
                auto c = getLocalBounds().toFloat().withTrimmedTop (30).withSizeKeepingCentre (430, 44);
                g.setColour (ink); g.fillRoundedRectangle (c, 8); g.setColour (purple); g.drawRoundedRectangle (c, 8, 1.5f);
                write (g, "Drummer off. Your own MIDI plays straight through.", c, bold (16.0f), text, juce::Justification::centred);
            }
        }
        int brush = -1; int lastStep = -1; int editing = -1;
        void draw (const juce::MouseEvent& e, bool first)
        {
            const int k = juce::jlimit (0, 15, (int) ((e.position.x - labelW) / ((float) getWidth() - labelW) * 16.0f));
            if (k == lastStep) return;
            lastStep = k;
            const int piece = editing;
            o.p.edit ([&] (Slot& s)
            {
                bool& own = piece == PieceKick ? s.ownKick : s.ownSnare; auto& steps = piece == PieceKick ? s.kickSteps : s.snareSteps;
                if (! own) { const auto from = grooveToSteps (s, piece == PieceSnare, 2); std::copy (from.begin(), from.end(), steps.begin()); own = true; if (! std::equal (from.begin(), from.begin() + 16, from.begin() + 16)) s.seqBars = 2; }
                auto& v = steps[(size_t) ((bar % s.seqBars) * 16 + k)];
                if (first)
                {
                    // tap high for an accent, low for a soft hit; tap the same level again to remove it
                    const auto rr = row (piece == PieceSnare ? 4 : 5); const float up = 1.0f - (e.position.y - rr.getY()) / rr.getHeight();
                    const int level = up > 0.62f ? 3 : (up > 0.32f ? 2 : 1);
                    brush = v != 0 && v >= level ? 0 : level;
                }
                v = (uint8_t) brush;
                if (s.seqBars == 1) steps[(size_t) (16 + k)] = v;
            });
            o.refresh();
        }
        void mouseDown (const juce::MouseEvent& e) override
        {
            editing = -1; lastStep = -1;
            if ((o.p.current().ownKick || o.p.current().ownSnare) && loopTag().expanded (6).contains (e.position))
            {
                o.p.edit ([] (Slot& s) { s.seqBars = 3 - s.seqBars; if (s.seqBars == 2) for (int i = 0; i < 16; ++i) { s.kickSteps[(size_t) (16 + i)] = s.kickSteps[(size_t) i]; s.snareSteps[(size_t) (16 + i)] = s.snareSteps[(size_t) i]; } });
                o.refresh(); return;
            }
            if (strip().contains (e.position)) { const int b = juce::jlimit (0, 15, (int) ((e.position.x - strip().getX()) / strip().getWidth() * 16)); pinned = pinned == b ? -1 : b; bar = b; repaint(); return; }
            for (int i = 0; i < 6; ++i)
            {
                if (! row (i).contains (e.position)) continue;
                const int piece = pieceAt (i);
                if (e.position.x < labelW)
                {
                    if (lockArea (i).contains (e.position)) { const int part = partOf (piece); o.p.edit ([part] (Slot& s) { s.locks ^= (uint8_t) (1 << part); }); o.refresh(); return; }
                    if (e.position.x > labelW - 40)
                    {
                        static const int v[] = { 0, 1, 2, 4, 7 }; int out = -1;
                        if (piece < PiecePerc) out = v[piece];
                        else for (int x = 0; x < kExtras && out < 0; ++x) if (o.p.kit().extras[(size_t) x].on && o.p.kit().extras[(size_t) x].note >= 0) out = kBasics + x;
                        if (out >= 0) o.hearDrum (out, 100);
                    }
                    else if (i >= 4 && e.position.y > row (i).getCentreY() && (piece == PieceKick ? o.p.current().ownKick : o.p.current().ownSnare))
                    {
                        const bool clear = e.position.x > 56;
                        o.p.edit ([piece, clear] (Slot& s) { if (clear) (piece == PieceKick ? s.kickSteps : s.snareSteps).fill (0); else (piece == PieceKick ? s.ownKick : s.ownSnare) = false; }); o.refresh();
                    }
                    else { o.p.edit ([piece] (Slot& s) { s.mutes ^= (uint8_t) (1 << piece); }); o.refresh(); }
                }
                else if (i >= 4) { editing = piece; draw (e, true); }
            }
        }
        void mouseDrag (const juce::MouseEvent& e) override { if (editing >= 0) draw (e, false); }
        void mouseUp (const juce::MouseEvent&) override { editing = -1; }
    } grooveView { *this };

    // ============================================================ name sheet (slots, extra drums, presets)
    struct NameSheet : juce::Component
    {
        Page& o; juce::TextEditor box; Button ok { "Save", Button::Solid }; std::vector<std::unique_ptr<Button>> quick; String title; std::function<void (String)> done;
        explicit NameSheet (Page& pg) : o (pg)
        {
            addAndMakeVisible (box); addAndMakeVisible (ok);
            box.setFont (bold (20.0f)); box.setInputRestrictions (24); box.setJustification (juce::Justification::centredLeft); box.setIndents (12, 0);
            box.setColour (juce::TextEditor::backgroundColourId, ink); box.setColour (juce::TextEditor::textColourId, text); box.setColour (juce::TextEditor::outlineColourId, line);
            box.setColour (juce::TextEditor::focusedOutlineColourId, purple); box.setColour (juce::TextEditor::highlightColourId, deep); box.setColour (juce::CaretComponent::caretColourId, purple);
            ok.onTap = [this] { save(); }; box.onReturnKey = [this] { save(); }; box.onEscapeKey = [this] { close(); };
        }
        void open (String heading, String now, juce::StringArray chips, std::function<void (String)> then, int longest = 24)
        {
            box.setInputRestrictions (longest);
            title = std::move (heading); done = std::move (then); quick.clear();
            for (const auto& c : chips) { quick.push_back (std::make_unique<Button> (c)); addAndMakeVisible (*quick.back()); quick.back()->onTap = [this, c] { box.setText (c); juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<NameSheet> (this)] { if (safe != nullptr) safe->save(); }); }; }
            box.setText (now); setVisible (true); toFront (false); resized(); repaint(); box.selectAll();
            if (chips.isEmpty()) box.grabKeyboardFocus();
        }
        void close() { box.giveAwayKeyboardFocus(); setVisible (false); }
        void save() { const auto n = box.getText().trim(); auto f = done; close(); if (n.isNotEmpty() && f) f (n); }
        Rectangle<int> card() const { return getLocalBounds().withSizeKeepingCentre (juce::jmin (560, getWidth() - 40), quick.empty() ? 98 : 236).withY (juce::jmax (20, getHeight() / 10)); }
        void paint (Graphics& g) override
        {
            g.fillAll (ink.withAlpha (0.8f)); auto c = card().toFloat(); g.setColour (panel); g.fillRoundedRectangle (c, 12); g.setColour (purple); g.drawRoundedRectangle (c, 12, 1.5f);
            heading (g, title, c.reduced (18, 12).removeFromTop (22));
        }
        void resized() override
        {
            auto c = card().reduced (18, 12); c.removeFromTop (28); auto top = c.removeFromTop (44); ok.setBounds (top.removeFromRight (90)); top.removeFromRight (8); box.setBounds (top); c.removeFromTop (12);
            const int w = c.getWidth() / 4, h = c.getHeight() / 3;
            for (int i = 0; i < (int) quick.size(); ++i) quick[(size_t) i]->setBounds (Rectangle<int> (c.getX() + (i % 4) * w, c.getY() + (i / 4) * h, w, h).reduced (3));
        }
        void visibilityChanged() override { o.drag.setVisible (! isVisible()); }      // the native drag view would otherwise sit on top
        void mouseDown (const juce::MouseEvent& e) override { if (! card().contains (e.getPosition())) close(); }
    } sheet { *this };

    // ============================================================ kit map
    struct KitMap : juce::Component
    {
        Page& o; int sel = 0; bool learn = false, picking = false;        // sel: 0-8 the kit, 9-16 your extras
        Button hear { "Hear it" }, next { "Next drum", Button::Solid }, learnBtn { "Learn from MIDI in" }, done { "Done", Button::Solid };
        Button nameIt { "Rename" }, plays { "What it plays" }, onOff { "On" };
        PresetList list; Button load { "Load", Button::Solid }, saveNew { "Save new" }, update { "Update" }, remove { "Delete" };
        Stepper channel { "MIDI channel out" }, base { "Slot keys start at" };
        Choice names { "Middle C is called", { "C3", "C4" } }, mode { "Slots play", { "In a loop", "While key held" } }, sw { "Live key presses switch", { "On the bar", "Instantly" } };
        Knob lo { "Softest", 0.0f }, hi { "Loudest", 1.0f }; TrimBar trim; std::vector<std::pair<int, int>> hits;     // hits still to sound: ticks to go, velocity
        static constexpr const char* builtIn[2] = { "General MIDI", "Pads from C1" };

        explicit KitMap (Page& pg) : o (pg)
        {
            setTitle ("Kit map");
            for (auto* c : std::initializer_list<Component*> { &hear, &next, &learnBtn, &done, &nameIt, &plays, &onOff, &list, &load, &saveNew, &update, &remove, &channel, &base, &names, &mode, &sw, &lo, &hi, &trim }) addAndMakeVisible (c);
            auto& pl = o.p.player;
            hear.onTap = [this] { hits = { { 0, 34 }, { 11, 74 }, { 22, 114 } }; };      // soft, medium, hard: what the trim is for
            trim.onChange = [this] (int v) { const int i = sel; o.p.editKit ([i, v] (Kit& k) { if (i < kBasics) k.trims[(size_t) i] = v; else k.extras[(size_t) (i - kBasics)].trim = v; }); repaint(); };
            next.onTap = [this] { choose ((sel + 1) % (isExtra() || sel < kBasics - 1 || kitHasExtras() ? lastUsed() + 1 : kBasics)); };
            learnBtn.onTap = [this] { learn = ! learn; o.p.player.learning = learn; o.p.player.lastNoteIn = -1; learnBtn.set (learn); repaint(); };
            done.onTap = [this] { o.showMap (false); };
            nameIt.onTap = [this] { askName(); };
            plays.onTap = [this] { picking = ! picking; plays.set (picking); repaint(); };
            onOff.onTap = [this] { toggle (sel - kBasics); };

            list.fixed = 2;
            list.onSelect = [this] { armed = false; refreshButtons(); }; list.onOpen = [this] { load.onTap(); };
            load.onTap = [this]
            {
                const auto n = list.chosen(); if (n.isEmpty()) return;
                if (list.index < 2) { const bool pads = list.index == 1; o.p.editKit ([pads] (Kit& k) { k.notes = Kit().notes; k.trims.fill (0); if (pads) for (int i = 0; i < kBasics; ++i) k.notes[(size_t) i] = 36 + i; }); o.p.kitPresetName = n; }
                else if (! o.p.loadKit (n)) o.toast ("Couldn't open that kit map.");
                refresh();
            };
            saveNew.onTap = [this] { o.sheet.open ("NAME THIS KIT MAP", {}, {}, [this] (String n) { n = o.unused (n, list.items); o.toast (o.p.saveKit (n) ? "Kit map saved." : "Couldn't save here."); refresh(); }); };
            update.onTap = [this] { if (list.index >= 2) { o.toast (o.p.saveKit (list.chosen()) ? "Kit map updated." : "Couldn't save here."); refresh(); } };
            remove.onTap = [this] { if (list.index < 2) return; if (! armed) { armed = true; refreshButtons(); return; } armed = false; o.p.kitPresets.remove (list.chosen()); list.index = -1; refresh(); };

            channel.onStep = [this] (int d) { o.p.editKit ([d] (Kit& k) { k.channel = juce::jlimit (1, 16, k.channel + d); }); refresh(); };
            base.onStep = [this, &pl] (int d) { pl.baseNote = juce::jlimit (0, 127 - Player::kStopOffset, pl.baseNote + d * 12); o.p.globalsChanged(); refresh(); o.refresh(); };
            names.onPick = [this] (int i) { o.p.noteNamesC3 = i == 0; o.p.globalsChanged(); refresh(); o.refresh(); };
            mode.onPick = [this, &pl] (int i) { pl.mode = i; o.p.globalsChanged(); o.refresh(); };
            sw.onPick = [this, &pl] (int i) { pl.switchOnBar = i == 0; o.p.globalsChanged(); };
            lo.show = hi.show = [] (float v) { return String (1 + juce::roundToInt (v * 126)); };
            lo.onChange = [this] (float v) { o.p.editKit ([v] (Kit& k) { k.velMin = juce::jlimit (1, k.velMax - 10, 1 + juce::roundToInt (v * 126)); }); };
            hi.onChange = [this] (float v) { o.p.editKit ([v] (Kit& k) { k.velMax = juce::jlimit (k.velMin + 10, 127, 1 + juce::roundToInt (v * 126)); }); };
        }

        bool armed = false;
        bool isExtra() const { return sel >= kBasics; }
        const Extra& extra() const { return o.p.kit().extras[(size_t) (sel - kBasics)]; }
        bool kitHasExtras() const { return lastUsed() >= kBasics; }
        int lastUsed() const { int n = kBasics - 1; for (int i = 0; i < kExtras; ++i) if (! o.p.kit().extras[(size_t) i].name.empty()) n = kBasics + i; return n; }
        int note() const { return isExtra() ? extra().note : o.p.kit().notes[(size_t) sel]; }
        String drumName (int i) const { return i < kBasics ? String (basicName (i)) : utf (o.p.kit().extras[(size_t) (i - kBasics)].name); }
        int trimNow() const { return isExtra() ? extra().trim : o.p.kit().trims[(size_t) sel]; }
        void audition (int n) { if (n >= 0) o.p.player.auditionNote = n + 128 * finalVelocity (viewOf (o.p.kit()), sel, 100); }
        void choose (int i) { sel = i; picking = false; plays.set (false); audition (note()); refresh(); resized(); }
        void toggle (int e) { o.p.editKit ([e] (Kit& k) { auto& x = k.extras[(size_t) e]; x.on = ! x.on; }); refresh(); o.grooveView.repaint(); }
        void askName()
        {
            const int e = sel - kBasics;
            o.sheet.open ("NAME THIS DRUM", utf (extra().name), { "Clap", "Side Stick", "Rimshot", "Tambourine", "Shaker", "Cowbell", "China", "Splash", "Crash 2", "Ride Bell", "Low Tom", "Foot Hat" }, [this, e] (String n)
            {
                const bool fresh = o.p.kit().extras[(size_t) e].name.empty();
                o.p.editKit ([&] (Kit& k) { auto& x = k.extras[(size_t) e]; x.name = n.toStdString(); if (fresh) { x.on = true; x.role = guessRole (x.name); } });
                sel = kBasics + e; picking = fresh && extra().role == 0; plays.set (picking);
                refresh(); resized();
            });
        }
        void refreshButtons()
        {
            const bool mine = list.index >= 2;
            load.setEnabled (list.index >= 0); update.setEnabled (mine); remove.setEnabled (mine); remove.set (armed, armed ? "Tap to delete" : "Delete");
            for (auto* b : { &load, &update, &remove }) b->repaint();
        }
        void refresh()
        {
            auto& pl = o.p.player; const auto& k = o.p.kit();
            juce::StringArray all { builtIn[0], builtIn[1] }; all.addArray (o.p.kitPresets.names()); list.set (all, o.p.kitPresetName);
            channel.set (String (k.channel)); base.set (noteName (pl.baseNote, o.p.noteNamesC3) + "  to  " + noteName (pl.baseNote + kNumSlots - 1, o.p.noteNamesC3));
            names.set (o.p.noteNamesC3 ? 0 : 1); mode.set (pl.mode); sw.set (pl.switchOnBar ? 0 : 1);
            lo.set ((float) (k.velMin - 1) / 126.0f); hi.set ((float) (k.velMax - 1) / 126.0f);
            for (auto* b : { &nameIt, &plays, &onOff }) b->setVisible (isExtra());
            if (isExtra()) { nameIt.set (false, extra().name.empty() ? "Name it" : "Rename"); onOff.set (extra().on, extra().on ? "On" : "Off"); }
            trim.set (trimNow(), drumName (sel)); trim.setAlpha (isExtra() && extra().name.empty() ? 0.35f : 1.0f);
            refreshButtons(); repaint();
        }
        void tick()
        {
            for (size_t i = 0; i < hits.size();) { if (hits[i].first-- > 0) { ++i; continue; } o.hearDrum (sel, hits[i].second); hits.erase (hits.begin() + (int) i); }
            const int n = o.p.player.lastNoteIn.exchange (-1); if (n >= 0 && learn && isVisible()) assign (n);
        }
        void assign (int n)
        {
            const int i = sel;
            o.p.editKit ([i, n] (Kit& k) { if (i < kBasics) k.notes[(size_t) i] = n; else { auto& x = k.extras[(size_t) (i - kBasics)]; x.note = n; if (! x.name.empty()) x.on = true; } });
            refresh(); o.grooveView.repaint();
        }

        Rectangle<float> drums, pads, sideHead; int padCols = 8, padRows = 8;
        static constexpr int firstPad = 24;
        void resized() override
        {
            auto r = getLocalBounds().toFloat().reduced (14, 10); r.removeFromTop (46);
            const bool low = r.getHeight() < 440.0f;
            auto side = r.removeFromRight (low ? 600.0f : juce::jmin (276.0f, r.getWidth() * 0.32f)).toNearestInt(); r.removeFromRight (16);
            drums = r.removeFromLeft (r.getWidth() * (low ? 0.48f : 0.49f)); r.removeFromLeft (14);
            auto row = [] (Rectangle<int> f, std::initializer_list<Component*> cs) { const int n = (int) cs.size(), w = (f.getWidth() + 6) / n; for (auto* c : cs) { c->setBounds (f.removeFromLeft (w - 6)); f.removeFromLeft (6); } };
            const float bh = low ? 32.0f : 40.0f;
            row (r.removeFromBottom (bh).toNearestInt(), { &hear, &next, &learnBtn }); r.removeFromBottom (6);
            if (isExtra()) { row (r.removeFromBottom (bh).toNearestInt(), { &nameIt, &plays, &onOff }); r.removeFromBottom (6); }
            trim.setBounds (r.removeFromBottom (low ? 28.0f : 36.0f).toNearestInt()); r.removeFromBottom (6);
            pads = r;
            done.setBounds (getWidth() - 14 - 90, 8, 90, 36);

            auto presets = low ? side.removeFromLeft (216) : side.removeFromTop (side.getHeight() * 40 / 100);
            if (low) side.removeFromLeft (14); else side.removeFromTop (8);
            sideHead = presets.removeFromTop (22).toFloat();
            const int ph = low ? 28 : 32;
            row (presets.removeFromBottom (ph), { &update, &remove }); presets.removeFromBottom (5); row (presets.removeFromBottom (ph), { &load, &saveNew }); presets.removeFromBottom (5);
            list.setBounds (presets);

            Component* six[] = { &channel, &base, &names, &mode, &sw };
            if (low)
            {
                const int h = side.getHeight() / 3, w = side.getWidth() / 2;
                for (int i = 0; i < 5; ++i) six[i]->setBounds (Rectangle<int> (side.getX() + (i % 2) * w, side.getY() + (i / 2) * h, w - 8, juce::jmin (h - 8, 56)));
                auto k = Rectangle<int> (side.getX() + w, side.getY() + 2 * h, w - 8, h); lo.setBounds (k.removeFromLeft (k.getWidth() / 2)); hi.setBounds (k);
            }
            else
            {
                const int knob = juce::jlimit (0, 78, side.getHeight() - 5 * 48), h = (side.getHeight() - knob) / 5;
                for (auto* c : six) c->setBounds (side.removeFromTop (h).withTrimmedBottom (6));
                lo.setBounds (side.removeFromLeft (side.getWidth() / 2)); hi.setBounds (side);
            }
        }
        Rectangle<float> drumCell (int i) const
        {
            auto r = drums; r.removeFromTop (22);
            const float h = r.getHeight() / 9.0f, w = r.getWidth() / 2.0f;
            return Rectangle<float> (r.getX() + (i < kBasics ? 0.0f : w), r.getY() + (float) (i < kBasics ? i : i - kBasics) * h, w, h).reduced (2);
        }
        Rectangle<float> padCell (int i) const { const float w = pads.getWidth() / (float) padCols, h = pads.getHeight() / (float) padRows; return Rectangle<float> (pads.getX() + (float) (i % padCols) * w, pads.getBottom() - (float) (i / padCols + 1) * h, w, h).reduced (2); }
        Rectangle<float> roleCell (int i) const { const float w = pads.getWidth() / 2.0f, h = pads.getHeight() / 10.0f; return Rectangle<float> (pads.getX() + (float) (i / 10) * w, pads.getY() + (float) (i % 10) * h, w, h).reduced (2); }
        String instruction() const
        {
            const auto n = drumName (sel).toLowerCase();
            if (isExtra() && extra().name.empty()) return "This one is free. Name it to add another drum.";
            if (picking) return "What should the drummer play on your " + n + "?";
            if (learn) return "Listening: hit the " + n + " on your sampler, keyboard or pads.";
            return "Tap pads until you hear the " + n + ". The last one you tap is kept.";
        }
        void paint (Graphics& g) override
        {
            g.setColour (panel); g.fillRoundedRectangle (getLocalBounds().toFloat(), 10); g.setColour (line); g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), 10, 1);
            write (g, "KIT MAP", { 14, 6, 120, 40 }, poster (30.0f), lilac);
            write (g, instruction(), { 128, 8, (float) getWidth() - 240, 40 }, body (17.0f), learn ? amber : text);
            heading (g, "KIT MAPS", sideHead);
            auto heads = drums.withHeight (20); heading (g, "YOUR KIT", heads); heading (g, "EXTRAS", heads.withTrimmedLeft (drums.getWidth() * 0.5f + 2));
            const auto& k = o.p.kit();
            for (int i = 0; i < kOutputs; ++i)
            {
                auto r = drumCell (i); const bool on = i == sel; const bool ex = i >= kBasics; const Extra* x = ex ? &k.extras[(size_t) (i - kBasics)] : nullptr;
                const bool free = ex && x->name.empty(), live = ! ex || x->on;
                g.setColour (on ? purple : raised.withAlpha (free ? 0.5f : 1.0f)); g.fillRoundedRectangle (r, 5);
                auto t = r.reduced (10, 0);
                if (free) { write (g, "+  Add a drum", t, body (14.0f), on ? ink : dim); continue; }
                if (ex)     // on/off switch
                {
                    auto s = Rectangle<float> (32, 18).withCentre ({ t.getRight() - 14, r.getCentreY() });
                    g.setColour (on ? ink.withAlpha (0.35f) : (live ? purple : line)); g.fillRoundedRectangle (s, 9);
                    g.setColour (live ? (on ? lilac : ink) : muted); g.fillEllipse (Rectangle<float> (13, 13).withCentre ({ live ? s.getRight() - 9 : s.getX() + 9, s.getCentreY() }));
                    t.removeFromRight (38);
                }
                const int n = ex ? x->note : k.notes[(size_t) i];
                write (g, n >= 0 ? noteName (n, o.p.noteNamesC3) : String ("no pad"), t.removeFromRight (n >= 0 ? 34 : 48), body (14.0f), on ? ink : (n >= 0 ? muted : amber), juce::Justification::centredRight);
                if (const int tr = ex ? x->trim : k.trims[(size_t) i]; tr != 0) write (g, (tr > 0 ? "+" : "") + String (tr), t.removeFromRight (28), bold (12.5f), on ? ink : amber, juce::Justification::centredRight);
                const Colour c = on ? ink : (live ? text : dim);
                if (ex && r.getHeight() > 38) { auto up = t.removeFromTop (t.getHeight() * 0.54f); write (g, drumName (i), up.withTrimmedTop (4), bold (15.0f), c); write (g, roles()[(size_t) x->role].name, t.withTrimmedBottom (4), body (12.5f), on ? ink.withAlpha (0.75f) : (x->role ? muted : amber)); }
                else write (g, drumName (i), t, bold (15.0f), c);
            }
            if (picking && isExtra())
            {
                for (int i = 1; i < (int) roles().size(); ++i)
                {
                    auto r = roleCell (i - 1); const bool on = extra().role == i;
                    g.setColour (on ? purple : raised); g.fillRoundedRectangle (r, 5); write (g, roles()[(size_t) i].name, r.reduced (10, 0), bold (14.0f), on ? ink : text);
                }
                return;
            }
            for (int i = 0; i < padCols * padRows; ++i)
            {
                const int n = firstPad + i; auto r = padCell (i); juce::StringArray who;
                for (int v = 0; v < kOutputs; ++v) if (v < kBasics ? k.notes[(size_t) v] == n : (k.extras[(size_t) (v - kBasics)].on && k.extras[(size_t) (v - kBasics)].note == n)) who.add (drumName (v));
                const bool on = n == note();
                g.setColour (on ? purple : (who.isEmpty() ? raised.darker (0.25f) : deep)); g.fillRoundedRectangle (r, 5);
                auto t = r.reduced (4, 3);
                write (g, noteName (n, o.p.noteNamesC3), t.removeFromTop (t.getHeight() * 0.48f), bold (13.0f), on ? ink : (who.isEmpty() ? muted : lilac));
                if (! who.isEmpty()) { g.setColour (on ? ink : text); g.setFont (body (11.0f)); g.drawFittedText (who.size() > 1 ? who[0] + " +" + String (who.size() - 1) : who[0], t.toNearestInt(), juce::Justification::centredLeft, 1, 0.75f); }
            }
        }
        void mouseDown (const juce::MouseEvent& e) override
        {
            for (int i = 0; i < kOutputs; ++i) if (drumCell (i).contains (e.position))
            {
                const bool ex = i >= kBasics;
                if (ex && ! o.p.kit().extras[(size_t) (i - kBasics)].name.empty() && e.position.x > drumCell (i).getRight() - 48) { sel = i; toggle (i - kBasics); resized(); return; }
                choose (i);
                if (ex && extra().name.empty()) askName();
                return;
            }
            if (picking && isExtra())
            {
                for (int i = 1; i < (int) roles().size(); ++i) if (roleCell (i - 1).contains (e.position))
                { const int s = sel - kBasics; o.p.editKit ([s, i] (Kit& k) { k.extras[(size_t) s].role = i; }); picking = false; plays.set (false); refresh(); o.grooveView.repaint(); return; }
                return;
            }
            for (int i = 0; i < padCols * padRows; ++i) if (padCell (i).contains (e.position)) { audition (firstPad + i); if (! isExtra() || ! extra().name.empty()) assign (firstPad + i); return; }
        }
    } kitMap { *this };

    // ============================================================ whole set-ups
    struct Setups : juce::Component
    {
        Page& o; PresetList list; bool armed = false; juce::ValueTree before;
        Button load { "Load", Button::Solid }, saveNew { "Save current as new", Button::Solid }, update { "Update with current" }, rename { "Rename" }, remove { "Delete" }, undo { "Undo last load" }, fresh { "Start fresh" }, done { "Done", Button::Solid };
        Choice what { "Loading a preset changes", { "Everything", "All but the kit map" } };
        explicit Setups (Page& pg) : o (pg)
        {
            setTitle ("Presets");
            for (auto* c : std::initializer_list<Component*> { &list, &load, &saveNew, &update, &rename, &remove, &undo, &fresh, &done, &what }) addAndMakeVisible (c);
            list.empty = "No presets yet. Save the current set-up and it will be here in every project.";
            list.onSelect = [this] { armed = false; buttons(); }; list.onOpen = [this] { load.onTap(); };
            load.onTap = [this] { if (list.index < 0) return; keep(); if (o.p.loadSetup (list.chosen(), what.index == 0)) o.toast (list.chosen() + " loaded."); else o.toast ("Couldn't open that preset."); o.refresh(); refresh(); };
            saveNew.onTap = [this] { o.sheet.open ("NAME THIS PRESET", {}, {}, [this] (String n) { n = o.unused (n, list.items); o.toast (o.p.saveSetup (n) ? "Preset saved." : "Couldn't save here."); o.refresh(); refresh(); }); };
            update.onTap = [this] { if (list.index >= 0) o.toast (o.p.saveSetup (list.chosen()) ? "Preset updated." : "Couldn't save here."); refresh(); };
            rename.onTap = [this] { const auto from = list.chosen(); if (from.isEmpty()) return; o.sheet.open ("RENAME THIS PRESET", from, {}, [this, from] (String n) { if (! o.p.setups.rename (from, n)) o.toast ("That name is taken."); else if (o.p.setupName == from) o.p.setupName = n; o.refresh(); refresh(); }); };
            remove.onTap = [this] { if (list.index < 0) return; if (! armed) { armed = true; buttons(); return; } armed = false; o.p.setups.remove (list.chosen()); list.index = -1; refresh(); };
            undo.onTap = [this] { if (before.isValid()) { auto t = before; before = {}; o.p.bringBack (t); o.refresh(); refresh(); } };
            fresh.onTap = [this] { keep(); o.p.startFresh(); o.refresh(); refresh(); o.toast ("Back to the factory slots. Undo last load brings yours back."); };
            done.onTap = [this] { o.showSetups (false); };
        }
        void keep() { before = o.p.snapshot(); }
        void buttons()
        {
            const bool any = list.index >= 0;
            for (auto* b : { &load, &update, &rename, &remove }) { b->setEnabled (any); b->repaint(); }
            remove.set (armed, armed ? "Tap again to delete" : "Delete"); undo.setEnabled (before.isValid()); undo.repaint();
        }
        void refresh() { list.set (o.p.setups.names(), o.p.setupName); buttons(); repaint(); }
        void resized() override
        {
            auto r = getLocalBounds().reduced (14, 10); r.removeFromTop (46); done.setBounds (getWidth() - 104, 8, 90, 36);
            auto side = r.removeFromRight (juce::jmin (330, r.getWidth() * 42 / 100)); r.removeFromRight (16); list.setBounds (r);
            const int h = juce::jlimit (28, 44, (side.getHeight() - 60) / 8 - 6);
            for (auto* c : std::initializer_list<Component*> { &saveNew, &load }) { c->setBounds (side.removeFromTop (h)); side.removeFromTop (6); }
            what.setBounds (side.removeFromTop (h + 17)); side.removeFromTop (juce::jmin (16, h / 3));
            auto pair = [&] (Button& a, Button& b) { auto l = side.removeFromTop (h); side.removeFromTop (6); a.setBounds (l.removeFromLeft (l.getWidth() / 2 - 3)); l.removeFromLeft (6); b.setBounds (l); };
            update.setBounds (side.removeFromTop (h)); side.removeFromTop (6); pair (rename, remove); pair (undo, fresh);
        }
        void paint (Graphics& g) override
        {
            g.setColour (panel); g.fillRoundedRectangle (getLocalBounds().toFloat(), 10); g.setColour (line); g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), 10, 1);
            write (g, "PRESETS", { 14, 6, 120, 40 }, poster (30.0f), lilac);
            write (g, "A preset is everything: all 20 slots, the song, your kick and snare, and the kit map.", { 126, 8, (float) getWidth() - 240, 40 }, body (16.0f), text);
        }
    } presetsView { *this };

    // ============================================================ song builder
    struct SongPage : juce::Component
    {
        Page& o; int sel = 0, playing = -1; double at = -1; int grabbed = -1, dropAt = -1; juce::Point<float> finger; bool moving = false;
        Button done { "Done", Button::Solid }, earlier { "Earlier" }, later { "Later" }, copy { "Duplicate" }, remove { "Remove" }, suggest { "Suggest" }, clear { "Clear" }, undo { "Undo" }, follow { "" };
        Choice quick { "", { "2", "4", "8", "12", "16", "32" } }, lead { "Into the next part", { "Auto", "Build", "Fill", "Ease", "Stop", "None" } }, ending { "Ending", { "None", "One hit", "Big finish" } };
        Stepper bars { "Length" }, start { "Song starts at bar" };
        static constexpr int quickBars[6] = { 2, 4, 8, 12, 16, 32 };

        explicit SongPage (Page& pg) : o (pg)
        {
            setTitle ("Song");
            for (auto* c : std::initializer_list<Component*> { &done, &earlier, &later, &copy, &remove, &suggest, &clear, &undo, &follow, &quick, &lead, &ending, &bars, &start }) addAndMakeVisible (c);
            done.onTap = [this] { o.showSong (false); };
            quick.onPick = [this] (int i) { setBars (quickBars[i]); }; bars.onStep = [this] (int d) { if (has()) setBars (song().sections[(size_t) sel].bars + d); };
            lead.onPick = [this] (int i) { if (has()) change ([this, i] (Song& s) { s.sections[(size_t) sel].lead = (Lead) i; }); };
            ending.onPick = [this] (int i) { change ([i] (Song& s) { s.ending = (Ending) i; }); };
            start.onStep = [this] (int d) { change ([d] (Song& s) { s.startBar = juce::jlimit (1, 999, s.startBar + d); }); };
            earlier.onTap = [this] { if (sel > 0) move (sel, sel - 1); }; later.onTap = [this] { if (sel + 1 < size()) move (sel, sel + 2); };
            copy.onTap = [this] { if (has() && room()) { change ([this] (Song& s) { s.sections.insert (s.sections.begin() + sel + 1, s.sections[(size_t) sel]); }); ++sel; refresh(); } };
            remove.onTap = [this] { if (has()) { change ([this] (Song& s) { s.sections.erase (s.sections.begin() + sel); }); sel = juce::jlimit (0, juce::jmax (0, size() - 1), sel); refresh(); } };
            suggest.onTap = [this] { change ([this] (Song& s) { const int b = s.startBar; s = suggestSong (o.p.allSlots()); s.startBar = b; }); sel = 0; refresh(); };
            clear.onTap = [this] { if (size() > 0) change ([] (Song& s) { s.sections.clear(); }); sel = 0; refresh(); };
            undo.onTap = [this] { o.p.undoSong(); sel = juce::jlimit (0, juce::jmax (0, size() - 1), sel); refresh(); };
            follow.onTap = [this] { o.p.player.songOn = ! o.p.player.songOn; o.p.globalsChanged(); refresh(); };
        }
        const Song& song() const { return o.p.song(); }
        int size() const { return (int) song().sections.size(); }
        bool has() const { return juce::isPositiveAndBelow (sel, size()); }
        bool room() { if (size() < Song::kMaxSections) return true; o.toast ("That's the longest song DRM3R can hold."); return false; }
        template <typename F> void change (F&& f) { o.p.editSong (std::forward<F> (f)); refresh(); }
        void setBars (int n) { if (has()) change ([this, n] (Song& s) { s.sections[(size_t) sel].bars = juce::jlimit (1, Song::kMaxBars, n); }); }
        void add (int slot)
        {
            if (! room()) return;
            const int where = has() && size() > 0 && sel < size() - 1 ? sel + 1 : size();
            change ([where, slot] (Song& s) { s.sections.insert (s.sections.begin() + where, { slot, 8, Lead::Auto }); });
            sel = where; refresh();
        }
        void move (int from, int before)        // `before`: the gap it is dropped into
        {
            const int to = before > from ? before - 1 : before; if (to == from) { repaint(); return; }
            change ([from, to] (Song& s) { const auto x = s.sections[(size_t) from]; s.sections.erase (s.sections.begin() + from); s.sections.insert (s.sections.begin() + to, x); });
            sel = to; refresh();
        }
        double beatOf (int i) const { int b = 0; for (int k = 0; k < i && k < size(); ++k) b += song().sections[(size_t) k].bars; return b * 4.0; }
        String length() const
        {
            const int n = song().bars(), secs = juce::roundToInt (n * 240.0 / o.p.hostBpm);
            return String (n) + (n == 1 ? " bar, " : " bars, ") + String (secs / 60) + ":" + String (secs % 60).paddedLeft ('0', 2) + " at " + String (juce::roundToInt (o.p.hostBpm.load())) + " BPM";
        }
        void refresh()
        {
            const bool any = has();
            for (auto* c : std::initializer_list<Component*> { &quick, &lead, &bars, &earlier, &later, &copy, &remove }) c->setEnabled (any);
            for (auto* c : std::initializer_list<Component*> { &quick, &lead, &bars }) c->setAlpha (any ? 1.0f : 0.35f);
            if (any)
            {
                const auto& x = song().sections[(size_t) sel]; int q = -1; for (int i = 0; i < 6; ++i) if (quickBars[i] == x.bars) q = i;
                quick.set (q); bars.set (String (x.bars) + (x.bars == 1 ? " bar" : " bars")); lead.set ((int) x.lead);
                const String was = lead.title; const String into = sel + 1 < size() ? "Into the next part" : "Into the ending"; lead.title = x.lead == Lead::Auto ? into + " (auto: " + leadName (resolveLead (song(), sel, o.p.allSlots())) + ")" : into; if (was != lead.title) lead.repaint();
            }
            earlier.setEnabled (any && sel > 0); later.setEnabled (any && sel + 1 < size()); undo.setEnabled (o.p.canUndoSong()); clear.setEnabled (size() > 0);
            ending.set ((int) song().ending); start.set (String (song().startBar));
            follow.set (o.p.player.songOn, o.p.player.songOn ? "Playing with your project" : "Play with my project");
            for (auto* b : { &earlier, &later, &copy, &remove, &undo, &clear }) b->repaint();
            repaint(); o.repaint (o.dragArea.getUnion (o.barsLabel).getUnion (o.barsPick.getBounds()));
        }
        static String leadName (Lead l) { static const char* const n[] = { "auto", "builds up", "fill", "eases off", "stops", "straight in" }; return n[(int) l]; }
        void tick()
        {
            if (! isVisible()) return;
            const double now = o.p.player.songPosition; int p = -1;
            if (now >= 0) { double b = 0; for (int i = 0; i < size(); ++i) { const double e = b + song().sections[(size_t) i].bars * 4.0; if (now >= b - 1e-6 && now < e) p = i; b = e; } }
            if (p != playing || std::abs (now - at) > 0.24)
            {
                const int old = playing; playing = p; at = now;
                for (int i : { old, p }) if (juce::isPositiveAndBelow (i, size())) repaint (card (i).expanded (2).toNearestInt());
                repaint (overview.toNearestInt());
            }
        }

        Rectangle<float> overview, area, partHead, songHead;
        void resized() override
        {
            auto r = getLocalBounds().toFloat().reduced (14, 10); r.removeFromTop (46); done.setBounds (getWidth() - 104, 8, 90, 36);
            const bool tall = getHeight() > getWidth(), low = r.getHeight() < 440.0f;
            auto side = (tall ? r.removeFromBottom (330.0f) : r.removeFromRight (low ? 640.0f : 300.0f)).toNearestInt();
            if (tall) r.removeFromBottom (12); else r.removeFromRight (16);
            overview = r.removeFromTop (low ? 24.0f : 34.0f); r.removeFromTop (8); area = r;

            const bool two = tall || low; auto a = side, b = side;
            if (two) { a = side.removeFromLeft (side.getWidth() / 2 - 9); side.removeFromLeft (18); b = side; }
            const int h = two ? juce::jlimit (28, 36, (a.getHeight() - 24 - 34 - 5 * 6) / 5) : juce::jlimit (28, 36, (a.getHeight() - 48 - 14 - 68 - 9 * 6) / 9);
            auto next = [h] (Rectangle<int>& c, int extra = 0) { auto x = c.removeFromTop (h + extra); c.removeFromTop (6); return x; };
            auto split = [] (Rectangle<int> x, std::initializer_list<Button*> bs) { const int n = (int) bs.size(), w = (x.getWidth() + 6) / n; for (auto* c : bs) { c->setBounds (x.removeFromLeft (w - 6)); x.removeFromLeft (6); } };
            partHead = a.removeFromTop (24).toFloat();
            bars.setBounds (next (a, 17)); quick.setBounds (next (a)); lead.setBounds (next (a, 17)); split (next (a), { &earlier, &later }); split (next (a), { &copy, &remove });
            if (! two) { b = a; b.removeFromTop (8); }
            songHead = b.removeFromTop (24).toFloat();
            follow.setBounds (next (b)); ending.setBounds (next (b, 17)); start.setBounds (next (b, 17)); split (next (b), { &suggest, &clear, &undo });
        }
        // stretched so the difference between a verse and a chorus is easy to see
        static float energy (const Slot& s) { return juce::jlimit (0.12f, 1.0f, (s.intensity * 0.75f + s.complexity * 0.25f - 0.32f) / 0.52f); }
        int columns() const { return juce::jmax (2, (int) (area.getWidth() / 146.0f)); }
        Rectangle<float> card (int i) const
        {
            const int c = columns(), rows = (size() + c) / c; const float w = area.getWidth() / (float) c, h = juce::jlimit (30.0f, 88.0f, area.getHeight() / (float) juce::jmax (1, rows));
            return Rectangle<float> (area.getX() + (float) (i % c) * w, area.getY() + (float) (i / c) * h, w, h).reduced (3);
        }
        int cardAt (juce::Point<float> q) const { for (int i = 0; i < size(); ++i) if (card (i).expanded (3).contains (q)) return i; return -1; }
        void drawCard (Graphics& g, int i, Rectangle<float> r, bool lifted)
        {
            const auto& x = song().sections[(size_t) i]; const auto& s = o.p.slot (x.slot); const bool on = i == sel;
            g.setColour (on ? deep : raised); g.fillRoundedRectangle (r, 7);
            if (i == playing)
            {
                juce::Graphics::ScopedSaveState ss (g); juce::Path clip; clip.addRoundedRectangle (r, 7); g.reduceClipRegion (clip);
                g.setColour (purple.withAlpha (0.45f)); g.fillRect (r.withWidth (r.getWidth() * (float) juce::jlimit (0.0, 1.0, (at - beatOf (i)) / (x.bars * 4.0))));
            }
            // how much energy this part has, as a bar down the side
            const float e = energy (s); auto meter = r.reduced (6, 7).withWidth (4);
            g.setColour (line); g.fillRoundedRectangle (meter, 2); g.setColour (purple.interpolatedWith (lilac, e)); g.fillRoundedRectangle (meter.withTop (meter.getBottom() - meter.getHeight() * e), 2);
            if (on || lifted) { g.setColour (lifted ? amber : purple); g.drawRoundedRectangle (r.reduced (0.75f), 7, 1.8f); }
            auto t = r.reduced (17, 5).withTrimmedRight (-10); const String len = String (x.bars) + (x.bars == 1 ? " bar" : " bars");
            if (r.getHeight() < 46) { write (g, String (x.bars), t.removeFromRight (24), body (13.0f), muted, juce::Justification::centredRight); write (g, utf (s.name), t, bold (14.0f), text); return; }
            const bool three = r.getHeight() > 66; const float h = t.getHeight() / (three ? 3.0f : 2.0f);
            write (g, utf (s.name), t.removeFromTop (h), bold (15.0f), text);
            write (g, len + ", from " + String (song().startBar + (int) (beatOf (i) / 4.0)), t.removeFromTop (h), body (13.0f), muted);
            if (three) write (g, leadName (resolveLead (song(), i, o.p.allSlots())), t, body (13.0f), lilac.withAlpha (0.8f));
        }
        void paint (Graphics& g) override
        {
            g.setColour (panel); g.fillRoundedRectangle (getLocalBounds().toFloat(), 10); g.setColour (line); g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), 10, 1);
            write (g, "SONG", { 14, 6, 80, 40 }, poster (30.0f), lilac);
            write (g, size() == 0 ? String ("Tap a slot above to add it, or let Suggest build a typical song.") : length() + ".  Tap a slot above to add it. Drag parts to reorder.", { 88, 8, (float) getWidth() - 204, 40 }, body (16.0f), text);
            heading (g, has() ? utf (o.p.slot (song().sections[(size_t) sel].slot).name).toUpperCase() : String ("NO PART SELECTED"), partHead); heading (g, "WHOLE SONG", songHead);

            g.setColour (ink); g.fillRoundedRectangle (overview, 6);
            const double all = song().bars() * 4.0;
            if (all > 0)
            {
                for (int i = 0; i < size(); ++i)        // the shape of the song: width is time, height is energy
                {
                    const auto& x = song().sections[(size_t) i]; const auto& s = o.p.slot (x.slot); const float e = energy (s);
                    auto b = Rectangle<float> (overview.getX() + overview.getWidth() * (float) (beatOf (i) / all), overview.getY(), overview.getWidth() * (float) (x.bars * 4.0 / all), overview.getHeight()).reduced (1, 3);
                    g.setColour (i == sel ? purple : purple.withAlpha (0.42f)); g.fillRoundedRectangle (b.withTop (b.getBottom() - b.getHeight() * e), 2.5f);
                }
                if (at >= 0) { g.setColour (text); g.fillRect (overview.getX() + overview.getWidth() * (float) (at / all), overview.getY(), 2.0f, overview.getHeight()); }
            }
            for (int i = 0; i < size(); ++i) { if (moving && i == grabbed) { g.setColour (line); g.drawRoundedRectangle (card (i).reduced (1), 7, 1); } else drawCard (g, i, card (i), false); }
            if (! moving && size() < Song::kMaxSections) { auto r = card (size()); g.setColour (line); g.drawRoundedRectangle (r.reduced (1), 7, 1.2f); write (g, "+  tap a slot", r, body (13.5f), dim, juce::Justification::centred); }
            if (moving)
            {
                if (dropAt >= 0) { const auto r = card (dropAt); g.setColour (amber); g.fillRoundedRectangle (r.getX() - 5, r.getY(), 4, r.getHeight(), 2); }
                drawCard (g, grabbed, card (grabbed).withCentre (finger), true);
            }
        }
        void mouseDown (const juce::MouseEvent& e) override
        {
            moving = false; grabbed = cardAt (e.position);
            if (grabbed >= 0) { sel = grabbed; refresh(); }
            else if (overview.contains (e.position) && size() > 0)
            {
                const double beat = (e.position.x - overview.getX()) / overview.getWidth() * song().bars() * 4.0;
                for (int i = 0; i < size(); ++i) if (beat >= beatOf (i)) sel = i;
                refresh(); jump();
            }
        }
        void jump() { o.p.player.previewSeek = beatOf (sel); }          // only does something while Preview runs
        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (grabbed < 0 || (! moving && e.getDistanceFromDragStart() < 12)) return;
            moving = true; finger = e.position; float best = 1.0e9f;
            for (int i = 0; i <= size(); ++i) { const auto r = card (i); const float d = std::abs (r.getX() - finger.x) + 3.0f * std::abs (r.getCentreY() - finger.y); if (d < best) { best = d; dropAt = i; } }
            repaint();
        }
        void mouseUp (const juce::MouseEvent&) override
        {
            const bool was = moving; moving = false;
            if (was && dropAt >= 0) move (grabbed, dropAt); else if (grabbed >= 0) jump();
            grabbed = dropAt = -1;
        }
    } songPage { *this };

    // ============================================================ the rest
    Button power { "" }, play { "Preview" }, fillNow { "Fill" }, mapBtn { "Kit map" }, setupBtn { "Presets" }, songBtn { "Song" }; StarButton star;
    Button nameBtn { "" }, copyBtn { "Copy" }, pasteBtn { "Paste" }, everywhere { "Use in every slot" };
    Button shuffle { "Shuffle", Button::Solid }, back { "Back" };
    Pad pad;
    Knob swing { "Swing", 0.0f }, feel { "Feel", 0.5f, true }, human { "Humanize", 0.5f }, dyn { "Dynamics", 0.5f }, ghosts { "Ghosts", 0.5f }, hats { "Hats", 0.5f, true }, fillSize { "Fill level", 0.6f }, fillBusy { "Fill detail", 0.5f };
    Choice every { "Fill every", { "Off", "2", "4", "8", "16" } }, startAt { "Fill starts on beat", { "Auto", "1", "2", "3", "4" } }, hand { "Leading hand", { "Auto", "Hat", "Open", "Ride", "Crash", "Toms" } },
           time { "Time", { "Half", "Normal", "Double" } }, grid { "Swing on", { "8ths", "16ths" } }, crash { "Crash after fill", { "Off", "On" } }, barsPick { "", { "1", "2", "4", "8", "16" } };
    MidiDrag drag; bool dragging = false; Rectangle<int> dragArea, logoArea, barsLabel, macroArea;
    String message; int messageTicks = 0;

    explicit Page (Drm3rProcessor& proc) : p (proc)
    {
        for (auto* c : std::initializer_list<Component*> { &slots, &genres, &drummers, &patterns, &grooveView, &power, &play, &fillNow, &mapBtn, &setupBtn, &songBtn, &star, &nameBtn, &copyBtn, &pasteBtn, &everywhere, &shuffle, &back,
                  &pad, &swing, &feel, &human, &dyn, &ghosts, &hats, &fillSize, &fillBusy, &every, &startAt, &hand, &time, &grid, &crash, &barsPick, &drag }) addAndMakeVisible (c);
        addChildComponent (kitMap); addChildComponent (presetsView); addChildComponent (songPage); addChildComponent (sheet);
        nameBtn.size = 18.0f; nameBtn.hint = "Rename"; everywhere.size = 13.5f;

        power.onTap = [this] { p.setPower (! p.power()); refresh(); };
        play.onTap = [this]
        {
            if (! p.player.preview)
            {
                p.player.previewSong = songPage.isVisible() || p.player.songOn;
                p.player.previewFrom = songPage.isVisible() ? songPage.beatOf (songPage.sel) : 0.0;
            }
            p.player.preview = ! p.player.preview;
        };
        songBtn.onTap = [this] { showSong (! songPage.isVisible()); };
        fillNow.onTap = [this] { p.player.requestFill = true; };
        mapBtn.onTap = [this] { showMap (! kitMap.isVisible()); }; setupBtn.onTap = [this] { showSetups (! presetsView.isVisible()); };
        nameBtn.onTap = [this] { startRename(); };
        copyBtn.onTap = [this] { clipboard = p.current(); hasClip = true; pasteBtn.setEnabled (true); pasteBtn.repaint(); };
        pasteBtn.onTap = [this] { if (hasClip) { p.forgetPast(); p.edit ([this] (Slot& s) { const auto n = s.name; s = clipboard; s.name = n; }); refresh(); } };
        pasteBtn.setEnabled (false);
        everywhere.onTap = [this] { const int g = p.current().genre, d = p.current().drummer; for (int i = 0; i < kNumSlots; ++i) if (p.slot (i).genre != g || p.slot (i).drummer != d) p.editSlot (i, [g, d] (Slot& s) { s.genre = g; s.drummer = d; s.take.fill (0); }); refresh(); };
        shuffle.onTap = [this] { if (! p.shuffle()) toast (p.current().locks == 15 ? "Everything is locked. Unlock a part to shuffle it." : "Nothing left to shuffle in the unlocked parts."); refresh(); };
        back.onTap = [this] { p.goBack(); refresh(); };
        star.onTap = [this] { toast (p.toggleStar()); refresh(); };
        pad.onChange = [this] (float x, float y) { p.edit ([x, y] (Slot& s) { s.complexity = x; s.intensity = y; }); grooveView.repaint(); };

        auto bind = [this] (Knob& k, float Slot::* m) { k.onChange = [this, m] (float v) { p.edit ([m, v] (Slot& s) { s.*m = v; }); grooveView.repaint(); }; };
        bind (swing, &Slot::swing); bind (feel, &Slot::feel); bind (human, &Slot::humanize); bind (dyn, &Slot::dynamics); bind (ghosts, &Slot::ghosts); bind (hats, &Slot::hats); bind (fillSize, &Slot::fillIntensity); bind (fillBusy, &Slot::fillComplexity);
        feel.show = [] (float v) { return std::abs (v - 0.5f) < 0.02f ? String ("On") : (v < 0.5f ? "Late" : "Early"); };
        hats.show = [] (float v) { return std::abs (v - 0.5f) < 0.02f ? String ("As is") : (v < 0.5f ? "Tight" : "Open"); };
        every.onPick = [this] (int i) { static const int n[] = { 0, 2, 4, 8, 16 }; p.edit ([i] (Slot& s) { s.fillEvery = n[i]; }); refresh(); };
        startAt.onPick = [this] (int i) { p.edit ([i] (Slot& s) { s.fillStart = i; }); refresh(); };
        hand.onPick = [this] (int i) { p.edit ([i] (Slot& s) { s.hands = (Hands) i; }); refresh(); };
        time.onPick = [this] (int i) { p.edit ([i] (Slot& s) { s.time = (TimeFeel) i; }); refresh(); };
        grid.onPick = [this] (int i) { p.edit ([i] (Slot& s) { s.swing8 = i == 0; }); refresh(); };
        crash.onPick = [this] (int i) { p.edit ([i] (Slot& s) { s.crash = i == 1; }); refresh(); };
        barsPick.onPick = [this] (int i) { p.dragBars = 1 << i; p.globalsChanged(); repaint(); };
        drag.setTitle ("Drag MIDI to track");
        drag.makeFile = [this] { return ! songPage.isVisible() ? p.writeMidi (p.selectedSlot(), p.dragBars) : (songPage.size() > 0 ? p.writeSong() : juce::File()); };
        drag.onActive = [this] (bool d) { dragging = d; repaint (dragArea); };
        refresh();
    }

    ~Page() override { p.player.learning = false; }         // never leave the slot keys switched off behind a closed screen

    void hearDrum (int output, int vel)
    {
        const auto& k = p.kit(); const int note = output < kBasics ? k.notes[(size_t) output] : k.extras[(size_t) (output - kBasics)].note;
        if (note >= 0) p.player.auditionNote = note + 128 * finalVelocity (viewOf (k), output, vel);
    }

    void showMap (bool on)
    {
        if (on) { showSetups (false); showSong (false); }
        else if (kitMap.learn) kitMap.learnBtn.onTap();
        kitMap.setVisible (on); mapBtn.set (on); kitMap.refresh(); if (on) { kitMap.resized(); kitMap.toFront (false); }
    }
    void showSetups (bool on)
    {
        if (on) { showMap (false); showSong (false); }
        presetsView.setVisible (on); setupBtn.set (on); if (on) { presetsView.refresh(); presetsView.toFront (false); }
    }
    void showSong (bool on)
    {
        if (on == songPage.isVisible()) return;
        if (on) { showMap (false); showSetups (false); }
        songPage.setVisible (on); songBtn.set (on); barsPick.setVisible (! on);
        if (on) { songPage.sel = juce::jmax (0, songPage.size() - 1); songPage.refresh(); songPage.toFront (false); }
        repaint();
    }
    void startRename()
    {
        sheet.open ("NAME THIS SLOT", utf (p.current().name), { "Intro", "Verse", "Pre-Chorus", "Chorus", "Post-Chorus", "Bridge", "Breakdown", "Build", "Solo", "Half-Time", "Drop", "Outro" },
                    [this] (String n) { p.edit ([&] (Slot& s) { s.name = n.toStdString(); }); refresh(); });
    }
    // saving as new never overwrites: "Verse kit" becomes "Verse kit 2"
    static String unused (const String& name, const juce::StringArray& taken)
    {
        String n = name;
        for (int i = 2; taken.contains (n, true); ++i) n = name + " " + String (i);
        return n;
    }
    void toast (const String& m) { message = m; messageTicks = 75; repaint(); }

    void refresh()
    {
        const auto& s = p.current();
        const bool on = p.power();
        power.set (on, on ? "Drummer on" : "Drummer off"); fillNow.setEnabled (on); play.setEnabled (on); fillNow.repaint(); play.repaint();
        nameBtn.set (false, noteName (p.player.baseNote + p.selectedSlot(), p.noteNamesC3) + "   " + utf (s.name));
        shuffle.set (false, s.locks != 0 ? "Shuffle the rest" : "Shuffle"); shuffle.size = s.locks != 0 ? 13.5f : 15.0f; shuffle.repaint(); back.setEnabled (p.canGoBack()); back.repaint(); star.set (p.isStarred());
        pad.set (s.complexity, s.intensity);
        swing.set (s.swing); feel.set (s.feel); human.set (s.humanize); dyn.set (s.dynamics); ghosts.set (s.ghosts); hats.set (s.hats); fillSize.set (s.fillIntensity); fillBusy.set (s.fillComplexity);
        every.set (s.fillEvery == 0 ? 0 : (s.fillEvery <= 2 ? 1 : (s.fillEvery <= 4 ? 2 : (s.fillEvery <= 8 ? 3 : 4)))); startAt.set (s.fillStart); hand.set ((int) s.hands); time.set ((int) s.time); grid.set (s.swing8 ? 0 : 1); crash.set (s.crash ? 1 : 0);
        setupBtn.set (presetsView.isVisible(), p.setupName.isEmpty() ? "Presets" : p.setupName);
        barsPick.set (p.dragBars >= 16 ? 4 : (p.dragBars >= 8 ? 3 : (p.dragBars >= 4 ? 2 : (p.dragBars >= 2 ? 1 : 0))));
        patterns.update();
        for (auto* c : std::initializer_list<Component*> { &genres, &drummers, &grooveView, &slots }) c->repaint();
        for (auto* c : std::initializer_list<Component*> { &genres, &drummers, &patterns, &grooveView, &slots, &pad }) c->setAlpha (on ? 1.0f : 0.45f);
        if (kitMap.isVisible()) kitMap.refresh();
        if (presetsView.isVisible()) presetsView.refresh();
        if (songPage.isVisible()) songPage.refresh();
        songBtn.set (songPage.isVisible(), p.player.songOn ? "Song on" : "Song");
        repaint();
    }

    void tick()
    {
        auto& pl = p.player;
        const int playing = pl.playingSlot, queued = pl.queuedSlot; const double pos = pl.position;
        if (playing != slots.playing || queued != slots.queued || (playing >= 0 && std::abs (pos - slots.pos) > 0.12))
        {
            const bool all = playing != slots.playing || queued != slots.queued; slots.playing = playing; slots.queued = queued; slots.pos = pos;
            if (all) slots.repaint(); else slots.repaint (slots.cell (playing).getSmallestIntegerContainer());
        }
        const bool here = playing == p.selectedSlot();
        grooveView.moveHead (here ? pos : -1.0);
        if (grooveView.animate()) grooveView.repaint (0, 28, (int) grooveView.labelW, grooveView.getHeight() - 28);
        play.set (pl.preview, pl.preview ? "Stop" : "Preview");
        play.setAlpha (p.hostPlaying ? 0.4f : 1.0f);
        if (p.power() != power.on) refresh();
        if (messageTicks > 0 && --messageTicks == 0) repaint();
        kitMap.tick();
        songPage.tick();
    }

    void paint (Graphics& g) override
    {
        write (g, "DRM3R", logoArea.toFloat(), poster ((float) logoArea.getHeight() * 1.02f), purple);
        g.setColour (panel); g.fillRoundedRectangle (macroArea.toFloat(), 10.0f);
        auto d = dragArea.toFloat(); g.setColour (dragging ? lilac : purple); g.fillRoundedRectangle (d, 8.0f);
        for (int i = 0; i < 6; ++i) { g.setColour (ink.withAlpha (0.55f)); g.fillEllipse (d.getX() + 14 + (float) (i % 2) * 8, d.getCentreY() - 10 + (float) (i / 2) * 8, 4, 4); }
        auto t = d.withTrimmedLeft (40).withTrimmedRight (12);
        if (d.getWidth() > 330) write (g, "tap to share", t.removeFromRight (78), body (13.5f), ink.withAlpha (0.75f), juce::Justification::centredRight);
        const bool whole = songPage.isVisible();
        write (g, whole ? (songPage.size() > 0 ? String ("Drag the whole song to a track") : String ("Add a slot to start your song")) : "Drag " + utf (p.current().name) + " to a track", t, bold (17.0f), ink);
        if (whole) write (g, String (p.song().bars()) + " bars", barsPick.getBounds().toFloat(), bold (16.0f), lilac, juce::Justification::centredLeft);
        else write (g, p.dragBars == 1 ? "bar" : "bars", barsLabel.toFloat(), body (13.5f), muted);
    }
    void paintOverChildren (Graphics& g) override
    {
        if (messageTicks <= 0) return;
        const float w = juce::GlyphArrangement::getStringWidth (bold (16.0f), message) + 44.0f;
        auto c = Rectangle<float> (w, 42).withCentre ({ (float) getWidth() * 0.5f, (float) getHeight() - 46.0f });
        g.setColour (purple); g.fillRoundedRectangle (c, 10); write (g, message, c, bold (16.0f), ink, juce::Justification::centred);
    }

    // ------------------------------------------------------------ layout, three shapes
    enum Shape { Landscape, Portrait, Strip };
    static juce::Point<int> designSize (float w, float h, Shape& shape)
    {
        const float a = w / h;
        shape = a < 1.0f ? Portrait : (a > 2.1f ? Strip : Landscape);
        const float bw = shape == Portrait ? 860.0f : (shape == Strip ? 1740.0f : 1180.0f), bh = shape == Portrait ? 1250.0f : (shape == Strip ? 520.0f : 800.0f);
        const float k = juce::jmin (w / bw, h / bh);
        return { juce::roundToInt (w / k), juce::roundToInt (h / k) };
    }
    Shape shape = Landscape;

    // Everything you reach for first sits in the top strip: many hosts open a plugin small and show only that.
    void header (Rectangle<int> r)
    {
        logoArea = r.removeFromLeft (112); r.removeFromLeft (6);
        auto buttons = r;
        if (shape == Portrait) { r = r.removeFromTop (44); buttons = getLocalBounds().reduced (12, 8).withTrimmedTop (50).withHeight (40); logoArea.setHeight (44); }
        else buttons = r.removeFromRight (shape == Strip ? 700 : 566);
        if (shape != Portrait) r.removeFromRight (12);
        barsLabel = r.removeFromRight (30); r.removeFromRight (5); barsPick.setBounds (r.removeFromRight (shape == Landscape ? 150 : 176).reduced (0, 4)); r.removeFromRight (8);
        dragArea = r; drag.setBounds (r);

        const int gap = 6, w = buttons.getWidth() - 5 * gap; const int parts[] = { 24, 15, 10, 14, 21, 16 };
        Button* b[] = { &power, &play, &fillNow, &songBtn, &setupBtn, &mapBtn };
        for (int i = 0; i < 6; ++i) { b[i]->setBounds (buttons.removeFromLeft (i == 5 ? buttons.getWidth() : w * parts[i] / 100).reduced (0, 3)); buttons.removeFromLeft (gap); }
    }
    void slotTools (Rectangle<int> r)
    {
        auto right = r.removeFromRight (juce::jmin (236, r.getWidth() * 45 / 100));
        star.setBounds (right.removeFromLeft (38)); right.removeFromLeft (6); back.setBounds (right.removeFromLeft (56)); right.removeFromLeft (6); shuffle.setBounds (right);
        r.removeFromRight (12);
        pasteBtn.setBounds (r.removeFromRight (60)); r.removeFromRight (6); copyBtn.setBounds (r.removeFromRight (60)); r.removeFromRight (6);
        nameBtn.setBounds (r);
    }
    void knobs (Rectangle<int> r) { Knob* k[] = { &swing, &feel, &human, &dyn, &ghosts, &hats, &fillSize, &fillBusy }; const int w = r.getWidth() / 4, h = r.getHeight() / 2; for (int i = 0; i < 8; ++i) k[i]->setBounds (r.getX() + (i % 4) * w, r.getY() + (i / 4) * h, w, h - 3); }
    void choices (Rectangle<int> r)
    {
        const int gap = 6, h = (r.getHeight() - 4 * gap) / 5;
        every.setBounds (r.removeFromTop (h)); r.removeFromTop (gap); startAt.setBounds (r.removeFromTop (h)); r.removeFromTop (gap); hand.setBounds (r.removeFromTop (h)); r.removeFromTop (gap); time.setBounds (r.removeFromTop (h)); r.removeFromTop (gap);
        grid.setBounds (r.removeFromLeft (r.getWidth() / 2 - 4)); r.removeFromLeft (8); crash.setBounds (r);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (12, 8);
        header (r.removeFromTop (shape == Portrait ? 90 : 44)); r.removeFromTop (6);
        sheet.setBounds (getLocalBounds());
        grooveView.labelW = shape == Strip ? 138.0f : 148.0f;

        if (shape == Landscape)
        {
            slots.columns = 10; slots.setBounds (r.removeFromTop (82)); r.removeFromTop (8);
            kitMap.setBounds (r); presetsView.setBounds (r); songPage.setBounds (r);
            auto left = r.removeFromLeft (268); r.removeFromLeft (14);
            genres.setBounds (left.removeFromTop (juce::jlimit (220, 300, left.getHeight() * 41 / 100))); left.removeFromTop (8); drummers.setBounds (left);
            macroArea = r.removeFromRight (316); r.removeFromRight (14); auto m = macroArea.reduced (12, 10);
            const int extra = juce::jmax (0, m.getHeight() - 560);
            pad.setBounds (m.removeFromTop (juce::jmax (120, m.getHeight() - 172 - 248 - 14 - extra / 3))); m.removeFromTop (8); knobs (m.removeFromTop (172)); m.removeFromTop (4); choices (m);
            slotTools (r.removeFromTop (36)); r.removeFromTop (8);
            patterns.setBounds (r.removeFromTop (r.getHeight() * 47 / 100)); r.removeFromTop (8); grooveView.setBounds (r);
        }
        else if (shape == Portrait)
        {
            slots.columns = 10; slots.setBounds (r.removeFromTop (84)); r.removeFromTop (8);
            kitMap.setBounds (r); presetsView.setBounds (r); songPage.setBounds (r);
            const int free = r.getHeight();
            auto a = r.removeFromTop (free * 20 / 100); genres.setBounds (a.removeFromLeft (a.getWidth() * 46 / 100)); a.removeFromLeft (14); drummers.setBounds (a); r.removeFromTop (8);
            slotTools (r.removeFromTop (36)); r.removeFromTop (8);
            macroArea = r.removeFromBottom (free * 26 / 100); r.removeFromBottom (8); auto m = macroArea.reduced (12, 10);
            pad.setBounds (m.removeFromLeft (230)); m.removeFromLeft (12); choices (m.removeFromRight (276)); m.removeFromRight (10); knobs (m.withSizeKeepingCentre (m.getWidth(), juce::jmin (m.getHeight(), 200)));
            patterns.setBounds (r.removeFromTop (r.getHeight() * 51 / 100)); r.removeFromTop (8); grooveView.setBounds (r);
        }
        else
        {
            slots.columns = 20; slots.setBounds (r.removeFromTop (46)); r.removeFromTop (6);
            kitMap.setBounds (r); presetsView.setBounds (r); songPage.setBounds (r);
            genres.setBounds (r.removeFromLeft (206)); r.removeFromLeft (10); drummers.setBounds (r.removeFromLeft (206)); r.removeFromLeft (12);
            macroArea = r.removeFromRight (530); r.removeFromRight (12); auto m = macroArea.reduced (12, 8);
            choices (m.removeFromRight (232)); m.removeFromRight (10); pad.setBounds (m.removeFromTop (m.getHeight() / 2 - 14)); m.removeFromTop (4); knobs (m);
            slotTools (r.removeFromTop (32)); r.removeFromTop (6);
            patterns.setBounds (r.removeFromLeft (r.getWidth() * 48 / 100)); r.removeFromLeft (12); grooveView.setBounds (r);
        }
        placeEverywhere();
    }
    void placeEverywhere() { auto d = drummers.getBounds(); everywhere.setBounds (d.getRight() - 116, d.getY(), 116, 24); }
};

// ================================================================================================
Drm3rEditor::Drm3rEditor (Drm3rProcessor& proc) : AudioProcessorEditor (proc), page (std::make_unique<Page> (proc))
{
    addAndMakeVisible (*page);
    limits.setSizeLimits (320, 200, 8192, 8192);
    setConstrainer (&limits);
    setResizable (true, false);
    setSize (1180, 800);
    startTimerHz (30);
}
Drm3rEditor::~Drm3rEditor() { stopTimer(); }
void Drm3rEditor::paint (Graphics& g) { g.fillAll (ink); }
void Drm3rEditor::resized()
{
    if (page == nullptr || getWidth() < 10 || getHeight() < 10) return;
    const auto d = Page::designSize ((float) getWidth(), (float) getHeight(), page->shape);
    page->setTransform (juce::AffineTransform::scale ((float) getWidth() / (float) d.x));
    page->setBounds (0, 0, d.x, d.y);
    page->resized();
}
void Drm3rEditor::timerCallback()
{
    static_cast<Drm3rProcessor&> (processor).player.collectGarbage();
    if (const int v = static_cast<Drm3rProcessor&> (processor).stateVersion; v != seenState) { seenState = v; page->refresh(); }
    page->tick();
}
