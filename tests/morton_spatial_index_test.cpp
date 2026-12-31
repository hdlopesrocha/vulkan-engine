// CPU-only acceptance suite for Task A of Phase 6B: canonical Morton spatial
// index, octree path conversion, hierarchical prefix intervals, world lattice
// mapping, ChunkKey/manifest integration and optional fixed cyclic ordering.
// No Vulkan/GPU/app code is compiled or linked.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <optional>
#include <random>
#include <set>
#include <span>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/math/Common.hpp"
#include "src/core/math/geometry/BoundingCube.hpp"
#include "src/geometry/octree/morton/ChunkMortonMapping.hpp"
#include "src/geometry/octree/morton/MortonCode.hpp"
#include "src/geometry/octree/morton/MortonInterval.hpp"
#include "src/geometry/octree/morton/MortonLattice.hpp"
#include "src/geometry/octree/morton/MortonOrder.hpp"
#include "src/geometry/octree/morton/MortonTraversalOrder.hpp"
#include "src/geometry/octree/residency/ChunkKey.hpp"
#include "src/geometry/octree/residency/ChunkStoreManifest.hpp"

namespace {

int checks = 0;
int failures = 0;

void check(bool condition, const char* what) {
    ++checks;
    if (!condition) {
        ++failures;
        std::fprintf(stderr, "FAIL: %s\n", what);
    }
}

std::uint64_t rngState = 0x9e3779b97f4a7c15ull;

std::uint64_t nextRandom() {
    rngState ^= rngState << 7;
    rngState ^= rngState >> 9;
    rngState ^= rngState << 8;
    return rngState;
}

std::int64_t randomBelow(std::uint64_t limit) {
    return static_cast<std::int64_t>(nextRandom() % limit);
}

bool closeFloat(float a, float b, double tolerance) {
    return std::fabs(static_cast<double>(a) - static_cast<double>(b)) <=
           tolerance;
}

bool cubeMatches(const BoundingCube& a, const BoundingCube& b,
                 double tolerance) {
    const glm::vec3 amin = a.getMin();
    const glm::vec3 bmin = b.getMin();
    const double scale = std::max(1.0, static_cast<double>(b.getLengthX()));
    const double tol = tolerance * scale;
    return std::fabs(static_cast<double>(amin.x) -
                     static_cast<double>(bmin.x)) <= tol &&
           std::fabs(static_cast<double>(amin.y) -
                     static_cast<double>(bmin.y)) <= tol &&
           std::fabs(static_cast<double>(amin.z) -
                     static_cast<double>(bmin.z)) <= tol &&
           std::fabs(static_cast<double>(a.getLengthX()) -
                     static_cast<double>(b.getLengthX())) <= tol;
}

void testMortonIntervalBasics() {
    MortonInterval empty;
    check(!empty.valid(), "default interval is invalid");
    check(empty.count() == 0u, "empty interval count is zero");
    check(!empty.contains(0u), "empty interval contains nothing");
    MortonInterval single = MortonInterval::fromInclusive(7u, 7u);
    check(single.valid(), "single interval valid");
    check(single.count() == 1u, "single interval count is one");
    check(single.contains(7u) && !single.contains(6u) &&
              !single.contains(8u),
          "single interval containment");
    MortonInterval range = MortonInterval::fromInclusive(10u, 20u);
    check(range.count() == 11u, "inclusive range count");
    check(range.contains(10u) && range.contains(20u) &&
              range.contains(15u),
          "inclusive range boundaries contained");
    check(!range.contains(9u) && !range.contains(21u),
          "inclusive range outside rejected");
    check(MortonInterval::fromInclusive(1u, 3u) <
              MortonInterval::fromInclusive(1u, 4u),
          "interval ordering");
    check(MortonInterval::empty() == MortonInterval(),
          "empty factory matches default");
}

void testCanonicalBijectionAndOctants() {
    const auto verifyRoundTrip = [](const glm::i64vec3& local,
                                    std::uint32_t depth) {
        MortonCode code;
        const bool encoded = MortonCode::tryFromLocal(local, depth, code);
        check(encoded, "canonical encode succeeds");
        if (!encoded) return;
        check(code.depth() == depth, "encoded depth matches");
        glm::i64vec3 decoded(0);
        check(code.tryLocal(decoded), "canonical decode succeeds");
        check(decoded == local, "canonical decode matches local coords");
        std::uint64_t fixed = 0;
        check(code.tryFixedCode(depth, fixed), "fixed code at own depth");
        check(fixed == code.canonicalCode(),
              "fixed own-depth code equals canonical code");
        std::uint32_t count = 0;
        const auto path = code.octantPath(count);
        check(count == depth, "octant path length matches depth");
        MortonCode fromPath;
        check(MortonCode::tryFromOctants(
                  std::span<const std::uint8_t>(path.data(), count),
                  fromPath),
              "fromOctants accepts own path");
        check(fromPath == code, "fromOctants round-trips code");
        for (std::uint32_t level = 0; level < depth; ++level) {
            std::uint8_t octant = 0xffu;
            check(code.tryOctantAt(level, octant),
                  "octantAt is in range");
            const std::uint32_t bit = depth - 1u - level;
            const std::uint8_t expected = static_cast<std::uint8_t>(
                (((local.x >> bit) & 1) << 2) |
                (((local.y >> bit) & 1) << 1) |
                ((local.z >> bit) & 1));
            check(octant == expected,
                  "octant digit uses CUBE_CORNERS x/y/z bit order");
        }
        std::uint8_t ignored = 0;
        check(!code.tryOctantAt(depth, ignored),
              "octantAt past depth fails");
    };

    for (std::uint32_t depth = 0; depth <= 3; ++depth) {
        const std::int64_t side = std::int64_t{1} << depth;
        std::set<std::uint64_t> seen;
        for (std::int64_t x = 0; x < side; ++x)
            for (std::int64_t y = 0; y < side; ++y)
                for (std::int64_t z = 0; z < side; ++z) {
                    verifyRoundTrip(glm::i64vec3(x, y, z), depth);
                    MortonCode code;
                    check(MortonCode::tryFromLocal(glm::i64vec3(x, y, z),
                                                   depth, code),
                          "exhaustive small encode");
                    seen.insert(code.canonicalCode());
                }
        const std::size_t expectedCount =
            static_cast<std::size_t>(1u) << (3u * depth);
        check(seen.size() == expectedCount,
              "exhaustive small depth code set is a bijection");
        check(*seen.begin() == 0u && *seen.rbegin() == expectedCount - 1u,
              "exhaustive small code range is dense");
    }

    // Depth 4 remains small enough for a full code-space bijection check.
    {
        std::vector<std::uint8_t> seen(1u << (3u * 4u), 0u);
        std::size_t count = 0;
        for (std::int64_t x = 0; x < 16; ++x)
            for (std::int64_t y = 0; y < 16; ++y)
                for (std::int64_t z = 0; z < 16; ++z) {
                    MortonCode code;
                    const bool ok = MortonCode::tryFromLocal(
                        glm::i64vec3(x, y, z), 4u, code);
                    check(ok, "depth-4 exhaustive encode succeeds");
                    if (ok && code.canonicalCode() < seen.size()) {
                        check(seen[code.canonicalCode()] == 0u,
                              "depth-4 code unique");
                        seen[code.canonicalCode()] = 1u;
                        ++count;
                    }
                }
        check(count == (1u << 12u), "depth-4 full 4096 bijection count");
    }

    // Random sampled round-trips at every depth up to the 21-level limit.
    for (std::uint32_t depth = 0; depth <= MortonCode::kMaxDepth; ++depth) {
        const std::uint64_t side = std::uint64_t{1} << depth;
        for (int sample = 0; sample < 32; ++sample) {
            const glm::i64vec3 local(
                randomBelow(side), randomBelow(side), randomBelow(side));
            verifyRoundTrip(local, depth);
        }
        const std::int64_t maxCoord =
            static_cast<std::int64_t>(side - 1u);
        MortonCode maxCode;
        check(MortonCode::tryFromLocal(
                  glm::i64vec3(maxCoord, maxCoord, maxCoord), depth, maxCode),
              "max coordinate at depth succeeds");
        if (depth == MortonCode::kMaxDepth) {
            check(maxCode.canonicalCode() == MortonCode::kMaxFixedCode,
                  "max depth max coordinate reaches max fixed code");
        }
    }

    const std::array<std::uint8_t, 3> path{4u, 0u, 7u};
    MortonCode pathCode;
    check(MortonCode::tryFromOctants(path, pathCode),
          "explicit octant path accepted");
    check(pathCode.depth() == 3u, "explicit path depth");
    for (std::uint32_t i = 0; i < path.size(); ++i) {
        std::uint8_t octant = 0;
        check(pathCode.tryOctantAt(i, octant) && octant == path[i],
              "explicit path digit preserved");
    }
    glm::i64vec3 local(0);
    check(pathCode.tryLocal(local), "path code decodes local");
    check(local == glm::i64vec3(5, 1, 1), "path digits decode to lattice");
    MortonCode rebuilt;
    check(MortonCode::tryFromLocal(local, 3u, rebuilt) &&
              rebuilt == pathCode,
          "path and coordinate encode agree");

    const std::array<std::uint8_t, 2> invalidPath{1u, 8u};
    check(!MortonCode::tryFromOctants(invalidPath, rebuilt),
          "octant > 7 rejected");
    std::array<std::uint8_t, MortonCode::kMaxDepth + 1> tooLong{};
    check(!MortonCode::tryFromOctants(tooLong, rebuilt),
          "path longer than max depth rejected");
    check(MortonCode::tryFromOctants(std::span<const std::uint8_t>(), rebuilt),
          "empty octant path is root");
    check(rebuilt.isRoot() && rebuilt.depth() == 0u &&
              rebuilt.canonicalCode() == 0u,
          "empty path equals root");
    check(MortonCode::root() == rebuilt, "root factory matches empty path");

    MortonCode out = MortonCode::root();
    check(!MortonCode::tryFromLocal(glm::i64vec3(-1, 0, 0), 1u, out),
          "negative local x rejected");
    check(!MortonCode::tryFromLocal(glm::i64vec3(0, -1, 0), 1u, out),
          "negative local y rejected");
    check(!MortonCode::tryFromLocal(glm::i64vec3(0, 0, -1), 1u, out),
          "negative local z rejected");
    check(!MortonCode::tryFromLocal(glm::i64vec3(2, 0, 0), 1u, out),
          "local x at limit rejected");
    check(!MortonCode::tryFromLocal(glm::i64vec3(0, 2, 0), 1u, out),
          "local y at limit rejected");
    check(!MortonCode::tryFromLocal(glm::i64vec3(0, 0, 2), 1u, out),
          "local z at limit rejected");
    check(!MortonCode::tryFromLocal(glm::i64vec3(0, 0, 0),
                                    MortonCode::kMaxDepth + 1u, out),
          "depth > max rejected");
    check(MortonCode::tryFromLocal(
              glm::i64vec3(std::int64_t{1} << 20, 0, 0), 21u, out),
          "high-bit depth-21 coordinate accepted");

    MortonCode child;
    check(pathCode.tryChild(5u, child), "tryChild accepted");
    check(child.depth() == 4u, "child depth increments");
    check(pathCode.isAncestorOf(child) && pathCode.isPrefixOf(child),
          "parent is ancestor/prefix of child");
    check(!pathCode.isAncestorOf(pathCode) && pathCode.isPrefixOf(pathCode),
          "self is prefix not strict ancestor");
    check(!child.isAncestorOf(pathCode), "child is not ancestor of parent");
    MortonCode parent;
    check(child.tryParent(parent) && parent == pathCode,
          "parent round-trips child");
    check(!MortonCode::root().tryParent(parent), "root has no parent");
    check(!pathCode.tryChild(8u, child), "tryChild rejects octant 8");
    MortonCode deep = MortonCode::root();
    for (std::uint32_t i = 0; i < MortonCode::kMaxDepth; ++i) {
        MortonCode next;
        check(deep.tryChild(static_cast<std::uint8_t>(i % 8u), next),
              "child append succeeds up to max depth");
        deep = next;
    }
    check(deep.depth() == MortonCode::kMaxDepth, "reached max depth");
    check(!deep.tryChild(0u, child), "child append past max depth rejected");
    MortonCode ancestor;
    check(pathCode.tryAncestorAt(1u, ancestor),
          "ancestor truncation accepted");
    check(ancestor.depth() == 1u && ancestor.isAncestorOf(pathCode),
          "ancestor truncation prefix");
    check(!pathCode.tryAncestorAt(4u, ancestor),
          "ancestor deeper than key rejected");
    check(pathCode.tryAncestorAt(3u, ancestor) && ancestor == pathCode,
          "ancestor at own depth copies key");
    std::uint64_t outFixed = 0;
    check(!pathCode.tryFixedCode(2u, outFixed),
          "fixed code below key depth rejected");
    check(pathCode.tryFixedCode(MortonCode::kMaxDepth, outFixed),
          "fixed code at max depth accepted");
    check((outFixed ==
           (pathCode.canonicalCode()
            << (3u * (MortonCode::kMaxDepth - pathCode.depth())))),
          "fixed code pads low bits with zeros");
    check(!pathCode.tryFixedCode(MortonCode::kMaxDepth + 1u, outFixed),
          "fixed code past max depth rejected");

    MortonCode p0, p1, p00, p01, p7;
    check(MortonCode::tryFromOctants(
              std::array<std::uint8_t, 1>{0u}, p0) &&
              MortonCode::tryFromOctants(
                  std::array<std::uint8_t, 1>{1u}, p1) &&
              MortonCode::tryFromOctants(
                  std::array<std::uint8_t, 2>{0u, 0u}, p00) &&
              MortonCode::tryFromOctants(
                  std::array<std::uint8_t, 2>{0u, 1u}, p01) &&
              MortonCode::tryFromOctants(
                  std::array<std::uint8_t, 1>{7u}, p7),
          "paths for comparator created");
    std::vector<MortonCode> ordered = {p7, p01, p1, p00, p0};
    std::sort(ordered.begin(), ordered.end());
    check(ordered.size() == 5u && ordered[0] == p0 && ordered[1] == p00 &&
              ordered[2] == p01 && ordered[3] == p1 && ordered[4] == p7,
          "spatial comparator orders ancestor-first sibling order");
}

void testTraversalOrderAndPrefixIntervals() {
    const MortonTraversalOrder canonical = MortonTraversalOrder::canonical();
    const MortonTraversalOrder cyclic = MortonTraversalOrder::cyclicDepth();
    const MortonTraversalOrder gray = MortonTraversalOrder::cyclicGrayCode();
    const MortonTraversalOrder defaultOrder;
    check(canonical.isCanonical() && defaultOrder.isCanonical(),
          "default traversal order is canonical/off");
    check(!cyclic.isCanonical() &&
              cyclic.order() == MortonOrder::CyclicDepth,
          "cyclic depth traversal order is explicit opt-in");
    check(!gray.isCanonical() &&
              gray.order() == MortonOrder::CyclicGrayCode,
          "cyclic Gray-code order is explicit opt-in");
    check(MortonTraversalOrder(MortonOrder::Canonical).isCanonical(),
          "explicit canonical order");
    check(std::strcmp(mortonOrderName(MortonOrder::Canonical),
                      "Canonical") == 0 &&
              std::strcmp(mortonOrderName(MortonOrder::CyclicDepth),
                          "CyclicDepth") == 0 &&
              std::strcmp(mortonOrderName(MortonOrder::CyclicGrayCode),
                          "CyclicGrayCode") == 0,
          "MortonOrder names");

    const std::array<std::uint8_t, 8> grayCycle = {0u, 1u, 3u, 2u,
                                                   6u, 7u, 5u, 4u};
    for (std::size_t i = 0; i < grayCycle.size(); ++i) {
        const glm::ivec3 a = CUBE_CORNERS[grayCycle[i]];
        const glm::ivec3 b =
            CUBE_CORNERS[grayCycle[(i + 1u) % grayCycle.size()]];
        const int manhattan = std::abs(a.x - b.x) + std::abs(a.y - b.y) +
                              std::abs(a.z - b.z);
        check(manhattan == 1, "Gray-code cycle octants are face-adjacent");
        check(gray.spatialDigit(0u, static_cast<std::uint8_t>(i)) ==
                  grayCycle[i],
              "cyclic Gray-code order digit maps to cycle octant");
        check(gray.orderDigit(5u, grayCycle[i]) ==
                  static_cast<std::uint8_t>(i),
              "cyclic Gray-code order digit is depth-independent");
        MortonCode code;
        check(MortonCode::tryFromOctants(
                  std::array<std::uint8_t, 1>{grayCycle[i]}, code),
              "Gray-code octant code");
    }

    for (const MortonTraversalOrder& order :
         {canonical, cyclic, gray}) {
        for (std::uint32_t depth = 0; depth <= 6; ++depth) {
            for (std::uint8_t spatial = 0; spatial < 8u; ++spatial) {
                const std::uint8_t digit = order.orderDigit(depth, spatial);
                check(digit < 8u, "order digit in 0..7");
                check(order.spatialDigit(depth, digit) == spatial,
                      "order/spatial digit inverse");
                if (order.isCanonical()) {
                    check(digit == spatial,
                          "canonical order digit is identity");
                }
                if (order.order() == MortonOrder::CyclicDepth) {
                    const std::uint8_t period =
                        order.orderDigit(depth + 3u, spatial);
                    check(period == digit,
                          "cyclic depth digit has period 3");
                }
            }
            std::set<std::uint8_t> uniqueDigits;
            for (std::uint8_t spatial = 0; spatial < 8u; ++spatial)
                uniqueDigits.insert(order.orderDigit(depth, spatial));
            check(uniqueDigits.size() == 8u,
                  "order digit is a bijection of 0..7 per depth");
        }
    }
    check(cyclic.orderDigit(0u, 4u) == 4u,
          "cyclic XYZ depth 0 leaves octant 4");
    check(cyclic.orderDigit(1u, 4u) == 1u,
          "cyclic YZX depth 1 maps +X octant to digit 1");
    check(cyclic.orderDigit(2u, 4u) == 2u,
          "cyclic ZXY depth 2 maps +X octant to digit 2");
    check(cyclic.orderDigit(3u, 4u) == 4u,
          "cyclic period returns to XYZ at depth 3");

    // Exhaustive prefix contiguity at target depth 3 for all orders.
    for (const MortonTraversalOrder& order :
         {canonical, cyclic, gray}) {
        constexpr std::uint32_t kTarget = 3;
        for (std::uint32_t depth = 0; depth <= kTarget; ++depth) {
            const std::uint64_t side = std::uint64_t{1} << depth;
            const std::uint64_t span =
                std::uint64_t{1} << (kTarget - depth);
            for (std::uint64_t x = 0; x < side; ++x)
                for (std::uint64_t y = 0; y < side; ++y)
                    for (std::uint64_t z = 0; z < side; ++z) {
                        MortonCode key;
                        check(MortonCode::tryFromLocal(
                                  glm::i64vec3(
                                      static_cast<std::int64_t>(x),
                                      static_cast<std::int64_t>(y),
                                      static_cast<std::int64_t>(z)),
                                  depth, key),
                              "prefix key encode");
                        MortonInterval interval;
                        check(order.tryInterval(key, kTarget, interval),
                              "prefix interval created");
                        check(interval.valid(), "prefix interval valid");
                        check(interval.count() ==
                                  (std::uint64_t{1} << (3u * (kTarget - depth))),
                              "prefix interval count matches subtree size");
                        std::uint64_t orderedCode = 0;
                        check(order.tryOrderedCode(key, kTarget, orderedCode),
                              "ordered code for prefix key");
                        check(interval.contains(orderedCode),
                              "prefix interval contains its own code");
                        std::vector<std::uint64_t> members;
                        members.reserve(span * span * span);
                        for (std::uint64_t dx = 0; dx < span; ++dx)
                            for (std::uint64_t dy = 0; dy < span; ++dy)
                                for (std::uint64_t dz = 0; dz < span; ++dz) {
                                    MortonCode descendant;
                                    check(MortonCode::tryFromLocal(
                                              glm::i64vec3(
                                                  static_cast<std::int64_t>(
                                                      (x << (kTarget - depth)) + dx),
                                                  static_cast<std::int64_t>(
                                                      (y << (kTarget - depth)) + dy),
                                                  static_cast<std::int64_t>(
                                                      (z << (kTarget - depth)) + dz)),
                                              kTarget, descendant),
                                          "descendant encode");
                                    std::uint64_t dCode = 0;
                                    check(order.tryOrderedCode(
                                              descendant, kTarget, dCode),
                                          "descendant ordered code");
                                    if (interval.contains(dCode))
                                        members.push_back(dCode);
                                }
                        std::sort(members.begin(), members.end());
                        bool contiguous = members.size() == interval.count();
                        if (contiguous && !members.empty()) {
                            if (members.front() != interval.first() ||
                                members.back() != interval.last())
                                contiguous = false;
                            for (std::size_t i = 1; contiguous && i < members.size();
                                 ++i) {
                                if (members[i] != members[i - 1u] + 1u)
                                    contiguous = false;
                            }
                        }
                        check(members.size() == interval.count(),
                              "interval contains exactly descendant set");
                        check(contiguous,
                              "prefix interval is contiguous with no gaps");
                    }
        }
        // Child intervals partition parent interval and follow order digits.
        for (std::uint32_t depth = 0; depth < 4; ++depth) {
            MortonCode parent;
            check(MortonCode::tryFromLocal(glm::i64vec3(0, 0, 0), depth,
                                           parent),
                  "partition parent created");
            constexpr std::uint32_t kTarget = 6;
            MortonInterval parentInterval;
            check(order.tryInterval(parent, kTarget, parentInterval),
                  "parent interval");
            std::array<MortonInterval, 8> children{};
            check(order.tryChildIntervals(parent, kTarget, children),
                  "child intervals");
            std::uint64_t covered = 0;
            std::array<std::uint8_t, 8> orderedOctants{};
            check(order.tryOrderedChildOctants(parent, orderedOctants),
                  "ordered child octants");
            std::uint64_t expectedFirst = parentInterval.first();
            for (std::size_t i = 0; i < 8u; ++i) {
                const std::uint8_t octant = orderedOctants[i];
                const MortonInterval& ci = children[octant];
                check(ci.valid(), "child interval valid");
                check(ci.first() == expectedFirst,
                      "ordered child intervals contiguous in order");
                expectedFirst = ci.last() + 1u;
                covered += ci.count();
                MortonCode child;
                check(parent.tryChild(octant, child),
                      "child key appended");
                MortonInterval direct;
                check(order.tryChildInterval(parent, octant, kTarget,
                                             direct) &&
                          direct == ci,
                      "child interval query matches array");
                MortonInterval parentFromChild;
                check(order.tryParentInterval(child, kTarget, parentFromChild) &&
                          parentFromChild == parentInterval,
                      "parent interval query round-trips child");
                std::uint64_t childOrdered = 0;
                check(order.tryOrderedCode(child, kTarget, childOrdered) &&
                          ci.contains(childOrdered),
                      "child interval contains child ordered code");
            }
            check(covered == parentInterval.count(),
                  "child intervals partition parent interval");
            check(expectedFirst - 1u == parentInterval.last(),
                  "child intervals end at parent interval last");
            for (std::size_t i = 1; i < orderedOctants.size(); ++i) {
                check(order.orderDigit(depth, orderedOctants[i - 1]) <=
                          order.orderDigit(depth, orderedOctants[i]),
                      "ordered child octants ascending by order digit");
            }
            check(!order.tryParentInterval(MortonCode::root(), kTarget,
                                           parentInterval),
                  "root has no parent interval");
        }
    }
}

void testTraversalOrderRejectionsAndDeterminism() {
    const MortonTraversalOrder canonical = MortonTraversalOrder::canonical();
    MortonCode key;
    check(MortonCode::tryFromOctants(
              std::array<std::uint8_t, 2>{1u, 2u}, key),
          "determinism key created");
    std::uint64_t code = 0;
    MortonInterval interval;
    check(!canonical.tryOrderedCode(key, 1u, code),
          "ordered code below key depth rejected");
    check(!canonical.tryOrderedCode(key, 22u, code),
          "ordered code above max depth rejected");
    check(!canonical.tryInterval(key, 1u, interval),
          "interval below key depth rejected");
    check(!canonical.tryInterval(key, 22u, interval),
          "interval above max depth rejected");
    check(!canonical.tryChildInterval(key, 8u, 4u, interval),
          "child interval octant 8 rejected");
    MortonCode deep = MortonCode::root();
    for (std::uint32_t i = 0; i < MortonCode::kMaxDepth; ++i) {
        MortonCode next;
        (void)deep.tryChild(0u, next);
        deep = next;
    }
    check(!canonical.tryChildInterval(deep, 0u, MortonCode::kMaxDepth,
                                      interval),
          "child interval at max depth rejected");
    std::array<MortonInterval, 8> childIntervals{};
    check(!canonical.tryChildIntervals(deep, MortonCode::kMaxDepth,
                                       childIntervals),
          "child intervals at max depth rejected");
    std::array<std::uint8_t, 8> octants{};
    check(!canonical.tryOrderedChildOctants(deep, octants),
          "ordered child octants at max depth rejected");
    check(deep.depth() == MortonCode::kMaxDepth,
          "deep path reaches max depth");
    MortonCode rejectedChild;
    check(!deep.tryChild(1u, rejectedChild),
          "max depth child rejected");

    std::vector<MortonCode> keys;
    for (std::uint32_t i = 0; i < 200u; ++i) {
        MortonCode sample;
        const std::uint32_t depth = i % 8u;
        const std::uint64_t side = std::uint64_t{1} << depth;
        check(MortonCode::tryFromLocal(
                  glm::i64vec3(randomBelow(side), randomBelow(side),
                               randomBelow(side)),
                  depth, sample),
              "determinism sample encode");
        keys.push_back(sample);
    }
    MortonCode pairAncestor, pairDescendant;
    (void)MortonCode::tryFromOctants(
        std::array<std::uint8_t, 1>{2u}, pairAncestor);
    (void)pairAncestor.tryChild(1u, pairDescendant);
    keys.push_back(pairAncestor);
    keys.push_back(pairDescendant);

    for (const MortonTraversalOrder& order :
         {MortonTraversalOrder::canonical(),
          MortonTraversalOrder::cyclicDepth(),
          MortonTraversalOrder::cyclicGrayCode()}) {
        auto sortKeys = [&](std::vector<MortonCode> input) {
            std::sort(input.begin(), input.end(),
                      [&](const MortonCode& a, const MortonCode& b) {
                          return order.compare(a, b) ==
                                 std::strong_ordering::less;
                      });
            return input;
        };
        const std::vector<MortonCode> forward = sortKeys(keys);
        std::vector<MortonCode> reversed = keys;
        std::reverse(reversed.begin(), reversed.end());
        const std::vector<MortonCode> backward = sortKeys(reversed);
        std::vector<MortonCode> shuffled = keys;
        std::mt19937 rng(12345u);
        std::shuffle(shuffled.begin(), shuffled.end(), rng);
        const std::vector<MortonCode> shuffledSorted = sortKeys(shuffled);
        check(forward == backward && forward == shuffledSorted,
              "sort order independent of insertion order");
        std::size_t posAncestor = 0;
        std::size_t posDescendant = 0;
        for (std::size_t i = 0; i < forward.size(); ++i) {
            if (forward[i] == pairAncestor) posAncestor = i;
            if (forward[i] == pairDescendant) posDescendant = i;
        }
        check(posAncestor < posDescendant,
              "hierarchical order puts ancestor before descendant");
        for (std::size_t i = 1; i < forward.size(); ++i) {
            check(order.compare(forward[i - 1], forward[i]) !=
                      std::strong_ordering::greater,
                  "sorted order is non-decreasing");
        }
    }
    for (std::size_t i = 0; i < keys.size(); ++i) {
        for (std::size_t j = 0; j < keys.size(); j += 17u) {
            check(canonical.compare(keys[i], keys[j]) ==
                      keys[i].compareSpatial(keys[j]),
                  "canonical traversal compare matches spatial compare");
        }
    }
}

void testMortonLatticeAndRootExpansion() {
    check(!MortonLattice::create(glm::vec3(0.0f),
                                 std::numeric_limits<float>::quiet_NaN(), 4u)
               .has_value(),
          "NaN root length rejected");
    check(!MortonLattice::create(glm::vec3(0.0f), 0.0f, 4u).has_value(),
          "zero root length rejected");
    check(!MortonLattice::create(glm::vec3(0.0f), -1.0f, 4u).has_value(),
          "negative root length rejected");
    check(!MortonLattice::create(
               glm::vec3(std::numeric_limits<float>::infinity(), 0.0f, 0.0f),
               4.0f, 4u)
               .has_value(),
          "infinite root origin rejected");
    check(!MortonLattice::create(glm::vec3(0.0f), 4.0f,
                                 MortonCode::kMaxDepth + 1u)
               .has_value(),
          "depth beyond Morton limit rejected");
    check(!MortonLattice().valid(), "default lattice is invalid");

    const glm::vec3 rootMin(-10.0f, -2.0f, -30.0f);
    const float rootLength = 16.0f;
    const std::uint32_t maxDepth = 4u;
    const std::optional<MortonLattice> latticeOpt =
        MortonLattice::create(rootMin, rootLength, maxDepth);
    check(latticeOpt.has_value(), "lattice factory succeeds");
    if (!latticeOpt) return;
    const MortonLattice& lattice = *latticeOpt;
    check(lattice.valid() && lattice.maxDepth() == maxDepth,
          "lattice metadata");
    check(closeFloat(lattice.cellEdgeLength(0u), 16.0f, 1e-9) &&
              closeFloat(lattice.cellEdgeLength(4u), 1.0f, 1e-9) &&
              closeFloat(lattice.cellEdgeLength(2u), 4.0f, 1e-9),
          "lattice cell edges are dyadic");

    for (std::int64_t x = 0; x < 16; ++x)
        for (std::int64_t y = 0; y < 16; y += 3)
            for (std::int64_t z = 0; z < 16; z += 5) {
                MortonCode viaLattice, direct;
                check(lattice.tryEncodeLocal(glm::i64vec3(x, y, z), 4u,
                                             viaLattice) &&
                          MortonCode::tryFromLocal(glm::i64vec3(x, y, z), 4u,
                                                   direct) &&
                          viaLattice == direct,
                      "lattice local encode equals canonical code");
            }
    MortonCode out;
    check(!lattice.tryEncodeLocal(glm::i64vec3(16, 0, 0), 4u, out),
          "lattice local encode rejects overflow");
    check(!lattice.tryEncodeLocal(glm::i64vec3(0, 0, 0), 5u, out),
          "lattice local encode rejects depth > max");

    MortonCode cell;
    check(lattice.tryEncodeLocal(glm::i64vec3(5, 7, 3), 3u, cell),
          "cell encode at depth 3");
    glm::vec3 boundsMin(0.0f);
    float boundsLength = 0.0f;
    check(lattice.tryCellBounds(cell, boundsMin, boundsLength),
          "cell bounds decode");
    check(closeFloat(boundsMin.x, 0.0f, 1e-5) &&
              closeFloat(boundsMin.y, 12.0f, 1e-5) &&
              closeFloat(boundsMin.z, -24.0f, 1e-5) &&
              closeFloat(boundsLength, 2.0f, 1e-5),
          "cell bounds decode values");
    BoundingCube cellCube;
    check(lattice.tryCellBoundingCube(cell, cellCube),
          "cell bounding cube decode");
    check(cubeMatches(cellCube, BoundingCube(boundsMin, boundsLength), 1e-6),
          "cell bounding cube matches bounds");
    MortonCode deeper;
    check(!lattice.tryEncodeLocal(glm::i64vec3(5, 7, 9), 5u, deeper),
          "encode local rejects depth > max");
    check(MortonCode::tryFromLocal(glm::i64vec3(0, 0, 0), 5u, deeper),
          "depth-5 key constructed directly");
    check(!lattice.tryCellBounds(deeper, boundsMin, boundsLength),
          "bounds decode rejects depth > max key");

    struct PointCase {
        glm::vec3 point;
        std::uint32_t depth;
        bool expectOk;
        glm::i64vec3 local;
    };
    const PointCase pointCases[] = {
        {glm::vec3(-10.0f, -2.0f, -30.0f), 4u, true, {0, 0, 0}},
        {glm::vec3(-10.0f, -2.0f, -29.99f), 4u, true, {0, 0, 0}},
        {glm::vec3(-9.0f, -1.0f, -29.0f), 4u, true, {1, 1, 1}},
        {glm::vec3(5.999f, 13.999f, -15.0f), 4u, true, {15, 15, 15}},
        {glm::vec3(6.0f, -2.0f, -30.0f), 4u, false, {}},
        {glm::vec3(-10.01f, -2.0f, -30.0f), 4u, false, {}},
        {glm::vec3(std::numeric_limits<float>::quiet_NaN(), 0.0f, 0.0f),
         4u, false, {}},
        {glm::vec3(0.0f, 0.0f, -20.0f), 2u, true, {2, 0, 2}},
    };
    for (const PointCase& pointCase : pointCases) {
        MortonCode pointCode;
        const bool ok = lattice.tryWorldPointCell(
            pointCase.point, pointCase.depth, pointCode);
        check(ok == pointCase.expectOk,
              "world point containment matches expectation");
        if (ok && pointCase.expectOk) {
            glm::i64vec3 decoded(0);
            check(pointCode.tryLocal(decoded) && decoded == pointCase.local,
                  "world point floor maps to expected local cell");
        }
    }
    check(!lattice.tryWorldPointCell(glm::vec3(0.0f), 5u, out),
          "world point lookup rejects depth > max");

    const BoundingCube rootCube(rootMin, rootLength);
    std::optional<MortonLattice> cubeLattice =
        MortonLattice::fromBoundingCube(rootCube, maxDepth);
    check(cubeLattice.has_value(), "lattice from BoundingCube");
    if (cubeLattice.has_value()) {
        check(cubeLattice->valid() &&
                  closeFloat(cubeLattice->rootLength(), rootLength, 1e-6),
              "BoundingCube lattice root frame");
    }
    for (std::uint32_t depth = 0; depth <= 3u; ++depth) {
        const std::uint32_t count = 1u << (3u * depth);
        for (std::uint32_t pathBits = 0; pathBits < count; ++pathBits) {
            std::array<std::uint8_t, 3> path{};
            BoundingCube cube = rootCube;
            for (std::uint32_t level = 0; level < depth; ++level) {
                const std::uint32_t shift = 3u * (depth - 1u - level);
                path[level] = static_cast<std::uint8_t>(
                    (pathBits >> shift) & 7u);
                cube = cube.getChild(path[level]);
            }
            MortonCode expected;
            check(MortonCode::tryFromOctants(
                      std::span<const std::uint8_t>(path.data(), depth),
                      expected),
                  "octree path code created");
            MortonCode encoded;
            const bool ok = lattice.tryEncodeCube(cube.getMin(),
                                                  cube.getLengthX(),
                                                  encoded);
            check(ok, "aligned octree cube encodes");
            check(encoded == expected,
                  "aligned cube encode matches CUBE_CORNERS octant path");
            BoundingCube decodedCube;
            check(lattice.tryCellBoundingCube(expected, decodedCube) &&
                      cubeMatches(decodedCube, cube, 1e-5),
                  "decoded cube bounds match getChild cube");
        }
    }
    check(!lattice.tryEncodeCube(rootMin + glm::vec3(0.3f, 0.0f, 0.0f),
                                 1.0f, out),
          "misaligned cube rejected");
    check(!lattice.tryEncodeCube(rootMin, 3.0f, out),
          "non-power-of-two cube length rejected");
    check(!lattice.tryEncodeCube(glm::vec3(7.0f, 0.0f, 0.0f), 1.0f, out),
          "cube outside root rejected");
    check(!lattice.tryEncodeCube(rootMin, -1.0f, out),
          "negative cube length rejected");
    check(!lattice.tryEncodeCube(rootMin, 1.0f, out, -1.0),
          "negative tolerance rejected");

    const glm::vec3 expandOrigin(-4.0f, 3.0f, -9.0f);
    const float expandLength = 8.0f;
    const std::optional<MortonLattice> oldLattice =
        MortonLattice::create(expandOrigin, expandLength, 3u);
    check(oldLattice.has_value(), "expansion lattice created");
    if (!oldLattice) return;
    MortonCode samplePath;
    const std::array<std::uint8_t, 3> sampleOctants{2u, 5u, 1u};
    check(MortonCode::tryFromOctants(sampleOctants, samplePath),
          "expansion sample path");
    glm::vec3 oldMin(0.0f);
    float oldEdge = 0.0f;
    check(oldLattice->tryCellBounds(samplePath, oldMin, oldEdge),
          "expansion old bounds");
    for (std::uint8_t octant = 0; octant < 8u; ++octant) {
        const std::optional<MortonLattice> expanded =
            oldLattice->expandedRoot(octant);
        check(expanded.has_value(), "expanded root created for octant");
        if (!expanded) continue;
        const glm::ivec3 corner = CUBE_CORNERS[octant];
        const glm::vec3 expectedMin =
            expandOrigin - glm::vec3(corner) * expandLength;
        check(closeFloat(expanded->rootMin().x, expectedMin.x, 1e-5) &&
                  closeFloat(expanded->rootMin().y, expectedMin.y, 1e-5) &&
                  closeFloat(expanded->rootMin().z, expectedMin.z, 1e-5) &&
                  closeFloat(expanded->rootLength(), expandLength * 2.0f,
                             1e-5) &&
                  expanded->maxDepth() == 4u,
              "expanded root frame matches Octree::expand geometry");
        std::array<std::uint8_t, 4> newPath{};
        newPath[0] = octant;
        for (std::size_t i = 0; i < sampleOctants.size(); ++i)
            newPath[i + 1u] = sampleOctants[i];
        MortonCode newCode;
        check(MortonCode::tryFromOctants(newPath, newCode),
              "expanded path code");
        MortonCode encodedExpanded;
        check(expanded->tryEncodeCube(oldMin, oldEdge, encodedExpanded) &&
                  encodedExpanded == newCode,
              "expanded lattice encodes old cube with prepended root octant");
        glm::vec3 newMin(0.0f);
        float newEdge = 0.0f;
        check(expanded->tryCellBounds(newCode, newMin, newEdge) &&
                  closeFloat(newMin.x, oldMin.x, 1e-5) &&
                  closeFloat(newMin.y, oldMin.y, 1e-5) &&
                  closeFloat(newMin.z, oldMin.z, 1e-5) &&
                  closeFloat(newEdge, oldEdge, 1e-5),
              "expanded lattice preserves world bounds");
    }
    check(!oldLattice->expandedRoot(8u).has_value(),
          "expansion rejects octant 8");
    std::optional<MortonLattice> maxLattice = MortonLattice::create(
        glm::vec3(0.0f), 1.0f, MortonCode::kMaxDepth);
    check(maxLattice.has_value() &&
              !maxLattice->expandedRoot(0u).has_value(),
          "expansion rejects depth beyond max");
}

ChunkStoreManifest::Spec makeSpec(bool dyadic) {
    ChunkStoreManifest::Spec spec;
    spec.worldId = dyadic ? "morton-dyadic-world" : "morton-fixed-world";
    spec.worldIdHash = ChunkStoreManifest::hashWorldId(spec.worldId);
    spec.latticeOrigin = glm::vec3(-16.0f, 4.0f, -8.0f);
    spec.chunkSize = 8.0f;
    spec.hierarchyPolicy = dyadic
        ? ChunkStoreManifest::HierarchyPolicy::DyadicSubdivision
        : ChunkStoreManifest::HierarchyPolicy::FixedChunkCell;
    spec.rootMin = glm::vec3(-64.0f, -32.0f, -64.0f);
    spec.rootLength = 128.0f;
    spec.defaultGzipLevel = 6;
    spec.layers = {{1u, "Terrain", 0u}, {2u, "Water", 1u}};
    return spec;
}

void testChunkManifestMapping() {
    {
        ChunkStoreManifest::Spec bad = makeSpec(true);
        bad.worldId.clear();
        const ChunkStoreManifest badManifest(bad);
        check(!ChunkMortonMapping::create(badManifest).has_value(),
              "invalid manifest rejected by mapping create");
    }

    const ChunkStoreManifest dyadicManifest =
        ChunkStoreManifest::create(makeSpec(true));
    check(dyadicManifest.validate().ok(), "dyadic manifest valid");
    const std::vector<std::uint8_t> dyadicBytesBefore =
        dyadicManifest.encode();
    const ChunkStoreManifest fixedManifest =
        ChunkStoreManifest::create(makeSpec(false));
    check(fixedManifest.validate().ok(), "fixed manifest valid");
    const std::vector<std::uint8_t> fixedBytesBefore = fixedManifest.encode();

    check(!ChunkMortonMapping::create(dyadicManifest, 10u).has_value(),
          "dyadic windowBits 10 exceeds 21-level depth");
    check(!ChunkMortonMapping::create(fixedManifest, 22u).has_value(),
          "fixed windowBits 22 exceeds max depth");
    check(!ChunkMortonMapping::create(
               dyadicManifest, 0u,
               glm::i64vec3(std::int64_t{1} << 31, 0, 0))
               .has_value(),
          "unsafe grid origin magnitude rejected");

    const std::optional<ChunkMortonMapping> dyadicOpt =
        ChunkMortonMapping::create(dyadicManifest);
    check(dyadicOpt.has_value(), "dyadic mapping default created");
    if (dyadicOpt) {
        const ChunkMortonMapping& mapping = *dyadicOpt;
        check(mapping.windowBits() ==
                  ChunkMortonMapping::kDefaultDyadicWindowBits &&
                  mapping.maxDepth() == 21u,
              "dyadic default window/max depth");
        const std::int64_t half =
            std::int64_t{1} << (mapping.windowBits() - 1u);
        check(mapping.gridOrigin() == glm::i64vec3(-half, -half, -half),
              "dyadic default window is centered");
        check(mapping.lattice().valid() &&
                  mapping.lattice().maxDepth() == 21u,
              "mapping exposes internal lattice");

        struct KeyCase {
            std::uint32_t level;
            std::int32_t x;
            std::int32_t y;
            std::int32_t z;
        };
        std::vector<KeyCase> cases;
        for (std::uint32_t level = 0;
             level <= ChunkStoreManifest::kMaxChunkLevel; ++level) {
            const std::int64_t scale = std::int64_t{1} << level;
            const std::int64_t minGrid = -half * scale;
            const std::int64_t maxGrid =
                minGrid + (std::int64_t{1}
                           << (mapping.windowBits() + level)) - 1;
            check(minGrid >= std::numeric_limits<std::int32_t>::min() &&
                      maxGrid <= std::numeric_limits<std::int32_t>::max(),
                  "dyadic default window grid fits int32");
            cases.push_back({level, static_cast<std::int32_t>(minGrid),
                             static_cast<std::int32_t>(minGrid),
                             static_cast<std::int32_t>(minGrid)});
            cases.push_back({level, 0, -1, 1});
            cases.push_back({level, -3, 2, -5});
            cases.push_back({level, static_cast<std::int32_t>(maxGrid),
                             static_cast<std::int32_t>(maxGrid),
                             static_cast<std::int32_t>(maxGrid)});
        }
        std::set<std::pair<std::uint32_t, std::uint64_t>> canonicalCodes;
        for (const KeyCase& keyCase : cases) {
            ChunkKey key;
            key.worldIdHash = dyadicManifest.worldIdHash();
            key.layerId = 2u;
            key.gridX = keyCase.x;
            key.gridY = keyCase.y;
            key.gridZ = keyCase.z;
            key.chunkLevel = keyCase.level;
            const std::uint64_t hashBefore = key.stableHash();
            MortonCode code;
            std::string error;
            const bool ok = mapping.tryEncodeKey(key, code, &error);
            check(ok, "dyadic chunk key encodes");
            if (!ok) {
                std::fprintf(stderr,
                             "  encode error: %s level=%u grid=%d,%d,%d\n",
                             error.c_str(), keyCase.level, keyCase.x,
                             keyCase.y, keyCase.z);
                continue;
            }
            check(error.empty(), "successful encode leaves error empty");
            check(code.depth() == mapping.windowBits() + keyCase.level,
                  "dyadic key maps to windowBits + chunkLevel depth");
            ChunkKey decoded;
            check(mapping.tryDecodeKey(code, key.layerId, decoded, &error),
                  "dyadic chunk key decodes");
            check(decoded == key, "dyadic key round-trips exactly");
            check(decoded.stableHash() == hashBefore,
                  "mapping does not alter stable key hash");
            glm::vec3 mortonMin(0.0f);
            float mortonLength = 0.0f;
            glm::vec3 manifestMin(0.0f);
            float manifestLength = 0.0f;
            check(mapping.tryWorldBounds(code, mortonMin, mortonLength) &&
                      dyadicManifest.boundsForKey(key, manifestMin,
                                                  manifestLength).success,
                  "Morton and manifest bounds available");
            const double tol =
                1e-4 * std::max(1.0, static_cast<double>(
                                          dyadicManifest.chunkSize()));
            check(std::fabs(static_cast<double>(mortonMin.x) -
                            static_cast<double>(manifestMin.x)) <= tol &&
                      std::fabs(static_cast<double>(mortonMin.y) -
                                static_cast<double>(manifestMin.y)) <= tol &&
                      std::fabs(static_cast<double>(mortonMin.z) -
                                static_cast<double>(manifestMin.z)) <= tol &&
                      std::fabs(static_cast<double>(mortonLength) -
                                static_cast<double>(manifestLength)) <= tol,
                  "Morton decoded bounds match manifest boundsForKey");
            canonicalCodes.emplace(code.depth(), code.canonicalCode());
        }
        check(canonicalCodes.size() == cases.size(),
              "dyadic case codes are unique");

        MortonCode code;
        ChunkKey outside;
        outside.worldIdHash = dyadicManifest.worldIdHash();
        outside.layerId = 1u;
        outside.gridX = static_cast<std::int32_t>(
            -half * (std::int64_t{1} << 12) - 1);
        outside.gridY = 0;
        outside.gridZ = 0;
        outside.chunkLevel = 12u;
        check(!mapping.tryEncodeKey(outside, code),
              "dyadic grid below window rejected");
        MortonCode maxCode;
        ChunkKey maxKey;
        maxKey.worldIdHash = dyadicManifest.worldIdHash();
        maxKey.layerId = 1u;
        maxKey.gridX = static_cast<std::int32_t>(
            -half * (std::int64_t{1} << 12) +
            (std::int64_t{1} << (mapping.windowBits() + 12)) - 1);
        maxKey.gridY = maxKey.gridX;
        maxKey.gridZ = maxKey.gridX;
        maxKey.chunkLevel = 12u;
        check(mapping.tryEncodeKey(maxKey, maxCode),
              "dyadic max window key encodes");
        check(maxCode.depth() == 21u, "dyadic level 12 maps to depth 21");
        ChunkKey decodedMax;
        std::string decodeError;
        check(mapping.tryDecodeKey(maxCode, maxKey.layerId, decodedMax,
                                   &decodeError) &&
                  decodedMax == maxKey,
              "dyadic depth-21 key decodes at chunkLevel 12");
        ChunkKey aboveMax = maxKey;
        ++aboveMax.gridX;
        check(!mapping.tryEncodeKey(aboveMax, code),
              "dyadic grid above window rejected");
        ChunkKey badWorld = maxKey;
        badWorld.worldIdHash ^= 1u;
        check(!mapping.tryEncodeKey(badWorld, code),
              "wrong world id rejected");
        ChunkKey badLayer = maxKey;
        badLayer.layerId = 99u;
        check(!mapping.tryEncodeKey(badLayer, code),
              "unknown layer rejected");
        ChunkKey badLevel = maxKey;
        badLevel.chunkLevel = 13u;
        check(!mapping.tryEncodeKey(badLevel, code),
              "chunkLevel > 12 rejected");
        ChunkKey scratchKey;
        check(!mapping.tryDecodeKey(maxCode, 99u, scratchKey, &decodeError),
              "decode with unknown layer rejected");
        check(!decodeError.empty(), "decode rejection fills diagnostic");
        MortonCode invalidDepth;
        check(MortonCode::tryFromLocal(
                  glm::i64vec3(0, 0, 0), mapping.windowBits() - 1u,
                  invalidDepth),
              "depth below dyadic window constructed");
        check(!mapping.tryDecodeKey(invalidDepth, 1u, scratchKey,
                                    &decodeError),
              "decode depth below dyadic window rejected");
        MortonCode maxDepthCode;
        check(MortonCode::tryFromLocal(glm::i64vec3(0, 0, 0), 21u,
                                       maxDepthCode),
              "max depth code constructed");
        ChunkKey maxDepthKey;
        check(mapping.tryDecodeKey(maxDepthCode, 1u, maxDepthKey,
                                   &decodeError) &&
                  maxDepthKey.chunkLevel == 12u &&
                  maxDepthKey.gridX ==
                      static_cast<std::int32_t>(-half * 4096) &&
                  maxDepthKey.gridY ==
                      static_cast<std::int32_t>(-half * 4096) &&
                  maxDepthKey.gridZ ==
                      static_cast<std::int32_t>(-half * 4096),
              "max depth code decodes to dyadic level-12 window minimum");
    }

    const std::optional<ChunkMortonMapping> fixedOpt =
        ChunkMortonMapping::create(fixedManifest);
    check(fixedOpt.has_value(), "fixed mapping default created");
    if (fixedOpt) {
        const ChunkMortonMapping& mapping = *fixedOpt;
        check(mapping.windowBits() ==
                  ChunkMortonMapping::kDefaultFixedWindowBits &&
                  mapping.maxDepth() ==
                      ChunkMortonMapping::kDefaultFixedWindowBits,
              "fixed default window/depth");
        const std::int64_t half =
            std::int64_t{1} << (mapping.windowBits() - 1u);
        check(mapping.gridOrigin() == glm::i64vec3(-half, -half, -half),
              "fixed default window centered");
        const std::int64_t minGrid = -half;
        const std::int64_t maxGrid = half - 1;
        for (const std::int32_t x : {static_cast<std::int32_t>(minGrid),
                                     -1, 0, 1,
                                     static_cast<std::int32_t>(maxGrid)}) {
            ChunkKey key;
            key.worldIdHash = fixedManifest.worldIdHash();
            key.layerId = 1u;
            key.gridX = x;
            key.gridY = x > minGrid ? -x : -1;
            key.gridZ = x;
            key.chunkLevel = 0u;
            MortonCode code;
            check(mapping.tryEncodeKey(key, code), "fixed key encodes");
            check(code.depth() == mapping.windowBits(),
                  "fixed key depth equals windowBits");
            ChunkKey decoded;
            check(mapping.tryDecodeKey(code, key.layerId, decoded) &&
                      decoded == key,
                  "fixed key round-trips");
            glm::vec3 mortonMin(0.0f);
            float mortonLength = 0.0f;
            glm::vec3 manifestMin(0.0f);
            float manifestLength = 0.0f;
            check(mapping.tryWorldBounds(code, mortonMin, mortonLength) &&
                      fixedManifest.boundsForKey(key, manifestMin,
                                                 manifestLength).success,
                  "fixed bounds available");
            check(closeFloat(mortonMin.x, manifestMin.x, 1e-4 * 8.0) &&
                      closeFloat(mortonMin.y, manifestMin.y, 1e-4 * 8.0) &&
                      closeFloat(mortonMin.z, manifestMin.z, 1e-4 * 8.0) &&
                      closeFloat(mortonLength, manifestLength, 1e-4 * 8.0),
                  "fixed Morton bounds match manifest bounds");
        }
        ChunkKey fixedLevelOne;
        fixedLevelOne.worldIdHash = fixedManifest.worldIdHash();
        fixedLevelOne.layerId = 1u;
        fixedLevelOne.gridX = 0;
        fixedLevelOne.gridY = 0;
        fixedLevelOne.gridZ = 0;
        fixedLevelOne.chunkLevel = 1u;
        MortonCode rejected;
        check(!mapping.tryEncodeKey(fixedLevelOne, rejected),
              "fixed policy rejects level > 0");
        MortonCode wrongDepth;
        check(MortonCode::tryFromLocal(
                  glm::i64vec3(0, 0, 0), mapping.maxDepth() - 1u,
                  wrongDepth),
              "lower-depth key constructed");
        ChunkKey dummy;
        std::string error;
        check(!mapping.tryDecodeKey(wrongDepth, 1u, dummy, &error),
              "fixed policy rejects non-window depth");
    }

    const std::optional<ChunkMortonMapping> explicitMapping =
        ChunkMortonMapping::create(fixedManifest, 5u,
                                   glm::i64vec3(-10, -10, -10));
    check(explicitMapping.has_value(), "explicit fixed window created");
    if (explicitMapping) {
        const ChunkMortonMapping& mapping = *explicitMapping;
        check(mapping.windowBits() == 5u && mapping.maxDepth() == 5u &&
                  mapping.gridOrigin() == glm::i64vec3(-10, -10, -10),
              "explicit window parameters preserved");
        ChunkKey negative;
        negative.worldIdHash = fixedManifest.worldIdHash();
        negative.layerId = 2u;
        negative.gridX = -10;
        negative.gridY = -10;
        negative.gridZ = -10;
        negative.chunkLevel = 0u;
        MortonCode code;
        check(mapping.tryEncodeKey(negative, code) &&
                  code.canonicalCode() == 0u,
              "explicit window lower corner maps to zero local");
        ChunkKey decoded;
        check(mapping.tryDecodeKey(code, 2u, decoded) && decoded == negative,
              "explicit negative key round-trips");
        ChunkKey outOfWindow = negative;
        outOfWindow.gridX = -11;
        check(!mapping.tryEncodeKey(outOfWindow, code),
              "explicit window below origin rejected");
        ChunkKey upper = negative;
        upper.gridX = 21;
        upper.gridY = 21;
        upper.gridZ = 21;
        check(mapping.tryEncodeKey(upper, code),
              "explicit window max grid accepted");
        upper.gridX = 22;
        check(!mapping.tryEncodeKey(upper, code),
              "explicit window above max rejected");
    }

    check(dyadicManifest.encode() == dyadicBytesBefore,
          "dyadic manifest serialization bytes unchanged");
    check(fixedManifest.encode() == fixedBytesBefore,
          "fixed manifest serialization bytes unchanged");

    if (dyadicOpt) {
        const ChunkMortonMapping& mapping = *dyadicOpt;
        std::vector<std::pair<ChunkKey, MortonCode>> entries;
        for (std::uint32_t level = 0; level <= 3u; ++level) {
            for (int i = 0; i < 20; ++i) {
                ChunkKey key;
                key.worldIdHash = dyadicManifest.worldIdHash();
                key.layerId = static_cast<std::uint32_t>((i % 2) + 1);
                key.gridX = static_cast<std::int32_t>(i - 10);
                key.gridY = static_cast<std::int32_t>((i * 3) % 17 - 8);
                key.gridZ = static_cast<std::int32_t>((i * 5) % 13 - 6);
                key.chunkLevel = level;
                MortonCode code;
                check(mapping.tryEncodeKey(key, code),
                      "determinism chunk key encodes");
                entries.emplace_back(key, code);
            }
        }
        for (const MortonTraversalOrder& order :
             {MortonTraversalOrder::canonical(),
              MortonTraversalOrder::cyclicDepth(),
              MortonTraversalOrder::cyclicGrayCode()}) {
            auto sortedOrder =
                [&](std::vector<std::pair<ChunkKey, MortonCode>> input) {
                    std::sort(input.begin(), input.end(),
                              [&](const auto& a, const auto& b) {
                                  return order.compare(a.second, b.second) ==
                                         std::strong_ordering::less;
                              });
                    return input;
                };
            const auto forward = sortedOrder(entries);
            std::vector<std::pair<ChunkKey, MortonCode>> reversed = entries;
            std::reverse(reversed.begin(), reversed.end());
            check(forward == sortedOrder(reversed),
                  "ChunkKey Morton sort independent of insertion order");
        }
    }
}

} // namespace

int main() {
    testMortonIntervalBasics();
    testCanonicalBijectionAndOctants();
    testTraversalOrderAndPrefixIntervals();
    testTraversalOrderRejectionsAndDeterminism();
    testMortonLatticeAndRootExpansion();
    testChunkManifestMapping();
    std::printf("morton_spatial_index_test: %d checks, %d failures\n",
                checks, failures);
    return failures == 0 ? 0 : 1;
}
