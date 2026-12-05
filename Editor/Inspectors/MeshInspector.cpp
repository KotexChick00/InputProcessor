#include <Editor/Inspectors/MeshInspector.hpp>
#include <Editor/Scene/MeshPrimitives.hpp>
#include <Systems/Renderer/Components/MeshMaterialComponent.hpp>

namespace Editor
{
    using CoreEngine::MeshComponent;

    void MeshInspector::Add(CoreEngine::Node& node)
    {
        node.AddComponent<MeshComponent>(MeshPrimitives::Make(PrimitiveShape::Cube));
        if (!node.HasComponent<CoreEngine::MeshMaterialComponent>())
        {
            node.AddComponent<CoreEngine::MeshMaterialComponent>()->EmplaceMaterialData<CoreEngine::PhongMaterialData>().Diffuse = CoreEngine::ColorRGBA(0.8f, 0.8f, 0.8f);
        }
    }

    void MeshInspector::Populate(PropertyBuilder& builder, const CoreEngine::Node& node)
    {
        const MeshComponent* mesh = node.GetComponent<MeshComponent>();
        builder.AddReadOnly("Vertices", std::to_string(mesh->GetVertexCount()));
        builder.AddReadOnly("Indices", std::to_string(mesh->GetIndexCount()));
    }

    bool MeshInspector::Apply(CoreEngine::Node&, const PropertyChange&)
    {
        return false; // Only read-only fields
    }
}
