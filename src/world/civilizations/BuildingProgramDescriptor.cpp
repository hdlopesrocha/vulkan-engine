#include "src/world/civilizations/BuildingProgramDescriptor.hpp"

#include "src/core/io/DocumentJson.hpp"

bool BuildingProgramDescriptor::valid() const {
    return !programId.empty() && !generatorId.empty();
}

geojson::Value BuildingProgramDescriptor::toJson() const {
    geojson::Value o;
    o.type = geojson::Value::Type::Object;
    auto str = [](const std::string& s) {
        geojson::Value v; v.type = geojson::Value::Type::String; v.string = s; return v;
    };
    documentJsonSetMember(o, "programId", str(programId));
    documentJsonSetMember(o, "generatorId", str(generatorId));
    if (!displayName.empty()) documentJsonSetMember(o, "displayName", str(displayName));
    if (!description.empty()) documentJsonSetMember(o, "description", str(description));
    return o;
}
