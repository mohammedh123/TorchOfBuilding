#pragma once

#include <string>

namespace tob {

// What casts a Restoration Skill (owner, 2026-12-25): you, at Low Life, or its trigger, when the trigger's own condition is met.
struct RestorationTrigger {
    enum class On {
        Life,     // Life under `below` %, with no Restoration Skill active: by hand, Activation Medium: Life and Rejuvenation
        Shield,   // Energy Shield under `below` %
        Severe,   // a Severe Injury
        Ready,    // whenever it can be, whatever your Life: Perpetual Motion, Elite, Boss, Preparation and the event Media
    };
    On on = On::Life;
    double below = 100.0;
    std::string medium;   // the Activation Medium (or Preparation) that casts it, if any
};

} // namespace tob
