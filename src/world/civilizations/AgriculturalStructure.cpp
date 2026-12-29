#include "src/world/civilizations/AgriculturalStructure.hpp"

#include <cmath>
#include <utility>

#include "src/world/civilizations/detail/PlanJson.hpp"

const char* agriculturalStructureTypeName(AgriculturalStructure::Type t) {
    switch (t) {
        case AgriculturalStructure::Type::StoneWall: return "stone-wall";
        case AgriculturalStructure::Type::DryStoneTerrace: return "dry-stone-terrace";
        case AgriculturalStructure::Type::RetainingWall: return "retaining-wall";
        case AgriculturalStructure::Type::Hedge: return "hedge";
        case AgriculturalStructure::Type::Fence: return "fence";
        case AgriculturalStructure::Type::Ditch: return "ditch";
        case AgriculturalStructure::Type::Path: return "path";
        case AgriculturalStructure::Type::AccessTrack: return "access-track";
        case AgriculturalStructure::Type::FieldGate: return "field-gate";
        case AgriculturalStructure::Type::WaterTrough: return "water-trough";
        case AgriculturalStructure::Type::Eira: return "eira";
        case AgriculturalStructure::Type::Espigueiro: return "espigueiro";
        case AgriculturalStructure::Type::BoundaryMarker: return "boundary-marker";
        case AgriculturalStructure::Type::Windbreak: return "windbreak";
        case AgriculturalStructure::Type::StorageMound: return "storage-mound";
        case AgriculturalStructure::Type::ToolShed: return "tool-shed";
        case AgriculturalStructure::Type::AnimalShelter: return "animal-shelter";
        case AgriculturalStructure::Type::WellHead: return "well-head";
        case AgriculturalStructure::Type::CisternLid: return "cistern-lid";
    }
    return "stone-wall";
}
AgriculturalStructure::Type agriculturalStructureTypeFromName(const std::string& s) {
    static const std::pair<const char*, AgriculturalStructure::Type> table[] = {
        {"stone-wall", AgriculturalStructure::Type::StoneWall},
        {"dry-stone-terrace", AgriculturalStructure::Type::DryStoneTerrace},
        {"retaining-wall", AgriculturalStructure::Type::RetainingWall},
        {"hedge", AgriculturalStructure::Type::Hedge},
        {"fence", AgriculturalStructure::Type::Fence},
        {"ditch", AgriculturalStructure::Type::Ditch},
        {"path", AgriculturalStructure::Type::Path},
        {"access-track", AgriculturalStructure::Type::AccessTrack},
        {"field-gate", AgriculturalStructure::Type::FieldGate},
        {"water-trough", AgriculturalStructure::Type::WaterTrough},
        {"eira", AgriculturalStructure::Type::Eira},
        {"espigueiro", AgriculturalStructure::Type::Espigueiro},
        {"boundary-marker", AgriculturalStructure::Type::BoundaryMarker},
        {"windbreak", AgriculturalStructure::Type::Windbreak},
        {"storage-mound", AgriculturalStructure::Type::StorageMound},
        {"tool-shed", AgriculturalStructure::Type::ToolShed},
        {"animal-shelter", AgriculturalStructure::Type::AnimalShelter},
        {"well-head", AgriculturalStructure::Type::WellHead},
        {"cistern-lid", AgriculturalStructure::Type::CisternLid},
    };
    for (const auto& [name, type] : table) if (s == name) return type;
    return AgriculturalStructure::Type::StoneWall;
}
bool AgriculturalStructure::valid() const {
    return !id.empty() && size.x > 0.05f && size.y > 0.05f && size.z > 0.05f &&
           std::isfinite(position.x) && std::isfinite(position.y) && std::isfinite(position.z);
}
geojson::Value AgriculturalStructure::toJson() const {
    geojson::Value o = planjson::makeObject();
    planjson::setString(o, "id", id);
    planjson::setString(o, "type", agriculturalStructureTypeName(type));
    planjson::setVec3(o, "position", position);
    planjson::setVec3(o, "size", size);
    planjson::setNumber(o, "rotationDeg", rotationDeg);
    planjson::setInt(o, "terraceLevel", terraceLevel);
    planjson::setString(o, "material", material);
    planjson::setString(o, "label", label);
    return o;
}
bool AgriculturalStructure::fromJson(const geojson::Value& v) {
    if (!v.isObject()) return false;
    planjson::readString(v, "id", id);
    std::string t;
    if (planjson::readString(v, "type", t)) type = agriculturalStructureTypeFromName(t);
    planjson::readVec3(v, "position", position);
    planjson::readVec3(v, "size", size);
    planjson::readFloat(v, "rotationDeg", rotationDeg);
    planjson::readInt(v, "terraceLevel", terraceLevel);
    planjson::readString(v, "material", material);
    planjson::readString(v, "label", label);
    return true;
}
