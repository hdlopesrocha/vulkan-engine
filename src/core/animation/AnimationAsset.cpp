#include "src/core/animation/AnimationAsset.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>

#include "src/core/animation/AnimationJson.hpp"
#include "src/core/io/JsonWriter.hpp"

namespace {
std::string lowerCopy(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return value;
}
bool isProceduralType(const std::string& type) {
    return type == "procedural" || type == "procedural_config" ||
           type == "procedural-config";
}
bool isForbiddenAssetType(const std::string& type) {
    const std::string t = lowerCopy(type);
    return t == "octree" || t == "octree_snapshot" || t == "octree-snapshot" ||
           t == "sdf_topology" || t == "gpu_buffer";
}
} // namespace

bool AnimationAsset::validateBasic(std::string* error) const {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    if (key.empty()) return fail("asset key is empty");
    if (type.empty()) return fail("asset type is empty: " + key);
    if (isForbiddenAssetType(type))
        return fail("generated octree/GPU state is not a portable asset: " + key);
    if (path.empty() && !isProceduralType(type))
        return fail("asset path is empty: " + key);
    return true;
}

bool AnimationAsset::validateAgainst(const std::string& baseDirectory,
                                     bool& missing, std::string& warning) const {
    missing = false;
    warning.clear();
    if (!validateBasic(&warning)) return false;
    if (isProceduralType(type) || path.empty()) return true;
    std::filesystem::path p(path);
    if (!p.is_absolute() && !baseDirectory.empty())
        p = std::filesystem::path(baseDirectory) / p;
    std::error_code ec;
    if (!std::filesystem::exists(p, ec) ||
        !std::filesystem::is_regular_file(p, ec)) {
        missing = true;
        warning = "asset missing: " + key + " (" + p.string() + ")";
        return !required;
    }
    if (!hash.empty() || size > 0) {
        std::ifstream in(p, std::ios::binary);
        if (!in) {
            missing = true;
            warning = "asset unreadable: " + key + " (" + p.string() + ")";
            return !required;
        }
        uint64_t computedHash = 1469598103934665603ull;
        uint64_t computedSize = 0;
        char buffer[8192];
        while (in) {
            in.read(buffer, sizeof(buffer));
            const std::streamsize got = in.gcount();
            for (std::streamsize i = 0; i < got; ++i) {
                computedHash ^= static_cast<unsigned char>(buffer[i]);
                computedHash *= 1099511628211ull;
            }
            computedSize += static_cast<uint64_t>(got);
        }
        std::ostringstream hex;
        hex << std::hex << std::setw(16) << std::setfill('0') << computedHash;
        if (size > 0 && computedSize != size) {
            warning = "asset size mismatch: " + key + " (expected " +
                      std::to_string(size) + ", got " + std::to_string(computedSize) + ")";
            return false;
        }
        if (!hash.empty() && lowerCopy(hash) != hex.str()) {
            warning = "asset hash mismatch: " + key + " (expected " + hash +
                      ", got " + hex.str() + ")";
            return false;
        }
    }
    return true;
}

void AnimationAsset::writeJson(JsonWriter& w) const {
    w.beginObject();
    w.key("key"); w.string(key);
    w.key("type"); w.string(type);
    w.key("path"); w.string(path);
    w.key("hash"); w.string(hash);
    w.key("size"); w.integer(static_cast<long long>(size));
    w.key("required"); w.boolean(required);
    w.endObject();
}

bool AnimationAsset::readJson(const geojson::Value& node, AnimationAsset& out,
                              std::string* error) {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    if (!node.isObject()) return fail("asset entry must be an object");
    AnimationAsset a;
    if (!animationJsonReadString(node, "key", a.key) ||
        !animationJsonReadString(node, "type", a.type))
        return fail("asset entry requires string key and type");
    animationJsonReadString(node, "path", a.path);
    animationJsonReadString(node, "hash", a.hash);
    animationJsonReadBool(node, "required", a.required);
    if (const auto* v = animationJsonMember(node, "size")) {
        if (animationJsonIsFiniteNumber(*v) && v->number >= 0.0)
            a.size = static_cast<uint64_t>(v->number);
        else if (v->type == geojson::Value::Type::String) {
            try { a.size = std::stoull(v->string); }
            catch (...) { return fail("asset size invalid"); }
        } else return fail("asset size invalid");
    }
    std::string basic;
    if (!a.validateBasic(&basic)) return fail(basic);
    out = std::move(a);
    return true;
}
