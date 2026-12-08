#include "WaterMask.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace {

float segmentDistance(const glm::vec2 &p, const glm::vec2 &a,
                      const glm::vec2 &b) {
    const glm::vec2 ab = b - a;
    const float denom = glm::dot(ab, ab);
    const float t = denom > 1e-8f ? glm::clamp(glm::dot(p - a, ab) / denom,
                                               0.0f, 1.0f)
                                  : 0.0f;
    return glm::length(p - (a + ab * t));
}

}  // namespace

WaterMask::WaterMask(const glm::vec2 &minXZ, const glm::vec2 &maxXZ,
                     float cellSize)
    : minXZ_(minXZ), maxXZ_(maxXZ), cellSize_(std::max(cellSize, 1.0f)) {
    const glm::vec2 extent = glm::max(maxXZ_ - minXZ_, glm::vec2(0.0f));
    width_ = std::max(1, static_cast<int>(std::ceil(extent.x / cellSize_)));
    height_ = std::max(1, static_cast<int>(std::ceil(extent.y / cellSize_)));
    cells_.assign(static_cast<size_t>(width_) * static_cast<size_t>(height_), 0);
}

void WaterMask::addRing(std::span<const glm::vec2> ring) {
    if (ring.size() < 3) return;
    vertices_.insert(vertices_.end(), ring.begin(), ring.end());
    ringOffsets_.push_back(vertices_.size());
}

void WaterMask::addPolygon(std::span<const glm::vec2> ring) {
    addRing(ring);
}

void WaterMask::addCorridor(std::span<const glm::vec2> points, float width) {
    if (points.empty()) return;
    Corridor corridor;
    corridor.points.assign(points.begin(), points.end());
    corridor.halfWidth = std::max(width, cellSize_) * 0.5f;
    corridors_.push_back(std::move(corridor));
}

void WaterMask::fillPolygon(size_t ring) {
    const size_t begin = ringOffsets_[ring];
    const size_t end = ringOffsets_[ring + 1];
    const size_t count = end - begin;
    if (count < 3) return;

    std::vector<float> crossings;
    for (int row = 0; row < height_; ++row) {
        const float y = minXZ_.y +
                        (static_cast<float>(row) + 0.5f) * cellSize_;
        crossings.clear();
        for (size_t i = 0; i < count; ++i) {
            const glm::vec2 &a = vertices_[begin + i];
            const glm::vec2 &b = vertices_[begin + (i + 1) % count];
            if ((a.y <= y && b.y > y) || (b.y <= y && a.y > y)) {
                const float t = (y - a.y) / (b.y - a.y);
                crossings.push_back(a.x + t * (b.x - a.x));
            }
        }
        if (crossings.empty()) continue;
        std::sort(crossings.begin(), crossings.end());
        uint8_t *line = cells_.data() + static_cast<size_t>(row) * width_;
        for (size_t i = 0; i + 1 < crossings.size(); i += 2) {
            const int first = static_cast<int>(
                std::ceil((crossings[i] - minXZ_.x) / cellSize_ - 0.5f));
            const int last = static_cast<int>(
                std::floor((crossings[i + 1] - minXZ_.x) / cellSize_ - 0.5f));
            for (int column = std::max(first, 0);
                 column <= std::min(last, width_ - 1); ++column) {
                if (line[column] == 0) {
                    line[column] = 1;
                    ++filled_;
                }
            }
        }
    }
}

void WaterMask::fillCorridor(const Corridor &corridor) {
    const float halfWidth = corridor.halfWidth;
    const auto mark = [&](int column, int row) {
        if (column < 0 || row < 0 || column >= width_ || row >= height_)
            return;
        uint8_t &cell = cells_[static_cast<size_t>(row) *
                                   static_cast<size_t>(width_) +
                               static_cast<size_t>(column)];
        if (cell == 0) {
            cell = 1;
            ++filled_;
        }
    };
    const auto markAround = [&](const glm::vec2 &center) {
        const int firstCol = static_cast<int>(
            std::floor((center.x - halfWidth - minXZ_.x) / cellSize_));
        const int lastCol = static_cast<int>(
            std::ceil((center.x + halfWidth - minXZ_.x) / cellSize_));
        const int firstRow = static_cast<int>(
            std::floor((center.y - halfWidth - minXZ_.y) / cellSize_));
        const int lastRow = static_cast<int>(
            std::ceil((center.y + halfWidth - minXZ_.y) / cellSize_));
        for (int row = std::max(firstRow, 0);
             row <= std::min(lastRow, height_ - 1); ++row) {
            for (int column = std::max(firstCol, 0);
                 column <= std::min(lastCol, width_ - 1); ++column) {
                const glm::vec2 p =
                    minXZ_ + (glm::vec2(static_cast<float>(column),
                                        static_cast<float>(row)) +
                              glm::vec2(0.5f)) *
                                 cellSize_;
                if (glm::length(p - center) <= halfWidth) mark(column, row);
            }
        }
    };

    if (corridor.points.size() == 1) {
        markAround(corridor.points.front());
        return;
    }
    for (size_t i = 0; i + 1 < corridor.points.size(); ++i) {
        const glm::vec2 &a = corridor.points[i];
        const glm::vec2 &b = corridor.points[i + 1];
        const glm::vec2 lo = glm::min(a, b) - glm::vec2(halfWidth);
        const glm::vec2 hi = glm::max(a, b) + glm::vec2(halfWidth);
        const int firstCol = static_cast<int>(
            std::floor((lo.x - minXZ_.x) / cellSize_));
        const int lastCol = static_cast<int>(
            std::ceil((hi.x - minXZ_.x) / cellSize_));
        const int firstRow = static_cast<int>(
            std::floor((lo.y - minXZ_.y) / cellSize_));
        const int lastRow = static_cast<int>(
            std::ceil((hi.y - minXZ_.y) / cellSize_));
        for (int row = std::max(firstRow, 0);
             row <= std::min(lastRow, height_ - 1); ++row) {
            for (int column = std::max(firstCol, 0);
                 column <= std::min(lastCol, width_ - 1); ++column) {
                const glm::vec2 p =
                    minXZ_ + (glm::vec2(static_cast<float>(column),
                                        static_cast<float>(row)) +
                              glm::vec2(0.5f)) *
                                 cellSize_;
                if (segmentDistance(p, a, b) <= halfWidth) mark(column, row);
            }
        }
    }
}

void WaterMask::build() {
    std::fill(cells_.begin(), cells_.end(), 0);
    filled_ = 0;
    for (size_t ring = 0; ring + 1 < ringOffsets_.size(); ++ring)
        fillPolygon(ring);
    for (const Corridor &corridor : corridors_) fillCorridor(corridor);
}

bool WaterMask::contains(float x, float z) const {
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

float WaterMask::coverage() const {
    const size_t total =
        static_cast<size_t>(width_) * static_cast<size_t>(height_);
    return total == 0 ? 0.0f
                      : static_cast<float>(filled_) / static_cast<float>(total);
}
