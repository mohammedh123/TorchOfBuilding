// Defences a cast gives for a few seconds ("CastEffect" mods, ModParserDefenceLines.cpp), as their average over the casts.
//
// The group is "<stat>|<seconds>|<holds or fades>|<own, empower or elixir>": the stat it gives, for how long (0: as long as the
// skill's own effect), whether it stays or falls evenly to 0, and which casts give it (the skill it supports, any
// Empower Skill, or any Elixir Skill: mechanics/Elixirs.cpp). A cast comes every cycle of the skill's buff (LoadContext::empowerUptime). ASSUMED: cast whenever ready.

#include "CastAverage.h"
#include "LoadContext.h"
#include "tob/SkillDps.h"

#include <algorithm>
#include <cmath>
#include <sstream>
#include <string>
#include <vector>

namespace tob::load {

namespace {

std::vector<std::string> parts(const std::string& group) {
    std::vector<std::string> out;
    std::istringstream in(group);
    for (std::string part; std::getline(in, part, '|');) out.push_back(part);
    return out;
}

} // namespace

// What casting `buff`'s skill gives through its supports, and Forced Start's Energy Shield Charge at each cast.
void LoadContext::ownCastEffects(const EmpowerBuff& buff, double uptime, double cycle) {
    if (uptime <= 0.0) return;   // never cast
    std::vector<Mod> given;
    double firm = 0.0;
    bool charges = false, skin = false;
    for (const Mod& m : b.mods.mods()) {
        if (m.stat == "ShieldChargeOnCast" && m.source == "Defensive: " + buff.name) charges = true;
        if (m.stat == "StoneskinShield" && m.source == "Defensive: " + buff.name) skin = true;
        if (m.skillScope != buff.name) continue;
        if (m.stat == "ShieldChargeFirmOnCast") firm = std::max(firm, m.value);
        const auto part = parts(m.group);
        if (m.stat != "CastEffect" || part.size() != 4 || part[3] != "own") continue;
        const double seconds = std::stod(part[1]);
        Mod mod = m;
        mod.stat = part[0];
        mod.group.clear();
        mod.skillScope.clear();
        mod.value *= seconds > 0.0 ? castAverage(seconds, part[2] == "fades", cycle) : uptime;
        if (mod.value != 0.0) given.push_back(std::move(mod));
    }
    if (skin && cycle > 0.0) {   // each cast makes it whole again
        Mod every{};
        every.stat = "StoneskinEvery";
        every.type = ModType::Base;
        every.value = cycle;
        every.source = buff.name;
        given.push_back(std::move(every));
    }
    if (charges && cycle > 0.0) {
        Mod start{};
        start.stat = "ShieldChargeStart";
        start.type = ModType::Base;
        start.value = cycle;
        start.group = "Time";
        start.source = buff.name;
        if (firm > 0.0) {   // Defense Layers: the charge it starts is kept
            given.push_back(start);
            given.back().stat = "ShieldChargeFirm";
            given.back().value = firm;
            given.back().group.clear();
        }
        given.push_back(std::move(start));
    }
    for (Mod& m : given) b.mods.add(std::move(m));
}

// "+100% chance to gain a Barrier upon casting a Defensive Skill" (an Ethereal Prism): one a cast, at that share of them (Barrier.cpp).
void LoadContext::barrierOnDefensive(const std::string& name, double cycle) {
    double chance = 0.0;
    for (const Mod& m : b.mods.mods())
        if (m.stat == "BarrierOnDefensive") chance += m.value;
    if (chance <= 0.0 || cycle <= 0.0) return;
    Mod clock{};
    clock.stat = "BarrierClock";
    clock.type = ModType::Base;
    clock.value = cycle / std::min(1.0, chance / 100.0);
    clock.source = name;
    b.mods.add(std::move(clock));
}

// Guard: "Every 5 time(s) the supported skill is used, gains a Barrier if there's no Barrier. Interval: 6 s", on whichever slotted
// Channeled Skill you keep channeling, beside the main skill too: each of its casts, at its Cast (or Attack) Speed, is a use (owner,
// 2026-12-29), so one comes every N casts, at the soonest every interval. Its rate is worked out as if it were the main skill;
// on the main skill itself the interval is taken (5 casts take longer only under 0.84 a second).
void LoadContext::guardBarriers() {
    static const Re kGuard(R"(every (\d+) times?(?:\(s\))? the supported skill is used, gains a barrier if there's no barrier\. interval: ([\d.]+) ?s)", Re::NoCase);
    for (const auto& slot : arr(skills, "active")) {
        if (!slot.is_object() || !slot.value("enabled", true)) continue;
        const std::string name = slot.value("name", "");
        const nlohmann::json* card = name.empty() ? nullptr : data.skill(name);
        if (!card || !(slotTags(data, *card, arr(slot, "supports")) & bit(SkillTag::Channeled)) || !slotUsed(slot)) continue;
        for (const auto& sup : arr(slot, "supports")) {
            const nlohmann::json* support = sup.is_object() && sup.value("enabled", true) ? data.skill(sup.value("name", "")) : nullptr;
            if (!support) continue;
            for (const auto& l : levelText(*support, sup.value("level", kBaseSkillLevel))) {
                std::smatch m;
                const std::string line = l.is_string() ? l.get<std::string>() : "";
                if (!rxSearch(line, m, kGuard)) continue;
                Mod wait{};
                wait.stat = "BarrierWait";
                wait.type = ModType::Base;
                wait.value = std::stod(m[2].str());
                if (name != b.main.name && !skills.contains("real_main")) {   // that skill's own load does not ask again
                    nlohmann::json other = build;
                    other["skills"] = skills;
                    other["skills"]["main"] = name;
                    other["skills"]["real_main"] = b.main.name;
                    other["skills"]["uses_only"] = true;
                    const double casts = calculateMainSkillDps(loadBuild(data, other)).castsPerSecond;
                    if (casts <= 0.0) continue;
                    wait.value = std::max(wait.value, std::stod(m[1].str()) / casts);
                }
                wait.source = "Support: " + sup.value("name", "");
                Mod source = wait;
                source.stat = "BarrierSource";
                source.type = ModType::Flag;
                source.value = 1.0;
                b.mods.add(std::move(wait));
                b.mods.add(std::move(source));
            }
        }
    }
}

// What any Empower Skill's cast gives (Mad Doctor's Silver-Plated Lung), and Full Load's doubled Regain, which an Empower or a
// Defensive Skill gives at the first cast once its interval is over. The cycles are the shortest ones, 0 with no such skill.
void LoadContext::anyCastEffects(double empowerCycle, double empowerOrDefensiveCycle) {
    std::vector<Mod> given;
    for (const Mod& m : b.mods.mods()) {
        const auto part = parts(m.group);
        if (m.stat == "CastEffect" && part.size() == 4 && part[3] == "empower") {
            given.push_back(m);
            given.back().stat = part[0];
            given.back().group.clear();
            given.back().value *= castAverage(std::stod(part[1]), part[2] == "fades", empowerCycle);
        } else if (m.stat == "RegainDoubledOnCast" && part.size() == 2 && empowerOrDefensiveCycle > 0.0) {
            const double interval = std::stod(part[1]);
            given.push_back(m);
            given.back().stat = "RegainDoubled";
            given.back().group.clear();
            given.back().value = 100.0 * castAverage(std::stod(part[0]), false, empowerOrDefensiveCycle * std::ceil(interval / empowerOrDefensiveCycle - 1e-9));
        }
    }
    for (Mod& m : given)
        if (m.value != 0.0) b.mods.add(std::move(m));
}

} // namespace tob::load
