#include "LisbonRoads.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <limits>
#include <numeric>
#include <stdexcept>
#include <string_view>
#include <utility>

#include "../../scenes/LisbonGeoreference.hpp"

#include "../../math/geometry/BoundingBox.hpp"
#include "../../painters/brush/LandBrush.hpp"
#include "../../painters/textureCoordinates/TriplanarMappingPainter.hpp"
#include "../../sdf/operations/AddSignedDistanceOperation.hpp"
#include "../../sdf/operations/DeleteSignedDistanceOperation.hpp"
#include "../../space/Simplifier.hpp"

namespace {

// ---------------------------------------------------------------------------
// Minimal JSON reader (objects, arrays, strings, numbers, booleans, null).
// The GeoJSON is trusted repository data; this only needs to be robust enough
// to report malformed input instead of crashing.
// ---------------------------------------------------------------------------
struct JsonValue {
    enum class Type { Null, Bool, Number, String, Array, Object };

    Type type = Type::Null;
    bool boolean = false;
    double number = 0.0;
    std::string string;
    std::vector<JsonValue> array;
    std::vector<std::pair<std::string, JsonValue>> object;

    const JsonValue *find(std::string_view key) const {
        if (type != Type::Object) return nullptr;
        for (const auto &entry : object) {
            if (entry.first == key) return &entry.second;
        }
        return nullptr;
    }

    const std::string *asString() const {
        return type == Type::String ? &string : nullptr;
    }
};

class JsonReader {
public:
    explicit JsonReader(const std::string &text) : text_(text) {}

    JsonValue parse() {
        JsonValue value = parseValue();
        skipWhitespace();
        if (pos_ != text_.size())
            throw std::runtime_error("trailing characters at byte " +
                                     std::to_string(pos_));
        return value;
    }

private:
    const std::string &text_;
    size_t pos_ = 0;

    [[noreturn]] void fail(const char *message) {
        throw std::runtime_error(std::string(message) + " at byte " +
                                 std::to_string(pos_));
    }

    void skipWhitespace() {
        while (pos_ < text_.size()) {
            const unsigned char c = static_cast<unsigned char>(text_[pos_]);
            if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
                ++pos_;
            } else {
                break;
            }
        }
    }

    JsonValue parseValue() {
        skipWhitespace();
        if (pos_ >= text_.size()) fail("unexpected end of JSON");
        switch (text_[pos_]) {
        case '{': return parseObject();
        case '[': return parseArray();
        case '"': {
            JsonValue value;
            value.type = JsonValue::Type::String;
            value.string = parseString();
            return value;
        }
        case 't':
            expect("true");
            {
                JsonValue value;
                value.type = JsonValue::Type::Bool;
                value.boolean = true;
                return value;
            }
        case 'f':
            expect("false");
            {
                JsonValue value;
                value.type = JsonValue::Type::Bool;
                value.boolean = false;
                return value;
            }
        case 'n':
            expect("null");
            return JsonValue{};
        default:
            return parseNumber();
        }
    }

    JsonValue parseObject() {
        JsonValue value;
        value.type = JsonValue::Type::Object;
        ++pos_;  // '{'
        skipWhitespace();
        if (pos_ < text_.size() && text_[pos_] == '}') {
            ++pos_;
            return value;
        }
        for (;;) {
            skipWhitespace();
            if (pos_ >= text_.size() || text_[pos_] != '"')
                fail("expected object key");
            std::string key = parseString();
            skipWhitespace();
            if (pos_ >= text_.size() || text_[pos_] != ':')
                fail("expected ':'");
            ++pos_;
            value.object.emplace_back(std::move(key), parseValue());
            skipWhitespace();
            if (pos_ >= text_.size()) fail("unterminated object");
            if (text_[pos_] == ',') {
                ++pos_;
                continue;
            }
            if (text_[pos_] == '}') {
                ++pos_;
                return value;
            }
            fail("expected ',' or '}'");
        }
    }

    JsonValue parseArray() {
        JsonValue value;
        value.type = JsonValue::Type::Array;
        ++pos_;  // '['
        skipWhitespace();
        if (pos_ < text_.size() && text_[pos_] == ']') {
            ++pos_;
            return value;
        }
        for (;;) {
            value.array.push_back(parseValue());
            skipWhitespace();
            if (pos_ >= text_.size()) fail("unterminated array");
            if (text_[pos_] == ',') {
                ++pos_;
                continue;
            }
            if (text_[pos_] == ']') {
                ++pos_;
                return value;
            }
            fail("expected ',' or ']'");
        }
    }

    std::string parseString() {
        if (pos_ >= text_.size() || text_[pos_] != '"') fail("expected string");
        ++pos_;
        std::string out;
        while (pos_ < text_.size()) {
            const char c = text_[pos_++];
            if (c == '"') return out;
            if (c != '\\') {
                out.push_back(c);
                continue;
            }
            if (pos_ >= text_.size()) fail("unterminated escape");
            const char esc = text_[pos_++];
            switch (esc) {
            case '"': out.push_back('"'); break;
            case '\\': out.push_back('\\'); break;
            case '/': out.push_back('/'); break;
            case 'b': out.push_back('\b'); break;
            case 'f': out.push_back('\f'); break;
            case 'n': out.push_back('\n'); break;
            case 'r': out.push_back('\r'); break;
            case 't': out.push_back('\t'); break;
            case 'u': {
                unsigned codepoint = parseHex4();
                if (codepoint >= 0xD800 && codepoint <= 0xDBFF) {
                    if (pos_ + 1 >= text_.size() || text_[pos_] != '\\' ||
                        text_[pos_ + 1] != 'u')
                        fail("unpaired surrogate");
                    pos_ += 2;
                    const unsigned low = parseHex4();
                    if (low < 0xDC00 || low > 0xDFFF)
                        fail("invalid low surrogate");
                    codepoint = 0x10000 + ((codepoint - 0xD800) << 10) +
                                (low - 0xDC00);
                }
                appendUtf8(out, codepoint);
                break;
            }
            default: fail("invalid escape");
            }
        }
        fail("unterminated string");
    }

    unsigned parseHex4() {
        if (pos_ + 4 > text_.size()) fail("short unicode escape");
        unsigned value = 0;
        for (int i = 0; i < 4; ++i) {
            const char c = text_[pos_++];
            value <<= 4;
            if (c >= '0' && c <= '9') value |= static_cast<unsigned>(c - '0');
            else if (c >= 'a' && c <= 'f') value |= static_cast<unsigned>(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') value |= static_cast<unsigned>(c - 'A' + 10);
            else fail("invalid unicode escape");
        }
        return value;
    }

    static void appendUtf8(std::string &out, unsigned codepoint) {
        if (codepoint <= 0x7F) {
            out.push_back(static_cast<char>(codepoint));
        } else if (codepoint <= 0x7FF) {
            out.push_back(static_cast<char>(0xC0 | (codepoint >> 6)));
            out.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
        } else if (codepoint <= 0xFFFF) {
            out.push_back(static_cast<char>(0xE0 | (codepoint >> 12)));
            out.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
        } else {
            out.push_back(static_cast<char>(0xF0 | (codepoint >> 18)));
            out.push_back(static_cast<char>(0x80 | ((codepoint >> 12) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
        }
    }

    JsonValue parseNumber() {
        const char *begin = text_.c_str() + pos_;
        char *end = nullptr;
        const double value = std::strtod(begin, &end);
        if (end == begin) fail("invalid number");
        pos_ = static_cast<size_t>(end - text_.c_str());
        JsonValue out;
        out.type = JsonValue::Type::Number;
        out.number = value;
        return out;
    }

    void expect(const char *literal) {
        const size_t length = std::strlen(literal);
        if (text_.compare(pos_, length, literal) != 0)
            fail("invalid literal");
        pos_ += length;
    }
};

// ---------------------------------------------------------------------------
// WGS84 -> UTM 29N, matching scripts/fetch_lisbon_roads.py.
// ---------------------------------------------------------------------------
glm::dvec2 wgs84ToUtm29(double latitude, double longitude) {
    constexpr double a = 6378137.0;
    constexpr double f = 1.0 / 298.257223563;
    constexpr double k0 = 0.9996;
    constexpr double falseEasting = 500000.0;
    constexpr double zone = 29.0;
    const double e2 = f * (2.0 - f);
    const double ep2 = e2 / (1.0 - e2);

    const double phi = glm::radians(latitude);
    const double lam = glm::radians(longitude);
    const double lon0 = glm::radians((zone - 1.0) * 6.0 - 180.0 + 3.0);

    const double sinPhi = std::sin(phi);
    const double cosPhi = std::cos(phi);
    const double tanPhi = std::tan(phi);
    const double n = a / std::sqrt(1.0 - e2 * sinPhi * sinPhi);
    const double t = tanPhi * tanPhi;
    const double c = ep2 * cosPhi * cosPhi;
    const double aa = cosPhi * (lam - lon0);

    const double m = a * (
        (1.0 - e2 / 4.0 - 3.0 * e2 * e2 / 64.0 - 5.0 * e2 * e2 * e2 / 256.0) * phi
        - (3.0 * e2 / 8.0 + 3.0 * e2 * e2 / 32.0 +
           45.0 * e2 * e2 * e2 / 1024.0) * std::sin(2.0 * phi)
        + (15.0 * e2 * e2 / 256.0 + 45.0 * e2 * e2 * e2 / 1024.0) *
              std::sin(4.0 * phi)
        - (35.0 * e2 * e2 * e2 / 3072.0) * std::sin(6.0 * phi));

    const double easting = falseEasting + k0 * n * (
        aa + (1.0 - t + c) * aa * aa * aa / 6.0 +
        (5.0 - 18.0 * t + t * t + 72.0 * c - 58.0 * ep2) *
            aa * aa * aa * aa * aa / 120.0);
    const double northing = k0 * (m + n * tanPhi * (
        aa * aa / 2.0 +
        (5.0 - t + 9.0 * c + 4.0 * c * c) * aa * aa * aa * aa / 24.0 +
        (61.0 - 58.0 * t + t * t + 600.0 * c - 330.0 * ep2) *
            aa * aa * aa * aa * aa * aa / 720.0));
    return glm::dvec2(easting, northing);
}

// ---------------------------------------------------------------------------
// Swept-box road SDF with a BVH over the segments.
// ---------------------------------------------------------------------------
struct RoadSegment {
    glm::vec3 a{0.0f};
    glm::vec3 b{0.0f};
    float halfWidth = 10.0f;
};

struct BoxBounds {
    glm::vec3 min{0.0f};
    glm::vec3 max{0.0f};
};

float boxDistanceSquared(const BoxBounds &box, const glm::vec3 &p) {
    const glm::vec3 d = glm::max(glm::max(box.min - p, p - box.max),
                                 glm::vec3(0.0f));
    return glm::dot(d, d);
}

bool boxOverlapsCube(const BoxBounds &box, float halfSize, const glm::vec3 &center) {
    return box.min.x <= center.x + halfSize && box.max.x >= center.x - halfSize &&
           box.min.y <= center.y + halfSize && box.max.y >= center.y - halfSize &&
           box.min.z <= center.z + halfSize && box.max.z >= center.z - halfSize;
}

float signedBoxDistance(const RoadSegment &segment, float extraHalfWidth,
                        float lowOffset, float highOffset, const glm::vec3 &p) {
    const glm::vec3 d = segment.b - segment.a;
    const float lengthSq = d.x * d.x + d.z * d.z;
    float t = 0.0f;
    if (lengthSq > 1e-8f) {
        t = ((p.x - segment.a.x) * d.x + (p.z - segment.a.z) * d.z) / lengthSq;
        t = std::clamp(t, 0.0f, 1.0f);
    }
    const float topY = segment.a.y + t * (segment.b.y - segment.a.y);
    const float density = std::sqrt(lengthSq);
    glm::vec3 lateral(1.0f, 0.0f, 0.0f);
    if (density > 1e-6f) {
        lateral = glm::vec3(-d.z / density, 0.0f, d.x / density);
    }
    const glm::vec3 centre(segment.a.x + t * d.x, topY, segment.a.z + t * d.z);

    const float halfWidth = segment.halfWidth + extraHalfWidth;
    const float lateralDistance =
        std::abs(glm::dot(p - centre, lateral)) - halfWidth;
    const float vertical = p.y - topY;
    const float verticalDistance =
        std::max(lowOffset - vertical, vertical - highOffset);

    const glm::vec2 outside = glm::max(
        glm::vec2(lateralDistance, verticalDistance), glm::vec2(0.0f));
    const float outsideDistance = glm::length(outside);
    const float insideDistance =
        std::min(std::max(lateralDistance, verticalDistance), 0.0f);
    return outsideDistance + insideDistance;
}

class RoadNetworkField : public SignedDistanceFunction {
public:
    RoadNetworkField(std::vector<RoadSegment> segments, float extraHalfWidth,
                     float lowOffset, float highOffset)
        : segments_(std::move(segments)),
          extraHalfWidth_(extraHalfWidth),
          lowOffset_(lowOffset),
          highOffset_(highOffset) {
        bounds_.resize(segments_.size());
        for (size_t i = 0; i < segments_.size(); ++i) {
            const RoadSegment &segment = segments_[i];
            const float half = segment.halfWidth + extraHalfWidth_;
            const float top = std::max(segment.a.y, segment.b.y);
            const float bottom = std::min(segment.a.y, segment.b.y);
            BoxBounds &box = bounds_[i];
            box.min = glm::vec3(std::min(segment.a.x, segment.b.x) - half,
                                bottom + lowOffset_,
                                std::min(segment.a.z, segment.b.z) - half);
            box.max = glm::vec3(std::max(segment.a.x, segment.b.x) + half,
                                top + highOffset_,
                                std::max(segment.a.z, segment.b.z) + half);
        }

        order_.resize(segments_.size());
        std::iota(order_.begin(), order_.end(), 0u);
        nodes_.reserve(segments_.size() * 2 + 1);
        build(0, order_.size());

        glm::vec3 minimum(std::numeric_limits<float>::max());
        glm::vec3 maximum(std::numeric_limits<float>::lowest());
        for (const BoxBounds &box : bounds_) {
            minimum = glm::min(minimum, box.min);
            maximum = glm::max(maximum, box.max);
        }
        const glm::vec3 centre = (minimum + maximum) * 0.5f;
        m_center = centre;
        m_sphere = BoundingSphere(centre, glm::length(maximum - minimum) * 0.5f);
    }

    float distance(const glm::vec3 &p) const override {
        if (segments_.empty()) return std::numeric_limits<float>::max();
        float best = std::numeric_limits<float>::max();
        nearest(0, p, best);
        return best;
    }

    glm::vec3 getCenter() const override { return m_center; }

    // The caller fixed the octree root to the 65 km Lisbon cube. The field is
    // finite, but its own bound is not required to grow the root.
    bool isInfinite() const override { return true; }

    BoundingSphere getSphere(const Transformation &, float bias) const override {
        return BoundingSphere(m_sphere.center, m_sphere.radius + bias);
    }

    ContainmentType check(const BoundingCube &cube) const override {
        if (segments_.empty()) return ContainmentType::Disjoint;
        const float half = cube.getLengthX() * 0.5f;
        return overlaps(0, cubecenter(cube), half) ? ContainmentType::Intersects
                                                   : ContainmentType::Disjoint;
    }

    bool isContained(const BoundingCube &cube) const override {
        return cube.contains(m_sphere);
    }

private:
    struct Node {
        BoxBounds box;
        uint32_t begin = 0;
        uint32_t count = 0;
        int32_t left = -1;
        int32_t right = -1;
        bool leaf() const { return left < 0; }
    };

    static glm::vec3 cubecenter(const BoundingCube &cube) {
        return cube.getMin() + cube.getLength() * 0.5f;
    }

    int32_t build(uint32_t begin, uint32_t end) {
        const int32_t index = static_cast<int32_t>(nodes_.size());
        nodes_.push_back(Node{});

        BoxBounds bounds = bounds_[order_[begin]];
        glm::vec3 centre = (bounds.min + bounds.max) * 0.5f;
        for (uint32_t i = begin + 1; i < end; ++i) {
            const BoxBounds &other = bounds_[order_[i]];
            bounds.min = glm::min(bounds.min, other.min);
            bounds.max = glm::max(bounds.max, other.max);
            centre += (other.min + other.max) * 0.5f;
        }
        centre /= static_cast<float>(end - begin);

        Node &node = nodes_[index];
        node.box = bounds;
        node.begin = begin;
        node.count = end - begin;

        constexpr uint32_t kLeafSize = 8;
        if (node.count <= kLeafSize) return index;

        const glm::vec3 extent = bounds.max - bounds.min;
        const int axis = extent.x >= extent.y && extent.x >= extent.z
                             ? 0
                             : (extent.y >= extent.z ? 1 : 2);
        const uint32_t middle = begin + node.count / 2;
        std::nth_element(order_.begin() + begin, order_.begin() + middle,
                         order_.begin() + end,
                         [&](uint32_t lhs, uint32_t rhs) {
                             const glm::vec3 a = (bounds_[lhs].min + bounds_[lhs].max);
                             const glm::vec3 b = (bounds_[rhs].min + bounds_[rhs].max);
                             return a[axis] < b[axis];
                         });
        const int32_t left = build(begin, middle);
        const int32_t right = build(middle, end);
        // `nodes_` may reallocate inside the recursive calls.
        nodes_[index].left = left;
        nodes_[index].right = right;
        return index;
    }

    void nearest(int32_t index, const glm::vec3 &p, float &best) const {
        const Node &node = nodes_[index];
        const float bound = boxDistanceSquared(node.box, p);
        // When the point is already inside a segment box (best < 0), only a
        // node whose AABB still contains the point can hold a more negative
        // box; a node strictly outside the point has a positive signed
        // distance and cannot lower the minimum.
        if (best > 0.0f ? bound >= best * best : bound > 0.0f) return;

        if (node.leaf()) {
            for (uint32_t i = 0; i < node.count; ++i) {
                const RoadSegment &segment = segments_[order_[node.begin + i]];
                best = std::min(best, signedBoxDistance(
                                          segment, extraHalfWidth_, lowOffset_,
                                          highOffset_, p));
            }
            return;
        }

        const int32_t first = node.left;
        const int32_t second = node.right;
        const float firstBound = boxDistanceSquared(nodes_[first].box, p);
        const float secondBound = boxDistanceSquared(nodes_[second].box, p);
        if (firstBound <= secondBound) {
            nearest(first, p, best);
            nearest(second, p, best);
        } else {
            nearest(second, p, best);
            nearest(first, p, best);
        }
    }

    bool overlaps(int32_t index, const glm::vec3 &center, float half) const {
        const Node &node = nodes_[index];
        if (!boxOverlapsCube(node.box, half, center)) return false;
        if (node.leaf()) {
            for (uint32_t i = 0; i < node.count; ++i) {
                if (boxOverlapsCube(bounds_[order_[node.begin + i]], half,
                                    center))
                    return true;
            }
            return false;
        }
        return overlaps(node.left, center, half) ||
               overlaps(node.right, center, half);
    }

    std::vector<RoadSegment> segments_;
    std::vector<BoxBounds> bounds_;
    std::vector<uint32_t> order_;
    std::vector<Node> nodes_;
    float extraHalfWidth_ = 0.0f;
    float lowOffset_ = 0.0f;
    float highOffset_ = 0.0f;
};

// ---------------------------------------------------------------------------
// Stamping helpers
// ---------------------------------------------------------------------------
constexpr float kRoadSurfaceLift = 0.30f;   // crown / asphalt build-up
constexpr float kCutShoulder = 2.5f;        // extra cutter half-width
constexpr float kCutBottom = -1.0f;         // cutter floor below the surface
constexpr float kCutTop = 400.0f;           // enough to cut any Lisbon hill
constexpr float kFillDepth = 30.0f;         // embankment fill below the road
constexpr float kMinLandHeight = 0.5f;      // DEM water cells are <= 0 m
constexpr float kMinPointSpacing = 4.0f;

struct SegmentRun {
    std::vector<glm::vec3> points;
    float halfWidth = 10.0f;
};

}  // namespace

// ---------------------------------------------------------------------------
// LisbonRoads
// ---------------------------------------------------------------------------
const char *LisbonRoads::className(HighwayClass highwayClass) {
    switch (highwayClass) {
    case HighwayClass::Motorway: return "motorway";
    case HighwayClass::Trunk: return "trunk";
    case HighwayClass::Primary: return "primary";
    case HighwayClass::MotorwayLink: return "motorway_link";
    case HighwayClass::TrunkLink: return "trunk_link";
    case HighwayClass::PrimaryLink: return "primary_link";
    case HighwayClass::Count: break;
    }
    return "unknown";
}

float LisbonRoads::widthFor(HighwayClass highwayClass, int lanes) {
    float width = 20.0f;
    float laneWidth = 3.5f;
    float shoulders = 2.0f;
    switch (highwayClass) {
    case HighwayClass::Motorway:
        width = 28.0f;
        laneWidth = 3.6f;
        shoulders = 2.5f;
        break;
    case HighwayClass::Trunk:
        width = 24.0f;
        laneWidth = 3.5f;
        shoulders = 2.0f;
        break;
    case HighwayClass::Primary:
        width = 20.0f;
        laneWidth = 3.4f;
        shoulders = 1.5f;
        break;
    case HighwayClass::MotorwayLink:
        width = 12.0f;
        laneWidth = 3.3f;
        shoulders = 1.0f;
        break;
    case HighwayClass::TrunkLink:
        width = 11.0f;
        laneWidth = 3.3f;
        shoulders = 1.0f;
        break;
    case HighwayClass::PrimaryLink:
        width = 10.0f;
        laneWidth = 3.2f;
        shoulders = 0.8f;
        break;
    case HighwayClass::Count:
        break;
    }
    if (lanes > 0) {
        const float laneBased = static_cast<float>(lanes) * laneWidth +
                                2.0f * shoulders;
        width = std::max(width, laneBased);
    }
    return std::min(width, 44.0f);
}

std::string LisbonRoads::resolveDataPath(const std::string &relativePath) {
    const std::array<std::string, 3> candidates = {
        relativePath,
        "../" + relativePath,
        "../../" + relativePath,
    };
    for (const std::string &candidate : candidates) {
        std::ifstream probe(candidate, std::ios::binary);
        if (probe.good()) return candidate;
    }
    return relativePath;
}

bool LisbonRoads::load(const std::string &path, std::string &error) {
    ways_.clear();
    stats_ = Stats{};
    error.clear();

    std::ifstream file(path, std::ios::binary);
    if (!file) {
        error = "could not open " + path +
                " (run scripts/fetch_lisbon_roads.py; roads/ is staged to bin/)";
        return false;
    }
    std::string text((std::istreambuf_iterator<char>(file)),
                     std::istreambuf_iterator<char>());
    if (text.empty()) {
        error = path + " is empty";
        return false;
    }

    JsonValue root;
    try {
        root = JsonReader(text).parse();
    } catch (const std::exception &exception) {
        error = std::string("GeoJSON parse failed: ") + exception.what();
        return false;
    }

    const JsonValue *features = root.find("features");
    if (!features || features->type != JsonValue::Type::Array) {
        error = path + " has no GeoJSON features array";
        return false;
    }

    for (const JsonValue &feature : features->array) {
        const JsonValue *properties = feature.find("properties");
        const JsonValue *geometry = feature.find("geometry");
        if (!properties || !geometry) continue;
        const JsonValue *highwayValue = properties->find("highway");
        const std::string *highway =
            highwayValue ? highwayValue->asString() : nullptr;
        if (!highway) continue;

        HighwayClass highwayClass = HighwayClass::Count;
        if (*highway == "motorway") highwayClass = HighwayClass::Motorway;
        else if (*highway == "trunk") highwayClass = HighwayClass::Trunk;
        else if (*highway == "primary") highwayClass = HighwayClass::Primary;
        else if (*highway == "motorway_link") highwayClass = HighwayClass::MotorwayLink;
        else if (*highway == "trunk_link") highwayClass = HighwayClass::TrunkLink;
        else if (*highway == "primary_link") highwayClass = HighwayClass::PrimaryLink;
        if (highwayClass == HighwayClass::Count) continue;

        const JsonValue *coordinates = geometry->find("coordinates");
        if (!coordinates || coordinates->type != JsonValue::Type::Array)
            continue;

        Way way;
        way.highwayClass = highwayClass;

        if (const JsonValue *lanes = properties->find("lanes")) {
            if (const std::string *value = lanes->asString()) {
                char *end = nullptr;
                const long parsed = std::strtol(value->c_str(), &end, 10);
                if (end != value->c_str() && parsed > 0 && parsed < 100)
                    way.lanes = static_cast<int>(parsed);
            } else if (lanes->type == JsonValue::Type::Number) {
                way.lanes = static_cast<int>(lanes->number);
            }
        }
        if (const JsonValue *bridge = properties->find("bridge")) {
            if (const std::string *value = bridge->asString())
                way.bridge = *value != "no" && !value->empty();
        }
        if (const JsonValue *tunnel = properties->find("tunnel")) {
            if (const std::string *value = tunnel->asString())
                way.tunnel = *value != "no" && !value->empty();
        }

        way.lonLat.reserve(coordinates->array.size());
        for (const JsonValue &position : coordinates->array) {
            if (position.type != JsonValue::Type::Array ||
                position.array.size() < 2)
                continue;
            if (position.array[0].type != JsonValue::Type::Number ||
                position.array[1].type != JsonValue::Type::Number)
                continue;
            way.lonLat.emplace_back(position.array[0].number,
                                    position.array[1].number);
        }
        if (way.lonLat.size() < 2) continue;

        stats_.sourceWays += 1;
        stats_.sourcePoints += way.lonLat.size();
        stats_.sourceByClass[static_cast<size_t>(highwayClass)] += 1;
        ways_.push_back(std::move(way));
    }

    if (ways_.empty()) {
        error = path + " contains no motorway/trunk/primary ways";
        return false;
    }
    return true;
}

void LisbonRoads::stamp(Octree &octree,
                        const HeightSampler &heightAt,
                        Octree::OctreeNodeDataHandler &updateHandler,
                        Octree::OctreeNodeDataHandler &deleteHandler,
                        float tileSize) {
    if (ways_.empty() || !heightAt) return;
    if (const char *disabled = std::getenv("VULKAN_LISBON_ROADS")) {
        if (std::strcmp(disabled, "0") == 0) {
            std::cout << "\tLisbonRoads: disabled by VULKAN_LISBON_ROADS=0"
                      << std::endl;
            return;
        }
    }
    if (const char *overrideTile = std::getenv("VULKAN_LISBON_ROAD_TILE")) {
        const float value = static_cast<float>(std::atof(overrideTile));
        if (value >= 8.0f && value <= 128.0f) tileSize = value;
    }
    tileSize = std::max(tileSize, 8.0f);

    // Keep the source-side counters from load(); recompute the stamp side.
    Stats stats = stats_;
    stats.stampedWays = 0;
    stats.stampedByClass = {};
    stats.segments = 0;
    stats.skippedTunnels = 0;
    stats.skippedBridges = 0;
    stats.skippedWater = 0;
    stats.lengthKm = 0.0;
    stats.corridorAreaKm2 = 0.0;
    std::vector<RoadSegment> majorSegments;
    std::vector<RoadSegment> minorSegments;
    majorSegments.reserve(80'000);
    minorSegments.reserve(80'000);

    const auto appendRun = [&](std::vector<RoadSegment> &target,
                               std::vector<glm::vec3> &run, float halfWidth) {
        if (run.size() < 2) {
            run.clear();
            return;
        }
        // Drop points that are closer than the raster detail we can resolve;
        // they only bloat the BVH and the distance field.
        std::vector<glm::vec3> filtered;
        filtered.reserve(run.size());
        for (const glm::vec3 &point : run) {
            if (filtered.empty() ||
                glm::length(point - filtered.back()) >= kMinPointSpacing) {
                filtered.push_back(point);
            }
        }
        if (!filtered.empty() &&
            glm::length(run.back() - filtered.back()) > 0.0f) {
            filtered.back() = run.back();
        }

        // Smooth the DEM profile along the run so a 125 m raster cell does not
        // turn into a staircase, then lift the asphalt above the ground.
        const std::array<float, 5> kernel = {1.0f, 2.0f, 3.0f, 2.0f, 1.0f};
        std::vector<float> heights(filtered.size());
        for (size_t i = 0; i < filtered.size(); ++i) {
            float sum = 0.0f;
            float weight = 0.0f;
            for (int offset = -2; offset <= 2; ++offset) {
                const long sample = static_cast<long>(i) + offset;
                if (sample < 0 ||
                    sample >= static_cast<long>(filtered.size()))
                    continue;
                const float w = kernel[static_cast<size_t>(offset + 2)];
                sum += filtered[static_cast<size_t>(sample)].y * w;
                weight += w;
            }
            heights[i] = sum / weight + kRoadSurfaceLift;
        }
        for (size_t i = 0; i < filtered.size(); ++i)
            filtered[i].y = heights[i];

        for (size_t i = 1; i < filtered.size(); ++i) {
            const glm::vec3 a = filtered[i - 1];
            const glm::vec3 b = filtered[i];
            const float dx = b.x - a.x;
            const float dz = b.z - a.z;
            const float length = std::sqrt(dx * dx + dz * dz);
            if (length < 1.0f) continue;
            target.push_back(RoadSegment{a, b, halfWidth});
            stats.lengthKm += static_cast<double>(length) * 0.001;
            stats.corridorAreaKm2 +=
                static_cast<double>(length) * static_cast<double>(halfWidth * 2.0f) *
                1e-6;
        }
        run.clear();
    };

    for (const Way &way : ways_) {
        if (way.tunnel) {
            stats.skippedTunnels += 1;
            continue;
        }
        if (way.bridge) {
            // A DEM-following ribbon on a bridge would either sink into the
            // river or float through the valley. Bridge decks are left to
            // their landmark models / approach roads.
            stats.skippedBridges += 1;
            continue;
        }

        const float halfWidth =
            0.5f * widthFor(way.highwayClass, way.lanes);
        const bool major = way.highwayClass == HighwayClass::Motorway ||
                           way.highwayClass == HighwayClass::Trunk ||
                           way.highwayClass == HighwayClass::MotorwayLink ||
                           way.highwayClass == HighwayClass::TrunkLink;
        std::vector<RoadSegment> &target =
            major ? majorSegments : minorSegments;
        std::vector<glm::vec3> run;
        run.reserve(way.lonLat.size());
        bool stamped = false;

        for (const glm::dvec2 &lonLat : way.lonLat) {
            const glm::dvec2 utm =
                wgs84ToUtm29(lonLat.y, lonLat.x);
            const glm::vec3 world = lisbon::utmToWorld(
                utm.x, utm.y, 0.0f);
            if (std::abs(world.x) > lisbon::kExtentX + 100.0f ||
                std::abs(world.z) > lisbon::kExtentZ + 100.0f) {
                const size_t before = target.size();
                appendRun(target, run, halfWidth);
                stamped = stamped || target.size() != before;
                continue;
            }
            const float height = heightAt(world.x, world.z);
            if (!std::isfinite(height) || height < kMinLandHeight) {
                stats.skippedWater += 1;
                const size_t before = target.size();
                appendRun(target, run, halfWidth);
                stamped = stamped || target.size() != before;
                continue;
            }
            run.emplace_back(world.x, height, world.z);
        }
        const size_t before = target.size();
        appendRun(target, run, halfWidth);
        stamped = stamped || target.size() != before;
        if (stamped) {
            stats.stampedWays += 1;
            stats.stampedByClass[static_cast<size_t>(way.highwayClass)] += 1;
        }
    }

    stats.segments = majorSegments.size() + minorSegments.size();
    stats_ = stats;

    std::cout << "\tLisbonRoads: " << stats.stampedWays << " ways, "
              << stats.segments << " segments, " << stats.lengthKm
              << " km, corridor " << stats.corridorAreaKm2 << " km2"
              << " (skipped " << stats.skippedTunnels << " tunnels, "
              << stats.skippedBridges << " bridges)" << std::endl;
    for (size_t i = 0; i < kClassCount; ++i) {
        std::cout << "\tLisbonRoads:   " << className(static_cast<HighwayClass>(i))
                  << " " << stats.stampedByClass[i] << "/"
                  << stats.sourceByClass[i] << std::endl;
    }
    if (stats.segments == 0) return;

    const Simplifier simplifier(0.05f);
    const LandBrush landBrush;
    const TriplanarMappingPainter painter;

    const auto stampGroup = [&](const std::vector<RoadSegment> &segments,
                                float groupTileSize, const char *label) {
        if (segments.empty()) return;
        const auto apply = [&](const SignedDistanceOperation &operation,
                               const SignedDistanceFunction &function,
                               const BrushPainter &brush) {
            octree.apply(operation, function, brush, painter, groupTileSize,
                         simplifier, updateHandler, deleteHandler);
        };

        // 1. Cut: remove everything above the road surface inside the
        //    corridor (plus a small shoulder). The box reaches 400 m up,
        //    enough for any Lisbon hill; empty sky nodes are stopped by the
        //    Delete operation's preservesEmpty/INFINITY path, so this does
        //    not subdivide the air.
        const RoadNetworkField cutter(segments, kCutShoulder, kCutBottom,
                                      kCutTop);
        apply(DeleteSignedDistanceOperation(), cutter, landBrush);

        // 2. Fill: a 30 m embankment below the surface closes the cut and
        //    lifts the road where the DEM is lower.
        const RoadNetworkField fill(segments, 0.0f, -kFillDepth, 0.0f);
        apply(AddSignedDistanceOperation(), fill, landBrush);

        std::cout << "\tLisbonRoads: " << label << " " << segments.size()
                  << " segments at " << groupTileSize << " m" << std::endl;
    };

    float majorTile = tileSize;
    float minorTile = std::max(kMinorTileSize, tileSize);
    if (const char *overrideMinor = std::getenv("VULKAN_LISBON_ROAD_MINOR_TILE")) {
        const float value = static_cast<float>(std::atof(overrideMinor));
        if (value >= 8.0f && value <= 128.0f) minorTile = value;
    }
    stampGroup(majorSegments, majorTile, "major roads");
    stampGroup(minorSegments, minorTile, "minor roads");

    // TEMP probe (remove): cross-section of the octree field near the
    // isolated "Variante da Atalaia" primary sample used for visual checks.
    {
        const glm::vec3 wanted(12979.0f, 0.0f, -715.0f);
        const RoadSegment *nearest = nullptr;
        float bestDistance = std::numeric_limits<float>::max();
        for (const RoadSegment &segment : minorSegments) {
            const glm::vec3 mid = (segment.a + segment.b) * 0.5f;
            const float distance = std::hypot(mid.x - wanted.x, mid.z - wanted.z);
            if (distance < bestDistance) {
                bestDistance = distance;
                nearest = &segment;
            }
        }
        if (nearest != nullptr) {
            const glm::vec3 d = nearest->b - nearest->a;
            const float length = std::sqrt(d.x * d.x + d.z * d.z);
            const glm::vec3 perp(-d.z / length, 0.0f, d.x / length);
            const glm::vec3 mid = (nearest->a + nearest->b) * 0.5f;
            std::cout << "\tRoadCrossProbe center=(" << mid.x << ", " << mid.y
                      << ", " << mid.z << ") halfWidth=" << nearest->halfWidth
                      << " distanceToWanted=" << bestDistance << std::endl;
            for (float offset : {0.0f, 8.0f, 10.0f, 12.0f, 20.0f, 50.0f, 100.0f}) {
                const glm::vec3 surface = mid + perp * offset;
                std::cout << "\tRoadCrossProbe offset=" << offset
                          << " sdfSurface=" << octree.getSdfAt(surface)
                          << " sdfUp1=" << octree.getSdfAt(surface + glm::vec3(0, 1, 0))
                          << " sdfUp3=" << octree.getSdfAt(surface + glm::vec3(0, 3, 0))
                          << std::endl;
            }
        }
    }
}
