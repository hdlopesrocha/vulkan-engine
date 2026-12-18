#pragma once

#include "Widget.hpp"
#include "StatsOverlayData.hpp"

// "Stats" widget: loaded/visible counts, chunk mesh utilization and GPU memory
// budgets (the remainder of the former top-left StatsOverlay). Registered in
// WidgetManager so it is a normal movable/closable panel.
class StatsWidget : public Widget {
public:
    explicit StatsWidget(const app::StatsOverlayData* data = nullptr);
    void setData(const app::StatsOverlayData* data) { data_ = data; }
    void render() override;

private:
    const app::StatsOverlayData* data_ = nullptr;
};
