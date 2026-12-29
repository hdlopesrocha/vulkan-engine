#include "src/world/civilizations/IrrigationFeature.hpp"

#include <cmath>
#include <utility>

#include "src/world/civilizations/detail/PlanJson.hpp"

const char* irrigationFeatureTypeName(IrrigationFeature::Type t) {
    switch (t) {
        case IrrigationFeature::Type::Well: return "well";
        case IrrigationFeature::Type::WaterTank: return "water-tank";
        case IrrigationFeature::Type::Reservoir: return "reservoir";
        case IrrigationFeature::Type::IrrigationChannel: return "irrigation-channel";
        case IrrigationFeature::Type::Ditch: return "irrigation-ditch";
        case IrrigationFeature::Type::Aqueduct: return "aqueduct";
        case IrrigationFeature::Type::Levada: return "levada";
        case IrrigationFeature::Type::Acequia: return "acequia";
        case IrrigationFeature::Type::WaterWheel: return "water-wheel";
        case IrrigationFeature::Type::WaterMill: return "water-mill";
        case IrrigationFeature::Type::Trough: return "water-trough";
        case IrrigationFeature::Type::Cistern: return "cistern";
    }
    return "well";
}
IrrigationFeature::Type irrigationFeatureTypeFromName(const std::string& s) {
    static const std::pair<const char*, IrrigationFeature::Type> table[] = {
        {"well", IrrigationFeature::Type::Well},
        {"water-tank", IrrigationFeature::Type::WaterTank},
        {"reservoir", IrrigationFeature::Type::Reservoir},
        {"irrigation-channel", IrrigationFeature::Type::IrrigationChannel},
        {"irrigation-ditch", IrrigationFeature::Type::Ditch},
        {"aqueduct", IrrigationFeature::Type::Aqueduct},
        {"levada", IrrigationFeature::Type::Levada},
        {"acequia", IrrigationFeature::Type::Acequia},
        {"water-wheel", IrrigationFeature::Type::WaterWheel},
        {"water-mill", IrrigationFeature::Type::WaterMill},
        {"water-trough", IrrigationFeature::Type::Trough},
        {"cistern", IrrigationFeature::Type::Cistern},
    };
    for (const auto& [name, type] : table) if (s == name) return type;
    return IrrigationFeature::Type::Well;
}
bool IrrigationFeature::valid() const {
    return !id.empty() && size.x > 0.05f && size.y > 0.05f && size.z > 0.05f &&
           std::isfinite(position.x) && std::isfinite(position.y) && std::isfinite(position.z);
}
geojson::Value IrrigationFeature::toJson() const {
    geojson::Value o = planjson::makeObject();
    planjson::setString(o, "id", id);
    planjson::setString(o, "type", irrigationFeatureTypeName(type));
    planjson::setVec3(o, "position", position);
    planjson::setVec3(o, "size", size);
    planjson::setInt(o, "terraceLevel", terraceLevel);
    planjson::setBool(o, "gravityFed", gravityFed);
    planjson::setBool(o, "powered", powered);
    planjson::setStringArray(o, "connectedPlotIds", connectedPlotIds);
    planjson::setString(o, "label", label);
    return o;
}
bool IrrigationFeature::fromJson(const geojson::Value& v) {
    if (!v.isObject()) return false;
    planjson::readString(v, "id", id);
    std::string t;
    if (planjson::readString(v, "type", t)) type = irrigationFeatureTypeFromName(t);
    planjson::readVec3(v, "position", position);
    planjson::readVec3(v, "size", size);
    planjson::readInt(v, "terraceLevel", terraceLevel);
    planjson::readBool(v, "gravityFed", gravityFed);
    planjson::readBool(v, "powered", powered);
    planjson::readStringArray(v, "connectedPlotIds", connectedPlotIds);
    planjson::readString(v, "label", label);
    return true;
}
