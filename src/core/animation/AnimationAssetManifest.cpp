#include "src/core/animation/AnimationAssetManifest.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>

#include "src/core/animation/AnimationJson.hpp"
#include "src/core/io/JsonWriter.hpp"

namespace {
bool proceduralType(const std::string& type) {
    return type == "procedural" || type == "procedural_config" ||
           type == "procedural-config";
}
uint64_t mix(uint64_t h, const void* data, size_t n) {
    const auto* p = static_cast<const unsigned char*>(data);
    for (size_t i = 0; i < n; ++i) { h ^= p[i]; h *= 1099511628211ull; }
    return h;
}
uint64_t mixStr(uint64_t h, const std::string& s) {
    h = mix(h, s.data(), s.size());
    const unsigned char sep = 0xffu;
    return mix(h, &sep, 1u);
}
std::string safeSegment(const std::string& input) {
    std::string out;
    for (unsigned char c : input) {
        if (std::isalnum(c) || c == '-' || c == '_' || c == '.') out.push_back(static_cast<char>(c));
        else out.push_back('_');
    }
    while (!out.empty() && (out.front() == '.' || out.front() == '/')) out.erase(out.begin());
    return out.empty() ? "asset" : out;
}
} // namespace

AnimationAsset* AnimationAssetManifest::find(const std::string& key) {
    for (AnimationAsset& a : assets) if (a.key == key) return &a;
    return nullptr;
}

const AnimationAsset* AnimationAssetManifest::find(const std::string& key) const {
    for (const AnimationAsset& a : assets) if (a.key == key) return &a;
    return nullptr;
}

AnimationAsset& AnimationAssetManifest::ensure(const std::string& key,
                                               const std::string& type,
                                               const std::string& path) {
    if (AnimationAsset* existing = find(key)) {
        existing->type = type;
        existing->path = path;
        return *existing;
    }
    AnimationAsset asset;
    asset.key = key;
    asset.type = type;
    asset.path = path;
    assets.push_back(std::move(asset));
    return assets.back();
}

bool AnimationAssetManifest::remove(const std::string& key) {
    for (auto it = assets.begin(); it != assets.end(); ++it) {
        if (it->key == key) { assets.erase(it); return true; }
    }
    return false;
}

void AnimationAssetManifest::normalize() {
    std::stable_sort(assets.begin(), assets.end(),
                     [](const AnimationAsset& a, const AnimationAsset& b) {
                         if (a.key != b.key) return a.key < b.key;
                         return a.path < b.path;
                     });
    // Drop exact duplicate keys deterministically (keep first sorted).
    std::vector<AnimationAsset> unique;
    for (AnimationAsset& a : assets) {
        if (!unique.empty() && unique.back().key == a.key) continue;
        unique.push_back(std::move(a));
    }
    assets = std::move(unique);
}

bool AnimationAssetManifest::validateEntries(std::string* error) const {
    for (const AnimationAsset& a : assets) {
        if (!a.validateBasic(error)) return false;
    }
    return true;
}

bool AnimationAssetManifest::validate(const std::string& baseDirectory,
                                      std::string* error,
                                      std::vector<std::string>* warnings) const {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    for (const AnimationAsset& a : assets) {
        bool missing = false;
        std::string warning;
        const std::string basicCheck = a.key;
        if (basicCheck.empty()) return fail("asset key is empty");
        if (!a.validateAgainst(baseDirectory, missing, warning)) {
            if (missing && !a.required) {
                if (warnings) warnings->push_back(warning);
                continue;
            }
            return fail(warning.empty() ? ("invalid asset: " + a.key) : warning);
        }
        if (missing && warnings) warnings->push_back(warning);
    }
    return true;
}

bool AnimationAssetManifest::copyPortable(const std::string& sourceBaseDirectory,
                                          const std::string& packageAssetDir,
                                          AnimationAssetManifest& out,
                                          std::string* error) const {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    namespace fs = std::filesystem;
    out.assets.clear();
    for (const AnimationAsset& a : assets) {
        std::string basic;
        if (!a.validateBasic(&basic)) return fail(basic);
        AnimationAsset copy = a;
        if (!proceduralType(a.type) && !a.path.empty()) {
            fs::path source(a.path);
            if (!source.is_absolute() && !sourceBaseDirectory.empty())
                source = fs::path(sourceBaseDirectory) / source;
            std::error_code ec;
            if (!fs::exists(source, ec) || !fs::is_regular_file(source, ec)) {
                if (a.required) return fail("required asset missing: " + a.key + " (" + source.string() + ")");
                out.assets.push_back(std::move(copy));
                continue;
            }
            const std::string targetDirectory = safeSegment(a.key);
            const std::string filename = safeSegment(source.filename().string());
            const fs::path target = fs::path(packageAssetDir) / targetDirectory / filename;
            fs::create_directories(target.parent_path(), ec);
            if (ec) return fail("cannot create asset directory: " + ec.message());
            fs::copy_file(source, target, fs::copy_options::overwrite_existing, ec);
            if (ec) return fail("failed copying asset " + a.key + ": " + ec.message());
            copy.path = "assets/" + targetDirectory + "/" + filename;
        }
        out.assets.push_back(std::move(copy));
    }
    out.normalize();
    return true;
}

uint64_t AnimationAssetManifest::contentHash() const {
    uint64_t h = 1469598103934665603ull;
    for (const AnimationAsset& a : assets) {
        h = mixStr(h, a.key);
        h = mixStr(h, a.type);
        h = mixStr(h, a.path);
        h = mixStr(h, a.hash);
        h = mix(h, &a.size, sizeof(a.size));
        const uint8_t req = a.required ? 1u : 0u;
        h = mix(h, &req, 1u);
    }
    return h;
}

void AnimationAssetManifest::writeJson(JsonWriter& w) const {
    w.beginArray();
    for (const AnimationAsset& a : assets) a.writeJson(w);
    w.endArray();
}

bool AnimationAssetManifest::readJson(const geojson::Value& node,
                                      AnimationAssetManifest& out,
                                      std::string* error) {
    if (node.type == geojson::Value::Type::Null) { out.assets.clear(); return true; }
    if (!node.isArray()) {
        if (error) *error = "assets must be an array";
        return false;
    }
    AnimationAssetManifest manifest;
    for (const geojson::Value& item : node.array) {
        AnimationAsset a;
        if (!AnimationAsset::readJson(item, a, error)) return false;
        if (manifest.find(a.key)) {
            if (error) *error = "duplicate asset key: " + a.key;
            return false;
        }
        manifest.assets.push_back(std::move(a));
    }
    out = std::move(manifest);
    return true;
}
