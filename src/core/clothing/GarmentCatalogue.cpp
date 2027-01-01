#include "src/core/clothing/GarmentCatalogue.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <set>

#include <glm/glm.hpp>

#include "src/core/io/DocumentJson.hpp"

namespace {

std::string lower(std::string text) {
    for (char& c : text)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return text;
}

bool containsCaseInsensitive(const std::string& haystack,
                             const std::string& needle) {
    if (needle.empty()) return true;
    return lower(haystack).find(lower(needle)) != std::string::npos;
}

GarmentMaterialSlot makeSlot(const std::string& slot,
                             const std::string& profile,
                             const glm::vec3& color,
                             const std::string& pattern = "solid") {
    GarmentMaterialSlot out;
    out.slot = slot;
    out.profile = profile;
    out.baseColor = color;
    out.pattern = pattern;
    return out;
}

GarmentDefinition baseDefinition(const std::string& id, const std::string& name,
                                 GarmentSubcategory subcategory,
                                 GarmentLayerClass layer, uint32_t coverage,
                                 const std::string& description,
                                 const std::string& designId,
                                 GarmentFitProfile defaultFit,
                                 float thickness, const std::string& profile,
                                 const glm::vec3& color) {
    GarmentDefinition def;
    def.id = id;
    def.name = name;
    def.description = description;
    def.designId = designId;
    def.category = garmentCategoryForSubcategory(subcategory);
    def.subcategory = subcategory;
    def.layerClass = layer;
    def.layerPriority = garmentLayerDefaultPriority(layer);
    def.coverageMask = coverage;
    def.compatibleLayers = {layer};
    def.defaultFitProfile = defaultFit;
    def.defaultFit = GarmentFitParameters::forProfile(defaultFit);
    def.defaultFit.fabricThickness = thickness;
    def.defaultFit.sanitize();
    def.supportedFitProfiles = {GarmentFitProfile::Fitted,
                                GarmentFitProfile::Regular,
                                GarmentFitProfile::Loose,
                                GarmentFitProfile::Oversized};
    switch (def.category) {
        case GarmentCategory::UpperBody:
            def.attachmentRegions = {"torso", "neck", "shoulders", "upper_arm",
                                     "forearm", "wrist"};
            break;
        case GarmentCategory::LowerBody:
            def.attachmentRegions = {"pelvis", "waist", "hips", "thigh", "knee",
                                     "calf", "ankle"};
            break;
        case GarmentCategory::Footwear:
            def.attachmentRegions = {"foot", "ankle"};
            break;
        case GarmentCategory::Accessories:
            def.attachmentRegions = {"head", "neck", "waist", "hand", "wrist"};
            break;
        case GarmentCategory::Count:
            break;
    }
    def.materialSlots.push_back(makeSlot("body", profile, color));
    def.tags = {garmentSubcategoryKey(subcategory), designId};
    return def;
}

GarmentComponent& addComponent(GarmentDefinition& def, const std::string& id,
                               GarmentComponentType type,
                               const std::string& attachment,
                               bool mirrored,
                               const std::string& materialSlot = "body") {
    GarmentComponent component;
    component.id = id;
    component.type = type;
    component.materialSlot = materialSlot;
    component.attachmentRegion = attachment;
    component.mirrored = mirrored;
    def.components.push_back(component);
    return def.components.back();
}

void addTorso(GarmentDefinition& def, const std::string& id, float length,
              float widthScale = 1.0f, float depthScale = 1.0f,
              bool lowerBody = false, const std::string& mat = "body") {
    GarmentComponent& c = addComponent(
        def, id, GarmentComponentType::TorsoShell,
        lowerBody ? "pelvis" : "torso", false, mat);
    c.mirrored = false;
    c.setParameter("length", length);
    c.setParameter("widthScale", widthScale);
    c.setParameter("depthScale", depthScale);
    if (lowerBody) c.setParameter("lowerBody", 1.0f);
}

void addNeck(GarmentDefinition& def, float width = 0.112f,
             float depth = 0.104f, float frontDrop = 0.0f,
             float backDrop = 0.0f, const std::string& parent = "torso") {
    std::string id = "neck";
    int suffix = 0;
    while (def.findComponent(id)) id = "neck" + std::to_string(++suffix);
    GarmentComponent& c = addComponent(def, id, GarmentComponentType::NeckOpening,
                                       "neck", false, "body");
    c.parentComponent = parent;
    c.setParameter("width", width);
    c.setParameter("depth", depth);
    if (frontDrop > 0.0f) c.setParameter("frontDrop", frontDrop);
    if (backDrop > 0.0f) c.setParameter("backDrop", backDrop);
}

void addSleeve(GarmentDefinition& def, float length, float widthScale = 1.0f,
               const std::string& mat = "body") {
    GarmentComponent& c = addComponent(def, "sleeve", GarmentComponentType::Sleeve,
                                       "upper_arm", true, mat);
    c.setParameter("length", length);
    c.setParameter("widthScale", widthScale);
}

void addCuff(GarmentDefinition& def, float height = 0.022f,
             const std::string& mat = "body") {
    GarmentComponent& c = addComponent(def, "cuff", GarmentComponentType::Cuff,
                                       "wrist", true, mat);
    c.parentComponent = "sleeve";
    c.setParameter("height", height);
}

void addTorsoHem(GarmentDefinition& def, float height = 0.018f,
                 const std::string& mat = "body",
                 const std::string& parent = "torso") {
    GarmentComponent& c = addComponent(def, "hem", GarmentComponentType::Hem,
                                       "torso", false, mat);
    c.mirrored = false;
    c.parentComponent = parent;
    c.setParameter("height", height);
}

void addLegHem(GarmentDefinition& def, float height = 0.018f,
               const std::string& mat = "body") {
    GarmentComponent& c = addComponent(def, "hem", GarmentComponentType::Hem,
                                       "ankle", true, mat);
    c.mirrored = true;
    c.parentComponent = "leg";
    c.setParameter("height", height);
}

void addCollar(GarmentDefinition& def, float style, float height,
               const std::string& mat = "body", float openingWidth = 0.0f,
               float lapelWidth = 0.0f, float lapelLength = 0.0f,
               float spread = 16.0f, bool buttons = false) {
    std::string id = "collar";
    int suffix = 0;
    while (def.findComponent(id)) id = "collar" + std::to_string(++suffix);
    GarmentComponent& c = addComponent(def, id,
                                       GarmentComponentType::Collar, "neck",
                                       false, mat);
    c.mirrored = false;
    c.setParameter("style", style);
    c.setParameter("height", height);
    if (openingWidth > 0.0f) c.setParameter("openingWidth", openingWidth);
    if (lapelWidth > 0.0f) c.setParameter("lapelWidth", lapelWidth);
    if (lapelLength > 0.0f) c.setParameter("lapelLength", lapelLength);
    if (spread != 16.0f) c.setParameter("spread", spread);
    if (buttons) c.setParameter("buttons", 1.0f);
}

void addFrontOpening(GarmentDefinition& def, float width = 0.026f,
                     const std::string& parent = "torso") {
    GarmentComponent& c = addComponent(def, "front",
                                       GarmentComponentType::FrontOpening,
                                       "torso", false, "body");
    c.mirrored = false;
    c.parentComponent = parent;
    c.setParameter("width", width);
}

void addButtons(GarmentDefinition& def, float spacing = 0.085f,
                float radius = 0.0085f, float startOffset = 0.10f,
                int rows = 1, float columnSpacing = 0.03f,
                const std::string& parent = "torso", int style = 0,
                bool buttonholes = false, int count = 0) {
    std::string id = "buttons";
    int suffix = 0;
    while (def.findComponent(id)) id = "buttons" + std::to_string(++suffix);
    GarmentComponent& c = addComponent(def, id,
                                       GarmentComponentType::ButtonRow, "torso",
                                       false, "trim");
    c.mirrored = false;
    c.parentComponent = parent;
    c.setParameter("spacing", spacing);
    c.setParameter("radius", radius);
    c.setParameter("startOffset", startOffset);
    c.setParameter("rows", static_cast<float>(rows));
    c.setParameter("columnSpacing", columnSpacing);
    if (style != 0) c.setParameter("style", static_cast<float>(style));
    if (buttonholes) c.setParameter("buttonholes", 1.0f);
    if (count > 0) c.setParameter("count", static_cast<float>(count));
}

void addZipper(GarmentDefinition& def, const std::string& parent = "torso",
               float width = 0.014f, const std::string& id = "zipper",
               int style = 0, bool teeth = false, float offsetX = 0.0f,
               float length = 0.0f, float startOffset = 0.025f,
               float openness = 0.0f, const std::string& materialSlot = "trim",
               bool mirrored = false, const std::string& attachment = "torso") {
    int suffix = 0;
    std::string uniqueId = id;
    while (def.findComponent(uniqueId)) uniqueId = id + std::to_string(++suffix);
    GarmentComponent& c = addComponent(def, uniqueId,
                                       GarmentComponentType::Zipper, attachment,
                                       mirrored, materialSlot);
    c.parentComponent = parent;
    c.setParameter("width", width);
    if (style != 0) c.setParameter("style", static_cast<float>(style));
    if (teeth) {
        c.setParameter("teeth", 1.0f);
        c.setParameter("toothCount", 6.0f);
    }
    if (std::abs(offsetX) > 1.0e-5f) c.setParameter("offsetX", offsetX);
    if (length > 0.0f) c.setParameter("length", length);
    if (std::abs(startOffset - 0.025f) > 1.0e-5f)
        c.setParameter("startOffset", startOffset);
    if (openness != 0.0f) c.setParameter("openness", openness);
}

void addPocket(GarmentDefinition& def, const std::string& id,
               const std::string& attachment, const std::string& parent,
               bool mirrored, float width, float height, float offsetY,
               float offsetX = 0.0f, int face = 0,
               const std::string& mat = "body", int style = 0,
               float flapHeight = 0.0f, bool flapButton = false,
               float cornerRadius = 0.12f, float openingWidth = 0.0f,
               bool topStitch = false, float angleDeg = 0.0f) {
    GarmentComponent& c = addComponent(def, id,
                                       GarmentComponentType::PocketPatch,
                                       attachment, mirrored, mat);
    c.mirrored = mirrored;
    if (!parent.empty()) c.parentComponent = parent;
    c.setParameter("width", width);
    c.setParameter("height", height);
    c.setParameter("depth", style == 4 ? 0.022f : 0.016f);
    c.setParameter("offsetY", offsetY);
    c.setParameter("offsetX", offsetX);
    c.setParameter("face", static_cast<float>(face));
    if (style != 0) c.setParameter("style", static_cast<float>(style));
    if (flapHeight > 0.0f) c.setParameter("flapHeight", flapHeight);
    if (flapButton) c.setParameter("flapButton", 1.0f);
    if (cornerRadius != 0.12f) c.setParameter("cornerRadius", cornerRadius);
    if (openingWidth > 0.0f) c.setParameter("openingWidth", openingWidth);
    if (topStitch) c.setParameter("topStitch", 1.0f);
    if (angleDeg != 0.0f) c.setParameter("angleDeg", angleDeg);
}

void addHood(GarmentDefinition& def, float scale = 1.0f,
             const std::string& mat = "body") {
    GarmentComponent& c = addComponent(def, "hood", GarmentComponentType::Hood,
                                       "head", false, mat);
    c.mirrored = false;
    c.setParameter("volumeScale", scale);
}

void addSeamDetail(GarmentDefinition& def, const std::string& id, int path,
                   int style, const std::string& parent,
                   const std::string& attachment, bool mirrored,
                   float width = 0.004f, float depth = 0.0025f,
                   const std::string& mat = "trim") {
    GarmentComponent& c = addComponent(def, id, GarmentComponentType::Seam,
                                       attachment, mirrored, mat);
    c.parentComponent = parent;
    c.setParameter("path", static_cast<float>(path));
    c.setParameter("style", static_cast<float>(style));
    c.setParameter("width", width);
    c.setParameter("depth", depth);
    if (style >= 1) {
        c.setParameter("stitchLength", 0.008f);
        c.setParameter("dashes", 6.0f);
    }
}

void addPanelDetail(GarmentDefinition& def, const std::string& id, int style,
                    const std::string& parent, const std::string& attachment,
                    bool mirrored, float width, float height, float offsetY,
                    float offsetX = 0.0f, int face = 0,
                    const std::string& mat = "body", float thickness = 0.006f,
                    float corner = 0.14f) {
    GarmentComponent& c = addComponent(def, id, GarmentComponentType::Panel,
                                       attachment, mirrored, mat);
    c.parentComponent = parent;
    c.setParameter("style", static_cast<float>(style));
    c.setParameter("width", width);
    c.setParameter("height", height);
    c.setParameter("thickness", thickness);
    c.setParameter("offsetY", offsetY);
    c.setParameter("offsetX", offsetX);
    c.setParameter("cornerRadius", corner);
    c.setParameter("face", static_cast<float>(face));
}

void addFoldDetail(GarmentDefinition& def, const std::string& id,
                   GarmentComponentType type, const std::string& parent,
                   const std::string& attachment, int count, float depth,
                   float width, float length, float spacing,
                   float offsetY, float orientationDeg = 0.0f,
                   int face = 0, const std::string& mat = "body") {
    GarmentComponent& c = addComponent(def, id, type, attachment, false, mat);
    c.parentComponent = parent;
    c.setParameter("count", static_cast<float>(count));
    c.setParameter("depth", depth);
    c.setParameter("width", width);
    c.setParameter("length", length);
    c.setParameter("spacing", spacing);
    c.setParameter("offsetY", offsetY);
    c.setParameter("orientationDeg", orientationDeg);
    c.setParameter("face", static_cast<float>(face));
}

void addDrawstringDetail(GarmentDefinition& def, const std::string& parent,
                         float length = 0.20f, float thickness = 0.004f,
                         float separation = 0.070f) {
    GarmentComponent& c = addComponent(def, "drawstring",
                                       GarmentComponentType::Drawstring, "neck",
                                       false, "trim");
    c.parentComponent = parent;
    c.setParameter("length", length);
    c.setParameter("thickness", thickness);
    c.setParameter("separation", separation);
    c.setParameter("agletLength", 0.024f);
    c.setParameter("eyelets", 1.0f);
}

void addBeltLoopDetail(GarmentDefinition& def, const std::string& parent,
                       int count = 5, float width = 0.014f,
                       float height = 0.046f, const std::string& mat = "body") {
    std::string id = "beltloops";
    int suffix = 0;
    while (def.findComponent(id)) id = "beltloops" + std::to_string(++suffix);
    GarmentComponent& c = addComponent(def, id,
                                       GarmentComponentType::BeltLoop, "waist",
                                       false, mat);
    c.parentComponent = parent;
    c.setParameter("count", static_cast<float>(count));
    c.setParameter("width", width);
    c.setParameter("height", height);
    c.setParameter("thickness", 0.004f);
}

void addLapelDetail(GarmentDefinition& def, int style, float height = 0.16f,
                    float width = 0.060f, float spreadDeg = 18.0f,
                    float openingWidth = 0.0f, const std::string& mat = "body",
                    bool buttons = false) {
    GarmentComponent& c = addComponent(def, "lapel",
                                       GarmentComponentType::Lapel, "neck",
                                       false, mat);
    c.parentComponent = "torso";
    c.setParameter("style", static_cast<float>(style));
    c.setParameter("height", height);
    c.setParameter("width", width);
    c.setParameter("thickness", 0.006f);
    c.setParameter("spread", spreadDeg);
    c.setParameter("openingWidth", openingWidth);
    if (buttons) c.setParameter("buttons", 1.0f);
}

void addWaistband(GarmentDefinition& def, float height = 0.045f,
                  const std::string& mat = "body") {
    GarmentComponent& c = addComponent(def, "waistband",
                                       GarmentComponentType::Waistband, "waist",
                                       false, mat);
    c.mirrored = false;
    c.setParameter("height", height);
}

void addLeg(GarmentDefinition& def, float length, float widthScale = 1.0f,
            float thighScale = 1.0f, float kneeScale = 1.0f,
            float calfScale = 1.0f, float hemScale = 1.0f,
            const std::string& mat = "body") {
    GarmentComponent& c = addComponent(def, "leg", GarmentComponentType::Leg,
                                       "thigh", true, mat);
    c.setParameter("length", length);
    c.setParameter("widthScale", widthScale);
    c.setParameter("thighScale", thighScale);
    c.setParameter("kneeScale", kneeScale);
    c.setParameter("calfScale", calfScale);
    c.setParameter("hemScale", hemScale);
}

void addShoe(GarmentDefinition& def, float soleHeight, float heelHeight,
             float toeSpring, float length, float width, float upperHeight,
             float toeScale, float shaftHeight, const std::string& upperMat,
             const std::string& soleMat) {
    GarmentComponent& sole = addComponent(def, "sole",
                                          GarmentComponentType::ShoeSole,
                                          "foot", true, soleMat);
    sole.setParameter("soleHeight", soleHeight);
    if (heelHeight > 0.0f) sole.setParameter("heelHeight", heelHeight);
    if (toeSpring > 0.0f) sole.setParameter("toeSpring", toeSpring);
    if (std::abs(length - 0.265f) > 1.0e-4f) sole.setParameter("length", length);
    if (std::abs(width - 0.100f) > 1.0e-4f) sole.setParameter("width", width);
    GarmentComponent& upper = addComponent(def, "upper",
                                           GarmentComponentType::ShoeUpper,
                                           "foot", true, upperMat);
    upper.setParameter("heightScale", upperHeight);
    upper.setParameter("toeScale", toeScale);
    upper.setParameter("soleHeight", soleHeight);
    upper.setParameter("length", length);
    upper.setParameter("width", width);
    if (shaftHeight > 0.02f) {
        GarmentComponent& shaft = addComponent(def, "shaft",
                                               GarmentComponentType::ShoeShaft,
                                               "ankle", true, upperMat);
        shaft.setParameter("height", shaftHeight);
    }
}

void addRibSlots(GarmentDefinition& def, const std::string& ribProfile,
                 const glm::vec3& ribColor) {
    def.materialSlots.push_back(makeSlot("rib", ribProfile, ribColor));
    def.materialSlots.push_back(makeSlot("trim", "polyester",
                                         glm::vec3(0.24f, 0.24f, 0.25f)));
}

GarmentCatalogueEntry makeEntry(const GarmentDefinition& definition,
                                const std::vector<std::string>& materials,
                                const std::vector<std::string>& extraTags = {}) {
    GarmentCatalogueEntry entry;
    entry.definition = definition;
    entry.compatibleMaterialProfiles = materials;
    for (const std::string& tag : extraTags) {
        if (std::find(entry.definition.tags.begin(), entry.definition.tags.end(),
                      tag) == entry.definition.tags.end())
            entry.definition.tags.push_back(tag);
    }
    entry.tags = entry.definition.tags;
    entry.thumbnailId = "thumb." + definition.id;
    return entry;
}

GarmentDefinition addFullTop(const std::string& id, const std::string& name,
                             GarmentSubcategory subcat, GarmentLayerClass layer,
                             const std::string& description,
                             const std::string& designId,
                             GarmentFitProfile defaultFit, float thickness,
                             const std::string& profile, const glm::vec3& color,
                             float torsoLength, float torsoWidthScale,
                             float torsoDepthScale, float sleeveLength,
                             float sleeveWidthScale, float neckWidth,
                             float neckFrontDrop, bool withHood,
                             float hoodScale, int collarStyle, float collarHeight,
                             bool frontOpen, float frontWidth, bool buttons,
                             float buttonSpacing, int buttonRows,
                             bool zipper, bool cuffs, bool hem, float hemHeight,
                             bool ribTrim, bool withPocket,
                             const std::string& pocketId) {
    GarmentDefinition def = baseDefinition(
        id, name, subcat, layer,
        kGarmentCoverSlotUpperTorso | kGarmentCoverSlotArms |
            (withHood ? kGarmentCoverSlotHead : 0u),
        description, designId, defaultFit, thickness, profile, color);
    if (ribTrim) {
        addRibSlots(def, profile == "wool" ? "knitted" : profile,
                    color * 0.94f);
    } else if (buttons || zipper) {
        def.materialSlots.push_back(makeSlot("trim", "polyester",
                                             glm::vec3(0.24f, 0.24f, 0.25f)));
    }
    addTorso(def, "torso", torsoLength, torsoWidthScale, torsoDepthScale);
    addNeck(def, neckWidth, neckWidth * 0.92f, neckFrontDrop);
    addSleeve(def, sleeveLength, sleeveWidthScale);
    if (cuffs)
        addCuff(def, ribTrim ? 0.030f : 0.022f, ribTrim ? "rib" : "body");
    if (hem)
        addTorsoHem(def, hemHeight, ribTrim ? "rib" : "body", "torso");
    if (withHood) addHood(def, hoodScale);
    if (collarStyle >= 0)
        addCollar(def, static_cast<float>(collarStyle), collarHeight,
                  ribTrim ? "rib" : "body");
    if (frontOpen) addFrontOpening(def, frontWidth);
    if (buttons)
        addButtons(def, buttonSpacing, 0.0085f, 0.10f, buttonRows,
                   0.032f, "torso");
    if (zipper) addZipper(def, "torso");
    if (withPocket) {
        int pocketStyle = 0;
        float flap = 0.0f;
        bool flapButton = false;
        float corner = 0.12f;
        float opening = 0.0f;
        bool topStitch = false;
        float angleDeg = 0.0f;
        if (subcat == GarmentSubcategory::Shirt) {
            pocketStyle = 0;
            flap = 0.034f;
            topStitch = true;
            corner = 0.10f;
        } else if (subcat == GarmentSubcategory::Hoodie ||
                   subcat == GarmentSubcategory::Sweatshirt) {
            pocketStyle = pocketId.find("kangaroo") != std::string::npos ? 4 : 0;
            corner = 0.22f;
        } else if (subcat == GarmentSubcategory::Coat) {
            pocketStyle = 0;
            flap = 0.045f;
            flapButton = true;
            topStitch = true;
            corner = 0.10f;
        } else if (subcat == GarmentSubcategory::Jacket) {
            if (id.find("leather") != std::string::npos) {
                pocketStyle = 1;
                opening = 0.12f;
                angleDeg = 8.0f;
            } else {
                pocketStyle = 0;
                flap = 0.042f;
                flapButton = id.find("denim") != std::string::npos ||
                             id.find("varsity") != std::string::npos;
                topStitch = id.find("denim") != std::string::npos;
                corner = 0.09f;
            }
        }
        const bool pocketMirrored = subcat == GarmentSubcategory::Shirt ||
                                    subcat == GarmentSubcategory::Jacket ||
                                    subcat == GarmentSubcategory::Coat;
        float pocketOffsetY = 0.20f;
        if (subcat == GarmentSubcategory::Coat) {
            // Coat patch pockets belong at the hip/waist, not on the chest.
            pocketOffsetY = 0.43f;
        } else if (subcat == GarmentSubcategory::Hoodie ||
                   subcat == GarmentSubcategory::Sweatshirt) {
            pocketOffsetY = 0.30f;
        } else if (subcat == GarmentSubcategory::Jacket) {
            pocketOffsetY = 0.25f;
        }
        addPocket(def, pocketId, "torso", "torso", pocketMirrored, 0.16f,
                  0.12f, pocketOffsetY, 0.0f, 0, "body", pocketStyle, flap,
                  flapButton, corner, opening, topStitch, angleDeg);
    }

    // ── Reusable construction details (Phases 8+) ────────────────────────
    if (!def.findMaterialSlot("trim")) {
        def.materialSlots.push_back(makeSlot("trim", "polyester",
                                             glm::vec3(0.24f, 0.24f, 0.25f)));
    }
    // Every upper garment gets lightweight shoulder and side seams.
    addSeamDetail(def, "seam.shoulder", 0, 0, "torso", "shoulders", true,
                  0.0040f, 0.0025f, "trim");
    addSeamDetail(def, "seam.side", 1, 0, "torso", "torso", true,
                  0.0035f, 0.0022f, "body");
    if (subcat == GarmentSubcategory::TShirt) {
        // Crew/V-neck neckband and paired sleeve hems.
        if (!def.findComponent("collar"))
            addCollar(def, 0.0f, 0.018f, "body", 0.0f, 0.0f, 0.0f, 16.0f,
                      false);
        GarmentComponent& sleeveHem = addComponent(
            def, "sleeve_hem", GarmentComponentType::Hem, "upper_arm", true,
            "body");
        sleeveHem.parentComponent = "sleeve";
        sleeveHem.setParameter("height", 0.015f);
        sleeveHem.setParameter("style", 0.0f);
        addSeamDetail(def, "stitch.hem", 6, 1, "torso", "torso", false,
                      0.0025f, 0.0018f, "body");
    }
    if (subcat == GarmentSubcategory::Shirt) {
        if (GarmentComponent* collarComp = def.findComponent("collar")) {
            const bool formal = collarStyle >= 2;
            collarComp->setParameter("style", formal ? 4.0f : 1.0f);
            collarComp->setParameter("openingWidth", 0.035f);
            collarComp->setParameter("lapelWidth", 0.048f);
            collarComp->setParameter("spread", formal ? 14.0f : 18.0f);
            if (formal) collarComp->setParameter("buttons", 1.0f);
        }
        if (GarmentComponent* buttonsComp = def.findComponent("buttons")) {
            buttonsComp->setParameter("style", 1.0f);
            buttonsComp->setParameter("buttonholes", 1.0f);
        }
        if (GarmentComponent* cuffComp = def.findComponent("cuff")) {
            cuffComp->setParameter("style", 1.0f);
            cuffComp->setParameter("buttonCount", 1.0f);
        }
        addPanelDetail(def, "panel.yoke", 1, "torso", "torso", false,
                       0.34f, 0.10f, 0.035f, 0.0f, 1, "body", 0.004f, 0.08f);
        addSeamDetail(def, "stitch.placket", 6, 1, "torso", "torso", false,
                      0.0030f, 0.0020f, "trim");
        addSeamDetail(def, "stitch.yoke", 7, 1, "torso", "shoulders", true,
                      0.0028f, 0.0018f, "trim");
    }
    if (subcat == GarmentSubcategory::Sweater) {
        if (GarmentComponent* cuffComp = def.findComponent("cuff"))
            cuffComp->setParameter("style", 3.0f);
        if (GarmentComponent* hemComp = def.findComponent("hem")) {
            hemComp->setParameter("style", 3.0f);
            hemComp->setParameter("ribbingScale", 1.1f);
        }
        addFoldDetail(def, "fold.drape", GarmentComponentType::Fold,
                      "torso", "torso", 3, 0.007f, 0.030f, 0.34f, 0.11f,
                      0.035f, 0.0f, 0, "body");
    }
    if (subcat == GarmentSubcategory::Hoodie ||
        subcat == GarmentSubcategory::Sweatshirt) {
        if (GarmentComponent* cuffComp = def.findComponent("cuff"))
            cuffComp->setParameter("style", 3.0f);
        if (GarmentComponent* hemComp = def.findComponent("hem"))
            hemComp->setParameter("style", 3.0f);
        if (GarmentComponent* pocketComp = def.findComponent(pocketId))
            pocketComp->setParameter("style", 4.0f);
        if (withHood) addDrawstringDetail(def, "hood", 0.21f, 0.0042f, 0.072f);
        if (GarmentComponent* zipComp = def.findComponent("zipper")) {
            zipComp->setParameter("style", 1.0f);
            zipComp->setParameter("teeth", 1.0f);
            zipComp->setParameter("toothCount", 6.0f);
        }
        addFoldDetail(def, "fold.waist", GarmentComponentType::Fold,
                      "torso", "torso", 2, 0.006f, 0.030f, 0.16f, 0.13f,
                      0.28f, 0.0f, 0, "body");
    }
    if (subcat == GarmentSubcategory::Jacket ||
        subcat == GarmentSubcategory::Coat) {
        if (GarmentComponent* buttonsComp = def.findComponent("buttons")) {
            const bool coat = subcat == GarmentSubcategory::Coat;
            buttonsComp->setParameter("style", coat ? 2.0f : 1.0f);
            buttonsComp->setParameter("buttonholes", 1.0f);
        }
        if (GarmentComponent* cuffComp = def.findComponent("cuff")) {
            const bool rib = ribTrim;
            cuffComp->setParameter("style", rib ? 3.0f : 1.0f);
            if (!rib) cuffComp->setParameter("buttonCount", 1.0f);
        }
        if (GarmentComponent* hemComp = def.findComponent("hem")) {
            if (ribTrim) hemComp->setParameter("style", 3.0f);
            else if (subcat == GarmentSubcategory::Coat)
                hemComp->setParameter("style", 0.0f);
        }
        if (GarmentComponent* zipComp = def.findComponent("zipper")) {
            zipComp->setParameter("style", 1.0f);
            zipComp->setParameter("teeth", 1.0f);
            zipComp->setParameter("toothCount", 7.0f);
            zipComp->setParameter("style", 1.0f);
        }
        if (subcat == GarmentSubcategory::Coat) {
            if (GarmentComponent* collarComp = def.findComponent("collar")) {
                collarComp->setParameter("style", 6.0f);
                collarComp->setParameter("openingWidth", 0.060f);
                collarComp->setParameter("lapelWidth", 0.072f);
                collarComp->setParameter("lapelLength", 0.21f);
                collarComp->setParameter("spread", 22.0f);
                collarComp->setParameter("buttons", 1.0f);
            }
            addPanelDetail(def, "panel.front", 0, "torso", "torso", true,
                           0.16f, 0.42f, 0.05f, 0.085f, 0, "body", 0.005f,
                           0.10f);
            addPanelDetail(def, "panel.back", 1, "torso", "torso", false,
                           0.26f, 0.46f, 0.05f, 0.0f, 1, "body", 0.005f,
                           0.08f);
            addSeamDetail(def, "stitch.coat", 7, 1, "torso", "torso", false,
                          0.0032f, 0.0020f, "trim");
        } else if (id.find("denim") != std::string::npos) {
            if (GarmentComponent* collarComp = def.findComponent("collar")) {
                collarComp->setParameter("style", 1.0f);
                collarComp->setParameter("openingWidth", 0.04f);
            }
            addPanelDetail(def, "panel.yoke", 1, "torso", "torso", false,
                           0.32f, 0.105f, 0.035f, 0.0f, 1, "body", 0.0045f,
                           0.08f);
            addPanelDetail(def, "panel.chest", 0, "torso", "torso", true,
                           0.135f, 0.14f, 0.14f, 0.075f, 0, "body", 0.004f,
                           0.10f);
            addSeamDetail(def, "stitch.denim.front", 6, 1, "torso", "torso",
                          false, 0.0030f, 0.0018f, "trim");
            addSeamDetail(def, "stitch.denim.side", 7, 1, "torso", "torso",
                          true, 0.0030f, 0.0018f, "trim");
        } else if (id.find("leather") != std::string::npos) {
            if (GarmentComponent* collarComp = def.findComponent("collar")) {
                collarComp->setParameter("style", 2.0f);
                collarComp->setParameter("openingWidth", 0.045f);
            }
            addLapelDetail(def, 1, 0.17f, 0.060f, 20.0f, 0.04f, "body", true);
            if (GarmentComponent* zipComp = def.findComponent("zipper")) {
                zipComp->setParameter("style", 1.0f);
                zipComp->setParameter("teeth", 1.0f);
                zipComp->setParameter("toothCount", 7.0f);
                zipComp->setParameter("offsetX", 0.0f);
            }
            addZipper(def, "torso", 0.010f, "zipper.pocket.left", 1, true,
                      -0.105f, 0.115f, 0.255f, 0.0f, "trim", false, "torso");
            addZipper(def, "torso", 0.010f, "zipper.pocket.right", 1, true,
                      0.105f, 0.115f, 0.255f, 0.0f, "trim", false, "torso");
            addPanelDetail(def, "panel.shoulder", 2, "torso", "shoulders",
                           true, 0.075f, 0.13f, 0.025f, 0.13f, 0, "body",
                           0.0045f, 0.12f);
            GarmentComponent& belt = addComponent(
                def, "waist_adjuster", GarmentComponentType::BeltBand,
                "waist", false, "body");
            belt.setParameter("height", 0.026f);
            belt.setParameter("radialThickness", 0.0045f);
            addSeamDetail(def, "stitch.jacket", 7, 1, "torso", "torso", true,
                          0.0028f, 0.0017f, "trim");
        } else {
            addPanelDetail(def, "panel.shoulder", 2, "torso", "shoulders",
                           true, 0.095f, 0.11f, 0.02f, 0.14f, 0, "trim",
                           0.004f, 0.12f);
            addSeamDetail(def, "stitch.jacket", 7, 1, "torso", "torso", true,
                          0.0028f, 0.0017f, "trim");
        }
    }
    return def;
}

GarmentDefinition addTrousersDef(const std::string& id, const std::string& name,
                                 GarmentSubcategory subcat,
                                 const std::string& description,
                                 const std::string& designId,
                                 GarmentFitProfile defaultFit, float thickness,
                                 const std::string& profile,
                                 const glm::vec3& color, float pelvisLength,
                                 float waistHeight, float legLength,
                                 float widthScale, float thighScale,
                                 float kneeScale, float calfScale,
                                 float hemScale, bool cargoPockets,
                                 bool rearPockets, bool buttons,
                                 const std::string& waistProfile) {
    GarmentDefinition def = baseDefinition(
        id, name, subcat, GarmentLayerClass::LowerBody,
        kGarmentCoverSlotLowerBody, description, designId, defaultFit,
        thickness, profile, color);
    def.attachmentRegions = {"pelvis", "waist", "hips", "thigh", "knee",
                             "calf", "ankle"};
    def.materialSlots.push_back(makeSlot("trim", "polyester",
                                         glm::vec3(0.22f, 0.22f, 0.23f)));
    addTorso(def, "pelvis", pelvisLength, 1.0f, 1.0f, true, "body");
    addWaistband(def, waistHeight, waistProfile);
    addLeg(def, legLength, widthScale, thighScale, kneeScale, calfScale,
           hemScale, "body");
    addLegHem(def, 0.018f, "body");
    addPocket(def, "pocket.front", "hips", "pelvis", true, 0.11f, 0.12f, 0.08f,
              0.075f, 0, "body");
    if (rearPockets)
        addPocket(def, "pocket.rear", "hips", "pelvis", true, 0.12f, 0.12f,
                  0.075f, 0.075f, 1, "body");
    if (cargoPockets)
        addPocket(def, "pocket.cargo", "thigh", "", true, 0.16f, 0.17f, 0.16f,
                  0.0f, 0, "body");
    if (buttons) {
        GarmentComponent& c = addComponent(def, "buttons",
                                           GarmentComponentType::ButtonRow,
                                           "waist", false, "trim");
        c.mirrored = false;
        c.parentComponent = "pelvis";
        c.setParameter("spacing", 0.07f);
        c.setParameter("radius", 0.009f);
        c.setParameter("startOffset", 0.045f);
        c.setParameter("count", 1.0f);
        c.setParameter("style", 1.0f);
        c.setParameter("buttonholes", 1.0f);
    }
    // ── Reusable trouser construction details ───────────────────────────
    const bool formalTrousers = id.find("formal") != std::string::npos;
    const bool shorts = subcat == GarmentSubcategory::Shorts;
    const bool elastic = id.find("athletic") != std::string::npos ||
                         (id.find("casual") != std::string::npos && shorts);
    if (GarmentComponent* waist = def.findComponent("waistband")) {
        if (elastic) {
            waist->setParameter("style", 4.0f);
            waist->setParameter("height", 0.052f);
        } else {
            waist->setParameter("style", formalTrousers ? 0.0f : 0.0f);
        }
    }
    if (GarmentComponent* hem = def.findComponent("hem")) {
        if (!shorts && !elastic)
            hem->setParameter("style", id.find("cargo") != std::string::npos
                                           ? 1.0f : 0.0f);
    }
    // Pocket styles: inset front pockets, rear welt/patch, cargo bellows.
    if (GarmentComponent* front = def.findComponent("pocket.front")) {
        front->setParameter("style", 2.0f);
        front->setParameter("openingWidth", 0.085f);
        front->setParameter("cornerRadius", 0.10f);
        front->setParameter("topStitch", 1.0f);
        if (shorts) {
            front->setParameter("width", 0.10f);
            front->setParameter("height", 0.10f);
            front->setParameter("offsetY", 0.065f);
        }
    }
    if (GarmentComponent* rear = def.findComponent("pocket.rear")) {
        if (formalTrousers) {
            rear->setParameter("style", 1.0f);
            rear->setParameter("openingWidth", 0.11f);
            rear->setParameter("angleDeg", 0.0f);
        } else {
            rear->setParameter("style", 0.0f);
            rear->setParameter("flapHeight", 0.032f);
            rear->setParameter("flapButton", 1.0f);
            rear->setParameter("topStitch", 1.0f);
            rear->setParameter("cornerRadius", 0.10f);
        }
    }
    if (GarmentComponent* cargo = def.findComponent("pocket.cargo")) {
        cargo->setParameter("style", 3.0f);
        cargo->setParameter("width", 0.16f);
        cargo->setParameter("height", 0.17f);
        cargo->setParameter("depth", 0.026f);
        cargo->setParameter("bellows", 0.016f);
        cargo->setParameter("flapHeight", 0.050f);
        cargo->setParameter("flapButton", 1.0f);
        cargo->setParameter("topStitch", 1.0f);
        cargo->setParameter("cornerRadius", 0.13f);
        cargo->setParameter("offsetX", 0.0f);
    }
    if (!shorts) {
        addZipper(def, "pelvis", 0.012f, "zipper.fly", 1, true, 0.0f, 0.13f,
                  0.020f, 0.0f, "trim", false, "waist");
        addSeamDetail(def, "seam.fly", 6, 0, "pelvis", "waist", false,
                      0.0032f, 0.0022f, "trim");
        addSeamDetail(def, "seam.outseam", 4, 0, "", "thigh", true,
                      0.0040f, 0.0024f, "body");
        addSeamDetail(def, "seam.inseam", 3, 0, "", "thigh", true,
                      0.0036f, 0.0022f, "body");
        addSeamDetail(def, "stitch.outseam", 4, 1, "", "thigh", true,
                      0.0026f, 0.0018f, "trim");
        addBeltLoopDetail(def, "waistband", 5, 0.014f, 0.046f, "body");
        if (formalTrousers || id.find("straight") != std::string::npos ||
            id.find("loose") != std::string::npos) {
            addFoldDetail(def, "pleat.front", GarmentComponentType::Pleat, "",
                          "waist", 2, 0.014f, 0.020f, 0.20f, 0.050f,
                          0.020f, 0.0f, 0, "body");
        }
        if (id.find("cargo") != std::string::npos) {
            addPanelDetail(def, "panel.knee", 5, "", "knee", true, 0.125f,
                           0.17f, 0.0f, 0.0f, 0, "body", 0.0050f, 0.18f);
            addFoldDetail(def, "fold.knee", GarmentComponentType::Fold, "",
                          "knee", 2, 0.006f, 0.024f, 0.12f, 0.085f, 0.075f,
                          12.0f, 0, "body");
        }
    }
    return def;
}

GarmentCatalogue buildBuiltinCatalogue() {
    GarmentCatalogue catalogue;
    const std::vector<std::string> topMaterials = {"cotton", "linen",
                                                   "polyester", "knitted"};
    const std::vector<std::string> shirtMaterials = {"cotton", "linen", "wool",
                                                     "polyester"};
    const std::vector<std::string> knitMaterials = {"knitted", "wool", "cotton"};
    const std::vector<std::string> outerMaterials = {"leather", "denim", "wool",
                                                     "polyester", "cotton"};
    const std::vector<std::string> trouserMaterials = {"cotton", "denim", "wool",
                                                       "polyester", "linen"};
    const std::vector<std::string> shoeMaterials = {"leather", "synthetic",
                                                    "rubber", "polyester"};
    const std::vector<std::string> accessoryMaterials = {"leather", "wool",
                                                         "knitted", "cotton",
                                                         "synthetic"};

    auto registerTop = [&](GarmentDefinition def,
                           const std::vector<std::string>& materials,
                           const std::vector<std::string>& tags = {}) {
        std::string error;
        return catalogue.add(makeEntry(def, materials, tags), &error);
    };

    // --- T-shirts (6 distinct geometric designs) -------------------------
    registerTop(addFullTop(
        "garment.top.tshirt.crew", "Classic Crew T-Shirt", GarmentSubcategory::TShirt,
        GarmentLayerClass::InnerUpper,
        "Regular-fit crew-neck short-sleeve T-shirt with straight hem.",
        "design.tshirt.crew", GarmentFitProfile::Regular, 0.0012f, "cotton",
        glm::vec3(0.80f, 0.78f, 0.72f), 0.58f, 1.0f, 1.0f, 0.19f, 1.0f, 0.112f,
        0.0f, false, 1.0f, -1, 0.025f, false, 0.0f, false, 0.0f, 0, false, false,
        true, 0.018f, false, false, ""), topMaterials, {"crew", "basic"});
    registerTop(addFullTop(
        "garment.top.tshirt.vneck", "V-Neck T-Shirt", GarmentSubcategory::TShirt,
        GarmentLayerClass::InnerUpper,
        "V-neck short-sleeve T-shirt with deeper front neckline and narrow sleeves.",
        "design.tshirt.vneck", GarmentFitProfile::Regular, 0.0011f, "cotton",
        glm::vec3(0.35f, 0.42f, 0.52f), 0.57f, 0.98f, 0.98f, 0.18f, 0.95f, 0.110f,
        0.075f, false, 1.0f, -1, 0.025f, false, 0.0f, false, 0.0f, 0, false, false,
        true, 0.018f, false, false, ""), topMaterials, {"v-neck"});
    registerTop(addFullTop(
        "garment.top.tshirt.slim", "Slim-Fit T-Shirt", GarmentSubcategory::TShirt,
        GarmentLayerClass::InnerUpper,
        "Close-fitting slim T-shirt with narrower torso and shorter tight sleeves.",
        "design.tshirt.slim", GarmentFitProfile::Fitted, 0.0010f, "cotton",
        glm::vec3(0.18f, 0.18f, 0.20f), 0.56f, 0.93f, 0.93f, 0.17f, 0.90f, 0.108f,
        0.0f, false, 1.0f, -1, 0.022f, false, 0.0f, false, 0.0f, 0, false, false,
        true, 0.016f, false, false, ""), topMaterials, {"slim", "fitted"});
    registerTop(addFullTop(
        "garment.top.tshirt.loose", "Loose-Fit T-Shirt", GarmentSubcategory::TShirt,
        GarmentLayerClass::InnerUpper,
        "Relaxed loose T-shirt with extra chest/waist room and wider sleeves.",
        "design.tshirt.loose", GarmentFitProfile::Loose, 0.0013f, "cotton",
        glm::vec3(0.42f, 0.50f, 0.40f), 0.60f, 1.05f, 1.04f, 0.20f, 1.06f, 0.114f,
        0.0f, false, 1.0f, -1, 0.025f, false, 0.0f, false, 0.0f, 0, false, false,
        true, 0.018f, false, false, ""), topMaterials, {"loose"});
    registerTop(addFullTop(
        "garment.top.tshirt.oversized", "Oversized T-Shirt", GarmentSubcategory::TShirt,
        GarmentLayerClass::InnerUpper,
        "Oversized boxy T-shirt with dropped shoulders, long body and wide short sleeves.",
        "design.tshirt.oversized", GarmentFitProfile::Oversized, 0.0015f, "cotton",
        glm::vec3(0.78f, 0.70f, 0.56f), 0.66f, 1.06f, 1.05f, 0.22f, 1.10f, 0.118f,
        0.0f, false, 1.0f, -1, 0.025f, false, 0.0f, false, 0.0f, 0, false, false,
        true, 0.020f, false, false, ""), topMaterials, {"oversized", "boxy"});
    registerTop(addFullTop(
        "garment.top.tshirt.longline", "Longline T-Shirt", GarmentSubcategory::TShirt,
        GarmentLayerClass::InnerUpper,
        "Extended longline T-shirt with curved elongated hem and side flare.",
        "design.tshirt.longline", GarmentFitProfile::Regular, 0.0014f, "cotton",
        glm::vec3(0.30f, 0.30f, 0.32f), 0.74f, 1.0f, 1.0f, 0.20f, 1.0f, 0.110f,
        0.0f, false, 1.0f, -1, 0.025f, false, 0.0f, false, 0.0f, 0, false, false,
        true, 0.020f, false, false, ""), topMaterials, {"longline"});

    // --- Shirts (5 designs) ---------------------------------------------
    registerTop(addFullTop(
        "garment.top.shirt.classic", "Classic Button-Up Shirt",
        GarmentSubcategory::Shirt, GarmentLayerClass::InnerUpper,
        "Long-sleeve button-up shirt with folded collar, front placket, buttons, cuffs and chest pocket.",
        "design.shirt.classic", GarmentFitProfile::Regular, 0.0015f, "cotton",
        glm::vec3(0.82f, 0.82f, 0.78f), 0.63f, 1.0f, 1.0f, 0.51f, 1.0f, 0.112f,
        0.0f, false, 1.0f, 1, 0.045f, true, 0.026f, true, 0.085f, 1, false, true,
        true, 0.020f, false, true, "pocket.chest"), shirtMaterials, {"button-up"});
    registerTop(addFullTop(
        "garment.top.shirt.casual", "Casual Shirt", GarmentSubcategory::Shirt,
        GarmentLayerClass::InnerUpper,
        "Relaxed casual shirt with shorter body, lower collar and wide button spacing.",
        "design.shirt.casual", GarmentFitProfile::Loose, 0.0014f, "linen",
        glm::vec3(0.62f, 0.66f, 0.58f), 0.60f, 1.04f, 1.03f, 0.50f, 1.04f, 0.114f,
        0.0f, false, 1.0f, 1, 0.035f, true, 0.032f, true, 0.100f, 1, false, true,
        true, 0.018f, false, true, "pocket.chest"), shirtMaterials, {"casual"});
    registerTop(addFullTop(
        "garment.top.shirt.longsleeve", "Long-Sleeve Shirt",
        GarmentSubcategory::Shirt, GarmentLayerClass::InnerUpper,
        "Straight long-sleeve shirt with low collar band, concealed placket and straight hem.",
        "design.shirt.longsleeve", GarmentFitProfile::Regular, 0.0014f, "cotton",
        glm::vec3(0.32f, 0.36f, 0.40f), 0.62f, 1.0f, 1.0f, 0.52f, 1.0f, 0.110f,
        0.0f, false, 1.0f, 0, 0.025f, true, 0.025f, true, 0.095f, 1, false, true,
        true, 0.018f, false, false, ""), shirtMaterials, {"long-sleeve"});
    registerTop(addFullTop(
        "garment.top.shirt.shortsleeve", "Short-Sleeve Shirt",
        GarmentSubcategory::Shirt, GarmentLayerClass::InnerUpper,
        "Short-sleeve button shirt with folded collar, placket, buttons and straight hem.",
        "design.shirt.shortsleeve", GarmentFitProfile::Regular, 0.0013f, "linen",
        glm::vec3(0.72f, 0.68f, 0.58f), 0.61f, 1.0f, 1.0f, 0.21f, 1.02f, 0.112f,
        0.0f, false, 1.0f, 1, 0.040f, true, 0.028f, true, 0.090f, 1, false, false,
        true, 0.018f, false, false, ""), shirtMaterials, {"short-sleeve"});
    registerTop(addFullTop(
        "garment.top.shirt.dress", "Formal Dress Shirt", GarmentSubcategory::Shirt,
        GarmentLayerClass::InnerUpper,
        "Slim formal dress shirt with tall spread collar, full placket, buttons and fitted cuffs.",
        "design.shirt.dress", GarmentFitProfile::Fitted, 0.0012f, "cotton",
        glm::vec3(0.92f, 0.92f, 0.90f), 0.62f, 0.95f, 0.95f, 0.52f, 0.95f, 0.110f,
        0.0f, false, 1.0f, 2, 0.052f, true, 0.024f, true, 0.080f, 1, false, true,
        true, 0.016f, false, false, ""), shirtMaterials, {"formal"});

    // --- Sweaters / knitwear (5) ----------------------------------------
    registerTop(addFullTop(
        "garment.top.sweater.crew", "Crew-Neck Sweater",
        GarmentSubcategory::Sweater, GarmentLayerClass::Mid,
        "Ribbed crew-neck wool sweater with thick knit shell, cuffs and waistband.",
        "design.sweater.crew", GarmentFitProfile::Regular, 0.0042f, "wool",
        glm::vec3(0.46f, 0.14f, 0.12f), 0.62f, 1.02f, 1.02f, 0.52f, 1.04f, 0.114f,
        0.0f, false, 1.0f, 0, 0.032f, false, 0.0f, false, 0.0f, 0, false, true,
        true, 0.030f, true, false, ""), knitMaterials, {"wool", "crew"});
    registerTop(addFullTop(
        "garment.top.sweater.vneck", "V-Neck Sweater",
        GarmentSubcategory::Sweater, GarmentLayerClass::Mid,
        "V-neck knitted sweater with deep front opening and ribbed trim.",
        "design.sweater.vneck", GarmentFitProfile::Regular, 0.0040f, "wool",
        glm::vec3(0.20f, 0.28f, 0.36f), 0.62f, 1.01f, 1.01f, 0.52f, 1.02f, 0.112f,
        0.072f, false, 1.0f, 0, 0.030f, false, 0.0f, false, 0.0f, 0, false, true,
        true, 0.030f, true, false, ""), knitMaterials, {"wool", "v-neck"});
    registerTop(addFullTop(
        "garment.top.sweater.turtleneck", "Turtleneck Sweater",
        GarmentSubcategory::Sweater, GarmentLayerClass::Mid,
        "High-neck knitted turtleneck with tall folded collar and thick ribbed cuffs.",
        "design.sweater.turtleneck", GarmentFitProfile::Regular, 0.0045f, "knitted",
        glm::vec3(0.16f, 0.16f, 0.18f), 0.63f, 1.0f, 1.0f, 0.53f, 1.0f, 0.106f,
        0.0f, false, 1.0f, 3, 0.075f, false, 0.0f, false, 0.0f, 0, false, true,
        true, 0.030f, true, false, ""), knitMaterials, {"turtleneck"});
    registerTop(addFullTop(
        "garment.top.sweater.cardigan", "Button Cardigan",
        GarmentSubcategory::Sweater, GarmentLayerClass::Mid,
        "Open-front knitted cardigan with button placket, folded collar and front pockets.",
        "design.sweater.cardigan", GarmentFitProfile::Regular, 0.0038f, "knitted",
        glm::vec3(0.55f, 0.47f, 0.36f), 0.68f, 1.02f, 1.02f, 0.52f, 1.02f, 0.114f,
        0.0f, false, 1.0f, 1, 0.035f, true, 0.028f, true, 0.085f, 1, false, true,
        true, 0.030f, true, true, "pocket.cardigan"), knitMaterials, {"cardigan"});
    registerTop(addFullTop(
        "garment.top.sweater.chunky", "Chunky Oversized Knit",
        GarmentSubcategory::Sweater, GarmentLayerClass::Mid,
        "Chunky oversized knit sweater with heavy fabric, dropped shoulders and wide sleeves.",
        "design.sweater.chunky", GarmentFitProfile::Oversized, 0.0065f, "wool",
        glm::vec3(0.66f, 0.60f, 0.48f), 0.67f, 1.08f, 1.07f, 0.54f, 1.12f, 0.118f,
        0.0f, false, 1.0f, 0, 0.036f, false, 0.0f, false, 0.0f, 0, false, true,
        true, 0.035f, true, false, ""), knitMaterials, {"chunky", "oversized"});

    // --- Hoodies / sweatshirts (5) --------------------------------------
    registerTop(addFullTop(
        "garment.top.hoodie.pullover", "Classic Pullover Hoodie",
        GarmentSubcategory::Hoodie, GarmentLayerClass::Mid,
        "Loose pullover hoodie with real hood volume, kangaroo pocket, ribbed cuffs and hem.",
        "design.hoodie.pullover", GarmentFitProfile::Loose, 0.0035f, "cotton",
        glm::vec3(0.30f, 0.32f, 0.36f), 0.64f, 1.03f, 1.03f, 0.50f, 1.04f, 0.116f,
        0.0f, true, 1.05f, -1, 0.032f, false, 0.0f, false, 0.0f, 0, false, true,
        true, 0.035f, true, true, "pocket.kangaroo"), {"cotton", "knitted", "polyester"},
        {"hoodie", "hood"});
    registerTop(addFullTop(
        "garment.top.hoodie.zip", "Zip-Up Hoodie", GarmentSubcategory::Hoodie,
        GarmentLayerClass::Mid,
        "Zip-front hoodie with hood, full zipper opening, ribbed cuffs/hem and front pockets.",
        "design.hoodie.zip", GarmentFitProfile::Loose, 0.0034f, "cotton",
        glm::vec3(0.22f, 0.24f, 0.27f), 0.63f, 1.03f, 1.03f, 0.50f, 1.03f, 0.116f,
        0.0f, true, 1.0f, -1, 0.032f, true, 0.026f, false, 0.0f, 0, true, true,
        true, 0.035f, true, false, ""), {"cotton", "knitted", "polyester"},
        {"hoodie", "zip"});
    registerTop(addFullTop(
        "garment.top.hoodie.oversized", "Oversized Hoodie",
        GarmentSubcategory::Hoodie, GarmentLayerClass::Mid,
        "Oversized long-body hoodie with large hood, dropped shoulders and wide sleeves.",
        "design.hoodie.oversized", GarmentFitProfile::Oversized, 0.0040f, "cotton",
        glm::vec3(0.58f, 0.58f, 0.52f), 0.70f, 1.07f, 1.06f, 0.54f, 1.10f, 0.120f,
        0.0f, true, 1.15f, -1, 0.032f, false, 0.0f, false, 0.0f, 0, false, true,
        true, 0.038f, true, true, "pocket.kangaroo"), {"cotton", "knitted", "polyester"},
        {"hoodie", "oversized"});
    registerTop(addFullTop(
        "garment.top.sweatshirt.crew", "Crew-Neck Sweatshirt",
        GarmentSubcategory::Sweatshirt, GarmentLayerClass::Mid,
        "Heavy crew-neck sweatshirt with ribbed neckline, cuffs and waistband.",
        "design.sweatshirt.crew", GarmentFitProfile::Regular, 0.0038f, "cotton",
        glm::vec3(0.36f, 0.36f, 0.38f), 0.63f, 1.03f, 1.03f, 0.51f, 1.03f, 0.114f,
        0.0f, false, 1.0f, 0, 0.030f, false, 0.0f, false, 0.0f, 0, false, true,
        true, 0.032f, true, false, ""), {"cotton", "knitted", "polyester"},
        {"sweatshirt"});
    registerTop(addFullTop(
        "garment.top.sweatshirt.cropped", "Cropped Sweatshirt",
        GarmentSubcategory::Sweatshirt, GarmentLayerClass::Mid,
        "Short cropped sweatshirt with wide ribbed hem and relaxed sleeves.",
        "design.sweatshirt.cropped", GarmentFitProfile::Loose, 0.0034f, "cotton",
        glm::vec3(0.70f, 0.64f, 0.50f), 0.47f, 1.04f, 1.03f, 0.50f, 1.04f, 0.112f,
        0.0f, false, 1.0f, 0, 0.028f, false, 0.0f, false, 0.0f, 0, false, true,
        true, 0.036f, true, false, ""), {"cotton", "knitted", "polyester"},
        {"cropped"});

    // --- Jackets / coats (8) --------------------------------------------
    registerTop(addFullTop(
        "garment.top.jacket.denim", "Denim Jacket", GarmentSubcategory::Jacket,
        GarmentLayerClass::Outer,
        "Structured denim jacket with folded collar, button front, chest pockets and cuffs.",
        "design.jacket.denim", GarmentFitProfile::Regular, 0.0028f, "denim",
        glm::vec3(0.22f, 0.32f, 0.46f), 0.60f, 1.01f, 1.01f, 0.51f, 1.02f, 0.114f,
        0.0f, false, 1.0f, 1, 0.045f, true, 0.026f, true, 0.085f, 1, false, true,
        true, 0.020f, false, true, "pocket.chest"), outerMaterials,
        {"denim", "jacket"});
    registerTop(addFullTop(
        "garment.top.jacket.leather", "Leather Jacket", GarmentSubcategory::Jacket,
        GarmentLayerClass::Outer,
        "Fitted leather jacket with lapel collar, asymmetric front zipper, zipped cuffs and pockets.",
        "design.jacket.leather", GarmentFitProfile::Fitted, 0.0022f, "leather",
        glm::vec3(0.10f, 0.09f, 0.08f), 0.58f, 0.97f, 0.97f, 0.51f, 0.98f, 0.112f,
        0.0f, false, 1.0f, 2, 0.055f, true, 0.026f, false, 0.0f, 0, true, true,
        true, 0.020f, false, true, "pocket.chest"), outerMaterials,
        {"leather", "jacket"});
    registerTop(addFullTop(
        "garment.top.jacket.bomber", "Bomber Jacket", GarmentSubcategory::Jacket,
        GarmentLayerClass::Outer,
        "Blouson bomber with ribbed collar, zip front, ribbed cuffs and gathered waist hem.",
        "design.jacket.bomber", GarmentFitProfile::Regular, 0.0030f, "polyester",
        glm::vec3(0.18f, 0.24f, 0.22f), 0.58f, 1.04f, 1.03f, 0.50f, 1.02f, 0.114f,
        0.0f, false, 1.0f, 1, 0.034f, true, 0.026f, false, 0.0f, 0, true, true,
        true, 0.044f, true, true, "pocket.bomber"), outerMaterials,
        {"bomber", "zip"});
    {
        GarmentDefinition varsity = addFullTop(
            "garment.top.jacket.varsity", "Varsity Jacket",
            GarmentSubcategory::Jacket, GarmentLayerClass::Outer,
            "Varsity jacket with wool torso, leather sleeves, striped rib collar/cuffs/hem and snap front.",
            "design.jacket.varsity", GarmentFitProfile::Regular, 0.0036f,
            "wool", glm::vec3(0.16f, 0.20f, 0.36f), 0.60f, 1.04f, 1.03f,
            0.51f, 1.04f, 0.114f, 0.0f, false, 1.0f, 1, 0.034f, true, 0.026f,
            true, 0.085f, 1, false, true, true, 0.042f, true, true,
            "pocket.varsity");
        varsity.materialSlots.push_back(makeSlot(
            "sleeve", "leather", glm::vec3(0.76f, 0.74f, 0.68f)));
        if (GarmentComponent* sleeve = varsity.findComponent("sleeve"))
            sleeve->materialSlot = "sleeve";
        registerTop(varsity, outerMaterials, {"varsity", "letterman"});
    }
    registerTop(addFullTop(
        "garment.top.jacket.casual", "Lightweight Casual Jacket",
        GarmentSubcategory::Jacket, GarmentLayerClass::Outer,
        "Lightweight shell jacket with stand collar, zip front, cuffs and straight hem.",
        "design.jacket.casual", GarmentFitProfile::Loose, 0.0018f, "polyester",
        glm::vec3(0.26f, 0.30f, 0.32f), 0.61f, 1.05f, 1.04f, 0.51f, 1.05f, 0.114f,
        0.0f, false, 1.0f, 1, 0.040f, true, 0.026f, false, 0.0f, 0, true, true,
        true, 0.020f, false, true, "pocket.casual"), outerMaterials,
        {"casual", "shell"});
    registerTop(addFullTop(
        "garment.top.jacket.hooded", "Hooded Jacket", GarmentSubcategory::Jacket,
        GarmentLayerClass::Outer,
        "Hooded zip jacket with hood volume, front zipper, cuffs and cargo-style pockets.",
        "design.jacket.hooded", GarmentFitProfile::Regular, 0.0032f, "polyester",
        glm::vec3(0.20f, 0.26f, 0.24f), 0.63f, 1.03f, 1.03f, 0.52f, 1.03f, 0.114f,
        0.0f, true, 1.02f, -1, 0.032f, true, 0.026f, false, 0.0f, 0, true, true,
        true, 0.032f, false, true, "pocket.hooded"), outerMaterials,
        {"hooded", "jacket"});
    registerTop(addFullTop(
        "garment.top.coat.winter", "Long Winter Coat", GarmentSubcategory::Coat,
        GarmentLayerClass::Outer,
        "Long heavy wool winter coat with broad lapels, double-breasted buttons, long sleeves and pockets.",
        "design.coat.winter", GarmentFitProfile::Loose, 0.0060f, "wool",
        glm::vec3(0.24f, 0.22f, 0.24f), 0.96f, 1.04f, 1.03f, 0.53f, 1.05f, 0.118f,
        0.0f, false, 1.0f, 2, 0.065f, true, 0.030f, true, 0.10f, 2, false, true,
        true, 0.030f, false, true, "pocket.coat"), outerMaterials,
        {"coat", "winter", "long"});
    {
        GarmentDefinition trench = addFullTop(
            "garment.top.coat.trench", "Belted Trench Coat",
            GarmentSubcategory::Coat, GarmentLayerClass::Outer,
            "Long belted trench coat with lapels, double-breasted buttons, cuffs and waist belt.",
            "design.coat.trench", GarmentFitProfile::Regular, 0.0030f,
            "cotton", glm::vec3(0.62f, 0.54f, 0.38f), 0.98f, 1.02f, 1.01f,
            0.53f, 1.02f, 0.116f, 0.0f, false, 1.0f, 2, 0.060f, true, 0.030f,
            true, 0.10f, 2, false, true, true, 0.030f, false, true,
            "pocket.trench");
        trench.attachmentRegions.push_back("waist");
        GarmentComponent& belt = addComponent(
            trench, "belt", GarmentComponentType::BeltBand, "waist", false,
            "body");
        belt.mirrored = false;
        belt.setParameter("height", 0.040f);
        GarmentComponent& buckle = addComponent(
            trench, "buckle", GarmentComponentType::BeltBuckle, "waist", false,
            "trim");
        buckle.mirrored = false;
        registerTop(trench, outerMaterials, {"coat", "trench", "belt"});
    }

    // --- Shorts (4) -----------------------------------------------------
    auto registerTrousers = [&](GarmentDefinition def,
                                const std::vector<std::string>& mats,
                                const std::vector<std::string>& tags = {}) {
        std::string error;
        catalogue.add(makeEntry(def, mats, tags), &error);
    };
    registerTrousers(addTrousersDef(
        "garment.bottom.shorts.casual", "Casual Shorts", GarmentSubcategory::Shorts,
        "Knee-length casual shorts with straight legs and elastic waistband.",
        "design.shorts.casual", GarmentFitProfile::Regular, 0.0020f, "cotton",
        glm::vec3(0.58f, 0.56f, 0.48f), 0.20f, 0.045f, 0.32f, 1.0f, 1.0f, 1.0f, 1.0f,
        1.06f, false, true, false, "body"), trouserMaterials, {"shorts"});
    registerTrousers(addTrousersDef(
        "garment.bottom.shorts.denim", "Denim Shorts", GarmentSubcategory::Shorts,
        "Denim shorts with heavier fabric, button waistband and back pockets.",
        "design.shorts.denim", GarmentFitProfile::Regular, 0.0026f, "denim",
        glm::vec3(0.24f, 0.34f, 0.48f), 0.20f, 0.040f, 0.30f, 0.98f, 0.98f, 0.98f,
        0.98f, 1.02f, false, true, true, "body"), trouserMaterials, {"denim", "shorts"});
    registerTrousers(addTrousersDef(
        "garment.bottom.shorts.athletic", "Athletic Shorts", GarmentSubcategory::Shorts,
        "Loose lightweight athletic shorts with wide leg openings and tall elastic waistband.",
        "design.shorts.athletic", GarmentFitProfile::Loose, 0.0012f, "polyester",
        glm::vec3(0.12f, 0.12f, 0.14f), 0.19f, 0.055f, 0.27f, 1.04f, 1.02f, 1.02f,
        1.04f, 1.16f, false, false, false, "body"), trouserMaterials, {"sport", "shorts"});
    registerTrousers(addTrousersDef(
        "garment.bottom.shorts.cargo", "Cargo Shorts", GarmentSubcategory::Shorts,
        "Loose cargo shorts with bellows thigh pockets and wider leg openings.",
        "design.shorts.cargo", GarmentFitProfile::Loose, 0.0026f, "cotton",
        glm::vec3(0.46f, 0.44f, 0.34f), 0.21f, 0.048f, 0.34f, 1.05f, 1.04f, 1.02f,
        1.04f, 1.10f, true, true, false, "body"), trouserMaterials, {"cargo", "shorts"});

    // --- Trousers (6) ---------------------------------------------------
    registerTrousers(addTrousersDef(
        "garment.bottom.jeans.slim", "Slim Jeans", GarmentSubcategory::Trousers,
        "Slim tapered jeans with narrow thigh/knee/calf and close leg opening.",
        "design.jeans.slim", GarmentFitProfile::Fitted, 0.0024f, "denim",
        glm::vec3(0.16f, 0.22f, 0.34f), 0.19f, 0.040f, 0.85f, 0.92f, 0.93f, 0.88f,
        0.85f, 0.82f, false, true, true, "body"), trouserMaterials,
        {"jeans", "slim"});
    registerTrousers(addTrousersDef(
        "garment.bottom.jeans.regular", "Regular Jeans", GarmentSubcategory::Trousers,
        "Regular straight jeans with classic waist, straight knee and moderate leg opening.",
        "design.jeans.regular", GarmentFitProfile::Regular, 0.0025f, "denim",
        glm::vec3(0.20f, 0.27f, 0.40f), 0.20f, 0.042f, 0.84f, 1.0f, 1.0f, 0.96f,
        0.94f, 0.92f, false, true, true, "body"), trouserMaterials,
        {"jeans", "regular"});
    registerTrousers(addTrousersDef(
        "garment.bottom.trousers.straight", "Straight-Leg Trousers",
        GarmentSubcategory::Trousers,
        "Straight-leg tailored trousers with even leg width and standard waistband.",
        "design.trousers.straight", GarmentFitProfile::Regular, 0.0018f, "cotton",
        glm::vec3(0.34f, 0.34f, 0.36f), 0.20f, 0.038f, 0.84f, 1.02f, 1.0f, 1.0f,
        1.0f, 1.0f, false, true, true, "body"), trouserMaterials,
        {"trousers", "straight"});
    registerTrousers(addTrousersDef(
        "garment.bottom.trousers.loose", "Loose-Fit Trousers",
        GarmentSubcategory::Trousers,
        "Loose relaxed trousers with wider thigh, knee, calf and leg opening.",
        "design.trousers.loose", GarmentFitProfile::Loose, 0.0025f, "cotton",
        glm::vec3(0.38f, 0.36f, 0.32f), 0.22f, 0.044f, 0.84f, 1.12f, 1.12f, 1.08f,
        1.08f, 1.10f, false, true, false, "body"), trouserMaterials,
        {"trousers", "loose"});
    registerTrousers(addTrousersDef(
        "garment.bottom.trousers.cargo", "Cargo Trousers",
        GarmentSubcategory::Trousers,
        "Utility cargo trousers with large bellows thigh pockets and relaxed leg volume.",
        "design.trousers.cargo", GarmentFitProfile::Loose, 0.0030f, "cotton",
        glm::vec3(0.28f, 0.30f, 0.24f), 0.21f, 0.046f, 0.84f, 1.06f, 1.06f, 1.04f,
        1.02f, 1.05f, true, true, false, "body"), trouserMaterials,
        {"cargo", "utility"});
    registerTrousers(addTrousersDef(
        "garment.bottom.trousers.formal", "Formal Trousers",
        GarmentSubcategory::Trousers,
        "Slim formal trousers with high-rise waistband, tapered leg and clean front pockets.",
        "design.trousers.formal", GarmentFitProfile::Fitted, 0.0016f, "wool",
        glm::vec3(0.14f, 0.14f, 0.16f), 0.19f, 0.034f, 0.85f, 0.98f, 0.98f, 0.94f,
        0.90f, 0.86f, false, true, true, "body"), trouserMaterials,
        {"formal"});

    // --- Footwear (7) ---------------------------------------------------
    auto registerShoe = [&](GarmentDefinition def,
                            const std::vector<std::string>& mats,
                            const std::vector<std::string>& tags = {}) {
        std::string error;
        catalogue.add(makeEntry(def, mats, tags), &error);
    };
    auto shoeDef = [&](const std::string& id, const std::string& name,
                       GarmentSubcategory subcat, const std::string& desc,
                       const std::string& design, GarmentFitProfile fit,
                       float soleHeight, float heelHeight, float toeSpring,
                       float length, float width, float upperHeight,
                       float toeScale, float shaftHeight,
                       const std::string& upperProfile,
                       const std::string& soleProfile,
                       const glm::vec3& upperColor,
                       const glm::vec3& soleColor) {
        GarmentDefinition def = baseDefinition(
            id, name, subcat, GarmentLayerClass::Footwear,
            kGarmentCoverSlotFeet, desc, design, fit, 0.0024f,
            upperProfile, upperColor);
        def.attachmentRegions = {"foot", "ankle"};
        def.materialSlots.push_back(makeSlot("upper", upperProfile, upperColor));
        def.materialSlots.push_back(makeSlot("sole", soleProfile, soleColor));
        addShoe(def, soleHeight, heelHeight, toeSpring, length, width,
                upperHeight, toeScale, shaftHeight, "upper", "sole");
        // ── Reusable footwear construction details ──────────────────────
        const bool running = id.find("running") != std::string::npos;
        const bool formal = subcat == GarmentSubcategory::FormalShoes ||
                            id.find("formal") != std::string::npos;
        const bool boot = subcat == GarmentSubcategory::Boots ||
                          shaftHeight > 0.075f;
        const bool highTop = id.find("high") != std::string::npos;
        def.materialSlots.push_back(makeSlot(
            "trim", formal || boot ? "leather" : "synthetic",
            formal ? glm::vec3(0.07f, 0.065f, 0.06f)
                   : (running ? glm::vec3(0.84f, 0.86f, 0.88f)
                              : glm::vec3(0.78f, 0.78f, 0.74f))));
        auto addShoePart = [&](const std::string& partId,
                               GarmentComponentType type,
                               const std::string& mat) -> GarmentComponent& {
            GarmentComponent& c = addComponent(def, partId, type, "foot", true,
                                               mat);
            c.setParameter("soleHeight", soleHeight);
            c.setParameter("length", length);
            c.setParameter("width", width);
            c.setParameter("upperHeight", upperHeight);
            return c;
        };
        GarmentComponent& tongue = addShoePart("tongue",
            GarmentComponentType::ShoeTongue, "upper");
        tongue.setParameter("width", width * (formal ? 0.54f : 0.62f));
        tongue.setParameter("length", length * (boot ? 0.44f : 0.36f));
        tongue.setParameter("offsetY", boot ? 0.012f : 0.0f);
        GarmentComponent& laces = addShoePart("laces",
            GarmentComponentType::ShoeLace, "trim");
        laces.setParameter("laceCount", formal ? 3.0f : (boot ? 5.0f : 4.0f));
        laces.setParameter("spacing", running ? 0.012f : 0.014f);
        laces.setParameter("offsetY", boot ? 0.010f : 0.0f);
        GarmentComponent& toeCap = addShoePart("toe_cap",
            GarmentComponentType::ShoeToeCap,
            running ? "trim" : "upper");
        toeCap.setParameter("widthScale", running ? 0.96f : 0.90f);
        toeCap.setParameter("heightScale", running ? 0.64f : 0.58f);
        toeCap.setParameter("lengthScale", formal ? 0.22f : 0.27f);
        GarmentComponent& heel = addShoePart("heel",
            GarmentComponentType::ShoeHeel, "sole");
        heel.setParameter("height", formal ? 0.022f :
            (running ? 0.026f : (boot ? heelHeight + 0.008f : 0.016f)));
        heel.setParameter("widthScale", formal ? 0.64f : 0.70f);
        heel.setParameter("lengthScale", formal ? 0.20f : 0.24f);
        GarmentComponent& sidePanel = addShoePart("side_panel",
            GarmentComponentType::ShoePanel,
            running || highTop ? "trim" : "upper");
        sidePanel.setParameter("width", width * (running ? 0.40f : 0.30f));
        sidePanel.setParameter("height", upperHeight * (boot ? 0.85f : 0.66f));
        sidePanel.setParameter("thickness", running ? 0.005f : 0.004f);
        sidePanel.setParameter("offsetZ", running ? 0.03f : 0.015f);
        if (boot) {
            GarmentComponent& anklePanel = addShoePart("shaft_panel",
                GarmentComponentType::ShoePanel, "upper");
            anklePanel.setParameter("width", width * 0.34f);
            anklePanel.setParameter("height", upperHeight * 0.62f);
            anklePanel.setParameter("thickness", 0.0045f);
            anklePanel.setParameter("offsetY", shaftHeight * 0.30f);
            anklePanel.setParameter("offsetZ", -0.06f);
            anklePanel.setParameter("face", 1.0f);
        }
        if (running) {
            GarmentComponent& toePanel = addShoePart("toe_panel",
                GarmentComponentType::ShoePanel, "trim");
            toePanel.setParameter("width", width * 0.26f);
            toePanel.setParameter("height", upperHeight * 0.54f);
            toePanel.setParameter("thickness", 0.004f);
            toePanel.setParameter("offsetZ", 0.34f);
        }
        addSeamDetail(def, "stitch.shoe", 8, 1, "", "foot", true,
                      0.0022f, 0.0015f, "trim");
        return def;
    };
    registerShoe(shoeDef(
        "garment.foot.sneaker.low", "Low-Top Sneakers", GarmentSubcategory::Sneakers,
        "Low-top sneaker with flat rubber sole and rounded canvas upper.",
        "design.sneaker.low", GarmentFitProfile::Regular, 0.028f, 0.0f, 0.0f,
        0.265f, 0.10f, 0.85f, 0.95f, 0.0f, "synthetic", "rubber",
        glm::vec3(0.88f, 0.88f, 0.85f), glm::vec3(0.86f, 0.85f, 0.82f)),
        shoeMaterials, {"sneaker", "low-top"});
    registerShoe(shoeDef(
        "garment.foot.sneaker.high", "High-Top Sneakers", GarmentSubcategory::Sneakers,
        "High-top sneaker with extra sole volume, raised collar and ankle shaft.",
        "design.sneaker.high", GarmentFitProfile::Regular, 0.032f, 0.006f, 0.0f,
        0.27f, 0.102f, 1.0f, 0.98f, 0.11f, "synthetic", "rubber",
        glm::vec3(0.16f, 0.18f, 0.22f), glm::vec3(0.90f, 0.89f, 0.86f)),
        shoeMaterials, {"sneaker", "high-top"});
    registerShoe(shoeDef(
        "garment.foot.shoe.running", "Running Shoes", GarmentSubcategory::Sneakers,
        "Running shoe with thick cushioned sole, toe spring and lightweight mesh upper.",
        "design.shoe.running", GarmentFitProfile::Regular, 0.046f, 0.010f, 0.022f,
        0.275f, 0.106f, 0.90f, 0.92f, 0.035f, "synthetic", "rubber",
        glm::vec3(0.12f, 0.38f, 0.52f), glm::vec3(0.82f, 0.84f, 0.86f)),
        shoeMaterials, {"running", "sport"});
    registerShoe(shoeDef(
        "garment.foot.shoe.casual", "Casual Shoes", GarmentSubcategory::CasualShoes,
        "Low casual loafer-style shoe with compact sole and low vamp upper.",
        "design.shoe.casual", GarmentFitProfile::Regular, 0.022f, 0.010f, 0.0f,
        0.26f, 0.097f, 0.78f, 0.85f, 0.0f, "leather", "rubber",
        glm::vec3(0.30f, 0.20f, 0.14f), glm::vec3(0.10f, 0.09f, 0.08f)),
        shoeMaterials, {"casual", "loafer"});
    registerShoe(shoeDef(
        "garment.foot.shoe.formal", "Formal Oxford Shoes", GarmentSubcategory::FormalShoes,
        "Low formal oxford with slim upper, restrained sole and raised heel.",
        "design.shoe.formal", GarmentFitProfile::Fitted, 0.018f, 0.024f, 0.0f,
        0.268f, 0.094f, 0.70f, 0.78f, 0.0f, "leather", "rubber",
        glm::vec3(0.08f, 0.07f, 0.06f), glm::vec3(0.07f, 0.06f, 0.05f)),
        shoeMaterials, {"formal", "oxford"});
    registerShoe(shoeDef(
        "garment.foot.boot.ankle", "Ankle Boots", GarmentSubcategory::Boots,
        "Ankle boot with thick sole, heel and tall leather ankle shaft.",
        "design.boot.ankle", GarmentFitProfile::Regular, 0.032f, 0.016f, 0.0f,
        0.272f, 0.10f, 1.0f, 1.0f, 0.16f, "leather", "rubber",
        glm::vec3(0.16f, 0.11f, 0.08f), glm::vec3(0.08f, 0.07f, 0.06f)),
        shoeMaterials, {"boot", "ankle"});
    registerShoe(shoeDef(
        "garment.foot.boot.work", "Work Boots", GarmentSubcategory::Boots,
        "Heavy work boot with tall shaft, thick lug sole and reinforced toe volume.",
        "design.boot.work", GarmentFitProfile::Regular, 0.038f, 0.012f, 0.0f,
        0.28f, 0.108f, 1.08f, 1.05f, 0.20f, "leather", "rubber",
        glm::vec3(0.26f, 0.18f, 0.10f), glm::vec3(0.10f, 0.09f, 0.08f)),
        shoeMaterials, {"boot", "work"});

    // --- Accessories (6) ------------------------------------------------
    auto registerAccessory = [&](GarmentDefinition def,
                                 const std::vector<std::string>& mats) {
        std::string error;
        catalogue.add(makeEntry(def, mats), &error);
    };
    {
        GarmentDefinition def = baseDefinition(
            "garment.acc.cap.baseball", "Baseball Cap", GarmentSubcategory::Cap,
            GarmentLayerClass::Accessories, kGarmentCoverSlotHead,
            "Structured crown baseball cap with curved peak.",
            "design.cap.baseball", GarmentFitProfile::Regular, 0.0018f,
            "cotton", glm::vec3(0.18f, 0.22f, 0.34f));
        def.attachmentRegions = {"head"};
        addComponent(def, "crown", GarmentComponentType::HatCrown, "head", false)
            .setParameter("style", 0.0f);
        addComponent(def, "brim", GarmentComponentType::HatBrim, "head", false)
            .setParameter("style", 0.0f);
        registerAccessory(def, accessoryMaterials);
    }
    {
        GarmentDefinition def = baseDefinition(
            "garment.acc.cap.beanie", "Knitted Beanie", GarmentSubcategory::Hat,
            GarmentLayerClass::Accessories, kGarmentCoverSlotHead,
            "Fitted knitted beanie cap with rounded crown.",
            "design.hat.beanie", GarmentFitProfile::Fitted, 0.0040f,
            "knitted", glm::vec3(0.46f, 0.24f, 0.18f));
        def.attachmentRegions = {"head"};
        GarmentComponent& crown = addComponent(
            def, "crown", GarmentComponentType::HatCrown, "head", false);
        crown.setParameter("style", 1.0f);
        crown.setParameter("height", 0.135f);
        registerAccessory(def, accessoryMaterials);
    }
    {
        GarmentDefinition def = baseDefinition(
            "garment.acc.hat.widebrim", "Wide-Brim Hat", GarmentSubcategory::Hat,
            GarmentLayerClass::Accessories, kGarmentCoverSlotHead,
            "Wide-brim hat with defined crown and broad flat brim.",
            "design.hat.widebrim", GarmentFitProfile::Regular, 0.0026f,
            "wool", glm::vec3(0.20f, 0.16f, 0.13f));
        def.attachmentRegions = {"head"};
        GarmentComponent& crown = addComponent(
            def, "crown", GarmentComponentType::HatCrown, "head", false);
        crown.setParameter("style", 0.0f);
        crown.setParameter("height", 0.115f);
        GarmentComponent& brim = addComponent(
            def, "brim", GarmentComponentType::HatBrim, "head", false);
        brim.setParameter("style", 1.0f);
        brim.setParameter("width", 0.42f);
        brim.setParameter("depth", 0.42f);
        registerAccessory(def, accessoryMaterials);
    }
    {
        GarmentDefinition def = baseDefinition(
            "garment.acc.belt.classic", "Classic Belt", GarmentSubcategory::Belt,
            GarmentLayerClass::Accessories, kGarmentCoverSlotWaist,
            "Leather waist belt with rectangular buckle.",
            "design.belt.classic", GarmentFitProfile::Regular, 0.0022f,
            "leather", glm::vec3(0.14f, 0.10f, 0.07f));
        def.attachmentRegions = {"waist", "hips"};
        addComponent(def, "band", GarmentComponentType::BeltBand, "waist", false)
            .setParameter("height", 0.036f);
        addComponent(def, "buckle", GarmentComponentType::BeltBuckle, "waist",
                     false);
        registerAccessory(def, accessoryMaterials);
    }
    {
        GarmentDefinition def = baseDefinition(
            "garment.acc.glove.classic", "Leather Gloves", GarmentSubcategory::Gloves,
            GarmentLayerClass::Accessories, kGarmentCoverSlotHands,
            "Full-finger leather glove with thumb, palm shell and wrist opening.",
            "design.glove.classic", GarmentFitProfile::Fitted, 0.0018f,
            "leather", glm::vec3(0.12f, 0.09f, 0.07f));
        def.attachmentRegions = {"hand", "wrist"};
        GarmentComponent& glove = addComponent(
            def, "glove", GarmentComponentType::GloveHand, "hand", true);
        glove.setParameter("width", 0.088f);
        glove.setParameter("length", 0.185f);
        registerAccessory(def, accessoryMaterials);
    }
    {
        GarmentDefinition def = baseDefinition(
            "garment.acc.scarf.wrap", "Wool Scarf", GarmentSubcategory::Scarf,
            GarmentLayerClass::Accessories, kGarmentCoverSlotNeck,
            "Looped neck scarf with two hanging tails and thick wool fold.",
            "design.scarf.wrap", GarmentFitProfile::Loose, 0.0035f, "wool",
            glm::vec3(0.52f, 0.16f, 0.14f));
        def.attachmentRegions = {"neck", "shoulders"};
        GarmentComponent& scarf = addComponent(
            def, "scarf", GarmentComponentType::ScarfLoop, "neck", false);
        scarf.setParameter("thickness", 0.018f);
        scarf.setParameter("loopWidth", 0.078f);
        scarf.setParameter("tailLength", 0.26f);
        scarf.setParameter("tailWidth", 0.070f);
        scarf.setParameter("fringe", 1.0f);
        scarf.setParameter("fringeCount", 3.0f);
        scarf.setParameter("fringeLength", 0.036f);
        registerAccessory(def, accessoryMaterials);
    }
    return catalogue;
}

}  // namespace

GarmentCatalogue GarmentCatalogue::createBuiltin() {
    return buildBuiltinCatalogue();
}

bool GarmentCatalogue::add(const GarmentCatalogueEntry& entry,
                           std::string* error) {
    std::string validationError;
    if (!entry.validate(&validationError)) {
        if (error) *error = validationError;
        return false;
    }
    const std::string& id = entry.definition.id;
    if (entries_.find(id) != entries_.end()) {
        if (error) *error = "duplicate catalogue garment id: " + id;
        return false;
    }
    entries_.emplace(id, entry);
    return true;
}

bool GarmentCatalogue::addDefinition(
    const GarmentDefinition& definition,
    const std::vector<std::string>& compatibleMaterials, std::string* error) {
    GarmentCatalogueEntry entry;
    entry.definition = definition;
    entry.compatibleMaterialProfiles = compatibleMaterials;
    entry.tags = definition.tags;
    entry.thumbnailId = "thumb." + definition.id;
    return add(entry, error);
}

bool GarmentCatalogue::loadDirectory(const std::string& directory,
                                     std::string* error) {
    namespace fs = std::filesystem;
    std::error_code ec;
    if (!fs::is_directory(directory, ec) || ec) {
        if (error) *error = "garment catalogue directory not found: " + directory;
        return false;
    }
    std::vector<fs::path> paths;
    for (const auto& entry : fs::directory_iterator(directory, ec)) {
        if (ec) break;
        if (!entry.is_regular_file(ec) || ec) continue;
        if (entry.path().extension() !=
            std::string(GarmentDocument::kExtension))
            continue;
        paths.push_back(entry.path());
    }
    std::sort(paths.begin(), paths.end());
    GarmentCatalogue loaded;
    loaded.entries_ = entries_;
    for (const fs::path& path : paths) {
        GarmentDocument document;
        std::string loadError;
        if (!document.loadFromFile(path.string(), &loadError)) {
            if (error) *error = "garment asset '" + path.string() + "': " + loadError;
            return false;
        }
        GarmentCatalogueEntry entry;
        entry.definition = document.garment;
        geojson::Value cleanExtras;
        cleanExtras.type = geojson::Value::Type::Object;
        if (entry.definition.extraFields.isObject()) {
            for (const auto& [key, value] :
                 entry.definition.extraFields.object) {
                if (key == "catalogueCompatibleMaterials") {
                    if (value.isArray()) {
                        for (const geojson::Value& item : value.array) {
                            if (item.type == geojson::Value::Type::String &&
                                !item.string.empty())
                                entry.compatibleMaterialProfiles.push_back(
                                    item.string);
                        }
                    }
                } else {
                    documentJsonSetMember(cleanExtras, key, value);
                }
            }
        }
        entry.definition.extraFields = cleanExtras;
        entry.tags = entry.definition.tags;
        if (entry.compatibleMaterialProfiles.empty())
            entry.compatibleMaterialProfiles.push_back("cotton");
        entry.thumbnailId = "thumb." + entry.definition.id;
        std::string addError;
        if (!loaded.add(entry, &addError)) {
            if (error) *error = "garment asset '" + path.string() + "': " + addError;
            return false;
        }
    }
    entries_ = std::move(loaded.entries_);
    return true;
}

bool GarmentCatalogue::exportDirectory(const std::string& directory,
                                       std::string* error) const {
    namespace fs = std::filesystem;
    std::error_code ec;
    fs::create_directories(directory, ec);
    if (ec) {
        if (error) *error = "cannot create catalogue directory: " + ec.message();
        return false;
    }
    for (const auto& [id, entry] : entries_) {
        GarmentDocument document;
        document.garment = entry.definition;
        document.engineVersion = "0.1.0";
        document.createdUtc = "2026-12-29T00:00:00Z";
        geojson::Value extras;
        extras.type = geojson::Value::Type::Object;
        if (document.garment.extraFields.isObject())
            extras = document.garment.extraFields;
        geojson::Value materials;
        materials.type = geojson::Value::Type::Array;
        for (const std::string& material : entry.compatibleMaterialProfiles) {
            geojson::Value value;
            value.type = geojson::Value::Type::String;
            value.string = material;
            materials.array.push_back(std::move(value));
        }
        documentJsonSetMember(extras, "catalogueCompatibleMaterials",
                              std::move(materials));
        document.garment.extraFields = std::move(extras);
        std::string validationError;
        if (!document.validate(&validationError)) {
            if (error) *error = id + ": " + validationError;
            return false;
        }
        std::string safeName = id;
        for (char& c : safeName)
            if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '.' ||
                  c == '-' || c == '_'))
                c = '_';
        const fs::path path = fs::path(directory) / (safeName + ".vkclothing");
        if (!document.saveToFile(path.string(), &validationError)) {
            if (error) *error = path.string() + ": " + validationError;
            return false;
        }
    }
    return true;
}

const GarmentCatalogueEntry* GarmentCatalogue::find(const std::string& id) const {
    const auto it = entries_.find(id);
    return it != entries_.end() ? &it->second : nullptr;
}

std::vector<const GarmentCatalogueEntry*> GarmentCatalogue::entries() const {
    std::vector<const GarmentCatalogueEntry*> out;
    out.reserve(entries_.size());
    for (const auto& [id, entry] : entries_) {
        (void)id;
        out.push_back(&entry);
    }
    return out;
}

std::vector<const GarmentCatalogueEntry*> GarmentCatalogue::query(
    const GarmentCatalogueFilter& filter) const {
    std::vector<const GarmentCatalogueEntry*> out;
    for (const auto& [id, entry] : entries_) {
        const GarmentDefinition& def = entry.definition;
        if (filter.filterCategory && def.category != filter.category) continue;
        if (filter.filterSubcategory &&
            def.subcategory != filter.subcategory)
            continue;
        if (filter.filterFit && !def.supportsFit(filter.fitProfile)) continue;
        if (filter.filterMaterial && !filter.materialProfile.empty()) {
            bool found = false;
            for (const std::string& material : entry.compatibleMaterialProfiles)
                if (material == filter.materialProfile) {
                    found = true;
                    break;
                }
            if (!found) continue;
        }
        if (filter.favoritesOnly &&
            filter.favoriteIds.find(def.id) == filter.favoriteIds.end())
            continue;
        if (!filter.searchText.empty()) {
            bool match = containsCaseInsensitive(def.id, filter.searchText) ||
                         containsCaseInsensitive(def.name, filter.searchText) ||
                         containsCaseInsensitive(def.description,
                                                  filter.searchText) ||
                         containsCaseInsensitive(
                             garmentSubcategoryDisplayName(def.subcategory),
                             filter.searchText) ||
                         containsCaseInsensitive(
                             garmentSubcategoryKey(def.subcategory),
                             filter.searchText);
            for (const std::string& tag : def.tags)
                if (containsCaseInsensitive(tag, filter.searchText))
                    match = true;
            if (!match) continue;
        }
        out.push_back(&entry);
    }
    return out;
}

std::vector<const GarmentCatalogueEntry*> GarmentCatalogue::bySubcategory(
    GarmentSubcategory subcategory) const {
    GarmentCatalogueFilter filter;
    filter.filterSubcategory = true;
    filter.subcategory = subcategory;
    return query(filter);
}

std::vector<const GarmentCatalogueEntry*> GarmentCatalogue::byCategory(
    GarmentCategory category) const {
    GarmentCatalogueFilter filter;
    filter.filterCategory = true;
    filter.category = category;
    return query(filter);
}

std::vector<std::string> GarmentCatalogue::ids() const {
    std::vector<std::string> out;
    out.reserve(entries_.size());
    for (const auto& [id, entry] : entries_) {
        (void)entry;
        out.push_back(id);
    }
    return out;
}
