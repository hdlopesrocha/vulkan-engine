#include "src/world/vehicles/AutomotiveBodyCategory.hpp"

#include <cctype>

namespace {

std::string normalize(const std::string& text) {
    std::string out;
    out.reserve(text.size());
    for (char c : text) {
        if (c == ' ' || c == '-' || c == '_' || c == '.') continue;
        out.push_back(static_cast<char>(
            std::tolower(static_cast<unsigned char>(c))));
    }
    return out;
}

} // namespace

const char* automotiveBodyCategoryName(AutomotiveBodyCategory category) {
    switch (category) {
        case AutomotiveBodyCategory::Hatchback: return "hatchback";
        case AutomotiveBodyCategory::Sedan: return "sedan";
        case AutomotiveBodyCategory::SportsCoupe: return "sportscoupe";
        case AutomotiveBodyCategory::StationWagon: return "stationwagon";
        case AutomotiveBodyCategory::Suv: return "suv";
        case AutomotiveBodyCategory::Pickup: return "pickup";
        case AutomotiveBodyCategory::Supercar: return "supercar";
        case AutomotiveBodyCategory::Count: break;
    }
    return "sedan";
}

const char* automotiveBodyCategoryLabel(AutomotiveBodyCategory category) {
    switch (category) {
        case AutomotiveBodyCategory::Hatchback: return "Hatchback";
        case AutomotiveBodyCategory::Sedan: return "Sedan";
        case AutomotiveBodyCategory::SportsCoupe: return "Sports Coupé";
        case AutomotiveBodyCategory::StationWagon: return "Station Wagon";
        case AutomotiveBodyCategory::Suv: return "SUV";
        case AutomotiveBodyCategory::Pickup: return "Pickup";
        case AutomotiveBodyCategory::Supercar: return "Supercar";
        case AutomotiveBodyCategory::Count: break;
    }
    return "Sedan";
}

bool automotiveBodyCategoryFromName(const std::string& name,
                                    AutomotiveBodyCategory& out) {
    const std::string key = normalize(name);
    if (key == "hatchback" || key == "hatch" || key == "compact") {
        out = AutomotiveBodyCategory::Hatchback;
        return true;
    }
    if (key == "sedan" || key == "saloon" || key == "executivesedan") {
        out = AutomotiveBodyCategory::Sedan;
        return true;
    }
    if (key == "sportscoupe" || key == "coupe" || key == "sportcoupe" ||
        key == "sportscoupé") {
        out = AutomotiveBodyCategory::SportsCoupe;
        return true;
    }
    if (key == "stationwagon" || key == "wagon" || key == "estate" ||
        key == "touring") {
        out = AutomotiveBodyCategory::StationWagon;
        return true;
    }
    if (key == "suv" || key == "crossover") {
        out = AutomotiveBodyCategory::Suv;
        return true;
    }
    if (key == "pickup" || key == "pickuptruck" || key == "truck") {
        out = AutomotiveBodyCategory::Pickup;
        return true;
    }
    if (key == "supercar" || key == "hypercar" || key == "exotic") {
        out = AutomotiveBodyCategory::Supercar;
        return true;
    }
    return false;
}

int automotiveBodyCategoryCount() {
    return static_cast<int>(AutomotiveBodyCategory::Count);
}
