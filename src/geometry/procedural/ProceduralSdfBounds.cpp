#include "src/geometry/procedural/ProceduralSdfBounds.hpp"

#include <algorithm>
#include <cmath>

namespace {

using glm::vec3;

constexpr double kPi2 = 6.28318530718;

double clampd(double x, double lo, double hi) {
    return std::max(lo, std::min(hi, x));
}

double lipSmoothstep(double e0, double e1) {
    return 1.5 / std::max(std::fabs(e1 - e0), 1.0e-6);
}

struct WavePartials {
    double x, y, z;
};

WavePartials wavePartial(double fx, double fy, double fz) {
    const double x = std::max(std::floor(fx + 0.5), 1.0);
    const double y = std::max(std::floor(fy + 0.5), 1.0);
    const double z = std::max(std::floor(fz + 0.5), 1.0);
    const double c = (0.8 / 3.0) * kPi2;
    return {c * x * 4.0, c * y * 3.0, c * z * 4.0};
}

double lipWave3(double fx, double fy, double fz) {
    const WavePartials p = wavePartial(fx, fy, fz);
    return std::sqrt(p.x * p.x + p.y * p.y + p.z * p.z);
}

double lipWave1(double f) { return lipWave3(f, f, f); }

// Frequency rounding helpers matching the shader's float32 proc3Wave1/3
// (floor(freq + 0.5f)). Passing an already-float expression through these
// avoids double-vs-float rounding mismatches at half-integer frequencies.
double lipWave1F(float f) {
    return lipWave1(static_cast<double>(std::max(std::floor(f + 0.5f), 1.0f)));
}
double lipWave3F(float fx, float fy, float fz) {
    const double x = static_cast<double>(std::max(std::floor(fx + 0.5f), 1.0f));
    const double y = static_cast<double>(std::max(std::floor(fy + 0.5f), 1.0f));
    const double z = static_cast<double>(std::max(std::floor(fz + 0.5f), 1.0f));
    return lipWave3(x, y, z);
}


// proc3Warp: ||J||_2 <= 1 + 4*pi*amount (amount <= 1e-4 is identity).
double lipWarpJacobian(double amount) {
    const double a = std::max(amount, 0.0);
    return a <= 1.0e-4 ? 1.0 : 1.0 + 4.0 * 3.14159265359 * a;
}

// procSdRoundedPebble p-gradient bound:
// base primitive <= 1; wave term 0.12*warp*rmin*3*L_wave(3,3,3).
double lipRoundedPebble(double rmin, double warp) {
    return 1.0 + 0.12 * std::fabs(warp) * rmin * 3.0 *
                     lipWave3(3.0, 3.0, 3.0);
}

double accentBiasFor(int fam, int sub) {
    if (fam == 0) return sub == 3 ? 0.10 : (sub == 4 ? 0.08 : 0.0);
    if (fam == 1) return sub == 1 ? 0.12 : (sub == 4 ? 0.16 : 0.0);
    if (fam == 2) return sub == 7 ? 0.36 : (sub == 8 ? 0.06 : 0.0);
    if (fam == 4) return (sub == 0 || sub == 4) ? 0.10 : 0.0;
    if (fam == 9) return sub == 3 ? 0.18 : (sub == 5 ? 0.05 : 0.0);
    if (fam == 10) return sub == 9 ? 0.18 : 0.0;
    if (fam == 12) return sub == 4 ? 0.38 : 0.0;
    return 0.0;
}

}  // namespace

bool ProceduralSdfBounds::cellLattice(const ProceduralTextureParamsGpu& p,
                                       glm::vec3& counts, int& bond,
                                       glm::vec3& offset, bool& useWarp) {
    const int fam = static_cast<int>(p.header.y + 0.5f);
    const int sub = static_cast<int>(p.header.z + 0.5f);
    // Mirror the shader's float32 arithmetic exactly. The shader computes the
    // cell counts in GLSL float and proc3Cell() rounds them with
    // floor(counts + 0.5); doing those expressions in double can round a
    // borderline product differently and shift a whole cell lattice by one.
    const float rows = std::max(1.0f, std::floor(p.shapeA.x + 0.5f));
    const float aspect = std::fmax(0.2f, std::fmin(4.0f, p.shapeA.y));
    counts = glm::vec3(1.0f);
    bond = 0;
    offset = glm::vec3(0.0f);
    useWarp = true;
    auto rounded = [](float x) { return std::max(std::floor(x + 0.5f), 1.0f); };
    auto maxf = [](float a, float b) { return std::max(a, b); };

    if (fam == 0) {
        if (sub == 14 || sub == 15) return false;
        counts = glm::vec3(rounded(maxf(2.0f, rows * 0.75f)));
    } else if (fam == 1) {
        counts = glm::vec3(rounded(maxf(2.0f, rows)));
    } else if (fam == 2) {
        counts = glm::vec3(rounded(maxf(1.5f, rows * 0.55f)));
    } else if (fam == 3) {
        if (sub == 0 || sub == 1 || sub == 3 || sub == 5 || sub == 7 ||
            sub == 8)
            return false;
        const float cells = maxf(2.0f, rows);
        counts = glm::vec3(rounded(cells * 1.7f));
    } else if (fam == 4) {
        const float cells = maxf(2.0f, rows);
        if (sub == 4) return false;
        if (sub == 0 || sub == 3 || sub == 5 || sub == 7 || sub == 8) {
            counts = glm::vec3(rounded(maxf(2.0f, cells * 0.8f)));
        } else {
            counts = glm::vec3(rounded(cells));
        }
    } else if (fam == 5) {
        const float cells = maxf(2.0f, rows);
        const float cx = cells * maxf(1.0f, aspect * 0.7f);
        counts = glm::vec3(rounded(cx * 1.35f),
                           rounded(cells * 1.35f),
                           rounded(cells * 1.35f));
        offset = glm::vec3(0.37f, 0.61f, 0.19f);
    } else if (fam == 6) {
        if (sub == 11 || sub == 12 || sub == 13) return false;
        float cellY = maxf(2.0f, rows);
        float cellX = maxf(2.0f, std::floor(cellY * maxf(aspect, 0.5f) + 0.5f));
        // Bricks are square in plan: match the shader's cellZ = cellX.
        float cellZ = cellX;
        int b = 1;
        if (sub == 4 || sub == 5 || sub == 6) {
            cellX = cellY = cellZ = maxf(2.0f, rows);
            b = 0;
        } else if (sub == 1 || sub == 2) {
            cellX = cellY = cellZ = maxf(2.0f, rows);
            b = 0;
            if (std::fmod(cellX, 2.0f) > 0.5f) cellX += 1.0f;
            if (std::fmod(cellY, 2.0f) > 0.5f) cellY += 1.0f;
            if (std::fmod(cellZ, 2.0f) > 0.5f) cellZ += 1.0f;
        } else if (sub == 3) {
            b = 0;
        } else if (sub == 10) {
            cellY = maxf(2.0f, rows);
        }
        if (sub == 8) {
            float cc = maxf(4.0f, std::floor(rows + 0.5f));
            if (std::fmod(cc, 2.0f) > 0.5f) cc += 1.0f;
            counts = glm::vec3(rounded(cc));
        } else {
            if (b == 1 && std::fmod(cellY, 2.0f) > 0.5f) cellY += 1.0f;
            if (b == 2 && std::fmod(cellY, 3.0f) > 0.5f)
                cellY += 3.0f - std::fmod(cellY, 3.0f);
            counts = glm::vec3(rounded(cellX), rounded(cellY), rounded(cellZ));
            bond = b;
        }
    } else if (fam == 7) {
        float cellY = maxf(1.0f, rows);
        float cellX = maxf(1.0f, std::floor(cellY * maxf(aspect, 0.5f) + 0.5f));
        float cellZ = maxf(1.0f, std::floor(cellY * 0.5f + 0.5f));
        int b = 1;
        if (sub == 6 || sub == 7 || sub == 8 || sub == 9) {
            cellX = cellY;
            cellZ = cellY;
            b = 0;
        }
        if (sub == 2 || sub == 4) {
            cellX = maxf(2.0f, std::floor(cellY * maxf(aspect, 0.5f) + 0.5f));
            if (std::fmod(cellY, 2.0f) > 0.5f) cellY += 1.0f;
        }
        if (sub == 0 || sub == 1 || sub == 10 || sub == 12) b = 0;
        if (b == 1 && std::fmod(cellY, 2.0f) > 0.5f) cellY += 1.0f;
        counts = glm::vec3(rounded(cellX), rounded(cellY), rounded(cellZ));
        bond = b;
    } else if (fam == 8) {
        if (sub == 12) return false;
        float cellY = maxf(1.0f, rows);
        float cellX = maxf(1.0f, std::floor(cellY * maxf(aspect, 0.02f) + 0.5f));
        float cellZ = maxf(1.0f, std::floor(cellY * 0.5f + 0.5f));
        if (sub == 7) return false;
        if (sub == 8) {
            float hexRows = maxf(1.0f, rows);
            if (std::fmod(hexRows, 2.0f) > 0.5f) hexRows += 1.0f;
            counts = glm::vec3(rounded(hexRows));
            bond = 1;
        } else {
            if (sub == 1) std::swap(cellX, cellY);
            counts = glm::vec3(rounded(cellX), rounded(cellY), rounded(cellZ));
        }
    } else if (fam == 9) {
        if (sub == 2) return false;
        const float cols = maxf(2.0f, rows);
        const float rowsY = maxf(1.0f, std::floor((sub == 4 ? rows * 0.5f : rows * 0.35f) + 0.5f));
        counts = glm::vec3(rounded(cols), rounded(rowsY), rounded(cols));
    } else if (fam == 10) {
        const float cells = maxf(1.0f, rows);
        if (sub == 0) return false;
        if (sub == 8 || sub == 9 || sub == 10 || sub == 1 ||
            sub == 11 || sub == 12) {
            const float mult = (sub == 8 || sub == 9) ? 1.5f
                               : ((sub == 12) ? 1.6f : 1.0f);
            const float cn = maxf(2.0f, cells * mult);
            counts = glm::vec3(rounded(cn));
        } else {
            const float cy = maxf(1.0f, cells);
            const float cx = maxf(1.0f, std::floor(cy * maxf(aspect, 0.5f) + 0.5f));
            const float cz = maxf(1.0f, std::floor(cy * 0.7f + 0.5f));
            counts = glm::vec3(rounded(cx), rounded(cy), rounded(cz));
            bond = 1;
        }
    } else if (fam == 11) {
        const float cells = maxf(1.0f, rows);
        if (sub == 4) return false;
        if (sub == 3) {
            const float ac = maxf(2.0f, std::floor(p.shapeC.x * 0.7f + 0.5f));
            counts = glm::vec3(rounded(ac));
        } else if (sub == 5) {
            counts = glm::vec3(rounded(maxf(2.0f, cells * 1.5f)));
        } else if (sub == 7) {
            float cellY = maxf(2.0f, rows);
            if (std::fmod(cellY, 2.0f) > 0.5f) cellY += 1.0f;
            const float cellX = maxf(2.0f, std::floor(cellY * maxf(aspect, 0.5f) + 0.5f));
            counts = glm::vec3(rounded(cellX), rounded(cellY), rounded(cellY));
            bond = 1;
        } else if (sub == 2 || sub == 6) {
            counts = glm::vec3(rounded(maxf(2.0f, cells)));
        } else if (sub == 8 || sub == 9 || sub == 11) {
            const float pc = maxf(2.0f, std::floor(p.shapeC.x * 0.5f + 0.5f));
            counts = glm::vec3(rounded(pc));
            useWarp = false;
        } else if (sub == 10) {
            counts = glm::vec3(rounded(maxf(2.0f, cells)));
        } else {
            return false;
        }
    } else {
        const float cells = maxf(1.0f, rows);
        if (sub == 0 || sub == 2 || sub == 7) return false;
        counts = glm::vec3(rounded(maxf(2.0f, cells)));
    }
    return true;
}

float ProceduralSdfBounds::lipschitzBoundQ(const ProceduralTextureParamsGpu& p) {
    const int fam = static_cast<int>(p.header.y + 0.5f);
    const int sub = static_cast<int>(p.header.z + 0.5f);
    glm::vec3 latticeCounts;
    int latticeBond = 0;
    glm::vec3 latticeOffset(0.0f);
    bool latticeWarp = true;
    cellLattice(p, latticeCounts, latticeBond, latticeOffset, latticeWarp);
    const float rowsF = std::max(1.0f, std::floor(p.shapeA.x + 0.5f));
    const float aspectF = std::fmax(0.2f, std::fmin(4.0f, p.shapeA.y));
    const float jwF = std::fmax(0.005f, std::fmin(0.35f, p.shapeA.z));
    const float erosionF = std::fmax(0.0f, std::fmin(1.0f, p.shapeB.z));
    const float warpAmpF = std::fmax(0.0f, std::fmin(2.0f, p.shapeB.y)) * 0.02f;
    const double jw = static_cast<double>(jwF);
    const double erosion = static_cast<double>(erosionF);
    const double warpAmp = static_cast<double>(warpAmpF);
    const double Jw = lipWarpJacobian(warpAmp);
    const double erg = static_cast<double>(erosionF * 0.06f);
    const float macroFreqF = std::max(1.0f, std::floor(p.extraA.x * 1.5f + 0.5f));
    const double LmacroW = lipWave1(static_cast<double>(std::max(std::floor(macroFreqF + 0.5f), 1.0f)));
    const double Lmacro = Jw * LmacroW;
    const double latticeMax = static_cast<double>(std::max(
        latticeCounts.x, std::max(latticeCounts.y, latticeCounts.z)));
    double L = 0.0;

    if (fam == 0) {
        const double cells = static_cast<double>(latticeCounts.x);
        const double Cs = cells * Jw;
        const double Lbody = Jw * lipWave1F(std::max(2.0f, rowsF * 0.7f));
        if (sub == 14 || sub == 15) {
            // Continuous ice fields with analytic drift, grain, fracture and
            // optional bubble-cavity terms.
            const double Ldrift = Jw * lipWave1F(std::max(2.0f, rowsF * 0.8f));
            const double Lfine = Jw * lipWave3F(
                std::max(2.0f, rowsF * 0.5f), std::max(2.0f, rowsF * 0.25f),
                std::max(2.0f, rowsF * 0.4f));
            const double Lfrac = Jw * lipWave3F(
                std::max(2.0f, rowsF * 1.2f), std::max(2.0f, rowsF * 0.5f),
                std::max(2.0f, rowsF * 1.1f));
            const double LcrackSlope = lipSmoothstep(0.015, 0.12);
            double Lice = 0.22 * Ldrift + 0.10 * Lfine +
                          0.16 * LcrackSlope * Lfrac +
                          0.30 * erg * Lmacro;
            if (sub == 15) {
                const double Lbub = Jw * lipWave3F(
                    std::max(2.0f, rowsF * 1.6f), std::max(2.0f, rowsF * 0.8f),
                    std::max(2.0f, rowsF * 1.4f));
                Lice = std::max(Lice,
                    0.10 * lipSmoothstep(0.42, 0.65) * Lbub);
            }
            L = Lice;
        } else if (sub == 5) {
            const double Ldrift = Jw * lipWave1F(std::max(2.0f, rowsF * 1.4f));
            L = 0.30 * Lbody + 0.14 * Ldrift + 0.40 * erg * Lmacro;
        } else {
            double Lsoil = 0.50 * Lbody + Lmacro * erg;
            const double Lfiss = lipSmoothstep(0.0, jw * 0.45 + 0.012) * Cs;
            const double coeff = (0.06 + 0.16 * clampd(p.shapeC.z, 0.0, 1.0)) *
                                 clampd(p.shapeA.w, 0.25, 1.5);
            Lsoil += coeff * Lfiss;
            if (sub == 9) {
                Lsoil += Jw * (0.11 * lipWave1F(std::max(2.0f, rowsF * 1.3f)) +
                               0.05 * lipWave1F(std::max(2.0f, rowsF * 2.1f)));
            } else if (sub == 10) {
                Lsoil += 0.15 * Jw * lipWave3F(
                    std::max(2.0f, rowsF * 0.6f), std::max(2.0f, rowsF * 0.2f),
                    std::max(2.0f, rowsF * 0.4f));
            } else if (sub == 11) {
                Lsoil += 0.05 * Jw * lipWave1F(std::max(2.0f, rowsF * 0.9f));
            }
            const double Lstone = (sub == 12 || sub == 13) ? 2.2 * Cs
                                                          : 2.2 * Cs;
            L = std::max(Lsoil, Lstone);
        }
    } else if (fam == 1) {
        const double cells = static_cast<double>(latticeCounts.x);
        const double Cs = cells * Jw;
        const double Lsoil = 0.42 * Jw * lipWave1F(std::max(2.0f, rowsF * 0.5f));
        const double bh = sub == 2 ? 0.34 : (sub == 3 ? 0.68 : (sub == 1 ? 0.44 : 0.54));
        const double br = sub == 2 ? 0.036 : (sub == 1 ? 0.040 : 0.030);
        const double Lb1 = 2.2 * (1.0 + (br + 0.015) * (1.0 - 0.22) /
                                            std::max(bh, 1.0e-4)) * Cs;
        const double Lb2 = 2.2 * (1.0 + (br * 0.85) * (1.0 - 0.20) /
                                            std::max(bh * 0.86, 1.0e-4)) * Cs;
        L = std::max(Lsoil, std::max(Lb1, Lb2));
    } else if (fam == 2) {
        const double layersF = static_cast<double>(std::max(2.0f, std::floor(p.shapeD.x + 0.5f)));
        const double Llayers = kPi2 * Jw * (layersF + 0.35 * LmacroW);
        const double Lbody = Jw * lipWave1F(std::max(2.0f, rowsF * 0.7f));
        double Lbase = 0.55 * Lbody + 0.12 * Llayers + Lmacro * erg;
        const double Cs = static_cast<double>(latticeCounts.x) * Jw;
        const double Lgap = lipSmoothstep(0.0, jw * 0.45 + 0.02) * Cs;
        double crackMul = 1.0;
        if (sub == 13) crackMul = 1.65;
        Lbase += crackMul * (0.16 + 0.26 * clampd(p.shapeA.w, 0.0, 1.5)) *
                 Lgap;
        // Additional subtype equations: smooth erosion wave, marble veins and
        // embedded pebble chunks.
        Lbase += 0.06 * Jw * lipWave1F(std::max(2.0f, rowsF * 0.45f));
        if (sub == 10) {
            const double cells = std::max(1.5, static_cast<double>(rowsF) * 0.55);
            const double linear = kPi2 * Jw *
                std::sqrt(cells * 1.20 * cells * 1.20 + 0.42 * 0.42 +
                          cells * 0.80 * cells * 0.80);
            const double phase = linear + kPi2 * 0.95 * Lmacro;
            Lbase += (0.10 * lipSmoothstep(0.02, 0.24) + 0.035) * phase;
        }
        const double Lchunk = 2.4 * Cs;
        L = std::max(Lbase, Lchunk);
    } else if (fam == 3) {
        const double LbodyW = lipWave1F(std::max(2.0f, rowsF * 0.5f));
        const double Lbody = Jw * LbodyW;
        const float linNormF = rowsF * std::sqrt(1.0f + 0.22f * 0.22f + 0.41f * 0.41f);
        const double linNorm = static_cast<double>(linNormF);
        const double Lripple = kPi2 * Jw * (linNorm + 0.55 * LbodyW);
        double rippleGain = 1.0;
        if (sub == 5) rippleGain = 1.45;
        else if (sub == 8) rippleGain = 1.25;
        else if (sub == 6) rippleGain = 0.85;
        else if (sub == 7) rippleGain = 0.65;
        const double LbodySd = 0.26 * rippleGain * Lripple +
                               0.22 * Lbody + Lmacro * erg;
        if (sub == 0 || sub == 1 || sub == 3 || sub == 5 || sub == 7 ||
            sub == 8) {
            L = LbodySd;
        } else {
            const double C2 = static_cast<double>(latticeCounts.x) * Jw;
            const double Lpeb = 2.4 * C2;
            L = std::max(LbodySd, Lpeb);
        }
    } else if (fam == 4) {
        const float cellsF = std::max(2.0f, rowsF);
        const double Lbody = Jw * lipWave1F(std::max(2.0f, cellsF * 0.6f));
        if (sub == 0 || sub == 3 || sub == 4 || sub == 5 || sub == 7 ||
            sub == 8) {
            const double Ldet = Jw * lipWave1F(std::max(2.0f, cellsF * 1.6f));
            double Lh = 0.42 * Lbody + 0.14 * Ldet + Lmacro * erg;
            const float cellsF2 = std::max(2.0f, rowsF);
            double crackDepth = 1.0;
            if (sub == 7) crackDepth = 1.85;
            if (sub == 0 || sub == 3 || sub == 5 || sub == 7 || sub == 8) {
                const double Cc = static_cast<double>(latticeCounts.x) * Jw;
                const double Lcrack = lipSmoothstep(0.0, jw * 0.35 + 0.012) * Cc;
                if (sub != 5) {
                    Lh += crackDepth *
                          (0.07 + 0.16 * clampd(p.shapeC.z, 0.0, 1.0)) * Lcrack;
                }
                if (sub == 8) {
                    Lh += 0.09 * Jw * lipWave1F(std::max(2.0f, cellsF2 * 1.3f));
                }
            }
            L = Lh;
        } else {
            const double C = static_cast<double>(latticeCounts.x) * Jw;
            double Lplate = 2.0 * C + 0.12 * Lbody + Lmacro * erg;
            if (sub == 6) {
                Lplate += 0.08 * Jw *
                          lipWave1F(std::max(2.0f, std::max(2.0f, rowsF) * 1.6f));
            }
            const double Lstone = 2.2 * C;
            L = sub == 2 ? std::max(Lplate, Lstone) : Lplate;
        }
    } else if (fam == 5) {
        const float cellsF = std::max(2.0f, rowsF);
        const float cntxF = std::max(std::floor(cellsF * std::max(1.0f, aspectF * 0.7f) + 0.5f), 1.0f);
        const float cntyF = std::max(std::floor(cellsF + 0.5f), 1.0f);
        const double cntx = static_cast<double>(cntxF);
        const double cnty = static_cast<double>(cntyF);
        const double cntz = cnty;
        const double rIn = (sub == 2 || sub == 4) ? 0.29 : 0.38;
        const double fx = sub == 1 ? 0.78 : 0.86;
        const double fy = sub == 1 ? 0.55 : 0.68;
        const double fz = 0.82;
        const double rUpper = rIn * (1.0 + 0.5 * 0.28) * (1.0 + 0.5 * 0.24) *
            std::min(fx / cntx, std::min(fy / cnty, fz / cntz));
        const double LpebBase = lipRoundedPebble(rUpper, 0.35);
        const double LpebA = 2.2 * LpebBase * Jw;
        const double C2 = latticeMax * Jw;
        const double LpebB = 2.2 * C2;
        L = std::max(LpebA, LpebB) + 0.5 * erg * Lmacro;
    } else if (fam == 6) {
        const double C = latticeMax * Jw;
        if (sub == 11 || sub == 12 || sub == 13) {
            const double LbodyC = Jw * lipWave1F(std::max(2.0f, rowsF * 0.7f));
            const double LdetC = Jw * lipWave1F(std::max(2.0f, rowsF * 1.7f));
            const double LmacroC = 0.4 * erg * Lmacro;
            double Lconc = 0.42 * LbodyC + 0.16 * LdetC + LmacroC;
            if (sub == 11) {
                const double Lagg = 0.065 * Jw * lipWave3F(
                    std::max(2.0f, rowsF * 1.9f), std::max(2.0f, rowsF * 1.4f),
                    std::max(2.0f, rowsF * 1.7f));
                const double Lpore = 0.06 * lipSmoothstep(0.52, 0.78) * Jw *
                    lipWave3F(std::max(2.0f, rowsF * 2.8f),
                              std::max(2.0f, rowsF * 2.3f),
                              std::max(2.0f, rowsF * 2.6f));
                Lconc += Lagg;
                Lconc = std::max(Lconc, Lpore);
            } else if (sub == 12) {
                const double LcrackField = Jw * lipWave3F(
                    std::max(2.0f, rowsF * 1.4f), std::max(2.0f, rowsF * 0.6f),
                    std::max(2.0f, rowsF * 1.1f));
                const double amp = 0.11 + 0.20 * clampd(p.shapeA.w, 0.0, 1.5) +
                                   0.12 * clampd(p.shapeC.z, 0.0, 1.0);
                Lconc += amp * lipSmoothstep(0.015, 0.10) * LcrackField;
            } else {
                const double Lsand = 0.05 * Jw * lipWave3F(
                    std::max(2.0f, rowsF * 2.4f), std::max(2.0f, rowsF * 1.8f),
                    std::max(2.0f, rowsF * 2.2f));
                const double Lpore = 0.045 * lipSmoothstep(0.55, 0.80) * Jw *
                    lipWave3F(std::max(2.0f, rowsF * 3.0f),
                              std::max(2.0f, rowsF * 2.4f),
                              std::max(2.0f, rowsF * 2.7f));
                Lconc = 0.65 * Lconc + Lsand;
                Lconc = std::max(Lconc, Lpore);
            }
            L = Lconc;
        } else if (sub == 8) {
            L = 2.0 * C + 0.4 * erg * Lmacro;
        } else if (sub == 4 || sub == 5 || sub == 6) {
            const double Lgap = lipSmoothstep(jw * 0.5, jw * 0.5 + 0.08) * C;
            const double Lstone = (sub == 6 ? 2.2 : 2.53) * C;
            L = Lstone + 0.22 * Lgap + Lmacro * erg;
        } else if (sub == 10) {
            L = 2.0 * C + Lmacro * erg;
        } else {
            L = 2.0 * C +
                0.10 * erosion * Jw * lipWave1F(std::max(2.0f, rowsF * 0.6f)) +
                0.03 * Jw * lipWave3F(std::max(2.0f, rowsF * 1.1f),
                                      std::max(2.0f, rowsF * 0.8f),
                                      std::max(2.0f, rowsF * 1.0f)) +
                0.09 * erosion * Jw *
                    lipWave1F(std::max(2.0f, rowsF * 1.5f));
        }
    } else if (fam == 7) {
        const double C = latticeMax * Jw;
        L = 2.0 * C + 0.06 * C + 0.7 * erg * Lmacro +
            0.035 * Jw * lipWave3F(std::max(2.0f, rowsF * 1.2f),
                                   std::max(2.0f, rowsF * 0.7f),
                                   std::max(2.0f, rowsF * 1.1f)) +
            0.06 * erosion * Jw *
                lipWave1F(std::max(2.0f, rowsF * 0.6f));
        if (sub == 6 || sub == 7) {
            const double Lmotif = std::max(33.3334 * 1.41421356,
                                           std::max(31.25, std::max(33.3334, 30.0)));
            const double coeff = 0.030 * clampd(p.shapeD.w, 0.0, 1.5);
            L += coeff * Lmotif * C;
        } else if (sub == 12) {
            const double Lmotif = 33.3334;
            const double coeff = 0.022 * clampd(p.shapeD.w, 0.0, 1.5);
            L += coeff * Lmotif * C;
        }
    } else if (fam == 8) {
        float cellYF = std::max(1.0f, rowsF);
        float cellXF = std::max(1.0f, std::floor(cellYF * std::max(aspectF, 0.02f) + 0.5f));
        const float cellZF = std::max(1.0f, std::floor(cellYF * 0.5f + 0.5f));
        if (sub == 12) {
            const float ffx = std::max(2.0f, cellXF);
            const float ffy = std::max(2.0f, cellYF * 0.5f);
            const float ffz = std::max(2.0f, cellZF);
            const double Lfiber = lipWave3F(ffx, ffy, ffz);
            const double Linner = std::fabs(p.extraA.y) + 1.5 * Lfiber +
                                  0.7 * Lmacro;
            const double Lphase = kPi2 * Linner;
            const double Lroot = Jw * lipWave1F(std::max(2.0f, rowsF * 1.4f));
            L = 0.16 * Lphase + 0.20 * Lroot + 0.12 * Lfiber;
        } else if (sub == 7) {
            const float ffx = std::max(2.0f, cellXF);
            const float ffy = std::max(2.0f, cellYF * 0.5f);
            const float ffz = std::max(2.0f, cellZF);
            const double Lfiber = lipWave3F(ffx, ffy, ffz);
            const double Linner = std::fabs(p.extraA.y) + 0.8 * Lmacro + 0.5 * Lfiber;
            const double Lring = kPi2 * Linner;
            L = 0.22 * Lring + 0.28 * Lfiber;
        } else if (sub == 8) {
            const double C = latticeMax * Jw;
            L = 2.0 * C + 0.5 * erg * Lmacro;
        } else {
            if (sub == 1) std::swap(cellXF, cellYF);
            const double C = latticeMax * Jw;
            double Lplank = 2.0 * C;
            const double ffy = std::max(2.0f, cellYF * 0.5f);
            const double ffz = std::max(2.0f, cellZF);
            const double partialX = wavePartial(2.0, ffy, ffz).x;
            const double Lfiber = partialX * 2.0 * static_cast<double>(cellXF) * Jw;
            Lplank += 0.05 * Lfiber;
            if (sub == 9) {
                Lplank += 0.015 * Jw *
                    lipWave1F(std::max(2.0f, rowsF * 0.8f));
            }
            const double Lknot = 2.2 * C;
            L = std::max(Lplank, Lknot) + 0.4 * erg * Lmacro;
        }
    } else if (fam == 9) {
        const float colsF = std::max(2.0f, rowsF);
        if (sub == 2) {
            const double Lridge = Jw * lipWave3F(colsF, 2.0f, colsF);
            L = 0.20 * Lridge + 0.5 * erg * Lmacro;
        } else {
            const double C = latticeMax * Jw;
            if (sub == 4) {
                L = 2.0 * C + 0.5 * erg * Lmacro;
            } else {
                const double Lcrack = lipSmoothstep(0.0, jw * 0.6 + 0.02) * C;
                const double coeff = 0.10 + 0.18 * clampd(p.shapeA.w, 0.0, 1.5);
                L = 2.0 * C + coeff * Lcrack + 0.6 * erg * Lmacro;
            }
        }
    } else if (fam == 10) {
        const float cellsF = std::max(1.0f, rowsF);
        if (sub == 0) {
            const float fz = std::max(2.0f, std::floor(p.shapeC.x * 0.5f + 0.5f));
            const double Lstreak = lipWave3F(3.0f, 2.0f, fz);
            L = 0.16 * Lstreak + 0.4 * erg * Lmacro;
        } else if (sub == 8) {
            const double C = static_cast<double>(latticeCounts.x) * Jw;
            L = 2.0 * C;
        } else if (sub == 9 || sub == 12) {
            const double Lplate = 0.06 * Lmacro +
                0.05 * Jw * lipWave1F(std::max(2.0f, cellsF));
            const double C = static_cast<double>(latticeCounts.x) * Jw;
            L = std::max(Lplate, std::max(2.4 * C, 2.0 * C));
        } else if (sub == 10) {
            const double C = static_cast<double>(latticeCounts.x) * Jw;
            L = 2.0 * C;
        } else if (sub == 1) {
            const double C = static_cast<double>(latticeCounts.x) * Jw;
            L = 2.0 * C + 0.3 * erg * Lmacro;
        } else {
            const double C = latticeMax * Jw;
            double Lplate = 2.0 * C + 0.4 * erg * Lmacro;
            if (sub == 11) {
                Lplate += 0.035 * lipSmoothstep(0.18, 0.46) * Lmacro;
            } else if (sub == 13) {
                Lplate += 0.03 * Jw *
                              lipWave1F(std::max(2.0f, cellsF * 1.4f)) +
                          0.05 * C;
            }
            if (sub == 2 || sub == 4 || sub == 5 || sub == 6 || sub == 7 ||
                sub == 12)
                L = std::max(Lplate, 2.4 * C);
            else
                L = Lplate;
        }
    } else if (fam == 11) {
        const float cellsF = std::max(1.0f, rowsF);
        if (sub == 3) {
            const double Lplate = 0.07 * Lmacro;
            const double C = static_cast<double>(latticeCounts.x) * Jw;
            L = std::max(Lplate, 2.0 * C);
        } else if (sub == 4) {
            float cc = std::max(2.0f, std::floor(rowsF + 0.5f));
            if (std::fmod(cc, 2.0f) > 0.5f) cc += 1.0f;
            const double Lbody = Jw * lipWave1F(std::max(2.0f, cc * 0.5f));
            L = 0.10 * Lbody + 0.35 * erg * Lmacro;
        } else if (sub == 5) {
            const double Lplate = 0.04 * Lmacro;
            const double C = static_cast<double>(latticeCounts.x) * Jw;
            L = std::max(Lplate, 2.2 * C);
        } else if (sub == 7) {
            const double C = latticeMax * Jw;
            L = 2.0 * C + erg * Lmacro;
        } else {
            const double Lbody = Jw * lipWave1F(std::max(2.0f, cellsF * 0.7f));
            const double Ldet = Jw * lipWave1F(std::max(2.0f, cellsF * 1.7f));
            double Lh = 0.42 * Lbody + 0.16 * Ldet;
            if (sub == 9) {
                Lh += 0.06 * Jw * lipWave3F(
                    std::max(2.0f, cellsF * 1.8f), std::max(2.0f, cellsF * 1.3f),
                    std::max(2.0f, cellsF * 1.6f));
            } else if (sub == 10) {
                Lh += 0.04 * Jw *
                    lipWave1F(std::max(2.0f, cellsF * 0.9f));
            } else if (sub == 11) {
                Lh = 0.65 * Lh +
                     0.05 * Jw * lipWave1F(std::max(2.0f, cellsF * 2.2f));
            }
            if (sub == 2 || sub == 6 || sub == 10) {
                const double C = static_cast<double>(latticeCounts.x) * Jw;
                const double Lcrack = lipSmoothstep(0.0, jw * 0.9 + 0.025) * C;
                double crackScale = clampd(p.shapeC.z * 2.0, 0.0, 1.5);
                if (sub == 10) crackScale = std::max(crackScale, 0.65);
                Lh += (0.16 + 0.22 * clampd(p.shapeA.w, 0.0, 1.5)) *
                      crackScale * Lcrack;
                if (sub == 6) {
                    const double Lpeel = lipSmoothstep(0.15, 0.42) *
                                         (Lmacro + 0.35 * Ldet);
                    Lh += 0.035 * Lpeel;
                }
            }
            if (sub == 12) {
                const double Lpeel = lipSmoothstep(0.15, 0.42) *
                                     (Lmacro + 0.35 * Ldet);
                Lh += 0.035 * Lpeel;
            }
            if (sub == 8 || sub == 9 || sub == 11) {
                const double Cq = static_cast<double>(latticeCounts.x);
                Lh = std::max(Lh, 2.4 * Cq);
            }
            L = Lh + 0.4 * erg * Lmacro;
        }
    } else {
        const float cellsF = std::max(1.0f, rowsF);
        if (sub == 0 || sub == 2) {
            const double k = static_cast<double>(std::max(2.0f, cellsF));
            const double Lm = 2.44948974 * kPi2 * k * Jw;
            if (sub == 0) {
                const double Lband = Lm + 0.45 * Lmacro;
                L = 0.22 * Lband;
            } else {
                const double Lwave = Lm + 0.55 * Lmacro;
                L = 0.30 * lipSmoothstep(-0.25, 0.55) * Lwave;
            }
        } else if (sub == 7) {
            const float linNormF = std::sqrt(
                std::pow(cellsF * 1.5f, 2.0f) +
                std::pow(aspectF * 2.0f, 2.0f) + 0.7f * 0.7f);
            const double linNorm = static_cast<double>(linNormF);
            const double Lvein = kPi2 * (Jw * linNorm + 1.2 * Lmacro);
            L = 0.12 * Lvein + 0.08 * Lmacro;
        } else {
            const double C = static_cast<double>(latticeCounts.x) * Jw;
            if (sub == 1) {
                L = 2.2 * C + 0.10 * Lmacro;
            } else if (sub == 3) {
                L = 2.0 * C + 0.10 * Lmacro;
            } else if (sub == 4) {
                const float fWave = std::max(2.0f, cellsF * 1.5f);
                L = 2.0 * C + 0.10 * Lmacro + 0.05 * Jw * lipWave1F(fWave);
            } else if (sub == 5 || sub == 6) {
                const double Lshard = 2.244 * C;
                L = Lshard + 0.4 * erg * Lmacro;
            } else if (sub == 8) {
                const float rf = std::max(2.0f, std::floor(p.shapeD.x + 0.5f));
                const double Lwoven = 1.0 + 0.10 * clampd(p.shapeD.w, 0.0, 1.5) *
                                               static_cast<double>(rf) * 1.41421356;
                L = 2.2 * C * Lwoven;
            } else if (sub == 9) {
                L = 2.2 * std::max(0.55 * C,
                                   0.22 * lipSmoothstep(0.02, 0.10) * C);
            } else {
                L = 2.2 * C + 0.4 * erg * Lmacro;
            }
        }
    }

    const float accFreqF = std::max(2.0f, std::floor(
        std::fmax(2.0f, std::fmin(8.0f, p.extraA.x * 2.0f + 2.0f)) + 0.5f));
    const double LaccWave = lipWave1(static_cast<double>(accFreqF));
    const double coeff = 0.12 + 0.55 * clampd(p.shapeC.w, 0.0, 1.0) +
                         accentBiasFor(fam, sub);
    const double Lacc = 0.30 * (LaccWave + coeff *
        lipSmoothstep(-0.12, 0.23) * L);
    const double total = std::max(L, Lacc);
    // Outward rounding margin for float conversion and shader arithmetic.
    const float result = static_cast<float>(total * kConservativeMargin + 1.0e-4);
    return std::isfinite(result) && result > 0.0f ? result : 1.0f;
}
