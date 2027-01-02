#pragma once

#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/world/vehicles/AutomotiveBodyDesign.hpp"
#include "src/world/vehicles/AutomotiveBodyRegion.hpp"

// Analytic continuous automotive body model. The body is evaluated as a
// signed-distance field over longitudinal design-profile curves (upper
// contour, belt/shoulder line, lower contour, plan half width and top-width
// ratio) interpolated with shape-preserving cubic Hermite splines, combined
// with independent superelliptic upper/lower cross-sections, transverse
// crown/fender crests, smooth end rounding, sculpted wheel-arch flares and
// integrated arch openings. Cavities, window cut-outs, glazing panels, lamps,
// grille and trim are analytic partitions of the same surface.
class AutomotiveBodyModel {
public:
    struct Sample {
        float bottom = 0.0f;
        float belt = 0.0f;
        float top = 0.0f;
        float halfWidth = 0.0f;
        float topRatio = 0.0f;
        float bottomRatio = 0.0f;
        float crown = 0.0f;
    };
    struct RegionBounds {
        glm::vec3 center{0.0f};
        float radius = 1.0f;
    };

    explicit AutomotiveBodyModel(const AutomotiveBodyDesign& design);

    bool valid() const { return valid_; }
    const std::string& validationError() const { return validationError_; }
    const AutomotiveBodyDesign& design() const { return design_; }
    Sample sample(float z) const;

    // Continuous outer body field (wheel arches cut, windows not cut).
    float outerDistance(const glm::vec3& p) const;
    // Selected analytic surface region field (negative inside that material).
    float regionDistance(AutomotiveBodyRegion region, const glm::vec3& p) const;
    // Region-specific bounds in design (vehicle-local) coordinates.
    RegionBounds regionBounds(AutomotiveBodyRegion region) const;

    float halfLength() const { return design_.length * 0.5f; }
    float halfWidth() const { return design_.width * 0.5f; }
    float axleFrontZ() const { return design_.frontAxleZ(); }
    float axleRearZ() const { return design_.rearAxleZ(); }
    float noseZ() const { return halfLength(); }
    float tailZ() const { return -halfLength(); }
    float cowlZ() const { return cowlZ_; }
    float roofFrontZ() const { return roofFrontZ_; }
    float roofRearZ() const { return roofRearZ_; }
    float glassBaseZ() const { return glassBaseZ_; }
    float deckStartZ() const { return deckStartZ_; }
    float bedStartZ() const { return bedStartZ_; }
    float cabBaseZ() const { return cabBaseZ_; }
    float hoodRearY() const { return cowlY_; }
    float beltFrontY() const { return beltFrontY_; }
    float beltRearY() const { return beltRearY_; }
    float tailTopY() const { return tailTopY_; }
    float bedRailY() const { return bedRailY_; }
    float bedFloorY() const { return bedFloorY_; }
    float cavityFrontZ() const { return cavityFrontZ_; }
    float cavityRearZ() const { return cavityRearZ_; }
    float cavityFloorY() const { return cavityFloorY_; }
    float wheelArchRadius() const { return archRadius_; }
    float wheelArchXInner() const { return archXInner_; }
    float wheelArchGap() const { return archRadius_ - design_.wheelRadius; }
    float shellThickness() const { return shellThickness_; }
    float crestAmp() const { return crestAmp_; }
    float pillarHalfWidth() const { return pillarHalfWidth_; }
    float bPillarZ() const { return bPillarZ_; }
    float cPillarZ() const { return cPillarZ_; }
    bool hasBed() const { return style_.pickup; }
    bool hasQuarterWindow() const { return style_.quarterWindow; }
    bool hasRearSideWindows() const { return style_.doors >= 4; }
    bool coupeSideWindow() const { return style_.coupeSide; }
    bool tailDropRear() const { return style_.tailDropMode; }
    int doorCount() const { return style_.doors; }
    // Section half-width boundary at (z,y) without fender flare/crest
    // (diagnostics, proportion and continuity tests).
    float sectionHalfWidth(float z, float y) const;
    float fenderCrestAt(float z, float x) const;

private:
    struct Row {
        float bottom = 0, belt = 0, top = 0, halfWidth = 0;
        float topRatio = 0, bottomRatio = 0, crown = 0;
        float dBottom = 0, dBelt = 0, dTop = 0, dHalfWidth = 0;
        float dTopRatio = 0, dCrown = 0;
    };

    struct Style {
        float cowlFrac = 0.59f;
        float noseDrop = 0.045f;
        float beltLift = -0.025f;
        float beltRise = 0.06f;
        float noseWidth = 0.76f;
        float tailWidth = 0.80f;
        float noseLift = 0.08f;
        float tailLift = 0.09f;
        float rockerLift = 0.025f;
        float topHood = 0.88f;
        float topRoof = 0.70f;
        float topDeck = 0.84f;
        float topTail = 0.80f;
        float topNose = 0.80f;
        float bottomRatio = 0.87f;
        float waistInset = 0.045f;
        float shoulderBulge = 0.022f;
        float sideCrease = 0.012f;
        float faceCurveY = 0.06f;
        float faceCurveX = 0.05f;
        float exponentTop = 2.7f;
        float exponentBottom = 3.2f;
        float archGap = 0.055f;
        float fenderAmp = 0.032f;
        float haunchAmp = 0.015f;
        float edgeRound = 0.05f;
        float endRadiusTop = 0.11f;
        float endRadiusBottom = 0.08f;
        float endRadiusSide = 0.24f;
        float crestAmp = 0.03f;
        float crestSigma = 0.55f;
        float archXReach = 0.40f;
        float trunkBase = 0.95f;
        float trunkRange = 0.40f;
        float shelfBase = 0.18f;
        float shelfRange = 0.12f;
        float deckAboveBelt = 0.03f;
        float rearAboveBelt = 0.03f;
        float tailDropHeight = 0.05f;
        float bedLengthBase = 1.98f;
        float bedLengthRange = 0.60f;
        float cabBedGap = 0.09f;
        float bedFloorDrop = 0.38f;
        float bedWallThickness = 0.09f;
        float cavityRearPad = 0.18f;
        float floorOffset = 0.13f;
        float shellThickness = 0.07f;
        float sideRearTopOffset = 0.10f;
        float sideRearBottomOffset = -0.30f;
        int doors = 4;
        bool deck = false;
        bool tailDropMode = false;
        bool pickup = false;
        bool quarterWindow = false;
        bool coupeSide = false;
    };

    Style style_{};
    AutomotiveBodyDesign design_;
    std::vector<Row> rows_;
    int rowCount_ = 0;
    bool valid_ = false;
    std::string validationError_;

    // Derived layout landmarks.
    float cowlZ_ = 0.0f;
    float roofFrontZ_ = 0.0f;
    float roofRearZ_ = 0.0f;
    float glassBaseZ_ = 0.0f;
    float deckStartZ_ = 0.0f;
    float bedStartZ_ = 0.0f;
    float cabBaseZ_ = 0.0f;
    float cowlY_ = 0.0f;
    float beltFrontY_ = 0.0f;
    float beltRearY_ = 0.0f;
    float tailTopY_ = 0.0f;
    float bedRailY_ = 0.0f;
    float bedFloorY_ = 0.0f;
    float cavityFrontZ_ = 0.0f;
    float cavityRearZ_ = 0.0f;
    float cavityFloorY_ = 0.0f;
    float archRadius_ = 0.0f;
    float archXInner_ = 0.0f;
    float shellThickness_ = 0.07f;
    float crestAmp_ = 0.03f;
    float pillarHalfWidth_ = 0.032f;
    float bPillarZ_ = 0.0f;
    float cPillarZ_ = 0.0f;
    float noseTopY_ = 0.0f;
    float noseBottomY_ = 0.0f;
    float tailBottomY_ = 0.0f;

    void build();
    void fail(const std::string& message);
    const Row& rowAt(float z) const;
    float sampleCurve(const std::vector<float>& values, float z) const;

    // Internal analytic evaluation.
    struct Eval {
        Sample s{};
        float baseD = 1.0e9f;
        float archD = 1.0e9f;
        float cavityD = 1.0e9f;
        float topX = 0.0f;
        float xMax = 0.0f;
        float yEff = 0.0f;
    };
    Eval evaluate(const glm::vec3& p) const;
    float windowMask(AutomotiveBodyRegion region, const glm::vec3& p,
                     const Sample& s) const;
    float featureMask(AutomotiveBodyRegion region, const glm::vec3& p,
                      const Sample& s) const;
    float panelMask(AutomotiveBodyRegion region, const glm::vec3& p,
                    const Sample& s) const;
    float bedCavity(const glm::vec3& p, const Sample& s) const;
    float shellField(const glm::vec3& p, const Eval& e) const;
    bool windowRegionExists(AutomotiveBodyRegion region) const;
    bool featureRegionExists(AutomotiveBodyRegion region) const;
    bool panelRegionExists(AutomotiveBodyRegion region) const;
    float bandField(float outerD, float centerOffset, float halfThickness) const;
    float sideGlassMask(AutomotiveBodyRegion region, const glm::vec3& p,
                        const Sample& s) const;
};
