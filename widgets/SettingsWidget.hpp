#pragma once

#include "Widget.hpp"
#include "types/Settings.hpp"
#include <imgui.h>

struct AtmosphereSettings;
struct CloudSettings;
struct SkySettings;
class SurfaceMappingManager;

class SettingsWidget : public Widget {
public:
    explicit SettingsWidget(Settings& settings,
                            AtmosphereSettings* atmosphere = nullptr,
                            CloudSettings* clouds = nullptr,
                            SkySettings* sky = nullptr,
                            SurfaceMappingManager* mapping = nullptr);
    
    void render() override;
    
private:
    Settings& settings;
    AtmosphereSettings* atmosphere = nullptr;
    CloudSettings* clouds = nullptr;
    SkySettings* sky = nullptr;
    SurfaceMappingManager* surfaceMapping = nullptr;

    void resetToDefaults();
};
