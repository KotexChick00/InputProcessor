#pragma once
#include <Systems/Renderer/Components/MeshData.hpp>

namespace Editor
{
    enum class PrimitiveShape
    {
        Cube,
        Plane,
        Sphere,
        Cylinder,
        Count
    };

    const char* GetPrimitiveShapeName(PrimitiveShape shape);

    // Meshes centered on the origin, 1 unit across, with normals, texture coordinates, tangents (for a normal map) and a
    // light gray vertex color (what is drawn when the node has no material). Triangles are counter-clockwise seen from outside.
    class MeshPrimitives
    {
    public:
        static CoreEngine::MeshData Make(PrimitiveShape shape);

        static CoreEngine::MeshData MakeCube();
        // On the XZ plane, facing +Y, size meters across.
        static CoreEngine::MeshData MakePlane(float size = 1.0f);
        static CoreEngine::MeshData MakeSphere(unsigned int segments = 32, unsigned int rings = 16);
        // Along Y, with caps.
        static CoreEngine::MeshData MakeCylinder(unsigned int segments = 32);
    };
}
