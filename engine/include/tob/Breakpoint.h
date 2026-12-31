#pragma once

#include <optional>

namespace tob {

// A skill cast on whole game frames (Spell Tangles, Immolating World's trigger, Gale Slash's combo): how far its Cast Speed
// (Gale Slash: Attack Speed) is from the speeds where it takes a frame less or more. In points of the increased "Cast Speed
// Bonus", the additional bonus as it is.
struct CastBreakpoint {
    bool trigger = false;           // Immolating World's; else Spell Tangle's
    int attacks = 0;                // Gale Slash: the attacks `frames` adds up (a combo's, each also as a Multistrike's repeat); else 0
    double frames = 0.0;            // between two casts now
    double speed = 0.0;             // Cast Speed before the frames: casts a second (a Tangle), the total multiplier (the trigger), attacks (a combo)
    std::optional<double> toNext;   // the bonus still needed for a frame less; none at one frame
    double nextFrames = 0.0;        // at the next breakpoint
    double spare = 0.0;             // the bonus it can lose before it takes a frame more
};

// While one is open on this thread, buildDps (tob/Upgrades.h) also leaves the build's breakpoint in it: the main skill's,
// else that of the first Full DPS skill with one.
class BreakpointLook {
public:
    BreakpointLook() : previous_(open_) { open_ = this; }
    ~BreakpointLook() { open_ = previous_; }
    BreakpointLook(const BreakpointLook&) = delete;
    BreakpointLook& operator=(const BreakpointLook&) = delete;
    std::optional<CastBreakpoint> found;
    static BreakpointLook* open() { return open_; }

private:
    static inline thread_local BreakpointLook* open_ = nullptr;
    BreakpointLook* previous_;
};

} // namespace tob
