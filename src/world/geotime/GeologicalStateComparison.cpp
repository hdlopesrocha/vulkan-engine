#include "src/world/geotime/GeologicalStateComparison.hpp"

#include <algorithm>
#include <cmath>

GeologicalStateComparison compareGeologicalStates(
    const GeologicalState& a, const GeologicalState& b) {
    GeologicalStateComparison out;
    if (!a.valid() || !b.valid() ||
        a.cellCount() != b.cellCount() ||
        a.gridWidth() != b.gridWidth() ||
        a.gridHeight() != b.gridHeight()) {
        return out;
    }
    out.valid = true;
    out.ageMaA = a.currentAgeMa();
    out.ageMaB = b.currentAgeMa();
    out.layerCountA = a.layers().size();
    out.layerCountB = b.layers().size();
    out.seaLevelDifferenceMeters = static_cast<double>(
        b.seaLevelMeters() - a.seaLevelMeters());
    double sumAbs = 0.0;
    double sumSigned = 0.0;
    double sumResistanceDiff = 0.0;
    const std::size_t n = a.cellCount();
    for (std::size_t i = 0; i < n; ++i) {
        const double dh = static_cast<double>(b.heights()[i] -
                                              a.heights()[i]);
        out.maxHeightDifferenceMeters =
            std::max(out.maxHeightDifferenceMeters, std::abs(dh));
        sumAbs += std::abs(dh);
        sumSigned += dh;
        out.maxErosionDifferenceMeters = std::max(
            out.maxErosionDifferenceMeters,
            static_cast<double>(std::abs(b.erosionDepthField()[i] -
                                         a.erosionDepthField()[i])));
        out.maxGlacierDifferenceMeters = std::max(
            out.maxGlacierDifferenceMeters,
            static_cast<double>(std::abs(b.glacierThicknessField()[i] -
                                         a.glacierThicknessField()[i])));
        out.maxRiverIncisionDifferenceMeters = std::max(
            out.maxRiverIncisionDifferenceMeters,
            static_cast<double>(std::abs(b.riverIncisionField()[i] -
                                         a.riverIncisionField()[i])));
        out.maxSoilDepthDifferenceMeters = std::max(
            out.maxSoilDepthDifferenceMeters,
            static_cast<double>(std::abs(b.soilDepthField()[i] -
                                         a.soilDepthField()[i])));
        sumResistanceDiff += static_cast<double>(
            b.resistanceField()[i] - a.resistanceField()[i]);
    }
    if (n > 0) {
        out.meanHeightDifferenceMeters = sumAbs / static_cast<double>(n);
        out.signedMeanHeightDifferenceMeters =
            sumSigned / static_cast<double>(n);
        out.meanResistanceDifference =
            sumResistanceDiff / static_cast<double>(n);
    }
    out.identicalStratigraphy = a.sameLayers(b);
    return out;
}
