#pragma once

#include <string>
#include <vector>

#include "src/core/settings/document/SettingsDocument.hpp"

// Sorted discovery of `.vksettings` documents (assets/settings by default).
class SettingsDocumentLibrary {
public:
    bool loadDirectory(const std::string& directory,
                       std::string* error = nullptr);
    bool loadDefault(std::string* error = nullptr);
    void clear();
    bool empty() const { return documents_.empty(); }
    const std::vector<SettingsDocument>& documents() const { return documents_; }
    const std::vector<std::string>& filenames() const { return filenames_; }
    const SettingsDocument* findByName(const std::string& name) const;
    const SettingsDocument* findByFilename(const std::string& filename) const;

    static std::string findDefaultFile();
    static std::string findBuiltinDirectory();
    static std::string makeAbsoluteGuide();

private:
    std::vector<SettingsDocument> documents_;
    std::vector<std::string> filenames_;
};
