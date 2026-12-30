// One skill's effect from several places: only the strongest applies, across every source (owner, 2026-12-30).
#include "build_fixtures.h"

using namespace tob;
using namespace buildtest;
using Catch::Approx;

namespace {

struct Slot {
    const char* list;   // "active" or "passive"
    const char* name;
    int level = 20;
    std::vector<const char*> supports;
};

// A spell build with these skills slotted, a line on each of these sources, and nothing else.
BuildState withCopies(const std::vector<Slot>& slots, const std::vector<std::string>& lines, const std::vector<std::string>& flagsOff = {}) {
    nlohmann::json build = attackBuild(false, false);
    build["skills"]["active"] = {{{"name", build["skills"]["main"]}}};
    build["skills"]["passive"] = nlohmann::json::array();
    for (const Slot& s : slots) {
        nlohmann::json supports = nlohmann::json::array();
        for (const char* sup : s.supports) supports.push_back({{"name", sup}, {"level", 20}});
        build["skills"][s.list].push_back({{"name", s.name}, {"level", s.level}, {"supports", supports}});
    }
    int n = 0;
    for (const std::string& l : lines) build["items"].push_back({{"slot", "Ring 1"}, {"name", "Test " + std::to_string(++n)}, {"lines", {l}}});
    for (const std::string& f : flagsOff) build["config"]["flags_off"].push_back(f);
    return loadBuild(gameData(), build);
}

// Each stat's total from the lines of this skill, wherever they come from.
std::map<std::string, double> effectOf(const BuildState& b, const std::string& skill) {
    const EvalContext ctx{0, 0, &b.config, "", nullptr};
    std::map<std::string, double> out;
    for (const Mod& m : b.mods.mods()) {
        CHECK(m.source.find('\x01') == std::string::npos);
        const auto colon = m.source.find(": ");
        if (colon == std::string::npos || m.source.starts_with("Support: ") || m.source.starts_with("Gear: ")) continue;
        std::string name = m.source.substr(colon + 2);
        for (const char* end : {" Buff", " Origin"})
            if (name.ends_with(end)) name.erase(name.size() - std::string(end).size());
        if (normalizeText(name).ends_with(normalizeText(skill)) && b.mods.applies(m, EvalContext{~TagMask{0}, static_cast<DamageTypeMask>(~0u), &b.config, "", nullptr})) out[m.stat] += m.value * b.mods.effectScale(m, ctx);
    }
    return out;
}

void same(const std::map<std::string, double>& a, const std::map<std::string, double>& b) {
    REQUIRE(!b.empty());
    REQUIRE(a.size() == b.size());
    for (const auto& [stat, v] : b) {
        INFO(stat);
        REQUIRE(a.contains(stat));
        CHECK(a.at(stat) == Approx(v));
    }
}

} // namespace

TEST_CASE("Strongest copy: a buff, Focus, Origin or Dew from several places counts once") {
    struct Case {
        const char *list, *slot, *skill, *line;   // `line` with %d for its level
    };
    for (const Case& c : {Case{"active", "Aim", "Aim", "Triggers Lv. %d Aim while standing still. Interval: 1 s"},
                          {"active", "Fearless Warcry", "Fearless Warcry", "Triggers Lv. %d Fearless Warcry when hitting an enemy. Interval: 8 s"},
                          {"active", "Secret Origin Unleash", "Secret Origin Unleash", "Triggers Lv. %d Secret Origin Unleash every 6s"},
                          {"passive", "Precise: Corrosion Focus", "Precise: Corrosion Focus", "Gains Lv. %d Precise: Corrosion Focus Buff"},
                          {"passive", "Summon Fire Magus", "Summon Fire Magus", "Gains the Origin of Spirit Magus Effect of a Lv. %d Fire Magus"},
                          {"passive", "Precise: Weapon Amplification", "Weapon Amplification", "You have a Lv. %d Weapon Amplification"}}) {
        INFO(c.skill);
        auto line = [&](int level) {
            std::string s = c.line;
            return s.replace(s.find("%d"), 2, std::to_string(level));
        };
        const auto slot = effectOf(withCopies({{c.list, c.slot, 20}}, {}), c.skill);
        const auto low = effectOf(withCopies({}, {line(10)}), c.skill), high = effectOf(withCopies({}, {line(35)}), c.skill);
        same(effectOf(withCopies({}, {line(10), line(35), line(10)}), c.skill), high);   // gear, a slate, a Pactspirit...
        same(effectOf(withCopies({{c.list, c.slot, 20}}, {line(35), line(10)}), c.skill), high);
        same(effectOf(withCopies({{c.list, c.slot, 20}}, {line(10)}), c.skill), slot);
    }
    const char* dew = "You have Lv. 20 Swiftness Dew and Resistance Dew";
    same(effectOf(withCopies({}, {dew, dew}), "Swiftness Dew"), effectOf(withCopies({}, {dew}), "Swiftness Dew"));
}

TEST_CASE("Strongest copy: a slotted copy is weighed with its supports, and keeps them to itself") {
    const std::string gear = "You have a Lv. 21 Weapon Amplification";
    const std::vector<Slot> plain{{"passive", "Weapon Amplification", 20}}, supported{{"passive", "Weapon Amplification", 20, {"Aura Amplification"}}};
    same(effectOf(withCopies(plain, {gear}), "Weapon Amplification"), effectOf(withCopies({}, {gear}), "Weapon Amplification"));
    same(effectOf(withCopies(supported, {gear}), "Weapon Amplification"), effectOf(withCopies(supported, {}), "Weapon Amplification"));
    const std::string strong = "You have a Lv. 60 Weapon Amplification";
    same(effectOf(withCopies(supported, {strong}), "Weapon Amplification"), effectOf(withCopies({}, {strong}), "Weapon Amplification"));
}

TEST_CASE("Strongest copy: a copy under a condition gives way while it does not hold") {
    const char *cond = "You have a Lv. 35 Weapon Amplification when at Full Mana", *always = "You have a Lv. 20 Weapon Amplification";
    const auto strong = effectOf(withCopies({}, {"You have a Lv. 35 Weapon Amplification"}), "Weapon Amplification");
    const auto weak = effectOf(withCopies({}, {always}), "Weapon Amplification");
    for (bool full : {true, false}) {
        INFO(full);
        std::vector<BuildState> builds{withCopies({}, {cond, always}), withCopies({{"passive", "Weapon Amplification", 20}}, {cond})};
        for (BuildState& b : builds) {
            b.config.flags["full mana"] = full;
            same(effectOf(b, "Weapon Amplification"), full ? strong : weak);
        }
    }
}
