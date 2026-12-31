#include "src/render/passes/octree/ProceduralShadeMode.hpp"

#include <cstring>

bool proceduralDriverNeedsCompactStadium(const char* driverName,
                                         const char* driverInfo) {
    if (!driverName || !driverInfo) return false;
    return std::strcmp(driverName, "radv") == 0 &&
           std::strstr(driverInfo, "Mesa 25.2.8") != nullptr;
}

ProceduralShadeMode selectProceduralShadeMode(bool stadiumScene,
                                              const char* driverName,
                                              const char* driverInfo) {
    if (stadiumScene &&
        proceduralDriverNeedsCompactStadium(driverName, driverInfo))
        return ProceduralShadeMode::StadiumCompact;
    return ProceduralShadeMode::Full;
}

const char* proceduralShadeModulePath(ProceduralShadeMode mode) {
    return mode == ProceduralShadeMode::StadiumCompact
        ? "shaders/renderer/octree/OctreeRaymarchShadeStadium.frag.spv"
        : "shaders/renderer/octree/OctreeRaymarchShade.frag.spv";
}

const char* proceduralShadeModeName(ProceduralShadeMode mode) {
    return mode == ProceduralShadeMode::StadiumCompact ? "compact-stadium"
                                                       : "full";
}
