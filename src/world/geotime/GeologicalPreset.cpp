#include "src/world/geotime/GeologicalPreset.hpp"

#include <cstring>

#include "src/world/geotime/GeologicalTimelineConfig.hpp"

namespace {
GeologicalSpatialInfluence wholeMap() {
    GeologicalSpatialInfluence influence;
    influence.shape = GeologicalInfluenceShape::WholeMap;
    return influence;
}

GeologicalSpatialInfluence ellipse(float cx, float cz, float rx, float rz) {
    GeologicalSpatialInfluence influence;
    influence.shape = GeologicalInfluenceShape::Ellipse;
    influence.centerX = cx;
    influence.centerZ = cz;
    influence.radiusX = rx;
    influence.radiusZ = rz;
    return influence;
}

GeologicalSpatialInfluence circle(float cx, float cz, float radius) {
    GeologicalSpatialInfluence influence;
    influence.shape = GeologicalInfluenceShape::Circle;
    influence.centerX = cx;
    influence.centerZ = cz;
    influence.radiusX = radius;
    influence.radiusZ = radius;
    return influence;
}

GeologicalEvent makeEvent(const char* id, const char* label,
                          GeologicalEventType type, double startMyr,
                          double durationMyr, std::uint32_t seed) {
    GeologicalEvent event;
    event.id = id;
    event.label = label;
    event.type = type;
    event.startTimeYears = startMyr * 1.0e6;
    event.durationYears = durationMyr * 1.0e6;
    event.seed = seed;
    event.influence = wholeMap();
    return event;
}

void addTectonic(GeologicalTimelineConfig& config, const char* id,
                 const char* label, GeologicalEventType type, double start,
                 double duration, float displacement, float wavelength,
                 GeologicalSpatialInfluence influence, std::uint32_t seed,
                 const char* dependency = nullptr) {
    GeologicalEvent event = makeEvent(id, label, type, start, duration, seed);
    event.verticalDisplacementMeters = displacement;
    event.deformationWavelengthMeters = wavelength;
    event.influence = std::move(influence);
    if (dependency) event.dependencies.push_back(dependency);
    config.events.push_back(std::move(event));
}
} // namespace

const char* geologicalPresetName(GeologicalPreset preset) {
    switch (preset) {
        case GeologicalPreset::AncientMountainRange:
            return "Ancient Mountain Range";
        case GeologicalPreset::YoungUpliftedMountains:
            return "Young Uplifted Mountains";
        case GeologicalPreset::ErodedPlateau: return "Eroded Plateau";
        case GeologicalPreset::GlacialAlpineLandscape:
            return "Glacial Alpine Landscape";
        case GeologicalPreset::VolcanicRegion: return "Volcanic Region";
        case GeologicalPreset::SedimentaryBasin:
            return "Sedimentary Basin";
        case GeologicalPreset::RiverCarvedCanyon:
            return "River-Carved Canyon";
        case GeologicalPreset::CoastalLandscape: return "Coastal Landscape";
        default: return "?";
    }
}

const char* geologicalPresetKey(GeologicalPreset preset) {
    switch (preset) {
        case GeologicalPreset::AncientMountainRange:
            return "ancient-mountain-range";
        case GeologicalPreset::YoungUpliftedMountains:
            return "young-uplifted-mountains";
        case GeologicalPreset::ErodedPlateau: return "eroded-plateau";
        case GeologicalPreset::GlacialAlpineLandscape:
            return "glacial-alpine-landscape";
        case GeologicalPreset::VolcanicRegion: return "volcanic-region";
        case GeologicalPreset::SedimentaryBasin: return "sedimentary-basin";
        case GeologicalPreset::RiverCarvedCanyon:
            return "river-carved-canyon";
        case GeologicalPreset::CoastalLandscape: return "coastal-landscape";
        default: return "ancient-mountain-range";
    }
}

GeologicalPreset geologicalPresetFromKey(const char* key) {
    if (!key) return GeologicalPreset::AncientMountainRange;
    for (int i = 0; i < static_cast<int>(kGeologicalPresetCount); ++i) {
        const auto preset = static_cast<GeologicalPreset>(i);
        if (std::strcmp(key, geologicalPresetKey(preset)) == 0) return preset;
    }
    return GeologicalPreset::AncientMountainRange;
}

void applyGeologicalPreset(GeologicalTimelineConfig& config,
                           GeologicalPreset preset) {
    config.preset = preset;
    config.events.clear();
    config.startAgeMa = 20.0;
    config.endAgeMa = 0.0;
    config.checkpointIntervalYears = 2.0e6;
    config.maxCheckpoints = 8;
    config.fallbackTemperatureC = 8.0f;

    switch (preset) {
        case GeologicalPreset::AncientMountainRange: {
            config.startAgeMa = 40.0;
            config.endAgeMa = 0.0;
            config.checkpointIntervalYears = 4.0e6;
            addTectonic(config, "ancient-orogeny", "Ancient Mountain Orogeny",
                        GeologicalEventType::MountainBuilding, 0.0, 8.0, 1350.0f,
                        5120.0f, ellipse(0.0f, 0.0f, 3200.0f, 2600.0f),
                        0x1201u);
            GeologicalEvent fold =
                makeEvent("ancient-folding", "Regional Folding",
                          GeologicalEventType::Folding, 8.0, 4.0, 0x1202u);
            fold.foldAmplitudeMeters = 190.0f;
            fold.foldWavelengthMeters = 1900.0f;
            fold.orientationDegrees = 24.0f;
            fold.influence = ellipse(0.0f, 0.0f, 3400.0f, 2800.0f);
            fold.dependencies = {"ancient-orogeny"};
            config.events.push_back(std::move(fold));
            GeologicalEvent fault =
                makeEvent("ancient-fault", "Range-Bounding Normal Fault",
                          GeologicalEventType::Faulting, 11.0, 2.0, 0x1203u);
            fault.faultType = GeologicalFaultType::Normal;
            fault.faultThrowMeters = 170.0f;
            fault.faultZoneWidthMeters = 140.0f;
            fault.faultLengthMeters = 5600.0f;
            fault.faultStrikeDegrees = 32.0f;
            fault.influence = wholeMap();
            fault.dependencies = {"ancient-orogeny"};
            config.events.push_back(std::move(fault));
            GeologicalEvent erosion =
                makeEvent("ancient-erosion", "Long Hydraulic Weathering",
                          GeologicalEventType::HydraulicErosion, 14.0, 12.0,
                          0x1204u);
            erosion.erosionIterations = 5;
            erosion.maxErosionDepthMeters = 34.0f;
            erosion.hydraulicStrength = 1.25f;
            erosion.weatheringStrength = 0.7f;
            erosion.influence = wholeMap();
            erosion.dependencies = {"ancient-orogeny"};
            config.events.push_back(std::move(erosion));
            GeologicalEvent sediment =
                makeEvent("ancient-sediment", "Piedmont Sedimentation",
                          GeologicalEventType::Sedimentation, 25.0, 4.0,
                          0x1205u);
            sediment.depositType = GeologicalDepositType::Sedimentary;
            sediment.depositThicknessMeters = 32.0f;
            sediment.influence = circle(900.0f, 700.0f, 2400.0f);
            sediment.dependencies = {"ancient-erosion"};
            config.events.push_back(std::move(sediment));
            GeologicalEvent weather =
                makeEvent("ancient-weathering", "Late Weathering",
                          GeologicalEventType::Weathering, 29.0, 9.0,
                          0x1206u);
            weather.weatheringStrength = 0.8f;
            weather.erosionIterations = 2;
            weather.influence = wholeMap();
            weather.dependencies = {"ancient-orogeny"};
            config.events.push_back(std::move(weather));
            break;
        }
        case GeologicalPreset::YoungUpliftedMountains: {
            config.startAgeMa = 5.0;
            config.endAgeMa = 0.0;
            config.checkpointIntervalYears = 1.0e6;
            addTectonic(config, "young-uplift", "Rapid Young Uplift",
                        GeologicalEventType::MountainBuilding, 0.0, 2.0, 920.0f,
                        3600.0f, ellipse(0.0f, 0.0f, 2600.0f, 2200.0f),
                        0x1301u);
            GeologicalEvent fold =
                makeEvent("young-folding", "Young Folding",
                          GeologicalEventType::Folding, 1.4, 1.2, 0x1302u);
            fold.foldAmplitudeMeters = 95.0f;
            fold.foldWavelengthMeters = 1700.0f;
            fold.orientationDegrees = 68.0f;
            fold.influence = ellipse(0.0f, 0.0f, 3000.0f, 2500.0f);
            fold.dependencies = {"young-uplift"};
            config.events.push_back(std::move(fold));
            GeologicalEvent fault =
                makeEvent("young-thrust", "Young Reverse Fault",
                          GeologicalEventType::Faulting, 2.0, 1.2, 0x1303u);
            fault.faultType = GeologicalFaultType::Reverse;
            fault.faultThrowMeters = 120.0f;
            fault.faultZoneWidthMeters = 110.0f;
            fault.faultLengthMeters = 4400.0f;
            fault.faultStrikeDegrees = 110.0f;
            fault.influence = wholeMap();
            fault.dependencies = {"young-uplift"};
            config.events.push_back(std::move(fault));
            GeologicalEvent incision =
                makeEvent("young-incision", "Rapid River Incision",
                          GeologicalEventType::RiverIncision, 2.6, 2.2,
                          0x1304u);
            incision.erosionIterations = 4;
            incision.maxErosionDepthMeters = 26.0f;
            incision.hydraulicStrength = 1.45f;
            incision.influence = wholeMap();
            incision.dependencies = {"young-uplift"};
            config.events.push_back(std::move(incision));
            GeologicalEvent thermal =
                makeEvent("young-thermal", "Young Talus Relaxation",
                          GeologicalEventType::ThermalErosion, 3.5, 1.3,
                          0x1305u);
            thermal.erosionIterations = 2;
            thermal.thermalStrength = 0.85f;
            thermal.weatheringStrength = 0.0f;
            thermal.influence = wholeMap();
            thermal.dependencies = {"young-uplift"};
            config.events.push_back(std::move(thermal));
            break;
        }
        case GeologicalPreset::ErodedPlateau: {
            config.startAgeMa = 30.0;
            config.endAgeMa = 0.0;
            config.checkpointIntervalYears = 3.0e6;
            config.substrateResistance = 0.82f;
            addTectonic(config, "plateau-lift", "Broad Plateau Uplift",
                        GeologicalEventType::TectonicUplift, 0.0, 5.0, 700.0f,
                        6000.0f, wholeMap(), 0x1401u);
            GeologicalEvent weather =
                makeEvent("plateau-weathering", "Plateau Weathering",
                          GeologicalEventType::Weathering, 5.0, 16.0,
                          0x1402u);
            weather.weatheringStrength = 0.75f;
            weather.erosionIterations = 3;
            weather.maxErosionDepthMeters = 22.0f;
            weather.dependencies = {"plateau-lift"};
            config.events.push_back(std::move(weather));
            GeologicalEvent erosion =
                makeEvent("plateau-erosion", "Plateau Dissection",
                          GeologicalEventType::HydraulicErosion, 7.0, 19.0,
                          0x1403u);
            erosion.erosionIterations = 6;
            erosion.maxErosionDepthMeters = 40.0f;
            erosion.hydraulicStrength = 0.95f;
            erosion.thermalStrength = 0.7f;
            erosion.dependencies = {"plateau-lift"};
            config.events.push_back(std::move(erosion));
            GeologicalEvent river =
                makeEvent("plateau-incision", "Plateau River Incision",
                          GeologicalEventType::RiverIncision, 12.0, 16.0,
                          0x1404u);
            river.erosionIterations = 4;
            river.maxErosionDepthMeters = 32.0f;
            river.hydraulicStrength = 1.2f;
            river.dependencies = {"plateau-lift"};
            config.events.push_back(std::move(river));
            GeologicalEvent thermal =
                makeEvent("plateau-thermal", "Plateau Slope Relaxation",
                          GeologicalEventType::ThermalErosion, 18.0, 10.0,
                          0x1405u);
            thermal.erosionIterations = 2;
            thermal.thermalStrength = 0.75f;
            thermal.dependencies = {"plateau-lift"};
            config.events.push_back(std::move(thermal));
            break;
        }
        case GeologicalPreset::GlacialAlpineLandscape: {
            config.startAgeMa = 12.0;
            config.endAgeMa = 0.0;
            config.checkpointIntervalYears = 1.5e6;
            addTectonic(config, "alpine-uplift", "Alpine Uplift",
                        GeologicalEventType::MountainBuilding, 0.0, 3.5, 860.0f,
                        3600.0f, ellipse(0.0f, -700.0f, 3200.0f, 2300.0f),
                        0x1501u);
            GeologicalEvent fold =
                makeEvent("alpine-folding", "Alpine Folding",
                          GeologicalEventType::Folding, 2.8, 2.0, 0x1502u);
            fold.foldAmplitudeMeters = 130.0f;
            fold.foldWavelengthMeters = 2100.0f;
            fold.orientationDegrees = 5.0f;
            fold.influence = ellipse(0.0f, -600.0f, 3200.0f, 2400.0f);
            fold.dependencies = {"alpine-uplift"};
            config.events.push_back(std::move(fold));
            GeologicalEvent glacial =
                makeEvent("alpine-glaciation", "Alpine Glaciation",
                          GeologicalEventType::Glacial, 4.0, 6.0, 0x1503u);
            glacial.influence = ellipse(0.0f, -700.0f, 3300.0f, 2600.0f);
            glacial.glacierTemperatureThresholdC = 0.0f;
            glacial.snowAccumulationScale = 1.25f;
            glacial.glacierFlowDirectionDegrees = 90.0f;
            glacial.glacierErosionIntensity = 1.35f;
            glacial.glacierFlowIterations = 4.0f;
            glacial.glacierMoraineFraction = 0.45f;
            glacial.glacierTillThicknessMeters = 24.0f;
            glacial.glacierLakeBasinDepthMeters = 28.0f;
            glacial.dependencies = {"alpine-uplift"};
            config.events.push_back(std::move(glacial));
            GeologicalEvent retreat =
                makeEvent("alpine-postglacial", "Post-Glacial Fluvial Rework",
                          GeologicalEventType::HydraulicErosion, 9.8, 1.8,
                          0x1504u);
            retreat.erosionIterations = 2;
            retreat.maxErosionDepthMeters = 12.0f;
            retreat.hydraulicStrength = 0.9f;
            retreat.dependencies = {"alpine-glaciation"};
            config.events.push_back(std::move(retreat));
            break;
        }
        case GeologicalPreset::VolcanicRegion: {
            config.startAgeMa = 15.0;
            config.endAgeMa = 0.0;
            config.checkpointIntervalYears = 2.0e6;
            addTectonic(config, "volcanic-backarc", "Back-Arc Uplift",
                        GeologicalEventType::TectonicUplift, 0.0, 2.0, 180.0f,
                        5200.0f, wholeMap(), 0x1601u);
            GeologicalEvent volcano =
                makeEvent("volcano-main", "Stratovolcano and Lava Field",
                          GeologicalEventType::Volcanic, 2.0, 3.0, 0x1602u);
            volcano.influence = circle(500.0f, -300.0f, 2600.0f);
            volcano.volcanicConeHeightMeters = 420.0f;
            volcano.volcanicConeRadiusMeters = 1200.0f;
            volcano.volcanicCraterRadiusMeters = 180.0f;
            volcano.volcanicCraterDepthMeters = 70.0f;
            volcano.volcanicCalderaRadiusMeters = 520.0f;
            volcano.volcanicCalderaCollapseMeters = 80.0f;
            volcano.lavaFlowLengthMeters = 2500.0f;
            volcano.lavaFlowWidthMeters = 340.0f;
            volcano.lavaFlowThicknessMeters = 28.0f;
            volcano.lavaFlowDirectionDegrees = 45.0f;
            volcano.depositThicknessMeters = 35.0f;
            volcano.dependencies = {"volcanic-backarc"};
            config.events.push_back(std::move(volcano));
            GeologicalEvent volcano2 =
                makeEvent("volcano-flank", "Flank Vent Eruption",
                          GeologicalEventType::Volcanic, 6.0, 2.0, 0x1603u);
            volcano2.influence = circle(-900.0f, 500.0f, 2000.0f);
            volcano2.volcanicConeHeightMeters = 250.0f;
            volcano2.volcanicConeRadiusMeters = 850.0f;
            volcano2.volcanicCraterRadiusMeters = 120.0f;
            volcano2.volcanicCraterDepthMeters = 45.0f;
            volcano2.volcanicCalderaRadiusMeters = 0.0f;
            volcano2.volcanicCalderaCollapseMeters = 0.0f;
            volcano2.lavaFlowLengthMeters = 1500.0f;
            volcano2.lavaFlowWidthMeters = 220.0f;
            volcano2.lavaFlowThicknessMeters = 18.0f;
            volcano2.lavaFlowDirectionDegrees = 160.0f;
            volcano2.depositThicknessMeters = 20.0f;
            volcano2.dependencies = {"volcano-main"};
            config.events.push_back(std::move(volcano2));
            GeologicalEvent weather =
                makeEvent("volcanic-weathering", "Volcanic Weathering",
                          GeologicalEventType::Weathering, 8.0, 5.5,
                          0x1604u);
            weather.weatheringStrength = 0.65f;
            weather.erosionIterations = 3;
            weather.maxErosionDepthMeters = 18.0f;
            weather.dependencies = {"volcano-main"};
            config.events.push_back(std::move(weather));
            GeologicalEvent erosion =
                makeEvent("volcanic-erosion", "Volcanic Flank Erosion",
                          GeologicalEventType::HydraulicErosion, 9.0, 5.4,
                          0x1605u);
            erosion.erosionIterations = 3;
            erosion.maxErosionDepthMeters = 22.0f;
            erosion.hydraulicStrength = 0.85f;
            erosion.dependencies = {"volcano-main"};
            config.events.push_back(std::move(erosion));
            break;
        }
        case GeologicalPreset::SedimentaryBasin: {
            config.startAgeMa = 35.0;
            config.endAgeMa = 0.0;
            config.checkpointIntervalYears = 3.0e6;
            addTectonic(config, "basin-subsidence", "Basin Subsidence",
                        GeologicalEventType::TectonicSubsidence, 0.0, 8.0,
                        -520.0f, 4600.0f,
                        ellipse(0.0f, 0.0f, 3600.0f, 2900.0f), 0x1701u);
            GeologicalEvent sediment =
                makeEvent("basin-lower-sediment", "Lower Basin Sediment",
                          GeologicalEventType::Sedimentation, 2.0, 10.0,
                          0x1702u);
            sediment.depositType = GeologicalDepositType::Sedimentary;
            sediment.depositThicknessMeters = 170.0f;
            sediment.compactionFraction = 0.30f;
            sediment.influence = ellipse(0.0f, 0.0f, 3400.0f, 2800.0f);
            sediment.dependencies = {"basin-subsidence"};
            config.events.push_back(std::move(sediment));
            GeologicalEvent compaction =
                makeEvent("basin-compaction", "Burial Compaction",
                          GeologicalEventType::Compaction, 12.0, 2.0,
                          0x1703u);
            compaction.compactionFraction = 0.30f;
            compaction.influence = ellipse(0.0f, 0.0f, 3400.0f, 2800.0f);
            compaction.dependencies = {"basin-lower-sediment"};
            config.events.push_back(std::move(compaction));
            GeologicalEvent upper =
                makeEvent("basin-upper-sediment", "Upper Basin Sediment",
                          GeologicalEventType::Sedimentation, 14.0, 6.0,
                          0x1704u);
            upper.depositType = GeologicalDepositType::Sand;
            upper.depositThicknessMeters = 105.0f;
            upper.unconformity = true;
            upper.influence = ellipse(0.0f, 0.0f, 3300.0f, 2700.0f);
            upper.dependencies = {"basin-compaction"};
            config.events.push_back(std::move(upper));
            GeologicalEvent uplift =
                makeEvent("basin-inversion", "Basin Inversion Uplift",
                          GeologicalEventType::TectonicUplift, 20.0, 3.0,
                          0x1705u);
            uplift.verticalDisplacementMeters = 260.0f;
            uplift.influence = ellipse(0.0f, 0.0f, 3600.0f, 2800.0f);
            uplift.dependencies = {"basin-upper-sediment"};
            config.events.push_back(std::move(uplift));
            GeologicalEvent erosion =
                makeEvent("basin-inversion-erosion", "Inversion Erosion",
                          GeologicalEventType::HydraulicErosion, 23.0, 10.0,
                          0x1706u);
            erosion.erosionIterations = 4;
            erosion.maxErosionDepthMeters = 36.0f;
            erosion.dependencies = {"basin-inversion"};
            config.events.push_back(std::move(erosion));
            break;
        }
        case GeologicalPreset::RiverCarvedCanyon: {
            config.startAgeMa = 10.0;
            config.endAgeMa = 0.0;
            config.checkpointIntervalYears = 1.5e6;
            addTectonic(config, "canyon-lift", "Canyon Plateau Uplift",
                        GeologicalEventType::TectonicUplift, 0.0, 2.0, 520.0f,
                        5200.0f, wholeMap(), 0x1801u);
            GeologicalEvent incision =
                makeEvent("canyon-incision", "Main River Incision",
                          GeologicalEventType::RiverIncision, 2.0, 6.0,
                          0x1802u);
            incision.erosionIterations = 5;
            incision.maxErosionDepthMeters = 38.0f;
            incision.hydraulicStrength = 1.55f;
            incision.sedimentTransportCapacity = 1.25f;
            incision.influence = wholeMap();
            incision.dependencies = {"canyon-lift"};
            config.events.push_back(std::move(incision));
            GeologicalEvent tributary =
                makeEvent("canyon-tributaries", "Tributary Incision",
                          GeologicalEventType::HydraulicErosion, 3.5, 5.0,
                          0x1803u);
            tributary.erosionIterations = 3;
            tributary.maxErosionDepthMeters = 24.0f;
            tributary.hydraulicStrength = 1.1f;
            tributary.dependencies = {"canyon-lift"};
            config.events.push_back(std::move(tributary));
            GeologicalEvent thermal =
                makeEvent("canyon-walls", "Canyon Wall Relaxation",
                          GeologicalEventType::ThermalErosion, 4.0, 5.5,
                          0x1804u);
            thermal.erosionIterations = 2;
            thermal.thermalStrength = 0.9f;
            thermal.dependencies = {"canyon-lift"};
            config.events.push_back(std::move(thermal));
            break;
        }
        case GeologicalPreset::CoastalLandscape: {
            config.startAgeMa = 8.0;
            config.endAgeMa = 0.0;
            config.checkpointIntervalYears = 1.5e6;
            addTectonic(config, "coastal-uplift", "Coastal Hinterland Uplift",
                        GeologicalEventType::TectonicUplift, 0.0, 2.0, 260.0f,
                        4800.0f, ellipse(-800.0f, -500.0f, 3600.0f, 2800.0f),
                        0x1901u);
            GeologicalEvent rise =
                makeEvent("sea-level-rise", "Mid-Holocene Sea-Level Rise",
                          GeologicalEventType::SeaLevelChange, 0.6, 2.4,
                          0x1902u);
            rise.targetSeaLevelMeters = 55.0f;
            rise.coastalErosionStrength = 0.75f;
            rise.coastalDepositionStrength = 0.65f;
            rise.shorelineBandMeters = 420.0f;
            rise.coastalDepositThicknessMeters = 8.0f;
            rise.influence = wholeMap();
            rise.dependencies = {"coastal-uplift"};
            config.events.push_back(std::move(rise));
            GeologicalEvent fall =
                makeEvent("sea-level-fall", "Late Sea-Level Fall",
                          GeologicalEventType::SeaLevelChange, 3.6, 1.8,
                          0x1903u);
            fall.targetSeaLevelMeters = -28.0f;
            fall.coastalErosionStrength = 0.55f;
            fall.coastalDepositionStrength = 0.75f;
            fall.shorelineBandMeters = 480.0f;
            fall.coastalDepositThicknessMeters = 7.0f;
            fall.influence = wholeMap();
            fall.dependencies = {"sea-level-rise"};
            config.events.push_back(std::move(fall));
            GeologicalEvent river =
                makeEvent("coastal-river", "Coastal River Incision",
                          GeologicalEventType::RiverIncision, 2.5, 3.5,
                          0x1904u);
            river.erosionIterations = 3;
            river.maxErosionDepthMeters = 20.0f;
            river.dependencies = {"coastal-uplift"};
            config.events.push_back(std::move(river));
            GeologicalEvent recovery =
                makeEvent("sea-level-recovery", "Present Sea-Level Recovery",
                          GeologicalEventType::SeaLevelChange, 5.5, 2.0,
                          0x1905u);
            recovery.targetSeaLevelMeters = 18.0f;
            recovery.coastalErosionStrength = 0.45f;
            recovery.coastalDepositionStrength = 0.65f;
            recovery.shorelineBandMeters = 400.0f;
            recovery.coastalDepositThicknessMeters = 6.0f;
            recovery.influence = wholeMap();
            recovery.dependencies = {"sea-level-fall"};
            config.events.push_back(std::move(recovery));
            GeologicalEvent weather =
                makeEvent("coastal-weathering", "Coastal Weathering",
                          GeologicalEventType::Weathering, 4.5, 3.0,
                          0x1906u);
            weather.weatheringStrength = 0.55f;
            weather.erosionIterations = 2;
            weather.maxErosionDepthMeters = 14.0f;
            weather.dependencies = {"coastal-uplift"};
            config.events.push_back(std::move(weather));
            break;
        }
        default:
            break;
    }
    config.sanitize();
}
