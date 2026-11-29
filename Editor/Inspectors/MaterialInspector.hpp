#pragma once
#include <Editor/Inspectors/IComponentInspector.hpp>
#include <Systems/Renderer/Components/MeshMaterialComponent.hpp>

namespace Editor
{
    // The PhongMaterialData of the MeshMaterialComponent (default Phong shader): colors, opacity, shininess.
    class MaterialInspector : public ComponentInspector<CoreEngine::MeshMaterialComponent>
    {
    public:
        const char* GetName() const override { return "Material"; }
        void Add(CoreEngine::Node& node) override;
        void Populate(PropertyBuilder& builder, const CoreEngine::Node& node) override;
        bool Apply(CoreEngine::Node& node, const PropertyChange& change) override;
    };
}
