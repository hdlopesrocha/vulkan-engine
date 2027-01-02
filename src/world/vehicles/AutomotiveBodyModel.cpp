#include "src/world/vehicles/AutomotiveBodyModel.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace {

constexpr float kPi = 3.14159265358979323846f;
constexpr int kProfileRows = 193;
constexpr float kEps = 1.0e-4f;

float smoothMax(float a, float b, float k) {
    if (k <= 1.0e-6f) return std::max(a, b);
    const float h = std::clamp(0.5f - 0.5f * (b - a) / k, 0.0f, 1.0f);
    return glm::mix(b, a, h) + k * h * (1.0f - h);
}

float sdInterval(float x, float lo, float hi) {
    return std::max(lo - x, x - hi);
}

float sdRoundedBox2(float x, float y, float hx, float hy, float r) {
    const float qx = std::fabs(x) - (hx - r);
    const float qy = std::fabs(y) - (hy - r);
    const float ox = std::max(qx, 0.0f);
    const float oy = std::max(qy, 0.0f);
    return std::sqrt(ox * ox + oy * oy) +
           std::min(std::max(qx, qy), 0.0f) - r;
}

// Shape-preserving cubic Hermite spline (Fritsch-Carlson PCHIP).
struct Spline {
    std::vector<float> x;
    std::vector<float> y;
    std::vector<float> m;

    void build(std::vector<std::pair<float, float>> points) {
        std::sort(points.begin(), points.end(),
                  [](const auto& a, const auto& b) { return a.first < b.first; });
        std::vector<std::pair<float, float>> unique;
        for (const auto& p : points) {
            if (!unique.empty() && std::fabs(unique.back().first - p.first) < 0.012f) {
                unique.back().second = 0.5f * (unique.back().second + p.second);
                continue;
            }
            unique.push_back(p);
        }
        x.clear();
        y.clear();
        m.clear();
        if (unique.empty()) return;
        for (const auto& p : unique) {
            x.push_back(p.first);
            y.push_back(p.second);
        }
        const size_t n = x.size();
        m.assign(n, 0.0f);
        if (n < 2) return;
        std::vector<float> h(n - 1), d(n - 1);
        for (size_t i = 0; i + 1 < n; ++i) {
            h[i] = std::max(x[i + 1] - x[i], 1.0e-4f);
            d[i] = (y[i + 1] - y[i]) / h[i];
        }
        if (n == 2) {
            m[0] = m[1] = d[0];
            return;
        }
        for (size_t i = 1; i + 1 < n; ++i) {
            if (d[i - 1] * d[i] <= 0.0f) {
                m[i] = 0.0f;
            } else {
                const float w1 = 2.0f * h[i] + h[i - 1];
                const float w2 = h[i] + 2.0f * h[i - 1];
                m[i] = (w1 + w2) / (w1 / d[i - 1] + w2 / d[i]);
            }
        }
        auto endSlope = [](float h0, float h1, float d0, float d1) {
            float s = ((2.0f * h0 + h1) * d0 - h0 * d1) / (h0 + h1);
            if (s * d0 <= 0.0f) s = 0.0f;
            else if (d0 * d1 < 0.0f && std::fabs(s) > 3.0f * std::fabs(d0))
                s = 3.0f * d0;
            return s;
        };
        m[0] = endSlope(h[0], h[1], d[0], d[1]);
        m[n - 1] = endSlope(h[n - 2], h[n - 3], d[n - 2], d[n - 3]);
    }

    float eval(float xv, float* deriv = nullptr) const {
        const size_t n = x.size();
        if (n == 0) {
            if (deriv) *deriv = 0.0f;
            return 0.0f;
        }
        if (n == 1) {
            if (deriv) *deriv = 0.0f;
            return y[0];
        }
        if (xv <= x.front()) {
            if (deriv) *deriv = m.front();
            const float t = xv - x.front();
            return y.front() + m.front() * t;
        }
        if (xv >= x.back()) {
            if (deriv) *deriv = m.back();
            const float t = xv - x.back();
            return y.back() + m.back() * t;
        }
        size_t lo = 0, hi = n - 1;
        while (hi - lo > 1) {
            const size_t mid = (lo + hi) / 2;
            if (x[mid] <= xv) lo = mid;
            else hi = mid;
        }
        const float h = std::max(x[hi] - x[lo], 1.0e-5f);
        const float t = std::clamp((xv - x[lo]) / h, 0.0f, 1.0f);
        const float t2 = t * t;
        const float t3 = t2 * t;
        const float h00 = 2.0f * t3 - 3.0f * t2 + 1.0f;
        const float h10 = t3 - 2.0f * t2 + t;
        const float h01 = -2.0f * t3 + 3.0f * t2;
        const float h11 = t3 - t2;
        if (deriv) {
            const float dh00 = (6.0f * t2 - 6.0f * t) / h;
            const float dh10 = 3.0f * t2 - 4.0f * t + 1.0f;
            const float dh01 = (-6.0f * t2 + 6.0f * t) / h;
            const float dh11 = 3.0f * t2 - 2.0f * t;
            *deriv = dh00 * y[lo] + dh10 * m[lo] + dh01 * y[hi] +
                     dh11 * m[hi];
        }
        return h00 * y[lo] + h10 * h * m[lo] + h01 * y[hi] +
               h11 * h * m[hi];
    }
};

} // namespace

void AutomotiveBodyModel::fail(const std::string& message) {
    valid_ = false;
    if (validationError_.empty()) validationError_ = message;
}

void AutomotiveBodyModel::build() {
    const AutomotiveBodyDesign& d = design_;
    Style s;
    switch (d.category) {
        case AutomotiveBodyCategory::Hatchback:
            s.cowlFrac = 0.60f; s.noseDrop = 0.065f; s.beltLift = -0.025f;
            s.beltRise = 0.045f; s.noseWidth = 0.76f; s.tailWidth = 0.86f;
            s.noseWidth = 0.90f; s.tailWidth = 0.94f;
            s.endRadiusTop = 0.11f; s.endRadiusBottom = 0.09f;
            s.endRadiusSide = 0.24f;
            s.bottomRatio = 0.82f; s.exponentBottom = 2.6f;
            s.shoulderBulge = 0.030f; s.sideCrease = 0.010f; s.faceCurveY = 0.05f; s.faceCurveX = 0.04f;
            s.topHood = 0.87f; s.topRoof = 0.74f; s.topDeck = 0.80f;
            s.topTail = 0.82f; s.topNose = 0.80f; s.bottomRatio = 0.90f;
            s.waistInset = 0.060f; s.exponentTop = 2.6f;
            s.archGap = 0.060f; s.fenderAmp = 0.052f;
            s.haunchAmp = 0.012f; s.crestAmp = 0.045f; s.crestSigma = 0.72f;
            s.tailDropMode = true; s.shelfBase = 0.20f; s.shelfRange = 0.12f;
            s.rearAboveBelt = 0.04f; s.tailDropHeight = 0.035f;
            s.cavityRearPad = 0.18f; s.floorOffset = 0.13f;
            s.sideRearTopOffset = 0.15f; s.sideRearBottomOffset = 0.02f;
            s.doors = 4;
            break;
        case AutomotiveBodyCategory::Sedan:
            s.cowlFrac = 0.59f; s.noseDrop = 0.075f; s.beltLift = -0.025f;
            s.beltRise = 0.065f; s.noseWidth = 0.75f; s.tailWidth = 0.79f;
            s.noseWidth = 0.92f; s.tailWidth = 0.94f;
            s.endRadiusTop = 0.12f; s.endRadiusBottom = 0.08f;
            s.endRadiusSide = 0.26f;
            s.bottomRatio = 0.80f; s.exponentBottom = 2.5f;
            s.shoulderBulge = 0.036f; s.sideCrease = 0.012f; s.faceCurveY = 0.07f; s.faceCurveX = 0.05f;
            s.topHood = 0.88f; s.topRoof = 0.70f; s.topDeck = 0.84f;
            s.topTail = 0.80f; s.topNose = 0.81f; s.bottomRatio = 0.86f;
            s.waistInset = 0.085f; s.exponentTop = 2.7f;
            s.archGap = 0.055f; s.fenderAmp = 0.045f;
            s.haunchAmp = 0.015f; s.crestAmp = 0.055f; s.crestSigma = 0.75f;
            s.deck = true; s.trunkBase = 0.88f; s.trunkRange = 0.40f;
            s.deckAboveBelt = 0.030f; s.tailDropHeight = 0.055f;
            s.sideRearTopOffset = 0.06f; s.sideRearBottomOffset = -0.55f;
            s.doors = 4;
            break;
        case AutomotiveBodyCategory::SportsCoupe:
            s.cowlFrac = 0.56f; s.noseDrop = 0.090f; s.beltLift = -0.020f;
            s.beltRise = 0.050f; s.noseWidth = 0.74f; s.tailWidth = 0.81f;
            s.noseWidth = 0.90f; s.tailWidth = 0.93f;
            s.endRadiusTop = 0.11f; s.endRadiusBottom = 0.07f;
            s.endRadiusSide = 0.26f;
            s.bottomRatio = 0.79f; s.exponentBottom = 2.4f;
            s.shoulderBulge = 0.040f; s.sideCrease = 0.014f; s.faceCurveY = 0.07f; s.faceCurveX = 0.06f;
            s.topHood = 0.87f; s.topRoof = 0.66f; s.topDeck = 0.80f;
            s.topTail = 0.78f; s.topNose = 0.80f; s.bottomRatio = 0.85f;
            s.waistInset = 0.110f; s.exponentTop = 2.8f;
            s.archGap = 0.055f; s.fenderAmp = 0.070f;
            s.haunchAmp = 0.045f; s.crestAmp = 0.085f;
            s.crestSigma = 0.72f; s.archXReach = 0.42f;
            s.deck = true; s.trunkBase = 0.50f; s.trunkRange = 0.28f;
            s.deckAboveBelt = 0.025f; s.tailDropHeight = 0.035f;
            s.floorOffset = 0.12f; s.shellThickness = 0.068f;
            s.sideRearTopOffset = 0.04f; s.sideRearBottomOffset = -0.30f;
            s.doors = 2; s.coupeSide = true;
            break;
        case AutomotiveBodyCategory::StationWagon:
            s.cowlFrac = 0.60f; s.noseDrop = 0.065f; s.beltLift = -0.025f;
            s.beltRise = 0.050f; s.noseWidth = 0.76f; s.tailWidth = 0.85f;
            s.noseWidth = 0.91f; s.tailWidth = 0.95f;
            s.endRadiusTop = 0.11f; s.endRadiusBottom = 0.08f;
            s.endRadiusSide = 0.25f;
            s.bottomRatio = 0.82f; s.exponentBottom = 2.6f;
            s.shoulderBulge = 0.032f; s.sideCrease = 0.012f; s.faceCurveY = 0.06f; s.faceCurveX = 0.05f;
            s.topHood = 0.87f; s.topRoof = 0.75f; s.topDeck = 0.82f;
            s.topTail = 0.84f; s.topNose = 0.80f; s.bottomRatio = 0.90f;
            s.waistInset = 0.070f; s.exponentTop = 2.6f;
            s.archGap = 0.060f; s.fenderAmp = 0.045f;
            s.haunchAmp = 0.015f; s.crestAmp = 0.055f; s.crestSigma = 0.72f;
            s.tailDropMode = true; s.shelfBase = 0.10f; s.shelfRange = 0.08f;
            s.rearAboveBelt = 0.030f; s.tailDropHeight = 0.030f;
            s.cavityRearPad = 0.18f; s.floorOffset = 0.13f;
            s.sideRearTopOffset = 0.10f; s.sideRearBottomOffset = -0.03f;
            s.doors = 4; s.quarterWindow = true;
            break;
        case AutomotiveBodyCategory::Suv:
            s.cowlFrac = 0.61f; s.noseDrop = 0.055f; s.beltLift = -0.030f;
            s.beltRise = 0.060f; s.noseWidth = 0.80f; s.tailWidth = 0.88f;
            s.noseLift = 0.14f; s.tailLift = 0.14f; s.rockerLift = 0.035f;
            s.noseWidth = 0.92f; s.tailWidth = 0.96f;
            s.endRadiusTop = 0.12f; s.endRadiusBottom = 0.10f;
            s.endRadiusSide = 0.22f;
            s.bottomRatio = 0.88f; s.exponentBottom = 3.0f;
            s.shoulderBulge = 0.036f; s.faceCurveY = 0.06f; s.faceCurveX = 0.04f;
            s.topHood = 0.88f; s.topRoof = 0.78f; s.topDeck = 0.85f;
            s.topTail = 0.86f; s.topNose = 0.82f; s.bottomRatio = 0.92f;
            s.waistInset = 0.050f; s.exponentTop = 2.8f;
            s.exponentBottom = 3.4f; s.archGap = 0.065f;
            s.fenderAmp = 0.048f; s.haunchAmp = 0.012f;
            s.crestAmp = 0.060f; s.crestSigma = 0.72f;
            s.tailDropMode = true; s.shelfBase = 0.09f; s.shelfRange = 0.06f;
            s.rearAboveBelt = 0.035f; s.tailDropHeight = 0.035f;
            s.cavityRearPad = 0.17f; s.floorOffset = 0.16f;
            s.shellThickness = 0.075f;
            s.sideRearTopOffset = 0.10f; s.sideRearBottomOffset = -0.02f;
            s.doors = 4; s.quarterWindow = true;
            break;
        case AutomotiveBodyCategory::Pickup:
            s.cowlFrac = 0.62f; s.noseDrop = 0.055f; s.beltLift = -0.030f;
            s.beltRise = 0.055f; s.noseWidth = 0.82f; s.tailWidth = 0.92f;
            s.noseLift = 0.15f; s.tailLift = 0.15f; s.rockerLift = 0.045f;
            s.noseWidth = 0.94f; s.tailWidth = 0.97f;
            s.endRadiusTop = 0.12f; s.endRadiusBottom = 0.10f;
            s.endRadiusSide = 0.19f;
            s.bottomRatio = 0.90f; s.exponentBottom = 3.1f;
            s.shoulderBulge = 0.032f; s.faceCurveY = 0.04f; s.faceCurveX = 0.03f;
            s.topHood = 0.88f; s.topRoof = 0.72f; s.topDeck = 0.89f;
            s.topTail = 0.90f; s.topNose = 0.84f; s.bottomRatio = 0.93f;
            s.waistInset = 0.040f; s.exponentTop = 2.9f;
            s.exponentBottom = 3.5f; s.archGap = 0.070f;
            s.fenderAmp = 0.052f; s.haunchAmp = 0.012f;
            s.crestAmp = 0.060f; s.crestSigma = 0.75f;
            s.edgeRound = 0.045f; s.pickup = true;
            s.bedLengthBase = 1.98f; s.bedLengthRange = 0.60f;
            s.cabBedGap = 0.09f; s.bedFloorDrop = 0.36f;
            s.bedWallThickness = 0.095f; s.rearAboveBelt = 0.020f;
            s.tailDropHeight = 0.015f; s.cavityRearPad = 0.10f;
            s.floorOffset = 0.18f; s.shellThickness = 0.08f;
            s.sideRearTopOffset = 0.05f; s.sideRearBottomOffset = -0.12f;
            s.doors = 4;
            break;
        case AutomotiveBodyCategory::Supercar:
            s.cowlFrac = 0.54f; s.noseDrop = 0.135f; s.beltLift = -0.020f;
            s.beltRise = 0.050f; s.noseWidth = 0.80f; s.tailWidth = 0.84f;
            s.noseLift = 0.06f; s.tailLift = 0.075f; s.rockerLift = 0.020f;
            s.noseWidth = 0.93f; s.tailWidth = 0.94f;
            s.endRadiusTop = 0.10f; s.endRadiusBottom = 0.06f;
            s.endRadiusSide = 0.28f;
            s.bottomRatio = 0.76f; s.exponentBottom = 2.3f;
            s.shoulderBulge = 0.046f; s.sideCrease = 0.016f; s.faceCurveY = 0.08f; s.faceCurveX = 0.08f;
            s.topHood = 0.85f; s.topRoof = 0.60f; s.topDeck = 0.74f;
            s.topTail = 0.80f; s.topNose = 0.82f; s.bottomRatio = 0.82f;
            s.waistInset = 0.125f; s.exponentTop = 2.5f;
            s.exponentBottom = 3.0f; s.archGap = 0.060f;
            s.fenderAmp = 0.075f; s.haunchAmp = 0.060f;
            s.edgeRound = 0.045f; s.crestAmp = 0.210f;
            s.crestSigma = 0.66f; s.archXReach = 0.42f;
            s.tailDropMode = true; s.shelfBase = 0.08f; s.shelfRange = 0.05f;
            s.rearAboveBelt = 0.055f; s.tailDropHeight = 0.020f;
            s.cavityRearPad = 0.15f; s.floorOffset = 0.10f;
            s.shellThickness = 0.062f;
            s.sideRearTopOffset = 0.03f; s.sideRearBottomOffset = -0.22f;
            s.doors = 2; s.coupeSide = true;
            break;
        case AutomotiveBodyCategory::Count:
            break;
    }
    style_ = s;

    const float hL = d.length * 0.5f;
    const float hW = d.width * 0.5f;
    const float H = d.height;
    const float GC = d.groundClearance;
    const float R = d.wheelRadius;
    const float zF = d.frontAxleZ();
    const float zR = d.rearAxleZ();
    const float range = H - GC;
    noseBottomY_ = GC + s.noseLift;
    tailBottomY_ = GC + s.tailLift;
    if (!(d.length > 1.0f) || !(range > 0.3f) || !(R > 0.05f)) {
        fail("invalid body dimensions");
        return;
    }

    cowlZ_ = hL - d.hoodLength;
    cowlY_ = GC + range * s.cowlFrac;
    noseTopY_ = cowlY_ - s.noseDrop * range;
    beltFrontY_ = cowlY_ + s.beltLift;
    beltRearY_ = beltFrontY_ + s.beltRise;
    const float tanFront = std::tan(glm::radians(d.frontSlope));
    const float tanRear = std::tan(glm::radians(d.rearSlope));
    if (!(tanFront > 0.05f) || !(tanRear > 0.05f)) {
        fail("glass slope is degenerate");
        return;
    }
    if (cowlZ_ <= zR + 0.25f || cowlZ_ >= hL - 0.30f) {
        fail("hoodLength leaves no coherent front greenhouse/bonnet span");
        return;
    }
    const float frontRise = H - cowlY_;
    if (frontRise < 0.16f) {
        fail("roof height is too close to the cowl");
        return;
    }
    const float wsRun = frontRise / tanFront;
    if (wsRun < 0.18f || wsRun > d.length * 0.62f) {
        fail("frontSlope produces an impossible windshield span");
        return;
    }
    roofFrontZ_ = cowlZ_ - wsRun + d.cabinPosition;

    float glassBaseY = 0.0f;
    if (s.pickup) {
        const float bedLen = std::clamp(
            s.bedLengthBase + (d.rearBodyArchitecture - 0.5f) * s.bedLengthRange,
            0.85f, d.length - 1.50f);
        bedStartZ_ = -hL + bedLen;
        cabBaseZ_ = bedStartZ_ + s.cabBedGap;
        bedRailY_ = beltRearY_ + s.rearAboveBelt;
        tailTopY_ = bedRailY_ - s.tailDropHeight;
        bedFloorY_ = bedRailY_ - s.bedFloorDrop;
        glassBaseZ_ = cabBaseZ_;
        glassBaseY = bedRailY_;
        deckStartZ_ = bedStartZ_;
        const float rearRise = H - glassBaseY;
        if (rearRise < 0.12f) { fail("pickup cab roof too low over bed rail"); return; }
        const float run = rearRise / tanRear;
        roofRearZ_ = cabBaseZ_ + run + d.cabinPosition;
    } else if (s.deck) {
        const float trunk = std::clamp(
            s.trunkBase + (d.rearBodyArchitecture - 0.5f) * s.trunkRange,
            0.25f, d.length * 0.45f);
        deckStartZ_ = -hL + trunk;
        const float deckY = beltRearY_ + s.deckAboveBelt;
        tailTopY_ = deckY - s.tailDropHeight;
        glassBaseZ_ = deckStartZ_;
        glassBaseY = deckY;
        const float rearRise = H - deckY;
        if (rearRise < 0.12f) { fail("roof height is too close to the rear deck"); return; }
        const float run = rearRise / tanRear;
        roofRearZ_ = deckStartZ_ + run + d.cabinPosition;
    } else {
        const float shelf = std::clamp(
            s.shelfBase + (d.rearBodyArchitecture - 0.5f) * s.shelfRange,
            0.03f, d.length * 0.30f);
        glassBaseZ_ = -hL + shelf;
        glassBaseY = beltRearY_ + s.rearAboveBelt;
        tailTopY_ = glassBaseY - s.tailDropHeight;
        deckStartZ_ = glassBaseZ_;
        const float rearRise = H - glassBaseY;
        if (rearRise < 0.12f) { fail("roof height is too close to the tail"); return; }
        const float run = rearRise / tanRear;
        roofRearZ_ = glassBaseZ_ + run + d.cabinPosition;
    }
    if (glassBaseZ_ <= -hL + 0.02f || glassBaseZ_ >= hL - 0.4f) {
        fail("rear glass/deck base lies outside the body");
        return;
    }
    if (s.pickup &&
        (bedStartZ_ >= roofRearZ_ - 0.08f || bedRailY_ <= GC + 0.35f ||
         bedFloorY_ <= GC + 0.12f)) {
        fail("pickup cargo bed leaves no coherent cabin/bed integration");
        return;
    }
    if (s.deck && (deckStartZ_ >= roofRearZ_ - 0.06f ||
                   deckStartZ_ <= -hL + 0.18f)) {
        fail("trunk deck length is incoherent with the rear glass rake");
        return;
    }
    if (glassBaseZ_ >= roofRearZ_ - 0.05f) {
        fail("rear glass base is not behind the roof");
        return;
    }
    if (roofFrontZ_ >= cowlZ_ - 0.16f) {
        fail("frontSlope/hoodLength/cabinPosition leaves no coherent windshield");
        return;
    }
    if (roofFrontZ_ - roofRearZ_ < 0.30f) {
        fail("cabin roof length is too short");
        return;
    }
    if (s.pickup && roofRearZ_ <= cabBaseZ_ + 0.04f) {
        fail("pickup rear window rake is incoherent");
        return;
    }
    if (s.deck && roofRearZ_ <= deckStartZ_ + 0.04f) {
        fail("rear window rake is incoherent with the deck");
        return;
    }
    if (!s.pickup && !s.deck && roofRearZ_ <= glassBaseZ_ + 0.04f) {
        fail("rear window rake is incoherent with the tail");
        return;
    }
    if (beltRearY_ >= H - 0.16f || beltFrontY_ <= GC + 0.25f) {
        fail("beltline leaves no greenhouse or lower body height");
        return;
    }
    if (beltRearY_ >= tailTopY_ + 0.10f && !s.tailDropMode && !s.deck && !s.pickup) {
        fail("beltline exceeds the rear deck");
        return;
    }

    // Cavity extents.
    cavityFrontZ_ = cowlZ_ - 0.20f;
    if (s.pickup) {
        cavityRearZ_ = cabBaseZ_ + 0.08f;
    } else if (d.category == AutomotiveBodyCategory::Supercar) {
        cavityRearZ_ = roofRearZ_ - 0.30f;
    } else if (s.deck) {
        cavityRearZ_ = deckStartZ_ + 0.22f;
    } else {
        cavityRearZ_ = -hL + s.cavityRearPad;
    }
    cavityFloorY_ = GC + s.floorOffset;
    if (cavityRearZ_ >= cavityFrontZ_ - 0.35f) {
        fail("cabin cavity has no longitudinal span");
        return;
    }
    if (cavityFloorY_ >= beltRearY_ - 0.15f) {
        fail("cabin floor conflicts with the beltline");
        return;
    }
    archRadius_ = R + s.archGap;
    archXInner_ = std::max(0.05f, hW - s.archXReach);
    shellThickness_ = s.shellThickness;
    crestAmp_ = s.crestAmp;
    if (archRadius_ <= R + 0.02f || archRadius_ > H * 0.52f) {
        fail("wheel arch radius is incoherent with body height");
        return;
    }
    if (zF + archRadius_ > hL - 0.06f || zR - archRadius_ < -hL + 0.06f) {
        fail("wheel arches extend beyond the body ends");
        return;
    }
    if (zF - archRadius_ <= zR + archRadius_ + 0.15f) {
        fail("wheel arches overlap");
        return;
    }
    if (2.0f * R + s.archGap > H - 0.12f) {
        fail("wheel diameter/arch exceeds the body height");
        return;
    }
    if (archXInner_ >= hW - 0.10f) {
        fail("wheel wells leave no body width");
        return;
    }

    // Design profile splines.
    const float tailY = tailTopY_;
    const float glassY = glassBaseY;
    const float noseY = noseTopY_;

    Spline topCurve;
    {
        std::vector<std::pair<float, float>> pts;
        pts.emplace_back(-hL, tailY);
        if (s.pickup) {
            pts.emplace_back(bedStartZ_, bedRailY_);
            pts.emplace_back(cabBaseZ_, bedRailY_);
            pts.emplace_back(roofRearZ_, H - 0.015f);
        } else if (s.deck) {
            pts.emplace_back(deckStartZ_, glassY);
            pts.emplace_back(roofRearZ_, H - 0.015f);
        } else {
            pts.emplace_back(glassBaseZ_, glassY);
            pts.emplace_back(roofRearZ_, H - 0.015f);
        }
        pts.emplace_back(roofFrontZ_, H - 0.015f);
        pts.emplace_back(0.5f * (roofFrontZ_ + roofRearZ_), H);
        pts.emplace_back(cowlZ_, cowlY_);
        // Soft hood crown station between cowl and nose.
        const float hoodMidZ = 0.5f * (cowlZ_ + hL);
        const float hoodMidY = 0.5f * (cowlY_ + noseY) + 0.020f;
        pts.emplace_back(hoodMidZ, hoodMidY);
        pts.emplace_back(hL, noseY);
        topCurve.build(std::move(pts));
    }

    const float zRearBeltRef = s.pickup
                                   ? bedStartZ_
                                   : (s.deck ? deckStartZ_ : glassBaseZ_);
    const float bottomNose = GC + s.noseLift;
    const float noseBelt = bottomNose + 0.55f * (noseY - bottomNose);
    Spline beltCurve;
    {
        std::vector<std::pair<float, float>> pts;
        pts.emplace_back(-hL, std::max(tailY - 0.050f, GC + 0.20f));
        pts.emplace_back(zRearBeltRef, beltRearY_);
        pts.emplace_back(roofRearZ_, beltRearY_);
        pts.emplace_back(cowlZ_, beltFrontY_);
        pts.emplace_back(hL - 0.34f,
                          glm::mix(noseBelt, beltFrontY_, 0.42f));
        pts.emplace_back(hL, noseBelt);
        beltCurve.build(std::move(pts));
    }

    Spline bottomCurve;
    {
        std::vector<std::pair<float, float>> pts;
        pts.emplace_back(-hL, GC + s.tailLift);
        pts.emplace_back(zR, GC + s.rockerLift);
        pts.emplace_back(zF, GC + s.rockerLift);
        pts.emplace_back(hL, GC + s.noseLift);
        bottomCurve.build(std::move(pts));
    }

    Spline widthCurve;
    {
        const float tailW = hW * s.tailWidth;
        const float noseW = hW * s.noseWidth;
        const float waistW = hW * (1.0f - s.waistInset * d.fenderShape);
        const float zWaist = 0.5f * (zF + zR);
        std::vector<std::pair<float, float>> pts;
        pts.emplace_back(-hL, tailW);
        pts.emplace_back(-hL + 0.28f,
                         std::min(hW, hW * (s.tailWidth + 0.09f)));
        pts.emplace_back(zR, hW * 0.995f);
        pts.emplace_back(zWaist, std::max(0.45f * hW, waistW));
        pts.emplace_back(zF, hW);
        pts.emplace_back(hL - 0.32f,
                         std::min(hW, hW * (s.noseWidth + 0.11f)));
        pts.emplace_back(hL, noseW);
        widthCurve.build(std::move(pts));
    }

    Spline topRatioCurve;
    {
        std::vector<std::pair<float, float>> pts;
        pts.emplace_back(-hL, s.topTail);
        pts.emplace_back(zRearBeltRef, s.topDeck);
        if (s.deck)
            pts.emplace_back(0.5f * (roofRearZ_ + zRearBeltRef), s.topRoof + 0.06f);
        pts.emplace_back(roofRearZ_, s.topRoof);
        pts.emplace_back(roofFrontZ_, s.topRoof + 0.005f);
        pts.emplace_back(cowlZ_, s.topHood);
        pts.emplace_back(hL, s.topNose);
        topRatioCurve.build(std::move(pts));
    }

    Spline crownCurve;
    {
        std::vector<std::pair<float, float>> pts;
        pts.emplace_back(-hL, 0.25f);
        pts.emplace_back(zRearBeltRef, 0.35f);
        pts.emplace_back(roofRearZ_, 1.0f);
        pts.emplace_back(roofFrontZ_, 1.0f);
        pts.emplace_back(cowlZ_, 0.55f);
        pts.emplace_back(hL, 0.25f);
        crownCurve.build(std::move(pts));
    }

    rows_.assign(static_cast<size_t>(kProfileRows), Row{});
    rowCount_ = kProfileRows;
    for (int i = 0; i < kProfileRows; ++i) {
        const float t = static_cast<float>(i) /
                        static_cast<float>(kProfileRows - 1);
        const float z = -hL + t * d.length;
        Row& row = rows_[static_cast<size_t>(i)];
        float deriv = 0.0f;
        row.top = topCurve.eval(z, &deriv);
        row.dTop = deriv;
        row.belt = beltCurve.eval(z, &deriv);
        row.dBelt = deriv;
        row.bottom = bottomCurve.eval(z, &deriv);
        row.dBottom = deriv;
        row.halfWidth = widthCurve.eval(z, &deriv);
        row.dHalfWidth = deriv;
        row.topRatio = topRatioCurve.eval(z, &deriv);
        row.dTopRatio = deriv;
        row.bottomRatio = s.bottomRatio;
        row.crown = d.roofCurvature * crownCurve.eval(z, &deriv);
        row.dCrown = d.roofCurvature * deriv;
        row.topRatio = std::clamp(row.topRatio, 0.42f, 0.97f);
        row.halfWidth = std::clamp(row.halfWidth, 0.35f * hW, hW);
        if (row.top <= row.belt + 0.004f ||
            row.belt <= row.bottom + 0.05f ||
            row.top <= row.bottom + 0.20f) {
            fail("body design profiles are inverted at z=" + std::to_string(z) +
                 " top=" + std::to_string(row.top) +
                 " belt=" + std::to_string(row.belt) +
                 " bottom=" + std::to_string(row.bottom));
            return;
        }
        if (row.crown < -0.002f) fail("negative roof crown");
    }

    // Pillar references.
    pillarHalfWidth_ = d.category == AutomotiveBodyCategory::Supercar
                           ? 0.040f
                           : 0.045f;
    const float roofSpan = roofFrontZ_ - roofRearZ_;
    bPillarZ_ = roofRearZ_ + 0.58f * roofSpan;
    cPillarZ_ = roofRearZ_ + 0.30f * roofSpan;
    if (s.pickup) bPillarZ_ = roofRearZ_ + 0.62f * roofSpan;
    valid_ = true;
}

AutomotiveBodyModel::AutomotiveBodyModel(const AutomotiveBodyDesign& design)
    : design_(design) {
    build();
}

const AutomotiveBodyModel::Row& AutomotiveBodyModel::rowAt(float z) const {
    const float hL = design_.length * 0.5f;
    const float t = std::clamp((z + hL) / std::max(design_.length, 1.0e-4f),
                               0.0f, 1.0f);
    const float scaled = t * static_cast<float>(rowCount_ - 1);
    const int index = std::clamp(static_cast<int>(scaled + 0.5f), 0,
                                 rowCount_ - 1);
    return rows_[static_cast<size_t>(index)];
}

AutomotiveBodyModel::Sample AutomotiveBodyModel::sample(float z) const {
    if (rows_.empty()) return Sample{};
    const float hL = design_.length * 0.5f;
    const float u = std::clamp((z + hL) / std::max(design_.length, 1.0e-4f),
                               0.0f, 1.0f) *
                    static_cast<float>(rowCount_ - 1);
    const int i0 = std::clamp(static_cast<int>(std::floor(u)), 0,
                              rowCount_ - 2);
    const float f = std::clamp(u - static_cast<float>(i0), 0.0f, 1.0f);
    const Row& a = rows_[static_cast<size_t>(i0)];
    const Row& b = rows_[static_cast<size_t>(i0 + 1)];
    Sample s;
    s.bottom = glm::mix(a.bottom, b.bottom, f);
    s.belt = glm::mix(a.belt, b.belt, f);
    s.top = glm::mix(a.top, b.top, f);
    s.halfWidth = glm::mix(a.halfWidth, b.halfWidth, f);
    s.topRatio = glm::mix(a.topRatio, b.topRatio, f);
    s.bottomRatio = glm::mix(a.bottomRatio, b.bottomRatio, f);
    s.crown = glm::mix(a.crown, b.crown, f);
    return s;
}

float AutomotiveBodyModel::fenderCrestAt(float z, float x) const {
    if (!valid_ || crestAmp_ <= 0.0f) return 0.0f;
    const Sample s = sample(z);
    const float hW = design_.width * 0.5f;
    const float lowerFactor = std::clamp(
        (design_.height - s.top) /
            std::max(design_.height - beltRearY_, 0.10f),
        0.0f, 1.0f);
    if (lowerFactor <= 0.0f) return 0.0f;
    const float ax = std::fabs(x);
    const float peak = 0.72f * hW;
    const float width = std::max(0.20f * hW, 0.05f);
    const float sideBump = std::exp(-std::pow((ax - peak) / width, 2.0f));
    float wheel = 0.0f;
    const float sigma = style_.crestSigma;
    wheel += std::exp(-std::pow((z - axleFrontZ()) / sigma, 2.0f));
    const float rearGain = style_.haunchAmp > 0.03f ? 1.12f : 0.95f;
    wheel += rearGain * std::exp(-std::pow((z - axleRearZ()) / sigma, 2.0f));
    return crestAmp_ * design_.fenderShape * wheel * sideBump * lowerFactor;
}

namespace {

struct SectionResult {
    float xMax = 0.0f;
    float dxdy = 0.0f;
};

SectionResult sectionBoundary(const AutomotiveBodyModel::Sample& s,
                              float y, float crown, float hW, float p,
                              float q) {
    SectionResult out;
    // Crown field is applied by caller; here y is already the effective y.
    if (y <= s.belt) {
        const float height = std::max(s.belt - s.bottom, 1.0e-3f);
        float u = (s.belt - y) / height;
        if (u < 0.0f) u = 0.0f;
        if (u > 1.0f) u = 1.0f;
        const float uc = std::min(u, 0.9995f);
        const float base = std::max(1.0f - std::pow(uc, q), 1.0e-6f);
        const float shape = std::pow(base, 1.0f / q);
        out.xMax = s.halfWidth * (s.bottomRatio + (1.0f - s.bottomRatio) * shape);
        const float dShapeDu = -(1.0f - s.bottomRatio) *
                               std::pow(std::max(uc, 1.0e-4f), q - 1.0f) *
                               std::pow(base, 1.0f / q - 1.0f);
        // d(xMax)/dy = hW * dShape/du * du/dy, du/dy = -1/height.
        out.dxdy = s.halfWidth * dShapeDu * (-1.0f / height);
    } else {
        const float height = std::max(s.top - s.belt, 1.0e-3f);
        float u = (y - s.belt) / height;
        if (u < 0.0f) u = 0.0f;
        if (u > 1.0f) u = 1.0f;
        const float uc = std::min(u, 0.9995f);
        const float base = std::max(1.0f - std::pow(uc, p), 1.0e-6f);
        const float shape = std::pow(base, 1.0f / p);
        const float c = std::clamp(s.topRatio, 0.30f, 0.98f);
        out.xMax = s.halfWidth * (c + (1.0f - c) * shape);
        const float dShapeDu = -(1.0f - c) *
                               std::pow(std::max(uc, 1.0e-4f), p - 1.0f) *
                               std::pow(base, 1.0f / p - 1.0f);
        out.dxdy = s.halfWidth * dShapeDu * (1.0f / height);
    }
    (void)crown;
    (void)hW;
    return out;
}

} // namespace

float AutomotiveBodyModel::sectionHalfWidth(float z, float y) const {
    if (!valid_) return 0.0f;
    const Sample s = sample(z);
    const float hW = design_.width * 0.5f;
    return sectionBoundary(s, y, s.crown, hW, style_.exponentTop,
                           style_.exponentBottom).xMax;
}

AutomotiveBodyModel::Eval AutomotiveBodyModel::evaluate(
    const glm::vec3& p) const {
    Eval e;
    const float hL = design_.length * 0.5f;
    const float hW = design_.width * 0.5f;
    const float R = design_.wheelRadius;
    const float ax = std::fabs(p.x);
    const float z = p.z;
    const float y = p.y;

    const float u = std::clamp((z + hL) / std::max(design_.length, 1.0e-4f),
                               0.0f, 1.0f) *
                    static_cast<float>(rowCount_ - 1);
    const int i0 = std::clamp(static_cast<int>(std::floor(u)), 0,
                              rowCount_ - 2);
    const float f = std::clamp(u - static_cast<float>(i0), 0.0f, 1.0f);
    const Row& ra = rows_[static_cast<size_t>(i0)];
    const Row& rb = rows_[static_cast<size_t>(i0 + 1)];
    Row row{};
    row.bottom = glm::mix(ra.bottom, rb.bottom, f);
    row.belt = glm::mix(ra.belt, rb.belt, f);
    row.top = glm::mix(ra.top, rb.top, f);
    row.halfWidth = glm::mix(ra.halfWidth, rb.halfWidth, f);
    row.topRatio = glm::mix(ra.topRatio, rb.topRatio, f);
    row.bottomRatio = glm::mix(ra.bottomRatio, rb.bottomRatio, f);
    row.crown = glm::mix(ra.crown, rb.crown, f);
    row.dBottom = glm::mix(ra.dBottom, rb.dBottom, f);
    row.dBelt = glm::mix(ra.dBelt, rb.dBelt, f);
    row.dTop = glm::mix(ra.dTop, rb.dTop, f);
    row.dHalfWidth = glm::mix(ra.dHalfWidth, rb.dHalfWidth, f);
    row.dTopRatio = glm::mix(ra.dTopRatio, rb.dTopRatio, f);
    row.dCrown = glm::mix(ra.dCrown, rb.dCrown, f);

    Sample s;
    s.bottom = row.bottom;
    s.belt = row.belt;
    s.top = row.top;
    s.halfWidth = row.halfWidth;
    s.topRatio = row.topRatio;
    s.bottomRatio = row.bottomRatio;
    s.crown = row.crown;
    e.s = s;

    // Fender crest raises the shoulder/top surface near the wheel arches.
    const float crest = fenderCrestAt(z, p.x);
    const float topXCrest = s.top + crest;
    e.topX = topXCrest;

    // Curved front/rear fascia envelope: the end face bulges at the bumper
    // centre and recedes toward the corners/top/bottom, then circular arcs
    // round the remaining nose/tail edges instead of a hard z slab.
    const bool frontEnd = z >= 0.0f;
    const float faceBottom = frontEnd ? noseBottomY_ : tailBottomY_;
    const float faceTop = frontEnd ? noseTopY_ : tailTopY_;
    const float faceCenterY = 0.5f * (faceBottom + faceTop);
    const float faceHalfY = std::max(0.5f * (faceTop - faceBottom), 0.10f);
    const float ny = std::clamp((y - faceCenterY) / faceHalfY, -1.0f, 1.0f);
    const float nx = std::clamp(ax / std::max(0.36f * design_.width, 0.10f),
                                0.0f, 1.0f);
    const float zFace = hL - style_.faceCurveY * ny * ny -
                        style_.faceCurveX * nx * nx;
    auto arcInset = [](float radius, float distanceToEnd) {
        if (radius <= 1.0e-4f || distanceToEnd >= radius) return 0.0f;
        const float t = radius - std::clamp(distanceToEnd, 0.0f, radius);
        return radius - std::sqrt(std::max(0.0f, radius * radius - t * t));
    };
    const float endDist = zFace - std::fabs(z);
    const float insetTop = arcInset(style_.endRadiusTop, endDist);
    const float insetBottom = arcInset(style_.endRadiusBottom, endDist);
    const float insetSide = arcInset(style_.endRadiusSide, endDist);
    const float topX = topXCrest - insetTop;
    e.topX = topX;

    // Fender arch / haunch width sculpting (lateral boost around wheels).
    float boost = 0.0f;
    const float archR = archRadius_;
    if (design_.fenderShape > 1.0e-4f) {
        auto wheelFlare = [&](float zAxle) {
            const float dy = y - R;
            const float dz = z - zAxle;
            const float rho = std::sqrt(dy * dy + dz * dz);
            const float lip = std::exp(-std::pow(
                (rho - (archR + 0.015f)) / 0.075f, 2.0f));
            const float haunch = std::exp(-std::pow(dz / 0.42f, 2.0f));
            return style_.fenderAmp * lip + style_.haunchAmp * haunch;
        };
        boost = wheelFlare(axleFrontZ()) + wheelFlare(axleRearZ());
        const float yFade = std::clamp(
            1.0f - (y - s.belt) / 0.14f, 0.0f, 1.0f);
        boost *= design_.fenderShape * yFade;
    }
    // Curved shoulder/beltline bulge catches light along the body side.
    const float shoulder = style_.shoulderBulge *
                           std::exp(-std::pow((y - s.belt) / 0.080f, 2.0f));
    const float creaseY = s.bottom + 0.46f * (s.belt - s.bottom);
    const float crease = style_.sideCrease *
                         std::exp(-std::pow((y - creaseY) / 0.055f, 2.0f));
    const float hwEff = std::max(0.08f,
                                 s.halfWidth + boost + shoulder + crease - insetSide);
    const float hwTop = std::max(hwEff * s.topRatio, 0.02f);

    // Transverse crown lowers the surface toward the sides (hood/roof); the
    // fender crest raises the shoulder top around the wheel arches.
    const float cx = std::clamp(ax / hwTop, 0.0f, 1.0f);
    const float crownLift = s.crown * cx * cx;
    const float yEff = y + crownLift;
    e.yEff = yEff;

    float bottomEff = s.bottom + insetBottom;
    float beltEff = std::clamp(s.belt, bottomEff + 0.05f,
                               std::max(bottomEff + 0.06f, topX - 0.012f));
    Sample sb = s;
    sb.halfWidth = hwEff;
    sb.top = topX;
    sb.bottom = bottomEff;
    sb.belt = beltEff;
    sb.topRatio = std::clamp(s.topRatio * s.halfWidth / std::max(hwEff, 0.01f),
                             0.35f, 0.96f);
    SectionResult sec = sectionBoundary(sb, yEff, s.crown, hW,
                                        style_.exponentTop,
                                        style_.exponentBottom);
    e.xMax = sec.xMax;

    const float slopeY = std::clamp(sec.dxdy, -6.0f, 6.0f);
    const float zSlope = std::clamp(
        0.35f * std::fabs(row.dHalfWidth) + 0.15f * std::fabs(row.dTop), 0.0f,
        1.5f);
    const float invLat = 1.0f / std::sqrt(1.0f + slopeY * slopeY +
                                          zSlope * zSlope + 0.10f);
    float fLat = (ax - sec.xMax) * invLat;

    // Upper surface includes crown/crest dependence.
    const float crownXZ = 2.0f * s.crown * cx / std::max(hwTop, 0.05f);
    const float topZ = row.dTop + row.dCrown * cx * cx;
    const float invTop = 1.0f / std::sqrt(1.0f + crownXZ * crownXZ * 0.25f +
                                          topZ * topZ + 0.04f);
    float fTop = (y + crownLift - topX) * invTop;
    const float invBot = 1.0f / std::sqrt(1.0f + row.dBottom * row.dBottom);
    float fBot = (bottomEff - y) * invBot;
    float fZ = std::fabs(z) - zFace;

    const float kEdge = style_.edgeRound;
    float d = smoothMax(fLat, fTop, kEdge);
    d = smoothMax(d, fBot, kEdge * 0.8f);
    d = smoothMax(d, fZ, kEdge);
    d *= 0.88f;
    e.baseD = d;

    // Integrated wheel-arch openings (cylinders in YZ cut into the body
    // sides, leaving the centre structure intact).
    auto archCutter = [&](float zAxle) {
        const float dy = y - R;
        const float dz = z - zAxle;
        const float cyl = std::sqrt(dy * dy + dz * dz) - archR;
        return std::max(cyl, archXInner_ - ax);
    };
    const float cutter = std::min(archCutter(axleFrontZ()),
                                  archCutter(axleRearZ()));
    e.archD = smoothMax(d, -cutter, 0.028f);

    // Interior cabin cavity (eroded outer volume inside the cabin span).
    const float eroded = e.archD + shellThickness_;
    const float zCav = smoothMax(cavityRearZ_ - z, z - cavityFrontZ_, 0.055f);
    const float yCav = cavityFloorY_ - y;
    e.cavityD = smoothMax(eroded, smoothMax(zCav, yCav, 0.045f), 0.03f);
    // Pickup cargo bed cavity is handled separately.
    return e;
}

float AutomotiveBodyModel::bandField(float outerD, float centerOffset,
                                     float halfThickness) const {
    return std::fabs(outerD - centerOffset) - halfThickness;
}

float AutomotiveBodyModel::bedCavity(const glm::vec3& p,
                                     const Sample& s) const {
    if (!style_.pickup) return 1.0e3f;
    const float wall = style_.bedWallThickness;
    const float zLo = -halfLength() + 0.085f;  // tailgate thickness
    const float zHi = bedStartZ_ - 0.10f;      // cab back bulkhead
    const float innerWidth = std::max(0.12f, s.halfWidth - wall);
    const float bottom = bedFloorY_;
    const float top = bedRailY_ + 0.35f;
    const float fX = std::fabs(p.x) - innerWidth;
    const float fZ = sdInterval(p.z, zLo, zHi);
    const float fY = std::max(bottom - p.y, p.y - top);
    return smoothMax(smoothMax(fX, fZ, 0.045f),
                     fY, 0.035f);
}

bool AutomotiveBodyModel::windowRegionExists(
    AutomotiveBodyRegion region) const {
    if (!valid_) return false;
    switch (region) {
        case AutomotiveBodyRegion::Windshield:
        case AutomotiveBodyRegion::RearWindow:
            return true;
        case AutomotiveBodyRegion::SideFrontLeft:
        case AutomotiveBodyRegion::SideFrontRight:
            return true;
        case AutomotiveBodyRegion::SideRearLeft:
        case AutomotiveBodyRegion::SideRearRight:
            return style_.doors >= 4;
        case AutomotiveBodyRegion::QuarterLeft:
        case AutomotiveBodyRegion::QuarterRight:
            return style_.quarterWindow;
        default:
            return false;
    }
}

bool AutomotiveBodyModel::featureRegionExists(
    AutomotiveBodyRegion region) const {
    if (!valid_) return false;
    switch (region) {
        case AutomotiveBodyRegion::Grille:
        case AutomotiveBodyRegion::FrontIntake:
        case AutomotiveBodyRegion::FrontBumper:
        case AutomotiveBodyRegion::HeadlightLeft:
        case AutomotiveBodyRegion::HeadlightRight:
        case AutomotiveBodyRegion::TaillightLeft:
        case AutomotiveBodyRegion::TaillightRight:
        case AutomotiveBodyRegion::RearDiffuser:
        case AutomotiveBodyRegion::SideSkirts:
        case AutomotiveBodyRegion::FrontPlate:
        case AutomotiveBodyRegion::RearPlate:
            return true;
        default:
            return false;
    }
}

bool AutomotiveBodyModel::panelRegionExists(
    AutomotiveBodyRegion region) const {
    if (!valid_) return false;
    switch (region) {
        case AutomotiveBodyRegion::DoorFrontLeft:
        case AutomotiveBodyRegion::DoorFrontRight:
            return true;
        case AutomotiveBodyRegion::DoorRearLeft:
        case AutomotiveBodyRegion::DoorRearRight:
            return style_.doors >= 4;
        case AutomotiveBodyRegion::HoodPanel:
        case AutomotiveBodyRegion::TailgatePanel:
            return true;
        default:
            return false;
    }
}

float AutomotiveBodyModel::sideGlassMask(AutomotiveBodyRegion region,
                                         const glm::vec3& p,
                                         const Sample& s) const {
    const float hL = halfLength();
    const float hW = halfWidth();
    const float ax = std::fabs(p.x);
    // Side-wall restriction: only outer lateral skin above the beltline.
    const float sdSideX = (0.50f * hW) - ax - 0.02f;
    const float yLow = s.belt + 0.050f;
    const float yHigh = s.top - std::max(0.085f, 0.14f * (s.top - s.belt));
    const float sdY = std::max(yLow - p.y, p.y - yHigh);
    const float v = std::clamp((p.y - beltRearY_) /
                                   std::max(design_.height - beltRearY_, 0.15f),
                               0.0f, 1.0f);
    const float frontBase = cowlZ_ - 0.22f;
    const float frontTop = roofFrontZ_ + 0.11f;
    const float zFront = glm::mix(frontBase, frontTop, v);
    float zRearTop = 0.0f, zRearBottom = 0.0f;
    if (style_.deck) {
        zRearTop = roofRearZ_ + style_.sideRearTopOffset;
        zRearBottom = roofRearZ_ + style_.sideRearBottomOffset;
    } else if (style_.pickup) {
        zRearTop = roofRearZ_ + style_.sideRearTopOffset;
        zRearBottom = roofRearZ_ + style_.sideRearBottomOffset;
    } else {
        zRearTop = roofRearZ_ + style_.sideRearTopOffset;
        zRearBottom = roofRearZ_ + style_.sideRearBottomOffset;
    }
    const float zRearEnd = glm::mix(zRearBottom, zRearTop, v);
    const float frontZ = zFront;
    const float rearZ = zRearEnd;
    float sdZ = 0.0f;
    const float bFront = bPillarZ_ + pillarHalfWidth_;
    const float bRear = bPillarZ_ - pillarHalfWidth_;
    const float cFront = cPillarZ_ + pillarHalfWidth_;
    const float cRear = cPillarZ_ - pillarHalfWidth_;
    if (region == AutomotiveBodyRegion::SideFrontLeft ||
        region == AutomotiveBodyRegion::SideFrontRight) {
        // Front door glass spans from behind the A-pillar to the B-pillar.
        sdZ = sdInterval(p.z, style_.doors >= 4 ? bFront : rearZ, frontZ);
    } else if (region == AutomotiveBodyRegion::SideRearLeft ||
               region == AutomotiveBodyRegion::SideRearRight) {
        if (style_.quarterWindow) {
            sdZ = sdInterval(p.z, cFront, bRear);
        } else {
            sdZ = sdInterval(p.z, rearZ, bRear);
        }
    } else {  // quarter window between C and D pillars
        sdZ = sdInterval(p.z, rearZ, cRear);
    }
    const bool left = region == AutomotiveBodyRegion::SideFrontLeft ||
                      region == AutomotiveBodyRegion::SideRearLeft ||
                      region == AutomotiveBodyRegion::QuarterLeft;
    const float sideSelection = left ? (p.x + 0.03f) : (-p.x + 0.03f);
    const float mask = smoothMax(smoothMax(sdZ, sdY, 0.012f), sdSideX, 0.02f);
    return smoothMax(mask, sideSelection, 0.02f);
    (void)hL;
}

float AutomotiveBodyModel::windowMask(AutomotiveBodyRegion region,
                                      const glm::vec3& p,
                                      const Sample& s) const {
    const float hW = halfWidth();
    const float ax = std::fabs(p.x);
    if (region == AutomotiveBodyRegion::Windshield) {
        const float zLo = roofFrontZ_ + 0.060f;
        const float zHi = cowlZ_ - 0.030f;
        const float sdZ = sdInterval(p.z, zLo, zHi);
        const float topHalf = s.halfWidth * s.topRatio;
        const float xLimit = std::max(0.16f, topHalf - 0.085f);
        const float sdX = ax - xLimit;
        const float sdY = (s.belt + 0.025f) - p.y;
        return smoothMax(smoothMax(sdZ, sdX, 0.02f), sdY, 0.02f);
    }
    if (region == AutomotiveBodyRegion::RearWindow) {
        const float zBack = (style_.pickup || style_.deck)
                                ? glassBaseZ_ + 0.045f
                                : glassBaseZ_ + 0.035f;
        const float zFront = roofRearZ_ - 0.060f;
        const float sdZ = sdInterval(p.z, zBack, zFront);
        const float topHalf = s.halfWidth * s.topRatio;
        const float pillar = style_.pickup ? 0.095f : 0.085f;
        const float xLimit = std::max(0.14f, topHalf - pillar);
        const float sdX = ax - xLimit;
        const float sdY = (s.belt + 0.025f) - p.y;
        return smoothMax(smoothMax(sdZ, sdX, 0.02f), sdY, 0.02f);
    }
    if (windowRegionExists(region)) return sideGlassMask(region, p, s);
    (void)hW;
    return 1.0e3f;
}

float AutomotiveBodyModel::featureMask(AutomotiveBodyRegion region,
                                       const glm::vec3& p,
                                       const Sample& s) const {
    const float hL = halfLength();
    const float hW = halfWidth();
    const float ax = std::fabs(p.x);
    const float zNose = hL;
    const float zTail = -hL;
    const float bottomNose = s.bottom;
    const float noseTop = noseTopY_;
    const float fasciaLo = bottomNose + 0.02f;
    const float fasciaHi = noseTop - 0.015f;
    const float fasciaMid = 0.5f * (fasciaLo + fasciaHi);

    auto nearFront = [&](float depthZ) {
        return (zNose - depthZ) - p.z;  // negative when close to front
    };
    auto nearRear = [&](float depthZ) {
        return p.z - (zTail + depthZ);  // negative when close to rear
    };

    if (region == AutomotiveBodyRegion::Grille) {
        const float yCenter = fasciaMid + 0.025f;
        const float halfH = (fasciaHi - fasciaLo) * 0.25f;
        const float halfW = hW * (design_.category == AutomotiveBodyCategory::Supercar
                                      ? 0.46f
                                      : (design_.category == AutomotiveBodyCategory::Pickup
                                             ? 0.44f
                                             : 0.36f));
        const float shape = sdRoundedBox2(ax, p.y - yCenter, halfW, halfH,
                                          halfH * 0.48f);
        const float depth = nearFront(0.42f);
        return smoothMax(shape, depth, 0.02f);
    }
    if (region == AutomotiveBodyRegion::FrontIntake) {
        const float yCenter = fasciaLo + (fasciaHi - fasciaLo) * 0.26f;
        const float halfH = (fasciaHi - fasciaLo) * 0.11f;
        const float halfW = hW * 0.56f;
        const float shape = sdRoundedBox2(ax, p.y - yCenter, halfW, halfH,
                                          halfH * 0.55f);
        const float depth = nearFront(0.38f);
        return smoothMax(shape, depth, 0.02f);
    }
    if (region == AutomotiveBodyRegion::FrontBumper) {
        const float yLo = fasciaLo;
        const float yHi = fasciaHi;
        const float shape = sdInterval(p.y, yLo, yHi);
        const float depth = nearFront(0.42f);
        return smoothMax(shape, depth, 0.02f);
    }
    if (region == AutomotiveBodyRegion::RearBumper) {
        const float rearLo = s.bottom;
        const float rearHi = tailTopY_;
        const float shape = sdInterval(p.y, rearLo, rearHi);
        const float depth = nearRear(0.40f);
        return smoothMax(shape, depth, 0.02f);
    }
    if (region == AutomotiveBodyRegion::HeadlightLeft ||
        region == AutomotiveBodyRegion::HeadlightRight) {
        const bool left = region == AutomotiveBodyRegion::HeadlightLeft;
        const float side = left ? -1.0f : 1.0f;
        if (p.x * side < 0.02f) return 0.6f;
        const float yCenter = fasciaHi - (fasciaHi - fasciaLo) * 0.20f;
        const float xCenter = 0.50f * hW;
        const float halfW = 0.215f * hW;
        const float halfH = std::max(0.052f, (fasciaHi - fasciaLo) * 0.10f);
        // Slim swept lens with a gentle upward outer sweep.
        const float skew = 0.05f * (ax - xCenter) / std::max(halfW, 0.05f);
        const float shape = sdRoundedBox2(ax - xCenter, p.y - yCenter - skew,
                                          halfW, halfH, halfH * 0.46f);
        const float depth = nearFront(0.40f);
        return smoothMax(shape, depth, 0.018f);
    }
    if (region == AutomotiveBodyRegion::TaillightLeft ||
        region == AutomotiveBodyRegion::TaillightRight) {
        const bool left = region == AutomotiveBodyRegion::TaillightLeft;
        const float side = left ? -1.0f : 1.0f;
        if (p.x * side < 0.02f) return 0.6f;
        const float rearBottom = s.bottom;
        const float rearTop = tailTopY_;
        const float yCenter = rearTop - (rearTop - rearBottom) * 0.30f;
        const float xCenter = 0.56f * hW * s.topRatio;
        const float halfW = 0.18f * hW * s.topRatio;
        const float halfH = std::max(0.050f, (rearTop - rearBottom) * 0.085f);
        const bool vertical = design_.category == AutomotiveBodyCategory::Suv ||
                              design_.category == AutomotiveBodyCategory::Pickup;
        const float shape = vertical
            ? sdRoundedBox2(ax - 0.70f * hW, p.y - yCenter - 0.035f,
                            0.075f * hW, 0.16f, 0.035f)
            : sdRoundedBox2(ax - xCenter, p.y - yCenter, halfW, halfH,
                            halfH * 0.46f);
        const float depth = nearRear(0.38f);
        return smoothMax(shape, depth, 0.018f);
    }
    if (region == AutomotiveBodyRegion::RearDiffuser) {
        const float yCenter = s.bottom + 0.11f;
        const float halfH = 0.075f;
        const float halfW = hW * 0.62f;
        const float shape = sdRoundedBox2(ax, p.y - yCenter, halfW, halfH, 0.05f);
        const float depth = nearRear(0.34f);
        return smoothMax(shape, depth, 0.02f);
    }
    if (region == AutomotiveBodyRegion::SideSkirts) {
        const float zLo = axleRearZ() + archRadius_ + 0.12f;
        const float zHi = axleFrontZ() - archRadius_ - 0.12f;
        const float sdZ = sdInterval(p.z, zLo, zHi);
        const float yLo = s.bottom + 0.025f;
        const float yHi = s.bottom + 0.145f;
        const float sdY = sdInterval(p.y, yLo, yHi);
        const float sdX = (0.55f * s.halfWidth) - ax;
        return smoothMax(smoothMax(sdZ, sdY, 0.02f), sdX, 0.02f);
    }
    if (region == AutomotiveBodyRegion::FrontPlate) {
        const float halfH = 0.052f;
        const float halfW = 0.22f;
        const float yCenter = s.bottom + 0.15f;
        const float shape = sdRoundedBox2(ax, p.y - yCenter, halfW, halfH, 0.02f);
        return smoothMax(shape, nearFront(0.30f), 0.015f);
    }
    if (region == AutomotiveBodyRegion::RearPlate) {
        const float halfH = 0.052f;
        const float halfW = 0.22f;
        const float yCenter = s.bottom + 0.22f;
        const float shape = sdRoundedBox2(ax, p.y - yCenter, halfW, halfH, 0.02f);
        return smoothMax(shape, nearRear(0.28f), 0.015f);
    }
    return 1.0e3f;
}

float AutomotiveBodyModel::panelMask(AutomotiveBodyRegion region,
                                     const glm::vec3& p,
                                     const Sample& s) const {
    const float ax = std::fabs(p.x);
    const float hW = halfWidth();
    if (region == AutomotiveBodyRegion::HoodPanel) {
        const float zLo = cowlZ_ + 0.015f;
        const float zHi = halfLength() - 0.06f;
        const float yLo = s.belt - 0.02f;
        const float m = smoothMax(sdInterval(p.z, zLo, zHi),
                                  yLo - p.y, 0.02f);
        return smoothMax(m, ax - (0.86f * s.halfWidth), 0.02f);
    }
    if (region == AutomotiveBodyRegion::TailgatePanel) {
        const float zLo = style_.pickup ? (bedStartZ_ - 0.02f)
                                        : (glassBaseZ_ - 0.04f);
        const float zHi = -halfLength() + 0.06f;
        const float yLo = s.bottom + 0.16f;
        const float yHi = tailTopY_ - 0.02f;
        const float m = smoothMax(sdInterval(p.z, zLo, zHi),
                                  sdInterval(p.y, yLo, yHi), 0.02f);
        return smoothMax(m, ax - (0.82f * s.halfWidth), 0.02f);
    }
    const bool left = region == AutomotiveBodyRegion::DoorFrontLeft ||
                      region == AutomotiveBodyRegion::DoorRearLeft;
    const float side = left ? -1.0f : 1.0f;
    if (p.x * side < 0.0f) return 0.5f;
    float zLo = 0.0f, zHi = 0.0f;
    if (region == AutomotiveBodyRegion::DoorFrontLeft ||
        region == AutomotiveBodyRegion::DoorFrontRight) {
        zLo = bPillarZ_ + pillarHalfWidth_;
        zHi = cowlZ_ - 0.16f;
    } else {
        zLo = style_.quarterWindow
                  ? cPillarZ_ + pillarHalfWidth_
                  : ((style_.deck ? roofRearZ_ + style_.sideRearBottomOffset
                                  : roofRearZ_ + style_.sideRearBottomOffset));
        zHi = bPillarZ_ - pillarHalfWidth_;
        if (zLo < zHi - 0.25f) zLo = zHi - 0.62f;
    }
    if (zHi <= zLo + 0.10f) return 0.5f;
    const float yLo = s.bottom + 0.10f;
    const float yHi = s.belt - 0.015f;
    const float m = smoothMax(sdInterval(p.z, zLo, zHi),
                              sdInterval(p.y, yLo, yHi), 0.025f);
    return smoothMax(m, (0.55f * hW) - ax, 0.02f);
}

float AutomotiveBodyModel::outerDistance(const glm::vec3& p) const {
    if (!valid_) return 1.0e6f;
    return evaluate(p).archD;
}

float AutomotiveBodyModel::shellField(const glm::vec3& p,
                                      const Eval& e) const {
    float shell = smoothMax(e.archD, -e.cavityD, 0.028f);
    if (style_.pickup) {
        const float bed = bedCavity(p, e.s);
        shell = smoothMax(shell, -bed, 0.022f);
    }
    // Far outside (positive) or deep inside solid material (negative) the
    // surface masks cannot change the field: early-out avoids evaluating
    // every window/feature mask for most octree samples.
    if (shell > 0.35f || shell < -0.22f) return shell;
    // Window openings: union of active window masks, removed from the shell.
    float windowUnion = 1.0e3f;
    for (int i = 0; i < static_cast<int>(AutomotiveBodyRegion::Count); ++i) {
        const auto region = static_cast<AutomotiveBodyRegion>(i);
        if (!windowRegionExists(region)) continue;
        // Only consider window regions; skip the eight non-window enums.
        if (region == AutomotiveBodyRegion::Shell) continue;
        const bool isWindow =
            region == AutomotiveBodyRegion::Windshield ||
            region == AutomotiveBodyRegion::RearWindow ||
            region == AutomotiveBodyRegion::SideFrontLeft ||
            region == AutomotiveBodyRegion::SideFrontRight ||
            region == AutomotiveBodyRegion::SideRearLeft ||
            region == AutomotiveBodyRegion::SideRearRight ||
            region == AutomotiveBodyRegion::QuarterLeft ||
            region == AutomotiveBodyRegion::QuarterRight;
        if (!isWindow) continue;
        windowUnion = std::min(windowUnion,
                               windowMask(region, p, e.s));
    }
    if (windowUnion < 0.5f)
        shell = smoothMax(shell, -windowUnion, 0.010f);

    // Cut surface feature inserts (lamps, grille, trim, plates) from the
    // painted shell so the region components fill them flush.
    float featureUnion = 1.0e3f;
    auto addFeature = [&](AutomotiveBodyRegion region, float depth,
                          float offset, float halfThick) {
        if (!featureRegionExists(region)) return;
        const float mask = featureMask(region, p, e.s);
        const float band = bandField(e.baseD, offset, halfThick);
        const float regionSdf = std::max(band, mask);
        (void)depth;
        featureUnion = std::min(featureUnion, regionSdf);
    };
    addFeature(AutomotiveBodyRegion::Grille, 0.09f, -0.045f, 0.043f);
    addFeature(AutomotiveBodyRegion::FrontIntake, 0.09f, -0.045f, 0.043f);
    addFeature(AutomotiveBodyRegion::HeadlightLeft, 0.09f, -0.040f, 0.038f);
    addFeature(AutomotiveBodyRegion::HeadlightRight, 0.09f, -0.040f, 0.038f);
    addFeature(AutomotiveBodyRegion::TaillightLeft, 0.09f, -0.040f, 0.038f);
    addFeature(AutomotiveBodyRegion::TaillightRight, 0.09f, -0.040f, 0.038f);
    addFeature(AutomotiveBodyRegion::RearDiffuser, 0.09f, -0.045f, 0.043f);
    addFeature(AutomotiveBodyRegion::SideSkirts, 0.04f, -0.020f, 0.018f);
    addFeature(AutomotiveBodyRegion::FrontPlate, 0.02f, -0.010f, 0.008f);
    addFeature(AutomotiveBodyRegion::RearPlate, 0.02f, -0.010f, 0.008f);
    if (featureUnion < 0.5f) {
        shell = smoothMax(shell, -featureUnion, 0.008f);
    }
    return shell;
}

float AutomotiveBodyModel::regionDistance(AutomotiveBodyRegion region,
                                          const glm::vec3& p) const {
    if (!valid_) return 1.0e6f;
    if (region == AutomotiveBodyRegion::Shell) {
        const Eval e = evaluate(p);
        return shellField(p, e);
    }
    if (windowRegionExists(region)) {
        const Eval e = evaluate(p);
        const float mask = windowMask(region, p, e.s) - 0.012f;
        const float glass = bandField(e.baseD, -0.032f, 0.036f);
        return std::max(glass, mask);
    }
    if (featureRegionExists(region)) {
        const Eval e = evaluate(p);
        float offset = -0.015f;
        float halfThick = 0.027f;
        float expansion = 0.016f;
        if (region == AutomotiveBodyRegion::HeadlightLeft ||
            region == AutomotiveBodyRegion::HeadlightRight ||
            region == AutomotiveBodyRegion::TaillightLeft ||
            region == AutomotiveBodyRegion::TaillightRight) {
            offset = -0.013f;
            halfThick = 0.026f;
            expansion = 0.016f;
        } else if (region == AutomotiveBodyRegion::SideSkirts) {
            offset = -0.012f;
            halfThick = 0.016f;
            expansion = 0.010f;
        } else if (region == AutomotiveBodyRegion::FrontPlate ||
                   region == AutomotiveBodyRegion::RearPlate) {
            offset = -0.006f;
            halfThick = 0.010f;
            expansion = 0.010f;
        } else if (region == AutomotiveBodyRegion::FrontBumper ||
                   region == AutomotiveBodyRegion::RearBumper) {
            offset = -0.010f;
            halfThick = 0.011f;
            expansion = 0.0f;
        }
        const float mask = featureMask(region, p, e.s) - expansion;
        const float band = bandField(e.baseD, offset, halfThick);
        return std::max(band, mask);
    }
    if (panelRegionExists(region)) {
        const Eval e = evaluate(p);
        const float mask = panelMask(region, p, e.s);
        const float band = bandField(e.archD, -0.020f, 0.021f);
        return std::max(band, mask);
    }
    if (region == AutomotiveBodyRegion::BedLiner) {
        if (!style_.pickup) return 1.0e3f;
        const Eval e = evaluate(p);
        const float cavity = bedCavity(p, e.s);
        const float layer = std::fabs(cavity - 0.017f) - 0.014f;
        const float zMask = sdInterval(p.z, -halfLength() + 0.03f,
                                       bedStartZ_ - 0.02f);
        const float yMask = p.y - (bedRailY_ - 0.005f);
        const float outerMask = e.baseD - 0.015f;
        const float m = std::max(std::max(layer, -cavity - 0.001f),
                                 std::max(std::max(zMask, yMask),
                                          outerMask));
        return m;
    }
    return 1.0e3f;
}

AutomotiveBodyModel::RegionBounds AutomotiveBodyModel::regionBounds(
    AutomotiveBodyRegion region) const {
    RegionBounds b;
    if (!valid_) {
        b.center = glm::vec3(0.0f);
        b.radius = 1.0e-3f;
        return b;
    }
    const float hL = halfLength();
    const float hW = halfWidth();
    const float H = design_.height;
    glm::vec3 mn(-hW - 0.05f, -0.02f, -hL - 0.05f);
    glm::vec3 mx(hW + 0.05f, H + 0.06f, hL + 0.05f);
    auto setBox = [&](glm::vec3 lo, glm::vec3 hi) { mn = lo; mx = hi; };
    const float tailY = tailTopY_;
    const float sideRearTop = roofRearZ_ + style_.sideRearTopOffset;
    const float sideRearBottom = roofRearZ_ + style_.sideRearBottomOffset;
    const float sideZMin = std::min(roofRearZ_, std::min(glassBaseZ_,
                                 std::min(sideRearTop, sideRearBottom))) - 0.15f;
    const float sideZMax = cowlZ_ + 0.06f;
    const float glassYLo = std::min(beltFrontY_, beltRearY_) - 0.05f;
    switch (region) {
        case AutomotiveBodyRegion::Shell:
            break;
        case AutomotiveBodyRegion::Windshield:
            setBox(glm::vec3(-hW * 0.85f, beltFrontY_ - 0.04f, roofFrontZ_ - 0.05f),
                   glm::vec3(hW * 0.85f, H + 0.04f, cowlZ_ + 0.04f));
            break;
        case AutomotiveBodyRegion::RearWindow:
            setBox(glm::vec3(-hW * 0.85f, beltRearY_ - 0.04f,
                             glassBaseZ_ - 0.05f),
                   glm::vec3(hW * 0.85f, H + 0.04f, roofRearZ_ + 0.05f));
            break;
        case AutomotiveBodyRegion::SideFrontLeft:
        case AutomotiveBodyRegion::SideRearLeft:
        case AutomotiveBodyRegion::QuarterLeft:
            setBox(glm::vec3(-hW - 0.04f, glassYLo, sideZMin),
                   glm::vec3(-0.35f * hW, H + 0.04f, sideZMax));
            break;
        case AutomotiveBodyRegion::SideFrontRight:
        case AutomotiveBodyRegion::SideRearRight:
        case AutomotiveBodyRegion::QuarterRight:
            setBox(glm::vec3(0.35f * hW, glassYLo, sideZMin),
                   glm::vec3(hW + 0.04f, H + 0.04f, sideZMax));
            break;
        case AutomotiveBodyRegion::Grille:
        case AutomotiveBodyRegion::FrontIntake:
        case AutomotiveBodyRegion::FrontBumper:
        case AutomotiveBodyRegion::HeadlightLeft:
        case AutomotiveBodyRegion::HeadlightRight:
            setBox(glm::vec3(-hW - 0.03f, -0.02f, hL - 0.48f),
                   glm::vec3(hW + 0.03f, noseTopY_ + 0.10f, hL + 0.03f));
            break;
        case AutomotiveBodyRegion::TaillightLeft:
        case AutomotiveBodyRegion::TaillightRight:
        case AutomotiveBodyRegion::RearDiffuser:
        case AutomotiveBodyRegion::RearBumper:
            setBox(glm::vec3(-hW - 0.03f, -0.02f, -hL - 0.03f),
                   glm::vec3(hW + 0.03f, std::max(tailY + 0.10f, beltRearY_) + 0.08f,
                             -hL + 0.44f));
            break;
        case AutomotiveBodyRegion::SideSkirts:
            setBox(glm::vec3(-hW - 0.03f, 0.03f,
                             axleRearZ() + archRadius_ + 0.05f),
                   glm::vec3(hW + 0.03f, design_.groundClearance + 0.30f,
                             axleFrontZ() - archRadius_ - 0.05f));
            break;
        case AutomotiveBodyRegion::FrontPlate:
            setBox(glm::vec3(-0.30f, 0.05f, hL - 0.36f),
                   glm::vec3(0.30f, noseTopY_, hL + 0.02f));
            break;
        case AutomotiveBodyRegion::RearPlate:
            setBox(glm::vec3(-0.30f, 0.05f, -hL - 0.02f),
                   glm::vec3(0.30f, tailY + 0.4f, -hL + 0.34f));
            break;
        case AutomotiveBodyRegion::DoorFrontLeft:
        case AutomotiveBodyRegion::DoorRearLeft:
            setBox(glm::vec3(-hW - 0.03f, 0.05f,
                             std::min(style_.deck ? roofRearZ_ + style_.sideRearBottomOffset
                                                  : roofRearZ_ + style_.sideRearBottomOffset,
                                      bPillarZ_ - 0.7f)),
                   glm::vec3(-0.45f * hW, beltRearY_ + 0.04f, cowlZ_ + 0.02f));
            break;
        case AutomotiveBodyRegion::DoorFrontRight:
        case AutomotiveBodyRegion::DoorRearRight:
            setBox(glm::vec3(0.45f * hW, 0.05f,
                             std::min(roofRearZ_ + style_.sideRearBottomOffset,
                                      bPillarZ_ - 0.7f)),
                   glm::vec3(hW + 0.03f, beltRearY_ + 0.04f, cowlZ_ + 0.02f));
            break;
        case AutomotiveBodyRegion::HoodPanel:
            setBox(glm::vec3(-hW - 0.03f, beltFrontY_ - 0.12f, cowlZ_ - 0.02f),
                   glm::vec3(hW + 0.03f, H + 0.04f, hL + 0.02f));
            break;
        case AutomotiveBodyRegion::TailgatePanel:
            setBox(glm::vec3(-hW - 0.03f, 0.04f, -hL - 0.02f),
                   glm::vec3(hW + 0.03f, H + 0.04f,
                             style_.pickup ? bedStartZ_ + 0.02f
                                           : glassBaseZ_ + 0.02f));
            break;
        case AutomotiveBodyRegion::BedLiner:
            if (style_.pickup) {
                setBox(glm::vec3(-hW - 0.02f, bedFloorY_ - 0.10f,
                                 -hL + 0.02f),
                       glm::vec3(hW + 0.02f, bedRailY_ + 0.03f,
                                 bedStartZ_ + 0.02f));
            } else {
                b.center = glm::vec3(0.0f);
                b.radius = 1.0e-3f;
                return b;
            }
            break;
        case AutomotiveBodyRegion::Count:
            break;
    }
    b.center = 0.5f * (mn + mx);
    b.radius = glm::length(mx - mn) * 0.5f + 0.02f;
    if (region != AutomotiveBodyRegion::Shell && b.radius < 0.01f)
        b.radius = 0.01f;
    return b;
}
