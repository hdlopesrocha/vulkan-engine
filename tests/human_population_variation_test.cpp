// CPU contract tests for population reference profiles and deterministic
// individual variation (Task 03, Phase F): dataset integrity/validation,
// deterministic copula sampling, marginals/correlations/quantiles, anatomical
// profile mapping/constraints/geometry integration, persistence schema 3 and
// statistical large-sample validation. No Vulkan device/window is used.
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <map>
#include <numeric>
#include <string>
#include <thread>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/character/CharacterAnatomyProfile.hpp"
#include "src/core/character/CharacterAnatomySchema.hpp"
#include "src/core/character/CharacterAnatomyValidation.hpp"
#include "src/core/character/CharacterDefinition.hpp"
#include "src/core/character/CharacterMorphologyProfile.hpp"
#include "src/core/character/CharacterSkeleton.hpp"
#include "src/core/character/CharacterVariationMetadata.hpp"
#include "src/core/character/CorrelatedReferenceSampler.hpp"
#include "src/core/character/DeterministicPrng.hpp"
#include "src/core/character/FatDistribution.hpp"
#include "src/core/character/IndividualVariationGenerator.hpp"
#include "src/core/character/IndividualVariationRequest.hpp"
#include "src/core/character/ReferenceCorrelationMatrix.hpp"
#include "src/core/character/ReferenceDataset.hpp"
#include "src/core/character/ReferenceDatasetLibrary.hpp"
#include "src/core/character/ReferenceParameterCoverage.hpp"
#include "src/core/character/ReferenceTraitDistribution.hpp"
#include "src/core/character/SkinParameters.hpp"
#include "src/core/character/SkeletalMorphology.hpp"
#include "src/core/io/DocumentJson.hpp"
#include "src/core/io/GeoJsonValue.hpp"
#include "src/geometry/character/CharacterAnatomyBuilder.hpp"
#include "src/geometry/character/CharacterPrimitive.hpp"

namespace {

int gChecks = 0;
int gFailures = 0;

void check(bool condition, const std::string& message) {
    ++gChecks;
    if (!condition) {
        ++gFailures;
        if (gFailures <= 100) std::cout << "FAIL: " << message << "\n";
    }
}

geojson::Value parseJson(const std::string& text) {
    geojson::Value value;
    std::string error;
    check(geojson::parse(text, value, error),
          "fixture JSON parses: " + error);
    return value;
}

geojson::Value numberValue(double value) {
    geojson::Value node;
    node.type = geojson::Value::Type::Number;
    node.number = value;
    return node;
}

bool closef(double a, double b, double tolerance) {
    return std::isfinite(a) && std::isfinite(b) &&
           std::abs(a - b) <= tolerance;
}

size_t traitIndex(const std::vector<std::string>& ids, const char* id) {
    for (size_t i = 0; i < ids.size(); ++i)
        if (ids[i] == id) return i;
    return ids.size();
}

double meanOf(const std::vector<double>& values) {
    double sum = 0.0;
    for (double value : values) sum += value;
    return values.empty() ? 0.0 : sum / static_cast<double>(values.size());
}

double stdevOf(const std::vector<double>& values) {
    if (values.size() < 2) return 0.0;
    const double mean = meanOf(values);
    double sum = 0.0;
    for (double value : values) {
        const double d = value - mean;
        sum += d * d;
    }
    return std::sqrt(sum / static_cast<double>(values.size() - 1));
}

std::vector<double> ranksOf(const std::vector<double>& values) {
    const size_t n = values.size();
    std::vector<size_t> order(n);
    std::iota(order.begin(), order.end(), 0);
    std::sort(order.begin(), order.end(), [&](size_t a, size_t b) {
        if (values[a] != values[b]) return values[a] < values[b];
        return a < b;
    });
    std::vector<double> ranks(n, 0.0);
    size_t i = 0;
    while (i < n) {
        size_t j = i + 1;
        while (j < n && values[order[j]] == values[order[i]]) ++j;
        const double average = 0.5 * (static_cast<double>(i + 1) +
                                      static_cast<double>(j));
        for (size_t k = i; k < j; ++k) ranks[order[k]] = average;
        i = j;
    }
    return ranks;
}

double pearson(const std::vector<double>& a, const std::vector<double>& b) {
    const size_t n = a.size();
    if (n < 2 || b.size() != n) return 0.0;
    const double ma = meanOf(a);
    const double mb = meanOf(b);
    double num = 0.0, da = 0.0, db = 0.0;
    for (size_t i = 0; i < n; ++i) {
        const double x = a[i] - ma;
        const double y = b[i] - mb;
        num += x * y;
        da += x * x;
        db += y * y;
    }
    if (da <= 0.0 || db <= 0.0) return 0.0;
    return num / std::sqrt(da * db);
}

double spearman(const std::vector<double>& a, const std::vector<double>& b) {
    return pearson(ranksOf(a), ranksOf(b));
}

double empiricalQuantile(std::vector<double> values, double p) {
    if (values.empty()) return 0.0;
    std::sort(values.begin(), values.end());
    const double position = std::clamp(p, 0.0, 1.0) *
                            static_cast<double>(values.size() - 1);
    const size_t lo = static_cast<size_t>(std::floor(position));
    const size_t hi = static_cast<size_t>(std::ceil(position));
    const double t = position - static_cast<double>(lo);
    return values[lo] * (1.0 - t) + values[hi] * t;
}

const ReferenceParameterCoverage* findCoverage(
    const std::vector<ReferenceParameterCoverage>& coverage,
    const std::string& target) {
    for (const auto& entry : coverage)
        if (entry.targetId == target) return &entry;
    return nullptr;
}

const char* kThreeTraitDataset = R"({
  "schemaVersion": 1,
  "id": "synthetic-three",
  "displayName": "Synthetic three-trait test dataset",
  "version": "0.1.0",
  "description": "Unit-test-only synthetic dataset.",
  "citation": "Synthetic fixture, not population data.",
  "institution": "Unit test",
  "year": 2026,
  "url": "https://example.invalid/synthetic",
  "doi": "",
  "licence": "Test fixture only",
  "licenceUrl": "",
  "retrievalDate": "2027-01-02",
  "units": "m",
  "provenance": "Synthetic test fixture.",
  "conversions": "none",
  "cohort": {
    "description": "Synthetic fixture cohort",
    "sampleSize": 100,
    "sex": "mixed",
    "ageMinYears": 18,
    "ageMaxYears": 60,
    "ageMeanYears": 35,
    "geographicScope": "none",
    "representativeness": "Not a population reference"
  },
  "sourceFiles": [
    {"name": "fixture.csv", "url": "https://example.invalid/fixture.csv",
     "sha256": "0000000000000000000000000000000000000000000000000000000000000000"}
  ],
  "limitations": ["Synthetic fixture only"],
  "traits": [
    {"id": "a", "unit": "m", "definition": "Trait a",
     "distribution": {"type": "normal", "mean": 1.0, "sd": 0.1,
                      "minObserved": 0.7, "maxObserved": 1.3,
                      "sampleSize": 100}},
    {"id": "b", "unit": "m", "definition": "Trait b",
     "distribution": {"type": "bounded", "mean": 2.0, "sd": 0.2,
                      "minObserved": 1.6, "maxObserved": 2.4,
                      "sampleSize": 100}},
    {"id": "c", "unit": "m", "definition": "Trait c",
     "distribution": {"type": "empiricalQuantile", "mean": 3.0, "sd": 0.3,
                      "minObserved": 2.4, "maxObserved": 3.6,
                      "sampleSize": 100,
                      "quantiles": [[0.0, 2.4], [0.5, 3.0], [1.0, 3.6]]}}
  ],
  "correlations": {
    "kind": "pearson",
    "samplingModel": "gaussianCopulaLatent",
    "parameters": ["a", "b", "c"],
    "matrix": [[1.0, 0.5, 0.3], [0.5, 1.0, 0.2], [0.3, 0.2, 1.0]]
  }
})";

void testDatasetIntegrity() {
    ReferenceDatasetLibrary library;
    std::string error;
    check(library.loadBuiltIn(&error),
          "built-in ANSUR II datasets load from assets/anatomy/reference: " +
              error);
    check(library.size() == 2u, "two ANSUR II cohort datasets load");
    const std::vector<std::string> ids = library.datasetIds();
    check(ids.size() == 2u && ids[0] == "ansur2-female" &&
              ids[1] == "ansur2-male",
          "dataset ids are stable and deterministically sorted");
    const ReferenceDataset* male = library.find("ansur2-male");
    const ReferenceDataset* female = library.find("ansur2-female");
    check(male && female, "male and female datasets are findable");
    if (!male || !female) return;

    ReferenceDatasetLibrary library2;
    check(library2.loadBuiltIn(&error), "built-in datasets load repeatedly");
    const ReferenceDataset* male2 = library2.find("ansur2-male");
    check(male2 && male2->canonicalJson() == male->canonicalJson() &&
              male2->contentHashHex() == male->contentHashHex(),
          "dataset loading is deterministic byte-for-byte");
    check(male->validate(&error) && female->validate(&error),
          "both datasets pass full integrity validation: " + error);
    check(male->metadata.id == "ansur2-male" &&
              male->metadata.version == "1.0.0" &&
              male->metadata.year == 2014 &&
              male->metadata.cohortSampleSize == 4082u &&
              male->metadata.cohortSex == "male" &&
              !male->metadata.citation.empty() &&
              !male->metadata.institution.empty() &&
              !male->metadata.licence.empty() &&
              !male->metadata.licenceUrl.empty() &&
              !male->metadata.retrievalDate.empty() &&
              !male->metadata.provenance.empty() &&
              !male->metadata.limitations.empty() &&
              male->metadata.sourceFileSha256.size() == 1u &&
              male->metadata.sourceFileSha256[0].size() == 64u,
          "male dataset metadata has source/citation/cohort/licence/provenance/limitations");
    check(female->metadata.id == "ansur2-female" &&
              female->metadata.cohortSampleSize == 1986u &&
              female->metadata.cohortSex == "female",
          "female dataset metadata has ANSUR II working-database cohort size");
    check(male->traits.size() == 20u &&
              male->correlations.dimension() == 20u &&
              female->traits.size() == 20u &&
              female->correlations.dimension() == 20u,
          "datasets expose 20 SI traits and a 20x20 correlation matrix");
    const ReferenceTraitDistribution* maleStature = male->trait("stature");
    const ReferenceTraitDistribution* femaleStature = female->trait("stature");
    check(maleStature && femaleStature &&
              closef(maleStature->mean, 1.756215, 1e-6) &&
              closef(maleStature->standardDeviation, 0.068551, 1e-6) &&
              closef(femaleStature->mean, 1.628473, 1e-6) &&
              closef(femaleStature->standardDeviation, 0.0642, 1e-6),
          "stored ANSUR II stature summaries match source-derived values");
    const auto correl = [&](const ReferenceDataset& ds, const char* a,
                            const char* b) {
        const size_t ai = traitIndex(ds.correlations.parameterIds, a);
        const size_t bi = traitIndex(ds.correlations.parameterIds, b);
        return ai < ds.correlations.dimension() &&
                       bi < ds.correlations.dimension()
                   ? ds.correlations.at(ai, bi)
                   : 0.0;
    };
    check(closef(correl(*male, "stature", "shoulderElbowLength"), 0.81688, 1e-5) &&
              closef(correl(*male, "waistBreadth", "waistDepth"), 0.867389, 1e-5) &&
              closef(correl(*female, "chestBreadth", "chestDepth"), 0.660897, 1e-5),
          "stored ANSUR II correlations match source-derived values");
    check(correl(*male, "stature", "tibialHeight") > 0.8 &&
              correl(*male, "biacromialBreadth", "bicristalBreadth") > 0.4 &&
              correl(*male, "stature", "bmiKgM2") < 0.1,
          "source correlations capture stature-limb/breadth coupling and weak BMI-stature coupling");
    bool hasNormal = false, hasBounded = false, hasEmpirical = false;
    for (const ReferenceTraitDistribution& trait : male->traits) {
        check(!trait.id.empty() && !trait.unit.empty() &&
                  !trait.definition.empty() && trait.sampleSize == 4082u &&
                  std::isfinite(trait.mean) && trait.standardDeviation > 0.0 &&
                  trait.minObserved < trait.maxObserved &&
                  trait.minObserved <= trait.mean &&
                  trait.mean <= trait.maxObserved,
              "trait summary metadata valid: " + trait.id);
        if (trait.type == ReferenceDistributionType::Normal) hasNormal = true;
        if (trait.type == ReferenceDistributionType::Bounded) hasBounded = true;
        if (trait.type == ReferenceDistributionType::EmpiricalQuantile)
            hasEmpirical = true;
        if (trait.type == ReferenceDistributionType::EmpiricalQuantile) {
            check(trait.quantiles.size() >= 2u &&
                      trait.quantiles.front().first == 0.0 &&
                      trait.quantiles.back().first == 1.0,
                  "empirical quantile table spans 0..1: " + trait.id);
            bool monotonic = true;
            for (size_t i = 1; i < trait.quantiles.size(); ++i) {
                if (!(trait.quantiles[i].first > trait.quantiles[i - 1].first) ||
                    trait.quantiles[i].second < trait.quantiles[i - 1].second)
                    monotonic = false;
            }
            check(monotonic, "empirical quantiles are monotonic: " + trait.id);
        }
    }
    check(hasNormal && hasBounded && hasEmpirical,
          "initial datasets exercise normal, bounded and empirical-quantile distributions");

    // Partial/incomplete dataset is valid: missing traits are simply absent
    // (coverage reports fallback/unsupported for missing targets).
    geojson::Value partialJson = parseJson(kThreeTraitDataset);
    ReferenceDataset partial;
    check(partial.fromJson(partialJson, &error),
          "three-trait partial fixture validates: " + error);
    check(partial.validate(&error) && partial.traits.size() == 3u &&
              partial.trait("stature") == nullptr,
          "partial dataset lacks stature without fabricating it");
    IndividualVariationGenerator partialGenerator(&partial);
    check(partialGenerator.valid(),
          "generator works with incomplete dataset: " + partialGenerator.error());
    IndividualVariationRequest partialRequest;
    partialRequest.referenceDatasetId = "synthetic-three";
    partialRequest.seed = 12345ull;
    partialRequest.statureMeters = 1.74f;
    CharacterAnatomyProfile partialProfile;
    check(partialGenerator.generate(partialRequest, partialProfile, &error),
          "partial dataset generation falls back without missing traits: " +
              error);
    check(partialProfile.validate(&error) &&
              closef(partialProfile.proportions.height, 1.74, 1e-5) &&
              partialProfile.skeletal.robusticity == 1.0f &&
              partialProfile.skeletal.cranialWidthScale == 1.0f &&
              partialProfile.variation.referenceDatasetId == "synthetic-three",
          "partial dataset maps available traits/falls back deterministically");

    // Unsupported dataset schema version is rejected.
    geojson::Value futureDataset = parseJson(kThreeTraitDataset);
    documentJsonSetMember(futureDataset, "schemaVersion", numberValue(2.0));
    ReferenceDataset futureParsed;
    check(!futureParsed.fromJson(futureDataset, &error) && !error.empty(),
          "unsupported reference dataset schemaVersion rejected");

    // Invalid distributions.
    auto expectDatasetReject = [&](const geojson::Value& doc,
                                   const std::string& what) {
        ReferenceDataset parsed;
        std::string err;
        check(!parsed.fromJson(doc, &err) && !err.empty(),
              "invalid dataset rejected: " + what);
    };
    geojson::Value bad = parseJson(kThreeTraitDataset);
    geojson::Value* traits = documentJsonMutableMember(bad, "traits");
    geojson::Value* dist = documentJsonMutableMember(traits->array[0], "distribution");
    documentJsonSetMember(*dist, "sd", [&]() {
        geojson::Value v;
        v.type = geojson::Value::Type::Number;
        v.number = 0.0;
        return v;
    }());
    expectDatasetReject(bad, "zero standard deviation");

    bad = parseJson(kThreeTraitDataset);
    traits = documentJsonMutableMember(bad, "traits");
    dist = documentJsonMutableMember(traits->array[0], "distribution");
    documentJsonSetMember(*dist, "mean", [&]() {
        geojson::Value v;
        v.type = geojson::Value::Type::Number;
        v.number = 5.0;
        return v;
    }());
    expectDatasetReject(bad, "mean outside observed range");

    bad = parseJson(kThreeTraitDataset);
    traits = documentJsonMutableMember(bad, "traits");
    documentJsonSetMember(traits->array[0], "id", [&]() {
        geojson::Value v;
        v.type = geojson::Value::Type::String;
        v.string = "";
        return v;
    }());
    expectDatasetReject(bad, "empty trait id");

    bad = parseJson(kThreeTraitDataset);
    traits = documentJsonMutableMember(bad, "traits");
    dist = documentJsonMutableMember(traits->array[2], "distribution");
    geojson::Value* quantiles = documentJsonMutableMember(*dist, "quantiles");
    quantiles->array[1].array[1].number = 3.5;  // > next value 3.6 okay
    quantiles->array[2].array[1].number = 2.9;  // non-monotone
    expectDatasetReject(bad, "non-monotone empirical quantiles");

    bad = parseJson(kThreeTraitDataset);
    traits = documentJsonMutableMember(bad, "traits");
    dist = documentJsonMutableMember(traits->array[1], "distribution");
    documentJsonSetMember(*dist, "type", [&]() {
        geojson::Value v;
        v.type = geojson::Value::Type::String;
        v.string = "studentT";
        return v;
    }());
    expectDatasetReject(bad, "unknown distribution type");

    // Correlations: dimensions, symmetry, diagonal, finite, PSD, unknown ids.
    bad = parseJson(kThreeTraitDataset);
    geojson::Value* corr = documentJsonMutableMember(bad, "correlations");
    geojson::Value* matrix = documentJsonMutableMember(*corr, "matrix");
    matrix->array[0].array[1].number = 0.6;  // asymmetric vs [1][0]=0.5
    expectDatasetReject(bad, "asymmetric correlation matrix");

    bad = parseJson(kThreeTraitDataset);
    corr = documentJsonMutableMember(bad, "correlations");
    matrix = documentJsonMutableMember(*corr, "matrix");
    matrix->array[0].array[0].number = 0.9;
    expectDatasetReject(bad, "non-unit diagonal");

    bad = parseJson(kThreeTraitDataset);
    corr = documentJsonMutableMember(bad, "correlations");
    matrix = documentJsonMutableMember(*corr, "matrix");
    matrix->array[0].array[1].number = 0.9;
    matrix->array[1].array[0].number = 0.9;
    matrix->array[0].array[2].number = 0.9;
    matrix->array[2].array[0].number = 0.9;
    matrix->array[1].array[2].number = -0.9;
    matrix->array[2].array[1].number = -0.9;
    expectDatasetReject(bad, "non-PSD correlation matrix");

    bad = parseJson(kThreeTraitDataset);
    corr = documentJsonMutableMember(bad, "correlations");
    matrix = documentJsonMutableMember(*corr, "matrix");
    matrix->array.pop_back();
    expectDatasetReject(bad, "dimension mismatch");

    bad = parseJson(kThreeTraitDataset);
    corr = documentJsonMutableMember(bad, "correlations");
    geojson::Value* parameters = documentJsonMutableMember(*corr, "parameters");
    parameters->array[2].string = "unsupportedParameter";
    expectDatasetReject(bad, "correlation parameter not present in traits");

    // Direct matrix validation rejects missing/non-finite/singular errors.
    ReferenceCorrelationMatrix direct;
    direct.parameterIds = {"x", "y"};
    direct.values = {1.0, 0.2, 0.2, 1.0};
    check(direct.validate(&error), "two-variable correlation matrix validates");
    direct.values = {1.0, 0.2, 0.3, 1.0};
    check(!direct.validate(&error), "asymmetric two-variable matrix rejected");
    ReferenceCorrelationMatrix nonFinite;
    nonFinite.parameterIds = {"x", "y"};
    nonFinite.values = {1.0, 0.2, 0.2, 1.0};
    nonFinite.values[1] = std::nan("");
    check(!nonFinite.validate(&error), "non-finite correlation matrix rejected");

    // Explicit distribution model validation and quantile function.
    ReferenceTraitDistribution normality;
    normality.id = "t";
    normality.unit = "m";
    normality.definition = "test";
    normality.type = ReferenceDistributionType::Normal;
    normality.mean = 1.0;
    normality.standardDeviation = 0.1;
    normality.minObserved = 0.7;
    normality.maxObserved = 1.3;
    normality.sampleSize = 10;
    check(normality.validate(&error), "valid normal distribution");
    check(std::abs(normality.quantile(0.5) - 1.0) < 1e-9 &&
              normality.quantile(0.975) > normality.quantile(0.025),
          "normal quantile function is symmetric/monotone");
    ReferenceTraitDistribution bounded = normality;
    bounded.type = ReferenceDistributionType::Bounded;
    for (double p : {0.0, 0.1, 0.5, 0.9, 1.0}) {
        const double q = bounded.quantile(p);
        check(q >= bounded.minObserved - 1e-9 &&
                  q <= bounded.maxObserved + 1e-9,
              "bounded quantile stays inside support");
    }
    ReferenceTraitDistribution empirical = normality;
    empirical.type = ReferenceDistributionType::EmpiricalQuantile;
    empirical.minObserved = 0.5;
    empirical.maxObserved = 1.5;
    empirical.quantiles = {{0.0, 0.5}, {0.25, 0.8}, {0.75, 1.2}, {1.0, 1.5}};
    check(empirical.validate(&error), "valid empirical quantile distribution");
    check(std::abs(empirical.quantile(0.0) - 0.5) < 1e-12 &&
              std::abs(empirical.quantile(0.25) - 0.8) < 1e-12 &&
              std::abs(empirical.quantile(0.5) - 1.0) < 1e-12 &&
              std::abs(empirical.quantile(1.0) - 1.5) < 1e-12,
          "empirical quantile interpolates stored probabilities exactly");
    empirical.quantiles = {{0.1, 0.5}, {1.0, 1.5}};
    check(!empirical.validate(&error),
          "empirical distribution missing p=0 rejected");
    empirical.quantiles = {{0.0, 1.5}, {1.0, 0.5}};
    check(!empirical.validate(&error),
          "non-monotone empirical distribution rejected");

    // Coverage distinguishes measured/derived/fallback/unsupported.
    const auto coverage = IndividualVariationGenerator::parameterCoverage();
    const auto* height = findCoverage(coverage, "proportions.height");
    const auto* cranial = findCoverage(coverage, "skeletal.cranialWidthScale");
    const auto* fallback = findCoverage(coverage, "skeletal.brainVolumeScale");
    const auto* skin = findCoverage(coverage, "skin.melanin");
    check(height && height->status == ReferenceCoverageStatus::Measured &&
              cranial && cranial->status == ReferenceCoverageStatus::Derived &&
              fallback && fallback->status == ReferenceCoverageStatus::Fallback &&
              skin && skin->status == ReferenceCoverageStatus::Unsupported,
          "parameter coverage reports measured/derived/fallback/unsupported");
    check(skin && skin->sourceTraits.empty(),
          "unsupported skin parameter fabricates no source trait");
}

void testPrngAndSamplingDeterminism() {
    DeterministicPrng a(123456789ull);
    DeterministicPrng b(123456789ull);
    DeterministicPrng c(123456790ull);
    bool same = true, differed = false;
    std::vector<double> seqA, seqB, seqC;
    for (int i = 0; i < 32; ++i) {
        const double ua = a.nextUniform();
        const double ub = b.nextUniform();
        const double uc = c.nextUniform();
        seqA.push_back(ua);
        seqB.push_back(ub);
        seqC.push_back(uc);
        if (ua != ub) same = false;
        if (ua != uc) differed = true;
        check(ua > 0.0 && ua < 1.0, "uniform draw strictly inside (0,1)");
    }
    check(same && differed, "PRNG same seed identical, different seed varies");
    check(DeterministicPrng::mixSeed(42ull, 0u) ==
              DeterministicPrng::mixSeed(42ull, 0u) &&
              DeterministicPrng::mixSeed(42ull, 0u) !=
                  DeterministicPrng::mixSeed(42ull, 1u),
          "PRNG seed mixing is deterministic and substream-separated");

    ReferenceDatasetLibrary library;
    std::string error;
    check(library.loadBuiltIn(&error), "library loads for sampling tests");
    const ReferenceDataset* male = library.find("ansur2-male");
    const ReferenceDataset* female = library.find("ansur2-female");
    if (!male || !female) return;
    CorrelatedReferenceSampler sampler(*male);
    check(sampler.valid(), "male correlated sampler validates: " +
                               sampler.error());
    if (!sampler.valid()) return;
    check(sampler.traitCount() == 20u &&
              std::is_sorted(sampler.traitIds().begin(),
                             sampler.traitIds().end()),
          "sampler trait order is lexicographic/independent of file order");

    std::vector<double> first, second, third, fourth;
    check(sampler.sample(987654321ull, 1.0, first, &error) &&
              sampler.sample(987654321ull, 1.0, second, &error) &&
              sampler.sample(987654322ull, 1.0, third, &error) &&
              sampler.sample(987654321ull, 0.5, fourth, &error),
          "sampling calls succeed: " + error);
    check(first.size() == 20u && first == second,
          "same seed/dataset/intensity produces identical trait vector");
    check(first != third, "different seed produces a different trait vector");
    for (double value : first)
        check(std::isfinite(value), "sample values are finite");
    bool boundedOk = true;
    for (size_t i = 0; i < sampler.traitIds().size(); ++i) {
        const ReferenceTraitDistribution* trait =
            male->trait(sampler.traitIds()[i]);
        if (trait && trait->type != ReferenceDistributionType::Normal) {
            if (first[i] < trait->minObserved - 1e-9 ||
                first[i] > trait->maxObserved + 1e-9)
                boundedOk = false;
        }
    }
    check(boundedOk, "bounded/empirical samples stay inside observed support");

    // Reordered JSON traits/correlation yield identical sampled values
    // (sorted trait order + Cholesky factor are order-independent).
    ReferenceDataset reordered = *male;
    std::reverse(reordered.traits.begin(), reordered.traits.end());
    const size_t n = reordered.correlations.dimension();
    ReferenceCorrelationMatrix oldMatrix = reordered.correlations;
    std::reverse(reordered.correlations.parameterIds.begin(),
                 reordered.correlations.parameterIds.end());
    for (size_t r = 0; r < n; ++r)
        for (size_t col = 0; col < n; ++col)
            reordered.correlations.values[r * n + col] =
                oldMatrix.at(n - 1 - r, n - 1 - col);
    check(reordered.validate(&error),
          "reordered equivalent dataset validates: " + error);
    CorrelatedReferenceSampler reorderedSampler(reordered);
    check(reorderedSampler.valid(),
          "reordered sampler validates: " + reorderedSampler.error());
    std::vector<double> reorderedSample;
    check(reorderedSampler.sample(987654321ull, 1.0, reorderedSample, &error),
          "reordered sampler sample succeeds");
    check(reorderedSample == first,
          "sampling is independent of trait/correlation input iteration order");

    // Concurrent callers with request-owned PRNGs do not interfere.
    std::array<std::vector<double>, 4> threadSamples;
    std::array<bool, 4> threadOk{};
    std::vector<std::thread> threads;
    for (size_t t = 0; t < 4; ++t) {
        threads.emplace_back([&, t]() {
            threadOk[t] =
                sampler.sample(987654321ull, 1.0, threadSamples[t], nullptr);
        });
    }
    for (std::thread& thread : threads) thread.join();
    bool allThreads = true;
    for (size_t t = 0; t < 4; ++t)
        if (!threadOk[t] || threadSamples[t] != first) allThreads = false;
    check(allThreads, "concurrent sampling is deterministic and shared-state free");

    // Global C stdlib RNG state cannot affect sampling.
    std::srand(111u);
    std::vector<double> globalA, globalB;
    check(sampler.sample(4242ull, 1.0, globalA, &error), "seed 4242 sample A");
    std::srand(999999u);
    check(sampler.sample(4242ull, 1.0, globalB, &error), "seed 4242 sample B");
    check(globalA == globalB,
          "sampling is independent of global RNG state");

    // Conditioning and intensity semantics.
    std::vector<double> fixedA, fixedB;
    std::vector<std::pair<std::string, double>> fixed = {
        {"stature", 1.88}, {"bmiKgM2", 24.0}};
    check(sampler.sampleConditioned(55ull, 1.0, fixed, fixedA, &error),
          "conditioned sampling succeeds: " + error);
    const size_t statureIdx = traitIndex(sampler.traitIds(), "stature");
    const size_t bmiIdx = traitIndex(sampler.traitIds(), "bmiKgM2");
    check(statureIdx < fixedA.size() && bmiIdx < fixedA.size() &&
              closef(fixedA[statureIdx], 1.88, 1e-12) &&
              closef(fixedA[bmiIdx], 24.0, 1e-12),
          "conditioned stature/BMI values are exact");
    std::vector<std::pair<std::string, double>> impossible = {
        {"bmiKgM2", 1.0}};
    std::string condError;
    check(!sampler.sampleConditioned(55ull, 1.0, impossible, fixedB,
                                     &condError) &&
              !condError.empty(),
          "out-of-support conditioned value rejected with error");

    std::vector<double> half;
    check(sampler.sample(987654321ull, 0.5, half, &error),
          "half-intensity sample succeeds");
    bool closeToMean = true;
    for (size_t i = 0; i < half.size(); ++i) {
        const ReferenceTraitDistribution* trait =
            male->trait(sampler.traitIds()[i]);
        if (trait && trait->type == ReferenceDistributionType::Normal) {
            const double delta1 = std::abs(first[i] - trait->mean) /
                                  trait->standardDeviation;
            const double delta2 = std::abs(half[i] - trait->mean) /
                                  trait->standardDeviation;
            if (delta2 > delta1 + 1e-4) closeToMean = false;
        }
    }
    check(closeToMean, "variation intensity scales latent deviations inward");
    std::vector<double> collapsed;
    check(sampler.sample(777ull, 0.0, collapsed, &error),
          "zero-intensity sample succeeds");
    bool collapsedToCenter = true;
    for (size_t i = 0; i < collapsed.size(); ++i) {
        const ReferenceTraitDistribution* trait =
            male->trait(sampler.traitIds()[i]);
        if (!trait) continue;
        const double expected = trait->type == ReferenceDistributionType::Normal
                                    ? trait->mean
                                    : trait->quantile(0.5);
        if (!closef(collapsed[i], expected, 1e-9)) collapsedToCenter = false;
    }
    check(collapsedToCenter,
          "intensity 0 collapses each marginal to mean/median");

    // Female dataset sampler also validates.
    CorrelatedReferenceSampler femaleSampler(*female);
    check(femaleSampler.valid(), "female sampler validates: " +
                                     femaleSampler.error());
    std::vector<double> femaleSample;
    check(femaleSampler.sample(987654321ull, 1.0, femaleSample, &error),
          "female sample succeeds");
    check(femaleSample != first, "cohort datasets differ statistically");
}

void testStatisticalLargeSample() {
    ReferenceDatasetLibrary library;
    std::string error;
    check(library.loadBuiltIn(&error), "library loads for statistics");
    const ReferenceDataset* male = library.find("ansur2-male");
    if (!male) return;
    CorrelatedReferenceSampler sampler(*male);
    if (!sampler.valid()) {
        check(false, "sampler valid for statistics: " + sampler.error());
        return;
    }
    constexpr size_t kSamples = 20000u;
    const size_t n = sampler.traitCount();
    std::vector<std::vector<double>> samples(n);
    for (size_t t = 0; t < n; ++t) samples[t].reserve(kSamples);
    const auto samplingStart = std::chrono::steady_clock::now();
    for (size_t s = 0; s < kSamples; ++s) {
        const uint64_t seed =
            DeterministicPrng::mixSeed(20270102ull, static_cast<uint64_t>(s));
        std::vector<double> values;
        if (!sampler.sample(seed, 1.0, values, &error)) {
            check(false, "large-sample draw succeeds: " + error);
            return;
        }
        for (size_t t = 0; t < n; ++t) samples[t].push_back(values[t]);
    }
    const double samplingMs =
        std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - samplingStart)
            .count();
    std::cout << "PERF sampler_20000_draws_ms=" << samplingMs << "\n";
    bool meansOk = true, sdsOk = true, quantilesOk = true;
    bool supportOk = true;
    double worstMeanSigma = 0.0, worstSdRel = 0.0;
    for (size_t t = 0; t < n; ++t) {
        const ReferenceTraitDistribution* trait =
            male->trait(sampler.traitIds()[t]);
        const std::vector<double>& values = samples[t];
        const double mean = meanOf(values);
        const double sd = stdevOf(values);
        const double se = trait->standardDeviation /
                          std::sqrt(static_cast<double>(kSamples));
        const double meanTolerance = 6.0 * se + 0.005 * trait->standardDeviation;
        const double sdTolerance = 0.10 * trait->standardDeviation;
        worstMeanSigma =
            std::max(worstMeanSigma, std::abs(mean - trait->mean) / se);
        worstSdRel = std::max(
            worstSdRel,
            std::abs(sd - trait->standardDeviation) / trait->standardDeviation);
        if (!closef(mean, trait->mean, meanTolerance)) meansOk = false;
        if (!closef(sd, trait->standardDeviation, sdTolerance)) sdsOk = false;
        // Median + 5/95 quantile checks (interpolated empirical quantiles are
        // piecewise linear in the probability grid, so tail tolerance is
        // expressed as a fraction of the source interquartile spread).
        const double sourceIqr = trait->quantile(0.75) - trait->quantile(0.25);
        const double quantileTolerance = 0.12 * sourceIqr +
                                         4.0 * trait->standardDeviation /
                                             std::sqrt(static_cast<double>(kSamples));
        for (double p : {0.05, 0.5, 0.95}) {
            const double sourceQ = trait->quantile(p);
            const double sampleQ = empiricalQuantile(values, p);
            if (!closef(sampleQ, sourceQ, quantileTolerance)) quantilesOk = false;
        }
        if (trait->type != ReferenceDistributionType::Normal) {
            for (double value : values) {
                if (value < trait->minObserved - 1e-9 ||
                    value > trait->maxObserved + 1e-9)
                    supportOk = false;
            }
        }
    }
    std::cout << "STATS worst mean z=" << worstMeanSigma
              << " worst sd rel=" << worstSdRel << "\n";
    check(meansOk, "large-sample means match source within documented 6-sigma tolerance");
    check(sdsOk, "large-sample SDs match source within 10% tolerance");
    check(quantilesOk, "large-sample 5/50/95 quantiles match source quantile functions");
    check(supportOk, "large-sample bounded/empirical marginals stay in support");

    // Correlations: normal/bounded traits carry the stored latent Pearson
    // correlation; empirical marginals preserve rank correlation
    // 6/pi*asin(rho/2) under the Gaussian copula.
    int checkedPearsonPairs = 0;
    int checkedRankPairs = 0;
    double worstPearson = 0.0, worstRank = 0.0;
    for (size_t i = 0; i < n; ++i) {
        const ReferenceTraitDistribution* a = male->trait(sampler.traitIds()[i]);
        for (size_t j = i + 1; j < n; ++j) {
            const ReferenceTraitDistribution* b =
                male->trait(sampler.traitIds()[j]);
            const size_t ai = traitIndex(male->correlations.parameterIds,
                                         a->id.c_str());
            const size_t bi = traitIndex(male->correlations.parameterIds,
                                         b->id.c_str());
            if (ai >= n || bi >= n) continue;
            const double rho = male->correlations.at(ai, bi);
            const double expectedRank =
                6.0 / 3.14159265358979323846 * std::asin(rho / 2.0);
            const double observedRank = spearman(samples[i], samples[j]);
            worstRank = std::max(worstRank, std::abs(observedRank - expectedRank));
            if (std::abs(observedRank - expectedRank) > 0.04) {
                std::cout << "RANK FAIL " << a->id << "/" << b->id
                          << " rho=" << rho << " expected=" << expectedRank
                          << " observed=" << observedRank << "\n";
            }
            ++checkedRankPairs;
            if (a->type != ReferenceDistributionType::EmpiricalQuantile &&
                b->type != ReferenceDistributionType::EmpiricalQuantile) {
                const double observedPearson = pearson(samples[i], samples[j]);
                worstPearson =
                    std::max(worstPearson, std::abs(observedPearson - rho));
                if (std::abs(observedPearson - rho) > 0.04) {
                    std::cout << "PEARSON FAIL " << a->id << "/" << b->id
                              << " rho=" << rho
                              << " observed=" << observedPearson << "\n";
                }
                ++checkedPearsonPairs;
            }
        }
    }
    std::cout << "STATS worst rank err=" << worstRank
              << " worst pearson err=" << worstPearson << "\n";
    check(checkedPearsonPairs >= 60,
          "large-sample correlation check covered normal/bounded pairs");
    check(checkedRankPairs == static_cast<int>(n * (n - 1) / 2),
          "large-sample rank correlation check covered all trait pairs");
    check(worstPearson <= 0.04,
          "normal/bounded trait Pearson correlations match stored matrix");
    check(worstRank <= 0.04,
          "Gaussian-copula rank correlations follow 6/pi asin(rho/2)");

    // Repeat with female dataset fixed seed (marginals/correlations check).
    const ReferenceDataset* female = library.find("ansur2-female");
    if (female) {
        CorrelatedReferenceSampler fs(*female);
        check(fs.valid(), "female sampler valid");
        std::vector<std::vector<double>> fsamples(fs.traitCount());
        for (size_t t = 0; t < fs.traitCount(); ++t)
            fsamples[t].reserve(5000u);
        for (size_t s = 0; s < 5000u; ++s) {
            std::vector<double> values;
            if (!fs.sample(DeterministicPrng::mixSeed(99887766ull, s), 1.0,
                           values, &error)) {
                check(false, "female sample succeeds");
                break;
            }
            for (size_t t = 0; t < fs.traitCount(); ++t)
                fsamples[t].push_back(values[t]);
        }
        bool femaleMeansOk = true;
        for (size_t t = 0; t < fs.traitCount(); ++t) {
            const ReferenceTraitDistribution* trait =
                female->trait(fs.traitIds()[t]);
            const double mean = meanOf(fsamples[t]);
            const double se = trait->standardDeviation /
                              std::sqrt(5000.0);
            if (!closef(mean, trait->mean,
                        6.0 * se + 0.005 * trait->standardDeviation))
                femaleMeansOk = false;
        }
        check(femaleMeansOk,
              "female dataset large-sample means match stored marginals");
    }
}

void checkPrimitivesFinite(const std::vector<CharacterPrimitive>& primitives,
                           const std::string& label) {
    check(!primitives.empty(), "generated geometry non-empty: " + label);
    bool finite = true;
    for (const CharacterPrimitive& p : primitives) {
        if (!std::isfinite(p.center.x) || !std::isfinite(p.center.y) ||
            !std::isfinite(p.center.z) || !std::isfinite(p.radii.x) ||
            !std::isfinite(p.radii.y) || !std::isfinite(p.radii.z))
            finite = false;
        for (const CharacterSweepSample& sample : p.sweep) {
            if (!std::isfinite(sample.position.x) ||
                !std::isfinite(sample.position.y) ||
                !std::isfinite(sample.position.z) ||
                !std::isfinite(sample.radii.x) ||
                !std::isfinite(sample.radii.y))
                finite = false;
        }
    }
    check(finite, "generated geometry finite: " + label);
}

void testGeneratorIntegration() {
    ReferenceDatasetLibrary library;
    std::string error;
    check(library.loadBuiltIn(&error), "library loads for generator tests");
    const ReferenceDataset* male = library.find("ansur2-male");
    const ReferenceDataset* female = library.find("ansur2-female");
    if (!male || !female) return;
    IndividualVariationGenerator maleGenerator(male);
    IndividualVariationGenerator femaleGenerator(female);
    check(maleGenerator.valid() && femaleGenerator.valid(),
          "generators valid for both datasets");

    IndividualVariationRequest request;
    request.referenceDatasetId = "ansur2-male";
    request.seed = 20270102ull;
    request.variationIntensity = 1.0f;
    CharacterAnatomyProfile generated;
    check(maleGenerator.generate(request, generated, &error),
          "generate male profile succeeds: " + error);
    check(generated.schemaVersion == CharacterAnatomySchema::kCurrentVersion,
          "generated profile uses current schema 5");
    check(generated.variation.generated &&
              generated.variation.algorithmId ==
                  IndividualVariationGenerator::kAlgorithmId &&
              generated.variation.algorithmVersion ==
                  IndividualVariationGenerator::kAlgorithmVersion &&
              generated.variation.referenceDatasetId == "ansur2-male" &&
              generated.variation.referenceDatasetVersion == "1.0.0" &&
              generated.variation.referenceDatasetHash ==
                  male->contentHashHex() &&
              generated.variation.seed == 20270102ull &&
              generated.variation.variationIntensity == 1.0f &&
              !generated.variation.hasAgeOverride &&
              !generated.variation.hasStatureOverride &&
              !generated.variation.hasBodyCompositionOverride,
          "generated metadata records algorithm/dataset/seed/intensity");
    check(generated.validate(&error),
          "generated profile validates: " + error);
    check(CharacterAnatomyValidation::validateProfile(generated, &error),
          "existing anatomy validation accepts generated profile: " + error);
    check(generated.proportions.armLengthScale == 1.0f &&
              generated.proportions.legLengthScale == 1.0f &&
              generated.proportions.upperArmScale == 1.0f &&
              generated.proportions.forearmScale == 1.0f &&
              generated.proportions.thighScale == 1.0f &&
              generated.proportions.calfScale == 1.0f,
          "generated BodyProportions limb scales stay neutral (no double limb scaling)");
    const CharacterAnatomyProfile defaults =
        CharacterAnatomyProfile::defaultHuman();
    bool skinUnchanged = true;
    for (size_t r = 0; r < kCharacterRegionCount; ++r) {
        const SkinRegionModifiers& a = generated.skin.region[r];
        const SkinRegionModifiers& b = defaults.skin.region[r];
        if (a.elasticity != b.elasticity || a.melanin != b.melanin ||
            a.roughness != b.roughness || a.thickness != b.thickness ||
            a.freckle != b.freckle)
            skinUnchanged = false;
    }
    check(skinUnchanged && generated.skin.melanin == defaults.skin.melanin &&
              generated.skin.roughness == defaults.skin.roughness &&
              generated.skin.elasticity == defaults.skin.elasticity,
          "ANSUR II has no skin data; generated skin stays at existing defaults");
    check(generated.morphology.valid() &&
              generated.morphology.torsoVolume ==
                  defaults.morphology.torsoVolume &&
              generated.morphology.limbVolume ==
                  defaults.morphology.limbVolume &&
              generated.morphology.facialSoftness ==
                  defaults.morphology.facialSoftness,
          "morphology fallback parameters keep distinct neutral defaults");
    check(generated.skeletal.variationSeed != 0u &&
              generated.dental.variationSeed != 0u,
          "seed populates existing deterministic variationSeed fields");

    // Geometry/validation paths accept generated profiles; skeleton is
    // constructible. Build full geometry for a small deterministic subset.
    const CharacterSkeleton skeleton(generated.skeletal,
                                     generated.proportions.height);
    check(skeleton.boneCount() == kCharacterBoneCount,
          "generated skeleton has 237 bones");
    std::vector<CharacterPrimitive> primitives =
        CharacterAnatomyBuilder::buildAll(skeleton, generated);
    checkPrimitivesFinite(primitives, "generated male profile");
    CharacterAnatomyProfile femaleGenerated;
    IndividualVariationRequest femaleRequest;
    femaleRequest.referenceDatasetId = "ansur2-female";
    femaleRequest.seed = 777001ull;
    check(femaleGenerator.generate(femaleRequest, femaleGenerated, &error),
          "generate female profile succeeds: " + error);
    const CharacterSkeleton femaleSkeleton(femaleGenerated.skeletal,
                                           femaleGenerated.proportions.height);
    std::vector<CharacterPrimitive> femalePrimitives =
        CharacterAnatomyBuilder::buildAll(femaleSkeleton, femaleGenerated);
    checkPrimitivesFinite(femalePrimitives, "generated female profile");
    // Effective pose must not double-scale limbs via BodyProportions: neutral
    // proportions scales produce zero limb offsets even when skeletal scales
    // differ from 1.
    SkeletonPose basePose;
    const SkeletonPose pose = CharacterAnatomyBuilder::effectivePose(
        skeleton, generated, basePose, 0.0f);
    check(glm::length(pose.localOffsets[static_cast<size_t>(
              CharacterBoneId::LeftElbow)]) < 1e-5f &&
              glm::length(pose.localOffsets[static_cast<size_t>(
                  CharacterBoneId::LeftKnee)]) < 1e-5f,
          "generated profile limb offsets come only from skeleton warp, not "
          "BodyProportions double scaling");

    // Performance measurement for authoring-time generation (not a timing
    // assertion; host-dependent value printed for the report).
    const auto generationStart = std::chrono::steady_clock::now();
    uint32_t generatedCount = 0u;
    for (uint64_t seed = 0; seed < 64u; ++seed) {
        IndividualVariationRequest perfReq;
        perfReq.referenceDatasetId = "ansur2-male";
        perfReq.seed = seed + 9000u;
        CharacterAnatomyProfile perfProfile;
        if (maleGenerator.generate(perfReq, perfProfile, &error))
            ++generatedCount;
    }
    const double generationMs =
        std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - generationStart)
            .count();
    std::cout << "PERF generator_64_profiles_ms=" << generationMs << "\n";
    check(generatedCount == 64u,
          "64-profile performance batch generated valid profiles");

    // Multiple seeds vary, all validate/construct; test female dataset too.
    std::vector<uint64_t> hashes;
    for (uint64_t seed = 1; seed <= 8; ++seed) {
        float intensity = (seed % 3u == 0u) ? 0.5f : 1.0f;
        const ReferenceDataset* ds = (seed % 2u == 0u) ? female : male;
        IndividualVariationGenerator generator(ds);
        IndividualVariationRequest r;
        r.referenceDatasetId = ds->metadata.id;
        r.seed = seed * 1234567ull;
        r.variationIntensity = intensity;
        CharacterAnatomyProfile profile;
        check(generator.generate(r, profile, &error),
              "generated sample validates: " + error);
        check(profile.validate(&error), "generated sample profile valid");
        CharacterSkeleton sk(profile.skeletal, profile.proportions.height);
        check(sk.boneCount() == kCharacterBoneCount,
              "generated sample skeleton constructible");
        const CharacterSkeleton* skPtr = &sk;
        (void)skPtr;
        hashes.push_back(profile.contentHash());
    }
    std::sort(hashes.begin(), hashes.end());
    hashes.erase(std::unique(hashes.begin(), hashes.end()), hashes.end());
    check(hashes.size() == 8u, "different seeds produce different profiles");

    // Constraints/options metadata + exact values.
    IndividualVariationRequest constrained;
    constrained.referenceDatasetId = "ansur2-female";
    constrained.seed = 42424242ull;
    constrained.variationIntensity = 0.75f;
    constrained.ageYears = 47.0f;
    constrained.statureMeters = 1.66f;
    constrained.bodyMassIndex = 23.0f;
    constrained.overrides["skeletal.cranialWidthScale"] = 1.04f;
    constrained.overrides["skin.melanin"] = 0.62f;
    constrained.overrides["fat.overallBodyFat"] = 0.25f;
    CharacterAnatomyProfile constrainedProfile;
    check(femaleGenerator.generate(constrained, constrainedProfile, &error),
          "constrained/overridden generation succeeds: " + error);
    check(constrainedProfile.validate(&error) &&
              closef(constrainedProfile.proportions.height, 1.66, 1e-5) &&
              closef(constrainedProfile.skeletal.ageYears, 47.0, 1e-5) &&
              closef(constrainedProfile.skeletal.cranialWidthScale, 1.04, 1e-5) &&
              closef(constrainedProfile.skin.melanin, 0.62, 1e-5) &&
              closef(constrainedProfile.fat.overallBodyFat, 0.25, 1e-5),
          "explicit constraints/overrides are applied exactly and validate");
    check(constrainedProfile.variation.hasAgeOverride &&
              constrainedProfile.variation.ageYears == 47.0f &&
              constrainedProfile.variation.hasStatureOverride &&
              constrainedProfile.variation.statureMeters == 1.66f &&
              constrainedProfile.variation.hasBodyCompositionOverride &&
              constrainedProfile.variation.bodyMassIndex == 23.0f &&
              constrainedProfile.variation.fieldOverrides.size() == 3u &&
              constrainedProfile.variation.variationIntensity == 0.75f,
          "metadata records explicit options and sorted overrides");

    // Body-composition mapping is monotone and bounded.
    IndividualVariationRequest lean, heavy;
    lean.referenceDatasetId = "ansur2-male";
    lean.seed = 777ull;
    lean.bodyMassIndex = 20.0f;
    heavy = lean;
    heavy.bodyMassIndex = 35.0f;
    CharacterAnatomyProfile leanProfile, heavyProfile;
    check(maleGenerator.generate(lean, leanProfile, &error) &&
              maleGenerator.generate(heavy, heavyProfile, &error),
          "BMI constrained profiles generate");
    check(leanProfile.fat.overallBodyFat < heavyProfile.fat.overallBodyFat &&
              leanProfile.fat.visceral < heavyProfile.fat.visceral &&
              leanProfile.fat.abdominal < heavyProfile.fat.abdominal,
          "body-composition constraint maps monotonically to distinct fat fields");
    check(leanProfile.fat.valid() && heavyProfile.fat.valid(),
          "body-composition mapped fat values stay bounded");

    // Stature conditioning changes correlated traits plausibly.
    IndividualVariationRequest shortReq, tallReq;
    shortReq.referenceDatasetId = "ansur2-male";
    shortReq.seed = 999ull;
    shortReq.statureMeters = 1.60f;
    tallReq = shortReq;
    tallReq.statureMeters = 1.90f;
    CharacterAnatomyProfile shortP, tallP;
    check(maleGenerator.generate(shortReq, shortP, &error) &&
              maleGenerator.generate(tallReq, tallP, &error),
          "stature-conditioned generation succeeds");
    check(tallP.skeletal.humerusLengthM(tallP.proportions.height) >
              shortP.skeletal.humerusLengthM(shortP.proportions.height) &&
              tallP.skeletal.femurLengthM(tallP.proportions.height) >
                  shortP.skeletal.femurLengthM(shortP.proportions.height) &&
              tallP.skeletal.externalHeadDimensionsM(tallP.proportions.height).z >
                  shortP.skeletal.externalHeadDimensionsM(
                      shortP.proportions.height).z,
          "stature conditioning preserves positive limb/cranial correlations");

    // Neutral/custom path requires no cohort and preserves existing presets.
    IndividualVariationGenerator neutralGenerator(nullptr);
    IndividualVariationRequest neutralReq;
    neutralReq.seed = 31337ull;
    neutralReq.ageYears = 55.0f;
    CharacterAnatomyProfile neutralProfile;
    check(neutralGenerator.valid() &&
              neutralGenerator.generate(neutralReq, neutralProfile, &error),
          "neutral/custom generation without dataset succeeds: " + error);
    IndividualVariationRequest boundNoId = request;
    boundNoId.referenceDatasetId.clear();
    CharacterAnatomyProfile boundNoIdProfile;
    check(maleGenerator.generate(boundNoId, boundNoIdProfile, &error) &&
              boundNoIdProfile.variation.referenceDatasetId == "ansur2-male",
          "dataset-bound generator uses its dataset when request id is omitted");
    check(neutralProfile.validate(&error) &&
              neutralProfile.variation.generated &&
              neutralProfile.variation.referenceDatasetId.empty() &&
              neutralProfile.proportions.height == 1.75f &&
              neutralProfile.skeletal.ageYears == 55.0f &&
              neutralProfile.bodyType == BodyTypePreset::Average,
          "neutral path returns valid defaults with explicit metadata");
    CharacterAnatomyProfile presetCheck = CharacterAnatomyProfile::defaultHuman();
    presetCheck.applySkeletalPreset(SkeletalProfilePreset::Male);
    const SkeletalMorphology malePreset = presetCheck.skeletal;
    presetCheck.applySkeletalPreset(SkeletalProfilePreset::Female);
    check(closef(malePreset.robusticity, 1.08, 1e-6) &&
              closef(presetCheck.skeletal.robusticity, 0.91, 1e-6) &&
              closef(presetCheck.proportions.height, 1.62, 1e-6),
          "existing Male/Female skeletal presets are preserved");

    // Error handling: bad request ranges, unknown overrides, invalid dataset
    // id, out-of-support fixed BMI, invalid override value.
    IndividualVariationRequest badReq = request;
    badReq.variationIntensity = 3.0f;
    CharacterAnatomyProfile out;
    check(!maleGenerator.generate(badReq, out, &error) && !error.empty(),
          "variation intensity outside [0,2] rejected");
    badReq = request;
    badReq.overrides["skeletal.doesNotExist"] = 1.0f;
    check(!maleGenerator.generate(badReq, out, &error) && !error.empty(),
          "unknown override target rejected with error");
    badReq = request;
    badReq.overrides["skeletal.cranialWidthScale"] = 9.0f;
    check(!maleGenerator.generate(badReq, out, &error) && !error.empty(),
          "out-of-range override rejected, not silently clamped");
    badReq = request;
    badReq.referenceDatasetId = "ansur2-female";
    check(!maleGenerator.generate(badReq, out, &error) && !error.empty(),
          "request/bound dataset id mismatch rejected");
    badReq = request;
    badReq.bodyMassIndex = 95.0f;
    check(!maleGenerator.generate(badReq, out, &error) && !error.empty(),
          "body-composition constraint outside [10,70] rejected");
    badReq = request;
    badReq.statureMeters = 2.5f;
    check(!maleGenerator.generate(badReq, out, &error) && !error.empty(),
          "stature constraint outside model range rejected");
    // Empirical support conditioning rejection (BMI 10 is outside female
    // empirical support and outside request range? 10 is allowed request range
    // but outside empirical support).
    IndividualVariationRequest supportReq;
    supportReq.referenceDatasetId = "ansur2-female";
    supportReq.seed = 1ull;
    supportReq.bodyMassIndex = 12.0f;
    check(!femaleGenerator.generate(supportReq, out, &error) && !error.empty(),
          "conditioning outside empirical support rejected meaningfully");

    // Persistence round-trip / deterministic regeneration from metadata.
    const std::string canonical = constrainedProfile.canonicalJson();
    const uint64_t hash = constrainedProfile.contentHash();
    geojson::Value json = constrainedProfile.toJson();
    check(json.isObject() &&
              documentJsonMember(json, "generation") != nullptr &&
              documentJsonMember(json, "schemaVersion") != nullptr,
          "generated profile JSON includes schema version and generation block");
    CharacterAnatomyProfile loaded;
    check(loaded.fromJson(json, &error) &&
              loaded.schemaVersion == 5u &&
              loaded.canonicalJson() == canonical &&
              loaded.contentHash() == hash &&
              loaded.variation == constrainedProfile.variation,
          "generated schema-5 profile canonical round-trip stable");
    CharacterAnatomyProfile regenerated;
    check(IndividualVariationGenerator::regenerate(loaded, library,
                                                   regenerated, &error),
          "regeneration from persisted metadata succeeds: " + error);
    check(regenerated.canonicalJson() == canonical &&
              regenerated.contentHash() == hash &&
              regenerated.variation == loaded.variation,
          "deterministic regeneration reproduces byte-identical profile");
    // Wrong dataset version/hash in metadata rejected.
    CharacterAnatomyProfile tampered = loaded;
    tampered.variation.referenceDatasetVersion = "9.9.9";
    check(!IndividualVariationGenerator::regenerate(tampered, library,
                                                    regenerated, &error) &&
              !error.empty(),
          "regeneration rejects dataset version mismatch");
    tampered = loaded;
    tampered.variation.referenceDatasetHash = "deadbeefdeadbeef";
    check(!IndividualVariationGenerator::regenerate(tampered, library,
                                                    regenerated, &error) &&
              !error.empty(),
          "regeneration rejects dataset content hash mismatch");
    tampered = loaded;
    tampered.variation.algorithmVersion = 99u;
    check(!IndividualVariationGenerator::regenerate(tampered, library,
                                                    regenerated, &error) &&
              !error.empty(),
          "regeneration rejects unknown generator algorithm version");

    // Schema 2 -> 3 migration preserves schema-2 values and installs default
    // metadata; failed migration leaves destination unchanged.
    CharacterAnatomyProfile v2Profile = constrainedProfile;
    v2Profile.variation = CharacterVariationMetadata{};
    v2Profile.hair = HairBiologyProfile{};
    v2Profile.skin.pigmentation.useChromophoreModel = false;
    geojson::Value v2Json = v2Profile.toJson();
    documentJsonSetMember(v2Json, "schemaVersion", numberValue(2.0));
    auto& members = v2Json.object;
    members.erase(std::remove_if(members.begin(), members.end(),
                                 [](const auto& entry) {
                                     return entry.first == "generation";
                                 }),
                  members.end());
    if (geojson::Value* skinNode = documentJsonMutableMember(v2Json, "skin")) {
        skinNode->object.erase(
            std::remove_if(skinNode->object.begin(), skinNode->object.end(),
                           [](const auto& entry) {
                               return entry.first == "pigmentation";
                           }),
            skinNode->object.end());
    }
    geojson::Value migrated;
    check(CharacterAnatomySchema::migrateV2ToV3(v2Json, migrated, &error),
          "explicit v2 -> v3 migration succeeds: " + error);
    CharacterAnatomyProfile migratedProfile;
    check(migratedProfile.fromJson(v2Json, &error),
          "schema-2 profile loads through v2 -> v3 migration: " + error);
    check(migratedProfile.schemaVersion == 5u &&
              !migratedProfile.variation.generated &&
              migratedProfile.variation.fieldOverrides.empty() &&
              migratedProfile.canonicalJson() == v2Profile.canonicalJson() &&
              migratedProfile.contentHash() == v2Profile.contentHash(),
          "v2 migration preserves schema-2 values/metadata defaults and pins legacy pigmentation");
    geojson::Value v1Like;  // missing schemaVersion -> 1 -> 2 -> 3
    check(CharacterAnatomySchema::migrateToCurrent(
              parseJson("{\"skin\":{\"regions\":[]}}"), v1Like, &error),
          "missing/legacy v1 migrates through v2 to v4: " + error);
    double version = 0.0;
    check(documentJsonReadNumber(v1Like, "schemaVersion", version) &&
              version == 5.0 &&
              documentJsonMember(v1Like, "generation") != nullptr &&
              documentJsonMember(v1Like, "hair") != nullptr,
          "missing-version migration chains 1 -> 2 -> 3 -> 4 -> 5");
    geojson::Value future = parseJson("{\"schemaVersion\":6}");
    geojson::Value sentinel = parseJson("{\"keep\":true}");
    check(!CharacterAnatomySchema::migrateToCurrent(future, sentinel, &error) &&
              !error.empty() &&
              documentJsonString(sentinel) == "{\n  \"keep\": true\n}",
          "future schema version rejected and destination unchanged");
    geojson::Value badGeneration =
        parseJson("{\"schemaVersion\":3,\"generation\":\"bad\"}");
    check(!CharacterAnatomySchema::migrateToCurrent(badGeneration, sentinel,
                                                    &error) &&
              documentJsonString(sentinel) == "{\n  \"keep\": true\n}",
          "malformed v3 generation block rejected, destination unchanged");
    geojson::Value badV2 =
        parseJson("{\"schemaVersion\":2,\"skin\":{\"regions\":\"oops\"}}");
    check(!CharacterAnatomySchema::migrateV2ToV3(badV2, sentinel, &error) &&
              documentJsonString(sentinel) == "{\n  \"keep\": true\n}",
          "failed v2 -> v3 migration leaves destination unchanged");
}

}  // namespace

int main() {
    testDatasetIntegrity();
    testPrngAndSamplingDeterminism();
    testStatisticalLargeSample();
    testGeneratorIntegration();
    std::cout << "human_population_variation_test: " << gChecks
              << " checks, " << gFailures << " failures\n";
    return gFailures == 0 ? 0 : 1;
}
