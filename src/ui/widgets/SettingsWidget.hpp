#pragma once

#include "src/ui/widgets/Widget.hpp"
#include "src/core/settings/Settings.hpp"
#include <imgui.h>
#include <string>

struct AtmosphereSettings;
struct CloudSettings;
struct SkySettings;
class SurfaceMappingManager;
class SettingsDocument;

class SettingsWidget : public Widget {
public:
    explicit SettingsWidget(Settings& settings,
                            AtmosphereSettings* atmosphere = nullptr,
                            CloudSettings* clouds = nullptr,
                            SkySettings* sky = nullptr,
                            SurfaceMappingManager* mapping = nullptr,
                            SettingsDocument* document = nullptr);
    
    void render() override;
    
private:
    Settings& settings;
    AtmosphereSettings* atmosphere = nullptr;
    CloudSettings* clouds = nullptr;
    SkySettings* sky = nullptr;
    SurfaceMappingManager* surfaceMapping = nullptr;
    SettingsDocument* document = nullptr;
    std::string documentStatus;

    void resetToDefaults();
};
