#pragma once

#include "src/ui/widgets/Widget.hpp"
#include "src/ui/widgets/StatsOverlayData.hpp"

// "Stats" widget: loaded/visible counts, chunk mesh utilization and GPU memory
// budgets (the remainder of the former top-left StatsOverlay). Registered in
// WidgetManager so it is a normal movable/closable panel.
class StatsWidget : public Widget {
public:
    explicit StatsWidget(const StatsOverlayData* data = nullptr);
    void setData(const StatsOverlayData* data) { data_ = data; }
    void render() override;

private:
    const StatsOverlayData* data_ = nullptr;
};
