#pragma once

// Which table/vegetation build path produced the published revision.
//   Full        every layer slice and every vegetation bucket was rebuilt.
//   Incremental only the edited layer's slice was rebuilt and the vegetation
//               merge reused the unchanged buckets.
enum class RaymarchBuildMode {
    Full,
    Incremental,
};
