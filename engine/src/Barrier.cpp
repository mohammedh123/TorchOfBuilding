#include "Barrier.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace tob {

double movePace(const Config& cfg, const ModDB& db, const EvalContext& character) {
    constexpr double kBaseSpeed = 6.5;
    return cfg.varOr("metres moved per second", cfg.flag("constantly moving")
                                                    ? kBaseSpeed * (1.0 + db.sum(ModType::Increased, {"MovementSpeed"}, character) / 100.0) *
                                                          db.more({"MovementSpeed"}, character)
                                                    : 0.0);
}

double BarrierGains::shortest() const {
    double least = timer;
    for (const std::vector<double>* list : {&clocks, &waits})
        for (const double s : *list) least = std::min(least, s);
    return least == kNever ? 0.0 : least;
}

double BarrierGains::every(double stands) const {
    if (none()) return kNever;
    constexpr int kPlayed = 400;
    std::vector<double> ready = waits;
    double gone = 0.0, first = 0.0;
    for (int i = 0;; ++i) {
        double at = gone + timer;
        for (const double c : clocks) at = std::min(at, c * std::ceil(gone / c + 1e-9));
        std::size_t by = ready.size();
        for (std::size_t k = 0; k < ready.size(); ++k)
            if (const double t = std::max(ready[k], gone); t < at) at = t, by = k;
        if (by < ready.size()) ready[by] = at + waits[by];
        if (i == 0) first = at;
        if (i == kPlayed) return (at - first) / kPlayed;
        gone = at + stands;
    }
}

// Metres moved count on under a Barrier; one that comes round while it stands is lost (owner, 2026-12-29). ASSUMED: a chance is that share of the times, evenly spread; Boor's Iron Crown's interval
// starts when its Barrier comes; a Mobility Skill beside the main one is cast every 4 s, as for its other effects.
BarrierGains barrierGains(const ModDB& db, const Config& cfg, const EvalContext& ctx, double damaged) {
    constexpr double kRecently = 4.0, kLeast = 1e-3;
    BarrierGains out;
    const double pace = movePace(cfg, db, EvalContext{0, 0, &cfg, "", ctx.resolver});
    for (const Mod& m : db.mods()) {
        if (!m.stat.starts_with("Barrier") || !db.applies(m, ctx)) continue;
        auto clock = [&](double aSecond) {
            if (aSecond <= 0.0) return;
            out.clocks.push_back(1.0 / aSecond);
            out.from.emplace_back(m.source, 1.0 / aSecond);
        };
        auto wait = [&](double seconds) {
            out.waits.push_back(seconds);
            out.from.emplace_back(m.source, seconds);
        };
        if (m.stat == "BarrierSource" && !m.group.empty()) {
            const double seconds = std::max(kLeast, std::stod(m.group));
            out.timer = std::min(out.timer, seconds);
            out.from.emplace_back(m.source, seconds);
        }
        if (m.stat == "BarrierPerMetre") clock(m.value * pace);
        if (m.stat == "BarrierOnDefeat" && !m.group.empty()) clock(cfg.varOr("enemies defeated per second", 0.0) * std::stod(m.group) / 100.0);
        if (m.stat == "BarrierClock" && m.value > 0.0) clock(1.0 / m.value);   // a Defensive Skill's casts (load/CastEffects.cpp)
        if (m.stat == "BarrierWait" && m.value > 0.0) wait(m.value);     // Guard (load/CastEffects.cpp)
        if (m.stat == "BarrierOnDamage" && damaged > 0.0 && m.value > 0.0)
            wait(std::stod(m.group) + (100.0 / std::min(100.0, m.value) - 1.0) / damaged);
        if (m.stat == "BarrierOnMobility" && cfg.flag("used mobility skill recently") &&
            std::max(pace * kRecently, cfg.varOr("metres moved recently", cfg.flag("moved recently") ? BarrierGains::kNever : 0.0)) > m.value)
            clock(cfg.varOr("mobility casts per second", 1.0 / kRecently));
    }
    return out;
}

} // namespace tob
