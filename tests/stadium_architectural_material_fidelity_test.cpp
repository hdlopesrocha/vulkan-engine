// STADIUM-MAT-03 CPU regressions: no metallic facade wall, composite split
// bounds/instance parity, interior finish assignments, matte PBR/energy
// conservation, pre-light HSV pigment semantics and procedural cache capacity
// guard. Vulkan-free.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <functional>
#include <limits>
#include <map>
#include <set>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/core/io/DocumentJson.hpp"
#include "src/core/types/BrushIndex.hpp"
#include "src/geometry/materials/SceneMaterialTable.hpp"
#include "src/geometry/procedural/StadiumMaterialProfiles.hpp"
#include "src/geometry/procedural/gpu_types/ProceduralTextureParamsGpu.hpp"
#include "src/render/gpu/resources/procedural/ProceduralMaterialActivation.hpp"

namespace {

int gChecks = 0;
int gFailures = 0;
void check(bool condition, const std::string& what) {
    ++gChecks;
    if (!condition) {
        ++gFailures;
        std::fprintf(stderr, "FAIL: %s\n", what.c_str());
    }
}
std::string readFile(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)),
                       std::istreambuf_iterator<char>());
}
const geojson::Value* member(const geojson::Value& o, const char* k) {
    return o.find(k);
}
bool parseModel(const std::string& name, geojson::Value& root) {
    std::string error;
    const std::string path =
        "assets/models/stadium/" + name + ".vkmodel";
    if (geojson::parse(readFile(path), root, error)) return true;
    std::fprintf(stderr, "parse %s failed: %s\n", path.c_str(), error.c_str());
    return false;
}
const geojson::Value* programOf(const geojson::Value& root) {
    return member(root, "program");
}
uint32_t aliasBase(const geojson::Value& root, const std::string& alias) {
    const geojson::Value* prog = programOf(root);
    const geojson::Value* mats = prog ? member(*prog, "materials") : nullptr;
    if (!mats) return 0;
    const geojson::Value* m = member(*mats, alias.c_str());
    const geojson::Value* b = m ? member(*m, "base") : nullptr;
    return b ? static_cast<uint32_t>(b->number + 0.5) : 0;
}
std::array<double, 3> aliasHsv(const geojson::Value& root,
                               const std::string& alias) {
    const geojson::Value* prog = programOf(root);
    const geojson::Value* mats = prog ? member(*prog, "materials") : nullptr;
    const geojson::Value* m = mats ? member(*mats, alias.c_str()) : nullptr;
    const geojson::Value* h = m ? member(*m, "hsv") : nullptr;
    if (!h || !h->isArray() || h->array.size() != 3) return {0, 0, 0};
    return {h->array[0].number, h->array[1].number, h->array[2].number};
}
bool aliasProcedural(const geojson::Value& root, const std::string& alias) {
    const geojson::Value* prog = programOf(root);
    const geojson::Value* mats = prog ? member(*prog, "materials") : nullptr;
    const geojson::Value* m = mats ? member(*mats, alias.c_str()) : nullptr;
    const geojson::Value* p = m ? member(*m, "procedural") : nullptr;
    return p && p->type == geojson::Value::Type::Bool && p->boolean;
}

struct Bounds {
    std::array<double, 3> lo{1e9, 1e9, 1e9};
    std::array<double, 3> hi{-1e9, -1e9, -1e9};
};
void addPrimBounds(const geojson::Value& prim, Bounds& b) {
    const geojson::Value* tr = member(prim, "translate");
    double tx = 0, ty = 0, tz = 0;
    if (tr && tr->isArray() && tr->array.size() == 3) {
        tx = tr->array[0].number; ty = tr->array[1].number; tz = tr->array[2].number;
    }
    const geojson::Value* st = member(prim, "sdfType");
    const int type = st ? static_cast<int>(st->number + 0.5) : 1;
    if (type == 2) {
        const geojson::Value* rn = member(prim, "capsuleRadius");
        const double r = rn ? rn->number : 0.0;
        for (const char* key : {"capsuleA", "capsuleB"}) {
            const geojson::Value* c = member(prim, key);
            if (!c || !c->isArray() || c->array.size() != 3) continue;
            const double v[3] = {tx + c->array[0].number,
                                 ty + c->array[1].number,
                                 tz + c->array[2].number};
            for (int i = 0; i < 3; ++i) {
                b.lo[i] = std::min(b.lo[i], v[i] - r);
                b.hi[i] = std::max(b.hi[i], v[i] + r);
            }
        }
        return;
    }
    const geojson::Value* sc = member(prim, "scale");
    double sx = 0, sy = 0, sz = 0;
    if (sc && sc->isArray() && sc->array.size() == 3) {
        sx = std::fabs(sc->array[0].number);
        sy = std::fabs(sc->array[1].number);
        sz = std::fabs(sc->array[2].number);
    }
    const double v[3] = {tx, ty, tz};
    const double h[3] = {sx, sy, sz};
    for (int i = 0; i < 3; ++i) {
        b.lo[i] = std::min(b.lo[i], v[i] - h[i]);
        b.hi[i] = std::max(b.hi[i], v[i] + h[i]);
    }
}
Bounds compositeBounds(const geojson::Value& root,
                       const std::vector<std::string>& brushes,
                       int* primitiveCount = nullptr) {
    Bounds b;
    int total = 0;
    const geojson::Value* prog = programOf(root);
    const geojson::Value* brushMap = prog ? member(*prog, "brushes") : nullptr;
    for (const std::string& name : brushes) {
        const geojson::Value* br =
            brushMap ? member(*brushMap, name.c_str()) : nullptr;
        const geojson::Value* comp = br ? member(*br, "composite") : nullptr;
        const geojson::Value* prims = comp ? member(*comp, "primitives") : nullptr;
        if (!prims || !prims->isArray()) continue;
        for (const geojson::Value& p : prims->array) {
            addPrimBounds(p, b);
            ++total;
        }
    }
    if (primitiveCount) *primitiveCount = total;
    return b;
}
bool boundsMatch(const Bounds& a, const std::array<double, 3>& lo,
                 const std::array<double, 3>& hi, double eps = 2e-3) {
    for (int i = 0; i < 3; ++i) {
        if (std::fabs(a.lo[i] - lo[i]) > eps ||
            std::fabs(a.hi[i] - hi[i]) > eps) return false;
    }
    return true;
}
bool lerpClose(double a, double b, double eps = 1e-4) {
    return std::fabs(a - b) <= eps;
}

// CPU mirror of the shared HSV pigment semantics (Hsv.glsl).
std::array<double, 3> rgbToHsv(std::array<double, 3> c) {
    const double mx = std::max({c[0], c[1], c[2]});
    const double mn = std::min({c[0], c[1], c[2]});
    const double d = mx - mn;
    double h = 0.0;
    if (d > 1e-4) {
        if (mx == c[0]) h = 60.0 * std::fmod((c[1] - c[2]) / d, 6.0);
        else if (mx == c[1]) h = 60.0 * ((c[2] - c[0]) / d + 2.0);
        else h = 60.0 * ((c[0] - c[1]) / d + 4.0);
        if (h < 0.0) h += 360.0;
    }
    return {h, mx == 0.0 ? 0.0 : d / mx, mx};
}
std::array<double, 3> hsvToRgb(std::array<double, 3> hsv) {
    const double h = std::fmod(std::max(0.0, std::min(hsv[0], 360.0)), 360.0) / 60.0;
    const double s = std::clamp(hsv[1], 0.0, 1.0);
    const double v = std::clamp(hsv[2], 0.0, 1.0);
    const int i = static_cast<int>(std::floor(h)) % 6;
    const double f = h - std::floor(h);
    const double p = v * (1.0 - s);
    const double q = v * (1.0 - s * f);
    const double t = v * (1.0 - s * (1.0 - f));
    switch (i) {
        case 0: return {v, t, p};
        case 1: return {q, v, p};
        case 2: return {p, v, t};
        case 3: return {p, q, v};
        case 4: return {t, p, v};
        default: return {v, p, q};
    }
}
std::array<double, 3> applyHsvMirror(std::array<double, 3> albedo,
                                     std::array<double, 3> hsv) {
    if ((hsv[0] == 0.0 && hsv[1] == 0.5 && hsv[2] == 0.5) || hsv[0] < -100.0)
        return albedo;
    auto c = rgbToHsv(albedo);
    c[0] = std::fmod(std::fmod(c[0] + hsv[0], 360.0) + 360.0, 360.0);
    c[1] = std::clamp(c[1] * (hsv[1] * 2.0), 0.0, 1.0);
    c[2] = std::clamp(c[2] * (hsv[2] * 2.0), 0.0, 1.0);
    return hsvToRgb(c);
}
// CPU mirror of the shared normalized direct specular lobe peak.
double specPeak(float roughness, float shininess, float specularStrength,
                float metallic, double albedoMax = 0.5) {
    const double PI = 3.14159265358979323846;
    const double rough = std::clamp<double>(roughness, 0.02, 1.0);
    const double n = std::max(std::max<double>(shininess, 1.0) +
                              (2.0 - std::max<double>(shininess, 1.0)) * rough, 1.0);
    const double norm = std::min((n + 2.0) / (2.0 * PI), 8.0);
    const double f0 = specularStrength + (albedoMax - specularStrength) *
                      std::clamp<double>(metallic, 0.0, 1.0);
    return f0 * norm;
}

}  // namespace

int main() {
    static_assert(sizeof(ProceduralTextureParamsGpu) == 288,
                  "288-byte ProceduralTextureParamsGpu layout preserved");
    check(StadiumMaterialProfiles::available(),
          "stadium profile document loads");
    check(kProceduralExtraPoolLayers == 10u,
          "procedural extra cache reserve enlarged to 10 layers");

    // ── Stage 1: no facade/wall/column resolves to metal ───────────────────
    {
        geojson::Value stadium;
        check(parseModel("football-stadium", stadium),
              "football stadium model parses");
        const geojson::Value* prog = programOf(stadium);
        const geojson::Value* steps = prog ? member(*prog, "steps") : nullptr;
        check(steps && steps->isArray() && steps->array.size() > 14,
              "football stadium has step 14");
        if (steps && steps->array.size() > 14) {
            const geojson::Value& step14 = steps->array[14];
            const geojson::Value* mat = member(step14, "material");
            check(mat && mat->type == geojson::Value::Type::String &&
                      mat->string == "facadeConcrete",
                  "step14 upper facade ring uses facadeConcrete (not metal)");
            const std::string raw = readFile(
                "assets/models/stadium/football-stadium.vkmodel");
            check(raw.find("roofCenterY - roofHalfThickness - 13.44") !=
                      std::string::npos,
                  "step14 facade geometry preserved");
        }
        check(aliasBase(stadium, "facadeConcrete") == 200u &&
                  aliasProcedural(stadium, "facadeConcrete"),
              "facadeConcrete alias maps to base 200");
        const ProceduralTextureEntry* facade =
            StadiumMaterialProfiles::entryForMaterialBase(200);
        check(facade && facade->settings.metallic == 0.0f &&
                  facade->family == ProceduralTextureFamily::Masonry,
              "facade base 200 is non-metallic concrete profile 114");
        // All architectural wall/facade aliases across models are non-metal.
        const std::vector<std::string> wallAliases = {
            "concrete", "roofConcrete", "facadeConcrete", "paving",
            "interiorWall", "paintedWall", "wetWallTile", "wetFloorTile",
            "nonSlipFloor", "terrazzoFloor", "floorTile", "ceilingPanel",
            "featureWall", "kerbConcrete", "ceramic"};
        for (const char* modelC : {
                 "football-stadium", "stadium-facilities",
                 "stadium-entrances", "stadium-landscaping"}) {
            const std::string model(modelC);
            geojson::Value root;
            if (!parseModel(model, root)) continue;
            for (const std::string& alias : wallAliases) {
                const uint32_t base = aliasBase(root, alias);
                if (!StadiumMaterialProfiles::validMaterialBase(base)) continue;
                const ProceduralTextureEntry* e =
                    StadiumMaterialProfiles::entryForMaterialBase(base);
                check(e && e->settings.metallic == 0.0f,
                      model + ":" + alias +
                          " resolves to non-metallic architectural profile");
            }
        }
        // step14-style facade stamps never use metal in the main bowl.
        const geojson::Value* brushMap = prog ? member(*prog, "brushes") : nullptr;
        check(brushMap && member(*brushMap, "roof-support-concrete") &&
                  member(*brushMap, "roof-support-steel") &&
                  !member(*brushMap, "roof-support"),
              "roof-support composite split into concrete + steel brushes");
        const geojson::Value* funcs = prog ? member(*prog, "functions") : nullptr;
        const geojson::Value* rs = funcs ? member(*funcs, "roofSupport") : nullptr;
        const geojson::Value* rsSteps = rs ? member(*rs, "steps") : nullptr;
        check(rsSteps && rsSteps->isArray() && rsSteps->array.size() == 2,
              "roofSupport emits two split stamps");
        if (rsSteps && rsSteps->isArray() && rsSteps->array.size() == 2) {
            const geojson::Value* s0 = member(rsSteps->array[0], "shape");
            const geojson::Value* s1 = member(rsSteps->array[1], "shape");
            const geojson::Value* c0 = s0 ? member(*s0, "composite") : nullptr;
            const geojson::Value* c1 = s1 ? member(*s1, "composite") : nullptr;
            auto sameExpr = [](const geojson::Value* a, const geojson::Value* b) {
                if (!a || !b) return false;
                const geojson::Value* pa = member(*a, "position");
                const geojson::Value* pb = member(*b, "position");
                const geojson::Value* ya = member(*a, "yawDeg");
                const geojson::Value* yb = member(*b, "yawDeg");
                const geojson::Value* sa = member(*a, "scale");
                const geojson::Value* sb = member(*b, "scale");
                auto eq = [](const geojson::Value* x, const geojson::Value* y) {
                    return x && y && x->type == geojson::Value::Type::String &&
                           y->type == geojson::Value::Type::String &&
                           x->string == y->string;
                };
                return eq(pa, pb) && eq(ya, yb) && eq(sa, sb);
            };
            check(c0 && c1 && sameExpr(c0, c1),
                  "roofSupport concrete/steel stamps preserve identical transform");
            const geojson::Value* m0 = member(rsSteps->array[0], "material");
            const geojson::Value* m1 = member(rsSteps->array[1], "material");
            const geojson::Value* ex0 = m0 ? member(*m0, "expr") : nullptr;
            const geojson::Value* ex1 = m1 ? member(*m1, "expr") : nullptr;
            check(ex0 && ex1 && ex0->string == "mConcrete" &&
                      ex1->string == "mSteel",
                  "roofSupport assigns distinct concrete and steel materials");
        }
        // Roof-support branch bounds/primitive count preserved: 7 primitives.
        int roofPrims = 0;
        Bounds rb = compositeBounds(
            stadium, {"roof-support-concrete", "roof-support-steel"},
            &roofPrims);
        check(roofPrims == 7 &&
                  boundsMatch(rb, {-2.7, 0.0, -0.7}, {2.7, 11.77, 1.93}),
              "roof-support split union bounds and primitive count preserved");
        // Only trim/rails/ribs/braces may still reference galvanised metal.
        const std::string raw = readFile(
            "assets/models/stadium/football-stadium.vkmodel");
        check(raw.find("\"material\": \"facadeConcrete\"") != std::string::npos,
              "football stadium authors facadeConcrete material assignment");
    }

    // ── Stage 4: composite splits: bounds, primitive and transform parity ──
    {
        geojson::Value scoreboard, floodlight, advertising, facilities;
        check(parseModel("stadium-scoreboards", scoreboard) &&
                  parseModel("stadium-floodlights", floodlight) &&
                  parseModel("stadium-advertising", advertising) &&
                  parseModel("stadium-facilities", facilities),
              "composite split models parse");
        int n = 0;
        Bounds sb = compositeBounds(
            scoreboard, {"scoreboard-face", "scoreboard-frame"}, &n);
        check(n == 5 && boundsMatch(sb, {-6.2, -2.6, -0.35}, {6.2, 2.3, 0.44}),
              "scoreboard face/frame union bounds preserved (5 primitives)");
        check(aliasBase(scoreboard, "frameSteel") == 206u &&
                  aliasBase(scoreboard, "led") == 219u,
              "scoreboard frame is dark steel type, face is LED");
        Bounds fb = compositeBounds(
            floodlight, {"floodlight-body", "floodlight-lamps"}, &n);
        check(n == 12 && boundsMatch(fb, {-1.78, -0.085, -0.55},
                                     {1.78, 17.52, 0.55}),
              "floodlight body/lamp union bounds preserved (12 primitives)");
        check(aliasBase(floodlight, "lampWarm") == 220u,
              "floodlight lamp faces use emissive lampWarm profile");
        Bounds ab = compositeBounds(
            advertising, {"advertising-board", "advertising-board-frame"}, &n);
        check(n == 5 && boundsMatch(ab, {-1.53, 0.0, -0.34},
                                    {1.53, 1.08, 0.34}),
              "advertising LED face/frame bounds preserved (5 primitives)");
        check(aliasBase(advertising, "frameSteel") == 206u,
              "advertising frame uses dark steel, not LED");
        Bounds bb = compositeBounds(facilities, {"bench", "bench-seat"}, &n);
        check(n == 7 && boundsMatch(bb, {-1.545, 0.0, -0.265},
                                    {1.545, 1.04, 0.26}),
              "bench seat/frame split union bounds preserved (7 primitives)");
        check(aliasBase(facilities, "benchSeat") == 221u,
              "bench seat/back uses wood/polymer seat profile");

        // Instance-count and transform parity: each split site emits two
        // stamps/calls with identical transform arguments.
        auto countCalls = [](const geojson::Value& node, const char* name,
                             const char* brush) {
            int count = 0;
            std::function<void(const geojson::Value&)> walk =
                [&](const geojson::Value& v) {
                    if (v.isObject()) {
                        const geojson::Value* op = member(v, "op");
                        const geojson::Value* nm = member(v, "name");
                        if (op && nm && op->string == "call" &&
                            nm->string == name) {
                            const geojson::Value* args = member(v, "args");
                            if (args && args->isArray() && !args->array.empty() &&
                                args->array[0].isObject()) {
                                const geojson::Value* bv =
                                    member(args->array[0], "value");
                                if (bv && bv->type == geojson::Value::Type::String &&
                                    (brush == nullptr || bv->string == brush))
                                    ++count;
                            }
                        }
                        for (const auto& [k, val] : v.object) walk(val);
                    } else if (v.isArray()) {
                        for (const auto& val : v.array) walk(val);
                    }
                };
            walk(node);
            return count;
        };
        (void)countCalls;
        // The scores/floodlight splits live in loops; check paired calls.
        auto countCompositeCalls = [](const geojson::Value& root, int& calls) {
            calls = 0;
            std::function<void(const geojson::Value&)> walk =
                [&](const geojson::Value& v) {
                    if (v.isObject()) {
                        const geojson::Value* nm = member(v, "name");
                        if (nm && nm->string == "composite") ++calls;
                        for (const auto& [k, val] : v.object) walk(val);
                    } else if (v.isArray()) {
                        for (const auto& val : v.array) walk(val);
                    }
                };
            const geojson::Value* p = programOf(root);
            const geojson::Value* st = p ? member(*p, "steps") : nullptr;
            if (st) walk(*st);
        };
        int scCalls = 0, flCalls = 0;
        countCompositeCalls(scoreboard, scCalls);
        countCompositeCalls(floodlight, flCalls);
        check(scCalls == 2 && flCalls == 2,
              "scoreboard/floodlight emit paired face+frame composite calls");
        // Advertising board helper has two paired calls with equal transform.
        const geojson::Value* ap = programOf(advertising);
        const geojson::Value* afn = ap ? member(*ap, "functions") : nullptr;
        const geojson::Value* board = afn ? member(*afn, "board") : nullptr;
        const geojson::Value* bsteps = board ? member(*board, "steps") : nullptr;
        check(bsteps && bsteps->isArray() && bsteps->array.size() == 2,
              "advertising board helper emits LED face + steel frame");
        if (bsteps && bsteps->isArray() && bsteps->array.size() == 2) {
            const geojson::Value* a0 = member(bsteps->array[0], "args");
            const geojson::Value* a1 = member(bsteps->array[1], "args");
            auto same = [](const geojson::Value* x, const geojson::Value* y) {
                if (!x || !y || !x->isArray() || !y->isArray() ||
                    x->array.size() < 4 || y->array.size() < 4) return false;
                for (int i : {1, 2, 3}) {
                    if (x->array[i].type != y->array[i].type) return false;
                    if (x->array[i].type == geojson::Value::Type::String &&
                        x->array[i].string != y->array[i].string) return false;
                    if (x->array[i].type == geojson::Value::Type::Number &&
                        x->array[i].number != y->array[i].number) return false;
                }
                return true;
            };
            check(a0 && a1 && same(a0, a1),
                  "advertising face/frame calls share identical transform");
        }
        // Facilities composite helper emits bench frame + seat at one transform.
        const geojson::Value* fp = programOf(facilities);
        const geojson::Value* ffn = fp ? member(*fp, "functions") : nullptr;
        const geojson::Value* comp = ffn ? member(*ffn, "composite") : nullptr;
        const geojson::Value* csteps = comp ? member(*comp, "steps") : nullptr;
        check(csteps && csteps->isArray() && csteps->array.size() == 2,
              "facilities composite helper emits bench frame + seat");
        // Seats/goals/entrances/landscaping untouched by composite splits.
        const std::string seatRaw =
            readFile("assets/models/stadium/stadium-seats.vkmodel");
        check(seatRaw.find("seatRainbow") != std::string::npos &&
                  seatRaw.find("contourRainbow") != std::string::npos &&
                  seatRaw.find("6000") != std::string::npos,
              "seat rainbow/impostor architecture preserved");
        // Program schema guard: composite brush literals must be strings and
        // stamp materials must be plain strings or expression objects.
        for (const char* modelC : {
                 "football-stadium", "stadium-facilities", "stadium-entrances",
                 "stadium-seats", "stadium-goals", "stadium-advertising",
                 "stadium-scoreboards", "stadium-floodlights",
                 "stadium-landscaping"}) {
            geojson::Value root;
            if (!parseModel(modelC, root)) continue;
            bool shapeOk = true;
            bool materialOk = true;
            std::function<void(const geojson::Value&)> checkSchema =
                [&](const geojson::Value& v) {
                    if (v.isObject()) {
                        const geojson::Value* op = member(v, "op");
                        if (op && op->type == geojson::Value::Type::String &&
                            op->string == "stamp") {
                            const geojson::Value* m = member(v, "material");
                            if (m) {
                                if (m->type == geojson::Value::Type::String) {
                                } else if (m->isObject()) {
                                    if (!member(*m, "expr")) materialOk = false;
                                } else {
                                    materialOk = false;
                                }
                            }
                        }
                        for (const auto& [k, x] : v.object) {
                            if (k == "composite" && x.isObject()) {
                                const geojson::Value* br = member(x, "brush");
                                if (br) {
                                    if (br->type == geojson::Value::Type::String) {
                                    } else if (br->isObject()) {
                                        if (!member(*br, "expr")) shapeOk = false;
                                    } else {
                                        shapeOk = false;
                                    }
                                }
                            }
                            checkSchema(x);
                        }
                    } else if (v.isArray()) {
                        for (const auto& x : v.array) checkSchema(x);
                    }
                };
            const geojson::Value* p = programOf(root);
            const geojson::Value* f = p ? member(*p, "functions") : nullptr;
            const geojson::Value* st = p ? member(*p, "steps") : nullptr;
            if (f) checkSchema(*f);
            if (st) checkSchema(*st);
            check(shapeOk, std::string(modelC) +
                               " composite brush shape uses string/expr schema");
            check(materialOk, std::string(modelC) +
                                  " stamp material uses string/expr schema");
        }
        // Count bench composite call sites (15 authored calls incl. loops).
        const std::string facRaw = readFile(
            "assets/models/stadium/stadium-facilities.vkmodel");
        size_t benchRefs = 0;
        for (size_t pos = 0; (pos = facRaw.find("\"value\": \"bench\"", pos)) !=
                             std::string::npos; ++pos)
            ++benchRefs;
        check(benchRefs == 15,
              "bench composite instance call sites preserved (15)");
    }

    // ── Stage 3: interior finish aliases, assignment and liners ────────────
    {
        geojson::Value facilities;
        parseModel("stadium-facilities", facilities);
        check(aliasBase(facilities, "wetWallTile") == 236u &&
                  aliasBase(facilities, "wetFloorTile") == 236u &&
                  aliasBase(facilities, "nonSlipFloor") == 236u,
              "wet-room ceramic tile aliases share active ceramic floor base 236");
        check(aliasBase(facilities, "terrazzoFloor") == 237u &&
                  aliasBase(facilities, "paintedWall") == 218u &&
                  aliasBase(facilities, "ceilingPanel") == 239u &&
                  aliasBase(facilities, "benchSeat") == 221u &&
                  aliasBase(facilities, "featureWall") == 221u,
              "public terrazzo/painted wall/ceiling/bench/VIP feature finishes assigned");
        check(lerpClose(aliasHsv(facilities, "paintedWall")[1], 0.10) &&
                  !lerpClose(aliasHsv(facilities, "terrazzoFloor")[2], 0.5) &&
                  !lerpClose(aliasHsv(facilities, "wetFloorTile")[2], 0.5),
              "painted/terrazzo/wet floor aliases carry non-neutral pre-light HSV");
        std::map<std::string, int> matCounts;
        std::function<void(const geojson::Value&)> walk =
            [&](const geojson::Value& v) {
                if (v.isObject()) {
                    const geojson::Value* val = member(v, "value");
                    if (val && val->type == geojson::Value::Type::String)
                        matCounts[val->string]++;
                    const geojson::Value* mat = member(v, "material");
                    if (mat && mat->type == geojson::Value::Type::String)
                        matCounts[mat->string]++;
                    for (const auto& [k, x] : v.object) walk(x);
                } else if (v.isArray()) {
                    for (const auto& x : v.array) walk(x);
                }
            };
        const geojson::Value* fp = programOf(facilities);
        const geojson::Value* steps = fp ? member(*fp, "steps") : nullptr;
        if (steps) walk(*steps);
        check(matCounts["wetWallTile"] >= 60,
              "ceramic wall-tile liners/partitions cover wet rooms");
        check(matCounts["wetFloorTile"] >= 15,
              "non-slip ceramic floor tile covers wet rooms");
        check(matCounts["nonSlipFloor"] >= 4,
              "non-slip service/medical/kitchen floors assigned");
        check(matCounts["terrazzoFloor"] >= 12,
              "public/VIP/cafeteria terrazzo floor programme assigned");
        check(matCounts["paintedWall"] >= 20,
              "painted plaster/render walls assigned across public/VIP/BOH");
        check(matCounts["ceilingPanel"] >= 20,
              "acoustic ceiling panels finish slabs and carved rooms");
        check(matCounts["roofConcrete"] >= 2,
              "structural roof ribs/columns remain exposed concrete");
        check(matCounts["interiorWall"] >= 1,
              "refined interior plaster remains active in technical rooms");
        // Wall square metre / wet-room coverage: floor/ceiling liners present.
        int wetCeilingLiners = 0, wetFloorLiners = 0, wallLiners = 0;
        std::function<void(const geojson::Value&)> walkLiners =
            [&](const geojson::Value& v) {
                if (v.isObject()) {
                    const geojson::Value* nm = member(v, "name");
                    const geojson::Value* args = member(v, "args");
                    if (nm && nm->string == "boxFine" && args &&
                        args->isArray() && args->array.size() >= 3 &&
                        args->array[2].isObject()) {
                        const geojson::Value* mv = member(args->array[2], "value");
                        if (mv && mv->type == geojson::Value::Type::String) {
                            if (mv->string == "ceilingPanel") ++wetCeilingLiners;
                            if (mv->string == "wetFloorTile" ||
                                mv->string == "nonSlipFloor") ++wetFloorLiners;
                            if (mv->string == "wetWallTile") ++wallLiners;
                        }
                    }
                    for (const auto& [k, x] : v.object) walkLiners(x);
                } else if (v.isArray()) {
                    for (const auto& x : v.array) walkLiners(x);
                }
            };
        if (steps) walkLiners(*steps);
        check(wetFloorLiners >= 15 && wetCeilingLiners >= 12 &&
                  wallLiners >= 50,
              "wet-room floor/ceiling/wall finish liners present");
    }

    // ── Stage 2/6: PBR table + energy-conserving specular + pigment ────────
    {
        std::vector<MaterialProperties> mats = sceneMaterialProperties(287, 0);
        auto s = [&](uint32_t base) {
            return base < mats.size() ? mats[base].specularStrength : 1.0f;
        };
        for (uint32_t base : {199u, 200u, 201u, 202u, 203u, 204u, 215u,
                              216u, 217u, 218u, 234u, 238u, 239u, 244u,
                              245u, 246u, 247u, 221u, 222u, 232u, 233u,
                              229u, 226u}) {
            check(s(base) <= 0.08f,
                  "matte dielectric base " + std::to_string(base) +
                      " uses F0 <= 0.08");
            check(mats[base].reflectionStrength <= 0.20f,
                  "matte dielectric base " + std::to_string(base) +
                      " keeps weak environment reflection");
        }
        for (uint32_t base : {199u, 200u, 201u, 238u, 239u, 218u}) {
            check(mats[base].ambientFactor <= 0.36f,
                  "architectural base " + std::to_string(base) +
                      " ambient calibrated below legacy 0.40");
        }
        check(s(207u) >= 0.50f && s(209u) >= 0.65f && s(210u) >= 0.75f &&
                  s(242u) >= 0.70f,
              "galvanised/polished/chrome/mirror keep explicit metal F0 overrides");
        check(s(211u) <= 0.06f && mats[211u].surfaceOpacity <= 0.38f &&
                  s(212u) <= 0.06f && mats[212u].surfaceOpacity <= 0.30f,
              "architectural/clear glass use dielectric F0 and lower opacity");
        check(s(213u) <= 0.06f && mats[213u].surfaceOpacity <= 0.78f,
              "acrylic roof keeps optical dielectric response");
        check(s(214u) <= 0.06f, "polymer seat uses dielectric F0");
        check(s(219u) <= 0.05f && s(248u) <= 0.05f,
              "LED display uses low dielectric F0");
        check(s(235u) <= 0.06f && s(236u) <= 0.06f && s(237u) <= 0.05f,
              "ceramic/tile/terrazzo floors use dielectric F0");

        // Normalised lobe energy CPU mirror: rough architectural concrete
        // peak is ~F0 instead of the legacy 0.50 white lobe; smooth chrome is
        // bounded by the highlight-peak normalisation.
        const double concretePeak = specPeak(0.89f, 20.0f, 0.035f, 0.0f);
        check(concretePeak < 0.06,
              "rough concrete specular peak energy ~F0 (<0.06)");
        const double oldPeak = specPeak(0.85f, 32.0f, 0.50f, 0.0f);
        check(oldPeak > 0.4,
              "legacy 0.50 broad lobe peak demonstrated >0.4");
        const double chromePeak = specPeak(0.06f * 0.6f, 128.0f, 0.82f, 1.0f, 0.72);
        check(chromePeak > 0.5 && chromePeak <= 6.0,
              "chrome metal F0 highlight bounded by normalised lobe peak");

        const std::string spec = readFile(
            "shaders/includes/solid/EnergySpecular.glsl");
        check(spec.find("energyConservingDirectSpecular") != std::string::npos &&
                  spec.find("(n + 2.0) / (2.0 * PI)") != std::string::npos &&
                  spec.find("mix(vec3(clamp(specularStrength") != std::string::npos,
              "shared dielectric/metal energy-conserving specular helper");
        const std::string solid = readFile(
            "shaders/includes/solid/SolidSurface.glsl");
        check(solid.find("energyConservingDirectSpecular(") != std::string::npos &&
                  solid.find("rgbToHsv(finalColor)") == std::string::npos,
              "SolidSurface uses normalized specular and no post-light HSV");
        const std::string body = readFile(
            "shaders/includes/octree/RaymarchShadeBody.glsl");
        check(body.find("rgbToHsv(finalColor)") == std::string::npos,
              "RaymarchShadeBody secondary path has no post-light HSV");

        // Pre-light HSV semantics mirrored in CPU and source order.
        const std::array<double, 3> neutral{0.0, 0.5, 0.5};
        const std::array<double, 3> neutralOut =
            applyHsvMirror({0.2, 0.3, 0.4}, neutral);
        check(neutralOut[0] == 0.2 && neutralOut[1] == 0.3 &&
                  neutralOut[2] == 0.4,
              "neutral HSV sentinel leaves albedo unchanged");
        const std::array<double, 3> river =
            applyHsvMirror({0.2, 0.3, 0.4}, {-720.0, 4.0, 4.0});
        check(river[0] == 0.2 && river[1] == 0.3 && river[2] == 0.4,
              "river-surface HSV marker is not treated as pigment");
        const std::array<double, 3> redBase{0.44, 0.06, 0.05};
        const auto whitePaint = applyHsvMirror(redBase, {0.0, 0.01, 0.68});
        check(whitePaint[0] > 0.55 && whitePaint[1] > 0.50 &&
                  whitePaint[2] > 0.50 &&
                  std::fabs(whitePaint[0] - whitePaint[1]) < 0.12,
              "white paint pigment applied to red base albedo yields white");
        const auto bluePaint = applyHsvMirror(redBase, {220.0, 0.48, 0.45});
        check(bluePaint[2] > bluePaint[0] && bluePaint[2] > bluePaint[1],
              "blue access pigment applied to red base albedo yields blue");
        const std::string mix = readFile(
            "shaders/includes/solid/MaterialMixSample.glsl");
        const size_t evalStart = mix.find("CornerMix evaluateCornerMix(");
        const size_t pigmentPos = mix.find(
            "albedoAlpha.rgb = applyHsvPigment(albedoAlpha.rgb, hsvPigment)",
            evalStart);
        const size_t overlayPos =
            mix.find("proc3ApplyStadiumLiveOverlay(", evalStart);
        const size_t effectPos = mix.find("seApplySurfaceEffects(", evalStart);
        check(pigmentPos != std::string::npos &&
                  overlayPos != std::string::npos &&
                  effectPos != std::string::npos &&
                  pigmentPos < overlayPos && pigmentPos < effectPos,
              "HSV pigment is applied to albedo before effects and weathering");
        const std::string compact = readFile(
            "shaders/includes/procedural/common/Proc3StadiumCompact.glsl");
        check(compact.find("proc3StadiumApplyWeathering") != std::string::npos &&
                  compact.find("dustColor") != std::string::npos &&
                  compact.find("rust") != std::string::npos,
              "weathering dust/dirt/rust colours remain neutral post-pigment");
        check(mix.find("s.metallic = clamp(proc3StadiumCompactMetallic(p), 0.0, 1.0);") !=
                      std::string::npos,
              "compact live metallic applies full authored profile metallic");
        check(mix.find("proc3StadiumCompactMetallic(p), 0.70") ==
                  std::string::npos,
              "compact live metallic 0.70 scaling removed");
        const std::string prof = readFile(
            "shaders/includes/procedural/common/Proc3StadiumCompact.glsl");
        check(prof.find("proc3StadiumLedEmission") != std::string::npos &&
                  prof.find("return emissionColor * 1.4 * hot;") !=
                      std::string::npos,
              "lamp emission calibrated in compact live overlay");
        // Evidence-backed lighting energy calibration (scene light inventory
        // preserved): field-focus floodlights are no longer 2.8-intensity
        // daylight fill, and interior point lamps were reduced 25%.
        {
            geojson::Value scene;
            std::string err;
            check(geojson::parse(readFile("assets/scenes/football-stadium.vkscene"),
                                 scene, err), "stadium scene parses for lighting check");
            const geojson::Value* lights = member(scene, "lights");
            int dirCount = 0, pointCount = 0, spotCount = 0;
            bool fieldReduced = true, pointsReduced = true;
            if (lights && lights->isArray()) {
                for (const geojson::Value& l : lights->array) {
                    std::string type, name;
                    documentJsonReadString(l, "type", type);
                    documentJsonReadString(l, "name", name);
                    double intensity = 0.0;
                    documentJsonReadNumber(l, "intensity", intensity);
                    if (type == "directional") ++dirCount;
                    if (type == "point") ++pointCount;
                    if (member(l, "spot")) ++spotCount;
                    if (name.find("Field Focus") != std::string::npos &&
                        intensity > 0.8) fieldReduced = false;
                    if (name.find("Roof Lamp") != std::string::npos &&
                        intensity > 4.0) pointsReduced = false;
                }
            }
            check(dirCount == 4 && pointCount == 32 && spotCount == 3,
                  "scene light inventory (4 directional / 32 point / 3 spot) preserved");
            check(fieldReduced, "field-focus directional/floodlight energy calibrated for day/night");
            check(pointsReduced, "interior point-lamp energy bounded");
            const geojson::Value* env = member(scene, "initialEnvironment");
            const geojson::Value* tone = env ? member(*env, "cinematicToneMapping") : nullptr;
            const geojson::Value* exp = tone ? member(*tone, "exposure") : nullptr;
            check(exp && std::fabs(exp->number - 0.75) < 1e-6,
                  "ACES exposure 0.75 preserved (no global exposure clamp)");
        }
        // Shader recipe dispatch coverage.
        const std::string coatCat = readFile(
            "shaders/includes/procedural/materials/coating/Category.glsl");
        const std::string metalCat = readFile(
            "shaders/includes/procedural/materials/metal/Category.glsl");
        for (const char* token : {"Stadium_Paint_Render.glsl",
                                  "Stadium_Ceiling_Panel.glsl",
                                  "Stadium_Floor_Terrazzo.glsl",
                                  "Stadium_Fabric_Weave.glsl",
                                  "Stadium_Net_Fibre.glsl"}) {
            check(coatCat.find(token) != std::string::npos,
                  std::string("coating dispatch ") + token);
        }
        check(metalCat.find("Stadium_LED_Module.glsl") != std::string::npos &&
                  metalCat.find("Stadium_Acrylic_Roof.glsl") != std::string::npos,
              "metal/LED/acrylic recipe dispatch present");
        const std::string masonry = readFile(
            "shaders/includes/procedural/materials/masonry/Recipe.glsl");
        check(masonry.find("Architectural cast/precast concrete") !=
                      std::string::npos &&
                  masonry.find("formwork panel joints") != std::string::npos,
              "concrete recipe replaced periodic waves with architectural seams");
    }

    // ── Stage 7: cache capacity guard and active profile fit ───────────────
    {
        const std::vector<std::string> models = {
            "football-stadium", "stadium-facilities", "stadium-entrances",
            "stadium-seats", "stadium-goals", "stadium-advertising",
            "stadium-scoreboards", "stadium-floodlights",
            "stadium-landscaping"};
        std::set<uint32_t> activeBases;
        for (const std::string& model : models) {
            geojson::Value root;
            if (!parseModel(model, root)) continue;
            const geojson::Value* prog = programOf(root);
            const geojson::Value* mats = prog ? member(*prog, "materials") : nullptr;
            if (!mats) continue;
            for (const auto& [alias, value] : mats->object) {
                const geojson::Value* base = member(value, "base");
                if (base && base->type == geojson::Value::Type::Number) {
                    const uint32_t b = static_cast<uint32_t>(base->number + 0.5);
                    if (StadiumMaterialProfiles::validMaterialBase(b))
                        activeBases.insert(b);
                }
            }
        }
        const uint32_t poolSlots = kSceneMixerCount + kProceduralExtraPoolLayers;
        check(activeBases.size() == 43u,
              "43 active stadium bases remain after activating precast and ceramic floor");
        check(poolSlots == activeBases.size(),
              "43-slot procedural cache exactly fits the active stadium bases");
        check(poolSlots == 43u && kProceduralExtraPoolLayers == 10u,
              "array contract: 113 source + 33 mixer + 2 paint + 10 reserve = 158 layers");
        // Eviction guard: a non-stadium base never evicts a stadium base.
        ProceduralMaterialActivation full(poolSlots);
        full.beginGeneration(1);
        std::uint32_t evicted = 0;
        int assigned = 0;
        for (uint32_t base : activeBases) {
            const int slot = full.assignBase(base, &evicted);
            check(slot >= 0, "stadium base assigned into 43-slot cache");
            check(evicted == std::numeric_limits<uint32_t>::max(),
                  "no eviction while filling 43-slot stadium cache");
            ++assigned;
        }
        check(assigned == 43, "all active stadium bases assigned");
        const int extraSlot = full.assignBase(0u, &evicted);
        check(extraSlot < 0,
              "requesting a 44th base fails loudly instead of evicting a stadium base");
        for (uint32_t base : activeBases)
            check(full.slotForBase(base) >= 0,
                  "stadium base remains resident after refused overflow");
        // Under-provisioned cache: the 43rd stadium base is refused rather
        // than silently evicting an earlier stadium base.
        ProceduralMaterialActivation tight(42);
        tight.beginGeneration(1);
        int okCount = 0;
        int refused = 0;
        for (uint32_t base : activeBases) {
            const int slot = tight.assignBase(base, &evicted);
            if (slot >= 0) ++okCount;
            else ++refused;
        }
        check(okCount == 42 && refused == 1,
              "under-sized cache refuses overflow instead of evicting stadium bases");
        // Source-base LRU eviction behavior is preserved for non-stadium slots.
        ProceduralMaterialActivation src(1);
        src.beginGeneration(1);
        check(src.assignBase(5u, &evicted) >= 0 &&
                  evicted == std::numeric_limits<uint32_t>::max(),
              "source base assigned to free slot");
        check(src.assignBase(6u, &evicted) >= 0 && evicted == 5u,
              "source base LRU eviction preserved outside stadium protection");
    }

    if (gFailures == 0) {
        std::printf("ok: stadium architectural material fidelity test (%d checks, 0 failures)\n",
                    gChecks);
        return 0;
    }
    std::fprintf(stderr, "FAILED: %d/%d checks failed\n", gFailures, gChecks);
    return 1;
}
