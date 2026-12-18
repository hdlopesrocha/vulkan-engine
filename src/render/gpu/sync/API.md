# `src/render/gpu/sync/` API

Cross-thread diagnostic ring of recent queue submissions used to attribute GPU stalls.

## Classes

This folder declares no classes.

## Structs and enums

| Type | Header | Fields / values | Notes |
|---|---|---|---|
| `SubmissionTracker::Entry` | `Entry.hpp` | `uint64_t seq`; `uint64_t wallMs`; `uint64_t wallClockS`; `char tag[24]` | One retained submission record. `wallMs` is steady-clock milliseconds since process start; `wallClockS` is system-clock epoch seconds for `dmesg`/`journalctl` correlation. |
| `SubmissionTracker::kEntries` | `SubmissionTracker.hpp` | `inline constexpr uint32_t kEntries = 128` | Ring capacity. |

`Entry` is plain data and stays header-only in `Entry.hpp` (one public type per header); `SubmissionTracker.hpp` includes it and owns the ring functions and constants.

## Free functions

All functions live in `namespace SubmissionTracker` and are header-inline in `SubmissionTracker.hpp`.

- `uint64_t record(const char* tag)` — claims the next slot, copies `tag` into the 24-byte field, stamps both clocks and returns the sequence number.
- `void dump()` — prints retained entries oldest-first to unbuffered `std::cerr` with sequence, steady-clock ms, system-clock seconds and tag.
- `std::atomic<uint32_t>& index()` — process-wide ring index accessor.
- `Entry* entries()` — process-wide `kEntries` array accessor.
- `std::atomic<uint64_t>& seqCounter()` — process-wide submission sequence counter accessor.

## Contracts

- Producers call `record(tag)` from the submitting thread; tags are truncated to 24 bytes, so use short stable names (`frame`, `upload`, `async-q`, `single`).
- Entries are claimed with an atomic index and written without a lock; `dump()` is a debug path and does not stop the world.
- The ring is diagnostic only: it never participates in synchronization or lifetime decisions, and entries may be overwritten by later submissions.
- Used by `VulkanApp` on frame-timeline timeouts and by `streaming::UploadManager` for transfer submissions.
- Related APIs: [`../core/API.md`](../core/API.md), [`../streaming/API.md`](../streaming/API.md), [`../README.md`](../README.md).
