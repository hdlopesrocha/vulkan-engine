#pragma once

// Shared CPU test support for Clothes Lab phases: check harness, representative
// garment definitions composed from reusable components and a lightweight
// body-SDF test fixture built from existing CharacterPrimitive records.

#include <algorithm>
#include <cmath>
#include <iostream>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/core/character/CharacterBoneId.hpp"
#include "src/core/character/CharacterSkeleton.hpp"
#include "src/core/clothing/GarmentBodyMeasurements.hpp"
#include "src/core/clothing/GarmentDefinition.hpp"
#include "src/geometry/character/CharacterPrimitive.hpp"
#include "src/geometry/character/CharacterSdfModel.hpp"
#include "src/geometry/clothing/GarmentGeometryBuilder.hpp"

inline int gClothesChecks = 0;
inline int gClothesFailures = 0;

inline void clothesCheck(bool condition, const std::string& message) {
    ++gClothesChecks;
    if (!condition) {
        ++gClothesFailures;
        if (gClothesFailures <= 100)
            std::cout << "FAIL: " << message << "\n";
    }
}

inline GarmentComponent testComponent(const std::string& id,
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

inline GarmentDefinition testBaseDefinition(const std::string& id,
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
    def.tags = {"test", subcategory == GarmentSubcategory::TShirt ? "tshirt"
                                                                  : "garment"};
    return def;
}

inline GarmentDefinition testTshirt() {
    GarmentDefinition def = testBaseDefinition(
        "garment.top.tshirt.crew", "Classic Crew T-Shirt",
        GarmentSubcategory::TShirt, GarmentLayerClass::InnerUpper,
        kGarmentCoverSlotUpperTorso | kGarmentCoverSlotArms);
    GarmentComponent torso = testComponent("torso", GarmentComponentType::TorsoShell, "torso");
    torso.setParameter("length", 0.58f);
    def.components.push_back(torso);
    GarmentComponent neck = testComponent("neck", GarmentComponentType::NeckOpening, "neck");
    neck.parentComponent = "torso";
    neck.setParameter("width", 0.112f);
    neck.setParameter("depth", 0.104f);
    def.components.push_back(neck);
    GarmentComponent sleeve = testComponent("sleeve", GarmentComponentType::Sleeve, "upper_arm");
    sleeve.setParameter("length", 0.19f);
    def.components.push_back(sleeve);
    GarmentComponent hem = testComponent("hem", GarmentComponentType::Hem, "torso");
    hem.mirrored = false;
    hem.parentComponent = "torso";
    def.components.push_back(hem);
    return def;
}

inline GarmentDefinition testLongSleeveShirt() {
    GarmentDefinition def = testBaseDefinition(
        "garment.top.shirt.longsleeve", "Long-Sleeve Shirt",
        GarmentSubcategory::Shirt, GarmentLayerClass::InnerUpper,
        kGarmentCoverSlotUpperTorso | kGarmentCoverSlotArms);
    GarmentComponent torso = testComponent("torso", GarmentComponentType::TorsoShell, "torso");
    torso.setParameter("length", 0.62f);
    def.components.push_back(torso);
    GarmentComponent neck = testComponent("neck", GarmentComponentType::NeckOpening, "neck");
    neck.parentComponent = "torso";
    neck.setParameter("width", 0.112f);
    def.components.push_back(neck);
    GarmentComponent sleeve = testComponent("sleeve", GarmentComponentType::Sleeve, "upper_arm");
    sleeve.setParameter("length", 0.51f);
    def.components.push_back(sleeve);
    GarmentComponent cuff = testComponent("cuff", GarmentComponentType::Cuff, "wrist");
    cuff.parentComponent = "sleeve";
    def.components.push_back(cuff);
    GarmentComponent hem = testComponent("hem", GarmentComponentType::Hem, "torso");
    hem.mirrored = false;
    hem.parentComponent = "torso";
    def.components.push_back(hem);
    return def;
}

inline GarmentDefinition testHoodie() {
    GarmentDefinition def = testBaseDefinition(
        "garment.top.hoodie.pullover", "Classic Pullover Hoodie",
        GarmentSubcategory::Hoodie, GarmentLayerClass::Mid,
        kGarmentCoverSlotUpperTorso | kGarmentCoverSlotArms |
            kGarmentCoverSlotHead);
    def.defaultFitProfile = GarmentFitProfile::Loose;
    def.defaultFit = GarmentFitParameters::forProfile(GarmentFitProfile::Loose);
    def.defaultFit.fabricThickness = 0.0035f;
    GarmentComponent torso = testComponent("torso", GarmentComponentType::TorsoShell, "torso");
    torso.setParameter("length", 0.64f);
    def.components.push_back(torso);
    GarmentComponent neck = testComponent("neck", GarmentComponentType::NeckOpening, "neck");
    neck.parentComponent = "torso";
    neck.setParameter("width", 0.115f);
    def.components.push_back(neck);
    GarmentComponent hood = testComponent("hood", GarmentComponentType::Hood, "head");
    hood.setParameter("volumeScale", 1.05f);
    def.components.push_back(hood);
    GarmentComponent sleeve = testComponent("sleeve", GarmentComponentType::Sleeve, "upper_arm");
    sleeve.setParameter("length", 0.50f);
    def.components.push_back(sleeve);
    GarmentComponent cuff = testComponent("cuff", GarmentComponentType::Cuff, "wrist");
    cuff.parentComponent = "sleeve";
    def.components.push_back(cuff);
    GarmentComponent hem = testComponent("hem", GarmentComponentType::Hem, "torso");
    hem.mirrored = false;
    hem.parentComponent = "torso";
    def.components.push_back(hem);
    return def;
}

inline GarmentDefinition testJacket() {
    GarmentDefinition def = testBaseDefinition(
        "garment.top.jacket.field", "Field Jacket",
        GarmentSubcategory::Jacket, GarmentLayerClass::Outer,
        kGarmentCoverSlotUpperTorso | kGarmentCoverSlotArms);
    def.defaultFit.fabricThickness = 0.0030f;
    GarmentComponent torso = testComponent("torso", GarmentComponentType::TorsoShell, "torso");
    torso.setParameter("length", 0.63f);
    def.components.push_back(torso);
    GarmentComponent neck = testComponent("neck", GarmentComponentType::NeckOpening, "neck");
    neck.parentComponent = "torso";
    neck.setParameter("width", 0.118f);
    def.components.push_back(neck);
    GarmentComponent front = testComponent("front", GarmentComponentType::FrontOpening, "torso");
    front.parentComponent = "torso";
    front.setParameter("width", 0.030f);
    def.components.push_back(front);
    GarmentComponent collar = testComponent("collar", GarmentComponentType::Collar, "neck");
    collar.setParameter("style", 2.0f);
    collar.setParameter("height", 0.05f);
    def.components.push_back(collar);
    GarmentComponent sleeve = testComponent("sleeve", GarmentComponentType::Sleeve, "upper_arm");
    sleeve.setParameter("length", 0.52f);
    def.components.push_back(sleeve);
    GarmentComponent cuff = testComponent("cuff", GarmentComponentType::Cuff, "wrist");
    cuff.parentComponent = "sleeve";
    def.components.push_back(cuff);
    GarmentComponent hem = testComponent("hem", GarmentComponentType::Hem, "torso");
    hem.mirrored = false;
    hem.parentComponent = "torso";
    def.components.push_back(hem);
    return def;
}

inline GarmentDefinition testTrousers() {
    GarmentDefinition def = testBaseDefinition(
        "garment.bottom.trousers.straight", "Straight Trousers",
        GarmentSubcategory::Trousers, GarmentLayerClass::LowerBody,
        kGarmentCoverSlotLowerBody);
    def.attachmentRegions = {"pelvis", "waist", "hips", "thigh", "knee",
                             "calf", "ankle"};
    def.defaultFit.fabricThickness = 0.0022f;
    GarmentComponent pelvis = testComponent("pelvis", GarmentComponentType::TorsoShell, "pelvis");
    pelvis.setParameter("lowerBody", 1.0f);
    pelvis.setParameter("length", 0.22f);
    def.components.push_back(pelvis);
    GarmentComponent waistband = testComponent("waistband", GarmentComponentType::Waistband, "waist");
    waistband.mirrored = false;
    def.components.push_back(waistband);
    GarmentComponent leg = testComponent("leg", GarmentComponentType::Leg, "thigh");
    leg.setParameter("length", 0.84f);
    def.components.push_back(leg);
    GarmentComponent hem = testComponent("hem", GarmentComponentType::Hem, "ankle");
    hem.mirrored = true;
    hem.parentComponent = "leg";
    def.components.push_back(hem);
    return def;
}

inline GarmentDefinition testBoots() {
    GarmentDefinition def = testBaseDefinition(
        "garment.foot.boot.work", "Work Boots",
        GarmentSubcategory::Boots, GarmentLayerClass::Footwear,
        kGarmentCoverSlotFeet);
    def.attachmentRegions = {"foot", "ankle", "calf"};
    def.defaultFit.fabricThickness = 0.0030f;
    GarmentComponent sole = testComponent("sole", GarmentComponentType::ShoeSole, "foot");
    sole.setParameter("soleHeight", 0.034f);
    def.components.push_back(sole);
    GarmentComponent upper = testComponent("upper", GarmentComponentType::ShoeUpper, "foot");
    upper.setParameter("length", 0.26f);
    def.components.push_back(upper);
    GarmentComponent shaft = testComponent("shaft", GarmentComponentType::ShoeShaft, "ankle");
    shaft.setParameter("height", 0.20f);
    def.components.push_back(shaft);
    return def;
}

inline GarmentDefinition testBelt() {
    GarmentDefinition def = testBaseDefinition(
        "garment.acc.belt.classic", "Classic Belt",
        GarmentSubcategory::Belt, GarmentLayerClass::Accessories,
        kGarmentCoverSlotWaist);
    def.attachmentRegions = {"waist", "hips"};
    GarmentComponent band = testComponent("band", GarmentComponentType::BeltBand, "waist");
    band.mirrored = false;
    def.components.push_back(band);
    GarmentComponent buckle = testComponent("buckle", GarmentComponentType::BeltBuckle, "waist");
    buckle.mirrored = false;
    def.components.push_back(buckle);
    return def;
}

inline glm::quat testQuatAlignY(const glm::vec3& direction) {
    const glm::vec3 y(0.0f, 1.0f, 0.0f);
    const glm::vec3 d = glm::normalize(direction);
    const float dot = std::clamp(glm::dot(y, d), -1.0f, 1.0f);
    if (dot > 0.9999f) return glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    if (dot < -0.9999f)
        return glm::angleAxis(3.14159265f, glm::vec3(1.0f, 0.0f, 0.0f));
    return glm::angleAxis(std::acos(dot),
                          glm::normalize(glm::cross(y, d)));
}

inline void addBodyPrimitive(std::vector<CharacterPrimitive>& prims,
                             CharacterPrimitiveKind kind,
                             const glm::vec3& center, const glm::vec3& radii,
                             const glm::quat& rotation = glm::quat(1.0f, 0.0f,
                                                                   0.0f, 0.0f)) {
    CharacterPrimitive p;
    p.kind = kind;
    p.center = center;
    p.rotation = rotation;
    p.radii = radii;
    p.style = CharacterMaterialStyle::Skin;
    p.layer = AnatomicalLayer::SkinDermis;
    p.surfaceGroup = 1u;
    p.region = CharacterRegion::Thorax;
    p.bone = CharacterBoneId::Root;
    p.blendRadius = 0.006f;
    prims.push_back(p);
}

inline void addBodyEllipsoid(std::vector<CharacterPrimitive>& prims,
                             const glm::vec3& center, const glm::vec3& radii) {
    addBodyPrimitive(prims, CharacterPrimitiveKind::Ellipsoid, center, radii);
}

inline void addBodyCapsule(std::vector<CharacterPrimitive>& prims,
                           const glm::vec3& a, const glm::vec3& b, float rA,
                           float rB) {
    const glm::vec3 delta = b - a;
    const float len = glm::length(delta);
    if (len < 1.0e-5f) return;
    addBodyPrimitive(prims, CharacterPrimitiveKind::TaperedCapsule,
                     0.5f * (a + b),
                     glm::vec3(rA, rB, std::max(0.01f, len * 0.5f)),
                     testQuatAlignY(delta));
}

inline CharacterSdfModel buildTestBodyModel(
    const GarmentBodyMeasurements& m) {
    std::vector<CharacterPrimitive> prims;
    // Body ellipsoid follows the calibrated anatomical torso envelope used
    // by the garment builder (soft-tissue/pectoral padding on top of the
    // proportional base) so fitted/regular clearances stay positive while a
    // zero-clearance garment genuinely penetrates.
    addBodyEllipsoid(prims, m.chest,
                     glm::vec3(m.chestWidth * 0.5f + 0.014f, 0.19f,
                               m.chestDepth * 0.5f + 0.030f));
    addBodyEllipsoid(prims, glm::vec3(0.0f, m.waistY(), 0.0f),
                     glm::vec3(m.waistWidth * 0.5f, 0.13f,
                               m.waistDepth * 0.5f));
    addBodyEllipsoid(prims, m.pelvis,
                     glm::vec3(m.hipWidth * 0.5f, 0.12f,
                               m.hipDepth * 0.5f));
    addBodyCapsule(prims, glm::vec3(0.0f, m.neck.y - 0.03f, 0.0f),
                   glm::vec3(0.0f, m.head.y + 0.04f, 0.0f), 0.05f, 0.055f);
    addBodyEllipsoid(prims, glm::vec3(0.0f, m.head.y + 0.06f, 0.0f),
                     glm::vec3(0.09f, 0.115f, 0.095f));
    for (int s = 0; s < 2; ++s) {
        // Slim arm capsules leave a clear armpit gap beside the calibrated
        // chest envelope (the fixture has vertical arm segments, so generous
        // radii would bridge chest and arm into one merged body lobe).
        addBodyCapsule(prims, m.shoulder[s], m.elbow[s], 0.036f, 0.030f);
        addBodyCapsule(prims, m.elbow[s], m.wrist[s], 0.030f, 0.024f);
        addBodyCapsule(prims, m.hip[s], m.knee[s], 0.076f, 0.055f);
        addBodyCapsule(prims, m.knee[s], m.ankle[s], 0.055f, 0.038f);
        addBodyEllipsoid(
            prims,
            glm::vec3(m.ankle[s].x, std::max(0.02f, m.ankle[s].y - 0.045f),
                      m.ankle[s].z + m.footLength[s] * 0.22f),
            glm::vec3(m.footWidth[s] * 0.5f * 0.82f, 0.036f,
                      m.footLength[s] * 0.5f * 0.82f));
    }
    CharacterSdfModel model;
    model.build(prims, 1.0f);
    return model;
}
