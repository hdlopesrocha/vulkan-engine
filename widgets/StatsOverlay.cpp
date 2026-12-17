#include "../math/geometry/Vertex.hpp"
#include "StatsOverlay.hpp"

#include <imgui.h>
#include <vulkan/vulkan.h>

#include "../vulkan/renderer/SceneRenderer.hpp"
#include "../vulkan/renderer/solid/SolidRenderer.hpp"
#include "../vulkan/renderer/vegetation/VegetationRenderer.hpp"
#include "../vulkan/renderer/sdf/SdfRenderer.hpp"

namespace app {

void StatsOverlay::render(const StatsOverlayData& data) {
    if (data.renderer == nullptr) return;

            // Small top-left overlay under the main menu bar showing FPS and visible count
            {
                ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav;
                ImGui::SetNextWindowBgAlpha(0.35f);
                float padding = 10.0f;
                float y = ImGui::GetFrameHeight() + data.sceneTabBarHeight + 6.0f; // menu bar + scene tabs
                ImGui::SetNextWindowPos(ImVec2(padding, y), ImGuiCond_Always);

                ImGui::Begin("StatsOverlay", nullptr, flags);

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

                // ── Per-chunk GPU mesh utilization (cross-edge capacity plan) ──
                // The snapshot is versioned/cached inside SceneRenderer: ask for
                // it only while the section is expanded, and hold one shared_ptr
                // for the whole table. Re-sorting happens only after a build.
                if (data.renderer && ImGui::CollapsingHeader("Chunk Mesh Utilization")) {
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
                                // Clip the row loop: scenes can hold thousands of
                                // chunks and the table is rebuilt every frame.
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

              
                if (data.profiling) {
                    ImGui::Separator();
                    ImGui::Text("--- GPU Timing (ms) ---");
                    float gpuTotal = data.depthPrepass + data.sky + data.solidDraw +
                                     data.vegetation + data.water +
                                     data.sdf + data.postProcess + data.imgui;
                    ImGui::Text("Depth Prepass: %.2f", data.depthPrepass);
                    ImGui::Text("Sky:           %.2f", data.sky);
                    ImGui::Text("Solid Draw:    %.2f", data.solidDraw);
                    ImGui::Text("Vegetation:    %.2f", data.vegetation);
                    ImGui::Text("Water:         %.2f", data.water);
                    ImGui::Text("SDF Engine:    %.2f", data.sdf);
                    if (data.renderer && data.renderer->octreeRaymarchRenderer) {
                        ImGui::Text("Octree March:  %.2f", data.octreeMarch);
                    }
                    ImGui::Text("PostProcess:   %.2f", data.postProcess);
                    ImGui::Text("ImGui:         %.2f", data.imgui);
                    ImGui::Text("--- GPU Total:  %.2f ---", gpuTotal);
                    // ── SDF engine (generic raymarch: fire/smoke) ──
                    ImGui::Separator();
                    ImGui::Text("--- SDF Engine ---");
                    if (data.renderer && data.renderer->sdfRenderer) {
                        auto* sdf = data.renderer->sdfRenderer.get();
                        const SdfStats& st = sdf->getStats();
                        ImGui::Text("GPU pass: %.2f ms   CPU task*: %.2f ms", data.sdf, data.sdfCpu);
                        ImGui::Text("containers: %u  defs: %u  mats: %u  cells: %u",
                            st.containerCount, st.definitionCount, st.materialCount, st.gridCellCount);
                        if (st.textGlyphs > 0u)
                            ImGui::Text("text glyph volumes: %u", st.textGlyphs);
                        ImGui::Text("draw instances: %u (proxy cubes)", st.lastDrawInstances);
                        // March counters (opt-in fragment atomics; gated by the
                        // CPU-written enabled word so the off path stays free).
                        if (sdf->profileCountersSupported()) {
                            if (ImGui::Checkbox("SDF march counters", data.sdfProfiling)) {
                                sdf->setProfileCounters(*data.sdfProfiling);
                            }
                        } else {
                            ImGui::TextDisabled("march counters unsupported (fragmentStoresAndAtomics)");
                        }
                        if (data.sdfProfiling != nullptr && *data.sdfProfiling) {
                            const double rays = static_cast<double>(st.lastFragments);
                            const double cells = static_cast<double>(st.lastCellVisits);
                            ImGui::Text("rays: %llu  steps: %llu  cells: %llu",
                                (unsigned long long)st.lastFragments,
                                (unsigned long long)st.lastMarchSteps,
                                (unsigned long long)st.lastCellVisits);
                            ImGui::Text("candidates: %llu  hits: %llu",
                                (unsigned long long)st.lastCandidateEvals,
                                (unsigned long long)st.lastHits);
                            ImGui::Text("avg steps/ray: %.1f  candidates/cell: %.1f  hit rate: %.1f%%",
                                rays > 0.0 ? static_cast<double>(st.lastMarchSteps) / rays : 0.0,
                                cells > 0.0 ? static_cast<double>(st.lastCandidateEvals) / cells : 0.0,
                                rays > 0.0 ? 100.0 * static_cast<double>(st.lastHits) / rays : 0.0);
                        }
                        ImGui::Text("lava: %u/%u chunks",
                            st.lavaAnchors, st.lavaChunks);
                    } else {
                        ImGui::Text("no SDF renderer");
                    }
                    ImGui::Separator();
                    ImGui::Text("--- CPU Timing (ms) ---");
                    ImGui::Text("* = CPU-timed (async)");
                    ImGui::Separator();
                    ImGui::Text("FPS:           %.1f", data.fps);
                    ImGui::Text("Update:        %.2f", data.cpuUpdate);
                    ImGui::Text("Record:        %.2f", data.cpuRecord);
                    // T6: cpu_record sub-timers. They are buckets of the
                    // Record line, not additional time (small unmeasured gaps
                    // between them are included in neither).
                    ImGui::TextDisabled("  cull         %.2f", data.cpuRecordCull);
                    ImGui::TextDisabled("  ubo          %.2f", data.cpuRecordUbo);
                    ImGui::TextDisabled("  desc         %.2f", data.cpuRecordDesc);
                    ImGui::TextDisabled("  barrier      %.2f", data.cpuRecordBarrier);
                    // Queue submits/frame (perf report 22 C3): diffed cumulative
                    // counter; approximate under worker lag, exact enough to
                    // prove consolidation deltas.
                    {
                        static uint64_t lastSubmits = 0;
                        const uint64_t total = data.totalSubmitted;
                        const uint64_t perFrame = (total >= lastSubmits) ? (total - lastSubmits) : total;
                        lastSubmits = total;
                        ImGui::Text("Submits:       %llu", (unsigned long long)perFrame);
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
                            const char* heapName = (b.flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) ? "Device Local" : "Host Visible";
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

                ImGui::End();
            }
} // render

} // namespace app
