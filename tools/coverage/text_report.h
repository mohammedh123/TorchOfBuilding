#pragma once

#include "tob/Build.h"

#include <iosfwd>
#include <string>

namespace coverage {

void reportUnsupported(std::ostream& out, const tob::LineReport& line);
void reportInert(std::ostream& out, const tob::BuildState& build);
void textReport(std::ostream& out, const tob::GameData& data, const nlohmann::json& build,
                const std::string& stat, bool requireStat = false);

} // namespace coverage
