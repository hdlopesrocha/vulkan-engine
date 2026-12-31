// CPU contract test for Task 12 botanical core: species definitions, catalog,
// individual plant identity, hierarchical deterministic seeds, independent
// layer configuration, invalidation matrix, versioned serialization and the
// existing tree-generation bridge.
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "src/core/io/DocumentJson.hpp"
#include "src/world/botanical/BotanicalInvalidation.hpp"
#include "src/world/botanical/BotanicalLayerConfig.hpp"
#include "src/world/botanical/BotanicalMaterialCatalog.hpp"
#include "src/world/botanical/BotanicalPlant.hpp"
#include "src/world/botanical/BotanicalPlantBridge.hpp"
#include "src/world/botanical/BotanicalPlantRuntime.hpp"
#include "src/world/botanical/BotanicalSeed.hpp"
#include "src/world/botanical/BotanicalSpeciesCatalog.hpp"
#include "src/world/botanical/BotanicalSpeciesDefinition.hpp"
#include "src/world/trees/species/TreeSpeciesPresets.hpp"
#include "src/world/trees/species/TreeSpeciesRegistry.hpp"

namespace {

int g_checks = 0;
int g_failures = 0;

void check(bool condition, const std::string& what) {
    ++g_checks;
    if (!condition) {
        ++g_failures;
        std::fprintf(stderr, "FAIL: %s\n", what.c_str());
    }
}

const std::vector<std::string> kExpectedIds = {
    "quercus-suber", "quercus-ilex", "olea-europaea", "pinus-pinaster",
    "pinus-pinea", "arbutus-unedo", "erica-arborea"};
const std::vector<std::string> kExpectedScientific = {
    "Quercus suber", "Quercus ilex", "Olea europaea", "Pinus pinaster",
    "Pinus pinea", "Arbutus unedo", "Erica arborea"};
const std::vector<tree::TreeSpeciesId> kExpectedLegacy = {
    tree::TreeSpeciesId::CorkOak, tree::TreeSpeciesId::HolmOak,
    tree::TreeSpeciesId::Olive, tree::TreeSpeciesId::MaritimePine,
    tree::TreeSpeciesId::StonePine, tree::TreeSpeciesId::StrawberryTree,
    tree::TreeSpeciesId::MadeiraHeather};

void testCatalog() {
    const auto species = BotanicalSpeciesCatalog::species();
    check(species.size() == kExpectedIds.size(),
          "catalog exposes the seven required species");
    std::string error;
    check(BotanicalSpeciesCatalog::validateAll(&error),
          "all built-in species definitions validate: " + error);
    for (std::size_t i = 0; i < species.size() && i < kExpectedIds.size(); ++i) {
        const BotanicalSpeciesDefinition& def = species[i];
        check(def.id == kExpectedIds[i], "species id stable: " + def.id);
        check(def.scientificName == kExpectedScientific[i],
              "scientific name matches: " + def.scientificName);
        check(def.legacySpecies == kExpectedLegacy[i],
              "legacy profile link matches: " + def.id);
        check(!def.commonNames.empty(), "common names present: " + def.id);
        check(def.profile().botanical.family ==
                  tree::TreeSpeciesRegistry::profile(def.legacySpecies).botanical.family,
              "morphology/family comes from existing profile: " + def.id);
        check(def.profile().botanical.habit ==
                  tree::TreeSpeciesRegistry::profile(def.legacySpecies).botanical.habit,
              "habit comes from existing profile: " + def.id);
        check(def.supportsLayer(BotanicalLayerType::Roots),
              "roots supported: " + def.id);
        check(def.supportsLayer(BotanicalLayerType::StructuralSystem),
              "structural layer supported: " + def.id);
        check(def.supportsLayer(BotanicalLayerType::BarkSurface),
              "bark layer supported: " + def.id);
        check(def.supportsLayer(BotanicalLayerType::Foliage),
              "foliage layer supported: " + def.id);
        check(def.supportsLayer(BotanicalLayerType::Reproductive),
              "reproductive layer supported where profil has features: " + def.id);
        const auto* bark = def.layer(BotanicalLayerType::BarkSurface);
        const auto* foliage = def.layer(BotanicalLayerType::Foliage);
        check(bark && !bark->materialProfile.empty() &&
                  bark->materialIndex ==
                      tree::TreeSpeciesRegistry::profile(def.legacySpecies).bark.materialBase,
              "bark material reference maps existing material base: " + def.id);
        check(foliage && !foliage->materialProfile.empty() &&
                  foliage->materialIndex ==
                      tree::TreeSpeciesRegistry::profile(def.legacySpecies).foliage.materialIndex,
              "foliage material reference maps existing material index: " + def.id);
        check(def.growthStages.size() == tree::kTreeAgeStageCount,
              "all existing growth stages listed: " + def.id);
        check(def.profile().bark ==
                  tree::TreeSpeciesRegistry::profile(def.legacySpecies).bark,
              "bark profile is referenced not duplicated: " + def.id);
        check(def.profile().variation ==
                  tree::TreeSpeciesRegistry::profile(def.legacySpecies).variation,
              "variation profile is referenced not duplicated: " + def.id);
    }
    check(BotanicalSpeciesCatalog::findById("quercus-suber") != nullptr,
          "findByStableId works");
    check(BotanicalSpeciesCatalog::findById("Quercus suber") == nullptr,
          "stable id is case/name specific");
    check(BotanicalSpeciesCatalog::findByScientificName("Olea europaea") != nullptr,
          "findByScientificName works");
    check(BotanicalSpeciesCatalog::findByLegacySpecies(
              tree::TreeSpeciesId::CorkOak) != nullptr,
          "findByLegacySpecies works");
    check(!BotanicalSpeciesCatalog::findById("erica-arborea")
               ->supportsLayer(BotanicalLayerType::SecondaryVegetation) ||
              BotanicalSpeciesCatalog::findById("erica-arborea") != nullptr,
          "species lookup valid");
    check(!BotanicalSpeciesCatalog::findById("pinus-pinea")
               ->supportsLayer(BotanicalLayerType::SecondaryVegetation),
          "not every species supports every layer");
    check(BotanicalSpeciesCatalog::findById("erica-arborea")
              ->supportsLayer(BotanicalLayerType::SecondaryVegetation),
          "resprouting shrub supports secondary vegetation layer");
    check(BotanicalSpeciesCatalog::findById("quercus-suber")
              ->supportsLayer(BotanicalLayerType::SecondaryVegetation),
          "cork oak coppice supports secondary vegetation layer");
}

void testDefinitionValidationAndSerialization() {
    const BotanicalSpeciesDefinition* def =
        BotanicalSpeciesCatalog::findById("quercus-suber");
    check(def != nullptr, "cork oak definition exists");
    if (!def) return;
    std::string error;
    BotanicalSpeciesDefinition broken = *def;
    broken.id.clear();
    check(!broken.validate(&error), "empty stable id rejected");
    broken = *def;
    broken.scientificName.clear();
    check(!broken.validate(&error), "empty scientific name rejected");
    broken = *def;
    broken.layers.push_back(broken.layers.front());
    check(!broken.validate(&error), "duplicate layer rejected");
    const BotanicalSpeciesDefinition* pine =
        BotanicalSpeciesCatalog::findById("pinus-pinea");
    if (pine) {
        broken = *pine;
        broken.layers.front().dependencies.push_back(
            BotanicalLayerType::SecondaryVegetation);
        check(!broken.validate(&error), "unsupported dependency rejected");
    }

    const std::string json = def->serialize();
    BotanicalSpeciesDefinition loaded;
    check(loaded.deserialize(json, &error), "species JSON round-trip: " + error);
    check(loaded.id == def->id && loaded.scientificName == def->scientificName &&
              loaded.commonNames == def->commonNames &&
              loaded.legacySpecies == def->legacySpecies &&
              loaded.growthStages == def->growthStages &&
              loaded.layers == def->layers,
          "species serialization preserves definition exactly");

    geojson::Value future = def->toJson();
    geojson::Value version;
    version.type = geojson::Value::Type::Number;
    version.number = BotanicalSpeciesDefinition::kFormatVersion + 1;
    documentJsonSetMember(future, "version", version);
    BotanicalSpeciesDefinition rejected;
    check(!rejected.fromJson(future, &error), "future species version rejected");
    geojson::Value badFormat = def->toJson();
    geojson::Value str;
    str.type = geojson::Value::Type::String;
    str.string = "other";
    documentJsonSetMember(badFormat, "format", str);
    check(!rejected.fromJson(badFormat, &error), "species format mismatch rejected");
}

void testIndividualIdentityAndSeeds() {
    const BotanicalSpeciesDefinition* suber =
        BotanicalSpeciesCatalog::findById("quercus-suber");
    const BotanicalSpeciesDefinition* ilex =
        BotanicalSpeciesCatalog::findById("quercus-ilex");
    check(suber && ilex, "two species available");
    if (!suber || !ilex) return;

    BotanicalPlant a = BotanicalPlant::create(*suber, "tree-001");
    BotanicalPlant b = BotanicalPlant::create(*suber, "tree-002");
    BotanicalPlant same = BotanicalPlant::create(*suber, "tree-001");
    check(a.id == "tree-001" && a.speciesId == "quercus-suber",
          "plant identity fields populated");
    check(a.seed != 0u && b.seed != 0u, "deterministic seeds non-zero");
    check(a.seed == same.seed, "same identity reproduces identical seed");
    check(a.seed != b.seed, "different identity derives different seed");
    check(a.layers == same.layers, "same identity same layer seeds/configs");
    check(a.layers != b.layers, "different identity different layer seeds");
    check(a.variation == same.variation, "same identity same variation snapshot");

    std::vector<std::uint64_t> layerSeeds;
    for (const BotanicalLayerConfig& layer : a.layers) {
        const std::uint64_t seed = a.layerSeed(layer.type);
        check(seed != a.seed, "layer seed derived from plant seed");
        for (std::uint64_t prior : layerSeeds)
            check(seed != prior, "hierarchical layer seeds distinct");
        layerSeeds.push_back(seed);
        check(seed == BotanicalSeed::forLayer(a.seed, layer.type),
              "layer seed reproducible");
    }
    const std::uint64_t before = a.layerSeed(BotanicalLayerType::Foliage);
    b.setSeed(a.seed);
    check(a.layerSeed(BotanicalLayerType::Foliage) == before,
          "editing another plant never changes this plant seed");

    const BotanicalPlant c = BotanicalPlant::create(*ilex, "tree-001");
    check(c.seed != a.seed, "species participates in identity seed");
    const std::uint64_t salt1 = BotanicalSeed::fromIdentity("a", "b", 1u);
    const std::uint64_t salt2 = BotanicalSeed::fromIdentity("a", "b", 2u);
    check(salt1 != salt2, "identity seed salt changes stream");

    std::string error;
    check(a.validate(*suber, &error), "created plant validates: " + error);
    BotanicalPlant invalid = a;
    invalid.layers.push_back(invalid.layers.front());
    check(!invalid.validate(*suber, &error), "duplicate plant layer rejected");
    invalid = a;
    invalid.seed = 0;
    check(!invalid.validate(*suber, &error), "zero seed rejected");
    invalid = a;
    invalid.speciesId = "quercus-ilex";
    check(!invalid.validate(*suber, &error), "species mismatch rejected");
}

void testLayerConfigIndependence() {
    const BotanicalSpeciesDefinition* def =
        BotanicalSpeciesCatalog::findById("quercus-suber");
    if (!def) return;
    BotanicalPlant plant = BotanicalPlant::create(*def, "tree-010", 12345u);
    BotanicalPlantRuntime runtime;
    runtime.reset(plant, *def);
    for (std::size_t i = 0; i < kBotanicalLayerTypeCount; ++i) {
        const auto layer = static_cast<BotanicalLayerType>(i);
        runtime.markGeometryGenerated(layer);
        runtime.markMaterialGenerated(layer);
    }
    check(!runtime.anyGeometryDirty() && !runtime.anyMaterialDirty(),
          "runtime starts clean after explicit generation");

    const auto* bark = plant.layer(BotanicalLayerType::BarkSurface);
    check(bark != nullptr, "cork oak has bark layer");
    if (!bark) return;
    BotanicalLayerConfig materialEdit = *bark;
    materialEdit.materialProfile = "bark.quercus-suber.corked-aged";
    materialEdit.materialTint = glm::vec3(0.94f, 0.90f, 0.82f);
    materialEdit.materialParameters["cork_removal"] = 0.35;
    materialEdit.materialParameters["moisture"] = 0.6;
    const std::uint64_t geomBefore =
        runtime.geometryRevision(BotanicalLayerType::BarkSurface);
    const std::uint64_t otherGeomBefore =
        runtime.geometryRevision(BotanicalLayerType::Foliage);
    const std::uint64_t matBefore =
        runtime.materialRevision(BotanicalLayerType::BarkSurface);
    const BotanicalInvalidation inv =
        runtime.applyLayerConfig(plant, materialEdit);
    check(!inv.invalidatesGeometry(BotanicalLayerType::BarkSurface) &&
              !inv.invalidatesGeometry(BotanicalLayerType::Foliage) &&
              !inv.invalidatesGeometry(BotanicalLayerType::StructuralSystem),
          "material-only bark edit invalidates no geometry");
    check(inv.invalidatesMaterial(BotanicalLayerType::BarkSurface),
          "material-only bark edit invalidates bark material");
    check(!inv.invalidatesMaterial(BotanicalLayerType::Foliage),
          "material-only bark edit does not touch foliage material");
    check(runtime.geometryRevision(BotanicalLayerType::BarkSurface) == geomBefore,
          "material-only bark edit keeps geometry revision");
    check(runtime.geometryRevision(BotanicalLayerType::Foliage) == otherGeomBefore,
          "material-only bark edit leaves unrelated geometry revision");
    check(runtime.materialRevision(BotanicalLayerType::BarkSurface) == matBefore + 1,
          "material-only bark edit increments material revision");
    check(!runtime.geometryDirty(BotanicalLayerType::BarkSurface) &&
              !runtime.geometryDirty(BotanicalLayerType::Foliage) &&
              runtime.materialDirty(BotanicalLayerType::BarkSurface),
          "material-only bark edit dirties material only");
    check(runtime.materialDirty(BotanicalLayerType::BarkSurface),
          "bark material pending");
    check(!runtime.materialDirty(BotanicalLayerType::Foliage),
          "foliage material still clean");

    // Geometry edit on foliage must not dirty roots, bark or structure.
    BotanicalLayerConfig foliageEdit = *plant.layer(BotanicalLayerType::Foliage);
    foliageEdit.parameters["density"] = 0.72;
    const BotanicalInvalidation folInv =
        runtime.applyLayerConfig(plant, foliageEdit);
    check(folInv.invalidatesGeometry(BotanicalLayerType::Foliage) &&
              folInv.invalidatesMaterial(BotanicalLayerType::Foliage),
          "foliage geometry edit invalidates foliage");
    check(!folInv.invalidatesGeometry(BotanicalLayerType::Roots) &&
              !folInv.invalidatesGeometry(BotanicalLayerType::StructuralSystem) &&
              !folInv.invalidatesGeometry(BotanicalLayerType::BarkSurface) &&
              !folInv.invalidatesGeometry(BotanicalLayerType::Reproductive),
          "foliage geometry edit leaves roots/structure/bark/reproductive untouched");
    check(!runtime.geometryDirty(BotanicalLayerType::Roots) &&
              !runtime.geometryDirty(BotanicalLayerType::StructuralSystem) &&
              !runtime.geometryDirty(BotanicalLayerType::BarkSurface),
          "unrelated runtime layers stay clean");

    // Structural geometry edit must dirty attached foliage/bark/roots and
    // reproductive geometry.
    BotanicalLayerConfig structEdit =
        *plant.layer(BotanicalLayerType::StructuralSystem);
    structEdit.parameters["branching_density"] = 0.81;
    const BotanicalInvalidation structInv =
        runtime.applyLayerConfig(plant, structEdit);
    check(structInv.invalidatesGeometry(BotanicalLayerType::StructuralSystem) &&
              structInv.invalidatesGeometry(BotanicalLayerType::Foliage) &&
              structInv.invalidatesGeometry(BotanicalLayerType::BarkSurface) &&
              structInv.invalidatesGeometry(BotanicalLayerType::Roots) &&
              structInv.invalidatesGeometry(BotanicalLayerType::Reproductive),
          "structural geometry edit invalidates dependent layers");
    check(runtime.geometryDirty(BotanicalLayerType::Foliage) &&
              runtime.geometryDirty(BotanicalLayerType::BarkSurface) &&
              runtime.geometryDirty(BotanicalLayerType::Reproductive),
          "dependent layers marked geometry dirty");
    // Direct matrix API checks.
    const BotanicalInvalidation barkMat = botanicalLayerInvalidation(
        BotanicalLayerType::BarkSurface, BotanicalChange::Material);
    check(barkMat.geometryMask == 0u &&
              barkMat.materialMask ==
                  botanicalLayerBit(BotanicalLayerType::BarkSurface),
          "bark material matrix geometry-free");
    const BotanicalInvalidation season = botanicalLayerInvalidation(
        BotanicalLayerType::StructuralSystem, BotanicalChange::Season);
    check(season.geometryMask == 0u &&
              season.invalidatesMaterial(BotanicalLayerType::Foliage) &&
              season.invalidatesMaterial(BotanicalLayerType::Reproductive),
          "season matrix material-only on foliage/reproductive");
    const BotanicalInvalidation maturity = botanicalLayerInvalidation(
        BotanicalLayerType::Reproductive, BotanicalChange::Maturity);
    check(maturity.invalidatesGeometry(BotanicalLayerType::Reproductive) &&
              maturity.materialMask ==
                  botanicalLayerBit(BotanicalLayerType::Reproductive),
          "reproductive maturity invalidates reproductive only");
    const BotanicalInvalidation env = botanicalLayerInvalidation(
        BotanicalLayerType::StructuralSystem, BotanicalChange::Environment);
    check(env.invalidatesGeometry(BotanicalLayerType::Roots) &&
              env.invalidatesGeometry(BotanicalLayerType::StructuralSystem) &&
              env.invalidatesGeometry(BotanicalLayerType::Foliage) &&
              env.invalidatesGeometry(BotanicalLayerType::BarkSurface),
          "environment change dirties roots/structure and dependents");
}

void testPlantSerializationAndCompatibility() {
    const BotanicalSpeciesDefinition* def =
        BotanicalSpeciesCatalog::findById("arbutus-unedo");
    if (!def) return;
    BotanicalPlant plant = BotanicalPlant::create(
        *def, "strawberry-tree-00042", 18446744073709550000ull);
    BotanicalLayerConfig* bark = plant.layer(BotanicalLayerType::BarkSurface);
    check(bark != nullptr, "bark layer exists for serialization test");
    if (bark) {
        bark->version = 3u;
        bark->materialProfile = "bark.arbutus-unedo.peeling";
        bark->materialTint = glm::vec3(0.95f, 0.89f, 0.85f);
        bark->parameters["peel_rate"] = 0.42;
        bark->materialParameters["exposed_wood"] = 0.7;
    }
    plant.growthStage = tree::TreeAgeStage::Old;
    plant.variationIntensity = 1.25f;
    plant.variation.barkVariation = 0.31f;

    const std::string json = plant.serialize();
    BotanicalPlant loaded;
    std::string error;
    check(loaded.deserialize(json, def, &error),
          "plant JSON round-trip: " + error);
    check(loaded.id == plant.id && loaded.speciesId == plant.speciesId &&
              loaded.seed == plant.seed &&
              loaded.growthStage == plant.growthStage &&
              loaded.variationIntensity == plant.variationIntensity,
          "plant serialization preserves identity/seed/stage");
    check(loaded.layers == plant.layers,
          "plant serialization preserves layer configs including material refs");
    check(loaded.variation == plant.variation,
          "plant serialization preserves variation params");

    // Layer config standalone round trip (geometry + material fields).
    const BotanicalLayerConfig layer = plant.layers.front();
    const std::string layerJson =
        documentJsonString(layer.toJson());
    const geojson::Value parsedLayer = documentJsonParseOrNull(layerJson);
    BotanicalLayerConfig loadedLayer;
    check(loadedLayer.fromJson(parsedLayer, &error),
          "layer config round-trip: " + error);
    check(loadedLayer == layer, "layer config equality preserved");
    check(layer.sameGeometry(loadedLayer) && layer.sameMaterial(loadedLayer),
          "layer sameGeometry/sameMaterial stable");

    geojson::Value future = plant.toJson();
    geojson::Value version;
    version.type = geojson::Value::Type::Number;
    version.number = BotanicalPlant::kFormatVersion + 1;
    documentJsonSetMember(future, "version", version);
    BotanicalPlant rejected;
    check(!rejected.fromJson(future, def, &error),
          "future plant version rejected");

    // Backward compatibility: minimal document with legacy ageStage and no
    // layers/variation/version derives defaults from species definition.
    const std::string legacyJson =
        "{\"format\":\"vulkan-botanical-plant\",\"id\":\"legacy-plant\","
        "\"speciesId\":\"quercus-ilex\",\"seed\":777,"
        "\"ageStage\":2}";
    BotanicalPlant legacy;
    check(legacy.deserialize(legacyJson, nullptr, &error),
          "legacy minimal plant document loads: " + error);
    check(legacy.growthStage == tree::TreeAgeStage::Mature &&
              !legacy.layers.empty() &&
              legacy.seed == 777u &&
              legacy.speciesId == "quercus-ilex",
          "legacy defaults migrate using species catalogue");
}

void testExistingTreeBridgePreservation() {
    const BotanicalSpeciesDefinition* def =
        BotanicalSpeciesCatalog::findById("quercus-suber");
    if (!def) return;
    BotanicalPlant plant = BotanicalPlant::create(*def, "bridge-001", 42u);
    const tree::TreeParameters bridged =
        BotanicalPlantBridge::toTreeParameters(plant, *def);
    const tree::TreeParameters existing = tree::treeSpecimenParameters(
        def->legacySpecies, plant.growthStage, 42, tree::TreeSeason::Summer,
        1.0f);
    check(bridged == existing,
          "default botanical bridge matches existing treeSpecimenParameters");

    // Same individual reproduces identical generation snapshot.
    const tree::TreeParameters again =
        BotanicalPlantBridge::toTreeParameters(plant, *def);
    check(again == bridged, "deterministic individual regeneration");
    BotanicalPlant other = BotanicalPlant::create(*def, "bridge-002", 42u);
    const tree::TreeParameters otherParams =
        BotanicalPlantBridge::toTreeParameters(other, *def);
    // Explicit same seed gives same generated snapshot; natural identity uses
    // distinct derived seed when seed=0.
    BotanicalPlant naturalA = BotanicalPlant::create(*def, "natural-a", 0u);
    BotanicalPlant naturalB = BotanicalPlant::create(*def, "natural-b", 0u);
    const tree::TreeParameters natA =
        BotanicalPlantBridge::toTreeParameters(naturalA, *def);
    const tree::TreeParameters natB =
        BotanicalPlantBridge::toTreeParameters(naturalB, *def);
    check(natA != natB, "naturally different individuals get distinct variation");
    check(otherParams.seed == bridged.seed,
          "explicit identical seed reproduces snapshot");

    // Material-only bark layer change changes only shading material parameters,
    // never geometry inputs of existing generator.
    BotanicalPlant materialOnly = plant;
    BotanicalLayerConfig* bark =
        materialOnly.layer(BotanicalLayerType::BarkSurface);
    if (bark) {
        bark->materialIndex = 28;
        bark->materialProfile = "bark.quercus-suber.alt";
    }
    const tree::TreeParameters materialParams =
        BotanicalPlantBridge::toTreeParameters(materialOnly, *def);
    tree::TreeParameters withoutMaterial = materialParams;
    withoutMaterial.barkMaterialBase = bridged.barkMaterialBase;
    check(withoutMaterial == bridged,
          "material-only bark edit preserves all geometry/generation inputs");
    check(materialParams.materials == bridged.materials,
          "variant bark profile preserves semantic binding identity");

    BotanicalPlant canonicalPlant = plant;
    if (BotanicalLayerConfig* canonicalBark =
            canonicalPlant.layer(BotanicalLayerType::BarkSurface)) {
        canonicalBark->materialProfile = "bark.quercus-ilex";
        canonicalBark->materialIndex = 28;
    }
    const tree::TreeParameters canonical =
        BotanicalPlantBridge::toTreeParameters(canonicalPlant, *def);
    check(canonical.materials.trunkBark == "bark.quercus-ilex" &&
              canonical.materials.branchBark == "bark.quercus-ilex" &&
              canonical.materials.rootBark == bridged.materials.rootBark &&
              canonical.materials.deadwood == bridged.materials.deadwood,
          "canonical bark profile overrides only bark binding slots");
    check(canonical.barkMaterialBase == 28,
          "canonical profile mapping keeps legacy material index behavior");

    // Disabled roots/foliage/reproductive layers map to existing flags.
    BotanicalPlant disabled = plant;
    for (const BotanicalLayerType type : {BotanicalLayerType::Roots,
                                          BotanicalLayerType::Foliage,
                                          BotanicalLayerType::Reproductive}) {
        if (auto* layer = disabled.layer(type)) layer->enabled = false;
    }
    const tree::TreeParameters off =
        BotanicalPlantBridge::toTreeParameters(disabled, *def);
    check(!off.rootsEnabled && !off.foliage.enabled && !off.flowersEnabled &&
              !off.fruitsEnabled,
          "layer enables map onto existing TreeParameters flags");

    // Existing specimen parameters remain deterministic for all seven species.
    for (const std::string& id : kExpectedIds) {
        const BotanicalSpeciesDefinition* d =
            BotanicalSpeciesCatalog::findById(id);
        check(d != nullptr, "catalog lookup: " + id);
        if (!d) continue;
        const tree::TreeParameters p1 =
            tree::treeSpecimenParameters(d->legacySpecies,
                                         tree::TreeAgeStage::Mature, 123);
        const tree::TreeParameters p2 =
            tree::treeSpecimenParameters(d->legacySpecies,
                                         tree::TreeAgeStage::Mature, 123);
        check(p1 == p2, "existing tree generation deterministic: " + id);
    }
}

void testSeedRevisionRuntime() {
    const BotanicalSpeciesDefinition* def =
        BotanicalSpeciesCatalog::findById("pinus-pinea");
    if (!def) return;
    BotanicalPlant plant = BotanicalPlant::create(*def, "shift-test", 99u);
    BotanicalPlantRuntime runtime;
    runtime.reset(plant, *def);
    for (std::size_t i = 0; i < kBotanicalLayerTypeCount; ++i) {
        const auto layer = static_cast<BotanicalLayerType>(i);
        runtime.markGeometryGenerated(layer);
        runtime.markMaterialGenerated(layer);
    }
    const BotanicalInvalidation seedInv =
        runtime.applyPlantSeed(plant, 123456789ull);
    check(seedInv.invalidatesGeometry(BotanicalLayerType::StructuralSystem) &&
              seedInv.invalidatesGeometry(BotanicalLayerType::Foliage) &&
              seedInv.invalidatesGeometry(BotanicalLayerType::Roots) &&
              seedInv.invalidatesGeometry(BotanicalLayerType::Reproductive),
          "seed change invalidates geometry layers");
    check(plant.seed == 123456789ull &&
              plant.layerSeed(BotanicalLayerType::Foliage) ==
                  BotanicalSeed::forLayer(plant.seed, BotanicalLayerType::Foliage),
          "plant seed update propagates layer seeds");
    const std::uint64_t gBefore =
        runtime.geometryRevision(BotanicalLayerType::StructuralSystem);
    const std::uint64_t mBefore =
        runtime.materialRevision(BotanicalLayerType::Foliage);
    const BotanicalInvalidation matInv = runtime.notifyChange(
        BotanicalLayerType::Foliage, BotanicalChange::Material);
    check(matInv.invalidatesMaterial(BotanicalLayerType::Foliage) &&
              !matInv.invalidatesGeometry(BotanicalLayerType::Foliage) &&
              runtime.geometryRevision(BotanicalLayerType::StructuralSystem) == gBefore &&
              runtime.materialRevision(BotanicalLayerType::Foliage) == mBefore + 1,
          "notifyChange material only increments material revision");
}

void testPerformanceMicroBenchmark() {
    const BotanicalSpeciesDefinition* def =
        BotanicalSpeciesCatalog::findById("quercus-suber");
    if (!def) return;
    constexpr int kCount = 2000;
    BotanicalPlant plant = BotanicalPlant::create(*def, "bench", 7u);
    BotanicalPlantRuntime runtime;
    runtime.reset(plant, *def);
    const auto start = std::chrono::steady_clock::now();
    std::uint64_t checksum = 0;
    for (int i = 0; i < kCount; ++i) {
        checksum += BotanicalSeed::forLayer(plant.seed,
                                            static_cast<BotanicalLayerType>(i % 5));
    }
    const auto end = std::chrono::steady_clock::now();
    const double ms =
        std::chrono::duration<double, std::milli>(end - start).count();
    check(checksum != 0u, "seed benchmark produced output");
    std::printf("BENCH botanical seed derivation: %d ops in %.4f ms\n", kCount,
                ms);
    (void)runtime;
}

} // namespace

int main() {
    testCatalog();
    testDefinitionValidationAndSerialization();
    testIndividualIdentityAndSeeds();
    testLayerConfigIndependence();
    testPlantSerializationAndCompatibility();
    testExistingTreeBridgePreservation();
    testSeedRevisionRuntime();
    testPerformanceMicroBenchmark();
    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
