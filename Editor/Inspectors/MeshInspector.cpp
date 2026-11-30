#include <Editor/Inspectors/MeshInspector.hpp>
#include <Editor/Scene/MeshPrimitives.hpp>
#include <Editor/Scene/PrimitiveShapeComponent.hpp>
#include <Systems/Renderer/Components/MeshMaterialComponent.hpp>

namespace Editor
{
    using CoreEngine::MeshComponent;

    void MeshInspector::Add(CoreEngine::Node& node)
    {
        node.AddComponent<MeshComponent>(MeshPrimitives::Make(PrimitiveShape::Cube));
        node.AddComponent<PrimitiveShapeComponent>(PrimitiveShape::Cube);
        if (!node.HasComponent<CoreEngine::MeshMaterialComponent>())
        {
            node.AddComponent<CoreEngine::MeshMaterialComponent>()->EmplaceMaterialData<CoreEngine::PhongMaterialData>().Diffuse = CoreEngine::ColorRGBA(0.8f, 0.8f, 0.8f);
        }
    }

    void MeshInspector::Remove(CoreEngine::Node& node)
    {
        node.RemoveComponent<MeshComponent>();
        node.RemoveComponent<PrimitiveShapeComponent>();
    }

    void MeshInspector::Populate(PropertyBuilder& builder, const CoreEngine::Node& node)
    {
        const MeshComponent* mesh = node.GetComponent<MeshComponent>();
        const PrimitiveShapeComponent* shape = node.GetComponent<PrimitiveShapeComponent>();
        // The last choice stands for geometry that isn't a primitive.
        const int index = shape != nullptr ? static_cast<int>(shape->Shape) : static_cast<int>(PrimitiveShape::Count);
        builder.AddEnum("Shape", {"Cube", "Plane", "Sphere", "Cylinder", "Custom"}, index);
        builder.AddReadOnly("Vertices", std::to_string(mesh->GetVertexCount()));
        builder.AddReadOnly("Indices", std::to_string(mesh->GetIndexCount()));
    }

    bool MeshInspector::Apply(CoreEngine::Node& node, const PropertyChange& change)
    {
        if (change.Field != "Shape")
        {
            return false;
        }
        const int index = PropertyReader::ReadEnum(*change.FieldProperty);
        if (index < 0 || index >= static_cast<int>(PrimitiveShape::Count))
        {
            return true; // "Custom" can't be chosen: show the actual shape again
        }

        const PrimitiveShape shape = static_cast<PrimitiveShape>(index);
        node.GetComponent<MeshComponent>()->SetMeshData(MeshPrimitives::Make(shape));
        if (PrimitiveShapeComponent* component = node.GetComponent<PrimitiveShapeComponent>())
        {
            component->Shape = shape;
        }
        else
        {
            node.AddComponent<PrimitiveShapeComponent>(shape);
        }
        return true; // The counts changed
    }
}
