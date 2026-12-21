#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/render/passes/octree/DynamicSdfRecord.hpp"

// Deterministic time-authored dynamic SDF scene for the "v0.5.0" brick-sign
// cinematic. The text is authored as chunky block glyphs on a run-bond-like
// cell grid: each filled cell owns a mortar backing block (revealed row by row
// from bottom to top, growing upward) followed by one clay brick that drops
// into place left-to-right. Everything is emitted as analytic rounded-box
// dynamic SDF records (kBrickBlock / kMortarBlock); no mesh or generated SDF
// array is produced.
class BrickTextRuntime {
public:
    struct Config {
        std::string text = "v0.5.0";
        // Bottom-centre of the word in world space; the sign faces +Z.
        glm::vec3 origin{0.0f, 6.1f, 0.0f};
        float cellWidth = 1.62f;
        float cellHeight = 1.34f;
        float joint = 0.09f;       // half-width of the mortar gap around a brick
        float brickDepth = 0.95f;  // full front-to-back brick depth
        float mortarDepth = 0.58f;
        float brickFrontOffset = 0.11f;
        float mortarBackOffset = 0.30f;
        float brickBevel = 0.035f;
        float mortarBevel = 0.012f;
        // Placement schedule (local sequence seconds).
        float startTime = 0.10f;
        float rowInterval = 0.38f;
        float mortarDuration = 0.14f;
        float mortarSweep = 0.06f;
        float brickStartOffset = 0.05f;
        float brickStagger = 0.018f;
        float brickDuration = 0.18f;
        float brickDropHeight = 0.75f;
    };

    static constexpr int kGlyphRows = 7;

    BrickTextRuntime();

    void configure(const Config& config);
    const Config& config() const { return config_; }

    // Rebuilds the visible analytic body list for `timeSeconds` (negative is
    // treated as the start of the shot). Safe to call every frame.
    void update(double timeSeconds);

    const std::vector<DynamicSdfBodyGpu>& bodies() const { return bodies_; }
    const std::vector<glm::vec4>& planes() const { return planes_; }
    size_t brickCount() const { return cells_.size(); }
    size_t mortarCount() const { return cells_.size(); }
    uint32_t visibleBricks() const { return visibleBricks_; }
    uint32_t visibleMortar() const { return visibleMortar_; }
    double finishTime() const { return finishTime_; }
    const std::string& error() const { return error_; }

private:
    struct Cell {
        int column = 0;
        int rowFromBottom = 0;
        int orderInRow = 0;
        int columnWithinGlyph = 0;
        int glyphIndex = 0;
        uint32_t seed = 0u;
        float centerX = 0.0f;
        float cellBottomY = 0.0f;
        float brickStart = 0.0f;
        float mortarStart = 0.0f;
        float jitterYaw = 0.0f;
        float jitterPitch = 0.0f;
        float jitterTilt = 0.0f;
    };

    struct Layout {
        std::vector<Cell> cells;
        int columns = 0;
        uint64_t fingerprint = 0u;
        size_t brickCount = 0;
    };

    static const char* glyphPattern(char c, int& width);
    static Layout buildLayout(const Config& config);
    static uint32_t hashCell(int column, int row, int glyph);
    static glm::quat jitterQuaternion(const Cell& cell);
    static void setBounds(DynamicSdfBodyGpu& body, const glm::vec3& halfExtents,
                          const glm::quat& rotation);

    Config config_;
    std::vector<Cell> cells_;
    std::vector<DynamicSdfBodyGpu> bodies_;
    std::vector<glm::vec4> planes_;
    int columns_ = 0;
    uint64_t layoutFingerprint_ = 0u;
    double finishTime_ = 0.0;
    uint32_t visibleBricks_ = 0;
    uint32_t visibleMortar_ = 0;
    std::string error_;
};
