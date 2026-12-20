#pragma once

#include <cstdint>
#include <vector>

// Truncated matrix SVD of the local volume unfolded along `axis`:
//   axis 0: rows = X samples, columns = Y*Z samples, col = y*n + z
//   axis 1: rows = Y samples, columns = X*Z samples, col = x*n + z
//   axis 2: rows = Z samples, columns = X*Y samples, col = y*n + x
// A[row][col] ~= sum_r left[row,r] * right[r,col].
struct SdfLowRankModel {
    int gridResolution = 0;
    int rank = 0;
    int axis = 0; // 0=X, 1=Y, 2=Z unfolding orientation
    std::vector<float> left;  // gridResolution * rank
    std::vector<float> right; // rank * gridResolution * gridResolution

    bool valid() const {
        if (gridResolution < 2 || rank <= 0 || axis < 0 || axis > 2) return false;
        const size_t rows = static_cast<size_t>(gridResolution);
        const size_t cols = rows * rows;
        return left.size() == rows * static_cast<size_t>(rank) &&
               right.size() == static_cast<size_t>(rank) * cols;
    }
    uint64_t memoryBytes() const {
        return left.size() * sizeof(float) + right.size() * sizeof(float) + 16u;
    }
};
