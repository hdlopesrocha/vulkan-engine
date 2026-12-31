#include "src/geometry/octree/raymarch/progressive/ParentFallbackPolicy.hpp"

ParentFallbackDisposition ParentFallbackPolicy::classify(
    RefinementReadiness readiness) {
    switch (readiness) {
        case RefinementReadiness::ExactSurface:
            return ParentFallbackDisposition::StoreExactSurfaceChild;
        case RefinementReadiness::ExactNonSurfaceEmpty:
            return ParentFallbackDisposition::EncodeExactEmptyChild;
        case RefinementReadiness::ExactNonSurfaceSolid:
            return ParentFallbackDisposition::EncodeExactSolidChild;
        case RefinementReadiness::KnownUnavailableSurface:
            return ParentFallbackDisposition::
                ParentFieldFallbackProgressiveUnavailable;
        case RefinementReadiness::Loading:
            return ParentFallbackDisposition::DeferLoading;
        case RefinementReadiness::Unknown:
            return ParentFallbackDisposition::DeferUnknown;
        case RefinementReadiness::StaleSource:
            return ParentFallbackDisposition::RejectStale;
        case RefinementReadiness::InvalidData:
            return ParentFallbackDisposition::RejectInvalid;
    }
    return ParentFallbackDisposition::RejectInvalid;
}

bool ParentFallbackPolicy::isCompleteAndPublishable(
    RefinementReadiness readiness) {
    return isCompleteChildClassification(readiness);
}

bool ParentFallbackPolicy::usesParentFieldFallback(
    RefinementReadiness readiness) {
    return readiness == RefinementReadiness::KnownUnavailableSurface;
}

bool ParentFallbackPolicy::canEncodeAsNonSurface(
    RefinementReadiness readiness) {
    return readiness == RefinementReadiness::ExactNonSurfaceEmpty ||
           readiness == RefinementReadiness::ExactNonSurfaceSolid;
}

ParentFallbackDisposition ParentFallbackPolicy::nodeCapPruned() {
    return ParentFallbackDisposition::ParentFieldFallbackNodeCapPruned;
}

SpaceType ParentFallbackPolicy::nonSurfaceType(
    RefinementReadiness readiness) {
    return readiness == RefinementReadiness::ExactNonSurfaceSolid
               ? SpaceType::Solid
               : SpaceType::Empty;
}
