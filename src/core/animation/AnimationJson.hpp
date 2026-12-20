#pragma once

#include <cstdint>
#include <glm/glm.hpp>
#include <string>

#include "src/core/io/GeoJsonValue.hpp"

class JsonWriter;

// Deterministic JSON helpers shared by animation command/project codecs.
void animationWriteJson(JsonWriter& writer, const geojson::Value& value);
std::string animationJsonString(const geojson::Value& value);
const geojson::Value* animationJsonMember(const geojson::Value& object,
                                          const char* key);
geojson::Value* animationJsonMutableMember(geojson::Value& object,
                                           const char* key);
void animationJsonSetMember(geojson::Value& object, const std::string& key,
                            geojson::Value value);
geojson::Value animationJsonVec3(const glm::vec3& value);
bool animationJsonReadNumber(const geojson::Value& object, const char* key,
                             double& out);
bool animationJsonReadString(const geojson::Value& object, const char* key,
                             std::string& out);
bool animationJsonReadBool(const geojson::Value& object, const char* key,
                           bool& out);
bool animationJsonEqual(const geojson::Value& a, const geojson::Value& b);
geojson::Value animationJsonParseOrNull(const std::string& text);
uint64_t animationJsonHash(const geojson::Value& value);
bool animationJsonIsFiniteNumber(const geojson::Value& value);
