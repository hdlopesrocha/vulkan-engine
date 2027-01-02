#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "src/world/civilizations/ArchitecturalComponentStyle.hpp"
#include "src/world/civilizations/ArchitecturalPlan.hpp"
#include "src/world/civilizations/ArchitecturalStyleProfile.hpp"
#include "src/world/civilizations/ResidentialOpening.hpp"

// Reusable procedural architectural component builders shared by residential,
// religious, garden and agricultural generators. Every helper emits ordered
// SDF primitives and stable metadata into an ArchitecturalPlan in the plan's
// local frame (metres, +Y up; North=-Z, South=+Z, East=+X, West=-X).
//
// Component contract:
//   * input: destination ArchitecturalPlan, local dimensions/placement,
//     material roles, optional ArchitecturalComponentStyle parameters;
//   * output: ordered ArchitecturalPrimitive records with stable hierarchical
//     group/label paths and an Emission record (first index, primitive count,
//     warning count);
//   * invalid/non-finite/zero/negative dimensions or incompatible parameters
//     emit nothing and append a deterministic "component-warning:<id>:..."
//     entry to plan.warnings;
//   * placement coordinates are primitive centres unless a parameter comment
//     states "bottom centre" or "base"; dimensions are full sizes in metres;
//     "alongX" means the component's length/wall runs along +X (normal Z),
//     otherwise along +Z (normal X); rotations use the existing
//     ArchitecturalPrimitive::rotationDeg convention (x=yaw about Y,
//     y=pitch about X, z=roll about Z).
class ArchitecturalComponents {
public:
    struct Emission {
        size_t firstIndex = 0;
        int primitiveCount = 0;
        int warningCount = 0;
        bool valid() const { return warningCount == 0 && primitiveCount > 0; }
    };

    // 4.1 Foundations, floors, plinths and thresholds.
    struct FoundationParams {
        glm::vec3 center{0.0f};  // x/z footprint centre; y = base elevation (bottom of footing)
        float width = 0.0f;      // footprint X
        float depth = 0.0f;      // footprint Z
        float floorY = 0.35f;    // finished floor/wall base elevation
        float wallThickness = 0.5f;
        float footingThickness = 0.45f;
        float plinthOverhang = 0.06f;
        float footingOverhang = 0.28f;
        float floorThickness = 0.16f;
        int plinthCourses = 1;
        bool steppedFooting = true;
        bool floorSlab = true;
        ArchitecturalMaterialRole footingRole = ArchitecturalMaterialRole::StoneTrim;
        ArchitecturalMaterialRole plinthRole = ArchitecturalMaterialRole::StoneTrim;
        ArchitecturalMaterialRole floorRole = ArchitecturalMaterialRole::Paving;
        std::string id = "foundation";
        std::string group = "foundation";
        float tile = 0.35f;
    };

    struct FloorParams {
        glm::vec3 center{0.0f};  // slab centre (x, y, z)
        float width = 0.0f;
        float depth = 0.0f;
        float thickness = 0.16f;
        ArchitecturalMaterialRole role = ArchitecturalMaterialRole::Paving;
        std::string id = "floor";
        std::string group = "floors";
        float tile = 0.3f;
    };

    struct ThresholdParams {
        glm::vec3 center{0.0f};  // bottom centre at floor/base elevation
        float width = 0.0f;      // along wall run (X if alongX)
        float depth = 0.0f;      // threshold depth
        float height = 0.12f;
        bool alongX = true;
        ArchitecturalMaterialRole role = ArchitecturalMaterialRole::StoneTrim;
        std::string id = "threshold";
        std::string group = "steps";
        float tile = 0.25f;
    };

    // 4.2 Walls, corners, intersections, ends and pilasters.
    struct WallParams {
        glm::vec3 center{0.0f};  // x/z wall midpoint; y = wall base elevation (bottom)
        float length = 0.0f;
        float height = 0.0f;
        float thickness = 0.0f;
        bool alongX = true;
        ArchitecturalMaterialRole wallRole = ArchitecturalMaterialRole::StoneWall;
        ArchitecturalMaterialRole baseRole = ArchitecturalMaterialRole::StoneTrim;
        ArchitecturalMaterialRole capRole = ArchitecturalMaterialRole::StoneTrim;
        ArchitecturalMaterialRole pilasterRole = ArchitecturalMaterialRole::StoneTrim;
        bool baseCourse = false;
        float baseHeight = 0.0f;   // <=0 auto from thickness
        float baseProjection = 0.03f;
        bool capCourse = false;
        float capHeight = 0.0f;    // <=0 auto from thickness
        float capProjection = 0.04f;
        int pilasters = 0;
        float pilasterWidth = 0.34f;
        float pilasterDepth = 0.10f;
        ArchitecturalComponentStyle::ColumnOrder pilasterOrder =
            ArchitecturalComponentStyle::ColumnOrder::None;
        std::string id = "wall";
        std::string group = "walls";
        float tile = 0.28f;
    };

    struct WallCornerParams {
        glm::vec3 center{0.0f};  // outer corner x/z; y = wall base elevation
        float wallThickness = 0.5f;
        float height = 0.0f;
        int signX = 1;           // 1: wall extends toward -X; -1: toward +X
        int signZ = 1;           // 1: wall extends toward -Z; -1: toward +Z
        int courses = 0;         // <=0 auto from height
        float quoinLength = 0.42f;
        float quoinHeight = 0.0f; // <=0 auto
        ArchitecturalMaterialRole role = ArchitecturalMaterialRole::StoneTrim;
        std::string id = "wall-corner";
        std::string group = "quoins";
        float tile = 0.24f;
    };

    // 4.3 Opening details. Applied after the wall cut is emitted.
    struct OpeningParams {
        bool deepReveal = true;
        bool surround = true;
        bool frame = true;
        bool mullions = true;
        bool shuttersFollowOpening = true;
        bool threshold = true;
        bool balconyTransition = false;
        bool doubleDoor = false;
        float revealDepth = 0.14f;
        float surroundWidth = 0.16f;
        float surroundProjection = 0.05f;
        float sillProjection = 0.10f;
        float leafThickness = 0.07f;
        float mullionWidth = 0.07f;
        bool ornament = true;
        float ornamentDensity = 0.25f;
        ArchitecturalComponentStyle::ArchKind archKind =
            ArchitecturalComponentStyle::ArchKind::Flat;
    };

    // 4.4 Arches, arcades and portal assemblies.
    struct ArchParams {
        glm::vec3 center{0.0f};  // bottom centre of opening at floor/base elevation
        float width = 0.0f;      // clear span
        float height = 0.0f;     // total opening height from bottom to apex
        float springHeight = 0.0f; // optional explicit springing height from bottom
        float rise = 0.0f;       // optional arch rise above springing (<=0 auto)
        float depth = 0.5f;      // wall thickness / ring depth
        bool alongX = true;      // wall plane XY (normal Z) if true, ZY (normal X) otherwise
        ArchitecturalComponentStyle::ArchKind kind =
            ArchitecturalComponentStyle::ArchKind::Semicircular;
        ArchitecturalMaterialRole wallRole = ArchitecturalMaterialRole::StoneWall;
        ArchitecturalMaterialRole trimRole = ArchitecturalMaterialRole::StoneTrim;
        bool cutOpening = true;
        bool ring = true;
        int voussoirs = 0;       // <=0 auto
        float ringThickness = 0.22f;
        float ringProjection = 0.05f;
        int ringLayers = 1;
        bool keystone = true;
        bool imposts = true;
        bool archivolt = false;
        std::string id = "arch";
        std::string group = "arches";
        // Optional exact cut label (used when the arch represents an
        // ArchitecturalPlan opening whose cut label must equal opening.id).
        std::string cutLabel = "";
        float tile = 0.22f;
    };

    struct ArcadeParams {
        glm::vec3 start{0.0f};   // bottom centre of first column (x/z; y = base elevation)
        glm::vec3 end{0.0f};     // bottom centre of last column (axis-aligned only)
        int bays = 0;            // intervals between columns; must be >= 1
        float columnHeight = 0.0f;
        float columnDiameter = 0.34f;
        float depth = 0.5f;
        ArchitecturalComponentStyle::ArchKind archKind =
            ArchitecturalComponentStyle::ArchKind::Semicircular;
        ArchitecturalComponentStyle::ColumnOrder columnOrder =
            ArchitecturalComponentStyle::ColumnOrder::Doric;
        ArchitecturalMaterialRole columnRole = ArchitecturalMaterialRole::StoneTrim;
        ArchitecturalMaterialRole capitalRole = ArchitecturalMaterialRole::StoneTrim;
        ArchitecturalMaterialRole archRole = ArchitecturalMaterialRole::StoneTrim;
        ArchitecturalMaterialRole entablatureRole = ArchitecturalMaterialRole::StoneTrim;
        bool entablature = true;
        float entablatureHeight = 0.32f;
        std::string id = "arcade";
        std::string archGroup = "arcade";
        float tile = 0.24f;
    };

    struct PortalParams {
        glm::vec3 center{0.0f};  // bottom centre of portal at floor elevation
        float width = 0.0f;
        float height = 0.0f;
        float wallThickness = 0.0f;
        bool westFacing = true;  // outward normal is -Z when true, +Z otherwise
        ArchitecturalComponentStyle style;
        ArchitecturalMaterialRole trimRole = ArchitecturalMaterialRole::StoneTrim;
        ArchitecturalMaterialRole timberRole = ArchitecturalMaterialRole::Timber;
        ArchitecturalMaterialRole stepRole = ArchitecturalMaterialRole::StoneTrim;
        bool withDoor = true;
        bool doubleDoor = true;
        bool tympanum = true;
        int steps = 1;
        float stepDepth = 0.9f;
        bool ornament = true;
        float ornamentDensity = 0.4f;
        bool addOpeningRecord = true;
        std::string id = "portal";
        std::string cutLabel = "main-portal";
        std::string group = "portal";
        float tile = 0.2f;
    };

    // 4.5 Columns, piers and supports.
    struct ColumnParams {
        glm::vec3 base{0.0f};   // bottom centre of base
        float height = 0.0f;    // total base+shaft+capital height
        float diameter = 0.0f;  // round shaft diameter / square width
        float depth = 0.0f;     // optional square depth/direction (<=0 uses diameter)
        ArchitecturalComponentStyle::ColumnOrder order =
            ArchitecturalComponentStyle::ColumnOrder::Tuscan;
        ArchitecturalMaterialRole shaftRole = ArchitecturalMaterialRole::StoneTrim;
        ArchitecturalMaterialRole baseRole = ArchitecturalMaterialRole::StoneTrim;
        ArchitecturalMaterialRole capitalRole = ArchitecturalMaterialRole::StoneTrim;
        bool square = false;
        float baseHeight = 0.0f;    // <=0 auto by order
        float capitalHeight = 0.0f; // <=0 auto by order
        std::string id = "column";
        std::string group = "columns";
        float tile = 0.22f;
    };

    // 4.6 Roof assemblies.
    struct RoofParams {
        glm::vec3 center{0.0f};  // x/z footprint centre; y = wallTop elevation
        float span = 0.0f;       // width across the ridge (Z when ridgeAlongX)
        float length = 0.0f;     // length along the ridge (X when ridgeAlongX)
        bool ridgeAlongX = true;
        float pitchDeg = 30.0f;
        float eaveOverhang = 0.35f;
        ArchitecturalStyleProfile::RoofForm form =
            ArchitecturalStyleProfile::RoofForm::Gable;
        ArchitecturalMaterialRole roofRole = ArchitecturalMaterialRole::RoofTile;
        ArchitecturalMaterialRole trimRole = ArchitecturalMaterialRole::StoneTrim;
        ArchitecturalMaterialRole wallRole = ArchitecturalMaterialRole::StoneWall;
        ArchitecturalMaterialRole terraceRole = ArchitecturalMaterialRole::Paving;
        bool ridgeCap = true;
        bool gableVerge = true;
        bool eaveFascia = true;
        bool crossGable = false;
        float crossWingLength = 0.0f;
        float crossWingSpan = 0.0f;
        float crossWingOffset = 0.0f;
        float transitionOverlap = 0.25f;
        float parapetHeight = 0.55f;
        float parapetThickness = 0.16f;
        std::string id = "roof";
        std::string group = "roof";
        float tile = 0.3f;
    };

    // 4.7 Stairs and landings.
    struct StairParams {
        glm::vec3 start{0.0f};      // first riser bottom centre at base elevation
        glm::vec3 direction{1.0f, 0.0f, 0.0f}; // horizontal bottom->top direction
        float width = 1.0f;
        float floorRise = 0.0f;     // vertical rise to top landing/floor
        float run = 0.0f;           // horizontal run for steps; <=0 derives from treadDepth
        float maxRiser = 0.19f;
        float treadDepth = 0.28f;
        int steps = 0;              // <=0 auto from floorRise/maxRiser
        bool landing = false;
        float landingLength = 1.1f;
        float landingThickness = 0.18f;
        bool railings = false;
        float railHeight = 0.9f;
        ArchitecturalMaterialRole stepRole = ArchitecturalMaterialRole::StoneTrim;
        ArchitecturalMaterialRole railRole = ArchitecturalMaterialRole::Timber;
        std::string id = "stair";
        std::string group = "interior-stair";
        float tile = 0.2f;
    };

    // 4.8 Facade composition.
    struct FacadeParams {
        glm::vec3 origin{0.0f};  // x/z = wall plane midpoint; y = wall base elevation
        float width = 0.0f;
        float height = 0.0f;
        float thickness = 0.0f;
        ResidentialOpening::WallSide side = ResidentialOpening::WallSide::South;
        bool emitWall = false;
        ArchitecturalMaterialRole wallRole = ArchitecturalMaterialRole::StoneWall;
        ArchitecturalMaterialRole upperWallRole = ArchitecturalMaterialRole::Whitewash;
        ArchitecturalMaterialRole trimRole = ArchitecturalMaterialRole::StoneTrim;
        ArchitecturalMaterialRole accentRole = ArchitecturalMaterialRole::Azulejo;
        bool upperTransition = false;
        float transitionHeight = 0.0f; // absolute elevation of material transition (metres)
        int bays = 1;
        bool symmetric = true;
        bool pilasters = false;
        int pilastersCount = 0;        // <=0 derives bays+1
        float pilasterWidth = 0.34f;
        float pilasterProjection = 0.10f;
        bool cornice = true;
        float corniceHeight = 0.22f;
        float corniceProjection = 0.16f;
        bool frieze = false;
        float friezeHeight = 0.0f;
        int stringCourses = 0;
        bool azulejoPanels = false;
        bool quoins = false;
        float ornamentDensity = 0.35f;
        ArchitecturalComponentStyle style;
        std::string id = "facade";
        float tile = 0.28f;
    };

    // 4.9 Ornament.
    struct OrnamentParams {
        enum class Kind {
            Cornice, StringCourse, Moulding, Frieze, StoneBand,
            AzulejoPanel, Finial, RoofEdge, PortalOrnament
        };
        Kind kind = Kind::Cornice;
        // Geometric centre for linear panels/cornices/mouldings/friezes/bands;
        // base bottom centre for Finial; midpoint bottom centre for linear
        // roof edge/portal ornament rows.
        glm::vec3 center{0.0f};
        float length = 0.0f;   // horizontal span along X if alongX, else Z
        float height = 0.0f;   // vertical extent
        float depth = 0.0f;    // horizontal projection/thickness
        bool alongX = true;
        ArchitecturalMaterialRole primaryRole = ArchitecturalMaterialRole::StoneTrim;
        ArchitecturalMaterialRole secondaryRole = ArchitecturalMaterialRole::StoneTrim;
        int motifs = 0;        // <=0 auto from length*density
        int layers = 0;        // <=0 auto
        float density = 0.35f;
        std::string id = "ornament";
        std::string group = ""; // empty derives from Kind
        float tile = 0.2f;
    };

    // Diagnostics helper: appends a deterministic warning to plan.warnings.
    static void addComponentWarning(ArchitecturalPlan& plan,
                                    const std::string& component,
                                    const std::string& message);

    static void addBox(ArchitecturalPlan& plan,
                       ArchitecturalPrimitive::Operation op,
                       ArchitecturalMaterialRole role,
                       const glm::vec3& center, const glm::vec3& size,
                       const std::string& group, const std::string& label,
                       float tile = 0.25f, float simplifier = 0.05f,
                       const glm::vec3& rotationDeg = glm::vec3(0.0f));
    static void addPrism(ArchitecturalPlan& plan,
                         ArchitecturalPrimitive::Operation op,
                         ArchitecturalMaterialRole role,
                         const glm::vec3& center, const glm::vec3& size,
                         const std::string& group, const std::string& label,
                         float tile = 0.25f, const glm::vec3& rotationDeg = glm::vec3(0.0f));
    static void addPyramid(ArchitecturalPlan& plan,
                           ArchitecturalPrimitive::Operation op,
                           ArchitecturalMaterialRole role,
                           const glm::vec3& baseCenter, const glm::vec3& size,
                           const std::string& group, const std::string& label,
                           float tile = 0.25f, const glm::vec3& rotationDeg = glm::vec3(0.0f));
    static void addCylinder(ArchitecturalPlan& plan,
                            ArchitecturalPrimitive::Operation op,
                            ArchitecturalMaterialRole role,
                            const glm::vec3& center, float diameter, float height,
                            const std::string& group, const std::string& label,
                            float tile = 0.25f);

    // Opening cuts/details. Call cutOpening() for every opening after walls
    // are emitted and before frames; call addOpeningDetails() afterwards.
    static glm::vec3 openingCutSize(const ResidentialOpening& opening,
                                    const glm::vec3& wallSize);
    static void cutOpening(ArchitecturalPlan& plan, const ResidentialOpening& opening);
    static Emission addOpeningCut(ArchitecturalPlan& plan,
                                  const ResidentialOpening& opening,
                                  const ArchitecturalComponentStyle& style);
    static void addOpeningDetails(ArchitecturalPlan& plan,
                                  const ResidentialOpening& opening,
                                  const ArchitecturalStyleProfile& profile);
    static Emission addOpeningDetailsEx(ArchitecturalPlan& plan,
                                        const ResidentialOpening& opening,
                                        const ArchitecturalStyleProfile& profile,
                                        const OpeningParams& params);
    static Emission addOpeningDetailsEx(ArchitecturalPlan& plan,
                                        const ResidentialOpening& opening,
                                        const ArchitecturalStyleProfile& profile);
    static Emission addOpeningAssembly(ArchitecturalPlan& plan,
                                       const ResidentialOpening& opening,
                                       const ArchitecturalStyleProfile& profile,
                                       const OpeningParams& params);
    static Emission addOpeningAssembly(ArchitecturalPlan& plan,
                                       const ResidentialOpening& opening,
                                       const ArchitecturalStyleProfile& profile);

    // True when the given arch form/width/height yields a valid head cut and
    // ring geometry (used by generators and tests to avoid silent
    // substitution of unrepresentable arched openings).
    static bool archFits(ArchitecturalComponentStyle::ArchKind kind,
                         float width, float height);

    // 4.1 - 4.9 families.
    static Emission addFoundation(ArchitecturalPlan& plan, const FoundationParams& params);
    static Emission addFloorSlab(ArchitecturalPlan& plan, const FloorParams& params);
    static Emission addThreshold(ArchitecturalPlan& plan, const ThresholdParams& params);
    static Emission addWall(ArchitecturalPlan& plan, const WallParams& params);
    static Emission addWallCorner(ArchitecturalPlan& plan, const WallCornerParams& params);
    static Emission addWallIntersection(ArchitecturalPlan& plan, const WallCornerParams& params);
    static Emission addWallEnd(ArchitecturalPlan& plan, const WallCornerParams& params);
    static Emission addArch(ArchitecturalPlan& plan, const ArchParams& params);
    static Emission addArcade(ArchitecturalPlan& plan, const ArcadeParams& params);
    static Emission addPortal(ArchitecturalPlan& plan, const PortalParams& params);
    static Emission addColumn(ArchitecturalPlan& plan, const ColumnParams& params);
    static Emission addPilaster(ArchitecturalPlan& plan, const ColumnParams& params);
    static Emission addPier(ArchitecturalPlan& plan, const ColumnParams& params);
    static Emission addRoofAssembly(ArchitecturalPlan& plan, const RoofParams& params,
                                    float* outRise = nullptr);
    static Emission addStair(ArchitecturalPlan& plan, const StairParams& params);
    static Emission addFacadeComposition(ArchitecturalPlan& plan, const FacadeParams& params);
    static Emission addOrnament(ArchitecturalPlan& plan, const OrnamentParams& params);
    static Emission addCornice(ArchitecturalPlan& plan, const OrnamentParams& params);
    static Emission addStringCourse(ArchitecturalPlan& plan, const OrnamentParams& params);
    static Emission addMoulding(ArchitecturalPlan& plan, const OrnamentParams& params);
    static Emission addFrieze(ArchitecturalPlan& plan, const OrnamentParams& params);
    static Emission addStoneBand(ArchitecturalPlan& plan, const OrnamentParams& params);
    static Emission addAzulejoPanel(ArchitecturalPlan& plan, const OrnamentParams& params);
    static Emission addFinial(ArchitecturalPlan& plan, const OrnamentParams& params);
    static Emission addRoofEdge(ArchitecturalPlan& plan, const OrnamentParams& params);
    static Emission addPortalOrnament(ArchitecturalPlan& plan, const OrnamentParams& params);

    // Roof: gable prism, hip pyramid, flat terrace with parapet, or steep
    // thatched prism. Returns roof rise above wallTop.
    static float addRoof(ArchitecturalPlan& plan,
                         const ArchitecturalStyleProfile& profile,
                         float width, float depth, float wallTop,
                         float roofPitchDeg, float eaveOverhang);

    static void addChimney(ArchitecturalPlan& plan,
                           const ArchitecturalStyleProfile& profile,
                           const glm::vec3& base, float height);
    static void addExternalStoneStair(ArchitecturalPlan& plan,
                                      const ArchitecturalStyleProfile& profile,
                                      float wallX, float floorBase, float storeyHeight,
                                      float depth, float zCenter, bool doorOnSouth);
    static void addBalcony(ArchitecturalPlan& plan,
                           const ArchitecturalStyleProfile& profile,
                           float width, float floorY, float zFront, float depth,
                           float offsetX = 0.0f);
    static void addVeranda(ArchitecturalPlan& plan,
                           const ArchitecturalStyleProfile& profile,
                           float width, float floorBase, float storeyHeight,
                           float zFront, float depth, float offsetX = 0.0f);
    static void addHearth(ArchitecturalPlan& plan,
                          const ArchitecturalStyleProfile& profile,
                          const glm::vec3& center, float width);
    static void addInteriorStair(ArchitecturalPlan& plan,
                                 ArchitecturalMaterialRole role,
                                 const glm::vec3& start, float floorRise,
                                 float run, float width, bool alongX);
    static void addColumnRow(ArchitecturalPlan& plan,
                             ArchitecturalMaterialRole role,
                             const glm::vec3& start, const glm::vec3& end,
                             int count, float height, float diameter);
    static void addColumnRow(ArchitecturalPlan& plan,
                             ArchitecturalMaterialRole role,
                             const glm::vec3& start, const glm::vec3& end,
                             int count, float height, float diameter,
                             ArchitecturalComponentStyle::ColumnOrder order,
                             ArchitecturalMaterialRole capitalRole,
                             const std::string& id = "columns");
    static void addEspigueiro(ArchitecturalPlan& plan,
                              ArchitecturalMaterialRole stoneRole,
                              ArchitecturalMaterialRole roofRole,
                              const glm::vec3& center, float size);
    static void addOutbuildingWing(ArchitecturalPlan& plan,
                                   const ArchitecturalStyleProfile& profile,
                                   const glm::vec3& center, float width, float depth,
                                   float height, float roofPitchDeg);
    static void addEira(ArchitecturalPlan& plan, const glm::vec3& center,
                        float width, float depth, ArchitecturalMaterialRole role);
    static void addCistern(ArchitecturalPlan& plan, const glm::vec3& center,
                           float radius, float height, ArchitecturalMaterialRole role);
    static void addAzulejoBench(ArchitecturalPlan& plan, const glm::vec3& center,
                                float width, float height, float depth);
    static void addFountainBasin(ArchitecturalPlan& plan, const glm::vec3& center,
                                 float radius, float height,
                                 ArchitecturalMaterialRole stoneRole);
    // Emits a timber-framed upper storey skin on a rectangular wall box.
    static void addHalfTimbering(ArchitecturalPlan& plan,
                                 float width, float depth, float floorY,
                                 float storeyHeight, float wallThickness,
                                 ArchitecturalMaterialRole timberRole);
};
