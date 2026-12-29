#pragma once

#include <string>

#include <glm/glm.hpp>

#include "src/core/io/GeoJsonValue.hpp"

// A door/window/arch cut into an exterior or interior wall.
struct ResidentialOpening {
    enum class Kind { Door, Window, Archway, Shutter, ShopFront };
    enum class WallSide { North, South, East, West, Interior };
    std::string id;
    Kind kind = Kind::Window;
    WallSide wall = WallSide::South;
    int floorIndex = 0;
    // World/plan position of the opening centre at its sill/bottom.
    glm::vec3 center{0.0f};
    float width = 1.0f;
    float height = 2.1f;
    float wallThickness = 0.5f;
    bool hasShutters = false;
    bool latticeShutters = false;
    bool arched = false;
    bool interiorAlongX = true;
    float sillHeight = 0.0f;

    bool valid() const;
    geojson::Value toJson() const;
    bool fromJson(const geojson::Value& value);
};

const char* residentialOpeningKindName(ResidentialOpening::Kind kind);
ResidentialOpening::Kind residentialOpeningKindFromName(const std::string& name);
const char* residentialWallSideName(ResidentialOpening::WallSide side);
ResidentialOpening::WallSide residentialWallSideFromName(const std::string& name);
