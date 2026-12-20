#include "src/geometry/octree/compression/SdfCompressionBenchmark.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <sstream>

#include "src/geometry/octree/compression/SdfCompressionEngine.hpp"

namespace {

float smoothField(const glm::vec3& p) {
    return 0.50f * p.x + 0.30f * p.y + 0.20f * p.z +
           0.35f * std::cos(0.9f * p.x) +
           0.18f * std::sin(0.7f * p.y) * std::cos(0.5f * p.z) - 0.10f;
}

float planesField(const glm::vec3& p) {
    return std::min(p.x + 0.25f, std::min(p.y - 0.15f, p.z + 0.10f));
}

float hillsField(const glm::vec3& p) {
    const float h = 0.18f * std::sin(3.1f * p.x) +
                    0.14f * std::cos(2.7f * p.z) +
                    0.08f * std::sin(5.0f * p.x + 1.7f * p.z);
    return (p.y - h) * 0.85f;
}

float cliffsField(const glm::vec3& p) {
    const float cliff = std::max(std::abs(p.x) - 0.35f, p.y - 0.15f);
    const float cave = glm::length(glm::vec2(p.y - 0.0f, p.z)) - 0.22f;
    const float tunnel = glm::length(glm::vec2(p.x, p.y)) - 0.18f;
    return std::max(std::min(cliff, cave), -tunnel);
}

float spheresField(const glm::vec3& p) {
    float d = glm::length(p - glm::vec3(0.35f, 0.25f, 0.10f)) - 0.32f;
    d = std::min(d, glm::length(p - glm::vec3(-0.35f, -0.20f, 0.25f)) - 0.26f);
    d = std::min(d, glm::length(p - glm::vec3(0.10f, -0.30f, -0.35f)) - 0.22f);
    return d;
}

float multiPrimitiveField(const glm::vec3& p) {
    const glm::vec3 b = glm::abs(p - glm::vec3(-0.25f, 0.10f, 0.0f)) - glm::vec3(0.22f);
    const float box = std::max(b.x, std::max(b.y, b.z));
    const float sphere = glm::length(p - glm::vec3(0.35f, 0.20f, -0.10f)) - 0.24f;
    const float torusR = 0.25f, torusr = 0.07f;
    const float q = glm::length(glm::vec2(p.x - 0.10f, p.z)) - torusR;
    const float torus = glm::length(glm::vec2(q, p.y + 0.25f)) - torusr;
    return std::min(box, std::min(sphere, torus));
}

float highFrequencyField(const glm::vec3& p) {
    return 0.22f * std::sin(9.0f * p.x) * std::cos(8.0f * p.y) +
           0.18f * std::sin(7.0f * p.z + 1.3f * p.x) +
           0.12f * std::cos(11.0f * p.y * p.z) - 0.05f;
}

float sparseField(const glm::vec3& p) {
    const float ground = p.y + 0.38f;
    const float pebble = glm::length(p - glm::vec3(0.30f, -0.28f, 0.20f)) - 0.06f;
    return std::min(ground, pebble);
}

float repetitiveField(const glm::vec3& p) {
    const glm::vec3 cell = glm::fract(p * 2.0f + 0.5f) - glm::vec3(0.5f);
    return glm::length(cell) - 0.18f;
}

using FieldFn = float (*)(const glm::vec3&);

FieldFn fieldForScene(const std::string& scene, const char*& description) {
    if (scene == "planes") {
        description = "Flat intersecting planes";
        return planesField;
    }
    if (scene == "hills") {
        description = "Rolling Hill terrain";
        return hillsField;
    }
    if (scene == "cliffs") {
        description = "Cliffs, caves and tunnels";
        return cliffsField;
    }
    if (scene == "spheres") {
        description = "Overlapping spheres";
        return spheresField;
    }
    if (scene == "multiprimitive") {
        description = "Box, sphere and torus primitives";
        return multiPrimitiveField;
    }
    if (scene == "highfreq") {
        description = "High-frequency trigonometric field";
        return highFrequencyField;
    }
    if (scene == "sparse") {
        description = "Mostly empty plane with a small pebble";
        return sparseField;
    }
    if (scene == "repetitive") {
        description = "Periodic repeated sphere lattice";
        return repetitiveField;
    }
    description = "Smooth analytic SDF";
    return smoothField;
}

int32_t buildFieldTree(SdfSourceTree& tree, int remaining,
                       const BoundingCube& cube, FieldFn field) {
    const int32_t index = static_cast<int32_t>(tree.nodes.size());
    SdfSourceNode node;
    for (int corner = 0; corner < 8; ++corner)
        node.sdf[corner] = field(cube.getCorner(corner));
    node.bits = 0u;
    node.brushIndex = 0;
    tree.nodes.push_back(node);
    if (remaining > 0) {
        for (int slot = 0; slot < 8; ++slot) {
            const int32_t child = buildFieldTree(tree, remaining - 1,
                                                 cube.getChild(slot), field);
            tree.nodes[static_cast<size_t>(index)].children[slot] = child;
        }
    }
    return index;
}

} // namespace

SdfSourceTree SdfCompressionBenchmark::makeSyntheticSourceTree(int depth) {
    return makeSceneSourceTree("smooth", depth);
}

SdfSourceTree SdfCompressionBenchmark::makeSceneSourceTree(
    const std::string& scene, int depth) {
    const char* description = nullptr;
    FieldFn field = fieldForScene(scene, description);
    SdfSourceTree tree;
    tree.rootCube = BoundingCube(glm::vec3(-1.0f), 2.0f);
    tree.rootIndex = buildFieldTree(tree, std::clamp(depth, 0, 4),
                                    tree.rootCube, field);
    tree.refreshCubes();
    return tree;
}

std::vector<std::string> SdfCompressionBenchmark::sceneNames() {
    return {"smooth", "planes", "hills", "cliffs", "spheres",
            "multiprimitive", "highfreq", "sparse", "repetitive"};
}

SdfCompressionBenchmarkResult SdfCompressionBenchmark::runOnSource(
    const SdfSourceTree& source, const SdfCompressionConfig& baseConfig) {
    SdfCompressionBenchmarkResult result;
    result.description =
        "Synthetic SDF octree (" + std::to_string(source.nodes.size()) +
        " nodes), source cube [-1,1]^3";
    result.sourceNodes = source.nodes.size();
    result.originalBytes = source.nodes.size() * sizeof(SdfSourceNode);
    const SdfCompressionAlgorithm algorithms[] = {
        SdfCompressionAlgorithm::Recursive,
        SdfCompressionAlgorithm::Symbol,
        SdfCompressionAlgorithm::Fourier,
        SdfCompressionAlgorithm::Wavelet,
        SdfCompressionAlgorithm::LowRank,
        SdfCompressionAlgorithm::Lorenzo,
        SdfCompressionAlgorithm::BlockFloat,
        SdfCompressionAlgorithm::AdaptiveQuant,
        SdfCompressionAlgorithm::Hybrid
    };
    for (SdfCompressionAlgorithm algorithm : algorithms) {
        SdfCompressionConfig config = baseConfig;
        config.algorithm = algorithm;
        config.enabled = true;
        config.allowExplicitMethodNoSavings = true;
        config.sanitize();
        const SdfCompressedOctree doc = SdfCompressionEngine::compress(source, config);
        SdfCompressionBenchmarkRow row;
        row.algorithm = algorithm;
        row.originalBytes = doc.stats.originalBytes;
        row.compressedBytes = doc.stats.compressedBytes;
        row.compressionRatio = doc.stats.compressionRatio;
        row.uniqueTemplates = static_cast<uint32_t>(doc.stats.uniqueTemplates);
        row.instances = static_cast<uint32_t>(doc.stats.compressedInstances);
        row.symbolReuse = static_cast<uint32_t>(doc.stats.symbolReuseCount);
        row.maxSdfError = doc.stats.maxSdfError;
        row.rmsSdfError = doc.stats.rmsSdfError;
        row.maxSurfaceDisplacement = doc.stats.maxSurfaceDisplacement;
        row.maxNormalDeviationDegrees = doc.stats.maxNormalDeviationDegrees;
        row.gpuEvalCost = doc.stats.gpuEvalCostEstimate;
        row.cpuTimeMs = doc.stats.compressionTimeMs;
        result.rows.push_back(row);
    }
    return result;
}

SdfCompressionBenchmarkResult SdfCompressionBenchmark::runSynthetic(int depth) {
    const SdfSourceTree source = makeSyntheticSourceTree(depth);
    SdfCompressionConfig config;
    config.preset = SdfCompressionPreset::Balanced;
    config.applyPreset(SdfCompressionPreset::Balanced);
    config.enabled = true;
    config.samplingDensity = 8;
    config.maxCompressionDepth = 3;
    return runOnSource(source, config);
}

SdfCompressionBenchmarkResult SdfCompressionBenchmark::runScene(
    const std::string& scene, int depth) {
    const char* description = nullptr;
    (void)fieldForScene(scene, description);
    const SdfSourceTree source = makeSceneSourceTree(scene, depth);
    SdfCompressionConfig config;
    config.preset = SdfCompressionPreset::Balanced;
    config.applyPreset(SdfCompressionPreset::Balanced);
    config.enabled = true;
    config.samplingDensity = 8;
    config.maxCompressionDepth = 3;
    SdfCompressionBenchmarkResult result = runOnSource(source, config);
    result.description = std::string(description) + " - " + scene +
        " scene (" + std::to_string(source.nodes.size()) +
        " nodes), source cube [-1,1]^3";
    return result;
}

std::vector<SdfCompressionBenchmarkResult> SdfCompressionBenchmark::runAllScenes(
    int depth) {
    std::vector<SdfCompressionBenchmarkResult> results;
    for (const std::string& scene : sceneNames())
        results.push_back(runScene(scene, depth));
    return results;
}

std::string SdfCompressionBenchmark::formatTable(
    const SdfCompressionBenchmarkResult& result) {
    std::ostringstream out;
    out << "SDF compression benchmark: " << result.description << "\n";
    out << "sourceNodes=" << result.sourceNodes
        << " originalBytes=" << result.originalBytes << "\n";
    out << "Algorithm   Compressed   Ratio   Templates Instances Reuse   MaxErr    RMS      GPUcost  CPUms\n";
    for (const SdfCompressionBenchmarkRow& row : result.rows) {
        char line[320];
        std::snprintf(line, sizeof(line),
                      "%-11s %10llu %6.2fx %9u %9u %5u %8.5f %8.5f %7.2f %8.2f\n",
                      sdfCompressionAlgorithmName(row.algorithm),
                      static_cast<unsigned long long>(row.compressedBytes),
                      row.compressionRatio, row.uniqueTemplates, row.instances,
                      row.symbolReuse, row.maxSdfError, row.rmsSdfError,
                      row.gpuEvalCost, row.cpuTimeMs);
        out << line;
    }
    return out.str();
}
