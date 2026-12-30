#include "text_report.h"

#include "json_report.h"
#include "tob/Build.h"
#include "tob/HitSurvival.h"
#include "tob/MinionDefence.h"
#include "tob/SkillDps.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <format>
#include <map>
#include <memory>
#include <ostream>
#include <set>
#include <stdexcept>
#include <utility>

namespace coverage {
namespace {

// --stat impact: each damage-type mod dropped in turn, the DPS worked out again: the ones that change nothing (a count
// never set, a condition never true, a scope that misses), for finding lines that should add DPS but do not.
void modImpact(std::ostream& out, const tob::BuildState& b) {
    static const std::set<std::string> kDamageStats = {
        "Damage", "HitDamage", "DamageTaken", "CritRating", "CritDamage", "CritHitDamage", "AttackSpeed", "CastSpeed", "Speed",
        "Penetration", "ResistancePenetration", "GainAs", "ConvertDamage", "DoubleDamageChance", "DotDamage", "AilmentDamage",
        "MaxDamage", "MinDamage", "SkillLevel", "AddedDamageMin", "AddedDamageMax", "MaxSpellBurst", "SpellBurstChargeSpeed",
        "NumbedEffect", "NumbedExtraStacks", "ElixirEffect", "AuraEffect", "CurseEffect", "Dexterity", "Strength",
        "Intelligence", "ProjectileQuantity", "BaseDamageMin", "BaseDamageMax"};
    auto dpsOf = [](const tob::BuildState& s) {
        const tob::SkillDpsResult r = tob::calculateMainSkillDps(s);
        return r.uncappedDps > 0.0 ? r.uncappedDps : r.dps;
    };
    const double full = dpsOf(b);
    out << "DPS " << full << "\n";
    const auto& mods = b.mods.mods();
    for (std::size_t i = 0; i < mods.size(); ++i) {
        const tob::Mod& m = mods[i];
        if (!kDamageStats.contains(m.stat) || m.value == 0.0) continue;
        tob::BuildState without = b;
        without.mods.mutableMods()[i].value = 0.0;
        // A Mobility skill cast by hand all the time (the main skill only by its triggers) is its own build, loaded from
        // the same lines: drop the same line there too (its k-th copy for this one's k-th), so lines that speed it up
        // count.
        if (b.handMobility) {
            auto same = [&](const tob::Mod& a) {
                return a.source == m.source && a.stat == m.stat && a.type == m.type && a.value == m.value && a.group == m.group;
            };
            const auto nth = std::count_if(mods.begin(), mods.begin() + static_cast<std::ptrdiff_t>(i), same);
            auto jumps = std::make_shared<tob::BuildState>(*b.handMobility);
            std::ptrdiff_t seen = 0;
            for (tob::Mod& j : jumps->mods.mutableMods())
                if (same(j) && seen++ == nth) {
                    j.value = 0.0;
                    break;
                }
            without.handMobility = std::move(jumps);
        }
        const double d = dpsOf(without);
        const double change = full > 0.0 ? (full - d) / full * 100.0 : 0.0;
        std::string when;
        for (const tob::Condition& c : m.conditions)
            when += " [" + (c.var.empty() ? (c.negate ? "not " : "") + c.flag : c.var + " >= " + std::to_string(c.atLeast)) + "]";
        if (m.per) when += " [per " + m.per->var + "]";
        if (m.requiredTags) when += " [" + tob::tagMaskToString(m.requiredTags) + "]";
        if (!m.skillScope.empty()) when += " (" + m.skillScope + ")";
        out << (std::abs(change) < 1e-6 ? "ZERO  " : "      ") << std::format("{:+8.3f}%  ", change) << m.stat << " "
                  << tob::toString(m.type) << " " << m.value << "  " << m.source << when << "\n";
    }
}

void reportImpact(std::ostream& out, const tob::GameData& data, const nlohmann::json& file) {
    // The main skill, then each other Full DPS part loaded as calculateFullDps loads it.
    nlohmann::json copiesNamed;
    const nlohmann::json& build = *tob::withCopiesNamed(data, file, copiesNamed);
    const nlohmann::json skills = build.value("skills", nlohmann::json::object());
    const std::string main = skills.value("main", "");
    out << "== " << main << "\n";
    modImpact(out, tob::loadBuild(data, build));
    nlohmann::json ticked = skills.value("active", nlohmann::json::array());
    for (nlohmann::json s : skills.value("passive", nlohmann::json::array()))
        if (s.is_object()) {
            s["passive"] = true;
            ticked.push_back(std::move(s));
        }
    for (const auto& s : ticked) {
        const std::string name = s.is_object() ? s.value("name", "") : "";
        if (!s.is_object() || !s.value("full_dps", false) || name.empty() || name == main) continue;
        nlohmann::json other = build;
        other["skills"]["main"] = name;
        if (s.value("passive", false)) other["skills"]["active"].push_back(s);
        other["skills"]["real_main"] = main;
        out << "== " << name << " (Full DPS)\n";
        modImpact(out, tob::loadBuild(data, other));
    }
}

} // namespace

void reportUnsupported(std::ostream& out, const tob::LineReport& l) {
    out << "UNSUPPORTED  " << l.source << " | " << l.line << " | " << l.error << "\n";
}

void reportInert(std::ostream& out, const tob::BuildState& b) {
    for (const tob::LineReport& l : b.lines)
        if (l.ok && l.inert) out << "  INERT " << l.source << " | " << l.line << "\n";
}

void textReport(std::ostream& out, const tob::GameData& data, const nlohmann::json& build,
                const std::string& stat, bool requireStat) {
    if (stat == "impact") return reportImpact(out, data, build);
    const tob::BuildState b = tob::loadBuild(data, build);
    if (requireStat && stat != "sheet" && stat != "config" && stat != "inert" && stat != "all" &&
        std::ranges::none_of(b.mods.mods(), [&](const tob::Mod& m) { return m.stat == stat; }))
        throw std::runtime_error("unknown stat: " + stat);
    int unsupported = 0, unused = 0;
    for (const tob::LineReport& l : b.lines) {
        if (!l.ok) {
            reportUnsupported(out, l);
            ++unsupported;
            continue;
        }
        if (l.inert) continue;
        const std::set<std::string> stats = coverage::unusedStats(l.line);
        if (stats.empty()) continue;
        std::string list;
        for (const std::string& s : stats) list += (list.empty() ? "" : ", ") + s;
        out << "NOT MODELLED " << l.source << " | " << l.line << " | " << list << "\n";
        ++unused;
    }
    out << unsupported << " unsupported, " << unused << " parsed but not used\n";
    std::set<std::string> configRead;
    std::map<std::string, double> configValues;   // what each value was read as: set, or the calculation's default
    const tob::SkillDpsResult r = [&] {
        tob::ConfigReadLog log(configRead, &configValues);
        return tob::calculateMainSkillDps(b);
    }();
    out << "Main skill DPS: " << r.dps << " (hits " << r.hitDps << ", casts/s " << r.castsPerSecond << ", hits/cast "
              << r.hitsPerCast << ", Tangles " << r.tangles << ", crit " << r.critChance << " x" << r.critMultiplier
              << ", reaping " << r.reapingDps << ", deterioration " << r.deteriorationDps << ", ill omen " << r.illOmenDps << ")\n";
    // Full DPS, when skills are ticked for it: each part with its share of the time (rotation, Mobility once every 4 s).
    {
        const tob::FullDpsResult full = tob::calculateFullDps(data, build, &r);
        if (full.parts.size() > 1) {
            out << "Full DPS: " << full.dps << "\n";
            for (const tob::FullDpsPart& p : full.parts)
                out << "  " << p.skill << ": " << p.dps << " (" << p.result.dps << " at its full rate, x" << p.rotationShare << ")\n";
        }
    }
    const tob::Defences& d = r.defences;
    out << "Defences: Life " << d.maxLife << " (sealed " << d.sealedLifePercent << "%), Mana " << d.maxMana
              << " (sealed " << d.sealedManaPercent << "%), Energy Shield " << d.maxEnergyShield << "\n";
    out << "  Armor " << d.armor << " (" << d.armorReduction * 100 << "% physical, " << d.armorReductionNonPhysical * 100
              << "% other), Evasion " << d.evasion << " (" << d.evadeChance * 100 << "% evade), resistances fire "
              << d.fire.effective << "/" << d.fire.max << " cold " << d.cold.effective << "/" << d.cold.max << " lightning "
              << d.lightning.effective << "/" << d.lightning.max << " erosion " << d.erosion.effective << "/" << d.erosion.max
              << ", block " << d.attackBlock << "% attack " << d.spellBlock << "% spell at " << d.blockRatio << "%\n";
    out << "  EHP pool " << d.ehpPool << "\n";
    out << "  Mana before Life " << d.manaBeforeLife * 100 << "%\n";
    out << "  Recovery a second with half missing: Life " << d.lifeRecovery(0.5) << ", Energy Shield " << d.shieldRecovery(0.5)
              << ", Mana " << d.manaRecovery << " against " << d.manaSpent << " spent\n";
    if (!d.losses.empty())
        out << "  Own costs a second with half left: Life " << d.lifeLoss(0.5) << ", Energy Shield " << d.shieldLoss(0.5) << "\n";
    for (const tob::Defences::RestorationSkill& s : d.restorationSkills)
        out << "  " << s.name << ": restores " << s.life << " Life over " << s.seconds << " s under " << s.below << "% Life (x" << s.atLowLife
                  << " at Low Life), a charge every " << s.every << " s\n";
    for (const auto& [name, e] : {std::pair{"physical", d.physicalEhp}, {"fire", d.fireEhp}, {"cold", d.coldEhp},
                                  {"lightning", d.lightningEhp}, {"erosion", d.erosionEhp}})
        out << "  " << name << ": taken x" << e.taken << ", max hit " << e.maxHit << ", attack EHP " << e.attackEhp
                  << ", spell EHP " << e.spellEhp << ", DoT EHP " << e.dotEhp << "\n";
    if (const tob::HitSurvival s = tob::hitSurvival(d); d.injuryBuffer > 0.0 || d.held > 0.0 || d.enemyHitEvery > 0.0)
        out << "  Injury Buffer " << d.injuryBuffer << "%: hits survived after mitigation " << s.impact << " on impact, " << s.full
                  << " in full, " << s.repeated << " every " << d.enemyHitEvery << " s\n";
    for (const tob::MinionDefences& m : tob::minionDefences(b, d)) {
        out << "  Minions of " << m.skill << " (" << m.count << ", Lv. " << m.level << "): Life " << m.maxLife << ", Energy Shield " << m.maxEnergyShield
                  << ", Armor " << m.armor << " (" << m.armorReduction * 100 << "%), Life a second " << m.lifePerSecond << ", max hits";
        for (const auto& t : m.types) out << " " << t.maxHit;
        if (m.transferred > 0.0) {
            out << "; takes " << m.transferred * 100 << "% of hits on you, dies to one of";
            for (const double hit : m.yourHit) out << " " << hit;
        }
        out << "\n";
    }
    for (const tob::Defences::Seal& seal : d.seals)
        out << "  seal " << seal.skill << ": " << seal.percent << "% of " << (seal.life ? "Life" : "Mana") << "\n";
    for (const tob::AilmentDps& a : r.ailments) out << "  ailment " << a.name << ": " << a.dps << "\n";
    for (const tob::DpsFactor& f : r.factors) out << "  factor " << f.name << ": " << f.value << "\n";
    for (const auto& [section, lines] : r.breakdown.sections)
        for (const std::string& line : lines) out << "  [" << section << "] " << line << "\n";
    // --stat sheet: the Sheet tab's rows, each with the sources that add up to it (for comparing with the game's
    // character sheet and its source tooltips).
    if (stat == "sheet") {
        std::string group;
        for (const tob::SheetStat& s : r.sheet) {
            if (s.group != group) out << "  " << (group = s.group) << "\n";
            out << "    " << s.name << " = " << s.value << "\n";
            for (const tob::SheetSource& src : s.sources) out << "        " << src.value << "  " << src.source << "\n";
        }
        return;
    }
    // --stat config: every Config condition and value the calculation read, with what the build has for it (as the
    // app's Config tab lists them; "unset" reads as off or the calculation's own default).
    if (stat == "config") {
        for (const std::string& name : configRead) {
            out << "  " << name << " = ";
            if (const auto f = b.config.flags.find(name); f != b.config.flags.end()) out << (f->second ? "on" : "off");
            else if (const auto v = b.config.vars.find(name); v != b.config.vars.end()) out << v->second;
            else if (const auto used = configValues.find(name); used != configValues.end()) out << "unset (uses " << used->second << ")";
            else out << "unset";
            out << "\n";
        }
        return;
    }
    // --stat inert: the lines recognised as having no DPS effect.
    if (stat == "inert") return reportInert(out, b);
    // --stat all: every mod in the build, whether it reaches the main skill (a mod scoped to another skill is checked
    // in that skill's context), and why not: for reviewing a build line by line.
    if (stat == "all") {
        tob::EvalContext ctx;
        ctx.skillTags = b.main.tags;
        ctx.config = &b.config;
        ctx.skillName = b.main.name;
        for (const tob::Mod& m : b.mods.mods()) {
            tob::EvalContext mctx = ctx;
            if (!m.skillScope.empty()) mctx.skillName = m.skillScope;
            if (m.damageTypes) mctx.damageTypes = m.damageTypes;
            const std::string when = coverage::modWhen(m);
            const bool applies = b.mods.applies(m, mctx);
            out << "  MOD " << (applies ? "yes" : "NO ") << " " << m.stat << " " << tob::toString(m.type) << " "
                      << (applies ? b.mods.effectiveValue(m, mctx) : m.value) << "  " << m.source << when << "\n";
        }
        return;
    }
    // --stat <name>: every mod of that stat that applies to the main skill, with its value (values the
    // calculation works out itself, such as stacks it assumes, may read 0 here).
    if (!stat.empty()) {
        tob::EvalContext ctx;
        ctx.skillTags = b.main.tags;
        ctx.damageTypes = tob::bit(b.main.damageType);
        ctx.config = &b.config;
        ctx.skillName = b.main.name;
        for (const tob::Mod& m : b.mods.mods()) {
            // A mod scoped to another skill (an Empower skill's supports) is shown in that skill's context.
            tob::EvalContext mctx = ctx;
            if (!m.skillScope.empty()) mctx.skillName = m.skillScope;
            if (m.stat == stat && b.mods.applies(m, mctx)) {
                std::string when;
                for (const tob::Condition& c : m.conditions)
                    when += " [" + (c.var.empty() ? (c.negate ? "not " : "") + c.flag
                                                  : c.var + " >= " + std::to_string(c.atLeast)) + "]";
                if (m.per) when += " [per " + m.per->var + "]";
                if (m.requiredTags) when += " [" + tob::tagMaskToString(m.requiredTags) + "]";
                if (!m.skillScope.empty()) when += " (" + m.skillScope + ")";
                out << "  " << stat << " " << tob::toString(m.type) << " " << b.mods.effectiveValue(m, mctx) << "  "
                          << m.source << when << "\n";
            }
        }
    }
}

} // namespace coverage
