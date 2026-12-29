#include "src/world/civilizations/GardenPlanting.hpp"
#include <cmath>
#include "src/world/civilizations/detail/PlanJson.hpp"

const char* gardenPlantingLayerName(GardenPlanting::Layer l) {
    switch (l) {
        case GardenPlanting::Layer::Tree: return "tree";
        case GardenPlanting::Layer::Shrub: return "shrub";
        case GardenPlanting::Layer::Hedge: return "hedge";
        case GardenPlanting::Layer::Flower: return "flower";
        case GardenPlanting::Layer::Herb: return "herb";
        case GardenPlanting::Layer::Vine: return "vine";
        case GardenPlanting::Layer::Aquatic: return "aquatic";
        case GardenPlanting::Layer::Lawn: return "lawn";
        case GardenPlanting::Layer::Bed: return "bed";
        default: return "shrub";
    }
}
GardenPlanting::Layer gardenPlantingLayerFromName(const std::string& s) {
    if (s == "tree") return GardenPlanting::Layer::Tree;
    if (s == "shrub") return GardenPlanting::Layer::Shrub;
    if (s == "hedge") return GardenPlanting::Layer::Hedge;
    if (s == "flower") return GardenPlanting::Layer::Flower;
    if (s == "herb") return GardenPlanting::Layer::Herb;
    if (s == "vine") return GardenPlanting::Layer::Vine;
    if (s == "aquatic") return GardenPlanting::Layer::Aquatic;
    if (s == "lawn") return GardenPlanting::Layer::Lawn;
    if (s == "bed") return GardenPlanting::Layer::Bed;
    return GardenPlanting::Layer::Shrub;
}
bool GardenPlanting::valid() const {
    return !id.empty() && !plantId.empty() && radius > 0.05f && height > 0.05f &&
           std::isfinite(position.x) && std::isfinite(position.y) && std::isfinite(position.z);
}
geojson::Value GardenPlanting::toJson() const {
    geojson::Value o = planjson::makeObject();
    planjson::setString(o, "id", id);
    planjson::setString(o, "plantId", plantId);
    planjson::setString(o, "layer", gardenPlantingLayerName(layer));
    planjson::setVec3(o, "position", position);
    planjson::setNumber(o, "radius", radius);
    planjson::setNumber(o, "height", height);
    planjson::setNumber(o, "rotationDeg", rotationDeg);
    planjson::setBool(o, "clipped", clipped);
    planjson::setBool(o, "potted", potted);
    planjson::setString(o, "pattern", pattern);
    planjson::setString(o, "season", season);
    planjson::setString(o, "lightNote", lightNote);
    return o;
}
bool GardenPlanting::fromJson(const geojson::Value& v) {
    if (!v.isObject()) return false;
    planjson::readString(v, "id", id);
    planjson::readString(v, "plantId", plantId);
    std::string s;
    if (planjson::readString(v, "layer", s)) layer = gardenPlantingLayerFromName(s);
    planjson::readVec3(v, "position", position);
    planjson::readFloat(v, "radius", radius);
    planjson::readFloat(v, "height", height);
    planjson::readFloat(v, "rotationDeg", rotationDeg);
    planjson::readBool(v, "clipped", clipped);
    planjson::readBool(v, "potted", potted);
    planjson::readString(v, "pattern", pattern);
    planjson::readString(v, "season", season);
    planjson::readString(v, "lightNote", lightNote);
    return valid();
}
