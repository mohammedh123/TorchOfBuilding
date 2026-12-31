#include "tob/EmptyEntries.h"

#include "build_fixtures.h"

#include "tob/Upgrades.h"

#include <catch2/catch_test_macros.hpp>

#include <nlohmann/json.hpp>

// Another tool's null for an empty slot (tob/EmptyEntries.h): the build reads as with the app's own empty entries.

using namespace tob;
using namespace buildtest;
using json = nlohmann::json;

namespace {

json small() {
    return json::parse(R"({
      "character_level": 90,
      "skills": {"main": "Chain Lightning",
                 "active": [{"name": "Chain Lightning", "level": 20, "supports": [{"name": "Added Lightning Damage"}, null, null, null, null]}, null, null, null, null],
                 "passive": [null, null, null, null]},
      "items": [{"id": 1, "slot": "Main Hand", "name": "Withervine Wand", "lines": ["+60% Lightning Damage", "+20% Cast Speed"]}],
      "talents": [{"board": "Goddess_of_Knowledge", "core": [], "nodes": [[0, 2, 3]], "slot": "main"}],
      "pactspirits": [{"kind": "pact", "name": "Red Umbrella", "level": 1, "active": 10, "fates": {}}],
      "hero_memories": [{"slot": "Origin", "name": "Memory of Origin", "lines": ["+40% damage"]}],
      "slates": [],
      "config": {"flags": [], "vars": {}}
    })");
}

} // namespace

TEST_CASE("Null entries: each list reads as with nothing there") {
    const json plain = small();
    const double dps = buildDps(gameData(), plain);
    REQUIRE(dps > 0.0);
    for (const char* list : {"items", "talents", "pactspirits", "hero_memories", "slates"}) {
        INFO(list);
        json build = plain;
        build[list].push_back(nullptr);
        CHECK(hasNullEntries(build));
        CHECK(buildDps(gameData(), build) == dps);
        CHECK(calculateMainSkillDps(loadBuild(gameData(), build)).dps == calculateMainSkillDps(loadBuild(gameData(), plain)).dps);
        CHECK_FALSE(contributions(gameData(), build).empty());
    }
}

TEST_CASE("Null entries: pages and Pactspirits keep their place, other lists lose the entry, loadouts too") {
    json build = small();
    build["talents"] = json::array({nullptr, build["talents"][0], nullptr});
    build["pactspirits"] = json::array({nullptr, build["pactspirits"][0]});
    build["items"].insert(build["items"].begin(), nullptr);
    build["inventory"] = json::parse(R"([null, {"id": 1}])");
    build["loadouts"] = json::parse(R"({"active": 0, "list": [{"name": "A"}, {"name": "B", "parts": {"talents": [null], "pactspirits": [null], "items": [null]}}]})");
    const json skills = build["skills"];
    fillNullEntries(build);
    CHECK_FALSE(hasNullEntries(build));
    CHECK(build["talents"][0] == json{{"board", ""}, {"core", json::array()}, {"nodes", json::array()}, {"slot", "main"}});
    CHECK(build["talents"][1]["board"] == "Goddess_of_Knowledge");
    CHECK(build["talents"][2]["slot"] == "advanced");
    CHECK(build["pactspirits"][0] == json{{"kind", "custom"}, {"name", ""}, {"lines", json::array()}});
    CHECK(build["pactspirits"][1]["name"] == "Red Umbrella");
    CHECK(build["items"].size() == 1);
    CHECK(build["inventory"].size() == 1);
    const json& parts = build["loadouts"]["list"][1]["parts"];
    CHECK(parts["pactspirits"][0]["kind"] == "custom");
    CHECK(parts["items"].empty());
    CHECK(build["skills"] == skills);   // a skill or support slot's null is its own empty
}

TEST_CASE("Null entries: a build without any is left as it is") {
    json build = small();
    const json before = build;
    CHECK_FALSE(hasNullEntries(build));
    fillNullEntries(build);
    CHECK(build == before);
}
