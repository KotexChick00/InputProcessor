#pragma once
#include <ECS/IComponent.hpp>
#include <Editor/Scene/MeshPrimitives.hpp>

namespace Editor
{
    // Editor-only data: which MeshPrimitives shape the node's MeshComponent was built from (shown and changed by the
    // MeshInspector). A MeshComponent without it holds custom geometry.
    struct PrimitiveShapeComponent : public CoreEngine::ECS::IComponent
    {
        explicit PrimitiveShapeComponent(PrimitiveShape shape = PrimitiveShape::Cube)
            : Shape(shape)
        {
        }

        PrimitiveShape Shape;
    };
}
