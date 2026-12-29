#include "src/world/civilizations/ResidentialOpening.hpp"

#include <cmath>

#include "src/world/civilizations/detail/PlanJson.hpp"

const char* residentialOpeningKindName(ResidentialOpening::Kind k) {
    switch (k) {
        case ResidentialOpening::Kind::Door: return "door";
        case ResidentialOpening::Kind::Window: return "window";
        case ResidentialOpening::Kind::Archway: return "archway";
        case ResidentialOpening::Kind::Shutter: return "shutter";
        case ResidentialOpening::Kind::ShopFront: return "shop-front";
    }
    return "window";
}
ResidentialOpening::Kind residentialOpeningKindFromName(const std::string& s) {
    if (s == "door") return ResidentialOpening::Kind::Door;
    if (s == "archway") return ResidentialOpening::Kind::Archway;
    if (s == "shutter") return ResidentialOpening::Kind::Shutter;
    if (s == "shop-front") return ResidentialOpening::Kind::ShopFront;
    return ResidentialOpening::Kind::Window;
}
const char* residentialWallSideName(ResidentialOpening::WallSide s) {
    switch (s) {
        case ResidentialOpening::WallSide::North: return "north";
        case ResidentialOpening::WallSide::South: return "south";
        case ResidentialOpening::WallSide::East: return "east";
        case ResidentialOpening::WallSide::West: return "west";
        case ResidentialOpening::WallSide::Interior: return "interior";
    }
    return "south";
}
ResidentialOpening::WallSide residentialWallSideFromName(const std::string& s) {
    if (s == "north") return ResidentialOpening::WallSide::North;
    if (s == "east") return ResidentialOpening::WallSide::East;
    if (s == "west") return ResidentialOpening::WallSide::West;
    if (s == "interior") return ResidentialOpening::WallSide::Interior;
    return ResidentialOpening::WallSide::South;
}

bool ResidentialOpening::valid() const {
    return !id.empty() && width > 0.2f && height > 0.9f && wallThickness > 0.05f &&
           std::isfinite(center.x) && std::isfinite(center.y) && std::isfinite(center.z) &&
           std::isfinite(width) && std::isfinite(height);
}

geojson::Value ResidentialOpening::toJson() const {
    geojson::Value o = planjson::makeObject();
    planjson::setString(o, "id", id);
    planjson::setString(o, "kind", residentialOpeningKindName(kind));
    planjson::setString(o, "wall", residentialWallSideName(wall));
    planjson::setInt(o, "floorIndex", floorIndex);
    planjson::setVec3(o, "center", center);
    planjson::setNumber(o, "width", width);
    planjson::setNumber(o, "height", height);
    planjson::setNumber(o, "wallThickness", wallThickness);
    planjson::setBool(o, "hasShutters", hasShutters);
    planjson::setBool(o, "latticeShutters", latticeShutters);
    planjson::setBool(o, "arched", arched);
    planjson::setBool(o, "interiorAlongX", interiorAlongX);
    planjson::setNumber(o, "sillHeight", sillHeight);
    return o;
}
bool ResidentialOpening::fromJson(const geojson::Value& v) {
    if (!v.isObject()) return false;
    planjson::readString(v, "id", id);
    std::string s;
    if (planjson::readString(v, "kind", s)) kind = residentialOpeningKindFromName(s);
    if (planjson::readString(v, "wall", s)) wall = residentialWallSideFromName(s);
    planjson::readInt(v, "floorIndex", floorIndex);
    planjson::readVec3(v, "center", center);
    planjson::readFloat(v, "width", width);
    planjson::readFloat(v, "height", height);
    planjson::readFloat(v, "wallThickness", wallThickness);
    planjson::readBool(v, "hasShutters", hasShutters);
    planjson::readBool(v, "latticeShutters", latticeShutters);
    planjson::readBool(v, "arched", arched);
    planjson::readBool(v, "interiorAlongX", interiorAlongX);
    planjson::readFloat(v, "sillHeight", sillHeight);
    return valid();
}
