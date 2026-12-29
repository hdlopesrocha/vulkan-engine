#pragma once

#include <string>

#include <glm/glm.hpp>

#include "src/core/io/GeoJsonValue.hpp"

// A usable interior/attached space in a generated building plan.
struct ResidentialRoom {
    enum class Function {
        Living, Kitchen, Bedroom, Hall, Stable, Storage, Cellar, Workshop,
        Shop, Chapel, Courtyard, Byre, Attic, Bath, Service,
        Nave, Aisle, Choir, Sanctuary, Sacristy, Cloister, ChapterHouse,
        Refectory, Dormitory, Crypt, BellTower, MonasticCell, Library,
        Gallery, AltarSpace, Count
    };
    std::string id;
    std::string name;
    Function function = Function::Living;
    glm::vec3 min{0.0f};
    glm::vec3 max{0.0f}; // y = floor of the room, max.y = ceiling
    int floorIndex = 0;
    bool accessible = true;
    bool openToSky = false;
    std::string description;

    float area() const;
    float width() const { return max.x - min.x; }
    float depth() const { return max.z - min.z; }
    float height() const { return max.y - min.y; }
    bool valid() const;
    geojson::Value toJson() const;
    bool fromJson(const geojson::Value& value);
};

const char* residentialRoomFunctionName(ResidentialRoom::Function function);
ResidentialRoom::Function residentialRoomFunctionFromName(const std::string& name);
