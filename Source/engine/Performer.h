// Turns written patterns into a performance: a drummer's own take, reshuffles, macros,
// fills, touch (velocity) and pocket (timing). Fully deterministic, so the MIDI you drag
// out is exactly what you heard.
#pragma once
#include "Types.h"

namespace drm
{
struct Lanes
{
    std::string k, s, c, t, p;
    int perBar = 16, bars = 1;
    bool sameNotesAs (const Lanes&) const;      // ignores accents
};

const PatternDef& patternDef (const Slot&);
Lanes parse (const PatternDef&);                // throws std::runtime_error if badly written
Lanes groove (const Slot&);                     // the pattern as this drummer plays it, after shuffles
std::vector<uint8_t> grooveToSteps (const Slot&, bool snare, int seqBars);  // for "copy from pattern"

Performance perform (const Slot&, int bars = kCycleBars, double bpm = 120.0);      // tempo shapes sticking, swing and touch
Performance performFills (const Slot&, double bpm = 120.0);         // 4 bars, each one a full-bar fill
} // namespace drm
