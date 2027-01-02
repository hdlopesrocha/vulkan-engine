#include "src/world/civilizations/BuildingTypologyCapability.hpp"

#include <algorithm>
#include <set>

#include "src/core/io/DocumentJson.hpp"

bool BuildingTypologyCapability::valid() const {
    if (typologyId.empty() || typologyName.empty() || databaseId.empty())
        return false;
    if (state == BuildingCapabilityState::Unsupported && dispatchable)
        return false;
    if (state == BuildingCapabilityState::Supported &&
        (programId.empty() || generatorId.empty() || !dispatchable))
        return false;
    if (state == BuildingCapabilityState::Partial &&
        (programId.empty() || generatorId.empty()))
        return false;
    if (!dispatchable && diagnostic.empty()) return false;
    return true;
}

geojson::Value BuildingTypologyCapability::toJson() const {
    geojson::Value o;
    o.type = geojson::Value::Type::Object;
    auto str = [](const std::string& s) {
        geojson::Value v; v.type = geojson::Value::Type::String; v.string = s; return v;
    };
    auto boolean = [](bool b) {
        geojson::Value v; v.type = geojson::Value::Type::Bool; v.boolean = b; return v;
    };
    auto strings = [&](const std::vector<std::string>& list) {
        geojson::Value a; a.type = geojson::Value::Type::Array;
        for (const auto& s : list) a.array.push_back(str(s));
        return a;
    };
    documentJsonSetMember(o, "typologyId", str(typologyId));
    documentJsonSetMember(o, "typologyName", str(typologyName));
    documentJsonSetMember(o, "databaseId", str(databaseId));
    documentJsonSetMember(o, "category", str(category));
    documentJsonSetMember(o, "state", str(buildingCapabilityStateName(state)));
    if (!programId.empty()) documentJsonSetMember(o, "programId", str(programId));
    if (!generatorId.empty()) documentJsonSetMember(o, "generatorId", str(generatorId));
    documentJsonSetMember(o, "dispatchable", boolean(dispatchable));
    documentJsonSetMember(o, "standaloneBuilding", boolean(standaloneBuilding));
    documentJsonSetMember(o, "compatibleStyleIds", strings(compatibleStyleIds));
    documentJsonSetMember(o, "availabilityRegionIds", strings(availabilityRegionIds));
    documentJsonSetMember(o, "limitations", strings(limitations));
    if (!diagnostic.empty()) documentJsonSetMember(o, "diagnostic", str(diagnostic));
    return o;
}
