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
        void mouseUp (const juce::MouseEvent& e) override { const int i = at (e.position); if (i >= 0 && i == down) { o.p.select (i, true); o.refresh(); } down = -1; repaint(); }
        void mouseDoubleClick (const juce::MouseEvent& e) override { if (at (e.position) >= 0) o.startRename(); }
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
            { o.p.edit ([i] (Slot& s) { s.genre = i; s.shuffle = 0; }); o.refresh(); break; }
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
            { o.p.edit ([i] (Slot& s) { s.drummer = i; s.shuffle = 0; }); o.refresh(); break; }
        }
    } drummers { *this };

    // ============================================================ patterns
    struct Patterns : juce::Component
    {
        Page& o; std::array<Lanes, 25> art; int artGenre = -1, artDrummer = -1;
        explicit Patterns (Page& pg) : o (pg) { setTitle ("Patterns"); }
        void update()
        {
            const auto& s = o.p.current();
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
            heading (g, String (G.name).toUpperCase() + " GROOVES", getLocalBounds().toFloat().removeFromTop (22));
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
            for (int i = 0; i < 25; ++i) if (cell (i).contains (e.position)) { o.p.edit ([i] (Slot& s) { s.pattern = i; s.shuffle = 0; }); o.refresh(); break; }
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
        bool triplet() const { return patternDef (o.p.current()).grid != 's'; }
        void setPosition (double beats)
        {
            pos = beats;
            const int b = pinned >= 0 ? pinned : (beats >= 0 ? (int) (std::fmod (beats, kCycleBars * 4.0) / 4.0) : bar);
            if (b != bar) bar = b;
        }
        bool animate()
        {
            bool any = pos >= 0;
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
                if (off) { g.setColour (dim); g.drawLine (name.getX(), name.getCentreY(), name.getX() + 46, name.getCentreY(), 1.5f); }

                for (int k = 0; k < (i >= 4 ? 16 : steps); ++k)
                {
                    const int n = i >= 4 ? 16 : steps; const float w = r.getWidth() / (float) n;
                    auto cellR = Rectangle<float> (r.getX() + w * (float) k, r.getY(), w, r.getHeight()).reduced (i >= 4 ? 1.5f : 0.75f, 0);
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
                    if (pieceOf (it->voice) != piece || (own && it->voice != Clap)) continue;
                    const float bw = juce::jmin (13.0f, r.getWidth() / 32.0f), v = (float) it->vel / 127.0f;
                    const float stepW = r.getWidth() / 16.0f;
                    const float x = r.getX() + (float) ((it->beat - b0 + it->ms * msToBeat) / 4.0) * r.getWidth() + (stepW - bw) * 0.5f;
                    auto h = Rectangle<float> (x, r.getBottom() - 2 - (r.getHeight() - 4) * v, bw, (r.getHeight() - 4) * v);
                    if (x < r.getX() - 2) continue;
                    const Colour c2 = purple.interpolatedWith (lilac, juce::jlimit (0.0f, 1.0f, v * 1.4f - 0.5f)).withAlpha (off ? 0.2f : 0.35f + 0.65f * v);
                    g.setColour (c2);
                    if (it->voice == HatOpen || it->voice == HatHalf || it->voice == Ride) g.drawRoundedRectangle (h.reduced (1), 2.5f, 2.0f);
                    else g.fillRoundedRectangle (h, 2.5f);
                }
            }
            if (pos >= 0 && here && (int) (std::fmod (pos, 64.0) / 4.0) == bar)
            {
                auto area = getLocalBounds().toFloat().withTrimmedTop (30).withTrimmedLeft (labelW);
                const float x = area.getX() + (float) (std::fmod (pos, 4.0) / 4.0) * area.getWidth();
                g.setColour (text.withAlpha (0.85f)); g.fillRect (x, area.getY(), 2.0f, area.getHeight());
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
                    if (e.position.x > labelW - 44)
                    {
                        static const int v[] = { Kick, Snare, HatClosed, Ride, TomMid, Tamb }; o.p.player.auditionVoice = v[piece];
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

    // ============================================================ kit map
    struct KitMap : juce::Component
    {
        Page& o; int voice = 0; bool learn = false; int lastIn = -1;
        Button hear { "Hear it" }, next { "Next drum", Button::Solid }, learnBtn { "Learn from MIDI in" }, done { "Done", Button::Solid };
        std::vector<std::unique_ptr<Button>> presets;
        Stepper channel { "MIDI channel out" }, base { "Slot keys start at" };
        Choice names { "Middle C is called", { "C3", "C4" } }, mode { "Slots play", { "With the song", "While key held" } }, sw { "Live key presses switch", { "On the bar", "Instantly" } };
        Knob lo { "Softest", 0.0f }, hi { "Loudest", 1.0f };
        explicit KitMap (Page& pg) : o (pg)
        {
            setTitle ("Kit map");
            for (auto* c : std::initializer_list<Component*> { &hear, &next, &learnBtn, &done, &channel, &base, &names, &mode, &sw, &lo, &hi }) addAndMakeVisible (c);
            for (int i = 0; i < (int) mapPresets().size(); ++i)
            {
                presets.push_back (std::make_unique<Button> (mapPresets()[(size_t) i].name)); presets.back()->size = 13.5f; addAndMakeVisible (*presets.back());
                presets.back()->onTap = [this, i] { o.p.usePreset (i); repaint(); };
            }
            auto& pl = o.p.player;
            hear.onTap = [this] { o.p.player.auditionVoice = voice; };
            next.onTap = [this] { voice = (voice + 1) % NumVoices; o.p.player.auditionVoice = voice; repaint(); };
            learnBtn.onTap = [this] { learn = ! learn; o.p.player.learning = learn; o.p.player.lastNoteIn = -1; learnBtn.set (learn); repaint(); };
            done.onTap = [this] { o.showMap (false); };
            channel.onStep = [this, &pl] (int d) { pl.outChannel = juce::jlimit (1, 16, pl.outChannel + d); o.p.globalsChanged(); refresh(); };
            base.onStep = [this, &pl] (int d) { pl.baseNote = juce::jlimit (0, 127 - Player::kStopOffset, pl.baseNote + d * 12); o.p.globalsChanged(); refresh(); o.slots.repaint(); };
            names.onPick = [this] (int i) { o.p.noteNamesC3 = i == 0; o.p.globalsChanged(); refresh(); o.slots.repaint(); };
            mode.onPick = [this, &pl] (int i) { pl.mode = i; o.p.globalsChanged(); o.refresh(); };
            sw.onPick = [this, &pl] (int i) { pl.switchOnBar = i == 0; o.p.globalsChanged(); };
            lo.show = hi.show = [] (float v) { return String (1 + juce::roundToInt (v * 126)); };
            lo.onChange = [this, &pl] (float v) { pl.velMin = juce::jlimit (1, pl.velMax - 10, 1 + juce::roundToInt (v * 126)); o.p.globalsChanged(); };
            hi.onChange = [this, &pl] (float v) { pl.velMax = juce::jlimit (pl.velMin + 10, 127, 1 + juce::roundToInt (v * 126)); o.p.globalsChanged(); };
        }
        void refresh()
        {
            auto& pl = o.p.player;
            channel.set (String (pl.outChannel)); base.set (noteName (pl.baseNote, o.p.noteNamesC3) + "  to  " + noteName (pl.baseNote + kNumSlots - 1, o.p.noteNamesC3));
            names.set (o.p.noteNamesC3 ? 0 : 1); mode.set (pl.mode); sw.set (pl.switchOnBar ? 0 : 1);
            lo.set ((float) (pl.velMin - 1) / 126.0f); hi.set ((float) (pl.velMax - 1) / 126.0f); repaint();
        }
        void tick()
        {
            const int n = o.p.player.lastNoteIn.exchange (-1);
            if (n >= 0 && learn && isVisible()) assign (n);
        }
        void assign (int note) { o.p.setMap (voice, note); repaint(); }
        Rectangle<float> list, pads, side; int padCols = 8, padRows = 8;
        static constexpr int firstPad = 24;
        void resized() override
        {
            auto r = getLocalBounds().toFloat().reduced (14, 10); r.removeFromTop (48);
            const bool low = r.getHeight() < 440.0f; side = r.removeFromRight (low ? 460.0f : juce::jmin (270.0f, r.getWidth() * 0.26f)); r.removeFromRight (16);
            list = r.removeFromLeft (r.getWidth() * 0.44f); r.removeFromLeft (16);
            auto foot = r.removeFromBottom (44); pads = r.withTrimmedBottom (8);
            auto f = foot.toNearestInt(); const int w = f.getWidth() / 3;
            hear.setBounds (f.removeFromLeft (w - 6)); f.removeFromLeft (6); next.setBounds (f.removeFromLeft (w - 6)); f.removeFromLeft (6); learnBtn.setBounds (f);
            done.setBounds (getWidth() - 14 - 90, 10, 90, 36);
            auto s = side.toNearestInt(); s.removeFromTop (22);
            const int cols = low ? 2 : 1, gap = 7, rows = low ? 3 : 5;
            const int h = juce::jlimit (24, 36, (s.getHeight() - 90 - rows * (17 + gap) - 14) / (rows + 2));
            for (int i = 0; i < (int) presets.size(); i += 2)
            {
                auto line = s.removeFromTop (h); s.removeFromTop (5);
                presets[(size_t) i]->setBounds (line.removeFromLeft (line.getWidth() / 2 - 3)); line.removeFromLeft (6); presets[(size_t) i + 1]->setBounds (line);
            }
            s.removeFromTop (4);
            Component* five[] = { &channel, &base, &names, &mode, &sw };
            for (int i = 0; i < 5; i += cols)
            {
                auto line = s.removeFromTop (h + 17); s.removeFromTop (gap);
                if (cols == 2 && i + 1 < 5) { five[i]->setBounds (line.removeFromLeft (line.getWidth() / 2 - 5)); line.removeFromLeft (10); five[i + 1]->setBounds (line); }
                else five[i]->setBounds (line);
            }
            auto k = s.removeFromTop (juce::jmin (84, s.getHeight())); lo.setBounds (k.removeFromLeft (k.getWidth() / 2)); hi.setBounds (k);
        }
        Rectangle<float> voiceCell (int i) const { const float h = list.getHeight() / 11.0f, w = list.getWidth() / 2.0f; return Rectangle<float> (list.getX() + (float) (i / 11) * w, list.getY() + (float) (i % 11) * h, w, h).reduced (2); }
        Rectangle<float> padCell (int i) const { const float w = pads.getWidth() / (float) padCols, h = pads.getHeight() / (float) padRows; return Rectangle<float> (pads.getX() + (float) (i % padCols) * w, pads.getBottom() - (float) (i / padCols + 1) * h, w, h).reduced (2); }
        void paint (Graphics& g) override
        {
            g.setColour (panel); g.fillRoundedRectangle (getLocalBounds().toFloat(), 10); g.setColour (line); g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), 10, 1);
            write (g, "KIT MAP", { 14, 8, 120, 40 }, poster (30.0f), lilac);
            write (g, learn ? "Listening: hit the " + String (voiceName (voice)).toLowerCase() + " on your sampler, keyboard or pads."
                            : "Tap pads until you hear the " + String (voiceName (voice)).toLowerCase() + ". The last one you tap is kept.",
                   { 128, 10, (float) getWidth() - 240, 40 }, body (17.0f), learn ? amber : text);
            heading (g, "START FROM", side.withHeight (20));
            for (int i = 0; i < NumVoices; ++i)
            {
                auto r = voiceCell (i); const bool on = i == voice;
                g.setColour (on ? purple : raised); g.fillRoundedRectangle (r, 5);
                auto t = r.reduced (10, 0); const int n = o.p.player.map[(size_t) i];
                write (g, noteName (n, o.p.noteNamesC3) + "  " + String (n), t.removeFromRight (66), body (14.0f), on ? ink : muted, juce::Justification::centredRight);
                write (g, voiceName (i), t, bold (15.0f), on ? ink : text);
            }
            const int mine = o.p.player.map[(size_t) voice];
            for (int i = 0; i < padCols * padRows; ++i)
            {
                const int n = firstPad + i; auto r = padCell (i); juce::StringArray who;
                for (int v = 0; v < NumVoices; ++v) if (o.p.player.map[(size_t) v] == n) who.add (voiceShort (v));
                const bool on = n == mine;
                g.setColour (on ? purple : (who.isEmpty() ? raised.darker (0.25f) : deep)); g.fillRoundedRectangle (r, 5);
                auto t = r.reduced (5, 3);
                write (g, noteName (n, o.p.noteNamesC3), t.removeFromTop (t.getHeight() * 0.48f), bold (13.5f), on ? ink : (who.isEmpty() ? muted : lilac));
                write (g, who.size() > 1 ? who[0] + " +" + String (who.size() - 1) : who.joinIntoString (""), t, body (11.0f), on ? ink : text);
            }
        }
        void mouseDown (const juce::MouseEvent& e) override
        {
            for (int i = 0; i < NumVoices; ++i) if (voiceCell (i).contains (e.position)) { voice = i; o.p.player.auditionVoice = i; repaint(); return; }
            for (int i = 0; i < padCols * padRows; ++i) if (padCell (i).contains (e.position)) { o.p.player.auditionNote = firstPad + i; assign (firstPad + i); return; }
        }
    } kitMap { *this };

    // ============================================================ rename sheet
    struct Rename : juce::Component
    {
        Page& o; juce::TextEditor box; Button ok { "Save", Button::Solid }; std::vector<std::unique_ptr<Button>> quick;
        explicit Rename (Page& pg) : o (pg)
        {
            addAndMakeVisible (box); addAndMakeVisible (ok);
            box.setFont (bold (20.0f)); box.setInputRestrictions (24); box.setJustification (juce::Justification::centredLeft); box.setIndents (12, 0);
            box.setColour (juce::TextEditor::backgroundColourId, ink); box.setColour (juce::TextEditor::textColourId, text); box.setColour (juce::TextEditor::outlineColourId, line);
            box.setColour (juce::TextEditor::focusedOutlineColourId, purple); box.setColour (juce::TextEditor::highlightColourId, deep); box.setColour (juce::CaretComponent::caretColourId, purple);
            for (auto* n : { "Intro", "Verse", "Pre-Chorus", "Chorus", "Post-Chorus", "Bridge", "Breakdown", "Build", "Solo", "Half-Time", "Drop", "Outro" })
            {
                quick.push_back (std::make_unique<Button> (n)); addAndMakeVisible (*quick.back());
                quick.back()->onTap = [this, n] { box.setText (n); save(); };
            }
            ok.onTap = [this] { save(); }; box.onReturnKey = [this] { save(); }; box.onEscapeKey = [this] { setVisible (false); };
        }
        void save() { const auto n = box.getText().trim(); if (n.isNotEmpty()) o.p.edit ([&] (Slot& s) { s.name = n.toStdString(); }); box.giveAwayKeyboardFocus(); setVisible (false); o.refresh(); }
        Rectangle<int> card() const { return getLocalBounds().withSizeKeepingCentre (juce::jmin (560, getWidth() - 40), 236).withY (juce::jmax (20, getHeight() / 10)); }
        void paint (Graphics& g) override
        {
            g.fillAll (ink.withAlpha (0.8f)); auto c = card().toFloat(); g.setColour (panel); g.fillRoundedRectangle (c, 12); g.setColour (purple); g.drawRoundedRectangle (c, 12, 1.5f);
            heading (g, "NAME THIS SLOT", c.reduced (18, 12).removeFromTop (22));
        }
        void resized() override
        {
            auto c = card().reduced (18, 12); c.removeFromTop (28); auto top = c.removeFromTop (44); ok.setBounds (top.removeFromRight (90)); top.removeFromRight (8); box.setBounds (top); c.removeFromTop (12);
            const int w = c.getWidth() / 4, h = c.getHeight() / 3;
            for (int i = 0; i < 12; ++i) quick[(size_t) i]->setBounds (Rectangle<int> (c.getX() + (i % 4) * w, c.getY() + (i / 4) * h, w, h).reduced (3));
        }
        void visibilityChanged() override { o.drag.setVisible (! isVisible()); }      // the native drag view would otherwise sit on top
        void mouseDown (const juce::MouseEvent& e) override { if (! card().contains (e.getPosition())) setVisible (false); }
    } rename { *this };

    // ============================================================ the rest
    Button power { "" }, play { "Preview" }, fillNow { "Fill" }, mapBtn { "Kit map" };
    Button nameBtn { "" }, copyBtn { "Copy" }, pasteBtn { "Paste" }, everywhere { "Use in every slot" };
    Button shuffle { "Shuffle", Button::Solid }, back { "Back" };
    Pad pad;
    Knob swing { "Swing", 0.0f }, feel { "Feel", 0.5f, true }, human { "Humanize", 0.5f }, dyn { "Dynamics", 0.5f }, ghosts { "Ghosts", 0.5f }, hats { "Hats", 0.5f, true }, fillSize { "Fill level", 0.6f }, fillBusy { "Fill detail", 0.5f };
    Choice every { "Fill every", { "Off", "2", "4", "8", "16" } }, startAt { "Fill starts on beat", { "Auto", "1", "2", "3", "4" } }, hand { "Leading hand", { "Auto", "Hat", "Open", "Ride", "Crash", "Toms" } },
           time { "Time", { "Half", "Normal", "Double" } }, grid { "Swing on", { "8ths", "16ths" } }, crash { "Crash after fill", { "Off", "On" } }, barsPick { "", { "1", "2", "4", "8", "16" } };
    MidiDrag drag; bool dragging = false; Rectangle<int> dragArea, logoArea, infoArea, macroArea;
    int bars = 8, infoBpm = 0; bool infoPlaying = false;

    explicit Page (Drm3rProcessor& proc) : p (proc)
    {
        for (auto* c : std::initializer_list<Component*> { &slots, &genres, &drummers, &patterns, &grooveView, &power, &play, &fillNow, &mapBtn, &nameBtn, &copyBtn, &pasteBtn, &everywhere, &shuffle, &back,
                  &pad, &swing, &feel, &human, &dyn, &ghosts, &hats, &fillSize, &fillBusy, &every, &startAt, &hand, &time, &grid, &crash, &barsPick, &drag }) addAndMakeVisible (c);
        addChildComponent (kitMap); addChildComponent (rename);
        nameBtn.size = 18.0f; nameBtn.hint = "Rename"; everywhere.size = 13.5f;

        power.onTap = [this] { p.setPower (! p.power()); refresh(); };
        play.onTap = [this] { p.player.preview = ! p.player.preview; };
        fillNow.onTap = [this] { p.player.requestFill = true; };
        mapBtn.onTap = [this] { showMap (! kitMap.isVisible()); };
        nameBtn.onTap = [this] { startRename(); };
        copyBtn.onTap = [this] { clipboard = p.current(); hasClip = true; pasteBtn.setEnabled (true); pasteBtn.repaint(); };
        pasteBtn.onTap = [this] { if (hasClip) { p.edit ([this] (Slot& s) { const auto n = s.name; s = clipboard; s.name = n; }); refresh(); } };
        pasteBtn.setEnabled (false);
        everywhere.onTap = [this] { const int g = p.current().genre, d = p.current().drummer; for (int i = 0; i < kNumSlots; ++i) if (p.slot (i).genre != g || p.slot (i).drummer != d) p.editSlot (i, [g, d] (Slot& s) { s.genre = g; s.drummer = d; s.shuffle = 0; }); refresh(); };
        shuffle.onTap = [this] { p.edit ([] (Slot& s) { ++s.shuffle; }); refresh(); };
        back.onTap = [this] { p.edit ([] (Slot& s) { s.shuffle = juce::jmax (0, s.shuffle - 1); }); refresh(); };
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
        barsPick.index = 3; barsPick.onPick = [this] (int i) { bars = 1 << i; repaint(); };
        drag.setTitle ("Drag MIDI to track");
        drag.makeFile = [this] { return p.writeMidi (p.selectedSlot(), bars); };
        drag.onActive = [this] (bool d) { dragging = d; repaint (dragArea); };
        refresh();
    }

    void showMap (bool on) { if (! on && kitMap.learn) kitMap.learnBtn.onTap(); kitMap.setVisible (on); mapBtn.set (on); kitMap.refresh(); if (on) kitMap.toFront (false); }
    void startRename() { rename.box.setText (utf (p.current().name)); rename.setVisible (true); rename.toFront (false); rename.box.selectAll(); }

    void refresh()
    {
        const auto& s = p.current();
        const bool on = p.power();
        if (power.on != on) repaint(); power.set (on, on ? "Drummer on" : "Drummer off"); fillNow.setEnabled (on); play.setEnabled (on); fillNow.repaint(); play.repaint();
        nameBtn.set (false, noteName (p.player.baseNote + p.selectedSlot(), p.noteNamesC3) + "   " + utf (s.name));
        shuffle.set (false, s.shuffle > 0 ? "Shuffle " + String (s.shuffle) : "Shuffle"); back.setEnabled (s.shuffle > 0); back.repaint();
        pad.set (s.complexity, s.intensity);
        swing.set (s.swing); feel.set (s.feel); human.set (s.humanize); dyn.set (s.dynamics); ghosts.set (s.ghosts); hats.set (s.hats); fillSize.set (s.fillIntensity); fillBusy.set (s.fillComplexity);
        every.set (s.fillEvery == 0 ? 0 : (s.fillEvery <= 2 ? 1 : (s.fillEvery <= 4 ? 2 : (s.fillEvery <= 8 ? 3 : 4)))); startAt.set (s.fillStart); hand.set ((int) s.hands); time.set ((int) s.time); grid.set (s.swing8 ? 0 : 1); crash.set (s.crash ? 1 : 0);
        patterns.update();
        for (auto* c : std::initializer_list<Component*> { &genres, &drummers, &grooveView, &slots }) c->repaint();
        for (auto* c : std::initializer_list<Component*> { &genres, &drummers, &patterns, &grooveView, &slots, &pad }) c->setAlpha (on ? 1.0f : 0.45f);
        if (kitMap.isVisible()) kitMap.refresh();
        repaint (dragArea);
    }

    void tick()
    {
        auto& pl = p.player;
        const int playing = pl.playingSlot, queued = pl.queuedSlot; const double pos = pl.position;
        if (playing != slots.playing || queued != slots.queued || (playing >= 0 && std::abs (pos - slots.pos) > 0.12)) { slots.playing = playing; slots.queued = queued; slots.pos = pos; slots.repaint(); }
        const bool here = playing == p.selectedSlot();
        const double before = grooveView.pos; grooveView.setPosition (here ? pos : -1.0);
        if (grooveView.animate() || before != grooveView.pos) grooveView.repaint();
        play.set (pl.preview, pl.preview ? "Stop" : "Preview");
        play.setAlpha (p.hostPlaying ? 0.4f : 1.0f);
        if (p.power() != power.on) refresh();
        const int bpm = juce::roundToInt (p.hostBpm.load()); const bool hp = p.hostPlaying;
        if (bpm != infoBpm || hp != infoPlaying) { infoBpm = bpm; infoPlaying = hp; repaint (infoArea); }
        kitMap.tick();
    }

    void paint (Graphics& g) override
    {
        write (g, "DRM3R", logoArea.toFloat(), poster ((float) logoArea.getHeight() * 1.02f), purple);
        const auto& G = genre (p.current().genre);
        if (! p.power()) write (g, "Drummer off. Your own MIDI plays straight through.", infoArea.toFloat(), body (15.0f), lilac, juce::Justification::centredRight);
        else write (g, String (infoBpm) + " BPM   " + String (G.name) + " sits well around " + String (G.bpm), infoArea.toFloat(), body (14.0f), muted, juce::Justification::centredRight);
        g.setColour (panel); g.fillRoundedRectangle (macroArea.toFloat(), 10.0f);
        auto d = dragArea.toFloat(); g.setColour (dragging ? lilac : purple); g.fillRoundedRectangle (d, 8.0f);
        for (int i = 0; i < 6; ++i) { g.setColour (ink.withAlpha (0.55f)); g.fillEllipse (d.getX() + 16 + (float) (i % 2) * 8, d.getCentreY() - 10 + (float) (i / 2) * 8, 4, 4); }
        write (g, "Hold and drag " + utf (p.current().name) + " to a track", d.withTrimmedLeft (44).withTrimmedRight (120), bold (17.0f), ink);
        write (g, bars == 1 ? "bar" : "bars", barsLabel.toFloat(), body (14.0f), muted);
        write (g, "Tap to share", d.withTrimmedRight (16), body (14.0f), ink.withAlpha (0.75f), juce::Justification::centredRight);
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

    void header (Rectangle<int> r)
    {
        logoArea = r.removeFromLeft (112); r.removeFromLeft (8);
        power.setBounds (r.removeFromLeft (128).reduced (0, 3)); r.removeFromLeft (8);
        play.setBounds (r.removeFromLeft (92).reduced (0, 3)); r.removeFromLeft (8);
        fillNow.setBounds (r.removeFromLeft (64).reduced (0, 3)); r.removeFromLeft (8);
        mapBtn.setBounds (r.removeFromRight (100).reduced (0, 3)); r.removeFromRight (14); infoArea = r;
    }
    void slotTools (Rectangle<int> r)
    {
        auto right = r.removeFromRight (juce::jmin (220, r.getWidth() * 42 / 100));
        back.setBounds (right.removeFromLeft (60)); right.removeFromLeft (6); shuffle.setBounds (right);
        r.removeFromRight (12);
        pasteBtn.setBounds (r.removeFromRight (60)); r.removeFromRight (6); copyBtn.setBounds (r.removeFromRight (60)); r.removeFromRight (6);
        nameBtn.setBounds (r);
    }
    void footer (Rectangle<int> r) { barsPick.setBounds (r.removeFromLeft (230).reduced (0, 5)); r.removeFromLeft (52); r.removeFromLeft (4); dragArea = r; drag.setBounds (r); barsLabel = { barsPick.getRight() + 8, r.getY(), 46, r.getHeight() }; }
    Rectangle<int> barsLabel;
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
        header (r.removeFromTop (44)); r.removeFromTop (6);
        rename.setBounds (getLocalBounds());
        grooveView.labelW = shape == Strip ? 122.0f : 142.0f;

        if (shape == Landscape)
        {
            slots.columns = 10; slots.setBounds (r.removeFromTop (82)); r.removeFromTop (8);
            footer (r.removeFromBottom (48)); r.removeFromBottom (8);
            kitMap.setBounds (r);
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
            footer (r.removeFromBottom (50)); r.removeFromBottom (8);
            kitMap.setBounds (r);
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
            footer (r.removeFromBottom (46)); r.removeFromBottom (6);
            kitMap.setBounds (r);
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
