#pragma once
#include "srcstats/core.h"
#include <string_view>

namespace srcstats {
using SlotLookup = std::function<int(int userId)>;
// Returns the number of rows replaced. Malformed packets have no side effects.
size_t MergeScores(Snapshot& snapshot, std::string_view packet, const SlotLookup& lookup);
void RepairNativeKills(Player& player);
std::wstring FormatKills(std::int64_t kills);
}
