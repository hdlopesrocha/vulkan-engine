#include "src/world/civilizations/ResidentialRoom.hpp"

#include <cmath>

#include "src/world/civilizations/detail/PlanJson.hpp"

const char* residentialRoomFunctionName(ResidentialRoom::Function f) {
    switch (f) {
        case ResidentialRoom::Function::Living: return "living";
        case ResidentialRoom::Function::Kitchen: return "kitchen";
        case ResidentialRoom::Function::Bedroom: return "bedroom";
        case ResidentialRoom::Function::Hall: return "hall";
        case ResidentialRoom::Function::Stable: return "stable";
        case ResidentialRoom::Function::Storage: return "storage";
        case ResidentialRoom::Function::Cellar: return "cellar";
        case ResidentialRoom::Function::Workshop: return "workshop";
        case ResidentialRoom::Function::Shop: return "shop";
        case ResidentialRoom::Function::Chapel: return "chapel";
        case ResidentialRoom::Function::Courtyard: return "courtyard";
        case ResidentialRoom::Function::Byre: return "byre";
        case ResidentialRoom::Function::Attic: return "attic";
        case ResidentialRoom::Function::Bath: return "bath";
        case ResidentialRoom::Function::Service: return "service";
        case ResidentialRoom::Function::Nave: return "nave";
        case ResidentialRoom::Function::Aisle: return "aisle";
        case ResidentialRoom::Function::Choir: return "choir";
        case ResidentialRoom::Function::Sanctuary: return "sanctuary";
        case ResidentialRoom::Function::Sacristy: return "sacristy";
        case ResidentialRoom::Function::Cloister: return "cloister";
        case ResidentialRoom::Function::ChapterHouse: return "chapter-house";
        case ResidentialRoom::Function::Refectory: return "refectory";
        case ResidentialRoom::Function::Dormitory: return "dormitory";
        case ResidentialRoom::Function::Crypt: return "crypt";
        case ResidentialRoom::Function::BellTower: return "bell-tower";
        case ResidentialRoom::Function::MonasticCell: return "monastic-cell";
        case ResidentialRoom::Function::Library: return "library";
        case ResidentialRoom::Function::Gallery: return "gallery";
        case ResidentialRoom::Function::AltarSpace: return "altar-space";
        default: return "service";
    }
}

ResidentialRoom::Function residentialRoomFunctionFromName(const std::string& name) {
    for (int i = 0; i < static_cast<int>(ResidentialRoom::Function::Count); ++i) {
        const auto f = static_cast<ResidentialRoom::Function>(i);
        if (name == residentialRoomFunctionName(f)) return f;
    }
    return ResidentialRoom::Function::Service;
}

float ResidentialRoom::area() const {
    return width() * depth();
}

bool ResidentialRoom::valid() const {
    return !id.empty() && width() > 0.2f && depth() > 0.2f && height() > 1.5f &&
           std::isfinite(min.x) && std::isfinite(min.y) && std::isfinite(min.z) &&
           std::isfinite(max.x) && std::isfinite(max.y) && std::isfinite(max.z);
}

geojson::Value ResidentialRoom::toJson() const {
    geojson::Value obj = planjson::makeObject();
    planjson::setString(obj, "id", id);
    planjson::setString(obj, "name", name);
    planjson::setString(obj, "function", residentialRoomFunctionName(function));
    planjson::setVec3(obj, "min", min);
    planjson::setVec3(obj, "max", max);
    planjson::setInt(obj, "floorIndex", floorIndex);
    planjson::setBool(obj, "accessible", accessible);
    planjson::setBool(obj, "openToSky", openToSky);
    if (!description.empty()) planjson::setString(obj, "description", description);
    return obj;
}

bool ResidentialRoom::fromJson(const geojson::Value& value) {
    if (!value.isObject()) return false;
    planjson::readString(value, "id", id);
    planjson::readString(value, "name", name);
    std::string f;
    if (planjson::readString(value, "function", f))
        function = residentialRoomFunctionFromName(f);
    planjson::readVec3(value, "min", min);
    planjson::readVec3(value, "max", max);
    planjson::readInt(value, "floorIndex", floorIndex);
    planjson::readBool(value, "accessible", accessible);
    planjson::readBool(value, "openToSky", openToSky);
    planjson::readString(value, "description", description);
    return valid();
}
