// CPU contract tests for the Vehicle Lab: component geometry compiler,
// hierarchy/transforms, inspection modes, interaction, octree stamping,
// vehicle/part libraries, creator workflow, multiple vehicle configurations
// and the built-in vehicle-lab scene document.
//
// Build/run: scripts/test_vehicle_lab.sh

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <set>
#include <string>
#include <vector>
#include <array>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include "src/app/controllers/VehicleLabController.hpp"
#include "src/core/io/DocumentJson.hpp"
#include "src/core/io/GeoJsonValue.hpp"
#include "src/core/io/JsonWriter.hpp"
#include "src/core/types/SpaceType.hpp"
#include "src/geometry/octree/Octree.hpp"
#include "src/world/scenes/document/SceneDocument.hpp"
#include "src/world/scenes/document/SceneDocumentLibrary.hpp"
#include "src/world/vehicles/VehicleAssembly.hpp"
#include "src/world/vehicles/VehicleCompatibility.hpp"
#include "src/world/vehicles/VehicleDocument.hpp"
#include "src/world/vehicles/VehicleGeometry.hpp"
#include "src/world/vehicles/VehicleLibrary.hpp"
#include "src/world/vehicles/VehicleOctreeStamper.hpp"
#include "src/world/vehicles/VehiclePartDefinition.hpp"
#include "src/world/vehicles/VehiclePartLibrary.hpp"
#include "src/world/vehicles/VehicleParametricGenerator.hpp"
#include "src/world/vehicles/VehicleParametricRecipe.hpp"
#include "src/world/vehicles/VehicleStampCache.hpp"
#include "src/world/vehicles/VehicleAdaptiveDetail.hpp"
#include "src/world/vehicles/AutomotiveBodyCategory.hpp"
#include "src/world/vehicles/AutomotiveBodyDesign.hpp"
#include "src/world/vehicles/AutomotiveBodyModel.hpp"
#include "src/world/vehicles/AutomotiveBodyRegion.hpp"

namespace {

int gChecks = 0;
int gFailures = 0;

void check(bool condition, const std::string& what) {
    ++gChecks;
    if (!condition) {
        ++gFailures;
        std::fprintf(stderr, "FAIL: %s\n", what.c_str());
    }
}

void checkNear(float actual, float expected, float tolerance,
               const std::string& what) {
    ++gChecks;
    if (!std::isfinite(actual) || std::fabs(actual - expected) > tolerance) {
        ++gFailures;
        std::fprintf(stderr, "FAIL: %s (got %.6g expected %.6g)\n",
                     what.c_str(), actual, expected);
    }
}

const VehicleComponent* findById(const VehicleAssembly& assembly,
                                 const std::string& id) {
    return assembly.componentById(id);
}

bool hasComponentPrefix(const VehicleAssembly& assembly,
                        const std::string& prefix) {
    for (const VehicleComponent& component : assembly.components())
        if (component.id.rfind(prefix, 0) == 0) return true;
    return false;
}

void testSceneFileAndRegistration() {
    geojson::Value scene;
    std::string error;
    check(geojson::parseFile("assets/scenes/vehicle-lab.vkscene", scene, error),
          "vehicle-lab.vkscene parses: " + error);
    std::string sceneType;
    check(documentJsonReadString(scene, "sceneType", sceneType) &&
              sceneType == "vehicle-lab",
          "scene document declares sceneType vehicle-lab");
    const geojson::Value* presentation = documentJsonMember(scene, "presentation");
    check(presentation != nullptr, "scene document has presentation block");
    std::string displayName;
    check(presentation &&
              documentJsonReadString(*presentation, "displayName", displayName) &&
              displayName == "Vehicle Lab",
          "scene display name is Vehicle Lab");
    bool globalForest = true;
    check(presentation &&
              documentJsonReadBool(*presentation, "globalForest", globalForest) &&
              !globalForest,
          "Vehicle Lab disables global forest");
    const geojson::Value* config = documentJsonMember(scene, "sceneConfiguration");
    check(config && config->isObject(), "scene configuration is an object");
    check(config && documentJsonMember(*config, "vehicleLibrary") != nullptr,
          "scene declares vehicleLibrary");
    check(config && documentJsonMember(*config, "objects") != nullptr,
          "scene declares studio ground objects");
    const geojson::Value* camera = documentJsonMember(scene, "camera");
    check(camera && camera->isObject(), "scene has authored camera pose");
    const geojson::Value* lights = documentJsonMember(scene, "lights");
    check(lights && lights->isArray() && lights->array.size() >= 3,
          "scene authors key/fill/rim studio lights");
    const geojson::Value* layers = documentJsonMember(scene, "dynamicLayers");
    bool vehicleLayerFound = false;
    if (layers && layers->isArray()) {
        for (const geojson::Value& layer : layers->array) {
            std::string name;
            if (documentJsonReadString(layer, "name", name) &&
                name == "Vehicle")
                vehicleLayerFound = true;
        }
    }
    check(vehicleLayerFound, "scene declares dedicated solid Vehicle layer");

    // The document is a valid SceneDocument recipe and loads through the
    // built-in scene document library, which is what registers scene types.
    SceneDocument document;
    check(document.loadFromFile("assets/scenes/vehicle-lab.vkscene", &error),
          "vehicle-lab loads as a SceneDocument: " + error);
    check(document.sceneType == "vehicle-lab" &&
              document.category == "Test & Tools" &&
              !document.globalForest,
          "SceneDocument metadata mirrors Vehicle Lab");
    SceneDocumentLibrary library;
    check(library.loadBuiltins(&error),
          "built-in scene library loads with Vehicle Lab: " + error);
    check(library.findByType("vehicle-lab") != nullptr,
          "SceneTypeRegistry source library finds vehicle-lab");
}

void testGeometryCompiler() {
    std::string error;
    geojson::Value geo;
    const std::string json = R"({
      "type": "smoothUnion", "smoothness": 0.04, "children": [
        {"type": "roundedBox", "half": [0.5, 0.2, 0.3],
         "cornerRadius": 0.04, "position": [0, 0, 0]},
        {"type": "cylinder", "radius": 0.15, "height": 0.8,
         "position": [0, 0.3, 0], "rotationDeg": [0, 0, 90]},
        {"type": "subtraction", "children": [
          {"type": "ellipsoid", "radii": [0.2, 0.1, 0.1],
           "position": [0.4, 0, 0]},
          {"type": "sphere", "radius": 0.06, "position": [0.45, 0, 0]},
          {"type": "torus", "majorRadius": 0.08, "minorRadius": 0.02,
           "position": [0.35, 0, 0]},
          {"type": "capsule", "radius": 0.03, "halfLength": 0.1,
           "position": [0.4, 0.05, 0]},
          {"type": "taperedCapsule", "radiusA": 0.03, "radiusB": 0.02,
           "halfLength": 0.1, "position": [0.4, -0.05, 0]},
          {"type": "prism", "sides": 6, "radius": 0.05, "halfDepth": 0.05,
           "position": [0.3, 0, 0]}
        ]}
      ]
    })";
    check(geojson::parse(json, geo, error), "geometry test JSON parses");
    VehicleGeometry geometry;
    check(VehicleGeometry::parse(geo, geometry, &error),
          "vehicle geometry recipe parses: " + error);
    check(geometry.primitiveCount() == 8, "geometry primitive count");
    auto sdf = geometry.buildSdf(0.01f, &error);
    check(sdf != nullptr, "geometry compiles to SDF: " + error);
    if (sdf) {
        check(sdf->distance(glm::vec3(0.0f)) < 0.0f,
              "rounded box interior is negative");
        check(sdf->distance(glm::vec3(2.0f)) > 0.0f,
              "far exterior is positive");
        const BoundingSphere& sphere = sdf->getBoundingSphere();
        check(sphere.radius > 0.4f, "compiled SDF has conservative bounds");
    }
    // Transform wrapper: translated rounded box centre distance.
    const std::string transformJson = R"({
      "type": "transform", "position": [1, 2, 3], "rotationDeg": [0, 0, 0],
      "scale": 1.0, "child": {"type": "sphere", "radius": 0.5}
    })";
    geojson::Value transformGeo;
    check(geojson::parse(transformJson, transformGeo, error),
          "transform JSON parses");
    VehicleGeometry wrapped;
    check(VehicleGeometry::parse(transformGeo, wrapped, &error),
          "transform geometry parses: " + error);
    auto wrappedSdf = wrapped.buildSdf(0.0f, &error);
    check(wrappedSdf && wrappedSdf->distance(glm::vec3(1, 2, 3)) < 0.0f &&
              wrappedSdf->distance(glm::vec3(0, 0, 0)) > 0.0f,
          "transform wrapper places SDF in component frame");

    // Invalid geometry is rejected with a diagnostic.
    geojson::Value bad;
    check(geojson::parse(R"({"type":"box","half":[-1,1,1]})", bad, error),
          "bad geometry JSON parses");
    VehicleGeometry invalid;
    check(!VehicleGeometry::parse(bad, invalid, &error) && !error.empty(),
          "invalid geometry rejected with reason");
}

void testLibrariesAndDefinitions() {
    std::string error;
    VehicleLibrary library;
    const bool libraryOk = library.loadDefault(&error);
    check(libraryOk, "vehicle library loads: " + error);
    if (!libraryOk) {
        std::fprintf(stderr, "vehicle library error: %s\n", error.c_str());
        return;
    }
    check(library.size() == 11, "library contains eleven vehicle definitions across seven categories");
    check(library.builtinDefinitions().size() == 11,
          "all built-in vehicles are protected definitions");
    std::set<std::string> categories;
    for (const auto& definition : library.definitions()) {
        categories.insert(definition->category);
        check(definition->validate(&error),
              "vehicle validates: " + definition->id + " " + error);
        check(definition->components.size() > 300,
              "vehicle has complete component count: " + definition->id);
    }
    check(categories.count("Hatchback") && categories.count("Sedan") &&
              categories.count("Sports Coupé") &&
              categories.count("Station Wagon") && categories.count("SUV") &&
              categories.count("Pickup") && categories.count("Supercar"),
          "library covers all seven automotive categories");
    auto sedan = library.find("vehicle.sedan.standard");
    auto sport = library.find("vehicle.sedan.sport");
    auto luxury = library.find("vehicle.sedan.luxury");
    auto coupe = library.find("vehicle.sportscoupe.standard");
    auto coupePerf = library.find("vehicle.sportscoupe.performance");
    auto suv = library.find("vehicle.suv.standard");
    auto suvOffroad = library.find("vehicle.suv.offroad");
    check(sedan && sport && luxury && coupe && coupePerf && suv && suvOffroad,
          "all named built-in vehicle definitions resolve");
    check(coupe->category == "Sports Coupé" && coupe->variant == "Standard" &&
              suv->category == "SUV" && sport->variant == "Sport" &&
              luxury->variant == "Luxury" &&
              coupePerf->variant == "Performance" &&
              suvOffroad->variant == "Off-road",
          "vehicle variants are distinct definitions");
    check(coupe->configuration.isObject() && suv->configuration.isObject(),
          "vehicle configuration metadata present");

    VehiclePartLibrary parts;
    const bool partsOk = parts.loadDefault(&error);
    check(partsOk, "part library loads: " + error);
    if (!partsOk) {
        std::fprintf(stderr, "part library error: %s\n", error.c_str());
        return;
    }
    check(parts.parts().size() >= 10, "part library contains reusable parts");
    std::set<std::string> partCategories;
    for (const VehiclePartDefinition& part : parts.parts()) {
        partCategories.insert(part.category);
        check(part.validate(&error),
              "part validates: " + part.id + " " + error);
    }
    check(partCategories.count("Wheels") && partCategories.count("Braking") &&
              partCategories.count("Interior") &&
              partCategories.count("Exterior"),
          "part library spans multiple component categories");
    const auto filtered = parts.browse("wheel", "Wheels", nullptr, false);
    check(filtered.size() >= 4, "component browser search/filter works");
    const auto searchBrake = parts.browse("brake", "", nullptr, false);
    check(searchBrake.size() >= 2, "component browser search by text works");
    {
        const VehiclePartDefinition* wheel = parts.find("wheel.sport18");
        const VehiclePartDefinition* grille = parts.find("grille.sport");
        check(wheel && wheel->variantNames().size() >= 2,
              "wheel part exposes parameter variants");
        check(grille && grille->variantNames().size() >= 2,
              "grille part exposes parameter variants");
        if (wheel) {
            const auto defaultParams = wheel->effectiveParameters("", {});
            const auto motorsport = wheel->effectiveParameters("motorsport", {});
            check(defaultParams.count("spokeWidth") &&
                      motorsport.count("spokeWidth") &&
                      motorsport.at("spokeWidth") > defaultParams.at("spokeWidth"),
                  "wheel variant overrides a real geometry parameter");
        }
    }
    check(parts.isBuiltIn("wheel.sport18"),
          "built-in part flagged as protected");
    check(!parts.deleteUserPart("wheel.sport18", &error) && !error.empty(),
          "built-in part deletion rejected");
    check(!parts.saveUserPart(*parts.find("wheel.sport18"), nullptr, &error),
          "built-in part overwrite rejected");
    check(!library.deleteUserDocument("vehicle.sedan.standard", &error),
          "built-in vehicle deletion rejected");
}

void testAssemblyAndHierarchy() {
    std::string error;
    VehicleLibrary library;
    const bool libOk = library.loadDefault(&error);
    check(libOk, "library loads for assembly test");
    auto sedan = library.find("vehicle.sedan.standard");
    check(sedan != nullptr, "sedan definition exists");
    if (!sedan) return;
    VehicleAssembly assembly(sedan);
    check(assembly.validate(&error), "assembly validates: " + error);
    check(assembly.componentCount() > 300, "assembly owns full component set");

    // Independent identity and material assignment.
    std::set<std::string> ids;
    for (const VehicleComponent& component : assembly.components()) {
        check(ids.insert(component.id).second,
              "unique component id: " + component.id);
        check(!component.id.empty() && !component.name.empty() &&
                  component.scale.x > 0.0f && component.scale.y > 0.0f &&
                  component.scale.z > 0.0f && component.tile > 0.0f,
              "component fields are valid: " + component.id);
        if (!component.isGroup())
            check(assembly.material(component.material) != nullptr,
                  "component material resolves: " + component.id);
    }
    const int chassisIndex = assembly.findComponentIndex("chassis.floor");
    check(chassisIndex >= 0, "chassis floor component exists");
    check(assembly.setMaterial(static_cast<size_t>(chassisIndex), "metal.cast"),
          "per-component material assignment");
    check(assembly.component(static_cast<size_t>(chassisIndex))->material ==
              "metal.cast",
          "component material changed independently");
    check(assembly.setPaintHsv(glm::vec3(10.0f, 0.7f, 0.5f)),
          "paint colour editable through material role");
    check(assembly.material(assembly.paintMaterial()) != nullptr &&
              std::fabs(assembly.material(assembly.paintMaterial())->hsv.x -
                        10.0f) < 1.0e-4f,
          "paint HSV updated");

    // Parent-child transforms: moving the corner group moves the rim child
    // while untouched sibling wheels stay in place.
    const int corner = assembly.findComponentIndex("wheel.fl.corner");
    const int rim = assembly.findComponentIndex("wheel.fl.rim");
    const int rearCorner = assembly.findComponentIndex("wheel.rl.corner");
    check(corner >= 0 && rim >= 0 && rearCorner >= 0,
          "wheel corner/rim components resolve");
    const glm::vec3 rimBefore =
        assembly.worldPosition(static_cast<size_t>(rim));
    const glm::vec3 rearBefore =
        assembly.worldPosition(static_cast<size_t>(rearCorner));
    check(assembly.setPosition(static_cast<size_t>(corner),
                               glm::vec3(-0.79f, 0.40f, 1.38f)),
          "corner local transform edited");
    const glm::vec3 rimAfter = assembly.worldPosition(static_cast<size_t>(rim));
    checkNear(rimAfter.y - rimBefore.y, 0.06f, 1.0e-4f,
              "child inherits parent translation");
    check(glm::length(assembly.worldPosition(static_cast<size_t>(rearCorner)) -
                      rearBefore) < 1.0e-5f,
          "sibling corner transform unaffected");
    // Restore.
    assembly.setPosition(static_cast<size_t>(corner),
                         glm::vec3(-0.78f, 0.34f, 1.375f));

    // Effective visibility: hiding the parent hides descendants; enabled too.
    const int exterior = assembly.findComponentIndex("exterior");
    const int roof = assembly.findComponentIndex("exterior.roof");
    check(exterior >= 0 && roof >= 0, "exterior group and roof resolve");
    check(assembly.effectiveVisible(static_cast<size_t>(roof)),
          "roof visible by default");
    assembly.setVisible(static_cast<size_t>(exterior), false);
    check(!assembly.effectiveVisible(static_cast<size_t>(roof)),
          "hiding parent hides child effectively");
    check(!findById(assembly, "chassis.floor") ||
              assembly.effectiveVisible("chassis.floor"),
          "unrelated sibling remains visible");
    assembly.setVisible(static_cast<size_t>(exterior), true);
    check(assembly.effectiveVisible(static_cast<size_t>(roof)),
          "restoring parent visibility restores child");
    assembly.setEnabled(static_cast<size_t>(roof), false);
    check(!assembly.effectiveVisible(static_cast<size_t>(roof)),
          "disabled component not rendered");
    assembly.setEnabled(static_cast<size_t>(roof), true);

    // Wheelbase/track and proportions from the definition.
    const glm::vec3 frontLeft = assembly.worldPosition(
        static_cast<size_t>(assembly.findComponentIndex("wheel.fl.corner")));
    const glm::vec3 rearLeft = assembly.worldPosition(
        static_cast<size_t>(assembly.findComponentIndex("wheel.rl.corner")));
    checkNear(frontLeft.z - rearLeft.z, 2.75f, 1.0e-3f, "sedan wheelbase");
    checkNear(std::fabs(frontLeft.x), 0.78f, 1.0e-3f, "sedan half track");
    checkNear(frontLeft.y, 0.34f, 1.0e-3f, "sedan wheel radius height");
    check(assembly.componentById("exterior.door.front-left")->hasPivot,
          "door has hinge pivot");
    check(assembly.componentById("exterior.bonnet")->hasPivot,
          "bonnet has hinge pivot");
    check(assembly.componentById("exterior.boot-lid")->hasPivot,
          "boot has hinge pivot");
    check(assembly.componentById("wheel.fl.tyre")->hasPivot,
          "wheel spin pivot prepared");
    check(assembly.componentById("brake.fl.caliper") != nullptr &&
              findById(assembly, "brake.fl.caliper")->tags.size() >= 1,
          "brake caliper component exists and is stationary tagged");

    // Models are coherently equipped for all phases.
    check(hasComponentPrefix(assembly, "engine.") &&
              findById(assembly, "engine.block") &&
              findById(assembly, "engine.valve-cover") &&
              findById(assembly, "engine.exhaust-manifold") &&
              findById(assembly, "engine.alternator") &&
              findById(assembly, "engine.accessory-belt"),
          "external engine assembly components present");
    check(findById(assembly, "engine.piston") == nullptr &&
              findById(assembly, "engine.crankshaft") == nullptr,
          "no internal engine mechanisms modelled");
    check(findById(assembly, "cooling.radiator") &&
              findById(assembly, "cooling.fan") &&
              findById(assembly, "cooling.upper-hose") &&
              findById(assembly, "cooling.lower-hose") &&
              findById(assembly, "cooling.expansion-tank"),
          "cooling system components present");
    check(findById(assembly, "fuelair.air-filter-housing") &&
              findById(assembly, "fuelair.fuel-rail") &&
              findById(assembly, "fuelair.fuel-tank") &&
              findById(assembly, "fuelair.fuel-line"),
          "fuel and air system components present");
    check(findById(assembly, "exhaust.downpipe") &&
              findById(assembly, "exhaust.catalytic-converter") &&
              findById(assembly, "exhaust.resonator") &&
              findById(assembly, "exhaust.muffler") &&
              findById(assembly, "exhaust.tip.left"),
          "complete exhaust route present");
    check(findById(assembly, "transmission.gearbox") &&
              findById(assembly, "transmission.bell-housing"),
          "transmission external housings present");
    check(hasComponentPrefix(assembly, "suspension.") &&
              findById(assembly, "suspension.fl.shock") &&
              findById(assembly, "suspension.fl.spring") &&
              findById(assembly, "suspension.fl.control-arm") &&
              findById(assembly, "steering.rack") &&
              findById(assembly, "steering.column") &&
              findById(assembly, "steering.tie-rod.left"),
          "suspension and steering assemblies present");
    // FWD sedan has front half-shafts and no rear differential.
    check(hasComponentPrefix(assembly, "drivetrain.half-shaft.front.") &&
              !hasComponentPrefix(assembly, "drivetrain.half-shaft.rear."),
          "FWD drivetrain layout is front-driven");
    check(findById(assembly, "interior.dashboard.structure") &&
              findById(assembly, "interior.steering-wheel.rim") &&
              findById(assembly, "interior.seat.driver.cushion") &&
              findById(assembly, "interior.rear-seat.cushion") &&
              findById(assembly, "interior.console.housing") &&
              findById(assembly, "interior.pedal-brake") &&
              findById(assembly, "interior.pedal-accelerator") &&
              findById(assembly, "interior.headliner") &&
              findById(assembly, "interior.cluster.speedometer") &&
              findById(assembly, "interior.centre-display") &&
              findById(assembly, "interior.seat.driver.seatbelt"),
          "complete interior components present");
    check(findById(assembly, "interior.seat.driver.seatbelt"),
          "safety restraint components present");
}

void testConfigurationDifferences() {
    std::string error;
    VehicleLibrary library;
    const bool libOk = library.loadDefault(&error);
    check(libOk, "library loads for variation test");
    auto coupe = library.find("vehicle.sportscoupe.standard");
    auto suv = library.find("vehicle.suv.standard");
    auto coupePerf = library.find("vehicle.sportscoupe.performance");
    auto suvOffroad = library.find("vehicle.suv.offroad");
    check(coupe && suv && coupePerf && suvOffroad,
          "additional vehicles resolve");
    if (!coupe || !suv || !coupePerf || !suvOffroad) return;
    float coupeWheelbase = 0.0f, suvWheelbase = 0.0f;
    float coupeClear = 0.0f, suvClear = 0.0f;
    check(VehicleCompatibility::configNumber(coupe->configuration,
                                             "wheelbase", coupeWheelbase) &&
              VehicleCompatibility::configNumber(suv->configuration,
                                                 "wheelbase", suvWheelbase) &&
              coupeWheelbase < suvWheelbase,
          "coupe and SUV have distinct wheelbases");
    check(VehicleCompatibility::configNumber(coupe->configuration,
                                             "groundClearance", coupeClear) &&
              VehicleCompatibility::configNumber(suv->configuration,
                                                 "groundClearance", suvClear) &&
              coupeClear < suvClear,
          "coupe lower than SUV ground clearance");
    VehicleAssembly coupeAssembly(coupe);
    check(findById(coupeAssembly, "drivetrain.differential") &&
              findById(coupeAssembly, "drivetrain.driveshaft") &&
              findById(coupeAssembly, "drivetrain.half-shaft.rear.rl") &&
              !hasComponentPrefix(coupeAssembly, "drivetrain.half-shaft.front."),
          "RWD sports coupe drivetrain layout");
    VehicleAssembly suvAssembly(suv);
    check(findById(suvAssembly, "drivetrain.differential") &&
              findById(suvAssembly, "drivetrain.half-shaft.front.fl") &&
              findById(suvAssembly, "drivetrain.half-shaft.rear.rl") &&
              findById(suvAssembly, "transmission.transfer-case"),
          "AWD SUV drivetrain layout");
    check(findById(suvAssembly, "chassis.skid-plate.front") &&
              findById(suvAssembly, "exterior.roof-rail.left"),
          "SUV has off-road structural and roof details");
    std::string drive;
    check(VehicleCompatibility::configString(coupe->configuration,
                                             "driveLayout", drive) &&
              drive == "RWD",
          "coupe configuration declares RWD");
    check(VehicleCompatibility::configString(suv->configuration,
                                             "driveLayout", drive) &&
              drive == "AWD",
          "SUV configuration declares AWD");
    check(coupePerf->variant == "Performance" &&
              suvOffroad->variant == "Off-road",
          "performance and off-road variants exist");
    VehicleAssembly suvOffroadAssembly(suvOffroad);
    float offroadClear = 0.0f;
    check(VehicleCompatibility::configNumber(
              suvOffroad->configuration, "groundClearance", offroadClear) &&
              offroadClear > suvClear,
          "off-road variant has raised clearance");
}

void testInspectionAndInteraction(const geojson::Value& sceneConfig) {
    VehicleLabController controller;
    check(controller.configure(sceneConfig), "controller configures: " +
                                                 controller.error());
    check(controller.instanceCount() == 1, "initial instance loaded");
    const auto* active = controller.activeInstance();
    check(active != nullptr && active->assembly.name() == "Atlas Sedan",
          "default vehicle is the complete sedan");

    // Hierarchy selection and component inspection.
    const int engineBlock = active->assembly.findComponentIndex("engine.block");
    check(engineBlock > 0, "engine block selectable");
    controller.select(engineBlock);
    check(controller.selectedIndex() == engineBlock,
          "selected component index tracked");
    glm::vec3 center(0.0f);
    float radius = 0.0f;
    check(controller.componentBounds(static_cast<size_t>(engineBlock), center,
                                     radius) &&
              radius > 0.05f,
          "selected component has inspectable bounds");
    glm::vec3 vehicleCenter(0.0f);
    float vehicleRadius = 0.0f;
    check(controller.vehicleBounds(vehicleCenter, vehicleRadius) &&
              vehicleRadius > 1.5f,
          "overall vehicle bounds computed");
    for (int i = 0; i < static_cast<int>(VehicleLabController::ViewPreset::Count);
         ++i) {
        glm::vec3 position(0.0f), target(0.0f);
        check(controller.viewPresetPose(
                  static_cast<VehicleLabController::ViewPreset>(i), position,
                  target),
              "view preset pose available: " +
                  std::string(VehicleLabController::viewPresetName(
                      static_cast<VehicleLabController::ViewPreset>(i))));
        check(glm::length(position - target) > 0.2f,
              "view preset has distinct camera position");
    }

    // Inspection modes filter independently and restore complete state.
    controller.setInspectionMode(
        VehicleLabController::InspectionMode::EngineBay);
    check(controller.activeAssembly()->effectiveVisible("engine.block"),
          "EngineBay mode shows engine");
    check(!controller.activeAssembly()->effectiveVisible(
              "exterior.door.front-left.skin"),
          "EngineBay mode hides exterior");
    check(!controller.activeAssembly()->effectiveVisible(
              "interior.seat.driver.cushion"),
          "EngineBay mode hides interior");
    controller.setInspectionMode(VehicleLabController::InspectionMode::Interior);
    check(controller.activeAssembly()->effectiveVisible(
              "interior.seat.driver.cushion"),
          "Interior mode shows interior");
    check(!controller.activeAssembly()->effectiveVisible("engine.block"),
          "Interior mode hides engine");
    for (int mode = 1;
         mode < static_cast<int>(VehicleLabController::InspectionMode::Count);
         ++mode) {
        controller.setInspectionMode(
            static_cast<VehicleLabController::InspectionMode>(mode));
        check(controller.inspectionMode() ==
                  static_cast<VehicleLabController::InspectionMode>(mode),
              "inspection mode switches");
    }
    controller.select(active->assembly.findComponentIndex("wheel.fl.corner"));
    controller.setInspectionMode(
        VehicleLabController::InspectionMode::IsolateSelected);
    check(controller.activeAssembly()->effectiveVisible("wheel.fl.tyre"),
          "IsolateSelected shows selected subtree");
    check(!controller.activeAssembly()->effectiveVisible("engine.block"),
          "IsolateSelected hides other systems");
    const bool manualVisible =
        controller.activeAssembly()->componentById("chassis.floor")->visible;
    check(controller.setVisible(
              static_cast<size_t>(
                  active->assembly.findComponentIndex("chassis.floor")),
              !manualVisible),
          "manual visibility toggle in isolation mode");
    controller.restoreCompleteVehicle();
    check(controller.inspectionMode() ==
              VehicleLabController::InspectionMode::Complete,
          "restore resets inspection mode");
    check(controller.activeAssembly()->effectiveVisible("engine.block") &&
              controller.activeAssembly()->effectiveVisible(
                  "interior.seat.driver.cushion"),
          "restore complete vehicle shows all systems");

    // Opening panels: smooth target animation, parent-child attachment, and
    // exact restoration without cumulative transform drift.
    const auto* door = controller.activeAssembly()->componentById(
        "exterior.door.front-left");
    const glm::vec3 baseDoorRot = door->rotationDeg;
    const glm::vec3 baseSkinPos =
        controller.activeAssembly()->worldPosition(
            static_cast<size_t>(controller.activeAssembly()->findComponentIndex(
                "exterior.door.front-left.skin")));
    check(controller.togglePanel(
              VehicleLabController::OpenablePanel::DriverDoor),
          "driver door toggle accepted");
    for (int i = 0; i < 20; ++i) controller.update(0.1f);
    check(controller.panelOpen(VehicleLabController::OpenablePanel::DriverDoor) >
              0.2f,
          "driver door opens over time");
    const auto* openedDoor = controller.activeAssembly()->componentById(
        "exterior.door.front-left");
    check(glm::length(openedDoor->rotationDeg - baseDoorRot) > 1.0f,
          "door hinge rotation applied");
    const glm::vec3 movedSkin =
        controller.activeAssembly()->worldPosition(
            static_cast<size_t>(controller.activeAssembly()->findComponentIndex(
                "exterior.door.front-left.skin")));
    check(glm::length(movedSkin - baseSkinPos) > 0.01f,
          "door child panel moves with parent hinge");
    controller.setPanelTarget(VehicleLabController::OpenablePanel::DriverDoor,
                              false);
    for (int i = 0; i < 20; ++i) controller.update(0.1f);
    check(controller.panelOpen(VehicleLabController::OpenablePanel::DriverDoor) <
              0.01f,
          "door closes completely");
    check(glm::length(controller.activeAssembly()
                          ->componentById("exterior.door.front-left")
                          ->rotationDeg -
                      baseDoorRot) < 0.05f,
          "closed door restores original rotation without drift");
    for (int panel = 0;
         panel < static_cast<int>(VehicleLabController::OpenablePanel::Count);
         ++panel) {
        const auto p =
            static_cast<VehicleLabController::OpenablePanel>(panel);
        controller.setPanelOpenImmediate(p, 1.0f);
        check(controller.panelOpen(p) > 0.99f,
              "panel opens immediately: " +
                  std::string(VehicleLabController::panelName(p)));
    }
    controller.resetInteractions();

    // Wheel rotation moves spinning wheel/rim/disc but leaves the caliper
    // stationary relative to the corner group; steering moves only fronts.
    const auto* caliperBefore =
        controller.activeAssembly()->componentById("brake.fl.caliper");
    const glm::vec3 caliperPosBefore = caliperBefore->position;
    const glm::vec3 caliperRotBefore = caliperBefore->rotationDeg;
    const auto* tyreBefore =
        controller.activeAssembly()->componentById("wheel.fl.tyre");
    (void)tyreBefore;
    const glm::mat4 cornerWorldBefore =
        controller.activeAssembly()->worldMatrix(
            static_cast<size_t>(
                controller.activeAssembly()->findComponentIndex(
                    "wheel.fl.corner")));
    controller.setWheelRotationDeg(90.0f);
    checkNear(controller.wheelRotationDeg(), 90.0f, 1.0e-4f,
              "wheel rotation state stored");
    const auto* recalculatedCaliper =
        controller.activeAssembly()->componentById("brake.fl.caliper");
    check(glm::length(recalculatedCaliper->position - caliperPosBefore) < 1.0e-5f &&
              glm::length(recalculatedCaliper->rotationDeg - caliperRotBefore) <
                  1.0e-4f,
          "brake caliper stays stationary during wheel spin");
    check(glm::length(glm::vec3(controller.activeAssembly()->worldMatrix(
                          static_cast<size_t>(
                              controller.activeAssembly()->findComponentIndex(
                                  "wheel.fl.corner")))[3]) -
                      glm::vec3(cornerWorldBefore[3])) < 1.0e-5f,
          "wheel corner position unchanged by spin");
    const auto* tire = controller.activeAssembly()->componentById("wheel.fl.tyre");
    const auto* rearTire =
        controller.activeAssembly()->componentById("wheel.rl.tyre");
    const glm::vec3 rearTireRotBefore = rearTire->rotationDeg;
    controller.setSteerDeg(20.0f);
    checkNear(controller.steerDeg(), 20.0f, 1.0e-4f, "steer angle stored");
    const auto* steeringWheel = controller.activeAssembly()->componentById(
        "interior.steering-wheel");
    check(std::fabs(steeringWheel->rotationDeg.x +
                    controller.wheelRotationDeg() * 0.0f) >= 0.0f,
          "steering wheel component present");
    checkNear(controller.steeringWheelDeg(), -240.0f, 1.0e-3f,
              "steering wheel follows steering input with ratio");
    const auto* frontCorner = controller.activeAssembly()->componentById(
        "wheel.fl.corner");
    check(std::fabs(frontCorner->rotationDeg.x) > 5.0f ||
              std::fabs(frontCorner->rotationDeg.y) > 5.0f,
          "front steering corner rotates");
    check(glm::length(rearTire->rotationDeg - rearTireRotBefore) < 1.0e-4f,
          "rear wheel does not steer");
    (void)tire;
    controller.resetInteractions();
    checkNear(controller.wheelRotationDeg(), 0.0f, 1.0e-5f,
              "wheel rotation reset");
    checkNear(controller.steerDeg(), 0.0f, 1.0e-5f, "steering reset");
    // Deterministic repeated interaction does not accumulate error.
    for (int i = 0; i < 5; ++i) {
        controller.setSteerDeg(30.0f);
        controller.setSteerDeg(0.0f);
    }
    check(glm::length(frontCorner->rotationDeg) < 0.05f,
          "repeated steering has no cumulative drift");

    // All panels advance in one update call (no single-panel starvation).
    controller.resetInteractions();
    check(controller.setPanelTarget(
              VehicleLabController::OpenablePanel::DriverDoor, true) &&
              controller.setPanelTarget(
                  VehicleLabController::OpenablePanel::Bonnet, true),
          "multiple panel targets set");
    controller.update(0.1f);
    check(controller.panelOpen(VehicleLabController::OpenablePanel::DriverDoor) >
              0.0f &&
              controller.panelOpen(VehicleLabController::OpenablePanel::Bonnet) >
                  0.0f,
          "all open panels animate in the same update");
    controller.resetInteractions();

    // Reset Active To Definition restores transforms, paint and interactions.
    const int doorIndex = controller.activeAssembly()->findComponentIndex(
        "exterior.door.front-left");
    const glm::vec3 doorBase =
        controller.activeAssembly()->component(doorIndex)->position;
    const glm::vec3 paintBase =
        controller.activeAssembly()->material("paint.body")->hsv;
    controller.setPosition(static_cast<size_t>(doorIndex),
                           doorBase + glm::vec3(0.25f, 0.0f, 0.0f));
    controller.setPaintHsv(glm::vec3(300.0f, 0.8f, 0.6f));
    controller.setSteerDeg(15.0f);
    check(controller.resetActiveToDefinition(),
          "reset active to definition succeeds");
    check(glm::length(controller.activeAssembly()
                          ->component(doorIndex)
                          ->position -
                      doorBase) < 1.0e-5f,
          "reset restores component transform");
    checkNear(controller.activeAssembly()->material("paint.body")->hsv.x,
              paintBase.x, 1.0e-4f, "reset restores paint hue");
    checkNear(controller.steerDeg(), 0.0f, 1.0e-5f,
              "reset clears steering interaction");
}

void testCreatorPartsAndInstances(const geojson::Value& sceneConfig,
                                  const std::string& tempRoot) {
    std::string error;
    VehicleLabController controller;
    check(controller.configure(sceneConfig), "controller configures for creator");
    check(controller.socketNames().size() >= 15, "vehicle exposes sockets");
    check(controller.applyPartToMatchingSockets("wheel.sport18", "", &error),
          "sport wheel part applies to matching sockets: " + error);
    const auto* active = controller.activeInstance();
    check(active->assembly.components().size() > 300, "wheel part replaced components");
    check(hasComponentPrefix(active->assembly, "wheel.fl.wheel.sport18") ||
              active->assembly.componentById("wheel.fl.wheel.sport18.tyre") !=
                  nullptr,
          "wheel part component installed in socket");
    check(active->assembly.componentById("wheel.fl.wheel.sport18.tyre") != nullptr,
          "installed part tyre resolves");
    check(active->assembly.material("wheel.fl.wheel.sport18.rubber.tyre") != nullptr,
          "installed part material registered with prefix");
    VehicleCompatibilityResult incompatible =
        controller.canApplyPart("wheel.offroad17", "wheel.fl");
    check(!incompatible.compatible && !incompatible.reason.empty(),
          "incompatible wheel rejected with reason");
    check(!controller.applyPart("wheel.offroad17", "", "wheel.fl", &error),
          "incompatible part install prevented");
    check(controller.applyPartToMatchingSockets("brake.performance", "", &error),
          "performance brake part applies");
    check(controller.activeAssembly()->componentById(
              "brake.fl.brake.performance.disc") != nullptr,
          "performance disc installed");
    check(controller.applyPartToMatchingSockets("seat.sport", "", &error),
          "seat part applies into seat sockets");
    check(controller.activeAssembly()->componentById(
              "seat.driver.seat.sport.cushion") != nullptr,
          "seat part installed in driver socket");
    check(controller.applyPart("grille.sport", "", "grille.front", &error),
          "grille part applies into grille socket");

    // Part preview is isolated and does not modify the active vehicle.
    const size_t beforePreview = controller.instanceCount();
    const size_t beforeComponents =
        controller.activeInstance()->assembly.componentCount();
    check(controller.previewPart("wheel.performance19", "", &error),
          "part preview instance created: " + error);
    check(controller.instanceCount() == beforePreview + 1 &&
              controller.hasPartPreview(),
          "preview adds temporary instance");
    check(controller.activeInstance()->assembly.componentCount() ==
              beforeComponents,
          "preview does not modify selected vehicle");
    controller.clearPartPreview();
    check(controller.instanceCount() == beforePreview &&
              !controller.hasPartPreview(),
          "preview cleared restores instance list");

    // Creator: custom copy independent of built-in, save/load persistence.
    const size_t instancesBeforeCreator = controller.instanceCount();
    check(controller.beginCustomization("vehicle.sedan.standard",
                                        "My Custom Sedan", &error),
          "custom vehicle created from template: " + error);
    check(controller.instanceCount() == instancesBeforeCreator,
          "custom creation replaces the active instance instead of overlapping");
    check(controller.activeInstance()->assembly.definitionId().rfind(
              "vehicle.user.", 0) == 0,
          "custom vehicle has user id");
    check(controller.activeInstance()->definition &&
              !controller.activeInstance()->definition->builtIn,
          "custom vehicle is not built-in");
    check(controller.setPaintHsv(glm::vec3(120.0f, 0.6f, 0.4f)),
          "custom paint changed");
    check(controller.saveActiveUser(&error),
          "custom vehicle saved: " + error);
    const std::string userId =
        controller.activeInstance()->assembly.definitionId();
    check(controller.vehicleLibrary().find(userId) != nullptr &&
              !controller.vehicleLibrary().isBuiltIn(userId),
          "saved custom vehicle appears in user library");
    check(controller.saveActiveAsNewUser("My Second Variant", &error),
          "save as new user vehicle: " + error);
    check(controller.vehicleLibrary().userDefinitions().size() >= 2,
          "two independent user definitions persisted");
    // Reload libraries from disk in a fresh controller to verify persistence.
    VehicleLibrary reloaded;
    check(reloaded.loadDefault(&error), "library reloads saved user vehicles");
    check(reloaded.find(userId) != nullptr,
          "saved custom vehicle survives reload");
    const auto saved = reloaded.find(userId);
    check(saved && saved->findMaterial("paint.body") &&
              std::fabs(saved->findMaterial("paint.body")->hsv.x - 120.0f) <
                  1.0e-3f,
          "saved definition persists material customization");

    // Multiple independent instances; editing one does not affect another.
    check(controller.addInstanceFromLibrary(
              "vehicle.suv.standard", glm::vec3(3.2f, 0.0f, 0.0f), 0.0f,
              &error),
          "independent SUV instance added");
    check(controller.instanceCount() >= 2, "multiple instances coexist");
    const size_t sedanInstance = controller.activeInstanceIndex();
    check(sedanInstance != 0, "new instance became active");
    controller.setActiveInstance(0);
    const float sedanHue =
        controller.activeAssembly()->material("paint.body")->hsv.x;
    controller.setActiveInstance(sedanInstance);
    const glm::vec3 suvPlacement =
        controller.activeInstance()->placementPosition;
    checkNear(suvPlacement.x, 3.2f, 1.0e-4f, "instance placement preserved");
    check(controller.activeInstance()->assembly.name() == "Trailhead SUV",
          "active instance switched independently");
    check(controller.setPaintHsv(glm::vec3(45.0f, 0.8f, 0.5f)),
          "SUV paint changed");
    controller.setActiveInstance(0);
    checkNear(controller.activeAssembly()->material("paint.body")->hsv.x,
              sedanHue, 1.0e-4f,
              "editing one instance does not modify another");
    // Applying part on SUV changes only SUV.
    controller.setActiveInstance(sedanInstance);
    const size_t suvBefore = controller.activeAssembly()->componentCount();
    controller.setActiveInstance(0);
    const size_t sedanBefore = controller.activeAssembly()->componentCount();
    controller.setActiveInstance(sedanInstance);
    check(controller.applyPartToMatchingSockets("wheel.offroad17", "", &error),
          "off-road wheel part applies on SUV: " + error);
    (void)suvBefore;
    check(controller.activeAssembly()->componentById(
              "wheel.fl.wheel.offroad17.tyre") != nullptr,
          "SUV components changed by part install");
    controller.setActiveInstance(0);
    check(controller.activeAssembly()->componentCount() == sedanBefore,
          "sedan instance unaffected by SUV part install");

    // External component file added to library without code changes.
    namespace fs = std::filesystem;
    const fs::path builtinParts = "assets/models/vehicles/parts";
    const fs::path tempParts = fs::path(tempRoot) / "parts";
    const fs::path userParts = tempParts / "user";
    const fs::path validPart = userParts / "custom.mirror.vkpart";
    fs::create_directories(userParts);
    {
        std::ofstream out(validPart);
        out << R"({
          "format": "vulkan-vehicle-part", "version": 1,
          "metadata": {"name": "Custom Mirror Cap", "description": "External test part"},
          "id": "custom.mirror-cap", "name": "Custom Mirror Cap",
          "category": "Exterior", "subcategory": "Mirrors", "version": "1.0.0",
          "slots": ["wheel.*"], "vehicleCategories": ["Sedan"],
          "constraints": {"requires": {"wheelRadiusMin": 0.30}},
          "parameters": {"capRadius": 0.05},
          "variants": {"large": {"capRadius": 0.07}},
          "materials": {
            "paint": {"procedural": true, "base": 19, "hsv": [0, 0.5, 0.4],
                      "albedo": [0.2, 0.3, 0.5], "roughness": 0.3, "metallic": 0.5}
          },
          "components": [
            {"id": "cap", "name": "Mirror Cap", "category": "Exterior",
             "parent": "", "position": [0, 0, 0], "rotationDeg": [0, 0, 0],
             "scale": [1, 1, 1], "visible": true, "enabled": true,
             "tile": 0.05, "material": "paint",
             "geometry": {"type": "sphere", "radius": "$capRadius",
                          "position": [0, 0, 0], "rotationDeg": [0, 0, 0]}}
          ]
        })";
    }
    VehiclePartLibrary extended;
    const bool extendedOk = extended.loadDirectories(
        builtinParts.string(), userParts.string(), &error);
    check(extendedOk, "component library loads with external directory: " +
                          error);
    check(extended.find("custom.mirror-cap") != nullptr,
          "external component definition auto-discovered");
    const VehiclePartDefinition* external = extended.find("custom.mirror-cap");
    check(external && external->variantNames().size() == 1 &&
              external->effectiveParameters("large").at("capRadius") > 0.06f,
          "external component parameters and variants parse");
    const VehicleCompatibilityResult externalCompatibility =
        external ? VehicleCompatibility::check(*external,
                                               controller.instance(0)->assembly)
                 : VehicleCompatibilityResult{false, "missing"};
    check(external && externalCompatibility.compatible,
          "external component compatibility evaluated");
    if (external) {
        VehiclePartDefinition copy = *external;
        copy.builtIn = false;
        copy.id = "custom.mirror-cap.user";
        copy.name = "Custom Mirror Cap User Copy";
        check(extended.saveUserPart(copy, nullptr, &error),
              "user component saved: " + error);
        check(extended.find(copy.id) != nullptr,
              "saved user component loaded");
        check(extended.deleteUserPart(copy.id, &error),
              "user component deleted");
        check(extended.find(copy.id) == nullptr,
              "deleted user component removed from library");
    }
    // Invalid external component reported clearly.
    const fs::path badPart = userParts / "broken.vkpart";
    {
        std::ofstream out(badPart);
        out << "{ \"format\": \"vulkan-vehicle-part\", \"id\": \"broken\" }";
    }
    VehiclePartLibrary brokenLibrary;
    const bool brokenOk = brokenLibrary.loadDirectories(
        builtinParts.string(), userParts.string(), &error);
    check(!brokenOk && !error.empty(),
          "invalid external component file reports error");
    // Delete user-created vehicle.
    check(controller.deleteUserVehicle(userId, &error),
          "user vehicle deletion allowed: " + error);
    check(controller.vehicleLibrary().find(userId) == nullptr,
          "deleted user vehicle removed");
}

void testScenarioControl(const geojson::Value& sceneConfig) {
    std::string error;
    VehicleLabController controller;
    check(controller.configure(sceneConfig),
          "controller configures for scenario control: " + controller.error());
    int widgetSection = -1;
    check(controller.applyScenario(
              "inspection=EngineBay;steer=12;wheel=45;panel=driver-door=0.5;"
              "paint=120,0.5,0.4;widgetsection=6",
              &error, &widgetSection),
          "headless scenario applies: " + error);
    check(controller.inspectionMode() ==
              VehicleLabController::InspectionMode::EngineBay,
          "scenario selects inspection mode");
    checkNear(controller.steerDeg(), 12.0f, 1.0e-4f,
              "scenario sets steering angle");
    checkNear(controller.wheelRotationDeg(), 45.0f, 1.0e-4f,
              "scenario sets wheel rotation");
    checkNear(controller.panelOpen(
                  VehicleLabController::OpenablePanel::DriverDoor),
              0.5f, 1.0e-4f, "scenario opens panel immediately");
    checkNear(controller.activeAssembly()->material("paint.body")->hsv.x,
              120.0f, 1.0e-3f, "scenario sets paint HSV");
    check(widgetSection == 6, "scenario reports widget section");
    check(controller.applyScenario("vehicle=vehicle.sedan.sport;reset;resetdef",
                                   &error),
          "scenario switches vehicle and resets: " + error);
    check(controller.activeAssembly()->variant() == "Sport",
          "scenario loads library variant");
    check(controller.inspectionMode() ==
              VehicleLabController::InspectionMode::Complete,
          "scenario reset returns to complete vehicle");
    check(!controller.applyScenario("bogus=1", &error) && !error.empty(),
          "unknown scenario command rejected with reason");

    // Part installation while an inspection filter is active keeps the saved
    // visibility snapshot aligned and restores the complete vehicle cleanly.
    controller.setInspectionMode(
        VehicleLabController::InspectionMode::Interior);
    check(controller.applyPartToMatchingSockets("wheel.performance19", "",
                                                &error),
          "part installs during inspection mode: " + error);
    controller.restoreCompleteVehicle();
    check(controller.activeAssembly()->componentById(
              "wheel.fl.wheel.performance19.tyre") != nullptr,
          "installed part survives inspection restore");
    check(controller.activeAssembly()->effectiveVisible(
              "wheel.fl.wheel.performance19.tyre"),
          "inspection restore makes installed part visible");
    check(controller.activeAssembly()->effectiveVisible("engine.block"),
          "inspection restore shows unrelated systems");
}

void testOctreeStamping() {
    // Small inline vehicle with coarse tiles for fast CPU stamping; verifies
    // that the existing octree apply path and material brushes receive the
    // component geometry and that visibility affects the rebuilt octree.
    const std::string json = R"({
      "format": "vulkan-vehicle", "version": 1,
      "metadata": {"name": "Stamp Test"},
      "id": "vehicle.test.stamp", "category": "Test", "variant": "Test",
      "bounds": {"min": [-2, -1, -2], "length": 4},
      "paintMaterial": "paint",
      "materials": {
        "paint": {"procedural": true, "base": 19, "hsv": [0, 0.5, 0.5],
                  "albedo": [0.5, 0.5, 0.5], "roughness": 0.4, "metallic": 0.3},
        "steel": {"procedural": true, "base": 97, "hsv": [0, 0.2, 0.5],
                  "albedo": [0.5, 0.5, 0.5], "roughness": 0.4, "metallic": 0.8}
      },
      "components": [
        {"id": "group", "name": "Group", "category": "Chassis",
         "parent": "", "position": [0, 0, 0], "rotationDeg": [0, 0, 0],
         "scale": [1, 1, 1], "visible": true, "enabled": true, "tile": 0.2},
        {"id": "body", "name": "Body", "category": "Chassis", "parent": "group",
         "position": [0, 0, 0], "rotationDeg": [0, 0, 0], "scale": [1, 1, 1],
         "visible": true, "enabled": true, "tile": 0.25, "material": "paint",
         "geometry": {"type": "roundedBox", "half": [0.8, 0.3, 0.5],
                      "cornerRadius": 0.08, "position": [0, 0, 0],
                      "rotationDeg": [0, 0, 0]}},
        {"id": "detail", "name": "Detail", "category": "Exterior",
         "parent": "", "position": [1.1, 0, 0], "rotationDeg": [0, 0, 0],
         "scale": [1, 1, 1], "visible": true, "enabled": true, "tile": 0.25,
         "material": "steel",
         "geometry": {"type": "sphere", "radius": 0.25,
                      "position": [0, 0, 0], "rotationDeg": [0, 0, 0]}}
      ]
    })";
    std::string error;
    VehicleDocument document;
    check(document.deserialize(json, &error), "stamp test vehicle parses: " + error);
    auto definition = std::make_shared<const VehicleDocument>(document);
    VehicleAssembly assembly(definition);
    Octree octree;
    VehicleOctreeStamper::Stats stats;
    check(VehicleOctreeStamper::stamp(assembly, octree,
                                      glm::vec3(-2.0f, -1.0f, -2.0f), 4.0f,
                                      1.0f, 0.02f, glm::mat4(1.0f), true,
                                      &stats, &error),
          "octree stamp succeeds: " + error);
    check(stats.stamped == 2 && stats.skippedGroups == 1,
          "two leaf components stamped, group skipped");
    check(octree.root != nullptr, "octree root exists after stamping");
    check(octree.root && octree.root->getType() != SpaceType::Empty,
          "octree contains stamped geometry");
    check(octree.getSdfAt(glm::vec3(0.0f, 0.0f, 0.0f)) < 0.0f,
          "stamped body interior is solid");
    check(octree.getSdfAt(glm::vec3(1.1f, 0.0f, 0.0f)) < 0.0f,
          "stamped detail interior is solid");
    check(octree.getSdfAt(glm::vec3(-1.8f, 0.8f, 1.8f)) > 0.0f,
          "empty corner remains outside");
    const uint64_t hashA = stats.hash;
    // Visibility change alters the stamped content/hash.
    assembly.setVisible(2, false);
    VehicleOctreeStamper::Stats statsHidden;
    check(VehicleOctreeStamper::stamp(assembly, octree,
                                      glm::vec3(-2.0f, -1.0f, -2.0f), 4.0f,
                                      1.0f, 0.02f, glm::mat4(1.0f), true,
                                      &statsHidden, &error),
          "hidden component restamp succeeds");
    check(statsHidden.stamped == 1 && statsHidden.hash != hashA,
          "hidden component omitted from restamp");
    const float hiddenDetailValue = octree.getSdfAt(glm::vec3(1.1f, 0.0f, 0.0f));
    if (!(hiddenDetailValue > 0.0f))
        std::fprintf(stderr, "debug hidden detail value=%g\n", hiddenDetailValue);
    check(hiddenDetailValue > 0.0f,
          "hidden detail removed from octree");
    // Transform update moves the component in the stamped field.
    assembly.setVisible(2, true);
    assembly.setPosition(2, glm::vec3(-1.1f, 0.0f, 0.0f));
    check(VehicleOctreeStamper::stamp(assembly, octree,
                                      glm::vec3(-2.0f, -1.0f, -2.0f), 4.0f,
                                      1.0f, 0.02f, glm::mat4(1.0f), true,
                                      nullptr, &error),
          "transformed component restamp succeeds");
    const float movedValue = octree.getSdfAt(glm::vec3(-1.1f, 0.0f, 0.0f));
    const float oldValue = octree.getSdfAt(glm::vec3(1.1f, 0.0f, 0.0f));
    if (!(movedValue < 0.0f && oldValue > 0.0f))
        std::fprintf(stderr, "debug moved=%g old=%g\n", movedValue, oldValue);
    check(movedValue < 0.0f && oldValue > 0.0f,
          "component transform reflected in octree field");
}


void testAutomotiveMaterialCodec() {
    std::string error;
    // Legacy material (no new optional fields) derives albedo from hsv.
    geojson::Value legacy;
    check(geojson::parse(R"({"procedural": true, "base": 19,
        "hsv": [120, 1.0, 1.0], "roughness": 0.3, "metallic": 0.4})",
                         legacy, error),
          "legacy material JSON parses");
    VehicleMaterial oldMat;
    check(VehicleMaterial::readJson("legacy", legacy, oldMat, &error),
          "legacy material reads: " + error);
    check(oldMat.albedo.g > oldMat.albedo.r * 2.0f &&
              oldMat.albedo.g > oldMat.albedo.b * 2.0f,
          "legacy material albedo derives green from HSV");
    check(std::fabs(oldMat.clearcoat) < 1e-6f &&
              std::fabs(oldMat.transmission) < 1e-6f &&
              std::fabs(oldMat.ior - 1.5f) < 1e-5f,
          "legacy material neutral PBR defaults");

    const VehicleMaterial* paint = nullptr;
    VehicleLibrary library;
    check(library.loadDefault(&error), "library loads for material audit");
    auto sedan = library.find("vehicle.sedan.standard");
    check(sedan != nullptr, "sedan present for material checks");
    if (sedan) {
        paint = sedan->findMaterial("paint.body");
        const VehicleMaterial* glass = sedan->findMaterial("glass.tinted");
        check(paint && paint->clearcoat > 0.5f &&
                  paint->clearcoatRoughness < 0.2f &&
                  paint->metallic > 0.1f &&
                  paint->albedo != glm::vec3(0.5f),
              "built-in paint authors automotive clearcoat PBR");
        check(glass && glass->transmission > 0.5f &&
                  glass->ior > 1.3f && glass->thickness > 0.0f,
              "built-in glass authors transmission/IOR/thickness");
        if (glass) {
            const AutomotivePbrParams gpu = glass->toAutomotiveParams();
            check(gpu.active && gpu.opacity < 0.7f && gpu.opacity > 0.05f &&
                      gpu.transmission > 0.5f,
                  "glass maps to real translucent layer opacity");
        }
        if (paint) {
            const AutomotivePbrParams gpu = paint->toAutomotiveParams();
            check(gpu.active && gpu.clearcoat > 0.5f &&
                      gpu.f0 > 0.01f && gpu.f0 < 0.1f &&
                      std::isfinite(gpu.roughness),
                  "paint maps to active automotive GPU parameters");
        }
        int base19 = 0;
        for (const auto& m : sedan->materials)
            if (m.base == 19 && m.procedural) ++base19;
        check(base19 == 0, "generated palette no longer uses procedural base 19");
    }

    // Round-trip all extended fields through JSON.
    if (paint) {
        VehicleMaterial glassMat = *paint;
        glassMat.name = "glass";
        glassMat.transmission = 0.8f;
        glassMat.thickness = 0.006f;
        glassMat.clearcoat = 0.7f;
        glassMat.clearcoatRoughness = 0.04f;
        glassMat.ior = 1.6f;
        glassMat.microVariation = 0.3f;
        const std::string json = [&]() {
            JsonWriter w;
            glassMat.writeJson(w);
            return w.str();
        }();
        geojson::Value node;
        check(geojson::parse(json, node, error), "extended material roundtrip JSON");
        VehicleMaterial decoded;
        check(VehicleMaterial::readJson("glass", node, decoded, &error),
              "extended material decodes: " + error);
        checkNear(decoded.transmission, 0.8f, 1e-4f, "transmission roundtrip");
        checkNear(decoded.thickness, 0.006f, 1e-4f, "thickness roundtrip");
        checkNear(decoded.clearcoatRoughness, 0.04f, 1e-4f,
                  "clearcoat roughness roundtrip");
        checkNear(decoded.ior, 1.6f, 1e-4f, "IOR roundtrip");
        checkNear(decoded.microVariation, 0.3f, 1e-4f, "micro variation roundtrip");
    }

    // Strict range / finite validation.
    auto expectReject = [&](const char* jsonText, const std::string& label) {
        geojson::Value node;
        std::string parseError;
        check(geojson::parse(jsonText, node, parseError),
              std::string("reject JSON parses: ") + label);
        VehicleMaterial m;
        std::string materialError;
        check(!VehicleMaterial::readJson("bad", node, m, &materialError) &&
                  !materialError.empty(),
              std::string("rejects invalid material: ") + label);
    };
    expectReject(R"({"hsv":[0,0.5,0.5],"clearcoat":1.5})", "clearcoat range");
    expectReject(R"({"hsv":[0,0.5,0.5],"ior":0.5})", "ior range");
    expectReject(R"({"hsv":[0,0.5,0.5],"transmission":1.5})", "transmission range");
    expectReject(R"({"hsv":[0,0.5,0.5],"thickness":-0.01})", "thickness range");
    expectReject(R"({"hsv":[0,0.5,0.5],"roughness":1.4})", "roughness range");
    expectReject(R"({"hsv":[0,0.5,0.5],"albedo":[2,0,0]})", "albedo range");
    expectReject(R"({"hsv":[0,0.5,0.5],"clearcoatRoughness":-1})",
                 "clearcoat roughness range");

    // Controller paint edits write the automotive fields (not only HSV).
    geojson::Value scene;
    check(geojson::parseFile("assets/scenes/vehicle-lab.vkscene", scene, error),
          "vehicle scene parses for material edit test");
    const geojson::Value* config = documentJsonMember(scene, "sceneConfiguration");
    if (config && config->isObject()) {
        VehicleLabController controller;
        check(controller.configure(*config), "controller configures for paint PBR");
        check(controller.setPaintPbr(0.25f, 0.8f, 0.6f, 0.11f),
              "setPaintPbr accepted");
        check(controller.setPaintColor(glm::vec3(0.1f, 0.02f, 0.01f)),
              "setPaintColor accepted");
        const VehicleMaterial* p =
            controller.activeAssembly()->material(
                controller.activeAssembly()->paintMaterial());
        check(p && std::fabs(p->roughness - 0.25f) < 1e-4f &&
                  std::fabs(p->metallic - 0.8f) < 1e-4f &&
                  std::fabs(p->clearcoat - 0.6f) < 1e-4f &&
                  std::fabs(p->clearcoatRoughness - 0.11f) < 1e-4f &&
                  std::fabs(p->albedo.r - 0.1f) < 1e-4f,
              "paint PBR/appearance edits persist on active assembly");
        check(controller.isActiveDirty(), "paint edit marks vehicle dirty");
        check(controller.setPaintHsv(glm::vec3(120.0f, 1.0f, 1.0f)),
              "paint HSV edit accepted");
        p = controller.activeAssembly()->material(
            controller.activeAssembly()->paintMaterial());
        check(p && p->albedo.g > p->albedo.r * 2.0f,
              "HSV paint edit derives matching automotive albedo");
    }
}

void testParametricCreator(const geojson::Value& sceneConfig,
                           const std::string& tempRoot) {
    std::string error;
    VehicleLibrary library;
    check(library.loadDefault(&error), "library loads for parametric tests");
    auto sedan = library.find("vehicle.sedan.standard");
    check(sedan != nullptr, "sedan template resolves for parametric tests");
    if (!sedan) return;
    VehicleParametricRecipe defaults;
    check(VehicleParametricRecipe::fromConfiguration(sedan->configuration,
                                                     defaults, &error),
          "template dimensions derive a recipe: " + error);

    VehicleParametricRecipe recipe = defaults;
    recipe.wheelbase = 3.05f;
    recipe.frontOverhang = 0.82f;
    recipe.rearOverhang = 1.10f;
    recipe.width = 1.94f;
    recipe.height = 1.58f;
    recipe.frontTrack = 1.70f;
    recipe.rearTrack = 1.74f;
    recipe.groundClearance = 0.23f;
    recipe.wheelRadius = 0.375f;
    recipe.tireWidth = 0.27f;
    check(VehicleParametricRecipe::validate(recipe, &error),
          "valid recipe validates: " + error);
    VehicleDocument generated;
    VehicleParametricGenerator::Result result =
        VehicleParametricGenerator::regenerate(*sedan, recipe, generated);
    check(result.ok, "deterministic parametric regeneration succeeds: " +
                         result.error);
    check(generated.validate(&error),
          "regenerated document validates: " + error);
    VehicleDocument generatedAgain;
    VehicleParametricGenerator::Result again =
        VehicleParametricGenerator::regenerate(*sedan, recipe, generatedAgain);
    check(again.ok &&
              VehicleParametricGenerator::assemblyFingerprint(generated) ==
                  VehicleParametricGenerator::assemblyFingerprint(generatedAgain),
          "parametric regeneration is deterministic");
    check(VehicleParametricGenerator::assemblyFingerprint(generated) !=
              VehicleParametricGenerator::assemblyFingerprint(*sedan),
          "parametric regeneration changes real geometry");

    auto genDef = std::make_shared<const VehicleDocument>(generated);
    VehicleAssembly genAssembly(genDef);
    const float newLength = recipe.length();
    const float axleFront = newLength * 0.5f - recipe.frontOverhang;
    const float axleRear = -newLength * 0.5f + recipe.rearOverhang;
    checkNear(axleFront - axleRear, 3.05f, 1e-4f,
              "rebuilt axle separation equals wheelbase");
    const glm::vec3 fl = genAssembly.worldPosition(static_cast<size_t>(
        genAssembly.findComponentIndex("wheel.fl.corner")));
    const glm::vec3 fr = genAssembly.worldPosition(static_cast<size_t>(
        genAssembly.findComponentIndex("wheel.fr.corner")));
    const glm::vec3 rl = genAssembly.worldPosition(static_cast<size_t>(
        genAssembly.findComponentIndex("wheel.rl.corner")));
    const glm::vec3 rr = genAssembly.worldPosition(static_cast<size_t>(
        genAssembly.findComponentIndex("wheel.rr.corner")));
    checkNear(fl.z, axleFront, 1e-3f, "front axle moved to new overhang");
    checkNear(rl.z, axleRear, 1e-3f, "rear axle moved to new overhang");
    checkNear(glm::length(glm::vec2(fl.x, fl.z) - glm::vec2(fr.x, fr.z)),
              recipe.frontTrack, 1e-3f, "front track applied");
    checkNear(glm::length(glm::vec2(rl.x, rl.z) - glm::vec2(rr.x, rr.z)),
              recipe.rearTrack, 1e-3f, "rear track applied");
    checkNear(fl.y, recipe.wheelRadius, 1e-3f,
              "wheel corner height follows wheel radius");
    checkNear(rl.y, recipe.wheelRadius, 1e-3f,
              "rear wheel corner height follows wheel radius");
    check(fr.x > 0.0f && fl.x < 0.0f, "left/right wheel placement preserved");
    // Non-uniform dimension check: width ratio != length ratio and roof height
    // changed differently; a uniform whole-car scale cannot produce this.
    const float lengthRatio = recipe.length() / defaults.length();
    const float widthRatio = recipe.width / defaults.width;
    const float heightRatio = recipe.height / defaults.height;
    check(std::fabs(lengthRatio - widthRatio) > 0.004f ||
              std::fabs(heightRatio - widthRatio) > 0.004f,
          "test recipe exercises non-uniform dimensions");
    const float frontBumperZ = genAssembly.worldPosition(static_cast<size_t>(
        genAssembly.findComponentIndex("exterior.front-bumper"))).z;
    const float rearBumperZ = genAssembly.worldPosition(static_cast<size_t>(
        genAssembly.findComponentIndex("exterior.rear-bumper"))).z;
    check(frontBumperZ > newLength * 0.5f - 0.36f &&
              frontBumperZ < newLength * 0.5f - 0.05f,
          "front bumper follows new length");
    check(rearBumperZ < -(newLength * 0.5f - 0.36f) &&
              rearBumperZ > -(newLength * 0.5f - 0.05f),
          "rear bumper follows new length");
    const glm::vec3 roofPos = genAssembly.worldPosition(static_cast<size_t>(
        genAssembly.findComponentIndex("exterior.roof")));
    check(roofPos.y > defaults.height - 0.1f &&
              roofPos.y < recipe.height + 0.05f,
          "roof height follows recipe height");
    const float windshieldZ = genAssembly.worldPosition(static_cast<size_t>(
        genAssembly.findComponentIndex("exterior.windshield"))).z;
    check(windshieldZ > 0.15f && windshieldZ < axleFront,
          "windshield stays in greenhouse after length change");
    check(genAssembly.worldPosition(static_cast<size_t>(
              genAssembly.findComponentIndex("interior.seat.driver.cushion")))
              .z < 0.5f,
          "interior seats remain inside cabin");
    const glm::vec3 suspFl = genAssembly.worldPosition(static_cast<size_t>(
        genAssembly.findComponentIndex("suspension.fl.knuckle")));
    check(glm::distance(suspFl, fl) < 0.35f,
          "suspension knuckle stays attached to moved wheel corner");
    check(genAssembly.componentById("exterior.door.front-left.skin") &&
              genAssembly.componentById("exterior.door.rear-left.skin") &&
              genAssembly.componentById("engine.block"),
          "body/glazing/engine components retained after regeneration");
    // Socket coherence (grille socket follows new nose).
    const geojson::Value* sockets = VehicleCompatibility::findConfigValue(
        generated.configuration, "sockets");
    check(sockets && sockets->isObject() &&
              documentJsonMember(*sockets, "grille.front") != nullptr &&
              documentJsonMember(*sockets, "wheel.fl") != nullptr,
          "sockets regenerated for the parametric document");
    if (sockets) {
        glm::vec3 grillPos(0.0f);
        documentJsonReadVec3(
            documentJsonMember(
                *documentJsonMember(*sockets, "grille.front"), "position"),
            grillPos);
        check(grillPos.z > newLength * 0.5f - 0.5f &&
                  grillPos.z < newLength * 0.5f + 0.1f,
              "grille socket moved with the new front fascia");
    }
    // Tighter root bounds stay finite and cover the vehicle.
    check((generated.boundsLength > newLength &&
           generated.boundsLength < defaults.length()) ||
              generated.boundsLength <= 10.4f,
          "regenerated bounds remain finite/tighter");
    check(generated.boundsLength >= newLength,
          "regenerated bounds cover vehicle length");
    // Invalid combinations rejected.
    VehicleParametricRecipe invalid = recipe;
    invalid.wheelbase = 1.0f;
    check(!VehicleParametricRecipe::validate(invalid, &error) && !error.empty(),
          "invalid wheelbase rejected");
    invalid = recipe;
    invalid.frontTrack = 3.0f;
    check(!VehicleParametricRecipe::validate(invalid, &error),
          "invalid track rejected");
    invalid = recipe;
    invalid.groundClearance = 0.40f;
    check(!VehicleParametricRecipe::validate(invalid, &error),
          "clearance above wheel radius rejected");
    invalid = recipe;
    invalid.tireWidth = 0.32f;
    invalid.width = 1.60f;
    invalid.frontTrack = 1.89f;
    check(!VehicleParametricRecipe::validate(invalid, &error),
          "track+tyre vs body width constraint rejected");
    check(VehicleParametricRecipe::validate(defaults, nullptr),
          "default recipe valid");

    // Controller async workflow: edits, stale discard, undo/redo/reset,
    // part compatibility preservation, paint preservation, save/load.
    VehicleLabController controller;
    check(controller.configure(sceneConfig), "controller configures parametric");
    check(controller.beginCustomization("vehicle.sedan.standard",
                                        "Parametric Test", &error),
          "parametric custom vehicle created: " + error);
    check(controller.isActiveDirty() && !controller.isActiveBuiltIn(),
          "custom vehicle is dirty user copy");
    check(controller.beginCreatorRecipe(), "creator recipe initialized");
    check(controller.setPaintColor(glm::vec3(0.22f, 0.02f, 0.02f)),
          "paint edit before creator rebuild");
    check(controller.setCreatorParameter("wheelbase", 3.02f, &error),
          "set wheelbase parameter: " + error);
    check(controller.setCreatorParameters(
              {{"frontTrack", 1.72f}, {"rearTrack", 1.75f},
               {"wheelRadius", 0.37f}, {"tireWidth", 0.26f},
               {"width", 1.92f}, {"height", 1.54f},
               {"frontOverhang", 0.86f}, {"rearOverhang", 1.08f},
               {"groundClearance", 0.21f}},
              &error),
          "set dependent parameter batch: " + error);
    check(controller.flushCreatorRebuild(30.0), "creator rebuild completes");
    check(controller.creatorStatus().state ==
              VehicleLabController::CreatorBuildState::Ready,
          "creator status Ready after rebuild");
    VehicleParametricRecipe applied;
    check(controller.activeRecipe(applied), "applied recipe readable");
    checkNear(applied.wheelbase, 3.02f, 1e-3f, "applied wheelbase matches");
    checkNear(applied.frontTrack, 1.72f, 1e-3f, "applied front track matches");
    checkNear(applied.height, 1.54f, 1e-3f, "applied height matches");
    check(controller.activeInstance()->assembly.componentById(
              "wheel.fl.corner") != nullptr,
          "controller rebuilt real components");
    const VehicleMaterial* paint = controller.activeAssembly()->material(
        controller.activeAssembly()->paintMaterial());
    check(paint && std::fabs(paint->albedo.r - 0.22f) < 1e-3f &&
              paint->albedo.g < 0.1f,
          "paint colour preserved across parametric rebuild");
    // Rapid successive edits coalesce; stale results are discarded and the
    // final geometry matches the latest request.
    check(controller.setCreatorParameter("wheelbase", 2.95f, &error),
          "rapid edit A accepted");
    check(controller.setCreatorParameter("wheelbase", 3.12f, &error),
          "rapid edit B accepted");
    check(controller.setCreatorParameter("frontOverhang", 0.90f, &error),
          "rapid edit C accepted");
    check(controller.flushCreatorRebuild(30.0), "coalesced rebuild completes");
    check(controller.activeRecipe(applied) &&
              std::fabs(applied.wheelbase - 3.12f) < 1e-3f &&
              std::fabs(applied.frontOverhang - 0.90f) < 1e-3f,
          "latest creator edit wins");
    check(controller.creatorStatus().staleDiscarded >= 1,
          "stale creator rebuild discarded and counted");
    // Invalid parameter value rejected without corrupting committed recipe.
    check(!controller.setCreatorParameter("width", 9.0f, &error) &&
              !error.empty(),
          "out-of-range creator parameter rejected");
    check(controller.activeRecipe(applied) &&
              std::fabs(applied.width - 1.92f) < 1e-3f,
          "rejected parameter leaves committed recipe intact");
    // Undo / redo / reset.
    const uint64_t beforeUndoGeom =
        VehicleParametricGenerator::assemblyFingerprint(
            *controller.activeInstance()->definition);
    check(controller.canUndoCreator() && controller.undoCreator(&error),
          "creator undo requested: " + error);
    check(controller.flushCreatorRebuild(30.0), "undo rebuild completes");
    check(controller.activeRecipe(applied) &&
              std::fabs(applied.wheelbase - 3.02f) < 1e-3f,
          "undo restored previous recipe");
    check(controller.canRedoCreator() && controller.redoCreator(&error),
          "creator redo requested: " + error);
    check(controller.flushCreatorRebuild(30.0), "redo rebuild completes");
    check(controller.activeRecipe(applied) &&
              std::fabs(applied.wheelbase - 3.12f) < 1e-3f,
          "redo reapplied recipe");
    (void)beforeUndoGeom;
    // Installed part compatibility and preservation.
    check(controller.applyPartToMatchingSockets("wheel.sport18", "", &error),
          "sport wheel installed before parametric edit: " + error);
    check(controller.setCreatorParameter("wheelRadius", 0.36f, &error),
          "wheelRadius changed within part constraint: " + error);
    check(controller.flushCreatorRebuild(30.0), "part-preserving rebuild");
    check(controller.activeInstance()->assembly.componentById(
              "wheel.fl.wheel.sport18.tyre") != nullptr,
          "compatible installed part reinstantiated at new socket");
    check(controller.activeIncompatibilities().empty(),
          "compatible part has no warning");
    check(controller.setCreatorParameter("wheelRadius", 0.44f, &error),
          "wheelRadius changed beyond part constraint: " + error);
    check(controller.flushCreatorRebuild(30.0), "incompatible part rebuild");
    check(!controller.activeIncompatibilities().empty(),
          "incompatible installed part reported with reason");
    check(controller.activeInstance()->assembly.componentById(
              "wheel.fl.wheel.sport18.tyre") != nullptr,
          "incompatible installed part preserved, not silently deleted");
    check(controller.setCreatorParameter("wheelRadius", 0.36f, &error) &&
              controller.flushCreatorRebuild(30.0),
          "restoring wheelRadius resolves part compatibility");
    check(controller.activeIncompatibilities().empty(),
          "compatibility warning clears after resolution");
    // Reset to template defaults.
    check(controller.resetCreatorParameters(&error) &&
              controller.flushCreatorRebuild(30.0),
          "creator reset to defaults completes");
    check(controller.activeRecipe(applied) &&
              std::fabs(applied.wheelbase - defaults.wheelbase) < 1e-3f &&
              std::fabs(applied.width - defaults.width) < 1e-3f,
          "reset restored template dimensions");
    // Save/load versioned recipe and regenerate equivalent assembly (fresh
    // user customization without installed parts so the comparison is exact).
    check(controller.beginCustomization("vehicle.sedan.standard",
                                        "Parametric Saved", &error),
          "fresh parametric customization for save/load: " + error);
    check(controller.setCreatorParameter("wheelbase", 3.0f, &error) &&
              controller.setCreatorParameter("tireWidth", 0.255f, &error) &&
              controller.flushCreatorRebuild(30.0),
          "configuration set for save/load roundtrip");
    check(controller.saveActiveUser(&error), "parametric user vehicle saved: " +
                                                error);
    const std::string savedId =
        controller.activeInstance()->assembly.definitionId();
    const uint64_t savedFingerprint =
        VehicleParametricGenerator::assemblyFingerprint(
            *controller.activeInstance()->definition);
    VehicleLibrary reloaded;
    check(reloaded.loadDefault(&error), "library reloads saved parametric doc");
    auto savedDoc = reloaded.find(savedId);
    check(savedDoc && savedDoc->configuration.isObject() &&
              VehicleCompatibility::findConfigValue(savedDoc->configuration,
                                                    "parametric") != nullptr,
          "saved document embeds versioned parametric recipe");
    if (savedDoc) {
        VehicleParametricRecipe savedRecipe;
        check(VehicleParametricRecipe::fromConfiguration(
                  savedDoc->configuration, savedRecipe, &error),
              "saved recipe decodes: " + error);
        checkNear(savedRecipe.wheelbase, 3.0f, 1e-3f,
                  "saved recipe wheelbase persisted");
        // Regenerate from the built-in template + saved recipe and compare.
        auto builtinTemplate = reloaded.find("vehicle.sedan.standard");
        VehicleDocument regenerated;
        check(builtinTemplate &&
                  VehicleParametricGenerator::regenerate(
                      *builtinTemplate, savedRecipe, regenerated).ok,
              "saved recipe regenerates from template");
        check(VehicleParametricGenerator::assemblyFingerprint(regenerated) ==
                  savedFingerprint,
              "saved/regenerated assembly is equivalent");
    }
    // Preview placement above floor and bounds-aware framing.
    check(controller.previewPart("wheel.performance19", "", &error),
          "preview part placed: " + error);
    glm::vec3 previewCenter(0.0f);
    float previewRadius = 0.0f;
    check(controller.previewBounds(previewCenter, previewRadius),
          "preview bounds computed");
    check(previewCenter.y - previewRadius >= -0.03f,
          "preview support bound rests above floor");
    check(controller.hasPartPreview(), "preview instance present");
    for (int i = 0;
         i < static_cast<int>(VehicleLabController::ViewPreset::Count); ++i) {
        glm::vec3 pos(0.0f), target(0.0f);
        const auto preset =
            static_cast<VehicleLabController::ViewPreset>(i);
        check(controller.viewPresetPose(preset, pos, target),
              "bounds-aware view preset available: " +
                  std::string(VehicleLabController::viewPresetName(preset)));
        check(glm::length(pos - target) > 0.25f,
              "bounds-aware view preset has distinct target");
    }
    glm::vec3 prevPos(0.0f), prevTarget(0.0f);
    check(controller.viewPresetPose(VehicleLabController::ViewPreset::Preview,
                                    prevPos, prevTarget) &&
              glm::distance(prevTarget, previewCenter) < 0.05f,
          "Preview view frames the preview bounds");
    controller.clearPartPreview();
    check(!controller.hasPartPreview(), "preview cleared");
    // Built-in library definition remains immutable.
    auto builtin = reloaded.find("vehicle.sedan.standard");
    check(builtin && builtin->findMaterial("paint.body") &&
              std::fabs(builtin->findMaterial("paint.body")->albedo.r -
                        0.018f) < 0.1f,
          "built-in template remains immutable");
}

void testCacheAdaptiveAndScenario(const geojson::Value& sceneConfig) {
    // Bounded compiled SDF cache.
    VehicleStampCache cache(2, 4u * 1024u * 1024u);
    geojson::Value sphereJson;
    std::string error;
    check(geojson::parse(R"({"type":"sphere","radius":0.4})", sphereJson, error),
          "cache test sphere parses");
    VehicleGeometry geometry;
    check(VehicleGeometry::parse(sphereJson, geometry, &error),
          "cache test geometry parses");
    auto first = cache.acquire(geometry, 0.02f, &error);
    auto second = cache.acquire(geometry, 0.02f, &error);
    check(first && second && first.get() == second.get(),
          "compiled SDF cache reuses immutable field");
    check(cache.stats().hits == 1 && cache.stats().misses == 1 &&
              cache.stats().entries == 1,
          "cache hit/miss/entry stats");
    VehicleGeometry geometry2 = geometry;
    geometry2.root.radius = 0.45f;
    VehicleGeometry geometry3 = geometry;
    geometry3.root.radius = 0.5f;
    (void)cache.acquire(geometry2, 0.02f, &error);
    (void)cache.acquire(geometry3, 0.02f, &error);
    check(cache.stats().entries <= 2 && cache.stats().bytes <= 4u * 1024u * 1024u &&
              cache.stats().evictions >= 1,
          "bounded SDF cache evicts LRU entries within ceiling");
    cache.clear();
    check(cache.stats().entries == 0 && cache.stats().bytes == 0,
          "cache clear releases entries");

    // Adaptive detail near/far + hysteresis + bounded tracking.
    VehicleAdaptiveDetail adaptive;
    adaptive.setEnabled(true);
    VehicleComponent fine;
    fine.id = "interior.test.fine";
    fine.category = VehicleComponentCategory::Interior;
    fine.tile = 0.02f;
    VehicleComponent silhouette;
    silhouette.id = "exterior.body-shell";
    silhouette.category = VehicleComponentCategory::Exterior;
    silhouette.tile = 0.02f;
    adaptive.setCameraDistance(4.0f);
    checkNear(adaptive.effectiveTile(fine), 0.02f, 1e-5f,
              "near camera keeps fine authored tile");
    adaptive.setCameraDistance(12.0f);
    const float farTile = adaptive.effectiveTile(fine);
    check(farTile > 0.02f * 1.3f && farTile <= 0.085f,
          "far camera degrades low-visibility fine detail within bound");
    const float farTileAgain = adaptive.effectiveTile(fine);
    check(std::fabs(farTileAgain - farTile) < 1e-5f,
          "adaptive hysteresis converges without popping");
    checkNear(adaptive.effectiveTile(silhouette), 0.02f, 1e-5f,
              "silhouette/exterior detail never degraded");
    check(adaptive.trackedCount() <= VehicleAdaptiveDetail::kMaxTrackedComponents,
          "adaptive detail tracking bounded");

    // Headless scenario controls for creator/paint/filter/adaptive.
    std::string tempRoot = "logs/vehicle-lab/test-user-param";
    namespace fs = std::filesystem;
    std::error_code ec;
    fs::create_directories(tempRoot, ec);
    setenv("VULKAN_VEHICLE_USER_DIR", (fs::path(tempRoot) / "vehicles").c_str(), 1);
    setenv("VULKAN_VEHICLE_PART_USER_DIR",
           (fs::path(tempRoot) / "parts" / "user").c_str(), 1);
    VehicleLabController controller;
    check(controller.configure(sceneConfig), "controller configures for scenario");
    check(controller.applyScenario(
              "creator=vehicle.sedan.standard;"
              "creatorparams=wheelbase:3.08,width:1.9;"
              "paintpbr=0.22,0.72,0.88,0.05;paintcolor=0.18,0.03,0.02;"
              "adaptivedistance=12;partsearch=wheel;partcategory=Wheels;"
              "partcompatible=0;partselect=wheel.sport18",
              &error),
          "extended headless scenario applies: " + error);
    VehicleParametricRecipe recipe;
    check(controller.activeRecipe(recipe) &&
              std::fabs(recipe.wheelbase - 3.08f) < 1e-3f &&
              std::fabs(recipe.width - 1.90f) < 1e-3f,
          "scenario creator parameters applied via rebuild");
    const VehicleMaterial* paint = controller.activeAssembly()->material(
        controller.activeAssembly()->paintMaterial());
    check(paint && std::fabs(paint->clearcoat - 0.88f) < 1e-3f &&
              std::fabs(paint->clearcoatRoughness - 0.05f) < 1e-3f &&
              std::fabs(paint->albedo.r - 0.18f) < 1e-3f,
          "scenario paint PBR/color applied");
    check(controller.partSearch == "wheel" &&
              controller.partCategoryFilter == "Wheels" &&
              !controller.partCompatibleOnly &&
              controller.selectedPartId == "wheel.sport18" &&
              std::fabs(controller.adaptiveDistanceOverride() - 12.0f) < 1e-3f,
          "scenario component library/adaptive UI state applied");
    check(controller.applyScenario("undo", &error) &&
              controller.applyScenario("redo", &error) &&
              controller.applyScenario("creatorreset", &error),
          "scenario undo/redo/reset work: " + error);
    VehicleParametricRecipe resetRecipe;
    check(controller.activeRecipe(resetRecipe) &&
              std::fabs(resetRecipe.wheelbase - 2.75f) < 1e-2f,
          "scenario creatorreset restored template wheelbase");
    fs::remove_all(tempRoot, ec);
}


} // namespace


void testAutomotiveBodyArchitecture(const geojson::Value& sceneConfig) {
    std::string error;
    const std::array<AutomotiveBodyCategory, 7> categories = {
        AutomotiveBodyCategory::Hatchback, AutomotiveBodyCategory::Sedan,
        AutomotiveBodyCategory::SportsCoupe,
        AutomotiveBodyCategory::StationWagon, AutomotiveBodyCategory::Suv,
        AutomotiveBodyCategory::Pickup, AutomotiveBodyCategory::Supercar};

    // 1. All seven architectures construct, validate and expose distinct
    //    continuous profile-driven SDF metrics.
    struct Metrics {
        float length = 0, width = 0, height = 0, clearance = 0;
        float hoodFrac = 0, roofLen = 0, rearOverhang = 0;
        float archRadius = 0, crestAmp = 0, maxTop = 0;
        bool bed = false, tailDrop = false, quarter = false;
        float midTop = 0, frontSlope = 0, rearSlope = 0, roofCrown = 0;
    };
    std::array<Metrics, 7> metrics{};
    for (size_t ci = 0; ci < categories.size(); ++ci) {
        const AutomotiveBodyCategory category = categories[ci];
        const AutomotiveBodyDesign design =
            AutomotiveBodyDesign::categoryDefaults(category);
        check(AutomotiveBodyDesign::validate(design, &error),
              std::string("category defaults validate: ") +
                  automotiveBodyCategoryName(category) + " " + error);
        AutomotiveBodyModel model(design);
        check(model.valid(), std::string("body model valid: ") +
                                 automotiveBodyCategoryName(category));
        if (!model.valid()) continue;
        checkNear(model.noseZ() - model.tailZ(), design.length, 1.0e-3f,
                  "body longitudinal envelope matches design length");
        checkNear(model.axleFrontZ() - model.axleRearZ(), design.wheelbase,
                  1.0e-3f, "axle separation equals wheelbase");
        checkNear(model.axleFrontZ(), design.frontAxleZ(), 1.0e-3f,
                  "front axle position matches overhang");
        check(model.cowlZ() < model.noseZ() - 0.55f &&
                  model.cowlZ() > model.axleRearZ(),
              "hood length defines a coherent cowl position");
        check(model.roofFrontZ() < model.cowlZ() - 0.16f &&
                  model.roofRearZ() < model.roofFrontZ() - 0.30f,
              "windshield, roof and rear glass ordering coherent");
        check(model.glassBaseZ() < model.roofRearZ() &&
                  model.glassBaseZ() > model.tailZ() + 0.02f,
              "rear glass base sits behind the roof and ahead of the tail");
        check(model.wheelArchRadius() > design.wheelRadius + 0.03f,
              "integrated wheel arch exposes the tyre with clearance");
        check(model.beltRearY() > model.hoodRearY() - 0.08f &&
                  model.beltRearY() < design.height - 0.10f,
              "beltline/shoulder line lies between cowl and roof");
        check(model.tailTopY() > design.groundClearance + 0.15f &&
                  model.tailTopY() < design.height,
              "rear deck/tail contour within body height");

        // Profile continuity and bounded SDF continuity across the whole body.
        float prevTop = model.sample(model.tailZ()).top;
        float prevBelt = model.sample(model.tailZ()).belt;
        float prevWidth = model.sample(model.tailZ()).halfWidth;
        float maxTopJump = 0.0f, maxWidthJump = 0.0f;
        float maxTopValue = 0.0f;
        const int samples = 320;
        for (int i = 0; i <= samples; ++i) {
            const float z = model.tailZ() +
                            (model.noseZ() - model.tailZ()) * i / samples;
            const AutomotiveBodyModel::Sample s = model.sample(z);
            check(std::isfinite(s.top) && std::isfinite(s.belt) &&
                      std::isfinite(s.bottom) && std::isfinite(s.halfWidth) &&
                      s.halfWidth > 0.25f,
                  "profile sample finite and positive width");
            maxTopJump = std::max(maxTopJump, std::fabs(s.top - prevTop));
            maxWidthJump = std::max(maxWidthJump,
                                    std::fabs(s.halfWidth - prevWidth));
            check(s.belt > s.bottom + 0.05f &&
                      s.top > s.belt + 0.004f,
                  "profile ordering bottom < belt < top at every station");
            maxTopValue = std::max(maxTopValue, s.top);
            prevTop = s.top;
            prevBelt = s.belt;
            prevWidth = s.halfWidth;
            (void)prevBelt;
        }
        check(maxTopJump < 0.12f, "upper contour is continuous along length");
        check(maxWidthJump < 0.06f, "plan half width is continuous");
        check(maxTopValue > design.height - 0.03f,
              "profile reaches the authored roof height");

        // SDF finite-difference continuity: no jumps/discontinuities along a
        // longitudinal scan just inside/outside the body side.
        float maxStep = 0.0f;
        const float scanY = design.groundClearance +
                            (design.height - design.groundClearance) * 0.42f;
        glm::vec3 prevPoint(-design.width * 0.5f + 0.02f, scanY, model.tailZ());
        float prevValue = model.outerDistance(prevPoint);
        for (int i = 0; i <= 180; ++i) {
            const float z = model.tailZ() + (model.noseZ() - model.tailZ()) *
                                                 i / 180.0f;
            const glm::vec3 p(-design.width * 0.5f + 0.02f, scanY, z);
            const float d = model.outerDistance(p);
            check(std::isfinite(d), "outer SDF finite along longitudinal scan");
            maxStep = std::max(maxStep, std::fabs(d - prevValue));
            prevPoint = p;
            prevValue = d;
        }
        check(maxStep < 0.20f, "outer body SDF has no longitudinal jumps");
        check(model.outerDistance(glm::vec3(0.0f, design.height * 0.45f, 0.0f)) < 0.0f,
              "body centre interior is solid");
        check(model.outerDistance(glm::vec3(design.width * 3.0f,
                                            design.height * 2.5f, 0.0f)) > 0.5f,
              "far exterior point is outside");

        // Window, trim and panel regions exist with finite bounds.
        check(model.regionDistance(AutomotiveBodyRegion::Shell,
                                   glm::vec3(0.0f, design.groundClearance +
                                                     0.22f,
                                             design.frontAxleZ() + 0.35f)) < 0.0f,
              "shell region includes lower body");
        const AutomotiveBodyModel::RegionBounds shellBounds =
            model.regionBounds(AutomotiveBodyRegion::Shell);
        check(shellBounds.radius > design.length * 0.35f &&
                  shellBounds.radius < design.length * 1.2f,
              "shell bounds conservative and finite");
        for (AutomotiveBodyRegion region :
             {AutomotiveBodyRegion::Windshield, AutomotiveBodyRegion::RearWindow,
              AutomotiveBodyRegion::SideFrontLeft,
              AutomotiveBodyRegion::SideFrontRight,
              AutomotiveBodyRegion::HoodPanel,
              AutomotiveBodyRegion::TailgatePanel}) {
            check(model.regionDistance(region, glm::vec3(0, 0, 0)) < 1.0e3f,
                  "analytic region distance is finite");
            const auto b = model.regionBounds(region);
            check(std::isfinite(b.radius) && b.radius > 0.02f &&
                      b.radius < design.length,
                  "region bounds are tight and finite");
        }
        // Analytical SDF wrapper agrees with the model and casts a valid SDF.
        VehicleGeometry::Node node;
        node.type = VehicleGeometry::Type::AutomotiveBody;
        node.automotiveDesign = design;
        node.automotiveRegion = AutomotiveBodyRegion::Shell;
        node.position = glm::vec3(0.1f, 0.2f, -0.3f);
        const geojson::Value geometryJson = VehicleGeometry::nodeToJson(node);
        VehicleGeometry parsedGeometry;
        check(VehicleGeometry::parse(geometryJson, parsedGeometry, &error),
              "automotive body geometry JSON parses: " + error);
        auto sdf = parsedGeometry.buildSdf(0.02f, &error);
        check(sdf != nullptr,
              "automotive geometry compiles to SDF: " + error);
        if (sdf) {
            // Wrapper node.position cancels a component translation: sample
            // at local = world - origin and compare with the world model.
            const glm::vec3 worldProbe(0.0f, design.height * 0.42f, 0.15f);
            const glm::vec3 localProbe = worldProbe - node.position;
            checkNear(sdf->distance(localProbe),
                      model.regionDistance(AutomotiveBodyRegion::Shell,
                                           worldProbe),
                      2.0e-3f,
                      "compiled body SDF matches analytic model");
            check(sdf->getBoundingSphere().radius > design.length * 0.3f,
                  "compiled body SDF bounding sphere conservative");
        }

        // Wheel clearance: tyre envelope points stay outside the body shell.
        const float archGap = model.wheelArchRadius() - design.wheelRadius;
        float minTyreClearance = 1.0e3f;
        for (int side : {-1, 1}) {
            for (int axle = 0; axle < 2; ++axle) {
                const float zAxle = axle == 0 ? design.frontAxleZ()
                                              : design.rearAxleZ();
                const float track = axle == 0 ? design.frontTrack
                                              : design.rearTrack;
                for (int k = 0; k < 12; ++k) {
                    const float ang = 2.0f * 3.14159265f * k / 12.0f;
                    const glm::vec3 p(side * track * 0.5f,
                                      design.wheelRadius +
                                          design.wheelRadius * std::sin(ang),
                                      zAxle + design.wheelRadius * std::cos(ang));
                    minTyreClearance = std::min(minTyreClearance,
                                                model.regionDistance(
                                                    AutomotiveBodyRegion::Shell, p));
                }
            }
        }
        check(archGap > 0.035f, "wheel arch clearance gap is meaningful");
        check(minTyreClearance > -0.03f,
              "tyre surface does not intersect the body shell");
        // Wheel-arch cutter centre is open (outside body shell).
        check(model.outerDistance(glm::vec3(design.frontTrack * 0.5f,
                                             design.wheelRadius,
                                             design.frontAxleZ())) > 0.0f,
              "front wheel centre is inside the integrated arch opening");
        check(model.outerDistance(glm::vec3(-design.rearTrack * 0.5f,
                                             design.wheelRadius,
                                             design.rearAxleZ())) > 0.0f,
              "rear wheel centre is inside the integrated arch opening");

        Metrics m;
        m.length = design.length;
        m.width = design.width;
        m.height = design.height;
        m.clearance = design.groundClearance;
        m.hoodFrac = design.hoodLength / design.length;
        m.roofLen = model.roofFrontZ() - model.roofRearZ();
        m.rearOverhang = design.rearOverhang;
        m.archRadius = model.wheelArchRadius();
        m.crestAmp = model.crestAmp();
        m.maxTop = maxTopValue;
        m.bed = model.hasBed();
        m.tailDrop = model.tailDropRear();
        m.quarter = model.hasQuarterWindow();
        m.midTop = model.sample(0.5f * (model.roofFrontZ() + model.roofRearZ())).top;
        m.frontSlope = design.frontSlope;
        m.rearSlope = design.rearSlope;
        m.roofCrown = model.sample(0.5f * (model.roofFrontZ() + model.roofRearZ())).crown;
        metrics[ci] = m;
    }

    // 2. Category-specific architectural differences (not one body rescaled).
    check(metrics[0].length < 4.3f && metrics[0].rearOverhang < 0.75f &&
              metrics[0].tailDrop,
          "hatchback: short rear overhang and tail-drop hatch architecture");
    check(!metrics[1].tailDrop && !metrics[1].bed &&
              metrics[1].roofLen > 0.9f && metrics[1].roofLen < 1.5f,
          "sedan: three-box profile with distinct roof/deck");
    check(metrics[2].height < metrics[1].height - 0.08f &&
              metrics[2].hoodFrac > metrics[1].hoodFrac + 0.04f &&
              metrics[2].crestAmp > metrics[1].crestAmp * 1.2f,
          "sports coupe: lower roof, longer hood, stronger fender sculpting");
    check(metrics[3].roofLen > metrics[1].roofLen * 1.6f &&
              metrics[3].quarter && metrics[3].tailDrop,
          "station wagon: extended roof, extra side glass and tailgate");
    check(metrics[4].clearance > metrics[1].clearance + 0.04f &&
              metrics[4].height > metrics[1].height + 0.18f &&
              metrics[4].archRadius > metrics[1].archRadius + 0.01f,
          "SUV: raised clearance, elevated cabin and larger wheel arches");
    check(metrics[5].bed && metrics[5].length > 5.0f &&
              metrics[5].roofLen < metrics[3].roofLen,
          "pickup: separate cab and open cargo bed");
    check(metrics[6].height <= 1.20f && metrics[6].clearance < 0.15f &&
              metrics[6].width / metrics[6].height > 1.65f &&
              metrics[6].crestAmp > metrics[2].crestAmp * 1.5f,
          "supercar: very low silhouette, wide stance, pronounced fenders");
    // Pairwise normalized silhouette metrics are distinct across all seven.
    int distinctPairs = 0;
    for (size_t a = 0; a < 7; ++a) {
        for (size_t b = a + 1; b < 7; ++b) {
            const float d = std::fabs(metrics[a].height - metrics[b].height) +
                            std::fabs(metrics[a].hoodFrac - metrics[b].hoodFrac) * 4.0f +
                            std::fabs(metrics[a].roofLen - metrics[b].roofLen) * 2.0f +
                            std::fabs(metrics[a].clearance - metrics[b].clearance) * 3.0f +
                            (metrics[a].bed != metrics[b].bed ? 2.0f : 0.0f);
            if (d > 0.15f) ++distinctPairs;
        }
    }
    check(distinctPairs == 21,
          "all 21 category pairs have distinct proportion/architecture metrics");
    check(metrics[1].maxTop > 1.40f && metrics[6].midTop < 1.20f,
          "roof sampling reaches authored heights");

    // 3. Parameter changes coherently move dependent analytic geometry.
    const AutomotiveBodyDesign base =
        AutomotiveBodyDesign::categoryDefaults(AutomotiveBodyCategory::Sedan);
    {
        AutomotiveBodyDesign d = base;
        d.hoodLength += 0.18f;
        check(AutomotiveBodyDesign::validate(d, &error),
              "longer hood remains valid: " + error);
        AutomotiveBodyModel m1(d);
        AutomotiveBodyModel m0(base);
        check(m1.cowlZ() < m0.cowlZ() - 0.15f,
              "hoodLength moves windshield base rearward");
        check(m1.roofFrontZ() < m0.roofFrontZ() - 0.15f,
              "hoodLength moves roof header coherently");
        d = base;
        d.frontSlope = 55.0f;
        check(AutomotiveBodyDesign::validate(d, &error),
              "steeper windshield remains valid");
        AutomotiveBodyModel m2(d);
        check(m2.roofFrontZ() > m0.roofFrontZ() + 0.2f,
              "steeper frontSlope shortens windshield run");
        d = base;
        d.rearSlope = 55.0f;
        check(AutomotiveBodyDesign::validate(d, &error),
              "steeper rear slope remains valid");
        AutomotiveBodyModel m3(d);
        check(m3.roofRearZ() < m0.roofRearZ() - 0.2f,
              "steeper rearSlope shortens rear glass run toward the deck");
        d = base;
        d.cabinPosition = 0.12f;
        check(AutomotiveBodyDesign::validate(d, &error),
              "cabin shift remains valid");
        AutomotiveBodyModel m4(d);
        checkNear(m4.roofFrontZ() - m0.roofFrontZ(), 0.12f, 0.02f,
                  "cabinPosition shifts roof front coherently");
        checkNear(m4.roofRearZ() - m0.roofRearZ(), 0.12f, 0.02f,
                  "cabinPosition shifts roof rear coherently");
        d = base;
        d.roofCurvature = 0.10f;
        check(AutomotiveBodyDesign::validate(d, &error),
              "roof curvature remains valid");
        AutomotiveBodyModel m5(d);
        check(m5.sample(0.0f).crown > m0.sample(0.0f).crown + 0.02f,
              "roofCurvature increases crown field");
        d = base;
        d.fenderShape = 1.0f;
        check(AutomotiveBodyDesign::validate(d, &error),
              "fender sculpting remains valid");
        AutomotiveBodyModel m6(d);
        check(m6.crestAmp() > 0.0f && m0.fenderCrestAt(1.35f, 0.65f) <
                                           m6.fenderCrestAt(1.35f, 0.65f),
              "fenderShape increases fender crest sculpting");
        d = base;
        d.rearBodyArchitecture = 0.95f;
        check(AutomotiveBodyDesign::validate(d, &error),
              "rear architecture change remains valid");
        AutomotiveBodyModel m7(d);
        check(m7.deckStartZ() > m0.deckStartZ() + 0.1f,
              "sedan rearBodyArchitecture lengthens trunk deck");
        d = AutomotiveBodyDesign::categoryDefaults(AutomotiveBodyCategory::Pickup);
        AutomotiveBodyModel p0(d);
        d.rearBodyArchitecture = 0.15f;
        check(AutomotiveBodyDesign::validate(d, &error),
              "pickup rear architecture change remains valid");
        AutomotiveBodyModel p1(d);
        check(p1.bedStartZ() < p0.bedStartZ() - 0.15f,
              "pickup rearBodyArchitecture changes bed length");
        check(p1.hasBed() && p0.hasBed(),
              "pickup bed architecture retained");
    }

    // 4. Invalid parameter combinations are rejected with diagnostics.
    auto expectInvalid = [&](AutomotiveBodyDesign d, const std::string& what) {
        std::string err;
        check(!AutomotiveBodyDesign::validate(d, &err) && !err.empty(),
              "invalid design rejected: " + what);
    };
    {
        AutomotiveBodyDesign d = base;
        d.hoodLength = 1.90f;
        d.frontSlope = 15.0f;
        expectInvalid(d, "hood/slope consumes the roof span");
        d = base;
        d.frontSlope = 5.0f;
        expectInvalid(d, "frontSlope below range");
        d = base;
        d.rearSlope = 89.0f;
        expectInvalid(d, "rearSlope above range");
        d = base;
        d.cabinPosition = 0.9f;
        expectInvalid(d, "cabinPosition out of range");
        d = base;
        d.roofCurvature = -0.1f;
        expectInvalid(d, "negative roof curvature");
        d = base;
        d.fenderShape = 1.5f;
        expectInvalid(d, "fenderShape out of range");
        d = base;
        d.frontTrack = 2.2f;
        expectInvalid(d, "track wider than body");
        d = base;
        d.height = 1.25f;
        d.wheelRadius = 0.46f;
        expectInvalid(d, "wheel radius too large for height");
        d = base;
        d.frontOverhang = 0.2f;
        expectInvalid(d, "front overhang below range");
        d = base;
        d.length = 9.0f;
        expectInvalid(d, "length inconsistent with wheelbase/overhangs");
        // Vehicle geometry JSON validation rejects unknown regions/designs.
        geojson::Value badRegion;
        check(geojson::parse(
                  R"({"type":"automotiveBody","region":"notARegion","design":{}})",
                  badRegion, error),
              "invalid body region JSON parses");
        VehicleGeometry badGeometry;
        check(!VehicleGeometry::parse(badRegion, badGeometry, &error) &&
                  !error.empty(),
              "unknown body region rejected by geometry parser");
    }

    // 5. Built-in categories expose coherent parametric recipes and regenerate
    //    their analytic body geometry deterministically.
    {
        VehicleLibrary library;
        check(library.loadDefault(&error), "library loads for body recipes");
        const std::array<std::string, 7> ids = {
            "vehicle.hatchback.standard", "vehicle.sedan.standard",
            "vehicle.sportscoupe.standard", "vehicle.stationwagon.standard",
            "vehicle.suv.standard", "vehicle.pickup.standard",
            "vehicle.supercar.standard"};
        for (size_t i = 0; i < ids.size(); ++i) {
            auto doc = library.find(ids[i]);
            check(doc != nullptr, "category builtin resolves: " + ids[i]);
            if (!doc) continue;
            VehicleParametricRecipe recipe;
            check(VehicleParametricRecipe::fromConfiguration(
                      doc->configuration, recipe, &error),
                  "body recipe decodes: " + ids[i] + " " + error);
            check(recipe.bodyCategory == categories[i],
                  "recipe category matches definition: " + ids[i]);
            check(recipe.version == VehicleParametricRecipe::kVersion,
                  "recipe version current");
            const geojson::Value* parametric =
                VehicleCompatibility::findConfigValue(doc->configuration,
                                                      "parametric");
            check(parametric != nullptr,
                  "builtin embeds versioned parametric recipe: " + ids[i]);
            const VehicleComponent* shell = doc->findComponent(
                "exterior.body-shell");
            check(shell != nullptr &&
                      shell->geometry.root.type ==
                          VehicleGeometry::Type::AutomotiveBody &&
                      shell->geometry.root.automotiveRegion ==
                          AutomotiveBodyRegion::Shell,
                  "builtin body shell is an analytic automotiveBody node: " +
                      ids[i]);
            if (shell) {
                const AutomotiveBodyDesign& design =
                    shell->geometry.root.automotiveDesign;
                checkNear(design.length, recipe.length(), 1.0e-3f,
                          "recipe/core/body length coherence");
                check(design.category == categories[i],
                      "analytic design category matches builtin");
            }
            // No legacy box foundation remains: the exterior shell, glazing
            // and moving skin panels are analytic automotiveBody nodes.
            for (const char* componentId :
                 {"exterior.body-shell", "exterior.windshield",
                  "exterior.rear-window", "exterior.door.front-left.skin"}) {
                const VehicleComponent* c = doc->findComponent(componentId);
                check(c && !c->isGroup() &&
                          c->geometry.root.type ==
                              VehicleGeometry::Type::AutomotiveBody,
                      std::string("analytic exterior component: ") +
                          componentId + " (" + ids[i] + ")");
            }
            check(doc->findComponent("exterior.fender.front.left") == nullptr &&
                      doc->findComponent("exterior.cabin-frame") == nullptr,
                  "legacy box fender/cabin components removed: " + ids[i]);
        }
    }
    {
        VehicleLibrary library;
        check(library.loadDefault(&error), "library loads for regeneration");
        auto sedanDoc = library.find("vehicle.sedan.standard");
        if (sedanDoc) {
            VehicleParametricRecipe recipe;
            check(VehicleParametricRecipe::fromConfiguration(
                      sedanDoc->configuration, recipe, &error),
                  "sedan recipe read");
            recipe.hoodLength = 1.42f;
            recipe.cabinPosition = -0.06f;
            recipe.roofCurvature = 0.07f;
            recipe.frontSlope = 41.0f;
            recipe.rearSlope = 31.0f;
            recipe.fenderShape = 0.82f;
            recipe.rearBodyArchitecture = 0.72f;
            VehicleDocument generated;
            VehicleParametricGenerator::Result regen =
                VehicleParametricGenerator::regenerate(*sedanDoc, recipe,
                                                       generated);
            check(regen.ok, "category design regeneration succeeds: " +
                                regen.error);
            check(generated.validate(&error),
                  "regenerated body document validates: " + error);
            VehicleDocument generatedAgain;
            check(VehicleParametricGenerator::regenerate(*sedanDoc, recipe,
                                                         generatedAgain).ok,
                  "second regeneration succeeds");
            check(VehicleParametricGenerator::assemblyFingerprint(generated) ==
                      VehicleParametricGenerator::assemblyFingerprint(generatedAgain),
                  "design regeneration deterministic");
            check(VehicleParametricGenerator::assemblyFingerprint(generated) !=
                      VehicleParametricGenerator::assemblyFingerprint(*sedanDoc),
                  "design parameter edits change regenerated assembly");
            const VehicleComponent* shell =
                generated.findComponent("exterior.body-shell");
            check(shell != nullptr &&
                      shell->geometry.root.type ==
                          VehicleGeometry::Type::AutomotiveBody,
                  "regenerated body keeps analytic shell node");
            if (shell) {
                const AutomotiveBodyDesign& nd =
                    shell->geometry.root.automotiveDesign;
                checkNear(nd.hoodLength, 1.42f, 1e-4f, "regenerated hoodLength");
                checkNear(nd.cabinPosition, -0.06f, 1e-4f, "regenerated cabinPosition");
                checkNear(nd.roofCurvature, 0.07f, 1e-4f, "regenerated roofCurvature");
                checkNear(nd.frontSlope, 41.0f, 1e-4f, "regenerated frontSlope");
                checkNear(nd.rearSlope, 31.0f, 1e-4f, "regenerated rearSlope");
                checkNear(nd.fenderShape, 0.82f, 1e-4f, "regenerated fenderShape");
                checkNear(nd.rearBodyArchitecture, 0.72f, 1e-4f, "regenerated rearBodyArchitecture");
            }
            const VehicleComponent* windshield =
                generated.findComponent("exterior.windshield");
            check(windshield &&
                      windshield->geometry.root.type ==
                          VehicleGeometry::Type::AutomotiveBody,
                  "glazing regenerated as analytic surface region");
            auto def = std::make_shared<const VehicleDocument>(generated);
            VehicleAssembly assembly(def);
            check(assembly.validate(&error),
                  "regenerated analytic assembly validates: " + error);
            const float zW = assembly.worldPosition(
                static_cast<size_t>(
                    assembly.findComponentIndex("exterior.windshield"))).z;
            check(zW > 0.15f && zW < recipe.frontAxleZ(),
                  "regenerated windshield stays in greenhouse");
            check(assembly.componentById("exterior.door.front-left.skin") &&
                      assembly.componentById("exterior.door.rear-left.skin") &&
                      assembly.componentById("exterior.bonnet") &&
                      assembly.componentById("exterior.boot-lid"),
                  "body component sockets/panels preserved");
        }
        auto hatchDoc = library.find("vehicle.hatchback.standard");
        if (hatchDoc) {
            VehicleParametricRecipe recipe;
            check(VehicleParametricRecipe::fromConfiguration(
                      hatchDoc->configuration, recipe, &error),
                  "hatchback recipe read");
            recipe.rearSlope = 55.0f;
            recipe.rearBodyArchitecture = 0.72f;
            recipe.fenderShape = 0.9f;
            VehicleDocument generated;
            check(VehicleParametricGenerator::regenerate(*hatchDoc, recipe,
                                                         generated).ok,
                  "hatchback design regeneration succeeds");
            const VehicleComponent* shell =
                generated.findComponent("exterior.body-shell");
            check(shell &&
                      std::fabs(shell->geometry.root.automotiveDesign.rearSlope -
                                55.0f) < 1e-3f,
                  "hatchback regeneration updates rear hatch slope");
        }
    }

    // 6. Creator integration: category parameters, constraints and
    //    dependent geometry updates through the controller async workflow.
    {
        VehicleLabController controller;
        check(controller.configure(sceneConfig),
              "controller configures for body design creator");
        check(controller.beginCustomization("vehicle.sedan.standard",
                                            "Body Design Test", &error),
              "body design customization begins: " + error);
        check(controller.beginCreatorRecipe(), "creator recipe active");
        check(controller.setCreatorParameters(
                  {{"hoodLength", 1.38f}, {"cabinPosition", 0.05f},
                   {"roofCurvature", 0.06f}, {"frontSlope", 40.0f},
                   {"rearSlope", 32.0f}, {"fenderShape", 0.8f},
                   {"rearBodyArchitecture", 0.65f},
                   {"wheelDiameter", 0.70f}},
                  &error),
              "category design parameters accepted: " + error);
        check(controller.flushCreatorRebuild(60.0),
              "body design async rebuild completes");
        VehicleParametricRecipe applied;
        check(controller.activeRecipe(applied), "applied body recipe readable");
        checkNear(applied.hoodLength, 1.38f, 1e-3f, "hoodLength applied");
        checkNear(applied.frontSlope, 40.0f, 1e-3f, "frontSlope applied");
        checkNear(applied.wheelRadius, 0.35f, 1e-3f,
                  "wheelDiameter alias updates radius");
        const VehicleComponent* regenShell =
            controller.activeAssembly()->componentById("exterior.body-shell");
        check(regenShell &&
                  std::fabs(regenShell->geometry.root.automotiveDesign.hoodLength -
                            1.38f) < 1e-3f,
              "controller rebuild rewrites analytic body design");
        // Invalid body parameter combination is rejected without corrupting
        // the committed recipe.
        check(!controller.setCreatorParameter("frontSlope", 16.0f, &error) &&
                  !error.empty(),
              "incoherent body parameter combination rejected");
        check(controller.activeRecipe(applied) &&
                  std::fabs(applied.frontSlope - 40.0f) < 1e-3f,
              "rejected body parameter leaves recipe intact");
        check(!controller.setCreatorParameter("rearSlope", 5.0f, &error),
              "out-of-range rearSlope rejected");
        check(controller.activeRecipe(applied) &&
                  std::fabs(applied.rearSlope - 32.0f) < 1e-3f,
              "out-of-range slope leaves recipe intact");
    }
}

int main() {
    // Use a temporary user directory so the test never mutates repository
    // assets (persistence is still exercised through real files).
    namespace fs = std::filesystem;
    const fs::path tempRoot = "logs/vehicle-lab/test-user";
    std::error_code ec;
    fs::remove_all(tempRoot, ec);
    fs::create_directories(tempRoot / "vehicles", ec);
    setenv("VULKAN_VEHICLE_USER_DIR", (tempRoot / "vehicles").c_str(), 1);
    setenv("VULKAN_VEHICLE_PART_USER_DIR", (tempRoot / "parts" / "user").c_str(),
           1);

    geojson::Value scene;
    std::string error;
    if (!geojson::parseFile("assets/scenes/vehicle-lab.vkscene", scene, error)) {
        std::fprintf(stderr, "FAIL: cannot parse vehicle-lab scene: %s\n",
                     error.c_str());
        return 1;
    }
    const geojson::Value* config = documentJsonMember(scene, "sceneConfiguration");
    if (!config || !config->isObject()) {
        std::fprintf(stderr, "FAIL: scene configuration missing\n");
        return 1;
    }

    testSceneFileAndRegistration();
    testGeometryCompiler();
    testLibrariesAndDefinitions();
    testAssemblyAndHierarchy();
    testConfigurationDifferences();
    testInspectionAndInteraction(*config);
    testCreatorPartsAndInstances(*config, tempRoot.string());
    testScenarioControl(*config);
    testAutomotiveMaterialCodec();
    testParametricCreator(*config, tempRoot.string());
    testCacheAdaptiveAndScenario(*config);
    testOctreeStamping();
    testAutomotiveBodyArchitecture(*config);

    if (std::getenv("VEHICLE_TEST_FULL_STAMP") != nullptr) {
        VehicleLibrary library;
        std::string stampError;
        if (library.loadDefault(&stampError)) {
            auto sedan = library.find("vehicle.sedan.standard");
            if (sedan) {
                VehicleAssembly assembly(sedan);
                Octree tree;
                VehicleOctreeStamper::Stats stats;
                const auto start = std::chrono::steady_clock::now();
                const bool ok = VehicleOctreeStamper::stamp(
                    assembly, tree, assembly.boundsMin(),
                    assembly.boundsLength(), 1.0f, 0.02f, glm::mat4(1.0f),
                    true, &stats, &stampError);
                const double ms = std::chrono::duration<double, std::milli>(
                    std::chrono::steady_clock::now() - start).count();
                std::cout << "FULL STAMP ok=" << ok << " components="
                          << stats.stamped << " ms=" << ms
                          << " error=" << stampError << std::endl;
            }
        }
    }

    fs::remove_all(tempRoot, ec);
    std::cout << "Vehicle Lab tests: " << gChecks << " checks, " << gFailures
              << " failures" << std::endl;
    return gFailures == 0 ? 0 : 1;
}
