#pragma once
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <sstream>
#include <fstream>
#include <cmath>

class Math {
public:
    static bool isBetween(float x, float min, float max);
    static int clamp(int val, int min, int max);
    static float clamp(float val, float min, float max);
    static glm::quat eulerToQuat(float yaw, float pitch, float roll);
    static float squaredDistPointAABB(glm::vec3 p, glm::vec3 min, glm::vec3 max);
    static float check(float p, float min, float max);
    static float brightnessAndContrast(float color, float brightness, float contrast);
};

std::stringstream gzipDecompressFromIfstream(std::ifstream& inputFile);
void gzipCompressToOfstream(std::istream& inputStream, std::ofstream& outputFile);

 
