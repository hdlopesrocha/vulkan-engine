#pragma once

#include <cstdint>
#include <string>
#include <vector>

// Bibliographic, cohort, licence and provenance metadata for a reference
// dataset. Every dataset must identify its source, sample, units, permitted use
// and limitations; no cohort is treated as an identity or ethnicity preset.
struct ReferenceDatasetMetadata {
    std::string id;
    std::string displayName;
    std::string version;
    std::string description;
    std::string citation;
    std::string institution;
    int year = 0;
    std::string url;
    std::string doi;
    std::string licence;
    std::string licenceUrl;
    std::string retrievalDate;
    std::string units;
    std::string provenance;
    std::string conversions;

    std::string cohortDescription;
    std::string cohortSex;
    uint32_t cohortSampleSize = 0u;
    double cohortAgeMinYears = 0.0;
    double cohortAgeMaxYears = 0.0;
    double cohortAgeMeanYears = 0.0;
    std::string cohortGeographicScope;
    std::string cohortRepresentativeness;

    std::vector<std::string> sourceFileNames;
    std::vector<std::string> sourceFileUrls;
    std::vector<std::string> sourceFileSha256;
    std::vector<std::string> limitations;

    bool validate(std::string* error = nullptr) const;
};
