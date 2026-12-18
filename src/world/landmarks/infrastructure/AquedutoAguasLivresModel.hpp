#pragma once

#include <vector>

#include <glm/glm.hpp>

#include "src/geometry/octree/Octree.hpp"
#include "src/world/trees/TreeImpostorSolid.hpp"

// Aqueduto das Águas Livres, Vale de Alcântara, Lisbon.
//
// The monumental arcade over the Alcântara valley is 941 m long and carries
// 35 arches: 21 semicircular arches on the flanks and 14 pointed (two-centred)
// arches across the deep middle. The Arco Grande, the largest pointed arch, is
// 65.29 m from the old Ribeira de Alcântara bed to the walkway and 28.86 m
// between the pier faces. The structure is 3.5 m thick, with two 0.66 m
// pedestrian walkways inside the thickness, one on each side of the water
// gallery; small ventilation lanterns pierce the top and aerate the water.
// The masonry is warm cream/grey limestone ashlar (cantaria).
//
// History: royal decree 1731; the monumental crossing was begun in 1740; the
// Arco Grande was finished in 1744; water reached Lisbon in 1748. The system
// supplied the city until 1967 and is a Portuguese national monument (1910).
//
// Sources:
//   https://en.wikipedia.org/wiki/%C3%81guas_Livres_Aqueduct
//   https://pt.wikipedia.org/wiki/Aqueduto_das_%C3%81guas_Livres
//   https://www.openstreetmap.org/way/95408926      (941.6 m arcade centreline)
//   https://www.openstreetmap.org/relation/6314267  (monument relation)
//
// Placement: the OSM arcade centreline runs from UTM 29N
// (485513, 4286472) to (485015, 4287236); end-to-end bearing 326.9 degrees,
// with a bend at (485098, 4286902). The Arco Grande is the arch over Avenida
// Calouste Gulbenkian, at UTM (485277, 4286717), 339.5 m from the south end
// and wholly on the straight first segment (bearing 316.0 degrees). The
// modelled 385 m slice is centred there, so the whole model lies on that
// straight segment. Convert the origin with lisbon::utmToWorld and use
// yaw = radians(90 - 316.0) = 2.339 rad (134.0 degrees) so local +X maps onto
// the north-west-bound arcade. y=0 is the historic river bed; the documented
// 65.29 m is measured from that bed to the walkway, so seat the origin at the
// old valley floor (about 35 m scene Y here), not on the modern avenue fill
// (~60 m) which buries the lower piers.
//
// Model extents: 13 arches over 372.86 m plus two 6 m abutments, 384.86 m
// total. Local origin is the centre of the Arco Grande at the valley floor;
// +X runs along the arcade, +Y up, +Z across it (the section is symmetric in
// Z). The real crossing is a single-tier arcade; the modelled bay sequence is
// Arco Grande (28.86 m pointed), four diminishing pointed arches per side
// (27.0, 25.5, 24.0, 22.5 m) and two semicircular arches per side (20.0,
// 18.0 m), with 5 m piers. That mirrors the real 14 pointed / 21 round split
// without reproducing the full 35-arch count.
class AquedutoAguasLivresModel {
public:
    // Documented monument dimensions (metres).
    static constexpr float kRealArcadeLength = 941.0f;
    static constexpr int kRealArchCount = 35;
    static constexpr int kRealRoundArchCount = 21;
    static constexpr int kRealPointedArchCount = 14;
    static constexpr float kArcoGrandeSpan = 28.86f;
    static constexpr float kArcoGrandeHeight = 65.29f;  // river bed -> walkway
    static constexpr float kStructureWidth = 3.5f;
    static constexpr float kWalkwayWidth = 0.66f;

    // Modelled representative section. Pier width is the representative
    // masonry width between openings; the open trough is 1.5 m of the 3.5 m
    // gallery width, with the rest taken by the two walkways and their walls.
    static constexpr int kModelledArchCount = 13;
    static constexpr float kPierWidth = 5.0f;
    static constexpr float kArcadeLength = 372.86f;
    static constexpr float kAbutmentLength = 6.0f;
    static constexpr float kModelledLength = 384.86f;  // 372.86 + 2 * 6.0
    static constexpr float kHalfLength = 192.43f;
    static constexpr float kCorniceY = 62.0f;
    static constexpr float kAtticTopY = 65.0f;
    static constexpr float kWalkwayY = 65.29f;
    static constexpr float kLanternTopY = 68.5f;
    static constexpr float kTotalHeight = 68.5f;
    static constexpr float kChannelWidth = 1.5f;
    static constexpr float kChannelDepth = 0.55f;

    // Wall_Stone_010 is source triple 0 in SceneMaterialTable.cpp. The model
    // paints every element from that one limestone texture with HSV variants.
    static constexpr int kAshlarMaterialLayer = 0;

    // Stamps the arcade, cornice, gallery, water channel and lanterns. `base`
    // is the Arco Grande centre at the valley floor; `yawRadians` rotates
    // local +X onto the real arcade bearing (about 316 degrees).
    static void stamp(Octree& octree,
                      Octree::OctreeNodeDataHandler& updateHandler,
                      Octree::OctreeNodeDataHandler& deleteHandler,
                      const glm::vec3& base, float yawRadians);

    // Canonical solids for the far impostor: same local frame as `stamp`,
    // x in [-192.43, +192.43], y in [0, 68.5], z across the 3.5 m thickness.
    static std::vector<treeimpostor::Solid> impostorSolids();
};
