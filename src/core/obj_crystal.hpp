#pragma once
// Custom crystals from Wavefront OBJ meshes (PRD §6.1). The mesh must be a closed convex
// polyhedron with flat faces; the c-axis is +z. Faces whose normals match ice's natural faces
// (basal, the six prism faces, the twelve {10-11} pyramidal faces) are labeled as such, so
// Ophan path coloring classifies rays through them like those of the built-in shapes.
#include <string>
#include <vector>

#include "core/crystal.hpp"

namespace ophan {

// Builds a crystal from mesh vertices and polygon faces (0-based vertex indices, any winding).
// Coplanar faces are merged. Throws std::runtime_error if the mesh is not a convex solid.
Crystal crystalFromMesh(const std::vector<Vec3>& vertices, const std::vector<std::vector<int>>& faces,
                        std::string name);

// Reads v and f records (1-based or negative indices; texture and normal indices ignored).
Crystal loadObjCrystal(const std::string& path);

}  // namespace ophan
