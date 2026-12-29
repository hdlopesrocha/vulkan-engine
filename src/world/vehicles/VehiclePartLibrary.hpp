#pragma once

#include <string>
#include <vector>

#include "src/world/vehicles/VehicleAssembly.hpp"
#include "src/world/vehicles/VehicleCompatibility.hpp"
#include "src/world/vehicles/VehiclePartDefinition.hpp"

// Centralized, file-backed vehicle component library. Built-in part
// definitions live in `assets/models/vehicles/parts` (read-only); user parts
// in `assets/models/vehicles/parts/user`. Adding a new external component
// requires only a valid `.vkpart` JSON file; no Creator code changes.
class VehiclePartLibrary {
public:
    static std::string defaultBuiltinDirectory();
    static std::string defaultUserDirectory();

    bool loadDefault(std::string* error = nullptr);
    bool loadDirectories(const std::string& builtinDirectory,
                         const std::string& userDirectory,
                         std::string* error = nullptr);
    void clear();

    const std::vector<VehiclePartDefinition>& parts() const { return parts_; }
    const VehiclePartDefinition* find(const std::string& id) const;
    std::vector<std::string> categories() const;
    std::vector<const VehiclePartDefinition*> browse(
        const std::string& query, const std::string& category,
        const VehicleAssembly* compatibilityVehicle = nullptr,
        bool compatibleOnly = false) const;

    bool saveUserPart(VehiclePartDefinition part, std::string* savedPath = nullptr,
                      std::string* error = nullptr);
    bool deleteUserPart(const std::string& id, std::string* error = nullptr);
    bool isBuiltIn(const std::string& id) const;
    const std::string& error() const { return error_; }

private:
    bool loadDirectory(const std::string& directory, bool builtIn,
                       std::string* error);
    void sortParts();

    std::string builtinDirectory_;
    std::string userDirectory_;
    std::vector<VehiclePartDefinition> parts_;
    std::string error_;
};
