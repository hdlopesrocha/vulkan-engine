#include "src/core/memory/MemoryDiagnostics.hpp"

#include <iomanip>
#include <sstream>

#include "src/core/memory/MemoryCategory.hpp"
#include "src/core/memory/MemoryPressureLevel.hpp"
#include "src/core/memory/MemorySubsystem.hpp"

namespace {

std::string mb(std::uint64_t bytes) {
    std::ostringstream out;
    out << std::fixed << std::setprecision(2)
        << static_cast<double>(bytes) / (1024.0 * 1024.0);
    return out.str();
}

void appendJsonString(std::ostringstream& out, const std::string& value) {
    out << '"';
    for (char c : value) {
        switch (c) {
            case '"': out << "\\\""; break;
            case '\\': out << "\\\\"; break;
            case '\n': out << "\\n"; break;
            case '\r': out << "\\r"; break;
            case '\t': out << "\\t"; break;
            default:
                if (static_cast<unsigned char>(c) < 0x20)
                    out << '?';
                else
                    out << c;
        }
    }
    out << '"';
}

void appendJsonString(std::ostringstream& out, const char* value) {
    appendJsonString(out, std::string(value ? value : ""));
}

} // namespace

std::string MemoryDiagnostics::formatText(
    const MemoryAccountingSnapshot& snapshot,
    const GpuMemoryAccounting::Snapshot* gpu) {
    std::ostringstream out;
    out << "Memory pressure: "
        << memoryPressureLevelName(snapshot.pressure)
        << " (" << std::fixed << std::setprecision(1)
        << snapshot.pressureRatio * 100.0 << "% of usable budget)\n";
    out << "CPU allocated: " << mb(snapshot.cpuAllocatedBytes)
        << " MiB / budget " << mb(snapshot.cpuBudgetBytes)
        << " MiB (usable " << mb(snapshot.cpuUsableBytes)
        << " MiB), pending " << mb(snapshot.pendingAdmissionBytes)
        << " MiB\n";
    out << "  authoritative " << mb(snapshot.authoritativeBytes)
        << " MiB, reconstructible " << mb(snapshot.reconstructibleBytes)
        << " MiB, transient " << mb(snapshot.transientBytes)
        << " MiB, peak " << mb(snapshot.peakAllocatedBytes)
        << " MiB, allocations " << snapshot.allocationCount
        << " / frees " << snapshot.deallocationCount << "\n";
    out << "GPU allocated: " << mb(snapshot.gpuAllocatedBytes)
        << " MiB / budget " << mb(snapshot.gpuBudgetBytes)
        << " MiB (usable " << mb(snapshot.gpuUsableBytes) << " MiB)\n";
    if (gpu) {
        out << "  driver heap " << mb(gpu->driverHeapUsageBytes)
            << " / " << mb(gpu->driverHeapBudgetBytes)
            << " MiB, tracked " << mb(gpu->trackedAllocatedBytes)
            << " MiB, pending destruction "
            << mb(gpu->pendingDestructionBytes)
            << " MiB, staging " << mb(gpu->stagingInUseBytes)
            << "/" << mb(gpu->stagingCapacityBytes)
            << " MiB, uploads in flight " << gpu->uploadsInFlight << "\n";
    }
    out << "Admission: granted " << snapshot.admissionGranted
        << ", deferred " << snapshot.admissionDeferred
        << ", reduced " << snapshot.admissionReduced
        << ", evicted " << snapshot.admissionEvicted
        << ", failed " << snapshot.admissionFailed
        << "; eviction count " << snapshot.evictionCount
        << ", evicted " << mb(snapshot.evictedBytes) << " MiB\n";
    out << "Host: total " << mb(snapshot.hostTotalBytes)
        << " MiB, available " << mb(snapshot.hostAvailableBytes)
        << " MiB, process RSS " << mb(snapshot.processResidentBytes)
        << " MiB" << (snapshot.hostMemoryReliable ? "" : " (unreliable)")
        << "\n";
    out << "Subsystems:\n";
    for (const auto& entry : snapshot.subsystems) {
        if (entry.usage.allocatedBytes == 0 && entry.usage.reservedBytes == 0)
            continue;
        out << "  " << memorySubsystemName(entry.subsystem) << ": "
            << mb(entry.usage.allocatedBytes) << " MiB allocated, "
            << mb(entry.usage.usedBytes) << " MiB used, "
            << mb(entry.usage.reservedBytes) << " MiB reserved\n";
    }
    if (!snapshot.regions.empty()) {
        out << "Regions:\n";
        for (const auto& region : snapshot.regions) {
            out << "  region " << region.region << " ("
                << memorySubsystemKey(region.subsystem) << "): "
                << mb(region.usage.allocatedBytes) << " MiB";
            if (region.regionLimitBytes > 0)
                out << " / limit " << mb(region.regionLimitBytes) << " MiB";
            out << "\n";
        }
    }
    if (!snapshot.caches.empty()) {
        out << "Reconstructible caches:\n";
        for (const auto& cache : snapshot.caches) {
            out << "  " << (cache.name ? cache.name : "cache") << " ["
                << memorySubsystemKey(cache.subsystem) << "]: "
                << mb(cache.bytes) << " MiB, reclaimable "
                << mb(cache.reclaimableBytes) << " MiB, entries "
                << cache.entries << "\n";
        }
    }
    if (!snapshot.lastDiagnostic.empty())
        out << "Last diagnostic: " << snapshot.lastDiagnostic << "\n";
    return out.str();
}

std::string MemoryDiagnostics::formatJson(
    const MemoryAccountingSnapshot& snapshot,
    const GpuMemoryAccounting::Snapshot* gpu) {
    std::ostringstream out;
    out << "{";
    out << "\"pressure\":\""
        << memoryPressureLevelKey(snapshot.pressure) << "\",";
    out << "\"pressureRatio\":" << snapshot.pressureRatio << ",";
    out << "\"cpuAllocatedBytes\":" << snapshot.cpuAllocatedBytes << ",";
    out << "\"cpuBudgetBytes\":" << snapshot.cpuBudgetBytes << ",";
    out << "\"cpuUsableBytes\":" << snapshot.cpuUsableBytes << ",";
    out << "\"gpuAllocatedBytes\":" << snapshot.gpuAllocatedBytes << ",";
    out << "\"gpuBudgetBytes\":" << snapshot.gpuBudgetBytes << ",";
    out << "\"gpuUsableBytes\":" << snapshot.gpuUsableBytes << ",";
    out << "\"totalAllocatedBytes\":" << snapshot.allocatedBytes << ",";
    out << "\"usedBytes\":" << snapshot.usedBytes << ",";
    out << "\"reservedBytes\":" << snapshot.reservedBytes << ",";
    out << "\"peakAllocatedBytes\":" << snapshot.peakAllocatedBytes << ",";
    out << "\"peakUsedBytes\":" << snapshot.peakUsedBytes << ",";
    out << "\"allocationCount\":" << snapshot.allocationCount << ",";
    out << "\"deallocationCount\":" << snapshot.deallocationCount << ",";
    out << "\"pendingAdmissionBytes\":" << snapshot.pendingAdmissionBytes << ",";
    out << "\"authoritativeBytes\":" << snapshot.authoritativeBytes << ",";
    out << "\"reconstructibleBytes\":" << snapshot.reconstructibleBytes << ",";
    out << "\"transientBytes\":" << snapshot.transientBytes << ",";
    out << "\"sharedBytesSaved\":" << snapshot.sharedBytesSaved << ",";
    out << "\"admission\":{";
    out << "\"granted\":" << snapshot.admissionGranted << ",";
    out << "\"deferred\":" << snapshot.admissionDeferred << ",";
    out << "\"reduced\":" << snapshot.admissionReduced << ",";
    out << "\"evicted\":" << snapshot.admissionEvicted << ",";
    out << "\"failed\":" << snapshot.admissionFailed << "},";
    out << "\"evictionCount\":" << snapshot.evictionCount << ",";
    out << "\"evictedBytes\":" << snapshot.evictedBytes << ",";
    out << "\"host\":{\"reliable\":" << (snapshot.hostMemoryReliable ? "true" : "false")
        << ",\"totalBytes\":" << snapshot.hostTotalBytes
        << ",\"availableBytes\":" << snapshot.hostAvailableBytes
        << ",\"processResidentBytes\":" << snapshot.processResidentBytes << "},";
    out << "\"categories\":[";
    bool first = true;
    for (const auto& entry : snapshot.categories) {
        if (!first) out << ",";
        first = false;
        out << "{\"key\":\"" << memoryCategoryKey(entry.category)
            << "\",\"allocated\":" << entry.usage.allocatedBytes
            << ",\"used\":" << entry.usage.usedBytes
            << ",\"reserved\":" << entry.usage.reservedBytes << "}";
    }
    out << "],\"subsystems\":[";
    first = true;
    for (const auto& entry : snapshot.subsystems) {
        if (!first) out << ",";
        first = false;
        out << "{\"key\":\"" << memorySubsystemKey(entry.subsystem)
            << "\",\"allocated\":" << entry.usage.allocatedBytes
            << ",\"used\":" << entry.usage.usedBytes
            << ",\"reserved\":" << entry.usage.reservedBytes << "}";
    }
    out << "],\"regions\":[";
    first = true;
    for (const auto& region : snapshot.regions) {
        if (!first) out << ",";
        first = false;
        out << "{\"id\":" << region.region << ",\"subsystem\":\""
            << memorySubsystemKey(region.subsystem)
            << "\",\"allocated\":" << region.usage.allocatedBytes
            << ",\"limit\":" << region.regionLimitBytes << "}";
    }
    out << "],\"caches\":[";
    first = true;
    for (const auto& cache : snapshot.caches) {
        if (!first) out << ",";
        first = false;
        out << "{\"name\":";
        appendJsonString(out, cache.name ? cache.name : "");
        out << ",\"subsystem\":\"" << memorySubsystemKey(cache.subsystem)
            << "\",\"bytes\":" << cache.bytes
            << ",\"reclaimable\":" << cache.reclaimableBytes
            << ",\"entries\":" << cache.entries << "}";
    }
    out << "],\"lastDiagnostic\":";
    appendJsonString(out, snapshot.lastDiagnostic);
    if (gpu) {
        out << ",\"gpu\":{\"trackedAllocatedBytes\":" << gpu->trackedAllocatedBytes
            << ",\"pendingDestructionBytes\":" << gpu->pendingDestructionBytes
            << ",\"driverHeapUsageBytes\":" << gpu->driverHeapUsageBytes
            << ",\"driverHeapBudgetBytes\":" << gpu->driverHeapBudgetBytes
            << ",\"driverHeapSizeBytes\":" << gpu->driverHeapSizeBytes
            << ",\"driverBudgetKnown\":" << (gpu->driverBudgetKnown ? "true" : "false")
            << ",\"stagingCapacityBytes\":" << gpu->stagingCapacityBytes
            << ",\"stagingInUseBytes\":" << gpu->stagingInUseBytes
            << ",\"uploadsInFlight\":" << gpu->uploadsInFlight << "}";
    }
    out << "}";
    return out.str();
}
