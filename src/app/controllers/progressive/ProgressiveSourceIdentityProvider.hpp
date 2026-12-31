#pragma once

#include "src/app/controllers/progressive/ProgressiveSourceIdentityRequest.hpp"
#include "src/app/controllers/progressive/ProgressiveSourceIdentityResult.hpp"

// Deterministic provider for Task D ProgressiveSourceIdentity. Aggregates
// scene binding token, content epoch, caller-owned snapshot identity and the
// canonically sorted exact chunk components. treeGeneration carries the exact
// common octree structure generation when all components share one generation
// (required by Task D capture checks); sourceRevision carries the deterministic
// aggregate over scene/layer keys, tree generations and revisions. Exact
// components are returned separately for full identity verification.
class ProgressiveSourceIdentityProvider {
public:
    static ProgressiveSourceIdentityResult build(
        const ProgressiveSourceIdentityRequest& request);
};
