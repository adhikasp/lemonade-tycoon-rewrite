#pragma once
// Scripted strategies for headless balance runs. They see only public information
// (state, public forecast, public config), never realized weather or customers.
#include "festival.h"

#include <string_view>

namespace lt::fest {

enum class Policy { SuburbMargin, StationThroughput, FestivalBet, Adaptive, Idle };
inline constexpr int nPolicies = 5;

std::string_view policyName(Policy);
Plan decide(const Config&, const State&, Policy);

// Play one whole week with a policy against the real engine. Never fails: an
// unaffordable plan is trimmed, then emptied, so the week always finishes.
State playWeek(const Config&, uint64_t seed, Policy);

// Public-information estimate of cups a stand could sell at a price (used by policies).
int expectedCups(const Config&, const State&, int loc, int priceCents, bool finale, bool service);

}  // namespace lt::fest
