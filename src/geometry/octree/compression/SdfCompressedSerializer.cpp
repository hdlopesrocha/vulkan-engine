#include "src/geometry/octree/compression/SdfCompressedSerializer.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <sstream>
#include <limits>

namespace {

class ByteWriter {
public:
    std::vector<uint8_t> bytes;
    template <typename T>
    void pod(const T& value) {
        const uint8_t* p = reinterpret_cast<const uint8_t*>(&value);
        bytes.insert(bytes.end(), p, p + sizeof(T));
    }
    void raw(const void* data, size_t size) {
        const uint8_t* p = static_cast<const uint8_t*>(data);
        bytes.insert(bytes.end(), p, p + size);
    }
};

class ByteReader {
public:
    ByteReader(const uint8_t* data, size_t size) : data_(data), size_(size) {}
    bool ok() const { return ok_; }
    size_t remaining() const { return ok_ ? size_ - offset_ : 0u; }
    template <typename T>
    bool pod(T& value) {
        if (!ok_ || remaining() < sizeof(T)) { ok_ = false; return false; }
        std::memcpy(&value, data_ + offset_, sizeof(T));
        offset_ += sizeof(T);
        return true;
    }
    bool raw(void* out, size_t size) {
        if (!ok_ || remaining() < size) { ok_ = false; return false; }
        if (size > 0) std::memcpy(out, data_ + offset_, size);
        offset_ += size;
        return true;
    }
private:
    const uint8_t* data_ = nullptr;
    size_t size_ = 0;
    size_t offset_ = 0;
    bool ok_ = true;
};

template <typename T>
void writePod(ByteWriter& w, const T& value) { w.pod(value); }
template <typename T>
bool readPod(ByteReader& r, T& value) { return r.pod(value); }

void writeVec3(ByteWriter& w, const glm::vec3& v) {
    writePod(w, v.x); writePod(w, v.y); writePod(w, v.z);
}
bool readVec3(ByteReader& r, glm::vec3& v) {
    return readPod(r, v.x) && readPod(r, v.y) && readPod(r, v.z);
}
void writeVec2(ByteWriter& w, const glm::vec2& v) {
    writePod(w, v.x); writePod(w, v.y);
}
bool readVec2(ByteReader& r, glm::vec2& v) {
    return readPod(r, v.x) && readPod(r, v.y);
}
void writeQuat(ByteWriter& w, const glm::quat& q) {
    writePod(w, q.w); writePod(w, q.x); writePod(w, q.y); writePod(w, q.z);
}
bool readQuat(ByteReader& r, glm::quat& q) {
    float w = 1.0f, x = 0.0f, y = 0.0f, z = 0.0f;
    if (!readPod(r, w) || !readPod(r, x) || !readPod(r, y) || !readPod(r, z))
        return false;
    q = glm::quat(w, x, y, z);
    return true;
}

void writeVolume(ByteWriter& w, const SdfVolume& volume) {
    writePod(w, static_cast<int32_t>(volume.resolution()));
    writePod(w, static_cast<uint64_t>(volume.sampleCount()));
    if (!volume.empty()) w.raw(volume.samples().data(), volume.samples().size() * sizeof(float));
}
bool readVolume(ByteReader& r, SdfVolume& volume) {
    int32_t resolution = 0;
    uint64_t count = 0;
    if (!readPod(r, resolution) || !readPod(r, count)) return false;
    if (resolution < 0 || resolution > 128) return false;
    const uint64_t expected = resolution == 0 ? 0u :
        static_cast<uint64_t>(resolution) * resolution * resolution;
    if (count != expected || count > 64u * 1024u * 1024u) return false;
    volume = SdfVolume(resolution >= 2 ? resolution : 0);
    if (count > 0 && !r.raw(volume.samples().data(), count * sizeof(float)))
        return false;
    return true;
}

void writeSourceTree(ByteWriter& w, const SdfSourceTree& tree) {
    writeVec3(w, tree.rootCube.getMin());
    writePod(w, tree.rootCube.getLengthX());
    writePod(w, tree.rootIndex);
    writePod(w, static_cast<uint64_t>(tree.nodes.size()));
    for (const SdfSourceNode& n : tree.nodes) {
        for (float v : n.sdf) writePod(w, v);
        for (int32_t c : n.children) writePod(w, c);
        writePod(w, n.brushIndex);
        writePod(w, n.textureType);
        writeVec2(w, n.data);
        writeVec3(w, n.hsv);
        writePod(w, n.bits);
        writePod(w, n.lod);
        writePod(w, n.chunkLod);
        writePod(w, n.version);
    }
}
bool readSourceTree(ByteReader& r, SdfSourceTree& tree) {
    glm::vec3 min(0.0f);
    float length = 0.0f;
    int32_t rootIndex = 0;
    uint64_t count = 0;
    if (!readVec3(r, min) || !readPod(r, length) || !readPod(r, rootIndex) ||
        !readPod(r, count)) return false;
    if (count > 8u * 1024u * 1024u) return false;
    tree = SdfSourceTree();
    tree.rootCube = BoundingCube(min, length);
    tree.rootIndex = rootIndex;
    tree.nodes.resize(static_cast<size_t>(count));
    for (SdfSourceNode& n : tree.nodes) {
        for (float& v : n.sdf) if (!readPod(r, v)) return false;
        for (int32_t& c : n.children) if (!readPod(r, c)) return false;
        if (!readPod(r, n.brushIndex) || !readPod(r, n.textureType) ||
            !readVec2(r, n.data) || !readVec3(r, n.hsv) ||
            !readPod(r, n.bits) || !readPod(r, n.lod) ||
            !readPod(r, n.chunkLod) || !readPod(r, n.version))
            return false;
    }
    tree.refreshCubes();
    return true;
}

void writeDescriptor(ByteWriter& w, const SdfGeometryDescriptor& d) {
    writePod(w, d.occupancy); writePod(w, d.zeroLevelFraction);
    writePod(w, d.surfaceArea); writePod(w, d.gradientMean);
    writePod(w, d.gradientVariance); writePod(w, d.curvatureEstimate);
    writeVec3(w, d.centroid); writeVec3(w, d.proportions);
    for (float v : d.orientationHistogram) writePod(w, v);
    for (float v : d.octantOccupancy) writePod(w, v);
    for (float v : d.values) writePod(w, v);
    writePod(w, d.signature);
}
bool readDescriptor(ByteReader& r, SdfGeometryDescriptor& d) {
    if (!readPod(r, d.occupancy) || !readPod(r, d.zeroLevelFraction) ||
        !readPod(r, d.surfaceArea) || !readPod(r, d.gradientMean) ||
        !readPod(r, d.gradientVariance) || !readPod(r, d.curvatureEstimate) ||
        !readVec3(r, d.centroid) || !readVec3(r, d.proportions))
        return false;
    for (float& v : d.orientationHistogram) if (!readPod(r, v)) return false;
    for (float& v : d.octantOccupancy) if (!readPod(r, v)) return false;
    for (float& v : d.values) if (!readPod(r, v)) return false;
    return readPod(r, d.signature);
}

void writeErrorBounds(ByteWriter& w, const SdfErrorBounds& b) {
    writePod(w, b.maxSdfError); writePod(w, b.rmsSdfError);
    writePod(w, b.normalizedError); writePod(w, b.surfaceSensitiveError);
    writePod(w, b.surfaceDisplacement); writePod(w, b.normalDeviationDegrees);
    writePod(w, b.lipschitzEstimate); writePod(w, b.conservativeError);
}
bool readErrorBounds(ByteReader& r, SdfErrorBounds& b) {
    return readPod(r, b.maxSdfError) && readPod(r, b.rmsSdfError) &&
           readPod(r, b.normalizedError) && readPod(r, b.surfaceSensitiveError) &&
           readPod(r, b.surfaceDisplacement) &&
           readPod(r, b.normalDeviationDegrees) &&
           readPod(r, b.lipschitzEstimate) && readPod(r, b.conservativeError);
}

void writeLorenzo(ByteWriter& w, const SdfLorenzoModel& m) {
    writePod(w, static_cast<int32_t>(m.gridResolution));
    writePod(w, m.base);
    writePod(w, m.quantum);
    writePod(w, static_cast<uint64_t>(m.residuals.size()));
    for (int16_t v : m.residuals) writePod(w, v);
}
bool readLorenzo(ByteReader& r, SdfLorenzoModel& m) {
    int32_t n = 0;
    uint64_t count = 0;
    if (!readPod(r, n) || !readPod(r, m.base) || !readPod(r, m.quantum) ||
        !readPod(r, count)) return false;
    if (n < 0 || n > 64 || count > 1u << 20u) return false;
    if (count != static_cast<uint64_t>(n) * static_cast<uint64_t>(n) *
                       static_cast<uint64_t>(n)) return false;
    m.gridResolution = n;
    m.residuals.resize(static_cast<size_t>(count));
    for (int16_t& v : m.residuals) if (!readPod(r, v)) return false;
    return true;
}
void writeBlockFloat(ByteWriter& w, const SdfBlockFloatingPointModel& m) {
    writePod(w, static_cast<int32_t>(m.gridResolution));
    writePod(w, static_cast<int32_t>(m.blockSize));
    writePod(w, static_cast<int32_t>(m.mantissaBits));
    writePod(w, static_cast<uint64_t>(m.blockScales.size()));
    for (float v : m.blockScales) writePod(w, v);
    writePod(w, static_cast<uint64_t>(m.mantissa8.size()));
    for (uint8_t v : m.mantissa8) writePod(w, v);
    writePod(w, static_cast<uint64_t>(m.mantissa16.size()));
    for (int16_t v : m.mantissa16) writePod(w, v);
}
bool readBlockFloat(ByteReader& r, SdfBlockFloatingPointModel& m) {
    int32_t n = 0, bs = 0, bits = 0;
    uint64_t count = 0;
    if (!readPod(r, n) || !readPod(r, bs) || !readPod(r, bits) ||
        !readPod(r, count) || n < 0 || n > 64 || count > 1u << 20u) return false;
    m.gridResolution = n;
    m.blockSize = bs;
    m.mantissaBits = bits;
    m.blockScales.resize(static_cast<size_t>(count));
    for (float& v : m.blockScales) if (!readPod(r, v)) return false;
    if (!readPod(r, count) || count > 1u << 20u) return false;
    m.mantissa8.resize(static_cast<size_t>(count));
    for (uint8_t& v : m.mantissa8) if (!readPod(r, v)) return false;
    if (!readPod(r, count) || count > 1u << 20u) return false;
    m.mantissa16.resize(static_cast<size_t>(count));
    for (int16_t& v : m.mantissa16) if (!readPod(r, v)) return false;
    return true;
}
void writeAdaptiveQuant(ByteWriter& w, const SdfAdaptiveQuantizedModel& m) {
    writePod(w, static_cast<int32_t>(m.gridResolution));
    writePod(w, static_cast<int32_t>(m.bits));
    writePod(w, m.minValue);
    writePod(w, m.step);
    writePod(w, static_cast<uint64_t>(m.packed.size()));
    if (!m.packed.empty()) w.raw(m.packed.data(), m.packed.size());
}
bool readAdaptiveQuant(ByteReader& r, SdfAdaptiveQuantizedModel& m) {
    int32_t n = 0, bits = 0;
    uint64_t count = 0;
    if (!readPod(r, n) || !readPod(r, bits) || !readPod(r, m.minValue) ||
        !readPod(r, m.step) || !readPod(r, count) || n < 0 || n > 64 ||
        count > 1u << 20u) return false;
    m.gridResolution = n;
    m.bits = bits;
    m.packed.resize(static_cast<size_t>(count));
    if (count > 0 && !r.raw(m.packed.data(), static_cast<size_t>(count))) return false;
    return true;
}

void writeTemplate(ByteWriter& w, const SdfGeometryTemplate& t) {
    writePod(w, t.id); writePod(w, t.version);
    writePod(w, static_cast<uint32_t>(t.kind));
    writeVec3(w, t.localMin); writeVec3(w, t.localMax);
    writePod(w, static_cast<uint8_t>(t.structural.valid ? 1u : 0u));
    for (float v : t.structural.sdf) writePod(w, v);
    for (int32_t c : t.structural.children) writePod(w, c);
    writePod(w, t.structural.childMask);
    writePod(w, t.structural.geometryFlags);
    writeSourceTree(w, t.originalSource);
    writeVolume(w, t.canonicalVolume);
    writePod(w, static_cast<int32_t>(t.fourier.gridResolution));
    writePod(w, static_cast<int32_t>(t.fourier.maxFrequency));
    writePod(w, static_cast<uint64_t>(t.fourier.frequencies.size()));
    for (uint16_t f : t.fourier.frequencies) writePod(w, f);
    for (float c : t.fourier.coefficients) writePod(w, c);
    writePod(w, static_cast<int32_t>(t.wavelet.gridResolution));
    writePod(w, static_cast<int32_t>(t.wavelet.levels));
    writePod(w, t.wavelet.coarse);
    writePod(w, static_cast<uint64_t>(t.wavelet.levelOffsets.size()));
    for (uint32_t o : t.wavelet.levelOffsets) writePod(w, o);
    writePod(w, static_cast<uint64_t>(t.wavelet.positions.size()));
    for (uint32_t p : t.wavelet.positions) writePod(w, p);
    for (float c : t.wavelet.coefficients) writePod(w, c);
    writePod(w, static_cast<int32_t>(t.lowRank.gridResolution));
    writePod(w, static_cast<int32_t>(t.lowRank.rank));
    writePod(w, static_cast<uint64_t>(t.lowRank.left.size()));
    for (float v : t.lowRank.left) writePod(w, v);
    writePod(w, static_cast<uint64_t>(t.lowRank.right.size()));
    for (float v : t.lowRank.right) writePod(w, v);
    writePod(w, static_cast<int32_t>(t.lowRank.axis));
    writePod(w, static_cast<int32_t>(t.progressive.targetResolution));
    writePod(w, static_cast<int32_t>(t.progressive.levels));
    writeVolume(w, t.progressive.base);
    writePod(w, static_cast<uint64_t>(t.progressive.residualLayers.size()));
    for (const SdfResidualLayer& layer : t.progressive.residualLayers) {
        writePod(w, static_cast<int32_t>(layer.level));
        writePod(w, static_cast<int32_t>(layer.resolution));
        writePod(w, layer.quantum);
        writePod(w, static_cast<uint64_t>(layer.indices.size()));
        for (uint32_t i : layer.indices) writePod(w, i);
        for (int16_t v : layer.values) writePod(w, v);
    }
    writePod(w, static_cast<uint64_t>(t.lods.size()));
    for (const SdfTemplateLod& lod : t.lods) {
        writePod(w, lod.level); writePod(w, static_cast<uint32_t>(lod.kind));
        writePod(w, lod.memoryBytes); writePod(w, lod.maxSdfError);
        writePod(w, lod.rmsSdfError); writePod(w, lod.surfaceErrorEstimate);
        writePod(w, lod.normalDeviationDegrees); writePod(w, lod.gpuEvalCost);
        writePod(w, lod.residualLayerCount);
    }
    writeErrorBounds(w, t.errorBounds);
    writeDescriptor(w, t.descriptor);
    writePod(w, t.structuralHash); writePod(w, t.geometrySignature);
    writePod(w, t.methodId); writePod(w, t.gpuEvalCost); writePod(w, t.encodedBytes);
    writeLorenzo(w, t.lorenzo);
    writeBlockFloat(w, t.blockFloat);
    writeAdaptiveQuant(w, t.adaptiveQuant);
}

bool readTemplate(ByteReader& r, SdfGeometryTemplate& t, uint32_t version) {
    uint32_t kind = 0u;
    if (!readPod(r, t.id) || !readPod(r, t.version) || !readPod(r, kind))
        return false;
    if (kind >= static_cast<uint32_t>(SdfRepresentationKind::Count)) return false;
    t.kind = static_cast<SdfRepresentationKind>(kind);
    if (!readVec3(r, t.localMin) || !readVec3(r, t.localMax)) return false;
    uint8_t structuralValid = 0;
    if (!readPod(r, structuralValid)) return false;
    t.structural.valid = structuralValid != 0u;
    for (float& v : t.structural.sdf) if (!readPod(r, v)) return false;
    for (int32_t& c : t.structural.children) if (!readPod(r, c)) return false;
    if (!readPod(r, t.structural.childMask) || !readPod(r, t.structural.geometryFlags))
        return false;
    if (!readSourceTree(r, t.originalSource) || !readVolume(r, t.canonicalVolume))
        return false;
    int32_t i32a = 0, i32b = 0;
    uint64_t count = 0;
    if (!readPod(r, i32a) || !readPod(r, i32b) || !readPod(r, count) ||
        count > 1u << 20u) return false;
    t.fourier.gridResolution = i32a;
    t.fourier.maxFrequency = i32b;
    t.fourier.frequencies.resize(static_cast<size_t>(count));
    t.fourier.coefficients.resize(static_cast<size_t>(count));
    for (uint16_t& f : t.fourier.frequencies) if (!readPod(r, f)) return false;
    for (float& c : t.fourier.coefficients) if (!readPod(r, c)) return false;
    if (!readPod(r, i32a) || !readPod(r, i32b) || !readPod(r, t.wavelet.coarse) ||
        !readPod(r, count) || count > 1024u) return false;
    t.wavelet.gridResolution = i32a;
    t.wavelet.levels = i32b;
    t.wavelet.levelOffsets.resize(static_cast<size_t>(count));
    for (uint32_t& o : t.wavelet.levelOffsets) if (!readPod(r, o)) return false;
    if (!readPod(r, count) || count > 1u << 24u) return false;
    t.wavelet.positions.resize(static_cast<size_t>(count));
    t.wavelet.coefficients.resize(static_cast<size_t>(count));
    for (uint32_t& p : t.wavelet.positions) if (!readPod(r, p)) return false;
    for (float& c : t.wavelet.coefficients) if (!readPod(r, c)) return false;
    if (!readPod(r, i32a) || !readPod(r, i32b) || !readPod(r, count) ||
        count > 1u << 20u) return false;
    t.lowRank.gridResolution = i32a;
    t.lowRank.rank = i32b;
    t.lowRank.left.resize(static_cast<size_t>(count));
    for (float& v : t.lowRank.left) if (!readPod(r, v)) return false;
    if (!readPod(r, count) || count > 1u << 24u) return false;
    t.lowRank.right.resize(static_cast<size_t>(count));
    for (float& v : t.lowRank.right) if (!readPod(r, v)) return false;
    t.lowRank.axis = 0;
    if (version >= 2u) {
        int32_t axis = 0;
        if (!readPod(r, axis)) return false;
        t.lowRank.axis = std::clamp(axis, 0, 2);
    }
    if (!readPod(r, i32a) || !readPod(r, i32b) || !readVolume(r, t.progressive.base) ||
        !readPod(r, count) || count > 32u) return false;
    t.progressive.targetResolution = i32a;
    t.progressive.levels = i32b;
    t.progressive.residualLayers.resize(static_cast<size_t>(count));
    for (SdfResidualLayer& layer : t.progressive.residualLayers) {
        int32_t level = 0, resolution = 0;
        uint64_t valueCount = 0;
        if (!readPod(r, level) || !readPod(r, resolution) ||
            !readPod(r, layer.quantum) || !readPod(r, valueCount) ||
            valueCount > 1u << 24u) return false;
        layer.level = level;
        layer.resolution = resolution;
        layer.indices.resize(static_cast<size_t>(valueCount));
        layer.values.resize(static_cast<size_t>(valueCount));
        for (uint32_t& i : layer.indices) if (!readPod(r, i)) return false;
        for (int16_t& v : layer.values) if (!readPod(r, v)) return false;
    }
    if (!readPod(r, count) || count > 32u) return false;
    t.lods.resize(static_cast<size_t>(count));
    for (SdfTemplateLod& lod : t.lods) {
        uint32_t lodKind = 0;
        if (!readPod(r, lod.level) || !readPod(r, lodKind) ||
            lodKind >= static_cast<uint32_t>(SdfRepresentationKind::Count) ||
            !readPod(r, lod.memoryBytes) || !readPod(r, lod.maxSdfError) ||
            !readPod(r, lod.rmsSdfError) || !readPod(r, lod.surfaceErrorEstimate) ||
            !readPod(r, lod.normalDeviationDegrees) || !readPod(r, lod.gpuEvalCost) ||
            !readPod(r, lod.residualLayerCount)) return false;
        lod.kind = static_cast<SdfRepresentationKind>(lodKind);
    }
    if (!readErrorBounds(r, t.errorBounds) || !readDescriptor(r, t.descriptor) ||
        !readPod(r, t.structuralHash) || !readPod(r, t.geometrySignature) ||
        !readPod(r, t.methodId) || !readPod(r, t.gpuEvalCost) ||
        !readPod(r, t.encodedBytes)) return false;
    if (version >= 2u) {
        if (!readLorenzo(r, t.lorenzo) || !readBlockFloat(r, t.blockFloat) ||
            !readAdaptiveQuant(r, t.adaptiveQuant))
            return false;
    }
    return true;
}

} // namespace

bool SdfCompressedSerializer::serialize(const SdfCompressedOctree& document,
                                        std::vector<uint8_t>& out,
                                        std::string* error) {
    out.clear();
    std::string validationError;
    if (!document.validate(&validationError)) {
        if (error) *error = validationError;
        return false;
    }
    ByteWriter w;
    w.raw(magic(), 8);
    w.pod(kVersion);
    w.pod(document.formatVersion);
    w.pod(document.rootTemplate);
    w.pod(document.rootInstance);
    w.pod(document.stats.originalBytes);
    w.pod(document.stats.sourceNodes);
    w.pod(document.stats.surfaceSourceNodes);
    // Config serialization uses its own self-describing block inside a
    // temporary stream.
    std::ostringstream configStream;
    document.config.write(configStream);
    const std::string configBytes = configStream.str();
    w.pod(static_cast<uint64_t>(configBytes.size()));
    w.raw(configBytes.data(), configBytes.size());
    w.pod(static_cast<uint64_t>(document.templates.size()));
    for (const SdfGeometryTemplate& t : document.templates) writeTemplate(w, t);
    w.pod(static_cast<uint64_t>(document.instances.size()));
    for (const SdfSpatialInstance& i : document.instances) {
        w.pod(i.id); w.pod(i.templateId);
        writeVec3(w, i.position); writeVec3(w, i.scale);
        writeQuat(w, i.rotation);
        w.pod(i.brushIndex); w.pod(i.textureType);
        writeVec2(w, i.data); writeVec3(w, i.hsv);
        w.pod(static_cast<uint8_t>(i.hasMaterialOverride ? 1u : 0u));
        writeVec3(w, i.shapeScale);
        w.pod(i.sourceNode); w.pod(i.lodLevel); w.pod(i.metadata);
        writeErrorBounds(w, i.errorBounds);
    }
    out = std::move(w.bytes);
    return true;
}

bool SdfCompressedSerializer::deserialize(const uint8_t* data, size_t size,
                                          SdfCompressedOctree& out,
                                          std::string* error) {
    auto fail = [&](const char* why) {
        if (error) *error = why;
        return false;
    };
    if (!data || size < 12u) return fail("truncated compressed document header");
    if (std::memcmp(data, magic(), 8) != 0) return fail("invalid compressed document magic");
    ByteReader r(data, size);
    char magicBuffer[8];
    if (!r.raw(magicBuffer, 8)) return fail("truncated magic");
    uint32_t version = 0;
    if (!readPod(r, version) || version < 1u || version > kVersion)
        return fail("unsupported compressed document version");
    SdfCompressedOctree doc;
    if (!readPod(r, doc.formatVersion) || !readPod(r, doc.rootTemplate) ||
        !readPod(r, doc.rootInstance) ||
        !readPod(r, doc.stats.originalBytes) ||
        !readPod(r, doc.stats.sourceNodes) ||
        !readPod(r, doc.stats.surfaceSourceNodes))
        return fail("truncated document metadata");
    uint64_t configSize = 0;
    if (!readPod(r, configSize) || configSize > 1u << 20u ||
        r.remaining() < configSize)
        return fail("invalid compression config block");
    std::string configBytes(configSize, '\0');
    if (!r.raw(configBytes.data(), configSize)) return fail("truncated config block");
    std::istringstream configStream(configBytes);
    if (!doc.config.read(configStream)) return fail("invalid compression config block");
    uint64_t templateCount = 0;
    if (!readPod(r, templateCount) || templateCount > 1u << 20u)
        return fail("invalid template count");
    doc.templates.resize(static_cast<size_t>(templateCount));
    for (SdfGeometryTemplate& t : doc.templates)
        if (!readTemplate(r, t, version)) return fail("truncated or invalid template");
    uint64_t instanceCount = 0;
    if (!readPod(r, instanceCount) || instanceCount > 1u << 24u)
        return fail("invalid instance count");
    doc.instances.resize(static_cast<size_t>(instanceCount));
    for (SdfSpatialInstance& i : doc.instances) {
        uint8_t overrideByte = 0;
        if (!readPod(r, i.id) || !readPod(r, i.templateId) ||
            !readVec3(r, i.position) || !readVec3(r, i.scale) ||
            !readQuat(r, i.rotation) || !readPod(r, i.brushIndex) ||
            !readPod(r, i.textureType) || !readVec2(r, i.data) ||
            !readVec3(r, i.hsv) || !readPod(r, overrideByte) ||
            !readVec3(r, i.shapeScale) || !readPod(r, i.sourceNode) ||
            !readPod(r, i.lodLevel) || !readPod(r, i.metadata) ||
            !readErrorBounds(r, i.errorBounds))
            return fail("truncated or invalid instance");
        i.hasMaterialOverride = overrideByte != 0u;
    }
    if (r.remaining() != 0) return fail("unexpected trailing compressed document data");
    std::string validationError;
    if (!doc.validate(&validationError)) return fail(validationError.c_str());
    doc.stats.uniqueTemplates = doc.templates.size();
    doc.stats.compressedNodes = doc.templates.size();
    doc.stats.compressedInstances = doc.instances.size();
    doc.stats.templateBytes = 0u;
    for (const SdfGeometryTemplate& t : doc.templates)
        doc.stats.templateBytes += t.payloadBytes();
    doc.stats.instanceBytes = doc.instances.size() * sizeof(SdfSpatialInstance);
    doc.stats.compressedBytes = doc.stats.templateBytes + doc.stats.instanceBytes;
    doc.stats.compressionRatio = doc.stats.compressedBytes > 0u
        ? static_cast<double>(doc.stats.originalBytes) /
          static_cast<double>(doc.stats.compressedBytes) : 1.0;
    out = std::move(doc);
    return true;
}

bool SdfCompressedSerializer::save(const SdfCompressedOctree& document,
                                   const std::string& path, std::string* error) {
    std::vector<uint8_t> bytes;
    if (!serialize(document, bytes, error)) return false;
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    if (!file) {
        if (error) *error = "cannot open compressed document for writing";
        return false;
    }
    file.write(reinterpret_cast<const char*>(bytes.data()),
               static_cast<std::streamsize>(bytes.size()));
    if (!file.good()) {
        if (error) *error = "failed to write compressed document";
        return false;
    }
    return true;
}

bool SdfCompressedSerializer::load(SdfCompressedOctree& out, const std::string& path,
                                   std::string* error) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        if (error) *error = "cannot open compressed document for reading";
        return false;
    }
    std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(file)),
                               std::istreambuf_iterator<char>());
    return deserialize(bytes.data(), bytes.size(), out, error);
}
