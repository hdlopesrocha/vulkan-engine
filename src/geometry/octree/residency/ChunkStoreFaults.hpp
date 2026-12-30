#pragma once

#include <cstdint>

// Optional deterministic fault-injection controls for CPU tests. Production
// code passes nullptr. Fields are one-shot flags consumed by ChunkStore's
// POSIX file paths: the fault is reported through a typed ChunkError and the
// temporary file is cleaned up (except a post-rename directory sync failure,
// where the complete new final file is already visible but reported non-durable).
struct ChunkStoreFaults {
    bool failTempCreate = false;
    bool failWrite = false;
    std::int64_t failWriteAfterBytes = -1;
    bool failFileFsync = false;
    bool failClose = false;
    bool failRename = false;
    bool failDirectoryFsync = false;
    bool failManifestWrite = false;
};
