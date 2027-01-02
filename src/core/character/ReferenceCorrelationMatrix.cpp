#include "src/core/character/ReferenceCorrelationMatrix.hpp"

#include <algorithm>
#include <cmath>
#include <set>

namespace {

bool fail(std::string* error, const std::string& message) {
    if (error) *error = message;
    return false;
}

}  // namespace

double ReferenceCorrelationMatrix::at(size_t row, size_t col) const {
    if (row >= parameterIds.size() || col >= parameterIds.size())
        return 0.0;
    const size_t index = row * parameterIds.size() + col;
    return index < values.size() ? values[index] : 0.0;
}

bool ReferenceCorrelationMatrix::validate(std::string* error) const {
    const size_t n = parameterIds.size();
    if (n == 0u) return fail(error, "correlation matrix has no parameters");
    if (values.size() != n * n)
        return fail(error, "correlation matrix dimensions do not match "
                           "parameter id count");
    std::set<std::string> uniqueIds;
    for (const std::string& id : parameterIds) {
        if (id.empty() || !uniqueIds.insert(id).second)
            return fail(error, "correlation matrix parameter ids must be "
                               "non-empty and unique");
    }
    for (size_t i = 0; i < n; ++i) {
        for (size_t j = 0; j < n; ++j) {
            const double value = at(i, j);
            if (!std::isfinite(value))
                return fail(error, "correlation matrix contains a non-finite "
                                   "value");
            if (value < -1.0 - 1.0e-9 || value > 1.0 + 1.0e-9)
                return fail(error, "correlation matrix value outside [-1,1]");
            if (std::abs(value - at(j, i)) > 1.0e-9)
                return fail(error, "correlation matrix is not symmetric");
        }
        if (std::abs(at(i, i) - 1.0) > 1.0e-9)
            return fail(error, "correlation matrix diagonal must equal 1");
    }
    std::vector<double> eigenvalues;
    std::vector<double> eigenvectors;
    if (!symmetricEigenDecomposition(values, n, eigenvalues, eigenvectors,
                                     error))
        return false;
    double minEigen = eigenvalues.empty() ? 0.0 : eigenvalues.front();
    for (double value : eigenvalues) minEigen = std::min(minEigen, value);
    if (minEigen < -1.0e-8)
        return fail(error, "correlation matrix is not positive semidefinite "
                           "(minimum eigenvalue " +
                           std::to_string(minEigen) + ")");
    return true;
}

bool ReferenceCorrelationMatrix::symmetricEigenDecomposition(
    const std::vector<double>& matrix, size_t n, std::vector<double>& eigenvalues,
    std::vector<double>& eigenvectors, std::string* error) {
    if (matrix.size() != n * n)
        return fail(error, "eigen decomposition matrix size mismatch");
    for (size_t i = 0; i < n; ++i) {
        for (size_t j = 0; j < n; ++j) {
            const double a = matrix[i * n + j];
            const double b = matrix[j * n + i];
            if (!std::isfinite(a))
                return fail(error, "eigen decomposition matrix is non-finite");
            if (std::abs(a - b) > 1.0e-9)
                return fail(error, "eigen decomposition matrix is not symmetric");
        }
    }
    std::vector<double> a = matrix;
    std::vector<double> v(n * n, 0.0);
    for (size_t i = 0; i < n; ++i) v[i * n + i] = 1.0;
    const size_t maxSweeps = 100u;
    for (size_t sweep = 0; sweep < maxSweeps; ++sweep) {
        double offSum = 0.0;
        for (size_t p = 0; p < n; ++p) {
            for (size_t q = p + 1; q < n; ++q) {
                const double apq = a[p * n + q];
                if (std::abs(apq) > 1.0e-14) offSum += apq * apq;
            }
        }
        if (offSum < 1.0e-24) break;
        for (size_t p = 0; p < n; ++p) {
            for (size_t q = p + 1; q < n; ++q) {
                const double apq = a[p * n + q];
                if (std::abs(apq) <= 1.0e-18) continue;
                const double app = a[p * n + p];
                const double aqq = a[q * n + q];
                const double phi = 0.5 * std::atan2(2.0 * apq, aqq - app);
                const double c = std::cos(phi);
                const double s = std::sin(phi);
                for (size_t k = 0; k < n; ++k) {
                    const double akp = a[k * n + p];
                    const double akq = a[k * n + q];
                    a[k * n + p] = c * akp - s * akq;
                    a[k * n + q] = s * akp + c * akq;
                }
                for (size_t k = 0; k < n; ++k) {
                    const double apk = a[p * n + k];
                    const double aqk = a[q * n + k];
                    a[p * n + k] = c * apk - s * aqk;
                    a[q * n + k] = s * apk + c * aqk;
                }
                for (size_t k = 0; k < n; ++k) {
                    const double vkp = v[k * n + p];
                    const double vkq = v[k * n + q];
                    v[k * n + p] = c * vkp - s * vkq;
                    v[k * n + q] = s * vkp + c * vkq;
                }
            }
        }
    }
    eigenvalues.resize(n);
    eigenvectors.resize(n * n);
    for (size_t i = 0; i < n; ++i) eigenvalues[i] = a[i * n + i];
    // Sort eigenvalues descending, with deterministic column swaps.
    std::vector<size_t> order(n);
    for (size_t i = 0; i < n; ++i) order[i] = i;
    std::stable_sort(order.begin(), order.end(), [&](size_t lhs, size_t rhs) {
        if (eigenvalues[lhs] != eigenvalues[rhs])
            return eigenvalues[lhs] > eigenvalues[rhs];
        return lhs < rhs;
    });
    for (size_t col = 0; col < n; ++col) {
        const size_t source = order[col];
        double maxAbs = 0.0;
        size_t pivotRow = 0;
        for (size_t row = 0; row < n; ++row) {
            const double component = v[row * n + source];
            if (std::abs(component) > maxAbs) {
                maxAbs = std::abs(component);
                pivotRow = row;
            }
        }
        const double sign = v[pivotRow * n + source] < 0.0 ? -1.0 : 1.0;
        for (size_t row = 0; row < n; ++row)
            eigenvectors[col * n + row] = sign * v[row * n + source];
        eigenvalues[col] = a[source * n + source];
    }
    return true;
}

bool ReferenceCorrelationMatrix::invertMatrix(const std::vector<double>& matrix,
                                              size_t n,
                                              std::vector<double>& inverse,
                                              std::string* error) {
    if (matrix.size() != n * n)
        return fail(error, "matrix inverse size mismatch");
    std::vector<double> augmented(n * 2u * n, 0.0);
    for (size_t r = 0; r < n; ++r) {
        for (size_t c = 0; c < n; ++c) {
            augmented[r * 2u * n + c] = matrix[r * n + c];
            augmented[r * 2u * n + n + c] = r == c ? 1.0 : 0.0;
        }
    }
    for (size_t col = 0; col < n; ++col) {
        size_t pivot = col;
        double pivotAbs = 0.0;
        for (size_t row = col; row < n; ++row) {
            const double value =
                std::abs(augmented[row * 2u * n + col]);
            if (value > pivotAbs) {
                pivotAbs = value;
                pivot = row;
            }
        }
        if (!(pivotAbs > 1.0e-12))
            return fail(error, "matrix is singular for inversion");
        if (pivot != col) {
            for (size_t c = 0; c < 2u * n; ++c)
                std::swap(augmented[col * 2u * n + c],
                          augmented[pivot * 2u * n + c]);
        }
        const double divisor = augmented[col * 2u * n + col];
        for (size_t c = 0; c < 2u * n; ++c)
            augmented[col * 2u * n + c] /= divisor;
        for (size_t row = 0; row < n; ++row) {
            if (row == col) continue;
            const double factor = augmented[row * 2u * n + col];
            if (factor == 0.0) continue;
            for (size_t c = 0; c < 2u * n; ++c)
                augmented[row * 2u * n + c] -=
                    factor * augmented[col * 2u * n + c];
        }
    }
    inverse.resize(n * n);
    for (size_t r = 0; r < n; ++r)
        for (size_t c = 0; c < n; ++c)
            inverse[r * n + c] = augmented[r * 2u * n + n + c];
    return true;
}
