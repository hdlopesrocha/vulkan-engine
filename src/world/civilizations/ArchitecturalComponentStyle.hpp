#pragma once

// Architectural component style parameters. Populated by the existing
// ArchitecturalStyleCatalog / ReligiousStyleCatalog from the
// ArchitecturalStyleProfile / ReligiousArchitectureProfile (which remain the
// single style source of truth). Components consume only this compact value
// object, never the full generator configuration or a second style database.
struct ArchitecturalComponentStyle {
    enum class ArchKind { Flat, Semicircular, Pointed, Segmental, Horseshoe };
    enum class ColumnOrder {
        None, Tuscan, Doric, Ionic, Corinthian, Composite,
        Romanesque, Gothic, Manueline, Baroque, Islamic, TimberFrame
    };
    enum class CorniceStyle {
        Plain, Classical, Romanesque, Gothic, Manueline, Baroque, Islamic, Modern
    };

    ArchKind arch = ArchKind::Flat;
    ColumnOrder column = ColumnOrder::None;
    CorniceStyle cornice = CorniceStyle::Plain;
    bool deepReveals = true;
    bool pilasters = false;
    bool quoins = false;
    bool stringCourses = false;
    bool azulejoPanels = false;
    bool doubleDoors = false;
    bool framedWindows = true;
    float revealDepth = 0.12f;
    float ornamentDensity = 0.35f;
};

inline const char* architecturalArchKindName(ArchitecturalComponentStyle::ArchKind kind) {
    switch (kind) {
        case ArchitecturalComponentStyle::ArchKind::Flat: return "flat";
        case ArchitecturalComponentStyle::ArchKind::Semicircular: return "semicircular";
        case ArchitecturalComponentStyle::ArchKind::Pointed: return "pointed";
        case ArchitecturalComponentStyle::ArchKind::Segmental: return "segmental";
        case ArchitecturalComponentStyle::ArchKind::Horseshoe: return "horseshoe";
    }
    return "flat";
}
inline const char* architecturalColumnOrderName(ArchitecturalComponentStyle::ColumnOrder order) {
    switch (order) {
        case ArchitecturalComponentStyle::ColumnOrder::None: return "none";
        case ArchitecturalComponentStyle::ColumnOrder::Tuscan: return "tuscan";
        case ArchitecturalComponentStyle::ColumnOrder::Doric: return "doric";
        case ArchitecturalComponentStyle::ColumnOrder::Ionic: return "ionic";
        case ArchitecturalComponentStyle::ColumnOrder::Corinthian: return "corinthian";
        case ArchitecturalComponentStyle::ColumnOrder::Composite: return "composite";
        case ArchitecturalComponentStyle::ColumnOrder::Romanesque: return "romanesque";
        case ArchitecturalComponentStyle::ColumnOrder::Gothic: return "gothic";
        case ArchitecturalComponentStyle::ColumnOrder::Manueline: return "manueline";
        case ArchitecturalComponentStyle::ColumnOrder::Baroque: return "baroque";
        case ArchitecturalComponentStyle::ColumnOrder::Islamic: return "islamic";
        case ArchitecturalComponentStyle::ColumnOrder::TimberFrame: return "timber-frame";
    }
    return "none";
}
inline const char* architecturalCorniceStyleName(ArchitecturalComponentStyle::CorniceStyle style) {
    switch (style) {
        case ArchitecturalComponentStyle::CorniceStyle::Plain: return "plain";
        case ArchitecturalComponentStyle::CorniceStyle::Classical: return "classical";
        case ArchitecturalComponentStyle::CorniceStyle::Romanesque: return "romanesque";
        case ArchitecturalComponentStyle::CorniceStyle::Gothic: return "gothic";
        case ArchitecturalComponentStyle::CorniceStyle::Manueline: return "manueline";
        case ArchitecturalComponentStyle::CorniceStyle::Baroque: return "baroque";
        case ArchitecturalComponentStyle::CorniceStyle::Islamic: return "islamic";
        case ArchitecturalComponentStyle::CorniceStyle::Modern: return "modern";
    }
    return "plain";
}
