// The circles the skill covers, for the Sheet's Area tab: shown only, the dummy is always inside. Burst's, Vendetta's and
// the Shadows' are added where their radius is worked out (SkillDps.cpp, Sheet.cpp, ShadowStrike.cpp).
// Steps of CalcContext::run (SkillDps.cpp), in its order; CalcContext.h holds what they share.

#include "CalcContext.h"

#include <algorithm>

namespace tob::calc {

// Skill Area scales the area, base x (1 + bonuses) x each additional, so the radius by its square root (tlidb's Area manual;
// owner, 2026-12-30, in place of the 2026-11-08 ruling): radiusForArea.
// Only a base radius a source states is drawn: tlidb gives Hound's Fangs' Massive Fang its 8 m and no other skill's.
// Before giving a "Radius" to a skill with a "+X% base radius" support (Hammer of Ash: Upheaval, Ice Shot: Ice Blast,
// Lightning Storm: Surging Thunder ...), those lines must be read here: they are inert in the parser.
void CalcContext::skillAreas() {
    const bool minionArea = std::ranges::any_of(s.minions.skills, [](const auto& m) { return (m.tags & bit(SkillTag::Area)) != 0; });
    r.areaSkill = (s.tags & bit(SkillTag::Area)) != 0 || minionArea;
    const double scale = std::max(0.0, (1.0 + db.sum(ModType::Increased, {"SkillArea"}, ctx) / 100.0) * db.more({"SkillArea"}, ctx));
    if (s.areaRadius > 0.0) r.areas.push_back({"", s.areaRadius, radiusForArea(s.areaRadius, scale)});
    // Thunderbolt Overload's explosion, measured (owner's clips, 2026-12-30; Projectiles.cpp).
    if (s.projectiles.throwJumps > 0.0) r.areas.push_back({"", kThunderboltRadius, thunderboltRadius()});
    if (s.massiveFangRadius > 0.0 && base("VolleyFangs") <= 0.0)   // Volley fires no Massive Fang
        r.areas.push_back({"Massive Fang", s.massiveFangRadius, radiusForArea(s.massiveFangRadius, scale)});
}

} // namespace tob::calc
