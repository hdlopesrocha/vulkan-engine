#pragma once

#include <cstdint>
#include <string>

#include <glm/glm.hpp>

#include "src/core/io/GeoJsonValue.hpp"

class JsonWriter;

// Deterministic JSON helpers shared by the `.vkscene` document codec, the
// Open World terrain configuration codec and document-driven components. They
// mirror the `.vkanim` helper surface while keeping the scene helpers
// independent of the animation helper translation unit (the scene document
// still shares the portable AnimationAssetManifest contract).
void sceneJsonWrite(JsonWriter& writer, const geojson::Value& value);
std::string sceneJsonString(const geojson::Value& value);
const geojson::Value* sceneJsonMember(const geojson::Value& object,
                                      const char* key);
geojson::Value* sceneJsonMutableMember(geojson::Value& object, const char* key);
void sceneJsonSetMember(geojson::Value& object, const std::string& key,
                        geojson::Value value);
geojson::Value sceneJsonVec3(const glm::vec3& value);
geojson::Value sceneJsonVec4(const glm::vec4& value);
bool sceneJsonReadNumber(const geojson::Value& object, const char* key,
                         double& out);
bool sceneJsonReadString(const geojson::Value& object, const char* key,
                         std::string& out);
bool sceneJsonReadBool(const geojson::Value& object, const char* key,
                       bool& out);
bool sceneJsonReadVec3(const geojson::Value* node, glm::vec3& out);
bool sceneJsonEqual(const geojson::Value& a, const geojson::Value& b);
geojson::Value sceneJsonParseOrNull(const std::string& text);
uint64_t sceneJsonHash(const geojson::Value& value);
bool sceneJsonIsFiniteNumber(const geojson::Value& value);
