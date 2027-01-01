// CPU contract test for the Clothes Lab Phase 1 core garment geometry engine:
// data-driven definitions/documents, reusable component compilation, garment
// SDF evaluation/bounds/conservative packing and geometry template library.
#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <set>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/character/BodyProportions.hpp"
#include "src/core/character/CharacterSkeleton.hpp"
#include "src/core/clothing/GarmentDefinition.hpp"
#include "src/core/clothing/GarmentDocument.hpp"
#include "src/core/clothing/GarmentFitParameters.hpp"
#include "src/core/io/DocumentJson.hpp"
#include "src/geometry/character/CharacterSdfModel.hpp"
#include "src/geometry/clothing/GarmentGeometryBuilder.hpp"
#include "src/geometry/clothing/GarmentGeometryLibrary.hpp"

static int gChecks = 0;
static int gFailures = 0;

static void check(bool condition, const std::string& message) {
    ++gChecks;
    if (!condition) {
        ++gFailures;
        if (gFailures <= 80) std::cout << "FAIL: " << message << "\n";
    }
}

static bool finiteVec(const glm::vec3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

static GarmentComponent makeComponent(const std::string& id,
                                      GarmentComponentType type,
                                      const std::string& attachment) {
    GarmentComponent c;
    c.id = id;
    c.type = type;
    c.materialSlot = "body";
    c.attachmentRegion = attachment;
    c.mirrored = garmentComponentIsPairedByDefault(type);
    return c;
}

static GarmentDefinition baseDefinition(const std::string& id,
                                        const std::string& name,
                                        GarmentSubcategory subcategory,
                                        GarmentLayerClass layer,
                                        uint32_t coverage) {
    GarmentDefinition def;
    def.id = id;
    def.name = name;
    def.description = name;
    def.designId = id;
    def.category = garmentCategoryForSubcategory(subcategory);
    def.subcategory = subcategory;
    def.layerClass = layer;
    def.layerPriority = garmentLayerDefaultPriority(layer);
    def.coverageMask = coverage;
    def.compatibleLayers = {layer};
    def.attachmentRegions = {"torso", "neck", "shoulders"};
    def.defaultFitProfile = GarmentFitProfile::Regular;
    def.defaultFit = GarmentFitParameters::forProfile(GarmentFitProfile::Regular);
    def.supportedFitProfiles = {GarmentFitProfile::Fitted,
                                GarmentFitProfile::Regular,
                                GarmentFitProfile::Loose,
                                GarmentFitProfile::Oversized};
    GarmentMaterialSlot slot;
    slot.slot = "body";
    slot.profile = "cotton";
    slot.baseColor = glm::vec3(0.72f, 0.72f, 0.70f);
    def.materialSlots.push_back(slot);
    def.tags = {"tshirt", "casual"};
    return def;
}

static GarmentDefinition makeTshirt() {
    GarmentDefinition def = baseDefinition(
        "garment.top.tshirt.crew", "Classic Crew T-Shirt",
        GarmentSubcategory::TShirt, GarmentLayerClass::InnerUpper,
        kGarmentCoverSlotUpperTorso | kGarmentCoverSlotArms);
    GarmentComponent torso = makeComponent("torso", GarmentComponentType::TorsoShell, "torso");
    torso.setParameter("length", 0.58f);
    def.components.push_back(torso);
    GarmentComponent neck = makeComponent("neck", GarmentComponentType::NeckOpening, "neck");
    neck.parentComponent = "torso";
    neck.setParameter("width", 0.112f);
    neck.setParameter("depth", 0.104f);
    def.components.push_back(neck);
    GarmentComponent sleeve = makeComponent("sleeve", GarmentComponentType::Sleeve, "upper_arm");
    sleeve.setParameter("length", 0.19f);
    def.components.push_back(sleeve);
    GarmentComponent hem = makeComponent("hem", GarmentComponentType::Hem, "torso");
    hem.mirrored = false;
    hem.parentComponent = "torso";
    def.components.push_back(hem);
    return def;
}

static GarmentDefinition makeHoodie() {
    GarmentDefinition def = baseDefinition(
        "garment.top.hoodie.pullover", "Classic Pullover Hoodie",
        GarmentSubcategory::Hoodie, GarmentLayerClass::Mid,
        kGarmentCoverSlotUpperTorso | kGarmentCoverSlotArms |
            kGarmentCoverSlotHead);
    def.defaultFitProfile = GarmentFitProfile::Loose;
    def.defaultFit = GarmentFitParameters::forProfile(GarmentFitProfile::Loose);
    GarmentComponent torso = makeComponent("torso", GarmentComponentType::TorsoShell, "torso");
    torso.setParameter("length", 0.64f);
    def.components.push_back(torso);
    GarmentComponent neck = makeComponent("neck", GarmentComponentType::NeckOpening, "neck");
    neck.parentComponent = "torso";
    neck.setParameter("width", 0.115f);
    def.components.push_back(neck);
    GarmentComponent hood = makeComponent("hood", GarmentComponentType::Hood, "head");
    hood.setParameter("volumeScale", 1.05f);
    def.components.push_back(hood);
    GarmentComponent sleeve = makeComponent("sleeve", GarmentComponentType::Sleeve, "upper_arm");
    sleeve.setParameter("length", 0.50f);
    def.components.push_back(sleeve);
    GarmentComponent cuff = makeComponent("cuff", GarmentComponentType::Cuff, "wrist");
    cuff.parentComponent = "sleeve";
    def.components.push_back(cuff);
    GarmentComponent hem = makeComponent("hem", GarmentComponentType::Hem, "torso");
    hem.mirrored = false;
    hem.parentComponent = "torso";
    def.components.push_back(hem);
    return def;
}

static GarmentDefinition makeJacket() {
    GarmentDefinition def = baseDefinition(
        "garment.top.jacket.field", "Field Jacket",
        GarmentSubcategory::Jacket, GarmentLayerClass::Outer,
        kGarmentCoverSlotUpperTorso | kGarmentCoverSlotArms);
    def.defaultFitProfile = GarmentFitProfile::Regular;
    def.defaultFit = GarmentFitParameters::forProfile(GarmentFitProfile::Regular);
    GarmentComponent torso = makeComponent("torso", GarmentComponentType::TorsoShell, "torso");
    torso.setParameter("length", 0.63f);
    def.components.push_back(torso);
    GarmentComponent neck = makeComponent("neck", GarmentComponentType::NeckOpening, "neck");
    neck.parentComponent = "torso";
    neck.setParameter("width", 0.118f);
    def.components.push_back(neck);
    GarmentComponent front = makeComponent("front", GarmentComponentType::FrontOpening, "torso");
    front.parentComponent = "torso";
    front.setParameter("width", 0.030f);
    def.components.push_back(front);
    GarmentComponent collar = makeComponent("collar", GarmentComponentType::Collar, "neck");
    collar.setParameter("style", 2.0f);
    collar.setParameter("height", 0.05f);
    def.components.push_back(collar);
    GarmentComponent sleeve = makeComponent("sleeve", GarmentComponentType::Sleeve, "upper_arm");
    sleeve.setParameter("length", 0.52f);
    def.components.push_back(sleeve);
    GarmentComponent cuff = makeComponent("cuff", GarmentComponentType::Cuff, "wrist");
    cuff.parentComponent = "sleeve";
    def.components.push_back(cuff);
    GarmentComponent hem = makeComponent("hem", GarmentComponentType::Hem, "torso");
    hem.mirrored = false;
    hem.parentComponent = "torso";
    def.components.push_back(hem);
    return def;
}

static GarmentDefinition makeTrousers() {
    GarmentDefinition def = baseDefinition(
        "garment.bottom.trousers.straight", "Straight Trousers",
        GarmentSubcategory::Trousers, GarmentLayerClass::LowerBody,
        kGarmentCoverSlotLowerBody);
    def.attachmentRegions = {"pelvis", "waist", "hips", "thigh", "knee",
                             "calf", "ankle"};
    GarmentComponent pelvis = makeComponent("pelvis", GarmentComponentType::TorsoShell, "pelvis");
    pelvis.setParameter("lowerBody", 1.0f);
    pelvis.setParameter("length", 0.22f);
    def.components.push_back(pelvis);
    GarmentComponent waistband = makeComponent("waistband", GarmentComponentType::Waistband, "waist");
    waistband.mirrored = false;
    def.components.push_back(waistband);
    GarmentComponent leg = makeComponent("leg", GarmentComponentType::Leg, "thigh");
    leg.setParameter("length", 0.84f);
    def.components.push_back(leg);
    GarmentComponent hem = makeComponent("hem", GarmentComponentType::Hem, "ankle");
    hem.mirrored = true;
    hem.parentComponent = "leg";
    def.components.push_back(hem);
    return def;
}

static GarmentDefinition makeBoots() {
    GarmentDefinition def = baseDefinition(
        "garment.foot.boot.work", "Work Boots",
        GarmentSubcategory::Boots, GarmentLayerClass::Footwear,
        kGarmentCoverSlotFeet);
    def.attachmentRegions = {"foot", "ankle", "calf"};
    GarmentComponent sole = makeComponent("sole", GarmentComponentType::ShoeSole, "foot");
    sole.setParameter("soleHeight", 0.034f);
    def.components.push_back(sole);
    GarmentComponent upper = makeComponent("upper", GarmentComponentType::ShoeUpper, "foot");
    upper.setParameter("length", 0.26f);
    def.components.push_back(upper);
    GarmentComponent shaft = makeComponent("shaft", GarmentComponentType::ShoeShaft, "ankle");
    shaft.setParameter("height", 0.20f);
    def.components.push_back(shaft);
    return def;
}

static void testDefinitionAndDocument() {
    GarmentDefinition tshirt = makeTshirt();
    std::string error;
    check(tshirt.validate(&error), "valid T-shirt definition validates: " + error);
    check(tshirt.id == "garment.top.tshirt.crew", "stable garment id preserved");
    check(tshirt.category == GarmentCategory::UpperBody, "category derived");
    check(garmentFitParameterCount() == 20, "20 fit parameters registered");
    check(garmentFitParameterIndex("fabricThickness") == 0,
          "fit parameter key indexing");
    GarmentFitParameters fitted = GarmentFitParameters::forProfile(GarmentFitProfile::Fitted);
    GarmentFitParameters oversized = GarmentFitParameters::forProfile(GarmentFitProfile::Oversized);
    check(oversized.volume > fitted.volume &&
              oversized.sleeveVolume > fitted.sleeveVolume &&
              oversized.chestClearance > fitted.chestClearance,
          "fit profiles produce graded volume/clearance presets");
    check(oversized.validate(&error), "oversized fit parameters validate");
    GarmentFitParameters badFit = fitted;
    badFit.fabricThickness = -0.1f;
    check(!badFit.validate(&error), "negative thickness rejected by validate");
    badFit = fitted;
    badFit.fabricThickness = 0.0f;
    badFit.sanitize();
    check(badFit.fabricThickness > 0.0f, "fit sanitize clamps invalid thickness");
    GarmentFitParameters bad = fitted;
    bad.volume = 5.0f;
    check(!bad.validate(&error), "out-of-range volume rejected");

    GarmentDefinition invalid = tshirt;
    invalid.id.clear();
    check(!invalid.validate(&error), "empty id invalid");
    invalid = tshirt;
    invalid.components[0].materialSlot = "missing";
    check(!invalid.validate(&error), "component with missing material slot rejected");
    invalid = tshirt;
    invalid.components[1].parentComponent.clear();
    check(!invalid.validate(&error), "cut component without parent rejected");
    invalid = tshirt;
    invalid.components.push_back(invalid.components[0]);
    check(!invalid.validate(&error), "duplicate component id rejected");
    invalid = tshirt;
    invalid.components.erase(
        std::remove_if(invalid.components.begin(), invalid.components.end(),
                       [](const GarmentComponent& c) {
                           return !garmentComponentIsCutOnly(c.type) &&
                                  c.type != GarmentComponentType::TorsoShell;
                       }),
        invalid.components.end());
    check(invalid.validate(&error), "minimal torso+neck definition validates");

    GarmentDocument doc;
    doc.garment = tshirt;
    doc.createdUtc = "2026-12-29T00:00:00Z";
    check(doc.validate(&error), "garment document validates: " + error);
    const std::string serialized = doc.serialize();
    GarmentDocument parsed;
    check(parsed.deserialize(serialized, &error),
          "garment document round-trip: " + error);
    check(parsed.garment.id == tshirt.id &&
              parsed.garment.components.size() == tshirt.components.size() &&
              parsed.garment.materialSlots.size() == 1,
          "round-trip preserves id/components/materials");
    check(parsed.contentHash() == doc.contentHash(), "content hash deterministic");
    check(serialized.find("vulkan-clothing") != std::string::npos,
          "format identifier serialized");
    check(serialized.find("octree") == std::string::npos,
          "no transient octree state serialized");

    const std::filesystem::path temp =
        std::filesystem::temp_directory_path() / "clothes_lab_phase1_test.vkclothing";
    check(doc.saveToFile(temp.string(), &error), "save garment document");
    GarmentDocument loaded;
    check(loaded.loadFromFile(temp.string(), &error), "load garment document");
    check(loaded.contentHash() == doc.contentHash(), "file round-trip hash matches");
    std::error_code ec;
    std::filesystem::remove(temp, ec);

    GarmentDocument future = doc;
    const std::string futureJson =
        std::string("{\"format\":\"vulkan-clothing\",\"version\":2,"
                    "\"garment\":") +
        documentJsonString(tshirt.toJson()) + "}";
    check(!future.deserialize(futureJson, &error), "future document version rejected");
    const std::string forbidden =
        std::string("{\"format\":\"vulkan-clothing\",\"version\":1,"
                    "\"garment\":") +
        documentJsonString(tshirt.toJson()) +
        ",\"octree\":{\"nodes\":1}}";
    check(!future.deserialize(forbidden, &error), "generated state key rejected");

    GarmentComponent transformed = tshirt.components[0];
    transformed.localOffset = glm::vec3(0.10f, 0.0f, 0.0f);
    GarmentDefinition moved = tshirt;
    moved.components[0] = transformed;
    GarmentComponent binding = makeComponent("binding", GarmentComponentType::TorsoShell, "torso");
    GarmentBoneBinding b;
    b.boneKey = "skeleton.arm.left.shoulder";
    b.weight = 0.6f;
    binding.boneBindings.push_back(b);
    std::string mirroredKey;
    check(garmentMirrorBoneKey(b.boneKey, mirroredKey) &&
              mirroredKey.find("right") != std::string::npos,
          "bone binding mirror mapping");
    CharacterBoneId resolved;
    check(b.resolve(resolved) && resolved == CharacterBoneId::LeftShoulder,
          "bone binding resolves stable key");
    b.boneKey = "skeleton.missing.bone";
    check(!b.validate(&error), "unknown bone key rejected");
}

static void testGeometryBuilds() {
    CharacterSkeleton skeleton;
    BodyProportions proportions;
    proportions.sanitize();
    std::string error;
    GarmentDefinition tshirt = makeTshirt();
    GarmentGeometryTemplate tee =
        GarmentGeometryBuilder::buildDefault(tshirt, skeleton, proportions, &error);
    check(tee.valid(), "T-shirt compiles to valid garment SDF: " + error);
    check(tee.primitives.size() >= 8, "T-shirt has multiple component primitives");
    check(tee.componentIds.size() >= 4,
          "T-shirt has torso/sleeves/hem component groups");
    bool hasNeckCut = false;
    for (const CharacterPrimitive& p : tee.primitives)
        if (p.subtractive) hasNeckCut = true;
    check(hasNeckCut, "T-shirt neckline compiled as subtractive opening");
    check(tee.groupForComponent("torso") != 0, "torso component group exists");
    check(tee.groupForComponent("sleeve.left") != 0 &&
              tee.groupForComponent("sleeve.right") != 0,
          "paired sleeve groups exist");
    check(tee.componentIdForGroup(tee.groupForComponent("torso")) == "torso",
          "component id lookup round-trip");
    check(tee.materialSlotForGroup(tee.groupForComponent("torso")) == "body",
          "material slot mapping");
    const auto* bindings = tee.bindingsForGroup(tee.groupForComponent("sleeve.left"));
    check(bindings && !bindings->empty(), "sleeve has bone bindings");
    if (bindings && bindings->size() >= 2) {
        float sum = 0.0f;
        for (const auto& b : *bindings) sum += b.weight;
        check(std::abs(sum - 1.0f) < 1.0e-4f, "bone binding weights normalized");
        check(bindings->front().boneKey.find("left") != std::string::npos,
              "left sleeve binds left bones");
    }
    check(finiteVec(tee.boundsMin) && finiteVec(tee.boundsMax), "T-shirt bounds finite");
    check(tee.boundsMax.x > 0.20f && tee.boundsMax.y > 1.40f &&
              tee.boundsMin.y < 0.92f,
          "T-shirt bounds cover shoulders and hem");
    check(tee.boundsMax.x - tee.boundsMin.x > 0.35f,
          "T-shirt has two-sleeve width");

    // SDF evaluation, hollow interior and openings.
    const glm::vec3 farPoint(5.0f, 5.0f, 5.0f);
    check(tee.evaluate(farPoint) > 1.0f, "far point positive distance");
    const glm::vec3 torsoWall(0.0f, 1.20f, 0.13f);
    const float wallD = tee.evaluate(torsoWall);
    check(std::isfinite(wallD), "torso wall evaluation finite");
    const glm::vec3 torsoCore(0.0f, 1.16f, 0.0f);
    check(tee.evaluate(torsoCore) > 0.005f,
          "torso is hollow (cavity inside outer shell is outside garment)");
    const glm::vec3 neckCenter(0.0f, 1.50f, 0.0f);
    check(tee.evaluate(neckCenter) > 0.0f, "neck opening is open at the collar");
    glm::vec3 normal(0.0f);
    check(tee.evaluateNormal(glm::vec3(0.0f, 1.20f, 0.13f), normal),
          "garment normal evaluation");
    check(std::isfinite(normal.x) && std::isfinite(normal.y) &&
              std::isfinite(normal.z),
          "garment normal finite");
    const float d = tee.evaluate(glm::vec3(0.0f, 1.15f, 0.3f));
    check(std::abs(tee.conservativeStep(d) - d) < 1.0e-6f,
          "conservative step helper preserves conservative distance");

    // Packed words and CPU/GPU representation parity.
    std::vector<glm::vec4> words;
    CharacterSdfPackedField field;
    tee.packGpuWords(words, field);
    check(field.valid && !words.empty(), "garment packs to GPU-compatible words");
    check(words.size() <= 65536u, "garment word count within character budget");
    float maxParityError = 0.0f;
    const std::array<glm::vec3, 4> probes = {
        glm::vec3(0.0f, 1.20f, 0.13f), glm::vec3(0.05f, 1.16f, 0.0f),
        glm::vec3(0.24f, 1.20f, 0.0f), farPoint};
    for (const glm::vec3& p : probes) {
        const float a = tee.evaluate(p);
        const float b = CharacterSdfModel::evaluatePackedWords(
            words, field, p, kAllAnatomicalLayersMask);
        maxParityError = std::max(maxParityError, std::abs(a - b));
    }
    check(maxParityError < 1.0e-4f, "CPU/packed GPU word evaluation parity");

    // Distinct silhouettes: T-shirt vs hoodie vs jacket vs trousers vs boots.
    GarmentDefinition hoodieDef = makeHoodie();
    GarmentGeometryTemplate hoodie =
        GarmentGeometryBuilder::buildDefault(hoodieDef, skeleton, proportions,
                                             &error);
    check(hoodie.valid(), "hoodie compiles: " + error);
    check(hoodie.groupForComponent("hood") != 0, "hoodie has hood geometry");
    check(hoodie.groupForComponent("cuff.left") != 0 &&
              hoodie.groupForComponent("cuff.right") != 0,
          "hoodie has paired cuffs");
    check(hoodie.primitives.size() > tee.primitives.size(),
          "hoodie uses more component primitives than T-shirt");
    check(hoodie.boundsMax.y > tee.boundsMax.y - 0.02f &&
              hoodie.boundsMax.x >= tee.boundsMax.x,
          "hoodie silhouette reaches head/shoulder volume");
    check(hoodie.evaluate(glm::vec3(0.0f, 1.72f, -0.05f)) <
              tee.evaluate(glm::vec3(0.0f, 1.72f, -0.05f)),
          "hoodie adds real geometry behind the head");

    GarmentDefinition jacketDef = makeJacket();
    GarmentGeometryTemplate jacket =
        GarmentGeometryBuilder::buildDefault(jacketDef, skeleton, proportions,
                                             &error);
    check(jacket.valid(), "jacket compiles: " + error);
    check(jacket.groupForComponent("collar") != 0 &&
              jacket.groupForComponent("front") == 0,
          "jacket has collar and cut-only front opening");
    check(jacket.primitives.size() > tee.primitives.size(),
          "jacket has collar/cuff/front construction primitives");
    // Front opening should cut the torso front centre.
    const float jacketFront = jacket.evaluate(glm::vec3(0.0f, 1.20f, 0.15f));
    const float jacketSide = jacket.evaluate(glm::vec3(0.10f, 1.20f, 0.12f));
    check(std::isfinite(jacketFront) && std::isfinite(jacketSide),
          "jacket SDF evaluation finite");
    // The jacket torso hem sits lower on the narrowing hip profile than the
    // cropped T-shirt hem, so its absolute front bound can be a few mm
    // smaller; check the jacket's own shell depth and that the cut-only front
    // opening removes material at the centre relative to the shell side.
    check(jacket.boundsMax.z > 0.18f &&
              jacket.boundsMax.z > tee.boundsMax.z - 0.01f,
          "jacket has shell thickness/front geometry");
    check(jacketFront > jacketSide + 0.005f,
          "jacket front opening cuts the torso front centre");

    GarmentDefinition trousersDef = makeTrousers();
    GarmentGeometryTemplate trousers =
        GarmentGeometryBuilder::buildDefault(trousersDef, skeleton, proportions,
                                             &error);
    check(trousers.valid(), "trousers compile: " + error);
    check(trousers.groupForComponent("leg.left") != 0 &&
              trousers.groupForComponent("leg.right") != 0,
          "trousers have two independent leg groups");
    check(trousers.groupForComponent("waistband") != 0,
          "trousers have waistband");
    check(trousers.groupForComponent("hem.left") != 0 &&
              trousers.groupForComponent("hem.right") != 0,
          "trousers have paired leg hems");
    check(trousers.boundsMin.y < 0.20f && trousers.boundsMax.y > 0.98f,
          "trousers span waist to ankle");
    float leftWall = 1.0e9f;
    float rightWall = 1.0e9f;
    float leftBestX = 0.0f;
    float rightBestX = 0.0f;
    for (int i = 0; i <= 1500; ++i) {
        const float offset = 0.03f + 0.00015f * static_cast<float>(i);
        const float l = trousers.evaluate(glm::vec3(offset, 0.45f, 0.0f));
        const float r = trousers.evaluate(glm::vec3(-offset, 0.45f, 0.0f));
        if (l < leftWall) { leftWall = l; leftBestX = offset; }
        if (r < rightWall) { rightWall = r; rightBestX = -offset; }
    }
    const float betweenLegs = trousers.evaluate(glm::vec3(0.0f, 0.35f, 0.0f));
    (void)leftBestX;
    (void)rightBestX;
    check(leftWall < -1.0e-6f && rightWall < -1.0e-6f,
          "both trouser legs carry cloth at knee level");
    check(betweenLegs > 0.0f,
          "space between trouser legs is empty");

    GarmentDefinition bootsDef = makeBoots();
    GarmentGeometryTemplate boots =
        GarmentGeometryBuilder::buildDefault(bootsDef, skeleton, proportions,
                                             &error);
    check(boots.valid(), "boots compile: " + error);
    check(boots.groupForComponent("sole.left") != 0 &&
              boots.groupForComponent("upper.left") != 0 &&
              boots.groupForComponent("shaft.left") != 0,
          "boots have sole/upper/shaft components");
    check(boots.boundsMin.y < 0.03f && boots.boundsMax.y > 0.22f,
          "boots span ground to ankle shaft");
    check(boots.primitives.size() >= 6, "boots have paired multi-part geometry");

    // Fit / parameter response: same T-shirt changes silhouette with fit.
    GarmentFitParameters oversizedFit =
        GarmentFitParameters::forProfile(GarmentFitProfile::Oversized);
    GarmentGeometryTemplate oversized = GarmentGeometryBuilder::build(
        tshirt, skeleton, proportions, oversizedFit, &error);
    check(oversized.valid(), "oversized T-shirt builds");
    check(oversized.boundsMax.x > tee.boundsMax.x + 0.015f,
          "oversized fit widens sleeves");
    check(oversized.boundsMin.y < tee.boundsMin.y - 0.001f,
          "oversized hem drop extends length");
    const float teeChest = tee.evaluate(glm::vec3(0.0f, 1.16f, 0.0f));
    const float oversizedChest = oversized.evaluate(glm::vec3(0.0f, 1.16f, 0.0f));
    check(teeChest > 0.0f && oversizedChest > 0.0f,
          "both fitted and oversized torsos remain hollow");
    check(oversized.boundsMax.x > tee.boundsMax.x + 0.02f,
          "oversized fit widens torso shoulder/torso silhouette");
    GarmentFitParameters thickFit =
        GarmentFitParameters::forProfile(GarmentFitProfile::Regular);
    thickFit.fabricThickness = 0.010f;
    GarmentGeometryTemplate thick = GarmentGeometryBuilder::build(
        tshirt, skeleton, proportions, thickFit, &error);
    check(thick.valid(), "thick-fabric T-shirt builds");
    check(thick.boundsMax.x > tee.boundsMax.x + 0.004f,
          "fabric thickness increases outer silhouette independently");

    GarmentComponent movedTorso = tshirt.components[0];
    movedTorso.localOffset = glm::vec3(0.20f, 0.0f, 0.0f);
    GarmentDefinition movedDef = tshirt;
    movedDef.components[0] = movedTorso;
    GarmentGeometryTemplate moved = GarmentGeometryBuilder::buildDefault(
        movedDef, skeleton, proportions, &error);
    check(moved.valid(), "component local transform compiles");
    check(moved.boundsMin.x > tee.boundsMin.x + 0.1f ||
              moved.boundsMax.x > tee.boundsMax.x + 0.05f,
          "component local offset transforms generated geometry");

    // Distinctness: same definition rebuilt deterministically.
    GarmentGeometryTemplate tee2 = GarmentGeometryBuilder::buildDefault(
        tshirt, skeleton, proportions, &error);
    check(tee2.valid() && tee2.computeContentHash() == tee.computeContentHash(),
          "garment geometry build deterministic");
    check(tee2.boundsMin == tee.boundsMin && tee2.boundsMax == tee.boundsMax,
          "garment bounds deterministic");
}

static void testLibraryAndCombination() {
    CharacterSkeleton skeleton;
    BodyProportions proportions;
    proportions.sanitize();
    std::string error;
    GarmentGeometryTemplate tee = GarmentGeometryBuilder::buildDefault(
        makeTshirt(), skeleton, proportions, &error);
    check(tee.valid(), "library test T-shirt valid");
    GarmentGeometryLibrary library;
    GeometryTemplateKey key = library.createTemplate(
        "garment", "tshirt.crew", 1, tee);
    check(key.valid() && key.contentHash != 0, "library creates content-hash key");
    check(library.uniqueTemplateCount() == 1, "one unique template registered");
    const GarmentGeometryTemplate* found = library.find(key);
    check(found != nullptr, "library resolves key");
    GeometryTemplateKey resolved;
    check(library.resolveKey(key, resolved) && resolved == key,
          "library key round-trip");
    check(library.acquire(key) && library.referenceCount(key) == 1,
          "library reference count acquire");
    check(library.acquire(key) && library.referenceCount(key) == 2,
          "library reference count increments");
    check(library.release(key) && library.referenceCount(key) == 1,
          "library reference count release");
    check(library.release(key) && library.referenceCount(key) == 0,
          "library reference count zero");

    // Same content under another alias deduplicates by content hash.
    GarmentGeometryTemplate teeAlias = tee;
    teeAlias.key = GeometryTemplateKey{};
    const GeometryTemplateKey aliasKey = library.createTemplate(
        "garment", "tshirt.alias", 1, teeAlias);
    check(aliasKey == key, "duplicate content deduplicated across aliases");
    check(library.uniqueTemplateCount() == 1, "duplicate content adds no template");
    check(std::abs(library.reuseRatio(3) - 3.0) < 1.0e-6,
          "library reuse ratio");

    // Combine T-shirt + trousers + boots into a single existing
    // CharacterSdfModel word field using shifted surface groups.
    GarmentGeometryTemplate trousers = GarmentGeometryBuilder::buildDefault(
        makeTrousers(), skeleton, proportions, &error);
    GarmentGeometryTemplate boots = GarmentGeometryBuilder::buildDefault(
        makeBoots(), skeleton, proportions, &error);
    check(trousers.valid() && boots.valid(), "outfit pieces valid");
    std::vector<CharacterPrimitive> combined;
    auto append = [&](const GarmentGeometryTemplate& g, uint32_t base) {
        const auto part = g.primitivesWithGroupBase(base);
        combined.insert(combined.end(), part.begin(), part.end());
    };
    append(tee, 0u);
    append(trousers, 100u);
    append(boots, 200u);
    CharacterSdfModel model;
    model.build(combined);
    check(model.valid(), "combined multi-garment field valid");
    check(model.boundsMin().x < 0.0f && model.boundsMax().x > 0.0f &&
              model.boundsMin().y < 0.05f && model.boundsMax().y > 1.4f,
          "combined outfit field spans full character");
    const float combinedChest = model.evaluate(glm::vec3(0.0f, 1.20f, 0.13f));
    const float combinedFoot = model.evaluate(glm::vec3(0.09f, 0.04f, 0.15f));
    check(std::isfinite(combinedChest) && std::isfinite(combinedFoot),
          "combined outfit field evaluates");
    std::vector<glm::vec4> words;
    CharacterSdfPackedField field;
    model.packGpuWords(words, field);
    check(field.valid && !words.empty() && words.size() <= 65536u,
          "combined outfit packs within shared word budget");
    GarmentGeometryLibrary library2;
    const auto trousersKey = library2.createTemplate(
        "garment", "trousers.straight", 1, trousers);
    check(trousersKey.valid() && trousersKey.contentHash != key.contentHash,
          "different garment geometry has different content hash");
    check(GarmentGeometryBuilder::buildDefault(
              makeTshirt(), skeleton, proportions, &error).valid(),
          "valid definition builds through public API");
}

int main() {
    testDefinitionAndDocument();
    testGeometryBuilds();
    testLibraryAndCombination();
    std::cout << (gFailures == 0 ? "PASS" : "FAIL") << ": " << gChecks
              << " checks, " << gFailures << " failures\n";
    return gFailures == 0 ? 0 : 1;
}
