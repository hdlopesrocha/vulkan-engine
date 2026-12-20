#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "src/core/animation/AnimationCommand.hpp"
#include "src/core/animation/AnimationSceneHost.hpp"

// Data-driven command registry. A command type is described entirely by its
// schema metadata plus validation, migration and execution hooks; command data
// itself stays plain serializable JSON.
class AnimationCommandRegistry {
public:
    using Validator = std::function<bool(const AnimationCommand&, std::string*)>;
    using Migrator = std::function<bool(AnimationCommand&, std::string*)>;
    using Executor = std::function<bool(AnimationSceneHost&, const AnimationCommand&,
                                        std::string*)>;

    struct Entry {
        std::string type;
        std::string displayName;
        std::string category;
        uint32_t schemaVersion = 1;
        bool reversible = false;
        Validator validate;
        Migrator migrate;
        Executor execute;
    };

    AnimationCommandRegistry();

    void registerCommand(Entry entry);
    bool unregisterCommand(const std::string& type);
    const Entry* find(const std::string& type) const;
    bool isRegistered(const std::string& type) const { return find(type) != nullptr; }

    bool migrateCommand(AnimationCommand& command, std::string* error = nullptr) const;
    bool validateCommand(const AnimationCommand& command,
                         std::string* error = nullptr) const;
    bool executeCommand(const AnimationCommand& command, AnimationSceneHost& host,
                        std::string* error = nullptr) const;

    const std::vector<Entry>& entries() const { return entries_; }
    std::vector<std::string> types() const;
    std::vector<std::string> categories() const;

    // Registers the built-in scene/brush/environment/render/camera catalogue.
    void registerBuiltins();
    static AnimationCommandRegistry withBuiltins();

private:
    std::vector<Entry> entries_;
};
