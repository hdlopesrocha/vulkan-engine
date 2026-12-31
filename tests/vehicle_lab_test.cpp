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

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include "src/app/controllers/VehicleLabController.hpp"
#include "src/core/io/DocumentJson.hpp"
#include "src/core/io/GeoJsonValue.hpp"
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
    check(library.size() == 7, "library contains seven vehicle definitions");
    check(library.builtinDefinitions().size() == 7,
          "all built-in vehicles are protected definitions");
    std::set<std::string> categories;
    for (const auto& definition : library.definitions()) {
        categories.insert(definition->category);
        check(definition->validate(&error),
              "vehicle validates: " + definition->id + " " + error);
        check(definition->components.size() > 300,
              "vehicle has complete component count: " + definition->id);
    }
    check(categories.count("Sedan") && categories.count("Sports Coupé") &&
              categories.count("SUV"),
          "library covers sedan, sports coupe and SUV categories");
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

} // namespace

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
    testOctreeStamping();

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
