#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "src/core/animation/AnimationCommand.hpp"

class AnimationCommandRegistry;

// Ordered discrete command log. Ordering is strictly
// (timeSeconds, sequence, id); edits/duplication/reordering keep that
// invariant and never rely on unordered iteration.
class AnimationCommandLog {
public:
    uint32_t schemaVersion = 1;
    std::vector<AnimationCommand> commands;
    uint64_t nextSequence = 1;

    AnimationCommand* find(const std::string& id);
    const AnimationCommand* find(const std::string& id) const;
    int indexOf(const std::string& id) const;
    bool contains(const std::string& id) const;

    std::string allocateId(const std::string& prefix = "cmd_");
    uint64_t allocateSequence();

    bool add(AnimationCommand command, std::string* error = nullptr,
             bool assignMissingIdentity = true);
    bool remove(const std::string& id);
    bool removeAt(int index);
    bool duplicate(const std::string& id, std::string* newId = nullptr,
                   std::string* error = nullptr);
    // Chronological reorder within the command's timestamp group.
    bool moveToIndex(const std::string& id, int newIndex);
    bool setEnabled(const std::string& id, bool enabled);
    bool setStatus(const std::string& id, AnimationCommandStatus status,
                   const std::string& error = std::string(),
                   const std::string& validation = std::string());
    bool edit(const std::string& id, AnimationCommand updated,
              std::string* error = nullptr);
    std::vector<std::string> groupOf(const std::string& group) const;
    std::vector<std::string> idsInOrder() const;

    void sort();
    void normalizeSequences();
    // Returns enabled commands in deterministic dependency-valid order.
    // Missing dependencies, dependency cycles and duplicate ids fail.
    bool executionOrder(std::vector<const AnimationCommand*>& out,
                        std::string* error = nullptr,
                        bool enabledOnly = true) const;
    bool validate(const AnimationCommandRegistry& registry,
                  double framesPerSecond, double durationSeconds,
                  std::string* error = nullptr,
                  std::vector<std::string>* warnings = nullptr) const;
    uint64_t contentHash() const;

    void writeJson(class JsonWriter& writer) const;
    static bool readJson(const geojson::Value& node, AnimationCommandLog& out,
                         std::string* error = nullptr);
};
