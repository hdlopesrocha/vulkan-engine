#pragma once

#include <functional>

#include "src/ui/widgets/Widget.hpp"
#include "src/geometry/octree/compression/SdfCompressionStats.hpp"
#include "src/ui/widgets/StatsOverlayData.hpp"

// "Stats" widget: loaded/visible counts, chunk mesh utilization and GPU memory
// budgets (the remainder of the former top-left StatsOverlay). Registered in
// WidgetManager so it is a normal movable/closable panel.
class StatsWidget : public Widget {
public:
    using CompressionStatsProvider =
        std::function<const SdfCompressionStats*()>;

    explicit StatsWidget(const StatsOverlayData* data = nullptr,
                         CompressionStatsProvider compressionStats = {});
    void setData(const StatsOverlayData* data) { data_ = data; }
    void setCompressionStatsProvider(CompressionStatsProvider provider) {
        compressionStats_ = std::move(provider);
    }
    void render() override;

private:
    const StatsOverlayData* data_ = nullptr;
    CompressionStatsProvider compressionStats_;
};
