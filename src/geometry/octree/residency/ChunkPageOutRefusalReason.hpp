#pragma once

#include <cstdint>

enum class ChunkPageOutRefusalReason : std::uint8_t {
    None = 0,
    NotRegistered,
    NotResident,
    RootOrSkeleton,
    ParentAnchorMissing,
    NotPersisted,
    PersistedRevisionMismatch,
    Dirty,
    SavingInFlight,
    LoadingInFlight,
    Unloading,
    Pinned,
    ActiveUsers,
    ReaderGuard,
    ExternalConsumerGateMissing,
    ExternalConsumerNotQuiescent,
    RepresentationNotExact,
    StaleGeneration,
    TreeUnavailable,
    InternalError,
    SceneServedByServer,
    PageOutCancelled,
    ExternalConsumerUnavailable,
    Count
};

inline constexpr std::size_t kChunkPageOutRefusalReasonCount =
    static_cast<std::size_t>(ChunkPageOutRefusalReason::Count);

inline constexpr const char* chunkPageOutRefusalReasonName(
    ChunkPageOutRefusalReason reason) {
    switch (reason) {
        case ChunkPageOutRefusalReason::None: return "None";
        case ChunkPageOutRefusalReason::NotRegistered: return "NotRegistered";
        case ChunkPageOutRefusalReason::NotResident: return "NotResident";
        case ChunkPageOutRefusalReason::RootOrSkeleton: return "RootOrSkeleton";
        case ChunkPageOutRefusalReason::ParentAnchorMissing:
            return "ParentAnchorMissing";
        case ChunkPageOutRefusalReason::NotPersisted: return "NotPersisted";
        case ChunkPageOutRefusalReason::PersistedRevisionMismatch:
            return "PersistedRevisionMismatch";
        case ChunkPageOutRefusalReason::Dirty: return "Dirty";
        case ChunkPageOutRefusalReason::SavingInFlight: return "SavingInFlight";
        case ChunkPageOutRefusalReason::LoadingInFlight: return "LoadingInFlight";
        case ChunkPageOutRefusalReason::Unloading: return "Unloading";
        case ChunkPageOutRefusalReason::Pinned: return "Pinned";
        case ChunkPageOutRefusalReason::ActiveUsers: return "ActiveUsers";
        case ChunkPageOutRefusalReason::ReaderGuard: return "ReaderGuard";
        case ChunkPageOutRefusalReason::ExternalConsumerGateMissing:
            return "ExternalConsumerGateMissing";
        case ChunkPageOutRefusalReason::ExternalConsumerNotQuiescent:
            return "ExternalConsumerNotQuiescent";
        case ChunkPageOutRefusalReason::RepresentationNotExact:
            return "RepresentationNotExact";
        case ChunkPageOutRefusalReason::StaleGeneration:
            return "StaleGeneration";
        case ChunkPageOutRefusalReason::TreeUnavailable:
            return "TreeUnavailable";
        case ChunkPageOutRefusalReason::InternalError: return "InternalError";
        case ChunkPageOutRefusalReason::SceneServedByServer:
            return "SceneServedByServer";
        case ChunkPageOutRefusalReason::PageOutCancelled:
            return "PageOutCancelled";
        case ChunkPageOutRefusalReason::ExternalConsumerUnavailable:
            return "ExternalConsumerUnavailable";
        case ChunkPageOutRefusalReason::Count: break;
    }
    return "Unknown";
}
