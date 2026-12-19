#pragma once

// Outgoing transition configuration between a sequence and the next one in the
// combined timeline. Cut is fully supported in the first iteration; CrossFade
// is carried in the data model/serialization for future compositing.
struct SequenceTransition {
    enum class Type {
        Cut = 0,
        CrossFade = 1
    };

    Type type = Type::Cut;
    double durationSeconds = 1.0;
};

inline const char* sequenceTransitionTypeName(SequenceTransition::Type type) {
    switch (type) {
        case SequenceTransition::Type::Cut: return "cut";
        case SequenceTransition::Type::CrossFade: return "crossfade";
    }
    return "cut";
}
