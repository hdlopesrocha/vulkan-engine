#include "src/world/civilizations/GardenStructure.hpp"
#include <utility>
#include "src/world/civilizations/detail/PlanJson.hpp"

const char* gardenStructureTypeName(GardenStructure::Type t) {
    switch (t) {
        case GardenStructure::Type::Wall: return "wall";
        case GardenStructure::Type::Gate: return "gate";
        case GardenStructure::Type::Hedge: return "hedge";
        case GardenStructure::Type::Parterre: return "parterre";
        case GardenStructure::Type::Border: return "border";
        case GardenStructure::Type::Path: return "path";
        case GardenStructure::Type::Terrace: return "terrace";
        case GardenStructure::Type::Steps: return "steps";
        case GardenStructure::Type::RetainingWall: return "retaining-wall";
        case GardenStructure::Type::Pergola: return "pergola";
        case GardenStructure::Type::Trellis: return "trellis";
        case GardenStructure::Type::Gazebo: return "gazebo";
        case GardenStructure::Type::Pavilion: return "pavilion";
        case GardenStructure::Type::Arch: return "arch";
        case GardenStructure::Type::Balustrade: return "balustrade";
        case GardenStructure::Type::Bench: return "bench";
        case GardenStructure::Type::Statue: return "statue";
        case GardenStructure::Type::Planter: return "planter";
        case GardenStructure::Type::Pot: return "pot";
        case GardenStructure::Type::Bridge: return "bridge";
        case GardenStructure::Type::GardenStairs: return "garden-stairs";
        case GardenStructure::Type::Loggia: return "loggia";
        case GardenStructure::Type::Glasshouse: return "glasshouse";
        case GardenStructure::Type::Bandstand: return "bandstand";
        case GardenStructure::Type::Sculpture: return "sculpture";
        case GardenStructure::Type::HaHa: return "ha-ha";
        case GardenStructure::Type::Compost: return "compost";
        case GardenStructure::Type::ToolShed: return "tool-shed";
        case GardenStructure::Type::AzulejoWall: return "azulejo-wall";
        case GardenStructure::Type::AzulejoBench: return "azulejo-bench";
        case GardenStructure::Type::Parapet: return "parapet";
        case GardenStructure::Type::Fence: return "fence";
        case GardenStructure::Type::Ruin: return "ruin";
        case GardenStructure::Type::Allée: return "allee";
        case GardenStructure::Type::Bosquet: return "bosquet";
        case GardenStructure::Type::Bed: return "bed";
        case GardenStructure::Type::Label: return "label";
        case GardenStructure::Type::Fountain: return "fountain";
        case GardenStructure::Type::Well: return "well";
        case GardenStructure::Type::Lawn: return "lawn";
    }
    return "wall";
}
GardenStructure::Type gardenStructureTypeFromName(const std::string& s) {
    static const std::pair<const char*, GardenStructure::Type> table[] = {
        {"wall", GardenStructure::Type::Wall}, {"gate", GardenStructure::Type::Gate},
        {"hedge", GardenStructure::Type::Hedge}, {"parterre", GardenStructure::Type::Parterre},
        {"border", GardenStructure::Type::Border}, {"path", GardenStructure::Type::Path},
        {"terrace", GardenStructure::Type::Terrace}, {"steps", GardenStructure::Type::Steps},
        {"retaining-wall", GardenStructure::Type::RetainingWall},
        {"pergola", GardenStructure::Type::Pergola}, {"trellis", GardenStructure::Type::Trellis},
        {"gazebo", GardenStructure::Type::Gazebo}, {"pavilion", GardenStructure::Type::Pavilion},
        {"arch", GardenStructure::Type::Arch}, {"balustrade", GardenStructure::Type::Balustrade},
        {"bench", GardenStructure::Type::Bench}, {"statue", GardenStructure::Type::Statue},
        {"planter", GardenStructure::Type::Planter}, {"pot", GardenStructure::Type::Pot},
        {"bridge", GardenStructure::Type::Bridge}, {"garden-stairs", GardenStructure::Type::GardenStairs},
        {"loggia", GardenStructure::Type::Loggia}, {"glasshouse", GardenStructure::Type::Glasshouse},
        {"bandstand", GardenStructure::Type::Bandstand}, {"sculpture", GardenStructure::Type::Sculpture},
        {"ha-ha", GardenStructure::Type::HaHa}, {"compost", GardenStructure::Type::Compost},
        {"tool-shed", GardenStructure::Type::ToolShed}, {"azulejo-wall", GardenStructure::Type::AzulejoWall},
        {"azulejo-bench", GardenStructure::Type::AzulejoBench}, {"parapet", GardenStructure::Type::Parapet},
        {"fence", GardenStructure::Type::Fence}, {"ruin", GardenStructure::Type::Ruin},
        {"allee", GardenStructure::Type::Allée}, {"bosquet", GardenStructure::Type::Bosquet},
        {"bed", GardenStructure::Type::Bed}, {"label", GardenStructure::Type::Label}, {"fountain", GardenStructure::Type::Fountain}, {"well", GardenStructure::Type::Well}, {"lawn", GardenStructure::Type::Lawn},
    };
    for (const auto& [name, type] : table) if (s == name) return type;
    return GardenStructure::Type::Wall;
}
bool GardenStructure::valid() const {
    return !id.empty() && size.x > 0.02f && size.y > 0.02f && size.z > 0.02f &&
           std::isfinite(position.x) && std::isfinite(position.y) && std::isfinite(position.z);
}
geojson::Value GardenStructure::toJson() const {
    geojson::Value o = planjson::makeObject();
    planjson::setString(o, "id", id);
    planjson::setString(o, "type", gardenStructureTypeName(type));
    planjson::setVec3(o, "position", position);
    planjson::setVec3(o, "size", size);
    planjson::setNumber(o, "rotationDeg", rotationDeg);
    planjson::setInt(o, "terraceLevel", terraceLevel);
    planjson::setBool(o, "clipped", clipped);
    planjson::setString(o, "material", material);
    planjson::setString(o, "label", label);
    return o;
}
bool GardenStructure::fromJson(const geojson::Value& v) {
    if (!v.isObject()) return false;
    planjson::readString(v, "id", id);
    std::string s;
    if (planjson::readString(v, "type", s)) type = gardenStructureTypeFromName(s);
    planjson::readVec3(v, "position", position);
    planjson::readVec3(v, "size", size);
    planjson::readFloat(v, "rotationDeg", rotationDeg);
    planjson::readInt(v, "terraceLevel", terraceLevel);
    planjson::readBool(v, "clipped", clipped);
    planjson::readString(v, "material", material);
    planjson::readString(v, "label", label);
    return valid();
}
