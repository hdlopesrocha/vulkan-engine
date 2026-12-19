#include "src/geometry/octree/compression/SdfCompressionBenchmark.hpp"

#include <cmath>
#include <cstdio>
#include <functional>
#include <sstream>

#include "src/geometry/octree/compression/SdfCompressionEngine.hpp"

namespace {

float analyticField(const glm::vec3& p) {
    return 0.50f * p.x + 0.30f * p.y + 0.20f * p.z +
           0.35f * std::cos(0.9f * p.x) +
           0.18f * std::sin(0.7f * p.y) * std::cos(0.5f * p.z) - 0.10f;
}

int32_t buildAnalyticTree(SdfSourceTree& tree, int remaining,
                          const BoundingCube& cube, const SdfSourceTree* unused) {
    (void)unused;
    const int32_t index = static_cast<int32_t>(tree.nodes.size());
    SdfSourceNode node;
    for (int corner = 0; corner < 8; ++corner)
        node.sdf[corner] = analyticField(cube.getCorner(corner));
    node.bits = 0u;
    node.brushIndex = 0;
    tree.nodes.push_back(node);
    if (remaining > 0) {
        for (int slot = 0; slot < 8; ++slot) {
            const int32_t child = buildAnalyticTree(tree, remaining - 1,
                                                   cube.getChild(slot), nullptr);
            tree.nodes[static_cast<size_t>(index)].children[slot] = child;
        }
    }
    return index;
}

} // namespace

SdfSourceTree SdfCompressionBenchmark::makeSyntheticSourceTree(int depth) {
    SdfSourceTree tree;
    tree.rootCube = BoundingCube(glm::vec3(-1.0f), 2.0f);
    tree.rootIndex = buildAnalyticTree(tree, depth, tree.rootCube, nullptr);
    tree.refreshCubes();
    return tree;
}

SdfCompressionBenchmarkResult SdfCompressionBenchmark::runOnSource(
    const SdfSourceTree& source, const SdfCompressionConfig& baseConfig) {
    SdfCompressionBenchmarkResult result;
    result.description =
        "Synthetic smooth analytic SDF, full octree depth 2 (73 nodes), "
        "source cube [-1,1]^3";
    result.sourceNodes = source.nodes.size();
    result.originalBytes = source.nodes.size() * sizeof(SdfSourceNode);
    const SdfCompressionAlgorithm algorithms[] = {
        SdfCompressionAlgorithm::Recursive,
        SdfCompressionAlgorithm::Symbol,
        SdfCompressionAlgorithm::Fourier,
        SdfCompressionAlgorithm::Wavelet,
        SdfCompressionAlgorithm::LowRank,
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
