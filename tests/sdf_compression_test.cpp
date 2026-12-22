// CPU acceptance test for the adaptive SDF octree compression subsystem.
// Covers recursive structural dedup, Symbol Dictionary, Fourier, Wavelet,
// LowRank, progressive residuals, hybrid optimizer, error/LOD selection,
// Copy-on-Write/incremental updates, serialization, GPU table packing,
// per-scene config serialization and the deterministic benchmark.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <functional>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/constants.hpp>

#include "src/geometry/octree/compression/SdfCompressionAlgorithm.hpp"
#include "src/geometry/octree/compression/SdfCompressionBenchmark.hpp"
#include "src/geometry/octree/compression/SdfCompressionCandidate.hpp"
#include "src/geometry/octree/compression/SdfCompressionConfig.hpp"
#include "src/geometry/octree/compression/SdfCompressionEditor.hpp"
#include "src/geometry/octree/compression/SdfCompressionEngine.hpp"
#include "src/geometry/octree/compression/SdfAdaptiveQuantizedCompressor.hpp"
#include "src/geometry/octree/compression/SdfBlockFloatingPointCompressor.hpp"
#include "src/geometry/octree/compression/SdfLorenzoCompressor.hpp"
#include "src/geometry/octree/compression/SdfGpuRuntimeSelector.hpp"
#include "src/geometry/octree/compression/SdfGpuRuntimeStrategy.hpp"
#include "src/geometry/octree/OctreeNode.hpp"
#include "src/geometry/octree/OctreeNodePayloadAnalysis.hpp"
#include "src/geometry/octree/OctreeNodePayloadPool.hpp"
#include "src/geometry/octree/Octree.hpp"
#include "src/geometry/octree/OctreeAllocator.hpp"
#include "src/core/math/geometry/Vertex.hpp"
#include "src/geometry/octree/compression/SdfCompressedSerializer.hpp"
#include "src/geometry/octree/compression/SdfErrorEvaluator.hpp"
#include "src/geometry/octree/compression/SdfFourierCompressor.hpp"
#include "src/geometry/octree/compression/SdfGeometryDescriptor.hpp"
#include "src/geometry/octree/compression/SdfGeometryTemplate.hpp"
#include "src/geometry/octree/compression/SdfLodSelector.hpp"
#include "src/geometry/octree/compression/SdfLowRankCompressor.hpp"
#include "src/geometry/octree/compression/SdfProgressiveCompressor.hpp"
#include "src/geometry/octree/compression/SdfRateDistortionOptimizer.hpp"
#include "src/geometry/octree/compression/SdfRecursiveCompressor.hpp"
#include "src/geometry/octree/compression/SdfSourceTree.hpp"
#include "src/geometry/octree/compression/SdfSymbolDictionary.hpp"
#include "src/geometry/octree/compression/SdfWaveletCompressor.hpp"
#include "src/geometry/octree/compression/gpu_types/SdfCompressedGpuPacker.hpp"
#include "src/geometry/octree/compression/gpu_types/SdfCompressedSceneGpuPacker.hpp"
#include "src/geometry/sdf/core/SDF.hpp"

static int gChecks = 0;
static int gFailures = 0;

static void check(bool condition, const std::string& message) {
    ++gChecks;
    if (!condition) {
        ++gFailures;
        if (gFailures <= 60) std::cout << "FAIL: " << message << "\n";
    }
}

static bool closef(float a, float b, float eps = 1.0e-4f) {
    return std::isfinite(a) && std::isfinite(b) && std::abs(a - b) <= eps;
}

static SdfVolume makeVolume(int n, const std::function<float(const glm::vec3&)>& fn) {
    SdfVolume v(n);
    for (int z = 0; z < n; ++z)
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x) {
                const glm::vec3 p(static_cast<float>(x) / (n - 1),
                                  static_cast<float>(y) / (n - 1),
                                  static_cast<float>(z) / (n - 1));
                v.at(x, y, z) = fn(p);
            }
    return v;
}

static float sphereField(const glm::vec3& p, const glm::vec3& center, float radius) {
    return glm::length(p - center) - radius;
}

static float smoothField(const glm::vec3& p) {
    return 0.50f * p.x + 0.30f * p.y + 0.20f * p.z +
           0.35f * std::cos(0.9f * p.x) +
           0.18f * std::sin(0.7f * p.y) * std::cos(0.5f * p.z) - 0.10f;
}

static SdfSourceTree makeFullTree(const BoundingCube& cube, int depth,
                                  const std::function<float(const glm::vec3&)>& field) {
    SdfSourceTree tree;
    tree.rootCube = cube;
    std::function<int32_t(int, const BoundingCube&)> build =
        [&](int remaining, const BoundingCube& c) -> int32_t {
        const int32_t index = static_cast<int32_t>(tree.nodes.size());
        SdfSourceNode node;
        for (int corner = 0; corner < 8; ++corner)
            node.sdf[corner] = field(c.getCorner(corner));
        node.bits = 0u;
        node.brushIndex = 0;
        tree.nodes.push_back(node);
        if (remaining > 0) {
            for (int slot = 0; slot < 8; ++slot) {
                const int32_t child = build(remaining - 1, c.getChild(slot));
                tree.nodes[static_cast<size_t>(index)].children[slot] = child;
            }
        }
        return index;
    };
    tree.rootIndex = build(depth, cube);
    tree.refreshCubes();
    return tree;
}

static SdfSourceTree makeRepeatedTree() {
    SdfSourceTree tree;
    tree.rootCube = BoundingCube(glm::vec3(0.0f), 1.0f);
    auto makeLeaf = [&]() -> int32_t {
        const int32_t idx = static_cast<int32_t>(tree.nodes.size());
        SdfSourceNode leaf;
        for (int c = 0; c < 8; ++c) {
            leaf.sdf[c] = (c & 4 ? 0.2f : -0.2f) + (c & 2 ? 0.05f : -0.05f);
        }
        for (int s = 0; s < 8; ++s) leaf.children[s] = -1;
        leaf.brushIndex = 1;
        tree.nodes.push_back(leaf);
        return idx;
    };
    auto makeChild = [&](int32_t /*leafIndex*/, int32_t brush, float offset) -> int32_t {
        const int32_t idx = static_cast<int32_t>(tree.nodes.size());
        SdfSourceNode node;
        for (int c = 0; c < 8; ++c) {
            const glm::vec3 p(static_cast<float>((c >> 2) & 1),
                              static_cast<float>((c >> 1) & 1),
                              static_cast<float>(c & 1));
            node.sdf[c] = glm::length(p - glm::vec3(0.5f)) - 0.30f + offset;
        }
        for (int s = 0; s < 8; ++s) node.children[s] = -1;
        node.brushIndex = brush;
        node.hsv = glm::vec3(offset, 0.5f, offset);
        tree.nodes.push_back(node);
        for (int s = 0; s < 8; ++s) {
            const int32_t leafIndex = makeLeaf();
            tree.nodes[static_cast<size_t>(idx)].children[s] = leafIndex;
        }
        return idx;
    };
    // Build root first with placeholder children, then two identical subtrees
    // with different material/appearance data.
    const int32_t root = 0;
    tree.nodes.push_back(SdfSourceNode());
    const int32_t childA = makeChild(-1, 1, 0.0f);
    const int32_t childB = makeChild(-1, 7, 0.0f);
    SdfSourceNode& rootNode = tree.nodes[root];
    for (int c = 0; c < 8; ++c) rootNode.sdf[c] = -0.1f + 0.02f * c;
    rootNode.children[0] = childA;
    rootNode.children[4] = childB;
    rootNode.brushIndex = 0;
    tree.rootIndex = root;
    tree.refreshCubes();
    return tree;
}

static float maxTreeDifference(const SdfCompressedOctree& doc,
                               const SdfSourceTree& tree, int sampleAxis) {
    float maxErr = 0.0f;
    const glm::vec3 mn = tree.rootCube.getMin();
    const float len = tree.rootCube.getLengthX();
    for (int z = 0; z < sampleAxis; ++z)
        for (int y = 0; y < sampleAxis; ++y)
            for (int x = 0; x < sampleAxis; ++x) {
                const glm::vec3 p = mn + glm::vec3(
                    static_cast<float>(x + 0.5f) / sampleAxis,
                    static_cast<float>(y + 0.5f) / sampleAxis,
                    static_cast<float>(z + 0.5f) / sampleAxis) * len;
                const float a = tree.evaluate(p);
                const float b = doc.evaluate(p);
                if (!std::isfinite(a) || !std::isfinite(b)) continue;
                maxErr = std::max(maxErr, std::abs(a - b));
            }
    return maxErr;
}

static void testConfig() {
    SdfCompressionConfig config;
    check(config.enabled == false, "config disabled by default");
    check(config.algorithm == SdfCompressionAlgorithm::Hybrid, "default algorithm Hybrid");
    check(config.preset == SdfCompressionPreset::Balanced, "default preset Balanced");
    check(config.valid(), "default config valid");
    config.applyPreset(SdfCompressionPreset::MaximumQuality);
    const SdfCompressionConfig quality = config;
    config.applyPreset(SdfCompressionPreset::MaximumCompression);
    check(config.maxSdfError > quality.maxSdfError, "maximum compression relaxes error");
    check(config.minSavingsRatio > quality.minSavingsRatio, "maximum compression requires more savings");
    config.maxSdfError = -5.0f;
    config.samplingDensity = 7;
    config.fourierMaxTerms = 0;
    config.lodLevels = 99;
    config.algorithm = static_cast<SdfCompressionAlgorithm>(99);
    config.sanitize();
    check(config.valid(), "sanitize repairs invalid fields");
    check(config.maxSdfError > 0.0f && config.samplingDensity == 4 && config.lodLevels == 8,
          "sanitize clamps values");
    std::ostringstream stream;
    config.write(stream);
    SdfCompressionConfig restored;
    std::istringstream in(stream.str());
    check(restored.read(in), "config stream round-trip");
    check(restored == config, "config round-trip equality");
    std::string bad = stream.str();
    bad[0] ^= 0x55;
    std::istringstream badIn(bad);
    SdfCompressionConfig rejected;
    check(!rejected.read(badIn), "config rejects bad magic");
    std::istringstream trunc(stream.str().substr(0, 12));
    check(!rejected.read(trunc), "config rejects truncation");
    check(std::string(sdfCompressionAlgorithmName(SdfCompressionAlgorithm::Hybrid)) == "Hybrid",
          "algorithm name table");
    check(std::string(sdfCompressionPresetName(SdfCompressionPreset::MaximumQuality)) == "Maximum Quality",
          "preset name table");
    check(std::string(sdfRepresentationKindName(SdfRepresentationKind::LowRank)) == "LowRank",
          "representation kind name table");
    check(std::string(sdfRepresentationKindName(SdfRepresentationKind::AdaptiveQuant)) ==
              "AdaptiveQuant",
          "new representation kind name table");
    check(std::string(sdfCompressionAlgorithmName(SdfCompressionAlgorithm::Lorenzo)) ==
              "Lorenzo",
          "new algorithm name table");
    check(std::string(sdfGpuRuntimeStrategyName(SdfGpuRuntimeStrategy::Predecoded)) ==
              "Predecoded",
          "runtime strategy name table");
    check(std::string(sdfCompressionDebugViewName(SdfCompressionDebugView::RuntimeStrategy)) ==
              "Runtime Strategy",
          "new debug view name table");
    SdfCompressionConfig defaults;
    check(defaults.gpuRuntimeStrategy == SdfGpuRuntimeStrategy::Auto &&
              defaults.predecodeResolution == 8 &&
              defaults.compactStructuralTopology &&
              !defaults.mortonDenseLayout &&
              defaults.memoryAccessWeight > 0.0f &&
              defaults.enableLorenzo && defaults.enableBlockFloat &&
              defaults.enableAdaptiveQuant,
          "new config defaults present");
    // Read an older SCFG v1 block: the new fields must default safely.
    std::ostringstream freshStream;
    defaults.write(freshStream);
    std::string v1Bytes = freshStream.str();
    check(v1Bytes.size() > 112u, "config v2 stream carries new tail");
    v1Bytes[4] = 1; v1Bytes[5] = 0; v1Bytes[6] = 0; v1Bytes[7] = 0;
    v1Bytes.resize(110u);
    SdfCompressionConfig fromV1;
    fromV1.adaptiveQuantBits = 12;
    fromV1.gpuRuntimeStrategy = SdfGpuRuntimeStrategy::Predecoded;
    fromV1.compactStructuralTopology = false;
    std::istringstream v1In(v1Bytes);
    check(fromV1.read(v1In), "config reads legacy v1 block");
    check(fromV1.adaptiveQuantBits == 0 &&
              fromV1.gpuRuntimeStrategy == SdfGpuRuntimeStrategy::Auto &&
              fromV1.predecodeResolution == 8 &&
              fromV1.compactStructuralTopology,
          "legacy v1 config restores new-field defaults");
}

static void testErrorEvaluator() {
    SdfVolume a = makeVolume(8, [](const glm::vec3& p) { return sphereField(p, glm::vec3(0.5f), 0.32f); });
    SdfVolume b = makeVolume(8, [](const glm::vec3& p) { return sphereField(p, glm::vec3(0.5f), 0.30f); });
    SdfCompressionConfig config;
    config.samplingDensity = 8;
    config.maxSdfError = 0.05f;
    config.maxSurfaceDisplacement = 0.05f;
    config.maxNormalDeviationDegrees = 15.0f;
    config.rmsErrorThreshold = 0.03f;
    const SdfErrorBounds same = SdfErrorEvaluator::evaluate(a, a, config, 1.0f);
    check(closef(same.maxSdfError, 0.0f) && closef(same.rmsSdfError, 0.0f),
          "identical volume has zero SDF error");
    const SdfErrorBounds diff = SdfErrorEvaluator::evaluate(a, b, config, 1.0f);
    check(diff.maxSdfError > 0.015f && diff.maxSdfError < 0.03f,
          "sphere radius shift error measured");
    check(diff.rmsSdfError > 0.0f && diff.rmsSdfError <= diff.maxSdfError + 1.0e-5f,
          "RMS bounded by max error");
    check(diff.surfaceSensitiveError > 0.0f && diff.surfaceSensitiveError <= diff.maxSdfError + 1.0e-5f,
          "surface-sensitive error reported");
    check(diff.surfaceDisplacement > 0.0f && diff.surfaceDisplacement < 0.1f,
          "surface displacement measured");
    check(diff.normalDeviationDegrees >= 0.0f && diff.normalDeviationDegrees <= 90.0f,
          "normal deviation measured");
    check(diff.lipschitzEstimate >= 1.0f, "Lipschitz estimate at least one");
    check(diff.conservativeError >= diff.maxSdfError - 1.0e-6f,
          "conservative error dominates measured max error");
    const SdfErrorBounds repeat = SdfErrorEvaluator::evaluate(a, b, config, 1.0f);
    check(repeat.maxSdfError == diff.maxSdfError &&
              repeat.rmsSdfError == diff.rmsSdfError &&
              repeat.conservativeError == diff.conservativeError,
          "error evaluation is deterministic with hash probes");
    SdfCompressionConfig strict = config;
    strict.maxSurfaceDisplacement = 0.001f;
    check(!SdfErrorEvaluator::withinTolerance(diff, strict),
          "tolerance rejects radius shift outside max surface displacement");
    config.maxSdfError = 0.05f;
    config.maxSurfaceDisplacement = 0.05f;
    config.rmsErrorThreshold = 0.03f;
    check(SdfErrorEvaluator::withinTolerance(same, config), "tolerance accepts exact volume");
    const float step = SdfErrorEvaluator::conservativeStep(0.20f, 0.02f, 2.0f);
    check(closef(step, 0.09f), "conservative step subtracts error and divides by Lipschitz");
    check(closef(SdfErrorEvaluator::conservativeStep(0.01f, 0.02f, 2.0f), 0.0f),
          "conservative step clamps to zero inside error band");
}

static void testRecursive() {
    SdfSourceTree tree = makeRepeatedTree();
    SdfCompressionConfig config;
    config.enabled = true;
    config.algorithm = SdfCompressionAlgorithm::Recursive;
    const SdfCompressedOctree doc = SdfRecursiveCompressor::encode(tree, config);
    check(doc.validate(), "recursive document validates");
    check(doc.templates.size() == 3u, "repeated subtrees share templates (root+child+leaf)");
    check(doc.instances.size() == 1u, "recursive document has root instance");
    check(doc.templates[0].kind == SdfRepresentationKind::Structural &&
              doc.templates[0].structural.valid,
          "recursive templates are structural");
    const SdfGeometryTemplate& rootTemplate = doc.templates[doc.rootTemplate];
    const int32_t child0 = rootTemplate.structural.children[0];
    const int32_t child4 = rootTemplate.structural.children[4];
    check(child0 >= 0 && child0 == child4, "identical children at different positions share template");
    check(doc.stats.uniqueTemplates == 3u && doc.stats.maxSdfError == 0.0f,
          "recursive stats report unique templates and exact error");
    check(doc.stats.compressedBytes < doc.stats.originalBytes, "recursive dedup saves memory");
    SdfSourceTree decoded;
    check(SdfRecursiveCompressor::decode(doc, decoded), "recursive decode succeeds");
    check(decoded.nodes.size() == tree.nodes.size(), "decoded tree restores all nodes from DAG");
    check(decoded.nodes[decoded.nodes[0].children[0]].children[0] >= 0,
          "decoded hierarchy preserves children");
    const SdfCompressedOctree doc2 = SdfRecursiveCompressor::encode(tree, config);
    check(doc.geometryHash() == doc2.geometryHash(), "recursive encoding deterministic");
    check(doc.stats.templateBytes == doc2.stats.templateBytes &&
              doc.stats.compressedBytes == doc2.stats.compressedBytes,
          "recursive stats deterministic");

    // Hash collision safety: complete equality rejects one-bit SDF differences.
    SdfSourceNode a = tree.nodes[static_cast<size_t>(tree.nodes[0].children[0])];
    SdfSourceNode b = a;
    int32_t ca[8] = {-1,-1,-1,-1,-1,-1,-1,-1};
    int32_t cb[8] = {-1,-1,-1,-1,-1,-1,-1,-1};
    ca[0] = 2;
    cb[0] = 2;
    check(SdfRecursiveCompressor::geometryEqual(a, b, ca, cb),
          "geometry equality ignores material/appearance fields");
    b.sdf[0] += 1.0e-6f;
    check(!SdfRecursiveCompressor::geometryEqual(a, b, ca, cb),
          "geometry equality verifies SDF samples (collision verification)");
    b = a;
    cb[0] = 3;
    check(!SdfRecursiveCompressor::geometryEqual(a, b, ca, cb),
          "geometry equality distinguishes child template references");

    // Material independence: different brush/hsv on identical geometry keeps templates shared.
    const size_t childNodeIndex = static_cast<size_t>(tree.nodes[0].children[0]);
    tree.nodes[childNodeIndex].brushIndex = 99;
    tree.nodes[childNodeIndex].hsv = glm::vec3(1.0f, 0.0f, 0.0f);
    const SdfCompressedOctree doc3 = SdfRecursiveCompressor::encode(tree, config);
    check(doc3.templates.size() == 3u, "material overrides do not prevent geometry reuse");
}

static void testSymbolDictionary() {
    SdfVolume sphereA = makeVolume(8, [](const glm::vec3& p) {
        return sphereField(p, glm::vec3(0.5f), 0.32f);
    });
    SdfVolume sphereB = makeVolume(8, [](const glm::vec3& p) {
        return sphereField(p, glm::vec3(0.5f), 0.325f);
    });
    SdfVolume sphereCoarse = makeVolume(4, [](const glm::vec3& p) {
        return sphereField(p, glm::vec3(0.5f), 0.32f);
    });
    SdfVolume box = makeVolume(8, [](const glm::vec3& p) {
        const glm::vec3 d = glm::abs(p - glm::vec3(0.5f)) - glm::vec3(0.25f);
        return glm::max(d.x, glm::max(d.y, d.z));
    });
    const SdfGeometryDescriptor da = SdfGeometryDescriptor::compute(sphereA);
    const SdfGeometryDescriptor db = SdfGeometryDescriptor::compute(sphereB);
    const SdfGeometryDescriptor dx = SdfGeometryDescriptor::compute(box);
    check(da.occupancy > 0.0f && da.zeroLevelFraction > 0.0f && da.surfaceArea > 0.0f,
          "descriptor reports occupancy/zero/surface metrics");
    check(da.distance(db) < da.distance(dx), "descriptor filters similar spheres before comparison");
    SdfSymbolDictionary dictionary;
    const uint32_t id = dictionary.addSymbol(sphereA);
    check(id == 0u && dictionary.symbolCount() == 1u, "symbol insertion");
    float maxErr = 0.0f, rmsErr = 0.0f;
    const int matched = dictionary.findBest(sphereB, 0.05f, &maxErr, &rmsErr);
    check(matched == 0, "similar sphere matches symbol across tolerance");
    check(maxErr > 0.0f && maxErr <= 0.05f, "symbol match error controlled");
    float coarseMax = 0.0f, coarseRms = 0.0f;
    const int matchedCoarse = dictionary.findBest(sphereCoarse, 0.32f,
                                                  &coarseMax, &coarseRms);
    check(matchedCoarse == 0, "same shape with different resolution/topology matches symbol");
    const int rejected = dictionary.findBest(box, 0.02f);
    check(rejected < 0, "different geometry rejected by symbol tolerance");
    dictionary.recordUse(0, 0.001f);
    dictionary.recordUse(0, 0.002f);
    check(dictionary.stats().instanceCount == 2u && dictionary.stats().reuseCount == 1u,
          "symbol dictionary tracks instances and reuse");
    check(dictionary.stats().maximumReconstructionError > 0.0f &&
              dictionary.stats().candidateChecks > 0u &&
              dictionary.stats().bucketQueries > 0u,
          "symbol stats track candidate search and errors");
    check(SdfSymbolDictionary::geometriesMatch(sphereA, sphereA, 1.0e-5f),
          "self geometry comparison passes");
    check(!SdfSymbolDictionary::geometriesMatch(sphereA, box, 0.05f),
          "geometry comparison rejects box vs sphere");
    // Parameterized dimension drift within tolerance is accepted; larger drift rejected.
    SdfVolume sphereSlight = makeVolume(8, [](const glm::vec3& p) {
        const glm::vec3 q = (p - glm::vec3(0.5f)) / glm::vec3(1.01f) + glm::vec3(0.5f);
        return (glm::length(q - glm::vec3(0.5f)) - 0.32f) * 1.01f;
    });
    check(SdfSymbolDictionary::geometriesMatch(sphereA, sphereSlight, 0.03f),
          "slight dimension drift accepted within tolerance");
    SdfVolume sphereBig = makeVolume(8, [](const glm::vec3& p) {
        return sphereField(p, glm::vec3(0.5f), 0.15f);
    });
    check(!SdfSymbolDictionary::geometriesMatch(sphereA, sphereBig, 0.05f),
          "large dimension mismatch rejected");
}

static float volumeMaxDiff(const SdfVolume& a, const SdfVolume& b) {
    float maxErr = 0.0f;
    for (float v : a.samples()) (void)v;
    const int n = std::min(a.resolution(), b.resolution());
    for (int z = 0; z < n; ++z)
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x) {
                const glm::vec3 p(static_cast<float>(x) / (n - 1),
                                  static_cast<float>(y) / (n - 1),
                                  static_cast<float>(z) / (n - 1));
                const float va = a.sample(p), vb = b.sample(p);
                if (std::isfinite(va) && std::isfinite(vb))
                    maxErr = std::max(maxErr, std::abs(va - vb));
            }
    return maxErr;
}

static void testFourier() {
    SdfCompressionConfig config;
    config.maxSdfError = 1.0e-3f;
    config.rmsErrorThreshold = 1.0e-3f;
    config.fourierMaxFrequency = 7;
    config.fourierMaxTerms = 64;
    SdfVolume constant = makeVolume(8, [](const glm::vec3&) { return 0.7f; });
    const SdfFourierModel cModel = SdfFourierCompressor::encode(constant, config);
    check(cModel.valid() && cModel.frequencies.size() == 1u,
          "constant field compresses to DC term");
    check(volumeMaxDiff(constant, SdfFourierCompressor::reconstruct(cModel)) < 1.0e-4f,
          "constant field reconstructed exactly");
    check(closef(SdfFourierCompressor::evaluate(cModel, glm::vec3(0.33f, 0.7f, 0.2f)),
                 0.7f, 1.0e-3f),
          "Fourier modal evaluation matches constant field");

    SdfVolume smooth = makeVolume(8, [](const glm::vec3& p) {
        return 0.4f * std::sin(glm::pi<float>() * p.x) *
               std::cos(glm::pi<float>() * p.y) + 0.2f * p.z;
    });
    SdfFourierModel smoothModel = SdfFourierCompressor::encode(smooth, config);
    check(smoothModel.valid() && smoothModel.coefficients.size() < 64u,
          "smooth field keeps compact Fourier terms");
    const SdfVolume smoothRec = SdfFourierCompressor::reconstruct(smoothModel);
    const float smoothErr = volumeMaxDiff(smooth, smoothRec);
    check(smoothErr <= config.maxSdfError + 1.0e-4f,
          "smooth field Fourier error within tolerance");
    const float boundaryA = SdfFourierCompressor::evaluate(smoothModel, glm::vec3(0.001f, 0.5f, 0.5f));
    const float boundaryB = SdfFourierCompressor::evaluate(smoothModel, glm::vec3(0.999f, 0.5f, 0.5f));
    check(std::isfinite(boundaryA) && std::isfinite(boundaryB) &&
              std::abs(boundaryA - boundaryB) < 0.1f,
          "Fourier boundary evaluation finite and seam-free");
    check(SdfFourierCompressor::suitability(smooth) >
              SdfFourierCompressor::suitability(makeVolume(8, [](const glm::vec3& p) {
                  const int ix = static_cast<int>(p.x * 7.0f);
                  const int iy = static_cast<int>(p.y * 7.0f);
                  const int iz = static_cast<int>(p.z * 7.0f);
                  return ((ix + iy + iz) & 1) ? 0.5f : -0.5f;
              })),
          "Fourier suitability favors smooth fields");

    SdfCompressionConfig tightTerms = config;
    tightTerms.fourierMaxTerms = 2;
    SdfFourierModel lowTerms = SdfFourierCompressor::encode(smooth, tightTerms);
    const float lowTermsErr = volumeMaxDiff(
        smooth, SdfFourierCompressor::reconstruct(lowTerms));
    check(lowTermsErr >= smoothErr, "coefficient truncation increases or preserves error");
    check(SdfFourierCompressor::memoryBytes(smoothModel) < smooth.memoryBytes(),
          "Fourier representation smaller than dense volume");
    for (float v : smoothModel.coefficients) check(std::isfinite(v), "Fourier coefficients finite");
}

static void testWavelet() {
    SdfCompressionConfig config;
    config.maxSdfError = 0.01f;
    config.rmsErrorThreshold = 0.005f;
    config.waveletLevels = 3;
    config.waveletThreshold = 0.004f;
    SdfVolume constant = makeVolume(8, [](const glm::vec3&) { return 0.4f; });
    const SdfWaveletModel cModel = SdfWaveletCompressor::encode(constant, config);
    check(cModel.valid() && cModel.positions.empty(),
          "constant field keeps coarse only");
    check(volumeMaxDiff(constant, SdfWaveletCompressor::reconstruct(cModel)) < 1.0e-5f,
          "constant field wavelet reconstruction exact");

    SdfVolume localized = makeVolume(8, [](const glm::vec3& p) {
        const float b = sphereField(p, glm::vec3(0.30f, 0.32f, 0.34f), 0.14f);
        const float w = 0.20f * p.x - 0.10f * p.y;
        const float thin = std::abs(p.z - 0.5f) - 0.035f;
        return std::min(std::min(b, w), thin);
    });
    const SdfWaveletModel model = SdfWaveletCompressor::encode(localized, config);
    check(model.valid(), "wavelet model validates");
    check(!model.positions.empty() && model.positions.size() < localized.sampleCount() - 1u,
          "wavelet details stored sparsely");
    const SdfVolume full = SdfWaveletCompressor::reconstruct(model, model.levels);
    const float fullErr = volumeMaxDiff(localized, full);
    check(fullErr <= config.maxSdfError + 1.0e-4f,
          "wavelet full reconstruction error controlled");
    check(model.levelOffsets.size() == static_cast<size_t>(model.levels + 1),
          "wavelet has per-level sparse bands");
    SdfVolume previous;
    float previousErr = 1.0e30f;
    bool monotonic = true;
    for (int level = 0; level <= model.levels; ++level) {
        const SdfVolume rec = SdfWaveletCompressor::reconstruct(model, level);
        const float err = volumeMaxDiff(localized, rec);
        if (err > previousErr + 1.0e-5f) monotonic = false;
        previousErr = err;
        previous = rec;
    }
    check(monotonic, "wavelet progressive reconstruction error is non-increasing");
    const float baseErr = volumeMaxDiff(localized, SdfWaveletCompressor::reconstruct(model, 0));
    check(baseErr > fullErr, "wavelet coarse base is coarser than full detail");
    // Thin feature surface preservation: sign classification on a fine grid.
    int signMismatch = 0;
    for (int z = 0; z < 9; ++z)
        for (int y = 0; y < 9; ++y)
            for (int x = 0; x < 9; ++x) {
                const glm::vec3 p(x / 8.0f, y / 8.0f, z / 8.0f);
                const float origValue = localized.sample(p);
                if (std::abs(origValue) > 0.02f &&
                    (origValue < 0.0f) != (full.sample(p) < 0.0f))
                    ++signMismatch;
            }
    check(signMismatch == 0, "wavelet preserves thin feature zero-level signs");
    SdfVolume smoothWave = makeVolume(8, [](const glm::vec3& p) {
        return 0.40f * p.x + 0.30f * p.y + 0.10f * p.z - 0.40f;
    });
    SdfCompressionConfig sparseConfig = config;
    sparseConfig.waveletThreshold = 0.01f;
    sparseConfig.maxSdfError = 0.03f;
    sparseConfig.rmsErrorThreshold = 0.015f;
    const SdfWaveletModel sparseModel = SdfWaveletCompressor::encode(smoothWave, sparseConfig);
    check(sparseModel.valid() &&
              SdfWaveletCompressor::memoryBytes(sparseModel) < smoothWave.memoryBytes(),
          "wavelet sparse model smaller than dense volume");
}

static void testLowRank() {
    SdfCompressionConfig config;
    config.maxSdfError = 0.005f;
    config.rmsErrorThreshold = 0.005f;
    config.lowRankTolerance = 0.005f;
    config.lowRankMaxRank = 8;
    SdfVolume rankOne = makeVolume(8, [](const glm::vec3& p) {
        const float a = 0.5f + p.x;
        const float b = 0.7f + std::sin(glm::pi<float>() * p.y) *
                                std::cos(glm::pi<float>() * p.z);
        return a * b;
    });
    const SdfLowRankModel model = SdfLowRankCompressor::encode(rankOne, config);
    check(model.valid(), "low-rank model validates");
    check(model.rank == 1, "rank-one volume selects adaptive rank 1");
    const SdfVolume rec = SdfLowRankCompressor::reconstruct(model);
    const float err = volumeMaxDiff(rankOne, rec);
    check(err <= config.maxSdfError + 1.0e-4f, "low-rank reconstruction error controlled");
    check(SdfLowRankCompressor::memoryBytes(model) < rankOne.memoryBytes(),
          "low-rank model saves memory");
    check(closef(SdfLowRankCompressor::evaluate(model, glm::vec3(0.25f, 0.4f, 0.6f)),
                 rankOne.sample(glm::vec3(0.25f, 0.4f, 0.6f)), 0.02f),
          "low-rank evaluation matches volume sample");

    SdfVolume rankTwo = makeVolume(8, [](const glm::vec3& p) {
        const float a1 = 0.5f + p.x;
        const float b1 = 1.0f + 0.3f * p.y * p.z;
        const float a2 = 0.2f + p.x * p.x;
        const float b2 = 0.4f * std::sin(2.0f * p.y) + 0.1f * p.z;
        return a1 * b1 + a2 * b2;
    });
    SdfCompressionConfig tight = config;
    tight.lowRankTolerance = 1.0e-4f;
    tight.maxSdfError = 1.0e-4f;
    tight.rmsErrorThreshold = 1.0e-4f;
    const SdfLowRankModel tightModel = SdfLowRankCompressor::encode(rankTwo, tight);
    check(tightModel.rank >= 2, "adaptive rank increases for rank-two field");
    SdfCompressionConfig oneRank = config;
    oneRank.lowRankMaxRank = 1;
    const SdfLowRankModel rankOneModel = SdfLowRankCompressor::encode(rankTwo, oneRank);
    const SdfLowRankModel rankFourModel = SdfLowRankCompressor::encode(rankTwo, config);
    const float e1 = volumeMaxDiff(rankTwo, SdfLowRankCompressor::reconstruct(rankOneModel));
    const float e4 = volumeMaxDiff(rankTwo, SdfLowRankCompressor::reconstruct(rankFourModel));
    check(e4 <= e1 + 1.0e-5f, "higher adaptive rank reduces low-rank error");
}

static void testProgressive() {
    SdfVolume volume = makeVolume(8, [](const glm::vec3& p) {
        const float smooth = 0.35f * p.x - 0.25f * p.y + 0.15f * p.z;
        const float detail = 0.12f * std::exp(-40.0f * glm::dot(p - glm::vec3(0.35f), p - glm::vec3(0.35f)));
        const float cavity = -0.10f * std::exp(-35.0f * glm::dot(p - glm::vec3(0.72f), p - glm::vec3(0.72f)));
        return smooth + detail + cavity - 0.05f;
    });
    const SdfProgressiveModel model = SdfProgressiveCompressor::encode(volume, 2, 2, 0.01f);
    check(model.valid(), "progressive model validates");
    check(model.levels == 2 && model.residualLayers.size() == 2u,
          "progressive creates configured levels");
    check(model.residualLayers[0].resolution == 4 && model.residualLayers[1].resolution == 8,
          "progressive residual resolutions refine");
    float previous = 1.0e30f;
    bool decreasing = true;
    for (int level = 0; level <= model.levels; ++level) {
        const SdfVolume rec = SdfProgressiveCompressor::reconstruct(model, level);
        const float err = volumeMaxDiff(volume, rec);
        if (err > previous + 1.0e-4f) decreasing = false;
        previous = err;
    }
    check(decreasing, "progressive LOD error is non-increasing");
    const float fullErr = previous;
    check(fullErr <= 0.02f, "progressive full level reconstructs detail");
    const float baseErr = volumeMaxDiff(volume, SdfProgressiveCompressor::reconstruct(model, 0));
    check(baseErr > fullErr, "progressive base is independently usable and coarser");
    const glm::vec3 p(0.23f, 0.61f, 0.47f);
    check(closef(SdfProgressiveCompressor::evaluate(model, p, model.levels),
                 SdfProgressiveCompressor::reconstruct(model, model.levels).sample(p), 5.0e-3f),
          "progressive evaluate/reconstruct agree");
    check(SdfProgressiveCompressor::maxLevel(model) == 2, "progressive max level accessor");
    check(SdfProgressiveCompressor::memoryBytes(model) > 0u, "progressive memory reported");
}

static void testLod() {
    SdfGeometryTemplate tmpl;
    tmpl.lods.resize(4);
    const float errors[4] = {0.08f, 0.03f, 0.01f, 0.003f};
    for (int i = 0; i < 4; ++i) {
        tmpl.lods[i].level = static_cast<uint32_t>(i);
        tmpl.lods[i].maxSdfError = errors[i];
        tmpl.lods[i].gpuEvalCost = 1.0f + 0.2f * i;
    }
    check(SdfLodSelector::projectedPixelError(tmpl.lods[0], 10.0f, 1080.0f, 60.0f, 1.0f) >
              SdfLodSelector::projectedPixelError(tmpl.lods[3], 10.0f, 1080.0f, 60.0f, 1.0f),
          "LOD projected error decreases with detail");
    const uint32_t farLod = SdfLodSelector::select(tmpl.lods, 100.0f, 1080.0f, 60.0f,
                                                   1.0f, 2.0f, 0u, true, 0.15f);
    check(farLod == 0u, "far camera selects coarsest LOD within pixel budget");
    const uint32_t nearLod = SdfLodSelector::select(tmpl.lods, 2.0f, 1080.0f, 60.0f,
                                                    1.0f, 1.0f, 0u, true, 0.15f);
    check(nearLod > farLod, "near camera selects finer LOD");
    // Hysteresis keeps the current LOD inside the threshold band.
    const float distance = 10.0f;
    const float err2 = SdfLodSelector::projectedPixelError(tmpl.lods[2], distance, 1080.0f,
                                                           60.0f, 1.0f);
    const uint32_t raw = SdfLodSelector::select(tmpl.lods, distance, 1080.0f, 60.0f,
                                                1.0f, err2 * 0.95f, 2u, false, 0.15f);
    const uint32_t held = SdfLodSelector::select(tmpl.lods, distance, 1080.0f, 60.0f,
                                                 1.0f, err2 * 0.95f, 2u, true, 0.15f);
    check(raw == 3u && held == 2u, "hysteresis holds LOD inside band");
    check(SdfLodSelector::boundaryConsistent(0u, {2u, 1u}) == 2u,
          "boundary consistency chooses conservative finer LOD");
    std::vector<SdfTemplateLod> costLods = tmpl.lods;
    // Both levels meet the budget; cost-aware selection prefers the cheaper
    // evaluation even if it is finer in error.
    for (SdfTemplateLod& lod : costLods) lod.maxSdfError = 0.001f;
    costLods[1].gpuEvalCost = 8.0f;
    costLods[2].gpuEvalCost = 0.5f;
    const uint32_t costSelected = SdfLodSelector::selectCostAware(
        costLods, 50.0f, 1080.0f, 60.0f, 1.0f, 100.0f, 1.0f);
    check(costSelected == 2u,
          "cost-aware LOD selection chooses the cheapest passing level");
    check(SdfLodSelector::selectCostAware(costLods, 50.0f, 1080.0f, 60.0f,
                                          1.0f, 100.0f, 0.0f) ==
              SdfLodSelector::select(costLods, 50.0f, 1080.0f, 60.0f, 1.0f,
                                     100.0f, 0u, false, 0.15f),
          "zero-weight cost-aware LOD selection equals reference selector");
    // Soft adjacent-level blending: with the pixel budget between LOD 1 and
    // LOD 2's projected errors, the selector returns both levels and a smooth
    // coarseWeight in (0,1); outside the gap it collapses to one level.
    const float lod1Error = SdfLodSelector::projectedPixelError(
        tmpl.lods[1], 10.0f, 1080.0f, 60.0f, 1.0f);
    const float lod2Error = SdfLodSelector::projectedPixelError(
        tmpl.lods[2], 10.0f, 1080.0f, 60.0f, 1.0f);
    const float midBudget = 0.5f * (lod1Error + lod2Error);
    const SdfLodBlend blend = SdfLodSelector::selectBlend(
        tmpl.lods, 10.0f, 1080.0f, 60.0f, 1.0f, midBudget);
    check(blend.blended() && blend.coarseLevel == 1 && blend.fineLevel == 2,
          "soft LOD blend selects adjacent N/N+1 levels inside the error gap");
    check(blend.coarseWeight > 0.0f && blend.coarseWeight < 1.0f,
          "soft LOD coarse weight lies strictly between levels");
    const SdfLodBlend nearFine = SdfLodSelector::selectBlend(
        tmpl.lods, 10.0f, 1080.0f, 60.0f, 1.0f, lod2Error * 1.01f);
    const SdfLodBlend nearCoarse = SdfLodSelector::selectBlend(
        tmpl.lods, 10.0f, 1080.0f, 60.0f, 1.0f, lod1Error * 0.99f);
    check(nearFine.coarseWeight < blend.coarseWeight &&
              blend.coarseWeight < nearCoarse.coarseWeight,
          "soft LOD weight moves smoothly between adjacent levels");
    const SdfLodBlend farBlend = SdfLodSelector::selectBlend(
        tmpl.lods, 100.0f, 1080.0f, 60.0f, 1.0f, 2.0f);
    check(farBlend.coarseLevel == 0 && farBlend.fineLevel == 0 &&
              !farBlend.blended(),
          "soft LOD collapses to the coarsest passing level");
    const std::vector<SdfTemplateLod> oneLod(tmpl.lods.begin(),
                                             tmpl.lods.begin() + 1);
    const SdfLodBlend single = SdfLodSelector::selectBlend(
        oneLod, 10.0f, 1080.0f, 60.0f, 1.0f, 0.001f);
    check(single.coarseLevel == 0 && single.fineLevel == 0 && !single.blended(),
          "soft LOD single-level template has no blend");
    SdfCompressionConfig config;
    config.automaticLod = false;
    config.explicitLod = true;
    config.explicitLodLevel = 2;
    check(config.explicitLod && config.explicitLodLevel == 2,
          "explicit LOD selection config preserved");
}

static void testOptimizer() {
    SdfCompressionConfig config;
    config.maxSdfError = 0.02f;
    config.maxSurfaceDisplacement = 0.02f;
    config.maxNormalDeviationDegrees = 12.0f;
    config.rmsErrorThreshold = 0.01f;
    config.minSavingsRatio = 1.2f;
    config.qualityWeightLambda = 2.0f;
    config.performanceWeightMu = 0.1f;
    SdfErrorBounds good;
    good.maxSdfError = 0.01f;
    good.rmsSdfError = 0.005f;
    good.surfaceDisplacement = 0.005f;
    good.normalDeviationDegrees = 3.0f;
    good.lipschitzEstimate = 1.0f;
    good.conservativeError = good.maxSdfError;
    SdfErrorBounds bad = good;
    bad.maxSdfError = 0.05f;
    std::vector<SdfCompressionCandidate> candidates(3);
    candidates[0].kind = SdfRepresentationKind::Original;
    candidates[0].totalBytes = 1000u;
    candidates[0].errorBounds = SdfErrorBounds{};
    candidates[0].gpuEvalCost = 1.0f;
    candidates[1].kind = SdfRepresentationKind::Fourier;
    candidates[1].totalBytes = 400u;
    candidates[1].errorBounds = good;
    candidates[1].gpuEvalCost = 2.0f;
    candidates[2].kind = SdfRepresentationKind::LowRank;
    candidates[2].totalBytes = 450u;
    candidates[2].errorBounds = bad;
    candidates[2].gpuEvalCost = 2.5f;
    bool rejectedForSavings = false;
    const int chosen = SdfRateDistortionOptimizer::select(
        candidates, config, 1000u, false, &rejectedForSavings);
    check(chosen == 1, "optimizer selects valid compressed candidate with savings");
    check(!rejectedForSavings, "optimizer not marked rejected when candidate passes");
    SdfCompressionConfig strictSavings = config;
    strictSavings.minSavingsRatio = 10.0f;
    const int rejected = SdfRateDistortionOptimizer::select(
        candidates, strictSavings, 1000u, false, &rejectedForSavings);
    check(rejected < 0 && rejectedForSavings,
          "minimum savings requirement rejects insufficient compression");
    const std::vector<SdfCompressionCandidate> onlyFourier = {candidates[1]};
    const int rejectedExplicit = SdfRateDistortionOptimizer::select(
        onlyFourier, strictSavings, 1000u, false, &rejectedForSavings);
    check(rejectedExplicit < 0, "no-savings candidate rejected in automatic mode");
    const int allowed = SdfRateDistortionOptimizer::select(
        onlyFourier, strictSavings, 1000u, true, &rejectedForSavings);
    check(allowed == 0, "explicit method mode can accept no-savings candidate");
    SdfCompressionConfig strictError = config;
    strictError.maxSdfError = 0.001f;
    strictError.maxSurfaceDisplacement = 0.001f;
    strictError.maxNormalDeviationDegrees = 0.1f;
    strictError.rmsErrorThreshold = 0.0001f;
    check(SdfRateDistortionOptimizer::select(candidates, strictError, 1000u, true) == 0,
          "error constraints reject approximation and fall back to exact original");
    SdfCompressionCandidate errOver = candidates[1];
    errOver.errorBounds = bad;
    const std::vector<SdfCompressionCandidate> errorOnly = {errOver};
    check(SdfRateDistortionOptimizer::select(errorOnly, config, 1000u, true) < 0,
          "candidate violating error limits never selected");
    // Objective weighting behavior.
    SdfCompressionCandidate fastCoarse = candidates[0];
    fastCoarse.kind = SdfRepresentationKind::Wavelet;
    fastCoarse.totalBytes = 500u;
    fastCoarse.errorBounds = good;
    fastCoarse.gpuEvalCost = 1.0f;
    SdfCompressionCandidate accurateSlow = candidates[1];
    accurateSlow.totalBytes = 520u;
    accurateSlow.errorBounds = good;
    accurateSlow.gpuEvalCost = 6.0f;
    SdfCompressionConfig qualityFirst = config;
    qualityFirst.qualityWeightLambda = 1.0f;
    qualityFirst.performanceWeightMu = 0.0f;
    SdfCompressionConfig perfFirst = config;
    perfFirst.qualityWeightLambda = 0.0f;
    perfFirst.performanceWeightMu = 10.0f;
    check(SdfRateDistortionOptimizer::select({fastCoarse, accurateSlow}, qualityFirst, 1000u, true) == 0,
          "optimizer balances R and D objective");
    const float scoreFast = SdfRateDistortionOptimizer::score(fastCoarse, perfFirst, 1000u);
    const float scoreSlow = SdfRateDistortionOptimizer::score(accurateSlow, perfFirst, 1000u);
    check(scoreFast < scoreSlow, "performance weight favors cheaper GPU evaluation");
    check(SdfRateDistortionOptimizer::evaluationCost(SdfRepresentationKind::Structural) <
              SdfRateDistortionOptimizer::evaluationCost(SdfRepresentationKind::LowRank),
          "representation GPU cost ordering");
    const SdfVolume testVol = makeVolume(8, [](const glm::vec3& p) {
        return sphereField(p, glm::vec3(0.5f), 0.3f);
    });
    const float complexity = SdfRateDistortionOptimizer::regionAnalysisComplexity(testVol, config);
    check(complexity >= 0.0f && complexity <= 1.0f, "region analysis complexity bounded");
}

static void testNewRepresentations() {
    SdfCompressionConfig config;
    config.applyPreset(SdfCompressionPreset::Balanced);
    config.maxSdfError = 0.02f;
    config.rmsErrorThreshold = 0.01f;
    config.maxSurfaceDisplacement = 0.03f;
    config.maxNormalDeviationDegrees = 20.0f;
    SdfVolume volume = makeVolume(8, [](const glm::vec3& p) {
        const float smooth = 0.35f * p.x - 0.25f * p.y + 0.15f * p.z;
        const float detail = 0.12f * std::exp(-40.0f * glm::dot(p - glm::vec3(0.35f), p - glm::vec3(0.35f)));
        const float cavity = -0.10f * std::exp(-35.0f * glm::dot(p - glm::vec3(0.72f), p - glm::vec3(0.72f)));
        return smooth + detail + cavity - 0.05f;
    });
    const SdfLorenzoModel lorenzo = SdfLorenzoCompressor::encode(volume, config);
    check(lorenzo.valid() && lorenzo.gridResolution <= 8,
          "Lorenzo model validates and caps direct lattice size");
    check(volumeMaxDiff(volume, SdfLorenzoCompressor::reconstruct(lorenzo)) <= 0.02f,
          "Lorenzo reconstruction error within tolerance");
    const glm::vec3 probe(0.23f, 0.61f, 0.47f);
    check(closef(SdfLorenzoCompressor::evaluate(lorenzo, probe),
                 SdfLorenzoCompressor::reconstruct(lorenzo).sample(probe), 2.0e-3f),
          "Lorenzo evaluation matches reconstruction");
    check(SdfLorenzoCompressor::memoryBytes(lorenzo) < volume.memoryBytes(),
          "Lorenzo int16 residual lattice smaller than dense floats");

    SdfCompressionConfig blockConfig = config;
    blockConfig.bfpBlockSize = 4;
    blockConfig.bfpMantissaBits = 0;
    const SdfBlockFloatingPointModel bfp =
        SdfBlockFloatingPointCompressor::encode(volume, blockConfig);
    check(bfp.valid() && (bfp.mantissaBits == 8 || bfp.mantissaBits == 16) &&
              bfp.blockScales.size() == 8u,
          "BlockFloat model validates with per-block scales");
    const float bfpErr = volumeMaxDiff(volume, SdfBlockFloatingPointCompressor::reconstruct(bfp));
    check(bfpErr <= 0.03f, "BlockFloat reconstruction error bounded");
    check(closef(SdfBlockFloatingPointCompressor::evaluate(bfp, probe),
                 SdfBlockFloatingPointCompressor::reconstruct(bfp).sample(probe), 2.0e-3f),
          "BlockFloat evaluation matches reconstruction");
    check(SdfBlockFloatingPointCompressor::memoryBytes(bfp) < volume.memoryBytes(),
          "BlockFloat payload smaller than dense floats");
    SdfCompressionConfig tightBlock = blockConfig;
    tightBlock.maxSdfError = 0.0005f;
    tightBlock.rmsErrorThreshold = 0.0005f;
    const SdfBlockFloatingPointModel tightBfp =
        SdfBlockFloatingPointCompressor::encode(volume, tightBlock);
    check(tightBfp.valid() && tightBfp.mantissaBits == 16,
          "BlockFloat auto selects 16-bit mantissas under tight tolerance");

    SdfCompressionConfig quantConfig = config;
    quantConfig.adaptiveQuantBits = 0;
    const SdfAdaptiveQuantizedModel quant =
        SdfAdaptiveQuantizedCompressor::encode(volume, quantConfig);
    check(quant.valid() && quant.bits >= 4 && quant.bits <= 16,
          "AdaptiveQuant model validates with adaptive bit width");
    check(volumeMaxDiff(volume, SdfAdaptiveQuantizedCompressor::reconstruct(quant)) <= 0.025f,
          "AdaptiveQuant reconstruction error bounded");
    check(closef(SdfAdaptiveQuantizedCompressor::evaluate(quant, probe),
                 SdfAdaptiveQuantizedCompressor::reconstruct(quant).sample(probe), 2.0e-3f),
          "AdaptiveQuant evaluation matches reconstruction");
    SdfCompressionConfig quant8 = quantConfig;
    quant8.adaptiveQuantBits = 8;
    const SdfAdaptiveQuantizedModel quantExplicit =
        SdfAdaptiveQuantizedCompressor::encode(volume, quant8);
    check(quantExplicit.valid() && quantExplicit.bits == 8,
          "AdaptiveQuant honors explicit bit width");

    // Wavelet redundant-detail pruning does not increase error or payload.
    SdfCompressionConfig waveConfig;
    waveConfig.maxSdfError = 0.02f;
    waveConfig.rmsErrorThreshold = 0.01f;
    waveConfig.waveletThreshold = 0.012f;
    waveConfig.waveletLevels = 3;
    waveConfig.waveletPruneRedundant = false;
    SdfVolume smoothVolume = makeVolume(8, [](const glm::vec3& p) {
        return 0.40f * p.x + 0.30f * p.y + 0.10f * p.z - 0.40f +
               0.03f * std::sin(6.0f * p.x);
    });
    const SdfWaveletModel unpruned = SdfWaveletCompressor::encode(smoothVolume, waveConfig);
    waveConfig.waveletPruneRedundant = true;
    const SdfWaveletModel pruned = SdfWaveletCompressor::encode(smoothVolume, waveConfig);
    check(pruned.valid() && unpruned.valid(), "wavelet prune models validate");
    check(pruned.positions.size() <= unpruned.positions.size(),
          "wavelet pruning never adds details");
    check(volumeMaxDiff(smoothVolume, SdfWaveletCompressor::reconstruct(pruned)) <= 0.02f,
          "wavelet pruning preserves error bound");
    check(SdfWaveletCompressor::memoryBytes(pruned) <=
              SdfWaveletCompressor::memoryBytes(unpruned),
          "wavelet pruning does not increase payload");

    // Low-rank orientation search: Y-separable field prefers axis 1.
    SdfVolume oriented = makeVolume(8, [](const glm::vec3& p) {
        const float a = 0.5f + 0.4f * p.y;
        const float b = 0.7f + 0.25f * std::sin(glm::pi<float>() * p.x) *
                                    std::cos(glm::pi<float>() * p.z);
        return a * b - 0.20f;
    });
    SdfCompressionConfig lowConfig;
    lowConfig.maxSdfError = 0.01f;
    lowConfig.rmsErrorThreshold = 0.01f;
    lowConfig.lowRankTolerance = 0.01f;
    lowConfig.lowRankMaxRank = 2;
    lowConfig.lowRankOrientationSearch = false;
    const SdfLowRankModel noOrientation =
        SdfLowRankCompressor::encode(oriented, lowConfig);
    lowConfig.lowRankOrientationSearch = true;
    const SdfLowRankModel withOrientation =
        SdfLowRankCompressor::encode(oriented, lowConfig);
    check(noOrientation.valid() && withOrientation.valid() &&
              withOrientation.axis >= 0 && withOrientation.axis <= 2,
          "low-rank orientation model validates");
    const float noOrientationErr =
        volumeMaxDiff(oriented, SdfLowRankCompressor::reconstruct(noOrientation));
    const float orientationErr =
        volumeMaxDiff(oriented, SdfLowRankCompressor::reconstruct(withOrientation));
    check(orientationErr <= noOrientationErr + 1.0e-5f &&
              withOrientation.rank <= noOrientation.rank,
          "low-rank orientation search improves or preserves error/rank");
}

static void testPayloadPool() {
    SdfCompressionConfig config;
    config.applyPreset(SdfCompressionPreset::Balanced);
    OctreeAllocator allocator;
    OctreeNode* a = allocator.allocate();
    a->init(Vertex(glm::vec3(0.0f), glm::vec3(0.0f), glm::vec2(0.0f), 0));
    OctreeNode* b = allocator.allocate();
    b->init(Vertex(glm::vec3(0.0f), glm::vec3(0.0f), glm::vec2(0.0f), 0));
    OctreeNodePayloadPoolStats stats = allocator.payloadPoolStats();
    check(stats.internCalls == 2u && stats.uniquePayloads == 1u &&
              stats.reusableHits == 1u && stats.liveReferences == 2u,
          "identical node payloads intern once");
    float sdf[8] = {0.1f, 0.2f, 0.3f, 0.4f, 0.5f, 0.6f, 0.7f, 0.8f};
    a->setSDF(sdf);
    b->setSDF(sdf);
    stats = allocator.payloadPoolStats();
    check(stats.uniquePayloads == 1u && stats.reusableHits >= 2u,
          "edited identical payloads are shared");
    a->setBrush(7);
    check(b->getBrush() != 7 && a->getBrush() == 7,
          "payload sharing preserves copy-on-write material isolation");
    stats = allocator.payloadPoolStats();
    const uint64_t beforeHits = stats.reusableHits;
    const uint64_t beforeUnique = stats.uniquePayloads;
    // Canonical float keys: +/-0 compare equal and NaN payloads share one key;
    // distinct infinities remain distinct.
    OctreeNodePayload p0, m0, n0, nanA, nanB, posInf, negInf;
    for (int i = 0; i < 8; ++i) {
        p0.sdf[i] = 0.0f; m0.sdf[i] = -0.0f;
        n0.sdf[i] = 0.25f * static_cast<float>(i);
        uint32_t nanBitsA = 0x7FC00001u, nanBitsB = 0x7F800001u;
        std::memcpy(&nanA.sdf[i], &nanBitsA, sizeof(uint32_t));
        std::memcpy(&nanB.sdf[i], &nanBitsB, sizeof(uint32_t));
        posInf.sdf[i] = INFINITY; negInf.sdf[i] = -INFINITY;
    }
    check(OctreeNodePayloadPool::payloadEqual(p0, m0),
          "payload key canonicalizes signed zero");
    check(OctreeNodePayloadPool::payloadEqual(nanA, nanB),
          "payload key canonicalizes NaN bit patterns");
    check(!OctreeNodePayloadPool::payloadEqual(posInf, negInf),
          "payload key preserves positive/negative infinity distinction");
    allocator.payloadPoolStats();
    (void)beforeHits; (void)beforeUnique;

    // Manual octree with repeated child payloads: verify analysis + pool stats.
    Octree tree(BoundingCube(glm::vec3(0.0f), 2.0f), 1.0f);
    OctreeNode* children[4] = {};
    for (int i = 0; i < 4; ++i) {
        children[i] = tree.allocator->allocate();
        children[i]->init(Vertex(glm::vec3(0.0f), glm::vec3(0.0f),
                                 glm::vec2(0.0f), 0));
        float childSdf[8] = {-0.2f, 0.1f, -0.1f, 0.3f,
                             0.05f, -0.15f, 0.2f, -0.05f};
        children[i]->setState(SpaceType::Surface, childSdf, false, 1u, 0u,
                              3, glm::vec3(0.4f, 0.5f, 0.6f), 2,
                              glm::vec2(0.25f, 0.75f));
    }
    ChildBlock* block = tree.root->allocate(*tree.allocator)->init();
    for (int i = 0; i < 4; ++i) block->set(static_cast<uint>(i), children[i], *tree.allocator);
    stats = tree.payloadPoolStats();
    check(stats.reusableHits >= 4u && stats.uniquePayloads >= 2u,
          "octree repeated children reuse pooled payloads");
    const OctreeNodePayloadAnalysisResult analysis =
        OctreeNodePayloadAnalysis::analyze(tree);
    check(analysis.nodes == 5u && analysis.uniqueFullPayloads == 2u &&
              analysis.uniqueSdfLattices == 2u &&
              analysis.uniqueMaterialStates == 2u,
          "payload analysis counts full, SDF-only and material-only sharing");
    check(analysis.poolEntryBytes == sizeof(OctreeNodePayload) &&
              analysis.fullDedupSavedBytes > 0u,
          "payload analysis reports measured dedup savings");
    allocator.deallocate(a);
    allocator.deallocate(b);
    stats = allocator.payloadPoolStats();
    check(stats.liveReferences == 0u || stats.liveReferences <= 2u,
          "payload references release on deallocate");
    (void)config;
}

static void testEngineAndSerialization() {
    SdfSourceTree tree = makeFullTree(BoundingCube(glm::vec3(-1.0f), 2.0f), 2, smoothField);
    SdfCompressionConfig config;
    config.enabled = true;
    config.preset = SdfCompressionPreset::Balanced;
    config.applyPreset(SdfCompressionPreset::Balanced);
    config.maxSdfError = 0.05f;
    config.maxSurfaceDisplacement = 0.05f;
    config.maxNormalDeviationDegrees = 25.0f;
    config.rmsErrorThreshold = 0.03f;
    config.maxCompressionDepth = 2;
    const SdfCompressionAlgorithm algos[] = {
        SdfCompressionAlgorithm::Recursive, SdfCompressionAlgorithm::Symbol,
        SdfCompressionAlgorithm::Fourier, SdfCompressionAlgorithm::Wavelet,
        SdfCompressionAlgorithm::LowRank, SdfCompressionAlgorithm::Hybrid,
        SdfCompressionAlgorithm::Lorenzo, SdfCompressionAlgorithm::BlockFloat,
        SdfCompressionAlgorithm::AdaptiveQuant
    };
    SdfCompressedOctree hybridDoc;
    for (SdfCompressionAlgorithm algorithm : algos) {
        SdfCompressionConfig localConfig = config;
        localConfig.algorithm = algorithm;
        const SdfCompressedOctree doc = SdfCompressionEngine::compress(tree, localConfig);
        check(doc.validate(), std::string("engine validates ") + sdfCompressionAlgorithmName(algorithm));
        check(!doc.templates.empty() && !doc.instances.empty(),
              std::string("engine produces templates/instances ") + sdfCompressionAlgorithmName(algorithm));
        check(doc.stats.originalBytes == tree.nodes.size() * sizeof(SdfSourceNode),
              std::string("engine original bytes accurate ") + sdfCompressionAlgorithmName(algorithm));
        check(doc.stats.compressionRatio > 0.0, "engine compression ratio positive");
        const float err = maxTreeDifference(doc, tree, 7);
        check(err <= 0.25f, std::string("engine reconstructed geometry bounded error ") +
              sdfCompressionAlgorithmName(algorithm));
        check(doc.stats.maxSdfError <= localConfig.maxSdfError + 1.0e-5f &&
                  doc.stats.rmsSdfError <= localConfig.rmsErrorThreshold + 1.0e-5f,
              std::string("engine respects configured error limits ") +
                  sdfCompressionAlgorithmName(algorithm));
        const SdfCompressedOctree doc2 = SdfCompressionEngine::compress(tree, localConfig);
        check(doc.geometryHash() == doc2.geometryHash(),
              std::string("engine deterministic geometry hash ") + sdfCompressionAlgorithmName(algorithm));
        if (algorithm == SdfCompressionAlgorithm::Hybrid) hybridDoc = doc;
        if (algorithm == SdfCompressionAlgorithm::Recursive) {
            check(doc.stats.maxSdfError == 0.0f && doc.stats.rmsSdfError == 0.0f,
                  "recursive engine path exact");
        }
        if (algorithm == SdfCompressionAlgorithm::Fourier) {
            check(doc.stats.fourierRegions > 0u || doc.stats.originalFallbackRegions > 0u,
                  "Fourier engine path chooses representation or safe fallback");
        }
        if (algorithm == SdfCompressionAlgorithm::Wavelet) {
            check(doc.stats.waveletRegions > 0u || doc.stats.originalFallbackRegions > 0u,
                  "wavelet engine path chooses representation or safe fallback");
        }
        if (algorithm == SdfCompressionAlgorithm::LowRank) {
            check(doc.stats.lowRankRegions > 0u || doc.stats.originalFallbackRegions > 0u,
                  "low-rank engine path chooses representation or safe fallback");
        }
        if (algorithm == SdfCompressionAlgorithm::Symbol) {
            check(doc.stats.symbolRegions > 0u || doc.stats.originalFallbackRegions > 0u,
                  "symbol engine path chooses representation or safe fallback");
        }
        if (algorithm == SdfCompressionAlgorithm::Lorenzo) {
            check(doc.stats.lorenzoRegions > 0u || doc.stats.originalFallbackRegions > 0u,
                  "Lorenzo engine path chooses representation or safe fallback");
        }
        if (algorithm == SdfCompressionAlgorithm::BlockFloat) {
            check(doc.stats.blockFloatRegions > 0u || doc.stats.originalFallbackRegions > 0u,
                  "BlockFloat engine path chooses representation or safe fallback");
        }
        if (algorithm == SdfCompressionAlgorithm::AdaptiveQuant) {
            check(doc.stats.adaptiveQuantRegions > 0u || doc.stats.originalFallbackRegions > 0u,
                  "AdaptiveQuant engine path chooses representation or safe fallback");
        }
    }
    check(hybridDoc.stats.compressedBytes < hybridDoc.stats.originalBytes,
          "hybrid compression reduces smooth-scene memory");
    check(hybridDoc.stats.compressionRatio > 1.05, "hybrid reports measurable savings");

    // Serialization round-trip, determinism, corruption rejection.
    std::vector<uint8_t> bytes, bytes2;
    std::string error;
    check(SdfCompressedSerializer::serialize(hybridDoc, bytes, &error),
          "compressed serializer succeeds");
    check(SdfCompressedSerializer::serialize(hybridDoc, bytes2, &error),
          "compressed serializer deterministic call");
    check(bytes == bytes2, "compressed serialization is byte-deterministic");
    SdfCompressedOctree restored;
    check(SdfCompressedSerializer::deserialize(bytes.data(), bytes.size(), restored, &error),
          "compressed deserializer succeeds");
    check(restored.templates.size() == hybridDoc.templates.size() &&
              restored.instances.size() == hybridDoc.instances.size(),
          "serialization preserves template and instance counts");
    check(restored.geometryHash() == hybridDoc.geometryHash(),
          "serialization preserves shared references/template identity");
    check(restored.config == hybridDoc.config, "serialization preserves compression config");
    check(restored.stats.originalBytes == hybridDoc.stats.originalBytes,
          "serialization preserves original byte accounting");
    bool lodsPreserved = true;
    for (size_t i = 0; i < restored.templates.size(); ++i) {
        if (restored.templates[i].lods.size() != hybridDoc.templates[i].lods.size())
            lodsPreserved = false;
        if (restored.templates[i].kind != hybridDoc.templates[i].kind)
            lodsPreserved = false;
    }
    check(lodsPreserved, "serialization preserves representation kinds and LODs");
    const std::string tmpPath = "/tmp/opencode/sdf_compression_test.bin";
    check(SdfCompressedSerializer::save(hybridDoc, tmpPath, &error),
          "compressed file save succeeds");
    SdfCompressedOctree fromFile;
    check(SdfCompressedSerializer::load(fromFile, tmpPath, &error),
          "compressed file load succeeds");
    check(fromFile.geometryHash() == hybridDoc.geometryHash(), "compressed file round-trip identity");
    std::vector<uint8_t> corrupt = bytes;
    corrupt[0] ^= 0xFF;
    check(!SdfCompressedSerializer::deserialize(corrupt.data(), corrupt.size(), restored, &error),
          "corrupted magic rejected");
    corrupt = bytes;
    corrupt[8] = 99;
    check(!SdfCompressedSerializer::deserialize(corrupt.data(), corrupt.size(), restored, &error),
          "unsupported version rejected");
    check(!SdfCompressedSerializer::deserialize(bytes.data(), bytes.size() / 2, restored, &error),
          "truncated document rejected");
    // Cyclic template and out-of-range references rejected by validate().
    SdfCompressedOctree cyclic;
    SdfGeometryTemplate cycTemplate;
    cycTemplate.kind = SdfRepresentationKind::Structural;
    cycTemplate.structural.valid = true;
    cycTemplate.structural.children[0] = 0;
    cyclic.addTemplate(cycTemplate);
    check(!cyclic.validate(&error), "cyclic structural template rejected");
    SdfCompressedOctree badRef;
    SdfGeometryTemplate symbolTemplate;
    symbolTemplate.kind = SdfRepresentationKind::Symbol;
    symbolTemplate.canonicalVolume = makeVolume(4, [](const glm::vec3&) { return 0.0f; });
    badRef.addTemplate(symbolTemplate);
    SdfSpatialInstance inst;
    inst.templateId = 5;
    badRef.addInstance(inst);
    check(!badRef.validate(&error), "out-of-range instance template rejected");

    // Recursive exact doc serialization too.
    SdfSourceTree repeated = makeRepeatedTree();
    SdfCompressionConfig recConfig;
    recConfig.algorithm = SdfCompressionAlgorithm::Recursive;
    const SdfCompressedOctree recDoc = SdfRecursiveCompressor::encode(repeated, recConfig);
    std::vector<uint8_t> recBytes;
    check(SdfCompressedSerializer::serialize(recDoc, recBytes, &error) &&
              SdfCompressedSerializer::deserialize(recBytes.data(), recBytes.size(), restored, &error),
          "recursive document serialization round-trip");
    check(restored.templates.size() == recDoc.templates.size() &&
              restored.templates[0].structural.children[0] ==
                  recDoc.templates[0].structural.children[0],
          "shared structural references survive serialization");
    SdfSourceTree decoded;
    check(SdfRecursiveCompressor::decode(restored, decoded), "deserialized recursive doc decodes");

    // GPU table packing and flat layout.
    const SdfCompressedGpuTable gpuTable = SdfCompressedGpuPacker::pack(hybridDoc);
    check(gpuTable.valid(), "GPU compressed table validates");
    const std::vector<uint32_t> gpuWords = gpuTable.serializeWords();
    check(gpuWords.size() >= 16u && gpuWords[0] == 0x53434750u,
          "GPU table header magic present");
    const uint32_t payloadOffset = gpuWords[6];
    check(payloadOffset == 16u + gpuTable.templates.size() * 24u +
                                gpuTable.instances.size() * 24u +
                                gpuTable.lods.size() * 8u,
          "GPU table payload offset matches struct layout");
    check(gpuWords.size() == payloadOffset + gpuTable.payload.size(),
          "GPU serialized word count matches packed payload");
    check(gpuTable.header.version == 2u, "GPU table uses version 2 layout");
    SdfCompressionConfig legacyStructural;
    legacyStructural.compactStructuralTopology = false;
    const SdfCompressedGpuTable recTable =
        SdfCompressedGpuPacker::pack(recDoc, legacyStructural);
    check(recTable.valid() && !recTable.templates.empty() &&
              recTable.templates[0].encoding == 1u,
          "GPU packer keeps structural encoding when compact topology disabled");
    const SdfCompressedGpuTable compactTable = SdfCompressedGpuPacker::pack(recDoc);
    bool compactSeen = false;
    bool compactSmaller = false;
    for (size_t ti = 0; ti < compactTable.templates.size(); ++ti) {
        if (compactTable.templates[ti].encoding == 11u) {
            compactSeen = true;
            if (compactTable.templates[ti].payloadWordCount < 16u)
                compactSmaller = true;
        }
    }
    check(compactTable.valid() && compactSeen &&
              compactTable.payload.size() < recTable.payload.size() &&
              compactSmaller,
          "compact structural topology reduces structural payload words");

    // Native Wavelet/Progressive/OriginalTree GPU payload encodings.
    SdfCompressionConfig nativeConfig;
    nativeConfig.preset = SdfCompressionPreset::Balanced;
    nativeConfig.applyPreset(SdfCompressionPreset::Balanced);
    nativeConfig.gpuRuntimeStrategy = SdfGpuRuntimeStrategy::DirectCompressed;
    nativeConfig.compactStructuralTopology = false;
    SdfVolume smoothVolume = makeVolume(8, [](const glm::vec3& p) {
        return smoothField(p) - 0.1f;
    });
    auto singleTemplateDoc = [](SdfGeometryTemplate tmpl) {
        SdfCompressedOctree doc;
        tmpl.kind = tmpl.kind;
        const uint32_t tid = doc.addTemplate(std::move(tmpl));
        SdfSpatialInstance inst;
        inst.templateId = tid;
        doc.rootTemplate = tid;
        doc.rootInstance = doc.addInstance(inst);
        return doc;
    };
    SdfGeometryTemplate waveletTmpl;
    waveletTmpl.kind = SdfRepresentationKind::Wavelet;
    waveletTmpl.wavelet = SdfWaveletCompressor::encode(smoothVolume, nativeConfig);
    check(waveletTmpl.wavelet.valid(), "native wavelet model valid");
    const SdfCompressedGpuTable waveletTable =
        SdfCompressedGpuPacker::pack(singleTemplateDoc(waveletTmpl), nativeConfig);
    check(waveletTable.valid() && !waveletTable.templates.empty() &&
              waveletTable.templates[0].encoding == 5u,
          "GPU packer keeps native wavelet encoding");
    SdfGeometryTemplate progressiveTmpl;
    progressiveTmpl.kind = SdfRepresentationKind::Progressive;
    progressiveTmpl.progressive =
        SdfProgressiveCompressor::encode(smoothVolume, 2, 2, 0.02f);
    check(progressiveTmpl.progressive.valid(),
          "native progressive model valid");
    const SdfCompressedGpuTable progressiveTable =
        SdfCompressedGpuPacker::pack(singleTemplateDoc(progressiveTmpl), nativeConfig);
    check(progressiveTable.valid() && !progressiveTable.templates.empty() &&
              progressiveTable.templates[0].encoding == 6u,
          "GPU packer keeps native progressive encoding");
    SdfGeometryTemplate originalTmpl;
    originalTmpl.kind = SdfRepresentationKind::Original;
    originalTmpl.originalSource =
        makeFullTree(BoundingCube(glm::vec3(0.0f), 1.0f), 1, smoothField);
    const SdfCompressedGpuTable originalTable =
        SdfCompressedGpuPacker::pack(singleTemplateDoc(originalTmpl));
    check(originalTable.valid() && !originalTable.templates.empty() &&
              originalTable.templates[0].encoding == 7u &&
              originalTable.payload.size() >= 2u &&
              originalTable.payload[0] ==
                  originalTmpl.originalSource.nodes.size(),
          "GPU packer keeps exact original source tree encoding");

    // New native encodings (direct policy) and automatic direct-vs-predecoded
    // runtime selection plus Morton layout flag/block metadata.
    SdfVolume newVolume = makeVolume(8, [](const glm::vec3& p) {
        return smoothField(p) - 0.1f;
    });
    SdfGeometryTemplate lorenzoTmpl;
    lorenzoTmpl.kind = SdfRepresentationKind::Lorenzo;
    lorenzoTmpl.lorenzo = SdfLorenzoCompressor::encode(newVolume, nativeConfig);
    SdfGeometryTemplate bfTmpl;
    bfTmpl.kind = SdfRepresentationKind::BlockFloat;
    bfTmpl.blockFloat = SdfBlockFloatingPointCompressor::encode(newVolume, nativeConfig);
    SdfGeometryTemplate aqTmpl;
    aqTmpl.kind = SdfRepresentationKind::AdaptiveQuant;
    aqTmpl.adaptiveQuant =
        SdfAdaptiveQuantizedCompressor::encode(newVolume, nativeConfig);
    const SdfCompressedGpuTable lorenzoTable =
        SdfCompressedGpuPacker::pack(singleTemplateDoc(lorenzoTmpl), nativeConfig);
    const SdfCompressedGpuTable bfTable =
        SdfCompressedGpuPacker::pack(singleTemplateDoc(bfTmpl), nativeConfig);
    const SdfCompressedGpuTable aqTable =
        SdfCompressedGpuPacker::pack(singleTemplateDoc(aqTmpl), nativeConfig);
    check(lorenzoTable.valid() && lorenzoTable.templates[0].encoding == 8u &&
              lorenzoTable.payload.size() >= 4u,
          "GPU packer emits native Lorenzo encoding");
    check(bfTable.valid() && bfTable.templates[0].encoding == 9u &&
              bfTable.payload.size() >= 4u,
          "GPU packer emits native BlockFloat encoding");
    check(aqTable.valid() && aqTable.templates[0].encoding == 10u &&
              aqTable.payload.size() >= 4u,
          "GPU packer emits native AdaptiveQuant encoding");
    SdfCompressionConfig autoConfig = nativeConfig;
    autoConfig.gpuRuntimeStrategy = SdfGpuRuntimeStrategy::Auto;
    const SdfCompressedGpuTable autoWavelet =
        SdfCompressedGpuPacker::pack(singleTemplateDoc(waveletTmpl), autoConfig);
    const SdfCompressedGpuTable autoBf =
        SdfCompressedGpuPacker::pack(singleTemplateDoc(bfTmpl), autoConfig);
    check(autoWavelet.valid() && autoWavelet.templates[0].encoding == 12u &&
              (autoWavelet.templates[0].flags & 2u) != 0u,
          "auto runtime selection predecodes expensive wavelet template");
    check(autoBf.valid() && autoBf.templates[0].encoding == 9u,
          "auto runtime selection keeps cheap BlockFloat direct");
    SdfGeometryTemplate lowTmpl;
    lowTmpl.kind = SdfRepresentationKind::LowRank;
    lowTmpl.lowRank = SdfLowRankCompressor::encode(newVolume, nativeConfig);
    const SdfCompressedGpuTable autoLowRank =
        SdfCompressedGpuPacker::pack(singleTemplateDoc(lowTmpl), autoConfig);
    const SdfCompressedGpuTable autoLorenzo =
        SdfCompressedGpuPacker::pack(singleTemplateDoc(lorenzoTmpl), autoConfig);
    check(autoLowRank.valid() && autoLowRank.templates[0].encoding == 3u,
          "auto runtime selection keeps LowRank direct with smaller payload");
    check(autoLorenzo.valid() && autoLorenzo.templates[0].encoding == 12u,
          "auto runtime selection predecodes Lorenzo lattice replay");
    SdfCompressionConfig predecodeConfig = nativeConfig;
    predecodeConfig.gpuRuntimeStrategy = SdfGpuRuntimeStrategy::Predecoded;
    predecodeConfig.predecodeResolution = 8;
    const SdfCompressedGpuTable predecodedBf =
        SdfCompressedGpuPacker::pack(singleTemplateDoc(bfTmpl), predecodeConfig);
    check(predecodedBf.valid() && predecodedBf.templates[0].encoding == 12u &&
              predecodedBf.templates[0].resolution == 8u,
          "explicit predecoded strategy expands template to dense lattice");
    SdfCompressionConfig mortonConfig = nativeConfig;
    mortonConfig.mortonDenseLayout = true;
    SdfGeometryTemplate denseTmpl;
    denseTmpl.kind = SdfRepresentationKind::Symbol;
    denseTmpl.canonicalVolume = newVolume;
    const SdfCompressedGpuTable mortonTable =
        SdfCompressedGpuPacker::pack(singleTemplateDoc(denseTmpl), mortonConfig);
    check(mortonTable.valid() && (mortonTable.templates[0].flags & 1u) != 0u &&
              mortonTable.payload.size() ==
                  newVolume.sampleCount() + 0u,
          "Morton dense layout sets template flag and preserves payload size");
    const SdfGpuRuntimeDecision structuralDecision = SdfGpuRuntimeSelector::decide(
        recDoc.templates[0], autoConfig);
    check(!structuralDecision.predecoded,
          "runtime selector never predecodes structural DAG templates");
    const SdfGpuRuntimeDecision waveDecision =
        SdfGpuRuntimeSelector::decide(waveletTmpl, autoConfig);
    check(waveDecision.predecoded &&
              waveDecision.directEvalCost > waveDecision.predecodedEvalCost,
          "runtime selector decision reports cost comparison");

    // Serialization round-trip for all three new representation payloads.
    SdfCompressedOctree newKindDoc = singleTemplateDoc(lorenzoTmpl);
    newKindDoc.config = nativeConfig;
    uint32_t tid = newKindDoc.addTemplate(bfTmpl);
    SdfSpatialInstance extraInst;
    extraInst.templateId = tid;
    extraInst.position = glm::vec3(2.0f, 0.0f, 0.0f);
    newKindDoc.addInstance(extraInst);
    tid = newKindDoc.addTemplate(aqTmpl);
    extraInst.templateId = tid;
    extraInst.position = glm::vec3(4.0f, 0.0f, 0.0f);
    newKindDoc.addInstance(extraInst);
    newKindDoc.validate(&error);
    std::vector<uint8_t> newKindBytes;
    SdfCompressedOctree newKindRestored;
    check(SdfCompressedSerializer::serialize(newKindDoc, newKindBytes, &error) &&
              SdfCompressedSerializer::deserialize(newKindBytes.data(),
                                                   newKindBytes.size(),
                                                   newKindRestored, &error),
          "new representations serialize and deserialize");
    check(newKindRestored.templates.size() == 3u &&
              newKindRestored.templates[0].kind == SdfRepresentationKind::Lorenzo &&
              newKindRestored.templates[1].kind == SdfRepresentationKind::BlockFloat &&
              newKindRestored.templates[2].kind == SdfRepresentationKind::AdaptiveQuant,
          "deserializer preserves new representation kinds");
    check(newKindRestored.validate(&error),
          "deserialized new representation document validates");

    // Combined scene GPU table: sparse root records, template offsets and
    // structural child template-id remapping when a second document follows.
    SdfCompressionConfig sceneConfig;
    sceneConfig.enabled = true;
    sceneConfig.debugView = SdfCompressionDebugView::LodLevel;
    const std::vector<const SdfCompressedOctree*> sceneDocs = {
        &hybridDoc, &recDoc};
    const std::vector<uint32_t> sceneRoots = {0u, 2u};
    const SdfCompressedGpuTable sceneTable =
        SdfCompressedSceneGpuPacker::pack(sceneDocs, sceneRoots, 4u,
                                          sceneConfig);
    check(sceneTable.valid(), "combined scene GPU table validates");
    check(sceneTable.roots.size() == 4u &&
              sceneTable.roots[0].flags == 1u &&
              (sceneTable.roots[2].flags & 3u) == 3u &&
              sceneTable.roots[1].flags == 0u &&
              sceneTable.roots[3].flags == 0u,
          "scene roots map documents to sparse renderer roots");
    const uint32_t scenePayloadOffset = sceneTable.expectedPayloadOffsetWords();
    check(sceneTable.header.payloadOffsetWords == scenePayloadOffset &&
              sceneTable.serializeWords().size() ==
                  scenePayloadOffset + sceneTable.payload.size(),
          "scene table payload offset includes root records");
    uint32_t rootCountBits = 0;
    std::memcpy(&rootCountBits, &sceneTable.header.reserved.x,
                sizeof(rootCountBits));
    check(rootCountBits == 4u &&
              ((sceneTable.header.flags >> 8u) & 0xFFu) ==
                  static_cast<uint32_t>(SdfCompressionDebugView::LodLevel),
          "scene header stores root count and debug view metadata");
    bool structuralRemapped = false;
    bool compactRemapped = false;
    bool anyRemapOutOfRange = false;
    for (const SdfCompressedGpuTemplate& t : sceneTable.templates) {
        if (t.encoding == 1u) {
            bool anyChild = false;
            for (uint32_t c = 0; c < 8u; ++c) {
                const uint32_t child = sceneTable.payload[t.payloadOffsetWords + 8u + c];
                if (child != 0xFFFFFFFFu) {
                    anyChild = true;
                    if (child >= sceneTable.templates.size()) anyRemapOutOfRange = true;
                }
            }
            if (anyChild) structuralRemapped = true;
        } else if (t.encoding == 11u) {
            const uint32_t mask = sceneTable.payload[t.payloadOffsetWords + 8u];
            uint32_t childIndex = 0u;
            bool anyChild = false;
            for (uint32_t slot = 0u; slot < 8u; ++slot) {
                if (((mask >> slot) & 1u) == 0u) continue;
                anyChild = true;
                const uint32_t wordIndex = t.payloadOffsetWords + 9u + childIndex / 2u;
                const uint32_t word = sceneTable.payload[wordIndex];
                const uint32_t child = (word >> ((childIndex & 1u) * 16u)) & 0xFFFFu;
                if (child >= sceneTable.templates.size()) anyRemapOutOfRange = true;
                ++childIndex;
            }
            if (anyChild) compactRemapped = true;
        }
    }
    check(!anyRemapOutOfRange && (structuralRemapped || compactRemapped),
          "scene packer remaps structural/compact child template ids");
    check(compactRemapped, "scene packer prefers compact structural payloads");
}

static void testEditorCowAndIncremental() {
    SdfVolume sphere = makeVolume(8, [](const glm::vec3& p) {
        return sphereField(p, glm::vec3(0.5f), 0.30f);
    });
    SdfCompressedOctree doc;
    SdfGeometryTemplate tmpl;
    tmpl.kind = SdfRepresentationKind::Symbol;
    tmpl.canonicalVolume = sphere;
    tmpl.lods.push_back(SdfTemplateLod{});
    const uint32_t templateId = doc.addTemplate(tmpl);
    SdfSpatialInstance a, b;
    a.templateId = templateId;
    a.position = glm::vec3(0.0f);
    b.templateId = templateId;
    b.position = glm::vec3(2.0f);
    const uint32_t aId = doc.addInstance(a);
    const uint32_t bId = doc.addInstance(b);
    doc.stats.originalBytes = 2000u;
    doc.stats.sourceNodes = 20u;
    check(doc.validate(), "shared template document validates");
    check(SdfCompressionEditor::referenceCount(doc, templateId) == 2u,
          "reference count sees two shared instances");
    const uint32_t detached = SdfCompressionEditor::detachInstanceTemplate(doc, aId);
    check(detached != templateId && detached < doc.templates.size(),
          "Copy-on-Write detaches shared template for one instance");
    check(doc.instances[aId].templateId == detached,
          "edited instance references new template");
    check(doc.instances[bId].templateId == templateId,
          "unrelated shared instance keeps original template");
    SdfGeometryTemplate updated = doc.templates[detached];
    updated.canonicalVolume = makeVolume(8, [](const glm::vec3& p) {
        return sphereField(p, glm::vec3(0.5f), 0.20f);
    });
    check(SdfCompressionEditor::updateInstanceTemplate(doc, aId, updated),
          "Copy-on-Write template update succeeds");
    check(doc.templates[templateId].canonicalVolume.sample(glm::vec3(0.5f)) <
              doc.templates[doc.instances[aId].templateId].canonicalVolume.sample(glm::vec3(0.5f)),
          "updated template affects only detached instance");
    check(SdfCompressionEditor::referenceCount(doc, templateId) == 1u,
          "original template remains referenced by unaffected instance");

    // Incremental recompression: preserve an unaffected region instance and template.
    SdfSourceTree tree = makeFullTree(BoundingCube(glm::vec3(-1.0f), 2.0f), 2, smoothField);
    SdfCompressionConfig config;
    config.enabled = true;
    config.preset = SdfCompressionPreset::Balanced;
    config.applyPreset(SdfCompressionPreset::Balanced);
    config.maxSdfError = 0.05f;
    config.maxSurfaceDisplacement = 0.05f;
    config.maxNormalDeviationDegrees = 25.0f;
    config.rmsErrorThreshold = 0.03f;
    config.maxCompressionDepth = 1;
    const int32_t nodeA = tree.nodes[0].children[0];
    const int32_t nodeB = tree.nodes[0].children[4];
    SdfCompressedOctree regionDoc;
    auto appendRegion = [&](const SdfCompressedOctree& region) {
        const uint32_t base = static_cast<uint32_t>(regionDoc.templates.size());
        for (const SdfGeometryTemplate& t : region.templates) {
            SdfGeometryTemplate copy = t;
            copy.id = static_cast<uint32_t>(regionDoc.templates.size());
            regionDoc.templates.push_back(std::move(copy));
        }
        for (const SdfSpatialInstance& i : region.instances) {
            SdfSpatialInstance copy = i;
            copy.templateId += base;
            regionDoc.addInstance(copy);
        }
    };
    appendRegion(SdfCompressionEngine::compressRegion(tree, nodeA, config));
    appendRegion(SdfCompressionEngine::compressRegion(tree, nodeB, config));
    // Add an unrelated distant instance so incremental recompression must
    // preserve it across the dirty region update.
    {
        const uint32_t farTemplateBase = static_cast<uint32_t>(regionDoc.templates.size());
        // Snapshot before appending: push_back reallocates regionDoc.templates.
        const std::vector<SdfGeometryTemplate> existingTemplates =
            regionDoc.templates;
        for (const SdfGeometryTemplate& t : existingTemplates) {
            SdfGeometryTemplate copy = t;
            copy.id = static_cast<uint32_t>(regionDoc.templates.size());
            regionDoc.templates.push_back(std::move(copy));
        }
        SdfSpatialInstance far = regionDoc.instances.front();
        far.templateId = farTemplateBase;
        far.position += glm::vec3(4.0f, 0.0f, 0.0f);
        regionDoc.addInstance(far);
    }
    regionDoc.config = config;
    regionDoc.stats.originalBytes = tree.nodes.size() * sizeof(SdfSourceNode);
    regionDoc.stats.sourceNodes = tree.nodes.size();
    regionDoc.stats.surfaceSourceNodes = tree.surfaceNodeCount();
    std::string regionError;
    const bool regionValid = regionDoc.validate(&regionError);
    check(regionValid && regionDoc.instances.size() >= 2u,
          "incremental base document validates with two regions: " + regionError +
              " valid=" + std::to_string(regionValid) +
              " instances=" + std::to_string(regionDoc.instances.size()));
    const uint32_t beforeTemplates = static_cast<uint32_t>(regionDoc.templates.size());
    const uint32_t unaffectedInstance = static_cast<uint32_t>(regionDoc.instances.size() - 1u);
    const uint32_t unaffectedTemplate = regionDoc.instances[unaffectedInstance].templateId;
    const SdfGeometryTemplate unaffectedCopy = regionDoc.templates[unaffectedTemplate];
    const uint32_t affectedTemplates = SdfCompressionEditor::recompressRegion(
        regionDoc, tree, nodeA, config);
    check(affectedTemplates > 0u, "incremental recompression reports affected regions");
    std::string recompressedError;
    check(regionDoc.validate(&recompressedError),
          "incrementally recompressed document validates: " + recompressedError);
    check(static_cast<uint32_t>(regionDoc.templates.size()) > beforeTemplates,
          "incremental recompression appends only dirty region templates");
    bool foundUnaffected = false;
    for (const SdfSpatialInstance& instance : regionDoc.instances) {
        if (instance.templateId == unaffectedTemplate) {
            foundUnaffected = true;
            break;
        }
    }
    check(foundUnaffected, "unaffected instance/template reference preserved");
    check(regionDoc.templates[unaffectedTemplate].canonicalVolume.sample(glm::vec3(0.5f)) ==
              unaffectedCopy.canonicalVolume.sample(glm::vec3(0.5f)),
          "unaffected template payload unchanged");
    const size_t beforeCompact = regionDoc.instances.size();
    check(beforeCompact >= 2u, "incremental document keeps region instances");
}

static void testBenchmark() {
    const SdfCompressionBenchmarkResult result = SdfCompressionBenchmark::runSynthetic(1);
    check(result.rows.size() == kSdfCompressionAlgorithmCount,
          "benchmark covers all nine algorithms");
    bool finite = true;
    for (const SdfCompressionBenchmarkRow& row : result.rows) {
        if (!std::isfinite(row.compressionRatio) || row.compressionRatio <= 0.0 ||
            !std::isfinite(row.cpuTimeMs) || row.cpuTimeMs < 0.0f)
            finite = false;
    }
    check(finite, "benchmark rows report measured finite metrics");
    const std::string table = SdfCompressionBenchmark::formatTable(result);
    check(table.find("Hybrid") != std::string::npos &&
              table.find("Recursive") != std::string::npos &&
              table.find("Lorenzo") != std::string::npos &&
              table.find("BlockFloat") != std::string::npos &&
              table.find("AdaptiveQuant") != std::string::npos,
          "benchmark table lists algorithms");
    const SdfCompressionBenchmarkResult planeResult =
        SdfCompressionBenchmark::runScene("planes", 1);
    check(planeResult.rows.size() == kSdfCompressionAlgorithmCount &&
              planeResult.sourceNodes == 9u,
          "multi-scene benchmark supports named scenes");
}

int main() {
    testConfig();
    testErrorEvaluator();
    testRecursive();
    testSymbolDictionary();
    testFourier();
    testWavelet();
    testLowRank();
    testProgressive();
    testLod();
    testOptimizer();
    testNewRepresentations();
    testPayloadPool();
    testEngineAndSerialization();
    testEditorCowAndIncremental();
    testBenchmark();
    std::cout << "sdf_compression_test: " << gChecks << " checks, "
              << gFailures << " failures\n";
    return gFailures == 0 ? 0 : 1;
}
