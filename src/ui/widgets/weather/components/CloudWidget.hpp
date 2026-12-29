#pragma once

#include "src/ui/widgets/Widget.hpp"
#include "src/world/weather/CloudSettings.hpp"

namespace weather { class WeatherSystem; }

class CloudWidget : public Widget {
public:
    explicit CloudWidget(CloudSettings& settings,
                         weather::WeatherSystem* weather = nullptr);
    void render() override;
    // Draws the sections without opening a window (Weather widget Clouds tab).
    void renderContent();
    // Rebinds the dynamic weather/evolution editor on scene switch.
    void setWeatherSystem(weather::WeatherSystem* weatherSystem);

private:
    CloudSettings& settings;
    weather::WeatherSystem* weather = nullptr;
};
