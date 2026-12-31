#include <cstdio>
#include <functional>
#include <string>

#include "src/app/controllers/RendererChunkQuiescenceGate.hpp"

namespace {

int checks = 0;
int failures = 0;

void check(bool ok, const char* message) {
    ++checks;
    if (!ok) {
        ++failures;
        std::printf("FAIL: %s\n", message);
    }
}

ChunkQuiescenceRequest makeRequest() {
    ChunkQuiescenceRequest r;
    r.requestId = 11;
    r.key.worldIdHash = 1234;
    r.key.layerId = 1;
    r.key.gridX = 2;
    r.key.gridY = 3;
    r.key.gridZ = 4;
    r.key.chunkLevel = 0;
    r.generation = 7;
    r.treeGeneration = 9;
    return r;
}

struct State {
    bool served = false;
    bool supported = true;
    bool derived = false;
    bool wholeTree = false;
    bool dispatch = false;
    bool tableFuture = false;
    bool unconsumed = false;
    bool prepareOk = true;
    int prepareCalls = 0;
    int commitCalls = 0;
    int lifecycleCalls = 0;
    std::string reason;
};

app::RendererChunkQuiescenceGate makeGate(State& s) {
    app::RendererChunkQuiescenceGate::Callbacks c;
    c.sceneServedByServer = [&s]() { return s.served; };
    c.isSupportedAndCoordinated =
        [&s](const ChunkQuiescenceRequest&, std::string* reason) {
            if (!s.supported && reason) *reason = "unsupported layer";
            return s.supported;
        };
    c.hasInFlightOlderEpochTableBuild = [&s]() { return s.tableFuture; };
    c.hasActiveLayerDispatch = [&s]() { return s.dispatch; };
    c.hasWholeTreeOperation = [&s]() { return s.wholeTree; };
    c.hasUnsupportedDerivedConsumer =
        [&s](const ChunkQuiescenceRequest&, std::string* reason) {
            if (s.derived && reason) *reason = "droplet overlap";
            return s.derived;
        };
    c.hasUnconsumedInvalidation = [&s]() { return s.unconsumed; };
    c.preparePreDetachInvalidation =
        [&s](const ChunkQuiescenceRequest&, std::string* reason) {
            ++s.prepareCalls;
            if (!s.prepareOk) {
                if (reason) *reason = "invalidation failed";
                return false;
            }
            return true;
        };
    c.onPageOutCommitted = [&s](const ChunkQuiescenceRequest&) {
        ++s.commitCalls;
    };
    c.onLifecycleEvent = [&s](const ChunkLifecycleEvent&) {
        ++s.lifecycleCalls;
    };
    return app::RendererChunkQuiescenceGate(std::move(c));
}

class LegacyGate : public ChunkExternalConsumerGate {
public:
    bool allow = true;
    int calls = 0;
    bool acknowledgeQuiescent(const ChunkKey&, std::uint64_t,
                              std::string* reason) override {
        ++calls;
        if (!allow && reason) *reason = "legacy refused";
        return allow;
    }
};

void testDefaultsPreserveLegacyGate() {
    LegacyGate legacy;
    const ChunkQuiescenceRequest req = makeRequest();
    std::uint64_t ticket = 0;
    std::string reason;
    ChunkPageOutRefusalReason refusal = ChunkPageOutRefusalReason::None;
    check(legacy.beginPageOut(req, &ticket, &reason, &refusal) ==
                  ChunkQuiescenceStatus::Ready &&
              ticket == req.requestId && legacy.calls == 1 &&
              refusal == ChunkPageOutRefusalReason::None,
          "default async begin delegates to synchronous gate");
    check(legacy.pollPageOut(ticket, req, &reason, &refusal) ==
              ChunkQuiescenceStatus::Ready,
          "default async poll is immediately ready for sync gate");
    legacy.allow = false;
    check(legacy.beginPageOut(req, &ticket, &reason, &refusal) ==
                  ChunkQuiescenceStatus::Refused &&
              refusal == ChunkPageOutRefusalReason::ExternalConsumerNotQuiescent,
          "default async refusal carries typed reason");
}

void testProviderPolicyAndPendingLifecycle() {
    State s;
    auto gate = makeGate(s);
    const ChunkQuiescenceRequest req = makeRequest();
    std::uint64_t ticket = 0;
    std::string reason;
    ChunkPageOutRefusalReason refusal = ChunkPageOutRefusalReason::None;

    s.served = true;
    check(gate.beginPageOut(req, &ticket, &reason, &refusal) ==
                  ChunkQuiescenceStatus::Refused &&
              refusal == ChunkPageOutRefusalReason::SceneServedByServer &&
              !gate.hasPendingTickets(),
          "running SceneServer refuses page-out with typed reason");
    std::string blockedReason;
    ChunkPageOutRefusalReason blockedCode = ChunkPageOutRefusalReason::None;
    check(gate.residencyTransitionsBlocked(&blockedReason, &blockedCode) &&
              blockedCode == ChunkPageOutRefusalReason::SceneServedByServer,
          "served scene blocks transitions/maintenance policy");
    s.served = false;

    s.supported = false;
    check(gate.beginPageOut(req, &ticket, &reason, &refusal) ==
                  ChunkQuiescenceStatus::Refused &&
              refusal == ChunkPageOutRefusalReason::ExternalConsumerUnavailable,
          "unsupported/uncoordinated layer refuses");
    s.supported = true;

    s.derived = true;
    check(gate.beginPageOut(req, &ticket, &reason, &refusal) ==
                  ChunkQuiescenceStatus::Refused &&
              refusal == ChunkPageOutRefusalReason::ExternalConsumerNotQuiescent,
          "active derived consumer refuses");
    s.derived = false;

    s.wholeTree = true;
    check(gate.beginPageOut(req, &ticket, &reason, &refusal) ==
                  ChunkQuiescenceStatus::Pending &&
              gate.hasPendingTickets(),
          "whole-tree operation makes gate pending");
    check(gate.pollPageOut(ticket, req, &reason, &refusal) ==
                  ChunkQuiescenceStatus::Pending,
          "pending stays pending while consumer active");
    s.wholeTree = false;

    s.dispatch = true;
    check(gate.pollPageOut(ticket, req, &reason, &refusal) ==
                  ChunkQuiescenceStatus::Pending,
          "active layer dispatch makes gate pending");
    s.dispatch = false;

    s.tableFuture = true;
    check(gate.pollPageOut(ticket, req, &reason, &refusal) ==
                  ChunkQuiescenceStatus::Pending,
          "in-flight table future makes gate pending");
    s.tableFuture = false;

    s.unconsumed = true;
    check(gate.pollPageOut(ticket, req, &reason, &refusal) ==
                  ChunkQuiescenceStatus::Pending,
          "unconsumed invalidation makes gate pending");
    s.unconsumed = false;

    check(gate.pollPageOut(ticket, req, &reason, &refusal) ==
                  ChunkQuiescenceStatus::Ready &&
              s.prepareCalls == 1,
          "ready poll performs pre-detach invalidation once");
    check(gate.pollPageOut(ticket, req, &reason, &refusal) ==
                  ChunkQuiescenceStatus::Ready &&
              s.prepareCalls == 1,
          "repeated ready poll is idempotent");
    gate.onPageOutCommitted(ticket, req);
    check(s.commitCalls == 1 && !gate.hasPendingTickets(),
          "commit callback forwards once and releases ticket");
    check(gate.pollPageOut(ticket, req, &reason, &refusal) ==
                  ChunkQuiescenceStatus::Refused &&
              refusal == ChunkPageOutRefusalReason::PageOutCancelled,
          "polling unknown/cancelled ticket returns typed refusal");

    s.prepareOk = false;
    s.wholeTree = false;
    check(gate.beginPageOut(req, &ticket, &reason, &refusal) ==
                  ChunkQuiescenceStatus::Refused &&
              refusal == ChunkPageOutRefusalReason::ExternalConsumerUnavailable,
          "failed pre-detach invalidation refuses");
    s.prepareOk = true;

    std::uint64_t ticket2 = 0;
    check(gate.beginPageOut(req, &ticket2, &reason, &refusal) ==
                  ChunkQuiescenceStatus::Ready &&
              gate.hasPendingTickets(),
          "accepted page-out retains provider ticket until commit/cancel");
    gate.cancelPageOut(ticket2, req);
    check(!gate.hasPendingTickets(),
          "cancel releases provider ticket");

    ChunkLifecycleEvent ev;
    ev.kind = ChunkLifecycleEvent::Kind::PageInCompleted;
    ev.key = req.key;
    gate.onChunkLifecycleEvent(ev);
    check(s.lifecycleCalls == 1,
          "non-commit lifecycle event forwarded to host");
    ev.kind = ChunkLifecycleEvent::Kind::PageOutCompleted;
    gate.onChunkLifecycleEvent(ev);
    check(s.lifecycleCalls == 1,
          "PageOutCompleted handled by commit hook, not duplicate callback");
    const auto diag = gate.diagnostics();
    check(diag.beginCalls >= 6u && diag.pendingTickets == 0u &&
              diag.committedTickets == 1u && diag.cancelledTickets == 1u,
          "provider diagnostics record begin/commit/cancel state");
}

} // namespace

int main() {
    testDefaultsPreserveLegacyGate();
    testProviderPolicyAndPendingLifecycle();
    std::printf("renderer_world_chunk_residency_test: %d checks, %d failures\n",
                checks, failures);
    return failures == 0 ? 0 : 1;
}
