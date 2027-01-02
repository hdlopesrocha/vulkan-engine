#pragma once

// Per-target-parameter data coverage classification for a sampling generator:
// Measured   - target field receives a directly measured reference trait.
// Derived    - target field is computed from measured traits by a documented
//              mapping (ratio/scale/BMI proxy); not itself directly measured.
// Fallback   - dataset has no trait for the target; an explicit engine neutral
//              default is used and documented as a fallback.
// Unsupported- the dataset class cannot support the target domain (for example
//              skin pigmentation in an anthropometric survey); no statistical
//              claim is made and the existing profile default/override remains.
enum class ReferenceCoverageStatus { Measured, Derived, Fallback, Unsupported };

const char* referenceCoverageStatusKey(ReferenceCoverageStatus status);
bool referenceCoverageStatusFromKey(const char* key,
                                    ReferenceCoverageStatus& out);
