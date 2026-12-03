#pragma once
#include "Mesh.h"
#include <vector>
namespace Geometry {
std::vector<Vertex> makeBox();
std::vector<Vertex> makeUvSphere(unsigned slices=24, unsigned stacks=16);
std::vector<Vertex> makeCylinder(unsigned slices=24);
std::vector<Vertex> makeCone(unsigned slices=24);
std::vector<Vertex> makeHemisphere(unsigned slices=32, unsigned stacks=16);
}

