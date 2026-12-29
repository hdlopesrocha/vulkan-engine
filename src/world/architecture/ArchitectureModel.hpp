#pragma once

#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/io/GeoJsonValue.hpp"

// Generic, scene-agnostic architectural connectivity and accessibility model.
// A JSON document declares navigable spaces, portals, corridors, stairs,
// ramps, lifts, signage, journeys, site regions and lighting coverage.
// Geometry validation is performed separately by ArchitectureValidator against
// the engine's real SDF/octree representation.
class ArchitectureModel {
public:
    struct DesignTargets {
        float minCorridorWidth = 1.2f;
        float minAccessibleCorridorWidth = 1.8f;
        float minDoorClearWidth = 0.9f;
        float minAccessibleDoorClearWidth = 1.0f;
        float minRampLandingLength = 1.5f;
        float maxRampSlope = 0.05f;
        float minStairClearWidth = 1.0f;
        float minStairRise = 0.10f;
        float maxStairRise = 0.22f;
        float minStairRun = 0.22f;
        float maxStairRun = 0.40f;
        float minHandrailHeight = 0.9f;
        float maxHandrailHeight = 1.05f;
        float minGuardrailHeight = 1.1f;
        float accessibleWcTurningDiameter = 1.5f;
        float sampleClearance = 0.02f;
    };

    struct Space {
        std::string id;
        std::string type;   // entrance, concourse, room, toilet, cafe, vip,
                            // seating, technical, service, exterior-safe...
        std::string zone;   // public, vip, staff, service, exterior, ...
        std::string access; // public, vip, staff, service, emergency
        glm::vec3 boundsMin{0.0f};
        glm::vec3 boundsMax{0.0f};
        float floorY = 0.0f;
        float height = 3.0f;
        bool accessible = false;
        bool required = true;
        bool exteriorSafe = false;
        std::vector<glm::vec3> probePoints;
    };

    struct Portal {
        std::string id;
        std::string type; // door, gate, turnstile, opening, emergency-exit
        std::string spaceA;
        std::string spaceB;
        glm::vec3 center{0.0f};
        glm::vec3 normal{0.0f, 0.0f, 1.0f};
        float width = 1.0f;
        float clearWidth = 1.0f;
        float height = 2.2f;
        float floorY = 0.0f;
        bool accessible = false;
    };

    struct Corridor {
        std::string id;
        std::string spaceA;
        std::string spaceB;
        std::vector<glm::vec3> points; // floor-level centreline
        float width = 2.0f;
        float clearWidth = 2.0f;
        bool accessible = false;
    };

    struct Stair {
        std::string id;
        std::string lowerSpace;
        std::string upperSpace;
        glm::vec3 lower{0.0f};
        glm::vec3 upper{0.0f};
        std::vector<glm::vec3> path; // optional multi-flight centreline (floor points)
        float width = 1.6f;
        float rise = 0.0f;
        float run = 0.0f;
        float handrailHeight = 0.95f;
        int steps = 1;
        int handrails = 2;
        bool handrailContinuous = false;
        // "standard" enforces the design targets above. "existing-terrace"
        // records a pre-existing stadium stair whose steeper risers cannot be
        // rebuilt; it is still checked for width, handrails and clear body
        // space and counted as an explicit legacy exception in the report.
        std::string profile = "standard";
    };

    struct Ramp {
        std::string id;
        std::string lowerSpace;
        std::string upperSpace;
        glm::vec3 lower{0.0f};
        glm::vec3 upper{0.0f};
        float width = 1.6f;
        float clearWidth = 1.6f;
        float landingLower = 1.5f;
        float landingUpper = 1.5f;
        bool accessible = true;
    };

    struct LiftLanding {
        std::string space;
        float level = 0.0f;
        glm::vec3 doorCenter{0.0f};
        glm::vec3 doorNormal{0.0f, 0.0f, 1.0f};
        glm::vec3 landingPoint{0.0f};
        glm::vec3 insidePoint{0.0f};
        float clearWidth = 1.0f;
        bool accessible = true;
    };

    struct Lift {
        std::string id;
        glm::vec3 shaftMin{0.0f};
        glm::vec3 shaftMax{0.0f};
        glm::vec3 cabinMin{0.0f};
        glm::vec3 cabinMax{0.0f};
        std::vector<LiftLanding> landings;
    };

    struct Sign {
        std::string id;
        std::string text;
        std::string space;
        std::string targetSpace;
        glm::vec3 position{0.0f};
        glm::vec3 normal{0.0f, 0.0f, 1.0f};
        float width = 2.0f;
        float height = 0.5f;
        bool accessible = false;
        bool emergency = false;
    };

    struct Route {
        std::string id;
        std::string category; // public, vip, accessible, staff, service, emergency
        std::string from;
        std::string to;
        bool accessible = false;
        bool required = true;
    };

    struct Road {
        std::string id;
        std::vector<glm::vec3> points; // surface centreline
        float width = 8.0f;
        float clearHeight = 4.5f;
    };

    struct ParkingSection {
        std::string id;
        std::string space;
        bool accessible = false;
        std::vector<glm::vec3> baySamples;
        std::vector<glm::vec3> aisleSamples;
    };

    struct PedestrianPath {
        std::string id;
        std::string spaceA;
        std::string spaceB;
        std::vector<glm::vec3> points;
        float width = 2.0f;
        bool accessible = true;
    };

    struct LightingFixture {
        glm::vec3 position{0.0f};
        std::string type; // fixture, point
        bool solidGeometry = true;
    };

    struct LightingZone {
        std::string id;
        std::string space;
        bool required = true;
        bool nightReadable = true;
        std::vector<LightingFixture> fixtures;
    };

    struct Site {
        glm::vec3 forestMin{0.0f};
        glm::vec3 forestMax{0.0f};
        glm::vec3 rootMin{0.0f};
        float rootLength = 0.0f;
        std::vector<Road> roads;
        std::vector<ParkingSection> parkingSections;
        std::vector<PedestrianPath> pedestrianPaths;
    };

    bool loadFromFile(const std::string& path, std::string* error = nullptr);
    bool fromJson(const geojson::Value& root, std::string* error = nullptr);
    bool validate(std::string* error = nullptr) const;

    const std::string& format() const { return format_; }
    int version() const { return version_; }
    const DesignTargets& targets() const { return targets_; }
    const std::vector<Space>& spaces() const { return spaces_; }
    const std::vector<Portal>& portals() const { return portals_; }
    const std::vector<Corridor>& corridors() const { return corridors_; }
    const std::vector<Stair>& stairs() const { return stairs_; }
    const std::vector<Ramp>& ramps() const { return ramps_; }
    const std::vector<Lift>& lifts() const { return lifts_; }
    const std::vector<Sign>& signs() const { return signs_; }
    const std::vector<Route>& routes() const { return routes_; }
    const Site& site() const { return site_; }
    const std::vector<LightingZone>& lightingZones() const { return lighting_; }

private:
    std::string format_;
    int version_ = 0;
    DesignTargets targets_;
    std::vector<Space> spaces_;
    std::vector<Portal> portals_;
    std::vector<Corridor> corridors_;
    std::vector<Stair> stairs_;
    std::vector<Ramp> ramps_;
    std::vector<Lift> lifts_;
    std::vector<Sign> signs_;
    std::vector<Route> routes_;
    Site site_;
    std::vector<LightingZone> lighting_;
};
