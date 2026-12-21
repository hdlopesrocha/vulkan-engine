#pragma once

#include <string>

enum class DailyCyclePhase {
    Night = 0, Dawn, EarlyMorning, Morning, Noon, Afternoon, Sunset, Evening,
    Count
};

inline constexpr const char* kDailyCyclePhaseNames[] = {
    "Night", "Dawn", "Early Morning", "Morning", "Noon", "Afternoon",
    "Sunset", "Evening"};
inline constexpr int kDailyCyclePhaseCount =
    static_cast<int>(DailyCyclePhase::Count);

const char* dailyCyclePhaseName(DailyCyclePhase value);
bool dailyCyclePhaseFromName(const std::string& name, DailyCyclePhase& out);
