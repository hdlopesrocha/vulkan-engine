#pragma once

#include <string>

#include "src/core/io/GeoJsonValue.hpp"

class JsonWriter;

// Declaration of one extra scene layer in a `.vkscene` document. The default
// three layers (Opaque/Transparent/Video) are created by LocalScene; this list
// declares the scene-specific layers (landmarks, plants, scene-local forest)
// so the host can create them generically by stable id/name/renderer.
class SceneDocumentLayer {
public:
    std::string name;
    int id = -1; // optional explicit Layer::Id; -1 assigns the next free id
    std::string renderer = "solid"; // solid | water | video
    std::string role;               // informational: default/scene-forest/landmark/plant/global
    bool enabled = true;
    bool global = false;
    geojson::Value extraFields;

    bool validate(std::string* error = nullptr) const;
    void writeJson(JsonWriter& writer) const;
    static bool readJson(const geojson::Value& node, SceneDocumentLayer& out,
                         std::string* error = nullptr);
};
