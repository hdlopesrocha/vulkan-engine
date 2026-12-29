#include "src/world/history/HistoricalDatabase.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <set>
#include <sstream>
#include <unordered_map>
#include <unordered_set>

#include "src/core/io/DocumentJson.hpp"
#include "src/world/history/detail/HistoryJson.hpp"

namespace {

template <typename T>
const T* findById(const std::vector<T>& items, const std::string& id) {
    for (const T& item : items) {
        if (item.id == id) return &item;
    }
    return nullptr;
}

template <typename T>
bool readArray(const geojson::Value& root, const char* key, std::vector<T>& out,
               std::string* error) {
    out.clear();
    const geojson::Value* arr = root.find(key);
    if (!arr) return true;
    if (!arr->isArray()) {
        if (error) *error = std::string("field '") + key + "' must be an array";
        return false;
    }
    for (const geojson::Value& item : arr->array) {
        T record;
        if (!record.fromJson(item)) {
            if (error) *error = std::string("invalid entry in '") + key + "'";
            return false;
        }
        out.push_back(std::move(record));
    }
    return true;
}

template <typename T>
geojson::Value writeArray(const std::vector<T>& items) {
    geojson::Value arr = historyjson::makeArray();
    for (const T& item : items) arr.array.push_back(item.toJson());
    return arr;
}

double evidenceWeight(EvidenceLevel level) {
    switch (level) {
        case EvidenceLevel::Documented: return 0.16;
        case EvidenceLevel::Archaeological: return 0.12;
        case EvidenceLevel::Comparative: return 0.06;
        case EvidenceLevel::Plausible: return 0.0;
        case EvidenceLevel::Speculative: return -0.12;
        default: return -0.04;
    }
}

}  // namespace

const GeographicRegion* HistoricalDatabase::findRegion(const std::string& id) const {
    return findById(regions, id);
}
const HistoricalPeriod* HistoricalDatabase::findPeriod(const std::string& id) const {
    return findById(periods, id);
}
const HistoricalCulture* HistoricalDatabase::findCulture(const std::string& id) const {
    return findById(cultures, id);
}
const HistoricalStyle* HistoricalDatabase::findStyle(const std::string& id) const {
    return findById(styles, id);
}
const HistoricalMaterial* HistoricalDatabase::findMaterial(const std::string& id) const {
    return findById(materials, id);
}
const ConstructionTechnique* HistoricalDatabase::findTechnique(const std::string& id) const {
    return findById(techniques, id);
}
const BuildingTypology* HistoricalDatabase::findTypology(const std::string& id) const {
    return findById(typologies, id);
}
const GardenTradition* HistoricalDatabase::findGardenTradition(const std::string& id) const {
    return findById(gardenTraditions, id);
}
const GardenPlant* HistoricalDatabase::findGardenPlant(const std::string& id) const {
    return findById(gardenPlants, id);
}
const Crop* HistoricalDatabase::findCrop(const std::string& id) const {
    return findById(crops, id);
}
const AgriculturalPractice* HistoricalDatabase::findPractice(const std::string& id) const {
    return findById(agriculturalPractices, id);
}
const AgriculturalSystem* HistoricalDatabase::findAgriculturalSystem(const std::string& id) const {
    return findById(agriculturalSystems, id);
}
const HistoricalExample* HistoricalDatabase::findExample(const std::string& id) const {
    return findById(examples, id);
}
const HistoricalSource* HistoricalDatabase::findSource(const std::string& id) const {
    return findById(sources, id);
}

std::vector<std::string> HistoricalDatabase::regionAncestors(const std::string& id) const {
    std::vector<std::string> result;
    std::string current = id;
    for (int depth = 0; depth < 64 && !current.empty(); ++depth) {
        const GeographicRegion* region = findRegion(current);
        if (!region) break;
        result.push_back(current);
        if (region->parentId.empty() || region->parentId == current) break;
        current = region->parentId;
    }
    return result;
}

bool HistoricalDatabase::regionMatches(const std::string& recordRegionId,
                                       const std::string& queryRegionId) const {
    if (recordRegionId.empty() || queryRegionId.empty()) return false;
    if (recordRegionId == queryRegionId) return true;
    if (recordRegionId == "europe") return true;
    const auto recordAncestors = regionAncestors(recordRegionId);
    const auto queryAncestors = regionAncestors(queryRegionId);
    auto contains = [](const std::vector<std::string>& list, const std::string& id) {
        return std::find(list.begin(), list.end(), id) != list.end();
    };
    return contains(recordAncestors, queryRegionId) ||
           contains(queryAncestors, recordRegionId);
}

bool HistoricalDatabase::regionListMatches(const std::vector<std::string>& recordRegions,
                                           const std::string& queryRegionId) const {
    if (queryRegionId.empty()) return !recordRegions.empty();
    for (const std::string& region : recordRegions) {
        if (regionMatches(region, queryRegionId)) return true;
    }
    return false;
}

int HistoricalDatabase::resolveYear(const HistoricalQueryContext& context) const {
    if (context.year > -1000000) return context.year;
    if (!context.periodId.empty()) {
        const HistoricalPeriod* period = findPeriod(context.periodId);
        if (period) {
            if (period->dateRange.openEnded) return period->dateRange.fromYear;
            return (period->dateRange.fromYear + period->dateRange.toYear) / 2;
        }
    }
    return -1000000;
}

std::string HistoricalDatabase::describeContext(const HistoricalQueryContext& context) const {
    std::ostringstream out;
    if (!context.regionId.empty()) out << "region=" << context.regionId << ' ';
    if (!context.periodId.empty()) out << "period=" << context.periodId << ' ';
    if (context.year > -1000000) out << "year=" << context.year << ' ';
    return out.str();
}

double HistoricalDatabase::applicabilityScore(
    const std::vector<RegionDateApplicability>& entries,
    const HistoricalQueryContext& context,
    const std::vector<std::string>& fallbackRegions,
    const std::vector<std::string>& fallbackPeriods,
    EvidenceLevel baseEvidence, float confidence,
    const std::string& id, bool isCropLike, bool& matched,
    HistoricalCompatibility& out) const {
    matched = false;
    const int year = resolveYear(context);
    const bool hasYear = year > -1000000 && context.year > -1000000;
    const bool hasPeriod = !context.periodId.empty();

    if (!entries.empty()) {
        bool regionHit = context.regionId.empty();
        double bestScore = -1.0;
        float bestConfidence = confidence;
        EvidenceLevel bestEvidence = baseEvidence;
        bool anyHardRegionHit = false;
        for (const RegionDateApplicability& entry : entries) {
            bool regionOk = context.regionId.empty() ||
                            regionMatches(entry.regionId, context.regionId);
            if (regionOk && !context.regionId.empty()) {
                anyHardRegionHit = true;
                regionHit = true;
            }
            if (!regionOk) continue;
            bool yearOk = true;
            if (hasYear && !entry.dateRange.contains(year)) yearOk = false;
            if (hasPeriod && !entry.periodId.empty() &&
                entry.periodId != context.periodId) {
                // A period-scoped entry not matching the requested period is
                // treated as a weaker/parallel applicability only when dates
                // still overlap; explicit mismatch with a dated range rejects.
                const HistoricalPeriod* requested = findPeriod(context.periodId);
                const HistoricalPeriod* entryPeriod = findPeriod(entry.periodId);
                if (requested && entryPeriod &&
                    !requested->dateRange.overlaps(entryPeriod->dateRange)) {
                    yearOk = false;
                }
            }
            if (yearOk) {
                const bool exactRegion = entry.regionId == context.regionId ||
                                         context.regionId.empty();
                double score = 0.50 + (exactRegion ? 0.22 : 0.12);
                if (hasPeriod && entry.periodId == context.periodId) score += 0.12;
                score += evidenceWeight(entry.evidence.level != EvidenceLevel::Unspecified
                                            ? entry.evidence.level
                                            : baseEvidence) * 0.5;
                score += 0.20 * (entry.evidence.level != EvidenceLevel::Unspecified
                                     ? entry.evidence.confidence
                                     : confidence);
                if (score > bestScore) {
                    bestScore = score;
                    bestConfidence = entry.evidence.level != EvidenceLevel::Unspecified &&
                                             entry.evidence.confidence > 0.0f
                                         ? entry.evidence.confidence
                                         : confidence;
                    bestEvidence = entry.evidence.level != EvidenceLevel::Unspecified
                                       ? entry.evidence.level
                                       : baseEvidence;
                }
            }
        }
        if (!regionHit && !context.regionId.empty()) {
            out.hardRejected = true;
            out.reason = "no applicability entry for region " + context.regionId;
            out.score = -1.0;
            return -1.0;
        }
        // Region matched but no date matched: only hard-reject when an
        // application window exists and the query has an explicit year.
        if (bestScore < 0.0) {
            if (hasYear && anyHardRegionHit) {
                out.hardRejected = true;
                out.reason = "outside documented availability window for " +
                             context.regionId + " at year " + std::to_string(year);
                out.score = -1.0;
                return -1.0;
            }
            // No year or period specified: accept region match as generic.
            if (!context.regionId.empty() && anyHardRegionHit) {
                matched = true;
                out.score = 0.45 + 0.2 * confidence;
                out.reason = "region match (date unspecified)";
                out.evidence = baseEvidence;
                out.confidence = confidence;
                return out.score;
            }
            out.hardRejected = true;
            out.reason = "no compatible applicability window";
            out.score = -1.0;
            return -1.0;
        }
        matched = true;
        out.score = bestScore;
        out.confidence = bestConfidence;
        out.evidence = bestEvidence;
        out.reason = "applicability match for " + describeContext(context);
        return bestScore;
    }

    // No explicit applicability entries: fall back to convenience links.
    if (!context.regionId.empty()) {
        if (fallbackRegions.empty() || regionListMatches(fallbackRegions, context.regionId)) {
            matched = true;
        } else {
            out.hardRejected = true;
            out.reason = "region not in record regionIds";
            out.score = -1.0;
            return -1.0;
        }
    }
    if (hasPeriod && !fallbackPeriods.empty()) {
        bool ok = false;
        for (const std::string& p : fallbackPeriods) {
            if (p == context.periodId) { ok = true; break; }
            const HistoricalPeriod* a = findPeriod(p);
            const HistoricalPeriod* b = findPeriod(context.periodId);
            if (a && b && a->dateRange.overlaps(b->dateRange)) { ok = true; break; }
        }
        if (!ok) {
            out.hardRejected = true;
            out.reason = "period not compatible with record periodIds";
            out.score = -1.0;
            return -1.0;
        }
        matched = true;
    } else if (!context.regionId.empty()) {
        matched = true;
    } else if (hasYear && !fallbackPeriods.empty()) {
        bool ok = false;
        for (const std::string& p : fallbackPeriods) {
            const HistoricalPeriod* period = findPeriod(p);
            if (period && period->dateRange.contains(year)) { ok = true; break; }
        }
        if (!ok) {
            out.hardRejected = true;
            out.reason = "year outside record periods";
            out.score = -1.0;
            return -1.0;
        }
        matched = true;
    } else {
        matched = true;
    }
    (void)id;
    (void)isCropLike;
    double score = 0.40 + 0.25 * confidence + evidenceWeight(baseEvidence);
    out.score = score;
    out.confidence = confidence;
    out.evidence = baseEvidence;
    out.reason = "link/fallback match";
    return score;
}

std::vector<HistoricalCompatibility> HistoricalDatabase::stylesFor(
    const HistoricalQueryContext& context) const {
    std::vector<HistoricalCompatibility> result;
    for (const HistoricalStyle& style : styles) {
        HistoricalCompatibility c;
        c.id = style.id;
        c.evidence = style.evidence.level;
        c.confidence = style.evidence.confidence;
        bool matched = false;
        applicabilityScore(style.applicability, context, style.regionIds,
                           style.periodIds, style.evidence.level,
                           style.evidence.confidence, style.id, false,
                           matched, c);
        if (!c.hardRejected) {
            if (!context.styleId.empty() && style.id == context.styleId) c.score += 0.25;
            if (!context.typologyId.empty()) {
                if (std::find(style.typologyIds.begin(), style.typologyIds.end(),
                              context.typologyId) != style.typologyIds.end())
                    c.score += 0.15;
            }
            for (const std::string& cultureId : context.cultureIds) {
                const HistoricalCulture* culture = findCulture(cultureId);
                if (culture && std::find(culture->styleIds.begin(),
                                         culture->styleIds.end(), style.id) !=
                                    culture->styleIds.end())
                    c.score += 0.18;
            }
            c.provenance.push_back("style:" + style.id);
        }
        result.push_back(std::move(c));
    }
    std::sort(result.begin(), result.end(), [](const auto& a, const auto& b) {
        if (a.hardRejected != b.hardRejected) return !a.hardRejected;
        if (a.score != b.score) return a.score > b.score;
        return a.id < b.id;
    });
    return result;
}

std::vector<HistoricalCompatibility> HistoricalDatabase::culturesFor(
    const HistoricalQueryContext& context) const {
    std::vector<HistoricalCompatibility> result;
    const int year = resolveYear(context);
    for (const HistoricalCulture& culture : cultures) {
        HistoricalCompatibility c;
        c.id = culture.id;
        c.evidence = culture.evidence.level;
        c.confidence = culture.evidence.confidence;
        bool rejected = false;
        if (!context.regionId.empty() && !culture.regionIds.empty() &&
            !regionListMatches(culture.regionIds, context.regionId)) {
            rejected = true;
            c.reason = "culture not present in region";
        }
        if (!rejected && context.year > -1000000 && !culture.periodIds.empty()) {
            bool any = false;
            for (const std::string& pid : culture.periodIds) {
                const HistoricalPeriod* p = findPeriod(pid);
                if (p && p->dateRange.contains(year)) { any = true; break; }
            }
            if (!any) { rejected = true; c.reason = "culture outside period"; }
        }
        if (!rejected && !context.periodId.empty() && !culture.periodIds.empty()) {
            bool any = false;
            for (const std::string& pid : culture.periodIds) {
                if (pid == context.periodId) { any = true; break; }
                const HistoricalPeriod* a = findPeriod(pid);
                const HistoricalPeriod* b = findPeriod(context.periodId);
                if (a && b && a->dateRange.overlaps(b->dateRange)) { any = true; break; }
            }
            if (!any) { rejected = true; c.reason = "culture outside requested period"; }
        }
        c.hardRejected = rejected;
        c.score = rejected ? -1.0 : 0.55 + 0.3 * culture.evidence.confidence +
                                  evidenceWeight(culture.evidence.level);
        if (!rejected && !context.cultureIds.empty() &&
            std::find(context.cultureIds.begin(), context.cultureIds.end(),
                      culture.id) != context.cultureIds.end())
            c.score += 0.25;
        c.provenance.push_back("culture:" + culture.id);
        result.push_back(std::move(c));
    }
    std::sort(result.begin(), result.end(), [](const auto& a, const auto& b) {
        if (a.hardRejected != b.hardRejected) return !a.hardRejected;
        if (a.score != b.score) return a.score > b.score;
        return a.id < b.id;
    });
    return result;
}

std::vector<HistoricalCompatibility> HistoricalDatabase::influencesFor(
    const std::string& cultureId,
    const HistoricalQueryContext& context) const {
    std::vector<HistoricalCompatibility> result;
    const HistoricalCulture* source = findCulture(cultureId);
    if (!source) return result;
    for (const std::string& targetId : source->influencesIds) {
        const HistoricalCulture* target = findCulture(targetId);
        if (!target) continue;
        HistoricalCompatibility c;
        c.id = targetId;
        c.evidence = source->evidence.level;
        c.confidence = source->evidence.confidence;
        bool regionOk = context.regionId.empty() ||
                        target->regionIds.empty() ||
                        regionListMatches(target->regionIds, context.regionId);
        c.hardRejected = !regionOk;
        c.reason = regionOk ? "cultural influence" : "influence target outside region";
        c.score = regionOk ? 0.6 + 0.25 * c.confidence : -1.0;
        c.provenance.push_back(cultureId + "->" + targetId);
        result.push_back(std::move(c));
    }
    std::sort(result.begin(), result.end(), [](const auto& a, const auto& b) {
        if (a.hardRejected != b.hardRejected) return !a.hardRejected;
        if (a.score != b.score) return a.score > b.score;
        return a.id < b.id;
    });
    return result;
}

std::vector<HistoricalCompatibility> HistoricalDatabase::materialsFor(
    const HistoricalQueryContext& context) const {
    std::vector<HistoricalCompatibility> result;
    for (const HistoricalMaterial& material : materials) {
        HistoricalCompatibility c;
        c.id = material.id;
        c.evidence = material.evidence.level;
        c.confidence = material.evidence.confidence;
        bool matched = false;
        applicabilityScore(material.availability, context, {}, {},
                           material.evidence.level, material.evidence.confidence,
                           material.id, false, matched, c);
        if (!c.hardRejected) c.provenance.push_back("material:" + material.id);
        result.push_back(std::move(c));
    }
    std::sort(result.begin(), result.end(), [](const auto& a, const auto& b) {
        if (a.hardRejected != b.hardRejected) return !a.hardRejected;
        if (a.score != b.score) return a.score > b.score;
        return a.id < b.id;
    });
    return result;
}

std::vector<HistoricalCompatibility> HistoricalDatabase::techniquesFor(
    const HistoricalQueryContext& context) const {
    std::vector<HistoricalCompatibility> result;
    for (const ConstructionTechnique& technique : techniques) {
        HistoricalCompatibility c;
        c.id = technique.id;
        c.evidence = technique.evidence.level;
        c.confidence = technique.evidence.confidence;
        bool matched = false;
        applicabilityScore(technique.availability, context, {}, {},
                           technique.evidence.level,
                           technique.evidence.confidence, technique.id, false,
                           matched, c);
        if (!c.hardRejected) c.provenance.push_back("technique:" + technique.id);
        result.push_back(std::move(c));
    }
    std::sort(result.begin(), result.end(), [](const auto& a, const auto& b) {
        if (a.hardRejected != b.hardRejected) return !a.hardRejected;
        if (a.score != b.score) return a.score > b.score;
        return a.id < b.id;
    });
    return result;
}

std::vector<HistoricalCompatibility> HistoricalDatabase::typologiesFor(
    const HistoricalQueryContext& context) const {
    std::vector<HistoricalCompatibility> result;
    for (const BuildingTypology& typology : typologies) {
        HistoricalCompatibility c;
        c.id = typology.id;
        c.evidence = typology.evidence.level;
        c.confidence = typology.evidence.confidence;
        bool matched = false;
        applicabilityScore(typology.availability, context, {}, {},
                           typology.evidence.level, typology.evidence.confidence,
                           typology.id, false, matched, c);
        if (!c.hardRejected) {
            if (!context.category.empty() && typology.category != context.category) {
                c.hardRejected = true;
                c.reason = "typology category mismatch";
                c.score = -1.0;
            } else if (!context.styleId.empty() &&
                       !typology.compatibleStyleIds.empty()) {
                if (std::find(typology.compatibleStyleIds.begin(),
                              typology.compatibleStyleIds.end(),
                              context.styleId) ==
                    typology.compatibleStyleIds.end()) {
                    c.hardRejected = true;
                    c.reason = "typology not compatible with style";
                    c.score = -1.0;
                }
            }
            if (!c.hardRejected) {
                if (!context.category.empty() && typology.category == context.category)
                    c.score += 0.12;
                if (!context.styleId.empty() &&
                    std::find(typology.compatibleStyleIds.begin(),
                              typology.compatibleStyleIds.end(),
                              context.styleId) != typology.compatibleStyleIds.end())
                    c.score += 0.20;
                c.provenance.push_back("typology:" + typology.id);
            }
        }
        result.push_back(std::move(c));
    }
    std::sort(result.begin(), result.end(), [](const auto& a, const auto& b) {
        if (a.hardRejected != b.hardRejected) return !a.hardRejected;
        if (a.score != b.score) return a.score > b.score;
        return a.id < b.id;
    });
    return result;
}

std::vector<HistoricalCompatibility> HistoricalDatabase::gardenTraditionsFor(
    const HistoricalQueryContext& context) const {
    std::vector<HistoricalCompatibility> result;
    for (const GardenTradition& garden : gardenTraditions) {
        HistoricalCompatibility c;
        c.id = garden.id;
        c.evidence = garden.evidence.level;
        c.confidence = garden.evidence.confidence;
        bool matched = false;
        applicabilityScore(garden.availability, context, garden.regionIds,
                           garden.periodIds, garden.evidence.level,
                           garden.evidence.confidence, garden.id, false,
                           matched, c);
        if (!c.hardRejected) {
            for (const std::string& cultureId : context.cultureIds) {
                if (std::find(garden.cultureIds.begin(), garden.cultureIds.end(),
                              cultureId) != garden.cultureIds.end())
                    c.score += 0.16;
            }
            c.provenance.push_back("gardenTradition:" + garden.id);
        }
        result.push_back(std::move(c));
    }
    std::sort(result.begin(), result.end(), [](const auto& a, const auto& b) {
        if (a.hardRejected != b.hardRejected) return !a.hardRejected;
        if (a.score != b.score) return a.score > b.score;
        return a.id < b.id;
    });
    return result;
}

std::vector<HistoricalCompatibility> HistoricalDatabase::gardenPlantsFor(
    const HistoricalQueryContext& context) const {
    std::vector<HistoricalCompatibility> result;
    for (const GardenPlant& plant : gardenPlants) {
        HistoricalCompatibility c;
        c.id = plant.id;
        c.evidence = plant.evidence.level;
        c.confidence = plant.evidence.confidence;
        bool matched = false;
        applicabilityScore(plant.availability, context, {}, {},
                           plant.evidence.level, plant.evidence.confidence,
                           plant.id, false, matched, c);
        if (!c.hardRejected) c.provenance.push_back("gardenPlant:" + plant.id);
        result.push_back(std::move(c));
    }
    std::sort(result.begin(), result.end(), [](const auto& a, const auto& b) {
        if (a.hardRejected != b.hardRejected) return !a.hardRejected;
        if (a.score != b.score) return a.score > b.score;
        return a.id < b.id;
    });
    return result;
}

std::vector<HistoricalCompatibility> HistoricalDatabase::cropsFor(
    const HistoricalQueryContext& context) const {
    std::vector<HistoricalCompatibility> result;
    const int year = context.year > -1000000 ? context.year : -1000000;
    for (const Crop& crop : crops) {
        HistoricalCompatibility c;
        c.id = crop.id;
        c.evidence = crop.evidence.level;
        c.confidence = crop.evidence.confidence;
        bool rejected = false;
        if (year > -1000000 && crop.notBeforeYear > -1000000 &&
            year < crop.notBeforeYear) {
            rejected = true;
            c.reason = "crop not present in Europe before " +
                       std::to_string(crop.notBeforeYear) +
                       (crop.notBeforeNote.empty() ? "" : " (" + crop.notBeforeNote + ")");
        }
        if (!rejected) {
            std::vector<RegionDateApplicability> entries;
            entries.reserve(crop.availability.size());
            for (const CropAvailability& a : crop.availability) {
                if (!a.hardConstraint) continue;
                RegionDateApplicability entry;
                entry.regionId = a.regionId;
                entry.dateRange = a.dateRange;
                entry.evidence.level = a.evidence;
                entry.evidence.confidence = a.confidence;
                entries.push_back(std::move(entry));
            }
            bool matched = false;
            if (!crop.availability.empty()) {
                // For crops, absence of a region availability entry means not
                // documented/available there (hard reject).
                double bestScore = -1.0;
                float bestConf = crop.evidence.confidence;
                EvidenceLevel bestEv = crop.evidence.level;
                bool anyRegion = context.regionId.empty();
                for (const CropAvailability& a : crop.availability) {
                    bool regionOk = context.regionId.empty() ||
                                    regionMatches(a.regionId, context.regionId);
                    if (regionOk && !context.regionId.empty()) anyRegion = true;
                    if (!regionOk) continue;
                    bool yearOk = context.year <= -1000000 ||
                                  a.dateRange.contains(context.year) ||
                                  !a.hardConstraint;
                    if (!yearOk) continue;
                    if (context.month > 0 && !crop.sowMonths.empty() &&
                        !crop.harvestMonths.empty()) {
                        // Month is only a soft seasonal hint; never reject.
                    }
                    double score = 0.52 + (a.hardConstraint ? 0.18 : 0.05) +
                                   evidenceWeight(a.evidence) * 0.5 +
                                   0.2 * a.confidence;
                    if (score > bestScore) {
                        bestScore = score;
                        bestConf = a.confidence;
                        bestEv = a.evidence;
                    }
                }
                if (!anyRegion) {
                    rejected = true;
                    c.reason = "no historical availability for region " +
                               context.regionId;
                } else if (bestScore < 0.0) {
                    rejected = true;
                    c.reason = "outside regional availability window";
                } else {
                    matched = true;
                    c.score = bestScore;
                    c.confidence = bestConf;
                    c.evidence = bestEv;
                    c.reason = "crop availability match";
                    c.provenance.push_back("crop:" + crop.id);
                    if (!context.cultureIds.empty()) {
                        for (const std::string& cid : context.cultureIds) {
                            const HistoricalCulture* culture = findCulture(cid);
                            if (culture && std::find(culture->cropIds.begin(),
                                                     culture->cropIds.end(),
                                                     crop.id) !=
                                                culture->cropIds.end())
                                c.score += 0.12;
                        }
                    }
                }
                (void)entries;
                (void)matched;
            } else {
                // No availability data: low-confidence generic crop.
                double score = 0.25 + 0.2 * crop.evidence.confidence;
                if (!context.regionId.empty()) {
                    c.reason = "no region availability entries (uncertain)";
                    c.score = score;
                } else {
                    c.score = score;
                }
                c.provenance.push_back("crop:" + crop.id);
            }
        }
        if (rejected) {
            c.hardRejected = true;
            c.score = -1.0;
        }
        result.push_back(std::move(c));
    }
    std::sort(result.begin(), result.end(), [](const auto& a, const auto& b) {
        if (a.hardRejected != b.hardRejected) return !a.hardRejected;
        if (a.score != b.score) return a.score > b.score;
        return a.id < b.id;
    });
    return result;
}

std::vector<HistoricalCompatibility> HistoricalDatabase::agriculturalSystemsFor(
    const HistoricalQueryContext& context) const {
    std::vector<HistoricalCompatibility> result;
    for (const AgriculturalSystem& system : agriculturalSystems) {
        HistoricalCompatibility c;
        c.id = system.id;
        c.evidence = system.evidence.level;
        c.confidence = system.evidence.confidence;
        bool matched = false;
        applicabilityScore(system.applicability, context, system.regionIds,
                           system.periodIds, system.evidence.level,
                           system.evidence.confidence, system.id, false,
                           matched, c);
        if (!c.hardRejected) {
            for (const std::string& cultureId : context.cultureIds) {
                if (std::find(system.cultureIds.begin(), system.cultureIds.end(),
                              cultureId) != system.cultureIds.end())
                    c.score += 0.15;
            }
            c.provenance.push_back("agriculturalSystem:" + system.id);
        }
        result.push_back(std::move(c));
    }
    std::sort(result.begin(), result.end(), [](const auto& a, const auto& b) {
        if (a.hardRejected != b.hardRejected) return !a.hardRejected;
        if (a.score != b.score) return a.score > b.score;
        return a.id < b.id;
    });
    return result;
}

std::vector<HistoricalCompatibility> HistoricalDatabase::practicesFor(
    const HistoricalQueryContext& context) const {
    std::vector<HistoricalCompatibility> result;
    for (const AgriculturalPractice& practice : agriculturalPractices) {
        HistoricalCompatibility c;
        c.id = practice.id;
        c.evidence = practice.evidence.level;
        c.confidence = practice.evidence.confidence;
        bool matched = false;
        applicabilityScore(practice.availability, context, {}, {},
                           practice.evidence.level, practice.evidence.confidence,
                           practice.id, false, matched, c);
        if (!c.hardRejected) {
            if (!context.category.empty() && practice.category != context.category) {
                c.hardRejected = true;
                c.reason = "practice category mismatch";
                c.score = -1.0;
            } else {
                c.provenance.push_back("practice:" + practice.id);
            }
        }
        result.push_back(std::move(c));
    }
    std::sort(result.begin(), result.end(), [](const auto& a, const auto& b) {
        if (a.hardRejected != b.hardRejected) return !a.hardRejected;
        if (a.score != b.score) return a.score > b.score;
        return a.id < b.id;
    });
    return result;
}

std::vector<HistoricalCompatibility> HistoricalDatabase::examplesFor(
    const HistoricalQueryContext& context) const {
    std::vector<HistoricalCompatibility> result;
    const int year = resolveYear(context);
    for (const HistoricalExample& example : examples) {
        HistoricalCompatibility c;
        c.id = example.id;
        c.evidence = example.evidence.level;
        c.confidence = example.evidence.confidence;
        bool rejected = false;
        if (!context.regionId.empty() &&
            !regionMatches(example.regionId, context.regionId)) {
            rejected = true;
            c.reason = "example outside region";
        }
        if (!rejected && context.year > -1000000 &&
            !example.dateRange.contains(year)) {
            rejected = true;
            c.reason = "example outside year";
        }
        if (!rejected && !context.periodId.empty()) {
            const HistoricalPeriod* p = findPeriod(context.periodId);
            if (p && !example.dateRange.overlaps(p->dateRange)) {
                rejected = true;
                c.reason = "example outside period";
            }
        }
        if (!rejected && !context.styleId.empty() &&
            std::find(example.styleIds.begin(), example.styleIds.end(),
                      context.styleId) == example.styleIds.end()) {
            rejected = true;
            c.reason = "example style mismatch";
        }
        if (!rejected && !context.typologyId.empty() &&
            example.typologyId != context.typologyId &&
            example.gardenTraditionId != context.typologyId) {
            rejected = true;
            c.reason = "example typology mismatch";
        }
        c.hardRejected = rejected;
        c.score = rejected ? -1.0 : 0.5 + 0.3 * example.evidence.confidence +
                                      evidenceWeight(example.evidence.level);
        if (!rejected) c.provenance.push_back("example:" + example.id);
        result.push_back(std::move(c));
    }
    std::sort(result.begin(), result.end(), [](const auto& a, const auto& b) {
        if (a.hardRejected != b.hardRejected) return !a.hardRejected;
        if (a.score != b.score) return a.score > b.score;
        return a.id < b.id;
    });
    return result;
}

std::vector<HistoricalCompatibility> HistoricalDatabase::transitionsAt(
    const std::string& regionId, int year) const {
    std::vector<HistoricalCompatibility> result;
    for (const HistoricalPeriod& period : periods) {
        if (!period.dateRange.contains(year)) continue;
        if (!regionId.empty() && !period.regionIds.empty() &&
            !regionListMatches(period.regionIds, regionId)) continue;
        HistoricalCompatibility c;
        c.id = period.id;
        c.evidence = period.evidence.level;
        c.confidence = period.evidence.confidence;
        c.score = 0.5 + 0.3 * period.evidence.confidence;
        // Transition proximity: within 60 years of period boundaries.
        const int window = 60;
        bool transitioning = false;
        if (period.dateRange.fromYear <= year &&
            year - period.dateRange.fromYear <= window) transitioning = true;
        if (!period.dateRange.openEnded &&
            period.dateRange.toYear >= year &&
            period.dateRange.toYear - year <= window) transitioning = true;
        if (transitioning) {
            c.score += 0.25;
            c.reason = "near period boundary";
        }
        if (!period.transitionNote.empty()) c.provenance.push_back(period.transitionNote);
        result.push_back(std::move(c));
    }
    std::sort(result.begin(), result.end(), [](const auto& a, const auto& b) {
        if (a.score != b.score) return a.score > b.score;
        return a.id < b.id;
    });
    return result;
}

bool HistoricalDatabase::cropAvailableIn(const std::string& cropId,
                                         const std::string& regionId,
                                         int year) const {
    HistoricalQueryContext ctx;
    ctx.regionId = regionId;
    ctx.year = year;
    for (const auto& c : cropsFor(ctx)) {
        if (c.id == cropId) return !c.hardRejected;
    }
    return false;
}

bool HistoricalDatabase::stylePresentIn(const std::string& styleId,
                                        const std::string& regionId,
                                        int year) const {
    HistoricalQueryContext ctx;
    ctx.regionId = regionId;
    ctx.year = year;
    for (const auto& c : stylesFor(ctx)) {
        if (c.id == styleId) return !c.hardRejected;
    }
    return false;
}

bool HistoricalDatabase::materialAvailableIn(const std::string& materialId,
                                             const std::string& regionId,
                                             int year) const {
    HistoricalQueryContext ctx;
    ctx.regionId = regionId;
    ctx.year = year;
    for (const auto& c : materialsFor(ctx)) {
        if (c.id == materialId) return !c.hardRejected;
    }
    return false;
}

bool HistoricalDatabase::validate(std::string* error,
                                  std::vector<std::string>* warnings) const {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    if (databaseId.empty()) return fail("empty databaseId");
    if (formatVersion != kFormatVersion)
        return fail("unsupported historical database format version");
    (void)warnings;

    auto checkUnique = [&](const auto& items, const char* kind) -> bool {
        std::unordered_set<std::string> seen;
        for (const auto& item : items) {
            if (item.id.empty()) {
                if (error) *error = std::string("empty id in ") + kind;
                return false;
            }
            if (!seen.insert(item.id).second) {
                if (error) *error = std::string("duplicate id '") + item.id +
                                    "' in " + kind;
                return false;
            }
        }
        return true;
    };
    std::unordered_map<std::string, std::string> regionParents;
    if (!checkUnique(regions, "regions")) return false;
    if (!checkUnique(periods, "periods")) return false;
    if (!checkUnique(cultures, "cultures")) return false;
    if (!checkUnique(styles, "styles")) return false;
    if (!checkUnique(materials, "materials")) return false;
    if (!checkUnique(techniques, "techniques")) return false;
    if (!checkUnique(typologies, "typologies")) return false;
    if (!checkUnique(gardenTraditions, "gardenTraditions")) return false;
    if (!checkUnique(gardenPlants, "gardenPlants")) return false;
    if (!checkUnique(crops, "crops")) return false;
    if (!checkUnique(agriculturalPractices, "agriculturalPractices")) return false;
    if (!checkUnique(agriculturalSystems, "agriculturalSystems")) return false;
    if (!checkUnique(examples, "examples")) return false;
    if (!checkUnique(sources, "sources")) return false;
    for (const GeographicRegion& r : regions) {
        if (!r.valid()) return fail("invalid region '" + r.id + "'");
        if (!checkUnique(regions, "regions")) return false;
        regionParents[r.id] = r.parentId;
    }
    for (const HistoricalPeriod& p : periods) {
        if (!p.valid()) return fail("invalid period '" + p.id + "'");
    }
    for (const HistoricalCulture& c : cultures) {
        if (!c.valid()) return fail("invalid culture '" + c.id + "'");
    }
    for (const HistoricalStyle& s : styles) {
        if (!s.valid()) return fail("invalid style '" + s.id + "'");
    }
    for (const HistoricalMaterial& m : materials) {
        if (!m.valid()) return fail("invalid material '" + m.id + "'");
    }
    for (const ConstructionTechnique& t : techniques) {
        if (!t.valid()) return fail("invalid technique '" + t.id + "'");
    }
    for (const BuildingTypology& t : typologies) {
        if (!t.valid()) return fail("invalid typology '" + t.id + "'");
    }
    for (const GardenTradition& g : gardenTraditions) {
        if (!g.valid()) return fail("invalid garden tradition '" + g.id + "'");
    }
    for (const GardenPlant& p : gardenPlants) {
        if (!p.valid()) return fail("invalid garden plant '" + p.id + "'");
    }
    for (const Crop& c : crops) {
        if (!c.valid()) return fail("invalid crop '" + c.id + "'");
    }
    for (const AgriculturalPractice& p : agriculturalPractices) {
        if (!p.valid()) return fail("invalid agricultural practice '" + p.id + "'");
    }
    for (const AgriculturalSystem& s : agriculturalSystems) {
        if (!s.valid()) return fail("invalid agricultural system '" + s.id + "'");
    }
    for (const HistoricalExample& e : examples) {
        if (!e.valid()) return fail("invalid example '" + e.id + "'");
    }
    for (const HistoricalSource& s : sources) {
        if (!s.valid()) return fail("invalid source '" + s.id + "'");
    }

    auto requireRegion = [&](const std::string& id, const std::string& where) {
        if (!id.empty() && !findRegion(id))
            return fail("unknown region '" + id + "' in " + where);
        return true;
    };
    auto requirePeriod = [&](const std::string& id, const std::string& where) {
        if (!id.empty() && !findPeriod(id))
            return fail("unknown period '" + id + "' in " + where);
        return true;
    };
    auto checkRegions = [&](const std::vector<std::string>& ids, const std::string& where) {
        for (const std::string& id : ids) if (!requireRegion(id, where)) return false;
        return true;
    };
    auto checkPeriods = [&](const std::vector<std::string>& ids, const std::string& where) {
        for (const std::string& id : ids) if (!requirePeriod(id, where)) return false;
        return true;
    };
    auto checkApplicability = [&](const std::vector<RegionDateApplicability>& entries,
                                  const std::string& where) {
        for (const auto& a : entries) {
            if (!a.valid()) return fail("invalid applicability entry in " + where);
            if (!requireRegion(a.regionId, where)) return false;
            if (!a.periodId.empty() && !requirePeriod(a.periodId, where)) return false;
            if (a.evidence.level == EvidenceLevel::Unspecified) {
                if (warnings) warnings->push_back("unspecified evidence in " + where);
            }
        }
        return true;
    };

    for (const auto& r : regions) {
        if (!r.parentId.empty()) {
            if (!requireRegion(r.parentId, "region " + r.id)) return false;
        }
    }
    for (const auto& r : regions) {
        // Detect parent cycles.
        std::unordered_set<std::string> seen;
        std::string cur = r.id;
        while (!cur.empty() && regionParents.count(cur)) {
            if (!seen.insert(cur).second)
                return fail("region parent cycle at '" + cur + "'");
            cur = regionParents[cur];
        }
    }
    for (const auto& p : periods) {
        if (!checkRegions(p.regionIds, "period " + p.id)) return false;
        if (!checkPeriods(p.predecessorIds, "period " + p.id)) return false;
        if (!checkPeriods(p.successorIds, "period " + p.id)) return false;
        if (p.evidence.level == EvidenceLevel::Unspecified && warnings)
            warnings->push_back("period without evidence level: " + p.id);
    }
    for (const auto& c : cultures) {
        if (!checkRegions(c.regionIds, "culture " + c.id)) return false;
        if (!checkPeriods(c.periodIds, "culture " + c.id)) return false;
        for (const auto& id : c.styleIds)
            if (!findStyle(id)) return fail("unknown style '" + id + "' in culture " + c.id);
        for (const auto& id : c.agriculturalSystemIds)
            if (!findAgriculturalSystem(id))
                return fail("unknown agricultural system '" + id + "' in culture " + c.id);
        for (const auto& id : c.gardenTraditionIds)
            if (!findGardenTradition(id))
                return fail("unknown garden tradition '" + id + "' in culture " + c.id);
        for (const auto& id : c.cropIds)
            if (!findCrop(id)) return fail("unknown crop '" + id + "' in culture " + c.id);
        for (const auto& id : c.influencedByIds)
            if (!findCulture(id)) return fail("unknown culture '" + id + "' in culture " + c.id);
        for (const auto& id : c.influencesIds)
            if (!findCulture(id)) return fail("unknown culture '" + id + "' in culture " + c.id);
    }
    for (const auto& s : styles) {
        if (!checkPeriods(s.periodIds, "style " + s.id)) return false;
        if (!checkRegions(s.regionIds, "style " + s.id)) return false;
        if (!checkApplicability(s.applicability, "style " + s.id)) return false;
        for (const auto& id : s.parentStyleIds)
            if (!findStyle(id)) return fail("unknown parent style '" + id + "' in style " + s.id);
        for (const auto& id : s.influenceStyleIds)
            if (!findStyle(id)) return fail("unknown influence style '" + id + "' in style " + s.id);
        for (const auto& id : s.typologyIds)
            if (!findTypology(id)) return fail("unknown typology '" + id + "' in style " + s.id);
        for (const auto& id : s.exampleIds)
            if (!findExample(id)) return fail("unknown example '" + id + "' in style " + s.id);
        for (const auto& id : s.characteristics.materialIds)
            if (!findMaterial(id)) return fail("unknown material '" + id + "' in style " + s.id);
        for (const auto& id : s.characteristics.techniqueIds)
            if (!findTechnique(id)) return fail("unknown technique '" + id + "' in style " + s.id);
    }
    for (const auto& m : materials) {
        if (!checkApplicability(m.availability, "material " + m.id)) return false;
    }
    for (const auto& t : techniques) {
        if (!checkApplicability(t.availability, "technique " + t.id)) return false;
        for (const auto& id : t.materialIds)
            if (!findMaterial(id)) return fail("unknown material '" + id + "' in technique " + t.id);
    }
    for (const auto& t : typologies) {
        if (!t.parentId.empty() && !findTypology(t.parentId))
            return fail("unknown parent typology '" + t.parentId + "' in " + t.id);
        if (!checkApplicability(t.availability, "typology " + t.id)) return false;
        for (const auto& id : t.compatibleStyleIds)
            if (!findStyle(id)) return fail("unknown style '" + id + "' in typology " + t.id);
        for (const auto& id : t.exampleIds)
            if (!findExample(id)) return fail("unknown example '" + id + "' in typology " + t.id);
    }
    for (const auto& g : gardenTraditions) {
        if (!checkPeriods(g.periodIds, "garden tradition " + g.id)) return false;
        if (!checkRegions(g.regionIds, "garden tradition " + g.id)) return false;
        if (!checkApplicability(g.availability, "garden tradition " + g.id)) return false;
        for (const auto& id : g.cultureIds)
            if (!findCulture(id)) return fail("unknown culture '" + id + "' in garden tradition " + g.id);
        for (const auto& id : g.plantIds)
            if (!findGardenPlant(id)) return fail("unknown plant '" + id + "' in garden tradition " + g.id);
        for (const auto& id : g.exampleIds)
            if (!findExample(id)) return fail("unknown example '" + id + "' in garden tradition " + g.id);
    }
    for (const auto& p : gardenPlants) {
        if (!checkApplicability(p.availability, "garden plant " + p.id)) return false;
    }
    for (const auto& c : crops) {
        for (const auto& a : c.availability) {
            if (!a.valid()) return fail("invalid crop availability in " + c.id);
            if (!requireRegion(a.regionId, "crop " + c.id)) return false;
            if (a.hardConstraint && c.notBeforeYear > -1000000 &&
                a.dateRange.fromYear < c.notBeforeYear) {
                return fail("crop '" + c.id + "' availability starts before documented "
                            "introduction boundary " + std::to_string(c.notBeforeYear));
            }
            if (a.evidence == EvidenceLevel::Unspecified && warnings)
                warnings->push_back("unspecified crop evidence in " + c.id);
        }
        for (const auto& id : c.originRegionIds)
            if (!requireRegion(id, "crop " + c.id)) return false;
    }
    for (const auto& p : agriculturalPractices) {
        if (!checkApplicability(p.availability, "agricultural practice " + p.id))
            return false;
    }
    for (const auto& s : agriculturalSystems) {
        if (!checkRegions(s.regionIds, "agricultural system " + s.id)) return false;
        if (!checkPeriods(s.periodIds, "agricultural system " + s.id)) return false;
        if (!checkApplicability(s.applicability, "agricultural system " + s.id))
            return false;
        for (const auto& id : s.cultureIds)
            if (!findCulture(id)) return fail("unknown culture '" + id + "' in agricultural system " + s.id);
        for (const auto& id : s.cropIds)
            if (!findCrop(id)) return fail("unknown crop '" + id + "' in agricultural system " + s.id);
        for (const auto& id : s.practiceIds)
            if (!findPractice(id)) return fail("unknown practice '" + id + "' in agricultural system " + s.id);
        for (const auto& id : s.ruralTypologyIds)
            if (!findTypology(id)) return fail("unknown typology '" + id + "' in agricultural system " + s.id);
        for (const auto& id : s.exampleIds)
            if (!findExample(id)) return fail("unknown example '" + id + "' in agricultural system " + s.id);
    }
    for (const auto& e : examples) {
        if (!requireRegion(e.regionId, "example " + e.id)) return false;
        for (const auto& id : e.styleIds)
            if (!findStyle(id)) return fail("unknown style '" + id + "' in example " + e.id);
        for (const auto& id : e.cultureIds)
            if (!findCulture(id)) return fail("unknown culture '" + id + "' in example " + e.id);
        if (!e.typologyId.empty() && !findTypology(e.typologyId))
            return fail("unknown typology '" + e.typologyId + "' in example " + e.id);
        if (!e.gardenTraditionId.empty() && !findGardenTradition(e.gardenTraditionId))
            return fail("unknown garden tradition '" + e.gardenTraditionId + "' in example " + e.id);
        if (!e.agriculturalSystemId.empty() && !findAgriculturalSystem(e.agriculturalSystemId))
            return fail("unknown agricultural system '" + e.agriculturalSystemId + "' in example " + e.id);
        for (const auto& ref : e.sourceRefs)
            if (!findSource(ref)) return fail("unknown source '" + ref + "' in example " + e.id);
        for (const auto& ref : e.evidence.sourceRefs)
            if (!findSource(ref)) return fail("unknown source '" + ref + "' in example " + e.id);
    }
    return true;
}

bool HistoricalDatabase::fromJson(const geojson::Value& value,
                                  std::string* error) {
    if (!value.isObject()) {
        if (error) *error = "historical database root must be an object";
        return false;
    }
    std::string format;
    if (!historyjson::readString(value, "format", format) ||
        format != kFormatIdentifier) {
        if (error) *error = "expected format 'vulkan-history'";
        return false;
    }
    int version = 0;
    if (!historyjson::readInt(value, "version", version) ||
        version != kFormatVersion) {
        if (error) *error = "unsupported vulkan-history version";
        return false;
    }
    formatVersion = version;
    historyjson::readString(value, "databaseId", databaseId);
    if (!readArray(value, "regions", regions, error)) return false;
    if (!readArray(value, "periods", periods, error)) return false;
    if (!readArray(value, "cultures", cultures, error)) return false;
    if (!readArray(value, "styles", styles, error)) return false;
    if (!readArray(value, "materials", materials, error)) return false;
    if (!readArray(value, "techniques", techniques, error)) return false;
    if (!readArray(value, "typologies", typologies, error)) return false;
    if (!readArray(value, "gardenTraditions", gardenTraditions, error)) return false;
    if (!readArray(value, "gardenPlants", gardenPlants, error)) return false;
    if (!readArray(value, "crops", crops, error)) return false;
    if (!readArray(value, "agriculturalPractices", agriculturalPractices, error))
        return false;
    if (!readArray(value, "agriculturalSystems", agriculturalSystems, error))
        return false;
    if (!readArray(value, "examples", examples, error)) return false;
    if (!readArray(value, "sources", sources, error)) return false;
    return validate(error, nullptr);
}

geojson::Value HistoricalDatabase::toJson() const {
    geojson::Value root = historyjson::makeObject();
    historyjson::setString(root, "format", kFormatIdentifier);
    historyjson::setNumber(root, "version", formatVersion);
    historyjson::setString(root, "databaseId", databaseId);
    historyjson::setMember(root, "regions", writeArray(regions));
    historyjson::setMember(root, "periods", writeArray(periods));
    historyjson::setMember(root, "cultures", writeArray(cultures));
    historyjson::setMember(root, "styles", writeArray(styles));
    historyjson::setMember(root, "materials", writeArray(materials));
    historyjson::setMember(root, "techniques", writeArray(techniques));
    historyjson::setMember(root, "typologies", writeArray(typologies));
    historyjson::setMember(root, "gardenTraditions", writeArray(gardenTraditions));
    historyjson::setMember(root, "gardenPlants", writeArray(gardenPlants));
    historyjson::setMember(root, "crops", writeArray(crops));
    historyjson::setMember(root, "agriculturalPractices",
                           writeArray(agriculturalPractices));
    historyjson::setMember(root, "agriculturalSystems",
                           writeArray(agriculturalSystems));
    historyjson::setMember(root, "examples", writeArray(examples));
    historyjson::setMember(root, "sources", writeArray(sources));
    return root;
}

std::string HistoricalDatabase::serialize() const {
    return documentJsonString(toJson());
}

bool HistoricalDatabase::loadFromFile(const std::string& path,
                                      std::string* error) {
    geojson::Value value;
    std::string parseError;
    if (!geojson::parseFile(path, value, parseError)) {
        if (error) *error = "failed to parse '" + path + "': " + parseError;
        return false;
    }
    std::string loadError;
    if (!fromJson(value, &loadError)) {
        if (error) *error = path + ": " + loadError;
        return false;
    }
    return true;
}

bool HistoricalDatabase::saveToFile(const std::string& path,
                                    std::string* error) const {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) {
        if (error) *error = "cannot open '" + path + "' for writing";
        return false;
    }
    out << serialize() << '\n';
    if (!out.good()) {
        if (error) *error = "failed writing '" + path + "'";
        return false;
    }
    return true;
}

std::string HistoricalDatabase::resolveBuiltinPath() {
    const std::vector<std::string> candidates = {
        "assets/history/european_civilizations.vkhistory",
        "../assets/history/european_civilizations.vkhistory",
        "bin/assets/history/european_civilizations.vkhistory",
        "../../assets/history/european_civilizations.vkhistory"
    };
    for (const std::string& candidate : candidates) {
        std::ifstream test(candidate, std::ios::binary);
        if (test.good()) return candidate;
    }
    return candidates.front();
}

bool HistoricalDatabase::loadBuiltin(HistoricalDatabase& out,
                                     std::string* error) {
    return out.loadFromFile(resolveBuiltinPath(), error);
}

uint64_t HistoricalDatabase::contentHash() const {
    return documentJsonHash(toJson());
}
