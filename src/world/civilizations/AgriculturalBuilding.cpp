#include "src/world/civilizations/AgriculturalBuilding.hpp"

#include <cmath>
#include <utility>

#include "src/world/civilizations/detail/PlanJson.hpp"

const char* agriculturalBuildingTypeName(AgriculturalBuilding::Type t) {
    switch (t) {
        case AgriculturalBuilding::Type::Farmhouse: return "farmhouse";
        case AgriculturalBuilding::Type::EstateHouse: return "estate-house";
        case AgriculturalBuilding::Type::VillaRustica: return "villa-rustica";
        case AgriculturalBuilding::Type::Barn: return "barn";
        case AgriculturalBuilding::Type::Stable: return "stable";
        case AgriculturalBuilding::Type::AnimalShelter: return "animal-shelter";
        case AgriculturalBuilding::Type::Granary: return "granary";
        case AgriculturalBuilding::Type::Espigueiro: return "espigueiro";
        case AgriculturalBuilding::Type::Shed: return "shed";
        case AgriculturalBuilding::Type::Workshop: return "workshop";
        case AgriculturalBuilding::Type::WineCellar: return "wine-cellar";
        case AgriculturalBuilding::Type::OlivePress: return "olive-press";
        case AgriculturalBuilding::Type::Mill: return "mill";
        case AgriculturalBuilding::Type::WaterMill: return "water-mill";
        case AgriculturalBuilding::Type::WindMill: return "wind-mill";
        case AgriculturalBuilding::Type::DryingFloor: return "drying-floor";
        case AgriculturalBuilding::Type::Storage: return "storage";
        case AgriculturalBuilding::Type::Eira: return "eira";
        case AgriculturalBuilding::Type::Pombal: return "pombal";
        case AgriculturalBuilding::Type::Palheiro: return "palheiro";
    }
    return "barn";
}
AgriculturalBuilding::Type agriculturalBuildingTypeFromName(const std::string& s) {
    static const std::pair<const char*, AgriculturalBuilding::Type> table[] = {
        {"farmhouse", AgriculturalBuilding::Type::Farmhouse},
        {"estate-house", AgriculturalBuilding::Type::EstateHouse},
        {"villa-rustica", AgriculturalBuilding::Type::VillaRustica},
        {"barn", AgriculturalBuilding::Type::Barn},
        {"stable", AgriculturalBuilding::Type::Stable},
        {"animal-shelter", AgriculturalBuilding::Type::AnimalShelter},
        {"granary", AgriculturalBuilding::Type::Granary},
        {"espigueiro", AgriculturalBuilding::Type::Espigueiro},
        {"shed", AgriculturalBuilding::Type::Shed},
        {"workshop", AgriculturalBuilding::Type::Workshop},
        {"wine-cellar", AgriculturalBuilding::Type::WineCellar},
        {"olive-press", AgriculturalBuilding::Type::OlivePress},
        {"mill", AgriculturalBuilding::Type::Mill},
        {"water-mill", AgriculturalBuilding::Type::WaterMill},
        {"wind-mill", AgriculturalBuilding::Type::WindMill},
        {"drying-floor", AgriculturalBuilding::Type::DryingFloor},
        {"storage", AgriculturalBuilding::Type::Storage},
        {"eira", AgriculturalBuilding::Type::Eira},
        {"pombal", AgriculturalBuilding::Type::Pombal},
        {"palheiro", AgriculturalBuilding::Type::Palheiro},
    };
    for (const auto& [name, type] : table) if (s == name) return type;
    return AgriculturalBuilding::Type::Barn;
}
bool AgriculturalBuilding::valid() const {
    return !id.empty() && size.x > 0.2f && size.y > 0.2f && size.z > 0.2f &&
           std::isfinite(position.x) && std::isfinite(position.y) && std::isfinite(position.z);
}
geojson::Value AgriculturalBuilding::toJson() const {
    geojson::Value o = planjson::makeObject();
    planjson::setString(o, "id", id);
    planjson::setString(o, "type", agriculturalBuildingTypeName(type));
    planjson::setVec3(o, "position", position);
    planjson::setVec3(o, "size", size);
    planjson::setNumber(o, "rotationDeg", rotationDeg);
    planjson::setBool(o, "generatedByResidential", generatedByResidential);
    planjson::setBool(o, "connectedToAccessPath", connectedToAccessPath);
    planjson::setString(o, "functionalRole", functionalRole);
    planjson::setString(o, "label", label);
    return o;
}
bool AgriculturalBuilding::fromJson(const geojson::Value& v) {
    if (!v.isObject()) return false;
    planjson::readString(v, "id", id);
    std::string t;
    if (planjson::readString(v, "type", t)) type = agriculturalBuildingTypeFromName(t);
    planjson::readVec3(v, "position", position);
    planjson::readVec3(v, "size", size);
    planjson::readFloat(v, "rotationDeg", rotationDeg);
    planjson::readBool(v, "generatedByResidential", generatedByResidential);
    planjson::readBool(v, "connectedToAccessPath", connectedToAccessPath);
    planjson::readString(v, "functionalRole", functionalRole);
    planjson::readString(v, "label", label);
    return true;
}
