#pragma once

#include <vector>

#include <glm/glm.hpp>

#include "src/geometry/octree/Octree.hpp"
#include "src/world/trees/TreeImpostorSolid.hpp"

// Padrão dos Descobrimentos (Monument to the Discoveries), Belém, Lisbon.
//
// Modelled in metres from the documented architecture: a stylised caravel
// 46 m long and 20 m wide whose 20 m wide stern block rises to the 52 m roof
// terrace, with Henry the Navigator (9 m) standing on the prow and 32 figures
// of the Age of Discovery (7 m each, 16 per side) ranged down the two ramps.
// The prow points at the Tagus (bearing ~165 deg, S 15 deg E) and the landward
// north facade carries the entrance portal, its two inscriptions and the
// sword/cross of the House of Aviz. Two further 7 m "giants of cantaria" flank
// that portal (they are part of the facade, not one of the 33 figures). The
// 50 m compass rose with its 14 m mappa mundi lies on the plaza behind the
// stern.
//
// Research sources:
//  - https://pt.wikipedia.org/wiki/Padrão_dos_Descobrimentos
//    52 m height (infobox); technical sheet 56 m high, 20 m wide, 46 m long;
//    reinforced concrete clad in rosal limestone from Leiria, sculptures in
//    Sintra limestone; 32 lateral figures + Henry = 33; 50 m rose with a 14 m
//    planisphere; architect Cottinelli Telmo, sculptor Leopoldo de Almeida.
//  - https://padraodosdescobrimentos.pt/padrao-dos-descobrimentos/
//    Official sheet: 56 m high, 20 m wide, 46 m long, 20 m foundations;
//    central figure 9 m, lateral figures 7 m; concrete + rosal cantaria;
//    9 + 5 entrance steps; north-south mast with two shields per face; three
//    curved sails; two armillary spheres; inaugurated 9 August 1960.
//  - https://padraodosdescobrimentos.pt/rosa-dos-ventos/
//    50 m rose in lioz, black and red limestone, 14 m planisphere, a gift from
//    South Africa, drawn in Cristino da Silva's atelier, inaugurated 5 August
//    1960.
//  - https://en.wikipedia.org/wiki/Monument_of_the_Discoveries
//    History (1940 ephemeral monument, 1958-1960 permanent one), 33 figures,
//    coordinates 38.6936056 N, 9.2057194 W.
//  - https://www.openstreetmap.org/way/152327819
//    Building footprint 44.7 x 20.8 m; long axis bearing 165/345 deg.
//
// Height note: the 52 m figure is the roof terrace (the monument's own
// miradouro is tagged height=52 in OSM and the Portuguese infobox lists 52 m),
// while the 1960 technical sheet quotes 56 m overall. The 4 m difference is
// consistent with the quay plaza standing ~4-5 m above the Tagus; the model
// uses 52 m above the plaza and does not invent a mast above the flat roof.
//
// Local frame: origin at the centre of the 46 x 20 m base at plaza level,
// +X along the ship axis toward the prow, +Z to starboard, +Y up. The loader
// supplies the world position and yaw. Suggested placement (see
// LisbonGeoreference.hpp): base = lisbon::utmToWorld(482109.8, 4282796.6,
// 5.0f) and yaw 4.974188 rad (285 deg), which maps local +X onto the 165 deg
// prow bearing. The real coordinates are 38.6936056 N, 9.2057194 W = UTM 29N
// 482109.8 E, 4282796.6 N; the OSM building centroid is 482109.9 E,
// 4282801.8 N. The 125 m DEM cell at the monument reads as water (-200 m), so
// use a fixed quay elevation (~5 m above scene sea level) rather than sampling
// the heightmap.
//
// Deliberate simplifications: the three wind-filled sails are one convex tent
// plus three rounded ribs per side; the 9 + 5 entrance stair flights are three
// broad steps; the 32 statues use five attribute variants (chart, cross,
// sword, book, armillary sphere) instead of individual portraits; the shield
// reliefs are plates with a cross; the armillary spheres are three rings; the
// 50 m compass rose is an eight-point star with a central planisphere. The model
// is "like new": light limestone/concrete without the real monument's dark
// weathering streaks. The compass rose is part of the near stamp but is
// omitted from the far impostor, where a flat 50 m disc would dominate the
// billboard silhouette.
class PadraoDescobrimentosModel {
public:
    // Documented overall plan and height.
    static constexpr float kLength = 46.0f;
    static constexpr float kWidth = 20.0f;
    static constexpr float kTotalHeight = 52.0f;   // roof terrace
    static constexpr float kOfficialHeight = 56.0f;  // 1960 technical sheet
    static constexpr float kPodiumHeight = 2.0f;

    // Ship body: the stern block occupies the aft 22 m, the prow deck rises to
    // 26 m at the stem.
    static constexpr float kSternX = -23.0f;
    static constexpr float kSternBlockLength = 22.0f;
    static constexpr float kProwX = 23.0f;
    static constexpr float kProwDeckY = 26.0f;

    // Statuary: Henry is 9 m, the 32 lateral figures are 7 m.
    static constexpr float kHenryHeight = 9.0f;
    static constexpr float kFigureHeight = 7.0f;
    static constexpr int kFiguresPerSide = 16;

    // Compass rose: 50 m diameter, centred 31 m behind the stern face so it
    // sits on the landward plaza clear of the entrance steps.
    static constexpr float kCompassRoseDiameter = 50.0f;
    static constexpr float kCompassRoseRadius = 0.5f * kCompassRoseDiameter;
    static constexpr float kCompassRoseCenterX = -54.0f;

    // Stamps the whole ensemble (quay apron, stepped podium, stern block, hull,
    // sails, 33 figures, north facade, compass rose) at plaza level.
    static void stamp(Octree& octree,
                      Octree::OctreeNodeDataHandler& updateHandler,
                      Octree::OctreeNodeDataHandler& deleteHandler,
                      const glm::vec3& base, float yawRadians);

    // Canonical solids used to bake the far impostor. Local +X is the ship
    // axis, the origin is the base centre at plaza level and y runs 0..52.
    // The compass rose and the armillary spheres are intentionally omitted.
    static std::vector<treeimpostor::Solid> impostorSolids();
};
