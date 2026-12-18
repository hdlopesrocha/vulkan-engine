#include "src/geometry/geodata/ForestMask.hpp"

#include <algorithm>
#include <cmath>

ForestMask::ForestMask(const glm::vec2 &minXZ, const glm::vec2 &maxXZ,
                       float cellSize)
    : minXZ_(minXZ), maxXZ_(maxXZ), cellSize_(std::max(cellSize, 1.0f)) {
    const glm::vec2 extent = glm::max(maxXZ_ - minXZ_, glm::vec2(0.0f));
    width_ = std::max(1, static_cast<int>(std::ceil(extent.x / cellSize_)));
    height_ = std::max(1, static_cast<int>(std::ceil(extent.y / cellSize_)));
    cells_.assign(static_cast<size_t>(width_) * static_cast<size_t>(height_), 0);
}

void ForestMask::addRing(std::span<const glm::vec2> ring) {
    if (ring.size() < 3) return;
    vertices_.insert(vertices_.end(), ring.begin(), ring.end());
    ringOffsets_.push_back(vertices_.size());
}

void ForestMask::build() {
    std::fill(cells_.begin(), cells_.end(), 0);
    filled_ = 0;
    integral_.clear();
    if (vertices_.empty() || width_ <= 0 || height_ <= 0) return;

    std::vector<float> crossings;
    for (int row = 0; row < height_; ++row) {
        // Test at the cell centre. A polygon edge exactly on the centre is
        // handled by the strict half-open rule below (standard even-odd scan).
        const float y = minXZ_.y + (static_cast<float>(row) + 0.5f) * cellSize_;
        crossings.clear();
        for (size_t ring = 0; ring + 1 < ringOffsets_.size(); ++ring) {
            const size_t begin = ringOffsets_[ring];
            const size_t end = ringOffsets_[ring + 1];
            const size_t count = end - begin;
            if (count < 3) continue;
            for (size_t i = 0; i < count; ++i) {
                const glm::vec2 &a = vertices_[begin + i];
                const glm::vec2 &b = vertices_[begin + (i + 1) % count];
                if ((a.y <= y && b.y > y) || (b.y <= y && a.y > y)) {
                    const float t = (y - a.y) / (b.y - a.y);
                    crossings.push_back(a.x + t * (b.x - a.x));
                }
            }
        }
        if (crossings.empty()) continue;
        std::sort(crossings.begin(), crossings.end());
        for (size_t i = 0; i + 1 < crossings.size(); i += 2) {
            const int first = static_cast<int>(
                std::ceil((crossings[i] - minXZ_.x) / cellSize_ - 0.5f));
            const int last = static_cast<int>(
                std::floor((crossings[i + 1] - minXZ_.x) / cellSize_ - 0.5f));
            const int from = std::max(first, 0);
            const int to = std::min(last, width_ - 1);
            uint8_t *line = cells_.data() + static_cast<size_t>(row) * width_;
            for (int column = from; column <= to; ++column) {
                if (line[column] == 0) {
                    line[column] = 1;
                    ++filled_;
                }
            }
        }
    }

    // Summed-area table. A uint64 sum holds 2^64 woodland cells, far past any
    // scene crop, so the per-rectangle arithmetic below cannot overflow.
    const int stride = width_ + 1;
    integral_.assign(static_cast<size_t>(stride) *
                         static_cast<size_t>(height_ + 1),
                     0);
    for (int row = 0; row < height_; ++row) {
        uint64_t rowSum = 0;
        for (int column = 0; column < width_; ++column) {
            rowSum += cells_[static_cast<size_t>(row) * static_cast<size_t>(width_) +
                             static_cast<size_t>(column)];
            integral_[static_cast<size_t>(row + 1) * static_cast<size_t>(stride) +
                      static_cast<size_t>(column + 1)] =
                integral_[static_cast<size_t>(row) * static_cast<size_t>(stride) +
                          static_cast<size_t>(column + 1)] +
                rowSum;
        }
    }
}

bool ForestMask::contains(float x, float z) const {
    if (cells_.empty()) return false;
    const float u = (x - minXZ_.x) / cellSize_;
    const float v = (z - minXZ_.y) / cellSize_;
    if (u < 0.0f || v < 0.0f) return false;
    const int column = static_cast<int>(u);
    const int row = static_cast<int>(v);
    if (column >= width_ || row >= height_) return false;
    return cells_[static_cast<size_t>(row) * static_cast<size_t>(width_) +
                  static_cast<size_t>(column)] != 0;
}

float ForestMask::coverage(float x, float z, float radius) const {
    if (integral_.empty() || radius <= 0.0f) return 0.0f;
    const auto clampInt = [](int value, int low, int high) {
        return std::clamp(value, low, high);
    };
    const int firstColumn = clampInt(
        static_cast<int>(std::floor((x - radius - minXZ_.x) / cellSize_)), 0,
        width_ - 1);
    const int lastColumn = clampInt(
        static_cast<int>(std::floor((x + radius - minXZ_.x) / cellSize_)), 0,
        width_ - 1);
    const int firstRow = clampInt(
        static_cast<int>(std::floor((z - radius - minXZ_.y) / cellSize_)), 0,
        height_ - 1);
    const int lastRow = clampInt(
        static_cast<int>(std::floor((z + radius - minXZ_.y) / cellSize_)), 0,
        height_ - 1);
    if (lastColumn < firstColumn || lastRow < firstRow) return 0.0f;

    const int stride = width_ + 1;
    const auto sum = [&](int column, int row) {
        return integral_[static_cast<size_t>(row) * static_cast<size_t>(stride) +
                         static_cast<size_t>(column)];
    };
    const uint64_t total = sum(lastColumn + 1, lastRow + 1) -
                           sum(firstColumn, lastRow + 1) -
                           sum(lastColumn + 1, firstRow) +
                           sum(firstColumn, firstRow);
    const uint64_t candidates = static_cast<uint64_t>(lastColumn - firstColumn + 1) *
                                static_cast<uint64_t>(lastRow - firstRow + 1);
    return static_cast<float>(total) / static_cast<float>(candidates);
}

float ForestMask::coverage() const {
    const size_t total = static_cast<size_t>(width_) * static_cast<size_t>(height_);
    return total == 0 ? 0.0f
                      : static_cast<float>(filled_) / static_cast<float>(total);
}
