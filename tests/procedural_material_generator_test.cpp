// CPU-only failure-injection contract for ProceduralMaterialGenerator
// synchronous generation results, assigned-base regeneration and activation
// readiness across texture-array recreation failure/retry. Uses the narrow
// PROCEDURAL_MATERIAL_GENERATOR_TEST_SEAM synthetic resource/dispatch seam;
// the real generator state machine and ProceduralMaterialActivation are
// compiled in this binary, with no Vulkan calls executed.
#include <cstdint>
#include <cstdio>
#include <string>

#include "src/core/types/BrushIndex.hpp"
#include "src/render/gpu/resources/procedural/ProceduralMaterialGenerator.hpp"

namespace {

int g_checks = 0;
int g_failures = 0;

void check(bool condition, const std::string& label,
           const std::string& detail = {}) {
    ++g_checks;
    if (!condition) {
        ++g_failures;
        std::fprintf(stderr, "FAIL: %s%s%s\n", label.c_str(),
                     detail.empty() ? "" : ": ", detail.c_str());
    }
}

VulkanApp* fakeApp() {
    return reinterpret_cast<VulkanApp*>(static_cast<std::uintptr_t>(1));
}

void makeDirty(ProceduralMaterialGenerator& gen, std::uint32_t base,
               float roughness) {
    gen.settings(base).roughness = roughness;
    gen.notifyEdited(base);
}

} // namespace

int main() {
    using Result = ProceduralMaterialGenerator::BaseGenerationResult;
    std::string err;

    // Uninitialized/missing-app failures report explicit diagnostics.
    {
        ProceduralMaterialGenerator gen;
        check(!gen.ensureBase(0, true, &err) &&
                  err.find("not initialized") != std::string::npos,
              "uninitialized ensureBase fails with diagnostic", err);
        err.clear();
        check(gen.generateBaseNow(fakeApp(), 0, &err) == Result::Failed &&
                  err.find("not initialized") != std::string::npos,
              "uninitialized generateBaseNow fails with diagnostic", err);
        err.clear();
        check(!gen.onTextureArraysRecreated(fakeApp(), &err) &&
                  err.find("not initialized") != std::string::npos,
              "uninitialized texture recreation fails with diagnostic", err);
        err.clear();
        check(!gen.regenerateAssignedNow(fakeApp(), &err) &&
                  err.find("not initialized") != std::string::npos,
              "uninitialized assigned regeneration fails with diagnostic", err);
        err.clear();
        check(!gen.activatePendingBrushes(&err) && !err.empty(),
              "uninitialized activation fails with diagnostic", err);
    }

    // Generation-result semantics: AlreadyClean, Generated, Failed, dirty
    // preservation, invalid base, missing resources and retry.
    {
        ProceduralMaterialGenerator gen;
        gen.testSeamInitialize(40, 6);

        err.clear();
        check(gen.generateBaseNow(fakeApp(), 99, &err) == Result::Failed &&
                  err.find("out of range") != std::string::npos,
              "out-of-range base fails explicitly", err);
        err.clear();
        check(!gen.ensureBase(99, true, &err) &&
                  err.find("out of range") != std::string::npos,
              "ensureBase rejects out-of-range base", err);

        err.clear();
        check(gen.ensureBase(30, true, &err) && err.empty(),
              "dirty assigned base generates through ensureBase", err);
        check(!gen.isBaseDirty(30) && gen.isBaseGenerated(30),
              "generated base is clean");
        check(gen.testSeamGenerationAttempts(30) == 1,
              "dirty base performed one generation attempt");
        err.clear();
        check(gen.generateBaseNow(fakeApp(), 30, &err) == Result::AlreadyClean &&
                  err.empty(),
              "clean base returns AlreadyClean");
        err.clear();
        check(gen.ensureBase(30, true, &err) && err.empty(),
              "ensureBase(clean, true) succeeds", err);
        check(gen.testSeamGenerationAttempts(30) == 1,
              "clean base does not dispatch unnecessarily");

        // Injected failure while clean must not turn a no-op into a failure.
        gen.testSeamSetBaseFailure(30, true);
        err.clear();
        check(gen.generateBaseNow(fakeApp(), 30, &err) == Result::AlreadyClean,
              "clean base stays AlreadyClean under failure injection", err);
        err.clear();
        check(gen.ensureBase(30, true, &err),
              "ensureBase clean succeeds under failure injection", err);
        gen.testSeamSetBaseFailure(30, false);

        makeDirty(gen, 30, 0.42f);
        check(gen.isBaseDirty(30) && !gen.isBaseGenerated(30),
              "settings change marks base dirty");
        gen.testSeamSetBaseFailure(30, true);
        err.clear();
        check(gen.generateBaseNow(fakeApp(), 30, &err) == Result::Failed &&
                  err.find("injected") != std::string::npos,
              "injected dirty generation failure reported", err);
        check(gen.isBaseDirty(30) && !gen.isBaseGenerated(30),
              "failed generation preserves dirty/pending state");
        check(gen.testSeamGenerationAttempts(30) == 2,
              "failed attempt counted as generation work");
        gen.testSeamSetBaseFailure(30, false);
        err.clear();
        check(gen.ensureBase(30, true, &err) && err.empty(),
              "retry succeeds after failure cleared", err);
        check(!gen.isBaseDirty(30) && gen.testSeamGenerationAttempts(30) == 3,
              "successful retry cleans base with one attempt");
        err.clear();
        check(gen.ensureBase(30, true, &err) &&
                  gen.testSeamGenerationAttempts(30) == 3,
              "repeated ensure after success does not regenerate", err);

        // Missing parameter buffer/resource fails without clearing dirty.
        makeDirty(gen, 30, 0.55f);
        gen.testSeamSetParamsMapped(false);
        err.clear();
        check(!gen.ensureBase(30, true, &err) &&
                  err.find("resources are not ready") != std::string::npos,
              "missing parameter resource fails ensureBase", err);
        check(gen.isBaseDirty(30), "missing-resource failure preserves dirty");
        gen.testSeamSetParamsMapped(true);
        err.clear();
        check(gen.generateBaseNow(fakeApp(), 30, &err) == Result::Generated &&
                  !gen.isBaseDirty(30),
              "base recovers after resource restore", err);

        const int slot = gen.slotForBase(30);
        check(slot >= 0, "base 30 assigned a slot");
        gen.testSeamSetDescriptorMissing(static_cast<std::uint32_t>(slot),
                                         true);
        makeDirty(gen, 30, 0.60f);
        err.clear();
        check(gen.generateBaseNow(fakeApp(), 30, &err) == Result::Failed &&
                  err.find("resources are not ready") != std::string::npos,
              "missing descriptor fails generation", err);
        gen.testSeamSetDescriptorMissing(static_cast<std::uint32_t>(slot),
                                         false);
        gen.testSeamSetOutputViewMissing(static_cast<std::uint32_t>(slot), 2,
                                         true);
        err.clear();
        check(gen.generateBaseNow(fakeApp(), 30, &err) == Result::Failed &&
                  err.find("output views") != std::string::npos,
              "missing output view fails generation", err);
        gen.testSeamSetOutputViewMissing(static_cast<std::uint32_t>(slot), 2,
                                         false);
        err.clear();
        check(gen.generateBaseNow(fakeApp(), 30, &err) == Result::Generated,
              "generation succeeds after output view restored", err);

        // Slot capacity failure is distinguished from clean no-op.
        ProceduralMaterialGenerator cap;
        cap.testSeamInitialize(40, 0);
        err.clear();
        check(!cap.ensureBase(0, true, &err) &&
                  err.find("capacity exhausted") != std::string::npos,
              "slot exhaustion fails with capacity diagnostic", err);
    }

    // Assigned-base regeneration: empty set, clean set, dirty set, failure in
    // first/middle/last positions, retry regenerating only needed bases.
    {
        ProceduralMaterialGenerator empty;
        empty.testSeamInitialize(40, 6);
        err = "stale";
        check(empty.regenerateAssignedNow(fakeApp(), &err) && err.empty() &&
                  empty.testSeamTotalGenerationAttempts() == 0,
              "empty assigned regeneration is successful no-op", err);

        for (int failIndex = 0; failIndex < 3; ++failIndex) {
            ProceduralMaterialGenerator gen;
            gen.testSeamInitialize(40, 6);
            for (std::uint32_t b = 0; b < 3; ++b) {
                err.clear();
                check(gen.ensureBase(b, true, &err),
                      "setup clean assigned base", err);
            }
            gen.testSeamResetGenerationAttempts();
            err = "stale";
            check(gen.regenerateAssignedNow(fakeApp(), &err) && err.empty() &&
                      gen.testSeamTotalGenerationAttempts() == 0,
                  "all-clean assigned set verifies without dispatch", err);

            for (std::uint32_t b = 0; b < 3; ++b)
                makeDirty(gen, b, 0.40f + 0.05f * static_cast<float>(b));
            gen.testSeamResetGenerationAttempts();
            gen.testSeamSetBaseFailure(static_cast<std::uint32_t>(failIndex),
                                       true);
            err.clear();
            check(!gen.regenerateAssignedNow(fakeApp(), &err) &&
                      err.find("assigned procedural base " +
                               std::to_string(failIndex)) != std::string::npos &&
                      err.find("injected") != std::string::npos,
                  "assigned regeneration reports first failing base", err);
            for (std::uint32_t b = 0; b < 3; ++b) {
                const bool failed =
                    static_cast<int>(b) == failIndex;
                check(gen.testSeamGenerationAttempts(b) == 1,
                      "each dirty assigned base attempted once");
                check(gen.isBaseDirty(b) == failed &&
                          gen.isBaseGenerated(b) == !failed,
                      failed ? "failed assigned base remains dirty"
                             : "non-failing assigned base completes cleanly");
            }
            gen.testSeamSetBaseFailure(
                static_cast<std::uint32_t>(failIndex), false);
            gen.testSeamResetGenerationAttempts();
            err = "stale";
            check(gen.regenerateAssignedNow(fakeApp(), &err) && err.empty(),
                  "assigned regeneration retry succeeds", err);
            for (std::uint32_t b = 0; b < 3; ++b) {
                const bool previouslyFailed =
                    static_cast<int>(b) == failIndex;
                check(!gen.isBaseDirty(b), "retry leaves all assigned clean");
                check(gen.testSeamGenerationAttempts(b) ==
                          (previouslyFailed ? 1u : 0u),
                      "retry regenerates only the previously failed base");
            }
        }
    }

    // Activation: partial requested failure, retry, pinned mappings; then
    // texture recreation invalidation -> failure -> not ready -> retry ready.
    {
        ProceduralMaterialGenerator gen;
        gen.testSeamInitialize(40, 8);
        gen.beginActivationGeneration(1);
        err.clear();
        check(gen.activatePendingBrushes(&err) && err.empty() &&
                  gen.isActivationReady(1),
              "empty queue on empty assignment becomes ready", err);

        const int brush30 = makeProceduralBrush(30);
        const int brush32 = makeProceduralBrush(32);
        check(gen.requestBrushActivationForGeneration(1, brush30) &&
                  gen.requestBrushActivationForGeneration(1, brush32),
              "request two procedural brushes for generation 1");
        gen.testSeamSetBaseFailure(32, true);
        std::vector<int> activated;
        err.clear();
        check(!gen.activatePendingBrushes(&err, &activated) &&
                  err.find("base 32") != std::string::npos &&
                  err.find("injected") != std::string::npos &&
                  activated.empty() && !gen.isActivationReady(1),
              "partial requested-base failure leaves generation not ready",
              err);
        check(gen.isBaseGenerated(30) && gen.isBaseDirty(32),
              "partial activation generated earlier base and kept failed dirty");
        check(gen.testSeamPinnedBaseCount() == 2,
              "partial failure preserves generation pins");
        const int slot30 = gen.slotForBase(30);
        const int slot32 = gen.slotForBase(32);
        check(slot30 >= 0 && slot32 >= 0 && slot30 != slot32,
              "partial activation preserves base/slot mappings");
        gen.testSeamSetBaseFailure(32, false);
        gen.testSeamResetGenerationAttempts();
        err = "stale";
        check(gen.activatePendingBrushes(&err, &activated) && err.empty() &&
                  activated.size() == 2 && gen.isActivationReady(1),
              "retry after partial failure restores readiness", err);
        check(gen.testSeamGenerationAttempts(30) == 0 &&
                  gen.testSeamGenerationAttempts(32) == 1,
              "retry only regenerates requested base that was dirty");
        check(gen.slotForBase(30) == slot30 && gen.slotForBase(32) == slot32 &&
                  gen.testSeamPinnedBaseCount() == 2,
              "retry preserves slot mappings and pins");
        err = "stale";
        activated.clear();
        check(gen.activatePendingBrushes(&err, &activated) && err.empty() &&
                  activated.empty() && gen.isActivationReady(1),
              "already-ready empty queue stays ready without dispatch");

        // Decisive texture recreation failure/retry transition.
        err.clear();
        check(gen.onTextureArraysRecreated(fakeApp(), &err) && err.empty(),
              "texture-array recreation succeeds and invalidates", err);
        check(!gen.isActivationReady(1) && gen.isBaseDirty(30) &&
                  gen.isBaseDirty(32) && gen.testSeamPinnedBaseCount() == 2 &&
                  gen.slotForBase(30) == slot30 &&
                  gen.slotForBase(32) == slot32,
              "recreation clears readiness/dirty but retains pins and slots");
        gen.testSeamSetBaseFailure(32, true);
        gen.testSeamResetGenerationAttempts();
        err.clear();
        check(!gen.activatePendingBrushes(&err) &&
                  err.find("assigned procedural base 32") !=
                      std::string::npos &&
                  !gen.isActivationReady(1),
              "recreation regeneration failure keeps activation not ready",
              err);
        check(!gen.isBaseDirty(30) && gen.isBaseDirty(32) &&
                  gen.testSeamGenerationAttempts(30) == 1 &&
                  gen.testSeamGenerationAttempts(32) == 1 &&
                  gen.testSeamPinnedBaseCount() == 2 &&
                  gen.slotForBase(30) == slot30 &&
                  gen.slotForBase(32) == slot32,
              "failed post-recreation regeneration preserves dirty base, clean "
              "base, pins and slots");
        gen.testSeamSetBaseFailure(32, false);
        gen.testSeamResetGenerationAttempts();
        err = "stale";
        check(gen.activatePendingBrushes(&err) && err.empty() &&
                  gen.isActivationReady(1),
              "retry after recreation failure restores readiness", err);
        check(!gen.isBaseDirty(30) && !gen.isBaseDirty(32) &&
                  gen.testSeamGenerationAttempts(30) == 0 &&
                  gen.testSeamGenerationAttempts(32) == 1 &&
                  gen.testSeamPinnedBaseCount() == 2,
              "recreation retry regenerates only failed base and keeps pins");

        // Recreation itself can fail; state invalidated and retry-able.
        gen.testSeamSetRecreateFailure(true);
        err.clear();
        check(!gen.onTextureArraysRecreated(fakeApp(), &err) && !err.empty() &&
                  !gen.isActivationReady(1) && gen.isBaseDirty(30) &&
                  gen.isBaseDirty(32),
              "failed recreation reports error and stays not ready", err);
        gen.testSeamSetRecreateFailure(false);
        err.clear();
        check(gen.onTextureArraysRecreated(fakeApp(), &err) &&
                  !gen.isActivationReady(1),
              "subsequent recreation succeeds but readiness waits for drain",
              err);
        err.clear();
        check(gen.activatePendingBrushes(&err) && err.empty() &&
                  gen.isActivationReady(1),
              "subsequent recreation drain restores readiness", err);

        // Generation replacement does not inherit readiness or pins.
        gen.beginActivationGeneration(2);
        check(!gen.isActivationReady(1) && !gen.isActivationReady(2) &&
                  gen.testSeamPinnedBaseCount() == 0 &&
                  !gen.requestBrushActivationForGeneration(1, brush30),
              "new generation clears readiness/pins and rejects stale request");
        err.clear();
        check(gen.activatePendingBrushes(&err) && err.empty() &&
                  gen.isActivationReady(2) && !gen.isActivationReady(1),
              "new generation readiness established independently", err);
        gen.endActivationGeneration(2);
        check(!gen.isActivationReady(2) &&
                  !gen.activatePendingBrushes(&err),
              "ended generation cannot publish readiness");
    }

    // Empty queue after recreation with no pinned requests still checks dirty
    // assigned bases and cannot bypass regeneration failure.
    {
        ProceduralMaterialGenerator gen;
        gen.testSeamInitialize(40, 6);
        err.clear();
        check(gen.ensureBase(5, true, &err),
              "base 5 generated before generation token", err);
        gen.beginActivationGeneration(7);
        err.clear();
        check(gen.onTextureArraysRecreated(fakeApp(), &err) &&
                  !gen.isActivationReady(7) && gen.isBaseDirty(5),
              "recreation invalidates assigned base with no requests", err);
        gen.testSeamSetBaseFailure(5, true);
        err.clear();
        check(!gen.activatePendingBrushes(&err) &&
                  err.find("assigned procedural base 5") !=
                      std::string::npos &&
                  !gen.isActivationReady(7),
              "empty queue fails when assigned base regeneration fails", err);
        gen.testSeamSetBaseFailure(5, false);
        err.clear();
        check(gen.activatePendingBrushes(&err) && err.empty() &&
                  gen.isActivationReady(7) && !gen.isBaseDirty(5),
              "empty queue retry restores readiness after clean regeneration",
              err);
    }

    // Clean already-assigned requested bases do not report false activation
    // failure (AlreadyClean counts as success).
    {
        ProceduralMaterialGenerator gen;
        gen.testSeamInitialize(40, 8);
        err.clear();
        check(gen.ensureBase(30, true, &err),
              "pre-generate base 30 for clean activation", err);
        gen.testSeamResetGenerationAttempts();
        gen.beginActivationGeneration(9);
        check(gen.requestBrushActivationForGeneration(
                  9, makeProceduralBrush(30)),
              "request already-clean procedural brush");
        err.clear();
        check(gen.activatePendingBrushes(&err) && err.empty() &&
                  gen.isActivationReady(9) &&
                  gen.testSeamGenerationAttempts(30) == 0,
              "clean requested base activates as AlreadyClean without "
              "dispatch or false failure",
              err);
    }

    std::printf("procedural material generator test: %d checks, %d failure(s)\n",
                g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
