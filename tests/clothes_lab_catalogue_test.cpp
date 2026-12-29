// CPU contract test for Clothes Lab Phase 4 procedural clothing catalogue:
// registration, metadata/queries, genuine geometric variation, default fit and
// material compatibility, skeleton attachments, serialization asset round-trip
// and deterministic reconstruction.
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "src/core/clothing/GarmentCatalogue.hpp"
#include "src/geometry/character/CharacterGeometryTemplate.hpp"
#include "src/geometry/clothing/GarmentBodyFitter.hpp"
#include "tests/clothes_lab_test_support.hpp"

using namespace std;

static size_t countSubcategory(const GarmentCatalogue& catalogue,
                               GarmentSubcategory subcategory) {
    return catalogue.bySubcategory(subcategory).size();
}

static void testCatalogueRegistrationAndMetadata() {
    GarmentCatalogue catalogue = GarmentCatalogue::createBuiltin();
    clothesCheck(catalogue.size() >= 45,
                 "built-in catalogue contains substantial set of garments (" +
                     std::to_string(catalogue.size()) + ")");
    const std::vector<std::string> ids = catalogue.ids();
    std::set<std::string> uniqueIds(ids.begin(), ids.end());
    clothesCheck(uniqueIds.size() == ids.size(),
                 "catalogue stable IDs are unique");
    clothesCheck(std::is_sorted(ids.begin(), ids.end()),
                 "catalogue ids returned sorted deterministically");

    const size_t tshirts = countSubcategory(catalogue, GarmentSubcategory::TShirt);
    const size_t shirts = countSubcategory(catalogue, GarmentSubcategory::Shirt);
    const size_t sweaters = countSubcategory(catalogue, GarmentSubcategory::Sweater);
    const size_t hoodies = countSubcategory(catalogue, GarmentSubcategory::Hoodie) +
                           countSubcategory(catalogue, GarmentSubcategory::Sweatshirt);
    const size_t jackets = countSubcategory(catalogue, GarmentSubcategory::Jacket) +
                           countSubcategory(catalogue, GarmentSubcategory::Coat);
    const size_t shorts = countSubcategory(catalogue, GarmentSubcategory::Shorts);
    const size_t trousers = countSubcategory(catalogue, GarmentSubcategory::Trousers);
    const size_t footwear =
        countSubcategory(catalogue, GarmentSubcategory::Sneakers) +
        countSubcategory(catalogue, GarmentSubcategory::CasualShoes) +
        countSubcategory(catalogue, GarmentSubcategory::FormalShoes) +
        countSubcategory(catalogue, GarmentSubcategory::Boots);
    const size_t accessories =
        countSubcategory(catalogue, GarmentSubcategory::Hat) +
        countSubcategory(catalogue, GarmentSubcategory::Cap) +
        countSubcategory(catalogue, GarmentSubcategory::Belt) +
        countSubcategory(catalogue, GarmentSubcategory::Gloves) +
        countSubcategory(catalogue, GarmentSubcategory::Scarf);
    clothesCheck(tshirts >= 6, "at least 6 distinct T-shirts (" + to_string(tshirts) + ")");
    clothesCheck(shirts >= 4, "at least 4 distinct shirts (" + to_string(shirts) + ")");
    clothesCheck(sweaters >= 5, "at least 5 sweaters/knitwear (" + to_string(sweaters) + ")");
    clothesCheck(hoodies >= 4, "at least 4 hoodies/sweatshirts (" + to_string(hoodies) + ")");
    clothesCheck(jackets >= 6, "at least 6 jackets/coats (" + to_string(jackets) + ")");
    clothesCheck(shorts >= 4, "at least 4 distinct shorts (" + to_string(shorts) + ")");
    clothesCheck(trousers >= 6, "at least 6 distinct trousers (" + to_string(trousers) + ")");
    clothesCheck(footwear >= 6, "at least 6 distinct footwear entries (" + to_string(footwear) + ")");
    clothesCheck(accessories >= 6, "at least 6 distinct accessories (" + to_string(accessories) + ")");

    std::set<uint64_t> hashes;
    for (const GarmentCatalogueEntry* entry : catalogue.entries()) {
        string error;
        clothesCheck(entry->validate(&error),
                     entry->definition.id + " validates: " + error);
        clothesCheck(entry->definition.category ==
                         garmentCategoryForSubcategory(
                             entry->definition.subcategory),
                     entry->definition.id + " category matches subcategory");
        clothesCheck(entry->definition.supportsFit(
                         entry->definition.defaultFitProfile),
                     entry->definition.id + " supports its default fit");
        clothesCheck(!entry->compatibleMaterialProfiles.empty(),
                     entry->definition.id + " declares compatible materials");
        clothesCheck(!entry->definition.description.empty(),
                     entry->definition.id + " has description");
        clothesCheck(!entry->definition.designId.empty(),
                     entry->definition.id + " has geometric design id");
        clothesCheck(!entry->definition.attachmentRegions.empty(),
                     entry->definition.id + " declares attachment regions");
        clothesCheck(entry->definition.coverageMask != 0u,
                     entry->definition.id + " declares coverage slots");
        for (const std::string& profile :
             entry->compatibleMaterialProfiles)
            clothesCheck(!profile.empty(),
                         entry->definition.id + " material profile nonempty");
        hashes.insert(entry->contentHash());
    }
    clothesCheck(hashes.size() == catalogue.size(),
                 "every catalogue entry has distinct content hash");
    for (const char* required : {
             "garment.top.tshirt.crew", "garment.top.tshirt.vneck",
             "garment.top.tshirt.slim", "garment.top.tshirt.loose",
             "garment.top.tshirt.oversized", "garment.top.tshirt.longline",
             "garment.top.shirt.classic", "garment.top.shirt.casual",
             "garment.top.shirt.longsleeve", "garment.top.shirt.shortsleeve",
             "garment.top.sweater.crew", "garment.top.sweater.vneck",
             "garment.top.sweater.turtleneck", "garment.top.sweater.cardigan",
             "garment.top.sweater.chunky", "garment.top.hoodie.pullover",
             "garment.top.hoodie.zip", "garment.top.hoodie.oversized",
             "garment.top.sweatshirt.crew", "garment.top.sweatshirt.cropped",
             "garment.top.jacket.denim", "garment.top.jacket.leather",
             "garment.top.jacket.bomber", "garment.top.jacket.varsity",
             "garment.top.jacket.casual", "garment.top.coat.winter",
             "garment.top.coat.trench",
             "garment.bottom.shorts.casual", "garment.bottom.shorts.denim",
             "garment.bottom.shorts.athletic", "garment.bottom.shorts.cargo",
             "garment.bottom.jeans.slim", "garment.bottom.jeans.regular",
             "garment.bottom.trousers.straight", "garment.bottom.trousers.loose",
             "garment.bottom.trousers.cargo", "garment.bottom.trousers.formal",
             "garment.foot.sneaker.low", "garment.foot.sneaker.high",
             "garment.foot.shoe.running", "garment.foot.shoe.casual",
             "garment.foot.shoe.formal", "garment.foot.boot.ankle",
             "garment.foot.boot.work", "garment.acc.cap.baseball",
             "garment.acc.cap.beanie", "garment.acc.hat.widebrim",
             "garment.acc.belt.classic", "garment.acc.glove.classic",
             "garment.acc.scarf.wrap"}) {
        clothesCheck(catalogue.find(required) != nullptr,
                     std::string("catalogue contains required ID ") + required);
    }

    // Queries and filtering.
    GarmentCatalogueFilter filter;
    filter.searchText = "hoodie";
    const auto hoodieMatches = catalogue.query(filter);
    clothesCheck(hoodieMatches.size() >= 3,
                 "search 'hoodie' finds hoodie entries");
    filter = GarmentCatalogueFilter{};
    filter.filterSubcategory = true;
    filter.subcategory = GarmentSubcategory::TShirt;
    filter.filterFit = true;
    filter.fitProfile = GarmentFitProfile::Oversized;
    const auto oversizedTees = catalogue.query(filter);
    clothesCheck(!oversizedTees.empty(), "fit-profile filter returns entries");
    filter.materialProfile = "leather";
    filter.filterMaterial = true;
    filter.filterSubcategory = false;
    const auto leatherEntries = catalogue.query(filter);
    clothesCheck(!leatherEntries.empty(), "material compatibility filter returns leather entries");
    for (const auto* entry : leatherEntries) {
        clothesCheck(std::find(entry->compatibleMaterialProfiles.begin(),
                               entry->compatibleMaterialProfiles.end(),
                               "leather") !=
                         entry->compatibleMaterialProfiles.end(),
                     "material filter only returns compatible entries");
    }
    filter = GarmentCatalogueFilter{};
    filter.favoritesOnly = true;
    filter.favoriteIds = {"garment.top.jacket.leather",
                          "garment.foot.boot.ankle"};
    const auto favorites = catalogue.query(filter);
    clothesCheck(favorites.size() == 2, "favorites filter returns selected entries");
    filter.searchText = "nonexistent-term-xyz";
    filter.favoritesOnly = false;
    filter.favoriteIds.clear();
    clothesCheck(catalogue.query(filter).empty(),
                 "empty search result handled gracefully");

    // Registration validation.
    GarmentCatalogue small;
    clothesCheck(small.add(*catalogue.find("garment.top.tshirt.crew")),
                 "first registration succeeds");
    string error;
    clothesCheck(!small.add(*catalogue.find("garment.top.tshirt.crew"), &error),
                 "duplicate catalogue ID rejected");
    GarmentCatalogueEntry bad = *catalogue.find("garment.top.tshirt.crew");
    bad.definition.id = "garment.bad";
    bad.definition.components.clear();
    clothesCheck(!small.add(bad, &error), "invalid definition rejected");
    bad = *catalogue.find("garment.top.tshirt.crew");
    bad.definition.id = "garment.bad2";
    bad.compatibleMaterialProfiles.clear();
    clothesCheck(!small.add(bad, &error), "entry with no compatible materials rejected");
}

static void testCatalogueGeometryVariation() {
    GarmentCatalogue catalogue = GarmentCatalogue::createBuiltin();
    CharacterSkeleton skeleton;
    BodyProportions props;
    props.sanitize();
    GarmentBodyMeasurements m = GarmentBodyFitter::measure(skeleton, props);

    auto buildEntry = [&](const std::string& id) {
        const GarmentCatalogueEntry* entry = catalogue.find(id);
        if (!entry) return GarmentGeometryTemplate{};
        GarmentFitParameters fit = GarmentBodyFitter::resolveFit(
            entry->definition, entry->definition.defaultFitProfile);
        string error;
        GarmentGeometryTemplate g = GarmentBodyFitter::fit(
            entry->definition, m, fit, &error);
        clothesCheck(g.valid(), id + " compiles valid garment geometry: " + error);
        return g;
    };

    // Build every catalogue entry at default fit; verify finite valid geometry.
    std::vector<GarmentGeometryTemplate> built;
    built.reserve(catalogue.size());
    size_t validCount = 0;
    for (const auto& id : catalogue.ids()) {
        GarmentGeometryTemplate g = buildEntry(id);
        if (g.valid()) ++validCount;
        built.push_back(std::move(g));
    }
    clothesCheck(validCount == catalogue.size(),
                 "all catalogue entries compile to valid geometry (" +
                     std::to_string(validCount) + "/" +
                     std::to_string(catalogue.size()) + ")");

    if (validCount != catalogue.size()) return;
    // T-shirt designs are genuinely different geometry/parameters.
    const GarmentGeometryTemplate slim = buildEntry("garment.top.tshirt.slim");
    const GarmentGeometryTemplate oversized = buildEntry("garment.top.tshirt.oversized");
    const GarmentGeometryTemplate crew = buildEntry("garment.top.tshirt.crew");
    const GarmentGeometryTemplate vneck = buildEntry("garment.top.tshirt.vneck");
    const GarmentGeometryTemplate longline = buildEntry("garment.top.tshirt.longline");
    const float slimWidth = slim.boundsMax.x - slim.boundsMin.x;
    const float oversizedWidth = oversized.boundsMax.x - oversized.boundsMin.x;
    clothesCheck(oversizedWidth > slimWidth + 0.04f,
                 "oversized T-shirt silhouette much wider than slim T-shirt");
    const float crewHeight = crew.boundsMax.y - crew.boundsMin.y;
    const float longlineHeight = longline.boundsMax.y - longline.boundsMin.y;
    clothesCheck(longlineHeight > crewHeight + 0.05f,
                 "longline T-shirt longer than classic crew");
    clothesCheck(crew.computeContentHash() != vneck.computeContentHash(),
                 "crew and V-neck T-shirts have distinct geometry");
    clothesCheck(vneck.primitives.size() > crew.primitives.size(),
                 "V-neck adds distinct neckline cut geometry");
    const auto* crewDef = catalogue.find("garment.top.tshirt.crew")->definition.findComponent("neck");
    const auto* vDef = catalogue.find("garment.top.tshirt.vneck")->definition.findComponent("neck");
    clothesCheck(crewDef && vDef &&
                     crewDef->parameter("frontDrop", 0.0f) == 0.0f &&
                     vDef->parameter("frontDrop", 0.0f) > 0.04f,
                 "V-neck neckline parameter differs from crew");
    const auto* slimSleeve = catalogue.find("garment.top.tshirt.slim")->definition.findComponent("sleeve");
    const auto* overSleeve = catalogue.find("garment.top.tshirt.oversized")->definition.findComponent("sleeve");
    clothesCheck(slimSleeve && overSleeve &&
                     slimSleeve->parameter("widthScale", 1.0f) <
                         overSleeve->parameter("widthScale", 1.0f) &&
                     slimSleeve->parameter("length", 0.0f) <
                         overSleeve->parameter("length", 0.0f),
                 "slim vs oversized T-shirts differ in sleeve geometry");

    // Shirts: collar/placket/buttons/cuffs/pocket and fit differences.
    for (const char* id : {"garment.top.shirt.classic",
                           "garment.top.shirt.casual",
                           "garment.top.shirt.longsleeve",
                           "garment.top.shirt.shortsleeve",
                           "garment.top.shirt.dress"}) {
        GarmentGeometryTemplate g = buildEntry(id);
        const auto* def = &catalogue.find(id)->definition;
        clothesCheck(g.groupForComponent("collar") != 0,
                     std::string(id) + " has collar geometry");
        clothesCheck(g.groupForComponent("front") == 0,
                     std::string(id) + " has cut-only front opening");
        clothesCheck(g.groupForComponent("buttons") != 0 ||
                         g.groupForComponent("buttons1") != 0,
                     std::string(id) + " has button geometry");
        clothesCheck(def->findComponent("sleeve") != nullptr,
                     std::string(id) + " has sleeves");
    }
    const GarmentGeometryTemplate dress = buildEntry("garment.top.shirt.dress");
    const GarmentGeometryTemplate casualShirt = buildEntry("garment.top.shirt.casual");
    clothesCheck((dress.boundsMax.x - dress.boundsMin.x) <
                     (casualShirt.boundsMax.x - casualShirt.boundsMin.x) - 0.01f,
                 "formal dress shirt slimmer than casual shirt");
    const GarmentGeometryTemplate shortSleeve = buildEntry("garment.top.shirt.shortsleeve");
    const GarmentGeometryTemplate longSleeve = buildEntry("garment.top.shirt.longsleeve");
    clothesCheck((shortSleeve.boundsMax.x - shortSleeve.boundsMin.x) !=
                 (longSleeve.boundsMax.x - longSleeve.boundsMin.x),
                 "short-sleeve and long-sleeve shirt silhouettes differ");

    // Sweaters: collars/ribbing/thickness/volume/cardigan front.
    const auto* crewSweaterDef = &catalogue.find("garment.top.sweater.crew")->definition;
    const auto* turtleDef = &catalogue.find("garment.top.sweater.turtleneck")->definition;
    const auto* cardiganDef = &catalogue.find("garment.top.sweater.cardigan")->definition;
    const auto* chunkyDef = &catalogue.find("garment.top.sweater.chunky")->definition;
    clothesCheck(turtleDef->findComponent("collar")->parameter("height", 0.0f) >
                     crewSweaterDef->findComponent("collar")->parameter("height", 0.0f),
                 "turtleneck collar taller than crew sweater collar");
    clothesCheck(turtleDef->findComponent("collar")->parameter("style", 0.0f) >= 3.0f,
                 "turtleneck uses turtleneck collar style");
    clothesCheck(cardiganDef->findComponent("front") != nullptr &&
                     cardiganDef->findComponent("buttons") != nullptr,
                 "cardigan has front opening and buttons");
    clothesCheck(chunkyDef->defaultFit.fabricThickness >
                     crewSweaterDef->defaultFit.fabricThickness * 1.2f,
                 "chunky knit thicker than crew sweater");
    const GarmentGeometryTemplate chunky = buildEntry("garment.top.sweater.chunky");
    const GarmentGeometryTemplate sweaterCrew = buildEntry("garment.top.sweater.crew");
    clothesCheck((chunky.boundsMax.x - chunky.boundsMin.x) >
                     (sweaterCrew.boundsMax.x - sweaterCrew.boundsMin.x) + 0.02f,
                 "chunky oversized sweater wider than crew sweater");
    clothesCheck(sweaterCrew.groupForComponent("cuff.left") != 0 &&
                     sweaterCrew.groupForComponent("hem") != 0,
                 "sweater has ribbed cuffs and hem geometry");

    // Hoodies/sweatshirts: hood geometry/zipper/pocket distinctions.
    const GarmentGeometryTemplate pulloverHoodie =
        buildEntry("garment.top.hoodie.pullover");
    const GarmentGeometryTemplate zipHoodie = buildEntry("garment.top.hoodie.zip");
    const GarmentGeometryTemplate oversizedHoodie =
        buildEntry("garment.top.hoodie.oversized");
    const GarmentGeometryTemplate sweatshirt =
        buildEntry("garment.top.sweatshirt.crew");
    clothesCheck(pulloverHoodie.groupForComponent("hood") != 0 &&
                     zipHoodie.groupForComponent("hood") != 0 &&
                     oversizedHoodie.groupForComponent("hood") != 0,
                 "hoodies have real hood geometry");
    clothesCheck(sweatshirt.groupForComponent("hood") == 0,
                 "crew sweatshirt has no hood");
    clothesCheck(catalogue.find("garment.top.hoodie.zip")->definition.findComponent("zipper") != nullptr &&
                     catalogue.find("garment.top.hoodie.pullover")->definition.findComponent("zipper") == nullptr,
                 "zip hoodie has zipper component while pullover does not");
    clothesCheck(catalogue.find("garment.top.hoodie.pullover")->definition.findComponent("pocket.kangaroo") != nullptr,
                 "pullover hoodie has kangaroo pocket component");
    clothesCheck((oversizedHoodie.boundsMax.x - oversizedHoodie.boundsMin.x) >
                     (pulloverHoodie.boundsMax.x - pulloverHoodie.boundsMin.x) + 0.01f,
                 "oversized hoodie wider than classic pullover");
    const GarmentGeometryTemplate cropped = buildEntry("garment.top.sweatshirt.cropped");
    clothesCheck((cropped.boundsMax.y - cropped.boundsMin.y) <
                     (sweatshirt.boundsMax.y - sweatshirt.boundsMin.y) - 0.05f,
                 "cropped sweatshirt shorter than crew sweatshirt");

    // Jackets/coats: distinct closures/collars/lengths.
    const GarmentGeometryTemplate denim = buildEntry("garment.top.jacket.denim");
    const GarmentGeometryTemplate leather = buildEntry("garment.top.jacket.leather");
    const GarmentGeometryTemplate bomber = buildEntry("garment.top.jacket.bomber");
    const GarmentGeometryTemplate varsity = buildEntry("garment.top.jacket.varsity");
    const GarmentGeometryTemplate winterCoat = buildEntry("garment.top.coat.winter");
    const GarmentGeometryTemplate trench = buildEntry("garment.top.coat.trench");
    clothesCheck(winterCoat.boundsMin.y < denim.boundsMin.y - 0.15f,
                 "long winter coat visibly longer than denim jacket");
    clothesCheck(trench.boundsMin.y < leather.boundsMin.y - 0.15f,
                 "trench coat visibly longer than leather jacket");
    clothesCheck(catalogue.find("garment.top.jacket.denim")->definition.findComponent("buttons") != nullptr,
                 "denim jacket has button geometry");
    clothesCheck(catalogue.find("garment.top.jacket.leather")->definition.findComponent("zipper") != nullptr,
                 "leather jacket has zipper geometry");
    clothesCheck(catalogue.find("garment.top.jacket.bomber")->definition.findComponent("zipper") != nullptr &&
                     catalogue.find("garment.top.jacket.bomber")->definition.defaultFit.fabricThickness >
                         catalogue.find("garment.top.jacket.leather")->definition.defaultFit.fabricThickness,
                 "bomber has zipper and distinct thicker shell than leather jacket");
    clothesCheck(catalogue.find("garment.top.jacket.varsity")->definition.findComponent("sleeve")->materialSlot !=
                     "body",
                 "varsity jacket uses separate sleeve material slot");
    clothesCheck(catalogue.find("garment.top.coat.trench")->definition.findComponent("belt") != nullptr &&
                     trench.groupForComponent("belt") != 0,
                 "trench coat has belt geometry");
    clothesCheck(denim.computeContentHash() != leather.computeContentHash() &&
                     bomber.computeContentHash() != varsity.computeContentHash(),
                 "jacket designs have distinct geometry content");

    // Lower body: two independent legs and proportion differences.
    const auto checkTrousers = [&](const char* id) {
        GarmentGeometryTemplate g = buildEntry(id);
        const auto* def = &catalogue.find(id)->definition;
        clothesCheck(g.groupForComponent("leg.left") != 0 &&
                         g.groupForComponent("leg.right") != 0,
                     std::string(id) + " has two independent leg groups");
        clothesCheck(g.groupForComponent("pelvis") != 0 &&
                         g.groupForComponent("waistband") != 0,
                     std::string(id) + " has coherent pelvis connection and waistband");
        clothesCheck(def->findComponent("leg")->parameter("kneeScale", 1.0f) > 0.5f,
                     std::string(id) + " has leg proportion parameters");
    };
    for (const char* id : {"garment.bottom.shorts.casual",
                           "garment.bottom.shorts.denim",
                           "garment.bottom.shorts.athletic",
                           "garment.bottom.shorts.cargo",
                           "garment.bottom.jeans.slim",
                           "garment.bottom.jeans.regular",
                           "garment.bottom.trousers.straight",
                           "garment.bottom.trousers.loose",
                           "garment.bottom.trousers.cargo",
                           "garment.bottom.trousers.formal"})
        checkTrousers(id);
    const auto* slimLeg = catalogue.find("garment.bottom.jeans.slim")->definition.findComponent("leg");
    const auto* looseLeg = catalogue.find("garment.bottom.trousers.loose")->definition.findComponent("leg");
    clothesCheck(slimLeg && looseLeg &&
                     slimLeg->parameter("widthScale", 1.0f) <
                         looseLeg->parameter("widthScale", 1.0f) &&
                     slimLeg->parameter("hemScale", 1.0f) <
                         looseLeg->parameter("hemScale", 1.0f) &&
                     slimLeg->parameter("kneeScale", 1.0f) <
                         looseLeg->parameter("kneeScale", 1.0f),
                 "slim jeans and loose trousers have genuinely different leg parameters");
    const GarmentGeometryTemplate slimJeans = buildEntry("garment.bottom.jeans.slim");
    const GarmentGeometryTemplate looseTrousers = buildEntry("garment.bottom.trousers.loose");
    clothesCheck(slimJeans.computeContentHash() != looseTrousers.computeContentHash(),
                 "slim jeans and loose trousers have distinct geometry");
    clothesCheck(catalogue.find("garment.bottom.trousers.cargo")->definition.findComponent("pocket.cargo") != nullptr,
                 "cargo trousers include cargo pocket component");
    const GarmentGeometryTemplate cargo = buildEntry("garment.bottom.trousers.cargo");
    clothesCheck(cargo.groupForComponent("pocket.cargo.left") != 0 &&
                     cargo.groupForComponent("pocket.cargo.right") != 0,
                 "cargo pockets built on both legs");
    const auto* athleticLeg = catalogue.find("garment.bottom.shorts.athletic")->definition.findComponent("leg");
    const auto* cargoShortLeg = catalogue.find("garment.bottom.shorts.cargo")->definition.findComponent("leg");
    clothesCheck(athleticLeg->parameter("hemScale", 1.0f) >
                     cargoShortLeg->parameter("hemScale", 1.0f),
                 "athletic shorts have wider leg openings than cargo shorts");
    const auto* formalLeg = catalogue.find("garment.bottom.trousers.formal")->definition.findComponent("leg");
    clothesCheck(formalLeg->parameter("hemScale", 1.0f) <
                     looseLeg->parameter("hemScale", 1.0f),
                 "formal trousers tapered more than loose trousers");

    // Footwear: sole/upper/shaft construction and distinct proportions.
    const auto checkShoe = [&](const char* id, bool expectShaft) {
        GarmentGeometryTemplate g = buildEntry(id);
        clothesCheck(g.groupForComponent("sole.left") != 0 &&
                         g.groupForComponent("upper.left") != 0,
                     std::string(id) + " has sole and upper construction");
        clothesCheck((g.groupForComponent("shaft.left") != 0) == expectShaft,
                     std::string(id) + (expectShaft ? " has boot/high shaft"
                                                    : " has no tall shaft"));
    };
    checkShoe("garment.foot.sneaker.low", false);
    checkShoe("garment.foot.sneaker.high", true);
    checkShoe("garment.foot.shoe.running", true);
    checkShoe("garment.foot.shoe.casual", false);
    checkShoe("garment.foot.shoe.formal", false);
    checkShoe("garment.foot.boot.ankle", true);
    checkShoe("garment.foot.boot.work", true);
    const auto* formalSole = catalogue.find("garment.foot.shoe.formal")->definition.findComponent("sole");
    const auto* runningSole = catalogue.find("garment.foot.shoe.running")->definition.findComponent("sole");
    clothesCheck(formalSole && runningSole &&
                     formalSole->parameter("heelHeight", 0.0f) > 0.01f &&
                     runningSole->parameter("soleHeight", 0.0f) >
                         formalSole->parameter("soleHeight", 0.0f) * 2.0f &&
                     runningSole->parameter("toeSpring", 0.0f) > 0.0f,
                 "running shoe sole/spring differs from formal heeled sole");
    const auto* ankleBoot = catalogue.find("garment.foot.boot.ankle")->definition.findComponent("shaft");
    const auto* highSneaker = catalogue.find("garment.foot.sneaker.high")->definition.findComponent("shaft");
    clothesCheck(ankleBoot && highSneaker &&
                     ankleBoot->parameter("height", 0.0f) >
                         highSneaker->parameter("height", 0.0f),
                 "ankle boot shaft taller than high-top sneaker");

    // Accessories: independent definitions and geometry.
    const GarmentGeometryTemplate cap = buildEntry("garment.acc.cap.baseball");
    const GarmentGeometryTemplate beanie = buildEntry("garment.acc.cap.beanie");
    const GarmentGeometryTemplate wideBrim = buildEntry("garment.acc.hat.widebrim");
    const GarmentGeometryTemplate belt = buildEntry("garment.acc.belt.classic");
    const GarmentGeometryTemplate gloves = buildEntry("garment.acc.glove.classic");
    const GarmentGeometryTemplate scarf = buildEntry("garment.acc.scarf.wrap");
    clothesCheck(cap.groupForComponent("crown") != 0 &&
                     cap.groupForComponent("brim") != 0,
                 "baseball cap has crown and brim");
    clothesCheck(beanie.groupForComponent("crown") != 0 &&
                     beanie.groupForComponent("brim") == 0,
                 "beanie has crown without projecting brim");
    clothesCheck((wideBrim.boundsMax.x - wideBrim.boundsMin.x) >
                     (cap.boundsMax.x - cap.boundsMin.x),
                 "wide-brim hat wider than baseball cap");
    clothesCheck(belt.groupForComponent("band") != 0 &&
                     belt.groupForComponent("buckle") != 0,
                 "belt has band and buckle");
    clothesCheck(gloves.groupForComponent("glove.left") != 0 &&
                     gloves.groupForComponent("glove.right") != 0,
                 "gloves have paired hand geometry");
    clothesCheck(scarf.groupForComponent("scarf") != 0,
                 "scarf has loop/tail geometry");

    // Deterministic reconstruction and default fit independence.
    GarmentGeometryTemplate repeat = buildEntry("garment.top.hoodie.zip");
    GarmentGeometryTemplate repeat2 = buildEntry("garment.top.hoodie.zip");
    clothesCheck(repeat.valid() && repeat.computeContentHash() ==
                                      repeat2.computeContentHash(),
                 "catalogue geometry reconstruction deterministic");
}

static void testCatalogueSerialization() {
    GarmentCatalogue catalogue = GarmentCatalogue::createBuiltin();
    const std::filesystem::path dir =
        std::filesystem::temp_directory_path() / "clothes_lab_phase4_catalogue";
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
    string error;
    clothesCheck(catalogue.exportDirectory(dir.string(), &error),
                 "catalogue exports .vkclothing assets: " + error);
    size_t fileCount = 0;
    for (const auto& entry : std::filesystem::directory_iterator(dir))
        if (entry.is_regular_file()) ++fileCount;
    clothesCheck(fileCount == catalogue.size(),
                 "exported one .vkclothing file per catalogue entry");
    GarmentCatalogue loaded;
    clothesCheck(loaded.loadDirectory(dir.string(), &error),
                 "catalogue loads exported assets: " + error);
    clothesCheck(loaded.size() == catalogue.size(),
                 "loaded catalogue preserves entry count");
    for (const std::string& id : catalogue.ids()) {
        const GarmentCatalogueEntry* original = catalogue.find(id);
        const GarmentCatalogueEntry* restored = loaded.find(id);
        clothesCheck(original && restored,
                     id + " present after directory round-trip");
        if (!original || !restored) continue;
        clothesCheck(original->definition.contentHash() ==
                         restored->definition.contentHash(),
                     id + " definition content hash round-trips");
        clothesCheck(original->compatibleMaterialProfiles ==
                         restored->compatibleMaterialProfiles,
                     id + " compatible materials round-trip");
    }
    GarmentCatalogue missing;
    clothesCheck(!missing.loadDirectory((dir / "does-not-exist").string(),
                                        &error),
                 "missing catalogue directory rejected");

    // Asset directory committed in the repository matches built-in catalogue.
    GarmentCatalogue assets;
    if (assets.loadDirectory("assets/clothing", &error)) {
        clothesCheck(assets.size() == catalogue.size(),
                     "assets/clothing matches built-in catalogue count");
        for (const std::string& id : catalogue.ids())
            clothesCheck(assets.find(id) != nullptr &&
                             assets.find(id)->definition.contentHash() ==
                                 catalogue.find(id)->definition.contentHash(),
                         "assets/clothing entry matches built-in: " + id);
    } else {
        clothesCheck(false, "assets/clothing loads committed catalogue assets: " +
                                error);
    }
    std::filesystem::remove_all(dir, ec);
}

int main(int argc, char** argv) {
    if ((argc > 1 && std::string(argv[1]) == "--export-assets") ||
        std::getenv("CLOTHES_EXPORT_CATALOGUE")) {
        GarmentCatalogue catalogue = GarmentCatalogue::createBuiltin();
        std::string error;
        if (!catalogue.exportDirectory("assets/clothing", &error)) {
            std::cerr << "export failed: " << error << "\n";
            return 1;
        }
        std::cout << "Exported " << catalogue.size()
                  << " catalogue entries to assets/clothing\n";
        if (argc > 1) return 0;
    }
    testCatalogueRegistrationAndMetadata();
    testCatalogueGeometryVariation();
    testCatalogueSerialization();
    std::cout << (gClothesFailures == 0 ? "PASS" : "FAIL") << ": "
              << gClothesChecks << " checks, " << gClothesFailures
              << " failures\n";
    return gClothesFailures == 0 ? 0 : 1;
}
