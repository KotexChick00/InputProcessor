#pragma once
#include <Editor/Inspectors/IComponentInspector.hpp>
#include <Systems/Renderer/Components/MeshComponent.hpp>

namespace Editor
{
    // The primitive Shape of the mesh (rebuilds its MeshData) and its vertex / index counts.
    // Adding a Mesh also adds a Phong material when the node has none; removing it drops the PrimitiveShapeComponent.
    class MeshInspector : public ComponentInspector<CoreEngine::MeshComponent>
    {
    public:
        const char* GetName() const override { return "Mesh"; }
        void Add(CoreEngine::Node& node) override;
        void Remove(CoreEngine::Node& node) override;
        void Populate(PropertyBuilder& builder, const CoreEngine::Node& node) override;
        bool Apply(CoreEngine::Node& node, const PropertyChange& change) override;
    };
}
