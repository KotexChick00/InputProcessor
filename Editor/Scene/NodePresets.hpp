#pragma once
#include <Scene/Node.hpp>
#include <Systems/Renderer/RendererPrimitives.hpp>
#include <Editor/Scene/MeshPrimitives.hpp>

namespace Editor
{
    // What Create > ... adds to the scene.
    enum class NodePreset
    {
        Empty,
        Cube,
        Plane,
        Sphere,
        Cylinder,
        DirectionalLight,
        PointLight,
        SpotLight,
        Camera,
        Count
    };

    const char* GetNodePresetName(NodePreset preset);

    class NodePresets
    {
    public:
        // Gives the node the components of the preset (a TransformComponent for every preset).
        static void Apply(CoreEngine::Node& node, NodePreset preset);
        // Adds a MeshComponent of the shape and a Phong MeshMaterialComponent.
        static void AddPrimitiveMesh(CoreEngine::Node& node, PrimitiveShape shape, const CoreEngine::ColorRGBA& color = CoreEngine::ColorRGBA(0.8f, 0.8f, 0.8f));
        // The same with a mesh made by the caller.
        static void AddMesh(
            CoreEngine::Node& node,
            CoreEngine::MeshData mesh,
            const CoreEngine::ColorRGBA& color = CoreEngine::ColorRGBA(0.8f, 0.8f, 0.8f)
        );
        // A ground, a cube, a sphere and a sun under root.
        static void CreateDefaultScene(CoreEngine::Node& root);
    };
}
