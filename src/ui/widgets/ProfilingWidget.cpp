#include "src/ui/widgets/ProfilingWidget.hpp"

#include <imgui.h>

#include "src/ui/widgets/components/WindowGuard.hpp"
#include "src/render/scene/SceneRenderer.hpp"
#include "src/render/passes/sdf/SdfRenderer.hpp"

ProfilingWidget::ProfilingWidget(const StatsOverlayData* data)
    : Widget("GPU Profiling", WidgetCategory::Diagnostics, u8"\uf080"), data_(data) {
    open_ = true;
}

void ProfilingWidget::render() {
    if (!data_ || !data_->renderer) return;
    const StatsOverlayData& data = *data_;
    // First-use position under the menu/tab bar; once moved, ImGui saves it.
    ImGui::SetNextWindowPos(
        ImVec2(10.0f, ImGui::GetFrameHeight() + data.sceneTabBarHeight + 6.0f),
        ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(330.0f, 440.0f), ImGuiCond_FirstUseEver);
    auto wg = WindowGuard(displayTitle().c_str(), &open_);
    if (!wg.visible()) return;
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
    if (data.renderer->octreeRaymarchRenderer) {
        ImGui::Text("Octree March:  %.2f", data.octreeMarch);
    }
    ImGui::Text("PostProcess:   %.2f", data.postProcess);
    ImGui::Text("ImGui:         %.2f", data.imgui);
    ImGui::Text("--- GPU Total:  %.2f ---", gpuTotal);

    ImGui::Separator();
    ImGui::Text("--- SDF Engine ---");
    if (data.renderer->sdfRenderer) {
        auto* sdf = data.renderer->sdfRenderer.get();
        const SdfStats& st = sdf->getStats();
        ImGui::Text("GPU pass: %.2f ms   CPU task*: %.2f ms", data.sdf, data.sdfCpu);
        ImGui::Text("containers: %u  defs: %u  mats: %u  cells: %u",
                    st.containerCount, st.definitionCount, st.materialCount,
                    st.gridCellCount);
        if (st.textGlyphs > 0u)
            ImGui::Text("text glyph volumes: %u", st.textGlyphs);
        ImGui::Text("draw instances: %u (proxy cubes)", st.lastDrawInstances);
        // March counters (opt-in fragment atomics; gated by the CPU-written
        // enabled word so the off path stays free).
        if (sdf->profileCountersSupported()) {
            if (data.sdfProfiling != nullptr) {
                if (ImGui::Checkbox("SDF march counters", data.sdfProfiling))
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
        ImGui::Text("lava: %u/%u chunks", st.lavaAnchors, st.lavaChunks);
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
    // T6: cpu_record sub-timers. They are buckets of the Record line, not
    // additional time (small unmeasured gaps between them are included in
    // neither).
    ImGui::TextDisabled("  cull         %.2f", data.cpuRecordCull);
    ImGui::TextDisabled("  ubo          %.2f", data.cpuRecordUbo);
    ImGui::TextDisabled("  desc         %.2f", data.cpuRecordDesc);
    ImGui::TextDisabled("  barrier      %.2f", data.cpuRecordBarrier);
    // Queue submits/frame (perf report 22 C3): diffed cumulative counter;
    // approximate under worker lag, exact enough to prove consolidation deltas.
    {
        const uint64_t total = data.totalSubmitted;
        const uint64_t perFrame =
            (total >= lastSubmits_) ? (total - lastSubmits_) : total;
        lastSubmits_ = total;
        ImGui::Text("Submits:       %llu", (unsigned long long)perFrame);
    }
}
