#include "src/world/civilizations/GardenWaterFeature.hpp"
#include <cmath>
#include "src/world/civilizations/detail/PlanJson.hpp"

const char* gardenWaterFeatureTypeName(GardenWaterFeature::Type t) {
    switch (t) {
        case GardenWaterFeature::Type::Fountain: return "fountain";
        case GardenWaterFeature::Type::Basin: return "basin";
        case GardenWaterFeature::Type::Pool: return "reflecting-pool";
        case GardenWaterFeature::Type::Rill: return "rill";
        case GardenWaterFeature::Type::Channel: return "channel";
        case GardenWaterFeature::Type::Canal: return "canal";
        case GardenWaterFeature::Type::Pond: return "pond";
        case GardenWaterFeature::Type::Cascade: return "cascade";
        case GardenWaterFeature::Type::WaterStairs: return "water-stairs";
        case GardenWaterFeature::Type::IrrigationChannel: return "irrigation-channel";
        case GardenWaterFeature::Type::Well: return "well";
        case GardenWaterFeature::Type::Reservoir: return "reservoir";
        case GardenWaterFeature::Type::Aqueduct: return "aqueduct";
    }
    return "fountain";
}
GardenWaterFeature::Type gardenWaterFeatureTypeFromName(const std::string& s) {
    if (s == "basin") return GardenWaterFeature::Type::Basin;
    if (s == "reflecting-pool" || s == "pool") return GardenWaterFeature::Type::Pool;
    if (s == "rill") return GardenWaterFeature::Type::Rill;
    if (s == "channel") return GardenWaterFeature::Type::Channel;
    if (s == "canal") return GardenWaterFeature::Type::Canal;
    if (s == "pond") return GardenWaterFeature::Type::Pond;
    if (s == "cascade") return GardenWaterFeature::Type::Cascade;
    if (s == "water-stairs") return GardenWaterFeature::Type::WaterStairs;
    if (s == "irrigation-channel") return GardenWaterFeature::Type::IrrigationChannel;
    if (s == "well") return GardenWaterFeature::Type::Well;
    if (s == "reservoir") return GardenWaterFeature::Type::Reservoir;
    if (s == "aqueduct") return GardenWaterFeature::Type::Aqueduct;
    return GardenWaterFeature::Type::Fountain;
}
bool GardenWaterFeature::valid() const {
    return !id.empty() && size.x > 0.05f && size.y > 0.05f && size.z > 0.05f &&
           std::isfinite(position.x) && std::isfinite(position.y) && std::isfinite(position.z);
}
geojson::Value GardenWaterFeature::toJson() const {
    geojson::Value o = planjson::makeObject();
    planjson::setString(o, "id", id);
    planjson::setString(o, "type", gardenWaterFeatureTypeName(type));
    planjson::setVec3(o, "position", position);
    planjson::setVec3(o, "size", size);
    planjson::setInt(o, "terraceLevel", terraceLevel);
    planjson::setBool(o, "central", central);
    planjson::setBool(o, "ornamental", ornamental);
    planjson::setString(o, "label", label);
    return o;
}
bool GardenWaterFeature::fromJson(const geojson::Value& v) {
    if (!v.isObject()) return false;
    planjson::readString(v, "id", id);
    std::string s;
    if (planjson::readString(v, "type", s)) type = gardenWaterFeatureTypeFromName(s);
    planjson::readVec3(v, "position", position);
    planjson::readVec3(v, "size", size);
    planjson::readInt(v, "terraceLevel", terraceLevel);
    planjson::readBool(v, "central", central);
    planjson::readBool(v, "ornamental", ornamental);
    planjson::readString(v, "label", label);
    return valid();
}
