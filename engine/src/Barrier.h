// What gives you a Barrier and how often: for Barrier Burst (mechanics/DefenceUses.cpp) and repeated hits (Defence.cpp).
#pragma once

#include "tob/Calc.h"

#include <limits>
#include <string>
#include <utility>
#include <vector>

namespace tob {

inline constexpr double kBarrierShare = 0.2;       // of Max Life and Max Energy Shield (tlidb)
inline constexpr double kBarrierAbsorbs = 50.0;    // % of the Hit Damage taken (tlidb)

// None is gained while one stands (tlidb; owner, 2026-12-29: more sources only help where they come at other times).
struct BarrierGains {
    static constexpr double kNever = std::numeric_limits<double>::infinity();
    double timer = kNever;        // the shortest "Gains Barrier every N s": it runs from when the last Barrier went
    std::vector<double> clocks;   // s between two that come whether one stands or not (then lost): metres moved, Defensive and Mobility Skills, defeats
    std::vector<double> waits;    // s from its last Barrier to its next, once there is none: Guard, "when taking damage" with an interval

    std::vector<std::pair<std::string, double>> from;   // each source and its s, for the Sheet

    bool none() const { return timer == kNever && clocks.empty() && waits.empty(); }
    double shortest() const;      // s, 0 for none
    // Seconds between two Barriers on average, each standing for `stands` s, played one after the other.
    double every(double stands) const;
};

// `damaged`: how often a second you take damage.
BarrierGains barrierGains(const ModDB& db, const Config& cfg, const EvalContext& ctx, double damaged);

// Metres you move a second: Config "metres moved per second", else your Movement Speed with "constantly moving", else none.
double movePace(const Config& cfg, const ModDB& db, const EvalContext& character);

} // namespace tob
