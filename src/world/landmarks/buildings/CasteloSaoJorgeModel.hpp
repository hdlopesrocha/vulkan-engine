#pragma once

#include <vector>

#include <glm/glm.hpp>

#include "src/geometry/octree/Octree.hpp"
#include "src/world/trees/TreeImpostorSolid.hpp"

// Castelo de São Jorge, Lisbon — the medieval castle (castelejo) as a working
// 14th-century royal fortress, shown "like new" rather than as the partly
// restored ruin visitors see today.
//
// Plan and dimensions
// -------------------
// The model follows the mapped castle outline (OpenStreetMap way 1382432568,
// "Castelo de São Jorge", © OpenStreetMap contributors, ODbL) and the mapped
// south/east curtain-wall band (way 27022973). The outline is 80.5 m east-west
// by 78.7 m north-south; the simplified tower-centre polygon used here has a
// perimeter of ~264 m, matching the mapped 261 m wall band. The origin is the
// outer threshold of the castle's Main Gateway (Torre de Ulisses), so the model
// sits at the real gate rather than at the 19th-century Porta de São Jorge of
// the outer citadel. +X is east, +Z is south, y = 0 is ground; the castle body
// extends into -Z. The real gate is at UTM 29N (EPSG:32629) 488400.53 E,
// 4285002.79 N. The 125 m Lisbon DEM cell reads ~76 m there; the documented
// hilltop is close to 95-100 m (the Observatory Tower is 111.229 m at its top).
// kSuggestedGroundY is the documented hilltop estimate; a loader may instead
// seat the layer on the coarse DEM, and the model's lower base reaches 5.5 m
// below the gate so it meets that terrain without floating.
//
// Documented dimensions used:
//   * 11 towers: 10 attached to the curtain wall plus the tower in the middle
//     of the internal dividing wall; two pátios de armas (official castle site,
//     "The Castelo de São Jorge"). The mapped outline also shows an
//     intermediate projection on the south wall; the model includes it as a
//     turret, so the massing has 11 perimeter towers (10 wall turrets plus the
//     gatehouse keep) and the central dividing-wall tower.
//   * Palace Tower at the SW corner: about 7.6 x 10 m, 4-pitched roof and royal
//     flag in 16th/17th-century depictions. It belongs to the adjacent royal
//     palace range; the castelejo model keeps a smaller SW corner turret rather
//     than reconstructing that palace tower at full size.
//   * Torre de São Lourenço: about 9 m square at the base, 13 m high (OSM
//     monument record); it lies outside this castelejo model.
//   * South and east barbican, with a moat; the main gateway is a round-arched,
//     barrel-vaulted, elbow-shaped passage under the Torre de Ulisses; the East
//     Gateway is a pointed arch. (Official castle site, "The Castelo de São
//     Jorge"; "The Walls".)
//
// Estimated dimensions (documented in the implementation): curtain walls 8.0 m
// to the wall-walk, 2.0 m thick, with 1.5 m merlons; tower bodies 9-20 m with
// 2.5-4.2 m timber roofs; Torre de Ulisses 12 x 11 m and ~21 m high; the SE
// Torre de Menagem ~23 m to the roof apex; barbican 4.2 m high with a 6 m wide,
// 2.5 m deep dry moat. The interior ranges (great hall, kitchen, stables,
// chapel, well) are an interpretative garrison/service layout: the real royal
// palace stood just south of the castelejo and is not reconstructed here.
// Timber hoardings (balcões), stairs and roofs are a "like new" interpretation
// supported by the Palace Tower depiction and the roofed north-tower
// compartments; they are not claimed as surviving fabric.
//
// Phases: Iron Age/Roman hilltop fortifications; Moorish alcáçova (the 985
// repair inscription of Almançor); conquest by Afonso Henriques in 1147;
// royal palace under Afonso III and Denis c. 1300; the present Gothic castle
// with 11 towers and two courtyards; Ferdinand I's Cerca Nova in 1373-75; the
// Torre do Tombo archive in the Torre de Ulisses from 1378; decline after the
// 16th-century Ribeira Palace and the 1755 earthquake; 1939-40 restoration.
//
// Sources (accessed 2026-12-05):
//   https://en.wikipedia.org/wiki/S%C3%A3o_Jorge_Castle
//   https://pt.wikipedia.org/wiki/Castelo_de_S%C3%A3o_Jorge
//   https://castelodesaojorge.pt/en/castle/national-monument/the-castelo-de-sao-jorge/
//   https://castelodesaojorge.pt/en/castle/national-monument/the-walls/
//   https://castelodesaojorge.pt/en/castle/national-monument/the-squares/
//   https://www.openstreetmap.org/way/1382432568
//   https://www.openstreetmap.org/way/27022973
//   http://www.monumentos.gov.pt/Site/APP_PagesUser/SIPA.aspx?id=3128
//
// The near representation is the stamped SDF; the far impostor is baked from
// the same canonical solids. Materials: Wall_Stone_010 (0) and Stone_Floor_002
// (14) for limestone/granite masonry and paving, Wood_015 (32) for doors,
// hoardings, stairs and roofs, Metal_Pattern_008 (5) for ironwork.
class CasteloSaoJorgeModel {
public:
    static constexpr float kFootprintX = 80.5f;   // east-west, mapped outline
    static constexpr float kFootprintZ = 78.7f;   // north-south, mapped outline
    static constexpr float kWallWalkHeight = 8.0f;
    static constexpr float kWallThickness = 2.0f;
    static constexpr float kMerlonHeight = 1.5f;
    static constexpr float kGateHouseHeight = 21.0f;
    static constexpr float kHighestTowerHeight = 23.0f;
    static constexpr float kTotalHeight = kHighestTowerHeight;

    // Suggested placement: Main Gateway threshold, UTM 29N. The model's local
    // axes already match the Lisbon scene (+X east, +Z south), so the yaw is 0
    // for an OSM-aligned plan; the loader can override it.
    static constexpr double kMainGateEasting = 488400.53;
    static constexpr double kMainGateNorthing = 4285002.79;
    // Main-gate threshold used by the Lisbon loader: the 125 m DEM reads
    // ~76 m, the documented hilltop is ~95 m, and the model's plinth reaches
    // ~5.5 m below the origin.
    static constexpr float kSuggestedGroundY = 82.0f;
    static constexpr float kSuggestedYawRadians = 0.0f;

    // Stamps the castelejo, barbican, dry moat, bridge and interior ranges.
    // `base` is the ground point at the Main Gateway threshold.
    static void stamp(Octree& octree,
                      Octree::OctreeNodeDataHandler& updateHandler,
                      Octree::OctreeNodeDataHandler& deleteHandler,
                      const glm::vec3& base);

    // Canonical solids for the far impostor: local origin at the Main Gateway,
    // +X east, +Z south, y 0..kTotalHeight. Matches the stamp silhouette
    // (curtain walls, towers, roofs, gatehouse, barbican, main ranges).
    static std::vector<treeimpostor::Solid> impostorSolids();
};
