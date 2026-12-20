#include "src/core/math/geometry/Vertex.hpp"
#include "src/geometry/octree/Tesselator.hpp"
#include "src/core/types/BrushIndex.hpp"
#include "src/geometry/octree/Octree.hpp"
#include "src/geometry/octree/terrain/LandBrush.hpp"
#include <cmath>


Tesselator::Tesselator(long * count_): OctreeNodeTriangleHandler(count_), geometry() {

}

void Tesselator::handle(OctreeNode &o0, OctreeNode &o1, OctreeNode &o2,
                        const CellVertex &v0, const CellVertex &v1, const CellVertex &v2) {
    if(isValidBrush(o0.getBrush()) &&
        isValidBrush(o1.getBrush()) &&
        isValidBrush(o2.getBrush())) {

        // The corner point/normal of each node was already resolved by the
        // walk (the Blender exporter's SDF solver) — nothing is solved here.
        // The material comes off the node.
        //
        // texCoord carries the UV scale the TextureCoordPainter painted (the
        // projection scale for Triplanar/ProjectionX/Y/Z, the authored UV for
        // Custom); the shader applies it.
        // Winding is pre-determined by emitSegment via the SDF sign change direction.

        // The nodes are shared by adjacent cells and by other chunk builds
        // running on the worker pools, so only copies are assembled below.
        // Land/Normal sentinels are classified from the solved point/normal,
        // exactly like OctreeTriangles.comp's nodeResolvedBrush(), so the
        // material space matches the GPU vertex payload.
        const int brush0 = landbrush::resolveVertexMaterial(o0.getBrush(), v0.position, v0.normal);
        const int brush1 = landbrush::resolveVertexMaterial(o1.getBrush(), v1.position, v1.normal);
        const int brush2 = landbrush::resolveVertexMaterial(o2.getBrush(), v2.position, v2.normal);

        Vertex a(v0.position, v0.normal, o0.getData(), brush0);
        a.textureType = o0.getTextureType();
        a.hsv = o0.getHSV();

        Vertex b(v1.position, v1.normal, o1.getData(), brush1);
        b.textureType = o1.getTextureType();
        b.hsv = o1.getHSV();

        Vertex c(v2.position, v2.normal, o2.getData(), brush2);
        c.textureType = o2.getTextureType();
        c.hsv = o2.getHSV();

        geometry.addTriangle(a, b, c);
        ++(*count);
    }
}
