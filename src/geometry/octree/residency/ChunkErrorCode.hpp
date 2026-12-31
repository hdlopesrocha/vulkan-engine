#pragma once

#include <cstdint>

// Typed error codes for chunk storage, codec validation and pager operations.
// The storage layer never reports a failure only through a bool: callers can
// inspect the code, the affected ChunkKey, the revision and a descriptive
// message.
enum class ChunkErrorCode : std::uint32_t {
    Ok = 0,
    InvalidArgument,
    UnknownSource,
    AlreadyRegistered,
    ManifestInvalid,
    ManifestVersionUnsupported,
    ChunkNotFound,
    HeaderTruncated,
    HeaderInvalid,
    HeaderChecksumMismatch,
    UnsupportedContainerVersion,
    UnsupportedFlags,
    UnsupportedPayloadKind,
    UnsupportedCodec,
    UnsupportedPayloadVersion,
    IdentityMismatch,
    LayerMismatch,
    WorldMismatch,
    KeyMismatch,
    BoundsMismatch,
    SizeMismatch,
    SizeOverflow,
    SizeLimitExceeded,
    NodeCountLimitExceeded,
    PayloadTruncated,
    PayloadCorrupt,
    PayloadChecksumMismatch,
    CompressionError,
    DecompressionError,
    InvalidSnapshot,
    InvalidTopology,
    LoadStale,
    StaleRevision,
    Cancelled,
    QueueFull,
    MemoryBudgetUnavailable,
    PagerStopped,
    IoOpenFailed,
    IoWriteFailed,
    IoFsyncFailed,
    IoCloseFailed,
    IoRenameFailed,
    IoDirectorySyncFailed,
    PublicationGuardRejected,
    InvalidState,
    UnsupportedOperation,
    InternalError,
    Deferred
};

inline constexpr const char* chunkErrorCodeName(ChunkErrorCode code) {
    switch (code) {
        case ChunkErrorCode::Ok: return "Ok";
        case ChunkErrorCode::InvalidArgument: return "InvalidArgument";
        case ChunkErrorCode::UnknownSource: return "UnknownSource";
        case ChunkErrorCode::AlreadyRegistered: return "AlreadyRegistered";
        case ChunkErrorCode::ManifestInvalid: return "ManifestInvalid";
        case ChunkErrorCode::ManifestVersionUnsupported: return "ManifestVersionUnsupported";
        case ChunkErrorCode::ChunkNotFound: return "ChunkNotFound";
        case ChunkErrorCode::HeaderTruncated: return "HeaderTruncated";
        case ChunkErrorCode::HeaderInvalid: return "HeaderInvalid";
        case ChunkErrorCode::HeaderChecksumMismatch: return "HeaderChecksumMismatch";
        case ChunkErrorCode::UnsupportedContainerVersion: return "UnsupportedContainerVersion";
        case ChunkErrorCode::UnsupportedFlags: return "UnsupportedFlags";
        case ChunkErrorCode::UnsupportedPayloadKind: return "UnsupportedPayloadKind";
        case ChunkErrorCode::UnsupportedCodec: return "UnsupportedCodec";
        case ChunkErrorCode::UnsupportedPayloadVersion: return "UnsupportedPayloadVersion";
        case ChunkErrorCode::IdentityMismatch: return "IdentityMismatch";
        case ChunkErrorCode::LayerMismatch: return "LayerMismatch";
        case ChunkErrorCode::WorldMismatch: return "WorldMismatch";
        case ChunkErrorCode::KeyMismatch: return "KeyMismatch";
        case ChunkErrorCode::BoundsMismatch: return "BoundsMismatch";
        case ChunkErrorCode::SizeMismatch: return "SizeMismatch";
        case ChunkErrorCode::SizeOverflow: return "SizeOverflow";
        case ChunkErrorCode::SizeLimitExceeded: return "SizeLimitExceeded";
        case ChunkErrorCode::NodeCountLimitExceeded: return "NodeCountLimitExceeded";
        case ChunkErrorCode::PayloadTruncated: return "PayloadTruncated";
        case ChunkErrorCode::PayloadCorrupt: return "PayloadCorrupt";
        case ChunkErrorCode::PayloadChecksumMismatch: return "PayloadChecksumMismatch";
        case ChunkErrorCode::CompressionError: return "CompressionError";
        case ChunkErrorCode::DecompressionError: return "DecompressionError";
        case ChunkErrorCode::InvalidSnapshot: return "InvalidSnapshot";
        case ChunkErrorCode::InvalidTopology: return "InvalidTopology";
        case ChunkErrorCode::LoadStale: return "LoadStale";
        case ChunkErrorCode::StaleRevision: return "StaleRevision";
        case ChunkErrorCode::Cancelled: return "Cancelled";
        case ChunkErrorCode::QueueFull: return "QueueFull";
        case ChunkErrorCode::MemoryBudgetUnavailable: return "MemoryBudgetUnavailable";
        case ChunkErrorCode::PagerStopped: return "PagerStopped";
        case ChunkErrorCode::IoOpenFailed: return "IoOpenFailed";
        case ChunkErrorCode::IoWriteFailed: return "IoWriteFailed";
        case ChunkErrorCode::IoFsyncFailed: return "IoFsyncFailed";
        case ChunkErrorCode::IoCloseFailed: return "IoCloseFailed";
        case ChunkErrorCode::IoRenameFailed: return "IoRenameFailed";
        case ChunkErrorCode::IoDirectorySyncFailed: return "IoDirectorySyncFailed";
        case ChunkErrorCode::PublicationGuardRejected: return "PublicationGuardRejected";
        case ChunkErrorCode::InvalidState: return "InvalidState";
        case ChunkErrorCode::UnsupportedOperation: return "UnsupportedOperation";
        case ChunkErrorCode::InternalError: return "InternalError";
        case ChunkErrorCode::Deferred: return "Deferred";
    }
    return "UnknownError";
}
