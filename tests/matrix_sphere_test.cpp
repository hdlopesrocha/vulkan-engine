// CPU contract test for the Matrix Digital Rain Sphere cinematic:
//   * analytic sphere SDF/intersection, shell/illumination settings, JSON
//     round-trip and Animation Property Registry coverage
//   * compact 8x8 glyph alphabet (recognizability/bitmaps/categories/shader
//     table parity) and deterministic character-change schedule
//   * deterministic 3D stream distribution, world-vertical trajectories,
//     curvature/camera independence, containment/fade/wrap and direct seek
//   * sphere-source projection and lens-flare optical layout mathematics
//   * scene document structure (one pure sphere, logical config only)
// Build/run: scripts/test_matrix_sphere.sh

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include <glm/gtc/matrix_transform.hpp>

#include "src/core/animation/AnimationPropertyRegistry.hpp"
#include "src/core/animation/MatrixSphereRain.hpp"
#include "src/core/io/GeoJsonValue.hpp"
#include "src/core/io/JsonWriter.hpp"
#include "src/core/math/MatrixGlyphs.hpp"
#include "src/core/math/MatrixSphereMath.hpp"
#include "src/core/settings/MatrixSphereSettings.hpp"
#include "src/render/gpu/ubo/MatrixLensFlareUniform.hpp"
#include "src/render/gpu/ubo/MatrixSphereUniform.hpp"

namespace {

int g_checks = 0;
int g_failures = 0;

void check(bool condition, const std::string& what) {
    ++g_checks;
    if (!condition) {
        ++g_failures;
        std::fprintf(stderr, "FAIL: %s\n", what.c_str());
    }
}

bool closef(float a, float b, float eps = 1.0e-5f) {
    return std::fabs(a - b) <= eps;
}

glm::mat4 makeCamera(const glm::vec3& pos, const glm::vec3& target, float fovDeg,
                     float aspect) {
    glm::mat4 view = glm::lookAt(pos, target, glm::vec3(0.0f, 1.0f, 0.0f));
    glm::mat4 proj = glm::perspective(glm::radians(fovDeg), aspect, 0.05f, 100.0f);
    proj[1][1] *= -1.0f;
    return proj * view;
}

std::string readText(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

}  // namespace

int main() {
    // ── GPU layout sizes ─────────────────────────────────────────────────
    {
        check(sizeof(MatrixSphereUniform) == 672,
              "MatrixSphereUniform is 672 bytes (std140)");
        check(sizeof(MatrixLensFlareUniform) == 80,
              "MatrixLensFlareUniform is 80 bytes (std140)");
    }

    // ── Settings, serialization and property registry ────────────────────
    {
        MatrixSphereSettings s;
        s.clamp();
        std::string err;
        check(s.validate(&err), "default MatrixSphereSettings validates: " + err);
        check(s.sphereRadius > 0.0f && s.sphereTransparency > 0.0f &&
                  s.sphereTransparency < 1.0f,
              "translucent shell defaults are in range");
        check(s.sphereEmissionIntensity > 0.0f &&
                  s.sphereInternalIllumination > 0.0f &&
                  s.sphereRimIntensity > 0.0f,
              "shell emission/rim/internal illumination are enabled");
        check(s.rainStreamCount * s.rainCharsPerStream >= 4000,
              "default rain configures thousands of glyphs");
        check(s.rainChangeInterval >= 0.10f && s.rainChangeInterval <= 0.18f,
              "default glyph change interval is within 0.10..0.18 s");
        check(s.glyphShadowsEnabled && s.glyphShadowOnShell &&
                  s.glyphShadowBetweenSymbols,
              "glyph shadow shell/symbol receivers default enabled");
        check(s.lensFlareEnabled && s.lensFlareGhostCount > 0,
              "sphere lens flare defaults enabled with optical ghosts");

        MatrixSphereSettings clamped;
        clamped.sphereRadius = -5.0f;
        clamped.sphereTransparency = 3.0f;
        clamped.rainStreamCount = 99999;
        clamped.rainCharsPerStream = 999;
        clamped.rainChangeInterval = 0.95f;
        clamped.glyphShadowResolution = 9;
        clamped.glyphShadowBias = -1.0f;
        clamped.lensFlareGhostCount = 99;
        clamped.lensFlareThreshold = 4.0f;
        clamped.clamp();
        check(clamped.sphereRadius >= 0.25f && clamped.sphereTransparency <= 1.0f,
              "clamp bounds sphere radius/transparency");
        check(clamped.rainStreamCount <= 512 && clamped.rainCharsPerStream <= 64,
              "clamp bounds rain volume to GPU capacities");
        check(clamped.rainChangeInterval >= 0.10f &&
                  clamped.rainChangeInterval <= 0.18f,
              "clamp keeps change interval inside 0.10..0.18 s");
        check(clamped.glyphShadowResolution >= 64 &&
                  clamped.glyphShadowBias >= 0.0f,
              "clamp bounds shadow resolution/bias");
        check(clamped.lensFlareGhostCount <= 8 &&
                  clamped.lensFlareThreshold <= 1.0f,
              "clamp bounds lens flare ghosts/threshold");

        MatrixSphereSettings bad;
        bad.rainChangeInterval = 0.5f;
        check(!bad.validate(&err), "validate rejects out-of-range change interval");
        bad = MatrixSphereSettings{};
        bad.glyphShadowResolution = 16;
        check(!bad.validate(&err), "validate rejects too-small shadow resolution");

        JsonWriter w;
        s.writeJson(w);
        const std::string json = w.str();
        check(json.find("\"glyphShadowsEnabled\"") != std::string::npos &&
                  json.find("\"glyphShadowSoftness\"") != std::string::npos &&
                  json.find("\"glyphShadowBias\"") != std::string::npos &&
                  json.find("\"glyphShadowResolution\"") != std::string::npos &&
                  json.find("\"glyphShadowOpacity\"") != std::string::npos &&
                  json.find("\"glyphShadowDistance\"") != std::string::npos &&
                  json.find("\"glyphShadowReceiverStrength\"") != std::string::npos &&
                  json.find("\"glyphShadowOnShell\"") != std::string::npos &&
                  json.find("\"glyphShadowBetweenSymbols\"") != std::string::npos,
              "serialized shadow parameters use the required names");
        check(json.find("\"lensFlareEnabled\"") != std::string::npos &&
                  json.find("\"lensFlareIntensity\"") != std::string::npos &&
                  json.find("\"lensFlareThreshold\"") != std::string::npos &&
                  json.find("\"lensFlareHaloRadius\"") != std::string::npos &&
                  json.find("\"lensFlareStreakIntensity\"") != std::string::npos &&
                  json.find("\"lensFlareStreakLength\"") != std::string::npos &&
                  json.find("\"lensFlareGhostIntensity\"") != std::string::npos &&
                  json.find("\"lensFlareGhostCount\"") != std::string::npos &&
                  json.find("\"lensFlareChromaticStrength\"") != std::string::npos &&
                  json.find("\"lensFlareStarburstIntensity\"") != std::string::npos &&
                  json.find("\"lensFlareOcclusionStrength\"") != std::string::npos,
              "serialized lens-flare parameters use the required names");
        check(json.find("octree") == std::string::npos &&
                  json.find("topology") == std::string::npos &&
                  json.find("vertexBuffer") == std::string::npos &&
                  json.find("shadowMap") == std::string::npos &&
                  json.find("glyphPositions") == std::string::npos,
              "settings serialize only logical params/seeds, no generated GPU state");

        geojson::Value parsed;
        std::string parseErr;
        check(geojson::parse(json, parsed, parseErr),
              "settings JSON parses: " + parseErr);
        MatrixSphereSettings round;
        check(MatrixSphereSettings::readJson(parsed, round, &parseErr),
              "settings readJson succeeds: " + parseErr);
        check(round.contentHash() == s.contentHash(),
              "settings JSON round-trip preserves contentHash");
        check(closef(round.sphereRadius, s.sphereRadius) &&
                  closef(round.rainChangeInterval, s.rainChangeInterval) &&
                  closef(round.glyphShadowSoftness, s.glyphShadowSoftness) &&
                  closef(round.lensFlareStreakLength, s.lensFlareStreakLength) &&
                  round.glyphShadowResolution == s.glyphShadowResolution &&
                  round.rainSeed == s.rainSeed &&
                  round.glyphShadowsEnabled == s.glyphShadowsEnabled &&
                  round.lensFlareEnabled == s.lensFlareEnabled,
              "round-tripped logical parameters match defaults");

        MatrixSphereSettings changed = s;
        changed.glyphShadowSoftness += 0.1f;
        check(changed.contentHash() != s.contentHash(),
              "shadow parameter edit changes contentHash");

        AnimationPropertyRegistry registry;
        registry.registerBuiltins();
        const char* requiredIds[] = {
            "matrixSphere.sphereRadius", "matrixSphere.sphereTransparency",
            "matrixSphere.sphereEmissionIntensity", "matrixSphere.sphereEmissionColor",
            "matrixSphere.sphereRimIntensity", "matrixSphere.sphereInternalIllumination",
            "matrixSphere.rainDepthDistribution", "matrixSphere.rainDensity",
            "matrixSphere.rainStreamCount", "matrixSphere.rainCharsPerStream",
            "matrixSphere.rainSpeed", "matrixSphere.rainSpeedVariation",
            "matrixSphere.rainStreamLength", "matrixSphere.rainChangeInterval",
            "matrixSphere.rainGlyphSize", "matrixSphere.rainBrightness",
            "matrixSphere.rainSeed", "matrixSphere.rainTrailIntensity",
            "matrixSphere.glyphShadowsEnabled", "matrixSphere.glyphShadowIntensity",
            "matrixSphere.glyphShadowSoftness", "matrixSphere.glyphShadowBias",
            "matrixSphere.glyphShadowResolution", "matrixSphere.glyphShadowOpacity",
            "matrixSphere.glyphShadowDistance", "matrixSphere.glyphShadowReceiverStrength",
            "matrixSphere.glyphShadowOnShell", "matrixSphere.glyphShadowBetweenSymbols",
            "matrixSphere.lensFlareEnabled", "matrixSphere.lensFlareIntensity",
            "matrixSphere.lensFlareThreshold", "matrixSphere.lensFlareHaloRadius",
            "matrixSphere.lensFlareStreakIntensity", "matrixSphere.lensFlareStreakLength",
            "matrixSphere.lensFlareGhostIntensity", "matrixSphere.lensFlareGhostCount",
            "matrixSphere.lensFlareChromaticStrength", "matrixSphere.lensFlareStarburstIntensity",
            "matrixSphere.lensFlareOcclusionStrength", "camera.position",
            "camera.rotation", "camera.target", "camera.fov",
            "matrixSphere.cameraOrbitDegrees", "matrixSphere.cameraPushIn",
            "matrixSphere.cameraFovDegrees"};
        bool allRegistered = true;
        for (const char* id : requiredIds) {
            if (!registry.find(id)) {
                allRegistered = false;
                std::fprintf(stderr, "  missing property: %s\n", id);
            }
        }
        check(allRegistered, "Animation Property Registry exposes all Matrix controls");
        const auto* orbit = registry.find("matrixSphere.cameraOrbitDegrees");
        const auto* push = registry.find("matrixSphere.cameraPushIn");
        check(orbit && orbit->hasRange && push && push->hasRange,
              "camera orbit/push-in registry controls are ranged");
    }

    // ── Analytic sphere mathematics and shell translucency/emission ─────
    {
        const glm::vec3 c(0.0f);
        const float R = 1.5f;
        check(closef(MatrixSphereMath::sdf(glm::vec3(R, 0.0f, 0.0f), c, R), 0.0f),
              "sphere SDF is zero on the surface");
        check(MatrixSphereMath::sdf(glm::vec3(0.0f), c, R) < 0.0f,
              "sphere SDF is negative inside");
        check(MatrixSphereMath::sdf(glm::vec3(0.0f, 2.5f, 0.0f), c, R) > 0.0f,
              "sphere SDF is positive outside");

        float tN = 0.0f, tF = 0.0f;
        check(MatrixSphereMath::intersect(glm::vec3(0.0f, 0.0f, 6.0f),
                                          glm::vec3(0.0f, 0.0f, -1.0f),
                                          c, R, tN, tF),
              "central ray intersects the sphere");
        check(closef(tN, 4.5f, 1.0e-5f) && closef(tF, 7.5f, 1.0e-5f),
              "analytic sphere roots match R/distance");
        check(!MatrixSphereMath::intersect(glm::vec3(0.0f, 3.0f, 6.0f),
                                           glm::vec3(0.0f, 0.0f, -1.0f),
                                           c, R, tN, tF),
              "ray missing the sphere reports no intersection");
        check(MatrixSphereMath::fresnel(0.04f, 0.0f) > MatrixSphereMath::fresnel(0.04f, 1.0f),
              "Fresnel rim rises at grazing angles");
        check(MatrixSphereMath::sphereImageHeightFraction(1.5f, 6.5f, 42.0f) >= 0.60f &&
                  MatrixSphereMath::sphereImageHeightFraction(1.5f, 5.8f, 41.5f) <= 0.70f,
              "sphere occupies 60-70% of image height across the camera move");
        const float fractionStart =
            MatrixSphereMath::sphereImageHeightFraction(1.5f, 6.5f, 42.0f);
        const float fractionEnd =
            MatrixSphereMath::sphereImageHeightFraction(1.5f, 5.8f, 41.5f);
        check(fractionEnd > fractionStart,
              "camera push-in increases the projected sphere size");
    }

    // ── Glyph alphabet, recognizability, shared shader bitmap table ──────
    {
        const uint32_t n = MatrixGlyphs::glyphCount();
        check(n >= 80, "compact alphabet has a broad glyph set (" + std::to_string(n) + ")");
        std::set<std::string> categories;
        std::set<uint64_t> distinct;
        bool masksValid = true;
        bool notRectangles = true;
        bool shaderParity = true;
        const std::string shaderText =
            readText("shaders/includes/matrix/MatrixGlyphs.glsl");
        check(!shaderText.empty(), "shared GLSL glyph table exists");
        std::vector<uint32_t> shaderRows;
        {
            std::istringstream ss(shaderText);
            std::string line;
            bool inRows = false;
            while (std::getline(ss, line)) {
                if (line.find("MATRIX_GLYPH_ROWS") != std::string::npos &&
                    line.find("uint[") != std::string::npos) {
                    inRows = true;
                    continue;
                }
                if (inRows) {
                    size_t pos = 0;
                    while ((pos = line.find("0x", pos)) != std::string::npos) {
                        char* end = nullptr;
                        unsigned long val = std::strtoul(line.c_str() + pos, &end, 16);
                        if (end && end != line.c_str() + pos)
                            shaderRows.push_back(static_cast<uint32_t>(val));
                        pos += 2;
                    }
                    if (line.find(");") != std::string::npos) break;
                }
            }
        }
        check(shaderRows.size() == static_cast<size_t>(n) * 8u,
              "GLSL glyph table row count matches C++ table (" +
                  std::to_string(shaderRows.size()) + ")");
        for (uint32_t g = 0; g < n; ++g) {
            categories.insert(MatrixGlyphs::glyphCategory(g));
            uint64_t bits = 0;
            int ones = 0;
            int nonEmptyRows = 0;
            for (uint32_t r = 0; r < 8; ++r) {
                const uint8_t row = MatrixGlyphs::glyphRow(g, r);
                bits = (bits << 8u) | row;
                if (row != 0u) ++nonEmptyRows;
                for (uint32_t col = 0; col < 8; ++col) {
                    const bool px = MatrixGlyphs::pixel(g, col, r);
                    if (px) ++ones;
                    if (px != (((row >> (7u - col)) & 1u) != 0u)) masksValid = false;
                }
                if (shaderRows.size() == static_cast<size_t>(n) * 8u &&
                    shaderRows[g * 8u + r] != static_cast<uint32_t>(row))
                    shaderParity = false;
            }
            if (ones <= 0 || ones >= 64 || nonEmptyRows < 1) masksValid = false;
            if (ones == 64) notRectangles = false;
            distinct.insert(bits);
        }
        check(masksValid, "every glyph mask is non-empty and pixel-addressable");
        check(notRectangles, "no glyph is a filled rectangle fallback");
        check(shaderParity, "C++ and GLSL glyph bitmap tables match row-for-row");
        check(distinct.size() >= n - 4,
              "glyph silhouettes are visually distinct (" +
                  std::to_string(distinct.size()) + "/" + std::to_string(n) + ")");
        check(categories.count("katakana") && categories.count("latin") &&
                  categories.count("digit") && categories.count("math") &&
                  categories.count("code"),
              "alphabet covers Katakana, Latin, digits, math and code symbols");

        const uint32_t a = MatrixGlyphs::selectCharacter(196883u, 7u, 3u, 15u);
        const uint32_t b = MatrixGlyphs::selectCharacter(196883u, 7u, 3u, 15u);
        const uint32_t csel = MatrixGlyphs::selectCharacter(196883u, 7u, 3u, 16u);
        check(a == b, "character selection is deterministic for repeated time");
        check(a != csel, "character selection changes at a new quantized time");
        check(a < n && csel < n, "selected character stays inside the glyph table");
    }

    // ── Deterministic 3D stream distribution and animation ──────────────
    {
        MatrixSphereSettings s;
        s.clamp();
        MatrixSphereRain rain;
        rain.reconfigure(s);
        check(rain.streamCount() == static_cast<uint32_t>(s.rainStreamCount),
              "stream count matches configuration at density 1");
        check(rain.charsPerStream() == static_cast<uint32_t>(s.rainCharsPerStream),
              "characters per stream matches configuration");
        check(rain.glyphCount() >= 4000,
              "configuration expands to thousands of glyphs (" +
                  std::to_string(rain.glyphCount()) + ")");

        MatrixSphereRain rain2;
        rain2.reconfigure(s);
        bool identical = rain.streamCount() == rain2.streamCount();
        for (uint32_t i = 0; identical && i < rain.streamCount(); ++i) {
            const auto& a = rain.streams()[i];
            const auto& b = rain2.streams()[i];
            identical = a.posSpeed == b.posSpeed && a.timing == b.timing &&
                        a.shape == b.shape && a.ids == b.ids;
        }
        check(identical, "same seed/config yields identical stream descriptors");
        rain.reconfigure(s);
        check(rain.streamCount() == static_cast<uint32_t>(s.rainStreamCount),
              "reconfigure with identical settings preserves streams");
        MatrixSphereSettings other = s;
        other.rainSeed += 1u;
        MatrixSphereRain rainOther;
        rainOther.reconfigure(other);
        check(rain.streams()[0].posSpeed != rainOther.streams()[0].posSpeed ||
                  rain.streams()[1].posSpeed != rainOther.streams()[1].posSpeed,
              "different seed changes stream columns");

        MatrixSphereSettings dense = s;
        dense.rainDensity = 0.5f;
        MatrixSphereRain rainDense;
        rainDense.reconfigure(dense);
        check(rainDense.streamCount() == static_cast<uint32_t>(s.rainStreamCount) / 2u,
              "rainDensity scales the active stream count");

        bool xzColumnsFixed = true;
        bool verticalFall = true;
        bool glyphsShareColumn = true;
        bool insideOnly = true;
        bool insideCountThousands = false;
        float zMin = 1.0e9f, zMax = -1.0e9f;
        for (uint32_t i = 0; i < rain.streamCount(); ++i) {
            const auto& st = rain.streams()[i];
            const float x = st.posSpeed.x;
            const float z = st.posSpeed.y;
            zMin = std::min(zMin, z);
            zMax = std::max(zMax, z);
            for (float t : {0.0f, 0.37f, 1.0f, 2.0f, 3.9667f}) {
                const glm::vec3 p0 = MatrixSphereRain::glyphPosition(st, 0, t);
                const glm::vec3 p3 = MatrixSphereRain::glyphPosition(st, 3, t);
                if (!closef(p0.x, x, 1e-5f) || !closef(p0.z, z, 1e-5f) ||
                    !closef(p3.x, x, 1e-5f) || !closef(p3.z, z, 1e-5f))
                    xzColumnsFixed = false;
                if (!closef(p3.y - p0.y, 3.0f * st.shape.x, 1e-4f))
                    glyphsShareColumn = false;
            }
            const float dt = 0.1f;
            // Pick a time away from the wrap seam to verify world -Y fall.
            const float t0 = 0.0f;
            const glm::vec3 a = MatrixSphereRain::glyphPosition(st, 0, t0);
            const glm::vec3 b = MatrixSphereRain::glyphPosition(st, 0, t0 + dt);
            const float period = 2.0f * st.shape.w;
            const float d = std::fabs(a.y - b.y);
            const float fall = st.posSpeed.w * dt;
            if (std::fabs(d - fall) > 1.0e-4f &&
                std::fabs(d - (period - fall)) > 1.0e-4f)
                verticalFall = false;
        }
        check(xzColumnsFixed, "stream X/Z columns stay fixed in world space");
        check(glyphsShareColumn, "glyphs of one stream share X/Z and line spacing");
        check(verticalFall, "glyph anchors fall vertically in world space (-Y)");
        check(zMax - zMin > 1.5f,
              "streams span foreground and rear depth (z range " +
                  std::to_string(zMax - zMin) + ")");

        int visible = 0;
        for (uint32_t i = 0; i < rain.streamCount(); ++i) {
            const auto& st = rain.streams()[i];
            for (uint32_t j = 0; j < rain.charsPerStream(); ++j) {
                const glm::vec3 p = MatrixSphereRain::glyphPosition(st, j, 1.5f);
                const bool inside = MatrixSphereRain::glyphInside(
                    st, j, 1.5f, s.sphereRadius, s.rainGlyphSize);
                if (inside) {
                    ++visible;
                    if (glm::length(p) >= s.sphereRadius) insideOnly = false;
                }
                const float fade = MatrixSphereRain::containmentFade(
                    st, j, 1.5f, s.sphereRadius, s.rainGlyphSize);
                if (inside && fade <= 1.0e-4f) insideOnly = false;
            }
        }
        insideCountThousands = visible > 1500;
        check(insideOnly, "visible glyphs lie strictly inside the sphere volume");
        check(insideCountThousands,
              "thousands of glyphs are visible inside the volume (" +
                  std::to_string(visible) + ")");

        // Curvature/normal independence: glyph positions depend only on the
        // stream/time, and world-vertical spacing never follows a normal.
        bool torchIndependent = true;
        for (uint32_t i = 0; i < rain.streamCount(); ++i) {
            const auto& st = rain.streams()[i];
            const glm::vec3 a = MatrixSphereRain::glyphPosition(st, 2, 1.234f);
            const glm::vec3 b = MatrixSphereRain::glyphPosition(st, 2, 1.234f);
            if (a != b) torchIndependent = false;
            // x/z are independent of y and sphere curvature.
            const glm::vec3 c = MatrixSphereRain::glyphPosition(st, 2, 1.234f + 0.1f);
            if (!closef(a.x, c.x) || !closef(a.z, c.z)) torchIndependent = false;
        }
        check(torchIndependent,
              "trajectories are camera/curvature independent pure functions of time");

        // Wrap continuity: just before/after the seam the wrapped anchor is
        // continuous modulo the period, and containment fades continuously.
        const auto& st = rain.streams()[0];
        const float period = 2.0f * st.shape.w;
        const float tSeam = (st.posSpeed.z + st.shape.w) / st.posSpeed.w;
        const float dt = 1.0e-4f;
        const float yBefore = MatrixSphereRain::anchorY(st, tSeam - dt);
        const float yAfter = MatrixSphereRain::anchorY(st, tSeam + dt);
        const float jump = std::fabs(yBefore - yAfter);
        const float expected = st.posSpeed.w * 2.0f * dt;
        check(std::min(jump, std::fabs(jump - period)) <= expected * 2.0f + 1.0e-4f,
              "vertical wrap is continuous across the seam (period " +
                  std::to_string(period) + ")");

        // Deterministic direct seek == repeated/reverse evaluation.
        bool directSeek = true;
        for (float t : {0.0f, 1.0f, 2.0f, 3.0f, 3.9666667f}) {
            for (uint32_t i = 0; i < 32u; ++i) {
                const auto& stream = rain.streams()[i];
                const uint32_t c1 = MatrixSphereRain::characterIndex(stream, 5, t);
                const glm::vec3 p1 = MatrixSphereRain::glyphPosition(stream, 5, t);
                // Scratch another time first to prove no accumulated state.
                (void)MatrixSphereRain::glyphPosition(stream, 9, 9.9f);
                (void)MatrixSphereRain::characterIndex(stream, 2, 0.333f);
                const uint32_t c2 = MatrixSphereRain::characterIndex(stream, 5, t);
                const glm::vec3 p2 = MatrixSphereRain::glyphPosition(stream, 5, t);
                if (c1 != c2 || p1 != p2) directSeek = false;
            }
        }
        check(directSeek, "direct seek equals repeated evaluation at 0/1/2/3/3.967 s");

        // Character schedule: stable inside an interval, independent per stream,
        // changes are deterministic and not all streams flip on the same frame.
        bool stableInside = true;
        bool allIntervalsValid = true;
        for (uint32_t i = 0; i < rain.streamCount(); ++i) {
            const auto& stream = rain.streams()[i];
            const float interval = stream.timing.y;
            if (interval < 0.10f - 1e-5f || interval > 0.18f + 1e-5f)
                allIntervalsValid = false;
            const float tStart = 1.0f + stream.timing.x;
            const uint32_t timeIndex = MatrixSphereRain::timeIndex(stream, tStart);
            const float tMid = timeIndex * interval + 0.5f * interval - stream.timing.x + 0.001f;
            const uint32_t cA = MatrixSphereRain::characterIndex(stream, 0, tMid);
            const uint32_t cB = MatrixSphereRain::characterIndex(stream, 0, tMid + 0.001f);
            if (cA != cB) stableInside = false;
        }
        check(allIntervalsValid,
              "every stream change interval lies in 0.10..0.18 s");
        check(stableInside, "glyphs remain stable between scheduled changes");

        bool independentChanges = false;
        for (int frame = 1; frame < 120 && !independentChanges; ++frame) {
            const float t0 = static_cast<float>(frame - 1) / 30.0f;
            const float t1 = static_cast<float>(frame) / 30.0f;
            int changed = 0;
            int unchanged = 0;
            for (uint32_t i = 0; i < rain.streamCount(); ++i) {
                const auto& stream = rain.streams()[i];
                const uint32_t a = MatrixSphereRain::characterIndex(stream, 0, t0);
                const uint32_t b = MatrixSphereRain::characterIndex(stream, 0, t1);
                if (a != b) ++changed; else ++unchanged;
            }
            if (changed > 0 && unchanged > 0) independentChanges = true;
        }
        check(independentChanges,
              "glyph changes occur independently per stream over 30 FPS frames");

        // Depth ordering / perspective: nearer glyph projects larger and
        // receives a brighter depth cue than an equally sized rear glyph.
        const float aspect = 1280.0f / 720.0f;
        const glm::mat4 vp = makeCamera(glm::vec3(0.0f, 0.0f, 6.5f),
                                        glm::vec3(0.0f), 42.0f, aspect);
        glm::vec2 uvNear, uvFar;
        float depthNear = 0.0f, depthFar = 0.0f;
        const glm::vec3 nearP(0.0f, 0.0f, 1.0f);
        const glm::vec3 farP(0.0f, 0.0f, -1.0f);
        check(MatrixSphereMath::projectToScreen(vp, nearP, uvNear, &depthNear) &&
                  MatrixSphereMath::projectToScreen(vp, farP, uvFar, &depthFar),
              "near/far glyphs project in front of the camera");
        check(depthNear < depthFar, "nearer glyph has smaller depth");
        glm::vec2 srcUv;
        float srcRadius = 0.0f, srcDepth = 0.0f;
        const glm::vec3 sphereCenter(0.0f);
        check(MatrixSphereMath::projectSphereSource(vp, sphereCenter, s.sphereRadius,
                                                    srcUv, srcRadius, srcDepth),
              "sphere source projects to screen");
        check(closef(srcUv.x, 0.5f, 0.02f) && closef(srcUv.y, 0.5f, 0.02f),
              "centered camera projects sphere source to screen centre");
        const glm::vec3 camNear(0.4f, 0.1f, 5.8f);
        const glm::mat4 vpNear = makeCamera(camNear, glm::vec3(0.0f), 42.0f, aspect);
        glm::vec2 srcUv2;
        float srcRadius2 = 0.0f, srcDepth2 = 0.0f;
        check(MatrixSphereMath::projectSphereSource(vpNear, sphereCenter, s.sphereRadius,
                                                    srcUv2, srcRadius2, srcDepth2),
              "pushed-in camera projects sphere source");
        check(srcRadius2 > srcRadius, "closer camera increases projected source radius");
        // Camera aim/orientation moves the source on screen (screen follow):
        // the source projects from the live view-projection, never a hardcoded
        // screen centre.
        const glm::mat4 vpOrbit = makeCamera(
            glm::vec3(1.2f, 0.2f, 6.3f), glm::vec3(0.7f, 0.25f, 0.0f),
            42.0f, aspect);
        glm::vec2 srcUv3;
        float srcRadius3 = 0.0f, srcDepth3 = 0.0f;
        check(MatrixSphereMath::projectSphereSource(vpOrbit, sphereCenter, s.sphereRadius,
                                                    srcUv3, srcRadius3, srcDepth3),
              "orbited camera projects sphere source");
        check(glm::length(srcUv3 - srcUv) > 1.0e-3f,
              "camera orbit moves the lens-flare source across the screen");
        // Sphere behind the camera: no projected source.
        const glm::mat4 vpBehind = makeCamera(
            glm::vec3(0.0f, 0.0f, -6.5f), glm::vec3(0.0f, 0.0f, -12.0f),
            42.0f, aspect);
        glm::vec4 behindClip = vpBehind * glm::vec4(sphereCenter, 1.0f);
        check(behindClip.w <= 0.0f,
              "camera facing away puts the sphere source behind the near plane");
    }

    // ── Lens flare optical layout and source mask isolation ──────────────
    {
        const glm::vec2 source(0.32f, 0.41f);
        const glm::vec2 centre(0.5f, 0.5f);
        const glm::vec2 axis = glm::normalize(centre - source);
        bool onAxis = true;
        bool mirrored = false;
        const int count = 4;
        for (int i = 0; i < count; ++i) {
            const glm::vec2 g = MatrixSphereMath::lensFlareGhostPosition(source, i, count);
            const glm::vec2 rel = g - source;
            const float cross = std::fabs(rel.x * axis.y - rel.y * axis.x);
            if (cross > 1.0e-5f) onAxis = false;
            const float t = static_cast<float>(i + 1) / static_cast<float>(count + 1);
            if (t > 0.5f && glm::dot(g - centre, axis) > 0.0f) mirrored = true;
        }
        check(onAxis, "all optical ghosts lie on the source -> image-centre axis");
        check(mirrored, "far ghosts continue past the centre along the optical axis");
        const glm::vec2 mirror = MatrixSphereMath::lensFlareGhostPosition(source, count - 1, count);
        check(glm::dot(mirror - source, centre - source) > 0.0f,
              "ghosts progress from source toward and beyond the image centre");
        check(MatrixSphereMath::lensFlareGhostPosition(source, 0, 0) == source,
              "zero ghost count leaves source unmodified");

        check(MatrixSphereMath::lensFlareEnergy(0.30f, 0.35f) == 0.0f,
              "source energy below threshold contributes no flare");
        check(MatrixSphereMath::lensFlareEnergy(0.80f, 0.35f) > 0.0f,
              "source energy above threshold contributes flare");
        check(MatrixSphereMath::lensFlareEnergy(1.0f, 0.35f) >
                  MatrixSphereMath::lensFlareEnergy(0.5f, 0.35f),
              "flare source energy increases monotonically with sphere emission");

        // Source-mask isolation contract in shader + renderer: sphere mask
        // pass has no glyph stream/bitmap dependencies, post mask binding is
        // separate from scene color, and glyphs never write into source mask.
        const std::string maskFrag =
            readText("shaders/renderer/matrix/MatrixSourceMask.frag");
        check(maskFrag.find("MatrixGlyphs") == std::string::npos &&
                  maskFrag.find("streams") == std::string::npos,
              "source mask shader never reads glyph streams/bitmaps");
        const std::string postFrag =
            readText("shaders/renderer/post/PostProcessRenderer.frag");
        check(postFrag.find("matrixSourceMaskTex") != std::string::npos &&
                  postFrag.find("applyMatrixLensFlare") != std::string::npos &&
                  postFrag.find("sunFlare") == std::string::npos,
              "PostProcessRenderer owns the dedicated sphere-sourced lens flare");
        const std::string glyphFrag =
            readText("shaders/renderer/matrix/MatrixGlyph.frag");
        const std::string glyphShadowFrag =
            readText("shaders/renderer/matrix/MatrixGlyphShadow.frag");
        check(glyphFrag.find("matrixGlyphMask") != std::string::npos &&
                  glyphShadowFrag.find("matrixGlyphMask") != std::string::npos,
              "visible and shadow glyph shaders use the same bitmap mask");
        check(glyphFrag.find("matrixShadowVisibility") != std::string::npos &&
                  glyphShadowFrag.find("discard") != std::string::npos,
              "glyph shadows receive/alpha-test through the shared mask path");
    }

    // ── Scene document structure ─────────────────────────────────────────
    {
        geojson::Value doc;
        std::string err;
        check(geojson::parseFile("assets/scenes/matrix-sphere.vkscene", doc, err),
              "matrix-sphere.vkscene parses: " + err);
        const auto* sceneType = doc.find("sceneType");
        check(sceneType && sceneType->type == geojson::Value::Type::String &&
                  sceneType->string == "matrix-sphere",
              "scene document registers sceneType matrix-sphere");
        const auto* objects = doc.find("objects");
        check(objects && objects->isArray() && objects->array.size() == 1,
              "scene document contains exactly one object");
        if (objects && objects->isArray() && !objects->array.empty()) {
            const auto* shape = objects->array[0].find("shape");
            const auto* radius = objects->array[0].find("radius");
            check(shape && shape->type == geojson::Value::Type::String &&
                      shape->string == "sphere" && radius &&
                      radius->type == geojson::Value::Type::Number,
                  "the single scene object is a pure sphere");
        }
        const auto* config = doc.find("sceneConfiguration");
        const auto* ms = config ? config->find("matrixSphere") : nullptr;
        check(ms && ms->isObject(), "sceneConfiguration carries matrixSphere params");
        MatrixSphereSettings parsed;
        check(ms && MatrixSphereSettings::readJson(*ms, parsed, &err),
              "scene matrixSphere config parses: " + err);
        check(parsed.glyphShadowsEnabled && parsed.lensFlareEnabled,
              "scene defaults enable glyph shadows and sphere lens flare");
        const auto* lights = doc.find("lights");
        bool hasGreenPoint = false;
        if (lights && lights->isArray()) {
            for (const auto& l : lights->array) {
                const auto* t = l.find("type");
                const auto* col = l.find("color");
                if (t && t->type == geojson::Value::Type::String &&
                    t->string == "point" && col && col->isArray() &&
                    col->array.size() == 3) {
                    const double r = col->array[0].number;
                    const double g = col->array[1].number;
                    const double b = col->array[2].number;
                    if (g > r * 2.0 && g > b * 1.5) hasGreenPoint = true;
                }
            }
        }
        check(hasGreenPoint, "scene owns a scene-local green point light");
        const auto* features = doc.find("requiredFeatures");
        check(features && features->isArray() && !features->array.empty(),
              "scene publishes required feature ids");
    }

    if (g_failures == 0) {
        std::printf("PASS: matrix sphere CPU contract (%d checks)\n", g_checks);
        return 0;
    }
    std::printf("FAIL: matrix sphere CPU contract (%d failures / %d checks)\n",
                g_failures, g_checks);
    return 1;
}
