#pragma once
#include "src/geometry/octree/Octree.hpp"
#include "src/geometry/octree/OctreeNodeSerialized.hpp"

class OctreeFile {
    Octree * tree;
    std::string filename;
public:
    OctreeFile(Octree * tree, std::string filename);
    void writeToStream(std::ostream& out);
    void readFromStream(std::istream& in);
};
