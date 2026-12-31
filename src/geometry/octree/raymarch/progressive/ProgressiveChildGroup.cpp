#include "src/geometry/octree/raymarch/progressive/ProgressiveChildGroup.hpp"

#include <set>

namespace {

void setDiagnostic(ProgressiveDiagnostic* diagnostic, ProgressiveStatus status,
                   std::int32_t slot,
                   const WorkIdentity& identity = WorkIdentity{}) {
    if (diagnostic) {
        diagnostic->clear();
        diagnostic->status = status;
        diagnostic->identity = identity;
        diagnostic->slot = slot;
    }
}

}  // namespace

bool ProgressiveChildGroup::complete() const {
    if (!expanded) return false;
    std::set<WorkIdentity> exactChildIdentities;
    for (std::size_t slot = 0; slot < 8; ++slot) {
        const RefinementReadiness readiness = slotReadiness[slot];
        if (!isCompleteChildClassification(readiness)) return false;
        if (readiness == RefinementReadiness::ExactSurface) {
            if (!slotChild[slot] || !slotChild[slot]->valid()) return false;
        } else if (slotChild[slot]) {
            return false;
        }
    }
    return true;
}

std::uint8_t ProgressiveChildGroup::surfaceChildMask() const {
    std::uint8_t mask = 0u;
    for (std::size_t slot = 0; slot < 8; ++slot) {
        if (slotReadiness[slot] == RefinementReadiness::ExactSurface)
            mask |= static_cast<std::uint8_t>(1u << slot);
    }
    return mask;
}

std::uint8_t ProgressiveChildGroup::fallbackMask() const {
    std::uint8_t mask = 0u;
    for (std::size_t slot = 0; slot < 8; ++slot) {
        if (slotReadiness[slot] == RefinementReadiness::KnownUnavailableSurface)
            mask |= static_cast<std::uint8_t>(1u << slot);
    }
    return mask;
}

std::array<std::uint8_t, 8> ProgressiveChildGroup::childTypeCodes() const {
    // Existing shader SpaceType numeric values: Empty=0, Surface=1, Solid=2.
    std::array<std::uint8_t, 8> codes{};
    for (std::size_t slot = 0; slot < 8; ++slot) {
        switch (slotReadiness[slot]) {
            case RefinementReadiness::ExactNonSurfaceEmpty:
                codes[slot] = 0u;
                break;
            case RefinementReadiness::ExactNonSurfaceSolid:
                codes[slot] = 2u;
                break;
            case RefinementReadiness::ExactSurface:
            case RefinementReadiness::KnownUnavailableSurface:
                codes[slot] = 1u;
                break;
            default:
                codes[slot] = 0u;
                break;
        }
    }
    return codes;
}

ProgressiveStatus ProgressiveChildGroup::validateStructure(
    ProgressiveDiagnostic* diagnostic) const {
    if (!parent.valid()) {
        setDiagnostic(diagnostic, ProgressiveStatus::InvalidParent, -1);
        return ProgressiveStatus::InvalidParent;
    }
    if (!expanded) {
        setDiagnostic(diagnostic, ProgressiveStatus::IncompleteChildGroup, -1);
        return ProgressiveStatus::IncompleteChildGroup;
    }
    std::set<WorkIdentity> exactChildIdentities;
    for (std::size_t slot = 0; slot < 8; ++slot) {
        const RefinementReadiness readiness = slotReadiness[slot];
        if (readiness == RefinementReadiness::Loading ||
            readiness == RefinementReadiness::Unknown) {
            setDiagnostic(diagnostic, ProgressiveStatus::IncompleteChildGroup,
                          static_cast<std::int32_t>(slot));
            return ProgressiveStatus::IncompleteChildGroup;
        }
        if (readiness == RefinementReadiness::StaleSource) {
            setDiagnostic(diagnostic, ProgressiveStatus::StaleChildSource,
                          static_cast<std::int32_t>(slot));
            return ProgressiveStatus::StaleChildSource;
        }
        if (readiness == RefinementReadiness::InvalidData) {
            setDiagnostic(diagnostic, ProgressiveStatus::InvalidChildData,
                          static_cast<std::int32_t>(slot));
            return ProgressiveStatus::InvalidChildData;
        }
        if (readiness == RefinementReadiness::ExactSurface) {
            if (!slotChild[slot] || !slotChild[slot]->valid()) {
                setDiagnostic(diagnostic,
                              ProgressiveStatus::UnknownChildClassification,
                              static_cast<std::int32_t>(slot));
                return ProgressiveStatus::UnknownChildClassification;
            }
            if (slotChild[slot]->layerId() != parent.layerId()) {
                setDiagnostic(diagnostic, ProgressiveStatus::InvalidChildMorton,
                              static_cast<std::int32_t>(slot),
                              *slotChild[slot]);
                return ProgressiveStatus::InvalidChildMorton;
            }
            if (!exactChildIdentities.insert(*slotChild[slot]).second) {
                setDiagnostic(diagnostic, ProgressiveStatus::DuplicateChildSlot,
                              static_cast<std::int32_t>(slot),
                              *slotChild[slot]);
                return ProgressiveStatus::DuplicateChildSlot;
            }
        } else if (slotChild[slot]) {
            setDiagnostic(diagnostic, ProgressiveStatus::InvalidChildGroup,
                          static_cast<std::int32_t>(slot));
            return ProgressiveStatus::InvalidChildGroup;
        }
    }
    setDiagnostic(diagnostic, ProgressiveStatus::Ok, -1);
    return ProgressiveStatus::Ok;
}
