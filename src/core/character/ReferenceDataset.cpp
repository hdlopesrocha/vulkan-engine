#include "src/core/character/ReferenceDataset.hpp"

#include <cmath>
#include <cstdio>
#include <set>

#include "src/core/io/DocumentJson.hpp"

namespace {

bool fail(std::string* error, const std::string& message) {
    if (error) *error = message;
    return false;
}

geojson::Value strValue(const std::string& value) {
    geojson::Value v;
    v.type = geojson::Value::Type::String;
    v.string = value;
    return v;
}

geojson::Value numValue(double value) {
    geojson::Value v;
    v.type = geojson::Value::Type::Number;
    v.number = value;
    return v;
}

geojson::Value arrayValue() {
    geojson::Value v;
    v.type = geojson::Value::Type::Array;
    return v;
}

geojson::Value objectValue() {
    geojson::Value v;
    v.type = geojson::Value::Type::Object;
    return v;
}

std::string requiredString(const geojson::Value& object, const char* key,
                           bool& ok) {
    std::string value;
    ok = ok && documentJsonReadString(object, key, value);
    return value;
}

double requiredNumber(const geojson::Value& object, const char* key,
                      bool& ok) {
    double value = 0.0;
    ok = ok && documentJsonReadNumber(object, key, value) &&
         std::isfinite(value);
    return value;
}

uint32_t requiredUInt(const geojson::Value& object, const char* key,
                      bool& ok) {
    double value = 0.0;
    if (!documentJsonReadNumber(object, key, value) || !std::isfinite(value) ||
        value < 0.0 || value > 4294967295.0 ||
        std::floor(value) != value) {
        ok = false;
        return 0u;
    }
    return static_cast<uint32_t>(value);
}

std::vector<std::string> stringArray(const geojson::Value& object,
                                     const char* key, bool& ok) {
    std::vector<std::string> out;
    const geojson::Value* node = documentJsonMember(object, key);
    if (!node || !node->isArray()) {
        ok = false;
        return out;
    }
    for (const geojson::Value& item : node->array) {
        if (item.type != geojson::Value::Type::String) {
            ok = false;
            return out;
        }
        out.push_back(item.string);
    }
    return out;
}

}  // namespace

int ReferenceDataset::traitIndex(const std::string& id) const {
    for (size_t i = 0; i < traits.size(); ++i)
        if (traits[i].id == id) return static_cast<int>(i);
    return -1;
}

const ReferenceTraitDistribution* ReferenceDataset::trait(
    const std::string& id) const {
    const int index = traitIndex(id);
    return index >= 0 ? &traits[static_cast<size_t>(index)] : nullptr;
}

bool ReferenceDataset::validate(std::string* error) const {
    if (schemaVersion != kSchemaVersion)
        return fail(error, "unsupported reference dataset schemaVersion " +
                               std::to_string(schemaVersion));
    if (!metadata.validate(error)) return false;
    if (traits.empty())
        return fail(error, "reference dataset '" + metadata.id +
                               "' has no traits");
    std::set<std::string> ids;
    for (const ReferenceTraitDistribution& trait : traits) {
        if (!trait.validate(error)) return false;
        if (!ids.insert(trait.id).second)
            return fail(error, "duplicate reference trait id: " + trait.id);
        if (trait.sampleSize > metadata.cohortSampleSize)
            return fail(error, "trait sample size exceeds cohort sample size: " +
                                   trait.id);
    }
    if (!correlations.validate(error)) return false;
    if (correlations.dimension() != traits.size())
        return fail(error, "correlation matrix dimension does not match traits");
    std::set<std::string> correlationIds;
    for (const std::string& id : correlations.parameterIds) {
        if (!correlationIds.insert(id).second)
            return fail(error, "duplicate correlation parameter id: " + id);
        if (!ids.count(id))
            return fail(error, "correlation parameter is not a trait: " + id);
    }
    return true;
}

geojson::Value ReferenceDataset::toJson() const {
    geojson::Value out = objectValue();
    documentJsonSetMember(out, "schemaVersion",
                          numValue(static_cast<double>(schemaVersion)));
    documentJsonSetMember(out, "id", strValue(metadata.id));
    documentJsonSetMember(out, "displayName", strValue(metadata.displayName));
    documentJsonSetMember(out, "version", strValue(metadata.version));
    documentJsonSetMember(out, "description", strValue(metadata.description));
    documentJsonSetMember(out, "citation", strValue(metadata.citation));
    documentJsonSetMember(out, "institution", strValue(metadata.institution));
    documentJsonSetMember(out, "year", numValue(static_cast<double>(metadata.year)));
    documentJsonSetMember(out, "url", strValue(metadata.url));
    documentJsonSetMember(out, "doi", strValue(metadata.doi));
    documentJsonSetMember(out, "licence", strValue(metadata.licence));
    documentJsonSetMember(out, "licenceUrl", strValue(metadata.licenceUrl));
    documentJsonSetMember(out, "retrievalDate",
                          strValue(metadata.retrievalDate));
    documentJsonSetMember(out, "units", strValue(metadata.units));
    documentJsonSetMember(out, "provenance", strValue(metadata.provenance));
    documentJsonSetMember(out, "conversions", strValue(metadata.conversions));

    geojson::Value cohort = objectValue();
    documentJsonSetMember(cohort, "description",
                          strValue(metadata.cohortDescription));
    documentJsonSetMember(cohort, "sampleSize",
                          numValue(static_cast<double>(
                              metadata.cohortSampleSize)));
    documentJsonSetMember(cohort, "sex", strValue(metadata.cohortSex));
    documentJsonSetMember(cohort, "ageMinYears",
                          numValue(metadata.cohortAgeMinYears));
    documentJsonSetMember(cohort, "ageMaxYears",
                          numValue(metadata.cohortAgeMaxYears));
    documentJsonSetMember(cohort, "ageMeanYears",
                          numValue(metadata.cohortAgeMeanYears));
    documentJsonSetMember(cohort, "geographicScope",
                          strValue(metadata.cohortGeographicScope));
    documentJsonSetMember(cohort, "representativeness",
                          strValue(metadata.cohortRepresentativeness));
    documentJsonSetMember(out, "cohort", std::move(cohort));

    geojson::Value sourceFiles = arrayValue();
    for (size_t i = 0; i < metadata.sourceFileNames.size(); ++i) {
        geojson::Value file = objectValue();
        documentJsonSetMember(file, "name",
                              strValue(metadata.sourceFileNames[i]));
        documentJsonSetMember(file, "url",
                              strValue(metadata.sourceFileUrls[i]));
        documentJsonSetMember(file, "sha256",
                              strValue(metadata.sourceFileSha256[i]));
        sourceFiles.array.push_back(std::move(file));
    }
    documentJsonSetMember(out, "sourceFiles", std::move(sourceFiles));

    geojson::Value limitations = arrayValue();
    for (const std::string& item : metadata.limitations)
        limitations.array.push_back(strValue(item));
    documentJsonSetMember(out, "limitations", std::move(limitations));

    geojson::Value traitArray = arrayValue();
    for (const ReferenceTraitDistribution& trait : traits) {
        geojson::Value entry = objectValue();
        documentJsonSetMember(entry, "id", strValue(trait.id));
        documentJsonSetMember(entry, "unit", strValue(trait.unit));
        documentJsonSetMember(entry, "definition", strValue(trait.definition));
        geojson::Value distribution = objectValue();
        documentJsonSetMember(
            distribution, "type",
            strValue(referenceDistributionTypeKey(trait.type)));
        documentJsonSetMember(distribution, "mean", numValue(trait.mean));
        documentJsonSetMember(distribution, "sd",
                              numValue(trait.standardDeviation));
        documentJsonSetMember(distribution, "minObserved",
                              numValue(trait.minObserved));
        documentJsonSetMember(distribution, "maxObserved",
                              numValue(trait.maxObserved));
        documentJsonSetMember(
            distribution, "sampleSize",
            numValue(static_cast<double>(trait.sampleSize)));
        if (!trait.quantiles.empty()) {
            geojson::Value quantiles = arrayValue();
            for (const auto& [probability, value] : trait.quantiles) {
                geojson::Value pair = arrayValue();
                pair.array.push_back(numValue(probability));
                pair.array.push_back(numValue(value));
                quantiles.array.push_back(std::move(pair));
            }
            documentJsonSetMember(distribution, "quantiles",
                                  std::move(quantiles));
        }
        documentJsonSetMember(entry, "distribution", std::move(distribution));
        traitArray.array.push_back(std::move(entry));
    }
    documentJsonSetMember(out, "traits", std::move(traitArray));

    geojson::Value correlationsJson = objectValue();
    documentJsonSetMember(correlationsJson, "kind", strValue("pearson"));
    documentJsonSetMember(correlationsJson, "samplingModel",
                          strValue("gaussianCopulaLatent"));
    geojson::Value parameterIds = arrayValue();
    for (const std::string& id : correlations.parameterIds)
        parameterIds.array.push_back(strValue(id));
    documentJsonSetMember(correlationsJson, "parameters",
                          std::move(parameterIds));
    geojson::Value matrix = arrayValue();
    const size_t n = correlations.dimension();
    for (size_t row = 0; row < n; ++row) {
        geojson::Value rowArray = arrayValue();
        for (size_t col = 0; col < n; ++col)
            rowArray.array.push_back(numValue(correlations.at(row, col)));
        matrix.array.push_back(std::move(rowArray));
    }
    documentJsonSetMember(correlationsJson, "matrix", std::move(matrix));
    documentJsonSetMember(out, "correlations", std::move(correlationsJson));
    return out;
}

bool ReferenceDataset::fromJson(const geojson::Value& node,
                                std::string* error) {
    if (!node.isObject())
        return fail(error, "reference dataset must be a JSON object");
    ReferenceDataset loaded;
    bool ok = true;
    const double schema = requiredNumber(node, "schemaVersion", ok);
    if (!ok || schema < 1.0 || schema > 4294967295.0 ||
        std::floor(schema) != schema)
        return fail(error, "reference dataset schemaVersion is invalid");
    loaded.schemaVersion = static_cast<uint32_t>(schema);
    loaded.metadata.id = requiredString(node, "id", ok);
    loaded.metadata.displayName = requiredString(node, "displayName", ok);
    loaded.metadata.version = requiredString(node, "version", ok);
    loaded.metadata.description = requiredString(node, "description", ok);
    loaded.metadata.citation = requiredString(node, "citation", ok);
    loaded.metadata.institution = requiredString(node, "institution", ok);
    loaded.metadata.year =
        static_cast<int>(requiredNumber(node, "year", ok));
    loaded.metadata.url = requiredString(node, "url", ok);
    loaded.metadata.doi = requiredString(node, "doi", ok);
    loaded.metadata.licence = requiredString(node, "licence", ok);
    loaded.metadata.licenceUrl = requiredString(node, "licenceUrl", ok);
    loaded.metadata.retrievalDate = requiredString(node, "retrievalDate", ok);
    loaded.metadata.units = requiredString(node, "units", ok);
    loaded.metadata.provenance = requiredString(node, "provenance", ok);
    loaded.metadata.conversions = requiredString(node, "conversions", ok);
    if (!ok) return fail(error, "reference dataset metadata fields missing");

    const geojson::Value* cohortNode = documentJsonMember(node, "cohort");
    if (!cohortNode || !cohortNode->isObject())
        return fail(error, "reference dataset cohort metadata missing");
    loaded.metadata.cohortDescription =
        requiredString(*cohortNode, "description", ok);
    loaded.metadata.cohortSampleSize = requiredUInt(*cohortNode, "sampleSize", ok);
    loaded.metadata.cohortSex = requiredString(*cohortNode, "sex", ok);
    loaded.metadata.cohortAgeMinYears =
        requiredNumber(*cohortNode, "ageMinYears", ok);
    loaded.metadata.cohortAgeMaxYears =
        requiredNumber(*cohortNode, "ageMaxYears", ok);
    loaded.metadata.cohortAgeMeanYears =
        requiredNumber(*cohortNode, "ageMeanYears", ok);
    loaded.metadata.cohortGeographicScope =
        requiredString(*cohortNode, "geographicScope", ok);
    loaded.metadata.cohortRepresentativeness =
        requiredString(*cohortNode, "representativeness", ok);
    if (!ok) return fail(error, "reference dataset cohort metadata malformed");

    const geojson::Value* sourceFilesNode =
        documentJsonMember(node, "sourceFiles");
    if (!sourceFilesNode || !sourceFilesNode->isArray())
        return fail(error, "reference dataset sourceFiles missing");
    for (const geojson::Value& file : sourceFilesNode->array) {
        if (!file.isObject()) return fail(error, "source file entry malformed");
        bool fileOk = true;
        loaded.metadata.sourceFileNames.push_back(
            requiredString(file, "name", fileOk));
        loaded.metadata.sourceFileUrls.push_back(
            requiredString(file, "url", fileOk));
        loaded.metadata.sourceFileSha256.push_back(
            requiredString(file, "sha256", fileOk));
        if (!fileOk) return fail(error, "source file entry malformed");
    }
    loaded.metadata.limitations = stringArray(node, "limitations", ok);
    if (!ok) return fail(error, "reference dataset limitations malformed");

    const geojson::Value* traitArray = documentJsonMember(node, "traits");
    if (!traitArray || !traitArray->isArray())
        return fail(error, "reference dataset traits array missing");
    for (const geojson::Value& entry : traitArray->array) {
        if (!entry.isObject())
            return fail(error, "reference dataset trait entry malformed");
        ReferenceTraitDistribution trait;
        bool traitOk = true;
        trait.id = requiredString(entry, "id", traitOk);
        trait.unit = requiredString(entry, "unit", traitOk);
        trait.definition = requiredString(entry, "definition", traitOk);
        const geojson::Value* distNode =
            documentJsonMember(entry, "distribution");
        if (!distNode || !distNode->isObject()) traitOk = false;
        if (traitOk) {
            std::string typeKey;
            ReferenceDistributionType type;
            traitOk = documentJsonReadString(*distNode, "type", typeKey) &&
                      referenceDistributionTypeFromKey(typeKey.c_str(), type);
            trait.type = type;
            trait.mean = requiredNumber(*distNode, "mean", traitOk);
            trait.standardDeviation = requiredNumber(*distNode, "sd", traitOk);
            trait.minObserved =
                requiredNumber(*distNode, "minObserved", traitOk);
            trait.maxObserved =
                requiredNumber(*distNode, "maxObserved", traitOk);
            trait.sampleSize = requiredUInt(*distNode, "sampleSize", traitOk);
            if (const geojson::Value* quantilesNode =
                    documentJsonMember(*distNode, "quantiles")) {
                if (!quantilesNode->isArray()) {
                    traitOk = false;
                } else {
                    for (const geojson::Value& pair : quantilesNode->array) {
                        if (!pair.isArray() || pair.array.size() != 2u ||
                            pair.array[0].type != geojson::Value::Type::Number ||
                            pair.array[1].type != geojson::Value::Type::Number) {
                            traitOk = false;
                            break;
                        }
                        trait.quantiles.emplace_back(pair.array[0].number,
                                                     pair.array[1].number);
                    }
                }
            }
        }
        if (!traitOk)
            return fail(error, "reference dataset trait distribution malformed");
        loaded.traits.push_back(std::move(trait));
    }

    const geojson::Value* corrNode = documentJsonMember(node, "correlations");
    if (!corrNode || !corrNode->isObject())
        return fail(error, "reference dataset correlations missing");
    std::string correlationKind;
    std::string samplingModel;
    if (!documentJsonReadString(*corrNode, "kind", correlationKind) ||
        correlationKind != "pearson")
        return fail(error, "reference dataset correlations.kind must be "
                           "'pearson'");
    if (!documentJsonReadString(*corrNode, "samplingModel", samplingModel) ||
        samplingModel != "gaussianCopulaLatent")
        return fail(error, "reference dataset correlations.samplingModel "
                           "must be 'gaussianCopulaLatent'");
    loaded.correlations.parameterIds =
        stringArray(*corrNode, "parameters", ok);
    if (!ok)
        return fail(error, "reference dataset correlation parameters malformed");
    const geojson::Value* matrixNode = documentJsonMember(*corrNode, "matrix");
    const size_t n = loaded.correlations.parameterIds.size();
    if (!matrixNode || !matrixNode->isArray() ||
        matrixNode->array.size() != n)
        return fail(error, "reference dataset correlation matrix dimensions invalid");
    loaded.correlations.values.reserve(n * n);
    for (const geojson::Value& row : matrixNode->array) {
        if (!row.isArray() || row.array.size() != n)
            return fail(error, "reference dataset correlation matrix row invalid");
        for (const geojson::Value& cell : row.array) {
            if (cell.type != geojson::Value::Type::Number ||
                !std::isfinite(cell.number))
                return fail(error, "reference dataset correlation value non-finite");
            loaded.correlations.values.push_back(cell.number);
        }
    }
    if (!loaded.validate(error)) return false;
    *this = std::move(loaded);
    return true;
}

std::string ReferenceDataset::canonicalJson() const {
    return documentJsonString(toJson());
}

uint64_t ReferenceDataset::contentHash() const {
    const std::string canonical = canonicalJson();
    const std::string domain =
        "vulkan-engine.reference-dataset.v" +
        std::to_string(kSchemaVersion) + "\n";
    uint64_t base = 1469598103934665603ull;
    auto mix = [&](const std::string& text) {
        for (unsigned char c : text) {
            base ^= c;
            base *= 1099511628211ull;
        }
    };
    mix(domain);
    mix(canonical);
    return base ^ (static_cast<uint64_t>(base >> 32u) * 0x9e3779b97f4a7c15ull);
}

std::string ReferenceDataset::contentHashHex() const {
    char buffer[17];
    std::snprintf(buffer, sizeof(buffer), "%016llx",
                  static_cast<unsigned long long>(contentHash()));
    return std::string(buffer);
}
