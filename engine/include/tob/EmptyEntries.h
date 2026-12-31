#pragma once

#include <nlohmann/json_fwd.hpp>

namespace tob {

// Other tools write an empty slot of a list as null (the published TOB1 types allow it for Pactspirits), where the
// app writes an empty entry or nothing. These turn such a null into what the app writes, in the build and in each of
// its loadouts: an empty page or Pactspirit where the place counts ("talents", "pactspirits"), no entry in the other
// lists (gear, memories, slates and the inventories). Skill and support slots stay null: that is their empty.
bool hasNullEntries(const nlohmann::json& build);
void fillNullEntries(nlohmann::json& build);

} // namespace tob
