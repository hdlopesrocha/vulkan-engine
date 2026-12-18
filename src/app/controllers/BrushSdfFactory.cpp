#include "src/app/controllers/BrushSdfFactory.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <mutex>
#include <unordered_map>

#include "src/geometry/brushes/textureCoordinates/TriplanarMappingPainter.hpp"
#include "src/geometry/sdf/effects/PerlinCarveDistanceEffect.hpp"
#include "src/geometry/sdf/effects/PerlinDistortDistanceEffect.hpp"
#include "src/geometry/sdf/effects/RidgedNoiseCarveDistanceEffect.hpp"
#include "src/geometry/sdf/effects/RidgedNoiseDistortDistanceEffect.hpp"
#include "src/geometry/sdf/effects/SineDistortDistanceEffect.hpp"
#include "src/geometry/sdf/effects/VoronoiCarveDistanceEffect.hpp"
#include "src/geometry/octree/Octree.hpp"

namespace app::brush {

// Parsed-SVG cache for the SVG brush (sdfType 10). Keyed by the path as typed
// in the widget; failed loads are cached as null so a broken file logs once.
std::shared_ptr<const SvgShape> loadSvgShapeCached(const std::string& path,
                                                          std::string* error) {
    static std::mutex mutex;
    static std::unordered_map<std::string, std::shared_ptr<const SvgShape>> cache;
    static std::unordered_map<std::string, std::string> errors;
    std::lock_guard<std::mutex> lock(mutex);
    const auto it = cache.find(path);
    if (it != cache.end()) {
        if (error) *error = errors[path];
        return it->second;
    }
    SvgShape shape;
    std::string err;
    std::string resolved;
    if (!SvgShape::loadFromFileResolved(path, shape, err, &resolved)) {
        errors[path] = err;
        cache[path] = nullptr;
        if (error) *error = err;
        std::cerr << "[SvgBrush] " << err << std::endl;
        return nullptr;
    }
    auto shared = std::make_shared<const SvgShape>(std::move(shape));
    std::cout << "[SvgBrush] loaded '" << resolved << "': " << shared->contours.size()
              << " contours" << std::endl;
    errors[path].clear();
    cache[path] = shared;
    if (error) error->clear();
    return shared;
}

// Shared effect+apply: wraps func in the selected effect (if any) and applies to octree.
void applyBrushWithEffect(const BrushEntry& entry, SignedDistanceFunction& func,
                                 Octree& octree, const SignedDistanceOperation& op,
                                 const Transformation& model, const BrushPainter& brush,
                                 const Simplifier& simplifier,
                                 Octree::OctreeNodeDataHandler& updateHandler,
                                 Octree::OctreeNodeDataHandler& deleteHandler) {
    float minSize = entry.minSize;
    if (entry.useEffect) {
        switch (entry.effectType) {
            case 0: {
                PerlinDistortDistanceEffect effect(func,
                    entry.effectAmplitude, entry.effectFrequency,
                    glm::vec3(0), entry.effectBrightness, entry.effectContrast, model, minSize);
                octree.apply(op, effect, brush, TriplanarMappingPainter(), minSize, simplifier, updateHandler, deleteHandler);
                break;
            }
            case 1: {
                PerlinCarveDistanceEffect effect(func,
                    entry.effectAmplitude, entry.effectFrequency,
                    glm::vec3(0), entry.effectBrightness, entry.effectContrast, model, minSize);
                // Keep the brush's UI threshold in effect while the constructor
                // stays aligned with PerlinDistortDistanceEffect.
                effect.threshold = entry.effectThreshold;
                octree.apply(op, effect, brush, TriplanarMappingPainter(), minSize, simplifier, updateHandler, deleteHandler);
                break;
            }
            case 2: {
                SineDistortDistanceEffect effect(func,
                    entry.effectAmplitude, entry.effectFrequency, glm::vec3(0), model, minSize);
                octree.apply(op, effect, brush, TriplanarMappingPainter(), minSize, simplifier, updateHandler, deleteHandler);
                break;
            }
            case 3: {
                VoronoiCarveDistanceEffect effect(func,
                    entry.effectAmplitude, entry.effectCellSize,
                    glm::vec3(0), entry.effectBrightness, entry.effectContrast, model, minSize);
                octree.apply(op, effect, brush, TriplanarMappingPainter(), minSize, simplifier, updateHandler, deleteHandler);
                break;
            }
            case 4: {
                RidgedNoiseDistortDistanceEffect effect(func,
                    entry.effectAmplitude, entry.effectFrequency,
                    glm::vec3(0), entry.effectBrightness, entry.effectContrast,
                    model, minSize);
                octree.apply(op, effect, brush, TriplanarMappingPainter(), minSize, simplifier, updateHandler, deleteHandler);
                break;
            }
            case 5: {
                RidgedNoiseCarveDistanceEffect effect(func,
                    entry.effectAmplitude, entry.effectFrequency,
                    glm::vec3(0), entry.effectBrightness, entry.effectContrast,
                    model, minSize);
                // Keep the brush's UI threshold in effect while the
                // constructor stays aligned with the other carve effects.
                effect.threshold = entry.effectThreshold;
                octree.apply(op, effect, brush, TriplanarMappingPainter(), minSize, simplifier, updateHandler, deleteHandler);
                break;
            }
            default:
                octree.apply(op, func, brush, TriplanarMappingPainter(), minSize, simplifier, updateHandler, deleteHandler);
                break;
        }
    } else {
        octree.apply(op, func, brush, TriplanarMappingPainter(), minSize, simplifier, updateHandler, deleteHandler);
    }
}

// Bounds of one brush application (union of the current and, in sweep mode,
// the previous placement), padded for the optional effect displacement. Shared
// Bounds for one primitive (or its sweep trail), using the same fixed
// non-sweep placement the GPU preview sees. `sweepStart` is ignored when
// `entry.sweepMode` is off.
BoundingSphere brushEntryBounds(const BrushEntry& entry, const glm::vec3& sweepStart) {
    BoundingSphere s;
    s.center = entry.translate;
    s.radius = glm::length(entry.scale);
    BrushEntry noSweep = entry;
    noSweep.sweepMode = false;
    auto sphereFor = [&](const glm::vec3& where) {
        Transformation m(entry.scale, where, entry.rot);
        forEachBrushSDF(noSweep, m, where, entry.minSize, "[computeBrushBounds]",
            [&](SignedDistanceFunction& func) {
                BoundingSphere bs = func.getSphere(m, entry.minSize);
                if (bs.radius > 0.0f) s = bs;
                else { s.center = func.getCenter(); s.radius = glm::length(entry.scale); }
            });
    };
    sphereFor(entry.translate);
    if (entry.sweepMode) {
        const BoundingSphere current = s;
        sphereFor(sweepStart);
        const BoundingSphere prev = s;
        const glm::vec3 delta = current.center - prev.center;
        const float dist = glm::length(delta);
        const float radius = (dist + current.radius + prev.radius) * 0.5f;
        s.center = (dist < 1e-6f) ? current.center
            : prev.center + delta * ((radius - prev.radius) / dist);
        s.radius = radius;
    }
    return s;
}

BoundingSphere unionBoundingSpheres(const BoundingSphere& a, const BoundingSphere& b) {
    const glm::vec3 delta = b.center - a.center;
    const float dist = glm::length(delta);
    if (dist + b.radius <= a.radius) return a;
    if (dist + a.radius <= b.radius) return b;
    const float radius = 0.5f * (dist + a.radius + b.radius);
    const glm::vec3 center = (dist > 1e-6f)
        ? a.center + delta * ((radius - a.radius) / dist)
        : a.center;
    return BoundingSphere(center, radius);
}

// by the GPU preview and the undo history intersection tests.
void computeBrushBounds(const BrushEntry& entry, const glm::vec3& sweepStart,
                               glm::vec3& boundsCenter, float& boundsRadius) {
    BoundingSphere bounds = brushEntryBounds(entry, sweepStart);
    if (entry.useInterpolation) {
        const BrushEntry target = brushEntryFromTarget(entry.interpolationTarget);
        const glm::vec3 targetSweepStart = target.sweepMode ? target.previousTranslate
                                                            : target.translate;
        bounds = unionBoundingSpheres(bounds, brushEntryBounds(target, targetSweepStart));
    }
    if (entry.useEffect) {
        float pad = entry.effectAmplitude * 1.97f;
        if (entry.effectType == 2) pad = entry.effectAmplitude * 0.5f;
        else if (entry.effectType == 3) pad = std::abs(entry.effectAmplitude * entry.effectContrast);
        else if (entry.effectType == 4 || entry.effectType == 5) {
            pad = std::abs(entry.effectAmplitude) *
                  std::max(1.0f, std::abs(entry.effectContrast));
        }
        bounds.radius += pad;
    }
    boundsRadius = std::max(bounds.radius, 0.1f) * 1.05f;
    boundsCenter = bounds.center;
}


} // namespace app::brush
