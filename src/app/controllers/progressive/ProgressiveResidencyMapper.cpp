#include "src/app/controllers/progressive/ProgressiveResidencyMapper.hpp"

#include "src/geometry/octree/residency/ChunkPayloadKind.hpp"

namespace {

void setDiagnostic(ProgressiveResidencyMapping& out, const char* text) {
    out.diagnostic = text != nullptr ? text : "";
}

}  // namespace

ProgressiveResidencyMapping ProgressiveResidencyMapper::map(
    const ChunkKey& key, const ChunkResidencyRecord* record,
    std::uint64_t expectedRevision, ProgressiveGeometryEvidence evidence) {
    ProgressiveResidencyMapping out;
    out.key = key;
    if (record == nullptr) {
        out.availability = ProgressiveResidencyAvailability::MissingRecord;
        out.readiness = RefinementReadiness::Unknown;
        setDiagnostic(out, "chunk residency record is not registered");
        return out;
    }
    out.residency = record->residency;
    out.representation = record->representation;
    out.currentRevision = record->currentRevision;
    out.persistedRevision = record->persistedRevision;
    out.pendingDetach = record->pendingDetach ||
                        record->pendingPageOutPhase != ChunkPageOutPhase::None;
    out.loadInFlight = record->loadInFlight || record->pendingAttach ||
                       record->residency == ChunkResidencyState::Loading;

    if (expectedRevision != 0u && record->currentRevision != 0u &&
        record->currentRevision != expectedRevision &&
        record->residency == ChunkResidencyState::Resident) {
        out.availability = ProgressiveResidencyAvailability::StaleRevision;
        out.readiness = RefinementReadiness::StaleSource;
        setDiagnostic(out, "resident source revision differs from expected");
        return out;
    }

    switch (record->residency) {
        case ChunkResidencyState::Resident: {
            if (out.pendingDetach) {
                out.availability = ProgressiveResidencyAvailability::Unloading;
                out.readiness = RefinementReadiness::Loading;
                setDiagnostic(out, "resident chunk has pending page-out/detach");
                return out;
            }
            if (record->representation ==
                    ChunkRepresentationKind::NativeCompressed ||
                (record->representation != ChunkRepresentationKind::ExactOctree &&
                 record->hasPersistedFile &&
                 record->persistedKind == ChunkPayloadKind::SdfCmp01Native)) {
                out.availability =
                    ProgressiveResidencyAvailability::UnsupportedRepresentation;
                out.readiness = RefinementReadiness::InvalidData;
                setDiagnostic(out, "resident representation is not exact octree");
                return out;
            }
            if (!record->tree) {
                out.availability = ProgressiveResidencyAvailability::InvalidRecord;
                out.readiness = RefinementReadiness::InvalidData;
                setDiagnostic(out, "resident record has no octree source tree");
                return out;
            }
            out.availability =
                ProgressiveResidencyAvailability::ResidentExact;
            out.residentExact = true;
            out.readiness = RefinementReadiness::Unknown;
            switch (evidence) {
                case ProgressiveGeometryEvidence::Empty:
                    out.readiness = RefinementReadiness::ExactNonSurfaceEmpty;
                    break;
                case ProgressiveGeometryEvidence::Solid:
                    out.readiness = RefinementReadiness::ExactNonSurfaceSolid;
                    break;
                case ProgressiveGeometryEvidence::Surface:
                    out.readiness = RefinementReadiness::ExactSurface;
                    break;
                case ProgressiveGeometryEvidence::Unknown:
                    break;
            }
            setDiagnostic(out, "resident exact octree source");
            return out;
        }
        case ChunkResidencyState::Loading: {
            out.availability = ProgressiveResidencyAvailability::PageInLoading;
            out.readiness = RefinementReadiness::Loading;
            setDiagnostic(out, "page-in load is in flight");
            return out;
        }
        case ChunkResidencyState::Unloading: {
            out.availability = ProgressiveResidencyAvailability::Unloading;
            out.readiness = RefinementReadiness::Loading;
            setDiagnostic(out, "chunk is unloading; not available for capture");
            return out;
        }
        case ChunkResidencyState::PagedOut: {
            if (!record->hasPersistedFile) {
                out.availability =
                    ProgressiveResidencyAvailability::MissingPersisted;
                out.readiness = RefinementReadiness::Unknown;
                setDiagnostic(out, "paged-out chunk has no persisted source file");
                return out;
            }
            if (!record->persistedLosslessExact ||
                record->representation !=
                    ChunkRepresentationKind::ExactOctree ||
                record->persistedKind != ChunkPayloadKind::OctreeGzip) {
                out.availability =
                    ProgressiveResidencyAvailability::UnsupportedRepresentation;
                out.readiness = RefinementReadiness::InvalidData;
                setDiagnostic(out,
                              "persisted representation is not exact octree");
                return out;
            }
            if (expectedRevision != 0u && record->persistedRevision != 0u &&
                record->persistedRevision != expectedRevision) {
                out.availability = ProgressiveResidencyAvailability::StaleRevision;
                out.readiness = RefinementReadiness::StaleSource;
                setDiagnostic(out, "persisted revision is stale");
                return out;
            }
            out.availability = ProgressiveResidencyAvailability::PagedOutExact;
            out.hasPersistedExact = true;
            out.canRequestPageIn = true;
            out.readiness = evidence == ProgressiveGeometryEvidence::Surface
                                ? RefinementReadiness::KnownUnavailableSurface
                                : RefinementReadiness::Loading;
            setDiagnostic(out, "paged-out persisted exact octree source");
            return out;
        }
        case ChunkResidencyState::Failed: {
            if (record->lastLoadError.code == ChunkErrorCode::IoOpenFailed ||
                !record->hasPersistedFile) {
                out.availability =
                    ProgressiveResidencyAvailability::MissingPersisted;
                out.readiness = RefinementReadiness::Unknown;
                setDiagnostic(out, "failed chunk persisted file is missing");
                return out;
            }
            switch (record->lastLoadError.code) {
                case ChunkErrorCode::HeaderTruncated:
                case ChunkErrorCode::PayloadCorrupt:
                case ChunkErrorCode::PayloadTruncated:
                case ChunkErrorCode::PayloadChecksumMismatch:
                case ChunkErrorCode::InvalidSnapshot:
                case ChunkErrorCode::InvalidTopology:
                case ChunkErrorCode::HeaderInvalid:
                case ChunkErrorCode::HeaderChecksumMismatch:
                case ChunkErrorCode::SizeMismatch:
                case ChunkErrorCode::CompressionError:
                case ChunkErrorCode::DecompressionError:
                    out.availability =
                        ProgressiveResidencyAvailability::CorruptPersisted;
                    out.readiness = RefinementReadiness::InvalidData;
                    setDiagnostic(out, "failed chunk persisted payload corrupt");
                    return out;
                default:
                    break;
            }
            if (record->persistedKind != ChunkPayloadKind::OctreeGzip) {
                out.availability =
                    ProgressiveResidencyAvailability::MissingPersisted;
                out.readiness = RefinementReadiness::Unknown;
                setDiagnostic(out, "failed chunk has no persisted exact file");
                return out;
            }
            if (!record->persistedLosslessExact ||
                record->representation !=
                    ChunkRepresentationKind::ExactOctree) {
                out.availability =
                    ProgressiveResidencyAvailability::UnsupportedRepresentation;
                out.readiness = RefinementReadiness::InvalidData;
                setDiagnostic(out, "failed chunk representation is not exact");
                return out;
            }
            out.availability =
                ProgressiveResidencyAvailability::FailedRetryable;
            out.hasPersistedExact = true;
            out.canRequestPageIn = true;
            out.readiness =
                evidence == ProgressiveGeometryEvidence::Surface
                    ? RefinementReadiness::KnownUnavailableSurface
                    : RefinementReadiness::Loading;
            setDiagnostic(out, "failed load retains persisted exact source");
            return out;
        }
    }
    out.availability = ProgressiveResidencyAvailability::InvalidRecord;
    out.readiness = RefinementReadiness::InvalidData;
    setDiagnostic(out, "invalid residency state");
    return out;
}

ProgressiveResidencyMapping ProgressiveResidencyMapper::mapFromManager(
    const ChunkResidencyManager& manager, const ChunkKey& key,
    std::uint64_t expectedRevision, ProgressiveGeometryEvidence evidence) {
    ChunkResidencyRecord record;
    if (!manager.record(key, record)) {
        return map(key, nullptr, expectedRevision, evidence);
    }
    return map(key, &record, expectedRevision, evidence);
}
