#pragma once

#include <string>

#include "src/core/memory/GpuMemoryAccounting.hpp"
#include "src/core/memory/MemoryAccountingSnapshot.hpp"

// Human-readable and JSON diagnostics for the memory budget controller and
// existing dev-tool/Stats Widget. Kept dependency-free (CPU-only) so tests and
// headless tools can format the same snapshot.
class MemoryDiagnostics {
public:
    static std::string formatText(
        const MemoryAccountingSnapshot& snapshot,
        const GpuMemoryAccounting::Snapshot* gpu = nullptr);
    static std::string formatJson(
        const MemoryAccountingSnapshot& snapshot,
        const GpuMemoryAccounting::Snapshot* gpu = nullptr);
};
