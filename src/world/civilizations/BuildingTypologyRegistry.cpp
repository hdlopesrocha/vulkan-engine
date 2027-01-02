#include "src/world/civilizations/BuildingTypologyRegistry.hpp"

#include <algorithm>
#include <set>
#include <sstream>

namespace {

struct CapabilityTemplate {
    const char* id;
    BuildingCapabilityState state;
    const char* programId;
    const char* generatorId;
    bool dispatchable;
    bool standalone;
    const char* limitation;
    const char* diagnostic;
};

const CapabilityTemplate* findTemplate(const std::string& id) {
    static const CapabilityTemplate kTemplates[] = {
        {"house", BuildingCapabilityState::Supported, "residential", "ResidentialBuildingGenerator", true, true, "Residential generator style/regional presets; generic detached house only, with no urban plot or street context.", ""},
        {"farmhouse", BuildingCapabilityState::Supported, "residential", "ResidentialBuildingGenerator", true, true, "Standalone dwelling is generated; farm outbuildings/fields belong to the separate agricultural landscape programme.", ""},
        {"casa-de-sobrado", BuildingCapabilityState::Supported, "residential", "ResidentialBuildingGenerator", true, true, "Two-storey northern Portuguese preset; no full interior furnishing.", ""},
        {"casa-alentejana", BuildingCapabilityState::Supported, "residential", "ResidentialBuildingGenerator", true, true, "Shares the Alentejo single-storey wing plan form with monte.", ""},
        {"casa-algarvia", BuildingCapabilityState::Supported, "residential", "ResidentialBuildingGenerator", true, true, "Algarve açoteia/cistern/shutter preset; no urban street plot.", ""},
        {"palheiro", BuildingCapabilityState::Supported, "residential", "ResidentialBuildingGenerator", true, true, "Madeira steep-thatch A-frame; agriculture landscapes can also emit a palheiro farm building.", ""},
        {"casa-acoriana", BuildingCapabilityState::Supported, "residential", "ResidentialBuildingGenerator", true, true, "Azores whitewashed volcanic-trim preset; simplified socas/veranda geometry.", ""},
        {"townhouse", BuildingCapabilityState::Partial, "residential", "ResidentialBuildingGenerator", true, true, "Residential generator emits a detached generic house; no row/party-wall, narrow urban plot, shopfront or street-facing programme.", ""},
        {"courtyard-house", BuildingCapabilityState::Supported, "residential", "ResidentialBuildingGenerator", true, true, "Dedicated four-wing courtyard plan form; validated in CPU tests, not in the archived lab capture set.", ""},
        {"domus", BuildingCapabilityState::Supported, "residential", "ResidentialBuildingGenerator", true, true, "Roman atrium/peristyle/triclinium approximation; no baths or complete urban context.", ""},
        {"insula", BuildingCapabilityState::Unsupported, "", "", false, false, "No multi-storey Roman insula/tenement or street-level shop programme; residential roman-classical emits a domus and is not mapped here.", "No standalone building programme for 'insula': No multi-storey Roman insula/tenement or street-level shop programme; residential roman-classical emits a domus and is not mapped here."},
        {"villa", BuildingCapabilityState::Partial, "residential", "ResidentialBuildingGenerator", true, true, "Residential generator emits courtyard/symmetric house presets; no integrated baths, library, peristyle garden or elite villa complex.", ""},
        {"villa-rustica", BuildingCapabilityState::Partial, "residential", "ResidentialBuildingGenerator", true, true, "Residential RomanDomus core only; pars rustica, torcularium, granary and baths are not generated as a standalone building (agricultural landscape can emit a Roman estate layout).", ""},
        {"monte", BuildingCapabilityState::Supported, "residential", "ResidentialBuildingGenerator", true, true, "Alentejo wing house core (cellar/eira/outbuilding included); no full agricultural estate layout as standalone.", ""},
        {"quinta", BuildingCapabilityState::Partial, "agricultural-landscape", "AgricultureGenerator", true, false, "Returns the complete regional agricultural landscape plan containing a generated quinta/farmhouse main house and farm structures; no standalone quinta manor/chapel/garden programme.", ""},
        {"palace", BuildingCapabilityState::Partial, "residential", "ResidentialBuildingGenerator", true, true, "Generic symmetric residential plan; no palace enfilade, ceremonial rooms, chapel, courtyard wings or garden integration.", ""},
        {"manor-house", BuildingCapabilityState::Partial, "residential", "ResidentialBuildingGenerator", true, true, "Generic Renaissance/symmetric or vernacular house; no chapel, courtyard, estate buildings or formal garden composition.", ""},
        {"country-house", BuildingCapabilityState::Partial, "residential", "ResidentialBuildingGenerator", true, true, "Generic symmetric/vernacular house; no state rooms, library, service wings or landscape park.", ""},
        {"apartment-building", BuildingCapabilityState::Partial, "residential", "ResidentialBuildingGenerator", true, true, "Residential generator creates 1-4 storeys with stair; no multiple flats/units, lifts, common areas or shopfronts.", ""},
        {"church", BuildingCapabilityState::Supported, "religious", "ReligiousBuildingGenerator", true, true, "Style-driven church approximation; no sculpture/tracery detail.", ""},
        {"parish-church", BuildingCapabilityState::Supported, "religious", "ReligiousBuildingGenerator", true, true, "Style/profile-driven parish church; rendered in Religious Lab.", ""},
        {"rural-chapel", BuildingCapabilityState::Supported, "religious", "ReligiousBuildingGenerator", true, true, "Chapel plan with bell gable/tower; simplified interior.", ""},
        {"cathedral", BuildingCapabilityState::Supported, "religious", "ReligiousBuildingGenerator", true, true, "Style-driven cathedral plan; high octree node cost, no constructional detail.", ""},
        {"monastery", BuildingCapabilityState::Supported, "religious", "ReligiousBuildingGenerator", true, true, "Church plus cloister/monastic ranges; no granges/estate/fishpond complex.", ""},
        {"convent", BuildingCapabilityState::Supported, "religious", "ReligiousBuildingGenerator", true, true, "Shares the monastery complex plan form; no distinct mendicant urban convent plan.", ""},
        {"abbey", BuildingCapabilityState::Supported, "religious", "ReligiousBuildingGenerator", true, true, "Shares the monastery complex plan form; no grange/mill/dovecote estate complex.", ""},
        {"basilica", BuildingCapabilityState::Supported, "religious", "ReligiousBuildingGenerator", true, true, "Cathedral-like large church profile; no full early-Christian atrium/narthex/martyrium.", ""},
        {"mosque", BuildingCapabilityState::Supported, "religious", "ReligiousBuildingGenerator", true, true, "Hypostyle prayer hall with minaret/sahn/fountain; ablution details are simplified.", ""},
        {"synagogue", BuildingCapabilityState::Supported, "religious", "ReligiousBuildingGenerator", true, true, "Prayer hall with bimah/Torah ark/women gallery; style-specific decoration is limited.", ""},
        {"temple", BuildingCapabilityState::Unsupported, "", "", false, false, "No classical temple programme (cella/portico/orders/pediment); Roman-classical/Greek religious styles fall to a generic Romanesque parish profile and are not mapped.", "No standalone building programme for 'temple': No classical temple programme (cella/portico/orders/pediment); Roman-classical/Greek religious styles fall to a generic Romanesque parish profile and are not mapped."},
        {"theatre", BuildingCapabilityState::Unsupported, "", "", false, false, "No procedural theatre/cinema generator; catalog-only typology.", "No standalone building programme for 'theatre': No procedural theatre/cinema generator; catalog-only typology."},
        {"amphitheatre", BuildingCapabilityState::Unsupported, "", "", false, false, "No procedural amphitheatre generator; catalog-only typology.", "No standalone building programme for 'amphitheatre': No procedural amphitheatre generator; catalog-only typology."},
        {"forum", BuildingCapabilityState::Unsupported, "", "", false, false, "No procedural forum/public-square generator; catalog-only typology.", "No standalone building programme for 'forum': No procedural forum/public-square generator; catalog-only typology."},
        {"market", BuildingCapabilityState::Unsupported, "", "", false, false, "No procedural market/market-hall generator; catalog-only typology.", "No standalone building programme for 'market': No procedural market/market-hall generator; catalog-only typology."},
        {"town-hall", BuildingCapabilityState::Unsupported, "", "", false, false, "No procedural town-hall generator; catalog-only typology.", "No standalone building programme for 'town-hall': No procedural town-hall generator; catalog-only typology."},
        {"castle", BuildingCapabilityState::Unsupported, "", "", false, false, "Fixed Lisbon castelo-sao-jorge landmark .vkmodel asset only; no procedural castle generator.", "No standalone building programme for 'castle': Fixed Lisbon castelo-sao-jorge landmark .vkmodel asset only; no procedural castle generator."},
        {"fortification", BuildingCapabilityState::Unsupported, "", "", false, false, "No procedural fortification/town-wall generator; catalog-only typology.", "No standalone building programme for 'fortification': No procedural fortification/town-wall generator; catalog-only typology."},
        {"alcazaba", BuildingCapabilityState::Unsupported, "", "", false, false, "No procedural alcazaba generator; catalog-only typology.", "No standalone building programme for 'alcazaba': No procedural alcazaba generator; catalog-only typology."},
        {"tower", BuildingCapabilityState::Unsupported, "", "", false, false, "No standalone tower generator; church towers exist inside religious plans and fixed landmark assets are not procedural building generators.", "No standalone building programme for 'tower': No standalone tower generator; church towers exist inside religious plans and fixed landmark assets are not procedural building generators."},
        {"bridge", BuildingCapabilityState::Unsupported, "", "", false, false, "Fixed ponte-25-abril landmark .vkmodel asset and linear road painting only; no building generator.", "No standalone building programme for 'bridge': Fixed ponte-25-abril landmark .vkmodel asset and linear road painting only; no building generator."},
        {"aqueduct", BuildingCapabilityState::Unsupported, "", "", false, false, "Fixed aqueduto-aguas-livres landmark .vkmodel asset only; no procedural aqueduct generator.", "No standalone building programme for 'aqueduct': Fixed aqueduto-aguas-livres landmark .vkmodel asset only; no procedural aqueduct generator."},
        {"road", BuildingCapabilityState::Unsupported, "", "", false, false, "Road/path generation belongs to the separate linear-features terrain system, not a building programme.", "No standalone building programme for 'road': Road/path generation belongs to the separate linear-features terrain system, not a building programme."},
        {"bath-house", BuildingCapabilityState::Unsupported, "", "", false, false, "No procedural thermae/bath-house generator; catalog-only typology.", "No standalone building programme for 'bath-house': No procedural thermae/bath-house generator; catalog-only typology."},
        {"hospital", BuildingCapabilityState::Unsupported, "", "", false, false, "No procedural hospital/albergue generator; catalog-only typology.", "No standalone building programme for 'hospital': No procedural hospital/albergue generator; catalog-only typology."},
        {"school", BuildingCapabilityState::Unsupported, "", "", false, false, "No procedural school/university generator; catalog-only typology.", "No standalone building programme for 'school': No procedural school/university generator; catalog-only typology."},
        {"library", BuildingCapabilityState::Unsupported, "", "", false, false, "No procedural library generator; catalog-only typology.", "No standalone building programme for 'library': No procedural library generator; catalog-only typology."},
        {"museum", BuildingCapabilityState::Unsupported, "", "", false, false, "No procedural museum/gallery generator; catalog-only typology.", "No standalone building programme for 'museum': No procedural museum/gallery generator; catalog-only typology."},
        {"parliament", BuildingCapabilityState::Unsupported, "", "", false, false, "No procedural parliament/assembly generator; catalog-only typology.", "No standalone building programme for 'parliament': No procedural parliament/assembly generator; catalog-only typology."},
        {"station", BuildingCapabilityState::Unsupported, "", "", false, false, "No procedural railway station/trainshed generator; catalog-only typology.", "No standalone building programme for 'station': No procedural railway station/trainshed generator; catalog-only typology."},
        {"factory", BuildingCapabilityState::Unsupported, "", "", false, false, "No procedural factory/industrial generator; residential industrial style falls back to a generic house; agriculture Workshop simple hall is not a factory.", "No standalone building programme for 'factory': No procedural factory/industrial generator; residential industrial style falls back to a generic house; agriculture Workshop simple hall is not a factory."},
        {"barn", BuildingCapabilityState::Partial, "agricultural-landscape", "AgricultureGenerator", false, false, "Generated only as a simple farm hall inside a complete agricultural landscape; no standalone barn/hayloft/storage-bay programme.", "No standalone building programme for 'barn': Generated only as a simple farm hall inside a complete agricultural landscape; no standalone barn/hayloft/storage-bay programme."},
        {"stable", BuildingCapabilityState::Partial, "agricultural-landscape", "AgricultureGenerator", false, false, "Open-sided simple farm hall inside agricultural landscapes only; no standalone stalls/manger/hayloft programme.", "No standalone building programme for 'stable': Open-sided simple farm hall inside agricultural landscapes only; no standalone stalls/manger/hayloft programme."},
        {"granary", BuildingCapabilityState::Partial, "agricultural-landscape", "AgricultureGenerator", false, false, "Raised granary component inside agricultural landscapes only; no standalone granary/loading-platform programme.", "No standalone building programme for 'granary': Raised granary component inside agricultural landscapes only; no standalone granary/loading-platform programme."},
        {"espigueiro", BuildingCapabilityState::Partial, "agricultural-landscape", "AgricultureGenerator", false, false, "Dedicated addEspigueiro component inside agricultural landscapes only; no standalone espigueiro programme.", "No standalone building programme for 'espigueiro': Dedicated addEspigueiro component inside agricultural landscapes only; no standalone espigueiro programme."},
        {"pombal", BuildingCapabilityState::Partial, "agricultural-landscape", "AgricultureGenerator", false, false, "Dedicated pombal dovecote tower inside agricultural landscapes only; no standalone pombal programme.", "No standalone building programme for 'pombal': Dedicated pombal dovecote tower inside agricultural landscapes only; no standalone pombal programme."},
        {"dovecote", BuildingCapabilityState::Partial, "agricultural-landscape", "AgricultureGenerator", false, false, "Only a pombal-type tower is emitted inside some agricultural landscapes; no separate generic dovecote geometry or standalone programme.", "No standalone building programme for 'dovecote': Only a pombal-type tower is emitted inside some agricultural landscapes; no separate generic dovecote geometry or standalone programme."},
        {"lagar", BuildingCapabilityState::Partial, "agricultural-landscape", "AgricultureGenerator", false, false, "Simple WineCellar/OlivePress hall with vat or press basin inside agricultural landscapes only; no standalone full lagar programme.", "No standalone building programme for 'lagar': Simple WineCellar/OlivePress hall with vat or press basin inside agricultural landscapes only; no standalone full lagar programme."},
        {"adega", BuildingCapabilityState::Partial, "agricultural-landscape", "AgricultureGenerator", false, false, "Simple WineCellar hall with vat inside agricultural landscapes only; no standalone adega/barrel-store programme.", "No standalone building programme for 'adega': Simple WineCellar hall with vat inside agricultural landscapes only; no standalone adega/barrel-store programme."},
        {"eira", BuildingCapabilityState::Partial, "agricultural-landscape", "AgricultureGenerator", false, false, "Dedicated eira paved threshing-floor component inside agricultural landscapes only; no standalone eira programme.", "No standalone building programme for 'eira': Dedicated eira paved threshing-floor component inside agricultural landscapes only; no standalone eira programme."},
        {"mill", BuildingCapabilityState::Partial, "agricultural-landscape", "AgricultureGenerator", false, false, "Mill/WaterMill/WindMill simple forms inside agricultural landscapes only; no standalone mill/millrace/turbine programme.", "No standalone building programme for 'mill': Mill/WaterMill/WindMill simple forms inside agricultural landscapes only; no standalone mill/millrace/turbine programme."},
        {"garden", BuildingCapabilityState::Unsupported, "", "", false, false, "GardenGenerator is a landscape generator, not a building generator; intentionally not registered as a building programme (use GardenGenerator directly).", "No standalone building programme for 'garden': GardenGenerator is a landscape generator, not a building generator; intentionally not registered as a building programme (use GardenGenerator directly)."},
        {"fountain", BuildingCapabilityState::Unsupported, "", "", false, false, "Fountain basins/wells exist only as components inside Garden/Agriculture landscape designs; no standalone building programme.", "No standalone building programme for 'fountain': Fountain basins/wells exist only as components inside Garden/Agriculture landscape designs; no standalone building programme."},
        {"sanctuary", BuildingCapabilityState::Partial, "religious", "ReligiousBuildingGenerator", true, true, "Mapped to the existing pilgrimage-church core (ambulatory/side chapels/transept); processional stair, terraces, pilgrim hostel and forecourt are not generated.", ""},
        {"loggia", BuildingCapabilityState::Unsupported, "", "", false, false, "GardenGenerator emits loggia structures inside formal garden layouts only; no standalone building programme.", "No standalone building programme for 'loggia': GardenGenerator emits loggia structures inside formal garden layouts only; no standalone building programme."},
        {"warehouse", BuildingCapabilityState::Unsupported, "", "", false, false, "Catalog-only: agriculture Storage/Shed simple farm halls do not implement a warehouse/loading-bay/office programme.", "No standalone building programme for 'warehouse': Catalog-only: agriculture Storage/Shed simple farm halls do not implement a warehouse/loading-bay/office programme."},
        {"bridge-quarter", BuildingCapabilityState::Unsupported, "", "", false, false, "Settlement/urban-quarter scope, not a building; no generator exists.", "No standalone building programme for 'bridge-quarter': Settlement/urban-quarter scope, not a building; no generator exists."},
        {"shop", BuildingCapabilityState::Unsupported, "", "", false, false, "Only a ResidentialOpening ShopFront enum exists; no shop generator/emitter exists.", "No standalone building programme for 'shop': Only a ResidentialOpening ShopFront enum exists; no shop generator/emitter exists."},
        {"triumphal-arch", BuildingCapabilityState::Unsupported, "", "", false, false, "Fixed Padrao dos Descobrimentos landmark asset only; no procedural triumphal-arch generator.", "No standalone building programme for 'triumphal-arch': Fixed Padrao dos Descobrimentos landmark asset only; no procedural triumphal-arch generator."},
        {"pavilion", BuildingCapabilityState::Unsupported, "", "", false, false, "GardenGenerator emits pavilion/gazebo components inside garden designs only; no standalone building programme (not registered as fake standalone support).", "No standalone building programme for 'pavilion': GardenGenerator emits pavilion/gazebo components inside garden designs only; no standalone building programme (not registered as fake standalone support)."},
        {"monument", BuildingCapabilityState::Unsupported, "", "", false, false, "No procedural monument/memorial generator; fixed landmarks are not procedural building generators.", "No standalone building programme for 'monument': No procedural monument/memorial generator; fixed landmarks are not procedural building generators."},
        {"stoa", BuildingCapabilityState::Unsupported, "", "", false, false, "No procedural stoa/colonnade generator; catalog-only typology.", "No standalone building programme for 'stoa': No procedural stoa/colonnade generator; catalog-only typology."},
        {"agora", BuildingCapabilityState::Unsupported, "", "", false, false, "No procedural agora/public-square generator; catalog-only typology.", "No standalone building programme for 'agora': No procedural agora/public-square generator; catalog-only typology."},
    };
    for (const auto& t : kTemplates)
        if (id == t.id) return &t;
    return nullptr;
}

}  // namespace

BuildingTypologyRegistry BuildingTypologyRegistry::fromDatabase(
    const HistoricalDatabase& db) {
    return fromDatabase(db, BuildingProgram::builtinPrograms());
}

BuildingTypologyRegistry BuildingTypologyRegistry::fromDatabase(
    const HistoricalDatabase& db, std::vector<BuildingProgram> programs) {
    BuildingTypologyRegistry registry;
    registry.databaseId_ = db.databaseId;
    registry.programs_.clear();
    for (const auto& program : programs)
        registry.registerProgram(program, false);
    std::sort(registry.programs_.begin(), registry.programs_.end(),
              [](const BuildingProgram& a, const BuildingProgram& b) {
                  return a.id() < b.id();
              });
    registry.capabilities_.clear();
    registry.unclassified_.clear();
    for (const auto& typology : db.typologies) {
        const CapabilityTemplate* t = findTemplate(typology.id);
        BuildingTypologyCapability cap;
        cap.typologyId = typology.id;
        cap.typologyName = typology.name;
        cap.databaseId = db.databaseId;
        cap.category = typology.category;
        cap.compatibleStyleIds = typology.compatibleStyleIds;
        std::set<std::string> regions;
        for (const auto& a : typology.availability)
            if (!a.regionId.empty()) regions.insert(a.regionId);
        cap.availabilityRegionIds.assign(regions.begin(), regions.end());
        if (t) {
            cap.state = t->state;
            cap.programId = t->programId;
            cap.generatorId = t->generatorId;
            cap.dispatchable = t->dispatchable;
            cap.standaloneBuilding = t->standalone;
            if (t->limitation && *t->limitation) cap.limitations.emplace_back(t->limitation);
            cap.diagnostic = t->diagnostic;
        } else {
            cap.state = BuildingCapabilityState::Unsupported;
            cap.dispatchable = false;
            cap.standaloneBuilding = false;
            cap.limitations.push_back(
                "Unclassified database typology '" + typology.id +
                "': no explicit capability record or generator adapter exists.");
            cap.diagnostic =
                "Unsupported typology '" + typology.id +
                "': database typology has no explicit registry classification; "
                "add a capability record and generator adapter before requesting it.";
            registry.unclassified_.push_back(typology.id);
        }
        registry.capabilities_.push_back(std::move(cap));
    }
    std::sort(registry.capabilities_.begin(), registry.capabilities_.end(),
              [](const BuildingTypologyCapability& a,
                 const BuildingTypologyCapability& b) {
                  return a.typologyId < b.typologyId;
              });
    std::sort(registry.unclassified_.begin(), registry.unclassified_.end());
    return registry;
}

bool BuildingTypologyRegistry::registerProgram(const BuildingProgram& program,
                                               bool replaceExisting) {
    if (!program.valid()) return false;
    auto it = std::lower_bound(
        programs_.begin(), programs_.end(), program.id(),
        [](const BuildingProgram& p, const std::string& id) { return p.id() < id; });
    if (it != programs_.end() && it->id() == program.id()) {
        if (!replaceExisting) return false;
        *it = program;
        return true;
    }
    programs_.insert(it, program);
    return true;
}

const BuildingProgram* BuildingTypologyRegistry::findProgram(
    const std::string& programId) const {
    auto it = std::lower_bound(
        programs_.begin(), programs_.end(), programId,
        [](const BuildingProgram& p, const std::string& id) { return p.id() < id; });
    if (it == programs_.end() || it->id() != programId) return nullptr;
    return &*it;
}

const BuildingTypologyCapability* BuildingTypologyRegistry::findTypology(
    const std::string& typologyId) const {
    auto it = std::lower_bound(
        capabilities_.begin(), capabilities_.end(), typologyId,
        [](const BuildingTypologyCapability& c, const std::string& id) {
            return c.typologyId < id;
        });
    if (it == capabilities_.end() || it->typologyId != typologyId) return nullptr;
    return &*it;
}

std::vector<std::string> BuildingTypologyRegistry::unclassifiedTypologyIds() const {
    return unclassified_;
}

bool BuildingTypologyRegistry::validate(const HistoricalDatabase& db,
                                        std::string* error) const {
    std::set<std::string> dbIds;
    for (const auto& t : db.typologies) {
        if (!dbIds.insert(t.id).second) {
            if (error) *error = "duplicate typology id in database: " + t.id;
            return false;
        }
    }
    std::set<std::string> capIds;
    for (const auto& cap : capabilities_) {
        if (!capIds.insert(cap.typologyId).second) {
            if (error) *error = "duplicate capability record: " + cap.typologyId;
            return false;
        }
        if (!dbIds.count(cap.typologyId)) {
            if (error) *error = "capability record not in database: " + cap.typologyId;
            return false;
        }
        if (!cap.valid()) {
            if (error) *error = "invalid capability record: " + cap.typologyId;
            return false;
        }
        if (!cap.programId.empty()) {
            const BuildingProgram* program = findProgram(cap.programId);
            if (!program) {
                if (error) *error = "dangling program reference '" + cap.programId +
                                    "' for typology '" + cap.typologyId + "'";
                return false;
            }
            if (!cap.generatorId.empty() &&
                cap.generatorId != program->generatorId()) {
                if (error) *error = "generator identity mismatch for typology '" +
                                    cap.typologyId + "'";
                return false;
            }
        }
        if (cap.state == BuildingCapabilityState::Unsupported &&
            !cap.programId.empty()) {
            if (error) *error = "unsupported typology references a program: " +
                                cap.typologyId;
            return false;
        }
    }
    if (capIds.size() != dbIds.size()) {
        for (const auto& id : dbIds) {
            if (!capIds.count(id)) {
                if (error) *error = "missing capability record for database typology: " + id;
                return false;
            }
        }
        if (error) *error = "capability record count differs from database typology count";
        return false;
    }
    if (!unclassified_.empty()) {
        if (error) *error = "unclassified database typology: " + unclassified_.front();
        return false;
    }
    return true;
}
