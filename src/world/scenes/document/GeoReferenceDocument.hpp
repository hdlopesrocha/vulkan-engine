#pragma once

#include <string>

class JsonWriter;

// Versioned `.vkgeo` georeference document (format "vulkan-georeference", v1).
// Separates a satellite-DEM site's coordinate system, crop bounds, DEM extent,
// ocean slab and staged OSM data paths from its `.vkscene` recipe. A scene
// points at one document from `sceneConfiguration.georeference`.
class GeoReferenceDocument {
public:
    static constexpr int kFormatVersion = 1;
    static constexpr const char* kFormatIdentifier = "vulkan-georeference";
    static constexpr const char* kExtension = ".vkgeo";

    std::string name = "Untitled Georeference";
    std::string description;
    std::string engineVersion = "0.1.0";
    int formatVersion = kFormatVersion;

    std::string site;
    std::string targetSrs;
    int utmZone = 0;
    double centerEasting = 0.0;
    double centerNorthing = 0.0;
    double extentX = 0.0;
    double extentZ = 0.0;
    double pixelSize = 0.0;
    double minElevation = 0.0;
    double maxElevation = 0.0;
    double minY = 0.0;
    double maxY = 0.0;
    double mapRootSize = 0.0;
    double waterLevel = 0.0;

    std::string heightmapDirectory;
    std::string forestData;
    std::string waterData;

    // Optional ocean slab (Madeira). All zero when the site has no ocean ring.
    double oceanHalfExtent = 0.0;
    double oceanTileSize = 0.0;
    double oceanDepth = 0.0;
    double oceanRootSize = 0.0;

    std::string sourcePath;

    bool validate(std::string* error = nullptr) const;
    std::string serialize() const;
    bool deserialize(const std::string& json, std::string* error = nullptr);
    bool saveToFile(const std::string& path, std::string* error = nullptr) const;
    bool loadFromFile(const std::string& path, std::string* error = nullptr);

    // Resolves a configured `.vkgeo` path (absolute, CWD-relative, relative to
    // the owning scene file, or under the staged assets directory).
    static std::string resolvePath(const std::string& configured,
                                   const std::string& ownerDocumentPath = {});
};
