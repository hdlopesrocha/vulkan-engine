#include "src/world/geotime/GeologicalEventRecord.hpp"

#include "src/core/io/DocumentJson.hpp"

namespace {
void setNumber(geojson::Value& obj, const char* key, double value) {
    geojson::Value node;
    node.type = geojson::Value::Type::Number;
    node.number = value;
    documentJsonSetMember(obj, key, std::move(node));
}

void setString(geojson::Value& obj, const char* key, const std::string& value) {
    geojson::Value node;
    node.type = geojson::Value::Type::String;
    node.string = value;
    documentJsonSetMember(obj, key, std::move(node));
}
} // namespace

geojson::Value GeologicalEventRecord::toJson() const {
    geojson::Value root;
    root.type = geojson::Value::Type::Object;
    setString(root, "id", id);
    setString(root, "label", label);
    setString(root, "type", geologicalEventTypeKey(type));
    setNumber(root, "startTimeYears", startTimeYears);
    setNumber(root, "durationYears", durationYears);
    setNumber(root, "appliedFraction", appliedFraction);
    setNumber(root, "seed", static_cast<double>(seed));
    setNumber(root, "impactedCells", static_cast<double>(impactedCells));
    setNumber(root, "minHeightDeltaMeters", minHeightDeltaMeters);
    setNumber(root, "maxHeightDeltaMeters", maxHeightDeltaMeters);
    setNumber(root, "upliftVolumeMeters3", upliftVolumeMeters3);
    setNumber(root, "subsidenceVolumeMeters3", subsidenceVolumeMeters3);
    setNumber(root, "erodedVolumeMeters3", erodedVolumeMeters3);
    setNumber(root, "depositedVolumeMeters3", depositedVolumeMeters3);
    setNumber(root, "glacierExtentAreaMeters2", glacierExtentAreaMeters2);
    setNumber(root, "finalSeaLevelMeters", finalSeaLevelMeters);
    setNumber(root, "createdLayerId", createdLayerId);
    setString(root, "createdStructureId", createdStructureId);
    setString(root, "message", message);
    geojson::Value changed;
    changed.type = geojson::Value::Type::Bool;
    changed.boolean = appliedFraction > 0.0;
    documentJsonSetMember(root, "applied", std::move(changed));
    return root;
}
