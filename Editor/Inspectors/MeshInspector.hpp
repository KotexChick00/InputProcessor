#pragma once
#include <Editor/Inspectors/IComponentInspector.hpp>
#include <Systems/Renderer/Components/MeshComponent.hpp>

namespace Editor
{
    // The vertex / index counts of the mesh (read-only). Adding a Mesh adds a cube, and a Phong material when the
    // node has none.
    class MeshInspector : public ComponentInspector<CoreEngine::MeshComponent>
    {
    public:
        const char* GetName() const override { return "Mesh"; }
        void Add(CoreEngine::Node& node) override;
        void Populate(PropertyBuilder& builder, const CoreEngine::Node& node) override;
        bool Apply(CoreEngine::Node& node, const PropertyChange& change) override;
    };
}
