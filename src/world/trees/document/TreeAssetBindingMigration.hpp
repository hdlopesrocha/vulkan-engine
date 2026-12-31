#pragma once

#include <iosfwd>
#include <span>
#include <string>

// Explicit, CPU-only migration of committed production `.vktree` assets from
// v2 empty semantic bindings to v3 authoritative six-slot botanical material
// bindings. The migration preserves the authored snapshot, sidecars and
// `.vkmodel` files byte-for-byte except for the top-level version and the new
// `parameters.materials` object; it never regenerates tree geometry and never
// changes the legacy document loader.
class TreeAssetBindingMigration {
public:
    // Runs the migration CLI contract: args excludes argv[0]. Returns 0 on
    // success (including an idempotent already-migrated no-op), 1 on
    // preflight/apply/verification/rollback failure and 2 on CLI usage errors.
    static int run(std::span<const std::string> arguments,
                   std::ostream& out, std::ostream& err);
};
