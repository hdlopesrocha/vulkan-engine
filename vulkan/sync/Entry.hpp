#pragma once

#include <cstdint>

// One retained submission record in the SubmissionTracker ring. The record is
// plain data (no behaviour), so it stays header-only; the ring that owns it is
// SubmissionTracker.hpp.
namespace SubmissionTracker {

struct Entry {
    uint64_t seq;
    uint64_t wallMs;      // steady-clock ms since process start (relative order)
    uint64_t wallClockS;  // system-clock epoch seconds (correlates with dmesg/journalctl)
    char tag[24];
};

} // namespace SubmissionTracker
