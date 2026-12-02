#pragma once
#include <Systems/Renderer/Components/MeshData.hpp>

namespace Editor
{
    // Unlit meshes of the editor's gizmos (drawn with their vertex colors: positions + colors only), 1 unit long.
    // The axis handles point along +X; the gizmo turns them onto each axis.
    class GizmoMeshes
    {
    public:
        // Move handle: a shaft and a cone tip.
        static CoreEngine::MeshData MakeArrow(const CoreEngine::ColorRGBA& color);
        // Scale handle: a shaft and a cube tip.
        static CoreEngine::MeshData MakeCubeArrow(const CoreEngine::ColorRGBA& color);
        // Rotate handle: a thin ring of radius 1 around the X axis (in the YZ plane).
        static CoreEngine::MeshData MakeRing(const CoreEngine::ColorRGBA& color);
        // Small cube centered on the origin (uniform scale handle).
        static CoreEngine::MeshData MakeCenterCube(const CoreEngine::ColorRGBA& color);
        // Rays along -Z (the light's forward): a main arrow, four shorter parallel ones and a ring around the start.
        static CoreEngine::MeshData MakeLightRays(const CoreEngine::ColorRGBA& color);

        // Every vertex gets the color (hover / active highlight).
        static void SetColor(CoreEngine::MeshData& mesh, const CoreEngine::ColorRGBA& color);
    };
}
