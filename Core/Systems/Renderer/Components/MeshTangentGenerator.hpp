#pragma once
#include <pch.h>
#include <Systems/Renderer/Components/MeshData.hpp>

namespace CoreEngine
{
    // Computes the Tangents of a mesh whose file doesn't have them, with MikkTSpace: the algorithm glTF asks for, and the
    // one the tools that bake normal maps use, so the baked normals fit.
    class CORE_API MeshTangentGenerator
    {
    public:
        // Fills mesh.Tangents from its Positions, Normals and TextureCoordinates (all three are needed) and triangles.
        // A vertex shared by triangles that need different tangents (e.g. on the seam of mirrored texture coordinates) is
        // split: its copies are added after the existing vertices and Indices is updated, the triangles don't change.
        // False when the mesh can't have tangents (missing attributes, not made of triangles): it is left as it was.
        static bool Generate(MeshData& mesh);
    };
}
