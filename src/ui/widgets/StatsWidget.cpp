#include "src/ui/widgets/StatsWidget.hpp"

#include <imgui.h>
#include <vulkan/vulkan.h>

#include "src/ui/widgets/components/WindowGuard.hpp"
#include "src/render/scene/SceneRenderer.hpp"
#include "src/render/passes/solid/SolidRenderer.hpp"
#include "src/render/passes/vegetation/VegetationRenderer.hpp"

StatsWidget::StatsWidget(const StatsOverlayData* data,
                         CompressionStatsProvider compressionStats)
    : Widget("Performance Stats", WidgetCategory::Diagnostics, u8"\uf05a"),
      data_(data),
      compressionStats_(std::move(compressionStats)) {
    open_ = true;
}

void StatsWidget::render() {
    if (!data_ || !data_->renderer) return;
    const StatsOverlayData& data = *data_;
    // First-use position beside the Profiling widget under the menu/tab bar;
    // once moved, ImGui saves it.
    ImGui::SetNextWindowPos(
        ImVec2(350.0f, ImGui::GetFrameHeight() + data.sceneTabBarHeight + 6.0f),
        ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(460.0f, 480.0f), ImGuiCond_FirstUseEver);
    auto wg = WindowGuard(displayTitle().c_str(), &open_);
    if (!wg.visible()) return;
    // Statistics: loaded/visible counts
    ImGui::Text("Textures Loaded (CPU): %u", data.loadedTextureLayers);

    // Opaque (solid) — async snapshot taken in processPendingMeshes
    // (1-frame latency, never touches GPU memory on the UI path).
    size_t opaqueLoaded = data.renderer->solidRenderer->getIndirectRenderer().getMeshCount();
    uint32_t opaqueVisible = data.renderer ? data.renderer->getLastOpaqueVisible() : 0;
    ImGui::Text("Opaque - Loaded (GPU): %zu  Visible (GPU cull): %u", opaqueLoaded, opaqueVisible);
    size_t opaqueTracked = data.renderer ? data.renderer->getRegisteredModelCount() : 0;
    ImGui::Text("Opaque Models Tracked: %zu", opaqueTracked);

    // Transparent / water (SDF-raymarched: no chunk meshes)
    size_t transparentLoaded = 0;
    uint32_t transparentVisible = 0;
    ImGui::Text("Transparent - Loaded (GPU): %zu  Visible (GPU cull): %u", transparentLoaded, transparentVisible);
    size_t transparentTracked = data.renderer ? data.renderer->getTransparentModelCount() : 0;
    ImGui::Text("Transparent Models Tracked: %zu", transparentTracked);

    // Vegetation
    size_t vegChunks = data.renderer && data.renderer->vegetationRenderer ? data.renderer->vegetationRenderer->getChunkCount() : 0;
    size_t vegInstances = data.renderer && data.renderer->vegetationRenderer ? data.renderer->vegetationRenderer->getInstanceTotal() : 0;
    ImGui::Text("Vegetation Chunks: %zu", vegChunks);
    ImGui::Text("Vegetation Instances: %zu", vegInstances);

    // ── SDF compression performance summary (mirrors the detailed panel) ──
    if (compressionStats_) {
        const SdfCompressionStats* cs = compressionStats_();
        if (cs && (cs->sourceNodes > 0u || cs->originalBytes > 0u ||
                   cs->compressedBytes > 0u)) {
            ImGui::SeparatorText("SDF Compression");
            ImGui::Text("Ratio %.2fx  Original %.1f KiB  Compressed %.1f KiB",
                        cs->compressionRatio,
                        static_cast<double>(cs->originalBytes) / 1024.0,
                        static_cast<double>(cs->compressedBytes) / 1024.0);
            ImGui::Text("Templates %llu  Instances %llu  Symbols %llu (reuse %llu)",
                        static_cast<unsigned long long>(cs->uniqueTemplates),
                        static_cast<unsigned long long>(cs->compressedInstances),
                        static_cast<unsigned long long>(cs->symbolCount),
                        static_cast<unsigned long long>(cs->symbolReuseCount));
            ImGui::Text("CPU %.2f ms  Max err %.5f  RMS %.5f  GPU est %.2f",
                        cs->compressionTimeMs, cs->maxSdfError,
                        cs->rmsSdfError, cs->gpuEvalCostEstimate);
            ImGui::TextDisabled(
                "Detailed breakdown & all-algorithm benchmark: Panels > Scene > SDF Compression.");
        } else if (cs) {
            ImGui::SeparatorText("SDF Compression");
            ImGui::TextDisabled(
                "No compression stats yet (Panels > Scene > SDF Compression).");
        }
    }

    // ── Per-chunk GPU mesh utilization (cross-edge capacity plan) ──
    // The snapshot is versioned/cached inside SceneRenderer: ask for it only
    // while the section is expanded, and hold one shared_ptr for the whole
    // table. Re-sorting happens only after a build.
    if (ImGui::CollapsingHeader("Chunk Mesh Utilization")) {
        const auto meshProfiles = data.renderer->chunkMeshProfileSnapshot();
        if (!meshProfiles || meshProfiles->chunks.empty()) {
            ImGui::Text("No chunk builds recorded yet.");
        } else {
            const ChunkMeshProfileAggregate& a = meshProfiles->aggregate;
            ImGui::Text("Chunks %zu  built %zu  empty %zu  failed %zu",
                        a.chunks, a.built, a.empty, a.failed);
            ImGui::Text("Cross edges %llu  low-util %zu  overflow %zu",
                        static_cast<unsigned long long>(a.crossEdges),
                        a.lowUtilizationChunks, a.overflowChunks);
            ImGui::Text("Vertex  %llu/%llu (%.1f%%)  per-chunk %.1f/%.1f/%.1f/%.1f",
                        static_cast<unsigned long long>(a.vertexCount),
                        static_cast<unsigned long long>(a.vertexCapacity),
                        a.vertexUtilization,
                        a.vertexStats.min, a.vertexStats.mean,
                        a.vertexStats.median, a.vertexStats.max);
            ImGui::Text("Index   %llu/%llu (%.1f%%)  per-chunk %.1f/%.1f/%.1f/%.1f",
                        static_cast<unsigned long long>(a.indexCount),
                        static_cast<unsigned long long>(a.indexCapacity),
                        a.indexUtilization,
                        a.indexStats.min, a.indexStats.mean,
                        a.indexStats.median, a.indexStats.max);
            ImGui::Text("Combined byte-weighted %.1f%%  per-chunk %.1f/%.1f/%.1f/%.1f",
                        a.combinedUtilization,
                        a.combinedStats.min, a.combinedStats.mean,
                        a.combinedStats.median, a.combinedStats.max);
            if (ImGui::BeginChild("##chunk-mesh-profile", ImVec2(0.0f, 220.0f), true)) {
                constexpr ImGuiTableFlags tableFlags =
                    ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg |
                    ImGuiTableFlags_SizingStretchProp;
                if (ImGui::BeginTable("##chunk-mesh-profile-table", 10, tableFlags)) {
                    ImGui::TableSetupColumn("Layer");
                    ImGui::TableSetupColumn("Chunk");
                    ImGui::TableSetupColumn("LoD");
                    ImGui::TableSetupColumn("Status");
                    ImGui::TableSetupColumn("CrossE");
                    ImGui::TableSetupColumn("V used/cap");
                    ImGui::TableSetupColumn("V %");
                    ImGui::TableSetupColumn("I used/cap");
                    ImGui::TableSetupColumn("I %");
                    ImGui::TableSetupColumn("Comb %");
                    ImGui::TableHeadersRow();
                    // Clip the row loop: scenes can hold thousands of chunks
                    // and the table is rebuilt every frame.
                    ImGuiListClipper clipper;
                    clipper.Begin(static_cast<int>(meshProfiles->chunks.size()));
                    while (clipper.Step()) {
                        for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
                            const ChunkMeshProfile& p =
                                meshProfiles->chunks[static_cast<size_t>(row)];
                            ImGui::TableNextRow();
                            ImGui::TableNextColumn(); ImGui::Text("%d", p.layer);
                            ImGui::TableNextColumn(); ImGui::Text("%u", p.chunkId);
                            ImGui::TableNextColumn(); ImGui::Text("%u", static_cast<unsigned>(p.lod));
                            ImGui::TableNextColumn();
                            ImGui::Text("%s", p.statusName());
                            ImGui::TableNextColumn(); ImGui::Text("%u", p.crossEdgeCount);
                            ImGui::TableNextColumn(); ImGui::Text("%u/%u", p.vertexCount, p.vertexCapacity);
                            ImGui::TableNextColumn(); ImGui::Text("%.1f", p.vertexUtilization());
                            ImGui::TableNextColumn(); ImGui::Text("%u/%u", p.indexCount, p.indexCapacity);
                            ImGui::TableNextColumn(); ImGui::Text("%.1f", p.indexUtilization());
                            ImGui::TableNextColumn();
                            if (p.overflowed())
                                ImGui::TextColored(ImVec4(1.0f, 0.55f, 0.2f, 1.0f), "%.1f", p.combinedUtilization());
                            else
                                ImGui::Text("%.1f", p.combinedUtilization());
                        }
                    }
                    ImGui::EndTable();
                }
            }
            ImGui::EndChild();
        }
    }

    // GPU memory usage (VK_EXT_memory_budget)
    {
        const auto& budgets = data.memoryBudgets;
        if (!budgets.empty()) {
            ImGui::Separator();
            ImGui::Text("--- GPU Memory (MB) ---");
            for (size_t h = 0; h < budgets.size(); ++h) {
                const auto& b = budgets[h];
                const char* heapName = (b.flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT)
                    ? "Device Local" : "Host Visible";
                float usageMB  = static_cast<float>(b.usage)  / (1024.0f * 1024.0f);
                float budgetMB = static_cast<float>(b.budget) / (1024.0f * 1024.0f);
                float totalMB  = static_cast<float>(b.size)   / (1024.0f * 1024.0f);
                if (b.budget > 0) {
                    ImGui::Text("%s:  %.0f / %.0f MB", heapName, usageMB, budgetMB);
                } else {
                    ImGui::Text("%s:  %.0f / %.0f MB (total)", heapName, usageMB, totalMB);
                }
            }
        }
    }
}
