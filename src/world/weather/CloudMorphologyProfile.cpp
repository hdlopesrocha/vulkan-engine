#include "src/world/weather/CloudMorphologyProfile.hpp"

#include <cctype>

const char* const kCloudMorphologyProfileNames[kCloudMorphologyProfileCount] = {
    "Cumulus",
    "Towering Cumulus",
    "Cumulonimbus",
    "Stratocumulus",
    "Stratus",
    "Cirrus",
};

namespace {

int clampedIndex(CloudMorphologyProfile profile) {
    const int index = static_cast<int>(profile);
    if (index < 0 || index >= kCloudMorphologyProfileCount) return 0;
    return index;
}

std::string normalizedKey(const std::string& text) {
    std::string key;
    for (unsigned char c : text) {
        if (c == ' ' || c == '_' || c == '-' || c == '\t') continue;
        key.push_back(static_cast<char>(std::tolower(c)));
    }
    return key;
}

} // namespace

const char* cloudMorphologyProfileSlug(CloudMorphologyProfile profile) {
    switch (profile) {
        case CloudMorphologyProfile::Cumulus: return "cumulus";
        case CloudMorphologyProfile::ToweringCumulus: return "towering-cumulus";
        case CloudMorphologyProfile::Cumulonimbus: return "cumulonimbus";
        case CloudMorphologyProfile::Stratocumulus: return "stratocumulus";
        case CloudMorphologyProfile::Stratus: return "stratus";
        case CloudMorphologyProfile::Cirrus: return "cirrus";
        case CloudMorphologyProfile::Count: break;
    }
    return "cumulus";
}

const char* cloudMorphologyProfileDisplayName(CloudMorphologyProfile profile) {
    return kCloudMorphologyProfileNames[clampedIndex(profile)];
}

bool cloudMorphologyProfileFromString(const std::string& text,
                                      CloudMorphologyProfile& out) {
    const std::string key = normalizedKey(text);
    if (key == "cumulus" || key == "cu" || key == "0") {
        out = CloudMorphologyProfile::Cumulus;
        return true;
    }
    if (key == "toweringcumulus" || key == "towering" || key == "tcu" ||
        key == "1") {
        out = CloudMorphologyProfile::ToweringCumulus;
        return true;
    }
    if (key == "cumulonimbus" || key == "cb" || key == "storm" || key == "2") {
        out = CloudMorphologyProfile::Cumulonimbus;
        return true;
    }
    if (key == "stratocumulus" || key == "sc" || key == "3") {
        out = CloudMorphologyProfile::Stratocumulus;
        return true;
    }
    if (key == "stratus" || key == "st" || key == "4") {
        out = CloudMorphologyProfile::Stratus;
        return true;
    }
    if (key == "cirrus" || key == "ci" || key == "5") {
        out = CloudMorphologyProfile::Cirrus;
        return true;
    }
    return false;
}
