#include "src/app/controllers/BrickTextRuntime.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

#include <glm/gtc/quaternion.hpp>

namespace {

constexpr double kEpsilon = 1.0e-9;

float hashUnit(uint32_t h) {
    h ^= h >> 16u;
    h *= 0x7feb352du;
    h ^= h >> 15u;
    h *= 0x846ca68bu;
    h ^= h >> 16u;
    return static_cast<float>(h & 0x00FFFFFFu) / 16777215.0f;
}

float smoothstep01(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

}  // namespace

BrickTextRuntime::BrickTextRuntime() {
    configure(Config{});
}

const char* BrickTextRuntime::glyphPattern(char c, int& width) {
    // 5x7 (or 2x7 for the period) block glyphs, top row first.
    switch (c) {
        case 'v':
            width = 5;
            return "10001"
                   "10001"
                   "10001"
                   "10001"
                   "01010"
                   "01010"
                   "00100";
        case '0':
            width = 5;
            return "01110"
                   "10001"
                   "10001"
                   "10001"
                   "10001"
                   "10001"
                   "01110";
        case '.':
            width = 2;
            return "00"
                   "00"
                   "00"
                   "00"
                   "00"
                   "11"
                   "11";
        case '5':
            width = 5;
            return "11111"
                   "10000"
                   "10000"
                   "11110"
                   "00001"
                   "00001"
                   "11110";
        case '1':
            width = 5;
            return "00100"
                   "01100"
                   "00100"
                   "00100"
                   "00100"
                   "00100"
                   "01110";
        default:
            width = 0;
            return nullptr;
    }
}

uint32_t BrickTextRuntime::hashCell(int column, int row, int glyph) {
    uint32_t h = 0x9e3779b9u;
    h ^= static_cast<uint32_t>(column + 131) * 374761393u;
    h ^= static_cast<uint32_t>(row + 17) * 668265263u;
    h ^= static_cast<uint32_t>(glyph + 7) * 2246822519u;
    h ^= h >> 13u;
    h *= 1274126177u;
    h ^= h >> 16u;
    return h;
}

glm::quat BrickTextRuntime::jitterQuaternion(const Cell& cell) {
    // Hand-laid imperfection: tiny yaw/pitch/tilt per brick. Kept small enough
    // that bricks still read as a neat sign and stay inside their mortar cell.
    const glm::quat qYaw = glm::angleAxis(cell.jitterYaw, glm::vec3(0.0f, 1.0f, 0.0f));
    const glm::quat qPitch = glm::angleAxis(cell.jitterPitch, glm::vec3(1.0f, 0.0f, 0.0f));
    const glm::quat qTilt = glm::angleAxis(cell.jitterTilt, glm::vec3(0.0f, 0.0f, 1.0f));
    return glm::normalize(qYaw * qPitch * qTilt);
}

void BrickTextRuntime::setBounds(DynamicSdfBodyGpu& body,
                                 const glm::vec3& halfExtents,
                                 const glm::quat& rotation) {
    const glm::mat3 r = glm::mat3_cast(rotation);
    const glm::mat3 absR(glm::abs(r[0]), glm::abs(r[1]), glm::abs(r[2]));
    const glm::vec3 worldHalf = absR * halfExtents + glm::vec3(0.004f);
    const glm::vec3 pos(body.posType.x, body.posType.y, body.posType.z);
    body.boundsMin = glm::vec4(pos - worldHalf, 0.0f);
    body.boundsMax = glm::vec4(pos + worldHalf, 0.0f);
}

BrickTextRuntime::Layout BrickTextRuntime::buildLayout(const Config& config) {
    Layout layout;
    // First pass: glyph widths and total columns.
    int cursor = 0;
    int glyphIndex = 0;
    struct GlyphSpan {
        char glyph;
        int width;
        int startColumn;
        int index;
    };
    std::vector<GlyphSpan> spans;
    for (size_t i = 0; i < config.text.size(); ++i) {
        const char c = config.text[i];
        int width = 0;
        const char* pattern = glyphPattern(c, width);
        if (!pattern || width <= 0) continue;
        if (!spans.empty()) cursor += 1;  // one column between glyphs
        spans.push_back({c, width, cursor, glyphIndex++});
        cursor += width;
    }
    layout.columns = cursor;
    if (layout.columns <= 0) return layout;

    const float cellW = std::max(config.cellWidth, 0.05f);
    const float cellH = std::max(config.cellHeight, 0.05f);
    for (const GlyphSpan& span : spans) {
        int width = 0;
        const char* pattern = glyphPattern(span.glyph, width);
        if (!pattern) continue;
        for (int patternRow = 0; patternRow < kGlyphRows; ++patternRow) {
            const int rowFromBottom = kGlyphRows - 1 - patternRow;
            for (int col = 0; col < span.width; ++col) {
                if (pattern[patternRow * span.width + col] != '1') continue;
                Cell cell;
                cell.column = span.startColumn + col;
                cell.rowFromBottom = rowFromBottom;
                cell.columnWithinGlyph = col;
                cell.glyphIndex = span.index;
                cell.seed = hashCell(cell.column, rowFromBottom, span.index);
                cell.centerX = config.origin.x +
                    (static_cast<float>(cell.column) + 0.5f -
                     static_cast<float>(layout.columns) * 0.5f) * cellW;
                cell.cellBottomY = config.origin.y +
                    static_cast<float>(rowFromBottom) * cellH;
                const float u = hashUnit(cell.seed);
                const float v = hashUnit(cell.seed ^ 0x68bc21ebu);
                const float w = hashUnit(cell.seed ^ 0x02e5be93u);
                cell.jitterYaw = (u - 0.5f) * 0.035f;
                cell.jitterPitch = (v - 0.5f) * 0.022f;
                cell.jitterTilt = (w - 0.5f) * 0.016f;
                layout.cells.push_back(cell);
            }
        }
    }
    // Stable row-major order: each row lays bricks strictly left-to-right and
    // rows stack bottom-to-top.
    std::sort(layout.cells.begin(), layout.cells.end(),
              [](const Cell& a, const Cell& b) {
                  if (a.rowFromBottom != b.rowFromBottom)
                      return a.rowFromBottom < b.rowFromBottom;
                  if (a.column != b.column) return a.column < b.column;
                  return a.glyphIndex < b.glyphIndex;
              });
    int order = 0;
    int currentRow = -1;
    for (Cell& cell : layout.cells) {
        if (cell.rowFromBottom != currentRow) {
            currentRow = cell.rowFromBottom;
            order = 0;
        }
        cell.orderInRow = order++;
        const float rowStart = config.startTime +
            static_cast<float>(cell.rowFromBottom) * config.rowInterval;
        const float horiz = layout.columns > 1
            ? static_cast<float>(cell.column) /
                  static_cast<float>(layout.columns - 1)
            : 0.0f;
        cell.mortarStart = rowStart + horiz * config.mortarSweep;
        cell.brickStart = rowStart + config.brickStartOffset +
            static_cast<float>(cell.orderInRow) * config.brickStagger;
    }
    layout.brickCount = layout.cells.size();
    uint64_t fp = 1469598103934665603ull;
    for (const Cell& c : layout.cells) {
        fp ^= (static_cast<uint64_t>(c.column + 1) << 32u) ^
              (static_cast<uint64_t>(c.rowFromBottom + 1) << 8u) ^
              static_cast<uint64_t>(c.seed);
        fp *= 1099511628211ull;
    }
    layout.fingerprint = fp;
    return layout;
}

void BrickTextRuntime::configure(const Config& config) {
    config_ = config;
    config_.cellWidth = std::max(config_.cellWidth, 0.05f);
    config_.cellHeight = std::max(config_.cellHeight, 0.05f);
    config_.joint = std::clamp(config_.joint, 0.0f,
                               std::min(config_.cellWidth, config_.cellHeight) * 0.45f);
    config_.brickDepth = std::max(config_.brickDepth, 0.02f);
    config_.mortarDepth = std::max(config_.mortarDepth, 0.02f);
    config_.rowInterval = std::max(config_.rowInterval, 0.02f);
    config_.mortarDuration = std::max(config_.mortarDuration, 0.01f);
    config_.brickDuration = std::max(config_.brickDuration, 0.01f);
    config_.brickStagger = std::max(config_.brickStagger, 0.0f);

    Layout layout = buildLayout(config_);
    cells_ = layout.cells;
    columns_ = layout.columns;
    layoutFingerprint_ = layout.fingerprint;
    error_.clear();
    if (cells_.empty()) error_ = "no supported glyphs in \"" + config_.text + "\"";

    double finish = 0.0;
    for (const Cell& cell : cells_) {
        finish = std::max(finish, static_cast<double>(cell.mortarStart) +
                                      config_.mortarDuration);
        finish = std::max(finish, static_cast<double>(cell.brickStart) +
                                      config_.brickDuration);
    }
    finishTime_ = finish;
    bodies_.reserve(cells_.size() * 2u + 4u);
    planes_.clear();
    update(0.0);
}

void BrickTextRuntime::update(double timeSeconds) {
    bodies_.clear();
    planes_.clear();
    visibleBricks_ = 0;
    visibleMortar_ = 0;
    if (cells_.empty()) return;

    const double t = std::max(0.0, timeSeconds);
    const Config& c = config_;
    const float halfCellW = c.cellWidth * 0.5f;
    const float halfCellH = c.cellHeight * 0.5f;
    const float mortarHalfZ = c.mortarDepth * 0.5f;
    const std::vector<Cell>& cells = cells_;

    // Emit mortar first, then bricks, iterating in stable cell order. Each
    // cell only contributes bodies once its own animation has started, so the
    // early frames stay cheap and the final frame carries the full sign.
    for (const Cell& cell : cells) {
        // ── Mortar backing: rises upward from the row baseline ──
        const double mortarU =
            (t - static_cast<double>(cell.mortarStart)) / c.mortarDuration;
        if (mortarU > 0.0) {
            const float u = static_cast<float>(std::clamp(mortarU, 0.0, 1.0));
            const float grow = std::clamp(std::sqrt(u), 0.0f, 1.0f);
            // Ease-out vertical fill from 4% to 100% of the cell height.
            const float s = 0.04f + 0.96f * smoothstep01(grow);
            const float halfX = halfCellW + 0.004f;
            const float halfY = halfCellH * s;
            const float bottomY = cell.cellBottomY - 0.004f;
            const float centerY = bottomY + halfY;
            const float centerZ = c.origin.z - c.mortarBackOffset;
            DynamicSdfBodyGpu body{};
            body.posType = glm::vec4(cell.centerX, centerY, centerZ, 0.0f);
            body.rot = glm::vec4(0.0f, 0.0f, 0.0f, 1.0f);
            const glm::vec3 halfExtents(halfX, halfY, mortarHalfZ);
            body.shape = glm::vec4(c.mortarBevel, halfExtents);
            setBounds(body, halfExtents, glm::quat(1.0f, 0.0f, 0.0f, 0.0f));
            body.meta = glm::uvec4(cell.seed, static_cast<uint32_t>(cell.rowFromBottom),
                                   static_cast<uint32_t>(cell.column),
                                   DynamicSdfBodyGpu::kMortarBlock);
            bodies_.push_back(body);
            ++visibleMortar_;
        }

        // ── Clay brick: drops in after its mortar is in place ──
        const double brickU =
            (t - static_cast<double>(cell.brickStart)) / c.brickDuration;
        if (brickU > 0.0) {
            const float u = static_cast<float>(std::clamp(brickU, 0.0, 1.0));
            const float fallT = smoothstep01(u / 0.74f);
            const float offsetY = c.brickDropHeight * (1.0f - fallT) *
                                  (1.0f - fallT);
            // One small damped settle bounce after touchdown.
            float bounce = 0.0f;
            if (u > 0.74f) {
                const float b = (u - 0.74f) / 0.26f;
                bounce = std::sin(b * 3.14159265f) * (1.0f - b) * 0.035f;
            }
            const float appear = 0.72f + 0.28f * smoothstep01(u / 0.22f);
            const glm::quat rot = jitterQuaternion(cell);
            const glm::vec3 halfExtents(halfCellW - c.joint,
                                        halfCellH - c.joint,
                                        c.brickDepth * 0.5f);
            const glm::vec3 scaledHalf = halfExtents * appear;
            const float centerY = cell.cellBottomY + halfCellH + offsetY + bounce;
            const float centerZ = c.origin.z + c.brickFrontOffset;
            DynamicSdfBodyGpu body{};
            body.posType = glm::vec4(cell.centerX, centerY, centerZ, 0.0f);
            body.rot = glm::vec4(rot.x, rot.y, rot.z, rot.w);
            body.shape = glm::vec4(c.brickBevel, scaledHalf);
            setBounds(body, scaledHalf, rot);
            body.meta = glm::uvec4(cell.seed, static_cast<uint32_t>(cell.rowFromBottom),
                                   static_cast<uint32_t>(cell.column),
                                   DynamicSdfBodyGpu::kBrickBlock);
            bodies_.push_back(body);
            ++visibleBricks_;
        }
    }
}
