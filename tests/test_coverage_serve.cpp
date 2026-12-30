// tob_coverage --serve (tools/coverage/serve.h).
#include "build_fixtures.h"
#include "json_report.h"
#include "serve.h"
#include "text_report.h"

#include <sstream>

using namespace tob;
using namespace buildtest;

namespace {

std::vector<std::string> answers(const GameData& data, const std::string& requests) {
    std::istringstream in(requests);
    std::ostringstream out;
    coverage::serve(data, in, out, "1.2.3");
    std::vector<std::string> lines;
    std::istringstream read(out.str());
    for (std::string line; std::getline(read, line);) lines.push_back(line);
    return lines;
}

std::string request(const std::string& id, const nlohmann::json& build) {
    return "{\"id\":" + id + ",\"build\":" + build.dump() + "}\n";
}

} // namespace

TEST_CASE("Coverage serve: each result is the build's own --json, whatever came before it") {
    const GameData data = attackData();
    const nlohmann::json plain = attackBuild(false, false), dual = attackBuild(true, true);
    nlohmann::json lined = plain;
    lined["extra_lines"] = {"+50% damage", "no such line"};
    const std::vector<nlohmann::json> order = {plain, lined, dual, plain, dual, lined, plain};
    std::string requests;
    for (std::size_t i = 0; i < order.size(); ++i) requests += request(std::to_string(i), order[i]);
    const std::vector<std::string> got = answers(data, requests);
    REQUIRE(got.size() == order.size());
    for (std::size_t i = 0; i < order.size(); ++i)
        CHECK(got[i] == "{\"id\":" + std::to_string(i) + ",\"result\":" +
                            coverage::dumpReport(coverage::buildReport(data, order[i], "1.2.3")) + "}");
}

TEST_CASE("Coverage serve: a bad request answers with an error and the next one is served") {
    const GameData data = attackData();
    const std::string good = request("\"after\"", attackBuild(false, false));
    const std::string id = R"({"z":1,"a":["\u4e2d",null,2.5]})";
    std::string deep(100000, '[');
    deep.append(100000, ']');
    const std::vector<std::string> got = answers(data, "\n  \r\nnot json\n5\n{\"build\":{}}\n{\"id\":7}\n{\"id\":" + id +
                                                           ",\"build\":5}\n{\"id\":" + deep + "}\n" + good);
    REQUIRE(got.size() == 7);
    std::vector<nlohmann::ordered_json> j;
    for (const std::string& line : got) j.push_back(nlohmann::ordered_json::parse(line));
    for (std::size_t i : {0, 1, 3, 4, 5}) {
        CHECK(j[i].contains("error"));
        CHECK_FALSE(j[i].contains("result"));
    }
    CHECK(j[0].at("id").is_null());
    CHECK(j[1].at("id").is_null());
    CHECK(j[2].at("id").is_null());   // a build without an id
    CHECK(j[3].at("id") == 7);
    CHECK(j[4].at("id").dump() == nlohmann::ordered_json::parse(id).dump());
    CHECK(j[5].at("id").is_null());
    CHECK(j[6].at("id") == "after");
    CHECK(j[6].contains("result"));
}

TEST_CASE("Coverage serve: stat selects the single-build text report and a bad stat leaves the session usable") {
    const GameData data = attackData();
    nlohmann::json build = attackBuild(false, false);
    build["extra_lines"] = {"+50% damage", "no such line"};
    const std::vector<nlohmann::json> stats = {
        "inert", "all", "sheet", "config", "impact", "Damage", "NoSuchStat", 42, "", "inert"};
    std::string requests;
    for (std::size_t i = 0; i < stats.size(); ++i)
        requests += nlohmann::json{{"id", i}, {"build", build}, {"stat", stats[i]}}.dump() + "\n";
    const std::vector<std::string> got = answers(data, requests);
    REQUIRE(got.size() == stats.size());
    for (std::size_t i = 0; i < stats.size(); ++i) {
        const auto reply = nlohmann::json::parse(got[i]);
        CAPTURE(stats[i]);
        CHECK(reply.at("id") == i);
        if (stats[i] == "NoSuchStat" || stats[i] == 42 || stats[i] == "") {
            CHECK(reply.at("error") ==
                  (stats[i] == "NoSuchStat" ? "unknown stat: NoSuchStat" : "stat must be a non-empty string"));
            CHECK_FALSE(reply.contains("result"));
        } else {
            std::ostringstream expected;
            coverage::textReport(expected, data, build, stats[i].get<std::string>());
            REQUIRE_FALSE(expected.str().empty());
            CHECK(reply.at("result") == expected.str());
        }
    }
    CHECK(nlohmann::json::parse(got.front()).at("result") == nlohmann::json::parse(got.back()).at("result"));
}
