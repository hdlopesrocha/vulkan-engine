#pragma once

#include <string>
#include <vector>

#include "src/world/weather/document/WeatherDocument.hpp"
#include "src/world/weather/document/WeatherProfileReference.hpp"

// Deterministic library of `.vkweather` climate documents (assets/weather by
// default). Mirrors SceneDocumentLibrary: sorted discovery, validation,
// duplicate-ID rejection, lookup by ID or filename and staged fallbacks.
class WeatherDocumentLibrary {
public:
    bool loadDirectory(const std::string& directory, std::string* error = nullptr);
    bool loadBuiltins(std::string* error = nullptr);
    void clear();
    bool empty() const { return documents_.empty(); }
    const std::vector<WeatherDocument>& documents() const { return documents_; }
    const std::vector<std::string>& filenames() const { return filenames_; }
    const WeatherDocument* findById(const std::string& id) const;
    const WeatherDocument* findByFilename(const std::string& filename) const;
    const WeatherDocument* findByPath(const std::string& path) const;
    const std::string* filenameFor(const WeatherDocument* document) const;
    bool resolveReference(const WeatherProfileReference& reference,
                          const std::string& sceneDirectory,
                          WeatherDocument& out,
                          std::string* resolvedPath = nullptr,
                          std::string* error = nullptr) const;

    static std::string findBuiltinDirectory();
    static std::string resolveReferencePath(const WeatherProfileReference& reference,
                                            const std::string& sceneDirectory = {});

private:
    std::vector<WeatherDocument> documents_;
    std::vector<std::string> filenames_;
};
