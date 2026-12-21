#include "src/world/weather/document/DailyCyclePhase.hpp"

#include <algorithm>
#include <cctype>

namespace {
std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}
} // namespace

const char* dailyCyclePhaseName(DailyCyclePhase value) {
    return kDailyCyclePhaseNames[std::clamp(static_cast<int>(value), 0,
                                            kDailyCyclePhaseCount - 1)];
}

bool dailyCyclePhaseFromName(const std::string& name, DailyCyclePhase& out) {
    const std::string n = lower(name);
    for (int i = 0; i < kDailyCyclePhaseCount; ++i) {
        std::string candidate = lower(kDailyCyclePhaseNames[i]);
        candidate.erase(std::remove(candidate.begin(), candidate.end(), ' '),
                        candidate.end());
        std::string key = n;
        key.erase(std::remove(key.begin(), key.end(), ' '), key.end());
        if (key == candidate) {
            out = static_cast<DailyCyclePhase>(i);
            return true;
        }
    }
    return false;
}
