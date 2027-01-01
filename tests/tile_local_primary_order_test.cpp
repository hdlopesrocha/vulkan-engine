// CPU contract test for Task M7 opt-in tile-local primary ordering.
// Verifies default-off env parsing, eligibility/fallback, transient 2D Morton
// tile key/instance mapping, exact once-per-pixel permutation, deterministic
// within-tile row-major order and scheduled work/instrumentation counts.
// No GPU production path is modified by this test.

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <vector>

#include "src/render/passes/octree/TileLocalPrimaryOrder.hpp"

namespace {

int failures = 0;
int checks = 0;

void check(bool ok, const char* message) {
    ++checks;
    if (!ok) {
        ++failures;
        std::fprintf(stderr, "FAIL: %s\n", message);
    }
}

void checkOrdering(uint32_t width, uint32_t height, const char* label) {
    check(TileLocalPrimaryOrder::supportedDimensions(width, height), label);
    const std::vector<uint32_t> order =
        TileLocalPrimaryOrder::buildPixelVisitOrder(width, height);
    const size_t expected =
        static_cast<size_t>(width) * static_cast<size_t>(height);
    check(order.size() == expected, "pixel visit count == width*height");
    check(TileLocalPrimaryOrder::coveredPixelCount(width, height) == expected,
          "covered pixel counter == width*height");
    if (order.size() != expected) return;
    std::vector<uint8_t> seen(expected, 0u);
    for (uint32_t p : order) {
        if (p >= expected || seen[p]) {
            check(false, "each pixel mapped exactly once with no duplicates");
            return;
        }
        seen[p] = 1u;
    }
    check(true, "each pixel mapped exactly once with no duplicates");
    bool allSeen = std::all_of(seen.begin(), seen.end(),
                               [](uint8_t v) { return v != 0u; });
    check(allSeen, "no dropped pixels");

    uint32_t prevKey = 0u;
    bool first = true;
    uint32_t validTiles = 0u;
    for (uint32_t inst = 0u; inst < TileLocalPrimaryOrder::kPaddedInstanceCount;
         ++inst) {
        uint32_t tx = 0u;
        uint32_t ty = 0u;
        if (!TileLocalPrimaryOrder::decodeInstance(inst, width, height, tx, ty))
            continue;
        const uint32_t key = TileLocalPrimaryOrder::tileMortonKey(tx, ty);
        if (key != inst) {
            check(false, "instance index equals tile Morton key");
            return;
        }
        if (!first && key <= prevKey) {
            check(false, "valid tiles in strictly ascending Morton order");
            return;
        }
        first = false;
        prevKey = key;
        ++validTiles;
    }
    check(true, "instance index equals tile Morton key");
    check(true, "valid tiles in strictly ascending Morton order");
    check(validTiles == TileLocalPrimaryOrder::tilesX(width) *
                            TileLocalPrimaryOrder::tilesY(height),
          "valid tile count matches ceil dimensions");
    check(validTiles == TileLocalPrimaryOrder::validTileCount(width, height),
          "valid tile work counter matches enumeration");
}

}  // namespace

int main() {
    // Default-off environment contract.
    check(!TileLocalPrimaryOrder::envEnabled(nullptr),
          "unset env is default off");
    check(!TileLocalPrimaryOrder::envEnabled("0"),
          "env=0 is default off");
    check(!TileLocalPrimaryOrder::envEnabled(""),
          "empty env is default off");
    check(!TileLocalPrimaryOrder::envEnabled("true"),
          "non-1 env remains off");
    check(TileLocalPrimaryOrder::envEnabled("1"),
          "env=1 enables opt-in path");

    // Eligibility and fallback contract.
    check(TileLocalPrimaryOrder::kTileSize == 16u, "tile size fixed 16");
    check(TileLocalPrimaryOrder::kMaxDimension == 2048u,
          "padded max dimension 2048");
    check(TileLocalPrimaryOrder::kPaddedInstanceCount == 16384u,
          "16384 padded tile instances");
    check(TileLocalPrimaryOrder::kVerticesPerTile == 6u,
          "six vertices per tile quad");
    check(!TileLocalPrimaryOrder::supportedDimensions(0u, 720u),
          "zero width rejected");
    check(!TileLocalPrimaryOrder::supportedDimensions(1280u, 0u),
          "zero height rejected");
    check(!TileLocalPrimaryOrder::supportedDimensions(2049u, 720u),
          "width >2048 rejected/fallback");
    check(!TileLocalPrimaryOrder::supportedDimensions(1280u, 2049u),
          "height >2048 rejected/fallback");
    check(TileLocalPrimaryOrder::supportedDimensions(1280u, 720u),
          "1280x720 eligible");
    check(TileLocalPrimaryOrder::supportedDimensions(2048u, 2048u),
          "2048x2048 max eligible");
    check(TileLocalPrimaryOrder::useTileLocal(true, true, 1280u, 720u),
          "enabled ready eligible size uses tile-local path");
    check(!TileLocalPrimaryOrder::useTileLocal(false, true, 1280u, 720u),
          "disabled flag falls back to baseline");
    check(!TileLocalPrimaryOrder::useTileLocal(true, false, 1280u, 720u),
          "missing pipeline falls back to baseline");
    check(!TileLocalPrimaryOrder::useTileLocal(true, true, 2049u, 720u),
          "unsupported extent falls back to baseline");

    // Transient 2D Morton key orientation.
    check(TileLocalPrimaryOrder::tileMortonKey(0u, 0u) == 0u,
          "tile (0,0) key 0");
    check(TileLocalPrimaryOrder::tileMortonKey(1u, 0u) == 1u,
          "tile x even bit");
    check(TileLocalPrimaryOrder::tileMortonKey(0u, 1u) == 2u,
          "tile y odd bit");
    check(TileLocalPrimaryOrder::tileMortonKey(1u, 1u) == 3u,
          "tile (1,1) key 3");
    check(TileLocalPrimaryOrder::tileMortonKey(2u, 0u) == 4u,
          "tile x bit1 key bit2");
    check(TileLocalPrimaryOrder::tileMortonKey(79u, 44u) <
              TileLocalPrimaryOrder::kPaddedInstanceCount,
          "valid tile key lies in padded instance field");

    // Fixed 1280x720 production capture resolution: 80x45 tiles = 3600 valid
    // from 16384 padded instances; first tile is row-major pixels 0..15 etc.
    {
        const uint32_t w = 1280u;
        const uint32_t h = 720u;
        check(TileLocalPrimaryOrder::tilesX(w) == 80u, "80 tiles x");
        check(TileLocalPrimaryOrder::tilesY(h) == 45u, "45 tiles y");
        check(TileLocalPrimaryOrder::validTileCount(w, h) == 3600u,
              "3600 valid tiles");
        check(TileLocalPrimaryOrder::coveredPixelCount(w, h) == 921600u,
              "921600 covered pixels");
        check(TileLocalPrimaryOrder::vertexInvocationCount() == 98304u,
              "98304 scheduled vertex invocations");
        const std::vector<uint32_t> order =
            TileLocalPrimaryOrder::buildPixelVisitOrder(w, h);
        check(order.size() == 921600u, "1280x720 exact 921600 pixels");
        bool firstTileRowMajor = true;
        for (uint32_t y = 0u; y < 16u; ++y) {
            for (uint32_t x = 0u; x < 16u; ++x) {
                if (order[static_cast<size_t>(y) * 16u + x] != y * w + x) {
                    firstTileRowMajor = false;
                    break;
                }
            }
        }
        check(firstTileRowMajor, "within-tile order is deterministic row-major");
        // Second valid tile is (1,0) (Morton key 1), starting at pixel 16.
        check(order[256] == 16u, "second tile (1,0) starts at pixel x=16");
        uint32_t decodedX = 0u;
        uint32_t decodedY = 0u;
        check(TileLocalPrimaryOrder::decodeInstance(1u, w, h, decodedX,
                                                    decodedY) &&
                  decodedX == 1u && decodedY == 0u,
              "instance 1 decodes to tile (1,0)");
        check(!TileLocalPrimaryOrder::decodeInstance(
                  TileLocalPrimaryOrder::tileMortonKey(80u, 0u), w, h,
                  decodedX, decodedY),
              "padded instance outside screen is skipped");
    }

    checkOrdering(13u, 7u, "non-multiple edge 13x7");
    checkOrdering(17u, 33u, "non-multiple edge 17x33");
    checkOrdering(1280u, 720u, "production 1280x720");
    checkOrdering(1u, 1u, "single pixel");

    // Unsupported dimensions return empty fallback order.
    check(TileLocalPrimaryOrder::buildPixelVisitOrder(2049u, 720u).empty(),
          "unsupported width returns empty fallback");
    check(TileLocalPrimaryOrder::buildPixelVisitOrder(0u, 720u).empty(),
          "zero width returns empty fallback");
    check(TileLocalPrimaryOrder::validTileCount(2049u, 720u) == 0u,
          "unsupported extent has zero valid-tile work");
    check(TileLocalPrimaryOrder::coveredPixelCount(0u, 720u) == 0u,
          "zero extent has zero covered pixels");

    std::printf("tile_local_primary_order_test: %d checks, %d failures\n",
                checks, failures);
    return failures == 0 ? 0 : 1;
}
