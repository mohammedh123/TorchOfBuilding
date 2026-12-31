#include "tob/EmptyEntries.h"

#include <nlohmann/json.hpp>

#include <algorithm>

// Null entries from other tools: see tob/EmptyEntries.h.

namespace tob {
namespace {

using json = nlohmann::json;

constexpr const char* kPlaced[] = {"talents", "pactspirits"};   // the index says which page or slot it is
constexpr const char* kListed[] = {"items",           "inventory",         "hero_memories", "memory_inventory",
                                   "prism_inventory", "inverse_inventory", "slates"};

bool isNull(const json& entry) { return entry.is_null(); }

template <typename Json>
Json* listOf(Json& parts, const char* key) {
    if (!parts.is_object()) return nullptr;
    const auto it = parts.find(key);
    return it != parts.end() && it->is_array() ? &*it : nullptr;
}

bool anyNull(const json& parts) {
    auto holds = [&](const char* key) {
        const json* list = listOf(parts, key);
        return list && std::ranges::any_of(*list, isNull);
    };
    return std::ranges::any_of(kPlaced, holds) || std::ranges::any_of(kListed, holds);
}

json emptyPage(std::size_t index) {
    return {{"board", ""}, {"core", json::array()}, {"nodes", json::array()}, {"slot", index == 0 ? "main" : index == 1 ? "sub" : "advanced"}};
}

void fill(json& parts) {
    if (json* pages = listOf(parts, "talents"))
        for (std::size_t i = 0; i < pages->size(); ++i)
            if ((*pages)[i].is_null()) (*pages)[i] = emptyPage(i);
    if (json* pacts = listOf(parts, "pactspirits"))
        for (json& p : *pacts)
            if (p.is_null()) p = {{"kind", "custom"}, {"name", ""}, {"lines", json::array()}};
    for (const char* key : kListed)
        if (json* list = listOf(parts, key)) list->erase(std::remove_if(list->begin(), list->end(), isNull), list->end());
}

// The other loadouts' parts, each given to `use`.
template <typename Json, typename Use>
void eachLoadout(Json& build, Use use) {
    if (!build.is_object()) return;
    const auto loadouts = build.find("loadouts");
    if (loadouts == build.end()) return;
    if (Json* list = listOf(*loadouts, "list"))
        for (auto& loadout : *list)
            if (loadout.is_object())
                if (const auto parts = loadout.find("parts"); parts != loadout.end()) use(*parts);
}

} // namespace

bool hasNullEntries(const json& build) {
    bool found = anyNull(build);
    eachLoadout(build, [&](const json& parts) { found = found || anyNull(parts); });
    return found;
}

void fillNullEntries(json& build) {
    fill(build);
    eachLoadout(build, [](json& parts) { fill(parts); });
}

} // namespace tob
