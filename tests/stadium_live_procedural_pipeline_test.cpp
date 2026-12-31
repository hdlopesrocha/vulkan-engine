// CPU contract test for live procedural solid-shade module selection.
// Verifies the narrow RADV Mesa 25.2.8 + Football Stadium workaround matrix and
// that the policy never selects the flat compatibility module for a live path.
#include "src/render/passes/octree/ProceduralShadeMode.hpp"

#include <cassert>
#include <cstring>
#include <iostream>

int main() {
    assert(proceduralDriverNeedsCompactStadium(
        "radv", "Mesa 25.2.8-0ubuntu0.24.04.5"));
    assert(proceduralDriverNeedsCompactStadium(
        "radv", "Mesa 25.2.8 (LLVM 20.1.2)"));
    assert(!proceduralDriverNeedsCompactStadium(
        "llvmpipe", "Mesa 25.2.8-0ubuntu0.24.04.5 (LLVM 20.1.2)"));
    assert(!proceduralDriverNeedsCompactStadium(
        "radv", "Mesa 25.2.7-0ubuntu0.24.04.1"));
    assert(!proceduralDriverNeedsCompactStadium(
        "radv", "Mesa 25.3.0-devel"));
    assert(!proceduralDriverNeedsCompactStadium("radv", ""));
    assert(!proceduralDriverNeedsCompactStadium("", "Mesa 25.2.8"));
    assert(!proceduralDriverNeedsCompactStadium(nullptr, "Mesa 25.2.8"));
    assert(!proceduralDriverNeedsCompactStadium("radv", nullptr));
    assert(!proceduralDriverNeedsCompactStadium(nullptr, nullptr));

    assert(selectProceduralShadeMode(
               true, "radv", "Mesa 25.2.8-0ubuntu0.24.04.5") ==
           ProceduralShadeMode::StadiumCompact);
    assert(selectProceduralShadeMode(
               false, "radv", "Mesa 25.2.8-0ubuntu0.24.04.5") ==
           ProceduralShadeMode::Full);
    assert(selectProceduralShadeMode(
               true, "llvmpipe", "Mesa 25.2.8-0ubuntu0.24.04.5") ==
           ProceduralShadeMode::Full);
    assert(selectProceduralShadeMode(
               true, "radv", "Mesa 25.2.7-0ubuntu0.24.04.1") ==
           ProceduralShadeMode::Full);
    assert(selectProceduralShadeMode(
               true, "amdvlk", "Mesa 25.2.8") == ProceduralShadeMode::Full);
    assert(selectProceduralShadeMode(true, nullptr, nullptr) ==
           ProceduralShadeMode::Full);

    assert(std::strcmp(proceduralShadeModulePath(
                           ProceduralShadeMode::StadiumCompact),
                       "shaders/renderer/octree/"
                       "OctreeRaymarchShadeStadium.frag.spv") == 0);
    assert(std::strcmp(proceduralShadeModulePath(ProceduralShadeMode::Full),
                       "shaders/renderer/octree/OctreeRaymarchShade.frag.spv") ==
           0);
    assert(std::strstr(proceduralShadeModulePath(
                           ProceduralShadeMode::StadiumCompact),
                       "Flat") == nullptr);
    assert(std::strstr(proceduralShadeModulePath(ProceduralShadeMode::Full),
                       "Flat") == nullptr);
    assert(std::strcmp(proceduralShadeModeName(
                           ProceduralShadeMode::StadiumCompact),
                       "compact-stadium") == 0);
    assert(std::strcmp(proceduralShadeModeName(ProceduralShadeMode::Full),
                       "full") == 0);

    std::cout << "stadium live procedural pipeline selection CPU test: PASS\n";
    return 0;
}
