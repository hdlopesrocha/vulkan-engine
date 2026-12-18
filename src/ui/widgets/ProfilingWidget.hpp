#pragma once

#include <cstdint>

#include "src/ui/widgets/Widget.hpp"
#include "src/ui/widgets/StatsOverlayData.hpp"

// "Profiling" widget: GPU/CPU timing and SDF-engine counters from the
// app-filled StatsOverlayData snapshot. Registered in WidgetManager so the
// former fixed top-left profiling overlay is a normal movable/closable panel.
class ProfilingWidget : public Widget {
public:
    explicit ProfilingWidget(const StatsOverlayData* data = nullptr);
    void setData(const StatsOverlayData* data) { data_ = data; }
    void render() override;

private:
    const StatsOverlayData* data_ = nullptr;
    uint64_t lastSubmits_ = 0;
};
