#pragma once

#include <cstddef>
#include <string>
#include <vector>

// Validated correlation matrix for reference traits. Validation checks
// dimensions, unique parameter ids, finite values, unit diagonal, symmetry and
// positive-semidefiniteness (symmetric Jacobi eigenvalues). Invalid matrices
// are rejected by callers, never silently replaced or jittered.
class ReferenceCorrelationMatrix {
public:
    std::vector<std::string> parameterIds;
    std::vector<double> values;  // row-major parameterIds.size()^2

    size_t dimension() const { return parameterIds.size(); }
    bool empty() const { return parameterIds.empty(); }
    double at(size_t row, size_t col) const;

    bool validate(std::string* error = nullptr) const;

    // Deterministic cyclic Jacobi eigendecomposition of a symmetric n x n
    // matrix (row-major). Eigenvectors are returned column-major: eigenvector j
    // occupies entries [j*n .. j*n+n). Eigenvector signs are canonicalised so
    // the largest-magnitude component is positive. Returns false for non-finite
    // or non-symmetric input.
    static bool symmetricEigenDecomposition(
        const std::vector<double>& matrix, size_t n,
        std::vector<double>& eigenvalues, std::vector<double>& eigenvectors,
        std::string* error = nullptr);

    // Small deterministic dense inverse using partial-pivot Gauss-Jordan.
    // Returns false for a singular matrix.
    static bool invertMatrix(const std::vector<double>& matrix, size_t n,
                             std::vector<double>& inverse,
                             std::string* error = nullptr);
};
