# `src/render/gpu/sync/`

Cross-thread diagnostics for queue submissions. Two header-only files keep a fixed-size ring of recently submitted jobs, tagged at the submit site: `Entry.hpp` owns the record and `SubmissionTracker.hpp` owns the ring functions. When a fence or frame-timeline wait stalls (the amdgpu watchdog range), `dump()` prints the ring oldest-first with both steady-clock milliseconds and system-clock seconds, so a hang can be matched against `dmesg` / `journalctl`.

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
|---|---|
| `Entry.hpp` | `SubmissionTracker::Entry`: one retained submission record (sequence, steady-clock ms, system-clock seconds, 24-byte tag). Plain data, no behaviour. |
| `SubmissionTracker.hpp` | Header-only 128-entry ring over `Entry`: `record(tag)` claims the next slot, `dump()` writes the retained entries to unbuffered `stderr`. |

## Notes

- Tags are copied into a 24-byte field; use short stable names (`frame`, `upload`, `async-q`, `single`).
- Entries are claimed with an atomic index and written by the submitting thread; `dump()` is a debug path and does not stop the world.
- Used by `VulkanApp` on frame-timeline timeouts and by `streaming::UploadManager` for transfer submissions.
- The ring is diagnostic only: it never participates in synchronization or lifetime decisions.
