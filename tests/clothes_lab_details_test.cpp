// CPU contract test for Clothes Lab Phase 8 advanced garment details:
// reusable pockets/buttons/zipper/seam/panel/fold/pleat/drawstring/belt-loop/
// lapel/footwear construction, catalogue application, fitting/deformation,
// serialization and detail LOD simplification.
#include <algorithm>
#include <cmath>
#include <cstring>
#include <iostream>
#include <map>
#include <set>
#include <string>
#include <vector>

#include <glm/gtc/quaternion.hpp>

#include "src/app/controllers/ClothesLabController.hpp"
#include "src/core/clothing/GarmentCatalogue.hpp"
#include "src/core/clothing/GarmentComponentType.hpp"
#include "src/core/clothing/GarmentDetailLod.hpp"
#include "src/core/clothing/GarmentDocument.hpp"
#include "src/core/clothing/OutfitDefinition.hpp"
#include "src/core/io/DocumentJson.hpp"
#include "src/core/io/GeoJsonValue.hpp"
#include "src/core/io/GeoJsonValue.hpp"
#include "src/geometry/clothing/GarmentBodyFitter.hpp"
#include "src/geometry/clothing/GarmentDeformer.hpp"
#include "src/geometry/clothing/GarmentGeometryBuilder.hpp"
#include "src/world/clothing/OutfitRuntime.hpp"
#include "tests/clothes_lab_test_support.hpp"

using namespace std;

static GarmentDefinition baseDef(const string& id, GarmentCategory category,
                                 GarmentLayerClass layer,
                                 GarmentSubcategory subcat) {
    GarmentDefinition def;
    def.id = id;
    def.name = id;
    def.description = id;
    def.designId = "design." + id;
    def.category = category;
    def.subcategory = subcat;
    def.layerClass = layer;
    def.coverageMask = category == GarmentCategory::LowerBody
        ? kGarmentCoverSlotLowerBody
        : kGarmentCoverSlotUpperTorso | kGarmentCoverSlotArms;
    def.materialSlots.push_back(GarmentMaterialSlot{});
    def.materialSlots[0].slot = "body";
    def.materialSlots[0].profile = "cotton";
    def.materialSlots[0].baseColor = glm::vec3(0.5f);
    def.materialSlots.push_back(GarmentMaterialSlot{});
    def.materialSlots[1].slot = "trim";
    def.materialSlots[1].profile = "polyester";
    def.materialSlots[1].baseColor = glm::vec3(0.2f);
    def.attachmentRegions = {"torso", "neck", "shoulders", "waist"};
    def.defaultFit = GarmentFitParameters::forProfile(
        GarmentFitProfile::Regular);
    return def;
}

static GarmentComponent& addTestTorso(GarmentDefinition& def) {
    GarmentComponent torso;
    torso.id = "torso";
    torso.type = GarmentComponentType::TorsoShell;
    torso.materialSlot = "body";
    torso.attachmentRegion = "torso";
    torso.setParameter("length", 0.60f);
    def.components.push_back(torso);
    return def.components.back();
}

static GarmentComponent makeComponent(const string& id,
                                      GarmentComponentType type,
                                      const string& attachment,
                                      bool mirrored = false,
                                      const string& mat = "trim") {
    GarmentComponent c;
    c.id = id;
    c.type = type;
    c.attachmentRegion = attachment;
    c.materialSlot = mat;
    c.mirrored = mirrored;
    return c;
}

static GarmentGeometryTemplate buildDef(const GarmentDefinition& def,
                                        const GarmentBodyMeasurements& body,
                                        const GarmentFitParameters& fit,
                                        GarmentDetailLod lod =
                                            GarmentDetailLod::Close) {
    string error;
    GarmentGeometryTemplate tpl =
        GarmentGeometryBuilder::buildAtDetailLod(def, body, fit, lod, &error);
    if (!tpl.valid())
        clothesCheck(false, def.id + " builds: " + error);
    return tpl;
}

static void testDetailTypesAndKeys() {
    for (uint32_t i = 0;
         i < static_cast<uint32_t>(GarmentComponentType::Count); ++i) {
        const auto type = static_cast<GarmentComponentType>(i);
        const char* key = garmentComponentTypeKey(type);
        clothesCheck(key && string(key) != "unknown",
                     "component type key exists");
        GarmentComponentType parsed = GarmentComponentType::Count;
        clothesCheck(garmentComponentTypeFromKey(key, parsed) && parsed == type,
                     "component type key round-trips");
        clothesCheck(string(garmentComponentTypeDisplayName(type)) != "Unknown",
                     "component type display name exists");
    }
    const set<string> expected = {
        "seam", "panel", "fold", "pleat", "drawstring", "belt_loop", "lapel",
        "shoe_tongue", "shoe_lace", "shoe_toe_cap", "shoe_heel", "shoe_panel"};
    for (const string& key : expected) {
        GarmentComponentType type = GarmentComponentType::Count;
        clothesCheck(garmentComponentTypeFromKey(key.c_str(), type),
                     "new detail type registered: " + key);
    }
    GarmentComponentType parsed = GarmentComponentType::Count;
    clothesCheck(!garmentComponentTypeFromKey("not_a_detail", parsed),
                 "unknown detail type key rejected");
    clothesCheck(!garmentComponentTypeFromKey("pocket", parsed),
                 "unknown pocket alias rejected");
}

static void testCatalogueDetailApplication(const GarmentCatalogue& catalogue) {
    auto def = [&](const char* id) -> const GarmentDefinition& {
        const GarmentCatalogueEntry* e = catalogue.find(id);
        clothesCheck(e != nullptr, string("catalogue has ") + id);
        static GarmentDefinition fallback;
        return e ? e->definition : fallback;
    };
    auto has = [&](const GarmentDefinition& d, const string& comp) {
        return d.findComponent(comp) != nullptr;
    };
    auto param = [&](const GarmentDefinition& d, const string& comp,
                     const char* key, float expected, const string& msg) {
        const GarmentComponent* c = d.findComponent(comp);
        clothesCheck(c && std::abs(c->parameter(key, -999.0f) - expected) <
                             1.0e-4f,
                     msg);
    };

    // T-shirt: neckline, sleeve hems, bottom hem, shoulder seams.
    const GarmentDefinition& tee = def("garment.top.tshirt.crew");
    clothesCheck(has(tee, "collar") && has(tee, "sleeve_hem") &&
                     has(tee, "hem") && has(tee, "seam.shoulder") &&
                     has(tee, "seam.side") && has(tee, "seam.shoulder"),
                 "T-shirt carries neckband, sleeve hems, body hem and seams");
    clothesCheck(tee.findComponent("sleeve_hem")->mirrored,
                 "T-shirt sleeve hems are paired");
    param(tee, "seam.shoulder", "path", 0.0f,
          "T-shirt shoulder seam uses shoulder path");
    // Button-up shirt: collar, placket, buttons, buttonholes, cuffs, pocket, panels.
    const GarmentDefinition& shirt = def("garment.top.shirt.classic");
    const GarmentComponent* shirtButtons = shirt.findComponent("buttons");
    clothesCheck(shirtButtons && shirtButtons->parameter("buttonholes", 0) > 0.5f &&
                     shirtButtons->parameter("style", 0) >= 0.5f,
                 "classic shirt buttons have buttonholes and flat style");
    const GarmentComponent* shirtCuff = shirt.findComponent("cuff");
    clothesCheck(shirtCuff && shirtCuff->parameter("style", 0) >= 0.5f &&
                     shirtCuff->parameter("buttonCount", 0) >= 1.0f,
                 "classic shirt cuffs are buttoned");
    const GarmentComponent* chestPocket = shirt.findComponent("pocket.chest");
    clothesCheck(chestPocket && chestPocket->parameter("flapHeight", 0) > 0.02f &&
                     chestPocket->parameter("topStitch", 0) > 0.5f,
                 "classic shirt chest pocket has flap and topstitch");
    clothesCheck(has(shirt, "panel.yoke") &&
                     has(shirt, "stitch.placket") &&
                     has(shirt, "stitch.yoke"),
                 "classic shirt has back yoke panel and placket/yoke stitching");
    const GarmentDefinition& dressShirt = def("garment.top.shirt.dress");
    const GarmentComponent* dressCollar = dressShirt.findComponent("collar");
    clothesCheck(dressCollar && dressCollar->parameter("style", 0) >= 4.0f &&
                     dressCollar->parameter("buttons", 0) > 0.5f,
                 "formal dress shirt uses spread button-down collar");
    // Hoodie: hood drawstrings, kangaroo pocket, ribbed cuffs/hem, folds.
    const GarmentDefinition& hoodie = def("garment.top.hoodie.pullover");
    const GarmentComponent* kangaroo = hoodie.findComponent("pocket.kangaroo");
    clothesCheck(has(hoodie, "drawstring") && has(hoodie, "fold.waist") &&
                     kangaroo && kangaroo->parameter("style", 0) > 3.5f &&
                     hoodie.findComponent("cuff")->parameter("style", 0) > 2.5f &&
                     hoodie.findComponent("hem")->parameter("style", 0) > 2.5f,
                 "pullover hoodie has drawstrings, kangaroo pocket, ribbed cuffs/hem and waist fold");
    const GarmentComponent* zipHoodie = def("garment.top.hoodie.zip")
                                            .findComponent("zipper");
    clothesCheck(zipHoodie && zipHoodie->parameter("style", 0) >= 0.5f &&
                     zipHoodie->parameter("teeth", 0) > 0.5f,
                 "zip hoodie zipper uses detailed track/teeth settings");
    // Denim jacket: collar, chest pockets/flaps, buttons, panel seams, stitching.
    const GarmentDefinition& denim = def("garment.top.jacket.denim");
    clothesCheck(has(denim, "panel.yoke") && has(denim, "panel.chest") &&
                     has(denim, "stitch.denim.front") &&
                     has(denim, "stitch.denim.side") &&
                     denim.findComponent("pocket.chest")->parameter("flapButton", 0) > 0.5f &&
                     denim.findComponent("buttons")->parameter("style", 0) >= 0.5f,
                 "denim jacket has yoke/chest panels, flapped buttoned pockets, seams and stitching");
    // Leather jacket: lapels, main zipper, pocket zippers, panels, waist adjuster.
    const GarmentDefinition& leather = def("garment.top.jacket.leather");
    clothesCheck(has(leather, "lapel") &&
                     has(leather, "zipper") &&
                     has(leather, "zipper.pocket.left") &&
                     has(leather, "zipper.pocket.right") &&
                     has(leather, "panel.shoulder") &&
                     has(leather, "waist_adjuster") &&
                     has(leather, "stitch.jacket"),
                 "leather jacket has lapel, main/pocket zippers, shoulder panels, waist adjuster and stitching");
    clothesCheck(leather.findComponent("lapel")->type ==
                     GarmentComponentType::Lapel &&
                     leather.findComponent("zipper.pocket.left")->parameter(
                         "offsetX", 0.0f) < -0.05f,
                 "leather pocket zippers are locally offset left/right");
    // Long coat lapels and panels.
    const GarmentDefinition& coat = def("garment.top.coat.winter");
    clothesCheck(coat.findComponent("collar")->parameter("style", 0) > 5.5f &&
                     has(coat, "panel.front") && has(coat, "panel.back") &&
                     coat.findComponent("buttons")->parameter("style", 0) > 1.5f &&
                     has(coat, "stitch.coat"),
                 "winter coat has broad coat lapels, front/back panels, large buttons and stitching");
    // Cargo trousers: waistband, belt loops, front/rear/cargo pockets, fly,
    // knee panels, hems and pleats/seams.
    const GarmentDefinition& cargo = def("garment.bottom.trousers.cargo");
    clothesCheck(has(cargo, "beltloops") && has(cargo, "zipper.fly") &&
                     has(cargo, "seam.outseam") && has(cargo, "seam.inseam") &&
                     has(cargo, "stitch.outseam") &&
                     has(cargo, "panel.knee") && has(cargo, "fold.knee") &&
                     cargo.findComponent("pocket.front")->parameter("style", 0) > 1.5f &&
                     cargo.findComponent("pocket.rear")->parameter("flapButton", 0) > 0.5f &&
                     cargo.findComponent("pocket.cargo")->parameter("style", 0) > 2.5f &&
                     cargo.findComponent("pocket.cargo")->parameter("flapHeight", 0) > 0.04f,
                 "cargo trousers carry belt loops, fly, seams, inset/rear/cargo pockets, knee panels and folds");
    const GarmentDefinition& formalTrousers =
        def("garment.bottom.trousers.formal");
    clothesCheck(has(formalTrousers, "pleat.front") &&
                     formalTrousers.findComponent("pocket.rear")->parameter(
                         "style", 0) > 0.5f,
                 "formal trousers have front pleats and welt rear pockets");
    clothesCheck(formalTrousers.findComponent("hem") != nullptr,
                 "formal trousers retain leg hems");
    // Scarf fringe.
    const GarmentDefinition& scarf = def("garment.acc.scarf.wrap");
    clothesCheck(has(scarf, "scarf") &&
                     scarf.findComponent("scarf")->parameter("fringe", 0) > 0.5f,
                 "wool scarf carries fringed tail hem detail");
    // Footwear construction.
    for (const char* id : {"garment.foot.sneaker.low",
                           "garment.foot.sneaker.high",
                           "garment.foot.shoe.running",
                           "garment.foot.shoe.formal",
                           "garment.foot.boot.ankle",
                           "garment.foot.boot.work"}) {
        const GarmentDefinition& shoe = def(id);
        clothesCheck(has(shoe, "tongue") && has(shoe, "laces") &&
                         has(shoe, "toe_cap") && has(shoe, "heel") &&
                         has(shoe, "side_panel") && has(shoe, "stitch.shoe") &&
                         shoe.findComponent("tongue")->type ==
                             GarmentComponentType::ShoeTongue,
                     string(id) + " has tongue, laces, toe cap, heel, panel and stitch");
    }
    clothesCheck(def("garment.foot.boot.ankle").findComponent("shaft_panel") != nullptr,
                 "ankle boot includes shaft reinforcement panel");
    clothesCheck(def("garment.foot.shoe.running").findComponent("toe_panel") != nullptr,
                 "running shoe includes mesh toe panel");
    clothesCheck(def("garment.foot.shoe.running").findComponent("laces")
                         ->parameter("laceCount", 0) >= 4.0f &&
                     def("garment.foot.shoe.formal").findComponent("laces")
                             ->parameter("laceCount", 0) <= 3.0f,
                 "running and formal shoes use different lace configurations");
    clothesCheck(def("garment.foot.sneaker.high").findComponent("shaft") != nullptr &&
                     def("garment.foot.sneaker.low").findComponent("shaft") == nullptr,
                 "high-top retains tall ankle shaft while low-top has none");
}

static void testDetailGeometryConstruction(const GarmentCatalogue& catalogue) {
    CharacterSkeleton skeleton;
    BodyProportions props;
    props.sanitize();
    GarmentBodyMeasurements body =
        GarmentBodyMeasurements::fromRestPose(skeleton, props);
    GarmentFitParameters fit = GarmentFitParameters::forProfile(
        GarmentFitProfile::Regular);

    // Pocket styles produce distinct geometry and real protruding bodies.
    map<int, uint64_t> pocketHashes;
    map<int, size_t> pocketCounts;
    GarmentDefinition torsoOnly = baseDef(
        "garment.test.torso", GarmentCategory::UpperBody,
        GarmentLayerClass::InnerUpper, GarmentSubcategory::Shirt);
    addTestTorso(torsoOnly);
    const size_t torsoPrimitiveCount =
        buildDef(torsoOnly, body, fit).primitives.size();
    for (int style = 0; style <= 5; ++style) {
        GarmentDefinition def = baseDef("garment.test.pocket", GarmentCategory::UpperBody,
                                        GarmentLayerClass::InnerUpper,
                                        GarmentSubcategory::Shirt);
        addTestTorso(def);
        GarmentComponent pocket = makeComponent(
            "pocket", GarmentComponentType::PocketPatch, "torso", false, "body");
        pocket.parentComponent = "torso";
        pocket.setParameter("width", 0.14f);
        pocket.setParameter("height", 0.14f);
        pocket.setParameter("depth", 0.018f);
        pocket.setParameter("offsetY", 0.18f);
        pocket.setParameter("style", static_cast<float>(style));
        pocket.setParameter("flapHeight", style == 3 || style == 0 ? 0.035f : 0.0f);
        pocket.setParameter("flapButton", style == 3 ? 1.0f : 0.0f);
        pocket.setParameter("topStitch", 1.0f);
        if (style == 4) pocket.setParameter("width", 0.24f);
        def.components.push_back(pocket);
        GarmentGeometryTemplate tpl = buildDef(def, body, fit);
        clothesCheck(tpl.valid() && tpl.groupForComponent("pocket") != 0,
                     "pocket style " + to_string(style) + " builds valid geometry");
        pocketHashes[style] = tpl.computeContentHash();
        pocketCounts[style] = tpl.primitives.size();
        clothesCheck(tpl.primitives.size() > torsoPrimitiveCount,
                     "pocket style " + to_string(style) +
                         " adds detail primitives beyond torso");
    }
    set<uint64_t> uniquePocketHashes;
    for (const auto& [style, hash] : pocketHashes) uniquePocketHashes.insert(hash);
    clothesCheck(uniquePocketHashes.size() == 6u,
                 "all six pocket construction styles compile to distinct geometry");
    clothesCheck(pocketCounts[3] > pocketCounts[0] &&
                     pocketCounts[2] > pocketCounts[0],
                 "cargo/inset pockets add gusset/frame construction primitives");

    // Button rows: count/spacing/rows/buttonholes.
    auto buttonDef = [&](float spacing, int count, int rows, bool holes,
                         int style) {
        GarmentDefinition def = baseDef("garment.test.buttons",
                                        GarmentCategory::UpperBody,
                                        GarmentLayerClass::InnerUpper,
                                        GarmentSubcategory::Shirt);
        addTestTorso(def);
        GarmentComponent buttons = makeComponent(
            "buttons", GarmentComponentType::ButtonRow, "torso");
        buttons.parentComponent = "torso";
        buttons.setParameter("spacing", spacing);
        buttons.setParameter("count", static_cast<float>(count));
        buttons.setParameter("rows", static_cast<float>(rows));
        buttons.setParameter("startOffset", 0.08f);
        buttons.setParameter("radius", style == 2 ? 0.012f : 0.008f);
        buttons.setParameter("style", static_cast<float>(style));
        if (holes) buttons.setParameter("buttonholes", 1.0f);
        def.components.push_back(buttons);
        return def;
    };
    GarmentGeometryTemplate btnDense = buildDef(buttonDef(0.05f, 4, 1, true, 1), body, fit);
    GarmentGeometryTemplate btnSparse = buildDef(buttonDef(0.11f, 2, 1, false, 1), body, fit);
    clothesCheck(btnDense.primitives.size() > btnSparse.primitives.size() + 3,
                 "dense button row with buttonholes adds bounded primitives");
    GarmentGeometryTemplate btnDouble = buildDef(buttonDef(0.06f, 3, 2, false, 2), body, fit);
    clothesCheck(btnDouble.primitives.size() > btnSparse.primitives.size(),
                 "double-row large buttons add columns");
    clothesCheck(btnDense.computeContentHash() != btnSparse.computeContentHash(),
                 "button layout parameters change geometry identity");
    GarmentGeometryTemplate btnSimplified = buildDef(
        buttonDef(0.05f, 4, 1, true, 1), body, fit, GarmentDetailLod::Normal);
    clothesCheck(btnSimplified.primitives.size() < btnDense.primitives.size(),
                 "ButtonRow Normal LOD removes buttonhole micro-primitives");

    // Zipper: basic vs teeth/openness/pull, bounded repeated teeth.
    auto zipperDef = [&](int style, bool teeth, float openness) {
        GarmentDefinition def = baseDef("garment.test.zipper",
                                        GarmentCategory::UpperBody,
                                        GarmentLayerClass::Outer,
                                        GarmentSubcategory::Jacket);
        addTestTorso(def);
        GarmentComponent zipper = makeComponent(
            "zipper", GarmentComponentType::Zipper, "torso");
        zipper.parentComponent = "torso";
        zipper.setParameter("width", 0.016f);
        zipper.setParameter("style", static_cast<float>(style));
        if (teeth) {
            zipper.setParameter("teeth", 1.0f);
            zipper.setParameter("toothCount", 8.0f);
        }
        zipper.setParameter("openness", openness);
        def.components.push_back(zipper);
        return def;
    };
    GarmentGeometryTemplate zipBasic = buildDef(zipperDef(0, false, 0.0f), body, fit);
    GarmentGeometryTemplate zipTeeth = buildDef(zipperDef(1, true, 0.0f), body, fit);
    GarmentGeometryTemplate zipOpen = buildDef(zipperDef(1, true, 0.8f), body, fit);
    clothesCheck(zipBasic.groupForComponent("zipper") != 0 &&
                     zipTeeth.groupForComponent("zipper") != 0,
                 "zipper component builds valid geometry");
    clothesCheck(zipTeeth.primitives.size() > zipBasic.primitives.size() &&
                     zipTeeth.primitives.size() - zipBasic.primitives.size() <= 10u,
                 "zipper teeth add bounded compact repeated primitives");
    clothesCheck(zipOpen.computeContentHash() != zipTeeth.computeContentHash(),
                 "zipper openness changes geometry");
    GarmentGeometryTemplate zipFar = buildDef(zipperDef(1, true, 0.0f), body,
                                              fit, GarmentDetailLod::Distant);
    clothesCheck(zipFar.primitives.size() < zipTeeth.primitives.size(),
                 "zipper Distant LOD removes micro teeth");

    // Seam/stitch paths and parameters.
    auto seamDef = [&](int path, int style, float width, int dashes) {
        GarmentDefinition def = baseDef("garment.test.seam",
                                        GarmentCategory::UpperBody,
                                        GarmentLayerClass::InnerUpper,
                                        GarmentSubcategory::Shirt);
        addTestTorso(def);
        GarmentComponent seam = makeComponent(
            "seam", GarmentComponentType::Seam, "torso");
        seam.parentComponent = "torso";
        seam.setParameter("path", static_cast<float>(path));
        seam.setParameter("style", static_cast<float>(style));
        seam.setParameter("width", width);
        seam.setParameter("depth", 0.0025f);
        if (style >= 1) {
            seam.setParameter("dashes", static_cast<float>(dashes));
            seam.setParameter("stitchLength", 0.009f);
        }
        def.components.push_back(seam);
        return def;
    };
    GarmentGeometryTemplate seamBody = buildDef(seamDef(6, 0, 0.005f, 0), body, fit);
    GarmentGeometryTemplate seamStitch = buildDef(seamDef(6, 1, 0.004f, 8), body, fit);
    GarmentGeometryTemplate seamStitch2 = buildDef(seamDef(6, 1, 0.004f, 4), body, fit);
    GarmentGeometryTemplate seamShoulder = buildDef(seamDef(1, 0, 0.006f, 0), body, fit);
    clothesCheck(seamBody.groupForComponent("seam") != 0 &&
                     seamStitch.groupForComponent("seam") != 0,
                 "seam ridge and stitch line compile");
    clothesCheck(seamStitch.primitives.size() > seamBody.primitives.size(),
                 "topstitch line expands into bounded dash primitives");
    clothesCheck(seamStitch.primitives.size() <=
                     seamStitch2.primitives.size() + 4u,
                 "stitch dash count is bounded and responds to parameters");
    clothesCheck(seamStitch.computeContentHash() != seamStitch2.computeContentHash() &&
                     seamBody.computeContentHash() != seamShoulder.computeContentHash(),
                 "seam path/dash parameters alter geometry");
    GarmentGeometryTemplate seamFar = buildDef(seamDef(6, 1, 0.004f, 8), body,
                                               fit, GarmentDetailLod::Distant);
    clothesCheck(seamFar.groupForComponent("seam") == 0,
                 "Distant LOD drops pure decorative stitch lines");

    // Collar styles 0..7 distinct; lapel component.
    set<uint64_t> collarHashes;
    for (int style = 0; style <= 7; ++style) {
        GarmentDefinition def = baseDef("garment.test.collar",
                                        GarmentCategory::UpperBody,
                                        GarmentLayerClass::InnerUpper,
                                        GarmentSubcategory::Shirt);
        addTestTorso(def);
        GarmentComponent collar = makeComponent(
            "collar", GarmentComponentType::Collar, "neck", false, "body");
        collar.setParameter("style", static_cast<float>(style));
        collar.setParameter("height", style == 7 ? 0.07f : 0.045f);
        collar.setParameter("lapelWidth", 0.055f);
        collar.setParameter("lapelLength", 0.16f);
        def.components.push_back(collar);
        GarmentGeometryTemplate tpl = buildDef(def, body, fit);
        clothesCheck(tpl.valid() && tpl.groupForComponent("collar") != 0,
                     "collar style " + to_string(style) + " compiles");
        collarHashes.insert(tpl.computeContentHash());
        // Collar must sit around the neck, not fill the head centre.
        const glm::vec3 neckCenter(0.0f, body.neck.y - 0.025f, 0.0f);
        clothesCheck(tpl.evaluate(neckCenter) > 0.0f,
                     "collar style " + to_string(style) +
                         " leaves neck interior open");
    }
    clothesCheck(collarHashes.size() == 8u,
                 "eight collar/lapel styles produce distinct geometries");
    GarmentGeometryTemplate lapelTpl = buildDef(
        [&]() {
            GarmentDefinition def = baseDef("garment.test.lapel",
                                            GarmentCategory::UpperBody,
                                            GarmentLayerClass::Outer,
                                            GarmentSubcategory::Jacket);
            addTestTorso(def);
            GarmentComponent lapel = makeComponent(
                "lapel", GarmentComponentType::Lapel, "neck", false, "body");
            lapel.parentComponent = "torso";
            lapel.setParameter("style", 1.0f);
            lapel.setParameter("height", 0.18f);
            lapel.setParameter("width", 0.065f);
            def.components.push_back(lapel);
            return def;
        }(),
        body, fit);
    clothesCheck(lapelTpl.valid() && lapelTpl.groupForComponent("lapel") != 0,
                 "standalone peak lapel compiles as its own reusable component");

    // Cuff/hem/waistband styles.
    set<uint64_t> cuffHashes;
    for (int style = 0; style <= 4; ++style) {
        GarmentDefinition def = baseDef("garment.test.cuff",
                                        GarmentCategory::UpperBody,
                                        GarmentLayerClass::InnerUpper,
                                        GarmentSubcategory::Shirt);
        addTestTorso(def);
        GarmentComponent cuff = makeComponent(
            "cuff", GarmentComponentType::Cuff, "wrist", true, "body");
        cuff.parentComponent = "sleeve";
        cuff.setParameter("style", static_cast<float>(style));
        cuff.setParameter("height", 0.035f);
        cuff.setParameter("buttonCount", 1.0f);
        def.components.push_back(cuff);
        // Add a sleeve anchor so the cuff has a realistic parent ring.
        GarmentComponent sleeve = makeComponent(
            "sleeve", GarmentComponentType::Sleeve, "upper_arm", true, "body");
        sleeve.setParameter("length", 0.50f);
        def.components.insert(def.components.begin() + 1, sleeve);
        GarmentGeometryTemplate tpl = buildDef(def, body, fit);
        clothesCheck(tpl.valid() && tpl.groupForComponent("cuff.left") != 0 &&
                         tpl.groupForComponent("cuff.right") != 0,
                     "cuff style " + to_string(style) + " builds paired rings");
        cuffHashes.insert(tpl.computeContentHash());
    }
    clothesCheck(cuffHashes.size() == 5u,
                 "five cuff/hem profile styles produce distinct geometries");

    // Belt loops/folds/pleats/drawstring fringes.
    GarmentDefinition lower = baseDef("garment.test.loops",
                                      GarmentCategory::LowerBody,
                                      GarmentLayerClass::LowerBody,
                                      GarmentSubcategory::Trousers);
    addTestTorso(lower);
    lower.components[0].setParameter("lowerBody", 1.0f);
    lower.attachmentRegions = {"pelvis", "waist"};
    GarmentComponent loops = makeComponent(
        "beltloops", GarmentComponentType::BeltLoop, "waist", false, "body");
    loops.setParameter("count", 5.0f);
    lower.components.push_back(loops);
    GarmentComponent pleat = makeComponent(
        "pleat", GarmentComponentType::Pleat, "waist", false, "body");
    pleat.setParameter("count", 2.0f);
    pleat.setParameter("length", 0.22f);
    lower.components.push_back(pleat);
    GarmentGeometryTemplate lowerTpl = buildDef(lower, body, fit);
    clothesCheck(lowerTpl.valid() && lowerTpl.groupForComponent("beltloops") != 0 &&
                     lowerTpl.groupForComponent("pleat") != 0,
                 "belt loops and trouser pleats compile");

    GarmentDefinition upper = baseDef("garment.test.folds",
                                      GarmentCategory::UpperBody,
                                      GarmentLayerClass::Mid,
                                      GarmentSubcategory::Hoodie);
    addTestTorso(upper);
    GarmentComponent fold = makeComponent(
        "fold", GarmentComponentType::Fold, "torso", false, "body");
    fold.parentComponent = "torso";
    fold.setParameter("count", 4.0f);
    fold.setParameter("length", 0.25f);
    upper.components.push_back(fold);
    GarmentComponent draw = makeComponent(
        "drawstring", GarmentComponentType::Drawstring, "neck");
    draw.setParameter("length", 0.22f);
    draw.setParameter("separation", 0.08f);
    draw.setParameter("eyelets", 1.0f);
    upper.components.push_back(draw);
    GarmentGeometryTemplate upperTpl = buildDef(upper, body, fit);
    clothesCheck(upperTpl.valid() && upperTpl.groupForComponent("fold") != 0 &&
                     upperTpl.groupForComponent("drawstring") != 0,
                 "constructed folds and drawstrings compile");
    GarmentDefinition upperNoEyes = upper;
    upperNoEyes.findComponent("drawstring")->setParameter("eyelets", 0.0f);
    GarmentGeometryTemplate upperNoEyesTpl = buildDef(upperNoEyes, body, fit);
    clothesCheck(upperNoEyesTpl.primitives.size() < upperTpl.primitives.size(),
                 "drawstring eyelets are optional");
    GarmentDefinition upperFar = upper;
    upperFar.findComponent("drawstring")->setParameter("agletLength", 0.04f);
    GarmentGeometryTemplate upperFarClose = buildDef(upperFar, body, fit);
    GarmentGeometryTemplate upperFarLod = buildDef(upperFar, body, fit,
                                                  GarmentDetailLod::Distant);
    clothesCheck(upperFarLod.primitives.size() <= upperFarClose.primitives.size(),
                 "Distant LOD simplifies drawstring micro details");

    // Scarf fringe geometry.
    GarmentDefinition scarf = baseDef("garment.test.scarf",
                                      GarmentCategory::Accessories,
                                      GarmentLayerClass::Accessories,
                                      GarmentSubcategory::Scarf);
    scarf.materialSlots[0].profile = "wool";
    GarmentComponent scarfComp = makeComponent(
        "scarf", GarmentComponentType::ScarfLoop, "neck", false, "body");
    scarfComp.setParameter("tailLength", 0.26f);
    scarf.components.push_back(scarfComp);
    GarmentGeometryTemplate scarfNoFringe = buildDef(scarf, body, fit);
    scarf.components[0].setParameter("fringe", 1.0f);
    scarf.components[0].setParameter("fringeCount", 3.0f);
    GarmentGeometryTemplate scarfFringe = buildDef(scarf, body, fit);
    clothesCheck(scarfFringe.primitives.size() > scarfNoFringe.primitives.size() &&
                     scarfFringe.boundsMin.y < scarfNoFringe.boundsMin.y,
                 "scarf fringe adds hem tassels extending below the tails");

    GarmentDefinition hood = baseDef("garment.test.hood",
                                     GarmentCategory::UpperBody,
                                     GarmentLayerClass::Mid,
                                     GarmentSubcategory::Hoodie);
    addTestTorso(hood);
    GarmentComponent hoodComp = makeComponent(
        "hood", GarmentComponentType::Hood, "head", false, "body");
    hoodComp.setParameter("volumeScale", 1.05f);
    hood.components.push_back(hoodComp);
    GarmentGeometryTemplate hoodTpl = buildDef(hood, body, fit);
    clothesCheck(hoodTpl.valid() && hoodTpl.groupForComponent("hood") != 0 &&
                     hoodTpl.boundsMax.y > body.head.y + 0.05f,
                 "hood volume compiles over the head attachment");

    // Footwear component geometry across styles.
    for (const char* id : {"garment.foot.sneaker.low",
                           "garment.foot.sneaker.high",
                           "garment.foot.shoe.running",
                           "garment.foot.shoe.formal",
                           "garment.foot.boot.ankle"}) {
        const GarmentCatalogueEntry* entry = catalogue.find(id);
        clothesCheck(entry != nullptr, string("shoe entry exists: ") + id);
        if (!entry) continue;
        GarmentGeometryTemplate tpl = buildDef(entry->definition, body,
                                               entry->definition.defaultFit);
        clothesCheck(tpl.valid() &&
                         tpl.groupForComponent("sole.left") != 0 &&
                         tpl.groupForComponent("upper.left") != 0 &&
                         tpl.groupForComponent("tongue.left") != 0 &&
                         tpl.groupForComponent("laces.left") != 0 &&
                         tpl.groupForComponent("toe_cap.left") != 0 &&
                         tpl.groupForComponent("heel.left") != 0 &&
                         tpl.groupForComponent("side_panel.left") != 0,
                     string(id) + " compiles sole/upper/tongue/laces/toe cap/heel/panel");
        int lacesGroup = static_cast<int>(tpl.groupForComponent("laces.left"));
        size_t lacePrims = 0;
        for (const CharacterPrimitive& p : tpl.primitives)
            if (p.surfaceGroup == static_cast<uint32_t>(lacesGroup)) ++lacePrims;
        clothesCheck(lacePrims >= 2 && lacePrims <= 12,
                     string(id) + " laces stay compact/bounded");
    }
}

static void testFittingDeformationSerializationAndLod(
    const GarmentCatalogue& catalogue, const GarmentFabricLibrary& fabrics) {
    const GarmentCatalogueEntry* denimEntry =
        catalogue.find("garment.top.jacket.denim");
    const GarmentCatalogueEntry* cargoEntry =
        catalogue.find("garment.bottom.trousers.cargo");
    const GarmentCatalogueEntry* bootEntry =
        catalogue.find("garment.foot.boot.ankle");
    clothesCheck(denimEntry && cargoEntry && bootEntry,
                 "detailed catalogue entries available");
    if (!denimEntry || !cargoEntry || !bootEntry) return;

    // Fit response to body proportions, preserving detail groups.
    CharacterSkeleton skeleton;
    BodyProportions narrow;
    narrow.shoulderWidth = 0.34f;
    narrow.chestWidth = 0.26f;
    narrow.waistWidth = 0.23f;
    narrow.hipWidth = 0.28f;
    narrow.sanitize();
    BodyProportions broad = narrow;
    broad.shoulderWidth = 0.54f;
    broad.chestWidth = 0.40f;
    broad.waistWidth = 0.38f;
    broad.hipWidth = 0.44f;
    broad.height = 1.86f;
    broad.sanitize();
    GarmentBodyMeasurements narrowBody =
        GarmentBodyMeasurements::fromRestPose(skeleton, narrow);
    GarmentBodyMeasurements broadBody =
        GarmentBodyMeasurements::fromRestPose(skeleton, broad);
    GarmentFitParameters fit = denimEntry->definition.defaultFit;
    GarmentGeometryTemplate denimNarrow =
        buildDef(denimEntry->definition, narrowBody, fit);
    GarmentGeometryTemplate denimBroad =
        buildDef(denimEntry->definition, broadBody, fit);
    clothesCheck(denimNarrow.valid() && denimBroad.valid() &&
                     denimNarrow.computeContentHash() !=
                         denimBroad.computeContentHash(),
                 "denim jacket detail geometry responds to body proportions");
    clothesCheck(denimBroad.boundsMax.x > denimNarrow.boundsMax.x &&
                     denimBroad.boundsMax.y > denimNarrow.boundsMax.y,
                 "broad/taller body expands detailed jacket silhouette");
    for (const char* comp : {"pocket.chest.left", "pocket.chest.right",
                             "buttons", "panel.yoke", "stitch.denim.front",
                             "seam.shoulder.left", "seam.side.left"}) {
        clothesCheck(denimNarrow.groupForComponent(comp) != 0 &&
                         denimBroad.groupForComponent(comp) != 0,
                     string("detail survives refit: ") + comp);
    }
    // Compare pocket center placement in narrow vs broad body.
    auto groupCenter = [](const GarmentGeometryTemplate& tpl,
                          const char* comp) {
        const uint32_t group = tpl.groupForComponent(comp);
        glm::vec3 c(0.0f);
        int n = 0;
        for (const CharacterPrimitive& p : tpl.primitives)
            if (p.surfaceGroup == group) { c += p.center; ++n; }
        return n > 0 ? c / static_cast<float>(n) : glm::vec3(0.0f);
    };
    const glm::vec3 pocketNarrow = groupCenter(denimNarrow, "pocket.chest.left");
    const glm::vec3 pocketBroad = groupCenter(denimBroad, "pocket.chest.left");
    clothesCheck(pocketBroad.x > pocketNarrow.x + 0.015f &&
                     pocketBroad.y > pocketNarrow.y + 0.01f,
                 "details follow fitted body size/shoulder placement");

    // OutfitRuntime detailed outfit + animation deformation.
    OutfitRuntime runtime(catalogue, fabrics);
    runtime.setBody(broadBody);
    string error;
    clothesCheck(runtime.equip("garment.top.jacket.denim", "", nullptr, false,
                               &error),
                 "equip detailed denim jacket: " + error);
    clothesCheck(runtime.equip("garment.top.shirt.classic", "", nullptr, false,
                               &error),
                 "equip detailed shirt under jacket: " + error);
    clothesCheck(runtime.equip("garment.bottom.trousers.cargo", "", nullptr,
                               false, &error),
                 "equip detailed cargo trousers: " + error);
    clothesCheck(runtime.equip("garment.foot.boot.ankle", "", nullptr, false,
                               &error),
                 "equip detailed boots: " + error);
    clothesCheck(runtime.fitAll(&error), "detailed layered outfit fits: " + error);
    const GarmentGeometryTemplate* jacketRest =
        runtime.fittedTemplate("garment.top.jacket.denim");
    clothesCheck(jacketRest && jacketRest->valid() &&
                     jacketRest->groupForComponent("panel.yoke") != 0 &&
                     jacketRest->groupForComponent("buttonholes") == 0 &&
                     jacketRest->groupForComponent("buttons") != 0 &&
                     jacketRest->groupForComponent("pocket.chest.left") != 0,
                 "fitted detailed jacket retains panels/buttons/pockets");
    const auto& cargoInstances = runtime.instances();
    bool foundCargo = false;
    for (const GarmentInstanceConfig& cfg : cargoInstances) {
        if (cfg.garmentId == "garment.bottom.trousers.cargo") {
            foundCargo = true;
            const GarmentGeometryTemplate* cargo =
                runtime.fittedTemplate(cfg.instanceId);
            clothesCheck(cargo && cargo->groupForComponent("pocket.cargo.left") != 0 &&
                             cargo->groupForComponent("panel.knee.left") != 0 &&
                             cargo->groupForComponent("beltloops") != 0 &&
                             cargo->groupForComponent("zipper.fly") != 0,
                         "fitted cargo trousers retain cargo pockets, knee panel, loops and fly");
        }
        if (cfg.garmentId == "garment.foot.boot.ankle") {
            const GarmentGeometryTemplate* boots =
                runtime.fittedTemplate(cfg.instanceId);
            clothesCheck(boots && boots->groupForComponent("laces.left") != 0 &&
                             boots->groupForComponent("shaft_panel.left") != 0 &&
                             boots->groupForComponent("shaft.left") != 0,
                         "fitted boots retain laces, shaft and shaft panel");
        }
    }
    clothesCheck(foundCargo, "cargo trousers instance present");

    SkeletonPose pose;
    pose.localRotations[static_cast<size_t>(CharacterBoneId::LeftShoulder)] =
        glm::angleAxis(glm::radians(65.0f), glm::vec3(0, 0, 1));
    pose.localRotations[static_cast<size_t>(CharacterBoneId::RightShoulder)] =
        glm::angleAxis(glm::radians(-45.0f), glm::vec3(0, 0, 1));
    pose.localRotations[static_cast<size_t>(CharacterBoneId::LeftElbow)] =
        glm::angleAxis(glm::radians(-70.0f), glm::vec3(1, 0, 0));
    pose.localRotations[static_cast<size_t>(CharacterBoneId::LeftHip)] =
        glm::angleAxis(glm::radians(-45.0f), glm::vec3(1, 0, 0));
    pose.localRotations[static_cast<size_t>(CharacterBoneId::LeftKnee)] =
        glm::angleAxis(glm::radians(70.0f), glm::vec3(1, 0, 0));
    pose.localRotations[static_cast<size_t>(CharacterBoneId::Spine)] =
        glm::angleAxis(glm::radians(24.0f), glm::vec3(0, 1, 0));
    pose.localRotations[static_cast<size_t>(CharacterBoneId::Chest)] =
        glm::angleAxis(glm::radians(-12.0f), glm::vec3(0, 1, 0));
    clothesCheck(runtime.deformOutfit(skeleton, pose, &error),
                 "detailed layered outfit deforms: " + error);
    const GarmentGeometryTemplate* jacketPosed =
        runtime.posedTemplate("garment.top.jacket.denim");
    clothesCheck(jacketPosed && jacketPosed->valid() &&
                     jacketPosed->groupForComponent("pocket.chest.left") != 0 &&
                     jacketPosed->groupForComponent("buttons") != 0 &&
                     jacketPosed->groupForComponent("panel.yoke") != 0,
                 "deformation keeps jacket details attached");
    const glm::vec3 posedPocket =
        groupCenter(*jacketPosed, "pocket.chest.left");
    const glm::vec3 restPocket = groupCenter(*jacketRest, "pocket.chest.left");
    clothesCheck(glm::distance(posedPocket, restPocket) > 0.005f,
                 "torso/shoulder pose moves attached chest pocket with garment");
    const GarmentGeometryTemplate* cargoPosed =
        runtime.posedTemplate("garment.bottom.trousers.cargo");
    clothesCheck(cargoPosed && cargoPosed->valid() &&
                     cargoPosed->groupForComponent("pocket.cargo.left") != 0 &&
                     cargoPosed->groupForComponent("panel.knee.left") != 0,
                 "cargo pockets/knee panel follow leg deformation");
    const GarmentGeometryTemplate* bootsPosed =
        runtime.posedTemplate("garment.foot.boot.ankle");
    clothesCheck(bootsPosed && bootsPosed->valid() &&
                     bootsPosed->groupForComponent("laces.left") != 0 &&
                     bootsPosed->groupForComponent("stitch.shoe.left") != 0,
                 "boot construction follows foot/ankle deformation");

    // Detail LOD policy and builder simplification.
    clothesCheck(garmentDetailLodForDistance(1.2f) == GarmentDetailLod::Close,
                 "close camera distance selects Close LOD");
    clothesCheck(garmentDetailLodForDistance(4.0f) == GarmentDetailLod::Normal,
                 "mid camera distance selects Normal LOD");
    clothesCheck(garmentDetailLodForDistance(35.0f) == GarmentDetailLod::Distant,
                 "far camera distance selects Distant LOD");
    const float closePx = garmentProjectedHeightPixels(1.2f);
    const float farPx = garmentProjectedHeightPixels(35.0f);
    clothesCheck(closePx >= 800.0f && farPx < 70.0f &&
                     std::abs(closePx / farPx - 35.0f / 1.2f) < 0.1f,
                 "projected height scales inversely with distance");
    GarmentDetailLod parsedLod = GarmentDetailLod::Count;
    clothesCheck(garmentDetailLodFromKey("normal", parsedLod) &&
                     parsedLod == GarmentDetailLod::Normal &&
                     !garmentDetailLodFromKey("ultra", parsedLod),
                 "detail LOD keys round-trip and reject unknown values");

    const GarmentGeometryTemplate denimClose =
        buildDef(denimEntry->definition, broadBody, fit, GarmentDetailLod::Close);
    const GarmentGeometryTemplate denimNormal =
        buildDef(denimEntry->definition, broadBody, fit, GarmentDetailLod::Normal);
    const GarmentGeometryTemplate denimDistant =
        buildDef(denimEntry->definition, broadBody, fit, GarmentDetailLod::Distant);
    clothesCheck(denimClose.primitives.size() >
                     denimNormal.primitives.size() &&
                     denimNormal.primitives.size() >
                     denimDistant.primitives.size(),
                 "denim LOD chain monotonically reduces detail primitives");
    for (const char* major : {"collar", "buttons", "pocket.chest.left",
                              "panel.yoke", "seam.shoulder.left"}) {
        clothesCheck(denimDistant.groupForComponent(major) != 0,
                     string("distant denim LOD retains major construction: ") +
                         major);
    }
    clothesCheck(denimDistant.groupForComponent("stitch.denim.front") == 0 &&
                     denimDistant.groupForComponent("stitch.denim.side.left") == 0,
                 "distant denim LOD removes pure topstitch components");
    const GarmentGeometryTemplate cargoClose =
        buildDef(cargoEntry->definition, broadBody, cargoEntry->definition.defaultFit,
                 GarmentDetailLod::Close);
    const GarmentGeometryTemplate cargoDistant =
        buildDef(cargoEntry->definition, broadBody, cargoEntry->definition.defaultFit,
                 GarmentDetailLod::Distant);
    clothesCheck(cargoDistant.primitives.size() < cargoClose.primitives.size() &&
                     cargoDistant.groupForComponent("beltloops") == 0 &&
                     cargoDistant.groupForComponent("pocket.cargo.left") != 0 &&
                     cargoDistant.groupForComponent("panel.knee.left") != 0 &&
                     cargoDistant.groupForComponent("zipper.fly") != 0,
                 "distant cargo LOD drops belt loops but keeps cargo pockets, knee panel and fly");
    const GarmentGeometryTemplate bootClose =
        buildDef(bootEntry->definition, broadBody, bootEntry->definition.defaultFit,
                 GarmentDetailLod::Close);
    const GarmentGeometryTemplate bootDistant =
        buildDef(bootEntry->definition, broadBody, bootEntry->definition.defaultFit,
                 GarmentDetailLod::Distant);
    clothesCheck(bootDistant.primitives.size() < bootClose.primitives.size() &&
                     bootDistant.groupForComponent("sole.left") != 0 &&
                     bootDistant.groupForComponent("upper.left") != 0 &&
                     bootDistant.groupForComponent("shaft.left") != 0 &&
                     bootDistant.groupForComponent("laces.left") != 0 &&
                     bootDistant.groupForComponent("stitch.shoe.left") == 0,
                 "distant boot LOD preserves sole/upper/shaft/laces and removes topstitch");
    const float bboxDeltaX = std::abs((denimDistant.boundsMax.x - denimDistant.boundsMin.x) -
                                      (denimClose.boundsMax.x - denimClose.boundsMin.x));
    const float bboxDeltaY = std::abs((denimDistant.boundsMax.y - denimDistant.boundsMin.y) -
                                      (denimClose.boundsMax.y - denimClose.boundsMin.y));
    clothesCheck(bboxDeltaX < 0.03f && bboxDeltaY < 0.03f,
                 "LOD simplification preserves overall garment silhouette bounds");
    clothesCheck(denimDistant.computeContentHash() ==
                     buildDef(denimEntry->definition, broadBody, fit,
                              GarmentDetailLod::Distant).computeContentHash(),
                 "detail LOD builds deterministically");

    // OutfitRuntime detail LOD update + geometry override on a detail param.
    const uint32_t buildsBeforeLod = runtime.fitBuildCount();
    clothesCheck(runtime.setDetailLod(GarmentDetailLod::Distant, &error),
                 "runtime switches to Distant detail LOD: " + error);
    clothesCheck(runtime.detailLod() == GarmentDetailLod::Distant &&
                     runtime.fitAll(&error),
                 "runtime refits at Distant detail LOD");
    clothesCheck(runtime.fitBuildCount() > buildsBeforeLod,
                 "detail LOD change invalidates cached fitted templates");
    const GarmentGeometryTemplate* jacketDistant =
        runtime.fittedTemplate("garment.top.jacket.denim");
    clothesCheck(jacketDistant && jacketDistant->valid() &&
                     jacketDistant->groupForComponent("stitch.denim.front") == 0,
                 "runtime fitted jacket applies distant detail simplification");
    clothesCheck(runtime.setDetailLod(GarmentDetailLod::Close, &error) &&
                     runtime.fitAll(&error),
                 "runtime restores Close detail LOD");
    const GarmentGeometryTemplate* jacketClose =
        runtime.fittedTemplate("garment.top.jacket.denim");
    clothesCheck(jacketClose && jacketClose->groupForComponent("stitch.denim.front") != 0,
                 "runtime Close detail LOD restores stitching geometry");
    const uint64_t beforeOverride = jacketClose ? jacketClose->computeContentHash() : 0;
    clothesCheck(runtime.setGeometryOverride("garment.top.jacket.denim",
                                             "pocket.chest", "width", 0.19f,
                                             &error),
                 "geometry override applies to a detail component: " + error);
    clothesCheck(runtime.fitAll(&error), "refit after detail override");
    const GarmentGeometryTemplate* jacketOverride =
        runtime.fittedTemplate("garment.top.jacket.denim");
    clothesCheck(jacketOverride && jacketOverride->computeContentHash() != beforeOverride,
                 "detail geometry override changes fitted template");
    clothesCheck(!runtime.setGeometryOverride("garment.top.jacket.denim",
                                              "pocket.chest", "notAParam", 1.0f,
                                              &error),
                 "invalid detail override parameter rejected");
    clothesCheck(!runtime.setGeometryOverride("garment.top.jacket.denim",
                                              "missing.detail", "width", 1.0f,
                                              &error),
                 "invalid detail component override rejected");

    // Serialization round-trip of new components and geometry overrides.
    GarmentDefinition custom = baseDef("garment.test.details.serialized",
                                       GarmentCategory::UpperBody,
                                       GarmentLayerClass::Outer,
                                       GarmentSubcategory::Jacket);
    addTestTorso(custom);
    GarmentComponent pocket = makeComponent(
        "pocket.test", GarmentComponentType::PocketPatch, "torso", true, "body");
    pocket.parentComponent = "torso";
    pocket.setParameter("style", 3.0f);
    pocket.setParameter("flapHeight", 0.045f);
    pocket.setParameter("flapButton", 1.0f);
    custom.components.push_back(pocket);
    GarmentComponent seam = makeComponent(
        "seam.test", GarmentComponentType::Seam, "torso", true, "trim");
    seam.parentComponent = "torso";
    seam.setParameter("path", 1.0f);
    seam.setParameter("style", 1.0f);
    seam.setParameter("dashes", 9.0f);
    custom.components.push_back(seam);
    GarmentComponent shoeLace = makeComponent(
        "laces.test", GarmentComponentType::ShoeLace, "foot", true, "trim");
    shoeLace.setParameter("laceCount", 5.0f);
    custom.components.push_back(shoeLace);
    custom.sanitize();
    clothesCheck(custom.validate(&error), "custom detailed definition validates: " + error);
    GarmentDocument doc;
    doc.engineVersion = "0.1.0";
    doc.garment = custom;
    const std::string garmentJson = doc.serialize();
    GarmentDocument restoredDoc;
    clothesCheck(restoredDoc.deserialize(garmentJson, &error),
                 "detailed garment document JSON round-trips: " + error);
    clothesCheck(restoredDoc.garment.contentHash() == custom.contentHash() &&
                     restoredDoc.garment.findComponent("pocket.test") != nullptr &&
                     restoredDoc.garment.findComponent("seam.test")->parameter(
                         "dashes", 0) == 9.0f &&
                     restoredDoc.garment.findComponent("laces.test")->type ==
                         GarmentComponentType::ShoeLace,
                 "new detail components/params preserved by serialization");
    GarmentGeometryTemplate rebuilt =
        buildDef(restoredDoc.garment, broadBody, fit);
    GarmentGeometryTemplate original = buildDef(custom, broadBody, fit);
    clothesCheck(rebuilt.valid() &&
                     rebuilt.computeContentHash() == original.computeContentHash() &&
                     rebuilt.primitives.size() == original.primitives.size(),
                 "deserialized details rebuild deterministically");
    // Malformed unknown component type is rejected on load.
    std::string malformed = garmentJson;
    const size_t typePos = malformed.find("pocket_patch");
    clothesCheck(typePos != std::string::npos,
                 "serialized custom garment contains pocket_patch type");
    if (typePos != std::string::npos)
        malformed.replace(typePos, std::strlen("pocket_patch"),
                          "unknown_super_detail");
    GarmentDocument badDoc;
    clothesCheck(!badDoc.deserialize(malformed, &error),
                 "unknown detail component type rejected gracefully");
    // OutfitDefinition serializes detail geometry overrides.
    OutfitDefinition outfit = runtime.toOutfitDefinition("outfit.details",
                                                         "Details Outfit");
    outfit.sanitize();
    clothesCheck(outfit.validate(&error), "detail outfit definition validates: " + error);
    const string serialized = outfit.serialize();
    OutfitDefinition parsed;
    clothesCheck(parsed.deserialize(serialized, &error),
                 "detail outfit JSON round-trips: " + error);
    bool foundDetailOverride = false;
    for (const GarmentInstanceConfig& cfg : parsed.instances)
        for (const auto& [key, value] : cfg.geometryOverrides)
            if (key == "pocket.chest/width" && std::abs(value - 0.19f) < 1e-4f)
                foundDetailOverride = true;
    clothesCheck(foundDetailOverride,
                 "detail geometry override serialized in outfit document");
}

static void testControllerDetailIntegration(const GarmentCatalogue& catalogue,
                                            const GarmentFabricLibrary& fabrics) {
    (void)catalogue;
    (void)fabrics;
    ClothesLabController controller;
    string error;
    clothesCheck(controller.configure("outfit.casual", "", &error),
                 "controller configures for detail integration");
    controller.selectCatalogueEntry("garment.top.hoodie.pullover");
    clothesCheck(controller.previewSelected(&error),
                 "preview hoodie for contextual detail controls");
    vector<ClothesLabGeometryControl> controls =
        controller.selectedGeometryControls();
    auto findControl = [&](const string& comp, const string& param) {
        for (const ClothesLabGeometryControl& c : controls)
            if (c.componentId == comp && c.parameter == param) return true;
        return false;
    };
    clothesCheck(findControl("drawstring", "length") &&
                     findControl("drawstring", "separation") &&
                     findControl("pocket.kangaroo", "style") &&
                     findControl("pocket.kangaroo", "width") &&
                     findControl("cuff", "style") &&
                     findControl("fold.waist", "count"),
                 "hoodie inspector exposes contextual drawstring/pocket/cuff/fold controls");
    clothesCheck(!findControl("tongue", "width") &&
                     !findControl("zipper", "teeth"),
                 "hoodie inspector does not expose unrelated footwear/zipper controls");
    clothesCheck(controller.setSelectedGeometryOverride("drawstring", "length",
                                                        0.28f, &error),
                 "edit drawstring length through inspector: " + error);
    clothesCheck(controller.previewInstanceConfig()->geometryOverrides.count(
                     "drawstring/length") == 1u,
                 "detail geometry override stored on preview config");
    clothesCheck(controller.setDetailLod(GarmentDetailLod::Distant, &error),
                 "controller applies Distant detail LOD: " + error);
    const GarmentGeometryTemplate* previewDistant =
        controller.previewRuntime().fittedTemplate("clothes.lab.preview");
    clothesCheck(previewDistant && previewDistant->valid(),
                 "preview refitted at Distant detail LOD");
    clothesCheck(controller.setDetailLod(GarmentDetailLod::Close, &error),
                 "controller restores Close detail LOD");
    controller.selectCatalogueEntry("garment.bottom.trousers.cargo");
    clothesCheck(controller.previewSelected(&error),
                 "preview cargo trousers for contextual controls");
    controls = controller.selectedGeometryControls();
    clothesCheck(findControl("pocket.cargo", "flapHeight") &&
                     findControl("beltloops", "count") &&
                     findControl("panel.knee", "thickness") &&
                     findControl("zipper.fly", "teeth") &&
                     findControl("fold.knee", "depth") &&
                     !findControl("pleat.front", "depth"),
                 "cargo inspector exposes pocket/belt-loop/knee-panel/fly/fold controls and no unrelated pleat controls");
    clothesCheck(controller.setSelectedGeometryOverride("pocket.cargo",
                                                        "flapHeight",
                                                        0.065f, &error),
                 "edit cargo pocket flap height: " + error);
    clothesCheck(controller.resetSelectedGeometry(&error),
                 "reset all geometry details: " + error);
    clothesCheck(controller.previewInstanceConfig()->geometryOverrides.empty(),
                 "detail geometry reset clears overrides");
    controller.selectCatalogueEntry("garment.foot.boot.ankle");
    clothesCheck(controller.previewSelected(&error),
                 "preview boot for contextual footwear controls");
    controls = controller.selectedGeometryControls();
    clothesCheck(findControl("tongue", "width") &&
                     findControl("laces", "laceCount") &&
                     findControl("heel", "height") &&
                     findControl("shaft_panel", "height") &&
                     !findControl("tailLength", "x"),
                 "boot inspector exposes footwear construction controls only");
}

static void testDetailValidationScene() {
    geojson::Value scene;
    string error;
    clothesCheck(geojson::parseFile(
                     "assets/clothes/validation/details-validation.vkscene",
                     scene, error),
                 "advanced details validation scene parses: " + error);
    string sceneType;
    clothesCheck(documentJsonReadString(scene, "sceneType", sceneType) &&
                     sceneType == "clothes-lab-details-validation",
                 "advanced details validation scene type present");
    const geojson::Value* config = documentJsonMember(scene,
                                                      "sceneConfiguration");
    const geojson::Value* validation =
        config ? documentJsonMember(*config, "clothesValidation") : nullptr;
    clothesCheck(validation && validation->isObject(),
                 "advanced details validation carries clothesValidation block");
    const geojson::Value* garments =
        validation ? documentJsonMember(*validation, "garments") : nullptr;
    clothesCheck(garments && garments->isArray() &&
                     garments->array.size() >= 8,
                 "validation scene lists prioritized real detailed garments");
    const geojson::Value* views =
        validation ? documentJsonMember(*validation, "views") : nullptr;
    clothesCheck(views && views->isArray() && views->array.size() >= 8,
                 "validation scene lists detail close-up views");
    const geojson::Value* poses =
        validation ? documentJsonMember(*validation, "poses") : nullptr;
    clothesCheck(poses && poses->isArray() && poses->array.size() >= 5,
                 "validation scene lists articulated poses");
}


static void testRuntimePlacementAndShellIntegrity(
    const GarmentCatalogue& catalogue,
    const GarmentFabricLibrary& fabrics) {
    (void)fabrics;
    CharacterSkeleton skeleton;
    BodyProportions props;
    props.sanitize();
    GarmentBodyMeasurements m = GarmentBodyMeasurements::fromRestPose(
        skeleton, props);
    auto build = [&](const char* id) {
        const GarmentCatalogueEntry* e = catalogue.find(id);
        if (!e) return GarmentGeometryTemplate{};
        return GarmentBodyFitter::fit(e->definition, m,
                                      e->definition.defaultFit);
    };
    auto groupCenter = [](const GarmentGeometryTemplate& tpl,
                          const char* comp) {
        const uint32_t group = tpl.groupForComponent(comp);
        glm::vec3 c(0.0f);
        int n = 0;
        for (const CharacterPrimitive& p : tpl.primitives)
            if (p.surfaceGroup == group) { c += p.center; ++n; }
        return n > 0 ? c / static_cast<float>(n) : glm::vec3(0.0f);
    };
    auto groupMin = [](const GarmentGeometryTemplate& tpl, const char* comp,
                       const glm::vec3& p) {
        const uint32_t group = tpl.groupForComponent(comp);
        if (group == 0u) return 1.0e9f;
        return tpl.evaluate(p);
    };
    // Cargo thigh pockets must sit on the fitted thigh surface, not buried
    // inside the hollow leg cavity or floating far off the cloth.
    const GarmentGeometryTemplate cargo =
        build("garment.bottom.trousers.cargo");
    clothesCheck(cargo.valid(), "cargo trousers build for placement test");
    const glm::vec3 cargoPocket = groupCenter(cargo, "pocket.cargo.left");
    clothesCheck(cargoPocket.z > 0.128f && cargoPocket.z < 0.190f,
                 "cargo pocket sits on the fitted thigh surface (z=" +
                     to_string(cargoPocket.z) + ")");
    // Knee reinforcement panels are centred on the leg axis.
    const glm::vec3 kneePanel = groupCenter(cargo, "panel.knee.left");
    clothesCheck(std::abs(kneePanel.x - m.knee[0].x) < 0.035f,
                 "cargo knee panel centred on the knee axis");
    // Ankle boot sole follows the foot Z axis (not the ankle height).
    const GarmentGeometryTemplate boot = build("garment.foot.boot.ankle");
    clothesCheck(boot.valid(), "ankle boot builds for placement test");
    const glm::vec3 soleCenter = groupCenter(boot, "sole.left");
    clothesCheck(soleCenter.z > 0.005f && soleCenter.z < 0.095f &&
                     soleCenter.z < m.ankle[0].y,
                 "boot sole is aligned with the foot, not shifted by ankle height");
    // The hollow boot upper keeps a real top wall at the instep.
    float instepMin = 1.0e9f;
    for (float y = 0.040f; y <= 0.135f; y += 0.004f) {
        instepMin = std::min(instepMin,
            boot.evaluate(glm::vec3(m.ankle[0].x, y,
                                    m.ankle[0].z + 0.015f)));
    }
    clothesCheck(instepMin < -0.0001f,
                 "boot upper retains a fabric shell across the instep (min=" +
                     to_string(instepMin) + ")");
    // Torso shell retains real cloth across the chest front (no cut-through
    // erosion from oversized cavity cuts / smooth subtraction).
    const GarmentGeometryTemplate tee = build("garment.top.tshirt.crew");
    clothesCheck(tee.valid(), "T-shirt builds for shell integrity test");
    bool chestCloth = false;
    for (float x : {-0.10f, -0.05f, 0.0f, 0.05f, 0.10f}) {
        float minV = 1.0e9f;
        for (float z = 0.075f; z <= 0.150f; z += 0.0025f)
            minV = std::min(minV, tee.evaluate(glm::vec3(x, 1.30f, z)));
        if (minV < -0.0001f) chestCloth = true;
    }
    clothesCheck(chestCloth,
                 "T-shirt chest shell retains fabric across the pectoral front");
    const GarmentGeometryTemplate coat = build("garment.top.coat.winter");
    clothesCheck(coat.valid(), "winter coat builds for shell integrity test");
    // Coat pockets belong on the waist/hip, not the chest.
    const glm::vec3 coatPocket = groupCenter(coat, "pocket.coat.left");
    clothesCheck(coatPocket.y < 1.10f && coatPocket.y > 0.80f,
                 "coat pocket sits at waist/hip height (y=" +
                     to_string(coatPocket.y) + ")");
    (void)groupMin;
}

int main() {
    testDetailTypesAndKeys();
    GarmentCatalogue catalogue = GarmentCatalogue::createBuiltin();
    GarmentFabricLibrary fabrics = GarmentFabricLibrary::createBuiltin();
    testCatalogueDetailApplication(catalogue);
    testDetailGeometryConstruction(catalogue);
    testFittingDeformationSerializationAndLod(catalogue, fabrics);
    testControllerDetailIntegration(catalogue, fabrics);
    testDetailValidationScene();
    testRuntimePlacementAndShellIntegrity(catalogue, fabrics);
    std::cout << (gClothesFailures == 0 ? "PASS" : "FAIL") << ": "
              << gClothesChecks << " checks, " << gClothesFailures
              << " failures\n";
    return gClothesFailures == 0 ? 0 : 1;
}
