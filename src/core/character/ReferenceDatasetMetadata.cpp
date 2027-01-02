#include "src/core/character/ReferenceDatasetMetadata.hpp"

#include <cmath>

namespace {

bool fail(std::string* error, const std::string& message) {
    if (error) *error = message;
    return false;
}

}  // namespace

bool ReferenceDatasetMetadata::validate(std::string* error) const {
    if (id.empty()) return fail(error, "reference dataset metadata has no id");
    for (char c : id) {
        const bool allowed = (c >= 'a' && c <= 'z') ||
                             (c >= '0' && c <= '9') || c == '-' ||
                             c == '_' || c == '.';
        if (!allowed)
            return fail(error, "reference dataset id must be lowercase "
                               "kebab/dot identifier: " + id);
    }
    if (displayName.empty() || version.empty() || description.empty() ||
        citation.empty() || institution.empty() || units.empty() ||
        provenance.empty() || conversions.empty() || licence.empty() ||
        retrievalDate.empty())
        return fail(error, "reference dataset metadata is incomplete");
    if (year <= 0) return fail(error, "reference dataset year is invalid");
    if (url.empty() && doi.empty())
        return fail(error, "reference dataset requires url or doi");
    if (cohortDescription.empty() || cohortSex.empty() ||
        cohortSampleSize == 0u || cohortGeographicScope.empty() ||
        cohortRepresentativeness.empty())
        return fail(error, "reference dataset cohort metadata is incomplete");
    if (!std::isfinite(cohortAgeMinYears) ||
        !std::isfinite(cohortAgeMaxYears) ||
        !std::isfinite(cohortAgeMeanYears) ||
        cohortAgeMinYears > cohortAgeMaxYears ||
        cohortAgeMeanYears < cohortAgeMinYears ||
        cohortAgeMeanYears > cohortAgeMaxYears)
        return fail(error, "reference dataset cohort age range is invalid");
    if (sourceFileNames.empty() ||
        sourceFileNames.size() != sourceFileUrls.size() ||
        sourceFileNames.size() != sourceFileSha256.size())
        return fail(error, "reference dataset source file list is inconsistent");
    for (size_t i = 0; i < sourceFileNames.size(); ++i) {
        if (sourceFileNames[i].empty() || sourceFileUrls[i].empty() ||
            sourceFileSha256[i].size() != 64u)
            return fail(error, "reference dataset source file entry is invalid");
        for (char c : sourceFileSha256[i]) {
            const bool hex = (c >= '0' && c <= '9') ||
                             (c >= 'a' && c <= 'f');
            if (!hex)
                return fail(error, "reference dataset source SHA-256 must be "
                                   "lowercase hex");
        }
    }
    if (limitations.empty())
        return fail(error, "reference dataset must document limitations");
    return true;
}
