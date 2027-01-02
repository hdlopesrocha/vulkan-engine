#pragma once

// Explicit marginal distribution models for population reference traits.
// Normal: unbounded Gaussian with stored mean/SD and observed range metadata.
// Bounded: Gaussian truncated to the stored observed support [minObserved,
//          maxObserved].
// EmpiricalQuantile: piecewise-linear inverse CDF over a stored probability /
//          value table (requires probabilities 0..1 and non-decreasing values).
enum class ReferenceDistributionType { Normal, Bounded, EmpiricalQuantile };

const char* referenceDistributionTypeKey(ReferenceDistributionType type);
bool referenceDistributionTypeFromKey(const char* key,
                                      ReferenceDistributionType& out);
