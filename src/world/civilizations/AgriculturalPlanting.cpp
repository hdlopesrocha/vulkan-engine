#include "src/world/civilizations/AgriculturalPlanting.hpp"

#include <cmath>

#include "src/world/civilizations/detail/PlanJson.hpp"

const char* agriculturalPlantingLayerName(AgriculturalPlanting::Layer l) {
    switch (l) {
        case AgriculturalPlanting::Layer::Tree: return "tree";
        case AgriculturalPlanting::Layer::Vine: return "vine";
        case AgriculturalPlanting::Layer::Shrub: return "shrub";
        case AgriculturalPlanting::Layer::Herbaceous: return "herbaceous";
        case AgriculturalPlanting::Layer::Pasture: return "pasture";
        case AgriculturalPlanting::Layer::GroundCover: return "ground-cover";
    }
    return "herbaceous";
}
AgriculturalPlanting::Layer agriculturalPlantingLayerFromName(const std::string& s) {
    if (s == "tree") return AgriculturalPlanting::Layer::Tree;
    if (s == "vine") return AgriculturalPlanting::Layer::Vine;
    if (s == "shrub") return AgriculturalPlanting::Layer::Shrub;
    if (s == "pasture") return AgriculturalPlanting::Layer::Pasture;
    if (s == "ground-cover") return AgriculturalPlanting::Layer::GroundCover;
    return AgriculturalPlanting::Layer::Herbaceous;
}
bool AgriculturalPlanting::valid() const {
    return !id.empty() && !cropId.empty() && radius > 0.02f && height > 0.02f &&
           std::isfinite(position.x) && std::isfinite(position.y) && std::isfinite(position.z);
}
geojson::Value AgriculturalPlanting::toJson() const {
    geojson::Value o = planjson::makeObject();
    planjson::setString(o, "id", id);
    planjson::setString(o, "cropId", cropId);
    planjson::setString(o, "layer", agriculturalPlantingLayerName(layer));
    planjson::setVec3(o, "position", position);
    planjson::setNumber(o, "radius", radius);
    planjson::setNumber(o, "height", height);
    planjson::setInt(o, "ageYears", ageYears);
    planjson::setNumber(o, "rotationDeg", rotationDeg);
    if (!growthStage.empty()) planjson::setString(o, "growthStage", growthStage);
    planjson::setString(o, "pattern", pattern);
    planjson::setInt(o, "rowIndex", rowIndex);
    planjson::setNumber(o, "spacingMeters", spacingMeters);
    if (!season.empty()) planjson::setString(o, "season", season);
    return o;
}
bool AgriculturalPlanting::fromJson(const geojson::Value& v) {
    if (!v.isObject()) return false;
    planjson::readString(v, "id", id);
    planjson::readString(v, "cropId", cropId);
    std::string layerName;
    if (planjson::readString(v, "layer", layerName)) layer = agriculturalPlantingLayerFromName(layerName);
    planjson::readVec3(v, "position", position);
    planjson::readFloat(v, "radius", radius);
    planjson::readFloat(v, "height", height);
    planjson::readInt(v, "ageYears", ageYears);
    planjson::readFloat(v, "rotationDeg", rotationDeg);
    planjson::readString(v, "growthStage", growthStage);
    planjson::readString(v, "pattern", pattern);
    planjson::readInt(v, "rowIndex", rowIndex);
    planjson::readFloat(v, "spacingMeters", spacingMeters);
    planjson::readString(v, "season", season);
    return true;
}
