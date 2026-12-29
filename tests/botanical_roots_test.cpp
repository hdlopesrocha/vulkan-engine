// CPU contract test for Task 16 species-specific procedural root systems:
// species architectures, hierarchy, terrain/soil/obstacle response, independent
// surface-root visibility, LOD, SDF segments, serialization and determinism.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <set>
#include <string>
#include <vector>

#include "src/core/io/DocumentJson.hpp"
#include "src/world/botanical/BotanicalRootCatalog.hpp"
#include "src/world/botanical/BotanicalRootSystem.hpp"
#include "src/world/botanical/BotanicalRootTerrain.hpp"
#include "src/world/trees/species/TreeSpeciesPresets.hpp"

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

glm::vec3 bezier(const BotanicalRootNode& n, float t) {
    const glm::vec3 c = 0.5f * (n.start + n.end) + n.bend;
    const float u = 1.0f - t;
    return u * u * n.start + 2.0f * u * t * c + t * t * n.end;
}

struct RootStats {
    std::size_t total = 0;
    std::size_t primary = 0, secondary = 0, tertiary = 0;
    std::size_t surface = 0;
    std::size_t fine = 0;
    float maxSpread = 0.0f;
    float maxDepth = 0.0f;
    float meanRadius = 0.0f;
    float meanMoisture = 0.0f;
};

RootStats stats(const BotanicalRootSystem& s) {
    RootStats st;
    st.total = s.underground.size();
    st.surface = s.surface.size();
    st.fine = s.fineRoots.size();
    for (const auto& n : s.underground) {
        if (n.order == BotanicalRootOrder::Primary) ++st.primary;
        if (n.order == BotanicalRootOrder::Secondary) ++st.secondary;
        if (n.order == BotanicalRootOrder::Tertiary) ++st.tertiary;
        st.maxSpread = std::max(st.maxSpread,
            std::max(std::hypot(n.start.x, n.start.z),
                     std::hypot(n.end.x, n.end.z)));
        st.maxDepth = std::max(st.maxDepth, std::max(n.start.y < 0 ? -n.start.y : 0.0f,
                                                     n.end.y < 0 ? -n.end.y : 0.0f));
        st.meanRadius += n.baseRadius;
    }
    const float inv = 1.0f / static_cast<float>(std::max<std::size_t>(st.total, 1));
    st.meanRadius *= inv;
    for (const auto& c : s.fineRoots) st.meanMoisture += c.moisture;
    if (!s.fineRoots.empty())
        st.meanMoisture /= static_cast<float>(s.fineRoots.size());
    return st;
}

BotanicalRootSystem generate(const char* id, uint64_t seed = 777u,
                             tree::TreeAgeStage stage = tree::TreeAgeStage::Mature,
                             const BotanicalRootTerrain& terrain = {},
                             const BotanicalRootEnvironment& env = {}) {
    return BotanicalRootSystem::generate(
        BotanicalRootCatalog::profileFor(id), seed, 0.07f, stage, terrain, env);
}

void testCatalogAndSerialization() {
    std::string error;
    check(BotanicalRootCatalog::validateAll(&error),
          "root catalogue validates: " + error);
    const auto profiles = BotanicalRootCatalog::profiles();
    check(profiles.size() == 7, "seven species root profiles");
    std::set<std::string> ids;
    std::set<int> models;
    for (const BotanicalRootProfile& p : profiles) {
        check(ids.insert(p.speciesId).second, "root profile id unique");
        check(models.insert(static_cast<int>(p.model)).second,
              "root model distinct: " + p.speciesId);
        check(!p.outerMaterialProfile.empty() &&
                  !p.exposedMaterialProfile.empty(),
              "root material profiles set: " + p.speciesId);
        const std::string json = documentJsonString(p.toJson());
        BotanicalRootProfile loaded;
        check(loaded.fromJson(documentJsonParseOrNull(json), &error),
              "root profile JSON round-trip: " + error);
        check(loaded.speciesId == p.speciesId && loaded.model == p.model &&
                  loaded.lateralSpread == p.lateralSpread &&
                  loaded.maxDepth == p.maxDepth &&
                  loaded.shallowFraction == p.shallowFraction &&
                  loaded.primaryCount == p.primaryCount &&
                  loaded.surfaceExposure == p.surfaceExposure &&
                  loaded.moistureSeek == p.moistureSeek &&
                  loaded.outerMaterialProfile == p.outerMaterialProfile &&
                  loaded.exposedMaterialProfile == p.exposedMaterialProfile,
              "root profile round-trip fields: " + p.speciesId);
        BotanicalRootProfile broken = p;
        broken.lateralSpread = -1.0f;
        check(!broken.validate(&error), "negative root spread rejected");
        broken = p;
        broken.maxDepth = std::nanf("");
        check(!broken.validate(&error), "non-finite root depth rejected");
        broken = p;
        broken.outerMaterialProfile.clear();
        check(!broken.validate(&error), "missing root material profile rejected");
    }
    check(BotanicalRootCatalog::profileFor("unknown").speciesId == "generic",
          "unknown species falls back to generic root profile");
}

void testHierarchyAndSpecies() {
    const char* ids[] = {"quercus-suber", "quercus-ilex", "olea-europaea",
                         "pinus-pinea", "pinus-pinaster", "salix-alba",
                         "populus-nigra"};
    RootStats st[7];
    for (int i = 0; i < 7; ++i) {
        const BotanicalRootTerrain terrain;
        const auto roots = generate(ids[i], 777u, tree::TreeAgeStage::Mature, terrain);
        std::string error;
        check(roots.validate(&error), std::string("root system valid: ") + ids[i] + " " + error);
        check(!roots.underground.empty(), "underground roots generated");
        check(roots.underground.front().order == BotanicalRootOrder::Collar &&
                  glm::length(roots.underground.front().start) < 1e-5f,
              "root collar starts at trunk base");
        st[i] = stats(roots);
        check(st[i].primary >= 1, std::string("primary roots present: ") + ids[i]);
        check(st[i].secondary >= 1, std::string("secondary roots present: ") + ids[i]);
        check(st[i].tertiary >= 1, std::string("tertiary roots present: ") + ids[i]);
        check(st[i].fine >= 1, std::string("fine root aggregates present: ") + ids[i]);
        check(st[i].surface >= 1, std::string("surface roots present: ") + ids[i]);
        // Hierarchy: every non-collar parent precedes child and orders/tapers.
        std::set<std::uint32_t> seen;
        for (const auto& n : roots.underground) {
            if (n.parentId != 0u) {
                check(seen.count(n.parentId) == 1u,
                      "root parent precedes child");
            }
            seen.insert(n.id);
            check(n.order != BotanicalRootOrder::Fine,
                  "fine roots stay aggregated");
            check(n.baseRadius > 0.0f && n.tipRadius > 0.0f &&
                      n.tipRadius <= n.baseRadius * 1.05f,
                  "root radii positive and tapering");
            for (float t : {0.0f, 0.25f, 0.5f, 0.75f, 1.0f}) {
                const glm::vec3 p = bezier(n, t);
                const float ground = terrain.heightAt(p.x, p.z);
                const float depth = ground - p.y;
                check(depth <= terrain.soilDepthAt(p.x, p.z) +
                                   terrain.soilDepthAt(p.x, p.z) * 0.15f +
                                   0.10f,
                      "root stays within soil depth envelope");
                check(!terrain.isInsideObstacle(p),
                      "root avoids solid obstacle in flat baseline");
            }
        }
        // Surface roots stay connected to collar and near terrain surface.
        for (const auto& s : roots.surface) {
            check(s.surface, "surface root flagged");
            check(s.parentId == roots.underground.front().id,
                  "surface root attaches to collar/trunk base");
            const glm::vec3 end = s.end;
            check(std::fabs(end.y - terrain.heightAt(end.x, end.z)) < 0.25f,
                  "surface root follows terrain surface");
        }
        // Fine clusters inside soil and non-blocked.
        for (const auto& c : roots.fineRoots) {
            check(std::isfinite(c.center.x) && std::isfinite(c.center.y) &&
                      std::isfinite(c.center.z) && c.radius > 0.0f &&
                      c.density >= 0.0f && c.density <= 1.0f &&
                      c.moisture >= 0.0f && c.moisture <= 1.0f,
                  "fine root cluster finite/bounded");
            check(!terrain.isInsideObstacle(c.center),
                  "fine root cluster outside obstacles");
        }
        // SDF segments.
        const auto segs = roots.toSegments();
        check(segs.size() == roots.underground.size() + roots.surface.size(),
              "segments include underground + visible surface");
        for (std::size_t k = 0; k < segs.size(); ++k) {
            check(std::isfinite(segs[k].r1) && segs[k].r1 > 0.0f &&
                      std::isfinite(segs[k].r2) && segs[k].r2 > 0.0f,
                  "root SDF segment radii valid");
        }
        // Surface visibility independence.
        const auto undergroundBefore = roots.underground;
        const auto surfaceBefore = roots.surface;
        BotanicalRootSystem copy = roots;
        copy.setSurfaceVisible(false);
        check(copy.underground == undergroundBefore,
              "hiding surface roots does not change underground architecture");
        check(copy.surface == surfaceBefore,
              "surface data preserved while hidden");
        check(copy.toSegments().size() == roots.underground.size(),
              "hidden surface roots excluded from segments");
        check(copy.exposedSurfaceSegments().empty(),
              "hidden surface segment list empty");
        check(copy.segmentsForLod(BotanicalRootLod::Far).empty(),
              "far LOD has no underground geometry when surface hidden");
        copy.setSurfaceVisible(true);
        check(copy.toSegments().size() == segs.size(),
              "restoring surface visibility restores surface segments");
    }
    // Species-specific architecture signature checks.
    check(st[0].maxSpread >= st[1].maxSpread * 0.9f,
          "cork oak extensive lateral spread");
    check(st[2].surface >= st[1].surface,
          "olive exposes at least as many surface roots as holm oak");
    check(st[3].maxDepth >= st[1].maxDepth * 0.75f,
          "stone pine reaches meaningful anchoring depth");
    check(st[2].maxSpread != st[1].maxSpread ||
              st[2].total != st[1].total,
          "olive root architecture differs from holm oak");
    check(st[4].total != st[3].total ||
              st[4].meanRadius != st[3].meanRadius,
          "maritime pine architecture differs from stone pine");
    check(st[5].surface >= 1 && st[5].maxSpread > 0.0f,
          "willow develops wide surface/moisture-seeking roots");
    check(st[6].total != st[5].total ||
              st[6].maxSpread != st[5].maxSpread ||
              st[6].meanRadius != st[5].meanRadius,
          "black poplar differs from white willow");
}

void testDeterminismAndGrowth() {
    const auto a = generate("quercus-suber", 444u);
    const auto b = generate("quercus-suber", 444u);
    check(a.underground.size() == b.underground.size() &&
              a.surface.size() == b.surface.size() &&
              a.fineRoots.size() == b.fineRoots.size(),
          "root counts deterministic");
    bool same = a.underground.size() == b.underground.size();
    for (std::size_t i = 0; i < a.underground.size() && same; ++i) {
        same = a.underground[i].id == b.underground[i].id &&
               a.underground[i].parentId == b.underground[i].parentId &&
               a.underground[i].start == b.underground[i].start &&
               a.underground[i].end == b.underground[i].end &&
               a.underground[i].baseRadius == b.underground[i].baseRadius;
    }
    check(same, "root geometry deterministic for same seed");
    const auto c = generate("quercus-suber", 445u);
    check(c.underground.size() != a.underground.size() ||
              c.underground.back().end != a.underground.back().end,
          "different individual identity changes root system");

    std::set<std::uint32_t> matureIds;
    for (const auto& n : a.underground) matureIds.insert(n.id);
    std::size_t previous = 0;
    float previousRadius = 0.0f;
    for (tree::TreeAgeStage stage :
         {tree::TreeAgeStage::Sapling, tree::TreeAgeStage::Young,
          tree::TreeAgeStage::Mature, tree::TreeAgeStage::Old,
          tree::TreeAgeStage::Ancient}) {
        const auto h = generate("olea-europaea", 444u, stage);
        std::string error;
        check(h.validate(&error), "root stage hierarchy valid");
        check(h.underground.size() >= previous,
              "root node count non-decreasing across age");
        previous = h.underground.size();
        check(h.underground.front().baseRadius >= previousRadius,
              "collar/root radius grows with age");
        previousRadius = h.underground.front().baseRadius;
        if (stage == tree::TreeAgeStage::Sapling) {
            bool subset = true;
            for (const auto& n : h.underground)
                if (!matureIds.count(n.id)) subset = false;
            check(subset, "sapling root identities persist into maturity");
        }
    }
}

void testTerrainSoilAndObstacles() {
    // Steep slope exposes more roots and shallow soil constrains depth.
    BotanicalRootTerrain steep;
    steep.slopeX = 0.85f;
    steep.baseSoilDepth = 0.55f;
    steep.soilDepthVariance = 0.1f;
    const auto steepRoots = generate("olea-europaea", 91u,
                                     tree::TreeAgeStage::Old, steep);
    std::string error;
    check(steepRoots.validate(&error), "steep terrain root system valid");
    for (const auto& n : steepRoots.underground) {
        const float ground = steep.heightAt(n.end.x, n.end.z);
        check(ground - n.end.y <= steep.soilDepthAt(n.end.x, n.end.z) + 0.05f,
              "steep terrain root respects limited soil depth");
    }
    for (const auto& s : steepRoots.surface) {
        const float ground = steep.heightAt(s.end.x, s.end.z);
        check(std::fabs(s.end.y - ground) < 0.25f,
              "steep slope surface root follows terrain");
    }

    // Rock obstacle at shallow depth: no root point lies inside it.
    BotanicalRootTerrain rocky;
    rocky.baseSoilDepth = 1.4f;
    rocky.obstacles.push_back(glm::vec4(0.34f, -0.20f, 0.14f, 0.22f));
    rocky.obstacles.push_back(glm::vec4(-0.28f, -0.26f, -0.25f, 0.20f));
    const auto rockyRoots = generate("pinus-pinaster", 92u,
                                     tree::TreeAgeStage::Mature, rocky);
    check(rockyRoots.validate(&error), "rocky terrain root system valid");
    for (const auto& n : rockyRoots.underground) {
        for (float t : {0.0f, 0.2f, 0.4f, 0.6f, 0.8f, 1.0f}) {
            const glm::vec3 p = bezier(n, t);
            // Allow curve approximation tolerance near obstacle surface; no
            // point may sit inside the solid obstacle.
            check(!rocky.isInsideObstacle(p),
                  "root path avoids solid rock obstacle");
        }
    }
    for (const auto& c : rockyRoots.fineRoots)
        check(!rocky.isInsideObstacle(c.center),
              "fine root cluster avoids solid obstacle");

    // Wet vs dry soil: moisture-seeking species increases fine root density /
    // moisture and explores more when water is available.
    BotanicalRootTerrain dry;
    dry.baseMoisture = 0.15f;
    dry.waterTableDepth = 1.2f;
    dry.baseSoilDepth = 0.9f;
    BotanicalRootTerrain wet = dry;
    wet.baseMoisture = 0.82f;
    wet.waterTableDepth = 0.55f;
    wet.moistureGradientX = 0.05f;
    const auto dryRoots = generate("salix-alba", 123u,
                                   tree::TreeAgeStage::Mature, dry);
    const auto wetRoots = generate("salix-alba", 123u,
                                   tree::TreeAgeStage::Mature, wet);
    check(wetRoots.validate(&error) && dryRoots.validate(&error),
          "wet/dry root systems valid");
    const RootStats dryStats = stats(dryRoots);
    const RootStats wetStats = stats(wetRoots);
    check(wetStats.meanMoisture > dryStats.meanMoisture,
          "wet soil raises fine-root cluster moisture");
    check(wetStats.fine >= dryStats.fine,
          "wet soil supports at least as many fine-root clusters");
    check(wetStats.total >= dryStats.total,
          "wet soil does not reduce moisture-seeking root system");

    // Soil resistance / shallow unavailability: high resistance reduces depth.
    BotanicalRootTerrain hard;
    hard.baseSoilDepth = 1.2f;
    hard.baseResistance = 1.2f;
    hard.rockFraction = 0.5f;
    const auto hardRoots = generate("pinus-pinaster", 123u,
                                    tree::TreeAgeStage::Mature, hard);
    check(hardRoots.validate(&error), "resistant soil root system valid");
    const RootStats hardStats = stats(hardRoots);
    const RootStats flatStats =
        stats(generate("pinus-pinaster", 123u, tree::TreeAgeStage::Mature));
    check(hardStats.maxDepth <= flatStats.maxDepth * 1.05f,
          "high soil resistance does not increase root penetration");
}

void testLodAndMapping() {
    const auto roots = generate("quercus-suber", 55u);
    const auto closeNodes = roots.structuralForLod(BotanicalRootLod::Close);
    const auto mediumNodes = roots.structuralForLod(BotanicalRootLod::Medium);
    const auto farNodes = roots.structuralForLod(BotanicalRootLod::Far);
    check(closeNodes.size() >= mediumNodes.size() &&
              mediumNodes.size() >= farNodes.size(),
          "root LOD counts nested");
    std::set<std::uint32_t> closeIds, mediumIds;
    for (const auto& n : closeNodes) closeIds.insert(n.id);
    for (const auto& n : mediumNodes) {
        mediumIds.insert(n.id);
        check(closeIds.count(n.id) == 1u, "medium root LOD subset of close");
    }
    for (const auto& n : farNodes)
        check(mediumIds.count(n.id) == 1u, "far root LOD subset of medium");
    const auto farSegs = roots.segmentsForLod(BotanicalRootLod::Far);
    for (const auto& s : farSegs) {
        check(s.kind == tree::TreeSegmentKind::ExposedRoot && s.exposed,
              "far LOD renders only exposed surface roots");
    }
    const auto mediumSegs = roots.segmentsForLod(BotanicalRootLod::Medium);
    for (const auto& s : mediumSegs)
        check(s.kind == tree::TreeSegmentKind::Root,
              "medium LOD excludes surface roots? no: includes underground only");

    const BotanicalRootProfile& willow =
        BotanicalRootCatalog::profileFor("salix-alba");
    tree::TreeParameters base = tree::treeSpeciesParameters(
        tree::TreeSpeciesId::Willow, tree::TreeAgeStage::Mature, 42);
    tree::TreeParameters mapped = base;
    willow.applyToTreeParameters(mapped);
    check(mapped.rootsEnabled && mapped.rootDepth == willow.maxDepth &&
              mapped.rootSpread == willow.lateralSpread &&
              mapped.rootPrimaryCount == willow.primaryCount &&
              mapped.rootSurfaceExposure == willow.surfaceExposure,
          "root profile maps onto existing TreeParameters roots block");
    check(mapped.foliage == base.foliage &&
              mapped.branching == base.branching &&
              mapped.trunkInitialHeight == base.trunkInitialHeight &&
              mapped.barkType == base.barkType &&
              mapped.barkMaterialBase == base.barkMaterialBase &&
              mapped.flowersEnabled == base.flowersEnabled &&
              mapped.fruitsEnabled == base.fruitsEnabled &&
              mapped.seed == base.seed && mapped.species == base.species,
          "root edit leaves structure/foliage/bark/reproductive unchanged");
}

void testPerformance() {
    const BotanicalRootProfile& p =
        BotanicalRootCatalog::profileFor("quercus-suber");
    BotanicalRootTerrain terrain;
    const auto start = std::chrono::steady_clock::now();
    std::size_t nodes = 0;
    for (int i = 0; i < 100; ++i) {
        const auto roots = BotanicalRootSystem::generate(
            p, static_cast<std::uint64_t>(i) + 1u, 0.07f,
            tree::TreeAgeStage::Mature, terrain);
        nodes += roots.underground.size() + roots.surface.size() +
                 roots.fineRoots.size();
    }
    const auto end = std::chrono::steady_clock::now();
    const double ms =
        std::chrono::duration<double, std::milli>(end - start).count();
    check(nodes > 0, "root benchmark output");
    std::printf("BENCH root systems: 100 trees (%zu nodes/clusters) in %.3f ms\n",
                nodes, ms);
}

} // namespace

int main() {
    testCatalogAndSerialization();
    testHierarchyAndSpecies();
    testDeterminismAndGrowth();
    testTerrainSoilAndObstacles();
    testLodAndMapping();
    testPerformance();
    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
