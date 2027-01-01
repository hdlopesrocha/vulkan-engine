// CPU-only feasibility prototype for Morton-coherent ray batching (Task M2).
//
// Standalone test/benchmark binary; no Vulkan, no renderer, no production
// raymarch/node-table dependency. Canonical MortonCode is linked read-only and
// used only as a deterministic 3D Morton encoder for transient ray keys.
//
// Evidence is written as JSON + human-readable log under the requested output
// directory. CPU timings and synthetic grouping proxies are evaluated on this
// host only; they are not GPU cache/traversal/frame-time measurements.

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <numeric>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <sched.h>
#include <sys/resource.h>
#include <sys/utsname.h>
#include <sys/types.h>
#include <tuple>
#include <type_traits>
#include <unistd.h>
#include <vector>

#include <glm/glm.hpp>

#include "src/geometry/octree/morton/MortonCode.hpp"

namespace {

constexpr const char* kBenchmarkVersion = "m6-cpu-payload-gather-refinement-v1";
constexpr const char* kGeneratorVersion = "raygen-v1";
constexpr uint32_t kMaxPixelBits = 12;      // 4096 x 4096 coordinate limit
constexpr uint32_t kMaxOriginBits = 12;     // per-axis quantisation limit
constexpr uint32_t kReferenceMetricBits = 10;
constexpr uint32_t kReferenceDirectionBits = 6;
constexpr uint32_t kReferencePrefixDepth = 3;
constexpr uint32_t kSyntheticRecordBytes = 96;   // M1 raymarch node record model
constexpr uint32_t kSyntheticCacheLineBytes = 64;
constexpr uint32_t kSyntheticPageBytes = 4096;
constexpr uint32_t kSyntheticNodeRecords = 1u << 20; // 1,048,576 * 96 B model
constexpr uint32_t kWorkgroupLikeRays = 64;
constexpr uint32_t kNoPixel = 0xFFFFFFFFu;
constexpr uint32_t kNoParent = 0xFFFFFFFFu;

// ---------------------------------------------------------------------------
// Basic deterministic math / RNG / checksum helpers
// ---------------------------------------------------------------------------

struct Vec3d {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
};

Vec3d operator+(const Vec3d& a, const Vec3d& b) {
    return {a.x + b.x, a.y + b.y, a.z + b.z};
}
Vec3d operator-(const Vec3d& a, const Vec3d& b) {
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}
Vec3d operator*(const Vec3d& a, double s) {
    return {a.x * s, a.y * s, a.z * s};
}
double dot(const Vec3d& a, const Vec3d& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
Vec3d cross(const Vec3d& a, const Vec3d& b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z,
            a.x * b.y - a.y * b.x};
}
double length(const Vec3d& a) {
    return std::sqrt(dot(a, a));
}
bool finiteVec(const Vec3d& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}
Vec3d normalizeOrZero(const Vec3d& v) {
    const double len = length(v);
    if (!std::isfinite(len) || len <= 1e-300) return {0.0, 0.0, 0.0};
    return v * (1.0 / len);
}
Vec3d reflectVec(const Vec3d& incident, const Vec3d& normal) {
    return incident - normal * (2.0 * dot(incident, normal));
}
Vec3d refractVec(const Vec3d& incident, const Vec3d& normal, double eta) {
    const double cosI = -dot(incident, normal);
    const double k = 1.0 - eta * eta * (1.0 - cosI * cosI);
    if (k < 0.0) return reflectVec(incident, normal);
    return normalizeOrZero(incident * eta + normal * (eta * cosI - std::sqrt(k)));
}

// SplitMix64 deterministic generator (no wall-clock / platform RNG state).
struct Rng {
    uint64_t state = 0x9e3779b97f4a7c15ull;
    explicit Rng(uint64_t seed) : state(seed ? seed : 0x9e3779b97f4a7c15ull) {}
    uint64_t next() {
        uint64_t z = (state += 0x9e3779b97f4a7c15ull);
        z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
        z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
        return z ^ (z >> 31);
    }
    uint32_t u32() { return static_cast<uint32_t>(next() >> 32); }
    double uniform01() {
        return static_cast<double>(next() >> 11) * (1.0 / 9007199254740992.0);
    }
    double uniform(double lo, double hi) {
        return lo + (hi - lo) * uniform01();
    }
};

uint64_t fnv1aUpdate(uint64_t h, const void* data, size_t bytes) {
    const auto* p = static_cast<const uint8_t*>(data);
    for (size_t i = 0; i < bytes; ++i) {
        h ^= static_cast<uint64_t>(p[i]);
        h *= 1099511628211ull;
    }
    return h;
}
uint64_t fnv1aInit() { return 1469598103934665603ull; }

std::string hex64(uint64_t v) {
    std::ostringstream os;
    os << std::hex << std::setw(16) << std::setfill('0') << v;
    return os.str();
}

uint64_t payloadBytePattern(uint64_t rayId, uint32_t byteIndex) {
    uint64_t z = rayId * 0x9e3779b97f4a7c15ull +
                 static_cast<uint64_t>(byteIndex + 1u) * 0xbf58476d1ce4e5b9ull;
    z ^= z >> 30;
    z *= 0xbf58476d1ce4e5b9ull;
    z ^= z >> 27;
    return static_cast<uint8_t>((z >> 17) ^ (z >> 41) ^ z);
}

std::string jsonEscape(std::string_view s) {
    std::string out;
    out.reserve(s.size() + 8);
    for (char c : s) {
        switch (c) {
        case '\\': out += "\\\\"; break;
        case '"': out += "\\\""; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (static_cast<unsigned char>(c) < 0x20u) {
                char buf[8];
                std::snprintf(buf, sizeof(buf), "\\u%04x",
                              static_cast<unsigned int>(
                                  static_cast<unsigned char>(c)));
                out += buf;
            } else {
                out.push_back(c);
            }
        }
    }
    return out;
}

// ---------------------------------------------------------------------------
// Transient ray descriptor, payload and key model
// ---------------------------------------------------------------------------

enum class RayClass : uint8_t {
    Primary = 0,
    Shadow = 1,
    Reflection = 2,
    Refraction = 3,
    GI = 4,
    Continuation = 5
};
constexpr uint32_t kRayClassCount = 6;

enum class KeyState : uint8_t {
    Valid = 0,
    OutOfFrame = 1,
    Overflow = 2,
    InvalidFrame = 3,
    InvalidInput = 4
};
constexpr uint32_t kKeyStateCount = 5;
constexpr uint32_t kKeyStateBits = 3;

// Offline descriptor. Input ordinal is the vector index; id is a stable unique
// identity preserved independently of generated keys. payload bytes live in a
// separate contiguous vector (not embedded in BatchRay) so stride 0/32/64/96
// and memory accounting are explicit.
struct BatchRay {
    uint64_t id = 0;
    uint32_t pixelX = kNoPixel;
    uint32_t pixelY = kNoPixel;
    uint8_t pixelValid = 0; // primary pixel coordinates present only when 1
    uint8_t rayClass = 0;   // RayClass
    uint8_t rootId = 0;
    uint8_t reserved = 0;
    Vec3d origin;
    Vec3d direction; // expected finite non-zero; datasets store normalised
    float maxDistance = 0.0f;
    uint32_t stepBudget = 0;
    uint32_t parentId = kNoParent;
};
static_assert(sizeof(BatchRay) <= 128, "BatchRay unexpectedly large");

struct Frame {
    bool valid = false;
    Vec3d origin;
    double extent = 0.0; // half-open [origin, origin + extent)
};

struct FrameSet {
    Frame scene;
    std::vector<Frame> roots; // indexed by rootId; empty entry = invalid root
    uint32_t chunkGridPerAxis = 4;

    const Frame* rootFrame(uint8_t rootId) const {
        return rootId < roots.size() ? &roots[rootId] : nullptr;
    }
};

struct QuantizedOrigin {
    KeyState state = KeyState::InvalidInput;
    uint32_t cx = 0;
    uint32_t cy = 0;
    uint32_t cz = 0;
    uint64_t spatialCode = 0;
};

struct DirectionQuantized {
    bool valid = false;
    uint8_t bucket = 0;
};

// M4 compact transient key: every semantic field except the independently
// preserved input ordinal is losslessly encoded in packedKey; spatialCode is
// no longer duplicated (saves 16 B/ray of key writes/reads and working set).
struct RayKey {
    uint64_t packedKey = 0;
    uint64_t inputOrdinal = 0;
};
static_assert(sizeof(RayKey) == 16, "M4 RayKey expected 16 bytes");

struct KeyLayout {
    uint32_t stateBits = kKeyStateBits;
    uint32_t rootBits = 8;
    uint32_t chunkBits = 0;
    uint32_t spatialBits = 0;
    uint32_t directionBits = 0;
    uint32_t classBits = 3;
    uint32_t totalBits() const {
        return stateBits + rootBits + chunkBits + spatialBits +
               directionBits + classBits;
    }
    bool valid() const { return totalBits() <= 64u; }
    constexpr uint32_t classShift() const { return 0u; }
    constexpr uint32_t directionShift() const { return classBits; }
    constexpr uint32_t spatialShift() const {
        return classBits + directionBits;
    }
    constexpr uint32_t chunkShift() const {
        return classBits + directionBits + spatialBits;
    }
    constexpr uint32_t rootShift() const {
        return classBits + directionBits + spatialBits + chunkBits;
    }
    constexpr uint32_t stateShift() const {
        return classBits + directionBits + spatialBits + chunkBits + rootBits;
    }
};

inline uint64_t keyField(const RayKey& k, uint32_t shift, uint32_t bits) {
    if (bits == 0u) return 0u;
    if (bits >= 64u) return k.packedKey >> shift;
    return (k.packedKey >> shift) & ((uint64_t{1} << bits) - 1u);
}
inline uint8_t keyState(const RayKey& k, const KeyLayout& l) {
    return static_cast<uint8_t>(keyField(k, l.stateShift(), l.stateBits));
}
inline uint8_t keyRootId(const RayKey& k, const KeyLayout& l) {
    return static_cast<uint8_t>(keyField(k, l.rootShift(), l.rootBits));
}
inline uint8_t keyChunkId(const RayKey& k, const KeyLayout& l) {
    return static_cast<uint8_t>(keyField(k, l.chunkShift(), l.chunkBits));
}
inline uint64_t keySpatialCode(const RayKey& k, const KeyLayout& l) {
    return keyField(k, l.spatialShift(), l.spatialBits);
}
inline uint8_t keyDirectionBucket(const RayKey& k, const KeyLayout& l) {
    return static_cast<uint8_t>(
        keyField(k, l.directionShift(), l.directionBits));
}
inline uint8_t keyRayClass(const RayKey& k, const KeyLayout& l) {
    return static_cast<uint8_t>(keyField(k, l.classShift(), l.classBits));
}

struct ExpectedKeyFields {
    uint8_t state = 0;
    uint8_t rootId = 0;
    uint8_t chunkId = 0;
    uint64_t spatialCode = 0;
    uint8_t directionBucket = 0;
    uint8_t rayClass = 0;
};
inline ExpectedKeyFields decodeKeyFast(const KeyLayout& l, const RayKey& k) {
    ExpectedKeyFields f;
    f.state = keyState(k, l);
    f.rootId = keyRootId(k, l);
    f.chunkId = keyChunkId(k, l);
    f.spatialCode = keySpatialCode(k, l);
    f.directionBucket = keyDirectionBucket(k, l);
    f.rayClass = keyRayClass(k, l);
    return f;
}

uint64_t lowMask(uint32_t bits) {
    if (bits == 0u) return 0u;
    if (bits >= 64u) return ~uint64_t{0};
    return (uint64_t{1} << bits) - 1u;
}

bool packKeyFields(const KeyLayout& layout, const ExpectedKeyFields& f,
                   uint64_t& outKey) {
    if (!layout.valid()) return false;
    if (f.state >= (1u << layout.stateBits) && layout.stateBits < 8) return false;
    if (layout.rootBits < 8u && f.rootId >= (1u << layout.rootBits)) return false;
    if (layout.chunkBits < 8u && f.chunkId >= (1u << layout.chunkBits)) return false;
    if (layout.classBits < 8u && f.rayClass >= (1u << layout.classBits)) return false;
    if (layout.spatialBits < 64u &&
        f.spatialCode > lowMask(layout.spatialBits))
        return false;
    if (layout.directionBits < 8u &&
        f.directionBucket >= (1u << layout.directionBits) &&
        layout.directionBits != 0u)
        return false;
    if (layout.directionBits == 0u && f.directionBucket != 0u) return false;

    uint64_t key = 0;
    const auto append = [&key](uint64_t field, uint32_t bits) -> bool {
        if (bits == 0u) return true;
        if (bits > 64u) return false;
        key = (key << bits) | (field & lowMask(bits));
        return true;
    };
    if (!append(f.state, layout.stateBits)) return false;
    if (!append(f.rootId, layout.rootBits)) return false;
    if (!append(f.chunkId, layout.chunkBits)) return false;
    if (!append(f.spatialCode, layout.spatialBits)) return false;
    if (!append(f.directionBucket, layout.directionBits)) return false;
    if (!append(f.rayClass, layout.classBits)) return false;
    outKey = key;
    return true;
}

bool decodeKeyFields(const KeyLayout& layout, uint64_t key,
                     ExpectedKeyFields& out) {
    if (!layout.valid()) return false;
    const uint32_t total = layout.totalBits();
    if (total < 64u && key > lowMask(total)) return false;
    struct Field {
        uint32_t bits;
        uint8_t* dst8;
        uint64_t* dst64;
    };
    uint64_t spatial = 0;
    Field fields[] = {
        {layout.stateBits, &out.state, nullptr},
        {layout.rootBits, &out.rootId, nullptr},
        {layout.chunkBits, &out.chunkId, nullptr},
        {layout.spatialBits, nullptr, &spatial},
        {layout.directionBits, &out.directionBucket, nullptr},
        {layout.classBits, &out.rayClass, nullptr},
    };
    uint32_t remaining = total;
    for (const Field& f : fields) {
        if (f.bits == 0u) {
            if (f.dst8) *f.dst8 = 0;
            if (f.dst64) *f.dst64 = 0;
            continue;
        }
        if (remaining < f.bits) return false;
        remaining -= f.bits;
        const uint64_t value = (key >> remaining) & lowMask(f.bits);
        if (f.dst8) {
            if (value > 0xFFu) return false;
            *f.dst8 = static_cast<uint8_t>(value);
        }
        if (f.dst64) *f.dst64 = value;
    }
    out.spatialCode = spatial;
    return true;
}

uint64_t morton2DInterleave(uint32_t x, uint32_t y, uint32_t bits) {
    uint64_t code = 0;
    for (uint32_t b = 0; b < bits; ++b) {
        code |= (static_cast<uint64_t>((x >> b) & 1u) << (2u * b + 1u));
        code |= (static_cast<uint64_t>((y >> b) & 1u) << (2u * b));
    }
    return code;
}

void morton2DSplit(uint64_t code, uint32_t bits, uint32_t& x, uint32_t& y) {
    x = 0;
    y = 0;
    for (uint32_t b = 0; b < bits; ++b) {
        x |= static_cast<uint32_t>((code >> (2u * b + 1u)) & 1u) << b;
        y |= static_cast<uint32_t>((code >> (2u * b)) & 1u) << b;
    }
}

// Bit-spreading helpers for the transient ray-batching keys. They are exact
// replacements for the reference loops (verified against the loops and against
// canonical MortonCode in the correctness suite); canonical MortonCode remains
// the authoritative identity implementation and is still used by the reference
// key generator.
inline uint64_t spreadBits2D12(uint32_t v) {
    uint32_t x = v & 0xFFFu;
    x = (x | (x << 8u)) & 0x00FF00FFu;
    x = (x | (x << 4u)) & 0x0F0F0F0Fu;
    x = (x | (x << 2u)) & 0x33333333u;
    x = (x | (x << 1u)) & 0x55555555u;
    return x;
}

inline uint64_t morton2DInterleaveFast(uint32_t x, uint32_t y) {
    // Match morton2DInterleave(x, y, 12): x on odd bits, y on even bits.
    return (spreadBits2D12(x) << 1) | spreadBits2D12(y);
}

inline uint64_t spreadBits3D21(uint32_t v) {
    uint64_t x = v & 0x1FFFFFu;
    x = (x | (x << 32u)) & 0x1F00000000FFFFull;
    x = (x | (x << 16u)) & 0x1F0000FF0000FFull;
    x = (x | (x << 8u)) & 0x100F00F00F00F00Full;
    x = (x | (x << 4u)) & 0x10C30C30C30C30C3ull;
    x = (x | (x << 2u)) & 0x1249249249249249ull;
    return x;
}

inline uint64_t morton3DInterleaveFast(uint32_t x, uint32_t y, uint32_t z,
                                       uint32_t bits) {
    // Match canonical MortonCode digits: x at digit bit 2, y at bit 1, z at
    // bit 0, with the earliest level in the least-significant 3-bit digit.
    (void)bits; // callers guard bits <= 12 / coordinates < 2^bits
    return (spreadBits3D21(x) << 2) | (spreadBits3D21(y) << 1) |
           spreadBits3D21(z);
}

bool frameIsWellFormed(const Frame& f) {
    return f.valid && finiteVec(f.origin) && std::isfinite(f.extent) &&
           f.extent > 0.0;
}

bool isNormalPowerOfTwo(double x) {
    if (!(std::isfinite(x) && x > 0.0) || !std::isnormal(x)) return false;
    int exp = 0;
    const double frac = std::frexp(x, &exp);
    return frac == 0.5 && std::isfinite(std::ldexp(1.0, exp - 1)) &&
           std::ldexp(1.0, exp - 1) == x;
}

struct PreparedFrame {
    bool wellFormed = false;
    bool pow2Exact = false; // exact power-of-two extent: scaling is bit-exact
    Frame raw;
    double origin[3] = {0.0, 0.0, 0.0};
    double invExtent = 0.0;
};

PreparedFrame prepareFrame(const Frame& f) {
    PreparedFrame p;
    p.raw = f;
    p.wellFormed = frameIsWellFormed(f);
    if (p.wellFormed) {
        p.origin[0] = f.origin.x;
        p.origin[1] = f.origin.y;
        p.origin[2] = f.origin.z;
        p.invExtent = 1.0 / f.extent;
        p.pow2Exact = isNormalPowerOfTwo(f.extent) &&
                      std::isfinite(p.invExtent) &&
                      std::isnormal(p.invExtent);
    }
    return p;
}

// Fast path for finite well-formed frames. Multiplication by a precomputed
// reciprocal is only accepted when the result is comfortably away from every
// half-open frame and cell boundary; near/at any boundary the caller falls
// back to the exact division reference path, preserving the half-open and
// rounding contracts bit-for-bit on arbitrary inputs.
inline bool quantizePreparedAxisFast(double o, double base, double invExtent,
                                     double lim, uint32_t& cell) {
    constexpr double kRelGuard = 1.0e-12;
    constexpr double kCellGuard = 1.0e-9;
    const double rel = (o - base) * invExtent;
    if (!(rel >= kRelGuard && rel < 1.0 - kRelGuard)) return false;
    const double scaled = rel * lim;
    if (!(scaled >= kCellGuard && scaled < lim - kCellGuard)) return false;
    // scaled is finite and non-negative here; truncating toward zero is exact
    // floor and avoids a libm floor call in the hot path.
    const int64_t floored = static_cast<int64_t>(scaled);
    const double frac = scaled - static_cast<double>(floored);
    if (!(frac >= kCellGuard && frac <= 1.0 - kCellGuard)) return false;
    if (floored < 0 || floored >= static_cast<int64_t>(lim)) return false;
    cell = static_cast<uint32_t>(floored);
    return true;
}

// Exact PO2 path: for a normal power-of-two extent, division by extent and
// multiplication by the exact reciprocal are the same IEEE exponent scaling;
// multiplication by the power-of-two cell limit is exact too, so truncation is
// exact floor even at exact frame center/cell boundaries/negative zero.
inline bool quantizePreparedAxisPow2Fast(double o, double base,
                                         double invExtent, double lim,
                                         uint32_t& cell) {
    const double rel = (o - base) * invExtent;
    if (!(rel >= 0.0 && rel < 1.0)) return false;
    const double scaled = rel * lim;
    if (!(scaled >= 0.0 && scaled < lim)) return false;
    const int64_t floored = static_cast<int64_t>(scaled);
    if (floored < 0 || floored >= static_cast<int64_t>(lim)) return false;
    cell = static_cast<uint32_t>(floored);
    return true;
}

inline bool quantizePreparedFrameFast(const PreparedFrame& pf,
                                      const Vec3d& origin, uint32_t limit,
                                      uint32_t& cx, uint32_t& cy,
                                      uint32_t& cz) {
    if (!pf.wellFormed) return false;
    const double lim = static_cast<double>(limit);
    uint32_t x = 0, y = 0, z = 0;
    if (pf.pow2Exact) {
        if (!quantizePreparedAxisPow2Fast(origin.x, pf.origin[0],
                                          pf.invExtent, lim, x) ||
            !quantizePreparedAxisPow2Fast(origin.y, pf.origin[1],
                                          pf.invExtent, lim, y) ||
            !quantizePreparedAxisPow2Fast(origin.z, pf.origin[2],
                                          pf.invExtent, lim, z))
            return false;
    } else {
        if (!quantizePreparedAxisFast(origin.x, pf.origin[0], pf.invExtent,
                                      lim, x) ||
            !quantizePreparedAxisFast(origin.y, pf.origin[1], pf.invExtent,
                                      lim, y) ||
            !quantizePreparedAxisFast(origin.z, pf.origin[2], pf.invExtent,
                                      lim, z))
            return false;
    }
    cx = x;
    cy = y;
    cz = z;
    return true;
}

inline bool directionValidFast(const Vec3d& d, double& sqOut) {
    if (!finiteVec(d)) return false;
    // Same dot order as dot(d,d); reject non-finite/overflow and tiny length
    // (sqrt(sq) <= 1e-12) by falling back to the exact reference check.
    const double sq = d.x * d.x + d.y * d.y + d.z * d.z;
    if (!std::isfinite(sq) || sq <= 1.0e-20) return false;
    sqOut = sq;
    return true;
}

// Half-open [origin, origin+extent). Inputs are double; NaN/Inf and degenerate
// frames are explicit states, never used in integer conversions. bits <= 12.
QuantizedOrigin quantizeOrigin3D(const Frame& frame, uint32_t bits,
                                 const Vec3d& origin) {
    QuantizedOrigin out;
    if (!finiteVec(origin)) {
        out.state = KeyState::InvalidInput;
        return out;
    }
    if (bits == 0u || bits > kMaxOriginBits || !frameIsWellFormed(frame)) {
        out.state = KeyState::InvalidFrame;
        return out;
    }
    const uint32_t limit = 1u << bits;
    double rel[3] = {0.0, 0.0, 0.0};
    int64_t cell[3] = {0, 0, 0};
    for (int axis = 0; axis < 3; ++axis) {
        const double o = axis == 0 ? origin.x : (axis == 1 ? origin.y : origin.z);
        const double base = axis == 0 ? frame.origin.x
                                     : (axis == 1 ? frame.origin.y
                                                  : frame.origin.z);
        rel[axis] = (o - base) / frame.extent;
        if (!std::isfinite(rel[axis])) {
            out.state = KeyState::InvalidInput;
            return out;
        }
        // Explicit half-open domain: relative coordinate must be in [0,1).
        if (rel[axis] < 0.0 || rel[axis] >= 1.0) {
            out.state = KeyState::OutOfFrame;
            return out;
        }
        const double scaled = rel[axis] * static_cast<double>(limit);
        if (!std::isfinite(scaled) || scaled < 0.0 ||
            scaled >= static_cast<double>(limit)) {
            out.state = KeyState::OutOfFrame;
            return out;
        }
        const double floored = std::floor(scaled);
        if (!std::isfinite(floored) || floored < 0.0 ||
            floored >= static_cast<double>(limit)) {
            out.state = KeyState::OutOfFrame;
            return out;
        }
        const int64_t c = static_cast<int64_t>(floored);
        if (c < 0 || c >= static_cast<int64_t>(limit)) {
            out.state = KeyState::OutOfFrame;
            return out;
        }
        cell[axis] = c;
    }
    out.cx = static_cast<uint32_t>(cell[0]);
    out.cy = static_cast<uint32_t>(cell[1]);
    out.cz = static_cast<uint32_t>(cell[2]);
    MortonCode code;
    if (!MortonCode::tryFromLocal(glm::i64vec3(cell[0], cell[1], cell[2]),
                                  bits, code)) {
        out.state = KeyState::Overflow;
        return out;
    }
    out.spatialCode = code.canonicalCode();
    out.state = KeyState::Valid;
    return out;
}

// Explicit octahedral direction quantizer. bits in {0,3,6,8} (any 0..8
// supported); bits==0 yields bucket 0 for a valid finite non-zero direction.
DirectionQuantized quantizeDirection(const Vec3d& direction, uint32_t bits) {
    DirectionQuantized out;
    if (bits > 8u) return out;
    if (!finiteVec(direction)) return out;
    const double len = length(direction);
    if (!std::isfinite(len) || len <= 1e-12) return out;
    if (bits == 0u) {
        out.valid = true;
        out.bucket = 0;
        return out;
    }
    const Vec3d d = direction * (1.0 / len);
    const double l1 = std::fabs(d.x) + std::fabs(d.y) + std::fabs(d.z);
    if (!std::isfinite(l1) || l1 <= 1e-30) return out;
    double p[2] = {d.x / l1, d.y / l1};
    if (d.z < 0.0) {
        const double old0 = p[0];
        const double old1 = p[1];
        const double sx = old0 >= 0.0 ? 1.0 : -1.0;
        const double sy = old1 >= 0.0 ? 1.0 : -1.0;
        p[0] = (1.0 - std::fabs(old1)) * sx;
        p[1] = (1.0 - std::fabs(old0)) * sy;
    }
    p[0] = std::clamp(p[0], -1.0, 1.0);
    p[1] = std::clamp(p[1], -1.0, 1.0);
    const uint32_t uBits = (bits + 1u) / 2u;
    const uint32_t vBits = bits / 2u;
    const uint32_t sideU = 1u << uBits;
    const uint32_t sideV = 1u << vBits;
    double quD = std::floor((p[0] + 1.0) * 0.5 * static_cast<double>(sideU));
    double qvD = std::floor((p[1] + 1.0) * 0.5 * static_cast<double>(sideV));
    if (!std::isfinite(quD) || !std::isfinite(qvD)) return out;
    int64_t qu = static_cast<int64_t>(quD);
    int64_t qv = static_cast<int64_t>(qvD);
    if (qu < 0) qu = 0;
    if (qu >= static_cast<int64_t>(sideU)) qu = sideU - 1;
    if (qv < 0) qv = 0;
    if (qv >= static_cast<int64_t>(sideV)) qv = sideV - 1;
    const uint32_t bucket = static_cast<uint32_t>(qu) * sideV +
                            static_cast<uint32_t>(qv);
    if (bucket >= (1u << bits)) return out;
    out.valid = true;
    out.bucket = static_cast<uint8_t>(bucket);
    return out;
}

enum class FrameMode { Scene = 0, RootLocal = 1, ChunkLocal = 2 };

struct QuantFrameResult {
    KeyState state = KeyState::InvalidInput;
    Frame usedFrame;
    uint16_t chunkId = 0;
    QuantizedOrigin q;
};

QuantFrameResult selectAndQuantizeFrame(const FrameSet& frames,
                                        FrameMode mode, uint32_t bits,
                                        uint8_t rootId, const Vec3d& origin) {
    QuantFrameResult out;
    if (!finiteVec(origin)) {
        out.state = KeyState::InvalidInput;
        return out;
    }
    if (mode == FrameMode::Scene) {
        out.usedFrame = frames.scene;
        out.q = quantizeOrigin3D(frames.scene, bits, origin);
        out.state = out.q.state;
        return out;
    }
    const Frame* root = frames.rootFrame(rootId);
    if (root == nullptr) {
        out.state = KeyState::InvalidInput;
        return out;
    }
    if (!frameIsWellFormed(*root)) {
        out.state = KeyState::InvalidFrame;
        return out;
    }
    if (mode == FrameMode::RootLocal) {
        out.usedFrame = *root;
        out.q = quantizeOrigin3D(*root, bits, origin);
        out.state = out.q.state;
        return out;
    }
    // ChunkLocal: synthetic fixed grid within the root frame (4 x 4 x 4 by
    // default; no production chunk-store data is used by this prototype).
    const uint32_t grid = std::max(1u, frames.chunkGridPerAxis);
    if (grid > 4u) {
        // chunkId is packed into 6 bits (max 4^3 = 64).
        out.state = KeyState::InvalidFrame;
        return out;
    }
    const uint32_t limit = 1u << bits;
    const double coords[3] = {origin.x, origin.y, origin.z};
    const double bases[3] = {root->origin.x, root->origin.y, root->origin.z};
    (void)limit;
    // Select chunk from the relative root coordinate (equivalent to
    // floor(rel * grid)), using double to avoid integer limit issues.
    uint32_t cx = 0, cy = 0, cz = 0;
    double rel[3] = {0.0, 0.0, 0.0};
    for (int axis = 0; axis < 3; ++axis) {
        rel[axis] = (coords[axis] - bases[axis]) / root->extent;
        if (!std::isfinite(rel[axis]) || rel[axis] < 0.0 || rel[axis] >= 1.0) {
            out.state = KeyState::OutOfFrame;
            return out;
        }
    }
    auto chunkAxis = [grid](double r, uint32_t& outIdx) -> bool {
        const double g = std::floor(r * static_cast<double>(grid));
        if (!std::isfinite(g) || g < 0.0 || g >= static_cast<double>(grid))
            return false;
        outIdx = static_cast<uint32_t>(g);
        return true;
    };
    if (!chunkAxis(rel[0], cx) || !chunkAxis(rel[1], cy) ||
        !chunkAxis(rel[2], cz)) {
        out.state = KeyState::OutOfFrame;
        return out;
    }
    out.chunkId = static_cast<uint16_t>((cx * grid + cy) * grid + cz);
    if (out.chunkId >= 64u) {
        out.state = KeyState::Overflow;
        return out;
    }
    const double chunkExtent = root->extent / static_cast<double>(grid);
    Frame chunkFrame;
    chunkFrame.valid = true;
    chunkFrame.origin = {root->origin.x + static_cast<double>(cx) * chunkExtent,
                         root->origin.y + static_cast<double>(cy) * chunkExtent,
                         root->origin.z +
                             static_cast<double>(cz) * chunkExtent};
    chunkFrame.extent = chunkExtent;
    out.usedFrame = chunkFrame;
    out.q = quantizeOrigin3D(chunkFrame, bits, origin);
    out.state = out.q.state;
    return out;
}

enum class StrategyId {
    S0_Original = 0,
    S1_Morton2DFull,
    S1_TileRasterWithin,
    S1_TileMortonWithin,
    S2_Morton3DOrigin,
    S3_OriginDirection,
    S4_TileLocal,
    S5_Root,
    S5_RootPrefix
};

enum class SortAlg {
    None = 0,
    StdSort,
    StdStableSort,
    Radix8,
    Radix11,
    Radix16,
    RadixAdaptive,
    BucketCountingStable,
    BoundedTile
};

enum class GroupOrder { InputStable = 0, Morton = 1 };
enum class WithinOrder { InputStable = 0, Morton = 1 };
enum class ClassificationMode { Auto = 0, Fused = 1, Separate = 2 };

struct StrategyConfig {
    std::string name;
    StrategyId id = StrategyId::S0_Original;
    SortAlg sortAlg = SortAlg::None;
    uint32_t bitsPerAxis = 10;
    uint32_t directionBits = 0;
    FrameMode frameMode = FrameMode::RootLocal;
    uint32_t tileSize = 16;
    uint32_t regionGridPerAxis = 8;
    uint32_t prefixDepth = 3;
    GroupOrder groupOrder = GroupOrder::Morton;
    WithinOrder withinOrder = WithinOrder::Morton;
    bool usesDirection = false;
    ClassificationMode classificationMode = ClassificationMode::Auto;
};

const char* strategyIdName(StrategyId id) {
    switch (id) {
    case StrategyId::S0_Original: return "S0_original";
    case StrategyId::S1_Morton2DFull: return "S1_morton2d_full";
    case StrategyId::S1_TileRasterWithin: return "S1_tile_raster_within";
    case StrategyId::S1_TileMortonWithin: return "S1_tile_morton_within";
    case StrategyId::S2_Morton3DOrigin: return "S2_morton3d_origin";
    case StrategyId::S3_OriginDirection: return "S3_origin_direction";
    case StrategyId::S4_TileLocal: return "S4_tile_local";
    case StrategyId::S5_Root: return "S5_root";
    case StrategyId::S5_RootPrefix: return "S5_root_prefix";
    }
    return "unknown";
}

const char* sortAlgName(SortAlg alg) {
    switch (alg) {
    case SortAlg::None: return "none";
    case SortAlg::StdSort: return "std_sort";
    case SortAlg::StdStableSort: return "std_stable_sort";
    case SortAlg::Radix8: return "radix_lsd_8";
    case SortAlg::Radix11: return "radix_lsd_11";
    case SortAlg::Radix16: return "radix_lsd_16";
    case SortAlg::RadixAdaptive: return "radix_lsd_adaptive";
    case SortAlg::BucketCountingStable: return "bucket_counting_stable";
    case SortAlg::BoundedTile: return "bounded_group_order";
    }
    return "unknown";
}

const char* frameModeName(FrameMode m) {
    switch (m) {
    case FrameMode::Scene: return "scene_frame";
    case FrameMode::RootLocal: return "root_local";
    case FrameMode::ChunkLocal: return "chunk_local_4x4x4";
    }
    return "unknown";
}

const char* groupOrderName(GroupOrder o) {
    return o == GroupOrder::Morton ? "morton_group_order" : "input_stable_group_order";
}
const char* classificationModeName(ClassificationMode m) {
    switch (m) {
    case ClassificationMode::Auto: return "auto";
    case ClassificationMode::Fused: return "fused";
    case ClassificationMode::Separate: return "separate";
    }
    return "unknown";
}
const char* withinOrderName(WithinOrder o) {
    return o == WithinOrder::Morton ? "morton_within_group" : "input_stable_within_group";
}

bool strategyIsPixelBased(StrategyId id) {
    return id == StrategyId::S1_Morton2DFull ||
           id == StrategyId::S1_TileRasterWithin ||
           id == StrategyId::S1_TileMortonWithin;
}
inline uint8_t keyDirectionValid(const RayKey& k, const KeyLayout& l,
                                 const StrategyConfig& cfg) {
    return (keyState(k, l) == static_cast<uint8_t>(KeyState::Valid) &&
            !strategyIsPixelBased(cfg.id))
               ? 1
               : 0;
}
bool strategyIsBucketBased(StrategyId id) {
    return id == StrategyId::S1_TileRasterWithin ||
           id == StrategyId::S1_TileMortonWithin ||
           id == StrategyId::S4_TileLocal ||
           id == StrategyId::S5_Root ||
           id == StrategyId::S5_RootPrefix;
}

KeyLayout makeKeyLayout(const StrategyConfig& cfg) {
    KeyLayout l;
    l.stateBits = kKeyStateBits;
    l.rootBits = 8;
    l.classBits = 3;
    if (strategyIsPixelBased(cfg.id)) {
        l.chunkBits = 0;
        l.spatialBits = 2u * kMaxPixelBits; // 24-bit 2D pixel Morton
        l.directionBits = 0;
        return l;
    }
    l.chunkBits = 6;
    l.spatialBits = 3u * cfg.bitsPerAxis;
    l.directionBits = cfg.id == StrategyId::S3_OriginDirection
                          ? cfg.directionBits
                          : 0u;
    return l;
}

struct KeyGenOutcome {
    RayKey key;
    KeyState state = KeyState::InvalidInput;
    ExpectedKeyFields fields;
};

KeyGenOutcome generateRayKey(const BatchRay& ray, uint64_t ordinal,
                             const FrameSet& frames,
                             const StrategyConfig& cfg,
                             const KeyLayout& layout) {
    KeyGenOutcome out;
    out.key.inputOrdinal = ordinal;
    const uint8_t rayClass = ray.rayClass;
    const uint8_t rootId = ray.rootId;
    uint8_t chunkId = 0;
    uint64_t spatialCode = 0;
    uint8_t directionBucket = 0;
    uint8_t directionValid = 0;

    KeyState state = KeyState::Valid;
    if (rayClass >= kRayClassCount) state = KeyState::InvalidInput;
    if (strategyIsPixelBased(cfg.id)) {
        if (!ray.pixelValid) {
            state = KeyState::InvalidInput;
        } else if (ray.pixelX >= (1u << kMaxPixelBits) ||
                   ray.pixelY >= (1u << kMaxPixelBits)) {
            state = KeyState::Overflow;
        } else {
            spatialCode =
                morton2DInterleave(ray.pixelX, ray.pixelY, kMaxPixelBits);
        }
        // S1 is primary-pixel oriented; reject non-finite/zero direction as
        // invalid input too so malformed rays never silently disappear.
        if (!finiteVec(ray.direction) || length(ray.direction) <= 1e-12)
            state = KeyState::InvalidInput;
    } else {
        QuantFrameResult qf =
            selectAndQuantizeFrame(frames, cfg.frameMode, cfg.bitsPerAxis,
                                   rootId, ray.origin);
        if (qf.state != KeyState::Valid) {
            state = qf.state;
        } else {
            spatialCode = qf.q.spatialCode;
            chunkId = static_cast<uint8_t>(qf.chunkId);
        }
        if (!finiteVec(ray.direction) || length(ray.direction) <= 1e-12) {
            state = KeyState::InvalidInput;
        } else if (cfg.id == StrategyId::S3_OriginDirection) {
            DirectionQuantized dq =
                quantizeDirection(ray.direction, cfg.directionBits);
            if (!dq.valid) {
                state = KeyState::InvalidInput;
            } else {
                directionBucket = dq.bucket;
                directionValid = 1;
            }
        } else {
            // Direction validity is still checked, but no direction bits are
            // present in S2/S4/S5 keys.
            directionBucket = 0;
            directionValid = 1;
        }
    }
    out.state = state;
    if (state != KeyState::Valid) {
        // Preserve explicit state/root/class; clear spatial/chunk/direction so
        // malformed inputs cannot create pseudo-spatial keys.
        spatialCode = 0;
        chunkId = 0;
        directionBucket = 0;
        directionValid = 0;
    }
    ExpectedKeyFields fields;
    fields.state = static_cast<uint8_t>(state);
    fields.rootId = rootId;
    fields.chunkId = chunkId;
    fields.spatialCode = spatialCode;
    fields.directionBucket = directionBucket;
    fields.rayClass = rayClass;
    (void)directionValid;
    if (!packKeyFields(layout, fields, out.key.packedKey)) {
        out.state = KeyState::Overflow;
        fields.state = static_cast<uint8_t>(KeyState::Overflow);
        fields.rootId = rootId;
        fields.chunkId = 0;
        fields.spatialCode = 0;
        fields.directionBucket = 0;
        fields.rayClass = rayClass;
        out.key.packedKey = 0;
        (void)packKeyFields(layout, fields, out.key.packedKey);
    }
    out.fields = fields;
    return out;
}

struct SortRecord {
    uint64_t key = 0;
    uint32_t index = 0;
};
static_assert(sizeof(SortRecord) == 16, "SortRecord layout expected 16 bytes");

struct KeygenContext {
    FrameSet frames;
    StrategyConfig cfg;
    KeyLayout layout;
    bool layoutFast = false;
    bool pixelBased = false;
    bool spatialFast = false;
    bool directionFast = false;
    PreparedFrame scene;
    std::vector<PreparedFrame> roots;
    uint32_t spatialLimit = 0;
    uint32_t directionBits = 0;
    uint32_t uBits = 0;
    uint32_t vBits = 0;
    uint32_t sideU = 0;
    uint32_t sideV = 0;
    uint32_t stateShift = 0;
    uint32_t rootShift = 0;
    uint32_t chunkShift = 0;
    uint32_t spatialShift = 0;
    uint32_t dirShift = 0;
    uint32_t classShift = 0;
};

KeygenContext makeKeygenContext(const FrameSet& frames,
                                const StrategyConfig& cfg) {
    KeygenContext ctx;
    ctx.frames = frames;
    ctx.cfg = cfg;
    ctx.layout = makeKeyLayout(cfg);
    ctx.layoutFast = ctx.layout.valid();
    ctx.pixelBased = strategyIsPixelBased(cfg.id);
    ctx.scene = prepareFrame(frames.scene);
    ctx.roots.reserve(frames.roots.size());
    for (const Frame& f : frames.roots) ctx.roots.push_back(prepareFrame(f));
    if (ctx.layoutFast) {
        ctx.classShift = 0;
        ctx.dirShift = ctx.classShift + ctx.layout.classBits;
        ctx.spatialShift = ctx.dirShift + ctx.layout.directionBits;
        ctx.chunkShift = ctx.spatialShift + ctx.layout.spatialBits;
        ctx.rootShift = ctx.chunkShift + ctx.layout.chunkBits;
        ctx.stateShift = ctx.rootShift + ctx.layout.rootBits;
    }
    ctx.spatialFast =
        !ctx.pixelBased && ctx.layoutFast &&
        (cfg.frameMode == FrameMode::Scene ||
         cfg.frameMode == FrameMode::RootLocal) &&
        cfg.bitsPerAxis >= 1u && cfg.bitsPerAxis <= kMaxOriginBits;
    if (ctx.spatialFast) ctx.spatialLimit = 1u << cfg.bitsPerAxis;
    const uint32_t db = cfg.id == StrategyId::S3_OriginDirection
                            ? cfg.directionBits
                            : 0u;
    ctx.directionBits = db;
    ctx.directionFast = db <= 8u;
    if (db > 0u && db <= 8u) {
        ctx.uBits = (db + 1u) / 2u;
        ctx.vBits = db / 2u;
        ctx.sideU = 1u << ctx.uBits;
        ctx.sideV = 1u << ctx.vBits;
    }
    return ctx;
}

inline uint64_t packKeyFast(const KeygenContext& ctx, uint8_t state,
                            uint8_t rootId, uint8_t chunkId,
                            uint64_t spatialCode, uint8_t directionBucket,
                            uint8_t rayClass) {
    return (static_cast<uint64_t>(state) << ctx.stateShift) |
           (static_cast<uint64_t>(rootId) << ctx.rootShift) |
           (static_cast<uint64_t>(chunkId) << ctx.chunkShift) |
           (spatialCode << ctx.spatialShift) |
           (static_cast<uint64_t>(directionBucket) << ctx.dirShift) |
           (static_cast<uint64_t>(rayClass) << ctx.classShift);
}

inline bool quantizeDirectionFast(const Vec3d& direction,
                                  const KeygenContext& ctx, double sq,
                                  uint8_t& outBucket) {
    if (ctx.directionBits == 0u) {
        outBucket = 0;
        return true;
    }
    if (!ctx.directionFast) return false;
    const double len = std::sqrt(sq);
    if (!std::isfinite(len) || len <= 1.0e-12) return false;
    const Vec3d d = direction * (1.0 / len);
    const double l1 = std::fabs(d.x) + std::fabs(d.y) + std::fabs(d.z);
    if (!std::isfinite(l1) || l1 <= 1.0e-30) return false;
    double p[2] = {d.x / l1, d.y / l1};
    if (d.z < 0.0) {
        const double old0 = p[0];
        const double old1 = p[1];
        const double sx = old0 >= 0.0 ? 1.0 : -1.0;
        const double sy = old1 >= 0.0 ? 1.0 : -1.0;
        p[0] = (1.0 - std::fabs(old1)) * sx;
        p[1] = (1.0 - std::fabs(old0)) * sy;
    }
    p[0] = std::clamp(p[0], -1.0, 1.0);
    p[1] = std::clamp(p[1], -1.0, 1.0);
    const double scaleU = 0.5 * static_cast<double>(ctx.sideU);
    const double scaleV = 0.5 * static_cast<double>(ctx.sideV);
    const double quD = (p[0] + 1.0) * scaleU;
    const double qvD = (p[1] + 1.0) * scaleV;
    if (!std::isfinite(quD) || !std::isfinite(qvD) || quD < 0.0 ||
        qvD < 0.0)
        return false;
    int64_t qu = static_cast<int64_t>(quD);
    int64_t qv = static_cast<int64_t>(qvD);
    if (qu < 0) qu = 0;
    if (qu >= static_cast<int64_t>(ctx.sideU)) qu = ctx.sideU - 1;
    if (qv < 0) qv = 0;
    if (qv >= static_cast<int64_t>(ctx.sideV)) qv = ctx.sideV - 1;
    const uint32_t bucket = static_cast<uint32_t>(qu) * ctx.sideV +
                            static_cast<uint32_t>(qv);
    if (bucket >= (1u << ctx.directionBits)) return false;
    outBucket = static_cast<uint8_t>(bucket);
    return true;
}

// M6 exact-division guard tier for non-power-of-two/boundary frames: performs
// the exact same IEEE double sequence as quantizeOrigin3D (division, multiply,
// floor, range checks) and uses the verified canonical-equivalent bit spread.
// It is used only after the reciprocal PO2/guarded fast path declines; all
// unsupported/ambiguous/invalid/overflow/ChunkLocal/root-invalid cases remain
// on the untouched reference generateRayKey fallback.
inline KeyState quantizeOriginExactFast(const Frame& frame, uint32_t bits,
                                        const Vec3d& origin,
                                        uint64_t& spatialCode) {
    if (!finiteVec(origin)) return KeyState::InvalidInput;
    if (bits == 0u || bits > kMaxOriginBits || !frameIsWellFormed(frame))
        return KeyState::InvalidFrame;
    const uint32_t limit = 1u << bits;
    const double base[3] = {frame.origin.x, frame.origin.y, frame.origin.z};
    const double coords[3] = {origin.x, origin.y, origin.z};
    uint32_t cell[3] = {0u, 0u, 0u};
    for (int axis = 0; axis < 3; ++axis) {
        const double rel = (coords[axis] - base[axis]) / frame.extent;
        if (!std::isfinite(rel)) return KeyState::InvalidInput;
        if (rel < 0.0 || rel >= 1.0) return KeyState::OutOfFrame;
        const double scaled = rel * static_cast<double>(limit);
        if (!std::isfinite(scaled) || scaled < 0.0 ||
            scaled >= static_cast<double>(limit))
            return KeyState::OutOfFrame;
        const double floored = std::floor(scaled);
        if (!std::isfinite(floored) || floored < 0.0 ||
            floored >= static_cast<double>(limit))
            return KeyState::OutOfFrame;
        const int64_t c = static_cast<int64_t>(floored);
        if (c < 0 || c >= static_cast<int64_t>(limit))
            return KeyState::OutOfFrame;
        cell[axis] = static_cast<uint32_t>(c);
    }
    spatialCode = morton3DInterleaveFast(cell[0], cell[1], cell[2], bits);
    return KeyState::Valid;
}

// Produces the same key/state contract as generateRayKey. The common valid
// path uses precomputed frame transforms and exact bit-spreading; any boundary,
// invalid, overflow, frame-error or unsupported case falls back to the
// untouched reference generator so arbitrary-input semantics are preserved.
template <bool TrackFallback>
inline KeyState generateRayKeyIntoImpl(const BatchRay& ray, uint64_t ordinal,
                                       const KeygenContext& ctx, RayKey& out,
                                       ExpectedKeyFields* outFields,
                                       bool* usedFallback) {
    const StrategyConfig& cfg = ctx.cfg;
    if (ctx.layoutFast && ray.rayClass < kRayClassCount) {
        if (ctx.pixelBased) {
            if (ray.pixelValid && ray.pixelX < (1u << kMaxPixelBits) &&
                ray.pixelY < (1u << kMaxPixelBits)) {
                double sq = 0.0;
                if (directionValidFast(ray.direction, sq)) {
                    const uint64_t spatial =
                        morton2DInterleaveFast(ray.pixelX, ray.pixelY);
                    out.inputOrdinal = ordinal;
                    out.packedKey = packKeyFast(
                        ctx, static_cast<uint8_t>(KeyState::Valid),
                        ray.rootId, 0, spatial, 0, ray.rayClass);
                    if (outFields != nullptr) {
                        outFields->state =
                            static_cast<uint8_t>(KeyState::Valid);
                        outFields->rootId = ray.rootId;
                        outFields->chunkId = 0;
                        outFields->spatialCode = spatial;
                        outFields->directionBucket = 0;
                        outFields->rayClass = ray.rayClass;
                    }
                    if constexpr (TrackFallback) *usedFallback = false;
                    return KeyState::Valid;
                }
            }
        } else if (ctx.spatialFast && finiteVec(ray.origin)) {
            const PreparedFrame* pf = nullptr;
            if (cfg.frameMode == FrameMode::Scene) {
                pf = &ctx.scene;
            } else if (cfg.frameMode == FrameMode::RootLocal) {
                if (ray.rootId < ctx.roots.size())
                    pf = &ctx.roots[ray.rootId];
            }
            double sq = 0.0;
            if (pf != nullptr && directionValidFast(ray.direction, sq)) {
                uint32_t cx = 0, cy = 0, cz = 0;
                if (quantizePreparedFrameFast(*pf, ray.origin,
                                              ctx.spatialLimit, cx, cy, cz)) {
                    uint8_t dirBucket = 0;
                    bool dirOk = true;
                    if (cfg.id == StrategyId::S3_OriginDirection)
                        dirOk = quantizeDirectionFast(ray.direction, ctx, sq,
                                                      dirBucket);
                    if (dirOk) {
                        const uint64_t spatial = morton3DInterleaveFast(
                            cx, cy, cz, cfg.bitsPerAxis);
                        out.inputOrdinal = ordinal;
                        out.packedKey = packKeyFast(
                            ctx, static_cast<uint8_t>(KeyState::Valid),
                            ray.rootId, 0, spatial, dirBucket, ray.rayClass);
                        if (outFields != nullptr) {
                            outFields->state =
                                static_cast<uint8_t>(KeyState::Valid);
                            outFields->rootId = ray.rootId;
                            outFields->chunkId = 0;
                            outFields->spatialCode = spatial;
                            outFields->directionBucket = dirBucket;
                            outFields->rayClass = ray.rayClass;
                        }
                        if constexpr (TrackFallback) *usedFallback = false;
                        return KeyState::Valid;
                    }
                }
            }
        }
    }
    // M6 exact-division boundary/out-of-frame tier for Scene/RootLocal
    // spatial strategies after the reciprocal fast path declines.
    if (ctx.layoutFast && !ctx.pixelBased && ctx.spatialFast &&
        ray.rayClass < kRayClassCount && finiteVec(ray.origin)) {
        const Frame* exactFrame = nullptr;
        if (cfg.frameMode == FrameMode::Scene) {
            exactFrame = &ctx.frames.scene;
        } else if (cfg.frameMode == FrameMode::RootLocal &&
                   ray.rootId < ctx.frames.roots.size()) {
            exactFrame = &ctx.frames.roots[ray.rootId];
        }
        if (exactFrame != nullptr && frameIsWellFormed(*exactFrame)) {
            double sq = 0.0;
            if (directionValidFast(ray.direction, sq)) {
                uint64_t spatial = 0;
                const KeyState qst = quantizeOriginExactFast(
                    *exactFrame, cfg.bitsPerAxis, ray.origin, spatial);
                if (qst == KeyState::Valid || qst == KeyState::OutOfFrame) {
                    uint8_t dirBucket = 0;
                    bool dirOk = true;
                    if (cfg.id == StrategyId::S3_OriginDirection)
                        dirOk = quantizeDirectionFast(ray.direction, ctx, sq,
                                                      dirBucket);
                    if (dirOk) {
                        if (qst != KeyState::Valid) {
                            spatial = 0;
                            dirBucket = 0;
                        }
                        out.inputOrdinal = ordinal;
                        out.packedKey = packKeyFast(
                            ctx, static_cast<uint8_t>(qst), ray.rootId, 0,
                            spatial, dirBucket, ray.rayClass);
                        if (outFields != nullptr) {
                            outFields->state = static_cast<uint8_t>(qst);
                            outFields->rootId = ray.rootId;
                            outFields->chunkId = 0;
                            outFields->spatialCode = spatial;
                            outFields->directionBucket = dirBucket;
                            outFields->rayClass = ray.rayClass;
                        }
                        if constexpr (TrackFallback) *usedFallback = false;
                        return qst;
                    }
                }
            }
        }
    }
    if constexpr (TrackFallback) *usedFallback = true;
    const KeyGenOutcome ref =
        generateRayKey(ray, ordinal, ctx.frames, ctx.cfg, ctx.layout);
    out = ref.key;
    if (outFields != nullptr) *outFields = ref.fields;
    return ref.state;
}

KeyState generateRayKeyInto(const BatchRay& ray, uint64_t ordinal,
                            const KeygenContext& ctx, RayKey& out) {
    return generateRayKeyIntoImpl<false>(ray, ordinal, ctx, out, nullptr,
                                         nullptr);
}

inline KeyState generateRayKeyIntoFields(const BatchRay& ray, uint64_t ordinal,
                                         const KeygenContext& ctx, RayKey& out,
                                         ExpectedKeyFields& fields) {
    return generateRayKeyIntoImpl<false>(ray, ordinal, ctx, out, &fields,
                                         nullptr);
}

KeyState generateRayKeyIntoDiag(const BatchRay& ray, uint64_t ordinal,
                                const KeygenContext& ctx, RayKey& out,
                                bool& usedFallback) {
    return generateRayKeyIntoImpl<true>(ray, ordinal, ctx, out, nullptr,
                                        &usedFallback);
}

// ---------------------------------------------------------------------------
// Deterministic datasets
// ---------------------------------------------------------------------------

struct DatasetInfo {
    std::string name;
    std::string description;
    uint64_t rayCount = 0;
    uint32_t gridWidth = 0;
    uint32_t gridHeight = 0;
    bool hasPrimaryPixels = false;
    bool hasSecondaryOrigins = false;
    uint64_t seed = 0;
    std::array<uint64_t, kRayClassCount> classCounts{};
    FrameSet frames;
    std::string distribution;
};

struct Dataset {
    DatasetInfo info;
    std::vector<BatchRay> rays;
};

constexpr Vec3d kPrimaryCameraOrigin{0.0, 2.0, 0.0};
constexpr double kPrimaryFovDeg = 60.0;
constexpr Vec3d kSecondaryCameraOrigin{0.0, 3.0, 20.0};

Vec3d primaryRayDirection(double pixelX, double pixelY, uint32_t width,
                          uint32_t height) {
    const double w = static_cast<double>(std::max(width, 1u));
    const double h = static_cast<double>(std::max(height, 1u));
    const double ndcX = (pixelX / w) * 2.0 - 1.0;
    const double ndcY = 1.0 - (pixelY / h) * 2.0;
    const double tanHalf =
        std::tan(kPrimaryFovDeg * 0.5 * 3.14159265358979323846 / 180.0);
    const double aspect = w / h;
    Vec3d d{ndcX * tanHalf * aspect, ndcY * tanHalf, -1.0};
    return normalizeOrZero(d);
}

double surfaceHeight(double x, double z) {
    return 0.6 * std::sin(0.18 * x) + 0.35 * std::cos(0.14 * z) +
           0.12 * std::sin(0.11 * (x + z));
}

Vec3d surfaceNormal(double x, double z) {
    const double eps = 1e-3;
    const double dhdx = (surfaceHeight(x + eps, z) - surfaceHeight(x - eps, z)) /
                        (2.0 * eps);
    const double dhdz = (surfaceHeight(x, z + eps) - surfaceHeight(x, z - eps)) /
                        (2.0 * eps);
    return normalizeOrZero({-dhdx, 1.0, -dhdz});
}

Vec3d cosineHemisphereDirection(const Vec3d& normal, Rng& rng) {
    const double u1 = rng.uniform01();
    const double u2 = rng.uniform01();
    const double r = std::sqrt(std::max(0.0, u1));
    const double phi = 6.28318530717958647692 * u2;
    const Vec3d up = std::fabs(normal.y) < 0.999 ? Vec3d{0.0, 1.0, 0.0}
                                                 : Vec3d{1.0, 0.0, 0.0};
    Vec3d t = normalizeOrZero(cross(up, normal));
    Vec3d b = cross(normal, t);
    return normalizeOrZero(t * (r * std::cos(phi)) +
                           b * (r * std::sin(phi)) +
                           normal * std::sqrt(std::max(0.0, 1.0 - u1)));
}

FrameSet primaryFrames() {
    FrameSet fs;
    fs.chunkGridPerAxis = 4;
    fs.scene = Frame{true, {-8.0, -8.0, -8.0}, 16.0};
    fs.roots = {Frame{true, {-8.0, -8.0, -8.0}, 16.0}};
    return fs;
}

FrameSet secondaryFrames() {
    FrameSet fs;
    fs.chunkGridPerAxis = 4;
    fs.scene = Frame{true, {-26.0, -10.0, -26.0}, 52.0};
    // Both synthetic roots span the shared scene frame so mixed primary
    // camera-origin rays are valid in root-local frames as well; multi-root
    // geometric partitioning is exercised by multiRootFrames().
    fs.roots = {Frame{true, {-26.0, -10.0, -26.0}, 52.0},
                Frame{true, {-26.0, -10.0, -26.0}, 52.0}};
    return fs;
}

FrameSet multiRootFrames() {
    FrameSet fs;
    fs.chunkGridPerAxis = 4;
    fs.scene = Frame{true, {-256.0, -128.0, -256.0}, 1024.0};
    fs.roots = {Frame{true, {-256.0, -128.0, -256.0}, 256.0},
                Frame{true, {0.0, -64.0, 0.0}, 128.0},
                Frame{true, {512.0, 0.0, 512.0}, 256.0}};
    return fs;
}

void finalizeDatasetInfo(Dataset& d) {
    d.info.rayCount = d.rays.size();
    d.info.classCounts.fill(0);
    for (const BatchRay& r : d.rays) {
        if (r.rayClass < kRayClassCount) ++d.info.classCounts[r.rayClass];
        if (r.pixelValid) d.info.hasPrimaryPixels = true;
        else d.info.hasSecondaryOrigins = true;
    }
}

BatchRay makePrimaryRay(uint64_t ordinal, double px, double py, uint32_t width,
                        uint32_t height, bool jitterOrigin, Rng* rng,
                        bool pixelValid, uint32_t pixelX, uint32_t pixelY) {
    BatchRay r;
    r.id = ordinal;
    r.pixelValid = pixelValid ? 1u : 0u;
    r.pixelX = pixelValid ? pixelX : kNoPixel;
    r.pixelY = pixelValid ? pixelY : kNoPixel;
    r.rayClass = static_cast<uint8_t>(RayClass::Primary);
    r.rootId = 0;
    r.origin = kPrimaryCameraOrigin;
    if (jitterOrigin && rng != nullptr) {
        r.origin.x += rng->uniform(-0.25, 0.25);
        r.origin.y += rng->uniform(-0.25, 0.25);
        r.origin.z += rng->uniform(-0.25, 0.25);
    }
    r.direction = primaryRayDirection(px, py, width, height);
    r.maxDistance = 10000.0f;
    r.stepBudget = 1024;
    r.parentId = kNoParent;
    return r;
}

BatchRay makeSurfaceRay(uint64_t ordinal, RayClass cls, uint32_t rootId,
                        const Vec3d& pos, const Vec3d& normal, Rng& rng,
                        RayClass directionClass) {
    BatchRay r;
    r.id = ordinal;
    r.pixelValid = 0;
    r.pixelX = kNoPixel;
    r.pixelY = kNoPixel;
    r.rayClass = static_cast<uint8_t>(cls);
    r.rootId = static_cast<uint8_t>(rootId);
    r.origin = pos;
    const Vec3d incoming = normalizeOrZero(kSecondaryCameraOrigin - pos);
    switch (directionClass) {
    case RayClass::Shadow:
        r.direction = normalizeOrZero({0.4, 0.8, 0.3});
        r.maxDistance = 2048.0f;
        r.stepBudget = 256;
        break;
    case RayClass::Reflection: {
        Vec3d d = reflectVec(incoming, normal);
        if (d.y < 0.0) d.y = -d.y;
        r.direction = normalizeOrZero(d);
        r.maxDistance = 512.0f;
        r.stepBudget = 512;
        break;
    }
    case RayClass::Refraction: {
        Vec3d d = refractVec(incoming, normal, 1.0 / 1.33);
        if (length(d) <= 1e-12) d = normal;
        r.direction = normalizeOrZero(d);
        r.maxDistance = 512.0f;
        r.stepBudget = 384;
        break;
    }
    case RayClass::GI:
        r.direction = cosineHemisphereDirection(normal, rng);
        r.maxDistance = 128.0f;
        r.stepBudget = 48;
        break;
    case RayClass::Continuation:
        r.direction = incoming;
        r.maxDistance = 2048.0f;
        r.stepBudget = 512;
        break;
    case RayClass::Primary:
        r.direction = normal;
        r.maxDistance = 10000.0f;
        r.stepBudget = 1024;
        break;
    }
    r.parentId = static_cast<uint32_t>(ordinal % 921600u);
    return r;
}

Dataset generatePrimaryCoherent(uint32_t width, uint32_t height,
                                uint64_t seed) {
    (void)seed;
    Dataset d;
    d.info.name = "primary_coherent_" + std::to_string(width) + "x" +
                  std::to_string(height);
    d.info.gridWidth = width;
    d.info.gridHeight = height;
    d.info.frames = primaryFrames();
    d.info.distribution = "regular perspective grid, row-major input order";
    d.info.description =
        "Primary coherent grid. Camera origin (0,2,0), vertical FOV 60 deg, "
        "forward -Z, H=30.0, W/H. Pixel centres row-major; all rays share "
        "camera origin and use integer pixel coordinates.";
    d.rays.reserve(static_cast<size_t>(width) * height);
    uint64_t id = 0;
    for (uint32_t y = 0; y < height; ++y) {
        for (uint32_t x = 0; x < width; ++x) {
            d.rays.push_back(makePrimaryRay(
                id++, static_cast<double>(x) + 0.5,
                static_cast<double>(y) + 0.5, width, height, false, nullptr,
                true, x, y));
        }
    }
    finalizeDatasetInfo(d);
    return d;
}

Dataset generatePrimaryDispersed(uint64_t count, uint64_t seed) {
    Dataset d;
    const uint32_t width = 1280;
    const uint32_t height = 720;
    Rng rng(seed ^ 0x5101a11ull);
    d.info.name = "primary_dispersed";
    d.info.gridWidth = width;
    d.info.gridHeight = height;
    d.info.frames = primaryFrames();
    d.info.distribution =
        "shuffled/random pixel order, deterministic subpixel jitter and "
        "small origin jitter (+/-0.25)";
    d.info.description =
        "Dispersed primary rays: pixel coordinates sampled uniformly with "
        "deterministic RNG, subpixel jitter +/-0.5 pixel, origin jitter "
        "+/-0.25 around camera (0,2,0), 60 deg FOV.";
    d.rays.reserve(static_cast<size_t>(count));
    for (uint64_t i = 0; i < count; ++i) {
        const uint32_t px = rng.u32() % width;
        const uint32_t py = rng.u32() % height;
        const double jx = rng.uniform(-0.5, 0.5);
        const double jy = rng.uniform(-0.5, 0.5);
        d.rays.push_back(makePrimaryRay(
            i, static_cast<double>(px) + 0.5 + jx,
            static_cast<double>(py) + 0.5 + jy, width, height, true, &rng,
            true, px, py));
    }
    finalizeDatasetInfo(d);
    return d;
}

Dataset generateSecondaryCoherent(uint64_t count, uint64_t seed) {
    Dataset d;
    const uint64_t sqrtN = static_cast<uint64_t>(
        std::ceil(std::sqrt(static_cast<double>(std::max<uint64_t>(1, count)))));
    Rng jitterRng(seed ^ 0x5ec0a11ull);
    d.info.name = "secondary_coherent";
    d.info.gridWidth = 0;
    d.info.gridHeight = 0;
    d.info.frames = secondaryFrames();
    d.info.distribution =
        "analytic heightfield surface patch [-20,20]^2, class pattern "
        "shadow:reflection:refraction = 2:1:1, coherent light/mirror/Snell "
        "directions, roots split at x=0";
    d.info.description =
        "Secondary coherent origins on analytic heightfield y=0.6 sin(0.18x)"
        "+0.35 cos(0.14z)+0.12 sin(0.11(x+z)); no triangles. Root 0 for "
        "x<0, root 1 for x>=0. Shadow dir (0.4,0.8,0.3); reflection and "
        "Snell refraction from smooth analytic normal.";
    d.rays.reserve(static_cast<size_t>(count));
    for (uint64_t i = 0; i < count; ++i) {
        const uint64_t gx = i % sqrtN;
        const uint64_t gz = i / sqrtN;
        const double x = -20.0 + 40.0 * (static_cast<double>(gx) + 0.5) /
                                    static_cast<double>(sqrtN);
        const double z = -20.0 + 40.0 * (static_cast<double>(gz) + 0.5) /
                                    static_cast<double>(sqrtN);
        const double jx = jitterRng.uniform(-0.002, 0.002);
        const double jz = jitterRng.uniform(-0.002, 0.002);
        const Vec3d p{x + jx, surfaceHeight(x + jx, z + jz), z + jz};
        const Vec3d n = surfaceNormal(x + jx, z + jz);
        const uint32_t root = (p.x < 0.0) ? 0u : 1u;
        const uint64_t rem = i % 4u;
        const RayClass cls = rem < 2u ? RayClass::Shadow
                                      : (rem == 2u ? RayClass::Reflection
                                                   : RayClass::Refraction);
        d.rays.push_back(makeSurfaceRay(i, cls, root, p, n, jitterRng, cls));
    }
    finalizeDatasetInfo(d);
    return d;
}

Dataset generateSecondaryDivergent(uint64_t count, uint64_t seed) {
    Dataset d;
    d.info.name = "secondary_divergent";
    d.info.frames = secondaryFrames();
    d.info.distribution =
        "GI-like cosine-weighted hemisphere rays, 4 samples per origin, "
        "sparse deterministic origins on analytic heightfield";
    d.info.description =
        "Secondary divergent rays: deterministic sparse/jittered surface "
        "origins (4 hemisphere samples per origin where count allows), "
        "cosine-weighted hemisphere directions using deterministic RNG, all "
        "class GI, maxDistance 128, stepBudget 48.";
    d.rays.reserve(static_cast<size_t>(count));
    for (uint64_t i = 0; i < count; ++i) {
        const uint64_t originGroup = i / 4u;
        const uint64_t sample = i % 4u;
        Rng originRng(seed ^ (0x9e3779b97f4a7c15ull * (originGroup + 1u)));
        const double x = originRng.uniform(-20.0, 20.0);
        const double z = originRng.uniform(-20.0, 20.0);
        const double y = surfaceHeight(x, z);
        const Vec3d p{x, y, z};
        const Vec3d n = surfaceNormal(x, z);
        Rng dirRng(seed ^ (0xbf58476d1ce4e5b9ull * (i + 1u)) ^
                   (sample * 0x94d049bb133111ebull));
        BatchRay r = makeSurfaceRay(i, RayClass::GI, p.x < 0.0 ? 0u : 1u, p,
                                    n, dirRng, RayClass::GI);
        r.parentId = static_cast<uint32_t>(originGroup % 921600u);
        d.rays.push_back(r);
    }
    finalizeDatasetInfo(d);
    return d;
}

Dataset generateMixed(uint64_t count, uint64_t seed) {
    Dataset d;
    const uint32_t width = 1280;
    const uint32_t height = 720;
    Rng rng(seed ^ 0x3131edull);
    d.info.name = "mixed";
    d.info.gridWidth = width;
    d.info.gridHeight = height;
    d.info.frames = secondaryFrames();
    d.info.distribution =
        "class pattern per 10 rays: primary 2 (20%), shadow 3 (30%), "
        "reflection 1 (10%), refraction 1 (10%), GI 2 (20%), "
        "continuation 1 (10%)";
    d.info.description =
        "Mixed class bundle: exact 20/30/10/10/20/10 primary/shadow/"
        "reflection/refraction/GI/continuation ratios in repeating 10-ray "
        "pattern; primary rays use camera origin + deterministic pixel; "
        "secondary rays use heightfield origins/directions; roots split x<0.";
    d.rays.reserve(static_cast<size_t>(count));
    for (uint64_t i = 0; i < count; ++i) {
        const uint64_t pattern = i % 10u;
        const uint64_t group = i / 10u;
        if (pattern <= 1u) {
            const uint32_t px = static_cast<uint32_t>((group * 131u + pattern * 17u) % width);
            const uint32_t py = static_cast<uint32_t>(((group * 71u) / width + pattern * 3u) % height);
            BatchRay r = makePrimaryRay(i, static_cast<double>(px) + 0.5,
                                        static_cast<double>(py) + 0.5, width,
                                        height, false, nullptr, true, px, py);
        
            d.rays.push_back(r);
        } else {
            Rng r2(seed ^ (0xa0761d6478bd642full * (i + 1u)));
            const double x = r2.uniform(-20.0, 20.0);
            const double z = r2.uniform(-20.0, 20.0);
            const Vec3d p{x, surfaceHeight(x, z), z};
            const Vec3d n = surfaceNormal(x, z);
            const uint32_t root = p.x < 0.0 ? 0u : 1u;
            RayClass cls = RayClass::Shadow;
            RayClass dirCls = RayClass::Shadow;
            if (pattern <= 4u) { cls = RayClass::Shadow; dirCls = RayClass::Shadow; }
            else if (pattern == 5u) { cls = RayClass::Reflection; dirCls = RayClass::Reflection; }
            else if (pattern == 6u) { cls = RayClass::Refraction; dirCls = RayClass::Refraction; }
            else if (pattern <= 8u) { cls = RayClass::GI; dirCls = RayClass::GI; }
            else { cls = RayClass::Continuation; dirCls = RayClass::Continuation; }
            BatchRay r = makeSurfaceRay(i, cls, root, p, n, r2, dirCls);
            if (cls == RayClass::Continuation) {
                const uint32_t px = static_cast<uint32_t>(group % width);
                const uint32_t py = static_cast<uint32_t>((group / width) % height);
                r.direction = primaryRayDirection(px + 0.5, py + 0.5, width, height);
                r.parentId = static_cast<uint32_t>((group * 10u + 7u) % 921600u);
            } else {
                r.parentId = static_cast<uint32_t>((group * 10u) % 921600u);
            }
            d.rays.push_back(r);
        }
    }
    finalizeDatasetInfo(d);
    return d;
}

Dataset generateMultiRootPrefix(uint64_t count, uint64_t seed) {
    Dataset d;
    Rng rng(seed ^ 0x4d75e0ull);
    d.info.name = "multi_root_prefix";
    d.info.frames = multiRootFrames();
    d.info.distribution =
        "3 synthetic roots: 60% clustered origins near documented centers, "
        "20% uniform in-root, 5% near/exact boundaries, 15% out-of-frame "
        "(5% negative outside, 5% positive outside, 5% boundary outside); "
        "class pattern shadow:reflection:refraction:GI:continuation = 4:2:1:2:1";
    d.info.description =
        "Multi-root/common-prefix dataset with negative root0 frame "
        "[-256,0)^3, root1 [0,128)^3 and root2 [512,768)^3-ish y [0,256); "
        "includes near-boundary valid origins and explicit finite "
        "out-of-frame origins; no NaN/Inf in this benchmark dataset (covered "
        "by correctness edge tests).";
    const std::array<Vec3d, 3> rootOrigins = {
        Vec3d{-256.0, -128.0, -256.0}, Vec3d{0.0, -64.0, 0.0},
        Vec3d{512.0, 0.0, 512.0}};
    const std::array<double, 3> rootExtents = {256.0, 128.0, 256.0};
    const std::array<std::array<Vec3d, 2>, 3> centers = {{
        {Vec3d{-160.0, -64.0, -160.0}, Vec3d{-80.0, -32.0, -96.0}},
        {Vec3d{40.0, -30.0, 40.0}, Vec3d{96.0, -20.0, 96.0}},
        {Vec3d{600.0, 80.0, 600.0}, Vec3d{700.0, 160.0, 680.0}},
    }};
    d.rays.reserve(static_cast<size_t>(count));
    for (uint64_t i = 0; i < count; ++i) {
        const uint32_t root = static_cast<uint32_t>(i % 3u);
        const uint64_t bucket = i % 20u;
        Vec3d p;
        bool outOfFrame = false;
        if (bucket < 12u) { // 60% clustered
            const Vec3d c = centers[root][(i / 3u) % 2u];
            p = {c.x + rng.uniform(-24.0, 24.0),
                 c.y + rng.uniform(-16.0, 16.0),
                 c.z + rng.uniform(-24.0, 24.0)};
        } else if (bucket < 16u) { // 20% uniform in root
            p = {rootOrigins[root].x + rng.uniform(0.0, 0.999) * rootExtents[root],
                 rootOrigins[root].y + rng.uniform(0.0, 0.999) * rootExtents[root],
                 rootOrigins[root].z + rng.uniform(0.0, 0.999) * rootExtents[root]};
        } else if (bucket == 16u) { // 5% near/exact boundary valid/out
            const double t = static_cast<double>(i % 5u) / 4.0;
            if (i % 2u == 0) {
                p = {rootOrigins[root].x + 0.0,
                     rootOrigins[root].y + 0.0,
                     rootOrigins[root].z + (rootExtents[root] * t)};
            } else {
                p = {rootOrigins[root].x + rootExtents[root],
                     rootOrigins[root].y + rootExtents[root] * t,
                     rootOrigins[root].z + 0.0};
                outOfFrame = true;
            }
        } else if (bucket < 18u) { // 10% explicit out-of-frame
            const double sign = (bucket == 17u) ? -1.0 : 1.0;
            p = {rootOrigins[root].x + sign * (1.0 + static_cast<double>(i % 7u)),
                 rootOrigins[root].y + rootExtents[root] * 0.5,
                 rootOrigins[root].z + sign * (2.0 + static_cast<double>(i % 5u))};
            outOfFrame = true;
        } else {
            p = {rootOrigins[root].x - 0.5, rootOrigins[root].y - 0.5,
                 rootOrigins[root].z - 0.5};
            outOfFrame = true;
        }
        if (outOfFrame) {
            // Finite out-of-frame origins are expected; keep them explicit.
        }
        const RayClass clsPattern[10] = {
            RayClass::Shadow, RayClass::Shadow, RayClass::Shadow,
            RayClass::Shadow, RayClass::Reflection, RayClass::Reflection,
            RayClass::Refraction, RayClass::GI, RayClass::GI,
            RayClass::Continuation};
        const RayClass cls = clsPattern[i % 10u];
        const Vec3d dummyN = normalizeOrZero({0.0, 1.0, 0.0});
        // Avoid evaluating surfaceHeight for out-of-frame large coordinates
        // only in the sense of direction construction; analytic function is
        // finite and deterministic everywhere, so safe to use.
        const Vec3d n = cls == RayClass::GI
                            ? surfaceNormal(0.3 * p.x, 0.3 * p.z)
                            : dummyN;
        BatchRay r = makeSurfaceRay(i, cls, static_cast<uint8_t>(root),
                                    p, n, rng, cls);
        r.parentId = static_cast<uint32_t>((i / 3u) % 921600u);
        d.rays.push_back(r);
    }
    finalizeDatasetInfo(d);
    return d;
}

std::vector<uint8_t> makePayload(const Dataset& d, uint32_t stride) {
    std::vector<uint8_t> payload(static_cast<size_t>(d.rays.size()) * stride);
    for (size_t i = 0; i < d.rays.size(); ++i) {
        for (uint32_t b = 0; b < stride; ++b) {
            payload[i * stride + b] =
                static_cast<uint8_t>(payloadBytePattern(d.rays[i].id, b));
        }
    }
    return payload;
}

std::optional<Dataset> generateDatasetByName(const std::string& name,
                                             uint64_t seed,
                                             uint64_t rayOverride) {
    // Primary coherent grids are fixed by resolution.
    if (name == "primary_coherent_640x360")
        return generatePrimaryCoherent(640, 360, seed);
    if (name == "primary_coherent_960x540")
        return generatePrimaryCoherent(960, 540, seed);
    if (name == "primary_coherent_1280x720")
        return generatePrimaryCoherent(1280, 720, seed);
    if (name == "primary_coherent_1920x1080")
        return generatePrimaryCoherent(1920, 1080, seed);
    const uint64_t defaultCount = 65536u;
    const uint64_t count = rayOverride != 0 ? rayOverride : defaultCount;
    if (name == "primary_dispersed")
        return generatePrimaryDispersed(count, seed);
    if (name == "secondary_coherent")
        return generateSecondaryCoherent(count, seed);
    if (name == "secondary_divergent")
        return generateSecondaryDivergent(count, seed);
    if (name == "mixed") return generateMixed(count, seed);
    if (name == "multi_root_prefix")
        return generateMultiRootPrefix(count, seed);
    return std::nullopt;
}

struct DatasetRequest {
    std::string name;
    std::string description;
    uint64_t seed = 0;
    uint64_t count = 0;
};

std::vector<DatasetRequest> smokeDatasetRequests() {
    return {
        {"primary_coherent_640x360",
         "640x360 primary coherent grid (230,400 rays)", 0, 0},
        {"primary_dispersed", "64K dispersed primary rays", 0, 65536},
        {"secondary_coherent", "64K coherent secondary surface bundle", 0, 65536},
        {"secondary_divergent", "64K divergent GI-like secondary rays", 0, 65536},
        {"mixed", "64K mixed-class ray bundle", 0, 65536},
        {"multi_root_prefix", "64K multi-root/prefix/negative/out-of-frame rays",
         0, 65536},
    };
}

std::vector<DatasetRequest> representativeDatasetRequests() {
    return {
        {"primary_coherent_1280x720",
         "1280x720 primary coherent grid (921,600 rays)", 0, 0},
        {"secondary_coherent", "1M coherent secondary surface bundle", 0, 1000000},
        {"secondary_divergent", "1M divergent GI-like secondary rays", 0, 1000000},
        {"mixed", "1M mixed-class ray bundle", 0, 1000000},
        {"multi_root_prefix", "1M multi-root/prefix/negative/out-of-frame rays",
         0, 1000000},
    };
}

std::vector<DatasetRequest> fullDatasetRequests() {
    std::vector<DatasetRequest> out = {
        {"primary_coherent_640x360", "640x360 primary coherent grid", 0, 0},
        {"primary_coherent_960x540", "960x540 primary coherent grid", 0, 0},
        {"primary_coherent_1280x720", "1280x720 primary coherent grid", 0, 0},
        {"primary_coherent_1920x1080", "1920x1080 primary coherent grid", 0, 0},
        {"primary_dispersed", "256K dispersed primary rays", 0, 262144},
        {"secondary_coherent", "256K coherent secondary surface bundle", 0, 262144},
        {"secondary_coherent", "1M coherent secondary surface bundle", 0, 1000000},
        {"secondary_divergent", "256K divergent GI-like secondary rays", 0, 262144},
        {"secondary_divergent", "1M divergent GI-like secondary rays", 0, 1000000},
        {"mixed", "64K mixed-class ray bundle", 0, 65536},
        {"mixed", "256K mixed-class ray bundle", 0, 262144},
        {"mixed", "1M mixed-class ray bundle", 0, 1000000},
        {"mixed", "4M mixed-class ray bundle", 0, 4000000},
        {"mixed", "8M mixed-class ray bundle (run only if within memory budget)",
         0, 8000000},
        {"multi_root_prefix", "256K multi-root/prefix bundle", 0, 262144},
        {"multi_root_prefix", "1M multi-root/prefix bundle", 0, 1000000},
    };
    return out;
}

// ---------------------------------------------------------------------------
// Strategy definitions / benchmark matrix helpers
// ---------------------------------------------------------------------------

StrategyConfig makeS0() {
    StrategyConfig s;
    s.name = "S0_original";
    s.id = StrategyId::S0_Original;
    s.sortAlg = SortAlg::None;
    return s;
}

StrategyConfig makeS1Full(StrategyConfig base, SortAlg alg, const char* suffix) {
    base.id = StrategyId::S1_Morton2DFull;
    base.sortAlg = alg;
    base.usesDirection = false;
    base.name = std::string("S1_full_") + suffix;
    return base;
}

StrategyConfig makeS1Tile(StrategyConfig base, bool mortonWithin,
                          uint32_t tileSize, const char* suffix) {
    base.id = mortonWithin ? StrategyId::S1_TileMortonWithin
                           : StrategyId::S1_TileRasterWithin;
    base.sortAlg = SortAlg::BoundedTile;
    base.tileSize = tileSize;
    base.groupOrder = GroupOrder::Morton;
    base.withinOrder = mortonWithin ? WithinOrder::Morton
                                    : WithinOrder::InputStable;
    base.name = std::string("S1_tile_") +
                (mortonWithin ? "morton_within" : "raster_within") +
                "_tile" + std::to_string(tileSize) + (suffix ? suffix : "");
    return base;
}

StrategyConfig makeS2(StrategyConfig base, uint32_t bits, FrameMode frameMode,
                      SortAlg alg, const char* suffix) {
    base.id = StrategyId::S2_Morton3DOrigin;
    base.sortAlg = alg;
    base.bitsPerAxis = bits;
    base.frameMode = frameMode;
    base.usesDirection = false;
    base.name = "S2_origin_" + std::string(frameModeName(frameMode)) + "_b" +
                std::to_string(bits) + "_" + sortAlgName(alg) +
                (suffix ? suffix : "");
    return base;
}

StrategyConfig makeS3(StrategyConfig base, uint32_t bits, uint32_t dirBits,
                      FrameMode frameMode, SortAlg alg, const char* suffix) {
    base.id = StrategyId::S3_OriginDirection;
    base.sortAlg = alg;
    base.bitsPerAxis = bits;
    base.directionBits = dirBits;
    base.frameMode = frameMode;
    base.usesDirection = true;
    base.name = "S3_origin_dir_" + std::string(frameModeName(frameMode)) +
                "_b" + std::to_string(bits) + "_d" +
                std::to_string(dirBits) + "_" + sortAlgName(alg) +
                (suffix ? suffix : "");
    return base;
}

StrategyConfig makeS4(StrategyConfig base, GroupOrder groupOrder,
                      WithinOrder withinOrder, uint32_t tileSize,
                      uint32_t regionGrid, const char* suffix) {
    base.id = StrategyId::S4_TileLocal;
    base.sortAlg = SortAlg::BoundedTile;
    base.groupOrder = groupOrder;
    base.withinOrder = withinOrder;
    base.tileSize = tileSize;
    base.regionGridPerAxis = regionGrid;
    base.frameMode = FrameMode::Scene;
    base.bitsPerAxis = 10;
    base.name = std::string("S4_tile_local_") + groupOrderName(groupOrder) +
                "_" + withinOrderName(withinOrder) + "_pt" +
                std::to_string(tileSize) + "_gr" +
                std::to_string(regionGrid) + (suffix ? suffix : "");
    return base;
}

StrategyConfig makeS5(StrategyConfig base, bool prefix, uint32_t prefixDepth,
                      uint32_t bits, FrameMode frameMode, const char* suffix) {
    base.id = prefix ? StrategyId::S5_RootPrefix : StrategyId::S5_Root;
    base.sortAlg = SortAlg::BucketCountingStable;
    base.prefixDepth = prefix ? prefixDepth : 0;
    base.bitsPerAxis = bits;
    base.frameMode = frameMode;
    base.name = std::string(prefix ? "S5_root_prefix" : "S5_root") +
                (prefix ? "_d" + std::to_string(prefixDepth) : "") + "_b" +
                std::to_string(bits) + "_" +
                std::string(frameModeName(frameMode)) + (suffix ? suffix : "");
    return base;
}

std::vector<StrategyConfig> strategiesForDataset(const std::string& dataset,
                                                 bool smoke, bool full) {
    std::vector<StrategyConfig> out;
    StrategyConfig base;
    base.bitsPerAxis = 10;
    base.frameMode = FrameMode::RootLocal;
    out.push_back(makeS0());

    const bool isPrimary =
        dataset.rfind("primary_coherent", 0) == 0 ||
        dataset == "primary_dispersed";
    const bool isSecondary = dataset == "secondary_coherent" ||
                             dataset == "secondary_divergent" ||
                             dataset == "multi_root_prefix";
    const bool isMixed = dataset == "mixed";

    if (isPrimary || isMixed) {
        out.push_back(makeS1Full(base, SortAlg::StdSort, "std_sort"));
        out.push_back(makeS1Full(base, SortAlg::StdStableSort, "stable_sort"));
        out.push_back(makeS1Full(base, SortAlg::Radix8, "radix8"));
        out.push_back(makeS1Full(base, SortAlg::Radix11, "radix11"));
        out.push_back(makeS1Tile(base, false, 16, nullptr));
        out.push_back(makeS1Tile(base, true, 16, nullptr));
        if (full) {
            out.push_back(makeS1Tile(base, false, 8, nullptr));
            out.push_back(makeS1Tile(base, false, 32, nullptr));
            out.push_back(makeS1Tile(base, false, 64, nullptr));
            out.push_back(makeS1Tile(base, true, 8, nullptr));
            out.push_back(makeS1Tile(base, true, 32, nullptr));
            out.push_back(makeS1Tile(base, true, 64, nullptr));
            out.push_back(makeS1Tile(base, false, 12, nullptr));
            out.push_back(makeS1Tile(base, true, 12, nullptr));
        }
    }
    if (isPrimary) {
        // Origin-only keys are degenerate for a shared camera origin; keep
        // them in the matrix to demonstrate that fact rather than assume it.
        out.push_back(makeS2(base, 10, FrameMode::RootLocal,
                             SortAlg::Radix8, "_camera_origin_same"));
        out.push_back(makeS3(base, 10, 6, FrameMode::RootLocal,
                             SortAlg::Radix8, "_direction_only"));
        out.push_back(makeS4(base, GroupOrder::Morton, WithinOrder::Morton,
                             16, 8, "_primary"));
        out.push_back(makeS5(base, false, 0, 10, FrameMode::RootLocal,
                             "_deg_all_root0"));
    }
    if (isSecondary || isMixed) {
        out.push_back(makeS2(base, 8, FrameMode::RootLocal,
                             SortAlg::StdSort, nullptr));
        out.push_back(makeS2(base, 10, FrameMode::RootLocal,
                             SortAlg::StdSort, nullptr));
        out.push_back(makeS2(base, 10, FrameMode::RootLocal,
                             SortAlg::StdStableSort, nullptr));
        out.push_back(makeS2(base, 10, FrameMode::RootLocal,
                             SortAlg::Radix8, nullptr));
        out.push_back(makeS2(base, 10, FrameMode::RootLocal,
                             SortAlg::Radix11, nullptr));
        out.push_back(makeS2(base, 12, FrameMode::RootLocal,
                             SortAlg::Radix8, nullptr));
        out.push_back(makeS2(base, 10, FrameMode::Scene,
                             SortAlg::Radix8, nullptr));
        out.push_back(makeS2(base, 10, FrameMode::ChunkLocal,
                             SortAlg::Radix8, nullptr));
        out.push_back(makeS3(base, 10, 0, FrameMode::RootLocal,
                             SortAlg::Radix8, nullptr));
        out.push_back(makeS3(base, 10, 3, FrameMode::RootLocal,
                             SortAlg::Radix8, nullptr));
        out.push_back(makeS3(base, 10, 6, FrameMode::RootLocal,
                             SortAlg::Radix8, nullptr));
        out.push_back(makeS3(base, 10, 8, FrameMode::RootLocal,
                             SortAlg::Radix8, nullptr));
        out.push_back(makeS4(base, GroupOrder::Morton, WithinOrder::InputStable,
                             16, 8, nullptr));
        out.push_back(makeS4(base, GroupOrder::Morton, WithinOrder::Morton,
                             16, 8, nullptr));
        out.push_back(makeS5(base, false, 0, 10, FrameMode::RootLocal,
                             nullptr));
        out.push_back(makeS5(base, true, 2, 10, FrameMode::RootLocal,
                             nullptr));
        out.push_back(makeS5(base, true, 3, 10, FrameMode::RootLocal,
                             nullptr));
        out.push_back(makeS5(base, true, 4, 10, FrameMode::RootLocal,
                             nullptr));
        out.push_back(makeS5(base, true, 6, 10, FrameMode::RootLocal,
                             nullptr));
    }
    if (isMixed) {
        out.push_back(makeS4(base, GroupOrder::InputStable,
                             WithinOrder::InputStable, 16, 8, "_mixed"));
        out.push_back(makeS4(base, GroupOrder::Morton, WithinOrder::Morton,
                             16, 8, "_mixed"));
        out.push_back(makeS5(base, true, 3, 10, FrameMode::Scene, "_mixed"));
    }
    if (full && (isPrimary || isMixed)) {
        out.push_back(makeS1Tile(base, false, 12, nullptr));
        out.push_back(makeS1Tile(base, true, 12, nullptr));
    }
    if (full && (isSecondary || isMixed)) {
        for (uint32_t bits : {8u, 10u, 12u}) {
            for (FrameMode fm : {FrameMode::Scene, FrameMode::RootLocal,
                                 FrameMode::ChunkLocal}) {
                out.push_back(makeS2(base, bits, fm, SortAlg::Radix8, "full"));
            }
        }
        for (uint32_t dirBits : {0u, 3u, 6u, 8u}) {
            out.push_back(makeS3(base, 10, dirBits, FrameMode::RootLocal,
                                 SortAlg::StdSort, "full"));
            out.push_back(makeS3(base, 10, dirBits, FrameMode::RootLocal,
                                 SortAlg::Radix8, "full"));
        }
        for (uint32_t tileSize : {8u, 16u, 32u, 64u}) {
            out.push_back(makeS4(base, GroupOrder::InputStable,
                                 WithinOrder::InputStable, tileSize, 8,
                                 "full"));
            out.push_back(makeS4(base, GroupOrder::Morton,
                                 WithinOrder::Morton, tileSize, 8, "full"));
        }
        for (uint32_t region : {4u, 8u, 16u}) {
            out.push_back(makeS4(base, GroupOrder::InputStable,
                                 WithinOrder::InputStable, 16, region, "full"));
            out.push_back(makeS4(base, GroupOrder::Morton,
                                 WithinOrder::Morton, 16, region, "full"));
        }
        out.push_back(makeS5(base, true, 6, 8, FrameMode::RootLocal, "bits8"));
        out.push_back(makeS5(base, true, 6, 12, FrameMode::RootLocal,
                             "bits12"));
    }
    (void)smoke;
    std::vector<StrategyConfig> unique;
    for (const StrategyConfig& s : out) {
        bool exists = false;
        for (const StrategyConfig& u : unique)
            if (u.name == s.name) { exists = true; break; }
        if (!exists) unique.push_back(s);
    }
    return unique;
}

bool isCoreStrategy(const StrategyConfig& s) {
    if (s.id == StrategyId::S0_Original) return true;
    if (s.id == StrategyId::S1_Morton2DFull &&
        s.sortAlg == SortAlg::Radix8) return true;
    if (s.id == StrategyId::S1_TileRasterWithin && s.tileSize == 16u) return true;
    if (s.id == StrategyId::S1_TileMortonWithin && s.tileSize == 16u) return true;
    if (s.id == StrategyId::S2_Morton3DOrigin && s.bitsPerAxis == 10u &&
        s.frameMode == FrameMode::RootLocal &&
        s.sortAlg == SortAlg::Radix8)
        return true;
    if (s.id == StrategyId::S3_OriginDirection && s.directionBits == 6u &&
        s.bitsPerAxis == 10u && s.frameMode == FrameMode::RootLocal &&
        s.sortAlg == SortAlg::Radix8)
        return true;
    if (s.id == StrategyId::S4_TileLocal &&
        s.groupOrder == GroupOrder::Morton &&
        s.withinOrder == WithinOrder::Morton && s.tileSize == 16u &&
        s.regionGridPerAxis == 8u)
        return true;
    if (s.id == StrategyId::S5_RootPrefix && s.prefixDepth == 3u &&
        s.bitsPerAxis == 10u && s.frameMode == FrameMode::RootLocal)
        return true;
    return false;
}

// ---------------------------------------------------------------------------
// Pipeline buffers, classification, sorting, compaction and reconstruction
// ---------------------------------------------------------------------------

struct StageSampleMs {
    double keygen = 0.0;
    double classify = 0.0;
    double sort = 0.0;
    double compact = 0.0;
    double reconstruct = 0.0;
    double total = 0.0;
};

struct TimingStats {
    uint32_t samples = 0;
    double median = 0.0;
    double min = 0.0;
    double max = 0.0;
    double p95 = 0.0;
    double iqr = 0.0;
    double mean = 0.0;
    double stddev = 0.0;
};

TimingStats summarizeSamples(std::vector<double> v) {
    TimingStats s;
    s.samples = static_cast<uint32_t>(v.size());
    if (v.empty()) return s;
    std::sort(v.begin(), v.end());
    s.min = v.front();
    s.max = v.back();
    s.mean = std::accumulate(v.begin(), v.end(), 0.0) /
             static_cast<double>(v.size());
    double var = 0.0;
    for (double x : v) {
        const double d = x - s.mean;
        var += d * d;
    }
    s.stddev = std::sqrt(var / static_cast<double>(v.size()));
    auto percentile = [&v](double q) -> double {
        if (v.size() == 1u) return v.front();
        const double pos = q * static_cast<double>(v.size() - 1u);
        const size_t lo = static_cast<size_t>(std::floor(pos));
        const size_t hi = std::min(v.size() - 1u,
                                   static_cast<size_t>(std::ceil(pos)));
        const double t = pos - static_cast<double>(lo);
        return v[lo] * (1.0 - t) + v[hi] * t;
    };
    s.median = percentile(0.5);
    s.p95 = percentile(0.95);
    s.iqr = percentile(0.75) - percentile(0.25);
    return s;
}

struct BufferByteEntry {
    std::string name;
    uint64_t allocated = 0;
    uint64_t used = 0;
};

struct PipelineBuffers {
    size_t n = 0;
    uint32_t payloadStride = 0;
    KeyLayout layout;
    StrategyConfig config;
    KeygenContext keygen;
    std::vector<RayKey> keys;
    std::vector<uint32_t> permutation;
    std::vector<uint32_t> inputIds; // compact gather metadata extracted once
    std::vector<SortRecord> sortRecords;
    std::vector<SortRecord> sortScratch;
    std::vector<uint64_t> localSortKeys;
    std::vector<uint64_t> localSortTemp;
    std::vector<uint32_t> localSpatialCodes;
    std::vector<uint32_t> localSortIndices;
    std::vector<uint32_t> localRadixCounts;
    std::vector<uint32_t> regionPrefixToLocal;
    bool deriveS4RegionFromKey = false;
    uint32_t s4RegionShift = 0;
    uint32_t pendingValidNoGroupCount = 0;
    uint32_t fallbackKeygenCount = 0;
    uint64_t validKeygenCount = 0;
    std::vector<uint32_t> bucketId;
    std::vector<uint64_t> groupKeys;
    std::vector<uint32_t> groupOrder;
    std::vector<uint32_t> groupDenseToBucket;
    std::vector<uint32_t> bucketCounts;
    std::vector<uint32_t> bucketOffsets;
    std::vector<uint32_t> cursor;
    std::vector<uint32_t> radixCounts;
    std::vector<uint32_t> compactedActive;
    std::vector<uint32_t> compactedOther;
    std::vector<uint32_t> reconstructedIds;
    std::vector<uint8_t> reconstructedPayload;
    std::array<uint64_t, kKeyStateCount> stateCounts{};
    std::array<uint64_t, kRayClassCount> classCounts{};
    std::array<uint64_t, 256> rootCounts{};
    uint32_t bucketCount = 0;
    uint32_t validGroupCount = 0;
    uint32_t activeCount = 0;
    uint32_t otherCount = 0;
    uint32_t radixDigitBits = 0;
    uint32_t radixPassesConfigured = 0;
    uint32_t radixPassesExecuted = 0;
    uint32_t radixPassesSkipped = 0;
    uint32_t tileGroupCount = 0;
    uint32_t regionGroupCount = 0;
    uint32_t s4TileSize = 0;
    uint32_t s4RegionGrid = 0;
    bool bucketsDense = true;
    bool classificationPerformed = false;
    bool separateClassificationUsed = false;
    ClassificationMode classificationMode = ClassificationMode::Auto;
    uint32_t s5DenseSpace = 0;
    uint32_t s5DenseTotal = 0;

    std::vector<BufferByteEntry> inventory() const {
        std::vector<BufferByteEntry> out;
        auto add = [&out](const char* name, const auto& v) {
            out.push_back(BufferByteEntry{
                name,
                static_cast<uint64_t>(v.capacity() * sizeof(typename std::decay_t<decltype(v)>::value_type)),
                static_cast<uint64_t>(v.size() * sizeof(typename std::decay_t<decltype(v)>::value_type))});
        };
        add("keys", keys);
        add("permutation", permutation);
        add("inputIds", inputIds);
        add("sortRecords", sortRecords);
        add("sortScratch", sortScratch);
        add("localSortKeys", localSortKeys);
        add("localSortTemp", localSortTemp);
        add("localSpatialCodes", localSpatialCodes);
        add("localSortIndices", localSortIndices);
        add("localRadixCounts", localRadixCounts);
        add("regionPrefixToLocal", regionPrefixToLocal);
        add("bucketId", bucketId);
        add("groupKeys", groupKeys);
        add("groupOrder", groupOrder);
        add("groupDenseToBucket", groupDenseToBucket);
        add("bucketCounts", bucketCounts);
        add("bucketOffsets", bucketOffsets);
        add("cursor", cursor);
        add("radixCounts", radixCounts);
        add("compactedActive", compactedActive);
        add("compactedOther", compactedOther);
        add("reconstructedIds", reconstructedIds);
        add("reconstructedPayload", reconstructedPayload);
        return out;
    }
};

uint64_t maxRootIdInDataset(const Dataset& d) {
    uint32_t m = 0;
    for (const BatchRay& r : d.rays) m = std::max<uint32_t>(m, r.rootId);
    return std::max<uint32_t>(1u, m + 1u);
}

PipelineBuffers makePipelineBuffers(const Dataset& d,
                                    const StrategyConfig& cfg,
                                    uint32_t payloadStride,
                                    bool allocateForBenchmark) {
    PipelineBuffers p;
    p.n = d.rays.size();
    p.payloadStride = payloadStride;
    p.config = cfg;
    p.classificationMode = cfg.classificationMode;
    p.keygen = makeKeygenContext(d.info.frames, cfg);
    p.layout = p.keygen.layout;
    const size_t n = p.n;
    p.keys.resize(n);
    p.permutation.resize(n);
    std::iota(p.permutation.begin(), p.permutation.end(), 0u);
    if (cfg.id != StrategyId::S0_Original) {
        p.inputIds.resize(n);
        for (size_t i = 0; i < n; ++i)
            p.inputIds[i] = static_cast<uint32_t>(d.rays[i].id);
    }
    p.compactedActive.resize(n);
    p.compactedOther.resize(n);
    p.reconstructedIds.resize(n);
    p.reconstructedPayload.resize(n * static_cast<size_t>(payloadStride));
    const bool globalSort =
        cfg.id == StrategyId::S1_Morton2DFull ||
        cfg.id == StrategyId::S2_Morton3DOrigin ||
        cfg.id == StrategyId::S3_OriginDirection;
    if (globalSort) {
        p.sortRecords.resize(n);
        if (cfg.sortAlg == SortAlg::Radix8 ||
            cfg.sortAlg == SortAlg::Radix11 ||
            cfg.sortAlg == SortAlg::Radix16 ||
            cfg.sortAlg == SortAlg::RadixAdaptive) {
            p.sortScratch.resize(n);
        }
    }
    if (cfg.sortAlg == SortAlg::Radix8 || cfg.sortAlg == SortAlg::Radix11 ||
        cfg.sortAlg == SortAlg::Radix16 || cfg.sortAlg == SortAlg::RadixAdaptive) {
        uint32_t digitBits = cfg.sortAlg == SortAlg::Radix16
                                 ? 16u
                                 : (cfg.sortAlg == SortAlg::Radix11 ? 11u : 8u);
        if (cfg.sortAlg == SortAlg::RadixAdaptive) digitBits = 16u;
        p.radixDigitBits = digitBits;
        p.radixPassesConfigured =
            (p.layout.totalBits() + digitBits - 1u) / digitBits;
        p.radixCounts.resize(1u << digitBits);
    }
    if ((cfg.id == StrategyId::S1_TileMortonWithin ||
         cfg.id == StrategyId::S4_TileLocal) &&
        cfg.withinOrder == WithinOrder::Morton) {
        // Reusable compact scratch for bounded group-local sorts; capped so a
        // pathological single-group input does not allocate a second N-record
        // buffer (fallback uses the total-order index comparator).
        const size_t cap = std::min<size_t>(n, 65536u);
        p.localSortKeys.resize(cap);
        p.localSortTemp.resize(cap);
        if (p.layout.spatialBits <= 32u) p.localSpatialCodes.resize(n);
        p.localSortIndices.resize(cap);
        p.localRadixCounts.resize(4096u);
    }
    // S4 secondary region derivation: when the spatial key uses the same scene
    // frame with 10-bit/power-of-two grid, the top spatial Morton prefix is the
    // exact group key; no BatchRay reread or second double quantization needed.
    if (cfg.id == StrategyId::S4_TileLocal && d.info.hasSecondaryOrigins &&
        cfg.frameMode == FrameMode::Scene && cfg.regionGridPerAxis > 0u) {
        uint32_t rg = cfg.regionGridPerAxis;
        if ((rg & (rg - 1u)) == 0u) {
            uint32_t shift = 0, t = rg;
            while (t > 1u) { t >>= 1u; ++shift; }
            if (shift <= cfg.bitsPerAxis && p.layout.spatialBits >= 3u * shift) {
                p.deriveS4RegionFromKey = true;
                p.s4RegionShift = shift;
                const uint32_t codes = 1u << (3u * shift);
                p.regionPrefixToLocal.resize(codes);
                for (uint32_t code = 0; code < codes; ++code) {
                    uint32_t gx = 0, gy = 0, gz = 0;
                    for (uint32_t bit = 0; bit < shift; ++bit) {
                        const uint32_t digit = (code >> (3u * bit)) & 7u;
                        gx |= ((digit >> 2u) & 1u) << bit;
                        gy |= ((digit >> 1u) & 1u) << bit;
                        gz |= (digit & 1u) << bit;
                    }
                    p.regionPrefixToLocal[code] = (gz * rg + gy) * rg + gx;
                }
            }
        }
    }
    if (strategyIsBucketBased(cfg.id)) {
        p.bucketId.resize(n);
        if (cfg.id == StrategyId::S5_Root ||
            cfg.id == StrategyId::S5_RootPrefix) {
            const uint64_t maxRoot = maxRootIdInDataset(d);
            const uint64_t prefixCount =
                cfg.id == StrategyId::S5_RootPrefix
                    ? (uint64_t{1} << (3u * cfg.prefixDepth))
                    : 1u;
            const uint64_t space = maxRoot * prefixCount;
            // Adaptive dense/sparse choice: keep bounded dense arrays where
            // space is modest AND amortized over the ray count; at small
            // populations (e.g. prefix-6 with 10K rays) sparse radix/stable
            // records avoid huge fixed bucket arrays and zero-init cost.
            p.bucketsDense =
                space <= 2000000ull &&
                space <= static_cast<uint64_t>(std::max<size_t>(n, 1u)) * 4ull;
            if (p.bucketsDense) {
                const size_t total =
                    static_cast<size_t>(space) + kKeyStateCount - 1u;
                p.bucketCounts.assign(total, 0u);
                p.bucketOffsets.assign(total, 0u);
                p.cursor.assign(total, 0u);
                p.s5DenseSpace = static_cast<uint32_t>(space);
                p.s5DenseTotal = static_cast<uint32_t>(total);
            } else {
                p.sortRecords.resize(n);
                p.sortScratch.resize(n);
                p.radixCounts.resize(256u);
            }
        } else {
            uint64_t maxGroups = 0;
            if (cfg.id == StrategyId::S1_TileRasterWithin ||
                cfg.id == StrategyId::S1_TileMortonWithin ||
                cfg.id == StrategyId::S4_TileLocal) {
                if (d.info.hasPrimaryPixels && d.info.gridWidth > 0 &&
                    d.info.gridHeight > 0) {
                    const uint32_t tilesX =
                        (d.info.gridWidth + cfg.tileSize - 1u) / cfg.tileSize;
                    const uint32_t tilesY =
                        (d.info.gridHeight + cfg.tileSize - 1u) / cfg.tileSize;
                    maxGroups += static_cast<uint64_t>(tilesX) * tilesY;
                }
                if (cfg.id == StrategyId::S4_TileLocal &&
                    d.info.hasSecondaryOrigins) {
                    const uint64_t g = cfg.regionGridPerAxis;
                    maxGroups += g * g * g;
                }
            }
            if (maxGroups == 0) maxGroups = 1;
            const size_t total =
                static_cast<size_t>(maxGroups) + kKeyStateCount;
            p.groupKeys.assign(static_cast<size_t>(maxGroups), 0u);
            p.groupOrder.assign(static_cast<size_t>(maxGroups), 0u);
            p.groupDenseToBucket.assign(static_cast<size_t>(maxGroups), 0u);
            p.bucketCounts.assign(total, 0u);
            p.bucketOffsets.assign(total, 0u);
            p.cursor.assign(total, 0u);
        }
    }
    (void)allocateForBenchmark;
    return p;
}

inline uint64_t groupMorton3D(uint32_t gx, uint32_t gy, uint32_t gz,
                              uint32_t gridPerAxis) {
    uint32_t depth = 0;
    uint32_t s = std::max(1u, gridPerAxis);
    while ((1u << depth) < s && depth < 16u) ++depth;
    MortonCode code;
    if (MortonCode::tryFromLocal(glm::i64vec3(gx, gy, gz), depth, code))
        return code.canonicalCode();
    return (static_cast<uint64_t>(gx) << 32) ^
           (static_cast<uint64_t>(gy) << 16) ^ gz;
}

struct GroupQuantResult {
    bool inFrame = false;
    uint32_t gx = 0, gy = 0, gz = 0;
};

GroupQuantResult quantizeSceneRegion(const Frame& scene, uint32_t grid,
                                     const Vec3d& origin) {
    GroupQuantResult out;
    if (!frameIsWellFormed(scene) || !finiteVec(origin) || grid == 0u)
        return out;
    const double base[3] = {scene.origin.x, scene.origin.y, scene.origin.z};
    const double coords[3] = {origin.x, origin.y, origin.z};
    uint32_t idx[3] = {0, 0, 0};
    for (int axis = 0; axis < 3; ++axis) {
        const double rel = (coords[axis] - base[axis]) / scene.extent;
        if (!std::isfinite(rel) || rel < 0.0 || rel >= 1.0) return out;
        const double g = std::floor(rel * static_cast<double>(grid));
        if (!std::isfinite(g) || g < 0.0 || g >= static_cast<double>(grid))
            return out;
        idx[axis] = static_cast<uint32_t>(g);
    }
    out.inFrame = true;
    out.gx = idx[0];
    out.gy = idx[1];
    out.gz = idx[2];
    return out;
}

inline uint64_t prefixOfSpatialCode(uint64_t spatialCode, uint32_t bits,
                                    uint32_t prefixDepth) {
    if (prefixDepth == 0u) return 0u;
    const uint32_t totalSpatialBits = 3u * bits;
    const uint32_t prefixBits = 3u * prefixDepth;
    if (prefixBits >= totalSpatialBits) {
        return spatialCode & lowMask(totalSpatialBits);
    }
    return spatialCode >> (totalSpatialBits - prefixBits);
}

struct FastGroupQuantResult {
    bool handled = false;
    bool inFrame = false;
    uint32_t gx = 0, gy = 0, gz = 0;
};

inline FastGroupQuantResult quantizeSceneRegionFast(const PreparedFrame& pf,
                                                   uint32_t grid,
                                                   const Vec3d& origin) {
    FastGroupQuantResult out;
    if (!pf.wellFormed || !finiteVec(origin) || grid == 0u) {
        out.handled = true; // reference would also reject
        return out;
    }
    constexpr double kRelGuard = 1.0e-12;
    constexpr double kCellGuard = 1.0e-9;
    const double coords[3] = {origin.x, origin.y, origin.z};
    const double g = static_cast<double>(grid);
    uint32_t idx[3] = {0, 0, 0};
    for (int axis = 0; axis < 3; ++axis) {
        const double rel = (coords[axis] - pf.origin[axis]) * pf.invExtent;
        if (!(rel >= kRelGuard && rel < 1.0 - kRelGuard)) return out;
        const double scaled = rel * g;
        if (!(scaled >= kCellGuard && scaled < g - kCellGuard)) return out;
        const int64_t floored = static_cast<int64_t>(scaled);
        const double frac = scaled - static_cast<double>(floored);
        if (!(frac >= kCellGuard && frac <= 1.0 - kCellGuard)) return out;
        if (floored < 0 || floored >= static_cast<int64_t>(grid)) return out;
        idx[axis] = static_cast<uint32_t>(floored);
    }
    out.handled = true;
    out.inFrame = true;
    out.gx = idx[0];
    out.gy = idx[1];
    out.gz = idx[2];
    return out;
}

// M5 deterministic classification-mode policy. Auto keeps fused
// classification where the single keygen+classification scan avoids a
// meaningful key reread (bucket/group paths and S4 secondary region derivation).
// The controlled supplementary matrix overrides this with --classification-mode
// fused|separate to measure both paths apples-to-apples with identical hashes.
bool shouldUseSeparateClassification(const StrategyConfig& cfg,
                                     const DatasetInfo& d) {
    (void)d;
    if (cfg.classificationMode == ClassificationMode::Separate) return true;
    if (cfg.classificationMode == ClassificationMode::Fused) return false;
    // Auto policy: global sort paths (non-bucket) use a compact-key separate
    // classification pass; bucket/group paths (S1 tiles, S4 tile-local, S5
    // root/prefix) use fused direct-field classification because it avoids a
    // full key reread and, for S4 secondary rays, origin requantization.
    // Deterministic strategy-class policy; controlled supplementary runs
    // compare both paths explicitly with identical hashes.
    return !strategyIsBucketBased(cfg.id);
}

inline void resetClassificationState(PipelineBuffers& p) {
    p.stateCounts.fill(0);
    p.classCounts.fill(0);
    p.rootCounts.fill(0);
    p.classificationPerformed = true;
    p.bucketCount = 0;
    p.validGroupCount = 0;
    p.pendingValidNoGroupCount = 0;
    p.fallbackKeygenCount = 0;
    p.validKeygenCount = 0;
}

inline void updateKeyHistograms(PipelineBuffers& p,
                                const ExpectedKeyFields& f) {
    if (f.state < kKeyStateCount) ++p.stateCounts[f.state];
    if (f.rayClass < kRayClassCount) ++p.classCounts[f.rayClass];
    ++p.rootCounts[f.rootId];
}

// Shared classification pass parameterized by a per-ray field source. Fused
// mode's source generates the compact key and returns fields directly (no
// packed-key decode); separate mode's source decodes the compact key written
// by generateKeysOnly. Both paths update exactly the same histograms, group
// ids, bucket counts and key buffers.
template <typename KeySource>
void classifyFromSource(const Dataset& d, PipelineBuffers& p,
                        KeySource&& source) {
    const StrategyConfig& cfg = p.config;
    resetClassificationState(p);
    const size_t n = p.n;
    if (n == 0u) return;

    if (!strategyIsBucketBased(cfg.id)) {
        for (size_t i = 0; i < n; ++i) {
            const ExpectedKeyFields f = source(i);
            updateKeyHistograms(p, f);
        }
        return;
    }

    if (cfg.id == StrategyId::S5_Root ||
        cfg.id == StrategyId::S5_RootPrefix) {
        if (!p.bucketsDense) {
            for (size_t i = 0; i < n; ++i) {
                const ExpectedKeyFields f = source(i);
                updateKeyHistograms(p, f);
            }
            return;
        }
        const uint32_t prefixCount =
            cfg.id == StrategyId::S5_RootPrefix
                ? (1u << (3u * cfg.prefixDepth))
                : 1u;
        const uint32_t prefixDepthS5 = cfg.id == StrategyId::S5_RootPrefix
                                            ? cfg.prefixDepth
                                            : 0u;
        const uint32_t totalSpatialBitsS5 = 3u * cfg.bitsPerAxis;
        const uint32_t prefixBitsS5 = 3u * prefixDepthS5;
        const uint32_t prefixShiftS5 =
            prefixBitsS5 >= totalSpatialBitsS5
                ? 0u
                : totalSpatialBitsS5 - prefixBitsS5;
        const uint64_t prefixMaskS5 =
            prefixDepthS5 == 0u
                ? 0ull
                : (prefixBitsS5 >= totalSpatialBitsS5
                       ? lowMask(totalSpatialBitsS5)
                       : lowMask(prefixBitsS5));
        const uint32_t total =
            p.s5DenseTotal != 0u
                ? p.s5DenseTotal
                : static_cast<uint32_t>(p.bucketOffsets.size());
        const uint32_t space =
            p.s5DenseSpace != 0u
                ? p.s5DenseSpace
                : total - (kKeyStateCount - 1u);
        p.bucketCount = total;
        p.validGroupCount = space;
        std::fill(p.bucketCounts.begin(), p.bucketCounts.begin() + total, 0u);
        for (size_t i = 0; i < n; ++i) {
            const ExpectedKeyFields f = source(i);
            updateKeyHistograms(p, f);
            uint32_t bucket = 0;
            if (f.state == static_cast<uint8_t>(KeyState::Valid)) {
                const uint32_t prefix = static_cast<uint32_t>(
                    (f.spatialCode >> prefixShiftS5) & prefixMaskS5);
                bucket = static_cast<uint32_t>(f.rootId) * prefixCount + prefix;
                if (bucket >= space) bucket = space; // defensive
            } else {
                bucket = space + static_cast<uint32_t>(f.state) - 1u;
            }
            if (bucket >= total) bucket = total - 1u;
            p.bucketId[i] = bucket;
            ++p.bucketCounts[bucket];
        }
        return;
    }

    // S1 tile / S4 tile-local dense groups. Primary groups use pixel tiles;
    // S4 secondary groups derive exact region groups from the spatial Morton
    // prefix when eligible, with reference origin quantization fallback.
    const bool hasPrimaryGroups =
        d.info.hasPrimaryPixels && d.info.gridWidth > 0 &&
        d.info.gridHeight > 0 &&
        (cfg.id == StrategyId::S1_TileRasterWithin ||
         cfg.id == StrategyId::S1_TileMortonWithin ||
         cfg.id == StrategyId::S4_TileLocal);
    const uint32_t tileSize = std::max(1u, cfg.tileSize);
    const bool tilePow2 = (tileSize & (tileSize - 1u)) == 0u;
    uint32_t tileShift = 0;
    if (tilePow2) {
        uint32_t t = tileSize;
        while (t > 1u) { t >>= 1u; ++tileShift; }
    }
    const uint32_t tilesX = hasPrimaryGroups
                                ? (d.info.gridWidth + tileSize - 1u) / tileSize
                                : 0u;
    const uint32_t tilesY = hasPrimaryGroups
                                ? (d.info.gridHeight + tileSize - 1u) / tileSize
                                : 0u;
    const uint64_t tileGroups =
        static_cast<uint64_t>(tilesX) * static_cast<uint64_t>(tilesY);
    const bool hasSecondaryGroups =
        cfg.id == StrategyId::S4_TileLocal && d.info.hasSecondaryOrigins;
    const uint32_t rg = cfg.regionGridPerAxis;
    const uint64_t regionGroups =
        hasSecondaryGroups ? static_cast<uint64_t>(rg) * rg * rg : 0u;
    const size_t maxGroups = static_cast<size_t>(tileGroups + regionGroups);
    const size_t tailSlots = kKeyStateCount;
    if (p.bucketCounts.size() < maxGroups + tailSlots) {
        p.bucketCounts.resize(maxGroups + tailSlots);
    }
    if (p.cursor.size() < maxGroups) p.cursor.resize(maxGroups);
    std::fill(p.bucketCounts.begin(),
              p.bucketCounts.begin() + maxGroups + tailSlots, 0u);
    std::fill(p.cursor.begin(), p.cursor.begin() + maxGroups, 0u);
    p.tileGroupCount = static_cast<uint32_t>(tileGroups);
    p.regionGroupCount = static_cast<uint32_t>(regionGroups);
    p.s4TileSize = tileSize;
    p.s4RegionGrid = rg;
    uint32_t activeGroups = 0;
    uint32_t validNoGroupCount = 0;
    const PreparedFrame& scenePrepared = p.keygen.scene;
    for (size_t i = 0; i < n; ++i) {
        const ExpectedKeyFields f = source(i);
        updateKeyHistograms(p, f);
        if (f.state != static_cast<uint8_t>(KeyState::Valid)) {
            p.bucketId[i] = static_cast<uint32_t>(maxGroups);
            continue;
        }
        const BatchRay& r = d.rays[i];
        uint64_t dense = 0;
        bool validGroup = false;
        bool primaryGroup = false;
        bool regionFromKey = false;
        uint32_t regionPrefix = 0;
        if (hasPrimaryGroups && r.pixelValid) {
            const uint32_t tx = tilePow2 ? (r.pixelX >> tileShift)
                                         : (r.pixelX / tileSize);
            const uint32_t ty = tilePow2 ? (r.pixelY >> tileShift)
                                         : (r.pixelY / tileSize);
            if (tx < tilesX && ty < tilesY) {
                dense = static_cast<uint64_t>(ty) * tilesX + tx;
                validGroup = true;
                primaryGroup = true;
            }
        }
        if (!validGroup && hasSecondaryGroups && !r.pixelValid) {
            if (p.deriveS4RegionFromKey) {
                const uint32_t bits3 = 3u * p.s4RegionShift;
                if (p.layout.spatialBits >= bits3) {
                    const uint32_t prefix = static_cast<uint32_t>(
                        f.spatialCode >>
                        (p.layout.spatialBits - bits3));
                    if (prefix < p.regionPrefixToLocal.size()) {
                        const uint64_t local = p.regionPrefixToLocal[prefix];
                        dense = tileGroups + local;
                        validGroup = true;
                        regionFromKey = true;
                        regionPrefix = prefix;
                    }
                }
            }
            if (!validGroup) {
                const FastGroupQuantResult fast =
                    quantizeSceneRegionFast(scenePrepared, rg, r.origin);
                GroupQuantResult q;
                if (fast.handled) {
                    q.inFrame = fast.inFrame;
                    q.gx = fast.gx;
                    q.gy = fast.gy;
                    q.gz = fast.gz;
                } else {
                    q = quantizeSceneRegion(d.info.frames.scene, rg, r.origin);
                }
                if (q.inFrame) {
                    const uint64_t local =
                        (static_cast<uint64_t>(q.gz) * rg + q.gy) * rg + q.gx;
                    dense = tileGroups + local;
                    validGroup = true;
                }
            }
        }
        if (!validGroup) {
            p.bucketId[i] = static_cast<uint32_t>(maxGroups);
            ++validNoGroupCount;
            continue;
        }
        p.bucketId[i] = static_cast<uint32_t>(dense);
        if (p.cursor[dense] == 0u) {
            p.groupOrder[activeGroups++] = static_cast<uint32_t>(dense);
            if (primaryGroup) {
                const uint32_t tx = static_cast<uint32_t>(dense % tilesX);
                const uint32_t ty = static_cast<uint32_t>(dense / tilesX);
                p.groupKeys[dense] = morton2DInterleaveFast(tx, ty);
            } else if (regionFromKey) {
                p.groupKeys[dense] =
                    (uint64_t{1} << 63) | static_cast<uint64_t>(regionPrefix);
            } else {
                const uint64_t local = dense - tileGroups;
                const uint32_t gx = static_cast<uint32_t>(local % rg);
                const uint32_t gy = static_cast<uint32_t>((local / rg) % rg);
                const uint32_t gz = static_cast<uint32_t>((local / rg) / rg);
                p.groupKeys[dense] =
                    (uint64_t{1} << 63) | groupMorton3D(gx, gy, gz, rg);
            }
        }
        ++p.cursor[dense];
    }
    p.validGroupCount = activeGroups;
    p.pendingValidNoGroupCount = validNoGroupCount;
}

// Separate-keygen path: writes compact 16-byte keys only. Classification is
// timed separately in runOneIteration and reads the compact key stream.
void generateKeysOnly(const Dataset& d, PipelineBuffers& p) {
    const size_t n = p.n;
    for (size_t i = 0; i < n; ++i) {
        (void)generateRayKeyInto(d.rays[i], static_cast<uint64_t>(i),
                                 p.keygen, p.keys[i]);
    }
}

// Fused pass: keygen returns semantic fields directly and classification uses
// them without decoding packedKey three times per ray.
void generateAndClassifyFused(const Dataset& d, PipelineBuffers& p) {
    auto source = [&d, &p](size_t i) -> ExpectedKeyFields {
        ExpectedKeyFields f;
        (void)generateRayKeyIntoFields(d.rays[i],
                                       static_cast<uint64_t>(i), p.keygen,
                                       p.keys[i], f);
        return f;
    };
    classifyFromSource(d, p, source);
}

void finalizeClassification(const Dataset& d, PipelineBuffers& p) {
    (void)d;
    const StrategyConfig& cfg = p.config;
    if (!strategyIsBucketBased(cfg.id)) return;
    if (cfg.id == StrategyId::S5_Root ||
        cfg.id == StrategyId::S5_RootPrefix) {
        if (!p.bucketsDense) return;
        uint32_t running = 0;
        for (uint32_t b = 0; b < p.bucketCount; ++b) {
            p.bucketOffsets[b] = running;
            running += p.bucketCounts[b];
        }
        return;
    }
    const uint32_t activeGroups = p.validGroupCount;
    if (cfg.groupOrder == GroupOrder::Morton) {
        std::sort(p.groupOrder.begin(), p.groupOrder.begin() + activeGroups,
                  [&p](uint32_t a, uint32_t b) {
                      if (p.groupKeys[a] != p.groupKeys[b])
                          return p.groupKeys[a] < p.groupKeys[b];
                      return a < b;
                  });
    }
    for (uint32_t rank = 0; rank < activeGroups; ++rank)
        p.groupDenseToBucket[p.groupOrder[rank]] = rank;
    p.validGroupCount = activeGroups;
    p.bucketCount = activeGroups + kKeyStateCount;
    std::fill(p.bucketCounts.begin(),
              p.bucketCounts.begin() + p.bucketCount, 0u);
    for (uint32_t rank = 0; rank < activeGroups; ++rank)
        p.bucketCounts[rank] = p.cursor[p.groupOrder[rank]];
    p.bucketCounts[activeGroups] = p.pendingValidNoGroupCount;
    for (uint32_t s = 1; s < kKeyStateCount; ++s)
        p.bucketCounts[activeGroups + s] =
            static_cast<uint32_t>(p.stateCounts[s]);
    uint32_t running = 0;
    for (uint32_t b = 0; b < p.bucketCount; ++b) {
        p.bucketOffsets[b] = running;
        running += p.bucketCounts[b];
    }
}

inline uint32_t chooseAdaptiveRadixDigitBits(
    const std::vector<SortRecord>& records, uint32_t layoutBits) {
    if (records.size() <= 1u) return 8u;
    uint64_t allOr = 0;
    uint64_t allAnd = ~uint64_t{0};
    for (const SortRecord& r : records) {
        allOr |= r.key;
        allAnd &= r.key;
    }
    const uint64_t varying = allOr ^ allAnd;
    double bestCost = std::numeric_limits<double>::infinity();
    uint32_t bestBits = 8u;
    for (uint32_t db : {8u, 11u, 16u}) {
        const uint32_t buckets = 1u << db;
        const uint32_t mask = buckets - 1u;
        const uint32_t passCount = (layoutBits + db - 1u) / db;
        uint32_t varyingPasses = 0;
        for (uint32_t pass = 0; pass < passCount; ++pass) {
            const uint32_t shift = pass * db;
            const uint64_t passMask =
                (static_cast<uint64_t>(mask) << shift);
            if ((varying & passMask) != 0u) ++varyingPasses;
        }
        if (varyingPasses == 0u) varyingPasses = 1u;
        const double histBytes = static_cast<double>(buckets) * 4.0;
        // M5 deterministic cost model calibrated to the controlled M4
        // winner: histogram slots larger than the 4096-entry L1-friendly
        // window incur a large cache/clear/prefix-access penalty; no runtime
        // timing feedback is used. On representative 50-bit keys this chooses
        // 11-bit digits (5 passes, 2048 slots) over 8-bit or 16-bit (65536
        // slots) without changing ordering or hashes.
        const double histPenalty =
            buckets > 4096u ? histBytes * 512.0 : histBytes;
        const double cost = static_cast<double>(varyingPasses) *
                            (static_cast<double>(records.size()) * 32.0 +
                             histPenalty);
        if (cost < bestCost) {
            bestCost = cost;
            bestBits = db;
        }
    }
    return bestBits;
}

inline void radixSortRecords(std::vector<SortRecord>& records,
                             std::vector<SortRecord>& scratch,
                             std::vector<uint32_t>& counts,
                             uint32_t digitBits, uint32_t layoutBits,
                             PipelineBuffers& p) {
    const size_t n = records.size();
    if (n <= 1u) {
        if (n == 1u) p.permutation[0] = records[0].index;
        return;
    }
    const uint32_t buckets = 1u << digitBits;
    const uint32_t mask = buckets - 1u;
    const uint32_t passCount =
        (layoutBits + digitBits - 1u) / digitBits;
    uint64_t allOr = 0;
    uint64_t allAnd = ~uint64_t{0};
    for (const SortRecord& r : records) {
        allOr |= r.key;
        allAnd &= r.key;
    }
    uint64_t varying = allOr ^ allAnd;
    p.radixDigitBits = digitBits;
    p.radixPassesConfigured = passCount;
    p.radixPassesExecuted = 0;
    p.radixPassesSkipped = 0;
    std::vector<SortRecord>* src = &records;
    std::vector<SortRecord>* dst = &scratch;
    for (uint32_t pass = 0; pass < passCount; ++pass) {
        const uint32_t shift = pass * digitBits;
        const uint64_t passMask = (uint64_t{mask} << shift);
        if ((varying & passMask) == 0u) {
            ++p.radixPassesSkipped;
            continue;
        }
        std::fill(counts.begin(), counts.begin() + buckets, 0u);
        for (size_t i = 0; i < n; ++i) {
            const uint32_t digit = static_cast<uint32_t>(
                ((*src)[i].key >> shift) & mask);
            ++counts[digit];
        }
        uint32_t sum = 0;
        for (uint32_t b = 0; b < buckets; ++b) {
            const uint32_t c = counts[b];
            counts[b] = sum;
            sum += c;
        }
        for (size_t i = 0; i < n; ++i) {
            const SortRecord rec = (*src)[i];
            const uint32_t digit = static_cast<uint32_t>(
                (rec.key >> shift) & mask);
            (*dst)[counts[digit]++] = rec;
        }
        std::swap(src, dst);
        ++p.radixPassesExecuted;
    }
    for (size_t i = 0; i < n; ++i) p.permutation[i] = (*src)[i].index;
}

void performSort(const StrategyConfig& cfg, PipelineBuffers& p) {
    const size_t n = p.n;
    if (n == 0u) return;
    if (cfg.id == StrategyId::S1_Morton2DFull ||
        cfg.id == StrategyId::S2_Morton3DOrigin ||
        cfg.id == StrategyId::S3_OriginDirection) {
        std::vector<SortRecord>& records = p.sortRecords;
        for (size_t i = 0; i < n; ++i)
            records[i] = SortRecord{p.keys[i].packedKey,
                                    static_cast<uint32_t>(i)};
        if (cfg.sortAlg == SortAlg::StdSort) {
            std::sort(records.begin(), records.end(),
                      [](const SortRecord& a, const SortRecord& b) {
                          return a.key < b.key;
                      });
            for (size_t i = 0; i < n; ++i)
                p.permutation[i] = records[i].index;
        } else if (cfg.sortAlg == SortAlg::StdStableSort) {
            std::stable_sort(records.begin(), records.end(),
                             [](const SortRecord& a, const SortRecord& b) {
                                 return a.key < b.key;
                             });
            for (size_t i = 0; i < n; ++i)
                p.permutation[i] = records[i].index;
        } else {
            uint32_t digitBits =
                cfg.sortAlg == SortAlg::Radix16
                    ? 16u
                    : (cfg.sortAlg == SortAlg::Radix11 ? 11u : 8u);
            if (cfg.sortAlg == SortAlg::RadixAdaptive)
                digitBits = chooseAdaptiveRadixDigitBits(
                    records, p.layout.totalBits());
            if (p.radixCounts.size() < (size_t{1} << digitBits))
                p.radixCounts.resize(size_t{1} << digitBits);
            radixSortRecords(records, p.sortScratch, p.radixCounts,
                             digitBits, p.layout.totalBits(), p);
        }
        return;
    }
    if (strategyIsBucketBased(cfg.id)) {
        if (cfg.id == StrategyId::S5_Root ||
            cfg.id == StrategyId::S5_RootPrefix) {
            if (!p.bucketsDense) {
                std::vector<SortRecord>& records = p.sortRecords;
                if (records.size() < n) records.resize(n);
                const uint32_t prefixDepth =
                    cfg.id == StrategyId::S5_RootPrefix ? cfg.prefixDepth
                                                        : 0u;
                for (size_t i = 0; i < n; ++i) {
                    const RayKey& k = p.keys[i];
                    const uint32_t prefix = static_cast<uint32_t>(
                        prefixOfSpatialCode(keySpatialCode(k, p.layout),
                                            cfg.bitsPerAxis, prefixDepth));
                    const uint64_t bucketKey =
                        (static_cast<uint64_t>(keyState(k, p.layout)) << 26) |
                        (static_cast<uint64_t>(keyRootId(k, p.layout)) << 18) |
                        static_cast<uint64_t>(prefix);
                    records[i] = SortRecord{bucketKey,
                                            static_cast<uint32_t>(i)};
                }
                if (p.radixCounts.size() < 256u) p.radixCounts.resize(256u);
                if (p.sortScratch.size() < n) p.sortScratch.resize(n);
                // bucketKey uses state(3)+root(8)+prefix(<=18) in 29 bits.
                radixSortRecords(records, p.sortScratch, p.radixCounts, 8u,
                                 29u, p);
                return;
            }
            const size_t total = p.bucketOffsets.size();
            for (size_t b = 0; b < total; ++b)
                p.cursor[b] = p.bucketOffsets[b];
            for (size_t i = 0; i < n; ++i) {
                const uint32_t bucket = p.bucketId[i];
                p.permutation[p.cursor[bucket]++] = static_cast<uint32_t>(i);
            }
            return;
        }
        // S1 tile / S4 tile-local: map dense group ids to final bucket ranks
        // during the single stable scatter pass and retain final bucketId for
        // validation/grouping contracts.
        const uint32_t maxGroups =
            static_cast<uint32_t>(p.groupKeys.size());
        const size_t total = p.bucketOffsets.size();
        for (size_t b = 0; b < total; ++b) p.cursor[b] = p.bucketOffsets[b];
        for (size_t i = 0; i < n; ++i) {
            const uint32_t dense = p.bucketId[i];
            uint32_t bucket = 0;
            const uint8_t state = keyState(p.keys[i], p.layout);
            if (dense < maxGroups) {
                bucket = p.groupDenseToBucket[dense];
            } else if (state ==
                       static_cast<uint8_t>(KeyState::Valid)) {
                bucket = p.validGroupCount;
            } else {
                bucket = p.validGroupCount + state;
                if (bucket >= p.bucketCount) bucket = p.bucketCount - 1u;
            }
            p.bucketId[i] = bucket;
            const uint32_t pos = p.cursor[bucket]++;
            p.permutation[pos] = static_cast<uint32_t>(i);
            if (!p.localSpatialCodes.empty())
                p.localSpatialCodes[pos] = static_cast<uint32_t>(
                    keySpatialCode(p.keys[i], p.layout));
        }
        if (cfg.withinOrder == WithinOrder::Morton) {
            const bool haveScratch = !p.localSortKeys.empty();
            const size_t scratchCap = p.localSortKeys.size();
            const bool canPackSpatial =
                p.layout.spatialBits <= 32u &&
                p.n <= static_cast<size_t>(0xFFFFFFFFu);
            const auto log2IfPow2 = [](uint32_t v, uint32_t& out) -> bool {
                if (v == 0u || (v & (v - 1u)) != 0u) return false;
                out = 0;
                while (v > 1u) { v >>= 1u; ++out; }
                return true;
            };
            uint32_t tileShift = 0;
            const bool tileIsPow2 =
                log2IfPow2(p.s4TileSize, tileShift);
            const uint32_t spatialBits = p.layout.spatialBits;
            for (uint32_t group = 0; group < p.validGroupCount; ++group) {
                const uint32_t begin = p.bucketOffsets[group];
                const uint32_t count = p.bucketCounts[group];
                if (count <= 1u) continue;
                // Determine whether this group is a primary pixel tile or a
                // secondary region. Power-of-two tile/region grids align with
                // high Morton bits, so only the low within-group bits need
                // sorting (stable counting/radix sort instead of comparison).
                const uint32_t dense = p.groupOrder[group];
                const bool primaryGroup =
                    p.tileGroupCount > 0u && dense < p.tileGroupCount;
                uint32_t withinBits = 32u;
                if (primaryGroup && tileIsPow2 && p.s4TileSize != 0u &&
                    spatialBits >= 2u * tileShift &&
                    spatialBits == 24u) {
                    withinBits = 2u * tileShift;
                } else if (!primaryGroup && p.s4RegionGrid != 0u) {
                    uint32_t regionShift = 0;
                    if (log2IfPow2(p.s4RegionGrid, regionShift) &&
                        regionShift <= p.keygen.cfg.bitsPerAxis &&
                        spatialBits >= 3u * regionShift) {
                        withinBits = spatialBits - 3u * regionShift;
                    }
                }
                const bool haveSpatial = !p.localSpatialCodes.empty();
                const bool useCounting =
                    haveSpatial && withinBits <= 12u &&
                    !p.localRadixCounts.empty() && haveScratch &&
                    count <= scratchCap;
                const bool useRadix =
                    haveSpatial && !useCounting && withinBits <= 24u &&
                    haveScratch && count <= scratchCap &&
                    !p.localSortTemp.empty();
                if (useCounting) {
                    const uint32_t buckets = 1u << withinBits;
                    const uint32_t mask = buckets - 1u;
                    uint32_t* counts = p.localRadixCounts.data();
                    std::fill(counts, counts + buckets, 0u);
                    std::vector<uint32_t>& tmp = p.localSortIndices;
                    const uint32_t* spatial =
                        p.localSpatialCodes.empty()
                            ? nullptr
                            : p.localSpatialCodes.data() + begin;
                    for (uint32_t j = 0; j < count; ++j) {
                        const uint32_t key = spatial[j] & mask;
                        ++counts[key];
                    }
                    uint32_t running = 0;
                    for (uint32_t b = 0; b < buckets; ++b) {
                        const uint32_t c = counts[b];
                        counts[b] = running;
                        running += c;
                    }
                    for (uint32_t j = 0; j < count; ++j) {
                        const uint32_t idx = p.permutation[begin + j];
                        const uint32_t key = spatial[j] & mask;
                        tmp[counts[key]++] = idx;
                    }
                    for (uint32_t j = 0; j < count; ++j)
                        p.permutation[begin + j] = tmp[j];
                } else if (useRadix) {
                    const uint32_t mask =
                        withinBits == 32u ? 0xFFFFFFFFu
                                          : ((1u << withinBits) - 1u);
                    std::vector<uint64_t>& keys = p.localSortKeys;
                    std::vector<uint64_t>& tmp = p.localSortTemp;
                    const uint32_t* spatial = p.localSpatialCodes.data() + begin;
                    for (uint32_t j = 0; j < count; ++j) {
                        const uint32_t idx = p.permutation[begin + j];
                        const uint64_t local = spatial[j] & mask;
                        keys[j] = (local << 32) |
                                  static_cast<uint64_t>(idx);
                    }
                    const uint32_t passes =
                        (withinBits + 7u) / 8u;
                    std::vector<uint64_t>* src = &keys;
                    std::vector<uint64_t>* dst = &tmp;
                    uint32_t* counts = p.localRadixCounts.data();
                    for (uint32_t pass = 0; pass < passes; ++pass) {
                        std::fill(counts, counts + 256u, 0u);
                        const uint32_t shift = 32u + pass * 8u;
                        for (uint32_t j = 0; j < count; ++j) {
                            const uint32_t digit = static_cast<uint32_t>(
                                ((*src)[j] >> shift) & 0xFFu);
                            ++counts[digit];
                        }
                        uint32_t running = 0;
                        for (uint32_t b = 0; b < 256u; ++b) {
                            const uint32_t c = counts[b];
                            counts[b] = running;
                            running += c;
                        }
                        for (uint32_t j = 0; j < count; ++j) {
                            const uint64_t v = (*src)[j];
                            const uint32_t digit = static_cast<uint32_t>(
                                (v >> shift) & 0xFFu);
                            (*dst)[counts[digit]++] = v;
                        }
                        std::swap(src, dst);
                    }
                    for (uint32_t j = 0; j < count; ++j)
                        p.permutation[begin + j] =
                            static_cast<uint32_t>((*src)[j] & 0xFFFFFFFFull);
                } else if (haveScratch && count <= scratchCap &&
                           canPackSpatial && haveSpatial) {
                    std::vector<uint64_t>& scratch = p.localSortKeys;
                    const uint32_t* spatial = p.localSpatialCodes.data() + begin;
                    for (uint32_t j = 0; j < count; ++j) {
                        const uint32_t idx = p.permutation[begin + j];
                        scratch[j] = (static_cast<uint64_t>(spatial[j]) << 32) |
                                     static_cast<uint64_t>(idx);
                    }
                    std::sort(scratch.begin(), scratch.begin() + count);
                    for (uint32_t j = 0; j < count; ++j)
                        p.permutation[begin + j] =
                            static_cast<uint32_t>(scratch[j] & 0xFFFFFFFFull);
                } else {
                    std::sort(p.permutation.begin() + begin,
                              p.permutation.begin() + begin + count,
                              [&p](uint32_t a, uint32_t b) {
                                  const uint64_t sa =
                                      keySpatialCode(p.keys[a], p.layout);
                                  const uint64_t sb =
                                      keySpatialCode(p.keys[b], p.layout);
                                  if (sa != sb) return sa < sb;
                                  return p.keys[a].inputOrdinal <
                                         p.keys[b].inputOrdinal;
                              });
                }
            }
        }
        return;
    }
}

void performCompaction(const StrategyConfig& cfg, PipelineBuffers& p) {
    if (cfg.id == StrategyId::S0_Original) return;
    const size_t n = p.n;
    if (n == 0u) {
        p.activeCount = 0;
        p.otherCount = 0;
        return;
    }
    // Every strategy sorts state as its most-significant order component, so
    // valid rays form a prefix of the sorted permutation. Copy the partition
    // sequentially, with a fallback scan if that invariant is ever violated.
    const uint32_t n32 = static_cast<uint32_t>(n);
    uint32_t active =
        p.stateCounts[0] <= n ? static_cast<uint32_t>(p.stateCounts[0]) : n32;
    const bool boundaryOk =
        active <= n32 &&
        (active == 0u ||
         keyState(p.keys[p.permutation[active - 1u]], p.layout) ==
             static_cast<uint8_t>(KeyState::Valid)) &&
        (active == n32 ||
         keyState(p.keys[p.permutation[active]], p.layout) !=
             static_cast<uint8_t>(KeyState::Valid));
    if (boundaryOk) {
        std::copy_n(p.permutation.begin(), active,
                    p.compactedActive.begin());
        std::copy(p.permutation.begin() + active, p.permutation.end(),
                  p.compactedOther.begin());
        p.activeCount = active;
        p.otherCount = n32 - active;
        return;
    }
    p.activeCount = 0;
    p.otherCount = 0;
    for (size_t pos = 0; pos < n; ++pos) {
        const uint32_t idx = p.permutation[pos];
        if (keyState(p.keys[idx], p.layout) ==
            static_cast<uint8_t>(KeyState::Valid))
            p.compactedActive[p.activeCount++] = idx;
        else
            p.compactedOther[p.otherCount++] = idx;
    }
}

template <size_t S>
inline void copyFixedBytes(uint8_t* dst, const uint8_t* src) {
    static_assert(S % 8u == 0u, "fixed copy stride multiple of 8");
    // Fixed-size memcpy lets the compiler inline vectorized 16-byte moves for
    // 32/64/96 B strides instead of explicit 8-byte word loops; payload bytes,
    // ordering and output addresses are identical.
    std::memcpy(dst, src, S);
}

template <size_t S>
void reconstructStride(const Dataset& d,
                       const std::vector<uint8_t>& payload,
                       PipelineBuffers& p) {
    (void)d;
    const size_t n = p.n;
    const uint32_t* perm = p.permutation.data();
    const uint32_t* inIds = p.inputIds.data();
    const uint8_t* src = payload.data();
    uint8_t* dst = p.reconstructedPayload.data();
    uint32_t* ids = p.reconstructedIds.data();
    if constexpr (S == 0) {
        for (size_t pos = 0; pos < n; ++pos) {
            ids[pos] = inIds[perm[pos]];
        }
    } else {
        constexpr size_t kPrefetchDistance = 8;
#if defined(__GNUC__) || defined(__clang__)
        const bool prefetch = true;
#else
        const bool prefetch = false;
#endif
        for (size_t pos = 0; pos < n; ++pos) {
#if defined(__GNUC__) || defined(__clang__)
            if (prefetch && pos + kPrefetchDistance < n) {
                const uint32_t nidx = perm[pos + kPrefetchDistance];
                const uint8_t* np = src + static_cast<size_t>(nidx) * S;
                __builtin_prefetch(np, 0, 2);
                __builtin_prefetch(np + 64, 0, 2);
                __builtin_prefetch(inIds + nidx, 0, 2);
            }
#else
            (void)prefetch;
#endif
            const uint32_t idx = perm[pos];
            ids[pos] = inIds[idx];
            copyFixedBytes<S>(dst + pos * S,
                              src + static_cast<size_t>(idx) * S);
        }
    }
}

void performReconstruction(const Dataset& d,
                           const std::vector<uint8_t>& payload,
                           uint32_t payloadStride, const StrategyConfig& cfg,
                           PipelineBuffers& p) {
    if (cfg.id == StrategyId::S0_Original) return;
    switch (payloadStride) {
    case 0: reconstructStride<0>(d, payload, p); break;
    case 32: reconstructStride<32>(d, payload, p); break;
    case 64: reconstructStride<64>(d, payload, p); break;
    case 96: reconstructStride<96>(d, payload, p); break;
    default:
        for (size_t pos = 0; pos < p.n; ++pos) {
            const uint32_t idx = p.permutation[pos];
            p.reconstructedIds[pos] = !p.inputIds.empty()
                                          ? p.inputIds[idx]
                                          : static_cast<uint32_t>(d.rays[idx].id);
            if (payloadStride > 0u) {
                std::memcpy(
                    p.reconstructedPayload.data() +
                        pos * static_cast<size_t>(payloadStride),
                    payload.data() +
                        static_cast<size_t>(idx) * payloadStride,
                    payloadStride);
            }
        }
        break;
    }
}

StageSampleMs runOneIteration(const Dataset& d,
                              const std::vector<uint8_t>& payload,
                              uint32_t payloadStride,
                              const StrategyConfig& cfg, PipelineBuffers& p) {
    StageSampleMs t;
    using Clock = std::chrono::steady_clock;
    if (cfg.id == StrategyId::S0_Original) {
        p.permutation.resize(d.rays.size());
        std::iota(p.permutation.begin(), p.permutation.end(), 0u);
        return t;
    }
    const auto totalStart = Clock::now();
    const bool separate =
        shouldUseSeparateClassification(p.config, d.info);
    p.separateClassificationUsed = separate;
    if (!separate) {
        const auto start = Clock::now();
        generateAndClassifyFused(d, p);
        t.keygen = std::chrono::duration<double, std::milli>(
                       Clock::now() - start)
                       .count();
    } else {
        const auto start = Clock::now();
        generateKeysOnly(d, p);
        t.keygen = std::chrono::duration<double, std::milli>(
                       Clock::now() - start)
                       .count();
    }
    {
        const auto start = Clock::now();
        if (separate) {
            auto source = [&p](size_t i) -> ExpectedKeyFields {
                return decodeKeyFast(p.layout, p.keys[i]);
            };
            classifyFromSource(d, p, source);
        }
        finalizeClassification(d, p);
        t.classify = std::chrono::duration<double, std::milli>(
                         Clock::now() - start)
                         .count();
    }
    {
        const auto start = Clock::now();
        performSort(cfg, p);
        t.sort = std::chrono::duration<double, std::milli>(Clock::now() - start)
                     .count();
    }
    {
        const auto start = Clock::now();
        performCompaction(cfg, p);
        t.compact = std::chrono::duration<double, std::milli>(
                        Clock::now() - start)
                        .count();
    }
    {
        const auto start = Clock::now();
        performReconstruction(d, payload, payloadStride, cfg, p);
        t.reconstruct = std::chrono::duration<double, std::milli>(
                            Clock::now() - start)
                            .count();
    }
    t.total = std::chrono::duration<double, std::milli>(Clock::now() - totalStart)
                  .count();
    return t;
}

// ---------------------------------------------------------------------------
// Deterministic hashes and validation
// ---------------------------------------------------------------------------

uint64_t hashOrderIds(const Dataset& d, const std::vector<uint32_t>& perm) {
    uint64_t h = fnv1aInit();
    for (uint32_t idx : perm) {
        const uint64_t id = d.rays[idx].id;
        h = fnv1aUpdate(h, &id, sizeof(id));
    }
    return h;
}

uint64_t hashMapping(const std::vector<uint32_t>& perm) {
    uint64_t h = fnv1aInit();
    for (uint32_t idx : perm) h = fnv1aUpdate(h, &idx, sizeof(idx));
    return h;
}

uint64_t hashReconstruction(const Dataset& d,
                            const std::vector<uint8_t>& payload,
                            uint32_t payloadStride,
                            const StrategyConfig& cfg,
                            const PipelineBuffers& p) {
    uint64_t h = fnv1aInit();
    if (cfg.id == StrategyId::S0_Original) {
        for (const BatchRay& r : d.rays) h = fnv1aUpdate(h, &r.id, sizeof(r.id));
    } else {
        for (uint64_t id : p.reconstructedIds)
            h = fnv1aUpdate(h, &id, sizeof(id));
    }
    const std::vector<uint8_t>& outPayload =
        cfg.id == StrategyId::S0_Original ? payload : p.reconstructedPayload;
    if (payloadStride > 0u) {
        h = fnv1aUpdate(h, outPayload.data(),
                        outPayload.size() * sizeof(uint8_t));
    }
    return h;
}

struct ValidationResult {
    bool passed = true;
    uint64_t checks = 0;
    std::vector<std::string> failures;
    uint64_t orderHash = 0;
    uint64_t mappingHash = 0;
    uint64_t resultHash = 0;
    uint64_t activeCount = 0;
    uint64_t otherCount = 0;
    std::array<uint64_t, kKeyStateCount> stateCounts{};
};

void validationCheck(ValidationResult& r, bool condition,
                     std::string_view message) {
    ++r.checks;
    if (!condition) {
        r.passed = false;
        if (r.failures.size() < 24u)
            r.failures.emplace_back(message);
    }
}

template <typename MessageFn>
inline void validationCheckLazy(ValidationResult& r, bool condition,
                                MessageFn&& messageFn) {
    ++r.checks;
    if (!condition) {
        r.passed = false;
        if (r.failures.size() < 24u)
            r.failures.push_back(messageFn());
    }
}

ValidationResult validatePipeline(const Dataset& d,
                                  const std::vector<uint8_t>& payload,
                                  uint32_t payloadStride,
                                  const StrategyConfig& cfg,
                                  const PipelineBuffers& p) {
    ValidationResult r;
    const size_t n = d.rays.size();
    validationCheck(r, d.rays.size() == n, "dataset size self-check");
    if (cfg.id == StrategyId::S0_Original) {
        validationCheck(r, p.permutation.size() == n, "S0 permutation size");
        for (size_t i = 0; i < std::min(n, p.permutation.size()); ++i)
            validationCheckLazy(r, p.permutation[i] == i, [i] {
                return "S0 identity permutation at " + std::to_string(i);
            });
        for (size_t i = 0; i < n; ++i) {
            const BatchRay& ray = d.rays[i];
            validationCheck(r, ray.id == i, "S0 unique id == ordinal");
            if (payloadStride > 0u) {
                for (uint32_t b = 0; b < payloadStride; ++b) {
                    if (payload[i * payloadStride + b] !=
                        static_cast<uint8_t>(payloadBytePattern(ray.id, b))) {
                        validationCheck(r, false, "S0 payload pattern mismatch");
                        break;
                    }
                }
            }
        }
        r.orderHash = hashOrderIds(d, p.permutation);
        r.mappingHash = hashMapping(p.permutation);
        r.resultHash = hashReconstruction(d, payload, payloadStride, cfg, p);
        r.activeCount = n;
        return r;
    }
    validationCheck(r, p.permutation.size() == n, "permutation size == N");
    validationCheck(r, p.keys.size() == n, "key size == N");
    validationCheck(r, p.reconstructedIds.size() == n, "reconstructedIds size == N");
    validationCheck(r,
                    p.reconstructedPayload.size() ==
                        n * static_cast<size_t>(payloadStride),
                    "reconstructedPayload size == N*payloadStride");
    std::vector<uint8_t> seen(n, 0u);
    std::vector<uint32_t> keyStateCount(kKeyStateCount, 0u);
    std::vector<uint32_t> keyClassCount(kRayClassCount, 0u);
    std::vector<uint32_t> keyRootCount(256, 0u);
    for (size_t i = 0; i < n; ++i) {
        const RayKey& k = p.keys[i];
        validationCheckLazy(r, k.inputOrdinal == i, [i] {
            return "key input ordinal preserved at " + std::to_string(i);
        });
        ExpectedKeyFields dec;
        const bool decoded = decodeKeyFields(p.layout, k.packedKey, dec);
        validationCheck(r, decoded, "key decodes within layout bits");
        if (!decoded) continue;
        validationCheck(r, dec.state < kKeyStateCount, "key state range");
        validationCheck(r, dec.rayClass < kRayClassCount, "key class range");
        if (dec.state < kKeyStateCount) ++keyStateCount[dec.state];
        if (dec.rayClass < kRayClassCount) ++keyClassCount[dec.rayClass];
        ++keyRootCount[dec.rootId];
        if (dec.state != static_cast<uint8_t>(KeyState::Valid)) {
            validationCheck(r, dec.spatialCode == 0u && dec.chunkId == 0u &&
                                   dec.directionBucket == 0u,
                            "invalid/overflow key has no spatial payload");
        }
        if (dec.state == static_cast<uint8_t>(KeyState::Valid) &&
            cfg.id == StrategyId::S3_OriginDirection) {
            validationCheck(r,
                            dec.directionBucket <
                                (cfg.directionBits == 0
                                     ? 1u
                                     : (1u << cfg.directionBits)),
                            "direction bucket in range");
        }
    }
    for (uint32_t s = 0; s < kKeyStateCount; ++s)
        validationCheck(r, keyStateCount[s] == p.stateCounts[s],
                        "state histogram matches keys");
    for (uint32_t c = 0; c < kRayClassCount; ++c)
        validationCheck(r, keyClassCount[c] == p.classCounts[c],
                        "class histogram matches keys");
    // Restore compacted vectors capacity view: they are pre-sized N; the
    // leading counts are the actual compacted contents.
    validationCheck(r, p.activeCount + p.otherCount == n,
                    "active + non-active == N");
    for (size_t i = 0; i < n; ++i) {
        const uint32_t idx = p.permutation[i];
        validationCheck(r, idx < n, "permutation index in range");
        if (idx >= n) continue;
        validationCheck(r, seen[idx] == 0u, "no duplicate ray in permutation");
        seen[idx] = 1u;
        validationCheck(r, p.reconstructedIds[i] == d.rays[idx].id,
                        "reconstructed id at sorted position matches permuted ray");
        validationCheck(r, d.rays[idx].id == idx,
                        "unique id equals ordinal in generated dataset");
        if (payloadStride > 0u) {
            const uint8_t* out = p.reconstructedPayload.data() +
                                 i * static_cast<size_t>(payloadStride);
            const uint8_t* src = payload.data() +
                                 static_cast<size_t>(idx) * payloadStride;
            if (std::memcmp(out, src, payloadStride) != 0)
                validationCheck(r, false, "payload bytes preserved after reconstruction");
            for (uint32_t b = 0; b < payloadStride; ++b) {
                if (out[b] !=
                    static_cast<uint8_t>(payloadBytePattern(d.rays[idx].id, b))) {
                    validationCheck(r, false, "reconstructed payload pattern integrity");
                    break;
                }
            }
        }
        if (i > 0 && p.permutation[i - 1] < n) {
            const uint8_t prevState =
                keyState(p.keys[p.permutation[i - 1]], p.layout);
            const uint8_t curState = keyState(p.keys[idx], p.layout);
            validationCheckLazy(r, prevState <= curState,
                                [i, prevState, curState] {
                return "state bucket order nondecreasing at pos " +
                       std::to_string(i) + " prev_state=" +
                       std::to_string(prevState) + " cur_state=" +
                       std::to_string(curState);
            });
        }
    }
    for (size_t i = 0; i < n; ++i)
        validationCheck(r, seen[i] == 1u, "every input ray present once");
    // Compaction partition validation.
    std::vector<uint8_t> compactSeen(n, 0u);
    for (uint32_t i = 0; i < p.activeCount; ++i) {
        const uint32_t idx = p.compactedActive[i];
        validationCheck(r, idx < n, "compacted active index range");
        if (idx < n) {
            validationCheck(r, compactSeen[idx] == 0u, "active unique");
            compactSeen[idx] = 1u;
            validationCheck(r,
                            keyState(p.keys[idx], p.layout) ==
                                static_cast<uint8_t>(KeyState::Valid),
                            "compacted active ray has valid state");
        }
    }
    for (uint32_t i = 0; i < p.otherCount; ++i) {
        const uint32_t idx = p.compactedOther[i];
        validationCheck(r, idx < n, "compacted other index range");
        if (idx < n) {
            validationCheck(r, compactSeen[idx] == 0u, "other unique");
            compactSeen[idx] = 1u;
            validationCheck(r,
                            keyState(p.keys[idx], p.layout) !=
                                static_cast<uint8_t>(KeyState::Valid),
                            "compacted non-active ray has non-valid state");
        }
    }
    for (size_t i = 0; i < n; ++i)
        validationCheck(r, compactSeen[i] == 1u,
                        "compaction covers every ray exactly once");
    validationCheck(r, p.activeCount == p.stateCounts[0],
                    "active count equals valid state count");
    r.activeCount = p.activeCount;
    r.otherCount = p.otherCount;
    r.stateCounts = p.stateCounts;

    // Strategy-specific ordering validation.
    if (cfg.id == StrategyId::S1_Morton2DFull ||
        cfg.id == StrategyId::S2_Morton3DOrigin ||
        cfg.id == StrategyId::S3_OriginDirection) {
        for (size_t i = 1; i < n; ++i) {
            const RayKey& a = p.keys[p.permutation[i - 1]];
            const RayKey& b = p.keys[p.permutation[i]];
            validationCheck(r, a.packedKey <= b.packedKey,
                            "packed key order nondecreasing");
            if ((cfg.sortAlg == SortAlg::StdStableSort ||
                 cfg.sortAlg == SortAlg::Radix8 ||
                 cfg.sortAlg == SortAlg::Radix11 ||
                 cfg.sortAlg == SortAlg::Radix16 ||
                 cfg.sortAlg == SortAlg::RadixAdaptive) &&
                a.packedKey == b.packedKey) {
                validationCheck(r, a.inputOrdinal < b.inputOrdinal,
                                "stable tie preserves input ordinal");
            }
        }
    } else if (cfg.id == StrategyId::S1_TileRasterWithin ||
               cfg.id == StrategyId::S1_TileMortonWithin ||
               cfg.id == StrategyId::S4_TileLocal) {
        for (size_t i = 1; i < n; ++i) {
            const uint32_t pa = p.permutation[i - 1];
            const uint32_t pb = p.permutation[i];
            validationCheck(r, p.bucketId[pa] <= p.bucketId[pb],
                            "group bucket order nondecreasing");
            if (p.bucketId[pa] == p.bucketId[pb] &&
                p.bucketId[pa] < p.validGroupCount) {
                const RayKey& a = p.keys[pa];
                const RayKey& b = p.keys[pb];
                if (cfg.withinOrder == WithinOrder::Morton) {
                    const uint64_t sa = keySpatialCode(a, p.layout);
                    const uint64_t sb = keySpatialCode(b, p.layout);
                    validationCheck(r,
                                    sa < sb ||
                                        (sa == sb &&
                                         a.inputOrdinal < b.inputOrdinal),
                                    "within-group Morton order and tie");
                } else {
                    validationCheck(r, a.inputOrdinal < b.inputOrdinal,
                                    "within-group input stable order");
                }
            }
        }
    } else if (cfg.id == StrategyId::S5_Root ||
               cfg.id == StrategyId::S5_RootPrefix) {
        if (p.bucketsDense) {
            for (size_t i = 1; i < n; ++i) {
                const uint32_t pa = p.permutation[i - 1];
                const uint32_t pb = p.permutation[i];
                validationCheck(r, p.bucketId[pa] <= p.bucketId[pb],
                                "S5 bucket order nondecreasing");
                if (p.bucketId[pa] == p.bucketId[pb]) {
                    validationCheck(r,
                                    p.keys[pa].inputOrdinal <
                                        p.keys[pb].inputOrdinal,
                                    "S5 bucket stable input tie");
                }
            }
        } else {
            const auto bk = [&cfg, &p](uint32_t idx) {
                const RayKey& k = p.keys[idx];
                return std::tuple<uint8_t, uint8_t, uint32_t>(
                    keyState(k, p.layout), keyRootId(k, p.layout),
                    static_cast<uint32_t>(prefixOfSpatialCode(
                        keySpatialCode(k, p.layout), cfg.bitsPerAxis,
                        cfg.id == StrategyId::S5_RootPrefix ? cfg.prefixDepth
                                                            : 0u)));
            };
            for (size_t i = 1; i < n; ++i) {
                const uint32_t pa = p.permutation[i - 1];
                const uint32_t pb = p.permutation[i];
                validationCheck(r, bk(pa) <= bk(pb),
                                "S5 sparse bucket order nondecreasing");
                if (bk(pa) == bk(pb)) {
                    validationCheck(r,
                                    p.keys[pa].inputOrdinal <
                                        p.keys[pb].inputOrdinal,
                                    "S5 sparse stable input tie");
                }
            }
        }
    }
    r.orderHash = hashOrderIds(d, p.permutation);
    r.mappingHash = hashMapping(p.permutation);
    r.resultHash = hashReconstruction(d, payload, payloadStride, cfg, p);
    return r;
}

// ---------------------------------------------------------------------------
// Grouping-quality metrics (separate non-timed stage; algorithmic proxies only)
// ---------------------------------------------------------------------------

struct MetricReference {
    uint32_t cellCode = 0;
    uint32_t pixelCode = 0;
    uint32_t syntheticRecord = 0;
    uint16_t cx = 0, cy = 0, cz = 0;
    uint8_t originValid = 0;
    uint8_t dirValid = 0;
    uint8_t dirBucket = 0;
    uint8_t pixelValid = 0;
};

std::vector<MetricReference> buildMetricReference(const Dataset& d) {
    std::vector<MetricReference> ref(d.rays.size());
    for (size_t i = 0; i < d.rays.size(); ++i) {
        const BatchRay& ray = d.rays[i];
        MetricReference& m = ref[i];
        if (ray.pixelValid) {
            m.pixelValid = 1;
            m.pixelCode = static_cast<uint32_t>(
                morton2DInterleave(ray.pixelX % (1u << kMaxPixelBits),
                                   ray.pixelY % (1u << kMaxPixelBits),
                                   kMaxPixelBits));
            m.syntheticRecord =
                m.pixelCode & (kSyntheticNodeRecords - 1u);
        }
        const QuantizedOrigin q =
            quantizeOrigin3D(d.info.frames.scene, kReferenceMetricBits,
                             ray.origin);
        if (q.state == KeyState::Valid) {
            m.originValid = 1;
            m.cellCode = static_cast<uint32_t>(q.spatialCode);
            m.cx = static_cast<uint16_t>(q.cx);
            m.cy = static_cast<uint16_t>(q.cy);
            m.cz = static_cast<uint16_t>(q.cz);
            if (!m.pixelValid)
                m.syntheticRecord =
                    m.cellCode & (kSyntheticNodeRecords - 1u);
        }
        const DirectionQuantized dq =
            quantizeDirection(ray.direction, kReferenceDirectionBits);
        if (dq.valid) {
            m.dirValid = 1;
            m.dirBucket = dq.bucket;
        }
    }
    return ref;
}

struct GroupingMetrics {
    // Spatial origin / pixel locality.
    uint64_t originPairs = 0;
    double originManhattanMean = 0.0;
    double originManhattanMedian = 0.0;
    uint32_t originManhattanMax = 0;
    double originFracGt1 = 0.0;
    uint64_t originValidRays = 0;
    uint64_t originDistinctCells = 0;
    uint64_t originMaxCellOccupancy = 0;
    double originCellOccupancyEntropy = 0.0;
    std::array<uint64_t, 8> originJumpHistogram{};
    std::array<uint64_t, 8> pixelJumpHistogram{};
    std::array<uint64_t, 8> originOccupancyHistogram{};
    std::array<uint64_t, 64> directionBucketOccupancy{};
    uint64_t pixelPairs = 0;
    double pixelManhattanMean = 0.0;
    double pixelManhattanMedian = 0.0;
    uint32_t pixelManhattanMax = 0;
    double pixelFracGt1 = 0.0;
    // Root/prefix runs.
    uint64_t rootRuns = 0;
    double rootRunMean = 0.0;
    uint64_t rootRunMax = 0;
    double rootConsecutiveSameFraction = 0.0;
    uint64_t prefixRuns = 0;
    double prefixRunMean = 0.0;
    uint64_t prefixRunMax = 0;
    double prefixConsecutiveSameFraction = 0.0;
    uint64_t prefixDistinct = 0;
    uint64_t prefixTop1Share = 0;
    uint64_t prefixTop10Share = 0;
    double prefixEntropy = 0.0;
    // Direction coherence.
    uint64_t directionPairs = 0;
    double directionDotMean = 0.0;
    double directionDotMedian = 0.0;
    double directionFracGt090 = 0.0;
    double directionFracGt099 = 0.0;
    uint64_t directionDistinctBuckets = 0;
    double directionEntropy = 0.0;
    double directionMaxBucketShare = 0.0;
    // Workgroup-like 64-ray groups.
    uint64_t groups64 = 0;
    double group64DominantClassMean = 0.0;
    double group64AllSameClassFraction = 0.0;
    double group64DominantRootMean = 0.0;
    double group64AllSameRootFraction = 0.0;
    double group64DominantPrefixMean = 0.0;
    double group64AllSamePrefixFraction = 0.0;
    double group64DominantDirectionBucketMean = 0.0;
    double group64AllSameDirectionBucketFraction = 0.0;
    double group64SpatialSpreadMean = 0.0;
    double group64BudgetRangeMean = 0.0;
    // Synthetic 96 B record model (NOT production node-table traffic).
    uint64_t syntheticPairs = 0;
    double syntheticRecordJumpMean = 0.0;
    double syntheticCacheLineSwitchFraction = 0.0;
    double syntheticPageSwitchFraction = 0.0;
    double syntheticRecordRegionSwitchFraction = 0.0;
    uint64_t syntheticDistinctRecords = 0;
    uint64_t syntheticDistinctPages = 0;
    uint64_t metricTempBytes = 0;
};

struct HistStats {
    uint64_t count = 0;
    double mean = 0.0;
    double median = 0.0;
    uint32_t maxValue = 0;
    double fracGt1 = 0.0;
};

HistStats histogramStats(const std::vector<uint64_t>& hist, uint64_t count,
                         uint64_t gt1Count) {
    HistStats s;
    s.count = count;
    if (count == 0) return s;
    double sum = 0.0;
    uint64_t seen = 0;
    uint64_t medianBin = 0;
    const uint64_t half = (count + 1u) / 2u;
    bool haveMedian = false;
    for (size_t i = 0; i < hist.size(); ++i) {
        if (hist[i] != 0) {
            sum += static_cast<double>(i) * static_cast<double>(hist[i]);
            s.maxValue = static_cast<uint32_t>(i);
            if (!haveMedian && seen + hist[i] >= half) {
                medianBin = i;
                haveMedian = true;
            }
            seen += hist[i];
        }
    }
    s.mean = sum / static_cast<double>(count);
    s.median = static_cast<double>(medianBin);
    s.fracGt1 = static_cast<double>(gt1Count) / static_cast<double>(count);
    return s;
}

size_t jumpHistogramBin(uint32_t jump) {
    if (jump <= 2u) return jump; // 0,1,2
    if (jump <= 4u) return 3u;
    if (jump <= 8u) return 4u;
    if (jump <= 16u) return 5u;
    if (jump <= 32u) return 6u;
    return 7u;
}
size_t occupancyHistogramBin(uint32_t occupancy) {
    if (occupancy <= 2u) return occupancy - 1u;
    if (occupancy <= 4u) return 2u;
    if (occupancy <= 8u) return 3u;
    if (occupancy <= 16u) return 4u;
    if (occupancy <= 32u) return 5u;
    if (occupancy <= 64u) return 6u;
    return 7u;
}

GroupingMetrics computeGroupingMetrics(const Dataset& d,
                                       const std::vector<MetricReference>& ref,
                                       const std::vector<uint32_t>& perm) {
    GroupingMetrics m;
    const size_t n = perm.size();
    // Origin cell Manhattan and pixel Manhattan histograms (bounded 0..4095).
    std::vector<uint64_t> originHist(4096, 0u);
    std::vector<uint64_t> pixelHist(4096, 0u);
    std::vector<uint64_t> dotHist(4096, 0u);
    uint64_t originSum = 0, pixelSum = 0, originGt1 = 0, pixelGt1 = 0;
    bool havePrevOrigin = false, havePrevPixel = false, havePrevDir = false;
    uint32_t prevCx = 0, prevCy = 0, prevCz = 0;
    uint32_t prevPx = 0, prevPy = 0;
    Vec3d prevDir;
    uint64_t dirSumCount = 0, dirGt090 = 0, dirGt099 = 0;
    double dirSum = 0.0;
    // Root runs.
    uint64_t rootRuns = 0, rootRunMax = 0, rootSamePairs = 0, rootPairs = 0;
    uint8_t prevRoot = 0;
    bool haveRoot = false;
    uint64_t currentRootRun = 0;
    // Prefix runs over valid rays (invalid rays break runs).
    uint64_t prefixRuns = 0, prefixRunMax = 0, prefixSame = 0, prefixPairs = 0;
    uint32_t prevPrefixKey = 0;
    bool havePrefix = false;
    uint64_t currentPrefixRun = 0;
    std::vector<uint32_t> prefixCounts(256u * 512u, 0u);
    // Direction buckets (64).
    std::array<uint64_t, 64> dirBucketCounts{};
    // Synthetic record proxy.
    uint64_t synPairs = 0, synJumps = 0, synLineSwitch = 0, synPageSwitch = 0;
    uint64_t synRegionSwitch = 0;
    bool havePrevSyn = false;
    uint32_t prevSyn = 0;
    uint64_t prevSynLine = 0, prevSynPage = 0, prevSynRegion = 0;
    std::vector<uint32_t> validCells;
    std::vector<uint32_t> validSynthetic;
    if (m.originPairs == 0) {
        validCells.reserve(n);
        validSynthetic.reserve(n);
    }
    for (size_t pos = 0; pos < n; ++pos) {
        const uint32_t idx = perm[pos];
        const MetricReference& r = ref[idx];
        const BatchRay& ray = d.rays[idx];
        // Root runs over all rays.
        if (!haveRoot) {
            haveRoot = true;
            prevRoot = ray.rootId;
            currentRootRun = 1;
            ++rootRuns;
        } else {
            ++rootPairs;
            if (ray.rootId == prevRoot) {
                ++currentRootRun;
                ++rootSamePairs;
            } else {
                rootRunMax = std::max(rootRunMax, currentRootRun);
                prevRoot = ray.rootId;
                currentRootRun = 1;
                ++rootRuns;
            }
        }
        if (r.originValid) {
            ++m.originValidRays;
            validCells.push_back(r.cellCode);
            const uint32_t prefix = static_cast<uint32_t>(
                prefixOfSpatialCode(r.cellCode, kReferenceMetricBits,
                                    kReferencePrefixDepth));
            const uint32_t prefixKey =
                (static_cast<uint32_t>(ray.rootId) << 9) | prefix;
            ++prefixCounts[prefixKey & (prefixCounts.size() - 1u)];
            if (!havePrefix) {
                havePrefix = true;
                prevPrefixKey = prefixKey;
                currentPrefixRun = 1;
                ++prefixRuns;
            } else {
                ++prefixPairs;
                if (prefixKey == prevPrefixKey) {
                    ++currentPrefixRun;
                    ++prefixSame;
                } else {
                    prefixRunMax = std::max(prefixRunMax, currentPrefixRun);
                    prevPrefixKey = prefixKey;
                    currentPrefixRun = 1;
                    ++prefixRuns;
                }
            }
            if (havePrevOrigin) {
                const uint32_t d0 = static_cast<uint32_t>(
                    std::abs(static_cast<int>(r.cx) - static_cast<int>(prevCx)) +
                    std::abs(static_cast<int>(r.cy) - static_cast<int>(prevCy)) +
                    std::abs(static_cast<int>(r.cz) - static_cast<int>(prevCz)));
                const uint32_t bin = std::min<uint32_t>(d0, 4095u);
                ++originHist[bin];
                ++m.originJumpHistogram[jumpHistogramBin(d0)];
                originSum += bin;
                ++m.originPairs;
                if (d0 > 1u) ++originGt1;
            }
            prevCx = r.cx;
            prevCy = r.cy;
            prevCz = r.cz;
            havePrevOrigin = true;
        } else {
            havePrevOrigin = false;
            havePrefix = false;
            if (currentPrefixRun > 0u)
                prefixRunMax = std::max(prefixRunMax, currentPrefixRun);
            currentPrefixRun = 0;
        }
        if (r.pixelValid) {
            const uint32_t px = ray.pixelX;
            const uint32_t py = ray.pixelY;
            if (havePrevPixel) {
                const uint32_t d0 = static_cast<uint32_t>(
                    std::abs(static_cast<int>(px) - static_cast<int>(prevPx)) +
                    std::abs(static_cast<int>(py) - static_cast<int>(prevPy)));
                const uint32_t bin = std::min<uint32_t>(d0, 4095u);
                ++pixelHist[bin];
                ++m.pixelJumpHistogram[jumpHistogramBin(d0)];
                pixelSum += bin;
                ++m.pixelPairs;
                if (d0 > 1u) ++pixelGt1;
            }
            prevPx = px;
            prevPy = py;
            havePrevPixel = true;
        } else {
            havePrevPixel = false;
        }
        if (r.dirValid) {
            ++dirBucketCounts[r.dirBucket & 63u];
            const Vec3d cur = normalizeOrZero(ray.direction);
            if (havePrevDir) {
                const double dotValue =
                    std::clamp(dot(prevDir, cur), -1.0, 1.0);
                const uint32_t bin = static_cast<uint32_t>(
                    std::clamp(std::floor((dotValue + 1.0) * 0.5 * 4096.0),
                               0.0, 4095.0));
                ++dotHist[bin];
                dirSum += dotValue;
                ++dirSumCount;
                ++m.directionPairs;
                if (dotValue > 0.9) ++dirGt090;
                if (dotValue > 0.99) ++dirGt099;
            }
            prevDir = cur;
            havePrevDir = true;
        } else {
            havePrevDir = false;
        }
        if (r.pixelValid || r.originValid) {
            const uint32_t sIdx = r.syntheticRecord;
            validSynthetic.push_back(sIdx);
            if (havePrevSyn) {
                const uint32_t jump = sIdx > prevSyn ? sIdx - prevSyn
                                                     : prevSyn - sIdx;
                synJumps += jump;
                ++synPairs;
                const uint64_t line =
                    (static_cast<uint64_t>(sIdx) * kSyntheticRecordBytes) /
                    kSyntheticCacheLineBytes;
                const uint64_t page =
                    (static_cast<uint64_t>(sIdx) * kSyntheticRecordBytes) /
                    kSyntheticPageBytes;
                const uint64_t region =
                    static_cast<uint64_t>(sIdx) / 1024u;
                if (line != prevSynLine) ++synLineSwitch;
                if (page != prevSynPage) ++synPageSwitch;
                if (region != prevSynRegion) ++synRegionSwitch;
            }
            prevSyn = sIdx;
            prevSynLine =
                (static_cast<uint64_t>(sIdx) * kSyntheticRecordBytes) /
                kSyntheticCacheLineBytes;
            prevSynPage =
                (static_cast<uint64_t>(sIdx) * kSyntheticRecordBytes) /
                kSyntheticPageBytes;
            prevSynRegion = static_cast<uint64_t>(sIdx) / 1024u;
            havePrevSyn = true;
        } else {
            havePrevSyn = false;
        }
    }
    rootRunMax = std::max(rootRunMax, currentRootRun);
    prefixRunMax = std::max(prefixRunMax, currentPrefixRun);
    m.rootRuns = rootRuns;
    m.rootRunMean = rootRuns ? static_cast<double>(n) / rootRuns : 0.0;
    m.rootRunMax = rootRunMax;
    m.rootConsecutiveSameFraction =
        rootPairs ? static_cast<double>(rootSamePairs) / rootPairs : 0.0;
    m.prefixRuns = prefixRuns;
    m.prefixRunMean = prefixRuns
                          ? static_cast<double>(
                                std::accumulate(prefixCounts.begin(),
                                                prefixCounts.end(), 0ull)) /
                                static_cast<double>(prefixRuns)
                          : 0.0;
    m.prefixRunMax = prefixRunMax;
    m.prefixConsecutiveSameFraction =
        prefixPairs ? static_cast<double>(prefixSame) / prefixPairs : 0.0;
    // Prefix distinct/top shares/entropy.
    {
        uint64_t total = 0;
        std::vector<uint32_t> counts;
        for (uint32_t c : prefixCounts) {
            if (c != 0u) {
                counts.push_back(c);
                total += c;
            }
        }
        m.prefixDistinct = counts.size();
        std::sort(counts.begin(), counts.end(), std::greater<uint32_t>());
        uint64_t top10 = 0;
        for (size_t i = 0; i < counts.size() && i < 10u; ++i)
            top10 += counts[i];
        m.prefixTop1Share = counts.empty() ? 0u : counts[0];
        m.prefixTop10Share = top10;
        double ent = 0.0;
        if (total > 0) {
            for (uint32_t c : counts) {
                const double p = static_cast<double>(c) / total;
                ent -= p * std::log2(p);
            }
        }
        m.prefixEntropy = ent;
    }
    const HistStats oh = histogramStats(originHist, m.originPairs, originGt1);
    m.originManhattanMean = oh.mean;
    m.originManhattanMedian = oh.median;
    m.originManhattanMax = oh.maxValue;
    m.originFracGt1 = oh.fracGt1;
    const HistStats ph = histogramStats(pixelHist, m.pixelPairs, pixelGt1);
    m.pixelManhattanMean = ph.mean;
    m.pixelManhattanMedian = ph.median;
    m.pixelManhattanMax = ph.maxValue;
    m.pixelFracGt1 = ph.fracGt1;
    m.directionDotMean =
        dirSumCount ? dirSum / static_cast<double>(dirSumCount) : 0.0;
    double dotMedian = 0.0;
    {
        const uint64_t half = (m.directionPairs + 1u) / 2u;
        uint64_t seen = 0;
        for (size_t i = 0; i < dotHist.size(); ++i) {
            if (dotHist[i] == 0) continue;
            if (seen + dotHist[i] >= half) {
                const double binValue =
                    (static_cast<double>(i) + 0.5) / 4096.0 * 2.0 - 1.0;
                dotMedian = binValue;
                break;
            }
            seen += dotHist[i];
        }
    }
    m.directionDotMedian = dotMedian;
    m.directionFracGt090 =
        m.directionPairs
            ? static_cast<double>(dirGt090) / m.directionPairs
            : 0.0;
    m.directionFracGt099 =
        m.directionPairs
            ? static_cast<double>(dirGt099) / m.directionPairs
            : 0.0;
    {
        m.directionBucketOccupancy = dirBucketCounts;
        uint64_t total = 0;
        double maxShare = 0.0;
        double ent = 0.0;
        uint64_t distinct = 0;
        for (uint64_t c : dirBucketCounts) {
            if (c == 0) continue;
            ++distinct;
            total += c;
            maxShare = std::max(maxShare, static_cast<double>(c));
        }
        for (uint64_t c : dirBucketCounts) {
            if (c == 0) continue;
            const double p = static_cast<double>(c) /
                             static_cast<double>(std::max<uint64_t>(1, total));
            ent -= p * std::log2(p);
        }
        m.directionDistinctBuckets = distinct;
        m.directionEntropy = ent;
        m.directionMaxBucketShare =
            total ? maxShare / static_cast<double>(total) : 0.0;
    }
    // Occupancy of origin cells and synthetic records (sorted copies; metrics
    // stage only, excluded from timed preparation and pipeline memory).
    m.metricTempBytes =
        (validCells.size() + validSynthetic.size()) * sizeof(uint32_t) * 2u;
    if (!validCells.empty()) {
        std::sort(validCells.begin(), validCells.end());
        size_t run = 1;
        std::vector<uint32_t> occupancy;
        for (size_t i = 1; i < validCells.size(); ++i) {
            if (validCells[i] == validCells[i - 1]) {
                ++run;
            } else {
                occupancy.push_back(static_cast<uint32_t>(run));
                run = 1;
            }
        }
        occupancy.push_back(static_cast<uint32_t>(run));
        m.originDistinctCells = occupancy.size();
        uint64_t maxOcc = 0;
        double ent = 0.0;
        const double total = static_cast<double>(validCells.size());
        for (uint32_t c : occupancy) {
            maxOcc = std::max<uint64_t>(maxOcc, c);
            ++m.originOccupancyHistogram[occupancyHistogramBin(c)];
            const double p = static_cast<double>(c) / total;
            ent -= p * std::log2(p);
        }
        m.originMaxCellOccupancy = maxOcc;
        m.originCellOccupancyEntropy = ent;
    }
    if (!validSynthetic.empty()) {
        std::sort(validSynthetic.begin(), validSynthetic.end());
        std::vector<uint32_t> unique;
        unique.reserve(validSynthetic.size());
        for (uint32_t v : validSynthetic)
            if (unique.empty() || unique.back() != v) unique.push_back(v);
        m.syntheticDistinctRecords = unique.size();
        uint64_t pages = 0, prevPage = ~uint64_t{0};
        for (uint32_t v : unique) {
            const uint64_t page =
                (static_cast<uint64_t>(v) * kSyntheticRecordBytes) /
                kSyntheticPageBytes;
            if (page != prevPage) {
                ++pages;
                prevPage = page;
            }
        }
        m.syntheticDistinctPages = pages;
    }
    m.syntheticPairs = synPairs;
    m.syntheticRecordJumpMean =
        synPairs ? static_cast<double>(synJumps) / synPairs : 0.0;
    m.syntheticCacheLineSwitchFraction =
        synPairs ? static_cast<double>(synLineSwitch) / synPairs : 0.0;
    m.syntheticPageSwitchFraction =
        synPairs ? static_cast<double>(synPageSwitch) / synPairs : 0.0;
    m.syntheticRecordRegionSwitchFraction =
        synPairs ? static_cast<double>(synRegionSwitch) / synPairs : 0.0;

    // 64-ray workgroup-like homogeneity/spread metrics.
    {
        m.groups64 = (n + kWorkgroupLikeRays - 1u) / kWorkgroupLikeRays;
        double sumDomClass = 0, sumSameClass = 0, sumDomRoot = 0,
               sumSameRoot = 0, sumDomPrefix = 0, sumSamePrefix = 0,
               sumDomDir = 0, sumSameDir = 0, sumSpread = 0, sumBudget = 0;
        uint64_t countedSpread = 0;
        for (uint64_t g = 0; g < m.groups64; ++g) {
            const size_t begin = g * kWorkgroupLikeRays;
            const size_t end =
                std::min(n, begin + static_cast<size_t>(kWorkgroupLikeRays));
            const size_t gs = end - begin;
            if (gs == 0) continue;
            std::array<uint32_t, kWorkgroupLikeRays> cls{}, roots{},
                prefixes{}, dirs{};
            uint32_t budgetMin = std::numeric_limits<uint32_t>::max();
            uint32_t budgetMax = 0;
            double sumX = 0.0, sumY = 0.0, sumZ = 0.0;
            size_t originCount = 0;
            for (size_t k = 0; k < gs; ++k) {
                const uint32_t idx = perm[begin + k];
                const MetricReference& r = ref[idx];
                const BatchRay& ray = d.rays[idx];
                cls[k] = ray.rayClass;
                roots[k] = ray.rootId;
                prefixes[k] = r.originValid
                                  ? ((static_cast<uint32_t>(ray.rootId) << 9) |
                                     static_cast<uint32_t>(prefixOfSpatialCode(
                                         r.cellCode, kReferenceMetricBits,
                                         kReferencePrefixDepth)))
                                  : 0xFFFFFFFFu;
                dirs[k] = r.dirValid ? r.dirBucket : 0xFFu;
                budgetMin = std::min<uint32_t>(budgetMin, ray.stepBudget);
                budgetMax = std::max<uint32_t>(budgetMax, ray.stepBudget);
                if (r.originValid) {
                    sumX += r.cx;
                    sumY += r.cy;
                    sumZ += r.cz;
                    ++originCount;
                }
            }
            auto dominant = [gs](std::array<uint32_t, kWorkgroupLikeRays>& a) {
                // Count only first gs entries; use local copy sort.
                std::sort(a.begin(), a.begin() + static_cast<ptrdiff_t>(gs));
                uint32_t best = 0, run = 0, prev = 0;
                bool first = true;
                for (size_t k = 0; k < gs; ++k) {
                    if (first || a[k] != prev) {
                        run = 1;
                        prev = a[k];
                        first = false;
                    } else {
                        ++run;
                    }
                    best = std::max(best, run);
                }
                return best;
            };
            const uint32_t dClass = dominant(cls);
            const uint32_t dRoot = dominant(roots);
            const uint32_t dPrefix = dominant(prefixes);
            const uint32_t dDir = dominant(dirs);
            sumDomClass += static_cast<double>(dClass) / gs;
            sumDomRoot += static_cast<double>(dRoot) / gs;
            sumDomPrefix += static_cast<double>(dPrefix) / gs;
            sumDomDir += static_cast<double>(dDir) / gs;
            if (dClass == gs) sumSameClass += 1.0;
            if (dRoot == gs) sumSameRoot += 1.0;
            if (dPrefix == gs) sumSamePrefix += 1.0;
            if (dDir == gs) sumSameDir += 1.0;
            if (originCount > 0) {
                const double mx = sumX / originCount;
                const double my = sumY / originCount;
                const double mz = sumZ / originCount;
                double spread = 0.0;
                for (size_t k = 0; k < gs; ++k) {
                    const MetricReference& r = ref[perm[begin + k]];
                    if (!r.originValid) continue;
                    spread += std::fabs(r.cx - mx) + std::fabs(r.cy - my) +
                              std::fabs(r.cz - mz);
                }
                sumSpread += spread / originCount;
                ++countedSpread;
            }
            sumBudget += static_cast<double>(budgetMax - budgetMin);
        }
        const double invGroups = m.groups64
                                     ? 1.0 / static_cast<double>(m.groups64)
                                     : 0.0;
        m.group64DominantClassMean = sumDomClass * invGroups;
        m.group64AllSameClassFraction = sumSameClass * invGroups;
        m.group64DominantRootMean = sumDomRoot * invGroups;
        m.group64AllSameRootFraction = sumSameRoot * invGroups;
        m.group64DominantPrefixMean = sumDomPrefix * invGroups;
        m.group64AllSamePrefixFraction = sumSamePrefix * invGroups;
        m.group64DominantDirectionBucketMean = sumDomDir * invGroups;
        m.group64AllSameDirectionBucketFraction = sumSameDir * invGroups;
        m.group64SpatialSpreadMean =
            countedSpread ? sumSpread / countedSpread : 0.0;
        m.group64BudgetRangeMean = sumBudget * invGroups;
    }
    return m;
}

// ---------------------------------------------------------------------------
// Correctness tests (automated, deterministic, no GPU)
// ---------------------------------------------------------------------------

struct TestReport {
    uint64_t checks = 0;
    std::vector<std::string> failures;
    void check(bool condition, const std::string& what) {
        ++checks;
        if (!condition) {
            failures.push_back(what);
            if (failures.size() <= 32u)
                std::cerr << "FAIL: " << what << "\n";
        }
    }
    bool passed() const { return failures.empty(); }
};

BatchRay makeTestRay(uint64_t id, const Vec3d& origin, const Vec3d& direction,
                     RayClass cls = RayClass::Shadow, uint8_t root = 0,
                     bool pixelValid = false, uint32_t px = kNoPixel,
                     uint32_t py = kNoPixel) {
    BatchRay r;
    r.id = id;
    r.pixelX = pixelValid ? px : kNoPixel;
    r.pixelY = pixelValid ? py : kNoPixel;
    r.pixelValid = pixelValid ? 1u : 0u;
    r.rayClass = static_cast<uint8_t>(cls);
    r.rootId = root;
    r.origin = origin;
    r.direction = normalizeOrZero(direction);
    r.maxDistance = 512.0f;
    r.stepBudget = 64;
    r.parentId = kNoParent;
    return r;
}

Dataset makeDataset(std::string name, FrameSet frames,
                    std::vector<BatchRay> rays) {
    Dataset d;
    d.info.name = std::move(name);
    d.info.frames = std::move(frames);
    d.info.description = "synthetic correctness fixture";
    d.info.distribution = "synthetic";
    d.rays = std::move(rays);
    finalizeDatasetInfo(d);
    return d;
}

FrameSet edgeFrames() {
    FrameSet fs;
    fs.chunkGridPerAxis = 4;
    fs.scene = Frame{true, {-32.0, -32.0, -32.0}, 64.0};
    fs.roots = {Frame{true, {-32.0, -32.0, -32.0}, 32.0},
                Frame{true, {0.0, -32.0, -32.0}, 32.0}};
    return fs;
}

Dataset makeEmptyDataset() {
    return makeDataset("empty", edgeFrames(), {});
}

Dataset makeSingleDataset() {
    Dataset d = makeDataset(
        "single", edgeFrames(),
        {makeTestRay(0, {-4.0, 1.0, -3.0}, {0.3, 0.5, 0.8},
                     RayClass::Primary, 0, true, 17, 9)});
    d.info.gridWidth = 32;
    d.info.gridHeight = 32;
    return d;
}

Dataset makeAllSameKeyDataset() {
    std::vector<BatchRay> rays;
    rays.reserve(257);
    for (uint64_t i = 0; i < 257; ++i) {
        rays.push_back(makeTestRay(i, {-4.0, 1.0, -3.0}, {0.3, 0.5, 0.8},
                                   RayClass::Shadow, 0));
    }
    return makeDataset("all_same_key", edgeFrames(), std::move(rays));
}

Dataset makeAllDistinctCellsDataset() {
    std::vector<BatchRay> rays;
    rays.reserve(512);
    // 8 x 8 x 8 distinct 10-bit cells inside the scene frame.
    const Frame sc{true, {-32.0, -32.0, -32.0}, 64.0};
    const double cell = sc.extent / static_cast<double>(1u << 10);
    for (uint64_t i = 0; i < 512; ++i) {
        const double x = sc.origin.x + (static_cast<double>(i % 8u) + 0.5) * cell;
        const double y = sc.origin.y + (static_cast<double>((i / 8u) % 8u) + 0.5) * cell;
        const double z = sc.origin.z + (static_cast<double>((i / 64u) % 8u) + 0.5) * cell;
        rays.push_back(makeTestRay(i, {x, y, z}, {0.0, 0.0, 1.0},
                                   RayClass::GI, 0));
    }
    return makeDataset("all_distinct_cells", edgeFrames(), std::move(rays));
}

Dataset makeAllInvalidDataset() {
    std::vector<BatchRay> rays;
    rays.reserve(33);
    for (uint64_t i = 0; i < 33; ++i) {
        BatchRay r = makeTestRay(i, {0.0, 0.0, 0.0}, {1.0, 0.0, 0.0},
                                 RayClass::Shadow, 0);
        if (i % 3 == 0)
            r.origin.x = std::numeric_limits<double>::quiet_NaN();
        else if (i % 3 == 1)
            r.direction.y = std::numeric_limits<double>::infinity();
        else
            r.direction = {0.0, 0.0, 0.0};
        rays.push_back(r);
    }
    return makeDataset("all_invalid", edgeFrames(), std::move(rays));
}

Dataset makeManyRootsDataset() {
    FrameSet fs;
    fs.chunkGridPerAxis = 4;
    fs.scene = Frame{true, {-32.0, -32.0, -32.0}, 64.0};
    fs.roots.resize(256);
    for (uint32_t i = 0; i < 256; ++i)
        fs.roots[i] = Frame{true, {-32.0, -32.0, -32.0}, 64.0};
    std::vector<BatchRay> rays;
    rays.reserve(256);
    for (uint64_t i = 0; i < 256; ++i) {
        const double x = -31.0 + static_cast<double>(i % 16u) * 3.5;
        const double y = -31.0 + static_cast<double>((i / 16u) % 16u) * 3.5;
        const double z = -25.0 + static_cast<double>((i * 7u) % 13u);
        rays.push_back(makeTestRay(i, {x, y, z}, {0.2, 0.7, -0.4},
                                   RayClass::Reflection,
                                   static_cast<uint8_t>(i)));
    }
    return makeDataset("many_roots", fs, std::move(rays));
}

Dataset makeEdgeCaseDataset() {
    FrameSet fs = edgeFrames();
    std::vector<BatchRay> rays;
    uint64_t id = 0;
    // Valid negative-world origins.
    rays.push_back(makeTestRay(id++, {-31.5, -30.0, -31.25},
                               {-0.4, 0.6, 0.7}, RayClass::Shadow, 0));
    rays.push_back(makeTestRay(id++, {-0.125, -0.5, -4.0},
                               {0.9, 0.1, 0.2}, RayClass::Reflection, 1));
    // Most-negative valid cell and exact frame min.
    rays.push_back(makeTestRay(id++, fs.scene.origin,
                               {0.0, 0.0, 1.0}, RayClass::GI, 0));
    // Just inside frame max and exact out-of-frame boundary.
    const Vec3d maxPoint{fs.scene.origin.x + fs.scene.extent,
                         fs.scene.origin.y + fs.scene.extent,
                         fs.scene.origin.z};
    rays.push_back(makeTestRay(
        id++, {maxPoint.x - 1.0e-4, maxPoint.y - 1.0e-4,
               fs.scene.origin.z},
        {0.0, 0.0, 1.0}, RayClass::GI, 1));
    rays.push_back(makeTestRay(id++, maxPoint, {0.0, 0.0, 1.0},
                               RayClass::GI, 1));
    // Negative out-of-frame and positive out-of-frame.
    rays.push_back(makeTestRay(id++, {-40.0, 0.0, 0.0}, {0.1, 0.9, 0.1},
                               RayClass::Shadow, 0));
    rays.push_back(makeTestRay(id++, {50.0, 0.0, 0.0}, {0.1, 0.9, 0.1},
                               RayClass::Shadow, 1));
    // NaN / +Inf / -Inf origins and directions.
    for (int k = 0; k < 6; ++k) {
        BatchRay r = makeTestRay(id++, {1.0, 2.0, -3.0}, {0.3, 0.4, 0.5},
                                 RayClass::Shadow, 0);
        if (k == 0) r.origin.x = std::numeric_limits<double>::quiet_NaN();
        if (k == 1) r.origin.y = std::numeric_limits<double>::infinity();
        if (k == 2) r.origin.z = -std::numeric_limits<double>::infinity();
        if (k == 3) r.direction.x = std::numeric_limits<double>::quiet_NaN();
        if (k == 4)
            r.direction.y = std::numeric_limits<double>::infinity();
        if (k == 5) r.direction = {0.0, 0.0, 0.0};
        rays.push_back(r);
    }
    // Pixel overflow / non-primary pixel / valid pixels.
    rays.push_back(makeTestRay(id++, {0.0, 2.0, 0.0}, {0.0, 0.0, -1.0},
                               RayClass::Primary, 0, true, 15, 15));
    rays.push_back(makeTestRay(id++, {0.0, 2.0, 0.0}, {0.0, 0.0, -1.0},
                               RayClass::Primary, 0, true, 4096, 0));
    rays.push_back(makeTestRay(id++, {0.0, 2.0, 0.0}, {0.0, 0.0, -1.0},
                               RayClass::Primary, 0, true, 0, 0));
    // Non-primary ray deliberately has no pixel (pixelValid = 0).
    rays.push_back(makeTestRay(id++, {-5.0, 1.0, -2.0}, {0.2, 0.8, 0.1},
                               RayClass::Continuation, 0, false));
    for (int k = 0; k < 120; ++k) {
        const double x = -31.0 + static_cast<double>((k * 13) % 61);
        const double y = -31.0 + static_cast<double>((k * 7) % 59);
        const double z = -31.0 + static_cast<double>((k * 17) % 53);
        const RayClass cls =
            static_cast<RayClass>((k + 1) % kRayClassCount);
        const uint8_t root = static_cast<uint8_t>(k % 2);
        rays.push_back(makeTestRay(
            id++, {x, y, z}, {0.2 + 0.1 * (k % 5), 0.8, -0.3 + 0.1 * (k % 3)},
            cls, root));
    }
    Dataset d = makeDataset("edge_cases", fs, std::move(rays));
    d.info.gridWidth = 32;
    d.info.gridHeight = 32;
    return d;
}

Dataset makeStressDataset(const std::string& name, uint64_t count,
                          uint64_t seed) {
    Rng rng(seed ^ 0x57e55ull);
    FrameSet fs = secondaryFrames();
    std::vector<BatchRay> rays;
    rays.reserve(static_cast<size_t>(count));
    for (uint64_t i = 0; i < count; ++i) {
        const double x = rng.uniform(-20.0, 20.0);
        const double z = rng.uniform(-20.0, 20.0);
        Vec3d p{x, surfaceHeight(x, z), z};
        Vec3d n = surfaceNormal(x, z);
        const RayClass cls = static_cast<RayClass>(i % kRayClassCount);
        const uint32_t root = p.x < 0.0 ? 0u : 1u;
        Rng dr(seed ^ (0x94d049bb133111ebull * (i + 1u)));
        BatchRay r;
        if (cls == RayClass::Primary) {
            const uint32_t px = static_cast<uint32_t>(i % 1280u);
            const uint32_t py = static_cast<uint32_t>((i / 1280u) % 720u);
            r = makePrimaryRay(i, px + 0.5, py + 0.5, 1280, 720, false,
                               nullptr, true, px, py);
        } else {
            r = makeSurfaceRay(i, cls, root, p, n, dr,
                               cls == RayClass::Continuation
                                   ? RayClass::Continuation
                                   : cls);
        }
        rays.push_back(r);
    }
    Dataset d = makeDataset(name, fs, std::move(rays));
    d.info.gridWidth = 1280;
    d.info.gridHeight = 720;
    return d;
}

std::vector<StrategyConfig> correctnessStrategies() {
    std::vector<StrategyConfig> out;
    StrategyConfig base;
    base.bitsPerAxis = 10;
    base.frameMode = FrameMode::RootLocal;
    out.push_back(makeS0());
    for (SortAlg alg : {SortAlg::StdSort, SortAlg::StdStableSort,
                        SortAlg::Radix8, SortAlg::Radix11, SortAlg::Radix16,
                        SortAlg::RadixAdaptive}) {
        out.push_back(makeS1Full(
            base, alg,
            alg == SortAlg::StdSort
                ? "std_sort"
                : (alg == SortAlg::StdStableSort
                       ? "stable_sort"
                       : (alg == SortAlg::Radix8
                              ? "radix8"
                              : (alg == SortAlg::Radix11
                                     ? "radix11"
                                     : (alg == SortAlg::Radix16
                                            ? "radix16"
                                            : "radix_adaptive"))))));
    }
    for (uint32_t tile : {1u, 3u, 8u, 16u}) {
        out.push_back(makeS1Tile(base, false, tile, nullptr));
        out.push_back(makeS1Tile(base, true, tile, nullptr));
    }
    for (uint32_t bits : {8u, 10u, 12u}) {
        for (FrameMode fm : {FrameMode::Scene, FrameMode::RootLocal,
                             FrameMode::ChunkLocal}) {
            out.push_back(makeS2(base, bits, fm, SortAlg::Radix8, "corr"));
            out.push_back(makeS2(base, bits, fm, SortAlg::StdStableSort,
                                 "corr"));
        }
    }
    out.push_back(makeS2(base, 10, FrameMode::RootLocal, SortAlg::StdSort,
                         "corr"));
    out.push_back(makeS2(base, 10, FrameMode::RootLocal, SortAlg::Radix11,
                         "corr"));
    out.push_back(makeS2(base, 10, FrameMode::RootLocal, SortAlg::Radix16,
                         "corr"));
    out.push_back(makeS2(base, 10, FrameMode::RootLocal,
                         SortAlg::RadixAdaptive, "corr"));
    for (uint32_t dirBits : {0u, 3u, 6u, 8u}) {
        for (uint32_t bits : {8u, 10u, 12u}) {
            out.push_back(makeS3(base, bits, dirBits, FrameMode::RootLocal,
                                 SortAlg::Radix8, "corr"));
        }
        out.push_back(makeS3(base, 10, dirBits, FrameMode::Scene,
                             SortAlg::StdStableSort, "corr"));
        out.push_back(makeS3(base, 10, dirBits, FrameMode::ChunkLocal,
                             SortAlg::StdSort, "corr"));
    }
    for (uint32_t tile : {1u, 3u, 8u, 32u}) {
        for (GroupOrder go : {GroupOrder::InputStable, GroupOrder::Morton}) {
            for (WithinOrder wo : {WithinOrder::InputStable,
                                   WithinOrder::Morton}) {
                out.push_back(makeS4(base, go, wo, tile, 8, "corr"));
            }
        }
    }
    for (uint32_t grid : {4u, 8u, 16u}) {
        out.push_back(makeS4(base, GroupOrder::InputStable,
                             WithinOrder::InputStable, 16, grid, "corr"));
        out.push_back(makeS4(base, GroupOrder::Morton, WithinOrder::Morton,
                             16, grid, "corr"));
    }
    out.push_back(makeS5(base, false, 0, 10, FrameMode::RootLocal, "corr"));
    out.push_back(makeS5(base, false, 0, 10, FrameMode::Scene, "corr"));
    for (uint32_t depth : {2u, 3u, 4u, 6u}) {
        for (uint32_t bits : {8u, 10u, 12u}) {
            out.push_back(makeS5(base, true, depth, bits,
                                 FrameMode::RootLocal, "corr"));
        }
        out.push_back(makeS5(base, true, depth, 10, FrameMode::Scene,
                             "corr"));
    }
    return out;
}

void testQuantizationAndKeys(TestReport& tr) {
    // Negative-origin frame with exact dyadic boundaries.
    const Frame f{true, {-16.0, -16.0, -16.0}, 32.0};
    for (uint32_t bits : {8u, 10u, 12u}) {
        const uint32_t limit = 1u << bits;
        const QuantizedOrigin minQ =
            quantizeOrigin3D(f, bits, f.origin);
        tr.check(minQ.state == KeyState::Valid && minQ.cx == 0 &&
                     minQ.cy == 0 && minQ.cz == 0,
                 "origin at frame min maps to cell 0");
        const QuantizedOrigin maxValid = quantizeOrigin3D(
            f, bits,
            {f.origin.x + f.extent - 1.0e-4,
             f.origin.y + f.extent - 1.0e-4,
             f.origin.z + f.extent - 1.0e-4});
        tr.check(maxValid.state == KeyState::Valid &&
                     maxValid.cx == limit - 1u &&
                     maxValid.cy == limit - 1u &&
                     maxValid.cz == limit - 1u,
                 "just-inside frame max maps to max cell");
        const QuantizedOrigin exactMax = quantizeOrigin3D(
            f, bits, {f.origin.x + f.extent, f.origin.y, f.origin.z});
        tr.check(exactMax.state == KeyState::OutOfFrame,
                 "half-open frame exact max is out of frame");
        const QuantizedOrigin negative = quantizeOrigin3D(
            f, bits, {f.origin.x - 1e-9, f.origin.y, f.origin.z});
        tr.check(negative.state == KeyState::OutOfFrame,
                 "just-below frame min is out of frame");
        const QuantizedOrigin boundary = quantizeOrigin3D(
            f, bits, {f.origin.x + f.extent / static_cast<double>(limit),
                      f.origin.y, f.origin.z});
        tr.check(boundary.state == KeyState::Valid && boundary.cx == 1u,
                 "exact cell boundary maps to upper cell");
        const QuantizedOrigin justBelow = quantizeOrigin3D(
            f, bits,
            {std::nextafter(f.origin.x +
                                f.extent / static_cast<double>(limit),
                            f.origin.x),
             f.origin.y, f.origin.z});
        tr.check(justBelow.state == KeyState::Valid && justBelow.cx == 0u,
                 "just-below cell boundary stays in lower cell");
        MortonCode decoded;
        tr.check(MortonCode::tryFromLocal(glm::i64vec3(maxValid.cx,
                                                       maxValid.cy,
                                                       maxValid.cz),
                                          bits, decoded) &&
                     decoded.canonicalCode() == maxValid.spatialCode,
                 "spatial code decodes via canonical MortonCode");
        MortonCode round;
        tr.check(round.tryFromLocal(glm::i64vec3(maxValid.cx, maxValid.cy,
                                                 maxValid.cz),
                                    bits, round) &&
                     decoded == round,
                 "canonical Morton encode/decode roundtrip");
    }
    // Max-precision collision/boundary contract: within one 12-bit cell
    // shares a key; crossing a cell boundary produces a different key.
    {
        const Frame pf{true, {0.0, 0.0, 0.0}, 32.0};
        const double cell = 32.0 / 4096.0;
        const QuantizedOrigin insideA =
            quantizeOrigin3D(pf, 12, {0.5 * cell, 0.5 * cell, 0.5 * cell});
        const QuantizedOrigin insideB =
            quantizeOrigin3D(pf, 12, {0.95 * cell, 0.95 * cell, 0.95 * cell});
        const QuantizedOrigin across =
            quantizeOrigin3D(pf, 12, {1.05 * cell, 0.5 * cell, 0.5 * cell});
        tr.check(insideA.state == KeyState::Valid &&
                     insideB.state == KeyState::Valid &&
                     insideA.spatialCode == insideB.spatialCode,
                 "same 12-bit cell collides to equal Morton code");
        tr.check(across.state == KeyState::Valid &&
                     across.spatialCode != insideA.spatialCode,
                 "crossing 12-bit cell boundary changes Morton code");
        const QuantizedOrigin negZero =
            quantizeOrigin3D(pf, 12, {-0.0, 0.0, 0.0});
        tr.check(negZero.state == KeyState::Valid && negZero.cx == 0u &&
                     negZero.cy == 0u && negZero.cz == 0u,
                 "negative zero origin is valid cell zero");
    }
    // Huge world coordinates with double relative quantization.
    const Frame huge{true, {1.0e12, -1.0e12, 2.0e12}, 64.0};
    const QuantizedOrigin hugeQ = quantizeOrigin3D(
        huge, 12, {1.0e12 + 32.0, -1.0e12 + 16.0, 2.0e12 + 48.0});
    tr.check(hugeQ.state == KeyState::Valid && hugeQ.cx == 2048u &&
                 hugeQ.cy == 1024u && hugeQ.cz == 3072u,
             "large world coordinates quantize in double precision");
    // Invalid inputs and degenerate frames.
    tr.check(quantizeOrigin3D(f, 8,
                              {std::numeric_limits<double>::quiet_NaN(), 0, 0})
                     .state == KeyState::InvalidInput,
             "NaN origin is InvalidInput");
    tr.check(quantizeOrigin3D(f, 8,
                              {std::numeric_limits<double>::infinity(), 0, 0})
                     .state == KeyState::InvalidInput,
             "+Inf origin is InvalidInput");
    tr.check(quantizeOrigin3D(f, 8,
                              {0, -std::numeric_limits<double>::infinity(), 0})
                     .state == KeyState::InvalidInput,
             "-Inf origin is InvalidInput");
    for (const Frame& bad :
         {Frame{false, {0, 0, 0}, 1.0}, Frame{true, {0, 0, 0}, 0.0},
          Frame{true, {0, 0, 0}, -4.0},
          Frame{true, {0, 0, 0}, std::numeric_limits<double>::quiet_NaN()},
          Frame{true, {0, 0, 0}, std::numeric_limits<double>::infinity()},
          Frame{true, {std::numeric_limits<double>::quiet_NaN(), 0, 0}, 1.0}}) {
        tr.check(quantizeOrigin3D(bad, 8, {0, 0, 0}).state ==
                     KeyState::InvalidFrame,
                 "degenerate frame is InvalidFrame");
    }
    tr.check(quantizeOrigin3D(f, 0, {0, 0, 0}).state == KeyState::InvalidFrame,
             "bits==0 rejected");
    tr.check(quantizeOrigin3D(f, 13, {0, 0, 0}).state == KeyState::InvalidFrame,
             "bits>12 rejected");

    // 2D pixel key limits and interleave.
    tr.check(morton2DInterleave(0, 0, kMaxPixelBits) == 0u,
             "2D pixel Morton origin is 0");
    tr.check(morton2DInterleave(1, 0, kMaxPixelBits) == 2u,
             "2D pixel Morton x uses odd bits");
    tr.check(morton2DInterleave(0, 1, kMaxPixelBits) == 1u,
             "2D pixel Morton y uses even bits");
    uint32_t dx = 0, dy = 0;
    morton2DSplit(morton2DInterleave(1234, 2047, kMaxPixelBits),
                  kMaxPixelBits, dx, dy);
    tr.check(dx == 1234u && dy == 2047u, "2D pixel Morton split roundtrip");
    tr.check(morton2DInterleave(4095, 4095, kMaxPixelBits) ==
                 ((uint64_t{1} << 24) - 1u),
             "2D pixel max coordinate fills 24-bit code");

    // Direction quantizer.
    for (uint32_t bits : {0u, 3u, 6u, 8u}) {
        const std::array<Vec3d, 7> dirs = {
            Vec3d{1, 0, 0}, Vec3d{-1, 0, 0}, Vec3d{0, 1, 0},
            Vec3d{0, -1, 0}, Vec3d{0, 0, 1}, Vec3d{0, 0, -1},
            Vec3d{0.3, -0.4, 0.5}};
        const uint32_t buckets = bits == 0 ? 1u : (1u << bits);
        for (const Vec3d& v : dirs) {
            const DirectionQuantized q = quantizeDirection(v, bits);
            tr.check(q.valid && q.bucket < buckets,
                     "direction bucket valid and in range");
            const DirectionQuantized q2 =
                quantizeDirection(v * 3.5, bits);
            tr.check(q2.valid && q2.bucket == q.bucket,
                     "direction quantization scale invariant");
            const DirectionQuantized q3 = quantizeDirection(v, bits);
            tr.check(q3.valid && q3.bucket == q.bucket,
                     "direction quantization deterministic");
        }
        tr.check(!quantizeDirection({0, 0, 0}, bits).valid,
                 "zero direction invalid");
        tr.check(!quantizeDirection(
                      {std::numeric_limits<double>::quiet_NaN(), 0, 0}, bits)
                      .valid,
                 "NaN direction invalid");
        tr.check(!quantizeDirection(
                      {0, std::numeric_limits<double>::infinity(), 0}, bits)
                      .valid,
                 "+Inf direction invalid");
    }

    // Chunk-local frame selection and explicit frame states.
    FrameSet fs = multiRootFrames();
    const Vec3d root0 = fs.roots[0].origin;
    const QuantFrameResult c0 =
        selectAndQuantizeFrame(fs, FrameMode::ChunkLocal, 10, 0,
                               {root0.x + 8.0, root0.y + 8.0, root0.z + 8.0});
    const QuantFrameResult c1 =
        selectAndQuantizeFrame(fs, FrameMode::ChunkLocal, 10, 0,
                               {root0.x + 200.0, root0.y + 8.0,
                                root0.z + 8.0});
    tr.check(c0.state == KeyState::Valid && c1.state == KeyState::Valid,
             "chunk-local valid origins");
    tr.check(c0.chunkId != c1.chunkId,
             "different chunks produce different chunkId");
    tr.check(c0.chunkId < 64u && c1.chunkId < 64u,
             "chunkId fits 6 bits");
    tr.check(selectAndQuantizeFrame(fs, FrameMode::RootLocal, 10, 9,
                                    root0)
                     .state == KeyState::InvalidInput,
             "unknown root is explicit InvalidInput");
    tr.check(selectAndQuantizeFrame(fs, FrameMode::ChunkLocal, 10, 0,
                                    {root0.x - 1.0, root0.y, root0.z})
                     .state == KeyState::OutOfFrame,
             "chunk-local origin outside root is OutOfFrame");
    FrameSet degenerateRoots = fs;
    degenerateRoots.roots[0].extent = 0.0;
    tr.check(selectAndQuantizeFrame(degenerateRoots, FrameMode::RootLocal, 10,
                                    0, root0)
                     .state == KeyState::InvalidFrame,
             "degenerate root frame is InvalidFrame");

    // Key packing/decoding invariants across bit/direction/frame configs.
    const Dataset sample = makeEdgeCaseDataset();
    for (uint32_t bits : {8u, 10u, 12u}) {
        for (uint32_t dirBits : {0u, 3u, 6u, 8u}) {
            StrategyConfig cfg = makeS3(StrategyConfig{}, bits, dirBits,
                                        FrameMode::ChunkLocal,
                                        SortAlg::Radix8, "test");
            const KeyLayout layout = makeKeyLayout(cfg);
            tr.check(layout.valid(), "key layout fits 64 bits");
            tr.check(layout.totalBits() <= 64u, "key total bits <= 64");
            for (uint64_t i = 0; i < sample.rays.size(); ++i) {
                const KeyGenOutcome a = generateRayKey(
                    sample.rays[i], i, sample.info.frames, cfg, layout);
                const KeyGenOutcome b = generateRayKey(
                    sample.rays[i], i, sample.info.frames, cfg, layout);
                tr.check(a.key.packedKey == b.key.packedKey &&
                             a.state == b.state,
                         "same input produces identical key");
                ExpectedKeyFields decodedFields;
                tr.check(decodeKeyFields(layout, a.key.packedKey,
                                         decodedFields),
                         "generated key decodes");
                tr.check(decodedFields.state == keyState(a.key, layout) &&
                             decodedFields.rootId == keyRootId(a.key, layout) &&
                             decodedFields.chunkId == keyChunkId(a.key, layout) &&
                             decodedFields.spatialCode ==
                                 keySpatialCode(a.key, layout) &&
                             decodedFields.directionBucket ==
                                 keyDirectionBucket(a.key, layout) &&
                             decodedFields.rayClass == keyRayClass(a.key, layout),
                         "decoded key fields match generated fields");
                tr.check(keySpatialCode(a.key, layout) <= lowMask(3u * bits),
                         "spatial code stays within axis-bit limit");
            }
        }
    }
    // Field non-overlap pack/decode with boundary values.
    for (uint32_t bits : {8u, 10u, 12u}) {
        for (uint32_t dirBits : {0u, 3u, 6u, 8u}) {
            StrategyConfig cfg = makeS3(StrategyConfig{}, bits, dirBits,
                                        FrameMode::ChunkLocal,
                                        SortAlg::Radix8, "pack");
            const KeyLayout layout = makeKeyLayout(cfg);
            ExpectedKeyFields in;
            in.state = 4;
            in.rootId = 255;
            in.chunkId = 63;
            in.spatialCode = lowMask(3u * bits);
            in.directionBucket =
                dirBits == 0 ? 0 : static_cast<uint8_t>((1u << dirBits) - 1u);
            in.rayClass = 5;
            uint64_t packed = 0;
            tr.check(packKeyFields(layout, in, packed),
                     "boundary fields pack");
            ExpectedKeyFields out;
            tr.check(decodeKeyFields(layout, packed, out),
                     "boundary packed key decodes");
            tr.check(out.state == in.state && out.rootId == in.rootId &&
                         out.chunkId == in.chunkId &&
                         out.spatialCode == in.spatialCode &&
                         out.directionBucket == in.directionBucket &&
                         out.rayClass == in.rayClass,
                     "boundary field roundtrip no overlap");
            tr.check(layout.totalBits() <= 64u,
                     "boundary layout within 64 bits");
        }
    }
    // Prefix depth bits preserve canonical Morton prefix order.
    for (uint32_t bits : {8u, 10u, 12u}) {
        StrategyConfig cfg = makeS2(StrategyConfig{}, bits, FrameMode::RootLocal,
                                    SortAlg::Radix8, "prefix");
        const KeyLayout layout = makeKeyLayout(cfg);
        const BatchRay ray = makeTestRay(5, {-11.2, -7.4, -3.3},
                                         {0.2, 0.6, -0.7},
                                         RayClass::Shadow, 0);
        const KeyGenOutcome ko =
            generateRayKey(ray, 5, sample.info.frames, cfg, layout);
        tr.check(ko.state == KeyState::Valid, "prefix test key valid");
        for (uint32_t depth : {2u, 3u, 4u, 6u}) {
            const uint64_t spatial = keySpatialCode(ko.key, layout);
            const uint64_t prefix =
                prefixOfSpatialCode(spatial, bits, depth);
            const uint64_t expected = spatial >> (3u * (bits - depth));
            tr.check(prefix == expected && prefix < (uint64_t{1} << (3u * depth)),
                     "prefix extraction matches top Morton octants");
        }
    }
    // Pixel-based strategy rejects non-primary pixel and range overflow.
    {
        StrategyConfig cfg = makeS1Full(StrategyConfig{}, SortAlg::StdSort,
                                        "test");
        const KeyLayout layout = makeKeyLayout(cfg);
        BatchRay r = makeTestRay(0, {0, 2, 0}, {0, 0, -1},
                                 RayClass::Primary, 0, true, 4095, 4095);
        const KeyGenOutcome ok =
            generateRayKey(r, 0, sample.info.frames, cfg, layout);
        tr.check(ok.state == KeyState::Valid, "max pixel valid for S1");
        r.pixelX = 4096;
        const KeyGenOutcome overflow =
            generateRayKey(r, 0, sample.info.frames, cfg, layout);
        tr.check(overflow.state == KeyState::Overflow,
                 "pixel >= 4096 explicit Overflow");
        r.pixelValid = 0;
        const KeyGenOutcome noPixel =
            generateRayKey(r, 0, sample.info.frames, cfg, layout);
        tr.check(noPixel.state == KeyState::InvalidInput,
                 "non-primary pixel key explicit InvalidInput");
    }
    // Direction bits must not corrupt spatial/class/root decode.
    {
        StrategyConfig baseCfg = makeS3(StrategyConfig{}, 10, 0,
                                        FrameMode::RootLocal, SortAlg::Radix8,
                                        "d0");
        StrategyConfig dirCfg = makeS3(StrategyConfig{}, 10, 8,
                                       FrameMode::RootLocal, SortAlg::Radix8,
                                       "d8");
        const KeyLayout lb = makeKeyLayout(baseCfg);
        const KeyLayout ld = makeKeyLayout(dirCfg);
        const BatchRay ray = makeTestRay(21, {-5.5, 2.25, -7.0},
                                         {0.3, 0.5, 0.8}, RayClass::GI, 1);
        const KeyGenOutcome kb =
            generateRayKey(ray, 21, sample.info.frames, baseCfg, lb);
        const KeyGenOutcome kd =
            generateRayKey(ray, 21, sample.info.frames, dirCfg, ld);
        ExpectedKeyFields fb, fd;
        tr.check(decodeKeyFields(lb, kb.key.packedKey, fb) &&
                     decodeKeyFields(ld, kd.key.packedKey, fd),
                 "direction comparison keys decode");
        tr.check(fb.spatialCode == fd.spatialCode &&
                     fb.rayClass == fd.rayClass &&
                     fb.rootId == fd.rootId &&
                     fb.chunkId == fd.chunkId &&
                     fb.state == fd.state,
                 "direction bits do not corrupt spatial/class/root fields");
        tr.check(fd.directionBucket == keyDirectionBucket(kd.key, ld),
                 "8-bit direction bucket preserved");
    }

    // M3 fast-path equivalence versus the untouched reference generator and
    // reference bit loops: arbitrary finite/edge/invalid inputs, negative
    // coordinates, exact boundaries, non-finite values, all bits/direction
    // modes and frame modes.
    {
        const Dataset sampleFast = makeEdgeCaseDataset();
        const Dataset stressFast =
            makeStressDataset("m3_fast_stress", 500, 4242u);
        const Dataset* const fastDatasets[] = {&sampleFast, &stressFast};
        for (uint32_t bits : {8u, 10u, 12u}) {
            for (FrameMode fm : {FrameMode::Scene, FrameMode::RootLocal,
                                 FrameMode::ChunkLocal}) {
                StrategyConfig cfg = makeS2(StrategyConfig{}, bits, fm,
                                            SortAlg::Radix8, "fastcheck");
                for (const Dataset* ds : fastDatasets) {
                    const KeygenContext ctx =
                        makeKeygenContext(ds->info.frames, cfg);
                    for (size_t i = 0; i < ds->rays.size(); ++i) {
                        const KeyGenOutcome ref = generateRayKey(
                            ds->rays[i], i, ds->info.frames, cfg, ctx.layout);
                        RayKey fast;
                        const KeyState fastState = generateRayKeyInto(
                            ds->rays[i], i, ctx, fast);
                        tr.check(fastState == ref.state &&
                                     fast.packedKey == ref.key.packedKey &&
                                     fast.inputOrdinal ==
                                         ref.key.inputOrdinal &&
                                     keyState(fast, ctx.layout) ==
                                         keyState(ref.key, ctx.layout) &&
                                     keySpatialCode(fast, ctx.layout) ==
                                         keySpatialCode(ref.key, ctx.layout) &&
                                     keyDirectionBucket(fast, ctx.layout) ==
                                         keyDirectionBucket(ref.key, ctx.layout) &&
                                     keyDirectionValid(fast, ctx.layout, cfg) ==
                                         keyDirectionValid(ref.key, ctx.layout, cfg),
                                 "M3/M4 fast keygen matches reference bits/frame");
                    }
                }
            }
            for (uint32_t dirBits : {0u, 3u, 6u, 8u}) {
                StrategyConfig cfg = makeS3(StrategyConfig{}, bits, dirBits,
                                            FrameMode::RootLocal,
                                            SortAlg::Radix8, "fastdir");
                for (const Dataset* ds : fastDatasets) {
                    const KeygenContext ctx =
                        makeKeygenContext(ds->info.frames, cfg);
                    for (size_t i = 0; i < ds->rays.size(); ++i) {
                        const KeyGenOutcome ref = generateRayKey(
                            ds->rays[i], i, ds->info.frames, cfg, ctx.layout);
                        RayKey fast;
                        const KeyState fastState = generateRayKeyInto(
                            ds->rays[i], i, ctx, fast);
                        tr.check(fastState == ref.state &&
                                     fast.packedKey == ref.key.packedKey &&
                                     fast.inputOrdinal == ref.key.inputOrdinal &&
                                     keyDirectionBucket(fast, ctx.layout) ==
                                         keyDirectionBucket(ref.key, ctx.layout) &&
                                     keyDirectionValid(fast, ctx.layout, cfg) ==
                                         keyDirectionValid(ref.key, ctx.layout, cfg),
                                 "M3/M4 fast keygen matches reference direction");
                    }
                }
            }
        }
        // S1 pixel fast path and exact boundary fallback.
        {
            StrategyConfig cfg = makeS1Full(StrategyConfig{}, SortAlg::Radix8,
                                            "fastpixel");
            for (const Dataset* ds : fastDatasets) {
                KeygenContext ctx =
                    makeKeygenContext(ds->info.frames, cfg);
                for (size_t i = 0; i < ds->rays.size(); ++i) {
                    const KeyGenOutcome ref = generateRayKey(
                        ds->rays[i], i, ds->info.frames, cfg, ctx.layout);
                    RayKey fast;
                    const KeyState fastState = generateRayKeyInto(
                        ds->rays[i], i, ctx, fast);
                    tr.check(fastState == ref.state &&
                                 fast.packedKey == ref.key.packedKey &&
                                 fast.inputOrdinal == ref.key.inputOrdinal &&
                                 keySpatialCode(fast, ctx.layout) ==
                                     keySpatialCode(ref.key, ctx.layout) &&
                                 keyDirectionValid(fast, ctx.layout, cfg) ==
                                     keyDirectionValid(ref.key, ctx.layout, cfg),
                             "M3/M4 fast pixel keygen matches reference");
                }
            }
        }
        // Exact bit-spread equivalence with reference loops and canonical code.
        for (uint32_t v : {0u, 1u, 4095u, 1234u, 2047u}) {
            tr.check(spreadBits2D12(v) ==
                         (morton2DInterleave(v, 0, 12) >> 1),
                     "M3 2D bit spread matches reference loop");
        }
        for (uint32_t bits : {8u, 10u, 12u}) {
            const uint32_t limit = 1u << bits;
            for (uint32_t x = 0; x < limit; x += 97u) {
                for (uint32_t y = 0; y < limit; y += 131u) {
                    for (uint32_t z = 0; z < limit; z += 173u) {
                        MortonCode code;
                        const bool ok = MortonCode::tryFromLocal(
                            glm::i64vec3(x, y, z), bits, code);
                        tr.check(ok &&
                                     morton3DInterleaveFast(x, y, z, bits) ==
                                         code.canonicalCode(),
                                 "M3 fast 3D Morton matches canonical code");
                    }
                }
            }
        }
        {
            Rng rng(0x1234abcdull);
            for (uint32_t i = 0; i < 2000u; ++i) {
                const uint32_t x = rng.u32() & 0xFFFu;
                const uint32_t y = rng.u32() & 0xFFFu;
                tr.check(morton2DInterleaveFast(x, y) ==
                             morton2DInterleave(x, y, 12),
                         "M3 fast 2D Morton matches reference");
                const uint32_t z = rng.u32() & 0xFFFu;
                MortonCode code;
                tr.check(MortonCode::tryFromLocal(glm::i64vec3(x, y, z), 12,
                                                  code) &&
                             morton3DInterleaveFast(x, y, z, 12) ==
                                 code.canonicalCode(),
                         "M3 fast 3D Morton random matches canonical");
            }
        }
        // Arbitrary boundary-near double origins exercise fast/fallback path.
        {
            Rng rng(0x9876ull);
            const Frame pf{true, {-16.0, -8.0, -4.0}, 32.0};
            const PreparedFrame prep = prepareFrame(pf);
            for (uint32_t i = 0; i < 2000u; ++i) {
                const double base = (i % 3u == 0u)
                                        ? -16.0 + 32.0 *
                                              (static_cast<double>(i % 1024u) /
                                               1024.0)
                                        : pf.origin.x +
                                              rng.uniform01() * pf.extent;
                const Vec3d o{base, pf.origin.y + rng.uniform01() * pf.extent,
                              pf.origin.z + rng.uniform01() * pf.extent};
                QuantizedOrigin ref = quantizeOrigin3D(pf, 12, o);
                uint32_t cx = 0, cy = 0, cz = 0;
                const bool fast = quantizePreparedFrameFast(
                    prep, o, 1u << 12, cx, cy, cz);
                if (fast) {
                    MortonCode code;
                    tr.check(MortonCode::tryFromLocal(glm::i64vec3(cx, cy, cz),
                                                      12, code) &&
                                 code.canonicalCode() == ref.spatialCode,
                             "M3 fast quantize matches reference on accepted cells");
                } else {
                    tr.check(ref.state == KeyState::Valid ||
                                 ref.state == KeyState::OutOfFrame ||
                                 ref.state == KeyState::InvalidInput,
                             "M3 fast quantize guard falls back safely");
                }
            }
        }
        // M4 exact power-of-two frame fast-path: exact frame center/cell
        // boundaries/negative zero/first-last valid pixels must match the
        // reference exactly; non-PO2/invalid/overflow still fall back safely.
        {
            tr.check(sizeof(RayKey) == 16u,
                     "M4 compact RayKey is 16 bytes");
            tr.check(isNormalPowerOfTwo(16.0) &&
                         isNormalPowerOfTwo(256.0) &&
                         isNormalPowerOfTwo(0.5) &&
                         !isNormalPowerOfTwo(52.0) &&
                         !isNormalPowerOfTwo(0.0) &&
                         !isNormalPowerOfTwo(-16.0) &&
                         !isNormalPowerOfTwo(std::numeric_limits<double>::infinity()) &&
                         !isNormalPowerOfTwo(std::numeric_limits<double>::quiet_NaN()),
                     "M4 PO2 eligibility predicate");
            const Frame pf{true, {-8.0, -8.0, -8.0}, 16.0};
            const PreparedFrame prep = prepareFrame(pf);
            tr.check(prep.pow2Exact, "16 extent is exact PO2 eligible");
            const PreparedFrame prepNonPo2 =
                prepareFrame(Frame{true, {-26.0, -10.0, -26.0}, 52.0});
            tr.check(!prepNonPo2.pow2Exact, "52 extent not PO2 eligible");
            const Vec3d center{0.0, 2.0, 0.0};
            uint32_t ccx = 0, ccy = 0, ccz = 0;
            tr.check(quantizePreparedFrameFast(prep, center, 1u << 10, ccx,
                                               ccy, ccz) &&
                         ccx == 512u && ccy == 640u && ccz == 512u,
                     "M4 PO2 center accepted exactly");
            const QuantizedOrigin refCenter =
                quantizeOrigin3D(pf, 10, center);
            tr.check(refCenter.state == KeyState::Valid &&
                         morton3DInterleaveFast(ccx, ccy, ccz, 10) ==
                             refCenter.spatialCode,
                     "M4 PO2 center matches reference Morton code");
            // Exact cell boundaries, just-below/above, first/last valid cell.
            const uint32_t limit = 1u << 10;
            const double cell = pf.extent / static_cast<double>(limit);
            std::vector<double> xs;
            xs.push_back(pf.origin.x);
            xs.push_back(std::nextafter(pf.origin.x + pf.extent,
                                        pf.origin.x));
            xs.push_back(pf.origin.x + cell);
            xs.push_back(std::nextafter(pf.origin.x + cell, pf.origin.x));
            xs.push_back(std::nextafter(pf.origin.x + cell,
                                        pf.origin.x + pf.extent));
            xs.push_back(-0.0);
            xs.push_back(pf.origin.x + pf.extent - 1e-4);
            for (double x : xs) {
                const Vec3d o{x, 2.0, -3.25};
                const QuantizedOrigin ref = quantizeOrigin3D(pf, 10, o);
                uint32_t fx = 0, fy = 0, fz = 0;
                const bool fast =
                    quantizePreparedFrameFast(prep, o, limit, fx, fy, fz);
                if (fast) {
                    tr.check(ref.state == KeyState::Valid &&
                                 morton3DInterleaveFast(fx, fy, fz, 10) ==
                                     ref.spatialCode,
                             "M4 PO2 boundary fast matches reference");
                } else {
                    tr.check(ref.state == KeyState::OutOfFrame ||
                                 ref.state == KeyState::InvalidInput,
                             "M4 PO2 rejection matches explicit reference state");
                }
            }
            // Non-PO2 exact center triggers reference fallback but matches.
            const BatchRay centerRay = makeTestRay(
                0, center, {0.0, 0.0, -1.0}, RayClass::Shadow, 0);
            StrategyConfig scfg = makeS2(StrategyConfig{}, 10,
                                         FrameMode::Scene, SortAlg::Radix8,
                                         "m4center");
            FrameSet scf;
            scf.scene = pf;
            scf.roots = {pf};
            const KeygenContext sctx = makeKeygenContext(scf, scfg);
            RayKey fastKey;
            bool fallback = false;
            const KeyState st = generateRayKeyIntoDiag(
                centerRay, 0, sctx, fastKey, fallback);
            const KeyGenOutcome refKey =
                generateRayKey(centerRay, 0, scf, scfg, sctx.layout);
            tr.check(st == KeyState::Valid && !fallback &&
                         fastKey.packedKey == refKey.key.packedKey,
                     "M4 PO2 primary-center keygen uses fast path exactly");
            FrameSet nonPo2f;
            nonPo2f.scene = Frame{true, {-26.0, -10.0, -26.0}, 52.0};
            nonPo2f.roots = {nonPo2f.scene};
            StrategyConfig ncfg = makeS2(StrategyConfig{}, 10,
                                         FrameMode::Scene, SortAlg::Radix8,
                                         "m4nonpo2");
            const KeygenContext nctx = makeKeygenContext(nonPo2f, ncfg);
            Vec3d nonPo2Center{0.0, 0.0, 0.0};
            const KeyGenOutcome nref =
                generateRayKey(centerRay, 0, nonPo2f, ncfg, nctx.layout);
            // Use an origin at exact half-cell boundary (0,0,0) in this frame.
            BatchRay nray = centerRay;
            nray.origin = nonPo2Center;
            const KeyGenOutcome nref2 =
                generateRayKey(nray, 0, nonPo2f, ncfg, nctx.layout);
            RayKey nfast;
            bool nfb = false;
            const KeyState nst = generateRayKeyIntoDiag(nray, 0, nctx, nfast,
                                                        nfb);
            tr.check(nst == nref2.state &&
                         nfast.packedKey == nref2.key.packedKey && !nfb,
                     "M6 non-PO2 exact boundary uses exact guard tier matching reference");
            (void)nref;
            // Invalid/non-finite/degenerate and overflow-safe rejection.
            for (const Vec3d& bad : {
                     Vec3d{std::numeric_limits<double>::quiet_NaN(), 0, 0},
                     Vec3d{std::numeric_limits<double>::infinity(), 0, 0},
                     Vec3d{1.0e308, 0, 0}}) {
                const QuantizedOrigin q = quantizeOrigin3D(pf, 10, bad);
                uint32_t a = 0, b = 0, c = 0;
                const bool fastOk =
                    quantizePreparedFrameFast(prep, bad, limit, a, b, c);
                tr.check(!fastOk &&
                             (q.state == KeyState::InvalidInput ||
                              q.state == KeyState::OutOfFrame),
                         "M4 PO2 invalid/non-finite rejects safely");
            }
            const PreparedFrame degenerate = prepareFrame(
                Frame{true, {0, 0, 0}, 0.0});
            tr.check(!degenerate.wellFormed && !degenerate.pow2Exact,
                     "M4 degenerate frame not PO2 eligible");
            // S4 derived region group exactness for PO2/non-PO2 scene grids.
            for (const Frame& scene :
                 {pf, Frame{true, {-26.0, -10.0, -26.0}, 52.0},
                  Frame{true, {5.0, 5.0, 5.0}, 32.0}}) {
                for (uint32_t rg : {4u, 8u, 16u}) {
                    const uint32_t shift =
                        rg == 4u ? 2u : (rg == 8u ? 3u : 4u);
                    for (uint32_t t = 0; t < 64u; ++t) {
                        const double rx =
                            static_cast<double>(t % 8u) / 8.0;
                        const double ry =
                            static_cast<double>((t / 8u) % 8u) / 8.0;
                        const double rz =
                            static_cast<double>((t / 64u) + 0.25);
                        const Vec3d o{scene.origin.x +
                                          scene.extent * rx,
                                      scene.origin.y +
                                          scene.extent * ry,
                                      scene.origin.z +
                                          scene.extent * rz};
                        const QuantizedOrigin q =
                            quantizeOrigin3D(scene, 10, o);
                        const GroupQuantResult gr =
                            quantizeSceneRegion(scene, rg, o);
                        if (q.state != KeyState::Valid) continue;
                        if (!gr.inFrame) continue;
                        const uint64_t spatial = morton3DInterleaveFast(
                            q.cx, q.cy, q.cz, 10);
                        const uint32_t prefix = static_cast<uint32_t>(
                            spatial >> (30u - 3u * shift));
                        uint32_t gx = 0, gy = 0, gz = 0;
                        for (uint32_t bit = 0; bit < shift; ++bit) {
                            const uint32_t digit =
                                (prefix >> (3u * bit)) & 7u;
                            gx |= ((digit >> 2u) & 1u) << bit;
                            gy |= ((digit >> 1u) & 1u) << bit;
                            gz |= (digit & 1u) << bit;
                        }
                        tr.check(gx == gr.gx && gy == gr.gy &&
                                     gz == gr.gz &&
                                     groupMorton3D(gx, gy, gz, rg) == prefix,
                                 "M4 S4 derived region matches reference");
                    }
                }
            }
        }
    }
}

void testSortingAndReconstruction(TestReport& tr) {
    const std::vector<StrategyConfig> strategies = correctnessStrategies();
    const Dataset edge = makeEdgeCaseDataset();
    const Dataset mixed1000 = makeStressDataset("mixed_1000", 1000, 77u);

    // All strategies on edge + 1000-ray mixed dataset, with deterministic
    // repeat and payload stride 32.
    for (const StrategyConfig& cfg : strategies) {
        for (const Dataset* ds : {&edge, &mixed1000}) {
            const uint32_t stride = 32;
            const std::vector<uint8_t> payload = makePayload(*ds, stride);
            PipelineBuffers p =
                makePipelineBuffers(*ds, cfg, stride, true);
            const StageSampleMs s1 =
                runOneIteration(*ds, payload, stride, cfg, p);
            ValidationResult v1 =
                validatePipeline(*ds, payload, stride, cfg, p);
            tr.check(v1.passed,
                     "validation pass " + cfg.name + "/" + ds->info.name +
                         (v1.failures.empty() ? "" : ": " + v1.failures[0]));
            // Repeat run must be deterministic and hash-identical.
            const StageSampleMs s2 =
                runOneIteration(*ds, payload, stride, cfg, p);
            ValidationResult v2 =
                validatePipeline(*ds, payload, stride, cfg, p);
            tr.check(v2.passed,
                     "repeat validation " + cfg.name + "/" + ds->info.name);
            tr.check(v1.orderHash == v2.orderHash &&
                         v1.mappingHash == v2.mappingHash &&
                         v1.resultHash == v2.resultHash,
                     "deterministic hashes " + cfg.name + "/" +
                         ds->info.name);
            tr.check(s1.total >= 0.0 && s2.total >= 0.0,
                     "timing nonnegative " + cfg.name);
            tr.check(p.layout.valid(), "layout valid " + cfg.name);
        }
    }

    // Payload strides 0/32/64/96 on representative strategies including
    // invalid/out-of-frame rays.
    std::vector<StrategyConfig> payloadStrategies = {
        makeS0(),
        makeS1Full(StrategyConfig{}, SortAlg::Radix8, "payload"),
        makeS1Tile(StrategyConfig{}, true, 3, "payload"),
        makeS2(StrategyConfig{}, 10, FrameMode::ChunkLocal, SortAlg::Radix8,
               "payload"),
        makeS3(StrategyConfig{}, 10, 6, FrameMode::RootLocal, SortAlg::Radix8,
               "payload"),
        makeS4(StrategyConfig{}, GroupOrder::Morton, WithinOrder::Morton, 3,
               4, "payload"),
        makeS5(StrategyConfig{}, true, 3, 10, FrameMode::RootLocal, "payload"),
    };
    for (uint32_t stride : {0u, 32u, 64u, 96u}) {
        const std::vector<uint8_t> payload = makePayload(edge, stride);
        for (const StrategyConfig& cfg : payloadStrategies) {
            PipelineBuffers p =
                makePipelineBuffers(edge, cfg, stride, true);
            runOneIteration(edge, payload, stride, cfg, p);
            ValidationResult v =
                validatePipeline(edge, payload, stride, cfg, p);
            tr.check(v.passed,
                     "payload stride " + std::to_string(stride) + " " +
                         cfg.name);
        }
    }

    // Empty, single-ray, all-same-key, all-invalid, many-roots and
    // all-distinct-cell datasets across all strategies (reduced payload).
    struct Special {
        Dataset ds;
        const char* name;
    };
    std::vector<Special> specials;
    specials.push_back({makeEmptyDataset(), "empty"});
    specials.push_back({makeSingleDataset(), "single"});
    specials.push_back({makeAllSameKeyDataset(), "all_same_key"});
    specials.push_back({makeAllInvalidDataset(), "all_invalid"});
    specials.push_back({makeManyRootsDataset(), "many_roots"});
    specials.push_back({makeAllDistinctCellsDataset(), "all_distinct_cells"});
    for (const Special& sp : specials) {
        const uint32_t stride = 32;
        const std::vector<uint8_t> payload = makePayload(sp.ds, stride);
        for (const StrategyConfig& cfg : strategies) {
            PipelineBuffers p =
                makePipelineBuffers(sp.ds, cfg, stride, true);
            runOneIteration(sp.ds, payload, stride, cfg, p);
            ValidationResult v =
                validatePipeline(sp.ds, payload, stride, cfg, p);
            tr.check(v.passed,
                     std::string("special ") + sp.name + " " + cfg.name +
                         (v.failures.empty() ? "" : ": " + v.failures[0]));
            if (sp.name == std::string("empty"))
                tr.check(p.permutation.empty(), "empty permutation empty");
            if (sp.name == std::string("all_invalid") &&
                cfg.id != StrategyId::S0_Original) {
                tr.check(v.activeCount == 0u && v.otherCount == 33u,
                         "all invalid active=0 other=N " + cfg.name);
            }
            if (sp.name == std::string("many_roots") &&
                (cfg.id == StrategyId::S5_Root ||
                 cfg.id == StrategyId::S5_RootPrefix)) {
                tr.check(v.otherCount + v.activeCount == 256u,
                         "many-roots S5 covers all rays");
            }
            if (sp.name == std::string("all_distinct_cells") &&
                cfg.id == StrategyId::S2_Morton3DOrigin) {
                std::vector<uint64_t> codes;
                codes.reserve(sp.ds.rays.size());
                for (const BatchRay& r : sp.ds.rays) {
                    const QuantizedOrigin q = quantizeOrigin3D(
                        sp.ds.info.frames.scene, kReferenceMetricBits,
                        r.origin);
                    if (q.state == KeyState::Valid)
                        codes.push_back(q.spatialCode);
                }
                std::sort(codes.begin(), codes.end());
                codes.erase(std::unique(codes.begin(), codes.end()),
                            codes.end());
                tr.check(codes.size() == 512u,
                         "all_distinct_cells fixture has 512 distinct cells");
            }
        }
    }

    // Mixed valid/invalid dataset explicitly: non-power-of-two counts.
    for (uint64_t count : {37u, 1001u, 65537u}) {
        Dataset ds = makeStressDataset("stress_" + std::to_string(count),
                                       count, 123u + count);
        const uint32_t stride = 0; // stress index/permutation correctness
        const std::vector<uint8_t> payload = makePayload(ds, stride);
        const std::vector<StrategyConfig> stressCfg = {
            makeS0(),
            makeS1Full(StrategyConfig{}, SortAlg::StdSort, "stress"),
            makeS1Full(StrategyConfig{}, SortAlg::Radix8, "stress"),
            makeS1Tile(StrategyConfig{}, true, 16, "stress"),
            makeS2(StrategyConfig{}, 10, FrameMode::RootLocal, SortAlg::Radix8,
                   "stress"),
            makeS2(StrategyConfig{}, 10, FrameMode::ChunkLocal,
                   SortAlg::Radix11, "stress"),
            makeS3(StrategyConfig{}, 10, 8, FrameMode::Scene,
                   SortAlg::Radix8, "stress"),
            makeS4(StrategyConfig{}, GroupOrder::Morton, WithinOrder::Morton,
                   16, 8, "stress"),
            makeS5(StrategyConfig{}, true, 6, 10, FrameMode::Scene,
                   "stress"),
        };
        for (const StrategyConfig& cfg : stressCfg) {
            PipelineBuffers p = makePipelineBuffers(ds, cfg, stride, true);
            runOneIteration(ds, payload, stride, cfg, p);
            ValidationResult v =
                validatePipeline(ds, payload, stride, cfg, p);
            tr.check(v.passed,
                     "non-power-of-two count " + std::to_string(count) + " " +
                         cfg.name +
                         (v.failures.empty() ? "" : ": " + v.failures[0]));
        }
    }

    // Explicit all-same-key stability and all-invalid state buckets.
    {
        Dataset same = makeAllSameKeyDataset();
        const uint32_t stride = 0;
        const std::vector<uint8_t> payload = makePayload(same, stride);
        for (const StrategyConfig& cfg : strategies) {
            if (cfg.sortAlg != SortAlg::StdStableSort &&
                cfg.sortAlg != SortAlg::Radix8 &&
                cfg.sortAlg != SortAlg::Radix11 &&
                cfg.sortAlg != SortAlg::Radix16 &&
                cfg.sortAlg != SortAlg::RadixAdaptive &&
                cfg.id != StrategyId::S5_Root &&
                cfg.id != StrategyId::S5_RootPrefix &&
                cfg.id != StrategyId::S1_TileRasterWithin &&
                cfg.id != StrategyId::S4_TileLocal)
                continue;
            PipelineBuffers p = makePipelineBuffers(same, cfg, stride, true);
            runOneIteration(same, payload, stride, cfg, p);
            ValidationResult v =
                validatePipeline(same, payload, stride, cfg, p);
            tr.check(v.passed,
                     "all-same-key stability " + cfg.name +
                         (v.failures.empty() ? "" : ": " + v.failures[0]));
        }
    }

    // Check explicit compaction buckets with mixed valid/out-of-frame/invalid.
    {
        Dataset mixedInvalid = makeEdgeCaseDataset();
        const uint32_t stride = 32;
        const std::vector<uint8_t> payload = makePayload(mixedInvalid, stride);
        StrategyConfig cfg = makeS2(StrategyConfig{}, 10, FrameMode::Scene,
                                    SortAlg::Radix8, "state");
        PipelineBuffers p =
            makePipelineBuffers(mixedInvalid, cfg, stride, true);
        runOneIteration(mixedInvalid, payload, stride, cfg, p);
        ValidationResult v =
            validatePipeline(mixedInvalid, payload, stride, cfg, p);
        tr.check(v.passed, "mixed valid/invalid state validation");
        tr.check(v.activeCount + v.otherCount == mixedInvalid.rays.size(),
                 "all states accounted for");
        uint64_t bucketsum = 0;
        for (uint64_t c : v.stateCounts) bucketsum += c;
        tr.check(bucketsum == mixedInvalid.rays.size(),
                 "state histogram sums to N");
        tr.check(v.stateCounts[static_cast<size_t>(KeyState::OutOfFrame)] > 0u,
                 "edge dataset has explicit OutOfFrame rays");
        tr.check(v.stateCounts[static_cast<size_t>(KeyState::InvalidInput)] > 0u,
                 "edge dataset has explicit InvalidInput rays");
        // Pixel-coordinate overflow is explicit for the S1 pixel strategy.
        StrategyConfig s1cfg =
            makeS1Full(StrategyConfig{}, SortAlg::StdSort, "state");
        PipelineBuffers ps =
            makePipelineBuffers(mixedInvalid, s1cfg, stride, true);
        runOneIteration(mixedInvalid, payload, stride, s1cfg, ps);
        ValidationResult vs =
            validatePipeline(mixedInvalid, payload, stride, s1cfg, ps);
        tr.check(vs.passed, "S1 pixel overflow state validation");
        tr.check(vs.stateCounts[static_cast<size_t>(KeyState::Overflow)] > 0u,
                 "edge dataset has explicit Overflow pixel ray for S1");
    }

    // S4 group order variants differ when input order is not Morton order.
    {
        Dataset ds = makeStressDataset("s4_order", 512, 9u);
        StrategyConfig a = makeS4(StrategyConfig{}, GroupOrder::InputStable,
                                  WithinOrder::InputStable, 16, 4, "a");
        StrategyConfig b = makeS4(StrategyConfig{}, GroupOrder::Morton,
                                  WithinOrder::Morton, 16, 4, "b");
        const std::vector<uint8_t> payload;
        PipelineBuffers pa = makePipelineBuffers(ds, a, 0, true);
        PipelineBuffers pb = makePipelineBuffers(ds, b, 0, true);
        runOneIteration(ds, payload, 0, a, pa);
        runOneIteration(ds, payload, 0, b, pb);
        ValidationResult va = validatePipeline(ds, payload, 0, a, pa);
        ValidationResult vb = validatePipeline(ds, payload, 0, b, pb);
        tr.check(va.passed && vb.passed, "S4 group order variants valid");
        tr.check(pa.groupOrder.size() > 1u, "S4 has multiple groups");
        bool orderDiffers = false;
        for (size_t i = 0; i < ds.rays.size(); ++i) {
            if (pa.permutation[i] != pb.permutation[i]) {
                orderDiffers = true;
                break;
            }
        }
        tr.check(orderDiffers,
                 "S4 input-stable vs Morton group order differs");
    }

    // M4: S4 derived-region-from-key path must match the explicit-origin
    // fallback path byte-for-byte on bucket/order/result hashes.
    {
        Dataset ds = makeStressDataset("s4_derive_equiv", 2048, 91u);
        ds.info.hasSecondaryOrigins = true;
        StrategyConfig cfg = makeS4(StrategyConfig{}, GroupOrder::Morton,
                                    WithinOrder::Morton, 16, 8, "derive");
        const uint32_t stride = 32;
        const std::vector<uint8_t> payload = makePayload(ds, stride);
        PipelineBuffers pDerive =
            makePipelineBuffers(ds, cfg, stride, true);
        tr.check(pDerive.deriveS4RegionFromKey,
                 "M4 S4 derived region path eligible");
        runOneIteration(ds, payload, stride, cfg, pDerive);
        ValidationResult vd =
            validatePipeline(ds, payload, stride, cfg, pDerive);
        PipelineBuffers pFallback =
            makePipelineBuffers(ds, cfg, stride, true);
        pFallback.deriveS4RegionFromKey = false;
        runOneIteration(ds, payload, stride, cfg, pFallback);
        ValidationResult vf =
            validatePipeline(ds, payload, stride, cfg, pFallback);
        tr.check(vd.passed && vf.passed,
                 "M4 S4 derived/fallback validation pass");
        tr.check(vd.orderHash == vf.orderHash &&
                     vd.mappingHash == vf.mappingHash &&
                     vd.resultHash == vf.resultHash,
                 "M4 S4 derived/fallback hashes identical");
        tr.check(pDerive.permutation == pFallback.permutation,
                 "M4 S4 derived/fallback permutation identical");
    }

    // M4 deterministic adaptive radix policy and validation.
    {
        StrategyConfig cfg = makeS2(StrategyConfig{}, 10, FrameMode::RootLocal,
                                    SortAlg::RadixAdaptive, "adaptive");
        Dataset ds = makeStressDataset("m4_adaptive", 1024, 5u);
        const uint32_t stride = 16;
        const std::vector<uint8_t> payload = makePayload(ds, stride);
        PipelineBuffers p = makePipelineBuffers(ds, cfg, stride, true);
        runOneIteration(ds, payload, stride, cfg, p);
        ValidationResult v = validatePipeline(ds, payload, stride, cfg, p);
        tr.check(v.passed, "M4 adaptive radix validation");
        tr.check(p.radixDigitBits == 8u || p.radixDigitBits == 11u ||
                     p.radixDigitBits == 16u,
                 "M4 adaptive radix selects 8/11/16");
        std::vector<SortRecord> recs = {{0x1234ull, 0u},
                                        {0x9abcdef0ull, 1u},
                                        {0x42ull, 2u}};
        const uint32_t d1 = chooseAdaptiveRadixDigitBits(recs, 50u);
        const uint32_t d2 = chooseAdaptiveRadixDigitBits(recs, 50u);
        tr.check(d1 == d2, "M4 adaptive radix policy deterministic");
    }

    // M5 direct semantic key fields, fused vs separate classification hash
    // equivalence and controlled-winner adaptive radix policy.
    {
        Dataset ds = makeStressDataset("m5_fields", 512, 9191u);
        Dataset edgeFields = makeEdgeCaseDataset();
        std::vector<StrategyConfig> cfgs = {
            makeS1Full(StrategyConfig{}, SortAlg::Radix8, "m5f"),
            makeS1Tile(StrategyConfig{}, true, 4, "m5f"),
            makeS2(StrategyConfig{}, 10, FrameMode::RootLocal,
                   SortAlg::Radix8, "m5f"),
            makeS2(StrategyConfig{}, 10, FrameMode::Scene, SortAlg::Radix8,
                   "m5f"),
            makeS3(StrategyConfig{}, 10, 6, FrameMode::RootLocal,
                   SortAlg::Radix8, "m5f"),
            makeS4(StrategyConfig{}, GroupOrder::Morton, WithinOrder::Morton,
                   16, 8, "m5f"),
            makeS5(StrategyConfig{}, true, 3, 10, FrameMode::RootLocal, "m5f"),
        };
        for (const Dataset* d : {&edgeFields, &ds}) {
            for (const StrategyConfig& cfg : cfgs) {
                const KeygenContext ctx =
                    makeKeygenContext(d->info.frames, cfg);
                for (size_t i = 0; i < d->rays.size(); ++i) {
                    RayKey fast;
                    ExpectedKeyFields fields;
                    const KeyState st = generateRayKeyIntoFields(
                        d->rays[i], i, ctx, fast, fields);
                    const KeyGenOutcome ref = generateRayKey(
                        d->rays[i], i, d->info.frames, cfg, ctx.layout);
                    ExpectedKeyFields decoded;
                    const bool decOk =
                        decodeKeyFields(ctx.layout, fast.packedKey, decoded);
                    tr.check(st == ref.state &&
                                 fast.packedKey == ref.key.packedKey &&
                                 fast.inputOrdinal == ref.key.inputOrdinal &&
                                 decOk &&
                                 fields.state == decoded.state &&
                                 fields.rootId == decoded.rootId &&
                                 fields.chunkId == decoded.chunkId &&
                                 fields.spatialCode == decoded.spatialCode &&
                                 fields.directionBucket ==
                                     decoded.directionBucket &&
                                 fields.rayClass == decoded.rayClass &&
                                 fields.state == ref.fields.state &&
                                 fields.spatialCode == ref.fields.spatialCode,
                             "M5 direct key fields match packed/reference");
                }
            }
        }
        // Fused and separate classification must produce exact hash, order
        // and bucket equivalence for both dense and sparse paths.
        std::vector<StrategyConfig> classCfgs = {
            makeS1Full(StrategyConfig{}, SortAlg::Radix8, "m5cls"),
            makeS1Tile(StrategyConfig{}, false, 4, "m5cls"),
            makeS1Tile(StrategyConfig{}, true, 4, "m5cls"),
            makeS2(StrategyConfig{}, 10, FrameMode::RootLocal,
                   SortAlg::Radix8, "m5cls"),
            makeS3(StrategyConfig{}, 10, 6, FrameMode::RootLocal,
                   SortAlg::Radix8, "m5cls"),
            makeS4(StrategyConfig{}, GroupOrder::Morton, WithinOrder::Morton,
                   16, 8, "m5cls"),
            makeS5(StrategyConfig{}, true, 3, 10, FrameMode::RootLocal,
                   "m5cls"),
            makeS5(StrategyConfig{}, true, 6, 10, FrameMode::RootLocal,
                   "m5cls"),
        };
        Dataset mixed = makeStressDataset("m5_cls", 300, 31337u);
        for (const Dataset* d : {&edgeFields, &mixed}) {
            const std::vector<uint8_t> payload = makePayload(*d, 32);
            for (StrategyConfig baseCfg : classCfgs) {
                baseCfg.classificationMode = ClassificationMode::Fused;
                PipelineBuffers pf =
                    makePipelineBuffers(*d, baseCfg, 32, true);
                runOneIteration(*d, payload, 32, baseCfg, pf);
                ValidationResult vf =
                    validatePipeline(*d, payload, 32, baseCfg, pf);
                StrategyConfig sepCfg = baseCfg;
                sepCfg.classificationMode = ClassificationMode::Separate;
                PipelineBuffers ps =
                    makePipelineBuffers(*d, sepCfg, 32, true);
                runOneIteration(*d, payload, 32, sepCfg, ps);
                ValidationResult vs =
                    validatePipeline(*d, payload, 32, sepCfg, ps);
                bool samePerm = pf.permutation.size() == ps.permutation.size();
                if (samePerm) {
                    for (size_t i = 0; i < pf.permutation.size(); ++i)
                        if (pf.permutation[i] != ps.permutation[i]) {
                            samePerm = false;
                            break;
                        }
                }
                bool sameBuckets = pf.bucketId == ps.bucketId &&
                                   pf.bucketCount == ps.bucketCount &&
                                   pf.validGroupCount == ps.validGroupCount &&
                                   pf.bucketCounts == ps.bucketCounts &&
                                   pf.bucketOffsets == ps.bucketOffsets;
                tr.check(vf.passed && vs.passed &&
                             vf.orderHash == vs.orderHash &&
                             vf.mappingHash == vs.mappingHash &&
                             vf.resultHash == vs.resultHash &&
                             samePerm && sameBuckets &&
                             pf.fallbackKeygenCount ==
                                 ps.fallbackKeygenCount,
                         "M5 fused vs separate classification equivalence " +
                             baseCfg.name + "/" + d->info.name);
                tr.check(ps.separateClassificationUsed &&
                             !pf.separateClassificationUsed,
                         "M5 classification path selected " + baseCfg.name);
            }
        }
        // Adaptive policy selects the controlled 11-bit winner for 50-bit
        // representative layouts (deterministic, no timing feedback).
        std::vector<SortRecord> repRecs;
        repRecs.reserve(1024u);
        for (uint32_t i = 0; i < 1024u; ++i)
            repRecs.push_back(SortRecord{
                (static_cast<uint64_t>(i) * 0x9e3779b97f4a7c15ull) &
                    0x3FFFFFFFFFFFFull,
                i});
        const uint32_t ad = chooseAdaptiveRadixDigitBits(repRecs, 50u);
        tr.check(ad == 11u &&
                     ad == chooseAdaptiveRadixDigitBits(repRecs, 50u),
                 "M5 adaptive radix selects deterministic 11-bit winner");
    }

    // M6 exact-division boundary/out-of-frame keygen equivalence against the
    // untouched reference generator across non-PO2 frames, roots, boundaries,
    // invalid classes/directions and all spatial/direction strategies.
    {
        FrameSet fs = secondaryFrames();
        fs.roots.push_back(Frame{true, {512.0, 0.0, 512.0}, 256.0});
        fs.roots.push_back(Frame{true, {-256.0, -128.0, -256.0}, 256.0});
        struct M6RaySpec {
            Vec3d origin;
            Vec3d dir;
            uint8_t cls;
            uint8_t root;
            uint8_t pixelValid;
            uint32_t px, py;
            bool finiteOrigin;
        };
        const Vec3d goodDir{0.4, 0.8, 0.3};
        std::vector<M6RaySpec> specs;
        const double eps = 1e-12;
        specs.push_back({{0.0, 2.0, 0.0}, goodDir, 0, 0, 1, 0, 0, true}); // camera exact boundary on 52 scene
        specs.push_back({{-26.0, -10.0, -26.0}, goodDir, 0, 0, 0, 0, 0, true});
        specs.push_back({{26.0 - eps, 42.0 - eps, 26.0 - eps}, goodDir, 1, 0, 0, 0, 0, true});
        specs.push_back({{-26.0 - eps, 0.0, 0.0}, goodDir, 2, 1, 0, 0, 0, true});
        specs.push_back({{26.0, 0.0, 0.0}, goodDir, 3, 1, 0, 0, 0, true});
        specs.push_back({{0.0, 2.0, 0.0}, {0.0, 0.0, 0.0}, 0, 0, 0, 0, 0, true});
        specs.push_back({{0.0, 2.0, 0.0}, {1.0e-13, 0.0, 0.0}, 1, 0, 0, 0, 0, true});
        specs.push_back({{0.0, 2.0, 0.0}, goodDir, 6, 0, 0, 0, 0, true});
        specs.push_back({{0.0, 0.0, 0.0}, goodDir, 4, 2, 0, 0, 0, true});
        specs.push_back({{512.0 + 512.0 - eps, 0.0, 512.0 + 512.0 - eps}, goodDir, 5, 3, 0, 0, 0, true});
        specs.push_back({{-260.0, 0.0, 0.0}, goodDir, 1, 0, 0, 0, 0, true});
        specs.push_back({{0.0, 2.0, 0.0}, goodDir, 0, 0, 1, 4095, 4095, true});
        specs.push_back({{0.0, 2.0, 0.0}, {1.0, 0.0, 0.0}, 0, 0, 1, 0, 0, true});
        // Include exact out-of-frame / negative / y-boundary variants.
        specs.push_back({{-26.0 + 0.0, 42.0, 0.0}, goodDir, 2, 0, 0, 0, 0, true});
        specs.push_back({{0.0, -10.0 - 1e-9, 0.0}, goodDir, 4, 1, 0, 0, 0, true});
        std::vector<BatchRay> rays;
        for (size_t i = 0; i < specs.size(); ++i) {
            const M6RaySpec& sp = specs[i];
            BatchRay r;
            r.id = i;
            r.origin = sp.origin;
            r.direction = sp.dir;
            r.rayClass = sp.cls;
            r.rootId = sp.root;
            r.pixelValid = sp.pixelValid;
            r.pixelX = sp.pixelValid ? sp.px : kNoPixel;
            r.pixelY = sp.pixelValid ? sp.py : kNoPixel;
            r.maxDistance = 100.0f;
            r.stepBudget = 64;
            r.parentId = kNoParent;
            rays.push_back(r);
        }
        Dataset exactDs = makeDataset("m6_exact_boundary", fs, std::move(rays));
        exactDs.info.gridWidth = 1280;
        exactDs.info.gridHeight = 720;
        // Also use the standard edge and stress datasets where available.
        Dataset edgeX = makeEdgeCaseDataset();
        std::vector<StrategyConfig> exactCfgs;
        for (uint32_t bits : {8u, 10u, 12u}) {
            for (FrameMode fm : {FrameMode::Scene, FrameMode::RootLocal}) {
                exactCfgs.push_back(makeS2(StrategyConfig{}, bits, fm,
                                           SortAlg::Radix8, "m6x"));
                exactCfgs.push_back(makeS3(StrategyConfig{}, bits, 6u, fm,
                                           SortAlg::Radix8, "m6x"));
            }
        }
        exactCfgs.push_back(makeS3(StrategyConfig{}, 10, 0u,
                                   FrameMode::RootLocal, SortAlg::Radix8,
                                   "m6x"));
        exactCfgs.push_back(makeS4(StrategyConfig{}, GroupOrder::Morton,
                                   WithinOrder::Morton, 16, 8, "m6x"));
        exactCfgs.push_back(makeS5(StrategyConfig{}, false, 0, 10,
                                   FrameMode::RootLocal, "m6x"));
        exactCfgs.push_back(makeS5(StrategyConfig{}, true, 3, 10,
                                   FrameMode::RootLocal, "m6x"));
        for (const Dataset* ds : {&exactDs, &edgeX}) {
            for (const StrategyConfig& cfg : exactCfgs) {
                const KeygenContext ctx =
                    makeKeygenContext(ds->info.frames, cfg);
                for (size_t i = 0; i < ds->rays.size(); ++i) {
                    RayKey fast;
                    ExpectedKeyFields f;
                    const KeyState st = generateRayKeyIntoFields(
                        ds->rays[i], i, ctx, fast, f);
                    const KeyGenOutcome ref = generateRayKey(
                        ds->rays[i], i, ds->info.frames, cfg, ctx.layout);
                    tr.check(st == ref.state &&
                                 fast.packedKey == ref.key.packedKey &&
                                 fast.inputOrdinal == ref.key.inputOrdinal &&
                                 f.state == ref.fields.state &&
                                 f.rootId == ref.fields.rootId &&
                                 f.chunkId == ref.fields.chunkId &&
                                 f.spatialCode == ref.fields.spatialCode &&
                                 f.directionBucket ==
                                     ref.fields.directionBucket &&
                                 f.rayClass == ref.fields.rayClass,
                             "M6 exact boundary/out-of-frame keygen matches reference " +
                                 cfg.name + "/" + ds->info.name);
                }
            }
        }
    }
}

int emitCorrectnessJson(const std::filesystem::path& outDir,
                        const TestReport& tr) {
    std::error_code ec;
    std::filesystem::create_directories(outDir, ec);
    std::ofstream js(outDir / "correctness.json");
    if (!js) {
        std::cerr << "cannot write correctness.json\n";
        return 1;
    }
    js << "{\n";
    js << "  \"schema_version\": \"" << kBenchmarkVersion << "\",\n";
    js << "  \"kind\": \"correctness\",\n";
    js << "  \"generator_version\": \"" << kGeneratorVersion << "\",\n";
    js << "  \"checks\": " << tr.checks << ",\n";
    js << "  \"failures\": " << tr.failures.size() << ",\n";
    js << "  \"passed\": " << (tr.passed() ? "true" : "false") << ",\n";
    js << "  \"failure_messages\": [";
    for (size_t i = 0; i < tr.failures.size() && i < 32u; ++i) {
        if (i) js << ", ";
        js << "\"" << jsonEscape(tr.failures[i]) << "\"";
    }
    js << "]\n}\n";
    return 0;
}

// Sizes reusable group-local sorting scratch to the largest group actually
// present in this dataset (with conservative over-counting of any non-valid
// primary rays). Called outside timed stages so bounded memory is known before
// the measured repetitions and reported in the allocation inventory.
void sizeLocalSortBuffers(const Dataset& d, const StrategyConfig& cfg,
                          PipelineBuffers& p) {
    if (!((cfg.id == StrategyId::S1_TileMortonWithin ||
           cfg.id == StrategyId::S4_TileLocal) &&
          cfg.withinOrder == WithinOrder::Morton)) {
        return;
    }
    const bool hasPrimaryGroups =
        d.info.hasPrimaryPixels && d.info.gridWidth > 0 &&
        d.info.gridHeight > 0 &&
        (cfg.id == StrategyId::S1_TileRasterWithin ||
         cfg.id == StrategyId::S1_TileMortonWithin ||
         cfg.id == StrategyId::S4_TileLocal);
    const uint32_t tileSize = std::max(1u, cfg.tileSize);
    const bool tilePow2 = (tileSize & (tileSize - 1u)) == 0u;
    uint32_t tileShift = 0;
    if (tilePow2) {
        uint32_t t = tileSize;
        while (t > 1u) { t >>= 1u; ++tileShift; }
    }
    const uint32_t tilesX = hasPrimaryGroups
                                ? (d.info.gridWidth + tileSize - 1u) / tileSize
                                : 0u;
    const uint32_t tilesY = hasPrimaryGroups
                                ? (d.info.gridHeight + tileSize - 1u) / tileSize
                                : 0u;
    const uint64_t tileGroups =
        static_cast<uint64_t>(tilesX) * static_cast<uint64_t>(tilesY);
    const bool hasSecondaryGroups =
        cfg.id == StrategyId::S4_TileLocal && d.info.hasSecondaryOrigins;
    const uint32_t rg = cfg.regionGridPerAxis;
    const uint64_t regionGroups =
        hasSecondaryGroups ? static_cast<uint64_t>(rg) * rg * rg : 0u;
    const size_t maxGroups = static_cast<size_t>(tileGroups + regionGroups);
    if (maxGroups == 0u) {
        p.localSortKeys.clear();
        p.localSortTemp.clear();
        p.localSortIndices.clear();
        return;
    }
    std::vector<uint32_t> counts(maxGroups, 0u);
    uint32_t maxGroup = 0;
    const size_t n = d.rays.size();
    for (size_t i = 0; i < n; ++i) {
        const BatchRay& r = d.rays[i];
        uint64_t dense = 0;
        bool valid = false;
        if (hasPrimaryGroups && r.pixelValid) {
            const uint32_t tx = tilePow2 ? (r.pixelX >> tileShift)
                                         : (r.pixelX / tileSize);
            const uint32_t ty = tilePow2 ? (r.pixelY >> tileShift)
                                         : (r.pixelY / tileSize);
            if (tx < tilesX && ty < tilesY) {
                dense = static_cast<uint64_t>(ty) * tilesX + tx;
                valid = true;
            }
        }
        if (!valid && hasSecondaryGroups && !r.pixelValid) {
            const FastGroupQuantResult fast =
                quantizeSceneRegionFast(p.keygen.scene, rg, r.origin);
            GroupQuantResult q;
            if (fast.handled) {
                q.inFrame = fast.inFrame;
                q.gx = fast.gx;
                q.gy = fast.gy;
                q.gz = fast.gz;
            } else {
                q = quantizeSceneRegion(d.info.frames.scene, rg, r.origin);
            }
            if (q.inFrame) {
                dense = tileGroups +
                        ((static_cast<uint64_t>(q.gz) * rg + q.gy) * rg +
                         q.gx);
                valid = true;
            }
        }
        if (valid) {
            const uint32_t c = ++counts[static_cast<size_t>(dense)];
            if (c > maxGroup) maxGroup = c;
        }
    }
    const size_t cap = std::min<size_t>(n, maxGroup);
    p.localSortKeys.resize(cap);
    p.localSortTemp.resize(cap);
    p.localSortIndices.resize(cap);
}

// ---------------------------------------------------------------------------
// Benchmark protocol, memory accounting, gates and output
// ---------------------------------------------------------------------------

struct GateThresholds {
    static constexpr double kGroupingReduction = 0.25; // 25% proxy reduction
    static constexpr double kPrepMaxMs1M = 250.0;
    static constexpr double kPrepMaxMs4M = 1200.0;
    static constexpr double kPrepScalingRatio4Mto1M = 5.0;
    static constexpr double kNonSortPrepMaxMs1M = 100.0;
    static constexpr double kMaxBytesPerRay = 512.0;
};

struct HostInfo {
    std::string cpuModel = "unknown";
    std::string os = "unknown";
    std::string kernel = "unknown";
    std::string governor = "unknown";
    std::string affinity = "unknown";
    uint32_t logicalCpus = 0;
    uint64_t pageSize = 4096;
};

std::string readFirstLine(const std::string& path) {
    std::ifstream f(path);
    std::string line;
    if (f && std::getline(f, line)) return line;
    return "";
}

std::string readCpuModel() {
    std::ifstream f("/proc/cpuinfo");
    std::string line;
    while (std::getline(f, line)) {
        if (line.rfind("model name", 0) == 0) {
            const size_t pos = line.find(':');
            if (pos != std::string::npos) {
                std::string v = line.substr(pos + 1);
                while (!v.empty() && (v.front() == ' ' || v.front() == '\t'))
                    v.erase(v.begin());
                return v;
            }
        }
    }
    return "unknown";
}

HostInfo collectHostInfo() {
    HostInfo h;
    h.cpuModel = readCpuModel();
    h.logicalCpus = static_cast<uint32_t>(sysconf(_SC_NPROCESSORS_ONLN));
    h.pageSize = static_cast<uint64_t>(sysconf(_SC_PAGESIZE));
    const std::string osLine = readFirstLine("/etc/os-release");
    if (!osLine.empty()) h.os = osLine;
    struct utsname un {};
    if (uname(&un) == 0)
        h.kernel = std::string(un.sysname) + " " + un.release + " " +
                   un.machine;
    const std::string gov =
        readFirstLine("/sys/devices/system/cpu/cpu0/cpufreq/scaling_governor");
    if (!gov.empty()) h.governor = gov;
    cpu_set_t set;
    CPU_ZERO(&set);
    if (sched_getaffinity(0, sizeof(set), &set) == 0) {
        std::ostringstream os;
        bool first = true;
        for (int i = 0; i < CPU_SETSIZE; ++i) {
            if (CPU_ISSET(i, &set)) {
                if (!first) os << ",";
                os << i;
                first = false;
            }
        }
        h.affinity = os.str();
    }
    return h;
}

void readProcStatus(int64_t& rssKb, int64_t& hwmKb) {
    rssKb = 0;
    hwmKb = 0;
    std::ifstream f("/proc/self/status");
    std::string line;
    while (std::getline(f, line)) {
        if (line.rfind("VmRSS:", 0) == 0) {
            std::istringstream is(line.substr(6));
            is >> rssKb;
        } else if (line.rfind("VmHWM:", 0) == 0) {
            std::istringstream is(line.substr(6));
            is >> hwmKb;
        }
    }
}

struct LogicalBytes {
    uint64_t keygenRead = 0;
    uint64_t keygenWrite = 0;
    uint64_t classifyRead = 0;
    uint64_t classifyWrite = 0;
    uint64_t sortRead = 0;
    uint64_t sortWrite = 0;
    uint64_t compactRead = 0;
    uint64_t compactWrite = 0;
    uint64_t reconstructRead = 0;
    uint64_t reconstructWrite = 0;
    uint64_t total = 0;
    uint64_t hypotheticalGpuUploadBytes = 0;
    uint32_t radixPasses = 0;
    uint32_t radixDigitBits = 0;
};

LogicalBytes estimateLogicalBytes(const Dataset& d,
                                  const StrategyConfig& cfg,
                                  const PipelineBuffers* p,
                                  uint32_t payloadStride) {
    LogicalBytes lb;
    const uint64_t n = d.rays.size();
    if (cfg.id == StrategyId::S0_Original) {
        lb.hypotheticalGpuUploadBytes =
            n * (sizeof(BatchRay) + payloadStride + sizeof(RayKey) + 12u);
        return lb;
    }
    lb.keygenRead = n * sizeof(BatchRay);
    // Fused keygen+classification writes compact keys and bucket ids in one
    // pass; separate mode writes keys, then classification rereads the compact
    // key stream and writes bucket ids/histograms. Both include the exact same
    // keygen+classify boundary and metadata finalization.
    const bool separateMode = p != nullptr && p->separateClassificationUsed;
    lb.keygenWrite = n * sizeof(RayKey) +
                     ((!separateMode && strategyIsBucketBased(cfg.id)) ? n * 4u : 0u);
    lb.classifyRead = separateMode ? n * sizeof(RayKey) : 0;
    lb.classifyWrite = separateMode && strategyIsBucketBased(cfg.id)
                           ? n * 4u
                           : 0u;
    if (p != nullptr)
        lb.classifyWrite +=
            static_cast<uint64_t>(p->bucketCount + p->validGroupCount) *
            sizeof(uint32_t) * 4u;
    if (cfg.sortAlg == SortAlg::Radix8 ||
        cfg.sortAlg == SortAlg::Radix11 ||
        cfg.sortAlg == SortAlg::Radix16 ||
        cfg.sortAlg == SortAlg::RadixAdaptive) {
        if (p != nullptr && p->radixDigitBits != 0u)
            lb.radixDigitBits = p->radixDigitBits;
        else
            lb.radixDigitBits = cfg.sortAlg == SortAlg::Radix16 ||
                                        cfg.sortAlg == SortAlg::RadixAdaptive
                                    ? 16u
                                    : (cfg.sortAlg == SortAlg::Radix11 ? 11u : 8u);
        const uint32_t layoutBits =
            p != nullptr ? p->layout.totalBits() : 64u;
        const uint32_t configured =
            (layoutBits + lb.radixDigitBits - 1u) / lb.radixDigitBits;
        lb.radixPasses =
            p != nullptr && p->radixPassesConfigured != 0u
                ? p->radixPassesExecuted
                : configured;
        const uint64_t buckets = uint64_t{1} << lb.radixDigitBits;
        const uint64_t recordBytes = sizeof(SortRecord);
        lb.sortRead = n * recordBytes +
                      static_cast<uint64_t>(lb.radixPasses) *
                          (n * (recordBytes * 2u) +
                           buckets * sizeof(uint32_t));
        lb.sortWrite = n * sizeof(uint32_t) +
                       static_cast<uint64_t>(lb.radixPasses) *
                           n * recordBytes;
    } else if (strategyIsBucketBased(cfg.id)) {
        lb.sortRead = n * sizeof(uint32_t);
        lb.sortWrite = n * sizeof(uint32_t);
        if (p != nullptr)
            lb.sortRead +=
                static_cast<uint64_t>(p->bucketCount) * sizeof(uint32_t);
    } else {
        lb.sortRead = n * sizeof(uint32_t);
        lb.sortWrite = n * sizeof(uint32_t);
    }
    lb.compactRead = n * (sizeof(uint32_t) + sizeof(uint8_t));
    lb.compactWrite = n * sizeof(uint32_t);
    lb.reconstructRead =
        n * (sizeof(uint32_t) + static_cast<uint64_t>(payloadStride));
    lb.reconstructWrite =
        n * (sizeof(uint32_t) + static_cast<uint64_t>(payloadStride));
    lb.total = lb.keygenRead + lb.keygenWrite + lb.classifyRead +
               lb.classifyWrite + lb.sortRead + lb.sortWrite +
               lb.compactRead + lb.compactWrite + lb.reconstructRead +
               lb.reconstructWrite;
    lb.hypotheticalGpuUploadBytes =
        n * (sizeof(BatchRay) + payloadStride + sizeof(RayKey) + 12u);
    return lb;
}

struct CaseDiagnostics {
    uint64_t keygenFallbackCount = 0;
    uint64_t keygenFastCount = 0;
    double keygenFallbackFraction = 0.0;
    uint64_t validRayCount = 0;
    uint64_t activeGroupCount = 0;
    uint64_t largestGroupSize = 0;
    uint64_t medianGroupSize = 0;
    uint64_t groupsOver1024 = 0;
    std::array<uint64_t, 5> topGroupSizes{};
    uint64_t sortRecordScratchBytes = 0;
    uint64_t radixHistogramBytes = 0;
    uint64_t localGroupScratchBytes = 0;
    uint64_t keyBufferBytes = 0;
    uint64_t payloadBytesCopied = 0;
};

CaseDiagnostics collectCaseDiagnostics(const Dataset& d,
                                       const StrategyConfig& cfg,
                                       uint32_t payloadStride,
                                       const PipelineBuffers& p) {
    CaseDiagnostics out;
    const size_t n = p.n;
    out.payloadBytesCopied =
        cfg.id == StrategyId::S0_Original
            ? 0u
            : static_cast<uint64_t>(n) * payloadStride;
    out.keyBufferBytes =
        static_cast<uint64_t>(p.keys.capacity()) * sizeof(RayKey);
    out.sortRecordScratchBytes =
        static_cast<uint64_t>(p.sortRecords.capacity() +
                              p.sortScratch.capacity()) *
        sizeof(SortRecord);
    out.radixHistogramBytes =
        static_cast<uint64_t>(p.radixCounts.capacity()) * sizeof(uint32_t);
    out.localGroupScratchBytes =
        static_cast<uint64_t>(p.localSortKeys.capacity() +
                              p.localSortTemp.capacity()) *
            sizeof(uint64_t) +
        static_cast<uint64_t>(p.localSortIndices.capacity() +
                              p.localRadixCounts.capacity() +
                              p.localSpatialCodes.capacity()) *
            sizeof(uint32_t);
    if (cfg.id != StrategyId::S0_Original && n > 0u) {
        // Fallback frequency is measured outside timed intervals by replaying
        // the key generator with diagnostic tracking (same fast/reference
        // path as timed code; no counter overhead in the timed loop).
        RayKey tmp;
        for (size_t i = 0; i < n; ++i) {
            bool fb = false;
            const KeyState st = generateRayKeyIntoDiag(
                d.rays[i], static_cast<uint64_t>(i), p.keygen, tmp, fb);
            if (fb)
                ++out.keygenFallbackCount;
            else
                ++out.keygenFastCount;
            if (st == KeyState::Valid) ++out.validRayCount;
        }
        out.keygenFallbackFraction =
            static_cast<double>(out.keygenFallbackCount) /
            static_cast<double>(n);
    } else {
        out.validRayCount = (cfg.id == StrategyId::S0_Original) ? n : 0u;
    }
    std::vector<uint32_t> sizes;
    if (cfg.id == StrategyId::S1_TileRasterWithin ||
        cfg.id == StrategyId::S1_TileMortonWithin ||
        cfg.id == StrategyId::S4_TileLocal) {
        sizes.reserve(p.validGroupCount);
        for (uint32_t g = 0; g < p.validGroupCount; ++g)
            sizes.push_back(p.bucketCounts[g]);
    } else if ((cfg.id == StrategyId::S5_Root ||
                cfg.id == StrategyId::S5_RootPrefix) &&
               p.bucketsDense) {
        for (uint32_t b = 0; b < p.bucketCount; ++b)
            if (p.bucketCounts[b] > 0u) sizes.push_back(p.bucketCounts[b]);
    }
    if (!sizes.empty()) {
        out.activeGroupCount = sizes.size();
        std::sort(sizes.begin(), sizes.end());
        out.medianGroupSize = sizes[sizes.size() / 2u];
        out.largestGroupSize = sizes.back();
        for (uint32_t s : sizes)
            if (s > 1024u) ++out.groupsOver1024;
        const size_t take = std::min<size_t>(5u, sizes.size());
        for (size_t k = 0; k < take; ++k)
            out.topGroupSizes[k] = sizes[sizes.size() - 1u - k];
    }
    (void)cfg;
    return out;
}

struct BenchmarkCaseResult {
    DatasetInfo dataset;
    StrategyConfig strategy;
    KeyLayout layout;
    uint32_t keyBits = 0;
    uint32_t payloadStride = 0;
    uint32_t rayCount = 0;
    uint32_t warmup = 0;
    uint32_t repeats = 0;
    uint32_t radixDigitBits = 0;
    uint32_t radixPassesConfigured = 0;
    uint32_t radixPassesExecuted = 0;
    uint32_t radixPassesSkipped = 0;
    TimingStats keygen, classify, sort, compact, reconstruct, total;
    CaseDiagnostics diagnostics;
    std::vector<BufferByteEntry> buffers;
    uint64_t inputDescriptorBytes = 0;
    uint64_t inputPayloadBytes = 0;
    uint64_t metricReferenceBytes = 0;
    uint64_t pipelineAllocatedBytes = 0;
    uint64_t pipelineUsedBytes = 0;
    uint64_t totalCaseAllocatedBytes = 0;
    double bytesPerRay = 0.0;
    int64_t processRssKb = 0;
    int64_t processHwmKb = 0;
    LogicalBytes logical;
    GroupingMetrics grouping;
    ValidationResult validation;
    bool deterministicRepeats = false;
    bool separateClassificationUsed = false;
    bool skipped = false;
    std::string skipReason;
    std::string notes;
};

struct BenchmarkOptions {
    std::string mode = "smoke"; // smoke/full/representative/correctness
    uint64_t seed = 20261231ull;
    uint64_t raysOverride = 0;
    uint32_t payloadBytes = 32;
    uint32_t warmup = 1;
    uint32_t repeats = 3;
    uint64_t maxMemoryMB = 1536;
    std::string outputDir =
        "logs/morton-coherent-ray-batching/m2-cpu-feasibility";
    std::string baselineCommit = "64758bdcb6a1435f3b470e719d07413894939d4b";
    std::string buildFlags = "unknown";
    std::string sourceRevision = "unknown";
    std::string protocolTag = "default";
    int pinCpu = -1;
    bool includeRadix16 = false;
    ClassificationMode classificationMode = ClassificationMode::Auto;
    std::vector<std::string> datasetFilter;
};

uint64_t requestRayCount(const DatasetRequest& req, uint64_t overrideRays) {
    if (req.name.rfind("primary_coherent_", 0) == 0) return 0; // resolve by grid
    return overrideRays != 0 ? overrideRays : req.count;
}

uint64_t estimateRayCountForRequest(const DatasetRequest& req,
                                    uint64_t overrideRays) {
    if (req.name.rfind("primary_coherent_", 0) == 0) {
        // Format primary_coherent_<w>x<h>.
        const std::string suffix =
            req.name.substr(std::string("primary_coherent_").size());
        const size_t xPos = suffix.find('x');
        if (xPos != std::string::npos) {
            try {
                const uint64_t w = std::stoull(suffix.substr(0, xPos));
                const uint64_t h = std::stoull(suffix.substr(xPos + 1));
                return w * h;
            } catch (...) {
                return 0;
            }
        }
        return 0;
    }
    return overrideRays != 0 ? overrideRays : req.count;
}

uint64_t estimateWorkingBytesBeforeDataset(const DatasetRequest& req,
                                           uint64_t overrideRays,
                                           uint32_t stride,
                                           uint64_t maxMemoryBytes) {
    (void)maxMemoryBytes;
    const uint64_t n = estimateRayCountForRequest(req, overrideRays);
    // Conservative envelope: descriptor + input payload + metric reference +
    // keys + index/temp/bucket arrays + compacted/reconstructed ids and
    // payload + small metadata. Includes grouping analysis working copy.
    // M3 envelope includes compact sort records/scratch (<=32 B/ray extra)
    // and local group scratch; conservative pre-allocation guard that still
    // admits the measured 4M payload-96 working set (<1536 MiB).
    const uint64_t perRay =
        sizeof(BatchRay) + static_cast<uint64_t>(stride) * 2u +
        sizeof(MetricReference) + sizeof(RayKey) + 40u + 16u;
    return n * perRay + 16ull * 1024ull * 1024ull;
}

void writeDouble(std::ostream& os, double v) {
    if (!std::isfinite(v)) {
        os << "0";
        return;
    }
    os << std::setprecision(9) << v;
}

void writeTimingJson(std::ostream& os, const TimingStats& t) {
    os << "{\"samples\":" << t.samples << ",\"median_ms\":";
    writeDouble(os, t.median);
    os << ",\"min_ms\":";
    writeDouble(os, t.min);
    os << ",\"max_ms\":";
    writeDouble(os, t.max);
    os << ",\"p95_ms\":";
    writeDouble(os, t.p95);
    os << ",\"iqr_ms\":";
    writeDouble(os, t.iqr);
    os << ",\"mean_ms\":";
    writeDouble(os, t.mean);
    os << ",\"stddev_ms\":";
    writeDouble(os, t.stddev);
    os << "}";
}

void writeGroupingJson(std::ostream& os, const GroupingMetrics& m) {
    os << "{";
    auto kv = [&os](const char* k, double v, bool comma = true) {
        os << "\"" << k << "\":";
        writeDouble(os, v);
        if (comma) os << ",";
    };
    auto writeHist8 = [&os](const char* k, const std::array<uint64_t, 8>& h,
                            bool comma = true) {
        os << "\"" << k << "\":[";
        for (size_t i = 0; i < h.size(); ++i) {
            if (i) os << ",";
            os << h[i];
        }
        os << "]";
        if (comma) os << ",";
    };
    os << "\"origin_pairs\":" << m.originPairs << ",";
    kv("origin_manhattan_mean_cells", m.originManhattanMean);
    kv("origin_manhattan_median_cells", m.originManhattanMedian);
    os << "\"origin_manhattan_max_cells\":" << m.originManhattanMax << ",";
    kv("origin_fraction_gt1_cell", m.originFracGt1);
    os << "\"origin_valid_rays\":" << m.originValidRays << ",";
    os << "\"origin_distinct_cells\":" << m.originDistinctCells << ",";
    os << "\"origin_max_cell_occupancy\":" << m.originMaxCellOccupancy << ",";
    writeHist8("origin_jump_histogram_0_1_2_3to4_5to8_9to16_17to32_33plus",
               m.originJumpHistogram);
    writeHist8("origin_occupancy_histogram_1_2_3to4_5to8_9to16_17to32_33to64_65plus",
               m.originOccupancyHistogram);
    kv("origin_cell_occupancy_entropy_bits", m.originCellOccupancyEntropy);
    os << "\"pixel_pairs\":" << m.pixelPairs << ",";
    kv("pixel_manhattan_mean", m.pixelManhattanMean);
    kv("pixel_manhattan_median", m.pixelManhattanMedian);
    os << "\"pixel_manhattan_max\":" << m.pixelManhattanMax << ",";
    writeHist8("pixel_jump_histogram_0_1_2_3to4_5to8_9to16_17to32_33plus",
               m.pixelJumpHistogram);
    kv("pixel_fraction_gt1", m.pixelFracGt1);
    os << "\"root_runs\":" << m.rootRuns << ",";
    kv("root_run_mean_length", m.rootRunMean);
    os << "\"root_run_max_length\":" << m.rootRunMax << ",";
    kv("root_consecutive_same_fraction", m.rootConsecutiveSameFraction);
    os << "\"prefix_runs\":" << m.prefixRuns << ",";
    kv("prefix_run_mean_length", m.prefixRunMean);
    os << "\"prefix_run_max_length\":" << m.prefixRunMax << ",";
    kv("prefix_consecutive_same_fraction", m.prefixConsecutiveSameFraction);
    os << "\"prefix_distinct\":" << m.prefixDistinct << ",";
    os << "\"prefix_top1_share\":" << m.prefixTop1Share << ",";
    os << "\"prefix_top10_share\":" << m.prefixTop10Share << ",";
    kv("prefix_entropy_bits", m.prefixEntropy);
    os << "\"direction_pairs\":" << m.directionPairs << ",";
    kv("direction_dot_mean", m.directionDotMean);
    kv("direction_dot_median", m.directionDotMedian);
    kv("direction_fraction_dot_gt_0_90", m.directionFracGt090);
    kv("direction_fraction_dot_gt_0_99", m.directionFracGt099);
    os << "\"direction_distinct_buckets\":" << m.directionDistinctBuckets << ",";
    os << "\"direction_bucket_occupancy\":[";
    for (size_t i = 0; i < m.directionBucketOccupancy.size(); ++i) {
        if (i) os << ",";
        os << m.directionBucketOccupancy[i];
    }
    os << "],";
    kv("direction_entropy_bits", m.directionEntropy);
    kv("direction_max_bucket_share", m.directionMaxBucketShare);
    os << "\"groups64\":" << m.groups64 << ",";
    kv("group64_dominant_class_mean", m.group64DominantClassMean);
    kv("group64_all_same_class_fraction", m.group64AllSameClassFraction);
    kv("group64_dominant_root_mean", m.group64DominantRootMean);
    kv("group64_all_same_root_fraction", m.group64AllSameRootFraction);
    kv("group64_dominant_prefix_mean", m.group64DominantPrefixMean);
    kv("group64_all_same_prefix_fraction", m.group64AllSamePrefixFraction);
    kv("group64_dominant_direction_bucket_mean",
       m.group64DominantDirectionBucketMean);
    kv("group64_all_same_direction_bucket_fraction",
       m.group64AllSameDirectionBucketFraction);
    kv("group64_spatial_spread_mean_cells", m.group64SpatialSpreadMean);
    kv("group64_budget_range_mean", m.group64BudgetRangeMean);
    os << "\"synthetic_record_pairs\":" << m.syntheticPairs << ",";
    kv("synthetic_record_jump_mean", m.syntheticRecordJumpMean);
    kv("synthetic_cache_line_switch_fraction",
       m.syntheticCacheLineSwitchFraction);
    kv("synthetic_page_switch_fraction", m.syntheticPageSwitchFraction);
    kv("synthetic_record_region_switch_fraction",
       m.syntheticRecordRegionSwitchFraction);
    os << "\"synthetic_distinct_records\":" << m.syntheticDistinctRecords << ",";
    os << "\"synthetic_distinct_pages\":" << m.syntheticDistinctPages << ",";
    os << "\"synthetic_record_model_bytes\":" << kSyntheticRecordBytes << ",";
    os << "\"synthetic_cache_line_bytes\":" << kSyntheticCacheLineBytes << ",";
    os << "\"synthetic_page_bytes\":" << kSyntheticPageBytes << ",";
    os << "\"synthetic_node_records\":" << kSyntheticNodeRecords << ",";
    os << "\"metrics_stage_temp_bytes\":" << m.metricTempBytes;
    os << "}";
}

void writeCaseJson(std::ostream& os, const BenchmarkCaseResult& c,
                   bool last) {
    os << "    {\n";
    os << "      \"dataset\": {\"name\":\"" << jsonEscape(c.dataset.name)
       << "\",\"description\":\"" << jsonEscape(c.dataset.description)
       << "\",\"distribution\":\"" << jsonEscape(c.dataset.distribution)
       << "\",\"seed\":" << c.dataset.seed
       << ",\"ray_count\":" << c.dataset.rayCount
       << ",\"class_counts\":{\"primary\":" << c.dataset.classCounts[0]
       << ",\"shadow\":" << c.dataset.classCounts[1]
       << ",\"reflection\":" << c.dataset.classCounts[2]
       << ",\"refraction\":" << c.dataset.classCounts[3]
       << ",\"gi\":" << c.dataset.classCounts[4]
       << ",\"continuation\":" << c.dataset.classCounts[5] << "}"
       << ",\"grid_width\":" << c.dataset.gridWidth
       << ",\"grid_height\":" << c.dataset.gridHeight
       << ",\"frames\":{\"scene\":{\"valid\":" << (c.dataset.frames.scene.valid ? "true" : "false")
       << ",\"origin\":[" << c.dataset.frames.scene.origin.x << ","
       << c.dataset.frames.scene.origin.y << ","
       << c.dataset.frames.scene.origin.z << "],\"extent\":"
       << c.dataset.frames.scene.extent << "},\"roots\":[";
    for (size_t i = 0; i < c.dataset.frames.roots.size(); ++i) {
        if (i) os << ",";
        os << "{\"origin\":[" << c.dataset.frames.roots[i].origin.x << ","
           << c.dataset.frames.roots[i].origin.y << ","
           << c.dataset.frames.roots[i].origin.z << "],\"extent\":"
           << c.dataset.frames.roots[i].extent << "}";
    }
    os << "],\"chunk_grid_per_axis\":" << c.dataset.frames.chunkGridPerAxis
       << "}},\n";
    os << "      \"strategy\": {\"name\":\"" << jsonEscape(c.strategy.name)
       << "\",\"id\":\"" << strategyIdName(c.strategy.id)
       << "\",\"sort_algorithm\":\"" << sortAlgName(c.strategy.sortAlg)
       << "\",\"stable\":"
       << ((c.strategy.sortAlg == SortAlg::StdStableSort ||
            c.strategy.sortAlg == SortAlg::Radix8 ||
            c.strategy.sortAlg == SortAlg::Radix11 ||
            c.strategy.sortAlg == SortAlg::Radix16 ||
            c.strategy.sortAlg == SortAlg::RadixAdaptive ||
            c.strategy.id == StrategyId::S5_Root ||
            c.strategy.id == StrategyId::S5_RootPrefix ||
            c.strategy.withinOrder == WithinOrder::InputStable)
               ? "true"
               : "false")
       << ",\"frame_mode\":\""
       << frameModeName(c.strategy.frameMode) << "\""
       << ",\"origin_bits_per_axis\":" << c.strategy.bitsPerAxis
       << ",\"spatial_bits\":" << c.layout.spatialBits
       << ",\"key_total_bits\":" << c.keyBits
       << ",\"direction_bits\":" << c.layout.directionBits
       << ",\"tile_size\":" << c.strategy.tileSize
       << ",\"secondary_region_grid_per_axis\":"
       << c.strategy.regionGridPerAxis
       << ",\"prefix_depth\":" << c.strategy.prefixDepth
       << ",\"group_order\":\"" << groupOrderName(c.strategy.groupOrder)
       << "\",\"within_group_order\":\""
       << withinOrderName(c.strategy.withinOrder) << "\""
       << ",\"payload_stride_bytes\":" << c.payloadStride
       << ",\"warmup\":" << c.warmup
       << ",\"repeats\":" << c.repeats
       << ",\"radix_digit_bits\":" << c.radixDigitBits
       << ",\"radix_passes_configured\":" << c.radixPassesConfigured
       << ",\"radix_passes_executed\":" << c.radixPassesExecuted
       << ",\"radix_passes_skipped\":" << c.radixPassesSkipped
       << ",\"classification_mode\":\""
       << classificationModeName(c.strategy.classificationMode) << "\""
       << ",\"classification_path\":\""
       << (c.separateClassificationUsed ? "separate" : "fused") << "\""
       << "},\n";
    os << "      \"diagnostics\": {\"keygen_fallback_count\":"
       << c.diagnostics.keygenFallbackCount
       << ",\"keygen_fast_count\":" << c.diagnostics.keygenFastCount
       << ",\"keygen_fallback_fraction\":";
    writeDouble(os, c.diagnostics.keygenFallbackFraction);
    os << ",\"valid_ray_count\":" << c.diagnostics.validRayCount
       << ",\"active_group_count\":" << c.diagnostics.activeGroupCount
       << ",\"largest_group_size\":" << c.diagnostics.largestGroupSize
       << ",\"median_group_size\":" << c.diagnostics.medianGroupSize
       << ",\"groups_over_1024\":" << c.diagnostics.groupsOver1024
       << ",\"top_group_sizes\":[";
    for (size_t i = 0; i < c.diagnostics.topGroupSizes.size(); ++i) {
        if (i) os << ",";
        os << c.diagnostics.topGroupSizes[i];
    }
    os << "],\"sort_record_scratch_bytes\":"
       << c.diagnostics.sortRecordScratchBytes
       << ",\"radix_histogram_bytes\":"
       << c.diagnostics.radixHistogramBytes
       << ",\"local_group_scratch_bytes\":"
       << c.diagnostics.localGroupScratchBytes
       << ",\"key_buffer_bytes\":" << c.diagnostics.keyBufferBytes
       << ",\"payload_bytes_copied\":"
       << c.diagnostics.payloadBytesCopied << "},\n";
    os << "      \"skipped\": " << (c.skipped ? "true" : "false");
    if (c.skipped) {
        os << ",\n      \"skip_reason\": \"" << jsonEscape(c.skipReason)
           << "\",\n      \"peak_rss_kb\":" << c.processRssKb
           << ",\n      \"peak_hwm_kb\":" << c.processHwmKb << "\n    }";
        if (!last) os << ",";
        os << "\n";
        return;
    }
    os << ",\n      \"timing\": {\"keygen\":"; writeTimingJson(os, c.keygen);
    os << ",\"classify\":"; writeTimingJson(os, c.classify);
    os << ",\"sort\":"; writeTimingJson(os, c.sort);
    os << ",\"compact\":"; writeTimingJson(os, c.compact);
    os << ",\"reconstruct\":"; writeTimingJson(os, c.reconstruct);
    os << ",\"total_preparation\":"; writeTimingJson(os, c.total);
    os << "},\n";
    os << "      \"memory\": {\"input_descriptor_bytes\":"
       << c.inputDescriptorBytes
       << ",\"input_payload_bytes\":" << c.inputPayloadBytes
       << ",\"metric_reference_bytes\":" << c.metricReferenceBytes
       << ",\"pipeline_allocated_bytes\":" << c.pipelineAllocatedBytes
       << ",\"pipeline_used_bytes\":" << c.pipelineUsedBytes
       << ",\"total_case_allocated_bytes\":" << c.totalCaseAllocatedBytes
       << ",\"bytes_per_ray\":"; writeDouble(os, c.bytesPerRay);
    os << ",\"process_rss_kb\":" << c.processRssKb
       << ",\"process_peak_hwm_kb\":" << c.processHwmKb
       << ",\"buffers\":[";
    for (size_t i = 0; i < c.buffers.size(); ++i) {
        if (i) os << ",";
        os << "{\"name\":\"" << jsonEscape(c.buffers[i].name)
           << "\",\"allocated_bytes\":" << c.buffers[i].allocated
           << ",\"used_bytes\":" << c.buffers[i].used << "}";
    }
    os << "]},\n";
    os << "      \"logical_data_movement\": {\"keygen_read_bytes\":"
       << c.logical.keygenRead
       << ",\"keygen_write_bytes\":" << c.logical.keygenWrite
       << ",\"classify_read_bytes\":" << c.logical.classifyRead
       << ",\"classify_write_bytes\":" << c.logical.classifyWrite
       << ",\"sort_read_bytes\":" << c.logical.sortRead
       << ",\"sort_write_bytes\":" << c.logical.sortWrite
       << ",\"compact_read_bytes\":" << c.logical.compactRead
       << ",\"compact_write_bytes\":" << c.logical.compactWrite
       << ",\"reconstruct_read_bytes\":" << c.logical.reconstructRead
       << ",\"reconstruct_write_bytes\":" << c.logical.reconstructWrite
       << ",\"total_logical_bytes\":" << c.logical.total
       << ",\"radix_passes\":" << c.logical.radixPasses
       << ",\"radix_digit_bits\":" << c.logical.radixDigitBits
       << ",\"hypothetical_gpu_upload_bytes\":"
       << c.logical.hypotheticalGpuUploadBytes
       << ",\"note\":\"Logical CPU bytes and hypothetical upload size only; "
          "not GPU bandwidth/cache traffic. Comparison-sort internal moves "
          "are not instrumented.\"},\n";
    os << "      \"grouping_metrics\": ";
    writeGroupingJson(os, c.grouping);
    os << ",\n      \"validation\": {\"passed\":"
       << (c.validation.passed ? "true" : "false")
       << ",\"checks\":" << c.validation.checks
       << ",\"failure_count\":" << c.validation.failures.size()
       << ",\"active_count\":" << c.validation.activeCount
       << ",\"other_count\":" << c.validation.otherCount
       << ",\"state_counts\":{\"valid\":"
       << c.validation.stateCounts[0]
       << ",\"out_of_frame\":" << c.validation.stateCounts[1]
       << ",\"overflow\":" << c.validation.stateCounts[2]
       << ",\"invalid_frame\":" << c.validation.stateCounts[3]
       << ",\"invalid_input\":" << c.validation.stateCounts[4] << "}"
       << ",\"order_hash\":\"" << hex64(c.validation.orderHash) << "\""
       << ",\"mapping_hash\":\"" << hex64(c.validation.mappingHash) << "\""
       << ",\"result_hash\":\"" << hex64(c.validation.resultHash) << "\""
       << ",\"failures\":[";
    for (size_t i = 0; i < c.validation.failures.size() && i < 8u; ++i) {
        if (i) os << ",";
        os << "\"" << jsonEscape(c.validation.failures[i]) << "\"";
    }
    os << "]},\n";
    os << "      \"deterministic_repeats\": "
       << (c.deterministicRepeats ? "true" : "false")
       << ",\n      \"notes\": \"" << jsonEscape(c.notes) << "\"\n";
    os << "    }";
    if (!last) os << ",";
    os << "\n";
}

struct GateEvaluation {
    bool gateA = true;
    bool gateBPrimary = false;
    bool gateBSecondaryCoherent = false;
    bool gateBSecondaryDivergent = false;
    bool gateB = false;
    bool gateC = false;
    bool gateD = false;
    std::string recommendation;
    std::ostringstream details;
};

GateEvaluation evaluateGates(const std::vector<BenchmarkCaseResult>& cases,
                             const TestReport* correctness) {
    GateEvaluation g;
    g.gateA = correctness == nullptr || correctness->passed();
    for (const auto& c : cases)
        if (!c.skipped && !c.validation.passed) g.gateA = false;
    // Group baseline S0 by dataset name + ray count.
    auto findBase = [&cases](const std::string& name, uint32_t n)
        -> const BenchmarkCaseResult* {
        for (const auto& c : cases)
            if (!c.skipped && c.strategy.id == StrategyId::S0_Original &&
                c.dataset.name == name && c.rayCount == n)
                return &c;
        return nullptr;
    };
    auto bestReduction = [&](const std::string& dataset, bool secondary,
                             const char* metricName) -> double {
        double best = -1e9;
        for (const auto& c : cases) {
            if (c.skipped || c.strategy.id == StrategyId::S0_Original ||
                c.dataset.name != dataset)
                continue;
            const auto* base = findBase(c.dataset.name, c.rayCount);
            if (!base) continue;
            double baseVal = 0.0, curVal = 0.0;
            bool usePixel = false;
            if (std::string(metricName) == "primary_proxy") {
                baseVal = base->grouping.pixelManhattanMean;
                curVal = c.grouping.pixelManhattanMean;
                usePixel = true;
            } else if (std::string(metricName) == "origin_manhattan") {
                baseVal = base->grouping.originManhattanMean;
                curVal = c.grouping.originManhattanMean;
            } else if (std::string(metricName) == "synthetic_line") {
                baseVal = base->grouping.syntheticCacheLineSwitchFraction;
                curVal = c.grouping.syntheticCacheLineSwitchFraction;
            } else if (std::string(metricName) == "synthetic_page") {
                baseVal = base->grouping.syntheticPageSwitchFraction;
                curVal = c.grouping.syntheticPageSwitchFraction;
            }
            (void)secondary;
            (void)usePixel;
            if (baseVal <= 1e-12) continue;
            const double red = (baseVal - curVal) / baseVal;
            if (red > best) best = red;
        }
        return best;
    };
    auto hasDataset = [&cases](const std::string& name) {
        for (const auto& c : cases)
            if (!c.skipped && c.dataset.name == name) return true;
        return false;
    };
    if (hasDataset("primary_coherent_640x360") ||
        hasDataset("primary_coherent_960x540") ||
        hasDataset("primary_coherent_1280x720") ||
        hasDataset("primary_coherent_1920x1080")) {
        double best = -1e9;
        for (const char* n :
             {"primary_coherent_640x360", "primary_coherent_960x540",
              "primary_coherent_1280x720", "primary_coherent_1920x1080"}) {
            best = std::max(best, bestReduction(n, false, "primary_proxy"));
            best = std::max(best, bestReduction(n, false, "synthetic_page"));
        }
        g.gateBPrimary = best >= GateThresholds::kGroupingReduction;
        g.details << "primary grouping best fractional proxy reduction="
                  << best << " (threshold "
                  << GateThresholds::kGroupingReduction << ")\n";
    }
    if (hasDataset("secondary_coherent")) {
        double bestOrigin =
            bestReduction("secondary_coherent", true, "origin_manhattan");
        double bestLine =
            bestReduction("secondary_coherent", true, "synthetic_line");
        double bestPage =
            bestReduction("secondary_coherent", true, "synthetic_page");
        double best = std::max({bestOrigin, bestLine, bestPage});
        g.gateBSecondaryCoherent = best >= GateThresholds::kGroupingReduction;
        g.details << "secondary_coherent grouping best reduction: origin="
                  << bestOrigin << " synthetic_line=" << bestLine
                  << " synthetic_page=" << bestPage << "\n";
    }
    if (hasDataset("secondary_divergent")) {
        double bestOrigin =
            bestReduction("secondary_divergent", true, "origin_manhattan");
        double bestLine =
            bestReduction("secondary_divergent", true, "synthetic_line");
        double bestPage =
            bestReduction("secondary_divergent", true, "synthetic_page");
        double best = std::max({bestOrigin, bestLine, bestPage});
        g.gateBSecondaryDivergent = best >= GateThresholds::kGroupingReduction;
        g.details << "secondary_divergent grouping best reduction: origin="
                  << bestOrigin << " synthetic_line=" << bestLine
                  << " synthetic_page=" << bestPage << "\n";
    }
    g.gateB = g.gateBPrimary && (g.gateBSecondaryCoherent ||
                                 g.gateBSecondaryDivergent);
    // Gate C/D evaluate measured prep and memory across available cases.
    bool any1MWithin = false;
    bool any4MWithin = false;
    bool anyNonSortWithin = false;
    double best1MTotal = 1e30;
    double best1MNonSort = 1e30;
    double ratio4Mto1M = 0.0;
    for (const auto& c : cases) {
        if (c.skipped || c.strategy.id == StrategyId::S0_Original) continue;
        const double nonSort = c.keygen.median + c.classify.median +
                               c.compact.median + c.reconstruct.median;
        if (c.rayCount >= 900000u && c.rayCount <= 1100000u) {
            best1MTotal = std::min(best1MTotal, c.total.median);
            best1MNonSort = std::min(best1MNonSort, nonSort);
            if (c.total.median <= GateThresholds::kPrepMaxMs1M) {
                any1MWithin = true;
                if (nonSort <= GateThresholds::kNonSortPrepMaxMs1M)
                    anyNonSortWithin = true;
            }
        }
        if (c.rayCount >= 3900000u && c.rayCount <= 4100000u) {
            if (c.total.median <= GateThresholds::kPrepMaxMs4M)
                any4MWithin = true;
        }
    }
    // Find matching strategy/dataset 1M/4M ratio if present (mixed).
    for (const auto& c1 : cases) {
        if (c1.skipped || c1.dataset.name != "mixed" || c1.rayCount != 1000000u)
            continue;
        for (const auto& c4 : cases) {
            if (c4.skipped || c4.dataset.name != "mixed" ||
                c4.rayCount != 4000000u ||
                c4.strategy.name != c1.strategy.name)
                continue;
            if (c1.total.median > 0.0)
                ratio4Mto1M = std::max(ratio4Mto1M,
                                       c4.total.median / c1.total.median);
        }
    }
    g.gateC = any1MWithin && anyNonSortWithin && any4MWithin &&
              ratio4Mto1M <= GateThresholds::kPrepScalingRatio4Mto1M;
    g.details << "prep: best 1M total=" << best1MTotal
              << "ms (threshold " << GateThresholds::kPrepMaxMs1M
              << "), best 1M non-sort=" << best1MNonSort << "ms (threshold "
              << GateThresholds::kNonSortPrepMaxMs1M
              << "), 4M/1M total ratio max=" << ratio4Mto1M
              << " (threshold "
              << GateThresholds::kPrepScalingRatio4Mto1M << ")\n";
    double maxBpr = 0.0;
    uint64_t maxCaseN = 0;
    for (const auto& c : cases) {
        if (c.skipped || c.strategy.id == StrategyId::S0_Original) continue;
        if (c.rayCount >= 900000u) {
            maxBpr = std::max(maxBpr, c.bytesPerRay);
            maxCaseN = std::max<uint64_t>(maxCaseN, c.rayCount);
        }
    }
    g.gateD = maxBpr <= GateThresholds::kMaxBytesPerRay;
    g.details << "memory: max bytes/ray at >=1M rays=" << maxBpr
              << " (threshold " << GateThresholds::kMaxBytesPerRay
              << "), max_n=" << maxCaseN << "\n";
    if (!g.gateA) {
        g.recommendation = "BLOCKED_CORRECTNESS";
    } else if (g.gateB && g.gateC && g.gateD) {
        g.recommendation =
            "OPTION_1_ADVANCE_TO_SMALL_GPU_EXPERIMENT";
    } else if (g.gateB) {
        g.recommendation = "OPTION_2_REFINE_CPU_PROTOTYPE";
    } else {
        g.recommendation = "OPTION_3_NO_GO_FOR_GPU_BATCHING";
    }
    return g;
}

void writeGatesPreregistered(const std::filesystem::path& outDir) {
    std::error_code ec;
    std::filesystem::create_directories(outDir, ec);
    std::ofstream f(outDir / "gates-preregistered.txt");
    const auto ts = std::chrono::system_clock::to_time_t(
        std::chrono::system_clock::now());
    std::tm tm{};
    gmtime_r(&ts, &tm);
    char tsbuf[64];
    std::strftime(tsbuf, sizeof(tsbuf), "%Y-%m-%dT%H:%M:%SZ", &tm);
    f << "recorded_utc=" << tsbuf << "\n";
    f << "M2 pre-registered gates (fixed before full matrix; thresholds are "
         "algorithmic CPU feasibility criteria, NOT GPU performance claims)\n"
         "Gate A correctness: mandatory 100% pass of every validation check "
         "(bijection, payload preservation, quantization/key invariants, "
         "invalid-state handling, repeat determinism); zero failures required.\n"
         "Gate B grouping signal: at least 25% relative reduction vs S0 input "
         "order in at least one designated spatial proxy on primary coherent "
         "(pixel Manhattan or synthetic 96B record page-switch fraction; "
         "synthetic line-switch fraction is reported but degenerate when a "
         "96B record exceeds a 64B line), secondary coherent (origin "
         "Manhattan, synthetic line or page switch), and secondary divergent "
         "(same proxies), with no ray loss and validation PASS. Gate B overall "
         "requires primary coherent AND at least one secondary distribution "
         "to pass.\n"
         "Gate C preparation overhead: at least one non-S0 configuration at "
         "~1M rays (900k..1.1M) with median total preparation <= 250 ms and "
         "median non-sort preparation (keygen+classify+compact+reconstruct) "
         "<= 100 ms; at 4M rays (3.9M..4.1M) median total preparation <= "
         "1200 ms; 4M/1M median total preparation scaling ratio <= 5.0.\n"
         "Gate D memory: total allocated case working set (input descriptor + "
         "payload + metric reference + preallocated pipeline buffers) "
         "<= 512 bytes/ray at >= 1M rays for measured non-S0 strategies; "
         "safety budget default 1536 MiB, unsafe configurations skipped with "
         "explicit reason and peak RSS log instead of forced allocation.\n"
         "Gate E recommendation rule: Option 1 ADVANCE to a narrowly scoped "
         "small GPU experiment iff Gate A && Gate B (overall) && Gate C && "
         "Gate D; Option 2 REFINE CPU prototype iff Gate A and Gate B pass "
         "but Gate C or D fails; Option 3 NO-GO for GPU batching iff Gate A "
         "passes but Gate B fails; correctness failure is BLOCKED (never "
         "advance).\n";
}

std::string nowUtcApprox() {
    const auto t = std::chrono::system_clock::to_time_t(
        std::chrono::system_clock::now());
    std::tm tm{};
    gmtime_r(&t, &tm);
    std::ostringstream os;
    os << std::put_time(&tm, "%Y-%m-%dT%H:%M:%SZ");
    return os.str();
}

std::string readAffinityString() {
    cpu_set_t set;
    CPU_ZERO(&set);
    std::ostringstream os;
    if (sched_getaffinity(0, sizeof(set), &set) != 0) return "unknown";
    bool first = true;
    for (int i = 0; i < CPU_SETSIZE; ++i) {
        if (CPU_ISSET(i, &set)) {
            if (!first) os << ",";
            os << i;
            first = false;
        }
    }
    return os.str();
}

struct HostSnapshot {
    std::string timestamp;
    std::string governor;
    std::string frequencyKHz;
    std::string loadavg;
    std::string affinity;
    int effectiveCpu = -1;
};

HostSnapshot collectHostSnapshot() {
    HostSnapshot h;
    h.timestamp = nowUtcApprox();
    h.effectiveCpu = sched_getcpu();
    const int cpu = h.effectiveCpu >= 0 ? h.effectiveCpu : 0;
    const std::string base = "/sys/devices/system/cpu/cpu" +
                             std::to_string(cpu) + "/cpufreq/";
    h.governor = readFirstLine(base + "scaling_governor");
    if (h.governor.empty()) h.governor = "unknown";
    h.frequencyKHz = readFirstLine(base + "scaling_cur_freq");
    if (h.frequencyKHz.empty()) h.frequencyKHz = "unknown";
    h.loadavg = readFirstLine("/proc/loadavg");
    if (h.loadavg.empty()) h.loadavg = "unknown";
    h.affinity = readAffinityString();
    return h;
}

std::string hostSnapshotJson(const HostSnapshot& h) {
    std::ostringstream os;
    os << "{\"timestamp_utc\":\"" << jsonEscape(h.timestamp)
       << "\",\"governor\":\"" << jsonEscape(h.governor)
       << "\",\"frequency_khz\":\"" << jsonEscape(h.frequencyKHz)
       << "\",\"loadavg\":\"" << jsonEscape(h.loadavg)
       << "\",\"affinity\":\"" << jsonEscape(h.affinity)
       << "\",\"effective_cpu\":" << h.effectiveCpu << "}";
    return os.str();
}

int runBenchmark(const BenchmarkOptions& opts, TestReport* correctness) {
    std::error_code ec;
    const std::filesystem::path outDir(opts.outputDir);
    std::filesystem::create_directories(outDir, ec);
    if (ec) {
        std::cerr << "cannot create output directory " << outDir << "\n";
        return 1;
    }
    writeGatesPreregistered(outDir);
    const HostInfo host = collectHostInfo();
    const HostSnapshot hostStart = collectHostSnapshot();
    const uint64_t maxMemoryBytes = opts.maxMemoryMB * 1024ull * 1024ull;
    std::vector<DatasetRequest> requests;
    if (opts.mode == "smoke") requests = smokeDatasetRequests();
    else if (opts.mode == "representative")
        requests = representativeDatasetRequests();
    else if (opts.mode == "full")
        requests = fullDatasetRequests();
    else {
        std::cerr << "unknown benchmark mode " << opts.mode << "\n";
        return 2;
    }
    if (!opts.datasetFilter.empty()) {
        std::vector<DatasetRequest> filtered;
        for (const auto& req : requests) {
            for (const auto& f : opts.datasetFilter)
                if (req.name == f) { filtered.push_back(req); break; }
        }
        requests = filtered;
    }
    // Optional --rays override for non-grid datasets; deduplicate resulting
    // identical dataset name/count pairs.
    if (opts.raysOverride != 0) {
        for (auto& req : requests)
            if (req.name.rfind("primary_coherent_", 0) != 0)
                req.count = opts.raysOverride;
    }
    {
        std::vector<DatasetRequest> unique;
        for (const auto& req : requests) {
            bool exists = false;
            for (const auto& u : unique)
                if (u.name == req.name &&
                    requestRayCount(u, 0) == requestRayCount(req, 0)) {
                    exists = true;
                    break;
                }
            if (!exists) unique.push_back(req);
        }
        requests = std::move(unique);
    }

    std::ostringstream log;
    log << "Morton-coherent ray batching CPU feasibility benchmark ("
        << kBenchmarkVersion << ")\n";
    log << "baseline_commit=" << opts.baselineCommit << "\n";
    log << "source_revision=" << opts.sourceRevision << "\n";
    log << "protocol_tag=" << opts.protocolTag << "\n";
    log << "generator_version=" << kGeneratorVersion << "\n";
    log << "mode=" << opts.mode << " seed=" << opts.seed
        << " payload_bytes=" << opts.payloadBytes
        << " warmup=" << opts.warmup << " repeats=" << opts.repeats
        << " max_memory_mb=" << opts.maxMemoryMB
        << " classification_mode=" << classificationModeName(opts.classificationMode)
        << "\n";
    log << "host: cpu=" << host.cpuModel << " logical_cpus=" << host.logicalCpus
        << " governor=" << host.governor << " affinity=" << host.affinity
        << " kernel=" << host.kernel << " os=" << host.os << "\n";
    log << "host_start=" << hostSnapshotJson(hostStart) << "\n";
    log << "compiler=" << __VERSION__ << " build_flags=" << opts.buildFlags
        << " sizeof(BatchRay)=" << sizeof(BatchRay)
        << " sizeof(RayKey)=" << sizeof(RayKey)
        << " sizeof(MetricReference)=" << sizeof(MetricReference) << "\n";
    log << "NOTE: CPU-only algorithmic proxies; no GPU cache/L1/L2, traversal "
           "or frame-time claims.\n\n";
    std::cout << log.str();

    std::vector<BenchmarkCaseResult> cases;
    std::vector<std::pair<std::string, std::string>> skippedDatasets;
    int64_t rssKb = 0, hwmKb = 0;
    readProcStatus(rssKb, hwmKb);

    for (const DatasetRequest& req : requests) {
        const uint64_t requestedCount = requestRayCount(req, opts.raysOverride);
        const uint64_t estBytes = estimateWorkingBytesBeforeDataset(
            req, opts.raysOverride, opts.payloadBytes, maxMemoryBytes);
        if (estBytes > maxMemoryBytes) {
            std::string reason =
                "estimated working set " + std::to_string(estBytes) +
                " bytes exceeds max_memory_mb budget " +
                std::to_string(maxMemoryBytes) +
                " before dataset allocation; skipped";
            std::cout << "[skip dataset] " << req.name << " count="
                      << requestedCount << ": " << reason << "\n";
            log << "[skip dataset] " << req.name << " count="
                << requestedCount << ": " << reason << "\n";
            skippedDatasets.emplace_back(req.name + ":" +
                                             std::to_string(requestedCount),
                                         reason);
            continue;
        }
        const uint64_t dsSeed = opts.seed ^
                                (fnv1aUpdate(fnv1aInit(), req.name.data(),
                                             req.name.size()) *
                                 0x9e3779b97f4a7c15ull) ^
                                requestedCount;
        const uint64_t generationCount =
            req.name.rfind("primary_coherent_", 0) == 0 ? 0ull
                                                        : requestedCount;
        std::optional<Dataset> dsOpt =
            generateDatasetByName(req.name, dsSeed, generationCount);
        if (!dsOpt.has_value()) {
            std::cerr << "unknown or failed dataset " << req.name << "\n";
            return 1;
        }
        Dataset ds = std::move(*dsOpt);
        ds.info.seed = dsSeed;
        const size_t n = ds.rays.size();
        if (ds.info.rayCount != n) ds.info.rayCount = n;
        std::vector<uint8_t> payload = makePayload(ds, opts.payloadBytes);
        std::vector<MetricReference> metricRef = buildMetricReference(ds);
        std::vector<StrategyConfig> strategies =
            strategiesForDataset(req.name, opts.mode == "smoke",
                                 opts.mode == "full");
        for (StrategyConfig& s : strategies)
            s.classificationMode = opts.classificationMode;
        if (requestedCount >= 1000000ull ||
            (req.name.rfind("primary_coherent_1920x1080", 0) == 0)) {
            std::vector<StrategyConfig> core;
            for (const StrategyConfig& s : strategies)
                if (isCoreStrategy(s)) core.push_back(s);
            strategies = std::move(core);
        }
        if (opts.includeRadix16) {
            StrategyConfig base;
            base.bitsPerAxis = 10;
            base.frameMode = FrameMode::RootLocal;
            const bool isPrimary =
                req.name.rfind("primary_coherent", 0) == 0 ||
                req.name == "primary_dispersed";
            const bool isSecondary =
                req.name == "secondary_coherent" ||
                req.name == "secondary_divergent" ||
                req.name == "multi_root_prefix" || req.name == "mixed";
            auto addExtra = [&strategies, &opts](const StrategyConfig& extra) {
                for (const StrategyConfig& s : strategies)
                    if (s.name == extra.name) return;
                StrategyConfig e = extra;
                e.classificationMode = opts.classificationMode;
                strategies.push_back(e);
            };
            if (isPrimary || req.name == "mixed") {
                addExtra(makeS1Full(base, SortAlg::Radix11, "radix11"));
                addExtra(makeS1Full(base, SortAlg::Radix16, "radix16"));
                addExtra(makeS1Full(base, SortAlg::RadixAdaptive,
                                    "radix_adaptive"));
            }
            if (isSecondary || req.name == "mixed") {
                addExtra(makeS2(base, 10, FrameMode::RootLocal,
                                SortAlg::Radix11, nullptr));
                addExtra(makeS2(base, 10, FrameMode::RootLocal,
                                SortAlg::Radix16, nullptr));
                addExtra(makeS2(base, 10, FrameMode::RootLocal,
                                SortAlg::RadixAdaptive, nullptr));
            }
        }
        std::cout << "[dataset] " << ds.info.name << " rays=" << n
                  << " seed=" << dsSeed << " payload=" << opts.payloadBytes
                  << " classes primary=" << ds.info.classCounts[0]
                  << " shadow=" << ds.info.classCounts[1]
                  << " reflection=" << ds.info.classCounts[2]
                  << " refraction=" << ds.info.classCounts[3]
                  << " gi=" << ds.info.classCounts[4]
                  << " continuation=" << ds.info.classCounts[5] << "\n";
        log << "[dataset] " << ds.info.name << " rays=" << n
            << " seed=" << dsSeed << " payload=" << opts.payloadBytes
            << " classes primary=" << ds.info.classCounts[0]
            << " shadow=" << ds.info.classCounts[1]
            << " reflection=" << ds.info.classCounts[2]
            << " refraction=" << ds.info.classCounts[3]
            << " gi=" << ds.info.classCounts[4]
            << " continuation=" << ds.info.classCounts[5] << "\n";
        for (const StrategyConfig& cfg : strategies) {
            // Exact strategy memory safety check before allocating buffers.
            const uint64_t strategyEstimate =
                n * (sizeof(BatchRay) + static_cast<uint64_t>(opts.payloadBytes) * 2u +
                     sizeof(MetricReference) + sizeof(RayKey) + 58u) +
                16ull * 1024ull * 1024ull;
            if (strategyEstimate > maxMemoryBytes) {
                BenchmarkCaseResult skip;
                skip.dataset = ds.info;
                skip.strategy = cfg;
                skip.layout = makeKeyLayout(cfg);
                skip.keyBits = skip.layout.totalBits();
                skip.payloadStride = opts.payloadBytes;
                skip.rayCount = static_cast<uint32_t>(n);
                skip.warmup = opts.warmup;
                skip.repeats = opts.repeats;
                skip.skipped = true;
                skip.skipReason =
                    "estimated strategy working set " +
                    std::to_string(strategyEstimate) +
                    " bytes exceeds max_memory_mb budget " +
                    std::to_string(maxMemoryBytes) + "; skipped";
                readProcStatus(skip.processRssKb, skip.processHwmKb);
                cases.push_back(std::move(skip));
                std::cout << "  [skip] " << cfg.name << ": "
                          << cases.back().skipReason << "\n";
                continue;
            }
            PipelineBuffers p =
                makePipelineBuffers(ds, cfg, opts.payloadBytes, true);
            sizeLocalSortBuffers(ds, cfg, p);
            const auto inv = p.inventory();
            uint64_t pipeAlloc = 0, pipeUsed = 0;
            for (const auto& e : inv) {
                pipeAlloc += e.allocated;
                pipeUsed += e.used;
            }
            const uint64_t inputDesc = n * sizeof(BatchRay);
            const uint64_t inputPay = payload.size();
            const uint64_t metricBytes =
                metricRef.size() * sizeof(MetricReference);
            const uint64_t totalAlloc =
                inputDesc + inputPay + metricBytes + pipeAlloc;
            if (totalAlloc > maxMemoryBytes) {
                BenchmarkCaseResult skip;
                skip.dataset = ds.info;
                skip.strategy = cfg;
                skip.layout = p.layout;
                skip.keyBits = p.layout.totalBits();
                skip.payloadStride = opts.payloadBytes;
                skip.rayCount = static_cast<uint32_t>(n);
                skip.warmup = opts.warmup;
                skip.repeats = opts.repeats;
                skip.skipped = true;
                skip.totalCaseAllocatedBytes = totalAlloc;
                skip.skipReason =
                    "actual preallocated working set " +
                    std::to_string(totalAlloc) +
                    " bytes exceeds max_memory_mb budget; skipped";
                readProcStatus(skip.processRssKb, skip.processHwmKb);
                cases.push_back(std::move(skip));
                continue;
            }
            std::vector<double> sKey, sCls, sSort, sComp, sRec, sTot;
            sKey.reserve(opts.repeats);
            sCls.reserve(opts.repeats);
            sSort.reserve(opts.repeats);
            sComp.reserve(opts.repeats);
            sRec.reserve(opts.repeats);
            sTot.reserve(opts.repeats);
            std::vector<uint64_t> repeatOrderHashes;
            std::vector<uint64_t> repeatMappingHashes;
            for (uint32_t w = 0; w < opts.warmup; ++w) {
                (void)runOneIteration(ds, payload, opts.payloadBytes, cfg, p);
            }
            for (uint32_t rep = 0; rep < opts.repeats; ++rep) {
                const StageSampleMs s =
                    runOneIteration(ds, payload, opts.payloadBytes, cfg, p);
                sKey.push_back(s.keygen);
                sCls.push_back(s.classify);
                sSort.push_back(s.sort);
                sComp.push_back(s.compact);
                sRec.push_back(s.reconstruct);
                sTot.push_back(s.total);
                repeatOrderHashes.push_back(hashOrderIds(ds, p.permutation));
                repeatMappingHashes.push_back(hashMapping(p.permutation));
            }
            bool deterministic = true;
            for (size_t i = 1; i < repeatOrderHashes.size(); ++i)
                if (repeatOrderHashes[i] != repeatOrderHashes[0] ||
                    repeatMappingHashes[i] != repeatMappingHashes[0])
                    deterministic = false;
            ValidationResult validation =
                validatePipeline(ds, payload, opts.payloadBytes, cfg, p);
            deterministic = deterministic && validation.passed;
            GroupingMetrics metrics =
                computeGroupingMetrics(ds, metricRef, p.permutation);
            BenchmarkCaseResult result;
            result.dataset = ds.info;
            result.strategy = cfg;
            result.layout = p.layout;
            result.keyBits = p.layout.totalBits();
            result.payloadStride = opts.payloadBytes;
            result.rayCount = static_cast<uint32_t>(n);
            result.warmup = opts.warmup;
            result.repeats = opts.repeats;
            result.radixDigitBits = p.radixDigitBits;
            result.radixPassesConfigured = p.radixPassesConfigured;
            result.radixPassesExecuted = p.radixPassesExecuted;
            result.radixPassesSkipped = p.radixPassesSkipped;
            result.separateClassificationUsed = p.separateClassificationUsed;
            result.diagnostics =
                collectCaseDiagnostics(ds, cfg, opts.payloadBytes, p);
            result.keygen = summarizeSamples(sKey);
            result.classify = summarizeSamples(sCls);
            result.sort = summarizeSamples(sSort);
            result.compact = summarizeSamples(sComp);
            result.reconstruct = summarizeSamples(sRec);
            result.total = summarizeSamples(sTot);
            result.buffers = inv;
            result.inputDescriptorBytes = inputDesc;
            result.inputPayloadBytes = inputPay;
            result.metricReferenceBytes = metricBytes;
            result.pipelineAllocatedBytes = pipeAlloc;
            result.pipelineUsedBytes = pipeUsed;
            result.totalCaseAllocatedBytes = totalAlloc;
            result.bytesPerRay = n ? static_cast<double>(totalAlloc) /
                                        static_cast<double>(n)
                                  : 0.0;
            readProcStatus(result.processRssKb, result.processHwmKb);
            result.logical =
                estimateLogicalBytes(ds, cfg, &p, opts.payloadBytes);
            result.grouping = metrics;
            result.validation = validation;
            result.deterministicRepeats = deterministic;
            result.notes =
                "CPU-only measurements; synthetic grouping/record proxies are "
                "algorithmic, not GPU cache/traversal measurements.";
            const auto& t = result.total;
            std::ostringstream ls;
            ls << "  " << cfg.name << " [" << strategyIdName(cfg.id) << "/"
               << sortAlgName(cfg.sortAlg) << "] keybits=" << result.keyBits
               << " total_med_ms=" << t.median << " p95=" << t.p95
               << " keygen=" << result.keygen.median
               << " classify=" << result.classify.median
               << " sort=" << result.sort.median
               << " compact=" << result.compact.median
               << " recon=" << result.reconstruct.median
               << " bytes/ray=" << result.bytesPerRay
               << " fallback=" << result.diagnostics.keygenFallbackCount
               << " max_group=" << result.diagnostics.largestGroupSize
               << " valid=" << (validation.passed ? "PASS" : "FAIL")
               << " det=" << (deterministic ? "yes" : "no")
               << " order=" << hex64(validation.orderHash)
               << " origin_mh=" << metrics.originManhattanMean
               << " pixel_mh=" << metrics.pixelManhattanMean
               << " syn_line=" << metrics.syntheticCacheLineSwitchFraction
               << " syn_page=" << metrics.syntheticPageSwitchFraction
               << " cls_path="
               << (result.separateClassificationUsed ? "separate" : "fused");
            std::cout << ls.str() << "\n";
            log << ls.str() << "\n";
            if (!validation.passed) {
                for (const std::string& f : validation.failures)
                    std::cerr << "VALIDATION FAIL: " << f << "\n";
            }
            if (!deterministic)
                std::cerr << "DETERMINISM FAIL: " << cfg.name << "\n";
            cases.push_back(std::move(result));
            if (!validation.passed || !deterministic) {
                std::cerr << "benchmark validation/determinism failure; "
                             "aborting\n";
                return 1;
            }
        }
        log << "\n";
        std::cout << "\n";
    }
    GateEvaluation gates = evaluateGates(cases, correctness);
    log << "=== Gate assessment (pre-registered thresholds) ===\n";
    log << "Gate A correctness: " << (gates.gateA ? "PASS" : "FAIL") << "\n";
    log << "Gate B grouping signal: "
        << (gates.gateB ? "PASS" : "FAIL") << " (primary="
        << (gates.gateBPrimary ? "PASS" : "FAIL") << ", secondary_coherent="
        << (gates.gateBSecondaryCoherent ? "PASS" : "FAIL")
        << ", secondary_divergent="
        << (gates.gateBSecondaryDivergent ? "PASS" : "FAIL") << ")\n";
    log << gates.details.str();
    log << "Gate C preparation overhead: "
        << (gates.gateC ? "PASS" : "FAIL") << "\n";
    log << "Gate D memory: " << (gates.gateD ? "PASS" : "FAIL") << "\n";
    log << "Gate E recommendation: " << gates.recommendation << "\n";
    if (gates.gateA && gates.gateB && gates.gateC && gates.gateD)
        log << "RECOMMENDATION: OPTION 1 — advance to a narrowly scoped small "
               "GPU experiment (likely tile-local primary), only with proper "
               "GPU validation/counters; CPU results do not prove GPU wins.\n";
    else if (gates.gateA && gates.gateB)
        log << "RECOMMENDATION: OPTION 2 — refine CPU prototype before GPU "
               "work.\n";
    else if (gates.gateA)
        log << "RECOMMENDATION: OPTION 3 — no-go for GPU batching on this "
               "evidence.\n";
    else
        log << "RECOMMENDATION: BLOCKED — correctness failure must be fixed "
               "before any GPU decision.\n";
    log << "\n";
    std::cout << "=== Gate assessment ===\n"
              << "Gate A=" << (gates.gateA ? "PASS" : "FAIL")
              << " Gate B=" << (gates.gateB ? "PASS" : "FAIL")
              << " Gate C=" << (gates.gateC ? "PASS" : "FAIL")
              << " Gate D=" << (gates.gateD ? "PASS" : "FAIL")
              << " recommendation=" << gates.recommendation << "\n";

    const HostSnapshot hostEnd = collectHostSnapshot();
    log << "host_end=" << hostSnapshotJson(hostEnd) << "\n";

    // Write human log.
    {
        std::ofstream lg(outDir / "benchmark.log");
        lg << log.str();
    }
    // Write machine JSON.
    {
        std::ofstream js(outDir / "benchmark.json");
        if (!js) {
            std::cerr << "cannot write benchmark.json\n";
            return 1;
        }
        js << "{\n";
        js << "  \"schema_version\": \"" << kBenchmarkVersion << "\",\n";
        js << "  \"kind\": \"cpu_feasibility_benchmark\",\n";
        js << "  \"baseline_commit\": \"" << jsonEscape(opts.baselineCommit)
           << "\",\n";
        js << "  \"source_revision\": \""
           << jsonEscape(opts.sourceRevision) << "\",\n";
        js << "  \"benchmark_version\": \"" << kBenchmarkVersion << "\",\n";
        js << "  \"generator_version\": \"" << kGeneratorVersion << "\",\n";
        js << "  \"mode\": \"" << opts.mode << "\",\n";
        js << "  \"classification_mode\": \""
           << classificationModeName(opts.classificationMode) << "\",\n";
        js << "  \"seed\": " << opts.seed << ",\n";
        js << "  \"payload_bytes\": " << opts.payloadBytes << ",\n";
        js << "  \"warmup\": " << opts.warmup << ",\n";
        js << "  \"repeats\": " << opts.repeats << ",\n";
        js << "  \"max_memory_mb\": " << opts.maxMemoryMB << ",\n";
        js << "  \"timestamp_utc\": \"" << nowUtcApprox() << "\",\n";
        js << "  \"environment\": {\"cpu_model\":\"" << jsonEscape(host.cpuModel)
           << "\",\"logical_cpus\":" << host.logicalCpus
           << ",\"governor\":\"" << jsonEscape(host.governor)
           << "\",\"affinity\":\"" << jsonEscape(host.affinity)
           << "\",\"kernel\":\"" << jsonEscape(host.kernel)
           << "\",\"os\":\"" << jsonEscape(host.os)
           << "\",\"compiler\":\"" << jsonEscape(__VERSION__)
           << "\",\"build_flags\":\"" << jsonEscape(opts.buildFlags)
           << "\",\"sizeof_batch_ray\":" << sizeof(BatchRay)
           << ",\"sizeof_ray_key\":" << sizeof(RayKey)
           << ",\"sizeof_metric_reference\":" << sizeof(MetricReference)
           << ",\"timer\":\"std::chrono::steady_clock monotonic\""
           << ",\"concurrency\":\"single-threaded benchmark host; host may "
              "have background load\""
           << ",\"pin_cpu_requested\":" << opts.pinCpu
           << ",\"protocol_tag\":\"" << jsonEscape(opts.protocolTag)
           << "\",\"start\":" << hostSnapshotJson(hostStart)
           << ",\"end\":" << hostSnapshotJson(hostEnd)
           << "},\n";
        js << "  \"protocol\": {\"tag\":\"" << jsonEscape(opts.protocolTag)
           << "\",\"keygen_classification_fused\":true,"
              "\"dataset_prep_timed\":false,"
              "\"warmup_unmeasured\":true,\"measured_repeats\":"
           << opts.repeats
           << ",\"stage_boundaries\":\"separate steady_clock intervals per "
              "stage and outer total; grouping metrics and validation after "
              "timing\",\"interleaving\":\"per-strategy sequential warmup + "
              "repeats; pipeline buffers allocated one strategy at a time to "
              "bound peak memory; identical input dataset/payload across "
              "strategies\",\"no_gpu_claims\":true},\n";
        js << "  \"gates_preregistered\": {\"grouping_reduction\":"
           << GateThresholds::kGroupingReduction
           << ",\"prep_max_ms_1m\":" << GateThresholds::kPrepMaxMs1M
           << ",\"prep_max_ms_4m\":" << GateThresholds::kPrepMaxMs4M
           << ",\"prep_scaling_ratio_4m_to_1m\":"
           << GateThresholds::kPrepScalingRatio4Mto1M
           << ",\"non_sort_prep_max_ms_1m\":"
           << GateThresholds::kNonSortPrepMaxMs1M
           << ",\"max_bytes_per_ray\":"
           << GateThresholds::kMaxBytesPerRay
           << ",\"thresholds_recorded_before_matrix\":true},\n";
        js << "  \"skipped_datasets\": [";
        for (size_t i = 0; i < skippedDatasets.size(); ++i) {
            if (i) js << ",";
            js << "{\"dataset\":\"" << jsonEscape(skippedDatasets[i].first)
               << "\",\"reason\":\"" << jsonEscape(skippedDatasets[i].second)
               << "\"}";
        }
        js << "],\n";
        js << "  \"correctness\": {\"checks\":"
           << (correctness ? correctness->checks : 0)
           << ",\"failures\":"
           << (correctness ? correctness->failures.size() : 0)
           << ",\"passed\":"
           << ((correctness == nullptr || correctness->passed()) ? "true"
                                                                  : "false")
           << "},\n";
        js << "  \"cases\": [\n";
        for (size_t i = 0; i < cases.size(); ++i)
            writeCaseJson(js, cases[i], i + 1 == cases.size());
        js << "  ],\n";
        js << "  \"gate_evaluation\": {\"gate_a_correctness\":"
           << (gates.gateA ? "true" : "false")
           << ",\"gate_b_grouping\":"
           << (gates.gateB ? "true" : "false")
           << ",\"gate_b_primary\":"
           << (gates.gateBPrimary ? "true" : "false")
           << ",\"gate_b_secondary_coherent\":"
           << (gates.gateBSecondaryCoherent ? "true" : "false")
           << ",\"gate_b_secondary_divergent\":"
           << (gates.gateBSecondaryDivergent ? "true" : "false")
           << ",\"gate_c_preparation\":"
           << (gates.gateC ? "true" : "false")
           << ",\"gate_d_memory\":"
           << (gates.gateD ? "true" : "false")
           << ",\"recommendation\":\"" << gates.recommendation << "\"},\n";
        js << "  \"limitations\": [\"CPU-only feasibility evidence; no GPU "
              "cache/L1/L2, divergence, traversal or frame-time measurement\", "
              "\"Synthetic grouping/record-index proxies are algorithmic "
              "locality indicators only\", \"Synthetic datasets/analytic "
              "surface are representative offline descriptors, not a live "
              "renderer trace\", \"Single shared host; host load can perturb "
              "timings; repeated median/p95/IQR reported\"]\n";
        js << "}\n";
    }
    return gates.gateA ? 0 : 1;
}

int parseU64(const char* s, uint64_t& out) {
    if (s == nullptr || *s == '\0') return 0;
    char* end = nullptr;
    const unsigned long long v = std::strtoull(s, &end, 10);
    if (end == s || *end != '\0') return 0;
    out = static_cast<uint64_t>(v);
    return 1;
}

void printUsage() {
    std::cout
        << "Usage: morton_ray_batching_bench [--smoke|--representative|--full|"
           "--correctness] [--rays N] [--seed N] [--output DIR] "
           "[--payload-bytes 0|32|64|96] [--warmup N] [--repeats N] "
           "[--max-memory-mb N] [--datasets name1,name2] "
           "[--baseline-commit SHA] [--build-flags STR] "
           "[--source-revision REV] [--protocol-tag TAG] [--pin-cpu N] "
           "[--classification-mode auto|fused|separate] [--extras]\n";
}

} // namespace

int main(int argc, char** argv) {
    BenchmarkOptions opts;
    bool modeSet = false;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        auto needValue = [&]() -> const char* {
            if (i + 1 >= argc) {
                std::cerr << "missing value for " << arg << "\n";
                std::exit(2);
            }
            return argv[++i];
        };
        if (arg == "--smoke") {
            opts.mode = "smoke";
            modeSet = true;
        } else if (arg == "--full") {
            opts.mode = "full";
            modeSet = true;
        } else if (arg == "--representative") {
            opts.mode = "representative";
            modeSet = true;
        } else if (arg == "--correctness" || arg == "--correctness-only") {
            opts.mode = "correctness";
            modeSet = true;
        } else if (arg == "--rays") {
            uint64_t v = 0;
            if (!parseU64(needValue(), v) || v == 0) {
                std::cerr << "--rays requires positive integer\n";
                return 2;
            }
            opts.raysOverride = v;
        } else if (arg == "--seed") {
            uint64_t v = 0;
            if (!parseU64(needValue(), v)) {
                std::cerr << "--seed requires unsigned integer\n";
                return 2;
            }
            opts.seed = v;
        } else if (arg == "--output") {
            opts.outputDir = needValue();
        } else if (arg == "--payload-bytes") {
            uint64_t v = 0;
            if (!parseU64(needValue(), v) ||
                !(v == 0 || v == 32 || v == 64 || v == 96)) {
                std::cerr << "--payload-bytes must be 0, 32, 64 or 96\n";
                return 2;
            }
            opts.payloadBytes = static_cast<uint32_t>(v);
        } else if (arg == "--warmup") {
            uint64_t v = 0;
            if (!parseU64(needValue(), v)) return 2;
            opts.warmup = static_cast<uint32_t>(v);
        } else if (arg == "--repeats") {
            uint64_t v = 0;
            if (!parseU64(needValue(), v) || v == 0) return 2;
            opts.repeats = static_cast<uint32_t>(v);
        } else if (arg == "--max-memory-mb") {
            uint64_t v = 0;
            if (!parseU64(needValue(), v) || v == 0) return 2;
            opts.maxMemoryMB = v;
        } else if (arg == "--datasets") {
            std::string csv = needValue();
            std::istringstream is(csv);
            std::string item;
            while (std::getline(is, item, ','))
                if (!item.empty()) opts.datasetFilter.push_back(item);
        } else if (arg == "--baseline-commit") {
            opts.baselineCommit = needValue();
        } else if (arg == "--build-flags") {
            opts.buildFlags = needValue();
        } else if (arg == "--source-revision") {
            opts.sourceRevision = needValue();
        } else if (arg == "--protocol-tag") {
            opts.protocolTag = needValue();
        } else if (arg == "--pin-cpu") {
            uint64_t v = 0;
            if (!parseU64(needValue(), v) || v >= CPU_SETSIZE) {
                std::cerr << "--pin-cpu requires valid logical CPU\n";
                return 2;
            }
            opts.pinCpu = static_cast<int>(v);
        } else if (arg == "--classification-mode") {
            const std::string m = needValue();
            if (m == "auto") opts.classificationMode = ClassificationMode::Auto;
            else if (m == "fused") opts.classificationMode = ClassificationMode::Fused;
            else if (m == "separate") opts.classificationMode = ClassificationMode::Separate;
            else {
                std::cerr << "--classification-mode must be auto|fused|separate\n";
                return 2;
            }
        } else if (arg == "--extras" || arg == "--radix16") {
            opts.includeRadix16 = true;
        } else if (arg == "--help" || arg == "-h") {
            printUsage();
            return 0;
        } else {
            std::cerr << "unknown argument: " << arg << "\n";
            printUsage();
            return 2;
        }
    }
    if (!modeSet) opts.mode = "smoke";
    if (opts.pinCpu >= 0) {
        cpu_set_t set;
        CPU_ZERO(&set);
        CPU_SET(opts.pinCpu, &set);
        if (sched_setaffinity(0, sizeof(set), &set) != 0) {
            std::cerr << "sched_setaffinity failed for CPU " << opts.pinCpu
                      << "\n";
            return 2;
        }
    }
    std::error_code ec;
    const std::filesystem::path outDir(opts.outputDir);
    std::filesystem::create_directories(outDir, ec);
    if (ec) {
        std::cerr << "cannot create output directory " << outDir << "\n";
        return 1;
    }
    if (opts.mode == "correctness") {
        TestReport tr;
        testQuantizationAndKeys(tr);
        testSortingAndReconstruction(tr);
        std::cout << "morton_ray_batching correctness: " << tr.checks
                  << " checks, " << tr.failures.size() << " failures\n";
        std::ofstream log(outDir / "correctness.log");
        if (log) {
            log << "morton_ray_batching correctness\n";
            log << "checks=" << tr.checks
                << " failures=" << tr.failures.size() << "\n";
            for (const auto& f : tr.failures) log << "FAIL: " << f << "\n";
        }
        emitCorrectnessJson(outDir, tr);
        return tr.passed() ? 0 : 1;
    }
    // Run correctness suite as part of every benchmark invocation and write
    // its independent evidence file.
    TestReport tr;
    testQuantizationAndKeys(tr);
    testSortingAndReconstruction(tr);
    std::cout << "morton_ray_batching correctness: " << tr.checks
              << " checks, " << tr.failures.size() << " failures\n";
    {
        std::ofstream log(outDir / "correctness.log");
        if (log) {
            log << "morton_ray_batching correctness\n";
            log << "checks=" << tr.checks
                << " failures=" << tr.failures.size() << "\n";
            for (const auto& f : tr.failures) log << "FAIL: " << f << "\n";
        }
        emitCorrectnessJson(outDir, tr);
    }
    if (!tr.passed()) {
        std::cerr << "correctness suite failed; refusing benchmark\n";
        return 1;
    }
    return runBenchmark(opts, &tr);
}
