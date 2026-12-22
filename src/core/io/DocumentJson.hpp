#pragma once

#include <cstdint>
#include <string>

#include <glm/glm.hpp>

#include "src/core/io/GeoJsonValue.hpp"

class JsonWriter;

// Deterministic JSON document helpers shared by the `.vksettings`,
// `.vkscene`, `.vkweather`, `.vkmodel` and `.vkanim` document codecs and the
// Open World terrain configuration codec. They mirror the `.vkanim` helper
// surface while keeping the document helpers independent of the animation
// helper translation unit (documents still share the portable
// AnimationAssetManifest contract).
void documentJsonWrite(JsonWriter& writer, const geojson::Value& value);
std::string documentJsonString(const geojson::Value& value);
const geojson::Value* documentJsonMember(const geojson::Value& object,
                                      const char* key);
geojson::Value* documentJsonMutableMember(geojson::Value& object, const char* key);
void documentJsonSetMember(geojson::Value& object, const std::string& key,
                        geojson::Value value);
geojson::Value documentJsonVec3(const glm::vec3& value);
geojson::Value documentJsonVec4(const glm::vec4& value);
bool documentJsonReadNumber(const geojson::Value& object, const char* key,
                         double& out);
bool documentJsonReadString(const geojson::Value& object, const char* key,
                         std::string& out);
bool documentJsonReadBool(const geojson::Value& object, const char* key,
                       bool& out);
bool documentJsonReadVec3(const geojson::Value* node, glm::vec3& out);
bool documentJsonEqual(const geojson::Value& a, const geojson::Value& b);
geojson::Value documentJsonParseOrNull(const std::string& text);
uint64_t documentJsonHash(const geojson::Value& value);
bool documentJsonIsFiniteNumber(const geojson::Value& value);
