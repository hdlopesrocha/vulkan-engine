#pragma once

#include <memory>
#include <string>
#include <vector>

#include "src/world/vehicles/VehicleDocument.hpp"

// Library of versioned `.vkvehicle` definitions. Built-in definitions live in
// `assets/models/vehicles/builtin` (read-only), user-created definitions in
// `assets/models/vehicles/user`. Definitions are shared immutable documents;
// vehicle instances copy them into independent VehicleAssembly objects.
class VehicleLibrary {
public:
    static std::string defaultBuiltinDirectory();
    static std::string defaultUserDirectory();

    bool loadDefault(std::string* error = nullptr);
    bool loadDirectories(const std::string& builtinDirectory,
                         const std::string& userDirectory,
                         std::string* error = nullptr);
    void clear();

    std::vector<std::shared_ptr<const VehicleDocument>> definitions() const {
        return definitions_;
    }
    std::vector<std::shared_ptr<const VehicleDocument>> builtinDefinitions() const;
    std::vector<std::shared_ptr<const VehicleDocument>> userDefinitions() const;
    std::shared_ptr<const VehicleDocument> find(const std::string& id) const;
    size_t size() const { return definitions_.size(); }
    const std::string& error() const { return error_; }

    // Saves a user definition (never overwrites a built-in id), updates the
    // library and returns the stored path.
    bool saveUserDocument(VehicleDocument document, std::string* savedPath = nullptr,
                          std::string* error = nullptr);
    bool deleteUserDocument(const std::string& id, std::string* error = nullptr);
    bool isBuiltIn(const std::string& id) const;

private:
    bool loadDirectory(const std::string& directory, bool builtIn,
                       std::string* error);
    void rebuildIndex();

    std::string builtinDirectory_;
    std::string userDirectory_;
    std::vector<std::shared_ptr<const VehicleDocument>> definitions_;
    std::string error_;
};
